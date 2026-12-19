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
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

// Rolls gate (Godgame.Genesis.FolkRolls): intent and attempt. One check (the d20 of D&D with the four degrees of
// Pathfinder 2e) for deeds, for noticing and judging options, for trouble anyone may intend (watching one's store,
// confronting, letting go, driving off, taking by force) and for the mind (lessons, watching someone work, persuading,
// holding against a push on the soul). Its lab (-FolkLab with -FolkLabSalts and -FolkLabYears) compares the data folder
// (Souls, or -FolkData=<folder>) with SoulsLab/NoRolls on the same founding; -FolkRollsCost times a day per part.
FString FolkPoleWord(int Axis,bool Positive); // FolkView.cpp
namespace Biosphere
{
namespace
{
struct FRollsLabLaw
{
    int Villages=40,Members=250; // lab maps
    int Small=4;                 // villages in the unit map
    int Sample=10;               // lab: local days between samples
    int Draws=40000;             // draws per pair when the check's shares are compared with the exact ones
    double Sigmas=5;             // allowed distance from the exact share, in binomial standard deviations
};
inline constexpr FRollsLabLaw RollsLab{};
// The five axes the owner named for who reaches for trouble, and the pole that reaches: Warlike, Bold, Chaotic (law low),
// Materialist (spirit low), Corrupt (pure low).
const TCHAR* TroubleAxes[]={TEXT("war"),TEXT("bold"),TEXT("law"),TEXT("spirit"),TEXT("pure")};
const int TroubleSign[]={1,1,-1,-1,-1};
const TCHAR* TroubleWords[]={TEXT("warlike"),TEXT("bold"),TEXT("chaotic"),TEXT("materialist"),TEXT("corrupt")};
int Tenth(const double (&Cuts)[9],double X){int T=0;while(T<9&&X>=Cuts[T])T++;return T;}
// One lab run, summed over salts.
struct FRollsRun
{
    int Salts=0,Years=0;
    // c. Stats now matter: food a forage day, lessons and discoveries per person-year, by stat tenth.
    double ForageGot[10]{},ForageDays[10]{},Lessons[10]{},Discoveries[10]{},WitsYears[10]{};
    // c. Callings at the end: per village, how many distinct callings the living hold and the share of the commonest.
    double Distinct=0,Commonest=0;int Villages=0;FString TopCalling;TMap<FString,int> Tops;
    // d. Notice and judge.
    double Seen[10]{},Missed[10]{},Error[10]{},Judged[10]{};
    int64 Audited=0,Same=0;
    // e. Trouble: picks by the starter's tercile on the five axes, decisions in each tercile.
    int64 Picks[4][5][3]{},Decisions[5][3]{}; // confront, drive-off, take-by-force, take-food
    int64 Roll[int(EFolkRoll::Count)]{};
    int64 Checks[int(ECheckUse::Count)][int(EDegree::Count)]{};
    int64 Wrongs=0,Refreshed=0,Ended[4]{},Felt=0; // wrongs formed and repeated; endings by payback, made good, let go, driven off; wrongs still felt at the end
    double Turn[4][SoulAxes]{};int64 TurnN[4]{}; // drift landed per axis by how the wrong ended (paid back, made good, justice denied, let go)
    int64 FightDeaths=0,Deaths[int(EDeath::Count)]{};double PersonYears=0;
    // f. Pick shares by axis tercile: decisions and picks per axis, tercile and option.
    TArray<int64> AxisPick;int64 AxisDecisions[SoulAxes][3]{};
    int Options=0;
};
void RunRolls(FFolkMap& M,int Days,FRollsRun& R)
{
    const auto& Rules=M.Catalogue();
    const auto& Sheet=Rules.Sheet;
    auto StatOf=[&](const TCHAR* Id){return Sheet.Stats.IndexOfByPredicate([&](const FStatRow& S){return S.Id==Id;});};
    const int Senses=StatOf(TEXT("senses")),Might=StatOf(TEXT("might")),Wits=StatOf(TEXT("wits"));
    // Tenth cut points from this founding's own founders.
    double Forager[9],Seer[9],Thinker[9];
    {
        TArray<double> A,B,C;
        for(const auto& V:M.Villages)for(const auto& F:V.Folk)if(F.Alive()){
            A.Add(FolkStatValue(M,F,Senses)+FolkStatValue(M,F,Might));B.Add(FolkStatValue(M,F,Senses));C.Add(FolkStatValue(M,F,Wits));
        }
        A.Sort();B.Sort();C.Sort();
        for(int T=0;T<9;T++){Forager[T]=A[A.Num()*(T+1)/10];Seer[T]=B[B.Num()*(T+1)/10];Thinker[T]=C[C.Num()*(T+1)/10];}
    }
    const int Options=Rules.Policy.Options.Num();
    R.Options=Options;
    if(R.AxisPick.Num()<SoulAxes*3*Options)R.AxisPick.SetNumZeroed(SoulAxes*3*Options);
    const int Confront=Rules.Policy.Find(TEXT("confront")),Drive=Rules.Policy.Find(TEXT("drive-off")),Force=Rules.Policy.Find(TEXT("take-by-force")),Take=Rules.Policy.Find(TEXT("take-food"));
    const int Trouble[4]={Confront,Drive,Force,Take};
    int TroubleAxis[5];for(int K=0;K<5;K++)TroubleAxis[K]=FFolkTies::AxisOf(TroubleAxes[K]);
    const auto* Judge=Rules.Checks.Find(ECheckUse::Judge);
    const int FightRow=Rules.Body.Injuries.IndexOfByPredicate([](const FInjuryRow& J){return J.Id==TEXT("fight");});
    auto Wrong=[&](int Row){return Rules.Mind.Memories.IsValidIndex(Row)&&Rules.Mind.Memories[Row].Wrong;};
    // Listeners: test-only; inside a day they write through Later (the ordered part, village order).
    M.Worked=[&](const FSettlement& V,const FFolk& F,EFolkAct Act,double Got){
        if(Act!=EFolkAct::Forage)return;
        const int T=Tenth(Forager,FolkStatValue(M,F,Senses)+FolkStatValue(M,F,Might));
        M.Later(V,[&R,T,Got]{R.ForageGot[T]+=Got;R.ForageDays[T]++;});
    };
    M.Checked=[&](const FSettlement& V,const FFolk& F,ECheckUse U,EDegree D,int){
        if(U==ECheckUse::Notice){const int T=Tenth(Seer,FolkStatValue(M,F,Senses));const bool Ok=D>=EDegree::Success;M.Later(V,[&R,T,Ok]{(Ok?R.Seen:R.Missed)[T]++;});}
        else if(U==ECheckUse::Judge&&Judge){const int T=Tenth(Thinker,FolkStatValue(M,F,Wits));const int E=Judge->Of(D).Error;M.Later(V,[&R,T,E]{R.Error[T]+=E;R.Judged[T]++;});}
    };
    TMap<int32,int> LastMark; // person id -> injury row of their last wound (a fight death is a death by an injury from the fight row)
    M.Marked=[&](const FSettlement& V,const FFolkMark& Mk,int32){if(Mk.Kind==EMark::Wound||Mk.Kind==EMark::Loss){const int32 Who=Mk.Who;const int Row=Mk.Row;M.Later(V,[&LastMark,Who,Row]{LastMark.Add(Who,Row);});}};
    M.Dying=[&](const FSettlement& V,int Slot,EDeath Cause){
        const int32 Id=V.Folk[Slot].Life.Id;
        M.Later(V,[&R,&LastMark,Id,Cause,FightRow]{R.Deaths[int(Cause)]++;if(Cause==EDeath::Injury&&FightRow>=0){const int* L=LastMark.Find(Id);if(L&&*L==FightRow)R.FightDeaths++;}});
    };
    M.Happened=[&](const FSettlement& V,ETieEvent E,int Doer,int Done,int){
        int K=-1;
        switch(E){
        case ETieEvent::Lesson:{const int T=Tenth(Thinker,FolkStatValue(M,V.Folk[Done],Wits));M.Later(V,[&R,T]{R.Lessons[T]++;});return;}
        case ETieEvent::Discovered:{const int T=Tenth(Thinker,FolkStatValue(M,V.Folk[Done],Wits));M.Later(V,[&R,T]{R.Discoveries[T]++;});return;}
        case ETieEvent::PaidBack: K=0;break;
        case ETieEvent::MadeGood: K=1;break;
        case ETieEvent::Forgave: K=2;break;
        case ETieEvent::DrivenOff: K=3;break;
        default: return;
        }
        M.Later(V,[&R,K]{R.Ended[K]++;});
    };
    M.Remembered=[&](const FSettlement& V,const FFolkMemory& Mem,bool Again){if(Wrong(Mem.Row))M.Later(V,[&R,Again]{(Again?R.Refreshed:R.Wrongs)++;});};
    // How the wronged turn: the drift each ending's memory row lands, by axis.
    const int TurnRow[4]={Rules.Mind.Memories.IndexOfByPredicate([](const FMemoryRow& X){return X.Id==TEXT("paid-back");}),
        Rules.Mind.Memories.IndexOfByPredicate([](const FMemoryRow& X){return X.Id==TEXT("made-good");}),
        Rules.Mind.Memories.IndexOfByPredicate([](const FMemoryRow& X){return X.Id==TEXT("justice-denied");}),
        Rules.Mind.Memories.IndexOfByPredicate([](const FMemoryRow& X){return X.Id==TEXT("forgave");})};
    M.Drifted=[&](const FSettlement& V,const FFolk&,int Row,int32,int Axis,int Delta,int){
        for(int K=0;K<4;K++)if(Row>=0&&Row==TurnRow[K])M.Later(V,[&R,K,Axis,Delta]{R.Turn[K][Axis]+=Delta;R.TurnN[K]++;});
    };
    // Every stored decision re-checks: SoulSketcher on the choices it was shown gives the stored pick and margin.
    M.Audit=[&](const FSettlement& V,const FFolk& F,TConstArrayView<FSoulChoice> Choices,int Standing,int Situation){
        const auto Again=Rules.Policy.Evaluate(F.Soul,Choices,Standing);
        const bool Ok=(Again.HasPick?uint8(Again.Pick.Option):uint8(255))==F.Pick&&int16(FMath::Clamp(Again.Margin,-MAX_int16,int(MAX_int16)))==F.Margin;
        if(Situation!=Rules.Day){M.Later(V,[&R,Ok]{R.Audited++;R.Same+=Ok;});return;}
        // Thirds packed two bits each: the ten axes, then the five trouble poles.
        uint32 Bands=0,Tb=0;
        for(int A=0;A<SoulAxes;A++)Bands|=uint32(F.Soul.Q[A]<-333?0:F.Soul.Q[A]>333?2:1)<<(2*A);
        for(int K=0;K<5;K++){const int Q=F.Soul.Q[TroubleAxis[K]]*TroubleSign[K];Tb|=uint32(Q<-333?0:Q>333?2:1)<<(2*K);}
        const int Pick=F.Pick==255?-1:int(F.Pick);
        const int T0=Trouble[0],T1=Trouble[1],T2=Trouble[2],T3=Trouble[3];
        M.Later(V,[&R,Ok,Bands,Tb,Pick,T0,T1,T2,T3,Options]{
            R.Audited++;R.Same+=Ok;
            const int Tr[4]={T0,T1,T2,T3};
            for(int A=0;A<SoulAxes;A++){const int B=(Bands>>(2*A))&3;R.AxisDecisions[A][B]++;if(Pick>=0)R.AxisPick[(A*3+B)*Options+Pick]++;}
            for(int K=0;K<5;K++){const int B=(Tb>>(2*K))&3;R.Decisions[K][B]++;for(int O=0;O<4;O++)if(Pick>=0&&Pick==Tr[O])R.Picks[O][K][B]++;}
        });
    };
    const FFolkStats Before=M.Stats;
    while(M.Day<Days){
        M.Advance(FMath::Min(Days,M.Day+RollsLab.Sample));
        for(const auto& V:M.Villages)for(const auto& F:V.Folk)if(F.Alive()){
            R.WitsYears[Tenth(Thinker,FolkStatValue(M,F,Wits))]+=double(RollsLab.Sample)/M.DaysPerYear;
            R.PersonYears+=double(RollsLab.Sample)/M.DaysPerYear;
        }
    }
    for(const auto& V:M.Villages){
        TMap<FString,int> Count;int Called=0;
        for(const auto& F:V.Folk)if(F.Alive()){const FString C=FolkCalling(Rules,F);if(!C.IsEmpty()){Count.FindOrAdd(C)++;Called++;}}
        if(!Called)continue;
        int Most=0;FString Which;for(const auto& C:Count)if(C.Value>Most){Most=C.Value;Which=C.Key;}
        R.Distinct+=Count.Num();R.Commonest+=double(Most)/Called;R.Villages++;R.Tops.FindOrAdd(Which)++;
    }
    for(const auto& V:M.Villages)for(const auto& F:V.Folk)if(F.Alive()&&(F.Flags&FFolk::MemoryFlag))for(const auto& Mem:V.MemoriesOf(F.Life.Id))R.Felt+=Wrong(Mem.Row)&&M.Felt(F,Mem)<0;
    for(int K=0;K<int(EFolkRoll::Count);K++)R.Roll[K]+=M.Stats.Roll[K]-Before.Roll[K];
    for(int U=0;U<int(ECheckUse::Count);U++)for(int D=0;D<int(EDegree::Count);D++)R.Checks[U][D]+=M.Stats.Checks[U][D]-Before.Checks[U][D];
    M.Worked=nullptr;M.Checked=nullptr;M.Marked=nullptr;M.Dying=nullptr;M.Happened=nullptr;M.Remembered=nullptr;M.Drifted=nullptr;M.Audit=nullptr;
}
void LogRolls(const FString& Label,const FRollsRun& R,const FFolkRules& Rules)
{
    auto Row=[](const double (&A)[10],const double (&B)[10],double Scale=1){
        FString S;for(int T=0;T<10;T++)S+=FString::Printf(TEXT(" %.3f"),B[T]>0?A[T]/B[T]*Scale:0.);return S;};
    UE_LOG(LogTemp,Display,TEXT("Folk rolls %s c_forage_per_day_by_senses_might_tenth%s"),*Label,*Row(R.ForageGot,R.ForageDays));
    UE_LOG(LogTemp,Display,TEXT("Folk rolls %s c_lessons_per_person_year_by_wits_tenth%s"),*Label,*Row(R.Lessons,R.WitsYears));
    UE_LOG(LogTemp,Display,TEXT("Folk rolls %s c_discoveries_per_100_person_years_by_wits_tenth%s"),*Label,*Row(R.Discoveries,R.WitsYears,100.));
    {
        FString Tops;for(const auto& T:R.Tops)Tops+=FString::Printf(TEXT(" %s=%d"),*T.Key,T.Value);
        UE_LOG(LogTemp,Display,TEXT("Folk rolls %s c_callings villages=%d distinct_per_village=%.2f commonest_share=%.3f commonest_by_village:%s"),*Label,R.Villages,
            R.Villages?R.Distinct/R.Villages:0.,R.Villages?R.Commonest/R.Villages:0.,*Tops);
    }
    double Offered[10];for(int T=0;T<10;T++)Offered[T]=R.Seen[T]+R.Missed[T];
    UE_LOG(LogTemp,Display,TEXT("Folk rolls %s d_unnoticed_share_by_senses_tenth%s"),*Label,*Row(R.Missed,Offered));
    UE_LOG(LogTemp,Display,TEXT("Folk rolls %s d_judging_error_points_by_wits_tenth%s"),*Label,*Row(R.Error,R.Judged));
    UE_LOG(LogTemp,Display,TEXT("Folk rolls %s d_audit decisions=%lld rechecked_same=%lld share=%.4f"),*Label,R.Audited,R.Same,R.Audited?double(R.Same)/R.Audited:0.);
    FString Rolls;
    const TCHAR* RollNames[]={TEXT("noticed"),TEXT("unnoticed"),TEXT("judged"),TEXT("overrated"),TEXT("foiled"),TEXT("foiled_watching"),TEXT("watches"),TEXT("confronts"),
        TEXT("amends"),TEXT("paybacks"),TEXT("rebuffs"),TEXT("forgives"),TEXT("drives"),TEXT("driven_off"),TEXT("forced"),TEXT("force_foiled"),TEXT("watch_learned"),
        TEXT("held"),TEXT("hardened"),TEXT("yielded"),TEXT("persuaded"),TEXT("fight_hurts")};
    static_assert(UE_ARRAY_COUNT(RollNames)==int(EFolkRoll::Count));
    for(int K=0;K<int(EFolkRoll::Count);K++)Rolls+=FString::Printf(TEXT(" %s=%lld"),RollNames[K],R.Roll[K]);
    UE_LOG(LogTemp,Display,TEXT("Folk rolls %s e_counts%s"),*Label,*Rolls);
    FString Checks;
    for(int U=0;U<int(ECheckUse::Count);U++){
        int64 N=0;for(int D=0;D<4;D++)N+=R.Checks[U][D];
        if(N)Checks+=FString::Printf(TEXT(" %s=%lld(%.2f/%.2f/%.2f/%.2f)"),FFolkChecks::UseName(ECheckUse(U)),N,
            double(R.Checks[U][0])/N,double(R.Checks[U][1])/N,double(R.Checks[U][2])/N,double(R.Checks[U][3])/N);
    }
    UE_LOG(LogTemp,Display,TEXT("Folk rolls %s b_checks_by_use(critfail/fail/success/critsuccess)%s"),*Label,*Checks);
    const TCHAR* TroubleNames[]={TEXT("confront"),TEXT("drive-off"),TEXT("take-by-force"),TEXT("take-food")};
    for(int O=0;O<4;O++){
        FString S;
        for(int K=0;K<5;K++){
            auto Rate=[&](int B){return R.Decisions[K][B]?1000.*R.Picks[O][K][B]/R.Decisions[K][B]:0.;};
            S+=FString::Printf(TEXT(" %s(low/mid/high per 1000 decisions)=%.2f/%.2f/%.2f"),TroubleWords[K],Rate(0),Rate(1),Rate(2));
        }
        UE_LOG(LogTemp,Display,TEXT("Folk rolls %s e_picks_by_starter_tercile %s:%s"),*Label,TroubleNames[O],*S);
    }
    UE_LOG(LogTemp,Display,TEXT("Folk rolls %s e_wrongs formed=%lld repeated=%lld endings_by_payback=%lld made_good=%lld let_go=%lld driven_off=%lld still_felt_at_end=%lld"),*Label,R.Wrongs,
        R.Refreshed,R.Ended[0],R.Ended[1],R.Ended[2],R.Ended[3],R.Felt);
    const TCHAR* TurnNames[]={TEXT("paid_back"),TEXT("made_good"),TEXT("justice_denied"),TEXT("let_go")};
    for(int K=0;K<4;K++){
        FString S;for(int A=0;A<SoulAxes;A++)if(R.Turn[K][A])S+=FString::Printf(TEXT(" %s=%+.0f"),*FolkPoleWord(A,R.Turn[K][A]>0),FMath::Abs(R.Turn[K][A]));
        UE_LOG(LogTemp,Display,TEXT("Folk rolls %s e_turn %s landings=%lld:%s"),*Label,TurnNames[K],R.TurnN[K],*S);
    }
    FString Deaths;
    for(int C=0;C<int(EDeath::Count);C++)Deaths+=FString::Printf(TEXT(" %d"),int(R.Deaths[C]));
    UE_LOG(LogTemp,Display,TEXT("Folk rolls %s g_deaths_by_cause%s fight_deaths=%lld person_years=%.0f per_1000=%.2f"),*Label,*Deaths,R.FightDeaths,R.PersonYears,
        R.PersonYears>0?1000.*R.FightDeaths/R.PersonYears:0.);
    // f. Which soul axes change what people pick: for each axis, the option whose share differs most between the low and
    // the high third, and by how much (share points).
    for(int A=0;A<SoulAxes;A++){
        double Best=0;int Which=-1;double Lo=0,Hi=0;
        for(int O=0;O<R.Options;O++){
            const double L=R.AxisDecisions[A][0]?double(R.AxisPick[(A*3+0)*R.Options+O])/R.AxisDecisions[A][0]:0.;
            const double H=R.AxisDecisions[A][2]?double(R.AxisPick[(A*3+2)*R.Options+O])/R.AxisDecisions[A][2]:0.;
            if(FMath::Abs(H-L)>Best){Best=FMath::Abs(H-L);Which=O;Lo=L;Hi=H;}
        }
        UE_LOG(LogTemp,Display,TEXT("Folk rolls %s f_axis %s low_third=%lld high_third=%lld steers=%s low=%.3f high=%.3f gap=%.3f"),*Label,*FolkPoleWord(A,true),
            R.AxisDecisions[A][0],R.AxisDecisions[A][2],Which>=0?*Rules.Policy.Options[Which].Id:TEXT("none"),Lo,Hi,Best);
    }
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkRollsCheck,"Godgame.Genesis.FolkRolls",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkRollsCheck::RunTest(const FString& Params)
{
    const auto& Rules=FFolkRules::Shared();
    const auto& K=Rules.Checks;
    {
        int Uses=0;for(int U=0;U<int(ECheckUse::Count);U++)Uses+=K.Of[U]>=0;
        if(!TestTrue(TEXT("Folk rules load with a check row for every use and the confronted answer"),Rules.Valid&&K.Active&&Uses==int(ECheckUse::Count)&&Rules.Confronted>=0))return false;
    }
    const auto& NoRolls=FFolkRules::From(TEXT("SoulsLab/NoRolls"));
    if(!TestTrue(TEXT("The NoRolls control loads with no check rows and no trouble options"),NoRolls.Valid&&!NoRolls.Checks.Active&&NoRolls.OptionOf[int(EFolkAct::Confront)]<0&&
        NoRolls.OptionOf[int(EFolkAct::Force)]<0&&NoRolls.OptionOf[int(EFolkAct::Watch)]<0))return false;

    // b. The check: degree shares match the exact chances; opposed checks mirror; one draw a check; same seed, same result.
    {
        int Pairs=0,Close=0;double Worst=0;
        for(int Mod=-6;Mod<=14;Mod+=4)for(int Dc=0;Dc<=25;Dc+=5){
            double Exact[4];K.Exact(Mod,Dc,Exact);
            int64 Got[4]{};
            FRandomStream Dice(Mod*131+Dc);
            for(int I=0;I<RollsLab.Draws;I++)Got[int(K.Roll(Mod,Dc,Dice).Degree)]++;
            bool Ok=true;
            for(int D=0;D<4;D++){
                const double P=Exact[D],Share=double(Got[D])/RollsLab.Draws,Sd=FMath::Sqrt(FMath::Max(P*(1-P),1e-9)/RollsLab.Draws);
                Worst=FMath::Max(Worst,FMath::Abs(Share-P)/Sd);
                Ok&=FMath::Abs(Share-P)<=RollsLab.Sigmas*Sd+1e-12;
            }
            Pairs++;Close+=Ok;
        }
        UE_LOG(LogTemp,Display,TEXT("Folk rolls b_unopposed pairs=%d within_%.0f_sd=%d worst_sd=%.2f die=%d critical=%d natural=%d"),Pairs,RollsLab.Sigmas,Close,Worst,K.Die,K.Critical,K.Natural);
        TestEqual(TEXT("Unopposed degree shares match the exact chances"),Close,Pairs);
        // Opposed: shares match, and the margin of A against B mirrors B against A exactly.
        int OPairs=0,OClose=0,Mirror=0;
        for(int A=-4;A<=8;A+=4)for(int B=-4;B<=8;B+=4){
            double Exact[4],Back[4];K.ExactOpposed(A,B,Exact);K.ExactOpposed(B,A,Back);
            int64 Got[4]{};
            FRandomStream Dice(A*977+B*31+5);
            for(int I=0;I<RollsLab.Draws;I++)Got[int(K.Opposed(A,B,Dice).Degree)]++;
            bool Ok=true;
            for(int D=0;D<4;D++){const double P=Exact[D],Sd=FMath::Sqrt(FMath::Max(P*(1-P),1e-9)/RollsLab.Draws);Ok&=FMath::Abs(double(Got[D])/RollsLab.Draws-P)<=RollsLab.Sigmas*Sd+1e-12;}
            double Tie=0;for(int X=1;X<=K.Die;X++)for(int Y=1;Y<=K.Die;Y++)Tie+=(X+B-Y-A==0)?1./(K.Die*K.Die):0.;
            Mirror+=FMath::IsNearlyEqual(Exact[3],Back[0],1e-12)&&FMath::IsNearlyEqual(Exact[0],Back[3],1e-12)&&FMath::IsNearlyEqual(Exact[2],Back[1]-Tie,1e-12);
            OPairs++;OClose+=Ok;
        }
        UE_LOG(LogTemp,Display,TEXT("Folk rolls b_opposed pairs=%d within=%d mirrored=%d"),OPairs,OClose,Mirror);
        TestEqual(TEXT("Opposed degree shares match the exact chances"),OClose,OPairs);
        TestEqual(TEXT("The margin of A against B mirrors B against A"),Mirror,OPairs);
        FRandomStream A(7),B(7),C(9),D(9),E(11),G(11);
        K.Roll(3,12,A);B.RandRange(1,K.Die);
        K.Opposed(2,1,C);D.RandRange(0,K.Die*K.Die-1);
        bool Same=true;for(int I=0;I<200;I++)Same&=K.Roll(I%9,10,E).Margin==K.Roll(I%9,10,G).Margin;
        UE_LOG(LogTemp,Display,TEXT("Folk rolls b_draws unopposed_one_draw=%d opposed_one_draw=%d same_seed_same=%d"),A.GetCurrentSeed()==B.GetCurrentSeed(),C.GetCurrentSeed()==D.GetCurrentSeed(),Same);
        TestTrue(TEXT("A check takes one draw, opposed or not, and the same seed gives the same result"),A.GetCurrentSeed()==B.GetCurrentSeed()&&C.GetCurrentSeed()==D.GetCurrentSeed()&&Same);
    }

    // k. Bad data fails with the file, the row and the field.
    {
        FString Text,Needs,MindText,Error;
        const FString Dir=FPaths::ProjectContentDir()/TEXT("Seed/Souls/");
        if(!TestTrue(TEXT("Check files read"),FFileHelper::LoadFileToString(Text,*(Dir+TEXT("folk-checks.json")))&&
            FFileHelper::LoadFileToString(Needs,*(Dir+TEXT("folk-needs.json")))&&FFileHelper::LoadFileToString(MindText,*(Dir+TEXT("folk-mind.json")))))return false;
        auto StatOf=[&](const FString& N){return Rules.Sheet.Stats.IndexOfByPredicate([&](const FStatRow& S){return S.Id==N;});};
        auto ActOf=[&](const FString& N){return FFolkRules::ActIndex(N);};
        auto OptionOf=[&](const FString& N){return Rules.Policy.Find(N);};
        auto InjuryOf=[&](const FString& N){return Rules.Body.Injuries.IndexOfByPredicate([&](const FInjuryRow& J){return J.Id==N;});};
        auto GodActOf=[&](const FString& N){return Rules.Acts.IndexOfByPredicate([&](const FFolkActRow& A){return A.Id==N;});};
        struct FCase {int File;const TCHAR* From;const TCHAR* To;const TCHAR* Expect;};
        const FCase Cases[]={
            {0,TEXT("\"use\": \"forage\""),TEXT("\"use\": \"foraging\""),TEXT("folk-checks.json: forage: use: unknown use foraging")},
            {0,TEXT("\"use\": \"forage\", \"stats\": { \"senses\": 1, \"might\": 1 }"),TEXT("\"use\": \"forage\", \"stats\": { \"sense\": 1, \"might\": 1 }"),TEXT("folk-checks.json: forage: stats: unknown stat sense")},
            {0,TEXT("\"use\": \"gather\""),TEXT("\"use\": \"forage\""),TEXT("folk-checks.json: gather: use: a second row for use forage")},
            {0,TEXT("\"against\": \"guard\""),TEXT("\"against\": \"resist\""),TEXT("folk-checks.json: take: against: a take check rolls against the guard check")},
            {0,TEXT("\"against\": \"guard\""),TEXT("\"against\": \"guards\""),TEXT("folk-checks.json: take: against: unknown check guards")},
            {0,TEXT("{ \"option\": \"study\", \"dc\": 8 }"),TEXT("{ \"option\": \"studying\", \"dc\": 8 }"),TEXT("folk-checks.json: notice 0: option: unknown option studying")},
            {0,TEXT("\"criticalSuccess\": { \"drift\": -0.5 }"),TEXT("\"criticalSuccess\": { \"drift\": -1.5 }"),TEXT("folk-checks.json: hold criticalSuccess: drift:")},
            {0,TEXT("\"success\": { \"yield\": 1.6, \"harm\": 0.4 }"),TEXT("\"succes\": { \"yield\": 1.6, \"harm\": 0.4 }"),TEXT("folk-checks.json: forage: degrees: unknown degree succes")},
            {0,TEXT("\"injury\": \"fight\","),TEXT("\"injury\": \"brawl\","),TEXT("folk-checks.json: force: injury: unknown injury row brawl")},
            {0,TEXT("\"dice\": { \"die\": 20"),TEXT("\"dice\": { \"die\": 1"),TEXT("folk-checks.json: dice: die:")},
            {1,TEXT("\"source\": \"grudge\", \"full\": 12"),TEXT("\"source\": \"grudge\", \"full\": 0"),TEXT("folk-needs.json: grudge: full:")},
            {2,TEXT("\"ends\": [ \"robbed\","),TEXT("\"ends\": [ \"robbery\","),TEXT("folk-mind.json: made-good: ends: unknown memory row robbery")},
            {2,TEXT("\"keep\": 200, \"text\": \"was forgiven by {who}\""),TEXT("\"keep\": 200, \"wrong\": true, \"text\": \"was forgiven by {who}\""),TEXT("folk-mind.json: forgiven: wrong:")},
        };
        int Right=0,Count=0;
        for(const auto& C:Cases){
            const FString& Base=C.File==0?Text:C.File==1?Needs:MindText;
            const FString Changed=Base.Replace(C.From,C.To);
            bool Loaded=false;Error.Reset();
            if(C.File==0){FFolkChecks Probe;Loaded=Probe.Parse(Changed,StatOf,ActOf,OptionOf,InjuryOf,Error);}
            else if(C.File==1){FFolkMind Probe;Loaded=Probe.ParseNeeds(Changed,ActOf,Error);}
            else{FFolkMind Probe;Loaded=Probe.ParseMind(Changed,OptionOf,GodActOf,Error);}
            const bool Ok=Changed!=Base&&!Loaded&&Error.StartsWith(C.Expect);
            Right+=Ok;Count++;
            UE_LOG(LogTemp,Display,TEXT("Folk rolls bad_data expect=\"%s\" got=\"%s\" ok=%d"),C.Expect,Loaded?TEXT("loaded"):*Error,Ok);
        }
        // Whole folders: a check file that breaks the soul's limit, and trouble options with no check rows.
        for(const TCHAR* Folder:{TEXT("SoulsLab/BadRolls"),TEXT("SoulsLab/BadTrouble")}){
            AddExpectedMessage(FString(TEXT("Folk rules unavailable from "))+Folder,ELogVerbosity::Error,EAutomationExpectedMessageFlags::Contains,1,false);
            FFolkRules Probe;
            const bool Loaded=FFolkRules::Load(Folder,Probe);
            const bool Ok=!Loaded&&(Probe.Error.Contains(TEXT("SoulSketcher R97"))||Probe.Error.Contains(TEXT("needs check rows")));
            Right+=Ok;Count++;
            UE_LOG(LogTemp,Display,TEXT("Folk rolls bad_data folder=%s got=\"%s\" ok=%d"),Folder,Loaded?TEXT("loaded"):*Probe.Error,Ok);
        }
        TestEqual(TEXT("Every malformed check, need and memory row fails with its file, row and field"),Right,Count);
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
    if(!TestTrue(TEXT("A small map founds"),Small.Found(P,RollsLab.Small,RollsLab.Members)>0&&Small.Valid()))return false;
    const int Year=Small.DaysPerYear;

    // A modifier is the row's weighted stat points, rounded down as an ability modifier, plus the deed's skill.
    {
        const auto* C=K.Find(ECheckUse::Forage);
        int Checked=0,Right=0;
        for(const auto& V:Small.Villages)for(const auto& F:V.Folk){
            if(!F.Alive()||Checked>=200)continue;
            double Sum=0;for(const auto& S:C->Stats)Sum+=S.Value*FolkStatPoints(Small,F,S.Key);
            const int Trade=0;
            const int Expect=FMath::FloorToInt((Sum/C->Weight-K.StatMean)/K.StatPerMod)+(C->Skill?F.Skill[Trade]*K.SkillMost/256:0);
            Right+=Small.Mod(V,F,*C,Trade)==Expect||(F.Days&&!C->While.IsEmpty());
            Checked++;
        }
        UE_LOG(LogTemp,Display,TEXT("Folk rolls b_modifier people=%d as_stated=%d"),Checked,Right);
        TestEqual(TEXT("A check's modifier is its stats and skill as the data states"),Right,Checked);
    }
    // Every use rolls in a year of a small village set, and each degree it lands moves what the deed brings the stated way.
    {
        FFolkMap M=Small;
        const FFolkStats Before=M.Stats;
        M.Advance(M.Day+2*Year);
        FString Never,Uses;
        for(int U=0;U<int(ECheckUse::Count);U++){
            int64 N=0;for(int D=0;D<4;D++)N+=M.Stats.Checks[U][D]-Before.Checks[U][D];
            Uses+=FString::Printf(TEXT(" %s=%lld"),FFolkChecks::UseName(ECheckUse(U)),N);
            const bool Answering=U==int(ECheckUse::Guard)||U==int(ECheckUse::Resist)||U==int(ECheckUse::Stand)||U==int(ECheckUse::Teach);
            if(!N&&!Answering)Never+=FString(TEXT(" "))+FFolkChecks::UseName(ECheckUse(U));
        }
        UE_LOG(LogTemp,Display,TEXT("Folk rolls uses_rolled_in_two_years%s never:%s"),*Uses,Never.IsEmpty()?TEXT(" none"):*Never);
        const ECheckUse Deeds[]={ECheckUse::Forage,ECheckUse::Gather,ECheckUse::Study,ECheckUse::Make,ECheckUse::Build,ECheckUse::Learn,ECheckUse::Notice};
        bool Rolled=true;for(const auto U:Deeds){int64 N=0;for(int D=0;D<4;D++)N+=M.Stats.Checks[int(U)][D]-Before.Checks[int(U)][D];Rolled&=N>0;}
        TestTrue(TEXT("Foraging, gathering, study, making, building, lessons and noticing are all attempted"),Rolled);
        bool Ordered=true;
        for(const auto& R:K.Rows){if(R.Use==ECheckUse::Hold)continue;for(int D=1;D<4;D++)Ordered&=R.Degree[D].Yield>=R.Degree[D-1].Yield;}
        TestTrue(TEXT("Every row's yield never falls as the degree rises"),Ordered);
        // The day's per-village counts (for the history panel) add up to the map's own tallies, day by day.
        const FFolkStats Was=M.Stats;
        int64 Asks=0,Takes=0,Watches=0,Confronts=0;
        for(int D=0;D<Year/2;D++){
            M.Advance(M.Day+1);
            for(const auto& V:M.Villages){Asks+=V.Today.Asks;Takes+=V.Today.Takes;Watches+=V.Today.Watches;Confronts+=V.Today.Confronts;}
        }
        const int64 WantTakes=(M.Stats.Takes-Was.Takes)+(M.Stats.Roll[int(EFolkRoll::Forced)]-Was.Roll[int(EFolkRoll::Forced)]);
        UE_LOG(LogTemp,Display,TEXT("Folk rolls day_counts asks=%lld/%lld takes=%lld/%lld watches=%lld/%lld confronts=%lld/%lld"),Asks,int64(M.Stats.Asks-Was.Asks),Takes,WantTakes,
            Watches,int64(M.Stats.Roll[int(EFolkRoll::Watches)]-Was.Roll[int(EFolkRoll::Watches)]),Confronts,int64(M.Stats.Roll[int(EFolkRoll::Confronts)]-Was.Roll[int(EFolkRoll::Confronts)]));
        TestTrue(TEXT("Each village's day counts add up to the map's tallies"),Asks==M.Stats.Asks-Was.Asks&&Takes==WantTakes&&
            Watches==M.Stats.Roll[int(EFolkRoll::Watches)]-Was.Roll[int(EFolkRoll::Watches)]&&Confronts==M.Stats.Roll[int(EFolkRoll::Confronts)]-Was.Roll[int(EFolkRoll::Confronts)]);
    }

    // j. Cost per part (-FolkRollsCost): a day at 10,000, best of three, one worker and every worker, against NoRolls.
    if(FParse::Param(FCommandLine::Get(),TEXT("FolkRollsCost"))){
        const TCHAR* Parts[]={TEXT("SoulsLab/NoRolls"),TEXT("SoulsLab/RollsDeeds"),TEXT("SoulsLab/RollsNotice"),TEXT("SoulsLab/RollsTrouble"),TEXT("Souls")};
        TArray<FFolkMap> Maps;Maps.SetNum(UE_ARRAY_COUNT(Parts));
        for(int I=0;I<Maps.Num();I++){
            const auto& R=FFolkRules::From(Parts[I]);
            if(!R.Valid){UE_LOG(LogTemp,Error,TEXT("Folk rolls cost: %s does not load: %s"),Parts[I],*R.Error);return false;}
            Maps[I].Found(P,RollsLab.Villages,RollsLab.Members,0,&R);
        }
        const int CostDays=Maps[0].DaysPerYear;
        for(const int Threads:{1,0}){
            double Best[UE_ARRAY_COUNT(Parts)];for(double& B:Best)B=1e9;
            FFolkStats Work[UE_ARRAY_COUNT(Parts)];int Alive[UE_ARRAY_COUNT(Parts)]{},Memories[UE_ARRAY_COUNT(Parts)]{},Happened[UE_ARRAY_COUNT(Parts)]{};
            for(int Run=0;Run<3;Run++)for(int I=0;I<Maps.Num();I++){
                FFolkMap Timed=Maps[I];
                if(Threads)Timed.Threads=Threads;
                const double T0=FPlatformTime::Seconds();
                Timed.Advance(CostDays);
                Best[I]=FMath::Min(Best[I],(FPlatformTime::Seconds()-T0)*1000./CostDays);
                if(!Run){
                    Work[I]=Timed.Stats;Alive[I]=Timed.Living();
                    for(const auto& V:Timed.Villages)Memories[I]+=V.Memories.Num();
                    for(int64 H:Timed.Stats.Happened)Happened[I]+=int(H);
                }
            }
            for(int I=0;I<Maps.Num();I++)UE_LOG(LogTemp,Display,TEXT("Folk rolls cost %s %s best_ms_per_day=%.4f added_over_previous=%+.4f guard=%.2f folk=%d"),
                Threads?TEXT("one_worker"):TEXT("every_worker"),Parts[I],Best[I],I?Best[I]-Best[I-1]:0.,Threads?FolkLaw.DayWorkBudgetMs:FolkLaw.DayBudgetMs,Maps[I].Living());
            // What the year did in each part (the work a timed day does depends on it).
            if(Threads)for(int I=0;I<Maps.Num();I++){
                int64 Checks=0;for(const auto& U:Work[I].Checks)for(int64 X:U)Checks+=X;
                UE_LOG(LogTemp,Display,TEXT("Folk rolls cost year %s living_at_end=%d decisions=%lld offers=%lld checks=%lld events=%d remembered=%lld memories_at_end=%d visits=%lld asks=%lld"),
                    Parts[I],Alive[I],Work[I].Decisions,Work[I].Offers,Checks,Happened[I],Work[I].Remembered,Memories[I],Work[I].Visits,Work[I].Asks);
            }
        }
    }

    // The lab: the data folder against NoRolls on the same founding, per salt.
    if(!FParse::Param(FCommandLine::Get(),TEXT("FolkLab"))){
        UE_LOG(LogTemp,Display,TEXT("Folk rolls lab skipped: add -FolkLab (and -FolkLabSalts, -FolkLabYears, -FolkData)"));
        return true;
    }
    FString List=TEXT("0,1,2");int Years=5;
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabSalts="),List,false);
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabYears="),Years);
    TArray<FString> Salts;List.ParseIntoArray(Salts,TEXT(","));
    const auto& Data=FolkLabRules();
    const FFolkRules* Sides[]={&Data,&NoRolls};
    const FString Labels[]={Data.Folder,TEXT("NoRolls")};
    FRollsRun Runs[2];
    for(const auto& SaltText:Salts){
        const int Salt=FCString::Atoi(*SaltText);
        for(int S=0;S<2;S++){
            FFolkMap M;
            M.Found(P,RollsLab.Villages,RollsLab.Members,Salt,Sides[S]);
            Runs[S].Salts++;Runs[S].Years=Years;
            RunRolls(M,Years*M.DaysPerYear,Runs[S]);
        }
    }
    for(int S=0;S<2;S++)LogRolls(FString::Printf(TEXT("%s salts=%s years=%d"),*Labels[S],*List,Years),Runs[S],*Sides[S]);
    return true;
}
}
#endif
