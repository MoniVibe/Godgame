#include "Folk.h"
#include "FolkNear.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "HAL/PlatformTime.h"
#include "Serialization/MemoryWriter.h"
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
}
// Folk up close: layout, one circle per living person, places that match state, walking speed,
// read-only, and the CPU cost of a frame.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkNearCheck,"Godgame.Genesis.FolkNear",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkNearCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!World)return false;
    auto& P=*World;
    const bool Original=P.LiveRanges,Directed=P.Director;
    auto Maps=MoveTemp(P.Ranges);
    auto People=MoveTemp(P.Peoples);
    P.Folk.Reset();
    P.Director=true;P.LiveRanges=true;
    ON_SCOPE_EXIT{P.FolkVisit=-1;P.FolkNear.Reset();P.LiveRanges=Original;P.OpenSystem();P.Ranges=MoveTemp(Maps);P.Peoples=MoveTemp(People);P.Folk.Reset();P.Director=Directed;};
    if(!P.InSystem)P.OpenSystem();
    P.SetDay(0,true);P.CloseSystem(2);
    if(!TestTrue(TEXT("Live folk founded on Haven"),P.Folk.IsValid()&&P.Folk->Living()>0))return false;
    const auto& L=FolkNearLaw;
    const int Villages=P.FolkVillages,Members=P.FolkMembers;
    constexpr double Eps=1e-6;

    // a. The same village gives the same layout on every run; every household has a home of its own.
    {
        FFolkMap M;M.Found(P,Villages,Members);M.Advance(60);
        FFolkMap Copy=M;
        int Same=0,Households=0,Missing=0,Shared=0;
        for(int V=0;V<M.Villages.Num();V++){
            FFolkNear A,B;
            A.Tick(M,V,false,EFolkTint::House,0);B.Tick(Copy,V,false,EFolkTint::House,0);
            bool Equal=A.Layout.Slots==B.Layout.Slots&&A.Layout.Homes.OrderIndependentCompareEqual(B.Layout.Homes)&&A.Marks.Num()==B.Marks.Num();
            for(int S=0;Equal&&S<A.Marks.Num();S++)Equal=A.Marks[S].Id==B.Marks[S].Id&&A.Marks[S].Goal==B.Marks[S].Goal&&A.Marks[S].At==B.Marks[S].At;
            for(int J=0;Equal&&J<FFolkLaw::NearbySources;J++)Equal=A.Layout.Sources[J]==B.Layout.Sources[J];
            Same+=Equal;
            TSet<int32> Slots;
            for(const auto& H:A.Layout.Homes){Slots.Add(H.Value);}
            Shared+=A.Layout.Homes.Num()-Slots.Num();
            Households+=A.Layout.Homes.Num();
            for(int S=0;S<A.Marks.Num();S++)if(M.Villages[V].Folk[S].Alive())Missing+=!A.Household[S]||!A.Layout.Homes.Contains(A.Household[S]);
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near layout villages=%d identical=%d households=%d without_home=%d sharing_a_spot=%d"),
            M.Villages.Num(),Same,Households,Missing,Shared);
        FFolkNear V0;V0.Tick(M,0,false,EFolkTint::None,0);
        UE_LOG(LogTemp,Display,TEXT("Folk near layout village=0 living=%d households=%d slots=%d homes_m=%.1f forage_m=%.1f-%.1f sources_m=%.1f extent_m=%.1f"),
            V0.Living,V0.Layout.Homes.Num(),V0.Layout.Slots,V0.Layout.HomesM,V0.Layout.ForageInM,V0.Layout.ForageOutM,V0.Layout.SourceRingM,V0.Layout.ExtentM);
        TestTrue(TEXT("Same layout on every run for the same village"),Same==M.Villages.Num());
        TestTrue(TEXT("Every household has a home, no two share one"),Households>0&&!Missing&&!Shared);
    }
    // b. Exactly one circle per living person, none for the dead, through births and deaths.
    {
        FFolkMap M;M.Found(P,Villages,Members);
        TArray<FFolkNear> Near;Near.SetNum(M.Villages.Num());
        const int Days=2*M.DaysPerYear;
        int Births0=0,Deaths0=0;
        for(const auto& V:M.Villages){Births0+=V.Births;for(int D:V.Deaths)Deaths0+=D;}
        int Wrong=0,Checks=0;
        for(int D=1;D<=Days;D++){
            M.Advance(D);
            for(int V=0;V<M.Villages.Num();V++){
                for(int F=0;F<4;F++)Near[V].Tick(M,V,(D+F)%3==0,EFolkTint::Doing,1./30.);
                const auto& S=M.Villages[V];
                int Circles=0;
                for(int K=0;K<Near[V].Marks.Num();K++){
                    const auto& Mark=Near[V].Marks[K];
                    const bool Alive=S.Folk[K].Alive();
                    Circles+=Mark.Id!=0;
                    Wrong+=Alive!=(Mark.Id!=0)||(Alive&&Mark.Id!=S.Folk[K].Life.Id);
                }
                Wrong+=Circles!=S.Living||Near[V].Marks.Num()!=S.Folk.Num()||Near[V].Living!=S.Living;
                ++Checks;
            }
        }
        int Births=0,Deaths=0;
        for(const auto& V:M.Villages){Births+=V.Births;for(int D:V.Deaths)Deaths+=D;}
        UE_LOG(LogTemp,Display,TEXT("Folk near census days=%d village_checks=%d births=%d deaths=%d living=%d mismatches=%d"),Days,Checks,Births-Births0,Deaths-Deaths0,M.Living(),Wrong);
        TestTrue(TEXT("One circle per living person through births and deaths"),Births>Births0&&Deaths>Deaths0&&!Wrong);
    }
    // c. Places match state: foragers on foraging ground, learners beside their teacher, dependent children beside
    // the adult who feeds them, courting pairs together, everyone at home at night; and no two discs overlap.
    {
        FFolkMap M;M.Found(P,Villages,Members);M.Advance(20);
        int Foragers=0,ForageOff=0,Learners=0,LearnOff=0,Children=0,ChildOff=0,Sleepers=0,SleepOff=0,Courting=0,CourtOff=0,YoungProviders=0;
        int Touching=0,Besides=0,Overlaps=0,Pairs=0;
        double WorstLearn=0,WorstChild=0,WorstHome=0,WorstForage=0;
        const double Spill=2.*L.AdultMarkerM; // a forager may be pushed off the ground's edge by at most about one disc
        for(int D=21;D<=40;D++){
            M.Advance(D);
            for(int V=0;V<M.Villages.Num();V++){
                const auto& S=M.Villages[V];
                FFolkNear Day,Night;
                Day.Tick(M,V,false,EFolkTint::None,0);Night.Tick(M,V,true,EFolkTint::None,0);
                auto Beside=[&](const FFolkNear& N,int K,int O,double& Worst,int& Off){
                    const double Gap=FVector2D::Distance(N.Marks[K].At,N.Marks[O].At);
                    Worst=FMath::Max(Worst,Gap);Off+=Gap>L.BesideReachM+Eps;
                    ++Besides;Touching+=Gap<=N.Marks[K].Radius+N.Marks[O].Radius+L.PackGapM+1e-3;
                };
                for(int K=0;K<S.Folk.Num();K++){
                    const auto& F=S.Folk[K];
                    if(!F.Alive())continue;
                    const FVector2D At=Day.Marks[K].At;
                    const EFolkAct A=FFolkNear::Act(M,F);
                    const bool Lesson=A==EFolkAct::Learn&&FFolkNear::Paired(M,S,K,EFolkAct::Teach);
                    if(A==EFolkAct::Forage&&Day.Provider[K]<0){
                        ++Foragers;const double R=At.Size();
                        const double Out=FMath::Max(Day.Layout.ForageInM-R,R-Day.Layout.ForageOutM);
                        WorstForage=FMath::Max(WorstForage,Out);ForageOff+=Out>Spill+Eps;
                    }
                    if(Lesson){++Learners;Beside(Day,K,F.Target,WorstLearn,LearnOff);}
                    else if(Day.Provider[K]>=0&&A!=EFolkAct::Teach){
                        ++Children;Beside(Day,K,Day.Provider[K],WorstChild,ChildOff);
                        YoungProviders+=Day.Provider[Day.Provider[K]]>=0; // fed by someone who is fed in turn
                    }
                    if(A==EFolkAct::Court&&FFolkNear::Paired(M,S,K,EFolkAct::Court)&&Day.Provider[K]<0&&Day.Provider[F.Target]<0){
                        ++Courting;double W=0;Beside(Day,K,F.Target,W,CourtOff);
                    }
                    ++Sleepers;
                    const double Home=FVector2D::Distance(Night.Marks[K].At,Night.Layout.Home(Night.Household[K]));
                    WorstHome=FMath::Max(WorstHome,Home);SleepOff+=Home>L.HomeReachM+Eps;
                }
                // Discs at most touch, by day and by night.
                for(const FFolkNear* N:{&Day,&Night})for(int K=0;K<N->Marks.Num();K++)if(N->Marks[K].Id)for(int O=K+1;O<N->Marks.Num();O++)if(N->Marks[O].Id){
                    ++Pairs;Overlaps+=FVector2D::Distance(N->Marks[K].At,N->Marks[O].At)<N->Marks[K].Radius+N->Marks[O].Radius-1e-3;
                }
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near places days=20 foragers=%d off=%d worst_outside_m=%.2f learners=%d off=%d worst_m=%.2f children=%d off=%d worst_m=%.2f fed_by_a_dependent=%d courting=%d off=%d beside_touching=%d/%d night=%d off=%d worst_home_m=%.2f overlapping_pairs=%d/%d reach_m=%.0f home_reach_m=%.0f"),
            Foragers,ForageOff,WorstForage,Learners,LearnOff,WorstLearn,Children,ChildOff,WorstChild,YoungProviders,Courting,CourtOff,Touching,Besides,Sleepers,SleepOff,WorstHome,Overlaps,Pairs,L.BesideReachM,L.HomeReachM);
        TestTrue(TEXT("Foragers stand on the foraging ground"),Foragers>=200&&!ForageOff);
        TestTrue(TEXT("Learners stand beside their teacher"),Learners>=100&&!LearnOff);
        TestTrue(TEXT("Dependent children stand beside the adult who feeds them"),Children>=200&&!ChildOff);
        TestTrue(TEXT("Courting pairs stand together"),!CourtOff);
        TestTrue(TEXT("At night everyone is at home"),Sleepers>=10000&&!SleepOff);
        TestTrue(TEXT("No two discs overlap"),!Overlaps);
    }    // d. No circle moves faster than the walking speed, except when a visit starts.
    {
        FFolkMap M;M.Found(P,Villages,Members);M.Advance(10);
        const double Dt=1./30.;
        const double Limit=L.WalkMps*Dt+1e-9;
        TArray<FFolkNear> Near;Near.SetNum(8);
        double Fastest=0;
        int64 Steps=0,Moves=0;
        int MostWalking=0;
        for(int F=0;F<900;F++){
            if(F&&F%90==0)M.Advance(M.Day+1);
            const bool Night=(F/45)%2==1;
            for(int V=0;V<Near.Num();V++){
                auto& N=Near[V];
                TArray<FVector2D> Before;TArray<int32> Ids;
                for(const auto& K:N.Marks){Before.Add(K.At);Ids.Add(K.Id);}
                N.Tick(M,V,Night,EFolkTint::None,F?Dt:0.);
                if(!F)continue;
                MostWalking=FMath::Max(MostWalking,N.Walking);
                for(int K=0;K<N.Marks.Num()&&K<Before.Num();K++){
                    if(!N.Marks[K].Id||N.Marks[K].Id!=Ids[K])continue; // a new person appears, it does not move
                    const double Move=FVector2D::Distance(N.Marks[K].At,Before[K]);
                    Fastest=FMath::Max(Fastest,Move);++Steps;Moves+=Move>0;
                }
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near walking frames=900 villages=8 steps=%lld moving_steps=%lld fastest_m_per_frame=%.4f limit_m_per_frame=%.4f walk_mps=%.1f most_walking=%d"),
            Steps,Moves,Fastest,Limit,L.WalkMps,MostWalking);
        TestTrue(TEXT("No circle moves faster than the walking speed"),Moves>0&&Fastest<=Limit);
    }
    // e. Read-only: the folk map's saved bytes after 37 local days are identical with the close view
    // ticking every frame on the live path and without it.
    {
        auto& Live=*P.Folk;
        FFolkMap Control=Live;
        if(TestTrue(TEXT("Visit the first village"),P.VisitVillage(0))){
            const int Goal=Live.Day+37;
            const double LocalDay=Live.LocalDay;
            int Frames=0;
            for(int K=1;Live.Day<Goal&&K<=37*20+40;K++){
                P.SetDay(Live.Epoch+(Goal-37+K/20.)*LocalDay);
                P.AdvanceFolk(P.SystemDays);
                P.TickFolkNear(1.f/30.f);
                P.RenderFolkNear();
                ++Frames;
            }
            Control.Advance(Live.Day);
            const bool Same=Bytes(Control)==Bytes(Live);
            UE_LOG(LogTemp,Display,TEXT("Folk near read_only days=%d frames=%d circles=%d identical_bytes=%d bytes=%d"),37,Frames,P.FolkNear?P.FolkNear->Living:-1,Same,Bytes(Live).Num());
            TestTrue(TEXT("The close view leaves the folk map byte-identical"),Live.Day==Goal&&Same&&P.FolkNear.IsValid()&&P.FolkNear->Living==Live.Villages[0].Living);
            P.FolkVisit=-1;P.FolkNear.Reset();
        }
    }
    // f. CPU cost per frame of positions: a village of 250 and one of 2,000, best of three runs.
    for(const int Size:{250,2000}){
        FFolkMap M;M.Found(P,1,Size);M.Advance(20);
        double BestWalk=1e9,BestPlan=1e9;
        int Walkers=0,Living=0;
        for(int Run=0;Run<3;Run++){
            FFolkNear N;
            N.Tick(M,0,false,EFolkTint::House,0);
            // A night falls: every goal changes and the whole village walks home.
            const double P0=FPlatformTime::Seconds();
            N.Tick(M,0,true,EFolkTint::House,1./60.);
            BestPlan=FMath::Min(BestPlan,(FPlatformTime::Seconds()-P0)*1000.);
            const int Frames=120;
            const double W0=FPlatformTime::Seconds();
            int Most=0;
            for(int F=0;F<Frames;F++){N.Tick(M,0,true,EFolkTint::House,1./60.);Most=FMath::Max(Most,N.Walking);}
            BestWalk=FMath::Min(BestWalk,(FPlatformTime::Seconds()-W0)*1000./Frames);
            Walkers=Most;Living=N.Living;
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near cost living=%d walking=%d frame_ms=%.4f us_per_person=%.3f replan_ms=%.4f replan_us_per_person=%.3f"),
            Living,Walkers,BestWalk,BestWalk*1000./FMath::Max(1,Living),BestPlan,BestPlan*1000./FMath::Max(1,Living));
        TestTrue(TEXT("Cost run walked"),Walkers>0&&Living>0);
    }
    return true;
}
#endif
