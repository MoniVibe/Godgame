#include "Folk.h"
#include "FolkLab.h"
#include "FolkNames.h"
#include "FolkWords.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "Async/TaskGraphInterfaces.h"

// Self gate (Godgame.Genesis.FolkSelf): earned standing (esteem inside ties), the stat sheet and calling, the presence
// and memory traits, and the words the view reads. Its lab section (-FolkLab) compares the data folder (Souls, or
// -FolkData=<folder>) with SoulsLab/NoSelf per salt: who leads, and the four things seen in lives (curiosity at full,
// what fills the memory slots, injuries by activity and age, the teachers' hunger).
namespace Biosphere
{
namespace
{
struct FSelfLabLaw
{
    int Villages=40,Members=250; // gate and lab maps
    int Small=4;                 // villages in the unit maps
    int FadeDays=60;             // b: local days a tie is left to fade
    int Years=5;                 // lab cohort
    int Sample=10;               // lab: curiosity sampled every this many local days
    int Visits=30;               // f: local days the day events are compared with the visit count
};
inline constexpr FSelfLabLaw SelfLab{};
const TCHAR* SelfScales[]={TEXT("yield"),TEXT("tiredness"),TEXT("rations"),TEXT("risk"),TEXT("ageing"),TEXT("fertility"),TEXT("learning"),TEXT("making"),TEXT("finding"),TEXT("esteem"),TEXT("memory")};
static_assert(UE_ARRAY_COUNT(SelfScales)==int(EFolkScale::Count));
constexpr int SelfActs=int(EFolkAct::Decline)+1; // acts in EFolkAct; SelfActs itself stands for "between tasks", +1 for "never hurt"
TArray<uint8> SelfBytes(FFolkMap& Map){TArray<uint8> Out;FMemoryWriter W(Out);Map.Write(W);return Out;}
// Two living adults of different houses who are not kin and hold nothing toward each other.
bool SelfStrangers(const FFolkMap& M,const FSettlement& V,int& A,int& B)
{
    for(A=0;A<V.Folk.Num();A++){
        const auto& P=V.Folk[A];
        if(!P.Alive()||!M.Adult(P))continue;
        for(B=A+1;B<V.Folk.Num();B++){
            const auto& Q=V.Folk[B];
            if(Q.Alive()&&M.Adult(Q)&&Q.House!=P.House&&!M.Kin(V,P,Q)&&P.Partner!=B&&Q.Partner!=A)return true;
        }
    }
    return false;
}
const FFolkTie* SelfTie(const FSettlement& V,int32 Holder,int32 Target)
{
    for(const auto& T:V.TiesOf(Holder))if(T.Target==Target)return &T;
    return nullptr;
}
double Pearson(const TArray<double>& X,const TArray<double>& Y)
{
    const int N=X.Num();
    if(N<3)return 0;
    double Mx=0,My=0;for(int I=0;I<N;I++){Mx+=X[I];My+=Y[I];}Mx/=N;My/=N;
    double Sxy=0,Sxx=0,Syy=0;
    for(int I=0;I<N;I++){Sxy+=(X[I]-Mx)*(Y[I]-My);Sxx+=(X[I]-Mx)*(X[I]-Mx);Syy+=(Y[I]-My)*(Y[I]-My);}
    return Sxx>0&&Syy>0?Sxy/FMath::Sqrt(Sxx*Syy):0;
}
// One salt's lab measures, kept per village (a hook runs on the worker living its village) and summed after.
struct FSelfDeeds { int Gifts=0,Taught=0,TookIn=0,Asked=0; };
struct FSelfVillage
{
    TMap<int32,FSelfDeeds> Deeds;
    TMap<int32,int> Hurt;           // act*4+age band -> injuries
    int InjuryDeaths[4]{};          // by age band at death
    TMap<int32,uint8> Band;         // injured person's age band at the last injury
    TMap<int32,int> LastHurtAct;    // the act they were hurt at last
    TMap<int32,int> InjuryDeathAct; // act*4+band of the last injury, for those who died of injury
};
struct FSelfRun
{
    int Salt=0;
    // c. Who leads.
    int Villages=0,ChildLeaders=0;double LeaderAge=0,ChildLeaderAge=0;
    double LeaderGifts=0,LeaderTaught=0,LeaderTookIn=0,MedianGifts=0,MedianTaught=0,MedianTookIn=0;
    double HouseCorr=0;
    // Curiosity at full, adults by age band (14-24, 25-44, 45+), sampled.
    int64 Adults[3]{},AtFull[3]{};
    int64 FullNoNovelty=0; // at full and nothing eased it in the last year (no lesson learned, discovery, study)
    // Memory slots by row at the end.
    TArray<int64> Slots;int64 SlotTotal=0,Holders=0,FullHolders=0;
    // Injuries by act and age band; deaths of injury by band and the act of the last injury.
    TMap<int32,int64> Hurt,DeathAct;int64 InjuryDeaths[4]{};double PersonYears[4]{};
    // Teachers.
    double TopTeacherAsksPerYear=0,OtherAsksPerYear=0;int TopTeachers=0,Others=0;
    FString MostRegardedTeacher;
    // Life memories still held at the end by the living who formed them (bereaved, orphaned, paired, taken in).
    int64 Kept=0,Formed=0;
    void Add(const FSelfRun& O)
    {
        Villages+=O.Villages;ChildLeaders+=O.ChildLeaders;LeaderAge+=O.LeaderAge;ChildLeaderAge+=O.ChildLeaderAge;
        LeaderGifts+=O.LeaderGifts;LeaderTaught+=O.LeaderTaught;LeaderTookIn+=O.LeaderTookIn;MedianGifts+=O.MedianGifts;MedianTaught+=O.MedianTaught;MedianTookIn+=O.MedianTookIn;
        HouseCorr+=O.HouseCorr;
        for(int K=0;K<3;K++){Adults[K]+=O.Adults[K];AtFull[K]+=O.AtFull[K];}
        FullNoNovelty+=O.FullNoNovelty;
        if(Slots.Num()<O.Slots.Num())Slots.SetNumZeroed(O.Slots.Num());
        for(int K=0;K<O.Slots.Num();K++)Slots[K]+=O.Slots[K];
        SlotTotal+=O.SlotTotal;Holders+=O.Holders;FullHolders+=O.FullHolders;
        for(const auto& H:O.Hurt)Hurt.FindOrAdd(H.Key)+=H.Value;
        for(const auto& H:O.DeathAct)DeathAct.FindOrAdd(H.Key)+=H.Value;
        for(int K=0;K<4;K++){InjuryDeaths[K]+=O.InjuryDeaths[K];PersonYears[K]+=O.PersonYears[K];}
        TopTeacherAsksPerYear+=O.TopTeacherAsksPerYear;OtherAsksPerYear+=O.OtherAsksPerYear;Kept+=O.Kept;Formed+=O.Formed;
        if(MostRegardedTeacher.IsEmpty())MostRegardedTeacher=O.MostRegardedTeacher;TopTeachers+=O.TopTeachers;Others+=O.Others;
    }
};
int SelfBand(const FFolkMap& M,const FFolk& F)
{
    const int Years=M.Age(F)/FMath::Max(1,M.DaysPerYear);
    return Years<6?0:Years<14?1:Years<45?2:3;
}
int MindSlotOf(const FSettlement& V,int32 Id){for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive()&&V.Folk[I].Life.Id==Id)return I;return INDEX_NONE;}
double Median(TArray<int>& X){if(X.IsEmpty())return 0;X.Sort();return X[X.Num()/2];}
void RunSelf(FFolkMap& M,int Days,FSelfRun& R)
{
    const auto& Rules=M.Catalogue();
    const int Curiosity=Rules.Mind.Need(TEXT("curiosity"));
    TArray<FSelfVillage> Per;Per.SetNum(M.Villages.Num());
    TArray<TMap<int32,int>> LastNovel;LastNovel.SetNum(M.Villages.Num()); // id -> local day curiosity was last eased by a lesson, discovery or study
    auto Index=[&M](const FSettlement& V){return int(&V-M.Villages.GetData());};
    M.Told=[&](const FSettlement& V,const FFolkEvent& E){
        auto& X=Per[Index(V)];
        switch(E.Kind){
        case EFolkEvent::Given: X.Deeds.FindOrAdd(E.Who).Gifts++;X.Deeds.FindOrAdd(E.Whom).Asked++;break;
        case EFolkEvent::Refused: X.Deeds.FindOrAdd(E.Whom).Asked++;break;
        case EFolkEvent::Lesson: X.Deeds.FindOrAdd(E.Whom).Taught++;LastNovel[Index(V)].Add(E.Who,M.Day);break;
        case EFolkEvent::Discovery: LastNovel[Index(V)].Add(E.Who,M.Day);break;
        case EFolkEvent::TakenIn: X.Deeds.FindOrAdd(E.Who).TookIn++;break;
        case EFolkEvent::Injured:{
            for(const auto& F:V.Folk)if(F.Alive()&&F.Life.Id==E.Who){
                const int Act=F.Days&&Rules.Act.IsValidIndex(F.Option)?int(Rules.Act[F.Option]):SelfActs;
                const int Band=SelfBand(M,F);
                X.Hurt.FindOrAdd(Act*4+Band)++;X.Band.Add(E.Who,uint8(Band));X.LastHurtAct.Add(E.Who,Act);
                break;
            }
            break;
        }
        default: break;
        }
    };
    M.Dying=[&](const FSettlement& V,int Slot,EDeath Cause){
        if(Cause!=EDeath::Injury)return;
        auto& X=Per[Index(V)];
        const auto& F=V.Folk[Slot];
        const int Band=SelfBand(M,F);
        X.InjuryDeaths[Band]++;
        const int* Act=X.LastHurtAct.Find(F.Life.Id);
        X.InjuryDeathAct.FindOrAdd((Act?*Act:SelfActs+1)*4+Band)++;
    };
    TArray<TMap<int32,TArray<uint8>>> Life;Life.SetNum(M.Villages.Num());
    M.Happened=[&](const FSettlement& V,ETieEvent E,int Doer,int Done,int){
        if(E!=ETieEvent::Bereaved&&E!=ETieEvent::Orphaned&&E!=ETieEvent::Partnered&&E!=ETieEvent::TakenIn)return;
        for(const auto& Row:Rules.Mind.Memories){
            if(Row.On!=E)continue;
            const int H=Row.Holder==ETieRole::Doer?Doer:Done;
            if(V.Folk.IsValidIndex(H))Life[Index(V)].FindOrAdd(V.Folk[H].Life.Id).AddUnique(uint8(E));
        }
    };
    const int Year=FMath::Max(1,M.DaysPerYear);
    while(M.Day<Days){
        M.Advance(FMath::Min(Days,M.Day+SelfLab.Sample));
        for(int I=0;I<M.Villages.Num();I++){
            const auto& V=M.Villages[I];
            for(const auto& F:V.Folk){
                if(!F.Alive())continue;
                R.PersonYears[SelfBand(M,F)]+=double(SelfLab.Sample)/Year;
                if(Curiosity<0||!M.Adult(F))continue;
                const int Years=M.Age(F)/Year;
                const int B=Years<25?0:Years<45?1:2;
                R.Adults[B]++;
                if(M.Need(V,F,Curiosity)>=1000){ // the need's level, 0..1000: the meter at its top
                    R.AtFull[B]++;
                    const int* Last=LastNovel[I].Find(F.Life.Id);
                    R.FullNoNovelty+=!Last||M.Day-*Last>Year;
                }
            }
        }
    }
    M.Told=nullptr;M.Dying=nullptr;M.Happened=nullptr;
    // Life memories: for each holder of a bereavement, orphaning, pairing or taking-in row formed in the run, is one still held?
    for(int I=0;I<M.Villages.Num();I++){
        const auto& V=M.Villages[I];
        for(const auto& L:Life[I]){
            if(MindSlotOf(V,L.Key)<0)continue;
            for(const uint8 Ev:L.Value){
                R.Formed++;
                bool Held=false;
                for(const auto& Mem:V.MemoriesOf(L.Key))Held|=Rules.Mind.Memories.IsValidIndex(Mem.Row)&&uint8(Rules.Mind.Memories[Mem.Row].On)==Ev;
                R.Kept+=Held;
            }
        }
    }
    // c. Who leads, at the end: each village's most regarded living person against the village.
    TArray<double> Own,House;
    for(int I=0;I<M.Villages.Num();I++){
        auto& V=M.Villages[I];
        auto& X=Per[I];
        int Best=-1;
        for(int S=0;S<V.Folk.Num();S++)if(V.Folk[S].Alive()&&(Best<0||V.Folk[S].Standing>V.Folk[Best].Standing))Best=S;
        if(Best<0)continue;
        const auto& L=V.Folk[Best];
        R.Villages++;
        const double Age=double(M.Age(L))/Year;
        R.LeaderAge+=Age;
        if(!M.Adult(L)){R.ChildLeaders++;R.ChildLeaderAge+=Age;}
        const FSelfDeeds D=X.Deeds.FindRef(L.Life.Id);
        R.LeaderGifts+=D.Gifts;R.LeaderTaught+=D.Taught;R.LeaderTookIn+=D.TookIn;
        TArray<int> G,T,K;
        TMap<int32,TPair<double,int>> HouseSum;
        for(const auto& F:V.Folk)if(F.Alive()){
            const FSelfDeeds Q=X.Deeds.FindRef(F.Life.Id);
            G.Add(Q.Gifts);T.Add(Q.Taught);K.Add(Q.TookIn);
            auto& H=HouseSum.FindOrAdd(F.House);H.Key+=F.Standing;H.Value++;
        }
        R.MedianGifts+=Median(G);R.MedianTaught+=Median(T);R.MedianTookIn+=Median(K);
        // Standing against the mean standing of the rest of one's house (adults with at least one other living member).
        for(const auto& F:V.Folk)if(F.Alive()&&M.Adult(F)){
            const auto& H=HouseSum.FindRef(F.House);
            if(H.Value<2)continue;
            Own.Add(F.Standing);House.Add((H.Key-F.Standing)/(H.Value-1));
        }
        // Teachers: asks per year lived in the run for the top tenth of teachers against the other adults.
        TArray<int> Teach;
        for(const auto& F:V.Folk)if(F.Alive()&&M.Adult(F))Teach.Add(X.Deeds.FindRef(F.Life.Id).Taught);
        Teach.Sort();
        const int Cut=Teach.IsEmpty()?0:FMath::Max(1,Teach[Teach.Num()*9/10]);
        int BestTeacher=-1;
        for(int S=0;S<V.Folk.Num();S++){
            const auto& F=V.Folk[S];
            if(!F.Alive()||!M.Adult(F))continue;
            const FSelfDeeds Q=X.Deeds.FindRef(F.Life.Id);
            const double Lived=FMath::Max(1.,double(FMath::Min(M.Age(F),Days))/Year);
            if(Q.Taught>=Cut){R.TopTeacherAsksPerYear+=Q.Asked/Lived;R.TopTeachers++;}else{R.OtherAsksPerYear+=Q.Asked/Lived;R.Others++;}
            if(Q.Taught>0&&(BestTeacher<0||F.Standing>V.Folk[BestTeacher].Standing))BestTeacher=S;
        }
        if(BestTeacher>=0&&(R.MostRegardedTeacher.IsEmpty()||V.Folk[BestTeacher].Standing>FCString::Atoi(*R.MostRegardedTeacher.Right(6)))){
            const auto& F=V.Folk[BestTeacher];const FSelfDeeds Q=X.Deeds.FindRef(F.Life.Id);
            R.MostRegardedTeacher=FString::Printf(TEXT("village=%d %s taught=%d asked=%d per_season=%.2f food=%.1f standing=%6d"),I,*FolkName(Rules,V,F.Life.Id),Q.Taught,Q.Asked,
                Q.Asked/(4.*FMath::Max(1.,double(FMath::Min(M.Age(F),Days))/Year)),F.Food,F.Standing);
        }
        for(const auto& Hd:X.Hurt)R.Hurt.FindOrAdd(Hd.Key)+=Hd.Value;
        for(const auto& Hd:X.InjuryDeathAct)R.DeathAct.FindOrAdd(Hd.Key)+=Hd.Value;
        for(int B=0;B<4;B++)R.InjuryDeaths[B]+=X.InjuryDeaths[B];
        // Memory slots by row.
        R.Slots.SetNumZeroed(Rules.Mind.Memories.Num());
        for(const auto& Mem:V.Memories)if(Rules.Mind.Memories.IsValidIndex(Mem.Row)){R.Slots[Mem.Row]++;R.SlotTotal++;}
        for(const auto& F:V.Folk)if(F.Alive()&&(F.Flags&FFolk::MemoryFlag)){R.Holders++;R.FullHolders+=V.MemoriesOf(F.Life.Id).Num()>=Rules.Mind.Cap;}
    }
    R.HouseCorr=Pearson(Own,House);
}
void LogSelf(const FString& Label,const FSelfRun& R,const FFolkRules& Rules,int Salts)
{
    const double N=FMath::Max(1,R.Villages);
    UE_LOG(LogTemp,Display,TEXT("Folk self lab %s c_leaders villages=%d child_share=%.3f mean_age=%.1f child_mean_age=%.1f gifts=%.1f/%.1f taught=%.1f/%.1f took_in=%.2f/%.2f (leader/median) house_corr=%.3f"),
        *Label,R.Villages,R.ChildLeaders/N,R.LeaderAge/N,R.ChildLeaders?R.ChildLeaderAge/R.ChildLeaders:0.,R.LeaderGifts/N,R.MedianGifts/N,R.LeaderTaught/N,R.MedianTaught/N,R.LeaderTookIn/N,R.MedianTookIn/N,R.HouseCorr/FMath::Max(1,Salts));
    UE_LOG(LogTemp,Display,TEXT("Folk self lab %s curiosity_full adults_14_24=%.3f adults_25_44=%.3f adults_45up=%.3f all=%.3f full_without_novelty_a_year=%.3f"),
        *Label,R.Adults[0]?double(R.AtFull[0])/R.Adults[0]:0.,R.Adults[1]?double(R.AtFull[1])/R.Adults[1]:0.,R.Adults[2]?double(R.AtFull[2])/R.Adults[2]:0.,
        double(R.AtFull[0]+R.AtFull[1]+R.AtFull[2])/FMath::Max<int64>(1,R.Adults[0]+R.Adults[1]+R.Adults[2]),double(R.FullNoNovelty)/FMath::Max<int64>(1,R.AtFull[0]+R.AtFull[1]+R.AtFull[2]));
    FString Slots;
    TArray<int> Order;for(int K=0;K<R.Slots.Num();K++)Order.Add(K);
    Order.Sort([&R](int A,int B){return R.Slots[A]>R.Slots[B];});
    for(const int K:Order)if(R.Slots[K])Slots+=FString::Printf(TEXT(" %s=%.3f"),*Rules.Mind.Memories[K].Id,double(R.Slots[K])/FMath::Max<int64>(1,R.SlotTotal));
    UE_LOG(LogTemp,Display,TEXT("Folk self lab %s memory_slots total=%lld holders=%lld full=%.3f by_row:%s"),*Label,R.SlotTotal,R.Holders,double(R.FullHolders)/FMath::Max<int64>(1,R.Holders),*Slots);
    static const TCHAR* Bands[]={TEXT("under6"),TEXT("6to13"),TEXT("14to44"),TEXT("45up")};
    auto ActWord=[](int Act){return Act<SelfActs?FolkDoing(Act):Act==SelfActs?TEXT("between tasks"):TEXT("never hurt");};
    for(int B=0;B<4;B++){
        FString Acts;int64 All=0;
        TArray<TPair<int,int64>> List;
        for(const auto& H:R.Hurt)if(H.Key%4==B){List.Add({H.Key/4,H.Value});All+=H.Value;}
        List.Sort([](const TPair<int,int64>& X,const TPair<int,int64>& Y){return X.Value>Y.Value;});
        for(const auto& L:List)Acts+=FString::Printf(TEXT(" %s=%lld"),ActWord(L.Key),L.Value);
        FString Deaths;
        for(const auto& H:R.DeathAct)if(H.Key%4==B)Deaths+=FString::Printf(TEXT(" %s=%lld"),ActWord(H.Key/4),H.Value);
        UE_LOG(LogTemp,Display,TEXT("Folk self lab %s injuries age=%s person_years=%.0f injuries=%lld per_kpy=%.1f injury_deaths=%lld per_kpy=%.2f by_act:%s | deaths_by_last_hurt_act:%s"),
            *Label,Bands[B],R.PersonYears[B],All,All*1000./FMath::Max(1.,R.PersonYears[B]),R.InjuryDeaths[B],R.InjuryDeaths[B]*1000./FMath::Max(1.,R.PersonYears[B]),*Acts,*Deaths);
    }
    UE_LOG(LogTemp,Display,TEXT("Folk self lab %s teachers top_tenth=%d asks_per_year=%.2f others=%d asks_per_year=%.2f most_regarded_teacher: %s"),
        *Label,R.TopTeachers,R.TopTeacherAsksPerYear/FMath::Max(1,R.TopTeachers),R.Others,R.OtherAsksPerYear/FMath::Max(1,R.Others),*R.MostRegardedTeacher);
    UE_LOG(LogTemp,Display,TEXT("Folk self lab %s life_memories formed_by_the_living=%lld still_held=%.3f"),*Label,R.Formed,double(R.Kept)/FMath::Max<int64>(1,R.Formed));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkSelfCheck,"Godgame.Genesis.FolkSelf",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkSelfCheck::RunTest(const FString& Params)
{
    const auto& Rules=FFolkRules::Shared();
    if(!TestTrue(TEXT("Folk rules load with esteem and a sheet"),Rules.Valid&&Rules.Ties.Active&&Rules.Ties.StandingEsteem&&Rules.Sheet.Stats.Num()==6))return false;
    const auto& X=Rules.Ties;
    const auto& NoSelf=FFolkRules::From(TEXT("SoulsLab/NoSelf"));
    if(!TestTrue(TEXT("The NoSelf control loads and counts regard"),NoSelf.Valid&&!NoSelf.Ties.StandingEsteem))return false;
    // k. Bad data in the new fields and files fails with the file, the row and the field.
    {
        FString Stats,Ties,Needs,MindText,Error;
        const FString Dir=FPaths::ProjectContentDir()/TEXT("Seed/Souls/");
        if(!TestTrue(TEXT("Self files read"),FFileHelper::LoadFileToString(Stats,*(Dir+TEXT("folk-stats.json")))&&FFileHelper::LoadFileToString(Ties,*(Dir+TEXT("folk-ties.json")))&&
            FFileHelper::LoadFileToString(Needs,*(Dir+TEXT("folk-needs.json")))&&FFileHelper::LoadFileToString(MindText,*(Dir+TEXT("folk-mind.json")))))return false;
        auto TraitOf=[&](const FString& N){return Rules.Heredity.Traits.IndexOfByPredicate([&](const FFolkTrait& T){return T.Id==N;});};
        auto CapacityOf=[&](const FString& N){return Rules.Body.Capacity(N);};
        auto OptionOf=[&](const FString& N){return Rules.Policy.Find(N);};
        auto ActOf=[](const FString& N){return FFolkRules::ActIndex(N);};
        auto GodActOf=[&](const FString& N){return Rules.Acts.IndexOfByPredicate([&](const FFolkActRow& A){return A.Id==N;});};
        struct FCase {int File;const TCHAR* From;const TCHAR* To;const TCHAR* Expect;};
        const FCase Cases[]={
            {0,TEXT("\"traits\": { \"strength\""),TEXT("\"traits\": { \"strenth\""),TEXT("folk-stats.json: might: traits.strenth: unknown trait")},
            {0,TEXT("\"capacities\": { \"handling\": 1, \"moving\""),TEXT("\"capacities\": { \"handlin\": 1, \"moving\""),TEXT("folk-stats.json: might: capacities.handlin: unknown capacity")},
            {0,TEXT("\"label\": \"Might\","),TEXT(""),TEXT("folk-stats.json: might: label: missing")},
            {0,TEXT("\"perUnit\": 20, \"range\": [ 1, 20 ] },\n"),TEXT("\"perUnit\": 20, \"range\": [ 20, 1 ] },\n"),TEXT("folk-stats.json: might: range:")},
            {0,TEXT("{ \"from\": 140, \"word\": \"skilled\" }"),TEXT("{ \"from\": 40, \"word\": \"skilled\" }"),TEXT("folk-stats.json: calling rank 2: from: ranks must start in rising order")},
            {1,TEXT("\"counts\": \"esteem\""),TEXT("\"counts\": \"fame\""),TEXT("folk-ties.json: standing: counts:")},
            {1,TEXT("\"esteemShare\": 0.5"),TEXT("\"esteemShare\": 1.5"),TEXT("folk-ties.json: heirs: esteemShare:")},
            {1,TEXT("\"esteem\": 1.0"),TEXT("\"esteem\": 2.0"),TEXT("folk-ties.json: taught: esteem:")},
            {2,TEXT("\"label\": \"Food\", \"felt\": true"),TEXT("\"label\": \"Food\", \"felt\": 3"),TEXT("folk-needs.json: food: felt: needs true")},
            {3,TEXT("\"words\": ["),TEXT("\"wordz\": ["),TEXT("folk-mind.json: mood: words: needs 1 to 8 bands")},
        };
        auto Parse=[&](int File,const FString& Text,FString& Err){
            if(File==0){FFolkSheet Probe;return Probe.Parse(Text,TraitOf,CapacityOf,Err);}
            if(File==1){FFolkTies Probe;return Probe.Parse(Text,OptionOf,ActOf,GodActOf,Err);}
            if(File==2){FFolkMind Probe;return Probe.ParseNeeds(Text,ActOf,Err);}
            FFolkMind Probe;return Probe.ParseMind(Text,OptionOf,GodActOf,Err);
        };
        const FString* Texts[]={&Stats,&Ties,&Needs,&MindText};
        int Right=0,Count=0;
        for(const auto& C:Cases){
            const FString Changed=Texts[C.File]->Replace(C.From,C.To);
            Error.Reset();
            const bool Loaded=Parse(C.File,Changed,Error);
            const bool Ok=Changed!=*Texts[C.File]&&!Loaded&&Error.StartsWith(C.Expect);
            Right+=Ok;Count++;
            UE_LOG(LogTemp,Display,TEXT("Folk self bad_data expect=\"%s\" got=\"%s\" ok=%d"),C.Expect,Loaded?TEXT("loaded"):*Error,Ok);
        }
        {
            const bool Loaded=Parse(0,Stats.Left(Stats.Len()/2),Error);
            const bool Ok=!Loaded&&Error==TEXT("folk-stats.json: file: file: not JSON");
            Right+=Ok;Count++;
            UE_LOG(LogTemp,Display,TEXT("Folk self bad_data expect=\"folk-stats.json not JSON\" got=\"%s\" ok=%d"),Loaded?TEXT("loaded"):*Error,Ok);
        }
        TestEqual(TEXT("Every malformed self row fails with its file, row and field"),Right,Count);
        TestTrue(TEXT("The production self files parse"),Parse(0,Stats,Error)&&Parse(1,Ties,Error)&&Parse(2,Needs,Error)&&Parse(3,MindText,Error));
        // f. Labels come from data: a changed label is the label the rows carry.
        const auto& First=Rules.Mind.Needs[0];
        FFolkMind Relabel;
        const FString From=FString::Printf(TEXT("\"label\": \"%s\""),*First.Label);
        const bool Relabelled=Needs.Contains(From)&&Relabel.ParseNeeds(Needs.Replace(*From,TEXT("\"label\": \"Zest\"")),ActOf,Error)&&Relabel.Needs[0].Label==TEXT("Zest");
        FString Felt,NotFelt;
        for(const auto& N:Rules.Mind.Needs)(N.Felt?Felt:NotFelt)+=FString::Printf(TEXT(" %s(%s)"),*N.Id,*N.Label);
        UE_LOG(LogTemp,Display,TEXT("Folk self words felt:%s | not_felt:%s | relabelled=%d"),*Felt,*NotFelt,Relabelled);
        bool ContextUnfelt=true;
        for(const TCHAR* Id:{TEXT("craft"),TEXT("asker"),TEXT("neighbours"),TEXT("mentor")}){const int Row=Rules.Mind.Need(Id);ContextUnfelt&=Row>=0&&!Rules.Mind.Needs[Row].Felt;}
        bool MetersFelt=true;for(int K=0;K<Rules.Mind.Meters;K++)MetersFelt&=Rules.Mind.Needs[Rules.Mind.MeterRow[K]].Felt;
        TestTrue(TEXT("Need labels and felt flags come from the needs file; context rows are not felt"),Relabelled&&ContextUnfelt&&MetersFelt);
        // The mood word: one function, the data's bands, edge to edge.
        bool Bands=Rules.Mind.MoodWords.Num()>0;FString Words;
        for(int K=0;K<Rules.Mind.MoodWords.Num();K++){
            const auto& B=Rules.Mind.MoodWords[K];
            Bands&=FolkMoodWord(Rules,B.Key)==B.Value;
            if(K+1<Rules.Mind.MoodWords.Num())Bands&=FolkMoodWord(Rules,Rules.Mind.MoodWords[K+1].Key-1)==B.Value;
            Words+=FString::Printf(TEXT(" %d:%s"),B.Key,*B.Value);
        }
        UE_LOG(LogTemp,Display,TEXT("Folk self words mood_bands:%s ok=%d"),*Words,Bands);
        TestTrue(TEXT("The mood word follows the mind file's bands"),Bands);
    }

    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!World)return false;
    auto& P=*World;
    P.Director=true;
    // The game's own founding (-FolkLiveDay=N): FoundFolk calls Found(*this,FolkVillages,FolkMembers) on the world as it
    // loads; live folk are off under -unattended, so found the same way here before the gate resets the sky, advance to
    // day N and count child leaders with esteem and with whole regard; then compare with the lab's founding.
    int LiveDay=0;
    if(FParse::Value(FCommandLine::Get(),TEXT("FolkLiveDay="),LiveDay)&&LiveDay>0){
        const auto& Regard=FFolkRules::From(TEXT("SoulsLab/SelfRegard"));
        auto Print=[](const FFolkMap& M){uint32 H=0;for(const auto& V:M.Villages){H=HashCombine(H,GetTypeHash(V.Zone));for(const auto& F:V.Folk)H=HashCombine(H,HashCombine(GetTypeHash(F.Life.Id),GetTypeHash(F.Genes[0][0])));}return H;};
        uint32 LivePrint=0;
        const bool WasIn=P.InSystem;
        if(P.InSystem)P.CloseSystem(2); // the planet at its loaded date, ranges in place, as SettleFolk finds it
        UE_LOG(LogTemp,Display,TEXT("Folk self live_founding state was_in_system=%d world=%d system_days=%.2f ranges=%d"),WasIn,P.ActiveWorld,P.SystemDays,P.Ranges.Num());
        for(int Side=0;Side<2;Side++){
            FFolkMap M;
            M.Found(P,P.FolkVillages,P.FolkMembers,0,Side?&Regard:nullptr);
            if(!Side)LivePrint=Print(M);
            M.Advance(LiveDay);
            int Villages=0,ChildFirst=0,Top=0,ChildTop=0;FString Names;
            for(const auto& V:M.Villages){
                TArray<int> Order;for(int S=0;S<V.Folk.Num();S++)if(V.Folk[S].Alive())Order.Add(S);
                if(Order.IsEmpty())continue;
                Order.Sort([&V](int A,int B){return V.Folk[A].Standing>V.Folk[B].Standing||(V.Folk[A].Standing==V.Folk[B].Standing&&A<B);});
                Villages++;
                if(!M.Adult(V.Folk[Order[0]])){ChildFirst++;if(Names.Len()<300)Names+=FString::Printf(TEXT(" %s aged %d standing %d;"),*FolkName(M.Catalogue(),V,V.Folk[Order[0]].Life.Id),M.Age(V.Folk[Order[0]])/FMath::Max(1,M.DaysPerYear),V.Folk[Order[0]].Standing);}
                for(int K=0;K<4&&K<Order.Num();K++){Top++;ChildTop+=!M.Adult(V.Folk[Order[K]]);}
            }
            UE_LOG(LogTemp,Display,TEXT("Folk self live_founding counts=%s villages=%d members=%d day=%d year=%d living=%d villages_led_by_a_child=%d/%d children_in_top4=%d/%d%s"),
                Side?TEXT("regard"):TEXT("esteem"),P.FolkVillages,P.FolkMembers,M.Day,M.Day/FMath::Max(1,M.DaysPerYear)+1,M.Living(),ChildFirst,Villages,ChildTop,Top,*Names);
        }
        FFolkMap Lab;
        {
            if(!P.InSystem)P.OpenSystem();
            auto Held=MoveTemp(P.Ranges);
            P.SetDay(0.,true);P.CloseSystem(2);
            Lab.Found(P,SelfLab.Villages,SelfLab.Members,0);
            P.OpenSystem();P.Ranges=MoveTemp(Held);
        }
        UE_LOG(LogTemp,Display,TEXT("Folk self live_founding same_as_lab_salt0=%d (live print %08x, lab print %08x, lab villages=%d)"),Print(Lab)==LivePrint,LivePrint,Print(Lab),Lab.Villages.Num());
    }
    if(!P.InSystem)P.OpenSystem();
    auto SavedRanges=MoveTemp(P.Ranges);
    ON_SCOPE_EXIT{P.OpenSystem();P.Ranges=MoveTemp(SavedRanges);};
    P.SetDay(0.,true);P.CloseSystem(2);
    FFolkMap Small;
    if(!TestTrue(TEXT("A small map founds"),Small.Found(P,SelfLab.Small,SelfLab.Members)>0&&Small.Valid()))return false;
    const int Year=Small.DaysPerYear;

    // b. Esteem, row by row: a positive move toward the other carries the row's share (times the doer's presence),
    // fades with the regard, and an heir receives the data's share of it.
    {
        int Rows=0,Right=0,Fades=0,FadeRight=0;
        for(const auto& E:X.Events){
            if(E.Toward!=ETieToward::Other||E.Amount<=0||TieAlone(E.On)||E.On==ETieEvent::Act)continue;
            FFolkMap M=Small;
            auto& V=M.Villages[0];
            int A=0,B=0;
            if(!SelfStrangers(M,V,A,B))break;
            const int Holder=E.Holder==ETieRole::Doer?A:B,Other=E.Holder==ETieRole::Doer?B:A;
            M.Happen(V,E.On,A,B,1,1.,E.Act);
            const FFolkTie* T=SelfTie(V,V.Folk[Holder].Life.Id,V.Folk[Other].Life.Id);
            if(!T)continue; // a row this pair does not meet (need, kin): not counted
            // Other rows of the same event toward the same pair would mix shares: count them.
            int Same=0;double Share=0;
            for(const auto& O:X.Events)if(O.On==E.On&&O.Toward==ETieToward::Other&&O.Holder==E.Holder&&O.Amount>0&&(E.On!=ETieEvent::Act||O.Act==E.Act)){Same++;Share=FMath::Max(Share,O.Esteem);}
            const int S=M.Stored(V.Folk[Holder],*T),Es=M.Esteem(V.Folk[Holder],*T);
            const double K=M.Scale(V.Folk[Other],EFolkScale::Esteem);
            const double Want=FMath::Min(double(S),S*E.Esteem*K);
            const bool Ok=Same==1?FMath::Abs(Es-Want)<=FMath::Max(1.,S/200.):(Es>=0&&Es<=S&&(Es>0)==(Share>0));
            Rows++;Right+=Ok;
            // Fading: the esteem keeps its share of the regard as both fade.
            const FFolkTie Copy=*T;
            M.Day+=SelfLab.FadeDays;
            const int S2=M.Stored(V.Folk[Holder],Copy),E2=M.Esteem(V.Folk[Holder],Copy);
            M.Day-=SelfLab.FadeDays;
            const bool FadeOk=S2<=S&&E2<=Es&&(S2==0||FMath::Abs(double(E2)/S2-double(Es)/FMath::Max(1,S))<=1.5/FMath::Max(1,S2)+1./255);
            Fades++;FadeRight+=FadeOk;
            UE_LOG(LogTemp,Display,TEXT("Folk self esteem row=%s share=%.2f presence=%.3f stored=%d esteem=%d want=%.1f rows_on_pair=%d ok=%d faded_%dd stored=%d esteem=%d fade_ok=%d"),
                *E.Id,E.Esteem,K,S,Es,Want,Same,Ok,SelfLab.FadeDays,S2,E2,FadeOk);
        }
        TestTrue(TEXT("Every event row carries its esteem share"),Rows>0&&Right==Rows);
        TestTrue(TEXT("Esteem fades with the regard"),Fades>0&&FadeRight==Fades);
        // Heirs: a third person's regard toward a parent passes to the child by the heirs share, its esteem by the esteem share too.
        FFolkMap M=Small;
        auto& V=M.Villages[0];
        int Dead=-1,Heir=-1,Third=-1;
        for(int S=0;S<V.Folk.Num()&&Heir<0;S++){
            const auto& C=V.Folk[S];
            if(!C.Alive()||!C.Life.Parent)continue;
            for(int Q=0;Q<V.Folk.Num();Q++)if(V.Folk[Q].Alive()&&V.Folk[Q].Life.Id==C.Life.Parent){Dead=Q;Heir=S;break;}
        }
        for(int S=0;S<V.Folk.Num()&&Dead>=0;S++)if(V.Folk[S].Alive()&&M.Adult(V.Folk[S])&&V.Folk[S].House!=V.Folk[Dead].House&&!M.Kin(V,V.Folk[S],V.Folk[Dead])){Third=S;break;}
        bool HeirOk=false;int S0=0,E0=0,S1=0,E1=0;
        if(Heir>=0&&Third>=0){
            M.Tie(V,Third,V.Folk[Dead].Life.Id,600,Dead,400);
            const FFolkTie* T=SelfTie(V,V.Folk[Third].Life.Id,V.Folk[Dead].Life.Id);
            S0=T?M.Stored(V.Folk[Third],*T):0;E0=T?M.Esteem(V.Folk[Third],*T):0;
            TSet<int32> Had;for(const auto& T0:V.TiesOf(V.Folk[Third].Life.Id))Had.Add(T0.Target);
            M.Inherit(V,Dead);
            int32 HeirId=0; // the first heir (a partner before a child): the one new person Third now holds a tie toward
            for(const auto& T1:V.TiesOf(V.Folk[Third].Life.Id))if(!Had.Contains(T1.Target)&&TieKind(T1.Target)==ETieTarget::Person)HeirId=T1.Target;
            const FFolkTie* H=HeirId?SelfTie(V,V.Folk[Third].Life.Id,HeirId):nullptr;
            S1=H?M.Stored(V.Folk[Third],*H):0;E1=H?M.Esteem(V.Folk[Third],*H):0;
            const double WantS=S0*X.RegardShare,WantE=FMath::Min(WantS,E0*X.RegardShare*X.HeirEsteem);
            HeirOk=H&&FMath::Abs(S1-WantS)<=1&&FMath::Abs(E1-WantE)<=FMath::Max(1.,WantS/200.);
            UE_LOG(LogTemp,Display,TEXT("Folk self heir regard_share=%.2f esteem_share=%.2f toward_dead stored=%d esteem=%d toward_heir stored=%d (want %.1f) esteem=%d (want %.1f) ok=%d"),
                X.RegardShare,X.HeirEsteem,S0,E0,S1,WantS,E1,WantE,HeirOk);
        }
        TestTrue(TEXT("An heir receives the data's share of the regard and of its esteem"),HeirOk);
    }
    // b. Standing is the sum of others' esteem, 0 wrong; c. data counts regard in the control.
    FFolkMap Grown;
    Grown.Found(P,SelfLab.Villages,SelfLab.Members,0);
    Grown.Advance(Year);
    {
        int64 People=0,Wrong=0,Ties=0,EsteemSum=0,RegardSum=0;
        for(auto& V0:Grown.Villages){
            FSettlement V=V0;
            Grown.RefreshStanding(V);
            TMap<int32,int64> Sum;
            for(const auto& H:V.Folk){
                if(!H.Alive()||!(H.Flags&FFolk::TieFlag))continue;
                for(const auto& T:V.TiesOf(H.Life.Id)){
                    if(TieKind(T.Target)!=ETieTarget::Person||!FFolkMap::Linked(V,T.Slot,T.Target))continue;
                    const int S=Grown.Stored(H,T);
                    Sum.FindOrAdd(T.Target)+=Grown.Esteem(H,T);Ties++;EsteemSum+=Grown.Esteem(H,T);RegardSum+=FMath::Max(0,S);
                }
            }
            for(const auto& F:V.Folk)if(F.Alive()){People++;Wrong+=F.Standing!=FMath::Clamp<int64>(Sum.FindRef(F.Life.Id),-MAX_int16,MAX_int16);}
        }
        UE_LOG(LogTemp,Display,TEXT("Folk self standing people=%lld wrong=%lld person_ties=%lld esteem_share_of_positive_regard=%.3f"),People,Wrong,Ties,double(EsteemSum)/FMath::Max<int64>(1,RegardSum));
        TestTrue(TEXT("Standing equals the sum of others' esteem"),People>0&&Wrong==0);
    }
    // d. The stat sheet: the formula for every living person, now at most inborn, the costliest mark named, deciles.
    {
        const auto& Sheet=Rules.Sheet;
        int64 People=0,Wrong=0,Over=0,Marked=0,MarkWrong=0,Callings=0;
        TArray<TArray<int>> Points;Points.SetNum(Sheet.Stats.Num());
        TArray<FFolkStat> Stats;
        FString Example;
        for(const auto& V:Grown.Villages)for(const auto& F:V.Folk){
            if(!F.Alive())continue;
            People++;
            FolkSheet(Grown,V,F,Stats);
            const FFolkBody* B=Grown.BodyOf(F);
            const auto Marks=V.MarksOf(F.Life.Id);
            for(int I=0;I<Sheet.Stats.Num();I++){
                const auto& Row=Sheet.Stats[I];const auto& S=Stats[I];
                double Sum=0,W=0;for(const auto& T:Row.Traits){Sum+=T.Value*Grown.Trait(F,T.Key);W+=T.Value;}
                const double Inborn=W>0?Sum/W:1.;
                double C=0,CW=0;if(B)for(const auto& Cp:Row.Capacities){C+=Cp.Value*B->Cap[Cp.Key]/255.;CW+=Cp.Value;}
                const double Now=Inborn*(CW>0?C/CW:1.);
                Wrong+=FMath::Abs(S.Inborn-Inborn)>1e-9||FMath::Abs(S.Now-Now)>1e-9||S.InbornPoints!=Sheet.Points(Row,Inborn)||S.NowPoints!=Sheet.Points(Row,Now);
                Over+=S.Now>S.Inborn+1e-12;
                Points[I].Add(S.NowPoints);
                if(S.Mark>=0){
                    Marked++;
                    MarkWrong+=!Marks.IsValidIndex(S.Mark)||FolkStatWhy(Grown,V,F,S).IsEmpty();
                    if(Example.IsEmpty())Example=FString::Printf(TEXT("%s: %s %d of %d (%s)"),*FolkName(Rules,V,F.Life.Id),*Row.Label,S.NowPoints,S.InbornPoints,*FolkStatWhy(Grown,V,F,S));
                }else MarkWrong+=S.Now<S.Inborn-1e-9&&!Marks.IsEmpty()&&S.NowPoints<S.InbornPoints; // held back by marks, yet none named
            }
            Callings+=!FolkCalling(Rules,F).IsEmpty();
        }
        FString Deciles;
        for(int I=0;I<Sheet.Stats.Num();I++){
            auto& L=Points[I];L.Sort();
            Deciles+=FString::Printf(TEXT(" %s:"),*Sheet.Stats[I].Label);
            for(int D=1;D<10;D++)Deciles+=FString::Printf(TEXT("%s%d"),D>1?TEXT("/"):TEXT(""),L.IsEmpty()?0:L[L.Num()*D/10]);
        }
        UE_LOG(LogTemp,Display,TEXT("Folk self sheet people=%lld formula_wrong=%lld now_over_inborn=%lld stats_with_a_costly_mark=%lld mark_wrong=%lld with_a_calling=%.3f example=\"%s\""),
            People,Wrong,Over,Marked,MarkWrong,double(Callings)/FMath::Max<int64>(1,People),*Example);
        UE_LOG(LogTemp,Display,TEXT("Folk self sheet deciles (points, 10..90):%s"),*Deciles);
        TestTrue(TEXT("Every stat follows its row's formula; now is at most inborn; the costly mark is named"),People>0&&!Wrong&&!Over&&!MarkWrong&&Marked>0);
        // No rule reads a stat, a calling, a mood word or a name: the rule sources never call the words functions.
        const FString Src=FPaths::ProjectDir()/TEXT("Source/Godgame/");
        int Hits=0;FString Where;
        for(const TCHAR* File:{TEXT("Folk.cpp"),TEXT("FolkTies.cpp"),TEXT("FolkMind.cpp"),TEXT("FolkGenes.cpp"),TEXT("FolkBody.cpp"),TEXT("FolkLive.cpp"),TEXT("Folk.h"),TEXT("FolkTies.h"),TEXT("FolkMind.h"),TEXT("FolkGenes.h"),TEXT("FolkBody.h")}){
            FString Text;
            if(!FFileHelper::LoadFileToString(Text,*(Src+File))){Hits++;Where+=FString::Printf(TEXT(" %s(unread)"),File);continue;}
            for(const TCHAR* Word:{TEXT("FolkSheet("),TEXT("NowPoints"),TEXT("InbornPoints"),TEXT("FolkCalling"),TEXT("FolkMoodWord"),TEXT("FolkName("),TEXT("FolkStatWhy")})
                if(Text.Contains(Word,ESearchCase::CaseSensitive)){Hits++;Where+=FString::Printf(TEXT(" %s:%s"),File,Word);}
        }
        UE_LOG(LogTemp,Display,TEXT("Folk self source_scan rule_files=11 hits=%d%s"),Hits,*Where);
        TestEqual(TEXT("No rule reads a stat's points, a calling, a mood word or a name"),Hits,0);
    }
    // e. Presence and memory: each moves its one rule the right way, and is neutral in the control; adding the keyed
    // genes moves no founder's other genes.
    {
        const int Pres=Rules.Heredity.Traits.IndexOfByPredicate([](const FFolkTrait& T){return T.Id==TEXT("presence");});
        const int Mem=Rules.Heredity.Traits.IndexOfByPredicate([](const FFolkTrait& T){return T.Id==TEXT("memory");});
        // Presence: the esteem a deed earns, for the lowest and highest presence doer of the same deed.
        const int Thanks=X.Events.IndexOfByPredicate([](const FTieEventRow& E){return E.Esteem>0&&E.Toward==ETieToward::Other&&!TieAlone(E.On)&&E.On!=ETieEvent::Act;});
        double Ratio[2]{};double Pk[2]{};
        bool PresOk=Pres>=0&&Thanks>=0;
        if(PresOk){
            const auto& E=X.Events[Thanks];
            auto& V0=Small.Villages[0];
            int Lo=-1,Hi=-1;
            for(int S=0;S<V0.Folk.Num();S++)if(V0.Folk[S].Alive()&&Small.Adult(V0.Folk[S])){
                const double K=Small.Scale(V0.Folk[S],EFolkScale::Esteem);
                if(Lo<0||K<Small.Scale(V0.Folk[Lo],EFolkScale::Esteem))Lo=S;
                if(Hi<0||K>Small.Scale(V0.Folk[Hi],EFolkScale::Esteem))Hi=S;
            }
            for(int Side=0;Side<2;Side++){
                FFolkMap M=Small;auto& V=M.Villages[0];
                const int Doer=E.Holder==ETieRole::Done?(Side?Hi:Lo):-1; // the one esteemed is the other party
                int Mate=-1;
                for(int S=0;S<V.Folk.Num();S++)if(S!=Lo&&S!=Hi&&V.Folk[S].Alive()&&M.Adult(V.Folk[S])&&!M.Kin(V,V.Folk[S],V.Folk[Side?Hi:Lo])&&V.Folk[S].House!=V.Folk[Side?Hi:Lo].House){Mate=S;break;}
                if(Doer<0||Mate<0){PresOk=false;break;}
                M.Happen(V,E.On,Doer,Mate,1,1.,E.Act);
                const FFolkTie* T=SelfTie(V,V.Folk[Mate].Life.Id,V.Folk[Doer].Life.Id);
                const int S=T?M.Stored(V.Folk[Mate],*T):0;
                Ratio[Side]=S?double(M.Esteem(V.Folk[Mate],*T))/S:0;Pk[Side]=M.Scale(V.Folk[Doer],EFolkScale::Esteem);
            }
            PresOk&=Pk[1]>Pk[0]&&Ratio[1]>Ratio[0];
        }
        // Memory: a long memory feels the same row for longer.
        int LastsLo=0,LastsHi=0,Row=Rules.Mind.Memories.IsEmpty()?-1:0;double MLo=1,MHi=1;
        if(Mem>=0&&Row>=0){
            const auto& V=Small.Villages[0];int Lo=-1,Hi=-1;
            for(int S=0;S<V.Folk.Num();S++)if(V.Folk[S].Alive()){
                if(Lo<0||Small.MemoryFactor(V.Folk[S])<Small.MemoryFactor(V.Folk[Lo]))Lo=S;
                if(Hi<0||Small.MemoryFactor(V.Folk[S])>Small.MemoryFactor(V.Folk[Hi]))Hi=S;
            }
            MLo=Small.MemoryFactor(V.Folk[Lo]);MHi=Small.MemoryFactor(V.Folk[Hi]);
            LastsLo=Small.Lasts(V.Folk[Lo],Row);LastsHi=Small.Lasts(V.Folk[Hi],Row);
        }
        const bool MemOk=Mem>=0&&MHi>MLo&&LastsHi>LastsLo;
        // The control: every factor 1 to the fourth place, so lasts are the rows' own and esteem is counted as regard anyway.
        FFolkMap Control;
        Control.Found(P,SelfLab.Small,SelfLab.Members,0,&NoSelf);
        int Off=0,People=0;
        for(const auto& V:Control.Villages)for(const auto& F:V.Folk)if(F.Alive()){
            People++;
            Off+=FMath::Abs(Control.Scale(F,EFolkScale::Esteem)-1.)>1e-3;
            for(int R=0;R<NoSelf.Mind.Memories.Num();R++)Off+=Control.Lasts(F,R)!=NoSelf.Mind.Memories[R].Lasts;
        }
        // Founders' genes with and without the new rows (SoulsLab/NoSelfGenes drops presence, memory, mien and recall).
        const auto& Old=FFolkRules::From(TEXT("SoulsLab/NoSelfGenes"));
        FFolkMap A,B;
        A.Found(P,SelfLab.Villages,SelfLab.Members,3);
        B.Found(P,SelfLab.Villages,SelfLab.Members,3,&Old);
        int Founders=0,Moved=0;
        for(int I=0;I<A.Villages.Num()&&I<B.Villages.Num();I++){
            const auto& VA=A.Villages[I];const auto& VB=B.Villages[I];
            for(int S=0;S<VA.Folk.Num()&&S<VB.Folk.Num();S++){
                Founders++;
                bool Same=VA.Folk[S].Life.Id==VB.Folk[S].Life.Id;
                for(int G=0;G<Old.Heredity.Genes.Num();G++){
                    const int GA=Rules.Heredity.Genes.IndexOfByPredicate([&](const FFolkGene& X0){return X0.Id==Old.Heredity.Genes[G].Id;});
                    Same&=GA>=0&&VA.Folk[S].Genes[GA][0]==VB.Folk[S].Genes[G][0]&&VA.Folk[S].Genes[GA][1]==VB.Folk[S].Genes[G][1];
                }
                Moved+=!Same;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk self traits presence low=%.3f esteem_share=%.3f high=%.3f esteem_share=%.3f ok=%d | memory low=%.3f lasts=%d high=%.3f lasts=%d ok=%d | control people=%d off=%d | founders=%d genes_moved=%d valid_old=%d"),
            Pk[0],Ratio[0],Pk[1],Ratio[1],PresOk,MLo,LastsLo,MHi,LastsHi,MemOk,People,Off,Founders,Moved,Old.Valid);
        TestTrue(TEXT("Presence scales the esteem a deed earns"),PresOk);
        TestTrue(TEXT("Memory scales how long a feeling lasts"),MemOk);
        TestTrue(TEXT("Both traits are neutral in the control"),People>0&&Off==0);
        TestTrue(TEXT("Adding the keyed gene rows moves no founder's other genes"),Old.Valid&&Founders>0&&Moved==0);
    }
    // f. Words: sentences carry amounts; memory rows have the other end's wording; visits are day events, one per visit.
    {
        const auto& V=Small.Villages[0];
        int A=0,B=0;SelfStrangers(Small,V,A,B);
        FFolkEvent G;G.Kind=EFolkEvent::Given;G.Who=V.Folk[A].Life.Id;G.Whom=V.Folk[B].Life.Id;G.Amount=3.f;
        FFolkEvent Rf=G;Rf.Kind=EFolkEvent::Refused;Rf.Amount=2.4f;
        FFolkEvent Tk=G;Tk.Kind=EFolkEvent::Taken;
        const FString Gw=FolkEventWords(Small,V,G),Rw=FolkEventWords(Small,V,Rf),Tw=FolkEventWords(Small,V,Tk);
        const bool Amounts=Gw.Contains(TEXT("3.0 food"))&&Rw.Contains(TEXT("2.4 food"))&&Tw.Contains(TEXT("3.0 food"));
        int About=0,Other=0;
        for(const auto& R:Rules.Mind.Memories)if(R.About==EMemoryAbout::Other){About++;Other+=R.Other.Contains(TEXT("{holder}"));}
        FFolkMap M=Small;
        int64 Days=0,DayVisits=0;const int64 Before=M.Stats.Visits;
        for(int D=0;D<SelfLab.Visits;D++){
            M.Advance(M.Day+1);Days++;
            for(const auto& W:M.Villages)for(const auto& E:W.LatestDayEvents())DayVisits+=E.Kind==EFolkEvent::Visited;
        }
        const int64 Visits=M.Stats.Visits-Before;
        FString Remembered;
        for(const auto& W:M.Villages){
            for(const auto& Mem:W.Memories)if(Rules.Mind.Memories.IsValidIndex(Mem.Row)&&!Rules.Mind.Memories[Mem.Row].Other.IsEmpty()){Remembered=FolkRememberedBy(Rules,W,Mem);break;}
            if(!Remembered.IsEmpty())break;
        }
        UE_LOG(LogTemp,Display,TEXT("Folk self words given=\"%s\" refused=\"%s\" taken=\"%s\" about_other_rows=%d with_other_wording=%d example_other_end=\"%s\" days=%lld visits=%lld visited_day_events=%lld"),
            *Gw,*Rw,*Tw,About,Other,*Remembered,Days,Visits,DayVisits);
        TestTrue(TEXT("Event sentences carry amounts"),Amounts);
        TestTrue(TEXT("Every memory about another person has the other end's wording"),About>0&&Other==About&&!Remembered.IsEmpty());
        TestTrue(TEXT("Visits are day events, one per visit begun"),Visits>0&&DayVisits==Visits);
    }
    // i. One worker against every worker: identical bytes; the record's size.
    {
        FFolkMap One,Every;
        One.Found(P,SelfLab.Villages,SelfLab.Members,1);Every=One;
        One.Threads=1;Every.Threads=FTaskGraphInterface::Get().GetNumWorkerThreads()+1;
        One.Advance(Year);Every.Advance(Year);
        const TArray<uint8> Ba=SelfBytes(One),Bb=SelfBytes(Every);
        int Living=0;for(const auto& V:One.Villages)Living+=V.Living;
        int64 TieBytes=0,MarkBytes=0,MemBytes=0;
        for(const auto& V:One.Villages){TieBytes+=V.Ties.Num()*sizeof(FFolkTie);MemBytes+=V.Memories.Num()*sizeof(FFolkMemory);}
        UE_LOG(LogTemp,Display,TEXT("Folk self workers one=%d every=%d identical=%d bytes=%d sizeof_folk=%d sizeof_tie=%d living=%d ties_bytes_per_person=%.1f memory_bytes_per_person=%.1f save_bytes_per_person=%.1f"),
            One.Threads,Every.Threads,Ba==Bb,Ba.Num(),int(sizeof(FFolk)),int(sizeof(FFolkTie)),Living,double(TieBytes)/FMath::Max(1,Living),double(MemBytes)/FMath::Max(1,Living),double(Ba.Num())/FMath::Max(1,Living));
        TestTrue(TEXT("One worker and every worker give the same bytes"),Ba==Bb&&Ba.Num()>0);
        TestTrue(TEXT("A tie stays 16 bytes and a person within 256"),sizeof(FFolkTie)==16&&sizeof(FFolk)<=256);
    }

    // Mood by village year (-FolkMoodYears=N with -FolkLabSalts): the mean and deciles each year, split into the base,
    // each need row's loss and the felt memories, with each mood row's mean level. A lab measure, not an assertion.
    int MoodYears=0;
    if(FParse::Value(FCommandLine::Get(),TEXT("FolkMoodYears="),MoodYears)&&MoodYears>0){
        FString List=TEXT("3,4,5,6");
        FParse::Value(FCommandLine::Get(),TEXT("FolkLabSalts="),List,false);
        TArray<FString> Salts;List.ParseIntoArray(Salts,TEXT(","));
        const auto& Data=FolkLabRules();
        const auto& Mind=Data.Mind;
        if(!TestTrue(TEXT("Mood lab data loads with a mind"),Data.Valid&&Mind.Active))return false;
        const int Rows=Mind.MoodRows.Num();
        struct FYear { TArray<int> Moods; TArray<double> Loss,Level; TArray<int64> Full; double Memory=0,Grieving=0,Cold=0,Unbedded=0,Living=0;int64 N=0,Adults=0,Children=0,VillageSamples=0,Discoveries=0,Lessons=0,Visits=0,Made=0,Villages=0,ChildFirst=0,Top4=0,ChildTop4=0; };
        const int Traits=Data.Heredity.Traits.Num();
        TArray<TArray<double>> Founders,BornYear5;Founders.SetNum(Traits);BornYear5.SetNum(Traits);
        TArray<FYear> Years;Years.SetNum(MoodYears);
        for(auto& Y:Years){Y.Loss.SetNumZeroed(Rows);Y.Level.SetNumZeroed(Rows);Y.Full.SetNumZeroed(Rows);}
        constexpr int Every=5; // local days between samples
        for(const auto& SaltText:Salts){
            FFolkMap M;
            M.Found(P,SelfLab.Villages,SelfLab.Members,FCString::Atoi(*SaltText),&Data);
            const int Yr=FMath::Max(1,M.DaysPerYear);
            TArray<int64> Counts;Counts.SetNumZeroed(M.Villages.Num()*4); // per village: discoveries, lessons, visits, made (a hook runs on its village's worker)
            M.Told=[&](const FSettlement& V,const FFolkEvent& E){
                const int I=int(&V-M.Villages.GetData())*4;
                switch(E.Kind){case EFolkEvent::Discovery:Counts[I]++;break;case EFolkEvent::Lesson:Counts[I+1]++;break;case EFolkEvent::Visited:Counts[I+2]++;break;case EFolkEvent::Made:Counts[I+3]++;break;default:break;}
            };
            ON_SCOPE_EXIT{M.Told=nullptr;};
            for(const auto& V:M.Villages)for(const auto& F:V.Folk)if(F.Alive())for(int T=0;T<Traits;T++)Founders[T].Add(M.Trait(F,T));
            bool Took5=false;
            while(M.Day<MoodYears*Yr){
                M.Advance(M.Day+Every);
                auto& Y=Years[FMath::Min(MoodYears-1,(M.Day-1)/Yr)];
                for(int I=0;I<M.Villages.Num();I++){Y.Discoveries+=Counts[I*4];Y.Lessons+=Counts[I*4+1];Y.Visits+=Counts[I*4+2];Y.Made+=Counts[I*4+3];}
                FMemory::Memzero(Counts.GetData(),Counts.Num()*sizeof(int64));
                if(!Took5&&M.Day>=6*Yr){
                    Took5=true;
                    for(const auto& V:M.Villages)for(const auto& F:V.Folk)if(F.Alive()&&F.Life.Born>=4*Yr&&F.Life.Born<5*Yr)for(int T=0;T<Traits;T++)BornYear5[T].Add(M.Trait(F,T));
                }
                // Who leads: each village's most regarded and top four, and how many are children.
                for(const auto& V:M.Villages){
                    TArray<int> Order;for(int S=0;S<V.Folk.Num();S++)if(V.Folk[S].Alive())Order.Add(S);
                    if(Order.IsEmpty())continue;
                    Order.Sort([&V](int A,int B){return V.Folk[A].Standing>V.Folk[B].Standing||(V.Folk[A].Standing==V.Folk[B].Standing&&A<B);});
                    Y.Villages++;Y.ChildFirst+=!M.Adult(V.Folk[Order[0]]);
                    for(int K=0;K<4&&K<Order.Num();K++){Y.Top4++;Y.ChildTop4+=!M.Adult(V.Folk[Order[K]]);}
                }
                for(const auto& V:M.Villages){if(V.Living){Y.Unbedded+=1.-FMath::Min(1.,V.Beds/V.Living);Y.Living+=V.Living;Y.VillageSamples++;}}
                for(const auto& V:M.Villages)for(const auto& F:V.Folk){
                    if(!F.Alive())continue;
                    const int Mood=M.MoodOf(V,F);
                    int Needs=FMath::RoundToInt(Mind.MoodBase);
                    for(int K=0;K<Rows;K++){
                        const auto& Nr=Mind.Needs[Mind.MoodRows[K]];
                        const int Level=M.Need(V,F,Mind.MoodRows[K]);
                        const int Lost=Level>Nr.MoodFrom?FMath::RoundToInt(Nr.Mood*(Level-Nr.MoodFrom)/double(1000-Nr.MoodFrom)):0;
                        Needs-=Lost;Y.Loss[K]+=Lost;Y.Level[K]+=Level;Y.Full[K]+=Level>=1000;
                    }
                    const int Felt=Mood-Needs; // what memories add (the rest of the sum)
                    Y.Memory+=Felt;Y.Grieving+=Felt<0;
                    Y.Moods.Add(Mood);Y.N++;Y.Cold+=F.Cold*1000./255;(M.Adult(F)?Y.Adults:Y.Children)++;
                }
            }
        }
        // How different people are: each trait's multiplier deciles over the founders and over those born in year 5.
        for(int T=0;T<Traits;T++){
            const auto& Tr=Data.Heredity.Traits[T];
            auto Dec=[](TArray<double>& L){L.Sort();FString D;for(int K=1;K<10;K++)D+=FString::Printf(TEXT("%s%.3f"),K>1?TEXT("/"):TEXT(""),L.IsEmpty()?0.:L[L.Num()*K/10]);return D;};
            FString Genes;
            for(const auto& G:Data.Heredity.Genes)if(G.Weight[T])Genes+=FString::Printf(TEXT(" %s(%+.2f)"),*G.Id,G.Weight[T]/1000.);
            UE_LOG(LogTemp,Display,TEXT("Folk self trait_spread trait=%s scales=%s min=%.2f max=%.2f genes:%s founders=%d deciles=%s born_year5=%d deciles=%s"),
                *Tr.Id,SelfScales[int(Tr.Rule)],Tr.Min,Tr.Max,*Genes,Founders[T].Num(),*Dec(Founders[T]),BornYear5[T].Num(),*Dec(BornYear5[T]));
        }
        FString Head;for(int K=0;K<Rows;K++)Head+=FString::Printf(TEXT(" %s"),*Mind.Needs[Mind.MoodRows[K]].Id);
        UE_LOG(LogTemp,Display,TEXT("Folk self mood_years data=%s salts=%s base=%.0f rows:%s (loss = mean points lost; level = mean need level 0..1000; full = share at 1000)"),*Data.Folder,*List,Mind.MoodBase,*Head);
        for(int I=0;I<MoodYears;I++){
            auto& Y=Years[I];
            if(!Y.N)continue;
            Y.Moods.Sort();
            double Mean=0;for(const int X0:Y.Moods)Mean+=X0;Mean/=Y.N;
            FString Dec;for(int D=1;D<10;D++)Dec+=FString::Printf(TEXT("%s%d"),D>1?TEXT("/"):TEXT(""),Y.Moods[Y.Moods.Num()*D/10]);
            FString Parts;
            for(int K=0;K<Rows;K++)Parts+=FString::Printf(TEXT(" %s=-%.1f(lvl %.0f full %.2f)"),*Mind.Needs[Mind.MoodRows[K]].Id,Y.Loss[K]/Y.N,Y.Level[K]/Y.N,double(Y.Full[K])/Y.N);
            UE_LOG(LogTemp,Display,TEXT("Folk self mood_year year=%d samples=%lld adults=%.2f mean=%.2f deciles=%s memories=%+.2f grieving=%.3f |%s"),
                I+1,Y.N,double(Y.Adults)/Y.N,Mean,*Dec,Y.Memory/Y.N,Y.Grieving/Y.N,*Parts);
            const double PersonYears=double(Y.N)*Every/FMath::Max(1,Small.DaysPerYear);
            UE_LOG(LogTemp,Display,TEXT("Folk self leaders_year year=%d counts=%s village_samples=%lld child_most_regarded=%.4f children_in_top4=%.4f"),
                I+1,Data.Ties.StandingEsteem?TEXT("esteem"):TEXT("regard"),Y.Villages,double(Y.ChildFirst)/FMath::Max<int64>(1,Y.Villages),double(Y.ChildTop4)/FMath::Max<int64>(1,Y.Top4));
            UE_LOG(LogTemp,Display,TEXT("Folk self mood_cause year=%d living_per_village=%.0f without_a_bed=%.3f body_cold=%.0f per_person_year: discoveries=%.3f lessons=%.3f visits=%.3f made=%.3f"),
                I+1,Y.Living/FMath::Max<int64>(1,Y.VillageSamples),Y.Unbedded/FMath::Max<int64>(1,Y.VillageSamples),Y.Cold/Y.N,Y.Discoveries/PersonYears,Y.Lessons/PersonYears,Y.Visits/PersonYears,Y.Made/PersonYears);
        }
    }
    // The lab section: who leads and the four things seen in lives, data against NoSelf per salt.
    if(!FParse::Param(FCommandLine::Get(),TEXT("FolkLab"))){
        UE_LOG(LogTemp,Display,TEXT("Folk self lab skipped: add -FolkLab (and -FolkLabSalts, -FolkLabYears, -FolkData) for leaders, curiosity, memory slots, injuries and teachers"));
        return true;
    }
    FString List=TEXT("0,1,2");
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabSalts="),List,false);
    int Years=SelfLab.Years;
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabYears="),Years);
    TArray<FString> Salts;List.ParseIntoArray(Salts,TEXT(","));
    const auto& Data=FolkLabRules();
    if(!TestTrue(TEXT("Lab data folder loads"),Data.Valid))return false;
    FSelfRun Sum[2][2]; // [held-out][side]
    int Count[2]{};
    for(const auto& SaltText:Salts){
        const int Salt=FCString::Atoi(*SaltText);
        Count[Salt>=3]++;
        for(int Side=0;Side<2;Side++){
            FFolkMap M;
            M.Found(P,SelfLab.Villages,SelfLab.Members,Salt,Side?&NoSelf:&Data);
            FSelfRun R;R.Salt=Salt;
            RunSelf(M,Years*M.DaysPerYear,R);
            LogSelf(FString::Printf(TEXT("%s salt=%d %s"),Salt>=3?TEXT("heldout"):TEXT("tuning"),Salt,Side?TEXT("NoSelf"):*Data.Folder),R,Side?NoSelf:Data,1);
            Sum[Salt>=3][Side].Add(R);
        }
    }
    for(int G=0;G<2;G++)if(Count[G])for(int Side=0;Side<2;Side++)
        LogSelf(FString::Printf(TEXT("%s total %s"),G?TEXT("heldout"):TEXT("tuning"),Side?TEXT("NoSelf"):*Data.Folder),Sum[G][Side],Side?NoSelf:Data,Count[G]);
    return true;
}
}
#endif
