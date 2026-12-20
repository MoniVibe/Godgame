#include "Folk.h"
#include "FolkLab.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

// Body gate (Godgame.Genesis.FolkBody) and its lab section behind -FolkLab.
namespace Biosphere
{
namespace
{
// Test setup numbers, test-only.
struct FBodyLabLaw
{
    double WoundSeverity=.6;   // b: a wound on one part, below any fatal or unable threshold
    double ForcedLow=.2;       // b: a capacity forced this low against full, read through Scale
    double ForcedBehaviour=.5; // b: every person's capacity this low for a year (above the unable thresholds)
    int SeedCases=5;           // e: sick people placed in one village
    int OutbreakDays=60;       // e, g: days watched after seeding
    double SeedShare=.15;      // g: share of every village made sick
    int UnablePerVillage=3;    // f: adults with a partner made unable per village (gate)
    int HeartPeople=40;        // h: people of each kind who lose a heart
    int CohortYears=5;         // lab cohort
    int UnableLabPerVillage=10; // f lab: adults per village made unable (with or without a partner)
    int UnableLabYears=1;       // f lab: years watched
};
inline constexpr FBodyLabLaw BodyLab{};
const TCHAR* RuleNames[]={TEXT("foraging"),TEXT("gathering"),TEXT("building"),TEXT("making"),TEXT("finding"),TEXT("tiredness"),TEXT("rations"),
    TEXT("learning"),TEXT("studying"),TEXT("teaching"),TEXT("courting"),TEXT("asking"),TEXT("conceiving")};
static_assert(UE_ARRAY_COUNT(RuleNames)==int(EBodyRule::Count));
const TCHAR* CauseNames[]={TEXT("starved"),TEXT("exposure"),TEXT("age"),TEXT("mishap"),TEXT("taken"),TEXT("injury"),TEXT("wear"),TEXT("sickness")};
static_assert(UE_ARRAY_COUNT(CauseNames)==int(EDeath::Count));
// The trait-rule record (FFolkStats::Rule) a body rule shows up in, and whether the record rises (+1) or falls (-1) with the factor.
constexpr EFolkScale RecordOf[]={EFolkScale::Yield,EFolkScale::Yield,EFolkScale::Yield,EFolkScale::Making,EFolkScale::Finding,EFolkScale::Tiredness,
    EFolkScale::Rations,EFolkScale::Count,EFolkScale::Learning,EFolkScale::Count,EFolkScale::Count,EFolkScale::Count,EFolkScale::Fertility};
constexpr int RecordSign[]={1,1,1,-1,1,-1,1,0,1,0,0,0,1};
TArray<uint8> Bytes(FFolkMap& Map){TArray<uint8> Out;FMemoryWriter W(Out);Map.Write(W);return Out;}
FFolkMark Mark(int Part,EMark Kind,double Severity,int Row=0)
{
    FFolkMark M;
    M.Part=uint8(Part);M.Kind=Kind;M.Severity=uint8(FMath::Clamp(FMath::RoundToInt(Severity*255),1,255));M.Row=uint8(Row);
    return M;
}
// The Nth healthy adult under 40 of a sex (-1 any) in a village.
int AdultOf(const FFolkMap& M,const FSettlement& V,int Sex,int Skip=0)
{
    for(int I=0;I<V.Folk.Num();I++){
        const auto& F=V.Folk[I];
        if(!F.Alive()||!M.Adult(F)||M.Age(F)>40*M.DaysPerYear||(Sex>=0&&F.Sex!=Sex)||(F.Flags&FFolk::BodyFlag))continue;
        if(Skip--<=0)return I;
    }
    return INDEX_NONE;
}
void Clear(FFolkMap& M,FSettlement& V,int32 Id){V.Marks.RemoveAll([Id](const FFolkMark& K){return K.Who==Id;});M.Rebuild();}
int FirstDayShare(const FIllness& S){return S.RiseDays>0?0:1;}
// A sickness placed on every part its row strikes, at its first day's share of the peak. True if it killed them.
bool Infect(FFolkMap& M,FSettlement& V,int Slot,int Row)
{
    const auto& S=M.Catalogue().Body.Illnesses[Row];
    const double First=S.RiseDays>0?S.Severity/S.RiseDays:S.Severity;
    for(uint32 B=S.Parts[M.Plan(V.Folk[Slot])];B;B&=B-1)
        if(M.Hurt(V,Slot,Mark(FMath::CountTrailingZeros(B),EMark::Sick,First,Row),EDeath::Sickness))return true;
    return false;
}
int SickWith(const FSettlement& V,int Row)
{
    int N=0;int32 Last=0;
    for(const auto& K:V.Marks)if(K.Kind==EMark::Sick&&K.Row==Row&&K.Who!=Last){Last=K.Who;N++;}
    return N;
}
int Passing(const FFolkAnatomy& A)
{
    int Best=INDEX_NONE;
    for(int R=0;R<A.Illnesses.Num();R++)if(A.Illnesses[R].Passes>0&&(Best<0||A.Illnesses[R].Passes>A.Illnesses[Best].Passes))Best=R;
    return Best;
}
double Recorded(const FFolkMap& M,EFolkScale S)
{
    double V=0;int64 N=0;
    for(int K=0;K<FFolkCaps::Kinds;K++){V+=M.Stats.Rule[int(S)][K];N+=M.Stats.Ran[int(S)][K];}
    return N?V/N:0.;
}
// Deaths by cause and, for body deaths, by the capacity and part that failed.
struct FDeathBook
{
    int Cause[int(EDeath::Count)]{};
    int Body=0,Named=0,NamedFatal=0;
    TMap<FString,int> Failed;
    void Add(const FFolkRules& R,const FSettlement& V,int FromDay=-1)
    {
        for(const auto& D:V.Dead){
            if(D.Died<=FromDay)continue;
            Cause[D.Cause]++;
            if(D.Cause!=uint8(EDeath::Injury)&&D.Cause!=uint8(EDeath::Wear)&&D.Cause!=uint8(EDeath::Sickness))continue;
            Body++;
            if(D.Failed==255||D.Part==255)continue;
            Named++;
            const auto& A=R.Body;
            const bool Fatal=A.Capacities.IsValidIndex(D.Failed)&&A.Capacities[D.Failed].Fatal;
            NamedFatal+=Fatal;
            const auto& Parts=A.Plans[R.Plan[D.Kind]].Parts;
            Failed.FindOrAdd(FString::Printf(TEXT("%s/%s/%s"),CauseNames[D.Cause],A.Capacities.IsValidIndex(D.Failed)?*A.Capacities[D.Failed].Id:TEXT("?"),
                Parts.IsValidIndex(D.Part)?*Parts[D.Part].Id:TEXT("?")))++;
        }
    }
    void Log(const FString& Label,double PersonYears) const
    {
        const double KPY=FMath::Max(1e-9,PersonYears/1000.);
        FString Line;int All=0;
        for(int C=0;C<int(EDeath::Count);C++)if(C!=int(EDeath::Taken)){Line+=FString::Printf(TEXT(" %s=%d (%.2f)"),CauseNames[C],Cause[C],Cause[C]/KPY);All+=Cause[C];}
        UE_LOG(LogTemp,Display,TEXT("Folk body %s deaths person_years=%.0f all=%d per_kpy=%.2f%s body_deaths=%d naming_capacity_and_part=%d naming_a_fatal_capacity=%d"),
            *Label,PersonYears,All,All/KPY,*Line,Body,Named,NamedFatal);
        TArray<TPair<FString,int>> Rows;
        for(const auto& P:Failed)Rows.Add({P.Key,P.Value});
        Rows.Sort([](const TPair<FString,int>& X,const TPair<FString,int>& Y){return X.Value!=Y.Value?X.Value>Y.Value:X.Key<Y.Key;});
        for(const auto& R:Rows)UE_LOG(LogTemp,Display,TEXT("Folk body %s failed cause/capacity/part=%s deaths=%d per_kpy=%.2f"),*Label,*R.Key,R.Value,R.Value/KPY);
    }
};
// Lab: one cohort with the unable, outbreaks and deaths watched.
struct FBodyCohort
{
    int Salt=0,Days=0,Living=0,Births=0,Founded=0;
    double PersonYears=0,MsPerDay=0;
    FDeathBook Deaths;
    int64 Injuries=0,Bleeds=0,Losses=0,Wears=0,Caught=0,Passed=0,Recovered=0;
    double HurtShare=0,SickShare=0,UnableShare=0; // mean daily share of the living
    struct FUnable {int Village=0,First=0,Days=0;uint8 Died=255;};
    TMap<int32,FUnable> Unable;
    TArray<double> Good; // village mean good of founders
    TArray<TArray<int>> Sick; // per village, sick with a passing illness per day
};
void RunCohort(FFolkMap& M,int Days,FBodyCohort& C)
{
    const auto& A=M.Catalogue().Body;
    const int Row=Passing(A);
    C.Founded=M.Living();
    C.Good.SetNumZeroed(M.Villages.Num());C.Sick.SetNum(M.Villages.Num());
    for(int I=0;I<M.Villages.Num();I++){
        int N=0;
        for(const auto& F:M.Villages[I].Folk)if(F.Alive()){C.Good[I]+=F.Soul[ESoulAxis::Good];N++;}
        C.Good[I]/=FMath::Max(1,N);
    }
    M.Dying=[&C](const FSettlement&,int Slot,EDeath Cause){(void)Slot;(void)Cause;};
    TMap<int32,int> VillageOf;
    double Hurt=0,Sick=0,Unable=0,Living=0;
    while(M.Day<Days){
        M.Advance(M.Day+1);
        for(int I=0;I<M.Villages.Num();I++){
            const auto& V=M.Villages[I];
            C.PersonYears+=double(V.Living)/M.DaysPerYear;Living+=V.Living;
            C.Sick[I].Add(Row>=0?SickWith(V,Row):0);
            for(const auto& F:V.Folk)if(F.Alive()&&(F.Flags&FFolk::BodyFlag)){
                bool H=false,S=false;
                for(const auto& K:V.MarksOf(F.Life.Id)){H|=K.Kind!=EMark::Sick&&K.Kind!=EMark::Immune;S|=K.Kind==EMark::Sick;}
                Hurt+=H;Sick+=S;
                if(M.Adult(F)&&M.Unable(F)){
                    Unable++;
                    auto& U=C.Unable.FindOrAdd(F.Life.Id);
                    if(!U.Days){U.Village=I;U.First=M.Day;}
                    U.Days++;
                }
            }
        }
    }
    M.Dying=nullptr;
    C.HurtShare=Hurt/FMath::Max(1.,Living);C.SickShare=Sick/FMath::Max(1.,Living);C.UnableShare=Unable/FMath::Max(1.,Living);
    C.Days=M.Day;C.Living=M.Living();
    for(int I=0;I<M.Villages.Num();I++){
        const auto& V=M.Villages[I];
        C.Births+=V.Births;
        C.Deaths.Add(M.Catalogue(),V);
        for(auto& U:C.Unable)if(U.Value.Village==I)if(const auto* D=V.Buried(U.Key))U.Value.Died=D->Cause;
    }
    const auto& S=M.Stats;
    C.Injuries=S.Injuries;C.Bleeds=S.Bleeds;C.Losses=S.Losses;C.Wears=S.Wears;C.Caught=S.Caught;C.Passed=S.Passed;C.Recovered=S.Recovered;
}
// f in the lab: adults of every village lose what the first work capacity needs (both legs today), then a year
// passes; who carries them is left to the household and neighbour rules.
void UnableLab(FFolkMap& M,int PerVillage,int Days,FBodyCohort& C)
{
    const auto& A=M.Catalogue().Body;
    int Work=INDEX_NONE;
    for(int K=0;K<A.Capacities.Num()&&Work<0;K++)if(A.Unable[K]>=0)Work=K;
    C.Good.SetNumZeroed(M.Villages.Num());
    for(int I=0;I<M.Villages.Num();I++){
        auto& V=M.Villages[I];
        int N=0;
        for(const auto& F:V.Folk)if(F.Alive()){C.Good[I]+=F.Soul[ESoulAxis::Good];N++;}
        C.Good[I]/=FMath::Max(1,N);
        int Made=0;
        for(int S=0;S<V.Folk.Num()&&Made<PerVillage;S++){
            auto& F=V.Folk[S];
            if(!F.Alive()||!M.Adult(F)||(F.Flags&FFolk::BodyFlag))continue;
            const auto& Plan=A.Plans[M.Plan(F)];
            for(uint8 K:Plan.Feeds[Work])if(Plan.Parts[K].Sex<0||Plan.Parts[K].Sex==F.Sex)M.Hurt(V,S,Mark(K,EMark::Loss,1),EDeath::Injury);
            if(F.Alive()&&M.Unable(F)){auto& U=C.Unable.Add(F.Life.Id);U.Village=I;U.First=M.Day;Made++;}
        }
    }
    M.Advance(M.Day+Days);
    for(int I=0;I<M.Villages.Num();I++)for(auto& U:C.Unable)if(U.Value.Village==I){
        U.Value.Days=M.Day-U.Value.First;
        if(const auto* D=M.Villages[I].Buried(U.Key))U.Value.Died=D->Cause;
    }
}
void LogCohort(const FString& Label,const FBodyCohort& C)
{
    UE_LOG(LogTemp,Display,TEXT("Folk body lab %s days=%d founded=%d living=%d births=%d injuries=%lld bleeds=%lld losses=%lld wear_steps=%lld caught=%lld passed_on=%lld recovered=%lld hurt_share=%.4f sick_share=%.4f unable_share=%.4f unable_people=%d ms_per_day=%.3f"),
        *Label,C.Days,C.Founded,C.Living,C.Births,C.Injuries,C.Bleeds,C.Losses,C.Wears,C.Caught,C.Passed,C.Recovered,C.HurtShare,C.SickShare,C.UnableShare,C.Unable.Num(),C.MsPerDay);
    C.Deaths.Log(TEXT("lab ")+Label,C.PersonYears);
}
// f: the unable in the five kindest against the five hardest villages by mean good.
void LogUnable(const FString& Label,const TArray<const FBodyCohort*>& Runs)
{
    for(int High=1;High>=0;High--){
        int People=0,Alive=0,Starved=0,Died=0,Days=0;double Soul=0;int Villages=0;
        for(const auto* C:Runs){
            TArray<int> Order;
            for(int I=0;I<C->Good.Num();I++)Order.Add(I);
            Order.Sort([&](int X,int Y){return High?C->Good[X]>C->Good[Y]:C->Good[X]<C->Good[Y];});
            TSet<int> Pick;
            for(int K=0;K<FMath::Min(5,Order.Num());K++){Pick.Add(Order[K]);Soul+=C->Good[Order[K]];Villages++;}
            for(const auto& U:C->Unable)if(Pick.Contains(U.Value.Village)){
                People++;Days+=U.Value.Days;
                if(U.Value.Died==255)Alive++;else{Died++;Starved+=U.Value.Died==uint8(EDeath::Starved);}
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk body lab %s unable group=%s villages=%d mean_good=%.0f unable_people=%d unable_days=%d alive_at_end=%d survival=%.3f died=%d starved=%d starved_share=%.3f"),
            *Label,High?TEXT("kindest5"):TEXT("hardest5"),Villages,Soul/FMath::Max(1,Villages),People,Days,Alive,double(Alive)/FMath::Max(1,People),Died,Starved,double(Starved)/FMath::Max(1,People));
    }
}
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkBodyCheck,"Godgame.Genesis.FolkBody",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkBodyCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    const auto& Rules=FFolkRules::Shared();
    if(!TestTrue(TEXT("Folk rules with bodies load"),Rules.Valid))return false;
    const auto& A=Rules.Body;
    int Parts=0;for(const auto& P:A.Plans)Parts+=P.Parts.Num();
    UE_LOG(LogTemp,Display,TEXT("Folk body catalogue capacities=%d plans=%d parts=%d injuries=%d wear=%d illnesses=%d sizeof_folk=%d sizeof_mark=%d sizeof_death=%d sizeof_body_cache=%d"),
        A.Capacities.Num(),A.Plans.Num(),Parts,A.Injuries.Num(),A.Wear.Num(),A.Illnesses.Num(),int(sizeof(FFolk)),int(sizeof(FFolkMark)),int(sizeof(FFolkDeath)),int(sizeof(FFolkBody)));
    // k. Bad data fails with the file, the row and the field.
    {
        AddExpectedMessage(TEXT("Folk rules unavailable from SoulsLab/BadBody"),ELogVerbosity::Error,EAutomationExpectedMessageFlags::Contains,1,false);
        const auto& Bad=FFolkRules::From(TEXT("SoulsLab/BadBody"));
        UE_LOG(LogTemp,Display,TEXT("Folk body bad_folder valid=%d error=\"%s\""),Bad.Valid,*Bad.Error);
        TestTrue(TEXT("A kind naming a missing plan fails with its message"),!Bad.Valid&&Bad.Error==TEXT("folk-kinds.json: folk: plan: unknown plan quadruped"));
        FString Text,Genes,Kinds,Error;
        const FString Seed=FPaths::ProjectContentDir()/TEXT("Seed/Souls/");
        if(!TestTrue(TEXT("Body, gene and kind files read"),FFileHelper::LoadFileToString(Text,*(Seed+TEXT("folk-bodies.json")))&&
            FFileHelper::LoadFileToString(Genes,*(Seed+TEXT("folk-genes.json")))&&FFileHelper::LoadFileToString(Kinds,*(Seed+TEXT("folk-kinds.json")))))return false;
        struct FCase {const TCHAR* From;const TCHAR* To;const TCHAR* Expect;};
        const FCase Cases[]={
            {TEXT("\"scales\": { \"finding\": 0.2"),TEXT("\"scales\": { \"findin\": 0.2"),TEXT("folk-bodies.json: sight: scales.findin: unknown rule")},
            {TEXT("{ \"id\": \"heart\", \"label\": \"Heart\", \"supplies\": { \"blood\": 1 }"),TEXT("{ \"id\": \"heart\", \"label\": \"Heart\", \"supplies\": { \"bloood\": 1 }"),TEXT("folk-bodies.json: humanoid.heart: supplies.bloood: unknown capacity bloood")},
            {TEXT("\"scales\": { \"conceiving\": 0 }"),TEXT("\"scales\": {}"),TEXT("folk-bodies.json: bearing: scales: missing")},
            {TEXT("\"act\": \"forage\""),TEXT("\"act\": \"foraging\""),TEXT("folk-bodies.json: forage: act: unknown act foraging")},
            {TEXT("{ \"part\": \"heart\", \"perYear\""),TEXT("{ \"part\": \"hart\", \"perYear\""),TEXT("folk-bodies.json: wear 0: part: hart matches no part in plan humanoid")},
            {TEXT("\"cause\": \"cold\""),TEXT("\"cause\": \"cough\""),TEXT("folk-bodies.json: chill: cause: needs cold, spoil or wound")},
            {TEXT("\"bleedsInto\": \"blood\""),TEXT("\"bleedsInto\": \"bloodd\""),TEXT("folk-bodies.json: rules: bleedsInto: plan humanoid has no part bloodd")},
            {TEXT("\"combine\": \"min\""),TEXT("\"combine\": \"max\""),TEXT("folk-bodies.json: moving: combine: needs min or mean")},
        };
        int Right=0;
        for(const auto& C:Cases){
            FFolkAnatomy Probe;
            const FString Changed=Text.Replace(C.From,C.To);
            const bool Applied=Changed!=Text;
            const bool Loaded=Probe.Parse(Changed,[](const FString& N){return FFolkRules::ActIndex(N);},Error);
            const bool Ok=Applied&&!Loaded&&Error.StartsWith(C.Expect);
            Right+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk body bad_data expect=\"%s\" got=\"%s\" ok=%d"),C.Expect,Loaded?TEXT("loaded"):*Error,Ok);
        }
        {
            FFolkAnatomy Probe;
            const bool Loaded=Probe.Parse(Text.Left(Text.Len()/2),[](const FString& N){return FFolkRules::ActIndex(N);},Error);
            const bool Ok=!Loaded&&Error==TEXT("folk-bodies.json: file: file: not JSON");
            Right+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk body bad_data expect=\"not JSON\" got=\"%s\" ok=%d"),Loaded?TEXT("loaded"):*Error,Ok);
        }
        {
            FFolkHeredity Probe;
            const FString Changed=Kinds.Replace(TEXT("\"plan\": \"humanoid\", "),TEXT(""));
            const bool Loaded=Probe.Parse(Genes,Changed,Error);
            const bool Ok=Changed!=Kinds&&!Loaded&&Error.StartsWith(TEXT("folk-kinds.json: folk: plan: missing"));
            Right+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk body bad_data expect=\"folk-kinds.json: folk: plan: missing\" got=\"%s\" ok=%d"),Loaded?TEXT("loaded"):*Error,Ok);
        }
        TestEqual(TEXT("Every malformed body row fails with its file, row and field"),Right,int(UE_ARRAY_COUNT(Cases))+2);
        FFolkAnatomy Good;
        TestTrue(TEXT("The production bodies file parses"),Good.Parse(Text,[](const FString& N){return FFolkRules::ActIndex(N);},Error));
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
    const int Villages=40,Members=250;
    FFolkMap Fresh;
    if(!TestTrue(TEXT("Haven founds folk with bodies"),Fresh.Found(P,Villages,Members)>0&&Fresh.Valid()))return false;
    const int Year=Fresh.DaysPerYear;

    // a. A healthy body stores nothing.
    {
        int Marks=0;for(const auto& V:Fresh.Villages)Marks+=V.Marks.Num();
        int Flagged=0;for(const auto& V:Fresh.Villages)for(const auto& F:V.Folk)Flagged+=F.Alive()&&(F.Flags&FFolk::BodyFlag);
        UE_LOG(LogTemp,Display,TEXT("Folk body founding living=%d marks=%d marked_people=%d bodies=%d sizeof_folk=%d (180 before) bytes_per_mark=%d (disk 12) flag=Flags bit %d"),
            Fresh.Living(),Marks,Flagged,Fresh.BodyCount(),int(sizeof(FFolk)),int(sizeof(FFolkMark)),FFolk::BodyFlag);
        TestTrue(TEXT("Nobody has a mark at founding"),!Marks&&!Flagged&&!Fresh.BodyCount());
        TestTrue(TEXT("The person record stays within 256 bytes (a body is one flag bit)"),sizeof(FFolk)<=256);
        TestTrue(TEXT("A mark is 12 bytes"),sizeof(FFolkMark)==12);
    }
    // b. One loop over the plan's parts and one over the capacity rows; no hand-written check per part.
    {
        FFolkMap B=Fresh;
        auto& V=B.Villages[0];
        int Checked=0,Right=0,RuleChecks=0,RuleMoves=0;
        TBitArray<> Covered(false,A.Plans[0].Parts.Num());
        for(int Sex=0;Sex<2;Sex++){
            const int Slot=AdultOf(B,V,Sex);
            if(!TestTrue(TEXT("A healthy adult of each sex"),Slot>=0))return false;
            const int32 Id=V.Folk[Slot].Life.Id;
            const int PlanIndex=B.Plan(V.Folk[Slot]);
            const auto& Plan=A.Plans[PlanIndex];
            double Base[int(EBodyRule::Count)];
            for(int R=0;R<int(EBodyRule::Count);R++)Base[R]=B.Scale(V.Folk[Slot],EBodyRule(R));
            for(int K=0;K<Plan.Parts.Num();K++){
                const auto& Part=Plan.Parts[K];
                if(Part.Sex>=0&&Part.Sex!=V.Folk[Slot].Sex)continue;
                Checked++;
                const bool Died=B.Hurt(V,Slot,Mark(K,EMark::Wound,BodyLab.WoundSeverity),EDeath::Injury);
                const auto* Body=Died?nullptr:B.BodyOf(V.Folk[Slot]);
                bool Exact=Body!=nullptr;
                uint32 Lowered=0;
                FString Caps,Moved;
                for(int C=0;C<A.Capacities.Num()&&Body;C++){
                    const bool Supplies=Part.Supply[C]>0,Low=Body->Cap[C]<255;
                    Exact&=Supplies==Low;
                    if(Low){Lowered|=1u<<C;Caps+=FString::Printf(TEXT("%s%s=%d"),Caps.IsEmpty()?TEXT(""):TEXT(","),*A.Capacities[C].Id,Body->Cap[C]*100/255);}
                }
                bool Moves=Exact;
                for(int R=0;R<int(EBodyRule::Count)&&Body;R++){
                    int Down=0,Up=0;
                    for(uint32 L=Lowered;L;L&=L-1){const auto& C=A.Capacities[FMath::CountTrailingZeros(L)];if(C.Rules>>R&1)(C.AtZero[R]<1?Down:Up)++;}
                    const double Now=B.Scale(V.Folk[Slot],EBodyRule(R));
                    if(!Down&&!Up){Moves&=Now==Base[R];continue;}
                    if(Down&&Up)continue; // no data row mixes directions on one rule today
                    RuleChecks++;
                    const bool Ok=Down?Now<Base[R]:Now>Base[R];
                    RuleMoves+=Ok;Moves&=Ok;
                    Moved+=FString::Printf(TEXT("%s%s %.3f>%.3f"),Moved.IsEmpty()?TEXT(""):TEXT(","),RuleNames[R],Base[R],Now);
                }
                Right+=Moves;
                if(Moves&&PlanIndex==0)Covered[K]=true;
                UE_LOG(LogTemp,Display,TEXT("Folk body part=%s sex=%d lowered=[%s] rules=[%s] exact=%d moves=%d"),*Part.Id,Sex,*Caps,*Moved,Exact,Moves);
                Clear(B,V,Id);
            }
        }
        int Cover=0;for(int K=0;K<Covered.Num();K++)Cover+=Covered[K];
        UE_LOG(LogTemp,Display,TEXT("Folk body parts checked=%d right=%d plan_parts=%d covered=%d rule_checks=%d rule_moves=%d"),Checked,Right,Covered.Num(),Cover,RuleChecks,RuleMoves);
        TestTrue(TEXT("Damaging each part lowers exactly the capacities it supplies and moves their rules the right way"),Checked>0&&Right==Checked&&Cover==Covered.Num());
        // Capacity rows through Scale: one capacity forced low against full.
        const int Slot=AdultOf(B,V,-1);
        const int32 Id=V.Folk[Slot].Life.Id;
        double Base[int(EBodyRule::Count)];
        for(int R=0;R<int(EBodyRule::Count);R++)Base[R]=B.Scale(V.Folk[Slot],EBodyRule(R));
        int CapsRight=0;
        for(int C=0;C<A.Capacities.Num();C++){
            float Values[FBodyCaps::Capacities];
            for(float& X:Values)X=1;
            Values[C]=float(BodyLab.ForcedLow);
            FFolkBody Forced;
            FolkFactors(A,Values,Forced);
            for(int K=0;K<FBodyCaps::Capacities;K++)Forced.Cap[K]=uint8(FMath::RoundToInt(Values[K]*255));
            Forced.Slot=int16(Slot);
            V.Bodies.Add(Id,Forced);V.Folk[Slot].Flags|=FFolk::BodyFlag;
            bool Ok=A.Capacities[C].Rules!=0;
            FString Moved;
            for(int R=0;R<int(EBodyRule::Count);R++){
                const double Now=B.Scale(V.Folk[Slot],EBodyRule(R));
                if(A.Capacities[C].Rules>>R&1){
                    const bool Right_=A.Capacities[C].AtZero[R]<1?Now<Base[R]:Now>Base[R];
                    Ok&=Right_;
                    Moved+=FString::Printf(TEXT("%s%s %.3f>%.3f"),Moved.IsEmpty()?TEXT(""):TEXT(","),RuleNames[R],Base[R],Now);
                }else Ok&=Now==Base[R];
            }
            V.Bodies.Remove(Id);V.Folk[Slot].Flags&=~FFolk::BodyFlag;
            CapsRight+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk body capacity=%s forced=%.2f rules=[%s] moves=%d"),*A.Capacities[C].Id,BodyLab.ForcedLow,*Moved,Ok);
        }
        TestEqual(TEXT("Each capacity forced low moves every rule it scales, and only those"),CapsRight,A.Capacities.Num());
        // The same in behaviour: every person's capacity at half for a year against a healthy year, read from the rule records.
        FFolkMap Plain=Fresh;
        Plain.Advance(Year);
        int Behaving=0,Recorded_=0;
        for(int C=0;C<A.Capacities.Num();C++){
            int Expect[int(EFolkScale::Count)]{};
            for(int R=0;R<int(EBodyRule::Count);R++)if(A.Capacities[C].Rules>>R&1&&RecordOf[R]!=EFolkScale::Count)
                Expect[int(RecordOf[R])]+=(A.Capacities[C].AtZero[R]<1?-1:1)*RecordSign[R];
            bool Any=false;for(int E:Expect)Any|=E!=0;
            if(!Any){UE_LOG(LogTemp,Display,TEXT("Folk body behaviour capacity=%s rules are not in the trait records (read through Scale above)"),*A.Capacities[C].Id);continue;}
            Recorded_++;
            FFolkMap Forced=Fresh;
            float Values[FBodyCaps::Capacities];
            for(float& X:Values)X=1;
            Values[C]=float(BodyLab.ForcedBehaviour);
            FFolkBody Body;
            FolkFactors(A,Values,Body);
            for(int K=0;K<FBodyCaps::Capacities;K++)Body.Cap[K]=uint8(FMath::RoundToInt(Values[K]*255));
            for(auto& V2:Forced.Villages)for(int I=0;I<V2.Folk.Num();I++)if(V2.Folk[I].Alive()){Body.Slot=int16(I);V2.Bodies.Add(V2.Folk[I].Life.Id,Body);V2.Folk[I].Flags|=FFolk::BodyFlag;}
            Forced.Advance(Year);
            bool Ok=true;FString Line;
            for(int S=0;S<int(EFolkScale::Count);S++)if(Expect[S]){
                const double X=Recorded(Plain,EFolkScale(S)),Y=Recorded(Forced,EFolkScale(S));
                // Making with a make check row (folk-checks.json) reads the body through the check's stats (Finesse from
                // handling), never also through the scale: the FolkRolls gate proves the check moves with the stat.
                if(S==int(EFolkScale::Making)&&FFolkRules::Shared().Checks.Find(ECheckUse::Make)){Line+=TEXT(" record7 by_check");continue;}
                Ok&=Expect[S]>0?Y>X:Y<X;
                Line+=FString::Printf(TEXT(" record%d %.5g>%.5g"),S,X,Y);
            }
            Behaving+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk body behaviour capacity=%s at=%.2f%s moves=%d"),*A.Capacities[C].Id,BodyLab.ForcedBehaviour,*Line,Ok);
        }
        TestEqual(TEXT("A capacity at half for a year moves the recorded rules it feeds"),Behaving,Recorded_);
    }
    // c. Healing: a wound recovers over its days; a scar and a loss stay. Life goes on meanwhile, so a person may
    // die of something else first: then the next one is tried, and the deaths are reported.
    {
        int Tried=0,DiedFirst=0,Passed=0;
        FString Deaths;
        for(int Candidate=0;Candidate<10&&!Passed;Candidate++){
            FFolkMap H=Fresh;
            auto& V=H.Villages[1];
            const int Slot=AdultOf(H,V,-1,Candidate);
            if(Slot<0)break;
            Tried++;
            const int32 Id=V.Folk[Slot].Life.Id;
            const auto& Plan=A.Plans[H.Plan(V.Folk[Slot])];
            int First=0,Second=-1;
            for(int K=0;K<Plan.Parts.Num();K++)if(Plan.Parts[K].Exposure>Plan.Parts[First].Exposure)First=K;
            for(int K=0;K<Plan.Parts.Num();K++)if(Plan.Parts[K].Group_!=Plan.Parts[First].Group_&&(Second<0||Plan.Parts[K].Exposure>Plan.Parts[Second].Exposure))Second=K;
            H.Hurt(V,Slot,Mark(First,EMark::Wound,.5),EDeath::Injury);
            H.Hurt(V,Slot,Mark(First,EMark::Scar,.1),EDeath::Injury);
            H.Hurt(V,Slot,Mark(Second,EMark::Loss,1),EDeath::Injury);
            int Estimate=-1;
            for(const auto& K:V.MarksOf(Id))if(K.Kind==EMark::Wound)Estimate=H.HealDays(V.Folk[Slot],K);
            int Healed=-1;
            const int Limit=FMath::CeilToInt(Plan.Parts[First].RecoveryDays)+2;
            for(int D=1;D<=Limit&&V.Folk[Slot].Life.Id==Id;D++){
                H.Advance(H.Day+1);
                if(V.Folk[Slot].Life.Id!=Id||!V.Folk[Slot].Alive())break;
                bool Wound=false;
                for(const auto& K:V.MarksOf(Id))Wound|=K.Kind==EMark::Wound;
                if(!Wound&&Healed<0)Healed=D;
            }
            if(!V.Folk[Slot].Alive()||V.Folk[Slot].Life.Id!=Id){
                DiedFirst++;
                if(const auto* D=V.Buried(Id))Deaths+=FString::Printf(TEXT(" %s(day %d)"),CauseNames[D->Cause],D->Died);
                continue;
            }
            bool Scar=false,Loss=false;
            for(const auto& K:V.MarksOf(Id)){Scar|=K.Kind==EMark::Scar&&K.Part==First;Loss|=K.Kind==EMark::Loss&&K.Part==Second;}
            UE_LOG(LogTemp,Display,TEXT("Folk body healing part=%s wound=0.50 recovery_days=%.0f estimate_days_at_onset=%d healed_on_day=%d scar_stays=%d lost=%s stays=%d valid=%d"),
                *Plan.Parts[First].Id,Plan.Parts[First].RecoveryDays,Estimate,Healed,Scar,*Plan.Parts[Second].Id,Loss,H.Valid());
            Passed=Healed>1&&Healed<=Plan.Parts[First].RecoveryDays&&Scar&&Loss&&H.Valid();
        }
        UE_LOG(LogTemp,Display,TEXT("Folk body healing tried=%d died_of_something_else_first=%d deaths=[%s]"),Tried,DiedFirst,*Deaths);
        TestTrue(TEXT("A wound heals within its days; a scar and a loss stay"),Passed!=0);
    }    // d. No death without a cause: a production year.
    FFolkMap Lived=Fresh;
    {
        double PY=0;
        while(Lived.Day<Year){Lived.Advance(Lived.Day+1);PY+=double(Lived.Living())/Year;}
        FDeathBook Book;
        for(const auto& V:Lived.Villages)Book.Add(Rules,V);
        Book.Log(TEXT("gate year"),PY);
        const auto& S=Lived.Stats;
        int Marks=0,Marked=0;for(const auto& V:Lived.Villages){Marks+=V.Marks.Num();for(const auto& F:V.Folk)Marked+=F.Alive()&&(F.Flags&FFolk::BodyFlag);}
        UE_LOG(LogTemp,Display,TEXT("Folk body gate year injuries=%lld bleeds=%lld losses=%lld wear_steps=%lld caught=%lld passed_on=%lld recovered=%lld marks_at_end=%d marked_people=%d living=%d bytes_marks=%d bytes_bodies=%d"),
            S.Injuries,S.Bleeds,S.Losses,S.Wears,S.Caught,S.Passed,S.Recovered,Marks,Marked,Lived.Living(),Marks*int(sizeof(FFolkMark)),[&]{int64 N=0;for(const auto& V:Lived.Villages)N+=V.Bodies.GetAllocatedSize();return int(N);}());
        TestTrue(TEXT("No dice deaths: age and mishap are zero"),!Book.Cause[int(EDeath::Age)]&&!Book.Cause[int(EDeath::Mishap)]);
        TestTrue(TEXT("Every body death names a fatal capacity and a part"),Book.Body>0&&Book.Named==Book.Body&&Book.NamedFatal==Book.Body);
        TestTrue(TEXT("Injuries, wear, sickness and recovery happen"),S.Injuries>0&&S.Wears>0&&S.Caught>0&&S.Recovered>0&&Lived.Valid());
    }
    // e. Sickness passes inside a village with bounded cost; a village with no case never gets one.
    const int Row=Passing(A);
    if(!TestTrue(TEXT("An illness that passes on"),Row>=0))return false;
    {
        FFolkRules Spread=Rules;
        for(auto& S:Spread.Body.Illnesses)S.Catch=0; // no cause: only passing on
        FFolkMap O;
        O.Found(P,Villages,Members,0,&Spread);
        FFolkMap Control=O;
        int Seeded=0;
        for(int K=0;K<BodyLab.SeedCases;K++){const int Slot=AdultOf(O,O.Villages[0],-1,K);if(Slot>=0&&!Infect(O,O.Villages[0],Slot,Row))Seeded++;}
        int Peak=0,PeakDay=0,Elsewhere=0,Total=0;
        FString Curve;
        const double T0=FPlatformTime::Seconds();
        for(int D=1;D<=BodyLab.OutbreakDays;D++){
            O.Advance(O.Day+1);
            const int N=SickWith(O.Villages[0],Row);
            for(int I=1;I<O.Villages.Num();I++)Elsewhere+=SickWith(O.Villages[I],Row);
            if(N>Peak){Peak=N;PeakDay=D;}
            Total+=N;
            Curve+=FString::Printf(TEXT("%s%d"),Curve.IsEmpty()?TEXT(""):TEXT(","),N);
        }
        const double Ms=(FPlatformTime::Seconds()-T0)*1000./BodyLab.OutbreakDays;
        const double T1=FPlatformTime::Seconds();
        Control.Advance(BodyLab.OutbreakDays);
        const double ControlMs=(FPlatformTime::Seconds()-T1)*1000./BodyLab.OutbreakDays;
        const int Bound=5+A.Illnesses[Row].Contacts; // household slots plus sampled contacts per sick person a day
        UE_LOG(LogTemp,Display,TEXT("Folk body outbreak illness=%s seeded=%d village_living=%d peak=%d peak_day=%d sick_days=%d caught_from_others=%lld other_villages_sick_days=%d contacts_per_sick_day_bound=%d ms_per_day=%.3f control_ms_per_day=%.3f"),
            *A.Illnesses[Row].Id,Seeded,O.Villages[0].Living,Peak,PeakDay,Total,O.Stats.Passed,Elsewhere,Bound,Ms,ControlMs);
        UE_LOG(LogTemp,Display,TEXT("Folk body outbreak curve village=0 sick_per_day=%s"),*Curve);
        TestTrue(TEXT("A sickness passes on inside its village"),Seeded==BodyLab.SeedCases&&O.Stats.Passed>0&&Peak>Seeded&&O.Valid());
        TestEqual(TEXT("No village without a case ever gets one"),Elsewhere,0);
    }
    // f. The unable: carried by the household and neighbour rules, never offered work.
    {
        FFolkMap U=Fresh;
        int Work=INDEX_NONE;
        for(int C=0;C<A.Capacities.Num()&&Work<0;C++)if(A.Unable[C]>=0)Work=C;
        TArray<int32> Ids;
        for(auto& V:U.Villages){
            int Made=0;
            for(int I=0;I<V.Folk.Num()&&Made<BodyLab.UnablePerVillage;I++){
                auto& F=V.Folk[I];
                if(!F.Alive()||!U.Adult(F)||!V.Folk.IsValidIndex(F.Partner)||(F.Flags&FFolk::BodyFlag))continue;
                const auto& Plan=A.Plans[U.Plan(F)];
                for(uint8 K:Plan.Feeds[Work])if(Plan.Parts[K].Sex<0||Plan.Parts[K].Sex==F.Sex)U.Hurt(V,I,Mark(K,EMark::Loss,1),EDeath::Injury);
                if(F.Alive()&&U.Unable(F)){Ids.Add(F.Life.Id);Made++;}
            }
        }
        int Violations=0,Decisions=0;
        U.Audit=[&](const FSettlement& At,const FFolk& F,TConstArrayView<FSoulChoice>,int,int Situation){
            if(Situation!=Rules.Day||!U.Unable(F)||!U.Adult(F))return;
            const bool Bad=F.Pick!=255&&(Rules.Requirements[F.Pick]&FFolkRules::NeedsWork);
            U.Later(At,[&,Bad]{Decisions++;Violations+=Bad;});
        };
        U.Advance(Year);
        U.Audit=nullptr;
        int Alive=0,Starved=0,Other=0;
        for(int32 Id:Ids){
            bool Found_=false;
            for(const auto& V:U.Villages){
                for(const auto& F:V.Folk)if(F.Alive()&&F.Life.Id==Id){Alive++;Found_=true;break;}
                if(Found_)break;
                if(const auto* D=V.Buried(Id)){(D->Cause==uint8(EDeath::Starved)?Starved:Other)++;Found_=true;break;}
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk body unable capacity=%s made_unable=%d decisions=%d work_picked=%d alive_after_year=%d starved=%d other_deaths=%d"),
            *A.Capacities[Work].Id,Ids.Num(),Decisions,Violations,Alive,Starved,Other);
        TestTrue(TEXT("Someone who cannot work is never offered work, and some are carried through a year"),Ids.Num()>0&&Decisions>0&&!Violations&&Alive>0&&U.Valid());
    }
    // g. Mending eases an outbreak; the same act log replays to identical bytes.
    {
        int Mend=INDEX_NONE;
        for(int K=0;K<Rules.Acts.Num();K++)if(Rules.Acts[K].Effect==EFolkGift::Mend)Mend=K;
        if(!TestTrue(TEXT("A mending act row"),Mend>=0))return false;
        FFolkMap Base=Fresh;
        int Seeded=0;
        for(auto& V:Base.Villages){
            const int Every=FMath::Max(1,FMath::RoundToInt(1./BodyLab.SeedShare));
            for(int I=0;I<V.Folk.Num();I+=Every)for(int S=0;S<A.Illnesses.Num();S++)if(A.Illnesses[S].Passes>0&&V.Folk[I].Alive()&&!Infect(Base,V,I,S))Seeded++; // every illness that passes on
        }
        Base.Advance(Base.Day+1);
        const int From=Base.Day;
        FFolkMap Control=Base,Mended=Base;
        for(int I=0;I<Mended.Villages.Num();I++)Mended.Give(I,Mend);
        FFolkMap Replay=Base;
        Replay.Acts=Mended.Acts;
        Control.Advance(From+BodyLab.OutbreakDays);Mended.Advance(From+BodyLab.OutbreakDays);Replay.Advance(From+BodyLab.OutbreakDays);
        int CS=0,MS=0,CA=0,MA=0,Fewer=0,More=0,Outbreaks=0;
        for(int I=0;I<Control.Villages.Num();I++){
            const int C=Control.Villages[I].Deaths[int(EDeath::Sickness)]-Base.Villages[I].Deaths[int(EDeath::Sickness)];
            const int M=Mended.Villages[I].Deaths[int(EDeath::Sickness)]-Base.Villages[I].Deaths[int(EDeath::Sickness)];
            int CAll=0,MAll=0;
            for(int D=0;D<int(EDeath::Count);D++){CAll+=Control.Villages[I].Deaths[D]-Base.Villages[I].Deaths[D];MAll+=Mended.Villages[I].Deaths[D]-Base.Villages[I].Deaths[D];}
            CS+=C;MS+=M;CA+=CAll;MA+=MAll;
            if(CAll>0){Outbreaks++;Fewer+=MAll<CAll;More+=MAll>CAll;}
        }
        const bool Same=Bytes(Replay)==Bytes(Mended);
        UE_LOG(LogTemp,Display,TEXT("Folk body mending illnesses=every_passing first=%s seeded_cases=%d days=%d sickness_deaths control=%d mended=%d all_deaths control=%d mended=%d villages_with_deaths=%d fewer_with_mending=%d more_with_mending=%d mended_marks=%lld replay_identical=%d"),
            *A.Illnesses[Row].Id,Seeded,BodyLab.OutbreakDays,CS,MS,CA,MA,Outbreaks,Fewer,More,Mended.Stats.Mended,Same);
        TestTrue(TEXT("Mending means fewer deaths than the control in the villages of the outbreak"),CA>0&&MA<CA&&Fewer>More);
        TestTrue(TEXT("The same act log replays to identical bytes"),Same&&Mended.Valid());
    }
    // h. Plans are data: a two-hearted plan survives the heart loss that kills the baseline.
    {
        const auto& Hearts=FFolkRules::From(TEXT("SoulsLab/Hearts"));
        if(!TestTrue(TEXT("The two-hearted lab folder loads"),Hearts.Valid&&Hearts.Body.Plans.Num()==2))return false;
        FFolkMap T;
        T.Found(P,Villages,Members,0,&Hearts);
        int Hurt[2]{},DiedNow[2]{},Named[2]{},HalfBlood[2]{};
        TArray<int32> Two;
        const int Blood=Hearts.Body.Capacity(TEXT("blood"));
        for(auto& V:T.Villages)for(int I=0;I<V.Folk.Num();I++){
            auto& F=V.Folk[I];
            const int Plan=T.Plan(F);
            if(!F.Alive()||!T.Adult(F)||Hurt[Plan]>=BodyLab.HeartPeople)continue;
            const int Heart=Hearts.Body.Plans[Plan].Parts.IndexOfByPredicate([](const FBodyPart& B){return B.Id==TEXT("heart");});
            const int32 Id=F.Life.Id;
            Hurt[Plan]++;
            if(T.Hurt(V,I,Mark(Heart,EMark::Loss,1),EDeath::Injury)){
                DiedNow[Plan]++;
                const auto* D=V.Buried(Id);
                Named[Plan]+=D&&D->Failed==Blood&&D->Part==Heart;
            }else{
                const auto* B=T.BodyOf(F);
                HalfBlood[Plan]+=B&&FMath::Abs(B->Cap[Blood]-128)<=1;
                Two.Add(Id);
            }
        }
        T.Advance(Year);
        int Alive=0;
        for(const auto& V:T.Villages)for(const auto& F:V.Folk)if(F.Alive()&&Two.Contains(F.Life.Id))Alive++;
        UE_LOG(LogTemp,Display,TEXT("Folk body hearts plan=%s lost_a_heart=%d died=%d named_blood_and_heart=%d plan=%s lost_a_heart=%d died=%d blood_at_half=%d alive_after_year=%d valid=%d"),
            *Hearts.Body.Plans[0].Id,Hurt[0],DiedNow[0],Named[0],*Hearts.Body.Plans[1].Id,Hurt[1],DiedNow[1],HalfBlood[1],Alive,T.Valid());
        TestTrue(TEXT("Heart loss kills the baseline, naming blood and the heart"),Hurt[0]>0&&DiedNow[0]==Hurt[0]&&Named[0]==Hurt[0]);
        TestTrue(TEXT("The two-hearted survive it at half blood"),Hurt[1]>0&&!DiedNow[1]&&HalfBlood[1]==Hurt[1]&&Alive>0&&T.Valid());
    }
    // j. Determinism, save and restore, old files, size and cost.
    {
        FFolkMap Again=Fresh;
        Again.Advance(Year);
        TestTrue(TEXT("Same seed gives identical bytes"),Bytes(Again)==Bytes(Lived));
        FFolkMap Before=Fresh;
        Before.Advance(Year/2);
        int Marks=0;for(const auto& V:Before.Villages)Marks+=V.Marks.Num();
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString();
        Before.File=Dir/TEXT("Folk.bin");
        const bool Saved=Before.Save();
        FFolkMap After;After.File=Before.File;
        const bool Restored=Saved&&After.Restore();
        TestTrue(TEXT("Save and restore bodies"),Marks>0&&Restored&&Bytes(After)==Bytes(Before)&&After.Valid()&&After.BodyCount()==Before.BodyCount());
        Before.Advance(2*Year);After.Advance(2*Year);
        TestTrue(TEXT("Restored timeline continues identically"),Restored&&Bytes(After)==Bytes(Before)&&After.Valid());
        TArray<uint8> File;
        FFileHelper::LoadFileToArray(File,*Before.File);
        const FString Old=Dir/TEXT("Folk5.bin");
        File[0]=0x35; // "FOL5" little-endian: 35 4c 4f 46
        FFileHelper::SaveArrayToFile(File,*Old);
        FFolkMap Stale;Stale.File=Old;
        const bool Refused=!Stale.Restore();
        Stale.Protected=true;
        const bool Kept=!Stale.Save();
        TArray<uint8> Now;FFileHelper::LoadFileToArray(Now,*Old);
        UE_LOG(LogTemp,Display,TEXT("Folk body save marks=%d bytes=%d restored=%d old_file tag=FOL5 refused=%d protected_not_written=%d untouched=%d"),Marks,File.Num(),Restored,Refused,Kept,Now==File);
        TestTrue(TEXT("An old FOL5 file is refused and left untouched"),Refused&&Kept&&Now==File);
        double Best=1e9;
        int Living=0,MarksEnd=0,Marked=0;
        for(int Run=0;Run<3;Run++){
            FFolkMap Timed=Fresh;
            const double T0=FPlatformTime::Seconds();
            Timed.Advance(Year);
            const double Ms=(FPlatformTime::Seconds()-T0)*1000./Year;
            Best=FMath::Min(Best,Ms);
            Living=Timed.Living();MarksEnd=0;Marked=Timed.BodyCount();
            for(const auto& V:Timed.Villages)MarksEnd+=V.Marks.Num();
            UE_LOG(LogTemp,Display,TEXT("Folk body cost run=%d folk=%d ms_per_day=%.4f"),Run+1,Living,Ms);
        }
        UE_LOG(LogTemp,Display,TEXT("Folk body cost best_ms_per_day=%.4f folk=%d sizeof_folk=%d budget=256 marks=%d marked_people=%d bytes_per_mark=%d body_cache_bytes_per_marked=%d"),
            Best,Living,int(sizeof(FFolk)),MarksEnd,Marked,int(sizeof(FFolkMark)),int(sizeof(FFolkBody)));
        TestTrue(TEXT("The person record stays within 256 bytes"),sizeof(FFolk)<=256);
        TestTrue(TEXT("A day at 10,000 folk costs under the day budget (best of three)"),Best<FolkLaw.DayBudgetMs);
    }

    // The lab section: per salt; tuning 0-2 by default, held-out 3-6 only when named.
    if(!FParse::Param(FCommandLine::Get(),TEXT("FolkLab"))){
        UE_LOG(LogTemp,Display,TEXT("Folk body lab skipped: add -FolkLab to run it per salt"));
        return true;
    }
    FString List=TEXT("0,1,2");
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabSalts="),List,false);
    int Years=BodyLab.CohortYears;
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabYears="),Years);
    TArray<FString> Salts;List.ParseIntoArray(Salts,TEXT(","));
    const auto& Data=FolkLabRules();
    if(!TestTrue(TEXT("Lab data folder loads"),Data.Valid))return false;
    UE_LOG(LogTemp,Display,TEXT("Folk body lab data=%s salts=%s years=%d"),*Data.Folder,*List,Years);
    TArray<FBodyCohort> Runs,UnableRuns;Runs.SetNum(Salts.Num());UnableRuns.SetNum(Salts.Num());
    for(int K=0;K<Salts.Num();K++){
        auto& C=Runs[K];
        C.Salt=FCString::Atoi(*Salts[K]);
        FFolkMap M;
        M.Found(P,Villages,Members,C.Salt,&Data);
        FFolkMap Timed=M;
        RunCohort(M,Years*M.DaysPerYear,C);
        const double T0=FPlatformTime::Seconds();
        Timed.Advance(Years*M.DaysPerYear);
        C.MsPerDay=(FPlatformTime::Seconds()-T0)*1000./(Years*M.DaysPerYear);
        const FString Label=FString::Printf(TEXT("%s salt=%d"),C.Salt>=3?TEXT("heldout"):TEXT("tuning"),C.Salt);
        LogCohort(Label,C);
        LogUnable(Label,{&C});
        // The largest outbreak of the passing illness: its village's daily curve.
        int BestV=0,BestPeak=0,BestDay=0;
        for(int I=0;I<C.Sick.Num();I++)for(int D=0;D<C.Sick[I].Num();D++)if(C.Sick[I][D]>BestPeak){BestPeak=C.Sick[I][D];BestV=I;BestDay=D;}
        FString Curve;
        for(int D=FMath::Max(0,BestDay-20);D<FMath::Min(C.Sick[BestV].Num(),BestDay+40);D++)Curve+=FString::Printf(TEXT("%s%d"),Curve.IsEmpty()?TEXT(""):TEXT(","),C.Sick[BestV][D]);
        UE_LOG(LogTemp,Display,TEXT("Folk body lab %s outbreak village=%d peak=%d peak_day=%d curve_from_day=%d sick_per_day=%s valid=%d bytes_identical_to_unwatched=%d"),
            *Label,BestV,BestPeak,BestDay+1,FMath::Max(0,BestDay-20)+1,*Curve,M.Valid(),Bytes(M)==Bytes(Timed));
        // f: the unable, made on purpose so the groups are large enough to compare.
        auto& U=UnableRuns[K];
        U.Salt=C.Salt;
        FFolkMap Carried;
        Carried.Found(P,Villages,Members,C.Salt,&Data);
        UnableLab(Carried,BodyLab.UnableLabPerVillage,BodyLab.UnableLabYears*Carried.DaysPerYear,U);
        LogUnable(Label+TEXT(" made"),{&U});
    }
    for(int Group=0;Group<2;Group++){
        FBodyCohort Sum;
        TArray<const FBodyCohort*> In;
        for(const auto& C:Runs)if((C.Salt>=3)==(Group==1)){
            In.Add(&C);
            Sum.Days=C.Days;Sum.Founded+=C.Founded;Sum.Living+=C.Living;Sum.Births+=C.Births;Sum.PersonYears+=C.PersonYears;Sum.MsPerDay+=C.MsPerDay;
            for(int D=0;D<int(EDeath::Count);D++)Sum.Deaths.Cause[D]+=C.Deaths.Cause[D];
            Sum.Deaths.Body+=C.Deaths.Body;Sum.Deaths.Named+=C.Deaths.Named;Sum.Deaths.NamedFatal+=C.Deaths.NamedFatal;
            for(const auto& F:C.Deaths.Failed)Sum.Deaths.Failed.FindOrAdd(F.Key)+=F.Value;
            Sum.Injuries+=C.Injuries;Sum.Bleeds+=C.Bleeds;Sum.Losses+=C.Losses;Sum.Wears+=C.Wears;Sum.Caught+=C.Caught;Sum.Passed+=C.Passed;Sum.Recovered+=C.Recovered;
            Sum.HurtShare+=C.HurtShare;Sum.SickShare+=C.SickShare;Sum.UnableShare+=C.UnableShare;
        }
        if(In.IsEmpty())continue;
        Sum.MsPerDay/=In.Num();Sum.HurtShare/=In.Num();Sum.SickShare/=In.Num();Sum.UnableShare/=In.Num();
        const FString Label=Group?TEXT("heldout"):TEXT("tuning");
        LogCohort(Label,Sum);
        LogUnable(Label,In);
        TArray<const FBodyCohort*> Made;
        for(const auto& U:UnableRuns)if((U.Salt>=3)==(Group==1))Made.Add(&U);
        LogUnable(Label+TEXT(" made"),Made);
    }
    return true;
}
#endif
