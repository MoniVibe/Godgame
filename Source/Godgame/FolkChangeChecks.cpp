#include "Folk.h"
#include "FolkLab.h"
#include "FolkNames.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "Algo/StableSort.h"

FString FolkPoleWord(int Axis,bool Positive); // FolkView.cpp

// Change gate (Godgame.Genesis.FolkChange): souls that drift from what people live through and do (SoulSketcher R97:
// a repetition-gated nudge of at most 15 per mutation, each with its receipt), upbringing, a say in courtship, wider
// differences between people, beds held by households and wood that grows back. Its lab section (-FolkLab with
// -FolkLabSalts and -FolkLabYears) compares the data folder (Souls, or -FolkData=<folder>) with SoulsLab/NoChange on
// the same founding; -FolkChangeWhatIf adds SoulsLab/Hardship and SoulsLab/Plenty.
namespace Biosphere
{
namespace
{
struct FChangeLabLaw
{
    int Villages=40,Members=250; // lab maps
    int Small=4;                 // villages in the unit maps
    int Sample=10;               // lab: local days between samples
    int Tenths=10;
};
inline constexpr FChangeLabLaw ChangeLab{};
const TCHAR* LifeTraits[]={TEXT("strength"),TEXT("learning"),TEXT("deftness"),TEXT("presence"),TEXT("memory"),TEXT("appetite")};
int ChangeSlot(const FSettlement& V,int32 Id){for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive()&&V.Folk[I].Life.Id==Id)return I;return INDEX_NONE;}
bool ChangePair(const FFolkMap& M,const FSettlement& V,int& A,int& B)
{
    // Two living adults with no partner, not kin and nothing stored between them.
    A=B=INDEX_NONE;
    for(int I=0;I<V.Folk.Num();I++){
        const auto& F=V.Folk[I];
        if(!F.Alive()||!M.Adult(F)||F.Partner>=0)continue;
        if(A<0){A=I;continue;}
        if(!M.Kin(V,V.Folk[A],F)){B=I;return true;}
    }
    return false;
}
double Gini(TArray<double>& X)
{
    if(X.Num()<2)return 0;
    X.Sort();
    double Sum=0,Weighted=0;
    for(int I=0;I<X.Num();I++){Sum+=X[I];Weighted+=(I+1)*X[I];}
    return Sum>0?(2.*Weighted)/(X.Num()*Sum)-(X.Num()+1.)/X.Num():0.;
}
FString Pct(TArray<double>& L,std::initializer_list<int> At)
{
    L.Sort();FString D;
    for(const int K:At)D+=FString::Printf(TEXT("%sp%d=%.3f"),D.IsEmpty()?TEXT(""):TEXT(" "),K,L.IsEmpty()?0.:L[FMath::Min(L.Num()-1,L.Num()*K/100)]);
    return D;
}
// One lab run, summed over salts.
struct FChangeRun
{
    int Salts=0,Years=0;
    // c. Souls: people-weighted means per axis at the start and end, and the split of the change.
    double Start[SoulAxes]{},End[SoulAxes]{},Drift[SoulAxes]{},Up[SoulAxes]{};int64 StartN=0,EndN=0;
    TArray<FString> Movers; // the villages that moved most, with what moved them
    int64 Drifts=0,Upbringings=0,Limit=0; // landings, landings over 15
    // d. Who moved most toward Vengeful and toward Good.
    FString MostVeng,MostGood;int BestVeng=-1000,BestGood=-1000;
    // e. Courtship.
    int64 Offers=0,Declines=0,WidowOffers=0,WidowDeclines=0,Pairings=0,Births=0,Picked=0,PickedSame=0;
    TArray<int> Repair; // local days from a partner's death to a new pairing
    // f. Spread and the life tables (by strength tenth and by learning tenth).
    TArray<double> TraitsStart[UE_ARRAY_COUNT(LifeTraits)],TraitsEnd[UE_ARRAY_COUNT(LifeTraits)];
    TArray<double> StrengthMeans; // each village's founders' mean strength
    TArray<double> Points;int64 Low=0,High=0;
    struct FTenth {double Years=0;int Starved=0,Deaths=0,Births=0,Gifts=0,Taught=0,Leaders=0;};
    FTenth ByStrength[10],ByLearning[10];
    TArray<double> GiniYear;TArray<int> GiniN;
    double Callings=0,TopCalling=0;int CallingVillages=0;FString TopCallingWord;
    // g. Homes by village year.
    TArray<double> Bedless,Mood,Warmth;TArray<int64> YearN;
    int64 Deaths[int(EDeath::Count)]{};double PersonYears=0;
    int64 Cold[5]{}; // cold deaths: children, adults, with no cover at all, in a household with no beds, adults with no living parent
};
struct FChangeVillage
{
    TMap<int32,TStaticArray<int,SoulAxes>> Drift,Up;  // per id: memory drift and upbringing, summed from the hook
    TMap<FString,int> Cause[SoulAxes];                // per axis, by cause
    TMap<int32,int> Widowed;                          // id -> local day their partner died
    TArray<int> Repair;
    int64 Offers=0,Declines=0,WidowOffers=0,WidowDeclines=0,Pairings=0,Births=0,Picked=0,PickedSame=0,Drifts=0,Ups=0,Limit=0;
    int Starved[2][10]{},Deaths[2][10]{},BirthsBy[2][10]{},Gifts[2][10]{},Taught[2][10]{};
    int64 Died[int(EDeath::Count)]{};
    int64 Cold[5]{};
};
void RunChange(FFolkMap& M,int Days,FChangeRun& R,const double Cuts[2][9])
{
    const auto& Rules=M.Catalogue();
    const int Str=Rules.Heredity.Traits.IndexOfByPredicate([](const FFolkTrait& T){return T.Id==TEXT("strength");});
    const int Lrn=Rules.Heredity.Traits.IndexOfByPredicate([](const FFolkTrait& T){return T.Id==TEXT("learning");});
    const int LostPartner=Rules.Mind.Memories.IndexOfByPredicate([](const FMemoryRow& X){return X.Id==TEXT("lost-partner");});
    const int Warm=Rules.Mind.Need(TEXT("warmth"));
    auto Tenth=[&](const FFolk& F,int Which){
        const double X=M.Trait(F,Which?Lrn:Str);int T=0;
        while(T<9&&X>Cuts[Which][T])T++;
        return T;
    };
    TArray<FChangeVillage> Per;Per.SetNum(M.Villages.Num());
    auto Index=[&M](const FSettlement& V){return int(&V-M.Villages.GetData());};
    // Start: the founders' souls and traits.
    TArray<TStaticArray<double,SoulAxes>> Start;Start.SetNum(M.Villages.Num());
    for(int I=0;I<M.Villages.Num();I++){
        int N=0;double S=0;
        for(int A=0;A<SoulAxes;A++)Start[I][A]=0;
        for(const auto& F:M.Villages[I].Folk)if(F.Alive()){
            N++;S+=M.Trait(F,Str);
            for(int A=0;A<SoulAxes;A++){Start[I][A]+=F.Soul.Q[A];R.Start[A]+=F.Soul.Q[A];}
            for(int T=0;T<int(UE_ARRAY_COUNT(LifeTraits));T++){
                const int K=Rules.Heredity.Traits.IndexOfByPredicate([&](const FFolkTrait& X){return X.Id==LifeTraits[T];});
                if(K>=0)R.TraitsStart[T].Add(M.Trait(F,K));
            }
        }
        R.StartN+=N;
        for(int A=0;A<SoulAxes;A++)Start[I][A]/=FMath::Max(1,N);
        if(N)R.StrengthMeans.Add(S/N);
    }
    // Hooks keep per-village state (villages live at the same time).
    M.Drifted=[&](const FSettlement& V,const FFolk& H,int Row,int32,int Axis,int Delta,int){
        auto& X=Per[Index(V)];
        (Row>=0?X.Drift:X.Up).FindOrAdd(H.Life.Id,TStaticArray<int,SoulAxes>(InPlace,0))[Axis]+=Delta;
        X.Cause[Axis].FindOrAdd(Row>=0?Rules.Mind.Memories[Row].Cause:FString(TEXT("upbringing")))+=Delta;
        (Row>=0?X.Drifts:X.Ups)++;X.Limit+=FMath::Abs(Delta)>FMindCaps::DriftMost;
    };
    M.Audit=[&](const FSettlement& V,const FFolk& F,TConstArrayView<FSoulChoice> Choices,int Standing,int Situation){
        if(Situation!=Rules.Courted||Rules.Courted<0)return;
        auto& X=Per[Index(V)];
        bool Widow=false;
        if(LostPartner>=0)for(const auto& Mem:V.MemoriesOf(F.Life.Id))Widow|=Mem.Row==LostPartner&&M.Felt(F,Mem)!=0;
        const bool No=F.Pick<Rules.Act.Num()&&Rules.Act[F.Pick]==EFolkAct::Decline;
        X.Offers++;X.Declines+=No;X.WidowOffers+=Widow;X.WidowDeclines+=Widow&&No;
        // e. The answer is SoulSketcher's pick with the stated worth.
        const auto Verdict=Rules.Policy.Evaluate(F.Soul,Choices);
        X.Picked++;X.PickedSame+=Verdict.HasPick&&Verdict.Pick.Option==F.Pick;
    };
    M.Dying=[&](const FSettlement& V,int Slot,EDeath Cause){
        auto& X=Per[Index(V)];
        const auto& F=V.Folk[Slot];
        X.Died[int(Cause)]++;
        if(Cause==EDeath::Exposure){
            const int H=M.HouseholdOf(V,Slot);
            X.Cold[M.Adult(F)?1:0]++;X.Cold[2]+=F.Cover==0;X.Cold[3]+=V.Folk[H].Beds<=0;
            X.Cold[4]+=M.Adult(F)&&!(F.Life.Parent&&FFolkMap::Linked(V,F.Mother,F.Life.Parent))&&!(F.Father&&FFolkMap::Linked(V,F.Sire,F.Father));
        }
        for(int W=0;W<2;W++){const int T=Tenth(F,W);X.Deaths[W][T]++;X.Starved[W][T]+=Cause==EDeath::Starved;}
        if(V.Folk.IsValidIndex(F.Partner)&&V.Folk[F.Partner].Alive()&&V.Folk[F.Partner].Partner==Slot)X.Widowed.Add(V.Folk[F.Partner].Life.Id,M.Day);
    };
    M.Born=[&](const FSettlement& V,int Slot){
        auto& X=Per[Index(V)];
        X.Births++;
        const auto& C=V.Folk[Slot];
        for(const int16 P:{C.Mother,C.Sire})if(V.Folk.IsValidIndex(P)&&V.Folk[P].Alive())for(int W=0;W<2;W++)X.BirthsBy[W][Tenth(V.Folk[P],W)]++;
    };
    M.Told=[&](const FSettlement& V,const FFolkEvent& E){
        auto& X=Per[Index(V)];
        auto By=[&](int32 Id,int (&Into)[2][10]){const int S=ChangeSlot(V,Id);if(S>=0)for(int W=0;W<2;W++)Into[W][Tenth(V.Folk[S],W)]++;};
        switch(E.Kind){
        case EFolkEvent::Given: By(E.Whom,X.Gifts);break;     // gifts received
        case EFolkEvent::Lesson: By(E.Whom,X.Taught);break;   // lessons given (the teacher)
        case EFolkEvent::Paired:{
            X.Pairings++;
            for(const int32 Id:{E.Who,E.Whom})if(const int* D=X.Widowed.Find(Id)){X.Repair.Add(M.Day-*D);X.Widowed.Remove(Id);}
            break;
        }
        default: break;
        }
    };
    const int Year=FMath::Max(1,M.DaysPerYear);
    while(M.Day<Days){
        M.Advance(FMath::Min(Days,M.Day+ChangeLab.Sample));
        const int Y=FMath::Min((M.Day-1)/Year,Days/Year-1);
        if(R.Bedless.Num()<=Y){R.Bedless.SetNumZeroed(Y+1);R.Mood.SetNumZeroed(Y+1);R.Warmth.SetNumZeroed(Y+1);R.YearN.SetNumZeroed(Y+1);R.GiniYear.SetNumZeroed(Y+1);R.GiniN.SetNumZeroed(Y+1);}
        for(int I=0;I<M.Villages.Num();I++){
            const auto& V=M.Villages[I];
            TMap<int,double> Stores;
            for(int S=0;S<V.Folk.Num();S++){
                const auto& F=V.Folk[S];
                if(!F.Alive())continue;
                const double PY=double(ChangeLab.Sample)/Year;
                R.PersonYears+=PY;
                for(int W=0;W<2;W++)(W?R.ByLearning:R.ByStrength)[Tenth(F,W)].Years+=PY;
                const double Cover=Rules.HouseholdBeds?F.Cover/255.:(V.Living?FMath::Min(1.,V.Beds/V.Living):1.);
                R.Bedless[Y]+=1.-Cover;
                if(Rules.Mind.Active)R.Mood[Y]+=M.MoodOf(V,F);
                if(Warm>=0)R.Warmth[Y]+=M.Need(V,F,Warm);
                R.YearN[Y]++;
                Stores.FindOrAdd(M.HouseholdOf(V,S))+=F.Food;
            }
            TArray<double> G;Stores.GenerateValueArray(G);
            if(G.Num()>1){R.GiniYear[Y]+=Gini(G);R.GiniN[Y]++;}
        }
    }
    M.Drifted=nullptr;M.Audit=nullptr;M.Dying=nullptr;M.Born=nullptr;M.Told=nullptr;
    // The end: means, the three-way split, the movers, the people who moved most, spread, callings, leaders.
    struct FMover {double Size=0;FString Text;};
    TArray<FMover> Movers;
    for(int I=0;I<M.Villages.Num();I++){
        const auto& V=M.Villages[I];
        auto& X=Per[I];
        double End_[SoulAxes]{},Dr[SoulAxes]{},Up_[SoulAxes]{};int N=0;
        for(const auto& F:V.Folk)if(F.Alive()){
            N++;
            const auto* D=X.Drift.Find(F.Life.Id);const auto* U=X.Up.Find(F.Life.Id);
            for(int A=0;A<SoulAxes;A++){End_[A]+=F.Soul.Q[A];Dr[A]+=D?(*D)[A]:0;Up_[A]+=U?(*U)[A]:0;}
            const int Veng=F.Soul.Q[int(ESoulAxis::Veng)]-F.Born.Q[int(ESoulAxis::Veng)],Good=F.Soul.Q[int(ESoulAxis::Good)]-F.Born.Q[int(ESoulAxis::Good)];
            if(Veng>R.BestVeng){R.BestVeng=Veng;R.MostVeng=FString::Printf(TEXT("village=%d id=%d %s veng%+d"),I,F.Life.Id,*FolkName(Rules,V,F.Life.Id),Veng);}
            if(Good>R.BestGood){R.BestGood=Good;R.MostGood=FString::Printf(TEXT("village=%d id=%d %s good%+d"),I,F.Life.Id,*FolkName(Rules,V,F.Life.Id),Good);}
        }
        R.EndN+=N;
        int BestA=0;double BestD=0;
        for(int A=0;A<SoulAxes;A++){
            R.End[A]+=End_[A];R.Drift[A]+=Dr[A];R.Up[A]+=Up_[A];
            const double D=N?End_[A]/N-Start[I][A]:0.;
            if(FMath::Abs(D)>FMath::Abs(BestD)){BestD=D;BestA=A;}
        }
        TArray<TPair<FString,int>> C;for(const auto& K:X.Cause[BestA])C.Add({K.Key,K.Value});
        C.Sort([](const TPair<FString,int>& P,const TPair<FString,int>& Q){return FMath::Abs(P.Value)>FMath::Abs(Q.Value);});
        FString Why;for(int K=0;K<FMath::Min(3,C.Num());K++)Why+=FString::Printf(TEXT("%s%s %+.1f"),K?TEXT(", "):TEXT(""),*C[K].Key,C[K].Value/double(FMath::Max(1,N)));
        Movers.Add({FMath::Abs(BestD),FString::Printf(TEXT("village=%d %s %+.0f -> %+.0f (%+.1f; drift in the living %+.1f, upbringing %+.1f, the rest births and deaths; causes per head: %s)"),
            I,*FolkPoleWord(BestA,true),Start[I][BestA],N?End_[BestA]/N:0.,BestD,N?Dr[BestA]/N:0.,N?Up_[BestA]/N:0.,*Why)});
        R.Drifts+=X.Drifts;R.Upbringings+=X.Ups;R.Limit+=X.Limit;
        R.Offers+=X.Offers;R.Declines+=X.Declines;R.WidowOffers+=X.WidowOffers;R.WidowDeclines+=X.WidowDeclines;R.Pairings+=X.Pairings;R.Births+=X.Births;
        R.Picked+=X.Picked;R.PickedSame+=X.PickedSame;R.Repair.Append(X.Repair);
        for(int K=0;K<int(EDeath::Count);K++)R.Deaths[K]+=X.Died[K];
        for(int K=0;K<5;K++)R.Cold[K]+=X.Cold[K];
        for(int T=0;T<10;T++)for(int W=0;W<2;W++){
            auto& B=(W?R.ByLearning:R.ByStrength)[T];
            B.Starved+=X.Starved[W][T];B.Deaths+=X.Deaths[W][T];B.Births+=X.BirthsBy[W][T];B.Gifts+=X.Gifts[W][T];B.Taught+=X.Taught[W][T];
        }
        // Who leads (most standing) by tenth.
        int Best=-1;for(int S=0;S<V.Folk.Num();S++)if(V.Folk[S].Alive()&&(Best<0||V.Folk[S].Standing>V.Folk[Best].Standing))Best=S;
        if(Best>=0)for(int W=0;W<2;W++)(W?R.ByLearning:R.ByStrength)[Tenth(V.Folk[Best],W)].Leaders++;
        // Traits and the stat sheet at the end; callings.
        TMap<FString,int> Calls;int Adults=0;
        for(const auto& F:V.Folk)if(F.Alive()){
            for(int T=0;T<int(UE_ARRAY_COUNT(LifeTraits));T++){
                const int K=Rules.Heredity.Traits.IndexOfByPredicate([&](const FFolkTrait& Tr){return Tr.Id==LifeTraits[T];});
                if(K>=0)R.TraitsEnd[T].Add(M.Trait(F,K));
            }
            TArray<FFolkStat> Stats;FolkSheet(M,V,F,Stats);
            for(const auto& S:Stats){R.Points.Add(S.InbornPoints);R.Low+=S.InbornPoints<=3;R.High+=S.InbornPoints>=18;}
            if(M.Adult(F)){Adults++;const FString Call=FolkCalling(Rules,F);if(!Call.IsEmpty())Calls.FindOrAdd(Call)++;}
        }
        if(Adults){
            R.CallingVillages++;R.Callings+=Calls.Num();
            int Top=0;FString Word;for(const auto& K:Calls)if(K.Value>Top){Top=K.Value;Word=K.Key;}
            R.TopCalling+=double(Top)/Adults;
            if(R.TopCallingWord.IsEmpty())R.TopCallingWord=Word;
        }
    }
    Movers.Sort([](const FMover& A,const FMover& B){return A.Size>B.Size;});
    for(int K=0;K<FMath::Min(3,Movers.Num());K++)R.Movers.Add(Movers[K].Text);
}
void LogChange(const FString& Label,FChangeRun& R)
{
    FString Means;
    for(int A=0;A<SoulAxes;A++){
        const double S=R.Start[A]/FMath::Max<int64>(1,R.StartN),E=R.End[A]/FMath::Max<int64>(1,R.EndN),D=R.Drift[A]/FMath::Max<int64>(1,R.EndN),U=R.Up[A]/FMath::Max<int64>(1,R.EndN);
        Means+=FString::Printf(TEXT(" %s=%+.1f->%+.1f(drift%+.1f,up%+.1f,rest%+.1f)"),*FolkPoleWord(A,true).ToLower(),S,E,D,U,E-S-D-U);
    }
    UE_LOG(LogTemp,Display,TEXT("Folk change lab %s c_souls salts=%d years=%d drifts=%lld upbringings=%lld over_limit=%lld mean_per_axis(start->end, split; the axis scale is +-1000):%s"),
        *Label,R.Salts,R.Years,R.Drifts,R.Upbringings,R.Limit,*Means);
    for(const auto& M:R.Movers)UE_LOG(LogTemp,Display,TEXT("Folk change lab %s c_mover %s"),*Label,*M);
    UE_LOG(LogTemp,Display,TEXT("Folk change lab %s d_most_vengeful %s | d_most_good %s"),*Label,*R.MostVeng,*R.MostGood);
    R.Repair.Sort();
    double RepairMean=0;for(const int D:R.Repair)RepairMean+=D;RepairMean/=FMath::Max(1,R.Repair.Num());
    UE_LOG(LogTemp,Display,TEXT("Folk change lab %s e_courtship offers=%lld declines=%lld (%.3f) widow_offers=%lld widow_declines=%lld (%.3f) other_declines=%.3f answer_is_pick=%lld/%lld pairings=%lld births=%lld repair_n=%d repair_days_mean=%.0f median=%d"),
        *Label,R.Offers,R.Declines,double(R.Declines)/FMath::Max<int64>(1,R.Offers),R.WidowOffers,R.WidowDeclines,double(R.WidowDeclines)/FMath::Max<int64>(1,R.WidowOffers),
        double(R.Declines-R.WidowDeclines)/FMath::Max<int64>(1,R.Offers-R.WidowOffers),R.PickedSame,R.Picked,R.Pairings,R.Births,R.Repair.Num(),RepairMean,R.Repair.IsEmpty()?0:R.Repair[R.Repair.Num()/2]);
    for(int T=0;T<int(UE_ARRAY_COUNT(LifeTraits));T++)
        UE_LOG(LogTemp,Display,TEXT("Folk change lab %s f_trait %s founders %s | end %s"),*Label,LifeTraits[T],*Pct(R.TraitsStart[T],{10,50,90}),*Pct(R.TraitsEnd[T],{10,50,90}));
    R.StrengthMeans.Sort();
    UE_LOG(LogTemp,Display,TEXT("Folk change lab %s f_village_strength_means min=%.3f p10=%.3f p90=%.3f max=%.3f"),*Label,R.StrengthMeans.IsEmpty()?0.:R.StrengthMeans[0],
        R.StrengthMeans.IsEmpty()?0.:R.StrengthMeans[R.StrengthMeans.Num()/10],R.StrengthMeans.IsEmpty()?0.:R.StrengthMeans[R.StrengthMeans.Num()*9/10],R.StrengthMeans.IsEmpty()?0.:R.StrengthMeans.Last());
    const int64 PN=FMath::Max(1,R.Points.Num());
    UE_LOG(LogTemp,Display,TEXT("Folk change lab %s f_stat_points %s at_most_3=%.4f at_least_18=%.4f"),*Label,*Pct(R.Points,{1,10,50,90,99}),double(R.Low)/PN,double(R.High)/PN);
    for(int W=0;W<2;W++){
        FString L;
        for(int T=0;T<10;T++){
            const auto& B=(W?R.ByLearning:R.ByStrength)[T];
            L+=FString::Printf(TEXT(" t%d[py=%.0f starved=%d (%.2f/kpy) deaths=%d (%.1f/kpy) births=%d gifts_got=%d taught=%d leaders=%d]"),T+1,B.Years,B.Starved,B.Starved*1000./FMath::Max(1.,B.Years),
                B.Deaths,B.Deaths*1000./FMath::Max(1.,B.Years),B.Births,B.Gifts,B.Taught,B.Leaders);
        }
        UE_LOG(LogTemp,Display,TEXT("Folk change lab %s f_tenths by=%s%s"),*Label,W?TEXT("learning"):TEXT("strength"),*L);
    }
    FString G;for(int Y=0;Y<R.GiniYear.Num();Y++)G+=FString::Printf(TEXT(" y%d=%.3f"),Y+1,R.GiniN[Y]?R.GiniYear[Y]/R.GiniN[Y]:0.);
    UE_LOG(LogTemp,Display,TEXT("Folk change lab %s f_gini_household_stores%s"),*Label,*G);
    UE_LOG(LogTemp,Display,TEXT("Folk change lab %s f_callings distinct_per_village=%.1f top_calling_share=%.3f (first village's top: %s)"),*Label,R.Callings/FMath::Max(1,R.CallingVillages),R.TopCalling/FMath::Max(1,R.CallingVillages),*R.TopCallingWord);
    FString H;for(int Y=0;Y<R.YearN.Num();Y++){const double N=FMath::Max<int64>(1,R.YearN[Y]);H+=FString::Printf(TEXT(" y%d[bedless=%.3f mood=%.1f warmth=%.0f]"),Y+1,R.Bedless[Y]/N,R.Mood[Y]/N,R.Warmth[Y]/N);}
    UE_LOG(LogTemp,Display,TEXT("Folk change lab %s g_homes_by_year%s"),*Label,*H);
    FString D;for(int K=0;K<int(EDeath::Count);K++)D+=FString::Printf(TEXT(" %d(%.2f)"),int(R.Deaths[K]),R.Deaths[K]*1000./FMath::Max(1.,R.PersonYears));
    UE_LOG(LogTemp,Display,TEXT("Folk change lab %s g_exposure_deaths children=%lld adults=%lld no_cover=%lld household_without_beds=%lld adults_without_a_living_parent=%lld"),*Label,R.Cold[0],R.Cold[1],R.Cold[2],R.Cold[3],R.Cold[4]);
    UE_LOG(LogTemp,Display,TEXT("Folk change lab %s h_deaths_by_cause(per_kpy; EDeath order starved,exposure,age,mishap,taken,injury,wear,sickness)%s person_years=%.0f"),*Label,*D,R.PersonYears);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkChangeCheck,"Godgame.Genesis.FolkChange",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkChangeCheck::RunTest(const FString& Params)
{
    const auto& Rules=FFolkRules::Shared();
    const auto& Mind=Rules.Mind;
    int DriftRows=0;for(const auto& X:Mind.Memories)DriftRows+=!X.Drift.IsEmpty();
    if(!TestTrue(TEXT("Folk rules load with drift rows, upbringing, the courted answer and household beds"),Rules.Valid&&DriftRows>0&&Mind.UpShare>0&&Rules.Courted>=0&&Rules.HouseholdBeds&&Rules.WoodRegrowth>0))return false;
    const auto& NoChange=FFolkRules::From(TEXT("SoulsLab/NoChange"));
    {
        int Rows=0;for(const auto& X:NoChange.Mind.Memories)Rows+=!X.Drift.IsEmpty();
        if(!TestTrue(TEXT("The NoChange control loads with no drift, no upbringing, no courted answer, village beds and no regrowth"),
            NoChange.Valid&&Rows==0&&NoChange.Mind.UpShare==0&&NoChange.Courted<0&&!NoChange.HouseholdBeds&&NoChange.WoodRegrowth==0&&NoChange.ForageScale==1))return false;
    }
    // k. Bad data fails with the file, the row and the field.
    {
        FString MindText,Error;
        const FString Dir=FPaths::ProjectContentDir()/TEXT("Seed/Souls/");
        if(!TestTrue(TEXT("Change files read"),FFileHelper::LoadFileToString(MindText,*(Dir+TEXT("folk-mind.json")))))return false;
        auto OptionOf=[&](const FString& N){return Rules.Policy.Find(N);};
        auto GodActOf=[&](const FString& N){return Rules.Acts.IndexOfByPredicate([&](const FFolkActRow& A){return A.Id==N;});};
        struct FCase {const TCHAR* From;const TCHAR* To;const TCHAR* Expect;};
        const FCase Cases[]={
            {TEXT("{ \"axis\": \"veng\", \"amount\": 12, \"from\": 1 }"),TEXT("{ \"axis\": \"veng\", \"amount\": 16, \"from\": 1 }"),TEXT("folk-mind.json: robbed drift 0: amount:")},
            {TEXT("{ \"axis\": \"veng\", \"amount\": 12, \"from\": 1 }"),TEXT("{ \"axis\": \"vengeance\", \"amount\": 12, \"from\": 1 }"),TEXT("folk-mind.json: robbed drift 0: axis: unknown axis")},
            {TEXT("{ \"axis\": \"veng\", \"amount\": 12, \"from\": 1 }"),TEXT("{ \"axis\": \"veng\", \"amount\": 12, \"from\": 0 }"),TEXT("folk-mind.json: robbed drift 0: from:")},
            {TEXT("\"cause\": \"robbed\","),TEXT(""),TEXT("folk-mind.json: robbed: cause: missing")},
            {TEXT("\"upbringing\": { \"share\": 0.02"),TEXT("\"upbringing\": { \"share\": 0"),TEXT("folk-mind.json: upbringing: share:")},
            {TEXT("\"most\": 3 }"),TEXT("\"most\": 20 }"),TEXT("folk-mind.json: upbringing: most:")},
        };
        int Right=0,Count=0;
        for(const auto& C:Cases){
            const FString Changed=MindText.Replace(C.From,C.To);
            FFolkMind Probe;Error.Reset();
            const bool Loaded=Probe.ParseMind(Changed,OptionOf,GodActOf,Error);
            const bool Ok=Changed!=MindText&&!Loaded&&Error.StartsWith(C.Expect);
            Right+=Ok;Count++;
            UE_LOG(LogTemp,Display,TEXT("Folk change bad_data expect=\"%s\" got=\"%s\" ok=%d"),C.Expect,Loaded?TEXT("loaded"):*Error,Ok);
        }
        // Whole-folder cases: a bad land file and a courted situation that answers with something else.
        for(const TCHAR* Folder:{TEXT("SoulsLab/BadLand"),TEXT("SoulsLab/BadCourted")}){
            AddExpectedMessage(FString(TEXT("Folk rules unavailable from "))+Folder,ELogVerbosity::Error,EAutomationExpectedMessageFlags::Contains,1,false);
            FFolkRules Probe;
            const bool Loaded=FFolkRules::Load(Folder,Probe);
            const bool Ok=!Loaded&&(Probe.Error.Contains(TEXT("folk-land.json"))||Probe.Error.Contains(TEXT("courted")));
            Right+=Ok;Count++;
            UE_LOG(LogTemp,Display,TEXT("Folk change bad_data folder=%s got=\"%s\" ok=%d"),Folder,Loaded?TEXT("loaded"):*Probe.Error,Ok);
        }
        TestEqual(TEXT("Every malformed change row fails with its file, row and field"),Right,Count);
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
    FFolkMap Small;
    if(!TestTrue(TEXT("A small map founds"),Small.Found(P,ChangeLab.Small,ChangeLab.Members)>0&&Small.Valid()))return false;
    const int Year=Small.DaysPerYear;
    const int Forage=Rules.Policy.Find(TEXT("forage"));

    // b. One loop over every drift row: each lands only at its repeat gate, on its event, for its holder, by its amount.
    {
        int Rows=0,Right=0;
        for(int Row=0;Row<Mind.Memories.Num();Row++){
            const auto& X=Mind.Memories[Row];
            if(X.Drift.IsEmpty())continue;
            Rows++;
            FFolkMap M=Small;
            auto& V=M.Villages[0];
            int A=0,B=0;
            if(!ChangePair(M,V,A,B))continue;
            const ETieEvent E=X.On;
            const int Doer=TieAlone(E)||E==ETieEvent::Act?INDEX_NONE:A;
            const int Holder=X.Holder==ETieRole::Doer?A:B;
            int Detail=-1;
            if(E==ETieEvent::Bereaved||E==ETieEvent::Orphaned)Detail=X.Kin>=0?X.Kin:int(EMindKin::Parent);
            else if(E==ETieEvent::Injured)Detail=Forage;
            else if(E==ETieEvent::FellIll||E==ETieEvent::Recovered||E==ETieEvent::Discovered)Detail=0;
            // Mid-axis souls, so no landing is clipped at a pole.
            for(int Ax=0;Ax<SoulAxes;Ax++){V.Folk[Holder].Soul.Q[Ax]=0;V.Folk[Holder].Born.Q[Ax]=0;}
            int Hooked=0;bool HookRight=true;
            M.Drifted=[&](const FSettlement&,const FFolk& H,int R_,int32,int Axis,int Delta,int){if(R_==Row&&H.Life.Id==V.Folk[Holder].Life.Id){Hooked++;HookRight&=FMath::Abs(Delta)<=FMindCaps::DriftMost;}};
            int Gate=1;for(const auto& D:X.Drift)Gate=FMath::Max(Gate,D.From);
            // With a hold row (folk-checks.json) each landing is the push times its hold degree's drift share: the hook tells the degree.
            const auto* Hold=M.Catalogue().Checks.Find(ECheckUse::Hold);
            TArray<EDegree> Holds;
            M.Checked=[&](const FSettlement&,const FFolk& H,ECheckUse U,EDegree Dg,int){if(U==ECheckUse::Hold&&H.Life.Id==V.Folk[Holder].Life.Id)Holds.Add(Dg);};
            auto Lands=[&](int Amount,int& Next){return Hold&&Holds.IsValidIndex(Next)?FMath::RoundToInt(Amount*Hold->Of(Holds[Next++]).Drift):Amount;};
            int Landings=0;
            bool Ok=true;FString Notes;
            for(int Time=1;Time<=Gate+1;Time++){
                int Before[SoulAxes];for(int Ax=0;Ax<SoulAxes;Ax++)Before[Ax]=V.Folk[Holder].Soul.Q[Ax];
                if(E==ETieEvent::Act)V.Folk[B].Food=0;
                Holds.Reset();
                M.Happen(V,E,Doer,B,1,1.,X.Act>=0?X.Act:0,Detail);
                int Want_[SoulAxes]{};int Next=0;
                for(const auto& D:X.Drift)if(Time>=D.From){const int L=Lands(D.Amount,Next);Want_[D.Axis]+=L;Landings+=L!=0;}
                for(int Ax=0;Ax<SoulAxes;Ax++){
                    const int Want=Want_[Ax];
                    const int Got=V.Folk[Holder].Soul.Q[Ax]-Before[Ax];
                    if(Got!=Want){Ok=false;Notes+=FString::Printf(TEXT(" time%d_%s_got%d_want%d"),Time,*FolkPoleWord(Ax,true),Got,Want);}
                }
                M.Day++;
            }
            Ok&=Hooked==Landings&&HookRight;
            M.Drifted=nullptr;M.Checked=nullptr;
            Right+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk change drift row=%s on=%s holder=%s gate=%d landings=%d hooked=%d ok=%d%s"),*X.Id,FFolkTies::EventName(E),X.Holder==ETieRole::Doer?TEXT("doer"):TEXT("done"),Gate,Landings,Hooked,Ok,*Notes);
        }
        TestTrue(TEXT("Every drift row lands only at its gate, for its holder, by its amount"),Rows==DriftRows&&Right==Rows);
    }
    // b. A year of life: every drift comes from a memory formed or refreshed that moment (or a raising day), never over
    // the limit, and current minus inborn is the sum of each person's receipts, for everyone.
    {
        FFolkMap M=Small;
        TArray<TPair<int32,int>> LastMemory;LastMemory.Init({0,-1},M.Villages.Num());
        TArray<TMap<int32,TStaticArray<int,SoulAxes>>> Sum;Sum.SetNum(M.Villages.Num());
        int64 Landings=0,Orphans=0,Over=0,Ups=0,UpWrong=0;
        TMap<int,int64> Events,ByEvent;
        auto Index=[&M](const FSettlement& V){return int(&V-M.Villages.GetData());};
        M.Remembered=[&](const FSettlement& V,const FFolkMemory& Mem,bool){LastMemory[Index(V)]={Mem.Who,Mem.Row};};
        M.Happened=[&](const FSettlement& V,ETieEvent E,int,int,int){M.Later(V,[&Events,E]{Events.FindOrAdd(int(E))++;});};
        M.Drifted=[&](const FSettlement& V,const FFolk& H,int Row,int32 About,int Axis,int Delta,int){
            // The check reads the village now (per-village state); the shared tallies move through Later.
            const bool FromMemory=Row>=0&&LastMemory[Index(V)]==TPair<int32,int>(H.Life.Id,Row);
            bool UpOk=true;
            if(Row<0){
                const int S=ChangeSlot(V,About);
                UpOk=!M.Adult(H)&&S>=0&&(H.Life.Parent==About||H.Father==About||H.Keeper==About)&&FMath::Abs(Delta)<=Mind.UpMost&&
                    FMath::Sign(Delta)==FMath::Sign(V.Folk[S].Soul.Q[Axis]-(H.Soul.Q[Axis]-Delta));
            }
            M.Later(V,[&,I=Index(V),Id=H.Life.Id,Row,Axis,Delta,FromMemory,UpOk,E=Row>=0?int(Mind.Memories[Row].On):-1]{
                Sum[I].FindOrAdd(Id,TStaticArray<int,SoulAxes>(InPlace,0))[Axis]+=Delta;
                if(Row>=0){Landings++;Orphans+=!FromMemory;ByEvent.FindOrAdd(E)++;}else{Ups++;UpWrong+=!UpOk;}
                Over+=FMath::Abs(Delta)>FMindCaps::DriftMost;
            });
        };
        M.Advance(Year);
        M.Remembered=nullptr;M.Happened=nullptr;M.Drifted=nullptr;
        int People=0,Closed=0,Moved=0;
        for(int I=0;I<M.Villages.Num();I++)for(const auto& F:M.Villages[I].Folk)if(F.Alive()){
            People++;
            const auto* S=Sum[I].Find(F.Life.Id);
            bool Same=true;bool Any=false;
            for(int A=0;A<SoulAxes;A++){const int D=F.Soul.Q[A]-F.Born.Q[A];Same&=D==(S?(*S)[A]:0);Any|=D!=0;}
            Closed+=Same;Moved+=Any;
        }
        FString Counted;
        for(const auto& K:ByEvent)Counted+=FString::Printf(TEXT(" %s:%lld/%lld"),FFolkTies::EventName(ETieEvent(K.Key)),K.Value,Events.FindRef(K.Key));
        UE_LOG(LogTemp,Display,TEXT("Folk change year landings=%lld not_from_a_memory=%lld upbringings=%lld upbringing_wrong=%lld over_limit=%lld people=%d receipts_closed=%d moved=%d drifts_by_event(landings/events):%s"),
            Landings,Orphans,Ups,UpWrong,Over,People,Closed,Moved,*Counted);
        TestTrue(TEXT("Souls drift in a year of life"),Landings>0&&Moved>0);
        TestTrue(TEXT("No drift without a memory formed or refreshed that moment"),Orphans==0);
        TestTrue(TEXT("Upbringing moves only a child, toward whoever raises them, within its limit"),Ups>0&&UpWrong==0);
        TestTrue(TEXT("No drift goes over SoulSketcher's 15"),Over==0);
        TestTrue(TEXT("Current minus inborn is the sum of each person's receipts, for everyone"),People>0&&Closed==People);
        // The words: the journal's lines for one who moved.
        FString Example;
        for(const auto& V:M.Villages){for(const auto& F:V.Folk)if(F.Alive()){TArray<FString> L;FolkDriftWords(Rules,V,F,L);if(!L.IsEmpty()){Example=FolkSoulWords(F.Born)+TEXT(" -> ")+FolkSoulWords(F.Soul)+TEXT(": ")+L[0];break;}}if(!Example.IsEmpty())break;}
        UE_LOG(LogTemp,Display,TEXT("Folk change words example=\"%s\""),*Example);
        TestTrue(TEXT("The journal says what moved a soul in words"),Example.Contains(TEXT("grew more")));
    }
    // e. Courtship: every answer is SoulSketcher's pick with the worth it was shown, and a no is a Declined event.
    {
        FFolkMap M=Small;
        int64 Answers=0,Same=0,Nos=0,Declined=0;
        M.Audit=[&](const FSettlement& V,const FFolk& F,TConstArrayView<FSoulChoice> Choices,int,int Situation){
            if(Situation!=Rules.Courted)return;
            const auto Verdict=Rules.Policy.Evaluate(F.Soul,Choices);
            const bool Match=Verdict.HasPick&&Verdict.Pick.Option==F.Pick,No=Rules.Act[F.Pick]==EFolkAct::Decline;
            M.Later(V,[&,Match,No]{Answers++;Same+=Match;Nos+=No;});
        };
        M.Happened=[&](const FSettlement& V,ETieEvent E,int,int,int){if(E==ETieEvent::Declined)M.Later(V,[&]{Declined++;});};
        const int64 Before=M.Stats.Declines;
        M.Advance(Year);
        M.Audit=nullptr;M.Happened=nullptr;
        UE_LOG(LogTemp,Display,TEXT("Folk change courtship answers=%lld same_as_pick=%lld declines=%lld declined_events=%lld stat=%lld"),Answers,Same,Nos,Declined,M.Stats.Declines-Before);
        TestTrue(TEXT("Every courtship answer is SoulSketcher's pick"),Answers>0&&Same==Answers);
        TestTrue(TEXT("Every no is a Declined event"),Nos>0&&Nos==Declined&&Declined==M.Stats.Declines-Before);
    }
    // g. Homes: each person's cover reads their household's beds; beds sum to the village count; wood grows back
    // toward the habitat's standing wood and stone does not.
    {
        FFolkMap M=Small;
        M.Advance(Year);
        for(auto& V:M.Villages)M.Homes(V); // cover as the next day begins: the day's builds, births and deaths counted
        int People=0,Wrong=0;double SumBeds=0,Village=0;
        for(const auto& V:M.Villages){
            Village+=V.Beds;
            for(int S=0;S<V.Folk.Num();S++){
                const auto& F=V.Folk[S];
                if(!F.Alive())continue;
                People++;SumBeds+=F.Beds;
                const int H=M.HouseholdOf(V,S);
                int Under=0;for(int K=0;K<V.Folk.Num();K++)Under+=V.Folk[K].Alive()&&M.HouseholdOf(V,K)==H;
                const auto& Hd=V.Folk[H];
                double Beds=Hd.Beds;if(V.Folk.IsValidIndex(Hd.Partner)&&V.Folk[Hd.Partner].Alive()&&V.Folk[Hd.Partner].Partner==H)Beds+=V.Folk[Hd.Partner].Beds;
                Wrong+=F.Cover!=uint8(FMath::RoundToInt(255.*FMath::Min(1.,Beds/FMath::Max(1,Under))));
            }
        }
        // Wood: strip an emptied village's wood and stone (nobody left to gather or build), live a year: wood grows back
        // toward the habitat's standing wood on growing days, stone does not. A probe map only (its head-count is left stale).
        FFolkMap W=Small;
        auto& V=W.Villages[0];
        for(auto& F:V.Folk)F.Life.Id=0;
        const int Wood=Matter::SubstanceIndex(&Matter::Wood),Stone=Matter::SubstanceIndex(&Rule(V.Zone).Loose);
        V.Ground[Wood]=0;V.Ground[Stone]=0;
        W.Advance(W.Day+Year);
        const double Stand=Matter::Wood.SamplesPerSite*FolkLaw.StockPerSample*Rule(V.Zone).Trees*Rules.WoodStand;
        UE_LOG(LogTemp,Display,TEXT("Folk change homes people=%d cover_wrong=%d beds_held=%.2f village_beds=%.2f | wood_after_a_year=%.2f of_standing=%.2f stone_after_a_year=%.2f trees=%.2f"),
            People,Wrong,SumBeds,Village,V.Ground[Wood],Stand,V.Ground[Stone],Rule(V.Zone).Trees);
        TestTrue(TEXT("Each person's cover is their household's beds against its members"),People>0&&Wrong==0);
        TestTrue(TEXT("Household beds add up to the village's count"),FMath::Abs(SumBeds-Village)<1e-3*FMath::Max(1.,Village));
        TestTrue(TEXT("Wood grows back toward the habitat's standing wood, stone does not"),V.Ground[Wood]>0&&V.Ground[Wood]<=Stand+1e-3&&V.Ground[Stone]==0);
    }

    // j. Cost (-FolkChangeCost, diagnostic; the guards live in the Folk, FolkMind and FolkTies gates): a day at 10,000,
    // best of three, every worker and one worker, these rules against NoChange on the same salt, runs interleaved.
    if(FParse::Param(FCommandLine::Get(),TEXT("FolkChangeCost"))&&NoChange.Valid){
        // -FolkChangeCostAgainst=<folder> times another what-if in place of NoChange (where the added cost goes).
        FString Against;FParse::Value(FCommandLine::Get(),TEXT("FolkChangeCostAgainst="),Against,false);
        const auto& Other=Against.IsEmpty()?NoChange:FFolkRules::From(Against);
        FFolkMap On,Off;
        On.Found(P,ChangeLab.Villages,ChangeLab.Members,0);
        Off.Found(P,ChangeLab.Villages,ChangeLab.Members,0,&Other);
        const int CostDays=On.DaysPerYear;
        for(const int Threads:{0,1}){
            double Best=1e9,BestOff=1e9;
            for(int Run=0;Run<3;Run++){
                for(int Side=0;Side<2;Side++){
                    FFolkMap Timed=Side?Off:On;
                    if(Threads)Timed.Threads=Threads;
                    const double T0=FPlatformTime::Seconds();
                    Timed.Advance(CostDays);
                    const double Ms=(FPlatformTime::Seconds()-T0)*1000./CostDays;
                    (Side?BestOff:Best)=FMath::Min(Side?BestOff:Best,Ms);
                }
            }
            UE_LOG(LogTemp,Display,TEXT("Folk change cost %s best_ms_per_day=%.4f against=%s best=%.4f added=%.4f guard=%.2f folk=%d"),
                Threads?TEXT("one_worker"):TEXT("every_worker"),Best,Against.IsEmpty()?TEXT("NoChange"):*Against,BestOff,Best-BestOff,Threads?FolkLaw.DayWorkBudgetMs:FolkLaw.DayBudgetMs,On.Living());
        }
        // Where a day's homes cost goes: the roof search forced every day against kept between events, on a year-old map.
        {
            FFolkMap Aged=On;Aged.Advance(CostDays);
            for(const bool Force:{true,false}){
                const double T0=FPlatformTime::Seconds();
                for(int D=0;D<CostDays;D++)for(auto& V:Aged.Villages){if(Force)FFolkMap::Rehouse(V);Aged.Homes(V);}
                UE_LOG(LogTemp,Display,TEXT("Folk change cost homes %s ms_per_day=%.4f (one worker)"),Force?TEXT("searched_daily"):TEXT("kept"),(FPlatformTime::Seconds()-T0)*1000./CostDays);
            }
        }
    }

    // The lab: the data folder against NoChange (and the what-ifs) on the same founding, per salt.
    if(!FParse::Param(FCommandLine::Get(),TEXT("FolkLab"))){
        UE_LOG(LogTemp,Display,TEXT("Folk change lab skipped: add -FolkLab (and -FolkLabSalts, -FolkLabYears, -FolkData, -FolkChangeWhatIf)"));
        return true;
    }
    FString List=TEXT("0,1,2");int Years=5;
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabSalts="),List,false);
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabYears="),Years);
    TArray<FString> Salts;List.ParseIntoArray(Salts,TEXT(","));
    const auto& Data=FolkLabRules();
    TArray<const FFolkRules*> Sides={&Data,&NoChange};
    TArray<FString> Labels={Data.Folder,TEXT("NoChange")};
    if(FParse::Param(FCommandLine::Get(),TEXT("FolkChangeWhatIf"))){
        Sides.Add(&FFolkRules::From(TEXT("SoulsLab/Hardship")));Labels.Add(TEXT("Hardship"));
        Sides.Add(&FFolkRules::From(TEXT("SoulsLab/Plenty")));Labels.Add(TEXT("Plenty"));
    }
    TArray<FChangeRun> Runs;Runs.SetNum(Sides.Num());
    for(const auto& SaltText:Salts){
        const int Salt=FCString::Atoi(*SaltText);
        for(int S=0;S<Sides.Num();S++){
            if(!Sides[S]->Valid){UE_LOG(LogTemp,Error,TEXT("Folk change lab: %s does not load: %s"),*Labels[S],*Sides[S]->Error);continue;}
            FFolkMap M;
            M.Found(P,ChangeLab.Villages,ChangeLab.Members,Salt,Sides[S]);
            // Tenth cut points from this founding's own founders (strength, learning).
            double Cuts[2][9];
            const auto& R=M.Catalogue();
            for(int W=0;W<2;W++){
                const int K=R.Heredity.Traits.IndexOfByPredicate([&](const FFolkTrait& T){return T.Id==(W?TEXT("learning"):TEXT("strength"));});
                TArray<double> L;for(const auto& V:M.Villages)for(const auto& F:V.Folk)if(F.Alive())L.Add(M.Trait(F,K));
                L.Sort();for(int T=0;T<9;T++)Cuts[W][T]=L.IsEmpty()?1.:L[L.Num()*(T+1)/10];
            }
            Runs[S].Salts++;Runs[S].Years=Years;
            RunChange(M,Years*M.DaysPerYear,Runs[S],Cuts);
        }
    }
    for(int S=0;S<Sides.Num();S++)LogChange(FString::Printf(TEXT("%s salts=%s"),*Labels[S],*List),Runs[S]);
    return true;
}
}
#endif
