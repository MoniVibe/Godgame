#include "FolkLab.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/CommandLine.h"
#include "HAL/PlatformTime.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

namespace Biosphere
{
namespace
{
const TCHAR* CaseNames[]={TEXT("famine"),TEXT("orphan"),TEXT("not_gathered"),TEXT("foraging_short"),TEXT("household_empty"),TEXT("scarce")};
static_assert(UE_ARRAY_COUNT(CaseNames)==int(EStarveCase::Count));
const TCHAR* DeathNames[]={TEXT("starved"),TEXT("exposure"),TEXT("age"),TEXT("mishap"),TEXT("taken"),TEXT("injury"),TEXT("wear"),TEXT("sickness")};
static_assert(UE_ARRAY_COUNT(DeathNames)==int(EDeath::Count));
const TCHAR* BandNames[]={TEXT("under6"),TEXT("6to13"),TEXT("14to44"),TEXT("45up")};
const TCHAR* Id(int Option){
    const auto& R=FFolkRules::Shared();
    return R.Policy.Options.IsValidIndex(Option)?*R.Policy.Options[Option].Id:TEXT("none");
}
int Find(const TCHAR* Name){return FFolkRules::Shared().Policy.Find(Name);}
TArray<uint8> Bytes(FFolkMap& Map){TArray<uint8> Out;FMemoryWriter W(Out);Map.Write(W);return Out;}
}
const FFolkRules& FolkLabRules()
{
    FString Folder=TEXT("Souls");
    FParse::Value(FCommandLine::Get(),TEXT("FolkData="),Folder);
    return FFolkRules::From(Folder);
}
int FolkSituationOf(int Option)
{
    const auto& R=FFolkRules::Shared();
    for(int S=FMath::Max(0,FMath::Min(R.Day,R.Surplus));S<R.Policy.Situations.Num();S++)
        for(const auto& C:R.Policy.Situations[S].Options)if(C.Option==Option)return S;
    return INDEX_NONE;
}
void FFolkCohort::Add(const FFolkCohort& O)
{
    Days=FMath::Max(Days,O.Days);Founded+=O.Founded;Living+=O.Living;Births+=O.Births;Studies=FMath::Max(Studies,O.Studies);Heads+=O.Heads;
    Made+=O.Made;Asks+=O.Asks;Gifts+=O.Gifts;Refusals+=O.Refusals;TakenIn+=O.TakenIn;PersonYears+=O.PersonYears;MsPerDay+=O.MsPerDay;StarveKin+=O.StarveKin;StarveStocked+=O.StarveStocked;StarveHolding+=O.StarveHolding;
    for(int I=0;I<int(EDeath::Count);I++)Deaths[I]+=O.Deaths[I];
    for(int I=0;I<int(EStarveCase::Count);I++)Starve[I]+=O.Starve[I];
    for(int I=0;I<4;I++)StarveAge[I]+=O.StarveAge[I];
    auto Sum=[](auto& A,const auto& B){if(A.Num()<B.Num())A.SetNumZeroed(B.Num());for(int I=0;I<B.Num();I++)A[I]+=B[I];};
    Sum(Decisions,O.Decisions);Sum(Picked,O.Picked);Sum(StarvePick,O.StarvePick);Sum(StarveRunner,O.StarveRunner);
    Sum(Offered,O.Offered);Sum(Chosen,O.Chosen);Sum(Contested,O.Contested);Sum(ContestedChosen,O.ContestedChosen);Sum(Only,O.Only);
}
double FFolkCohort::Lean(int Option,bool OnlyContested,double* Rates) const
{
    if((Option+1)*Bins>Offered.Num())return -1;
    const int64* Off=&(OnlyContested?Contested:Offered)[Option*Bins];const int64* Ch=&(OnlyContested?ContestedChosen:Chosen)[Option*Bins];
    double Total=0;
    for(int B=0;B<Bins;B++)Total+=Off[B];
    if(Total<300)return -1;
    // Thirds by offer count; a bin split by a boundary contributes in proportion.
    auto Rate=[&](bool Top){
        double Left=Total/3,O=0,C=0;
        for(int K=0;K<Bins&&Left>0;K++){
            const int B=Top?Bins-1-K:K;
            if(!Off[B])continue;
            const double Take=FMath::Min<double>(Off[B],Left);
            O+=Take;C+=Ch[B]*Take/Off[B];Left-=Take;
        }
        return C/FMath::Max(1.,O);
    };
    const double Low=Rate(false),High=Rate(true);
    if(Rates){Rates[0]=Low;Rates[1]=High;double M=0;for(int B=0;B<Bins;B++)M+=Off[B]*(B-Span);Rates[2]=M/Total;}
    return Low>0?High/Low:High>0?99.:-1.;
}
double FFolkCohort::Share(int Option) const
{
    const int S=FolkSituationOf(Option);
    return S>=0&&Decisions.IsValidIndex(S)&&Decisions[S]&&Picked.IsValidIndex(Option)?double(Picked[Option])/Decisions[S]:0.;
}
void FolkLabAttach(FFolkMap& Map,FFolkCohort& C)
{
    const auto& R=Map.Catalogue();
    const int Options=R.Policy.Options.Num();
    C.Decisions.SetNumZeroed(R.Policy.Situations.Num());C.Picked.SetNumZeroed(Options);
    C.StarvePick.SetNumZeroed(Options+1);C.StarveRunner.SetNumZeroed(Options+1);
    C.Offered.SetNumZeroed(Options*FFolkCohort::Bins);C.Chosen.SetNumZeroed(Options*FFolkCohort::Bins);
    C.Contested.SetNumZeroed(Options*FFolkCohort::Bins);C.ContestedChosen.SetNumZeroed(Options*FFolkCohort::Bins);C.Only.SetNumZeroed(Options);
    C.Villages.SetNum(Map.Villages.Num());
    C.Founded=Map.Living();
    for(int I=0;I<Map.Villages.Num();I++){
        auto& Out=C.Villages[I];
        int N=0;
        for(const auto& F:Map.Villages[I].Folk)if(F.Alive()){Out.Good+=F.Soul[ESoulAxis::Good];Out.Bold+=F.Soul[ESoulAxis::Bold];++N;}
        Out.Good/=FMath::Max(1,N);Out.Bold/=FMath::Max(1,N);
    }
    const int Share=Find(TEXT("share-food")),Keep=Find(TEXT("keep-food")),Give=Find(TEXT("give-food")),Refuse=Find(TEXT("refuse-food")),
        Take=Find(TEXT("take-in")),Leave=Find(TEXT("leave-be")),Explore=Find(TEXT("explore"));
    Map.Audit=[&Map,&C,Share,Keep,Give,Refuse,Take,Leave,Explore](const FSettlement& V,const FFolk& F,TConstArrayView<FSoulChoice> Choices,int,int Situation){
        if(Situation<0)return; // a reply to someone's offer is that offer's business
        // Read now, tallied in the ordered part (FFolkMap::Later): villages live at the same time.
        TArray<FSoulChoice,TInlineAllocator<16>> Seen(Choices);
        const FSoul Soul=F.Soul;const uint8 Pick=F.Pick;const int Village=int(&V-Map.Villages.GetData());
        Map.Later(V,[&C,Share,Keep,Give,Refuse,Take,Leave,Explore,Seen=MoveTemp(Seen),Soul,Pick,Village,Situation]{
            const auto& P=FFolkRules::Shared().Policy;
            C.Decisions[Situation]++;
            for(const auto& Choice:Seen){
                const int Bin=FMath::Clamp(P.Match(Soul,P.Options[Choice.Option].Tags)+FFolkCohort::Span,0,FFolkCohort::Bins-1);
                C.Offered[Choice.Option*FFolkCohort::Bins+Bin]++;if(Seen.Num()>1)C.Contested[Choice.Option*FFolkCohort::Bins+Bin]++;
                if(Pick==Choice.Option){C.Chosen[Choice.Option*FFolkCohort::Bins+Bin]++;if(Seen.Num()>1)C.ContestedChosen[Choice.Option*FFolkCohort::Bins+Bin]++;}
                if(Seen.Num()==1)C.Only[Choice.Option]++;
            }
            if(Pick==255)return;
            C.Picked[Pick]++;
            auto& W=C.Villages[Village];
            const int K=Pick;
            W.Shares+=K==Share;W.Keeps+=K==Keep;W.Given+=K==Give;W.Refused+=K==Refuse;W.TakenIn+=K==Take;W.Left+=K==Leave;W.Explores+=K==Explore;
        });
    };
    const int Forage=R.OptionOf[int(EFolkAct::Forage)];
    Map.Dying=[&Map,&C,Forage,Options](const FSettlement& V,int Slot,EDeath Cause){
        if(Cause!=EDeath::Starved)return;
        const auto& L=FolkLaw;const auto& Lab=FolkLabLaw;
        const auto& F=V.Folk[Slot];
        const bool Grown=Map.Adult(F);
        const double Years=double(Map.Age(F))/Map.DaysPerYear;
        const int AgeBand=Years<6?0:Years<L.AdultYears?1:Years<45?2:3;
        // Who answers for this person's food: the person if grown, otherwise each living parent.
        const FFolk* Providers[3];int N=0;
        double Household=F.Food;
        bool Kin=false;
        const int16 Parents[]={F.Mother,F.Sire,F.Kept};const int32 Ids[]={F.Life.Parent,F.Father,F.Keeper};
        for(int K=0;K<3;K++)if(Ids[K]&&FFolkMap::Linked(V,Parents[K],Ids[K])){
            const auto& P=V.Folk[Parents[K]];
            Kin=true;Household+=P.Food;
            if(!Grown)Providers[N++]=&P;
        }
        if(V.Folk.IsValidIndex(F.Partner)&&V.Folk[F.Partner].Alive()&&V.Folk[F.Partner].Partner==Slot){Kin=true;Household+=V.Folk[F.Partner].Food;}
        if(Grown)Providers[N++]=&F;
        double Pantries=0;
        for(const auto& O:V.Folk)if(O.Alive())Pantries+=O.Food;
        const double Reach=V.ForageCap>0?FMath::Clamp(V.Forage/(V.ForageCap*L.DepletionCover),0.,1.):0.;
        const double Stores=V.Granary+Pantries,PerHead=V.Living*L.RationUnits;
        const bool Stocked=Stores-Household>=PerHead,Holding=F.Food>=L.RationUnits;
        bool Gathering=false;
        for(int K=0;K<N;K++)Gathering|=Providers[K]->Pick==Forage;
        const EStarveCase Case=Reach<Lab.FamineReach&&Stores<PerHead?EStarveCase::Famine:
            !Grown&&!N?EStarveCase::Orphan:
            Reach>=Lab.ReachableReach?(Gathering?EStarveCase::ForagingShort:EStarveCase::NotGathered):
            Stores-Household>=PerHead?EStarveCase::HouseholdEmpty:EStarveCase::Scarce;
        uint8 Picks[3],Runners[3];
        FString Receipts;
        for(int K=0;K<N;K++){
            Picks[K]=Providers[K]->Pick;Runners[K]=Providers[K]->Runner;
            Receipts+=FString::Printf(TEXT(" %s>%s"),Id(Providers[K]->Pick),Id(Providers[K]->Runner));
        }
        FString Record=FString::Printf(TEXT("day=%d village=%d age_years=%.1f own_pick=%s own_wait=%d kin=%d own_food=%.2f household_food=%.2f forage_cover=%.3f reach=%.3f granary=%.1f pantries=%.1f living=%d case=%s receipts=%s"),
            Map.Day,int(&V-Map.Villages.GetData()),Years,Id(F.Pick),F.Wait,Kin,F.Food,Household,V.ForageCap>0?V.Forage/V.ForageCap:0.,Reach,V.Granary,Pantries,V.Living,
            CaseNames[int(Case)],Receipts.IsEmpty()?TEXT(" none"):*Receipts);
        // Read now, tallied in the ordered part (FFolkMap::Later): villages live at the same time.
        Map.Later(V,[&C,Options,AgeBand,Kin,Stocked,Holding,Case,N,Picks,Runners,Record=MoveTemp(Record)]() mutable{
            C.StarveAge[AgeBand]++;
            C.StarveKin+=Kin;
            C.StarveStocked+=Stocked;C.StarveHolding+=Holding;
            C.Starve[int(Case)]++;
            if(!N){C.StarvePick[Options]++;C.StarveRunner[Options]++;}
            for(int K=0;K<N;K++){C.StarvePick[Picks[K]<Options?Picks[K]:Options]++;C.StarveRunner[Runners[K]<Options?Runners[K]:Options]++;}
            if(C.Kept[int(Case)]++<FolkLabLaw.Records)C.Records.Add(MoveTemp(Record));
        });
    };
}
void FolkLabAdvance(FFolkMap& Map,int Goal,FFolkCohort& C)
{
    while(Map.Day<Goal){
        Map.Advance(Map.Day+1);
        for(int I=0;I<Map.Villages.Num();I++){
            const double PY=double(Map.Villages[I].Living)/Map.DaysPerYear;
            C.Villages[I].PersonYears+=PY;C.PersonYears+=PY;
            if(!C.Villages[I].Explored&&Map.Villages[I].Found>=FFolkLaw::NearbySources)C.Villages[I].Explored=Map.Day;
        }
    }
    C.Days=Map.Day;
}
void FolkLabClose(FFolkMap& Map,FFolkCohort& C)
{
    Map.Audit=nullptr;Map.Dying=nullptr;
    uint32 Any=0;
    C.Living=Map.Living();C.Births=0;C.Heads=0;
    for(int I=0;I<Map.Villages.Num();I++){
        const auto& V=Map.Villages[I];
        C.Births+=V.Births;
        for(int D=0;D<int(EDeath::Count);D++)C.Deaths[D]+=V.Deaths[D];
        C.Villages[I].Starved=V.Deaths[int(EDeath::Starved)];
        for(int J=0;J<V.Found&&J<FFolkLaw::NearbySources;J++)C.Villages[I].Finds+=V.Sources[J]!=255;
        for(const auto& F:V.Folk)if(F.Alive()){Any|=F.Known;C.Heads+=FMath::CountBits(F.Known);}
    }
    C.Studies=FMath::CountBits(Any);
    for(int64 M:Map.Stats.Made)C.Made+=M;C.Asks=Map.Stats.Asks;C.Gifts=Map.Stats.Gifts;C.Refusals=Map.Stats.Refusals;C.TakenIn=Map.Stats.TakenIn;
}
void FolkLabLog(const FString& Label,const FFolkCohort& C)
{
    const auto& R=FFolkRules::Shared();
    const double KPY=FMath::Max(1e-9,C.PersonYears/1000.);
    int Starved=0;for(int S:C.Starve)Starved+=S;
    // Every cause but taken (a test's removal): counts, then per 1,000 person-years.
    FString Counts,PerKpy;
    int All=0;
    for(int D=0;D<int(EDeath::Count);D++){
        if(D==int(EDeath::Taken))continue;
        Counts+=FString::Printf(TEXT(" %s=%d"),DeathNames[D],C.Deaths[D]);PerKpy+=FString::Printf(TEXT(" %s=%.1f"),DeathNames[D],C.Deaths[D]/KPY);All+=C.Deaths[D];
    }
    UE_LOG(LogTemp,Display,TEXT("Folk lab %s days=%d founded=%d living=%d births=%d person_years=%.0f%s per_kpy%s all=%.1f studies=%d heads=%d made=%lld asks=%lld gifts=%lld refusals=%lld taken_in=%lld ms_per_day=%.3f"),
        *Label,C.Days,C.Founded,C.Living,C.Births,C.PersonYears,*Counts,*PerKpy,All/KPY,
        C.Studies,C.Heads,C.Made,C.Asks,C.Gifts,C.Refusals,C.TakenIn,C.MsPerDay);
    for(int K=0;K<int(EStarveCase::Count);K++)
        UE_LOG(LogTemp,Display,TEXT("Folk lab %s starve case=%s count=%d share=%.3f per_kpy=%.1f"),*Label,CaseNames[K],C.Starve[K],
            double(C.Starve[K])/FMath::Max(1,Starved),C.Starve[K]/KPY);
    UE_LOG(LogTemp,Display,TEXT("Folk lab %s starve ages %s=%d %s=%d %s=%d %s=%d with_kin=%d village_held_food_elsewhere=%d died_holding_a_ration=%d"),*Label,BandNames[0],C.StarveAge[0],
        BandNames[1],C.StarveAge[1],BandNames[2],C.StarveAge[2],BandNames[3],C.StarveAge[3],C.StarveKin,C.StarveStocked,C.StarveHolding);
    for(int O=0;O<C.StarvePick.Num();O++)if(C.StarvePick[O]||C.StarveRunner[O])
        UE_LOG(LogTemp,Display,TEXT("Folk lab %s starve receipt option=%s as_pick=%d as_runner_up=%d"),*Label,Id(O),C.StarvePick[O],C.StarveRunner[O]);
    for(const auto& Line:C.Records)UE_LOG(LogTemp,Display,TEXT("Folk lab %s starve record %s"),*Label,*Line);
    for(int O=0;O<R.Policy.Options.Num();O++){
        const int S=FolkSituationOf(O);
        if(S<0)continue;
        double Rates[3]{};C.Lean(O,false,Rates);
        int64 Offers=0;for(int B=0;B<FFolkCohort::Bins&&(O+1)*FFolkCohort::Bins<=C.Offered.Num();B++)Offers+=C.Offered[O*FFolkCohort::Bins+B];
        UE_LOG(LogTemp,Display,TEXT("Folk lab %s option=%s situation=%s offered=%lld only_option=%lld picked=%lld pick_rate=%.3f share=%.4f lean=%.3f contested_lean=%.3f low_third_rate=%.3f high_third_rate=%.3f mean_match=%.1f"),*Label,Id(O),*R.Policy.Situations[S].Id,Offers,C.Only.IsValidIndex(O)?C.Only[O]:0,
            C.Picked.IsValidIndex(O)?C.Picked[O]:0,double(C.Picked.IsValidIndex(O)?C.Picked[O]:0)/FMath::Max<int64>(1,Offers),C.Share(O),C.Lean(O),C.Lean(O,true),Rates[0],Rates[1],Rates[2]);
    }
}
void FolkLabVillages(const FString& Label,const TArray<const FFolkCohort*>& Runs)
{
    struct FGroup {double PY=0,Explored=0;int Villages=0,Starved=0,Shares=0,Keeps=0,Given=0,Refused=0,TakenIn=0,Left=0,Explores=0,Finds=0;double Soul=0;};
    auto Pool=[&](bool ByGood,bool High){
        FGroup G;
        for(const auto* C:Runs){
            TArray<int> Order;
            for(int I=0;I<C->Villages.Num();I++)Order.Add(I);
            Order.Sort([&](int A,int B){const auto& X=C->Villages[A];const auto& Y=C->Villages[B];
                const double U=ByGood?X.Good:X.Bold,W=ByGood?Y.Good:Y.Bold;return High?U>W:U<W;});
            for(int K=0;K<FMath::Min(5,Order.Num());K++){
                const auto& V=C->Villages[Order[K]];
                G.PY+=V.PersonYears;G.Villages++;G.Starved+=V.Starved;G.Shares+=V.Shares;G.Keeps+=V.Keeps;G.Given+=V.Given;G.Refused+=V.Refused;
                G.TakenIn+=V.TakenIn;G.Left+=V.Left;G.Explores+=V.Explores;G.Finds+=V.Finds;G.Soul+=ByGood?V.Good:V.Bold;G.Explored+=V.Explored?V.Explored:C->Days+1;
            }
        }
        return G;
    };
    for(int Axis=0;Axis<2;Axis++)for(int High=1;High>=0;High--){
        const auto G=Pool(Axis==0,High!=0);
        const double KPY=FMath::Max(1e-9,G.PY/1000.);
        UE_LOG(LogTemp,Display,TEXT("Folk lab %s villages by=%s group=%s villages=%d mean_soul=%.0f person_years=%.0f per_kpy shares=%.1f keeps=%.1f given=%.1f refused=%.1f taken_in=%.1f left=%.1f starved=%.1f explores=%.1f finds_per_village=%.2f explored_by_day=%.1f give_rate=%.3f share_rate=%.3f take_rate=%.3f"),
            *Label,Axis?TEXT("bold"):TEXT("good"),High?TEXT("highest5"):TEXT("lowest5"),G.Villages,G.Soul/FMath::Max(1,G.Villages),G.PY,
            G.Shares/KPY,G.Keeps/KPY,G.Given/KPY,G.Refused/KPY,G.TakenIn/KPY,G.Left/KPY,G.Starved/KPY,G.Explores/KPY,double(G.Finds)/FMath::Max(1,G.Villages),G.Explored/FMath::Max(1,G.Villages),
            double(G.Given)/FMath::Max(1,G.Given+G.Refused),double(G.Shares)/FMath::Max(1,G.Shares+G.Keeps),double(G.TakenIn)/FMath::Max(1,G.TakenIn+G.Left));
    }
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkLivesCheck,"Godgame.Genesis.FolkLives",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkLivesCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    if(!FParse::Param(FCommandLine::Get(),TEXT("FolkLab"))){
        UE_LOG(LogTemp,Display,TEXT("Folk lab skipped: add -FolkLab to the command line to run the cohort lab"));
        return true;
    }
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
    // Tuning salts are 0, 1, 2; held-out salts 3 to 6 run only when named: -FolkLabSalts=3,4,5,6
    FString List=TEXT("0,1,2");
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabSalts="),List,false);
    int Years=5;
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabYears="),Years);
    TArray<FString> Parts;List.ParseIntoArray(Parts,TEXT(","));
    TArray<int> Salts;for(const auto& S:Parts)Salts.Add(FCString::Atoi(*S));
    const int Villages=40,Members=250;
    const auto& Rules=FolkLabRules();
    UE_LOG(LogTemp,Display,TEXT("Folk lab data=%s valid=%d kinds=%d error=\"%s\""),*Rules.Folder,Rules.Valid,Rules.Heredity.Kinds.Num(),*Rules.Error);
    if(!TestTrue(TEXT("Lab data folder loads"),Rules.Valid))return false;
    TArray<FFolkCohort> Runs;Runs.SetNum(Salts.Num());
    bool Ok=true;
    for(int K=0;K<Salts.Num();K++){
        auto& C=Runs[K];
        C.Salt=Salts[K];
        FFolkMap Map;
        Map.Found(P,Villages,Members,C.Salt,&Rules);
        const FFolkMap Fresh=Map;
        const int Days=Years*Map.DaysPerYear;
        FolkLabAttach(Map,C);
        FolkLabAdvance(Map,Days,C);
        FolkLabClose(Map,C);
        // The same history without hooks, timed: hooks watch and change nothing.
        FFolkMap Timed=Fresh;
        const double T0=FPlatformTime::Seconds();
        Timed.Advance(Days);
        C.MsPerDay=(FPlatformTime::Seconds()-T0)*1000./Days;
        const bool Same=Bytes(Timed)==Bytes(Map);
        // Every soul set to zero: what the same founding does without souls.
        FFolkMap Blank=Fresh;
        for(auto& V:Blank.Villages)for(auto& F:V.Folk)F.Soul=F.Born=FSoul{};
        Blank.Advance(Days);
        int BlankStarved=0;for(const auto& V:Blank.Villages)BlankStarved+=V.Deaths[int(EDeath::Starved)];
        UE_LOG(LogTemp,Display,TEXT("Folk lab salt=%d villages=%d members=%d years=%d hooks_inert=%d valid=%d blank_souls_living=%d blank_souls_starved=%d"),
            C.Salt,Villages,Members,Years,Same,Map.Valid(),Blank.Living(),BlankStarved);
        Ok&=Same&&Map.Valid();
        FolkLabLog(FString::Printf(TEXT("salt=%d"),C.Salt),C);
        FolkLabVillages(FString::Printf(TEXT("salt=%d"),C.Salt),{&C});
    }
    for(int Group=0;Group<2;Group++){
        FFolkCohort Sum;
        TArray<const FFolkCohort*> Members_;
        for(const auto& C:Runs)if((C.Salt>=3)==(Group==1)){Sum.Add(C);Members_.Add(&C);}
        if(Members_.IsEmpty())continue;
        Sum.MsPerDay/=Members_.Num();
        const FString Label=Group?TEXT("heldout"):TEXT("tuning");
        FolkLabLog(Label,Sum);
        FolkLabVillages(Label,Members_);
    }
    TestTrue(TEXT("Lab runs are valid and the hooks change nothing"),Ok);
    return true;
}
#endif
