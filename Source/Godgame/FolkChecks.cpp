#include "Folk.h"
#include "FolkLab.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/App.h"
#include "HAL/PlatformTime.h"
#include "Serialization/MemoryWriter.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

namespace
{
using namespace Biosphere;
TArray<uint8> Bytes(FFolkMap& Map)
{
    TArray<uint8> Out;
    FMemoryWriter Writer(Out);
    Map.Write(Writer);
    return Out;
}
const TCHAR* ReasonName(ESoulReason R)
{
    switch(R){
    case ESoulReason::Utility: return TEXT("utility");
    case ESoulReason::Commitment: return TEXT("commitment");
    case ESoulReason::Tie: return TEXT("tie");
    case ESoulReason::OnlyOption: return TEXT("only-option");
    case ESoulReason::NoOptions: return TEXT("no-options");
    default: return TEXT("invalid");
    }
}
const TCHAR* AxisNames[SoulAxes]={TEXT("war"),TEXT("auth"),TEXT("spirit"),TEXT("xeno"),TEXT("law"),TEXT("good"),TEXT("pure"),TEXT("bold"),TEXT("might"),TEXT("veng")};
// Same fields as the reference scorer's result objects.
bool SameScore(const FSoulPolicy& P,const FSoulScore& S,const TSharedPtr<FJsonObject>& E)
{
    if(!E)return false;
    int Terms=0;
    const TSharedPtr<FJsonObject>* Expected=nullptr;
    if(!E->TryGetObjectField(TEXT("axisTermsQ"),Expected))return false;
    for(int A=0;A<SoulAxes;A++){
        double V=0;
        (*Expected)->TryGetNumberField(AxisNames[A],V);
        if(int(V)!=S.Terms[A])return false;
        Terms+=(*Expected)->HasField(AxisNames[A]);
    }
    return Terms==(*Expected)->Values.Num()&&P.Options[S.Option].Id==E->GetStringField(TEXT("id"))&&
        S.Worth==int(E->GetNumberField(TEXT("worthQ")))&&S.Score==int(E->GetNumberField(TEXT("scoreQ")))&&
        S.OrderCost==int(E->GetNumberField(TEXT("orderCostQ")));
}
int64 Footprint(const FFolkMap& M)
{
    int64 Total=sizeof(M)+M.Villages.GetAllocatedSize()+M.Stats.Chosen.GetAllocatedSize();
    for(const auto& V:M.Villages)Total+=V.Folk.GetAllocatedSize()+V.Vacant.GetAllocatedSize()+V.Dead.GetAllocatedSize();
    return Total;
}
struct FCensus {int Living=0,Births=0,Studies=0,Heads=0;int Deaths[int(EDeath::Count)]{};};
FCensus Count(const FFolkMap& M)
{
    FCensus C;
    uint32 Any=0;
    for(const auto& V:M.Villages){
        C.Living+=V.Living;C.Births+=V.Births;
        for(int D=0;D<int(EDeath::Count);D++)C.Deaths[D]+=V.Deaths[D];
        for(const auto& F:V.Folk)if(F.Alive()){Any|=F.Known;C.Heads+=FMath::CountBits(F.Known);}
    }
    C.Studies=FMath::CountBits(Any);
    return C;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkCheck,"Godgame.Genesis.Folk",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    // a. SoulSketcher parity on the shared cases, in authored and reversed option order.
    const auto& Policy=FSoulPolicy::Shared();
    FString Text,Error;
    TSharedPtr<FJsonObject> Root;
    const TArray<TSharedPtr<FJsonValue>>* Cases=nullptr;
    if(!TestTrue(TEXT("Shared cases load"),FSoulPolicy::ReadText(TEXT("soul-policy-v1.cases.json"),Text,Error)&&
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)&&Root&&Root->TryGetArrayField(TEXT("cases"),Cases)))return false;
    int Matched=0;
    for(const auto& Value:*Cases){
        const auto Case=Value->AsObject();
        FSoul Soul;
        for(const auto& Pair:Case->GetObjectField(TEXT("axesQ"))->Values)
            for(int A=0;A<SoulAxes;A++)if(!FCString::Strcmp(*Pair.Key,AxisNames[A]))Soul.Q[A]=int16(Pair.Value->AsNumber());
        TArray<FSoulChoice> Choices;
        for(const auto& O:Case->GetArrayField(TEXT("options"))){
            const auto Option=O->AsObject();
            Choices.Add({Policy.Find(Option->GetStringField(TEXT("id"))),int(Option->GetNumberField(TEXT("worthQ")))});
        }
        FString StandingId;
        const int Standing=Case->TryGetStringField(TEXT("standingId"),StandingId)?Policy.Find(StandingId):INDEX_NONE;
        const auto Expected=Case->GetObjectField(TEXT("expected"));
        bool Same=true;
        for(int Pass=0;Pass<2;Pass++){
            if(Pass)Algo::Reverse(Choices);
            const auto V=Policy.Evaluate(Soul,Choices,Standing);
            const TSharedPtr<FJsonObject>*Pick=nullptr,*Runner=nullptr;
            const bool HasPick=Expected->TryGetObjectField(TEXT("pick"),Pick),HasRunner=Expected->TryGetObjectField(TEXT("runnerUp"),Runner);
            Same&=V.HasPick==HasPick&&V.HasRunnerUp==HasRunner&&(!HasPick||SameScore(Policy,V.Pick,*Pick))&&
                (!HasRunner||(SameScore(Policy,V.RunnerUp,*Runner)&&V.Margin==int(Expected->GetNumberField(TEXT("marginQ")))))&&
                Expected->GetStringField(TEXT("reason"))==ReasonName(V.Reason);
            const auto& Blocked=Expected->GetArrayField(TEXT("blockedByOrder"));
            Same&=Blocked.Num()==V.Blocked.Num();
            for(int I=0;Same&&I<Blocked.Num();I++)Same&=Policy.Options[V.Blocked[I]].Id==Blocked[I]->AsString();
        }
        if(!Same)AddError(FString::Printf(TEXT("SoulSketcher case %s differs"),*Case->GetStringField(TEXT("id"))));
        Matched+=Same;
    }
    UE_LOG(LogTemp,Display,TEXT("Folk parity cases=%d matched=%d weights bold=%d law=%d good=%d margin=%d"),
        Cases->Num(),Matched,Policy.Weights[int(ESoulAxis::Bold)],Policy.Weights[int(ESoulAxis::Law)],Policy.Weights[int(ESoulAxis::Good)],Policy.CommitmentMargin);
    if(!TestEqual(TEXT("Every SoulSketcher case matches"),Matched,Cases->Num()))return false;
    // The elk scorer is the same function: case solo-cautious-stalks as an elk soul.
    TestEqual(TEXT("Elk soul uses the shared scorer"),FDaySoul{-850,850,0}.Score(680,-400,0,0),735);
    const auto& Rules=FFolkRules::Shared();
    if(!TestTrue(TEXT("Folk catalogue and products load"),Rules.Valid))return false;

    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!World)return false;
    auto& P=*World;
    P.Director=true;
    if(!P.InSystem)P.OpenSystem();
    auto SavedRanges=MoveTemp(P.Ranges);
    ON_SCOPE_EXIT{P.OpenSystem();P.Ranges=MoveTemp(SavedRanges);};
    P.SetDay(0.,true);P.CloseSystem(2);
    UE_LOG(LogTemp,Display,TEXT("Folk machine cpu=\"%s\" cores=%d build=%s"),*FPlatformMisc::GetCPUBrand().TrimStartAndEnd(),
        FPlatformMisc::NumberOfCoresIncludingHyperthreads(),LexToString(FApp::GetBuildConfiguration()));

    // b. One local year for 40 villages of 250 on Haven, checked every month.
    FFolkMap Map;
    const int Sites=Map.Found(P,40,250);
    if(!TestTrue(TEXT("Haven has habitable village sites"),Sites>0&&Map.Living()==10000&&Map.Valid()))return false;
    const int Year=Map.DaysPerYear;
    UE_LOG(LogTemp,Display,TEXT("Folk founded world=%d sites=%d villages=%d living=%d local_day_earth_days=%.2f days_per_year=%d"),
        Map.World,Sites,Map.Villages.Num(),Map.Living(),Map.LocalDay,Year);
    const int Month=FMath::Max(1,Year/12);
    bool Steady=true;
    // The lab watches this year through the test hooks (it changes nothing; the determinism check below compares bytes).
    FFolkCohort Gate;
    FolkLabAttach(Map,Gate);
    for(int D=1;D<=Year;D++){
        FolkLabAdvance(Map,D,Gate);
        if(D%Month==0||D==Year)Steady&=Map.Valid();
    }
    FolkLabClose(Map,Gate);
    FolkLabLog(TEXT("gate"),Gate);
    // Generous guards for the folk-lives slice: food within reach is gathered.
    const int NotGathered=Gate.Starve[int(EStarveCase::NotGathered)];
    TestTrue(TEXT("Almost nobody starves beside standing forage"),NotGathered<=20); // of 10,000 in the founding year; 1,272 starved in five years before this slice
    const auto Census=Count(Map);
    const auto& S=Map.Stats;
    UE_LOG(LogTemp,Display,TEXT("Folk year living=%d births=%d starved=%d exposure=%d age=%d mishap=%d decisions=%lld offers=%lld discoveries=%lld lessons=%lld courtships=%lld shares=%lld keeps=%lld finds=%lld studies=%d heads=%d"),
        Census.Living,Census.Births,Census.Deaths[0],Census.Deaths[1],Census.Deaths[2],Census.Deaths[3],S.Decisions,S.Offers,
        S.Discoveries,S.Lessons,S.Courtships,S.Shares,S.Keeps,S.Finds,Census.Studies,Census.Heads);
    for(int O=0;O<Rules.Act.Num();O++){
        const int64 Total=S.Chosen[O*3]+S.Chosen[O*3+1]+S.Chosen[O*3+2];
        if(Total)UE_LOG(LogTemp,Display,TEXT("Folk choice option=%s chosen=%lld lead=%s low=%lld middle=%lld high=%lld"),
            *Rules.Policy.Options[O].Id,Total,AxisNames[Rules.Lead[O]],S.Chosen[O*3],S.Chosen[O*3+1],S.Chosen[O*3+2]);
    }
    for(int R=0;R<Rules.Products.Num();R++)
        UE_LOG(LogTemp,Display,TEXT("Folk made product=%s count=%lld"),Matter::Studies[Rules.Products[R].Study]->Product,S.Made[R]);
    TestTrue(TEXT("Bookkeeping holds every month"),Steady);
    TestTrue(TEXT("Births, discoveries and teaching happen"),Census.Births>0&&S.Discoveries>0&&S.Lessons>0);
    const auto Reference=Bytes(Map);

    // c. Determinism: a second run from the same seed.
    {
        FFolkMap Again;
        Again.Found(P,40,250);
        Again.Advance(Year);
        TestTrue(TEXT("Same seed gives identical bytes"),Bytes(Again)==Reference);
    }
    // d. Save mid-year, restore into a fresh map, continue both to the year's end.
    {
        FFolkMap Before;
        Before.Found(P,40,250);
        Before.Advance(Year/2);
        Before.File=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString()/TEXT("Folk.bin");
        const bool Saved=Before.Save();
        FFolkMap After;
        After.File=Before.File;
        const bool Restored=Saved&&After.Restore();
        TestTrue(TEXT("Save and restore folk"),Restored&&Bytes(After)==Bytes(Before));
        Before.Advance(Year);After.Advance(Year);
        TestTrue(TEXT("Restored timeline matches uninterrupted folk"),Restored&&Bytes(After)==Bytes(Before)&&Bytes(After)==Reference);
        UE_LOG(LogTemp,Display,TEXT("Folk save file=%s bytes=%lld"),*Before.File,IFileManager::Get().FileSize(*Before.File));
    }
    // e. Each child born this year carries the parents' mean inborn soul within the mutation bound.
    {
        int Checked=0,Outside=0;
        for(const auto& V:Map.Villages){
            TMap<int,const FFolk*> ById;
            for(const auto& F:V.Folk)if(F.Alive())ById.Add(F.Life.Id,&F);
            for(const auto& F:V.Folk){
                if(!F.Alive()||F.Life.Born<=0)continue;
                const FFolk*const* Mother=ById.Find(F.Life.Parent);
                const FFolk*const* Father=ById.Find(F.Father);
                if(!Mother||!Father)continue;
                ++Checked;
                for(int A=0;A<SoulAxes;A++){
                    // Inheritance reads the inborn souls (what life did to the parents is not inherited; upbringing moves the current soul).
                    const int Mean=((*Mother)->Born.Q[A]+(*Father)->Born.Q[A])/2;
                    Outside+=FMath::Abs(F.Born.Q[A]-Mean)>FolkLaw.MutationQ;
                }
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk inheritance children=%d axes_outside=%d bound=%d"),Checked,Outside,FolkLaw.MutationQ);
        TestTrue(TEXT("Children inherit the parents' mean soul"),Checked>0&&Outside==0);
    }
    // f. Souls decide: blank souls change the history, and kind souls share more.
    {
        FFolkMap Blank;
        Blank.Found(P,40,250);
        for(auto& V:Blank.Villages)for(auto& F:V.Folk)F.Soul=F.Born=FSoul{};
        Blank.Advance(Year);
        const auto C=Count(Blank);
        UE_LOG(LogTemp,Display,TEXT("Folk blank_souls living=%d births=%d decisions=%lld shares=%lld keeps=%lld lessons=%lld"),
            C.Living,C.Births,Blank.Stats.Decisions,Blank.Stats.Shares,Blank.Stats.Keeps,Blank.Stats.Lessons);
        TestTrue(TEXT("Blank souls give a different history"),Bytes(Blank)!=Reference);
        const int Share=Rules.Policy.Find(TEXT("share-food")),Keep=Rules.Policy.Find(TEXT("keep-food"));
        const int Good=int(ESoulAxis::Good);
        if(!TestTrue(TEXT("Sharing is tagged good"),Rules.Lead[Share]==Good&&Rules.Lead[Keep]==Good))return false;
        for(int B=0;B<3;B++){
            const double Shared=S.Chosen[Share*3+B],Kept=S.Chosen[Keep*3+B];
            UE_LOG(LogTemp,Display,TEXT("Folk sharing good_third=%d shared=%.0f kept=%.0f rate=%.3f"),B,Shared,Kept,Shared/FMath::Max(1.,Shared+Kept));
        }
        // Food now moves mostly by asking: kind souls answer a hungry neighbour with food, hard ones refuse.
        const int Give=Rules.Policy.Find(TEXT("give-food")),Refuse=Rules.Policy.Find(TEXT("refuse-food"));
        UE_LOG(LogTemp,Display,TEXT("Folk asked give_picked=%lld refuse_picked=%lld give_lean=%.2f refuse_lean=%.2f"),
            Gate.Picked[Give],Gate.Picked[Refuse],Gate.Lean(Give),Gate.Lean(Refuse));
        TestTrue(TEXT("Souls that match giving give more often when asked"),Gate.Lean(Give)>1.5&&Gate.Lean(Refuse)>1.5);
        // Everyday choices lean to matching souls (lean on contested decisions: a lone option is no choice).
        int Measured=0,Leaning=0;
        for(const auto& Offer:Rules.Policy.Situations[Rules.Day].Options){
            const double L=Gate.Lean(Offer.Option,true);
            if(L<0)continue;
            Measured++;Leaning+=L>1.1;
            UE_LOG(LogTemp,Display,TEXT("Folk lean option=%s contested_lean=%.3f"),*Rules.Policy.Options[Offer.Option].Id,L);
        }
        TestTrue(TEXT("Most everyday options lean to the souls they match"),Measured>0&&Leaning*4>=Measured*3);
    }
    // g. Knowledge lives in heads.
    {
        FFolkMap Heads;
        Heads.Found(P,40,250);
        Heads.Advance(Year);
        // A village that can make a product whose study is also known somewhere else.
        auto KnownElsewhere=[&](int Here,int Study){
            for(int W=0;W<Heads.Villages.Num();W++)if(W!=Here)
                for(const auto& F:Heads.Villages[W].Folk)if(F.Alive()&&(F.Known>>Study&1))return true;
            return false;
        };
        // Prefer the rarest such knowledge, so adults who do not know it remain to learn it.
        const int Grown=FMath::RoundToInt(FolkLaw.AdultYears*Year);
        int Village=INDEX_NONE,Row=INDEX_NONE,Fewest=MAX_int32;
        for(int V=0;V<Heads.Villages.Num();V++)
            for(int R=0;R<Rules.Products.Num();R++){
                const int Study=Rules.Products[R].Study;
                int Knowers=0,Others=0;
                for(const auto& F:Heads.Villages[V].Folk)if(F.Alive()){
                    if(F.Known>>Study&1)++Knowers;
                    else Others+=Heads.Day-F.Life.Born>=Grown;
                }
                if(Others&&Knowers<Fewest&&Heads.CanMake(Heads.Villages[V],R)&&KnownElsewhere(V,Study)){Village=V;Row=R;Fewest=Knowers;}
            }
        if(!TestTrue(TEXT("A village can make a product"),Village>=0))return false;
        auto& V=Heads.Villages[Village];
        const int Study=Rules.Products[Row].Study;
        int Removed=0;
        for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive()&&(V.Folk[I].Known>>Study&1)){Heads.Remove(V,I,EDeath::Taken);++Removed;}
        const bool Lost=!Heads.CanMake(V,Row);
        // The knowledge returns only through a head: a knower from another village teaches one adult here.
        const FFolk* Teacher=nullptr;
        for(const auto& W:Heads.Villages)if(&W!=&V)for(const auto& F:W.Folk)if(!Teacher&&F.Alive()&&(F.Known>>Study&1))Teacher=&F;
        FFolk* Learner=nullptr;
        for(auto& F:V.Folk)if(!Learner&&F.Alive()&&Heads.Day-F.Life.Born>=Grown)Learner=&F;
        const bool Taught=Teacher&&Learner&&(Teacher->Known>>Study&1)&&FFolkMap::Learn(*Learner,Study);
        UE_LOG(LogTemp,Display,TEXT("Folk heads village=%d product=%s knowers_removed=%d lost=%d taught_back=%d can_make=%d"),
            Village,Matter::Studies[Study]->Product,Removed,Lost,Taught,Heads.CanMake(V,Row));
        TestTrue(TEXT("Removing every knower loses the product; teaching restores it"),Removed>0&&Lost&&Taught&&Heads.CanMake(V,Row)&&Heads.Valid());
    }
    // h. Cost of one local year at three sizes. Founding is outside the timing. Every wall-clock guard takes
    // the best of three runs (robust to a busy machine) and logs all three.
    const double Ceiling=600;
    for(int Villages:{4,40,400}){
        FFolkMap Fresh;
        const int Found=Fresh.Found(P,Villages,250);
        const int Start=Fresh.Living();
        FFolkMap Run;
        double Seconds=1e9;
        for(int Try=0;Try<3;Try++){
            Run=Fresh;
            const double T0=FPlatformTime::Seconds();
            Run.Advance(Year);
            const double Took=FPlatformTime::Seconds()-T0;
            Seconds=FMath::Min(Seconds,Took);
            UE_LOG(LogTemp,Display,TEXT("Folk cost try=%d folk=%d ms_per_day=%.4f"),Try+1,Start,Took*1000./Year);
        }
        const double PersonDays=double(Start+Run.Living())*.5*Year;
        UE_LOG(LogTemp,Display,TEXT("Folk cost folk=%d villages=%d distinct_sites=%d reused=%d days=%d seconds=%.4f ms_per_day=%.4f us_per_person_day=%.4f decisions_per_person_year=%.2f sizeof_folk=%d bytes_per_person=%.1f living_end=%d"),
            Start,Villages,Found,Villages-FMath::Min(Found,Villages),Year,Seconds,Seconds*1000./Year,Seconds*1.e6/PersonDays,
            Run.Stats.Decisions/(PersonDays/Year),int(sizeof(FFolk)),double(Footprint(Run))/FMath::Max(1,Run.Living()),Run.Living());
        TestTrue(TEXT("Cost run finishes"),Seconds<Ceiling&&Run.Valid());
        // Guard: one local day at 10,000 stays under twice the 1.5 ms measured before the folk-lives slice.
        if(Villages==40)TestTrue(TEXT("A day at 10,000 folk costs under the day budget (best of three)"),Seconds*1000./Year<FolkLaw.DayBudgetMs);
    }
    // Twenty local years at 10,000. The yearly census is logged on the first run; the guard takes the best
    // of three timed runs, which advance without the census.
    {
        FFolkMap Fresh;
        Fresh.Found(P,40,250);
        FFolkMap Long=Fresh;
        bool Ok=true;
        for(int Y=1;Y<=20;Y++){
            Long.Advance(Y*Year);
            Ok&=Long.Valid();
            const auto C=Count(Long);
            UE_LOG(LogTemp,Display,TEXT("Folk long year=%d living=%d births=%d starved=%d exposure=%d age=%d mishap=%d studies=%d heads=%d lessons=%lld discoveries=%lld made=%lld"),
                Y,C.Living,C.Births,C.Deaths[0],C.Deaths[1],C.Deaths[2],C.Deaths[3],C.Studies,C.Heads,Long.Stats.Lessons,Long.Stats.Discoveries,
                [&]{int64 N=0;for(int64 M:Long.Stats.Made)N+=M;return N;}());
        }
        double Seconds=1e9;
        for(int Try=0;Try<3;Try++){
            FFolkMap Timed=Fresh;
            const double T0=FPlatformTime::Seconds();
            Timed.Advance(20*Year);
            const double Took=FPlatformTime::Seconds()-T0;
            Seconds=FMath::Min(Seconds,Took);
            UE_LOG(LogTemp,Display,TEXT("Folk long try=%d seconds=%.3f ms_per_day=%.4f"),Try+1,Took,Took*1000./(20*Year));
        }
        UE_LOG(LogTemp,Display,TEXT("Folk long seconds=%.3f ms_per_day=%.4f"),Seconds,Seconds*1000./(20*Year));
        TestTrue(TEXT("Twenty years stay valid"),Ok&&Seconds<Ceiling);
    }
    return true;
}
#endif
