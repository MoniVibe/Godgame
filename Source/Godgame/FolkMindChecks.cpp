#include "Folk.h"
#include "FolkLab.h"
#include "FolkNames.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformTime.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "Misc/SecureHash.h"
#include "Misc/Crc.h"
#include "Async/TaskGraphInterfaces.h"
#include "Algo/StableSort.h"
FString FolkPoleWord(int Axis,bool Positive); // FolkView.cpp

// Mind gate (Godgame.Genesis.FolkMind): needs as rows, mood, memories and names. Its lab section runs behind -FolkLab
// (mind on against SoulsLab/NoMind, per salt), and one person's whole life behind
// -FolkLife=<person id|eldest|most-regarded|most-bereaved|most-vengeful|most-good|most-robbed>, written under Saved/Automation
// (most-vengeful and most-good: the living whose soul life moved furthest toward that pole).
namespace Biosphere
{
namespace
{
// Test setup numbers, test-only.
struct FMindLabLaw
{
    int Villages=40,Members=250; // gate and lab maps
    int Small=4;                 // villages in the unit maps (b, c, d)
    int Axis=600;                // b, c: a soul axis set to -this and +this
    int Fond=500;                // c: a stored tie toward the other before a byRegard row fires
    int Warm=800,Cool=100;       // c: byRegard compared at these ties
    int CohortYears=5;           // lab cohort
    int Sample=5;                // f: mood sampled every this many local days
    int Ends=5;                  // f: kindest and hardest villages compared
    int After=30;                // f: local days after losing a child that count as "after"
    int HurtDays=8;              // e: local days after an injury that count as "after" (the same window with and without the mind)
    int HungryDays=10;           // e: local days after a hungry day that count as "after"
    int Bands=5;                 // e: food need bands the comparisons match on
    double Third=1000./3;        // soul thirds
    double Target=3.3;           // k: this step's cost goal, ms per day at 10,000 (reported; the guard is FolkLaw.DayBudgetMs)
};
inline constexpr FMindLabLaw MindLab{};
TArray<uint8> MindBytes(FFolkMap& Map){TArray<uint8> Out;FMemoryWriter W(Out);Map.Write(W);return Out;}
int MindSlot(const FSettlement& V,int32 Id)
{
    for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive()&&V.Folk[I].Life.Id==Id)return I;
    return INDEX_NONE;
}
bool Provider(const FSettlement& V,const FFolk& F)
{
    return (F.Life.Parent&&FFolkMap::Linked(V,F.Mother,F.Life.Parent))||(F.Father&&FFolkMap::Linked(V,F.Sire,F.Father))||(F.Keeper&&FFolkMap::Linked(V,F.Kept,F.Keeper));
}
// The conditions a meter reads (EMindWhile bits), as the rules state them.
uint8 Holds(const FSettlement& V,const FFolk& F)
{
    const bool Partnered=V.Folk.IsValidIndex(F.Partner)&&V.Folk[F.Partner].Alive();
    bool Childed=false;
    if(V.Folk.IsValidIndex(F.Child)){const auto& C=V.Folk[F.Child];Childed=C.Alive()&&(C.Life.Parent==F.Life.Id||C.Father==F.Life.Id);}
    const bool Home=Partnered||Childed||Provider(V,F);
    return uint8((Partnered?0:1<<int(EMindWhile::Unpartnered))|(Childed?0:1<<int(EMindWhile::Childless))|(Home?1<<int(EMindWhile::Household):1<<int(EMindWhile::Alone)));
}
// Two living adults of different houses who are not kin or partners.
bool Pair(const FFolkMap& M,const FSettlement& V,int& A,int& B)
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
// One person's stat sheet and calling in a line (FolkNames.h; words only).
FString SheetWords(const FFolkMap& M,const FSettlement& V,const FFolk& F)
{
    const auto& R=M.Catalogue();
    TArray<FFolkStat> Stats;
    FolkSheet(M,V,F,Stats);
    TArray<FString> Parts;
    for(const auto& S:Stats){
        const auto& Row=R.Sheet.Stats[S.Row];
        Parts.Add(S.NowPoints<S.InbornPoints?FString::Printf(TEXT("%s %d (born %d; %s)"),*Row.Label,S.NowPoints,S.InbornPoints,*FolkStatWhy(M,V,F,S)):FString::Printf(TEXT("%s %d"),*Row.Label,S.NowPoints));
    }
    const FString Calling=FolkCalling(R,F);
    return FString::Join(Parts,TEXT(", "))+(Calling.IsEmpty()?FString(TEXT("; no calling yet")):(FString(TEXT("aeiou")).Contains(Calling.Left(1))?TEXT("; an "):TEXT("; a "))+Calling);
}
const TCHAR* DeathWords[]={TEXT("hunger"),TEXT("cold"),TEXT("old age"),TEXT("a mishap"),TEXT("a raid"),TEXT("their injuries"),TEXT("a worn-out body"),TEXT("sickness")};
static_assert(UE_ARRAY_COUNT(DeathWords)==int(EDeath::Count));
const TCHAR* KinWords[]={TEXT("partner"),TEXT("child"),TEXT("parent"),TEXT("sibling")};
static_assert(UE_ARRAY_COUNT(KinWords)==int(EMindKin::Count));
const TCHAR* SeasonWords[]={TEXT("Spring"),TEXT("Summer"),TEXT("Autumn"),TEXT("Winter")};
FString Times(int N){return N==1?FString(TEXT("once")):N==2?FString(TEXT("twice")):FString::Printf(TEXT("%d times"),N);}
// "Mira #3 twice, Bran #9 once" for the most frequent few.
FString Tally(const FFolkRules& R,const FSettlement& V,const TMap<int32,int>& Count,int Most=3)
{
    TArray<TPair<int32,int>> L;
    for(const auto& P:Count)L.Add({P.Key,P.Value});
    L.Sort([](const TPair<int32,int>& A,const TPair<int32,int>& B){return A.Value!=B.Value?A.Value>B.Value:A.Key<B.Key;});
    FString S;
    for(int K=0;K<FMath::Min(Most,L.Num());K++)S+=FString::Printf(TEXT("%s%s %s"),K?TEXT(", "):TEXT(""),*FolkName(R,V,L[K].Key),*Times(L[K].Value));
    if(L.Num()>Most)S+=FString::Printf(TEXT(" and %d more"),L.Num()-Most);
    return S;
}

// The lab's watch over one run: everything e, f and g read, from the hooks only (hooks never change state).
struct FMindRun
{
    int Salt=0;
    FFolkCohort C;
    int64 Lessons=0,Takes=0,Visits=0,TiesEnd=0,Living=0;
    int64 PersonDays=0,Lonely=0,Grieving=0;
    static constexpr int Offset=200,Span=401; // mood histogram: -200..200
    TArray<int64> Hist;
    double MoodSum=0;int64 MoodN=0;
    double EndsMood[2]{};int64 EndsN[2]{}; // kindest and hardest villages
    int64 Bonds=0,BondsByVisit=0;
    // e: forage offered and picked by food need band, in the days after being hurt while foraging and otherwise.
    int64 HurtOffered[MindLab.Bands]{},HurtPicked[MindLab.Bands]{},CalmOffered[MindLab.Bands]{},CalmPicked[MindLab.Bands]{};
    int64 HurtTotal=0,Returns[2]{};double ReturnDays[2]{}; int64 Hurts[2]{}; // [0] timid third, [1] bold third
    // e: keep and share picks at a full pantry, after a hungry day and otherwise.
    int64 HungryOffered[MindLab.Bands]{},HungryKept[MindLab.Bands]{},FedOffered[MindLab.Bands]{},FedKept[MindLab.Bands]{};
    // g: day decisions and study or learn picks by learning-trait third.
    int64 Third[3]{},ThirdLearn[3]{};
    // f: what people do in the days after losing a child, against everyone else in the same days.
    TArray<int64> LostPicks,OtherPicks;int64 LostDecisions=0,OtherDecisions=0;double LostMood=0,OtherMood=0;
    int64 ChildrenLost=0;
    void Add(const FMindRun& O)
    {
        C.Add(O.C);Lessons+=O.Lessons;Takes+=O.Takes;Visits+=O.Visits;TiesEnd+=O.TiesEnd;Living+=O.Living;
        PersonDays+=O.PersonDays;Lonely+=O.Lonely;Grieving+=O.Grieving;
        if(Hist.Num()<Span)Hist.SetNumZeroed(Span);
        for(int I=0;I<O.Hist.Num();I++)Hist[I]+=O.Hist[I];
        MoodSum+=O.MoodSum;MoodN+=O.MoodN;
        for(int I=0;I<2;I++){EndsMood[I]+=O.EndsMood[I];EndsN[I]+=O.EndsN[I];Returns[I]+=O.Returns[I];ReturnDays[I]+=O.ReturnDays[I];Hurts[I]+=O.Hurts[I];}
        Bonds+=O.Bonds;BondsByVisit+=O.BondsByVisit;HurtTotal+=O.HurtTotal;
        for(int B=0;B<MindLab.Bands;B++){
            HurtOffered[B]+=O.HurtOffered[B];HurtPicked[B]+=O.HurtPicked[B];CalmOffered[B]+=O.CalmOffered[B];CalmPicked[B]+=O.CalmPicked[B];
            HungryOffered[B]+=O.HungryOffered[B];HungryKept[B]+=O.HungryKept[B];FedOffered[B]+=O.FedOffered[B];FedKept[B]+=O.FedKept[B];
        }
        for(int T=0;T<3;T++){Third[T]+=O.Third[T];ThirdLearn[T]+=O.ThirdLearn[T];}
        auto Sum=[](TArray<int64>& A,const TArray<int64>& B){if(A.Num()<B.Num())A.SetNumZeroed(B.Num());for(int I=0;I<B.Num();I++)A[I]+=B[I];};
        Sum(LostPicks,O.LostPicks);Sum(OtherPicks,O.OtherPicks);
        LostDecisions+=O.LostDecisions;OtherDecisions+=O.OtherDecisions;LostMood+=O.LostMood;OtherMood+=O.OtherMood;ChildrenLost+=O.ChildrenLost;
    }
};
// The matched rate: the comparison group's rate in each band, weighted by the first group's band counts.
void Matched(const int64* AO,const int64* AP,const int64* BO,const int64* BP,double& RateA,double& RateB,int64& N)
{
    double W=0,A=0,B=0;N=0;
    for(int K=0;K<MindLab.Bands;K++){
        if(!AO[K]||!BO[K])continue;
        W+=AO[K];A+=AP[K];B+=double(BP[K])/BO[K]*AO[K];N+=AO[K];
    }
    RateA=W>0?A/W:0.;RateB=W>0?B/W:0.;
}
void RunMind(FFolkMap& M,int Days,FMindRun& R)
{
    const auto& Rules=M.Catalogue();
    const auto& Mind=Rules.Mind;
    const int Forage=Rules.Policy.Find(TEXT("forage")),Keep=Rules.Policy.Find(TEXT("keep-food")),Study=Rules.Policy.Find(TEXT("study")),
        Learn=Rules.Policy.Find(TEXT("learn"));
    const int Company=Mind.Need(TEXT("company"));
    R.Hist.SetNumZeroed(FMindRun::Span);
    R.LostPicks.SetNumZeroed(Rules.Policy.Options.Num());R.OtherPicks.SetNumZeroed(Rules.Policy.Options.Num());
    // Learning-trait thirds at founding.
    TArray<double> Learning;
    for(const auto& V:M.Villages)for(const auto& F:V.Folk)if(F.Alive())Learning.Add(M.Scale(F,EFolkScale::Learning));
    Learning.Sort();
    const double Cut[2]={Learning.IsEmpty()?1.:Learning[Learning.Num()/3],Learning.IsEmpty()?1.:Learning[Learning.Num()*2/3]};
    // Kindest and hardest villages by founders' mean good.
    TArray<int> Order;
    TArray<double> Good;
    for(int I=0;I<M.Villages.Num();I++){
        double G=0;int N=0;
        for(const auto& F:M.Villages[I].Folk)if(F.Alive()){G+=F.Soul[ESoulAxis::Good];N++;}
        Good.Add(G/FMath::Max(1,N));Order.Add(I);
    }
    Order.Sort([&](int A,int B){return Good[A]!=Good[B]?Good[A]>Good[B]:A<B;});
    TArray<int8> End;End.Init(-1,M.Villages.Num());
    for(int K=0;K<FMath::Min(MindLab.Ends,Order.Num()/2);K++){End[Order[K]]=0;End[Order[Order.Num()-1-K]]=1;}
    TMap<int64,int32> Hurt,Hungry,Lost; // village << 32 | id -> local day
    TSet<int64> Returned;
    TMap<uint64,uint8> First; // the first event between two people (smaller id first), ETieEvent
    auto Key=[&](const FSettlement& V,int32 Id){return int64(&V-M.Villages.GetData())<<32|uint32(Id);};
    auto Band=[&](const FSettlement& V,const FFolk& F){return FMath::Min(MindLab.Bands-1,M.Hunger(V,F)*MindLab.Bands/1001);};
    auto PrevAudit=M.Audit;
    M.Audit=[&,PrevAudit](const FSettlement& V,const FFolk& F,TConstArrayView<FSoulChoice> Choices,int Standing,int Situation){
        if(PrevAudit)PrevAudit(V,F,Choices,Standing,Situation);
        if(Situation<0)return;
        // What the decision shows is read now; the lab's own records move in the ordered part (FFolkMap::Later),
        // since villages live at the same time.
        const int64 K=Key(V,F.Life.Id);
        const uint8 Pick=F.Pick;const int Bold=F.Soul[ESoulAxis::Bold];
        if(Situation==Rules.Day){
            bool Offered=false;
            for(const auto& C:Choices)Offered|=C.Option==Forage;
            const int B=Offered?Band(V,F):0;
            const int T=M.Scale(F,EFolkScale::Learning)<Cut[0]?0:M.Scale(F,EFolkScale::Learning)<Cut[1]?1:2;
            const int Mood=M.MoodOf(V,F);
            M.Later(V,[&,K,Pick,Bold,Offered,B,T,Mood]{
                if(Offered){
                    const int32* Day=Hurt.Find(K);
                    const bool After=Day&&M.Day-*Day<=MindLab.HurtDays;
                    (After?R.HurtOffered:R.CalmOffered)[B]++;
                    if(Pick==Forage)(After?R.HurtPicked:R.CalmPicked)[B]++;
                }
                if(Pick==Forage)if(const int32* Day=Hurt.Find(K)){
                    if(!Returned.Contains(K)){
                        Returned.Add(K);
                        if(FMath::Abs(Bold)>MindLab.Third){R.Returns[Bold>0]++;R.ReturnDays[Bold>0]+=M.Day-*Day;}
                    }
                }
                R.Third[T]++;R.ThirdLearn[T]+=Pick==Study||Pick==Learn;
                const int32* L=Lost.Find(K);
                const bool Grieving=L&&M.Day-*L<=MindLab.After;
                (Grieving?R.LostDecisions:R.OtherDecisions)++;
                (Grieving?R.LostMood:R.OtherMood)+=Mood;
                if(Pick!=255)(Grieving?R.LostPicks:R.OtherPicks)[Pick]++;
            });
        }
        if(Situation==Rules.Surplus){
            const int B=FMath::Min(MindLab.Bands-1,FMath::Clamp(F.Soul[ESoulAxis::Good]+1000,0,1999)*MindLab.Bands/2000); // matched on the good axis: a full pantry has no food need
            M.Later(V,[&,K,Pick,B]{
                const int32* Day=Hungry.Find(K);
                const bool After=Day&&M.Day-*Day<=MindLab.HungryDays;
                (After?R.HungryOffered:R.FedOffered)[B]++;
                if(Pick==Keep)(After?R.HungryKept:R.FedKept)[B]++;
            });
        }
    };
    auto PrevDying=M.Dying;
    M.Dying=[&,PrevDying](const FSettlement& V,int Slot,EDeath Cause){
        if(PrevDying)PrevDying(V,Slot,Cause);
        const auto& D=V.Folk[Slot];
        for(const int32 Parent:{D.Life.Parent,D.Father})if(Parent&&MindSlot(V,Parent)>=0)M.Later(V,[&,K=Key(V,Parent)]{Lost.Add(K,M.Day);R.ChildrenLost++;});
    };
    M.Told=[&](const FSettlement& V,const FFolkEvent& E){
        if(E.Kind==EFolkEvent::Injured){
            const int S=MindSlot(V,E.Who);
            if(S>=0){
                const auto& F=V.Folk[S];
                if(F.Days&&F.Option==Forage){
                    const int B=F.Soul[ESoulAxis::Bold];
                    M.Later(V,[&,K=Key(V,E.Who),B]{
                        Hurt.Add(K,M.Day);Returned.Remove(K);R.HurtTotal++;
                        if(FMath::Abs(B)>MindLab.Third)R.Hurts[B>0]++;
                    });
                }
            }
        }
        if(E.Kind==EFolkEvent::Bond&&TieKind(E.Whom)==ETieTarget::Person){
            const int32 A=E.Who,B=TieId(E.Whom);
            M.Later(V,[&,Pair=uint64(uint32(FMath::Min(A,B)))<<32|uint32(FMath::Max(A,B))^uint64(&V-M.Villages.GetData())<<58]{
                R.Bonds++;
                const uint8* F=First.Find(Pair);
                R.BondsByVisit+=F&&*F==uint8(ETieEvent::Visited);
            });
        }
    };
    M.Happened=[&](const FSettlement& V,ETieEvent E,int Doer,int Done,int){
        if(!V.Folk.IsValidIndex(Doer)||!V.Folk.IsValidIndex(Done)||Doer==Done)return;
        const int32 A=V.Folk[Doer].Life.Id,B=V.Folk[Done].Life.Id;
        M.Later(V,[&,E,Pair=uint64(uint32(FMath::Min(A,B)))<<32|uint32(FMath::Max(A,B))^uint64(&V-M.Villages.GetData())<<58]{First.FindOrAdd(Pair,uint8(E));});
    };
    while(M.Day<Days){
        FolkLabAdvance(M,M.Day+1,R.C);
        const bool Sample=M.Day%MindLab.Sample==0;
        for(int I=0;I<M.Villages.Num();I++){
            const auto& V=M.Villages[I];
            for(const auto& F:V.Folk){
                if(!F.Alive())continue;
                R.PersonDays++;
                if(F.Life.Lean)Hungry.Add(Key(V,F.Life.Id),M.Day);
                if(Company>=0&&M.Need(V,F,Company)>=Mind.Needs[Company].Wake)R.Lonely++;
                if(F.Flags&FFolk::MemoryFlag){
                    bool Grief=false;
                    for(const auto& Mem:V.MemoriesOf(F.Life.Id)){
                        const auto On=Mind.Memories[Mem.Row].On;
                        Grief|=(On==ETieEvent::Bereaved||On==ETieEvent::Orphaned)&&M.Felt(Mem)!=0;
                    }
                    R.Grieving+=Grief;
                }
                if(Sample&&Mind.Active){
                    const int Mood=M.MoodOf(V,F);
                    R.Hist[FMath::Clamp(Mood+FMindRun::Offset,0,FMindRun::Span-1)]++;
                    R.MoodSum+=Mood;R.MoodN++;
                    if(End[I]>=0){R.EndsMood[End[I]]+=Mood;R.EndsN[End[I]]++;}
                }
            }
        }
    }
    M.Told=nullptr;M.Happened=nullptr;
    FolkLabClose(M,R.C);
    R.Lessons=M.Stats.Lessons;R.Takes=M.Stats.Takes;R.Visits=M.Stats.Visits;R.Living=M.Living();
    for(const auto& V:M.Villages)R.TiesEnd+=V.Ties.Num();
}
double Decile(const TArray<int64>& Hist,double Q)
{
    int64 N=0;for(const int64 H:Hist)N+=H;
    int64 Want=int64(Q*N),Seen=0;
    for(int I=0;I<Hist.Num();I++){Seen+=Hist[I];if(Seen>Want)return I-FMindRun::Offset;}
    return Hist.Num()-1-FMindRun::Offset;
}
void LogMind(const FString& Label,const FMindRun& R,const FFolkRules& Rules)
{
    const auto& C=R.C;
    const double PY=FMath::Max(1.,C.PersonYears);
    const TCHAR* Causes[]={TEXT("starved"),TEXT("exposure"),TEXT("age"),TEXT("mishap"),TEXT("taken"),TEXT("injury"),TEXT("wear"),TEXT("sickness")};
    FString D;int All=0;
    for(int K=0;K<int(EDeath::Count);K++){D+=FString::Printf(TEXT(" %s=%d(%.2f)"),Causes[K],C.Deaths[K],C.Deaths[K]*1000./PY);All+=C.Deaths[K];}
    UE_LOG(LogTemp,Display,TEXT("Folk mind lab %s f_lives living=%d births=%d person_years=%.0f deaths(per_kpy)%s all=%d(%.2f) lessons=%lld heads=%d made=%lld asks=%lld gifts=%lld refusals=%lld takes=%lld taken_in=%lld ties_per_person=%.2f visits=%lld"),
        *Label,R.Living,C.Births,C.PersonYears,*D,All,All*1000./PY,R.Lessons,C.Heads,C.Made,C.Asks,C.Gifts,C.Refusals,R.Takes,C.TakenIn,double(R.TiesEnd)/FMath::Max<int64>(1,R.Living),R.Visits);
    UE_LOG(LogTemp,Display,TEXT("Folk mind lab %s f_feeling bonds=%lld begun_with_visit=%lld (%.3f) person_days=%lld lonely_share=%.3f grieving_share=%.3f"),
        *Label,R.Bonds,R.BondsByVisit,R.Bonds?double(R.BondsByVisit)/R.Bonds:0.,R.PersonDays,R.PersonDays?double(R.Lonely)/R.PersonDays:0.,R.PersonDays?double(R.Grieving)/R.PersonDays:0.);
    if(R.MoodN){
        FString Dec;for(int K=1;K<=9;K++)Dec+=FString::Printf(TEXT("%s%.0f"),K>1?TEXT("/"):TEXT(""),Decile(R.Hist,K/10.));
        UE_LOG(LogTemp,Display,TEXT("Folk mind lab %s f_mood mean=%.2f deciles(10..90)=%s kindest%d_mean=%.2f hardest%d_mean=%.2f samples=%lld"),
            *Label,R.MoodSum/R.MoodN,*Dec,MindLab.Ends,R.EndsN[0]?R.EndsMood[0]/R.EndsN[0]:0.,MindLab.Ends,R.EndsN[1]?R.EndsMood[1]/R.EndsN[1]:0.,R.MoodN);
    }else UE_LOG(LogTemp,Display,TEXT("Folk mind lab %s f_mood none (no mood rows in this data)"),*Label);
    // What differs for people who lost a child, in the days after, against everyone else's day decisions.
    {
        FString S;
        for(const TCHAR* Name:{TEXT("forage"),TEXT("gather"),TEXT("rest"),TEXT("visit"),TEXT("court"),TEXT("teach"),TEXT("raise-child"),TEXT("study")}){
            const int O=Rules.Policy.Find(Name);
            if(O<0||!R.LostPicks.IsValidIndex(O))continue;
            S+=FString::Printf(TEXT(" %s=%.3f/%.3f"),Name,R.LostDecisions?double(R.LostPicks[O])/R.LostDecisions:0.,R.OtherDecisions?double(R.OtherPicks[O])/R.OtherDecisions:0.);
        }
        UE_LOG(LogTemp,Display,TEXT("Folk mind lab %s f_lost_child children_lost=%lld decisions_after=%lld pick_share(after/others)%s mood_after=%.2f mood_others=%.2f"),
            *Label,R.ChildrenLost,R.LostDecisions,*S,R.LostDecisions?R.LostMood/R.LostDecisions:0.,R.OtherDecisions?R.OtherMood/R.OtherDecisions:0.);
    }
    double A=0,B=0;int64 N=0;
    Matched(R.HurtOffered,R.HurtPicked,R.CalmOffered,R.CalmPicked,A,B,N);
    UE_LOG(LogTemp,Display,TEXT("Folk mind lab %s e_hurt_foraging hurt=%lld decisions_after=%lld forage_rate_after=%.3f matched_unhurt_rate=%.3f returned_bold=%lld mean_days=%.1f returned_timid=%lld mean_days=%.1f (hurt bold=%lld timid=%lld)"),
        *Label,R.HurtTotal,N,A,B,R.Returns[1],R.Returns[1]?R.ReturnDays[1]/R.Returns[1]:0.,R.Returns[0],R.Returns[0]?R.ReturnDays[0]/R.Returns[0]:0.,R.Hurts[1],R.Hurts[0]);
    Matched(R.HungryOffered,R.HungryKept,R.FedOffered,R.FedKept,A,B,N);
    UE_LOG(LogTemp,Display,TEXT("Folk mind lab %s e_hungry_then_plenty surplus_decisions_after_hunger=%lld keep_rate_after=%.3f matched_not_hungry_rate=%.3f"),*Label,N,A,B);
    UE_LOG(LogTemp,Display,TEXT("Folk mind lab %s g_learning_thirds study_or_learn_share low=%.4f mid=%.4f high=%.4f (decisions %lld/%lld/%lld)"),
        *Label,R.Third[0]?double(R.ThirdLearn[0])/R.Third[0]:0.,R.Third[1]?double(R.ThirdLearn[1])/R.Third[1]:0.,R.Third[2]?double(R.ThirdLearn[2])/R.Third[2]:0.,R.Third[0],R.Third[1],R.Third[2]);
}

// One person's whole life, from the hooks (not from the capped memory list).
struct FLifeBook
{
    int Village=INDEX_NONE;int32 Id=0;
    FString Text;
    int Season=-1;
    bool Dead=false;
    TMap<int32,int> Visited,Hosted,GaveTo,GotFrom,Taught,Learned;
    int Fought=-1; // local day of their last fight (blows land after the event that tells it)
    TMap<int32,int> Caught,CaughtBy,Watched; // intent and attempt: takings foiled (by them, of them) and crafts picked up by watching, told once a person
    int Made=0,Asked=0;
    // Takings within a season, per person: the first is told on its day, the rest are counted into the season line.
    TMap<int32,TPair<int,float>> RobbedBy,Robbed;
    TMap<int32,int> LastRaised; // raiser -> the last day counted (one count a day, though every axis moves)
    TMap<int32,int> RaisedBy; // days of upbringing this season, per raiser (their moves are told as one cause, "upbringing")
    // The last thing that passed between them, in words, with how it leaves each side: this person toward the other (Me) and
    // the other toward them (Them), +1 warm, -1 cold, 0 either, 2 never (a deed that does not explain that side's feeling). A tie
    // line names it only when it matches the way the tie turned.
    struct FWhy{FString Text;int8 Me=0,Them=0;};
    TMap<int32,FWhy> Why;
    TMap<int32,EDeath> Cause;     // the cause of each death in the village, as it happens
    // Soul drift, from the drift hook (exact receipts): this season's moves per axis and cause, and the whole life's.
    TMap<FString,int> Season_[SoulAxes],Life_[SoulAxes];
    TMap<FString,int> SeasonTimes[SoulAxes],LifeTimes[SoulAxes];
    void Line(const FString& S){Text+=S;Text+=TEXT("\n");}
};
// "more Vengeful +12 (robbed twice, turned away when hungry once)", strongest first; empty when nothing moved.
FString SoulMoves(TMap<FString,int>* Moves,TMap<FString,int>* Times,int Most=SoulAxes)
{
    TArray<FString> Out;
    int Order[SoulAxes];for(int A=0;A<SoulAxes;A++)Order[A]=A;
    auto Sum=[&](int A){int S=0;for(const auto& K:Moves[A])S+=K.Value;return S;};
    Algo::StableSort(Order,[&](int X,int Y){return FMath::Abs(Sum(X))>FMath::Abs(Sum(Y));});
    int Told=0,Rest=0;
    for(const int A:Order){
        const int S=Sum(A);
        if(!S)continue;
        if(Told>=Most){Rest++;continue;}
        Told++;
        TArray<FString> Why;
        for(const auto& K:Moves[A])if((K.Value>0)==(S>0))Why.Add(K.Key+TEXT(" ")+FolkTimes(Times[A].FindRef(K.Key)));
        Out.Add(FString::Printf(TEXT("more %s by %d (%s)"),*::FolkPoleWord(A,S>0),FMath::Abs(S),*FString::Join(Why,TEXT(", "))));
    }
    if(Rest)Out.Add(FString::Printf(TEXT("a little on %d more"),Rest));
    return FString::Join(Out,TEXT("; "));
}
FString SoulSummary(FLifeBook& B,const FFolk& F)
{
    // Born with, now, and what moved it: the sum of the drift hook's receipts equals now minus born on every axis.
    const FString Inborn=FolkSoulWords(F.Born),Now=FolkSoulWords(F.Soul),Moves=SoulMoves(B.Life_,B.LifeTimes);
    // The strongest three words can hide a large move on a fourth axis: name every axis that moved a tenth of its scale.
    TArray<FString> Shift;
    for(int A=0;A<SoulAxes;A++){
        const int Was=F.Born.Q[A],Is=F.Soul.Q[A];
        if(FMath::Abs(Is-Was)>=100)Shift.Add(FString::Printf(TEXT("%s from %+d to %+d"),*::FolkPoleWord(A,true),Was,Is));
    }
    return FString::Printf(TEXT("  Soul: born %s; at the end %s%s.%s"),Inborn.IsEmpty()?TEXT("even-tempered"):*Inborn,Now.IsEmpty()?TEXT("even-tempered"):*Now,
        Shift.IsEmpty()?TEXT(""):*(TEXT(" (on the scale of -1000 to +1000: ")+FString::Join(Shift,TEXT(", "))+TEXT(")")),
        Moves.IsEmpty()?TEXT(" Life did not move it."):*(TEXT(" Over their life they grew ")+Moves+TEXT(".")));
}
void Flush(FLifeBook& B,const FFolkMap& M,const FSettlement& V)
{
    const auto& R=M.Catalogue();
    const int S=MindSlot(V,B.Id);
    if(B.Season<0||S<0)return;
    const auto& F=V.Folk[S];
    TArray<FString> Parts;
    if(B.Visited.Num())Parts.Add(TEXT("visited ")+Tally(R,V,B.Visited));
    if(B.Hosted.Num())Parts.Add(TEXT("had company from ")+Tally(R,V,B.Hosted));
    if(B.Learned.Num())Parts.Add(TEXT("learned from ")+Tally(R,V,B.Learned));
    if(B.Taught.Num())Parts.Add(TEXT("taught ")+Tally(R,V,B.Taught));
    if(B.GaveTo.Num())Parts.Add(TEXT("gave food to ")+Tally(R,V,B.GaveTo));
    if(B.GotFrom.Num())Parts.Add(TEXT("was given food by ")+Tally(R,V,B.GotFrom));
    if(B.Asked)Parts.Add(FString::Printf(TEXT("asked for food %s"),*Times(B.Asked)));
    if(B.Made)Parts.Add(FString::Printf(TEXT("made things %s"),*Times(B.Made)));
    if(B.RaisedBy.Num())Parts.Add(TEXT("was raised by ")+Tally(R,V,B.RaisedBy).Replace(TEXT(" once"),TEXT(" one day")).Replace(TEXT(" times"),TEXT(" days")).Replace(TEXT(" twice"),TEXT(" two days")));
    for(const auto& K:B.RobbedBy)if(K.Value.Key>1)Parts.Add(FString::Printf(TEXT("had food taken from their pantry by %s %s, %.0f food in all"),*FolkName(R,V,K.Key),*Times(K.Value.Key),K.Value.Value));
    for(const auto& K:B.Robbed)if(K.Value.Key>1)Parts.Add(FString::Printf(TEXT("took food from %s's pantry %s, %.0f food in all"),*FolkName(R,V,K.Key),*Times(K.Value.Key),K.Value.Value));
    const int Year=FMath::Max(1,M.DaysPerYear);
    FString Line=FString::Printf(TEXT("  %s of year %d, aged %d:"),SeasonWords[B.Season%4],B.Season/4+1,M.Age(F)/Year);
    if(R.Mind.Active){
        const int Mood=M.MoodOf(V,F);
        Line+=FString::Printf(TEXT(" %s (mood %d)"),*FolkMoodWord(R,Mood),Mood);
        FString Pressing;
        for(int K=0;K<R.Mind.Meters;K++){
            const auto& N=R.Mind.Needs[R.Mind.MeterRow[K]];
            if(M.Need(V,F,R.Mind.MeterRow[K])>=N.Wake)Pressing+=FString::Printf(TEXT("%s%s"),Pressing.IsEmpty()?TEXT(""):TEXT(", "),*N.Id);
        }
        if(!Pressing.IsEmpty())Line+=TEXT(", longing for ")+Pressing.Replace(TEXT("curiosity"),TEXT("something new")).Replace(TEXT("longing"),TEXT("a family")).Replace(TEXT("company"),TEXT("company"));
        Line+=TEXT(".");
    }
    for(int K=0;K<Parts.Num();K++)Line+=FString::Printf(TEXT("%s%s"),K?TEXT("; "):TEXT(" "),K?*Parts[K]:*(Parts[K].Left(1).ToUpper()+Parts[K].Mid(1)));
    if(Parts.Num())Line+=TEXT(".");
    const FString Moves=SoulMoves(B.Season_,B.SeasonTimes,3);
    if(!Moves.IsEmpty())Line+=TEXT(" Grew ")+Moves+TEXT(".");
    for(int A=0;A<SoulAxes;A++){B.Season_[A].Reset();B.SeasonTimes[A].Reset();}
    B.Line(Line);
    B.Visited.Reset();B.Hosted.Reset();B.GaveTo.Reset();B.GotFrom.Reset();B.Taught.Reset();B.Learned.Reset();B.RobbedBy.Reset();B.Robbed.Reset();B.RaisedBy.Reset();B.Made=B.Asked=0;
}
void Attach(FLifeBook& B,FFolkMap& M)
{
    const auto& R=M.Catalogue();
    auto Mine=[&B,&M](const FSettlement& V){return int(&V-M.Villages.GetData())==B.Village;};
    auto Name=[&R](const FSettlement& V,int32 Id){return FolkName(R,V,Id);};
    auto Day=[&M](){return FString::Printf(TEXT("  Day %d: "),M.Day);};
    M.Told=[&B,&M,&R,Mine,Name,Day](const FSettlement& V,const FFolkEvent& E){
        if(!Mine(V)||B.Dead)return;
        const int32 Me=B.Id;
        auto Because=[&](int32 Other,bool Warm=true,bool Mine=true){
            const auto* W=B.Why.Find(Other);
            const int Way=W?(Mine?W->Me:W->Them):0;
            return W&&Way!=2&&(!Way||(Way>0)==Warm)?FString::Printf(TEXT(" (%s)"),*W->Text):FString();
        };
        switch(E.Kind){
        case EFolkEvent::Birth:{
            const int S=MindSlot(V,E.Who);
            const int32 Father=S>=0?V.Folk[S].Father:0;
            if(E.Who==Me){
                B.Line(Day()+FString::Printf(TEXT("born, a %s, to %s%s."),E.Detail?TEXT("girl"):TEXT("boy"),*Name(V,E.Whom),Father?*(TEXT(" and ")+Name(V,Father)):TEXT("")));
                if(S>=0)B.Line(TEXT("  Born with: ")+SheetWords(M,V,V.Folk[S])+TEXT("."));
            }
            else if(E.Whom==Me||Father==Me)B.Line(Day()+FString::Printf(TEXT("a %s was born to them: %s."),E.Detail?TEXT("daughter"):TEXT("son"),*Name(V,E.Who)));
            break;
        }
        case EFolkEvent::Lesson:
            if(E.Who==Me){B.Learned.FindOrAdd(E.Whom)++;B.Why.Add(E.Whom,{TEXT("who had taught them"),1,1});
                B.Line(Day()+FString::Printf(TEXT("learned from %s which things are %s."),*Name(V,E.Whom),*FString(E.Detail<Matter::StudyCount?Matter::Studies[E.Detail]->Property:TEXT("?")).ToLower()));}
            else if(E.Whom==Me){B.Taught.FindOrAdd(E.Who)++;B.Why.Add(E.Who,{TEXT("whom they had taught"),1,1});}
            break;
        case EFolkEvent::Discovery:
            if(E.Who==Me)B.Line(Day()+FString::Printf(TEXT("worked out on their own which things are %s."),*FString(E.Detail<Matter::StudyCount?Matter::Studies[E.Detail]->Property:TEXT("?")).ToLower()));
            break;
        case EFolkEvent::Made: if(E.Who==Me)B.Made++;break;
        case EFolkEvent::Given:
            if(E.Who==Me){B.GaveTo.FindOrAdd(E.Whom)++;B.Why.Add(E.Whom,{TEXT("whom they had fed"),1,1});}
            if(E.Whom==Me){B.GotFrom.FindOrAdd(E.Who)++;B.Asked++;B.Why.Add(E.Who,{TEXT("who had fed them"),1,1});}
            break;
        case EFolkEvent::Refused:
            if(E.Whom==Me){B.Asked++;B.Why.Add(E.Who,{TEXT("who had turned them away hungry"),-1,-1});B.Line(Day()+FString::Printf(TEXT("asked %s for food and was turned away."),*Name(V,E.Who)));}
            if(E.Who==Me){B.Why.Add(E.Whom,{TEXT("whom they had turned away"),-1,-1});B.Line(Day()+FString::Printf(TEXT("turned %s away empty-handed."),*Name(V,E.Whom)));}
            break;
        case EFolkEvent::Taken:
            if(E.Whom==Me){B.Why.Add(E.Who,{TEXT("who had robbed them"),-1,2});auto& N=B.RobbedBy.FindOrAdd(E.Who);
                if(!N.Key++)B.Line(Day()+FString::Printf(TEXT("%s took %.1f food from their pantry."),*Name(V,E.Who),E.Amount));N.Value+=E.Amount;}
            if(E.Who==Me){B.Why.Add(E.Whom,{TEXT("whom they had robbed"),2,-1});auto& N=B.Robbed.FindOrAdd(E.Whom);
                if(!N.Key++)B.Line(Day()+FString::Printf(TEXT("hungry, took %.1f food from %s's pantry."),E.Amount,*Name(V,E.Whom)));N.Value+=E.Amount;}
            break;
        case EFolkEvent::TakenIn:
            if(E.Whom==Me){B.Why.Add(E.Who,{TEXT("who had taken them in"),1,1});B.Line(Day()+FString::Printf(TEXT("orphaned, was taken in by %s."),*Name(V,E.Who)));}
            if(E.Who==Me){B.Why.Add(E.Whom,{TEXT("whom they had taken in"),1,1});B.Line(Day()+FString::Printf(TEXT("took in the orphan %s."),*Name(V,E.Whom)));}
            break;
        case EFolkEvent::Paired:
            if(E.Who==Me||E.Whom==Me){const int32 O=E.Who==Me?E.Whom:E.Who;B.Why.Add(O,{TEXT("their partner"),1,1});B.Line(Day()+FString::Printf(TEXT("paired with %s%s."),*Name(V,O),*Because(O)));}
            break;
        case EFolkEvent::Injured:
            if(E.Who==Me){
                const int S=MindSlot(V,Me);
                const auto* F=S>=0?&V.Folk[S]:nullptr;
                // The task only when its own injury row applies to a grown person; otherwise a mishap of the day (the child or any row).
                const int Act=F&&F->Days&&R.Act.IsValidIndex(F->Option)?int(R.Act[F->Option]):-1;
                const FString While=B.Fought==M.Day?FString(TEXT(" in the fight")):Act>=0&&M.Adult(*F)&&R.Body.InjuryOfAct[Act]>=0?FString::Printf(TEXT(" while %s"),FolkDoing(Act)):FString(TEXT(" in a mishap"));
                B.Line(Day()+FString::Printf(TEXT("was hurt%s."),*While));
            }
            break;
        case EFolkEvent::Caught:
            if(E.Who==Me)B.Line(Day()+FString::Printf(TEXT("fell ill with %s%s."),R.Body.Illnesses.IsValidIndex(E.Detail)?*R.Body.Illnesses[E.Detail].Label.ToLower():TEXT("a sickness"),E.Whom?*(TEXT(", caught from ")+Name(V,E.Whom)):TEXT("")));
            break;
        case EFolkEvent::Recovered:
            if(E.Who==Me&&E.Whom)B.Line(Day()+FString::Printf(TEXT("recovered from %s."),R.Body.Illnesses.IsValidIndex(E.Detail)?*R.Body.Illnesses[E.Detail].Label.ToLower():TEXT("the sickness")));
            break;
        case EFolkEvent::Bond: case EFolkEvent::Grudge:{
            const bool Warm=E.Kind==EFolkEvent::Bond;
            if(E.Who==Me){
                switch(TieKind(E.Whom)){
                case ETieTarget::Person: B.Line(Day()+FString::Printf(TEXT("%s %s%s."),Warm?TEXT("grew close to"):TEXT("began to resent"),*Name(V,TieId(E.Whom)),*Because(TieId(E.Whom),Warm)));break;
                case ETieTarget::House: B.Line(Day()+FString::Printf(TEXT("%s house %s."),Warm?TEXT("came to trust"):TEXT("began to resent"),*FolkHouse(R,V,TieId(E.Whom))));break;
                case ETieTarget::Village: B.Line(Day()+(Warm?TEXT("came to feel at home in the village."):TEXT("turned bitter toward the village.")));break;
                case ETieTarget::God: B.Line(Day()+FString::Printf(TEXT("%s god %d."),Warm?TEXT("came to believe in"):TEXT("turned against"),TieId(E.Whom)));break;
                default: break;
                }
            }else if(TieKind(E.Whom)==ETieTarget::Person&&TieId(E.Whom)==Me)
                B.Line(Day()+FString::Printf(TEXT("%s %s them%s."),*Name(V,E.Who),Warm?TEXT("grew close to"):TEXT("began to resent"),*Because(E.Who,Warm,false)));
            break;
        }
        case EFolkEvent::Inherited:
            if(E.Who==Me)B.Line(Day()+FString::Printf(TEXT("inherited %.1f food%s from %s."),E.Amount,(E.Detail&15)||(E.Detail>>4)?TEXT(" and tools"):TEXT(""),*Name(V,E.Whom)));
            break;
        case EFolkEvent::Act:
            B.Line(Day()+FString::Printf(TEXT("a god acted on the village: %s."),M.Catalogue().Acts.IsValidIndex(E.Detail)?*M.Catalogue().Acts[E.Detail].Label.ToLower():TEXT("?")));
            break;
        default: break;
        }
    };
    M.Happened=[&B,&M,Mine,Name,Day](const FSettlement& V,ETieEvent E,int Doer,int Done,int Detail){
        if(!Mine(V)||B.Dead)return;
        const int Me=MindSlot(V,B.Id);
        if(Me<0)return;
        const int32 DoerId=V.Folk.IsValidIndex(Doer)?V.Folk[Doer].Life.Id:0;
        switch(E){
        case ETieEvent::Visited:
            if(Doer==Me){B.Visited.FindOrAdd(V.Folk[Done].Life.Id)++;B.Why.Add(V.Folk[Done].Life.Id,{TEXT("whom they kept company"),1,1});}
            if(Done==Me){B.Hosted.FindOrAdd(DoerId)++;B.Why.Add(DoerId,{TEXT("who kept them company"),1,1});}
            break;
        // Intent and attempt: trouble and its endings, each told from this person's side.
        default: break;
        }
        // Blows land after the event that tells a fight: an injury on the same day is told as the fight's.
        if((E==ETieEvent::PaidBack||E==ETieEvent::Rebuffed||E==ETieEvent::DrivenOff||E==ETieEvent::Forced||E==ETieEvent::Foiled)&&(Doer==Me||Done==Me))B.Fought=M.Day;
        switch(E){
        case ETieEvent::Foiled:
            if(Doer==Me&&!B.CaughtBy.FindOrAdd(V.Folk[Done].Life.Id)++){B.Why.Add(V.Folk[Done].Life.Id,{TEXT("who had caught them stealing"),-1,-1});B.Line(Day()+FString::Printf(TEXT("tried to take food from %s and was caught."),*Name(V,V.Folk[Done].Life.Id)));}
            if(Done==Me&&!B.Caught.FindOrAdd(DoerId)++){B.Why.Add(DoerId,{TEXT("whom they had caught stealing"),-1,-1});B.Line(Day()+FString::Printf(TEXT("caught %s trying to take food from their store."),*Name(V,DoerId)));}
            break;
        case ETieEvent::MadeGood:
            if(Doer==Me){B.Why.Add(V.Folk[Done].Life.Id,{TEXT("to whom they had made amends"),1,1});B.Line(Day()+FString::Printf(TEXT("was faced by %s over a wrong, and made it good."),*Name(V,V.Folk[Done].Life.Id)));}
            if(Done==Me){B.Why.Add(DoerId,{TEXT("who had made a wrong good"),1,1});B.Line(Day()+FString::Printf(TEXT("faced %s over a wrong, and %s made it good."),*Name(V,DoerId),V.Folk[Doer].Sex?TEXT("she"):TEXT("he")));}
            break;
        case ETieEvent::PaidBack:
            if(Doer==Me){B.Why.Add(V.Folk[Done].Life.Id,{TEXT("whom they had made pay"),2,-1});B.Line(Day()+FString::Printf(TEXT("faced %s over an old wrong, fought, and won."),*Name(V,V.Folk[Done].Life.Id)));}
            if(Done==Me){B.Why.Add(DoerId,{TEXT("who had beaten them"),-1,2});B.Line(Day()+FString::Printf(TEXT("was faced by %s over an old wrong, fought, and was beaten."),*Name(V,DoerId)));}
            break;
        case ETieEvent::Rebuffed:
            if(Doer==Me){B.Why.Add(V.Folk[Done].Life.Id,{TEXT("who had beaten them off"),-1,-1});B.Line(Day()+FString::Printf(TEXT("faced %s over a wrong, fought, and was beaten off."),*Name(V,V.Folk[Done].Life.Id)));}
            if(Done==Me){B.Why.Add(DoerId,{TEXT("whom they had beaten off"),-1,-1});B.Line(Day()+FString::Printf(TEXT("was faced by %s over a wrong, and beat them off."),*Name(V,DoerId)));}
            break;
        case ETieEvent::Forgave:
            if(Doer==Me){B.Why.Add(V.Folk[Done].Life.Id,{TEXT("whom they had forgiven"),1,1});B.Line(Day()+FString::Printf(TEXT("let go of the wrong %s had done them."),*Name(V,V.Folk[Done].Life.Id)));}
            if(Done==Me){B.Why.Add(DoerId,{TEXT("who had forgiven them"),1,1});B.Line(Day()+FString::Printf(TEXT("was forgiven by %s."),*Name(V,DoerId)));}
            break;
        case ETieEvent::DrivenOff:
            if(Doer==Me){B.Why.Add(V.Folk[Done].Life.Id,{TEXT("whom they had driven off"),-1,-1});B.Line(Day()+FString::Printf(TEXT("drove %s off."),*Name(V,V.Folk[Done].Life.Id)));}
            if(Done==Me){B.Why.Add(DoerId,{TEXT("who had driven them off"),-1,-1});B.Line(Day()+FString::Printf(TEXT("was driven off by %s, and kept away after."),*Name(V,DoerId)));}
            break;
        case ETieEvent::Forced:
            if(Doer==Me){B.Why.Add(V.Folk[Done].Life.Id,{TEXT("whom they had robbed by force"),2,-1});B.Line(Day()+FString::Printf(TEXT("hungry, took food from %s by force."),*Name(V,V.Folk[Done].Life.Id)));}
            if(Done==Me){B.Why.Add(DoerId,{TEXT("who had robbed them by force"),-1,2});B.Line(Day()+FString::Printf(TEXT("was robbed by force by %s."),*Name(V,DoerId)));}
            break;
        case ETieEvent::KinWronged:
            if(Done==Me)B.Why.Add(DoerId,{TEXT("who had wronged their kin"),-1,2});
            break;
        case ETieEvent::Watched:
            if(Done==Me&&!B.Watched.FindOrAdd(DoerId)++)B.Line(Day()+FString::Printf(TEXT("watched %s at work and picked up the craft."),*Name(V,DoerId)));
            break;
        case ETieEvent::Bereaved: case ETieEvent::Orphaned:
            if(Done==Me){
                const EDeath* C=B.Cause.Find(DoerId);
                B.Line(Day()+FString::Printf(TEXT("%s %s, their %s, to %s."),E==ETieEvent::Orphaned?TEXT("was orphaned: lost"):TEXT("lost"),*Name(V,DoerId),
                    Detail>=0&&Detail<int(EMindKin::Count)?KinWords[Detail]:TEXT("kin"),C?DeathWords[int(*C)]:TEXT("death")));
            }
            break;
        default: break;
        }
    };
    M.Drifted=[&B,&M,&R,Mine,Name](const FSettlement& V,const FFolk& H,int Row,int32 About,int Axis,int Delta,int Times){
        if(!Mine(V)||B.Dead||H.Life.Id!=B.Id)return;
        // Upbringing is one cause in the soul lines; who raised them, and on how many days, is told beside it.
        const FString Cause=Row>=0?R.Mind.Memories[Row].Cause:FString(TEXT("upbringing"));
        B.Season_[Axis].FindOrAdd(Cause)+=Delta;B.Life_[Axis].FindOrAdd(Cause)+=Delta;
        B.SeasonTimes[Axis].FindOrAdd(Cause)++;B.LifeTimes[Axis].FindOrAdd(Cause)++;
        if(Row<0){int& Last=B.LastRaised.FindOrAdd(About,-1);if(Last!=M.Day){Last=M.Day;B.RaisedBy.FindOrAdd(About)++;}}
    };
    M.Dying=[&B,&M,Mine,Name,Day](const FSettlement& V,int Slot,EDeath Cause){
        if(!Mine(V))return;
        const auto& F=V.Folk[Slot];
        B.Cause.Add(F.Life.Id,Cause);
        if(F.Life.Id!=B.Id||B.Dead)return;
        const auto& R=M.Catalogue();
        Flush(B,M,V);
        B.Line(Day()+FString::Printf(TEXT("died of %s, aged %d."),DeathWords[int(Cause)],M.Age(F)/FMath::Max(1,M.DaysPerYear)));
        B.Line(TEXT("  At the end: ")+SheetWords(M,V,F)+TEXT("."));
        B.Line(SoulSummary(B,F));
        if(F.Flags&FFolk::MemoryFlag){
            B.Line(TEXT("What they still remembered at the end:"));
            const auto Held=V.MemoriesOf(F.Life.Id);
            for(int I=Held.Num()-1;I>=0;I--)B.Line(FString::Printf(TEXT("  - %s (day %d)"),*FolkRemembers(R,V,Held[I]),M.Lived(Held[I])));
        }
        B.Dead=true;
    };
}
// Runs a salt to the end for one person's life and writes it; Which names the person or how to pick them.
FString WriteLife(const AGenesis& P,const FFolkRules& Rules,int Salt,int Years,const FString& Which,FString& Path)
{
    FFolkMap Fresh;
    Fresh.Found(P,MindLab.Villages,MindLab.Members,Salt,&Rules);
    const int Days=Years*Fresh.DaysPerYear;
    int Village=INDEX_NONE;int32 Id=0;
    if(Which.IsNumeric())Id=FCString::Atoi(*Which);
    else{
        // A watching run of the same salt picks them; the history is the same with or without hooks.
        FFolkMap Pick=Fresh;
        TMap<int64,int> Losses;
        Pick.Happened=[&](const FSettlement& V,ETieEvent E,int,int Done,int){
            const bool Count=Which==TEXT("most-robbed")?(E==ETieEvent::Taken||E==ETieEvent::Forced):(E==ETieEvent::Bereaved||E==ETieEvent::Orphaned);
            if(Count&&V.Folk.IsValidIndex(Done))Pick.Later(V,[&Losses,K=int64(&V-Pick.Villages.GetData())<<32|uint32(V.Folk[Done].Life.Id)]{Losses.FindOrAdd(K)++;});
        };
        Pick.Advance(Days);
        Pick.Happened=nullptr;
        int64 Best=-1;
        for(int I=0;I<Pick.Villages.Num();I++)for(const auto& F:Pick.Villages[I].Folk){
            if(!F.Alive()&&Which!=TEXT("most-bereaved")&&Which!=TEXT("most-robbed"))continue;
            int64 Score=-1;
            if(Which==TEXT("eldest"))Score=Pick.Age(F);
            else if(Which==TEXT("most-regarded"))Score=F.Standing;
            else if(Which==TEXT("most-vengeful"))Score=1000+F.Soul.Q[int(ESoulAxis::Veng)]-F.Born.Q[int(ESoulAxis::Veng)];
            else if(Which==TEXT("most-good"))Score=1000+F.Soul.Q[int(ESoulAxis::Good)]-F.Born.Q[int(ESoulAxis::Good)];
            else if(Which==TEXT("most-bereaved")||Which==TEXT("most-robbed")){const int* L=Losses.Find(int64(I)<<32|uint32(F.Life.Id));Score=L?*L*100000+(F.Alive()?Pick.Age(F):0):-1;}
            if(Score>Best){Best=Score;Village=I;Id=F.Life.Id;}
        }
        // The most bereaved may have died; their loss count still names them (the ledger keeps the dead).
        if(Which==TEXT("most-bereaved")||Which==TEXT("most-robbed")){
            for(const auto& L:Losses)if(L.Value*100000>Best){Best=L.Value*100000;Village=int(L.Key>>32);Id=int32(L.Key&0xffffffff);}
        }
    }
    if(Village<0)for(int I=0;I<Fresh.Villages.Num()&&Village<0;I++){
        // A numeric id: the village they were founded in or born into (ids are unique across the map).
        FFolkMap Probe=Fresh;
        for(const auto& F:Probe.Villages[I].Folk)if(F.Life.Id==Id)Village=I;
    }
    if(Village<0){
        FFolkMap Probe=Fresh;Probe.Advance(Days);
        for(int I=0;I<Probe.Villages.Num()&&Village<0;I++){if(MindSlot(Probe.Villages[I],Id)>=0||Probe.Villages[I].Buried(Id))Village=I;}
    }
    if(Village<0)return FString();
    FFolkMap M=Fresh;
    FLifeBook B;B.Village=Village;B.Id=Id;
    Attach(B,M);
    const auto& V0=M.Villages[Village];
    if(const int S=MindSlot(V0,Id);S>=0){
        const auto& F=V0.Folk[S];
        // Who they began with: a founder's partner and children are already there on day 0.
        const auto& R=M.Catalogue();
        TArray<FString> Kids;
        for(const auto& C:V0.Folk)if(C.Alive()&&(C.Life.Parent==Id||C.Father==Id))Kids.Add(FolkName(R,V0,C.Life.Id));
        FString With;
        if(V0.Folk.IsValidIndex(F.Partner)&&V0.Folk[F.Partner].Alive())With+=TEXT(", with their partner ")+FolkName(R,V0,V0.Folk[F.Partner].Life.Id);
        if(!Kids.IsEmpty())With+=(With.IsEmpty()?TEXT(", with "):TEXT(" and "))+FString(Kids.Num()==1?TEXT("their child "):TEXT("their children "))+FString::Join(Kids,TEXT(", "));
        B.Line(FString::Printf(TEXT("  Day 0: among the founders of the village, aged %d%s."),M.Age(F)/FMath::Max(1,M.DaysPerYear),*With));
        B.Line(TEXT("  At the start: ")+SheetWords(M,V0,F)+TEXT("."));
    }
    while(M.Day<Days){
        M.Advance(M.Day+1);
        const int Season=M.Day*4/FMath::Max(1,M.DaysPerYear);
        if(Season!=B.Season&&!B.Dead&&M.Day<Days){Flush(B,M,M.Villages[Village]);B.Season=Season;}
    }
    const auto& V=M.Villages[Village];
    if(!B.Dead){
        Flush(B,M,V);
        const int S=MindSlot(V,Id);
        if(S>=0){
            const auto& F=V.Folk[S];
            const auto& R=M.Catalogue();
            B.Line(FString::Printf(TEXT("Still living at the end, aged %d, standing %d."),M.Age(F)/FMath::Max(1,M.DaysPerYear),F.Standing));
            B.Line(TEXT("  At the end: ")+SheetWords(M,V,F)+TEXT("."));
            B.Line(SoulSummary(B,F));
            if(F.Flags&FFolk::MemoryFlag){
                B.Line(TEXT("What they remember:"));
                const auto Held=V.MemoriesOf(Id);
                for(int I=Held.Num()-1;I>=0;I--){
                    const int Felt=M.Felt(F,Held[I]);
                    B.Line(FString::Printf(TEXT("  - %s (day %d%s)"),*FolkRemembers(R,V,Held[I]),M.Lived(Held[I]),Felt?*FString::Printf(TEXT(", still felt %+d"),Felt):TEXT("")));
                }
            }
        }
    }
    M.Told=nullptr;M.Happened=nullptr;M.Dying=nullptr;
    const auto& R=M.Catalogue();
    uint8 Sex=0;int32 House=0;
    if(const int S=MindSlot(V,Id);S>=0){Sex=V.Folk[S].Sex;House=V.Folk[S].House;}
    else if(const auto* D=V.Buried(Id)){Sex=D->Sex;House=D->House;}
    const FString Head=FString::Printf(TEXT("The life of %s, a %s of house %s, village %d (salt %d, %d years, data %s; picked as %s).\n"),
        *FolkName(R,V,Id),Sex?TEXT("woman"):TEXT("man"),*FolkHouse(R,V,House),Village,Salt,Years,*Rules.Folder,*Which);
    Path=FPaths::ProjectSavedDir()/TEXT("Automation")/FString::Printf(TEXT("life-salt%d-%d.txt"),Salt,Id);
    FFileHelper::SaveStringToFile(Head+B.Text,*Path);
    return Head+B.Text;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkMindCheck,"Godgame.Genesis.FolkMind",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkMindCheck::RunTest(const FString& Params)
{
    const auto& Rules=FFolkRules::Shared();
    if(!TestTrue(TEXT("Folk rules load with a mind"),Rules.Valid&&Rules.Mind.Active))return false;
    const auto& Mind=Rules.Mind;
    constexpr int Full=FMindCaps::Full;
    // 0. A named data folder that does not exist fails loudly, with the folder named.
    {
        AddExpectedMessage(TEXT("Folk rules unavailable from SoulsLab/NoSuchFolder"),ELogVerbosity::Error,EAutomationExpectedMessageFlags::Contains,1,false);
        const auto& Missing=FFolkRules::From(TEXT("SoulsLab/NoSuchFolder"));
        UE_LOG(LogTemp,Display,TEXT("Folk mind missing_folder valid=%d error=\"%s\""),Missing.Valid,*Missing.Error);
        TestTrue(TEXT("A data folder that does not exist fails with the folder named"),!Missing.Valid&&Missing.Error.Contains(TEXT("SoulsLab/NoSuchFolder"))&&Missing.Error.Contains(TEXT("missing")));
    }
    // i. Malformed needs, mind and names files fail with the file, the row and the field.
    {
        AddExpectedMessage(TEXT("Folk rules unavailable from SoulsLab/BadMind"),ELogVerbosity::Error,EAutomationExpectedMessageFlags::Contains,1,false);
        const auto& Bad=FFolkRules::From(TEXT("SoulsLab/BadMind"));
        UE_LOG(LogTemp,Display,TEXT("Folk mind bad_folder valid=%d error=\"%s\""),Bad.Valid,*Bad.Error);
        TestTrue(TEXT("A mind file naming an unknown event fails with its message"),!Bad.Valid&&Bad.Error==TEXT("folk-mind.json: grieving: on: unknown event wept"));
        FString Needs,MindText,Names,Error;
        const FString Dir=FPaths::ProjectContentDir()/TEXT("Seed/Souls/");
        if(!TestTrue(TEXT("Mind files read"),FFileHelper::LoadFileToString(Needs,*(Dir+TEXT("folk-needs.json")))&&FFileHelper::LoadFileToString(MindText,*(Dir+TEXT("folk-mind.json")))&&
            FFileHelper::LoadFileToString(Names,*(Dir+TEXT("folk-names.json")))))return false;
        auto OptionOf=[&](const FString& N){return Rules.Policy.Find(N);};
        auto ActOf=[](const FString& N){return FFolkRules::ActIndex(N);};
        auto GodActOf=[&](const FString& N){return Rules.Acts.IndexOfByPredicate([&](const FFolkActRow& A){return A.Id==N;});};
        struct FCase {int File;const TCHAR* From;const TCHAR* To;const TCHAR* Expect;};
        const FCase Cases[]={
            {0,TEXT("\"source\": \"meter\", \"rise\": 3,"),TEXT("\"source\": \"meters\", \"rise\": 3,"),TEXT("folk-needs.json: curiosity: source: needs food")},
            {0,TEXT("\"rise\": 2.5,"),TEXT("\"rise\": -1,"),TEXT("folk-needs.json: longing: rise: needs a number 0..255")},
            {0,TEXT("{ \"on\": \"discovered\", \"role\": \"done\", \"amount\": 120 }"),TEXT("{ \"on\": \"discover\", \"role\": \"done\", \"amount\": 120 }"),TEXT("folk-needs.json: curiosity eases 0: on: unknown event discover")},
            {0,TEXT("\"trait\": \"learning\""),TEXT("\"trait\": \"learnin\""),TEXT("folk-needs.json: curiosity: trait: unknown trait rule learnin")},
            {0,TEXT("{ \"while\": \"household\", \"amount\": 3 }"),TEXT("{ \"while\": \"household\", \"act\": \"court\", \"amount\": 3 }"),TEXT("folk-needs.json: company eases 0: on: needs exactly one of on, act or while")},
            {0,TEXT("\"wake\": 650,"),TEXT("\"wak\": 650,"),TEXT("folk-needs.json: company: wak: unknown field")},
            {0,TEXT("\"explore\": \"curiosity\""),TEXT("\"explore\": \"curious\""),TEXT("folk-needs.json: craft: explore: unknown need curious")},
            {0,TEXT("\"level\": 450"),TEXT("\"level\": 1450"),TEXT("folk-needs.json: mentor: level: needs a number 0..1000")},
            {1,TEXT("{ \"option\": \"visit\", \"low\": 80, \"high\": 0 }"),TEXT("{ \"option\": \"vist\", \"low\": 80, \"high\": 0 }"),TEXT("folk-mind.json: mood tilt vist: option: unknown option vist")},
            {1,TEXT("{ \"rule\": \"foraging\","),TEXT("{ \"rule\": \"forage\","),TEXT("folk-mind.json: mood rule forage: rule: unknown rule forage")},
            {1,TEXT("\"memory\": { \"cap\": 8,"),TEXT("\"memory\": { \"cap\": 80,"),TEXT("folk-mind.json: memory: cap: needs a number 0..16")},
            {1,TEXT("\"on\": \"bereaved\", \"kin\": \"child\""),TEXT("\"on\": \"bereaved\", \"kin\": \"cousin\""),TEXT("folk-mind.json: lost-child: kin: needs partner, child, parent or sibling")},
            {1,TEXT("\"feeling\": -25, \"byRegard\": true"),TEXT("\"feeling\": -40, \"byRegard\": true"),TEXT("folk-mind.json: lost-child: feeling: can reach 80")},
            {1,TEXT("{ \"option\": \"keep-food\", \"amount\": 150 }"),TEXT("{ \"option\": \"keep-food\", \"amont\": 150 }"),TEXT("folk-mind.json: hungry tilt 0: amont: unknown field")},
            {1,TEXT("\"on\": \"fellIll\", \"holder\": \"done\", \"about\": \"detail\""),TEXT("\"on\": \"fellIll\", \"holder\": \"done\", \"about\": \"other\""),TEXT("folk-mind.json: fell-ill: about: this event has no other party")},
            {1,TEXT("\"lasts\": 4, \"keep\": 100,"),TEXT("\"lasts\": 0, \"keep\": 100,"),TEXT("folk-mind.json: recovered: lasts: needs a number 1..10000")},
            {2,TEXT("\"house\": { \"head\""),TEXT("\"hose\": { \"head\""),TEXT("folk-names.json: folk: hose: unknown field")},
            {2,TEXT("\"middleChance\": 0.1,"),TEXT("\"middleChance\": 1.5,"),TEXT("folk-names.json: folk: house.middleChance: needs a number 0..1")},
            {2,TEXT("\"female\": { \"head\""),TEXT("\"female\": { \"heads\""),TEXT("folk-names.json: folk: given.female.heads: unknown field")},
        };
        auto Parse=[&](int File,const FString& Text,FString& Err){
            if(File==0){FFolkMind Probe;return Probe.ParseNeeds(Text,ActOf,Err);}
            if(File==1){FFolkMind Probe;return Probe.ParseMind(Text,OptionOf,GodActOf,Err);}
            FFolkNames Probe;return Probe.Parse(Text,Err);
        };
        const FString* Texts[]={&Needs,&MindText,&Names};
        int Right=0,Count=0;
        for(const auto& C:Cases){
            const FString Changed=Texts[C.File]->Replace(C.From,C.To);
            const bool Loaded=Parse(C.File,Changed,Error);
            const bool Ok=Changed!=*Texts[C.File]&&!Loaded&&Error.StartsWith(C.Expect);
            Right+=Ok;Count++;
            UE_LOG(LogTemp,Display,TEXT("Folk mind bad_data expect=\"%s\" got=\"%s\" ok=%d"),C.Expect,Loaded?TEXT("loaded"):*Error,Ok);
        }
        const TCHAR* Files[]={TEXT("folk-needs.json"),TEXT("folk-mind.json"),TEXT("folk-names.json")};
        for(int F=0;F<3;F++){
            const bool Loaded=Parse(F,Texts[F]->Left(Texts[F]->Len()/2),Error);
            const bool Ok=!Loaded&&Error==FString::Printf(TEXT("%s: file: file: not JSON"),Files[F]);
            Right+=Ok;Count++;
            UE_LOG(LogTemp,Display,TEXT("Folk mind bad_data expect=\"%s not JSON\" got=\"%s\" ok=%d"),Files[F],Loaded?TEXT("loaded"):*Error,Ok);
        }
        TestEqual(TEXT("Every malformed needs, mind and names row fails with its file, row and field"),Right,Count);
        TestTrue(TEXT("The production mind files parse"),Parse(0,Needs,Error)&&Parse(1,MindText,Error)&&Parse(2,Names,Error));
    }
    const auto& NoMind=FFolkRules::From(TEXT("SoulsLab/NoMind"));
    if(!TestTrue(TEXT("The NoMind control loads and is inert"),NoMind.Valid&&!NoMind.Mind.Active&&NoMind.Mind.Cap==0))return false;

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
    FFolkMap Small;
    if(!TestTrue(TEXT("A small map founds"),Small.Found(P,MindLab.Small,MindLab.Members)>0&&Small.Valid()))return false;
    const int Year=Small.DaysPerYear;
    // Cost lab: a day's cost with the mind and with NoMind (best of three), and the history fingerprint a speed pass
    // must keep: the saved bytes of salt 3 after two local years at 10,000 folk (length, CRC, SHA-1). A lab check, not an
    // assertion: any rule or data change moves it. -FolkCost runs it after the gate; -FolkCostOnly runs only it.
    // Per worker count (1, 2, 4, 8 and every worker, or -FolkThreads=N alone): best of three with the mind and with
    // NoMind, every run's saved bytes against the first run's, and the fingerprint.
    auto CostLab=[&](){
        FFolkMap Mind0,Control;
        Mind0.Found(P,MindLab.Villages,MindLab.Members);
        Control.Found(P,MindLab.Villages,MindLab.Members,0,&NoMind);
        const int Every=FTaskGraphInterface::Get().GetNumWorkerThreads()+1;
        int Named=0;FParse::Value(FCommandLine::Get(),TEXT("FolkThreads="),Named);
        TArray<int> Counts;
        if(Named>0)Counts.Add(Named);else for(int N:{1,2,4,8,Every})Counts.AddUnique(N);
        TArray<uint8> FirstMind,FirstControl,FirstPrint;
        int Runs=0,Matched=0;
        for(const int Workers:Counts){
            double Best=1e9,BestControl=1e9;
            for(int Run=0;Run<3;Run++){
                FFolkMap A=Mind0;A.Threads=Workers;
                double T0=FPlatformTime::Seconds();
                A.Advance(Year);
                Best=FMath::Min(Best,(FPlatformTime::Seconds()-T0)*1000./Year);
                FFolkMap B=Control;B.Threads=Workers;
                T0=FPlatformTime::Seconds();
                B.Advance(Year);
                BestControl=FMath::Min(BestControl,(FPlatformTime::Seconds()-T0)*1000./Year);
                const TArray<uint8> BytesA=MindBytes(A),BytesB=MindBytes(B);
                if(FirstMind.IsEmpty()){FirstMind=BytesA;FirstControl=BytesB;}
                Runs+=2;Matched+=(BytesA==FirstMind)+(BytesB==FirstControl);
            }
            UE_LOG(LogTemp,Display,TEXT("Folk cost workers=%d best_ms_per_day=%.4f no_mind_best=%.4f"),Workers,Best,BestControl);
            FFolkMap Print;
            Print.Found(P,MindLab.Villages,MindLab.Members,3);
            Print.Threads=Workers;
            Print.Advance(2*Year);
            const TArray<uint8> Bytes=MindBytes(Print);
            if(FirstPrint.IsEmpty())FirstPrint=Bytes;
            Runs++;Matched+=Bytes==FirstPrint;
            const FSHAHash Sha=FSHA1::HashBuffer(Bytes.GetData(),Bytes.Num());
            UE_LOG(LogTemp,Display,TEXT("Folk cost fingerprint workers=%d salt=3 days=%d folk=%d bytes=%d crc=%08x sha1=%s"),Workers,2*Year,Print.Living(),Bytes.Num(),FCrc::MemCrc32(Bytes.GetData(),Bytes.Num()),*Sha.ToString());
        }
        UE_LOG(LogTemp,Display,TEXT("Folk cost same_bytes runs=%d matched=%d every_worker=%d"),Runs,Matched,Every);
    };
    if(FParse::Param(FCommandLine::Get(),TEXT("FolkCostOnly"))){CostLab();return true;}

    // b. One loop over every need row: a source row reads its mechanic in range; a meter rises as its row says (axis,
    // trait and age band) and every ease lowers it by its amount; meters stay in range over a year.
    {
        int Rows=0,Right=0;
        for(int Row=0;Row<Mind.Needs.Num();Row++){
            const auto& N=Mind.Needs[Row];
            bool Ok=true;
            FString Notes;
            if(N.Source!=ENeedSource::Meter){
                const auto& V=Small.Villages[0];
                int Lo=1000,Hi=0;
                for(const auto& F:V.Folk)if(F.Alive()){const int L=Small.Need(V,F,Row);Lo=FMath::Min(Lo,L);Hi=FMath::Max(Hi,L);}
                Ok=Lo>=0&&Hi<=1000&&(N.Source!=ENeedSource::Constant||(Lo==N.Level&&Hi==N.Level));
                if(N.Source==ENeedSource::Care){
                    // A parent of a newborn feels the young level; nobody with no child feels more than the floor.
                    FFolkMap M=Small;
                    auto& W=M.Villages[0];
                    int Parent=INDEX_NONE,Child=INDEX_NONE;
                    for(int I=0;I<W.Folk.Num()&&Parent<0;I++)if(W.Folk[I].Alive()&&M.Adult(W.Folk[I]))Parent=I;
                    for(int I=0;I<W.Folk.Num()&&Child<0;I++)if(W.Folk[I].Alive()&&!M.Adult(W.Folk[I])&&I!=Parent)Child=I;
                    if(Parent>=0&&Child>=0){
                        W.Folk[Child].Life.Born=M.Day;W.Folk[Child].Life.Parent=W.Folk[Parent].Life.Id;W.Folk[Child].Cold=0;W.Folk[Parent].Child=int16(Child);
                        const int Newborn=M.Need(W,W.Folk[Parent],Row);
                        W.Folk[Parent].Child=-1;
                        const int None=M.Need(W,W.Folk[Parent],Row);
                        Ok&=Newborn==FMath::Max(N.Floor,N.Young)&&None==N.Floor;
                        Notes=FString::Printf(TEXT(" newborn=%d none=%d"),Newborn,None);
                    }else Ok=false;
                }
                UE_LOG(LogTemp,Display,TEXT("Folk mind need row=%s source=%d level_range=%d..%d%s ok=%d"),*N.Id,int(N.Source),Lo,Hi,*Notes,Ok);
                Rows++;Right+=Ok;
                continue;
            }
            const int K=N.Meter;
            // Rise: someone the row rises for, from empty, one day.
            auto Rise=[&](int Axis,int& Got,int& Want)->bool{
                FFolkMap M=Small;
                auto& V=M.Villages[0];
                for(int S=0;S<V.Folk.Num();S++){
                    auto& F=V.Folk[S];
                    if(!F.Alive()||!M.Adult(F))continue;
                    const uint8 H=Holds(V,F);
                    if(N.RisesWhile&&!(N.RisesWhile&H))continue;
                    double Old=double(M.BodyAge(F))/M.DaysPerYear,Band=1;
                    if(N.Bands){Band=0;for(int I=0;I<N.Bands&&N.BandFrom[I]<=Old;I++)Band=N.BandFactor[I];}
                    if(Band<=0)continue;
                    if(N.Axis>=0&&Axis)F.Soul.Q[N.Axis]=int16(Axis);
                    double R=N.Rise256;
                    if(N.Axis>=0)R*=FMath::Max(0.,1.+N.AxisScale*F.Soul.Q[N.Axis]/1000.);
                    if(N.Trait>=0)R*=FMath::Pow(M.Scale(F,EFolkScale(N.Trait)),N.TraitPower);
                    R*=Band;
                    int W=FMath::Min(Full,FMath::RoundToInt(R));
                    for(const auto& E:N.Eases)if(E.While>=0&&(H>>E.While&1))W=FMath::Max(0,W-E.Amount);
                    F.Meter[K]=0;
                    bool Event=false;
                    M.Meters(V,S,Event);
                    Got=F.Meter[K];Want=W;
                    return true;
                }
                return false;
            };
            int Got=0,Want=0;
            Ok&=Rise(0,Got,Want)&&Got==Want;
            Notes+=FString::Printf(TEXT(" rise=%d expected=%d"),Got,Want);
            if(N.Axis>=0&&N.AxisScale!=0){
                int Lo=0,Hi=0,W=0;
                Rise(-MindLab.Axis,Lo,W);Rise(MindLab.Axis,Hi,W);
                Ok&=(Hi>Lo)==(N.AxisScale>0);
                Notes+=FString::Printf(TEXT(" axis_low=%d axis_high=%d"),Lo,Hi);
            }
            // Wake: crossing the level wakes a decision.
            {
                FFolkMap M=Small;
                auto& V=M.Villages[0];
                int S=INDEX_NONE;
                for(int I=0;I<V.Folk.Num()&&S<0;I++)if(V.Folk[I].Alive()&&M.Adult(V.Folk[I])&&(!N.RisesWhile||(N.RisesWhile&Holds(V,V.Folk[I]))))S=I;
                bool Woke=false;
                if(S>=0){V.Folk[S].Meter[K]=uint16(FMath::Max(0,N.Wake256-1));M.Meters(V,S,Woke);}
                Notes+=FString::Printf(TEXT(" wakes=%d"),Woke);
                Ok&=S<0||Woke||N.Rise256==0;
            }
            // Every ease lowers it by its amount.
            for(int E=0;E<N.Eases.Num();E++){
                const auto& X=N.Eases[E];
                if(X.While>=0)continue; // checked with the rise above
                FFolkMap M=Small;
                auto& V=M.Villages[0];
                int A=0,B=0;
                if(!Pair(M,V,A,B)){Ok=false;break;}
                if(X.On!=ETieEvent::Count){
                    const bool Alone=TieAlone(X.On)||X.On==ETieEvent::Act;
                    const int Doer=Alone?INDEX_NONE:A,Done=B;
                    V.Folk[A].Meter[K]=V.Folk[B].Meter[K]=uint16(Full);
                    int Expect[2]={Full,Full}; // doer, done
                    for(const auto& Y:N.Eases)if(Y.On==X.On){
                        if(Y.Role!=EEaseRole::Done&&Doer>=0)Expect[0]-=Y.Amount;
                        if(Y.Role!=EEaseRole::Doer)Expect[1]-=Y.Amount;
                    }
                    M.Happen(V,X.On,Doer,Done,1,1.,0,0);
                    const bool Hit=(Doer<0||V.Folk[A].Meter[K]==FMath::Max(0,Expect[0]))&&V.Folk[B].Meter[K]==FMath::Max(0,Expect[1]);
                    Ok&=Hit;
                    Notes+=FString::Printf(TEXT(" ease_on_%s=%d"),FFolkTies::EventName(X.On),Hit);
                }else{
                    // A finished act: the same day with the act finishing and with nothing held (Finish runs before Decide).
                    const int Option=Rules.OptionOf[X.Act];
                    FFolkMap Idle=Small;
                    auto& IV=Idle.Villages[0];
                    auto Set=[&](FFolkMap& Map,FSettlement& W,bool Doing){
                        auto& F=W.Folk[A];
                        F.Meter[K]=uint16(Full);F.Food=float(F.Food+50);F.Tired=0;
                        F.Option=Doing?uint8(Option):uint8(255);F.Days=Doing?1:0;F.Target=Doing?int16(B):int16(-1);
                        for(int S=0;S<Matter::SubstanceCount;S++)if(W.Has(S)){F.Subject=uint8(S);break;}
                        // A day of study is a check now, and a good one can finish a discovery that day, which eases the meter
                        // again through its own row: knowing every study already keeps the act's own ease alone in view.
                        if(X.Act==int(EFolkAct::Study))F.Known=MAX_uint32;
                    };
                    Set(M,V,true);Set(Idle,IV,false);
                    M.Advance(M.Day+1);Idle.Advance(Idle.Day+1);
                    const int Diff=IV.Folk[A].Alive()&&V.Folk[A].Alive()?IV.Folk[A].Meter[K]-V.Folk[A].Meter[K]:-1;
                    const bool Hit=Diff==X.Amount;
                    Ok&=Hit;
                    Notes+=FString::Printf(TEXT(" ease_act_%s=%d(%d/%d)"),*Rules.Policy.Options[Option].Id,Hit,Diff,X.Amount);
                }
            }
            UE_LOG(LogTemp,Display,TEXT("Folk mind need row=%s meter=%d%s ok=%d"),*N.Id,K,*Notes,Ok);
            Rows++;Right+=Ok;
        }
        // In range over a year, and how the meters sit at its end.
        FFolkMap Lived=Small;
        Lived.Advance(Year);
        bool InRange=Lived.Valid();
        FString Levels;
        for(int K=0;K<Mind.Meters;K++){
            const int R=Mind.MeterRow[K];
            int64 Sum=0;int N=0,Pressing=0,Top=0;
            for(const auto& V:Lived.Villages)for(const auto& F:V.Folk)if(F.Alive()){
                const int L=Lived.Need(V,F,R);
                InRange&=F.Meter[K]<=Full&&L>=0&&L<=1000;
                Sum+=L;N++;Pressing+=L>=Mind.Needs[R].Wake;Top+=F.Meter[K]==Full;
            }
            Levels+=FString::Printf(TEXT(" %s_mean=%.0f pressing=%.3f full=%.3f"),*Mind.Needs[R].Id,double(Sum)/FMath::Max(1,N),double(Pressing)/FMath::Max(1,N),double(Top)/FMath::Max(1,N));
        }
        UE_LOG(LogTemp,Display,TEXT("Folk mind needs year rows=%d right=%d in_range=%d woken=%lld%s"),Rows,Right,InRange,Lived.Stats.Woken,*Levels);
        TestTrue(TEXT("Every need row rises and is eased as its row says"),Rows==Mind.Needs.Num()&&Right==Rows);
        TestTrue(TEXT("Meters stay in range over a year"),InRange);
    }
    // c. One loop over every memory row: it forms on its event, for the right holder, about the right one, with its
    // feeling scaled the right way; a repeat refreshes; the feeling reaches nothing at lasts.
    {
        const int Forage=Rules.Policy.Find(TEXT("forage"));
        int Rows=0,Right=0;
        for(int Row=0;Row<Mind.Memories.Num();Row++){
            const auto& X=Mind.Memories[Row];
            struct FShot {bool Formed=false,Only=false,Other=false;int Feeling=0,Expect=0;int32 About=0,Want=0;};
            auto Fire=[&](int Axis,int Fond,FFolkMap& M,FShot& Out)->bool{
                auto& V=M.Villages[0];
                int A=0,B=0;
                if(!Pair(M,V,A,B))return false;
                const ETieEvent E=X.On;
                const int Doer=TieAlone(E)||E==ETieEvent::Act?INDEX_NONE:A,Done=B;
                const int Holder=X.Holder==ETieRole::Doer?Doer:Done,Other=X.Holder==ETieRole::Doer?Done:Doer;
                int Detail=-1;
                switch(E){
                case ETieEvent::Bereaved: case ETieEvent::Orphaned: Detail=X.Kin>=0?X.Kin:int(EMindKin::Parent);break;
                case ETieEvent::Injured: Detail=Forage;break;
                case ETieEvent::Told: Detail=Row;break; // a story leaves the hearer the memory it names
                case ETieEvent::FellIll: case ETieEvent::Recovered: case ETieEvent::Discovered: Detail=0;break;
                default: break;
                }
                auto& H=V.Folk[Holder];
                if(X.Axis>=0&&Axis)H.Soul.Q[X.Axis]=int16(Axis);
                if(E==ETieEvent::Act)V.Folk[Done].Food=0;
                const int32 OtherId=V.Folk.IsValidIndex(Other)?V.Folk[Other].Life.Id:0;
                if(X.ByRegard&&Fond)M.Tie(V,Holder,OtherId,Fond,Other);
                double F=X.Feeling;
                if(X.Axis>=0)F*=FMath::Max(0.,1.+X.Scale*H.Soul.Q[X.Axis]/1000.);
                if(X.ByRegard)F*=M.Regard(V,H,OtherId,Other)/Mind.RegardUnit;
                if(E==ETieEvent::Act)F*=X.Low+(1.-X.Low)*(X.Need==ETieNeed::Food?M.Hunger(V,H)/1000.:1.);
                Out.Expect=FMath::Clamp(FMath::RoundToInt(F),-FFolkMemory::MaxFeeling,FFolkMemory::MaxFeeling);
                Out.Want=X.About==EMemoryAbout::Other?OtherId:X.About==EMemoryAbout::Detail?Detail:X.About==EMemoryAbout::God?1:0;
                M.Happen(V,E,Doer,Done,1,1.,X.Act>=0?X.Act:0,Detail);
                int Count=0;
                for(const auto& Mem:V.MemoriesOf(H.Life.Id))if(Mem.Row==Row){Count++;Out.Feeling=Mem.Feeling;Out.About=Mem.About;}
                Out.Formed=Count>0;Out.Only=Count==1;
                if(OtherId)for(const auto& Mem:V.MemoriesOf(OtherId))Out.Other|=Mem.Row==Row;
                return true;
            };
            FFolkMap M=Small;
            FShot Shot;
            bool Ok=Fire(0,MindLab.Fond,M,Shot)&&Shot.Formed&&Shot.Only&&!Shot.Other&&Shot.Feeling==Shot.Expect&&Shot.About==Shot.Want;
            FString Notes=FString::Printf(TEXT(" formed=%d feeling=%d expected=%d about=%d want=%d other_holds=%d"),Shot.Formed,Shot.Feeling,Shot.Expect,Shot.About,Shot.Want,Shot.Other);
            // A repeat the next day refreshes the one memory.
            if(Ok){
                auto& V=M.Villages[0];
                int A=0,B=0;Pair(M,V,A,B);
                const int Holder=X.Holder==ETieRole::Doer?A:B;
                const int32 Id=V.Folk[Holder].Life.Id;
                M.Day++;
                const ETieEvent E=X.On;
                const int Doer=TieAlone(E)||E==ETieEvent::Act?INDEX_NONE:A;
                int Detail=-1;
                if(E==ETieEvent::Bereaved||E==ETieEvent::Orphaned)Detail=X.Kin>=0?X.Kin:int(EMindKin::Parent);
                else if(E==ETieEvent::Injured)Detail=Forage;
                else if(E==ETieEvent::Told)Detail=Row;
                else if(E==ETieEvent::FellIll||E==ETieEvent::Recovered||E==ETieEvent::Discovered)Detail=0;
                M.Happen(V,E,Doer,B,1,1.,X.Act>=0?X.Act:0,Detail);
                int Count=0;int Day=-1;
                const FFolkMemory* Mem=nullptr;
                for(const auto& Y:V.MemoriesOf(Id))if(Y.Row==Row){Count++;Day=M.Lived(Y);Mem=&Y;}
                const bool Refreshed=Count==1&&Day==M.Day&&Mem&&Mem->Count==1; // refreshed and counted once
                // Fading: fresh, then nothing at lasts.
                const auto& HolderF=V.Folk[Holder];
                const int Fresh=Mem?M.Felt(HolderF,*Mem):0;
                const FFolkMemory Copy=Mem?*Mem:FFolkMemory{};
                const int Lasts=M.Lasts(HolderF,Row); // the row's lasts times the holder's memory trait
                M.Day+=Lasts-1;
                const int Before=M.Felt(HolderF,Copy);
                M.Day++;
                const int Gone=M.Felt(HolderF,Copy);
                M.Day-=Lasts;
                const bool Fades=Fresh==Copy.Feeling&&FMath::Abs(Before)<=FMath::Abs(Fresh)&&Gone==0;
                Ok&=Refreshed&&Fades;
                Notes+=FString::Printf(TEXT(" repeats=%d refreshed=%d fresh=%d at_lasts_minus_1=%d at_lasts=%d"),Mem?int(Mem->Count):-1,Refreshed,Fresh,Before,Gone);
            }
            if(X.Axis>=0&&X.Scale!=0){
                FFolkMap L=Small,H=Small;FShot Lo,Hi;
                Fire(-MindLab.Axis,MindLab.Fond,L,Lo);Fire(MindLab.Axis,MindLab.Fond,H,Hi);
                const bool Way=(FMath::Abs(Hi.Feeling)>FMath::Abs(Lo.Feeling))==(X.Scale>0);
                Ok&=Way;
                Notes+=FString::Printf(TEXT(" axis_low=%d axis_high=%d"),Lo.Feeling,Hi.Feeling);
            }
            if(X.ByRegard){
                FFolkMap Wm=Small,Cm=Small;FShot W,C;
                Fire(0,MindLab.Warm,Wm,W);Fire(0,MindLab.Cool,Cm,C);
                const bool Way=FMath::Abs(W.Feeling)>FMath::Abs(C.Feeling);
                Ok&=Way;
                Notes+=FString::Printf(TEXT(" warm=%d cool=%d"),W.Feeling,C.Feeling);
            }
            UE_LOG(LogTemp,Display,TEXT("Folk mind memory row=%s on=%s%s ok=%d"),*X.Id,FFolkTies::EventName(X.On),*Notes,Ok);
            Rows++;Right+=Ok;
        }
        TestTrue(TEXT("Every memory row forms for the right holder, about the right one, scaled the right way, refreshes and fades"),Rows==Mind.Memories.Num()&&Right==Rows&&Rows>0);
        // The cap holds; the one that holds on least (the oldest of those) leaves; a weaker one is not kept.
        int Low=0,High=0,Mid=-1;
        for(int R=0;R<Mind.Memories.Num();R++){
            if(Mind.Memories[R].Keep<Mind.Memories[Low].Keep)Low=R;
            if(Mind.Memories[R].Keep>Mind.Memories[High].Keep)High=R;
        }
        for(int R=0;R<Mind.Memories.Num()&&Mid<0;R++)if(Mind.Memories[R].Keep>Mind.Memories[Low].Keep&&Mind.Memories[R].Keep<Mind.Memories[High].Keep)Mid=R;
        FFolkMap M=Small;
        auto& V=M.Villages[0];
        int S=INDEX_NONE;
        for(int I=0;I<V.Folk.Num()&&S<0;I++)if(V.Folk[I].Alive())S=I;
        const int32 Id=V.Folk[S].Life.Id;
        for(int K=0;K<Mind.Cap;K++){M.Remember(V,S,Mid,1000+K,-5);M.Day++;}
        M.Remember(V,S,High,2000,-5);
        const auto Held=V.MemoriesOf(Id);
        bool Out=true,In=false;
        for(const auto& Y:Held){Out&=Y.About!=1000;In|=Y.About==2000&&Y.Row==High;}
        const int64 Dropped=M.Stats.Dropped;
        M.Remember(V,S,Low,3000,-5);
        bool Weak=true;
        for(const auto& Y:V.MemoriesOf(Id))Weak&=Y.About!=3000;
        int Repeats=-1;
        for(int K=0;K<10;K++){M.Remember(V,S,High,2000,-5);M.Day++;}
        for(const auto& Y:V.MemoriesOf(Id))if(Y.About==2000&&Y.Row==High)Repeats=Y.Count;
        UE_LOG(LogTemp,Display,TEXT("Folk mind memory repeats after_10_more=%d saturates_at=%d words=\"%s\""),Repeats,FFolkMemory::MaxCount,
            *FolkRemembers(Rules,V,V.MemoriesOf(Id).Last()));
        TestTrue(TEXT("A repeat count rises and saturates"),Repeats==FFolkMemory::MaxCount);
        const bool Cap=Held.Num()==Mind.Cap&&V.MemoriesOf(Id).Num()==Mind.Cap&&Out&&In&&Weak&&M.Stats.Dropped==Dropped+1&&M.Valid();
        UE_LOG(LogTemp,Display,TEXT("Folk mind memory cap=%d held=%d oldest_weakest_left=%d strong_kept=%d weaker_not_kept=%d valid=%d (keeps low=%d mid=%d high=%d)"),
            Mind.Cap,Held.Num(),Out,In,Weak,M.Valid(),Mind.Memories[Low].Keep,Mid>=0?Mind.Memories[Mid].Keep:-1,Mind.Memories[High].Keep);
        TestTrue(TEXT("The cap holds and the right memory is pushed out"),Mid>=0&&Cap);
    }
    // d. Mood: hand-built cases equal the sum the data states; every mood rule and tilt row moves the right way.
    {
        FFolkMap M=Small;
        auto& V=M.Villages[0];
        int S=INDEX_NONE;
        for(int I=0;I<V.Folk.Num()&&S<0;I++)if(V.Folk[I].Alive()&&M.Adult(V.Folk[I])&&!(V.Folk[I].Flags&FFolk::MemoryFlag))S=I;
        auto& F=V.Folk[S];
        F.Food=1000;F.Tired=0;F.Cold=0;F.Life.Lean=0;
        for(auto& Mt:F.Meter)Mt=0;
        auto Stated=[&](){
            double Sum=FMath::RoundToInt(Mind.MoodBase);
            for(int R=0;R<Mind.Needs.Num();R++){
                const auto& N=Mind.Needs[R];
                const int L=M.Need(V,F,R);
                if(N.Mood>0&&L>N.MoodFrom)Sum-=FMath::RoundToInt(N.Mood*(L-N.MoodFrom)/double(1000-N.MoodFrom));
            }
            if(F.Flags&FFolk::MemoryFlag)for(const auto& Y:V.MemoriesOf(F.Life.Id))Sum+=M.Felt(Y);
            return FMath::RoundToInt(Sum);
        };
        const int Calm=M.MoodOf(V,F),CalmStated=Stated();
        for(int K=0;K<Mind.Meters;K++)F.Meter[K]=uint16(Full);
        double Weights=0;for(int K=0;K<Mind.Meters;K++)Weights+=Mind.Needs[Mind.MeterRow[K]].Mood;
        const int Pressed=M.MoodOf(V,F),PressedStated=Stated();
        const int LostChild=Mind.Memories.IndexOfByPredicate([](const FMemoryRow& R){return R.On==ETieEvent::Bereaved&&R.Kin==int(EMindKin::Child);});
        int Grieved=0,Half=0,HalfStated=0;
        if(LostChild>=0){
            M.Remember(V,S,LostChild,12345,-20);
            Grieved=M.MoodOf(V,F);
            M.Day+=M.Lasts(F,LostChild)/2;
            Half=M.MoodOf(V,F);HalfStated=Stated();
            M.Day-=M.Lasts(F,LostChild)/2;
        }
        const int L=Mind.Memories.IsValidIndex(LostChild)?M.Lasts(F,LostChild):1; // the row's lasts times this holder's memory trait
        const int HalfFelt=-20*(L-L/2)/L;
        UE_LOG(LogTemp,Display,TEXT("Folk mind mood calm=%d stated=%d base=%.0f pressed=%d stated=%d meter_weights=%.0f grieved=%d (expected %d) half_way=%d stated=%d felt=%d"),
            Calm,CalmStated,Mind.MoodBase,Pressed,PressedStated,Weights,Grieved,Pressed-20,Half,HalfStated,HalfFelt);
        TestTrue(TEXT("Mood equals the sum the data states"),Calm==CalmStated&&Pressed==PressedStated&&FMath::Abs(Calm-Pressed-FMath::RoundToInt(Weights))<=1&&
            LostChild>=0&&Grieved==Pressed-20&&Half==HalfStated&&FMath::Abs(Half-(Pressed+HalfFelt))<=1);
        // Rules: the factor at full low and full high mood against no mood.
        int RulesRight=0;
        for(const auto& Rr:Mind.MoodRules){
            const auto Rule=EBodyRule(Rr.Rule);
            F.Mood=0;const double Zero=M.Scale(F,Rule);
            F.Mood=int16(-Mind.MoodScale);const double Lo=M.Scale(F,Rule);
            F.Mood=int16(Mind.MoodScale);const double Hi=M.Scale(F,Rule);
            F.Mood=int16(Mind.MoodScale/2);const double Mid=M.Scale(F,Rule);
            const bool Ok=FMath::IsNearlyEqual(Lo/Zero,Rr.Low,1e-4)&&FMath::IsNearlyEqual(Hi/Zero,Rr.High,1e-4)&&FMath::IsNearlyEqual(Mid/Zero,1.+(Rr.High-1.)*.5,1e-4);
            RulesRight+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk mind mood rule=%d low=%.3f(%.3f) high=%.3f(%.3f) half_high=%.4f ok=%d"),Rr.Rule,Lo/Zero,Rr.Low,Hi/Zero,Rr.High,Mid/Zero,Ok);
        }
        TestTrue(TEXT("Every mood rule row moves its rule the right way"),RulesRight==Mind.MoodRules.Num()&&RulesRight>0);
        // Tilts, on someone with no memories.
        FFolkMap T=Small;
        auto& TV=T.Villages[0];
        auto& G=TV.Folk[S];
        int TiltsRight=0;
        for(const auto& Mt:Mind.MoodTilts){
            G.Mood=int16(-Mind.MoodScale);const int Lo=T.Tilt(TV,G,Mt.Option);
            G.Mood=int16(Mind.MoodScale);const int Hi=T.Tilt(TV,G,Mt.Option);
            G.Mood=0;const int Zero=T.Tilt(TV,G,Mt.Option);
            const bool Ok=Lo==FMath::RoundToInt(Mt.Low)&&Hi==FMath::RoundToInt(Mt.High)&&Zero==0;
            TiltsRight+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk mind mood tilt option=%s low=%d high=%d none=%d ok=%d"),*Rules.Policy.Options[Mt.Option].Id,Lo,Hi,Zero,Ok);
        }
        TestTrue(TEXT("Every mood tilt row moves its option the right way"),TiltsRight==Mind.MoodTilts.Num()&&TiltsRight>0);
        // Mood closes against its receipts (SoulSketcher): day by day over two years, for every seventh person of a village,
        // mood is the base plus its named terms (each need row's whole points, each memory's felt points), and mood today
        // minus mood yesterday is the sum of the terms that changed (rose, eased, formed, faded, pushed out). Nothing else.
        {
            FFolkMap Run=Small;
            using FTerms=TMap<FString,int>;
            auto Terms=[&](const FSettlement& V,const FFolk& F,FTerms& Out){
                Out.Reset();
                for(int N=0;N<Mind.Needs.Num();N++){
                    const auto& Row=Mind.Needs[N];
                    if(Row.Mood<=0)continue;
                    const int Lv=Run.Need(V,F,N);
                    Out.Add(TEXT("need ")+Row.Id,Lv>Row.MoodFrom?-FMath::RoundToInt(Row.Mood*(Lv-Row.MoodFrom)/double(1000-Row.MoodFrom)):0);
                }
                if(F.Flags&FFolk::MemoryFlag)for(const auto& Y:V.MemoriesOf(F.Life.Id))
                    Out.FindOrAdd(FString::Printf(TEXT("memory %s about %d"),*Mind.Memories[Y.Row].Id,Y.About))+=Run.Felt(Y);
            };
            TMap<int32,TPair<int,FTerms>> Prev;
            int64 Checked=0,Unexplained=0,Moved=0,Sums=0;
            FString Example;
            for(int D=0;D<2*Year;D++){
                Run.Advance(Run.Day+1);
                const auto& RV=Run.Villages[0];
                for(int I=0;I<RV.Folk.Num();I+=7){
                    const auto& RF=RV.Folk[I];
                    if(!RF.Alive())continue;
                    FTerms Tm;Terms(RV,RF,Tm);
                    const int Mood=Run.MoodOf(RV,RF);
                    int Sum=FMath::RoundToInt(Mind.MoodBase);
                    for(const auto& X:Tm)Sum+=X.Value;
                    Sums++;Unexplained+=Sum!=Mood;
                    if(const auto* Was=Prev.Find(RF.Life.Id)){
                        TSet<FString> Keys;
                        for(const auto& X:Tm)Keys.Add(X.Key);
                        for(const auto& X:Was->Value)Keys.Add(X.Key);
                        int Delta=0;FString Why;
                        for(const auto& Key:Keys){
                            const int Now=Tm.FindRef(Key),Then=Was->Value.FindRef(Key);
                            if(Now!=Then){Delta+=Now-Then;Why+=FString::Printf(TEXT("; %s %+d"),*Key,Now-Then);}
                        }
                        Checked++;Unexplained+=Mood-Was->Key!=Delta;
                        if(Delta){Moved++;if(Example.IsEmpty()&&Keys.Num()>3&&Why.Contains(TEXT("memory")))Example=FString::Printf(TEXT("%s day %d: %d to %d%s"),*FolkName(Rules,RV,RF.Life.Id),Run.Day,Was->Key,Mood,*Why);}
                    }
                    Prev.Add(RF.Life.Id,TPair<int,FTerms>(Mood,Tm));
                }
            }
            UE_LOG(LogTemp,Display,TEXT("Folk mind mood receipts person_days=%lld changes=%lld sums_checked=%lld unexplained=%lld example=\"%s\""),Checked,Moved,Sums,Unexplained,*Example);
            TestTrue(TEXT("Every mood change closes against its named need and memory terms"),Checked>0&&Moved>0&&Unexplained==0);
        }
    }
    // h. Determinism, save and restore with memories, old files, size.
    FFolkMap Fresh;
    if(!TestTrue(TEXT("Haven founds folk"),Fresh.Found(P,MindLab.Villages,MindLab.Members)>0&&Fresh.Valid()))return false;
    {
        FFolkMap A=Fresh,B=Fresh;
        A.Advance(Year);B.Advance(Year);
        TestTrue(TEXT("Same seed gives identical bytes"),MindBytes(A)==MindBytes(B)&&A.Valid());
        // Force a conservative upper bound in the control: even holders with unrelated memories scan for a wrong.
        // Both the derived deadline itself and its effect on every decision must be invisible to the save.
        for(auto& V:B.Villages)for(auto& F:V.Folk)F.WrongOrShunUntil=MAX_int32;
        const bool UnsavedDeadline=MindBytes(A)==MindBytes(B);
        A.Advance(Year*2);B.Advance(Year*2);
        TestTrue(TEXT("Skipping expired wrong and avoidance scans preserves the entire history"),UnsavedDeadline&&MindBytes(A)==MindBytes(B));
        // Any number of workers gives the same history: the same year on one worker and on every worker, compared
        // byte for byte, with the counts and the rule sums (each village's day sum, added in village order).
        {
            const int Every=FTaskGraphInterface::Get().GetNumWorkerThreads()+1;
            FFolkMap One=Fresh,All=Fresh;One.Threads=1;All.Threads=Every;
            One.Advance(Year);All.Advance(Year);
            const TArray<uint8> BytesOne=MindBytes(One),BytesAll=MindBytes(All);
            const bool Sums=!FMemory::Memcmp(One.Stats.Rule,All.Stats.Rule,sizeof(One.Stats.Rule))&&!FMemory::Memcmp(One.Stats.Ran,All.Stats.Ran,sizeof(One.Stats.Ran))&&
                One.Stats.Decisions==All.Stats.Decisions&&One.Stats.Remembered==All.Stats.Remembered&&One.Stats.Chosen==All.Stats.Chosen&&One.Next==All.Next;
            UE_LOG(LogTemp,Display,TEXT("Folk mind workers one=1 all=%d days=%d bytes=%d/%d same_bytes=%d same_counts_and_sums=%d decisions=%lld"),
                Every,Year,BytesOne.Num(),BytesAll.Num(),BytesOne==BytesAll,Sums,All.Stats.Decisions);
            TestTrue(TEXT("One worker and every worker live the same history"),BytesOne==BytesAll&&Sums&&All.Valid());
        }
        // The latest day's events (for the view): every event noted that day, none saved.
        {
            FFolkMap E=Fresh;E.Advance(Year-1);
            TMap<int,int> Told;int ToldDay=-1;
            E.Told=[&](const FSettlement& V,const FFolkEvent& Ev){E.Later(V,[&,I=int(&V-E.Villages.GetData()),Day=Ev.Day]{if(Day!=ToldDay){Told.Reset();ToldDay=Day;}Told.FindOrAdd(I)++;});};
            E.Advance(Year);E.Told=nullptr;
            int Kept=0,Ring=0,Lost=0,Most=0;bool All=true;
            for(int I=0;I<E.Villages.Num();I++){
                const auto& V=E.Villages[I];
                const int N=V.DayEventsDay==ToldDay?V.LatestDayEvents().Num():0;
                All&=N==Told.FindRef(I);
                for(const auto& Ev:V.LatestDayEvents())All&=Ev.Day==ToldDay;
                int InRing=0;for(int K=0;K<V.EventCount;K++)InRing+=V.Events[K].Day==ToldDay;
                Kept+=N;Ring+=InRing;Lost+=N-InRing;Most=FMath::Max(Most,N);
            }
            const TArray<uint8> Before=MindBytes(E);
            for(auto& V:E.Villages){V.DayEvents.Reset();V.DayEventsDay=-1;}
            const bool Unsaved=MindBytes(E)==Before;
            UE_LOG(LogTemp,Display,TEXT("Folk mind day_events day=%d kept=%d in_ring=%d ring_missed=%d most_in_a_village=%d all_told=%d saved_bytes_unchanged=%d"),ToldDay,Kept,Ring,Lost,Most,All,Unsaved);
            TestTrue(TEXT("The latest day's events are all kept, and none of them is saved"),All&&Unsaved&&Kept>0);
        }
        FFolkMap Before=Fresh;
        Before.Advance(Year/2);
        int Memories=0,Holders=0;
        for(const auto& V:Before.Villages){Memories+=V.Memories.Num();for(const auto& F:V.Folk)Holders+=F.Alive()&&(F.Flags&FFolk::MemoryFlag);}
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString();
        Before.File=Dir/TEXT("Folk.bin");
        const bool Saved=Before.Save();
        FFolkMap After;After.File=Before.File;
        const bool Restored=Saved&&After.Restore();
        TestTrue(TEXT("Save and restore keep memories, meters and mood exactly"),Memories>0&&Restored&&MindBytes(After)==MindBytes(Before)&&After.Valid());
        // Day by day, so a divergence names its first day, village and person.
        bool Same=Restored;
        TMap<int64,FString> Seen[2];
        auto Watch=[&](FFolkMap& Map,TMap<int64,FString>& Out){Map.Audit=[&Map,&Out](const FSettlement& V,const FFolk& F,TConstArrayView<FSoulChoice> Choices,int,int Situation){
            FString S=FString::Printf(TEXT("sit=%d mood=%d"),Situation,F.Mood);for(const auto& C:Choices)S+=FString::Printf(TEXT(" %d:%d"),C.Option,C.Worth);
            Map.Later(V,[&Out,K=int64(&V-Map.Villages.GetData())<<32|int64(&F-V.Folk.GetData()),S=MoveTemp(S)]{Out.FindOrAdd(K)+=S+TEXT(" |");});};};
        Watch(Before,Seen[0]);Watch(After,Seen[1]);
        for(int D=0;D<Year&&Same;D++){
            Seen[0].Reset();Seen[1].Reset();
            Before.Advance(Before.Day+1);After.Advance(After.Day+1);
            if(MindBytes(After)==MindBytes(Before))continue;
            Same=false;
            for(int I=0;I<Before.Villages.Num();I++){
                const auto& BV=Before.Villages[I];const auto& AV=After.Villages[I];
                if(BV.Folk.Num()!=AV.Folk.Num()||BV.Memories.Num()!=AV.Memories.Num()||BV.Ties.Num()!=AV.Ties.Num()){
                    UE_LOG(LogTemp,Display,TEXT("Folk mind restore diverged day=%d village=%d folk=%d/%d memories=%d/%d ties=%d/%d"),Before.Day,I,BV.Folk.Num(),AV.Folk.Num(),BV.Memories.Num(),AV.Memories.Num(),BV.Ties.Num(),AV.Ties.Num());
                    break;
                }
                bool Found=false;
                for(int S=0;S<BV.Folk.Num()&&!Found;S++){
                    const auto& X=BV.Folk[S];const auto& Y=AV.Folk[S];
                    if(X.Food!=Y.Food||X.Option!=Y.Option||X.Days!=Y.Days||X.Mood!=Y.Mood||FMemory::Memcmp(X.Meter,Y.Meter,sizeof(X.Meter))||X.Target!=Y.Target||X.Tired!=Y.Tired||X.Pick!=Y.Pick||X.Margin!=Y.Margin||X.Standing!=Y.Standing||X.Wait!=Y.Wait||X.Flags!=Y.Flags){
                        UE_LOG(LogTemp,Display,TEXT("Folk mind restore diverged day=%d village=%d slot=%d food=%.2f/%.2f option=%d/%d days=%d/%d mood=%d/%d meter0=%d/%d target=%d/%d pick=%d/%d margin=%d/%d standing=%d/%d wait=%d/%d flags=%d/%d"),
                            Before.Day,I,S,X.Food,Y.Food,X.Option,Y.Option,X.Days,Y.Days,X.Mood,Y.Mood,X.Meter[0],Y.Meter[0],X.Target,Y.Target,X.Pick,Y.Pick,X.Margin,Y.Margin,X.Standing,Y.Standing,X.Wait,Y.Wait,X.Flags,Y.Flags);
                        UE_LOG(LogTemp,Display,TEXT("Folk mind restore choices before: %s"),*Seen[0].FindRef(int64(I)<<32|S));
                        UE_LOG(LogTemp,Display,TEXT("Folk mind restore choices after:  %s"),*Seen[1].FindRef(int64(I)<<32|S));
                        Found=true;
                    }
                }
                if(Found)break;
            }
        }
        Before.Audit=nullptr;After.Audit=nullptr;
        if(Same){Before.Advance(Before.Day+Year/2);After.Advance(After.Day+Year/2);Same=MindBytes(After)==MindBytes(Before);}
        TestTrue(TEXT("Restored timeline continues identically"),Same&&After.Valid());
        TArray<uint8> File;
        FFileHelper::LoadFileToArray(File,*Before.File);
        const bool Tag=File.Num()>4&&File[0]==0x44&&File[1]==0x4c&&File[2]==0x4f&&File[3]==0x46;
        const FString Old=Dir/TEXT("FolkA.bin");
        File[0]=0x41; // "FOLA" little-endian: 41 4c 4f 46
        FFileHelper::SaveArrayToFile(File,*Old);
        FFolkMap Stale;Stale.File=Old;
        const bool Refused=!Stale.Restore();
        Stale.Protected=true;
        const bool Kept=!Stale.Save();
        TArray<uint8> Now;FFileHelper::LoadFileToArray(Now,*Old);
        int Living=0;for(const auto& V:Before.Villages)Living+=V.Living;
        int MemEnd=0;for(const auto& V:Before.Villages)MemEnd+=V.Memories.Num();
        UE_LOG(LogTemp,Display,TEXT("Folk mind save tag=FOLD tag_ok=%d memories=%d holders=%d bytes=%d restored=%d old_file tag=FOLA refused=%d protected_not_written=%d untouched=%d sizeof_folk=%d budget=256 bytes_per_memory=%d memories_per_person=%.2f bytes_per_person=%.1f cap=%d"),
            Tag,Memories,Holders,File.Num(),Restored,Refused,Kept,Now==File,int(sizeof(FFolk)),int(sizeof(FFolkMemory)),double(MemEnd)/FMath::Max(1,Living),double(MemEnd)*sizeof(FFolkMemory)/FMath::Max(1,Living),Mind.Cap);
        TestTrue(TEXT("Saves carry the FOLD tag"),Tag);
        TestTrue(TEXT("An old FOLA file is refused and left untouched"),Refused&&Kept&&Now==File);
        TestTrue(TEXT("The person record stays within 256 bytes"),sizeof(FFolk)<=256);
        TestTrue(TEXT("A memory is at most 12 bytes"),sizeof(FFolkMemory)<=12);
    }
    // j. Names: derived, deterministic, read by no rule; how often two living people share a full name.
    {
        const auto& T=Rules.Names.Tables[0];
        bool Same=true;int Distinct=0;
        TSet<FString> Seen;
        for(int32 Id=1;Id<=2000;Id++){
            const FString A=FolkGivenName(T,Id,uint8(Id&1)),B=FolkGivenName(T,Id,uint8(Id&1));
            Same&=A==B&&!A.IsEmpty();
            if(!Seen.Contains(A)){Seen.Add(A);Distinct++;}
        }
        FFolkMap Lived=Fresh;
        Lived.Advance(Year);
        int64 Living=0,Shared=0;
        for(const auto& V:Lived.Villages){
            TMap<FString,int> Count;
            for(const auto& F:V.Folk)if(F.Alive())Count.FindOrAdd(FolkGivenName(T,F.Life.Id,F.Sex)+TEXT(" ")+FolkHouse(Rules,V,F.House))++;
            for(const auto& C:Count){Living+=C.Value;if(C.Value>1)Shared+=C.Value;}
        }
        // No rule reads a name: the rule sources never call the name functions.
        bool Clean=true;FString Found;
        for(const TCHAR* Source:{TEXT("Folk.cpp"),TEXT("FolkTies.cpp"),TEXT("FolkMind.cpp"),TEXT("FolkBody.cpp"),TEXT("FolkGenes.cpp")}){
            FString Text;
            if(!FFileHelper::LoadFileToString(Text,*(FPaths::ProjectDir()/TEXT("Source/Godgame")/Source)))continue;
            for(const TCHAR* Call:{TEXT("FolkName("),TEXT("FolkGivenName("),TEXT("FolkHouse("),TEXT("FolkHouseName("),TEXT("FolkRemembers("),TEXT("Given[")})
                if(Text.Contains(Call)){Clean=false;Found+=FString::Printf(TEXT(" %s:%s"),Source,Call);}
        }
        UE_LOG(LogTemp,Display,TEXT("Folk mind names deterministic=%d distinct_given_of_2000=%d living=%lld sharing_a_full_name=%lld share=%.4f rule_sources_clean=%d%s example=\"%s\""),
            Same,Distinct,Living,Shared,double(Shared)/FMath::Max<int64>(1,Living),Clean,*Found,*FolkName(Rules,Lived.Villages[0],Lived.Villages[0].Folk[0].Life.Id));
        TestTrue(TEXT("Names are deterministic"),Same);
        TestTrue(TEXT("No rule reads a name"),Clean);
    }
    // k. Cost: a day at 10,000, best of three, with the mind and with the NoMind control.
    {
        auto TiesIn=[](const FFolkMap& M){int N=0;for(const auto& V:M.Villages)N+=V.Ties.Num();return N;};
        FFolkMap Control;
        Control.Found(P,MindLab.Villages,MindLab.Members,0,&NoMind);
        double Best=1e9,BestControl=1e9;
        int Living=0;
        for(int Run=0;Run<3;Run++){
            FFolkMap Timed=Fresh;
            double T0=FPlatformTime::Seconds();
            Timed.Advance(Year);
            const double Ms=(FPlatformTime::Seconds()-T0)*1000./Year;
            Best=FMath::Min(Best,Ms);Living=Timed.Living();
            FFolkMap Plain=Control;
            T0=FPlatformTime::Seconds();
            Plain.Advance(Year);
            const double MsControl=(FPlatformTime::Seconds()-T0)*1000./Year;
            BestControl=FMath::Min(BestControl,MsControl);
            int Mem=0;for(const auto& V:Timed.Villages)Mem+=V.Memories.Num();
            UE_LOG(LogTemp,Display,TEXT("Folk mind cost run=%d folk=%d ms_per_day=%.4f no_mind_ms_per_day=%.4f decisions=%lld/%lld remembered=%lld refreshed=%lld forgotten=%lld dropped=%lld memories=%d visits=%lld woken=%lld ties=%d/%d"),
                Run+1,Living,Ms,MsControl,Timed.Stats.Decisions,Plain.Stats.Decisions,Timed.Stats.Remembered,Timed.Stats.Refreshed,Timed.Stats.Forgotten,Timed.Stats.Dropped,Mem,Timed.Stats.Visits,Timed.Stats.Woken,TiesIn(Timed),TiesIn(Plain));
        }
        UE_LOG(LogTemp,Display,TEXT("Folk mind cost best_ms_per_day=%.4f no_mind_best=%.4f added=%.4f goal=%.2f within_goal=%d guard=%.2f folk=%d"),
            Best,BestControl,Best-BestControl,MindLab.Target,Best<=MindLab.Target,FolkLaw.DayBudgetMs,Living);
        // The work per core: the same day on one worker (the village part runs villages on every worker above).
        {
            double One=1e9,OneControl=1e9;
            for(int Run=0;Run<3;Run++){
                FFolkMap Timed=Fresh;Timed.Threads=1;
                double T0=FPlatformTime::Seconds();
                Timed.Advance(Year);
                One=FMath::Min(One,(FPlatformTime::Seconds()-T0)*1000./Year);
                FFolkMap Plain=Control;Plain.Threads=1;
                T0=FPlatformTime::Seconds();
                Plain.Advance(Year);
                OneControl=FMath::Min(OneControl,(FPlatformTime::Seconds()-T0)*1000./Year);
            }
            UE_LOG(LogTemp,Display,TEXT("Folk mind cost one_worker best_ms_per_day=%.4f no_mind_best=%.4f per_person_us=%.3f (every worker: %.4f, workers=%d)"),
                One,OneControl,One*1000./FMath::Max(1,Living),Best,FTaskGraphInterface::Get().GetNumWorkerThreads()+1);
            TestTrue(TEXT("A day at 10,000 folk on one worker costs under the work budget (best of three)"),One<FolkLaw.DayWorkBudgetMs);
        }
        // Where the added cost goes: the same founding under what-if folders that each take one part away (diagnostic).
        for(const TCHAR* Folder:{TEXT("SoulsLab/MindNoVisit"),TEXT("SoulsLab/MindNoMemory"),TEXT("SoulsLab/MindNoMood"),TEXT("SoulsLab/MindLean")}){
            const auto& Split=FFolkRules::From(Folder);
            if(!Split.Valid){UE_LOG(LogTemp,Display,TEXT("Folk mind cost split %s invalid: %s"),Folder,*Split.Error);continue;}
            FFolkMap Base;
            Base.Found(P,MindLab.Villages,MindLab.Members,0,&Split);
            double SplitBest=1e9;int64 Decisions=0;int SplitTies=0;
            for(int Run=0;Run<3;Run++){
                FFolkMap Timed=Base;
                const double T0=FPlatformTime::Seconds();
                Timed.Advance(Year);
                SplitBest=FMath::Min(SplitBest,(FPlatformTime::Seconds()-T0)*1000./Year);
                Decisions=Timed.Stats.Decisions;SplitTies=TiesIn(Timed);
            }
            UE_LOG(LogTemp,Display,TEXT("Folk mind cost split data=%s best_ms_per_day=%.4f decisions=%lld ties=%d (full mind %.4f, NoMind %.4f)"),Folder,SplitBest,Decisions,SplitTies,Best,BestControl);
        }
        TestTrue(TEXT("A day at 10,000 folk costs under the day budget (best of three)"),Best<FolkLaw.DayBudgetMs);
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("FolkCost")))CostLab();

    // The lab section (-FolkLab) and one life (-FolkLife).
    FString Life;
    FParse::Value(FCommandLine::Get(),TEXT("FolkLife="),Life,false);
    const bool Lab=FParse::Param(FCommandLine::Get(),TEXT("FolkLab"));
    if(!Lab&&Life.IsEmpty()){
        UE_LOG(LogTemp,Display,TEXT("Folk mind lab skipped: add -FolkLab for the cohort comparison, -FolkLife=<id|eldest|most-regarded|most-bereaved> for one life"));
        return true;
    }
    FString List=TEXT("0,1,2");
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabSalts="),List,false);
    int Years=MindLab.CohortYears;
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabYears="),Years);
    TArray<FString> Salts;List.ParseIntoArray(Salts,TEXT(","));
    const auto& Data=FolkLabRules();
    UE_LOG(LogTemp,Display,TEXT("Folk mind lab data=%s valid=%d error=\"%s\" salts=%s years=%d life=%s"),*Data.Folder,Data.Valid,*Data.Error,*List,Years,*Life);
    if(!TestTrue(TEXT("Lab data folder loads"),Data.Valid))return false;
    if(!Life.IsEmpty()){
        TArray<FString> Wanted;Life.ParseIntoArray(Wanted,TEXT("+"));
        const int Salt=Salts.IsEmpty()?0:FCString::Atoi(*Salts[0]);
        for(const auto& W:Wanted){
            FString Path;
            const FString Text=WriteLife(P,Data,Salt,Years,W,Path);
            UE_LOG(LogTemp,Display,TEXT("Folk mind life which=%s salt=%d lines=%d path=%s"),*W,Salt,Text.IsEmpty()?0:Text.Len()-Text.Replace(TEXT("\n"),TEXT("")).Len(),*FPaths::ConvertRelativePathToFull(Path));
            TestTrue(TEXT("A life was written"),!Text.IsEmpty());
        }
    }
    if(!Lab)return true;
    TArray<FMindRun> On,Off;On.SetNum(Salts.Num());Off.SetNum(Salts.Num());
    for(int K=0;K<Salts.Num();K++){
        const int Salt=FCString::Atoi(*Salts[K]);
        for(int Side=0;Side<2;Side++){
            auto& R=(Side?Off:On)[K];
            R.Salt=Salt;R.C.Salt=Salt;
            FFolkMap M;
            M.Found(P,MindLab.Villages,MindLab.Members,Salt,Side?&NoMind:&Data);
            FolkLabAttach(M,R.C);
            RunMind(M,Years*M.DaysPerYear,R);
            TestTrue(TEXT("Lab run stays valid"),M.Valid());
            LogMind(FString::Printf(TEXT("%s salt=%d %s"),Salt>=3?TEXT("heldout"):TEXT("tuning"),Salt,Side?TEXT("NoMind"):*Data.Folder),R,Side?NoMind:Data);
        }
    }
    for(int Group=0;Group<2;Group++){
        FMindRun SumOn,SumOff;int N=0;
        for(int K=0;K<Salts.Num();K++)if((On[K].Salt>=3)==(Group==1)){SumOn.Add(On[K]);SumOff.Add(Off[K]);N++;}
        if(!N)continue;
        const FString Label=Group?TEXT("heldout"):TEXT("tuning");
        LogMind(Label+TEXT(" total ")+Data.Folder,SumOn,Data);
        LogMind(Label+TEXT(" total NoMind"),SumOff,NoMind);
        const double Starved=SumOn.C.Deaths[int(EDeath::Starved)]*1000./FMath::Max(1.,SumOn.C.PersonYears);
        UE_LOG(LogTemp,Display,TEXT("Folk mind lab %s starved_per_kpy=%.2f (at most 1.0)"),*Label,Starved);
        TestTrue(TEXT("Starvation stays at or under 1.0 per 1,000 person-years"),Starved<=1.0);
    }
    return true;
}
}
#endif
