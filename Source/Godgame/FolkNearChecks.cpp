#include "Folk.h"
#include "FolkWords.h"
#include "FolkNear.h"
#include "FolkView.h"
#include "FolkNames.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "Camera/CameraActor.h"
#include "SheetBrush.h"
#include "Illumination.h"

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
        double WorstLearn=0,WorstChild=0,WorstHome=0,WorstForage=0,WorstShare=0;
        int LargestHome=0;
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
                TMap<int32,int32> Size;
                for(int K=0;K<S.Folk.Num();K++)if(S.Folk[K].Alive())Size.FindOrAdd(Night.Household[K])++;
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
                    const int Household=Size.FindRef(Night.Household[K]);
                    WorstHome=FMath::Max(WorstHome,Home);SleepOff+=Home>L.HomeReach(Household)+Eps;
                    WorstShare=FMath::Max(WorstShare,Home/L.HomeReach(Household));LargestHome=FMath::Max(LargestHome,Household);
                }
                // Discs at most touch, by day and by night.
                for(const FFolkNear* N:{&Day,&Night})for(int K=0;K<N->Marks.Num();K++)if(N->Marks[K].Id)for(int O=K+1;O<N->Marks.Num();O++)if(N->Marks[O].Id){
                    ++Pairs;Overlaps+=FVector2D::Distance(N->Marks[K].At,N->Marks[O].At)<N->Marks[K].Radius+N->Marks[O].Radius-1e-3;
                }
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near places days=20 foragers=%d off=%d worst_outside_m=%.2f learners=%d off=%d worst_m=%.2f children=%d off=%d worst_m=%.2f fed_by_a_dependent=%d courting=%d off=%d beside_touching=%d/%d night=%d off=%d worst_home_m=%.2f worst_share_of_home_reach=%.2f largest_household=%d home_reach_m(1/3/10)=%.1f/%.1f/%.1f overlapping_pairs=%d/%d reach_m=%.0f"),
            Foragers,ForageOff,WorstForage,Learners,LearnOff,WorstLearn,Children,ChildOff,WorstChild,YoungProviders,Courting,CourtOff,Touching,Besides,Sleepers,SleepOff,WorstHome,WorstShare,LargestHome,L.HomeReach(1),L.HomeReach(3),L.HomeReach(10),Overlaps,Pairs,L.BesideReachM);
        TestTrue(TEXT("Foragers stand on the foraging ground"),Foragers>=200&&!ForageOff);
        TestTrue(TEXT("Learners stand beside their teacher"),Learners>=100&&!LearnOff);
        TestTrue(TEXT("Dependent children stand beside the adult who feeds them"),Children>=200&&!ChildOff);
        TestTrue(TEXT("Courting pairs stand together"),!CourtOff);
        TestTrue(TEXT("At night everyone is at home"),Sleepers>=10000&&!SleepOff);
        // A deliberately large household: in a copy of the map an adult pair is given children of other households
        // (their mother link rewritten to one of the pair) until the household holds ten; at night all ten stand within
        // HomeReach(10) of its home and no discs overlap. Done in every village, so neighbours differ.
        {
            int Cases=0,Off=0,Overlap=0;double Worst=0;
            for(int V=0;V<M.Villages.Num();V++){
                FFolkMap Big=M;
                auto& S=Big.Villages[V];
                FFolkNear Probe;Probe.Tick(Big,V,true,EFolkTint::None,0);
                int A=-1;
                for(int K=0;K<S.Folk.Num()&&A<0;K++){
                    const auto& F=S.Folk[K];
                    if(F.Alive()&&Big.Adult(F)&&S.Folk.IsValidIndex(F.Partner)&&S.Folk[F.Partner].Alive()&&S.Folk[F.Partner].Partner==K)A=K;
                }
                if(A<0)continue;
                const int32 Home=Probe.Household[A];
                int Count=0;
                for(int K=0;K<S.Folk.Num();K++)Count+=S.Folk[K].Alive()&&Probe.Household[K]==Home;
                for(int K=0;K<S.Folk.Num()&&Count<10;K++){
                    auto& F=S.Folk[K];
                    if(!F.Alive()||Big.Adult(F)||Probe.Household[K]==Home||Probe.Provider[K]<0)continue;
                    bool Feeds=false; // nobody this child feeds may be left behind in the old household
                    for(int O=0;O<S.Folk.Num();O++)Feeds|=S.Folk[O].Alive()&&Probe.Provider[O]==K;
                    if(Feeds)continue;
                    F.Mother=int16(A);F.Life.Parent=S.Folk[A].Life.Id;++Count;
                }
                FFolkNear Night;Night.Tick(Big,V,true,EFolkTint::None,0);
                int Ten=0;
                for(int K=0;K<S.Folk.Num();K++)Ten+=S.Folk[K].Alive()&&Night.Household[K]==Night.Household[A];
                if(Ten!=10)continue;
                ++Cases;
                const FVector2D Spot=Night.Layout.Home(Night.Household[A]);
                for(int K=0;K<S.Folk.Num();K++)if(S.Folk[K].Alive()&&Night.Household[K]==Night.Household[A]){
                    const double D=FVector2D::Distance(Night.Marks[K].At,Spot);
                    Worst=FMath::Max(Worst,D);Off+=D>L.HomeReach(10)+Eps;
                }
                for(int K=0;K<Night.Marks.Num();K++)if(Night.Marks[K].Id)for(int O=K+1;O<Night.Marks.Num();O++)if(Night.Marks[O].Id)
                    Overlap+=FVector2D::Distance(Night.Marks[K].At,Night.Marks[O].At)<Night.Marks[K].Radius+Night.Marks[O].Radius-1e-3;
            }
            UE_LOG(LogTemp,Display,TEXT("Folk near household_of_ten villages=%d off=%d worst_home_m=%.2f home_reach_m=%.1f overlapping_pairs=%d"),Cases,Off,Worst,L.HomeReach(10),Overlap);
            TestTrue(TEXT("A household of ten stands together at its home at night"),Cases>=4&&!Off&&!Overlap);
        }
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
            int Frames=0,Followed=0;
            P.FolkFollow=P.FolkPerson>=0;
            for(int K=1;Live.Day<Goal&&K<=37*20+40;K++){
                P.SetDay(Live.Epoch+(Goal-37+K/20.)*LocalDay);
                P.AdvanceFolk(P.SystemDays);
                // Watching one person every frame: follow, camera, discs, family, hover and the painted picture.
                if(!P.FolkFollow){P.NextPerson(1);P.FolkFollow=P.FolkPerson>=0;}
                P.TickFolkNear(1.f/30.f);
                P.RenderFolkNear();
                P.PlaceVillageCamera(1.-FMath::Exp(-2.4/30.));
                if(P.FolkNear){
                    auto& N=*P.FolkNear;
                    N.Screen(P.FolkEye(P.Altitude,P.FolkAim),N.Discs);
                    FFolkNear::Family(Live,0,P.FolkPerson,N.Kin);
                    Illumination::FBrush Brush(1.f,1<<14);
                    PaintFolkNear(Brush,1.f,FVector2D(1280,720),N,&N.Kin,FFolkNear::Pick(N.Discs,P.FolkOpenCentre()));
                }
                Followed+=P.FolkFollow;
                ++Frames;
            }
            P.FolkFollow=false;
            Control.Advance(Live.Day);
            const bool Same=Bytes(Control)==Bytes(Live);
            UE_LOG(LogTemp,Display,TEXT("Folk near read_only days=%d frames=%d following_frames=%d circles=%d identical_bytes=%d bytes=%d"),37,Frames,Followed,P.FolkNear?P.FolkNear->Living:-1,Same,Bytes(Live).Num());
            TestTrue(TEXT("The close view leaves the folk map byte-identical"),Live.Day==Goal&&Same&&P.FolkNear.IsValid()&&P.FolkNear->Living==Live.Villages[0].Living);
            P.FolkVisit=-1;P.FolkNear.Reset();
        }
    }
    // Watching one person, on the live map at 1280 x 720 in its first eight villages. Views, discs, picks, lines and
    // rings come from the functions the game draws with; the checks read the records, the ledger and the ground.
    P.FolkScreen=FIntPoint(1280,720);
    const auto& Live=*P.Folk;
    const FVector2D Open=P.FolkOpenCentre();
    const double OpenX0=Illumination::Theme.Margin/810.*720.,OpenY0=(Illumination::Theme.Margin+L.BandU+L.FitGapU)/810.*720.,OpenY1=(810.-L.DockU-L.FitGapU)/810.*720.;
    auto Visit=[&](int V){
        P.FolkVisit=V;P.FolkPerson=-1;P.FolkFollow=P.FolkSteer=false;P.FolkNear.Reset();
        P.EnterFolkClose(false);P.TickFolkNear(0);
        return P.FolkNear.IsValid()&&P.FolkNear->Ground.Radius>1&&P.FolkFitHeight>0&&P.FolkNearHeight>0;
    };
    // Where a pixel's ray meets the ground, in metres east and north of the village centre. Written here, apart from
    // the projection the view uses, so picks are judged against the ground itself.
    auto Unproject=[](const FFolkNearEye& E,const FFolkNear::FGround& G,FVector2D Px,FVector2D& At){
        const FVector D=(E.Forward*E.Focal+E.Right*(Px.X-.5*E.W)-E.Up*(Px.Y-.5*E.H)).GetSafeNormal();
        // Height above the ground at a distance along the ray, bisected to where it crosses zero.
        auto Above=[&](double T,FVector2D& A){
            const FVector P=E.Eye+D*T,U=P.GetSafeNormal();
            A=FVector2D(G.Radius*(U|G.East)/(U|G.Up),G.Radius*(U|G.North)/(U|G.Up));
            return P.Size()-(G.Radius+G.Height(A));
        };
        double Lo=0,Hi=50;
        while(Above(Hi,At)>0&&Hi<1e6)Hi*=2;
        if(Above(Hi,At)>0)return false;
        for(int I=0;I<64;I++){const double Mid=.5*(Lo+Hi);(Above(Mid,At)>0?Lo:Hi)=Mid;}
        Above(Hi,At);
        return true;
    };
    auto OnScreen=[](FVector2D C){return C.X>=0&&C.Y>=0&&C.X<1280&&C.Y<720;};
    // g. Picking. Every disc centre picks its person, or the disc drawn in front where discs touch. On a grid over the
    // open area, a point inside someone's circle on the ground (within 0.8 of its drawn radius) picks a disc that holds
    // it; a point clear of everyone (beyond 1.3 of every drawn radius) picks nobody. The fitted view and three near views.
    {
        int Views=0,Centres=0,CentreWrong=0,Inside=0,InsideWrong=0,Empty=0,EmptyWrong=0;
        double WorstBack=0;
        for(int V=0;V<8;V++){
            if(!Visit(V))continue;
            auto& Near=*P.FolkNear;
            TArray<FVector2D> Aims={P.FolkAim};
            const int N=Near.Marks.Num();
            for(int K=0;K<3;K++)for(int S=K*N/3;S<N;S++)if(Near.Marks[S].Id){Aims.Add(Near.Marks[S].At);break;}
            for(int I=0;I<Aims.Num();I++){
                const auto E=P.FolkEye(I?P.FolkNearHeight:P.FolkFitHeight,Aims[I]);
                Near.Screen(E,Near.Discs);++Views;
                const auto& D=Near.Discs;
                TArray<int32> Order;Order.Init(-1,N);
                for(int J=0;J<D.Num();J++)Order[D[J].Slot]=J;
                for(int J=0;J<D.Num();J++){
                    if(!OnScreen(D[J].C))continue;
                    ++Centres;
                    const int Hit=FFolkNear::Pick(D,D[J].C);
                    CentreWrong+=!(Hit==D[J].Slot||(Hit>=0&&Order[Hit]>J&&D[Order[Hit]].Holds(D[J].C)));
                    FVector2D G;
                    if(Unproject(E,Near.Ground,D[J].C,G))WorstBack=FMath::Max(WorstBack,FVector2D::Distance(G,Near.Marks[D[J].Slot].At));
                }
                for(double Y=OpenY0;Y<OpenY1;Y+=7)for(double X=OpenX0;X<1280-OpenX0;X+=7){
                    const FVector2D Px(X,Y);
                    FVector2D G;
                    if(!Unproject(E,Near.Ground,Px,G))continue;
                    double Best=1e9;int Who=-1;
                    for(int S=0;S<N;S++)if(Order[S]>=0){
                        const double Q=FVector2D::Distance(G,Near.Marks[S].At)/(Near.Marks[S].Radius*D[Order[S]].Floor);
                        if(Q<Best){Best=Q;Who=S;}
                    }
                    const int Hit=FFolkNear::Pick(D,Px);
                    if(Best<.8){++Inside;InsideWrong+=!(Hit==Who||(Hit>=0&&Order[Hit]>Order[Who]&&D[Order[Hit]].Holds(Px)));}
                    else if(Best>1.3){++Empty;EmptyWrong+=Hit>=0;}
                }
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near pick views=%d centres=%d wrong=%d worst_centre_to_ground_m=%.3f inside_points=%d wrong=%d empty_points=%d wrong=%d"),
            Views,Centres,CentreWrong,WorstBack,Inside,InsideWrong,Empty,EmptyWrong);
        TestTrue(TEXT("A disc centre picks its person or the disc drawn in front"),Centres>=2000&&!CentreWrong&&WorstBack<.05);
        TestTrue(TEXT("A point inside a circle picks it, empty ground picks nobody"),Inside>=10000&&Empty>=10000&&!InsideWrong&&!EmptyWrong);
    }
    // h. Family lines, house rings and the card. One loop over the kinds of link: every line drawn is a stored link between
    // two living people, and every stored link to a living person is drawn; the lines painted are all the lines whose ends
    // are in front of the camera. The rings are exactly the living house; the card's counts match the records and the ledger.
    {
        int64 Persons=0,Lines=0,Wrong=0,Missing=0,Painted=0,Paintable=0;
        int64 Kinds[FFolkNearLaw::LinkKinds]{};
        int HouseWrong=0,CardWrong=0,LargestHouse=0,MostDead=0;
        for(int V=0;V<8;V++){
            if(!Visit(V))continue;
            auto& Near=*P.FolkNear;
            const auto& S=Live.Villages[V];
            Near.Screen(P.FolkEye(P.FolkFitHeight,P.FolkAim),Near.Discs);
            TArray<int32> Order;Order.Init(-1,S.Folk.Num());
            for(int J=0;J<Near.Discs.Num();J++)Order[Near.Discs[J].Slot]=J;
            for(int A=0;A<S.Folk.Num();A++){
                const auto& F=S.Folk[A];
                if(!F.Alive())continue;
                ++Persons;
                FFolkFamily Fam;FFolkNear::Family(Live,V,A,Fam);
                TSet<int32> Drawn;
                for(const auto& Line:Fam.Lines){
                    ++Lines;++Kinds[int(Line.Kind)];
                    Drawn.Add(Line.To*16+int(Line.Kind));
                    Wrong+=!S.Folk.IsValidIndex(Line.To)||!S.Folk[Line.To].Alive()||!FFolkNear::Stored(Live,S,Line.Kind,A,Line.To);
                }
                Wrong+=Drawn.Num()!=Fam.Lines.Num();
                for(int K=0;K<FFolkNearLaw::LinkKinds;K++)for(int B=0;B<S.Folk.Num();B++)
                    Missing+=FFolkNear::Stored(Live,S,EFolkLink(K),A,B)&&!Drawn.Contains(B*16+K);
                if(A%5==0){
                    Illumination::FBrush Brush(1.f,1<<14);
                    Painted+=PaintFolkNear(Brush,1.f,FVector2D(1280,720),Near,&Fam,INDEX_NONE);
                    for(const auto& Line:Fam.Lines)Paintable+=Order[A]>=0&&Order[Line.To]>=0;
                }
                TArray<int32> House;
                int Kids=0,Parents=0,Dead=0;
                for(int B=0;B<S.Folk.Num();B++){
                    const auto& O=S.Folk[B];
                    if(!O.Alive())continue;
                    if(O.House==F.House)House.Add(B);
                    Kids+=B!=A&&(O.Life.Parent==F.Life.Id||O.Father==F.Life.Id);
                    Parents+=(F.Life.Parent&&O.Life.Id==F.Life.Parent)+(F.Father&&O.Life.Id==F.Father);
                }
                for(const auto& D:S.Dead)Dead+=D.House==F.House;
                HouseWrong+=House!=Fam.Members;
                CardWrong+=Kids!=Fam.Children||Parents!=Fam.Parents||House.Num()!=Fam.Members.Num()||Dead!=Fam.LineDead;
                LargestHouse=FMath::Max(LargestHouse,House.Num());MostDead=FMath::Max(MostDead,Dead);
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near family people=%lld lines=%lld wrong=%lld missing=%lld partner=%lld mother=%lld father=%lld child=%lld keeper=%lld kept=%lld with=%lld asked=%lld painted=%lld/%lld house_wrong=%d card_wrong=%d largest_house=%d most_dead_in_line=%d"),
            Persons,Lines,Wrong,Missing,Kinds[0],Kinds[1],Kinds[2],Kinds[3],Kinds[4],Kinds[5],Kinds[6],Kinds[7],Painted,Paintable,HouseWrong,CardWrong,LargestHouse,MostDead);
        TestTrue(TEXT("Every line drawn is a stored link, every stored link is drawn"),Persons>=1000&&Lines>0&&!Wrong&&!Missing&&
            Kinds[int(EFolkLink::Partner)]&&Kinds[int(EFolkLink::Mother)]&&Kinds[int(EFolkLink::Father)]&&Kinds[int(EFolkLink::Child)]&&Kinds[int(EFolkLink::With)]);
        TestTrue(TEXT("Every line with both ends in view is painted"),Paintable>0&&Painted==Paintable);
        TestTrue(TEXT("House rings match House exactly; the card's counts match the records and the ledger"),!HouseWrong&&!CardWrong);
    }
    // i. Follow. In the first village, after a day turn, the person with a living partner and child who has the longest walk
    // is followed through that walk and a second day turn. The camera is the settled close-view camera at the height and aim
    // the game steps to (it stands on its aim while following); once settled the person stays near the open area's centre.
    {
        const double Day0=P.SystemDays;
        ON_SCOPE_EXIT{P.SetDay(Day0);}; // the clock back where it was, so the cost villages below are founded as before
        if(TestTrue(TEXT("Visit for follow"),Visit(0))){
            P.TickFolkNear(1.f/30.f);
            P.SetDay(P.SystemDays+Live.LocalDay);P.AdvanceFolk(P.SystemDays);
            for(int F=0;F<60;F++){P.TickFolkNear(1.f/30.f);if(P.FolkNear->Rebuilt)break;} // the day's replan, spread over frames
            const auto& S=Live.Villages[0];
            int Who=-1;double Longest=-1;
            for(int A=0;A<S.Folk.Num();A++){
                if(!S.Folk[A].Alive()||!P.FolkNear->Marks[A].Id)continue;
                bool Partner=false,Child=false;
                for(int B=0;B<S.Folk.Num();B++){Partner|=FFolkNear::Stored(Live,S,EFolkLink::Partner,A,B);Child|=FFolkNear::Stored(Live,S,EFolkLink::Child,A,B);}
                const double Walk=FVector2D::Distance(P.FolkNear->Marks[A].At,P.FolkNear->Marks[A].Goal);
                if(Partner&&Child&&Walk>Longest){Longest=Walk;Who=A;}
            }
            P.FolkPerson=Who;P.FolkJournal=true;P.FolkFollow=Who>=0;P.Requested=P.FolkNearHeight;
            const double Dt=1./30.,Settle=2.;
            double Worst=0,WorstEarly=0,Walked=0;
            int Frames=0,Walking=0,Turns=0;
            FVector2D Last=Who>=0?P.FolkNear->Marks[Who].At:FVector2D::ZeroVector;
            for(int F=0;F<900&&P.FolkFollow;F++,Frames++){
                if(F==450){P.SetDay(P.SystemDays+Live.LocalDay);P.AdvanceFolk(P.SystemDays);++Turns;}
                P.TickFolkNear(float(Dt));
                P.PlaceVillageCamera(1.-FMath::Exp(-Dt*2.4));
                const auto& K=P.FolkNear->Marks[Who];
                Walking+=K.At!=K.Goal;Walked+=FVector2D::Distance(K.At,Last);Last=K.At;
                const auto E=P.FolkEye(P.Altitude,P.FolkAim);
                FVector2D C;double Depth;
                const double Off=E.Project(P.FolkNear->Ground.Point(K.At,0),C,Depth)?FVector2D::Distance(C,Open):1e9;
                (F*Dt>=Settle?Worst:WorstEarly)=FMath::Max(F*Dt>=Settle?Worst:WorstEarly,Off);
            }
            // The settled game camera is this camera: one Refresh builds the real one from the same state.
            P.Refresh();
            const auto E=P.FolkEye(P.Altitude,P.FolkAim);
            const double EyeGap=FVector::Distance(E.Eye,P.EyeMetres),Facing=E.Forward|P.Camera->GetActorQuat().GetForwardVector();
            UE_LOG(LogTemp,Display,TEXT("Folk near follow person=%d frames=%d day_turns=%d walking_frames=%d walked_m=%.1f height_m=%.0f worst_px_after_%.0fs=%.2f worst_px_settling=%.1f slack_px=%.0f camera_model_eye_gap_m=%.4f camera_model_facing=%.7f"),
                Who,Frames,Turns+1,Walking,Walked,P.Altitude,Settle,Worst,WorstEarly,L.FollowSlackPx,EyeGap,Facing);
            TestTrue(TEXT("The followed person stays near the centre of the open area"),Who>=0&&Frames==900&&Walking>=60&&Worst<=L.FollowSlackPx);
            TestTrue(TEXT("The camera model is the game camera"),EyeGap<.01&&Facing>.999999);
            P.FolkFollow=false;
        }
    }
    // j. Zoom. In the fitted view every adult disc on screen is drawn at least AdultFloorPx wide; in the near view every adult
    // disc in the open area is at least 28 pixels wide without the floor's help.
    {
        double FitDrawn=1e9,FitNatural=1e9,Near=1e9,FitHigh=0,NearHigh=0;
        TArray<double> Natural;
        int Adults=0,NearAdults=0,Floored=0;
        for(int V=0;V<8;V++){
            if(!Visit(V))continue;
            auto& N=*P.FolkNear;
            const auto& S=Live.Villages[V];
            FitHigh=FMath::Max(FitHigh,P.FolkFitHeight);NearHigh=FMath::Max(NearHigh,P.FolkNearHeight);
            N.Screen(P.FolkEye(P.FolkFitHeight,P.FolkAim),N.Discs);
            for(const auto& D:N.Discs)if(OnScreen(D.C)&&Live.Adult(S.Folk[D.Slot])){
                ++Adults;Floored+=D.Floor>1;
                FitDrawn=FMath::Min(FitDrawn,D.WidthPx());FitNatural=FMath::Min(FitNatural,D.WidthPx()/D.Floor);Natural.Add(D.WidthPx()/D.Floor);
            }
            N.Screen(P.FolkEye(P.FolkNearHeight,P.FolkAim),N.Discs);
            for(const auto& D:N.Discs)if(D.C.X>=OpenX0&&D.C.X<=1280-OpenX0&&D.C.Y>=OpenY0&&D.C.Y<=OpenY1&&Live.Adult(S.Folk[D.Slot])){
                ++NearAdults;Near=FMath::Min(Near,D.WidthPx()/D.Floor);
            }
        }
        Natural.Sort();
        UE_LOG(LogTemp,Display,TEXT("Folk near zoom fitted_adults=%d floored=%d drawn_min_px=%.2f natural_min_px=%.2f natural_median_px=%.2f floor_px=%.0f near_adults=%d near_min_px=%.2f near_floor_px=28 highest_fit_m=%.0f highest_near_m=%.0f"),
            Adults,Floored,FitDrawn,FitNatural,Natural.Num()?Natural[Natural.Num()/2]:0.,L.AdultFloorPx,NearAdults,Near,FitHigh,NearHigh);
        TestTrue(TEXT("Fitted view: adults at least the floor wide"),Adults>=1000&&FitDrawn>=L.AdultFloorPx-1e-3);
        TestTrue(TEXT("Near view: adults at least 28 pixels wide"),NearAdults>=100&&Near>=28);
    }
    // k. Regard lines. For everyone in the first eight villages: the lines are exactly the stored ties between two living people
    // in either direction (held by the person, or held toward them), each with the regard the simulation reads (base plus
    // stored, so sign and strength), found here by a second walk over the tie list. The card's warm and cold counts, standing,
    // rank and god match the records; the regard lines painted are all those with both ends in view.
    {
        int64 Persons=0,Held=0,Toward=0,Wrong=0,Missing=0,CardWrong=0,Painted=0,Paintable=0,Believers=0,Warmest=0,Coldest=0;
        double MostMs=0,SumMs=0;
        const auto& X=Live.Catalogue().Ties;
        for(int V=0;V<8;V++){
            if(!Visit(V))continue;
            auto& Near=*P.FolkNear;
            const auto& S=Live.Villages[V];
            Near.Screen(P.FolkEye(P.FolkFitHeight,P.FolkAim),Near.Discs);
            TArray<int32> Order;Order.Init(-1,S.Folk.Num());
            for(int J=0;J<Near.Discs.Num();J++)Order[Near.Discs[J].Slot]=J;
            TMap<int32,int> SlotOf;
            for(int B=0;B<S.Folk.Num();B++)if(S.Folk[B].Alive())SlotOf.Add(S.Folk[B].Life.Id,B);
            for(int A=0;A<S.Folk.Num();A++){
                const auto& F=S.Folk[A];
                if(!F.Alive())continue;
                ++Persons;
                FFolkWeb W;FFolkNear::Webs(Live,V,A,W);
                MostMs=FMath::Max(MostMs,W.Ms);SumMs+=W.Ms;
                // What should be drawn: (slot, direction) -> regard.
                TMap<int64,int> Want;
                int Warm=0,Cold=0,God=0,Belief=0;
                const int32 Me=F.Life.Id,Mine=TieTarget(ETieTarget::Person,Me);
                for(int T=0;T<S.Ties.Num();T++){
                    const auto& Tie=S.Ties[T];
                    if(Tie.Who==Me&&TieKind(Tie.Target)==ETieTarget::God){
                        const int R=Live.Regard(S,F,Tie.Target);
                        if(R>=X.Believe&&(!God||R>Belief)){God=TieId(Tie.Target);Belief=R;}
                    }
                    const bool Out=Tie.Who==Me&&TieKind(Tie.Target)==ETieTarget::Person,In=Tie.Target==Mine;
                    if(!Out&&!In)continue;
                    const int* Other=SlotOf.Find(Out?TieId(Tie.Target):Tie.Who);
                    if(!Other||*Other==A)continue;
                    const int R=Out?Live.Regard(S,F,Tie.Target,*Other):Live.Regard(S,S.Folk[*Other],Mine,A);
                    Want.Add(int64(*Other)*2+In,R);
                    if(In){Warm+=R>0;Cold+=R<0;}
                }
                for(const auto& Line:W.Lines){
                    (Line.Theirs?Toward:Held)++;
                    const int* R=Want.Find(int64(Line.To)*2+Line.Theirs);
                    Wrong+=!R||*R!=Line.Regard||!S.Folk[Line.To].Alive();
                    Warmest=FMath::Max<int64>(Warmest,Line.Regard);Coldest=FMath::Min<int64>(Coldest,Line.Regard);
                }
                Missing+=FMath::Max(0,Want.Num()-W.Lines.Num());
                int Rank=1;
                for(const auto& O:S.Folk)Rank+=O.Alive()&&O.Standing>F.Standing;
                CardWrong+=W.Warm!=Warm||W.Cold!=Cold||W.Standing!=F.Standing||W.Rank!=Rank||W.Count!=S.Living||W.God!=God;
                Believers+=God!=0;
                if(A%5==0){
                    Illumination::FBrush Brush(1.f,1<<14);
                    FFolkNearPainted Out;
                    PaintFolkNear(Brush,1.f,FVector2D(1280,720),Near,nullptr,INDEX_NONE,EFolkLines::Regard,&W,&Out);
                    Painted+=Out.Regard;
                    for(const auto& Line:W.Lines)Paintable+=Order[A]>=0&&Order[Line.To]>=0;
                    Wrong+=Out.Family!=0;
                }
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near regard people=%lld held_lines=%lld toward_lines=%lld wrong=%lld missing=%lld card_wrong=%lld believers=%lld strongest=%lld coldest=%lld painted=%lld/%lld web_ms_worst=%.4f web_ms_mean=%.4f"),
            Persons,Held,Toward,Wrong,Missing,CardWrong,Believers,Warmest,Coldest,Painted,Paintable,MostMs,SumMs/FMath::Max<int64>(1,Persons));
        TestTrue(TEXT("Every regard line is a stored tie with the regard the simulation reads, both directions, none missing"),
            Persons>=1000&&Held>0&&Toward>0&&!Wrong&&!Missing&&Coldest<0&&Warmest>0);
        // A god's acts move regard toward that god; after a few, the card's god is the one the person's stored god ties put
        // at or above the ties file's Believe (the highest), checked for everyone in the village.
        int64 GodPeople=0,GodWrong=0,GodBelievers=0;
        {
            FFolkMap G=Live;
            for(int K=0;K<6;K++)G.Give(0,K%FMath::Max(1,G.Catalogue().Acts.Num()),1+K%2);
            const auto& S=G.Villages[0];
            for(int A=0;A<S.Folk.Num();A++){
                if(!S.Folk[A].Alive())continue;
                ++GodPeople;
                FFolkWeb W;FFolkNear::Webs(G,0,A,W);
                int God=0,Belief=0;
                for(const auto& Tie:S.Ties)if(Tie.Who==S.Folk[A].Life.Id&&TieKind(Tie.Target)==ETieTarget::God){
                    const int R=G.Regard(S,S.Folk[A],Tie.Target);
                    if(R>=X.Believe&&(!God||R>Belief)){God=TieId(Tie.Target);Belief=R;}
                }
                GodWrong+=W.God!=God;GodBelievers+=God!=0;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near believers after six god acts people=%lld believers=%lld wrong=%lld"),GodPeople,GodBelievers,GodWrong);
        TestTrue(TEXT("The card's warm, cold, standing, rank and god match the records"),!CardWrong&&!GodWrong);
        TestTrue(TEXT("Every regard line with both ends in view is painted"),Paintable>0&&Painted==Paintable);
    }
    // l. Colour modes. Standing: each circle's value is the person's standing and its colour step holds it; the pips are the
    // village's leaders list, every one in view painted. Regard: each value is the regard the simulation reads toward the
    // selected person; the close and resent marks are exactly the circles in view at or past the ties file's words.
    {
        int64 Values=0,Wrong=0,BandWrong=0,LeaderWrong=0,PipWrong=0,ExtremeWrong=0,Leaders=0,Pips=0,Extremes=0;
        int Steps[FFolkNearLaw::ScaleStops]{},RegardSteps[FFolkNearLaw::ScaleStops]{};
        for(int V=0;V<8;V++){
            if(!Visit(V))continue;
            auto& Near=*P.FolkNear;
            const auto& S=Live.Villages[V];
            Near.Screen(P.FolkEye(P.FolkFitHeight,P.FolkAim),Near.Discs);
            // The painter's own test of a disc in view.
            auto InView=[&](const FFolkNearDisc& D){
                const double Rx=FMath::Abs(D.A.X)+FMath::Abs(D.B.X)+8,Ry=FMath::Abs(D.A.Y)+FMath::Abs(D.B.Y)+8;
                return D.C.X+Rx>=0&&D.C.X-Rx<=1280&&D.C.Y+Ry>=0&&D.C.Y-Ry<=720;
            };
            int Who=-1,Most=-1;
            for(int A=0;A<S.Folk.Num();A++)if(S.Folk[A].Alive()&&S.Folk[A].Standing>Most){Most=S.Folk[A].Standing;Who=A;}
            for(int Mode=0;Mode<2;Mode++){
                const EFolkTint Tint=Mode?EFolkTint::Regard:EFolkTint::Standing;
                Near.Tick(Live,V,false,Tint,0);
                Near.Shade(Live,Tint,Who);
                const int32 Toward=TieTarget(ETieTarget::Person,S.Folk[Who].Life.Id);
                int ExpectPips=0,ExpectExtremes=0;
                for(int A=0;A<S.Folk.Num();A++){
                    if(!S.Folk[A].Alive())continue;
                    ++Values;
                    const int Want=Mode?(A==Who?0:Live.Regard(S,S.Folk[A],Toward,Who)):S.Folk[A].Standing;
                    Wrong+=Near.Value[A]!=Want;
                    const int B=Near.Band(Near.Value[A]);
                    BandWrong+=B<0||B>=FFolkNearLaw::ScaleStops||Near.Value[A]<Near.Edge(B)||Near.Value[A]>=Near.Edge(B+1);
                    ++(Mode?RegardSteps:Steps)[FMath::Clamp(B,0,FFolkNearLaw::ScaleStops-1)];
                }
                for(const auto& D:Near.Discs)if(InView(D)){
                    if(!Mode)ExpectPips+=S.Leaders.Contains(int16(D.Slot));
                    else if(D.Slot!=Who)ExpectExtremes+=Near.Value[D.Slot]>=Near.CloseAt||Near.Value[D.Slot]<=Near.ResentAt;
                }
                Illumination::FBrush Brush(1.f,1<<15);
                FFolkNearPainted Out;
                PaintFolkNear(Brush,1.f,FVector2D(1280,720),Near,nullptr,INDEX_NONE,EFolkLines::Family,nullptr,&Out);
                if(!Mode){
                    LeaderWrong+=Near.Leading!=S.Leaders;
                    // The leaders are the most regarded: none stands below anyone left out.
                    int Least=MAX_int32,Rest=MIN_int32;
                    for(int A=0;A<S.Folk.Num();A++)if(S.Folk[A].Alive()){
                        const int St=S.Folk[A].Standing;
                        if(S.Leaders.Contains(int16(A)))Least=FMath::Min(Least,St);else Rest=FMath::Max(Rest,St);
                    }
                    LeaderWrong+=!S.Leaders.IsEmpty()&&Least<Rest;
                    PipWrong+=Out.Pips!=ExpectPips;Pips+=Out.Pips;Leaders+=S.Leaders.Num();
                }else{ExtremeWrong+=Out.Extremes!=ExpectExtremes;Extremes+=Out.Extremes;}
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near colour values=%lld wrong=%lld band_wrong=%lld standing_steps=%d/%d/%d/%d/%d regard_steps=%d/%d/%d/%d/%d leaders=%lld leader_wrong=%lld pips=%lld pip_wrong=%lld close_resent_marks=%lld wrong=%lld"),
            Values,Wrong,BandWrong,Steps[0],Steps[1],Steps[2],Steps[3],Steps[4],RegardSteps[0],RegardSteps[1],RegardSteps[2],RegardSteps[3],RegardSteps[4],Leaders,LeaderWrong,Pips,PipWrong,Extremes,ExtremeWrong);
        TestTrue(TEXT("Circle values equal standing and regard; each colour step holds its values"),Values>=2000&&!Wrong&&!BandWrong);
        TestTrue(TEXT("The most-regarded pips are the village's leaders list"),Leaders>0&&!LeaderWrong&&!PipWrong&&Pips>0);
        TestTrue(TEXT("Close and resent marks are exactly the circles at or past the words"),!ExtremeWrong);
    }
    // m. Things happening, from every event of each latest day turn. Several villages each watched for many days by a view
    // of their own; the simulation's every event is caught as it is noted (the Told hook). Every event is accounted for
    // exactly once: it left the queue as a mark, out of view, or naming nobody, or was dropped (counted) when the next day's
    // events landed, or is still waiting at the end. Nothing invented, nothing lost silently; marks leave in the stated order.
    {
        FFolkMap M=Live;
        constexpr int Most=4;
        const int Watched=FMath::Min(Most,M.Villages.Num());
        TArray<FFolkEvent> Pending[Most];
        M.Told=[&](const FSettlement& S,const FFolkEvent& E){for(int V=0;V<Watched;V++)if(&S==&M.Villages[V])Pending[V].Add(E);};
        TArray<FFolkNear> Views;Views.SetNum(Watched);
        // The watched area: within this many metres of the village centre (about half the people), so some events are off it.
        const double Reach=60;
        auto Seen=[&](FVector2D At){return At.Size()<=Reach;};
        auto Key=[](const FFolkEvent& E){return FString::Printf(TEXT("%d/%d/%d/%d/%d/%.4f"),E.Day,E.Who,E.Whom,int(E.Kind),int(E.Detail),E.Amount);};
        TMap<FString,int> Owed[Most]; // events noted and not yet accounted for, by village
        int64 Noted=0,DayListWrong=0,Invented=0,Outcomes[4]{},OrderWrong=0,ShownOffView=0,OverCap=0,Strays=0,Busiest=0,Waiting=0,Lost=0;
        int64 Kinds[FFolkNearLaw::EventKinds+1]{};
        TArray<int> PerDay;
        auto Rank=[](EFolkEvent Kind){for(int K=0;K<FFolkNearLaw::EventKinds;K++)if(FolkNearLaw.HappeningOrder[K]==Kind)return K;return int(FFolkNearLaw::EventKinds);};
        for(int V=0;V<Watched;V++){Views[V].Tick(M,V,false,EFolkTint::House,0);Views[V].Listen(M,V,Seen);Pending[V].Reset();}
        const int Days=40,FramesPerDay=150;
        for(int D=0;D<Days;D++){
            M.Advance(M.Day+1);
            for(int V=0;V<Watched;V++){
                auto& N=Views[V];
                const auto Day=M.Villages[V].LatestDayEvents();
                // The day list holds exactly what was noted today.
                if(Pending[V].Num()){
                    DayListWrong+=Day.Num()!=Pending[V].Num();
                    for(int K=0;K<Day.Num()&&K<Pending[V].Num();K++)DayListWrong+=Key(Day[K])!=Key(Pending[V][K]);
                }
                PerDay.Add(Pending[V].Num());Busiest=FMath::Max<int64>(Busiest,Pending[V].Num());
                for(const auto& E:Pending[V]){Owed[V].FindOrAdd(Key(E))++;++Noted;}
                Pending[V].Reset();
                int LastRank=-1;
                for(int F=0;F<FramesPerDay;F++){
                    N.Tick(M,V,false,EFolkTint::House,1./30.);
                    N.Listen(M,V,Seen);
                    for(const auto& H:N.LastHeard){
                        int* O=Owed[V].Find(Key(H.E));
                        if(!O||*O<=0){++Invented;continue;}
                        if(--*O==0)Owed[V].Remove(Key(H.E));
                        ++Outcomes[int(H.Outcome)];
                        if(H.Outcome!=FFolkNear::EHeard::Dropped){
                            const int R=Rank(H.E.Kind);
                            OrderWrong+=R<LastRank;LastRank=R;
                        }
                        if(H.Outcome==FFolkNear::EHeard::Shown)++Kinds[Rank(H.E.Kind)];
                    }
                    for(const auto& H:N.Happenings){
                        Strays+=H.Born>N.Clock||N.Clock-H.Born>=FolkNearLaw.HappeningSeconds;
                        if(H.Born==N.Clock)for(int I=0;I<FMath::Max(1,H.Count);I++)ShownOffView+=!Seen(H.At[I]);
                    }
                    OverCap+=N.Happenings.Num()>FolkNearLaw.HappeningsShown;
                }
            }
        }
        for(int V=0;V<Watched;V++){
            for(const auto& H:Views[V].Queue){
                int* O=Owed[V].Find(Key(H.E));
                if(!O||*O<=0){++Invented;continue;}
                if(--*O==0)Owed[V].Remove(Key(H.E));
                ++Waiting;
            }
            for(const auto& O:Owed[V])Lost+=O.Value;
        }
        PerDay.Sort();
        const int64 Accounted=Outcomes[0]+Outcomes[1]+Outcomes[2]+Outcomes[3]+Waiting;
        UE_LOG(LogTemp,Display,TEXT("Folk near happenings villages=%d days=%d noted=%lld accounted=%lld shown=%lld out_of_view=%lld nobody=%lld dropped_waiting=%lld still_waiting=%lld invented=%lld lost=%lld day_list_wrong=%lld order_wrong=%lld shown_off_view=%lld over_cap_frames=%lld stray_marks=%lld events_per_village_day median=%d max=%lld"),
            Watched,Days,Noted,Accounted,Outcomes[0],Outcomes[1],Outcomes[2],Outcomes[3],Waiting,Invented,Lost,DayListWrong,OrderWrong,ShownOffView,OverCap,Strays,PerDay.Num()?PerDay[PerDay.Num()/2]:0,Busiest);
        FString KindLine;
        for(int K=0;K<FFolkNearLaw::EventKinds;K++)if(Kinds[K])KindLine+=FString::Printf(TEXT(" %d=%lld"),int(FolkNearLaw.HappeningOrder[K]),Kinds[K]);
        UE_LOG(LogTemp,Display,TEXT("Folk near happenings marked by kind (EFolkEvent number=marks):%s"),*KindLine);
        TestTrue(TEXT("The latest day's list holds exactly the events noted that day"),Noted>0&&!DayListWrong);
        TestTrue(TEXT("Every event of every latest day is accounted for exactly once: shown, out of view, naming nobody, dropped and counted, or waiting"),
            Accounted==Noted&&!Invented&&!Lost&&Outcomes[0]>0&&Outcomes[3]>0);
        TestTrue(TEXT("Marks leave in the stated order, only for people in view, at most the cap at once, each for its stated time"),!OrderWrong&&!ShownOffView&&!OverCap&&!Strays);
    }    // n. Watching time pass. The same three local days at the slowest and the fastest clock rate (the last slow rate; the
    // budgeted rates past it are proved in u) give identical saved bytes,
    // equal to the map advanced with no view at all. The fast run has everything on every frame: follow, family and regard
    // lines, colour by regard, event marks.
    {
        const double Day0=P.SystemDays;
        const bool Paused=P.ClockPaused,WasFlying=P.Flying;
        const uint8 Rate0=P.FolkRate,Tint0=P.FolkTint,Lines0=P.FolkLines;
        const FFolkMap Start=*P.Folk;
        // The live map itself is run twice from the same state: the clock drives it through the game's own path (AdvanceFolk).
        ON_SCOPE_EXIT{*P.Folk=Start;P.SetDay(Day0);P.ClockPaused=Paused;P.Flying=WasFlying;P.FolkRate=Rate0;P.FolkTint=Tint0;P.FolkLines=Lines0;P.FolkVisit=-1;P.FolkNear.Reset();P.FolkFollow=false;};
        const int Goal=Start.Day+3;
        TArray<uint8> Result[2];
        int Frames[2]{};
        int64 Marks=0,Lines=0,Heard=0,Recalled=0,MemoryLines=0,StoryBuilds=0;
        P.ClockPaused=false;P.Flying=false; // the clock runs as in a visit (VisitVillage ends any flight)
        for(int Run=0;Run<2;Run++){
            P.SetDay(Day0);
            *P.Folk=Start;
            P.FolkRate=uint8(Run?FFolkNearLaw::SlowRates-1:0);
            const bool Watch=Run==1;
            if(Watch&&Visit(0)){P.FolkTint=uint8(EFolkTint::Regard);P.FolkLines=uint8(EFolkLines::Both);P.NextPerson(1);P.FolkFollow=P.FolkPerson>=0;P.Requested=P.FolkNearHeight;}
            for(int F=0;P.Folk->Day<Goal&&F<20000;F++){
                P.TickVillageDay(.1f);
                P.AdvanceFolk(P.SystemDays);
                if(Watch&&P.FolkNear){
                    if(!P.FolkFollow){P.NextPerson(1);P.FolkFollow=P.FolkPerson>=0;}
                    // Every other frame the mind: colour by mood, memory lines, the card read.
                    const bool Minded=F%2==1;
                    P.FolkTint=uint8(Minded?EFolkTint::Mood:EFolkTint::Regard);P.FolkLines=uint8(Minded?EFolkLines::Memory:EFolkLines::Both);
                    P.TickFolkNear(.1f);P.RenderFolkNear();P.PlaceVillageCamera(1.);
                    auto& N=*P.FolkNear;
                    const auto E=P.FolkEye(P.Altitude,P.FolkAim);
                    N.Screen(E,N.Discs);N.Eye=E;N.Eyed=true;
                    FFolkNear::Family(*P.Folk,0,P.FolkPerson,N.Kin);FFolkNear::Webs(*P.Folk,0,P.FolkPerson,N.Web);
                    if(Minded){FFolkNear::Recalls(*P.Folk,0,P.FolkPerson,N.Recall);N.Shade(*P.Folk,EFolkTint::Mood,P.FolkPerson);Recalled+=N.Recall.Felt.Num();}
                    // Stories, built as the panel builds them (headline and log run inside TickFolkNear every frame).
                    if(N.Stories.Day!=P.Folk->Day){FFolkNear::Story(*P.Folk,0,N.Household,N.Stories);StoryBuilds++;}
                    Illumination::FBrush Brush(1.f,1<<15);
                    FFolkNearPainted Out;
                    PaintFolkNear(Brush,1.f,FVector2D(1280,720),N,&N.Kin,FFolkNear::Pick(N.Discs,Open),Minded?EFolkLines::Memory:EFolkLines::Both,&N.Web,&Out);
                    Marks+=PaintHappenings(Brush,1.f,N,E);Lines+=Out.Lines;Heard+=N.Arrived.Num();MemoryLines+=Out.Memory;
                }
                ++Frames[Run];
            }
            Result[Run]=Bytes(*P.Folk);
            UE_LOG(LogTemp,Display,TEXT("Folk near rates run=%d start_system_day=%.4f end_system_day=%.4f map_day=%d goal=%d paused=%d flying=%d active_world=%d in_system=%d time_rate=%d annual=%d"),
                Run,Day0,P.SystemDays,P.Folk->Day,Goal,P.ClockPaused,P.Flying,P.ActiveWorld,P.InSystem,int(P.TimeRate),P.AnnualView);
            if(Run==0)TestTrue(TEXT("Slow run reached the goal day"),P.Folk->Day==Goal);
            else TestTrue(TEXT("Fast run reached the goal day"),P.Folk->Day==Goal);
            P.FolkVisit=-1;P.FolkNear.Reset();P.FolkFollow=false;
        }
        FFolkMap Control=Start;Control.Advance(Goal);
        const bool Same=Result[0]==Result[1]&&Result[0]==Bytes(Control);
        UE_LOG(LogTemp,Display,TEXT("Folk near rates days=3 slowest=x%d frames=%d fastest=x%d frames=%d fast_run: lines_painted=%lld memory_lines_painted=%lld memories_read=%lld story_builds=%lld marks_painted=%lld events_heard=%lld identical_bytes=%d bytes=%d"),
            FolkNearLaw.DayRates[0],Frames[0],FolkNearLaw.DayRates[FFolkNearLaw::SlowRates-1],Frames[1],Lines,MemoryLines,Recalled,StoryBuilds,Marks,Heard,Same,Result[0].Num());
        TestTrue(TEXT("Same days at the slowest and fastest rate, with everything on, give identical saved bytes"),Same&&Frames[1]>0&&Frames[1]*8<Frames[0]&&Lines>0&&Heard>0);
    }
    // o. Houses. A village a few weeks old has shallow houses, so two villages are aged HouseYears local years headless and
    // every living person's house is drawn as the game draws it, then checked against an independent walk of the records,
    // the ledger and the tie list.
    {
        constexpr int HouseYears=80;   // local years the two villages live before the houses are read
        constexpr int ClickTrees=12;   // trees, deepest first, whose every node is clicked through the game's click path
        const int Year=P.Folk->DaysPerYear;
        FFolkMap Aged;Aged.Found(P,2,Members);
        const double A0=FPlatformTime::Seconds();
        Aged.Advance(HouseYears*Year);
        const double AgeSeconds=FPlatformTime::Seconds()-A0;
        const auto& X=Aged.Catalogue().Ties;
        // a. The tree against the records and the ledger; b. the card against the simulation and the tie list.
        int Trees=0,WrongMember=0,Missing=0,Twice=0,WrongJoin=0,MissingJoin=0,WrongPartner=0,MissingPartner=0,WrongOutside=0,WrongGen=0,DescentWrong=0;
        int CardWrong=0,RankWrong=0,TieWrong=0,HeirWrong=0,HeirsNamed=0,TopWrong=0,OrderWrong=0;
        int Deepest=0,Largest=0,LargestDead=0,HiddenMost=0,Ledger=0,Partners=0,Outsiders=0;
        struct FDeep{int Village,Slot,Gens,Members;};
        TArray<FDeep> Deep;
        double TreeMs=0;
        for(int Vi=0;Vi<Aged.Villages.Num();Vi++){
            const auto& V=Aged.Villages[Vi];
            Ledger+=V.Dead.Num();
            // The houses list: an independent ranking by the simulation's house standing.
            TArray<FFolkHouseRow> Ranked;FFolkNear::RankHouses(Aged,V,Ranked);
            {
                TMap<int32,int> Living;TMap<int32,int16> Top;
                for(int S=0;S<V.Folk.Num();S++){
                    const auto& F=V.Folk[S];
                    if(!F.Alive())continue;
                    Living.FindOrAdd(F.House)++;
                    int16& T=Top.FindOrAdd(F.House,int16(S));
                    if(F.Standing>V.Folk[T].Standing)T=int16(S);
                }
                TArray<int32> Order;Living.GenerateKeyArray(Order);
                Order.Sort([&](int32 A,int32 B){const int64 Sa=Aged.HouseStanding(V,A),Sb=Aged.HouseStanding(V,B);
                    return Sa!=Sb?Sa>Sb:Living[A]!=Living[B]?Living[A]>Living[B]:A<B;});
                OrderWrong+=Order.Num()!=Ranked.Num();
                for(int K=0;K<Ranked.Num()&&K<Order.Num();K++){
                    OrderWrong+=Ranked[K].House!=Order[K]||Ranked[K].Standing!=Aged.HouseStanding(V,Order[K])||Ranked[K].Living!=Living[Order[K]];
                    TopWrong+=Ranked[K].Top!=Top[Order[K]];
                }
            }
            for(int Slot=0;Slot<V.Folk.Num();Slot++){
                if(!V.Folk[Slot].Alive())continue;
                FFolkTree T;FFolkNear::Trees(Aged,Vi,Slot,T);
                TreeMs=FMath::Max(TreeMs,T.Ms);
                ++Trees;
                const int32 H=V.Folk[Slot].House;
                // The members by an independent walk.
                TMap<int32,int> Member; // id -> slot (>= 0) or -(ledger row) - 1
                for(int S=0;S<V.Folk.Num();S++)if(V.Folk[S].Alive()&&V.Folk[S].House==H)Member.Add(V.Folk[S].Life.Id,S);
                for(int R=0;R<V.Dead.Num();R++)if(V.Dead[R].House==H)Member.Add(V.Dead[R].Id,-R-1);
                auto Parents=[&](int32 Id,int32& Mo,int32& Fa){
                    const int* W=Member.Find(Id);Mo=Fa=0;
                    if(!W)return false;
                    if(*W>=0){Mo=V.Folk[*W].Life.Parent;Fa=V.Folk[*W].Father;}else{Mo=V.Dead[-*W-1].Mother;Fa=V.Dead[-*W-1].Father;}
                    return true;
                };
                TSet<int32> Seen;TMap<int32,int> NodeOf;
                int Own=0;
                for(int K=0;K<T.Nodes.Num();K++){
                    const auto& N=T.Nodes[K];
                    if(N.Outside){
                        ++Outsiders;
                        const bool Ok=V.Folk.IsValidIndex(N.Slot)&&V.Folk[N.Slot].Alive()&&V.Folk[N.Slot].Life.Id==N.Id&&V.Folk[N.Slot].House!=H&&N.House==V.Folk[N.Slot].House&&
                            T.Nodes.IsValidIndex(N.Beside)&&FFolkNear::Stored(Aged,V,EFolkLink::Partner,T.Nodes[N.Beside].Slot,N.Slot);
                        WrongOutside+=!Ok;
                        continue;
                    }
                    ++Own;
                    Twice+=Seen.Contains(N.Id);Seen.Add(N.Id);NodeOf.Add(N.Id,K);
                    const int* W=Member.Find(N.Id);
                    int32 Mo,Fa;Parents(N.Id,Mo,Fa);
                    bool Ok=W&&N.House==H&&N.Mother==Mo&&N.Father==Fa;
                    if(Ok&&*W>=0)Ok=N.Slot==*W&&N.Row<0;
                    if(Ok&&*W<0)Ok=N.Slot<0&&N.Row==-*W-1&&V.Dead[N.Row].Id==N.Id&&V.Dead[N.Row].House==H;
                    WrongMember+=!Ok;
                }
                Missing+=Own+T.Hidden!=Member.Num()||T.Members!=Member.Num()||(Member.Num()<=FolkNearLaw.TreeNodes&&T.Hidden);
                // Joins: every parent join is a stored parent; every stored parent among the drawn is joined. Partners likewise.
                TSet<uint64> Joined;
                for(const auto& J:T.Joins){
                    if(!T.Nodes.IsValidIndex(J.A)||!T.Nodes.IsValidIndex(J.B)){++WrongJoin;continue;}
                    const auto& A=T.Nodes[J.A];const auto& B=T.Nodes[J.B];
                    if(J.Partner){
                        ++Partners;
                        WrongPartner+=!FFolkNear::Stored(Aged,V,EFolkLink::Partner,A.Slot,B.Slot);
                        Joined.Add(uint64(uint32(FMath::Min(A.Id,B.Id)))<<32|uint32(FMath::Max(A.Id,B.Id))|(1ull<<63));
                    }else{
                        WrongJoin+=A.Outside||B.Outside||(B.Mother!=A.Id&&B.Father!=A.Id);
                        Joined.Add(uint64(uint32(A.Id))<<32|uint32(B.Id));
                    }
                }
                for(const auto& N:T.Nodes){
                    if(N.Outside)continue;
                    for(const int32 Pa:{N.Mother,N.Father})if(Pa&&NodeOf.Contains(Pa))MissingJoin+=!Joined.Contains(uint64(uint32(Pa))<<32|uint32(N.Id));
                    // Generation: one below the tree parent (the mother if of the house, else the father), when that parent is drawn.
                    // The tree parent: the parent the kind takes its house from, else the other if of the house.
                    const int* Own2=Member.Find(N.Id);
                    const uint8 Kind=*Own2>=0?V.Folk[*Own2].Kind:V.Dead[-*Own2-1].Kind;
                    const auto& Kinds=Aged.Catalogue().Heredity.Kinds;
                    const bool Paternal=!Kinds.IsValidIndex(Kind)||Kinds[Kind].House==EFolkLine::Father;
                    const int32 First=Paternal?N.Father:N.Mother,Second=Paternal?N.Mother:N.Father;
                    const int32 Up=First&&Member.Contains(First)?First:Second&&Member.Contains(Second)?Second:0;
                    const int GenBefore=WrongGen;
                    if(Up&&NodeOf.Contains(Up))WrongGen+=N.Gen!=T.Nodes[NodeOf[Up]].Gen+1;
                    else if(!Up)WrongGen+=N.Gen!=0;
                    if(WrongGen>GenBefore&&WrongGen<=5)UE_LOG(LogTemp,Display,TEXT("Folk near houses generation_wrong id=%d gen=%d mother=%d father=%d up=%d up_gen=%d mother_member=%d father_member=%d slot=%d row=%d"),
                        N.Id,N.Gen,N.Mother,N.Father,Up,Up&&NodeOf.Contains(Up)?T.Nodes[NodeOf[Up]].Gen:-1,Member.Contains(N.Mother),Member.Contains(N.Father),N.Slot,N.Row);
                    if(N.Slot<0)continue;
                    const int16 Pt=V.Folk[N.Slot].Partner;
                    if(!FFolkNear::Stored(Aged,V,EFolkLink::Partner,N.Slot,Pt))continue;
                    const int32 Other=V.Folk[Pt].Life.Id;
                    if(V.Folk[Pt].House==H&&!NodeOf.Contains(Other))continue; // the partner is a member not drawn
                    MissingPartner+=!Joined.Contains(uint64(uint32(FMath::Min(N.Id,Other)))<<32|uint32(FMath::Max(N.Id,Other))|(1ull<<63));
                }
                // The ground's lines: every living parent and child of the house.
                {
                    TSet<uint64> Want,Got;
                    for(const auto& E:Member)if(E.Value>=0){
                        const auto& F=V.Folk[E.Value];
                        for(const int32 Pa:{F.Life.Parent,F.Father})if(const int* W=Pa?Member.Find(Pa):nullptr;W&&*W>=0)Want.Add(uint64(uint32(*W))<<32|uint32(E.Value));
                    }
                    for(const auto& D:T.Descent)Got.Add(uint64(uint32(D.Key))<<32|uint32(D.Value));
                    DescentWrong+=Want.Num()!=Got.Num()||Want.Num()!=T.Descent.Num()||Want.Difference(Got).Num();
                }
                // b. The card.
                CardWrong+=T.Standing!=Aged.HouseStanding(V,H)||T.Living+T.Dead!=Member.Num()||T.Founder!=H;
                {
                    const int Pos=Ranked.IndexOfByPredicate([&](const FFolkHouseRow& R){return R.House==H;});
                    RankWrong+=T.Rank!=Pos+1||T.Houses!=Ranked.Num()||Pos<0;
                }
                {
                    // Per holder through the village's tie list by holder, a walk apart from the one the view makes.
                    int Warm=0,Cold=0;TMap<int32,int> Res,By;
                    for(int S=0;S<V.Folk.Num();S++){
                        const auto& F=V.Folk[S];
                        if(!F.Alive())continue;
                        for(const auto& Tie:V.TiesOf(F.Life.Id)){
                            if(TieKind(Tie.Target)!=ETieTarget::House)continue;
                            const int R=Aged.Regard(V,F,Tie.Target);
                            const int32 Of=TieId(Tie.Target);
                            if(Of==H){Warm+=R>0;Cold+=R<0;}
                            if(R<=X.Resent&&F.House==H&&Of!=H)Res.FindOrAdd(Of)++;
                            if(R<=X.Resent&&Of==H&&F.House!=H)By.FindOrAdd(F.House)++;
                        }
                    }
                    bool Ok=Warm==T.Warm&&Cold==T.Cold&&Res.Num()==T.Resents.Num()&&By.Num()==T.ResentedBy.Num();
                    for(const auto& E:T.Resents)Ok&=Res.FindRef(E.Key)==E.Value;
                    for(const auto& E:T.ResentedBy)Ok&=By.FindRef(E.Key)==E.Value;
                    TieWrong+=!Ok;
                }
                {
                    TArray<int16,TInlineAllocator<16>> Heirs;
                    if(!X.Heirs.IsEmpty())Aged.Heirs(V,Slot,Heirs);
                    HeirWrong+=T.HeirRows==X.Heirs.IsEmpty()||Heirs!=T.Heirs;
                    HeirsNamed+=!T.Heirs.IsEmpty();
                }
                Deep.Add({Vi,Slot,T.Generations,T.Members});
                if(T.Generations>Deepest||(T.Generations==Deepest&&T.Members>Largest)){Deepest=T.Generations;}
                if(T.Members>Largest){Largest=T.Members;LargestDead=T.Dead;}
                HiddenMost=FMath::Max(HiddenMost,T.Hidden);
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near houses aged years=%d seconds=%.2f villages=%d living=%d ledger=%d trees=%d deepest_generations=%d largest_house=%d its_dead=%d most_not_shown=%d partner_joins=%d outside_partners=%d slowest_tree_ms=%.3f"),
            HouseYears,AgeSeconds,Aged.Villages.Num(),Aged.Living(),Ledger,Trees,Deepest,Largest,LargestDead,HiddenMost,Partners,Outsiders,TreeMs);
        UE_LOG(LogTemp,Display,TEXT("Folk near houses tree wrong_member=%d missing=%d twice=%d wrong_parent_join=%d missing_parent_join=%d wrong_partner=%d missing_partner=%d wrong_outside=%d wrong_generation=%d descent_wrong=%d"),
            WrongMember,Missing,Twice,WrongJoin,MissingJoin,WrongPartner,MissingPartner,WrongOutside,WrongGen,DescentWrong);
        UE_LOG(LogTemp,Display,TEXT("Folk near houses card card_wrong=%d rank_wrong=%d ties_wrong=%d heir_wrong=%d heirs_named=%d heir_rows=%d list_order_wrong=%d list_top_wrong=%d"),
            CardWrong,RankWrong,TieWrong,HeirWrong,HeirsNamed,X.Heirs.Num(),OrderWrong,TopWrong);
        TestTrue(TEXT("Aged villages have deep houses: at least three generations and many ledger rows"),Deepest>=3&&Ledger>=200&&Largest>=20);
        TestTrue(TEXT("Every tree equals the records and the ledger: members, parent and partner joins, partners from other houses, generations, ground lines"),
            Trees>0&&!WrongMember&&!Missing&&!Twice&&!WrongJoin&&!MissingJoin&&!WrongPartner&&!MissingPartner&&!WrongOutside&&!WrongGen&&!DescentWrong);
        TestTrue(TEXT("Every card matches: house standing, rank, warm and cold toward the house, resent lists, heirs by the simulation's rule"),!CardWrong&&!RankWrong&&!TieWrong&&!HeirWrong&&HeirsNamed>0);
        TestTrue(TEXT("The leading houses list is ranked by house standing and names each house's most regarded"),!OrderWrong&&!TopWrong);
        // c. Clicks through the game's click path on the panels as placed: every living node selects that person, the dead select
        // nobody and their words are their ledger row; a point clear of every node does nothing; each leading houses row selects
        // its most regarded. Deepest trees first.
        Deep.Sort([](const FDeep& A,const FDeep& B){return A.Gens!=B.Gens?A.Gens>B.Gens:A.Members>B.Members;});
        {
            const auto Kept=P.Folk;
            P.Folk=MakeShared<FFolkMap>(Aged);
            const bool House0=P.FolkHouseShown;
            ON_SCOPE_EXIT{P.Folk=Kept;P.FolkVisit=-1;P.FolkNear.Reset();P.FolkHouseShown=House0;P.FolkPerson=-1;};
            P.FolkNear=MakeShared<FFolkNear>();P.FolkHouseShown=true;
            int Clicks=0,ClickWrong=0,Dead=0,DeadWrong=0,Empty=0,EmptyWrong=0,Rows=0,RowWrong=0,Overlaps=0;
            const FBox2D Box(FVector2D(24+FolkNearLaw.TreeCardU+14,810-FolkNearLaw.DockU-8-FolkNearLaw.TreeU+FolkNearLaw.TreeHeadU),FVector2D(1440-24-14,810-FolkNearLaw.DockU-8-14));
            constexpr float Unit=720.f/810.f; // pixels per design unit at 1280 x 720
            TSet<int32> Done;
            for(int K=0,Used=0;K<Deep.Num()&&Used<ClickTrees;K++){
                const auto& D=Deep[K];
                auto& N=*P.FolkNear;
                FFolkNear::Trees(*P.Folk,D.Village,D.Slot,N.Tree);
                if(Done.Contains(D.Village*100000000+N.Tree.House))continue;
                Done.Add(D.Village*100000000+N.Tree.House);++Used;
                P.FolkVisit=D.Village;N.Map=P.Folk.Get();N.Village=D.Village;
                FFolkNear::PlaceTree(N.Tree,Box,N.TreeAt,N.TreeRadius);N.TreeBox=Box;N.TreeUnit=Unit;N.HouseRows.Reset();
                const auto& V=P.Folk->Villages[D.Village];
                for(int I=0;I<N.TreeAt.Num();I++)for(int J=I+1;J<N.TreeAt.Num();J++)Overlaps+=FVector2D::Distance(N.TreeAt[I],N.TreeAt[J])<N.TreeRadius;
                for(int I=0;I<N.Tree.Nodes.Num();I++){
                    const auto& Q=N.Tree.Nodes[I];
                    P.FolkPerson=-1;
                    const bool Took=P.FolkPanelClick(N.TreeAt[I]*Unit);
                    if(Q.Slot>=0){++Clicks;ClickWrong+=!Took||P.FolkPerson!=Q.Slot;}
                    else{
                        ++Dead;
                        const auto& R=V.Dead[Q.Row];
                        const FString Words=FFolkNear::TreeWords(*P.Folk,V,N.Tree,FFolkNear::PickTree(N.TreeAt,N.TreeRadius,N.TreeAt[I]));
                        // The ledger row: the simulation's name for them first, then their days.
                        const FString Want=FString::Printf(TEXT("    born day %d (year %d),  died day %d (year %d),  aged %d"),R.Born,R.Born/Year,R.Died,R.Died/Year,(R.Died-R.Born)/Year);
                        DeadWrong+=!Took||P.FolkPerson!=-1||R.Id!=Q.Id||!Words.StartsWith(FolkName(P.Folk->Catalogue(),V,R.Id))||!Words.EndsWith(Want);
                    }
                }
                // Clear ground in the panel: the corners, far from every node.
                for(const FVector2D C:{Box.Min,FVector2D(Box.Max.X,Box.Min.Y),Box.Max,FVector2D(Box.Min.X,Box.Max.Y)}){
                    bool Clear=true;for(const auto& A:N.TreeAt)Clear&=FVector2D::Distance(A,C)>N.TreeRadius+3;
                    if(!Clear)continue;
                    ++Empty;P.FolkPerson=-1;P.FolkPanelClick(C*Unit);EmptyWrong+=P.FolkPerson!=-1;
                }
                // The leading houses rows, as the legend lays them out (one per row here).
                TArray<FFolkHouseRow> Ranked;FFolkNear::RankHouses(*P.Folk,V,Ranked);
                for(int G=0;G<FMath::Min(9,Ranked.Num());G++)N.HouseRows.Add({FBox2D(FVector2D(400,40+G*20),FVector2D(700,58+G*20)),Ranked[G].House});
                for(int G=0;G<FMath::Min(9,Ranked.Num());G++){
                    ++Rows;P.FolkPerson=-1;
                    const bool Took=P.FolkPanelClick(FVector2D(550,49+G*20)*Unit);
                    int16 Best=-1;
                    for(int S=0;S<V.Folk.Num();S++)if(V.Folk[S].Alive()&&V.Folk[S].House==Ranked[G].House&&(Best<0||V.Folk[S].Standing>V.Folk[Best].Standing))Best=int16(S);
                    RowWrong+=!Took||P.FolkPerson!=Best;
                }
            }
            UE_LOG(LogTemp,Display,TEXT("Folk near houses clicks trees=%d living_clicked=%d wrong=%d dead_pointed=%d wrong=%d empty_points=%d wrong=%d house_rows=%d wrong=%d nodes_closer_than_a_radius=%d"),
                FMath::Min(ClickTrees,Done.Num()),Clicks,ClickWrong,Dead,DeadWrong,Empty,EmptyWrong,Rows,RowWrong,Overlaps);
            TestTrue(TEXT("Clicks in the tree select the right person; pointing at the dead shows their ledger row; clear points and house rows behave"),
                Clicks>0&&Dead>0&&!ClickWrong&&!DeadWrong&&!EmptyWrong&&Rows>0&&!RowWrong);
        }
        // Leftovers: event words keep clear of the selected person's label; a leader's pip on the selected person stands above the
        // selection ring. The ground picture of the deepest house: descent lines and founder mark as drawn.
        {
            const FBox2D Tag(FVector2D(600,300),FVector2D(700,324));
            int Wrong=0;
            for(int K=0;K<200;K++){
                const FVector2D C(560+K%20*10,280+K/20*6);
                const FBox2D Box=FFolkNear::Clear(MakeArrayView(&Tag,1),FBox2D(C-FVector2D(50,11),C+FVector2D(50,11)),24);
                Wrong+=Box.Intersect(Tag);
            }
            const auto Kept=P.Folk;
            P.Folk=MakeShared<FFolkMap>(Aged);
            ON_SCOPE_EXIT{P.Folk=Kept;P.FolkVisit=-1;P.FolkNear.Reset();P.FolkPerson=-1;};
            int Leaders=0,PipWrong=0,DescentShown=0,DescentWrongPaint=0,Founders=0;
            constexpr float Unit=720.f/810.f; // pixels per design unit at 1280 x 720
            for(int Vi=0;Vi<P.Folk->Villages.Num();Vi++)if(Visit(Vi)){
                auto& N=*P.FolkNear;
                const auto& V=P.Folk->Villages[Vi];
                N.Tick(*P.Folk,Vi,false,EFolkTint::Standing,0);N.Shade(*P.Folk,EFolkTint::Standing,-1);
                const auto E=P.FolkEye(P.FolkFitHeight,P.FolkAim);
                N.Screen(E,N.Discs);
                for(const int16 S:V.Leaders){
                    const auto* D=N.Discs.FindByPredicate([&](const FFolkNearDisc& Q){return Q.Slot==S;});
                    if(!D||!OnScreen(D->C))continue;
                    FFolkFamily Fam;FFolkNear::Family(*P.Folk,Vi,S,Fam);
                    FFolkTree T;FFolkNear::Trees(*P.Folk,Vi,S,T);
                    Illumination::FBrush Brush(Unit,1<<15);
                    FFolkNearPainted Out;
                    PaintFolkNear(Brush,Unit,FVector2D(1440,810),N,&Fam,-1,EFolkLines::Family,nullptr,&Out,&T);
                    ++Leaders;
                    PipWrong+=!Out.SelectedLeads||Out.SelectedPip.Y>=D->C.Y/Unit-FolkNearLaw.SelectRingU(float(D->WidthPx()/Unit));
                    int Want=0;
                    auto Has=[&](int16 Q){return N.Discs.ContainsByPredicate([&](const FFolkNearDisc& X){return X.Slot==Q;});};
                    for(const auto& Pr:T.Descent)Want+=Has(Pr.Key)&&Has(Pr.Value);
                    DescentShown+=Out.Descent;DescentWrongPaint+=Out.Descent!=Want;
                    Founders+=Out.Founder;DescentWrongPaint+=Out.Founder!=int(T.FounderSlot>=0&&Has(T.FounderSlot)&&OnScreen(N.Discs.FindByPredicate([&](const FFolkNearDisc& X){return X.Slot==T.FounderSlot;})->C));
                }
            }
            UE_LOG(LogTemp,Display,TEXT("Folk near houses leftovers words_over_label=%d of=200 selected_leaders=%d pip_under_ring=%d descent_lines_painted=%d paint_wrong=%d founders_marked=%d"),Wrong,Leaders,PipWrong,DescentShown,DescentWrongPaint,Founders);
            TestTrue(TEXT("Event words never cover the selected person's label"),!Wrong);
            TestTrue(TEXT("A selected leader's pip stands above the selection ring; the house's descent lines and founder mark are painted as stored"),Leaders>0&&!PipWrong&&!DescentWrongPaint);
        }
        // d. Read-only: three local days on the live map with the house shown every frame (tree, card, ground lines, the tree
        // panel, clicks in it, colour by regard toward the house) leave the saved bytes identical to the map advanced alone.
        {
            auto& Live2=*P.Folk;
            FFolkMap Control=Live2;
            const bool House0=P.FolkHouseShown;const uint8 Tint0=P.FolkTint;
            ON_SCOPE_EXIT{P.FolkHouseShown=House0;P.FolkTint=Tint0;P.FolkVisit=-1;P.FolkNear.Reset();P.FolkFollow=false;};
            int Frames=0,Painted=0,Nodes=0;
            if(TestTrue(TEXT("Visit the first village with the house shown"),Visit(0))){
                P.FolkHouseShown=true;P.FolkTint=uint8(EFolkTint::HouseRegard);
                const int Goal=Live2.Day+3;
                for(int K=1;Live2.Day<Goal&&K<=3*20+40;K++){
                    P.SetDay(Live2.Epoch+(Goal-3+K/20.)*Live2.LocalDay);
                    P.AdvanceFolk(P.SystemDays);
                    if(P.FolkPerson<0||!Live2.Villages[0].Folk[P.FolkPerson].Alive())P.NextPerson(1);
                    P.TickFolkNear(1.f/30.f);P.RenderFolkNear();P.PlaceVillageCamera(1.);
                    if(!P.FolkNear)continue;
                    auto& N=*P.FolkNear;
                    N.Screen(P.FolkEye(P.Altitude,P.FolkAim),N.Discs);
                    FFolkNear::Family(Live2,0,P.FolkPerson,N.Kin);FFolkNear::Trees(Live2,0,P.FolkPerson,N.Tree);
                    Illumination::FBrush Brush(1.f,1<<15);
                    FFolkNearPainted Out;
                    PaintFolkNear(Brush,1.f,FVector2D(1280,720),N,&N.Kin,-1,EFolkLines::Both,nullptr,&Out,&N.Tree);
                    const FBox2D Box(FVector2D(400,560),FVector2D(1400,700));
                    FFolkNear::PlaceTree(N.Tree,Box,N.TreeAt,N.TreeRadius);N.TreeBox=Box;N.TreeUnit=1;
                    Nodes+=PaintFolkTree(Brush,N,N.Tree,N.TreeAt,N.TreeRadius,0);
                    if(N.TreeAt.Num())P.FolkPanelClick(N.TreeAt[K%N.TreeAt.Num()]);
                    Painted+=Out.Rings;++Frames;
                }
                Control.Advance(Live2.Day);
                const bool Same=Bytes(Control)==Bytes(Live2);
                UE_LOG(LogTemp,Display,TEXT("Folk near houses read_only days=3 frames=%d rings_painted=%d tree_nodes_painted=%d identical_bytes=%d"),Frames,Painted,Nodes,Same);
                TestTrue(TEXT("The house view leaves the folk map byte-identical"),Live2.Day==Goal&&Same&&Frames>0&&Nodes>0);
            }
        }
        // e. Cost on the aged villages: building the tree of the largest house, best of three, and a frame with the house's
        // ground lines and the tree panel through the fitted camera.
        {
            const auto Kept=P.Folk;
            P.Folk=MakeShared<FFolkMap>(Aged);
            ON_SCOPE_EXIT{P.Folk=Kept;P.FolkVisit=-1;P.FolkNear.Reset();P.FolkPerson=-1;};
            int BigV=0,BigS=-1,BigN=0;
            for(const auto& D:Deep)if(D.Members>BigN){BigN=D.Members;BigV=D.Village;BigS=D.Slot;}
            double Build=1e9,Frame=1e9,Ground=1e9,Panel=1e9;int Nodes=0,Lines=0;
            if(BigS>=0&&Visit(BigV)){
                auto& N=*P.FolkNear;
                for(int Run=0;Run<3;Run++){
                    const double T0=FPlatformTime::Seconds();
                    FFolkNear::Trees(*P.Folk,BigV,BigS,N.Tree);
                    Build=FMath::Min(Build,(FPlatformTime::Seconds()-T0)*1000.);
                }
                FFolkNear::Family(*P.Folk,BigV,BigS,N.Kin);
                const auto E=P.FolkEye(P.FolkFitHeight,P.FolkAim);
                const FBox2D Box(FVector2D(418,532),FVector2D(1402,714));
                for(int Run=0;Run<3;Run++){
                    const int Frames=30;
                    const double T0=FPlatformTime::Seconds();
                    for(int F=0;F<Frames;F++){
                        N.Screen(E,N.Discs);
                        Illumination::FBrush Brush(1.f,N.Discs.Num()*FMath::Max(6,L.DiscSides)*2+8192);
                        FFolkNearPainted Out;
                        PaintFolkNear(Brush,1.f,FVector2D(1280,720),N,&N.Kin,FFolkNear::Pick(N.Discs,Open),EFolkLines::Family,nullptr,&Out,&N.Tree);
                        Brush.Batch.TriangleList.Reset(N.Tree.Nodes.Num()*40+1024); // the panel is its own brush in the game
                        FFolkNear::PlaceTree(N.Tree,Box,N.TreeAt,N.TreeRadius);
                        Nodes=PaintFolkTree(Brush,N,N.Tree,N.TreeAt,N.TreeRadius,FFolkNear::PickTree(N.TreeAt,N.TreeRadius,Box.GetCenter()));
                        Lines=Out.Descent;
                    }
                    Frame=FMath::Min(Frame,(FPlatformTime::Seconds()-T0)*1000./Frames);
                }
                for(int Run=0;Run<3;Run++){
                    const int Frames=30;
                    double T0=FPlatformTime::Seconds();
                    for(int F=0;F<Frames;F++){
                        N.Screen(E,N.Discs);
                        Illumination::FBrush Brush(1.f,N.Discs.Num()*FMath::Max(6,L.DiscSides)*2+8192);
                        PaintFolkNear(Brush,1.f,FVector2D(1280,720),N,&N.Kin,-1,EFolkLines::Family,nullptr,nullptr,&N.Tree);
                    }
                    Ground=FMath::Min(Ground,(FPlatformTime::Seconds()-T0)*1000./Frames);
                    T0=FPlatformTime::Seconds();
                    for(int F=0;F<Frames;F++){
                        Illumination::FBrush Brush(1.f,N.Tree.Nodes.Num()*40+8192);
                        FFolkNear::PlaceTree(N.Tree,Box,N.TreeAt,N.TreeRadius);
                        PaintFolkTree(Brush,N,N.Tree,N.TreeAt,N.TreeRadius,-1);
                    }
                    Panel=FMath::Min(Panel,(FPlatformTime::Seconds()-T0)*1000./Frames);
                }
                // The tree panel's triangles as drawn, against the same rings drawn with the brush's Ring (the panel before
                // this step); the triangle batch is what the canvas copies every frame.
                {
                    Illumination::FBrush Now(1.f,1<<15),Was(1.f,1<<15);
                    FFolkNear::PlaceTree(N.Tree,Box,N.TreeAt,N.TreeRadius);
                    PaintFolkTree(Now,N,N.Tree,N.TreeAt,N.TreeRadius,-1);
                    double WasMs=1e9;
                    for(int Run=0;Run<3;Run++){
                        const double T0=FPlatformTime::Seconds();
                        Was.Batch.TriangleList.Reset();
                        for(int K=0;K<N.Tree.Nodes.Num();K++){
                            const FVector2D C=N.TreeAt[K];const float R=N.TreeRadius;
                            if(N.Tree.Nodes[K].Slot>=0){Was.Fill(C,FVector2D(R+1.4f),FLinearColor::Black,14);Was.Fill(C,FVector2D(R),FLinearColor::White,14);if(N.Tree.Nodes[K].Outside)Was.Ring(C,R+2.4f,0,360,FLinearColor::Gray,1.6f);}
                            else{Was.Ring(C,R-.4f,0,360,FLinearColor::Black,3.2f);Was.Ring(C,R-.4f,0,360,FLinearColor::White,1.4f);}
                        }
                        WasMs=FMath::Min(WasMs,(FPlatformTime::Seconds()-T0)*1000.);
                    }
                    UE_LOG(LogTemp,Display,TEXT("Folk near tree panel triangles nodes=%d radius_u=%.2f now=%d with_brush_rings=%d nodes_only_with_brush_rings_ms=%.4f"),
                        N.Tree.Nodes.Num(),N.TreeRadius,Now.Batch.TriangleList.Num(),Was.Batch.TriangleList.Num(),WasMs);
                }
                UE_LOG(LogTemp,Display,TEXT("Folk near houses cost village_living=%d largest_house=%d tree_build_ms=%.4f frame_with_house_ms=%.4f of_which_ground_ms=%.4f tree_panel_ms=%.4f discs=%d house_rings=%d tree_nodes=%d descent_lines=%d"),
                    N.Living,BigN,Build,Frame,Ground,Panel,N.Discs.Num(),N.Kin.Members.Num(),Nodes,Lines);
            }
            TestTrue(TEXT("House cost measured"),Build<1e9&&Frame<1e9);
        }
    }
    // p. The mind on the circles. The live map's first eight villages and two villages aged MindYears local years headless
    // (memories and the dead pile up). For every living person: names on screen are the simulation's name functions; the
    // card's mood is MoodOf, every need row is there once with its level, the pressing first; the remembered list is the
    // memory list filtered by still felt, strongest first; the memory lines are exactly one per living person a felt memory
    // is about, with the sign and row of the strongest about them; memories about the dead are counted and get no line.
    // Colour by mood: every circle's value is MoodOf, its step holds it, the bar marks exactly the very low in view.
    {
        constexpr int MindYears=20;
        FFolkMap Aged;Aged.Found(P,2,Members);Aged.Advance(MindYears*P.Folk->DaysPerYear);
        const auto Kept=P.Folk;
        ON_SCOPE_EXIT{P.Folk=Kept;P.FolkVisit=-1;P.FolkNear.Reset();};
        int64 Persons=0,NameWrong=0,MoodWrong=0,NeedWrong=0,NeedOrderWrong=0,Pressing=0,Felt=0,FeltWrong=0,Remembering=0;
        int64 Lines=0,LineWrong=0,LineMissing=0,Fond=0,Pain=0,AboutDead=0,DeadWrong=0,Painted=0,Paintable=0;
        int64 MoodValues=0,MoodValueWrong=0,MoodBandWrong=0,Low=0,LowWrong=0;
        int MoodSteps[FFolkNearLaw::ScaleStops]{},MostLines=0,MoodLo=MAX_int32,MoodHi=MIN_int32;
        for(int Pass=0;Pass<2;Pass++){
            if(Pass)P.Folk=MakeShared<FFolkMap>(Aged);
            const auto& Map=*P.Folk;
            const auto& Mind=Map.Catalogue().Mind;
            for(int V=0;V<FMath::Min(8,Map.Villages.Num());V++){
                if(!Visit(V))continue;
                auto& Near=*P.FolkNear;
                const auto& S=Map.Villages[V];
                Near.Screen(P.FolkEye(P.FolkFitHeight,P.FolkAim),Near.Discs);
                TArray<int32> Order;Order.Init(-1,S.Folk.Num());
                for(int J=0;J<Near.Discs.Num();J++)Order[Near.Discs[J].Slot]=J;
                // c. Colour by mood, through the painter's own count of the very-low bars.
                {
                    Near.Tick(Map,V,false,EFolkTint::Mood,0);
                    Near.Shade(Map,EFolkTint::Mood,-1);
                    auto InView=[&](const FFolkNearDisc& D){
                        const double Rx=FMath::Abs(D.A.X)+FMath::Abs(D.B.X)+8,Ry=FMath::Abs(D.A.Y)+FMath::Abs(D.B.Y)+8;
                        return D.C.X+Rx>=0&&D.C.X-Rx<=1280&&D.C.Y+Ry>=0&&D.C.Y-Ry<=720;
                    };
                    int Expect=0;
                    for(int A=0;A<S.Folk.Num();A++){
                        if(!S.Folk[A].Alive())continue;
                        ++MoodValues;
                        const int Want=Map.MoodOf(S,S.Folk[A]);
                        MoodLo=FMath::Min(MoodLo,Want);MoodHi=FMath::Max(MoodHi,Want);
                        MoodValueWrong+=Near.Value[A]!=Want;
                        const int B=Near.Band(Near.Value[A]);
                        MoodBandWrong+=B<0||B>=FFolkNearLaw::ScaleStops||Near.Value[A]<Near.Edge(B)||Near.Value[A]>=Near.Edge(B+1)||
                            (B>0&&Near.Edge(B)!=FMath::CeilToInt(L.MoodCuts[B-1]*Mind.MoodScale));
                        ++MoodSteps[FMath::Clamp(B,0,FFolkNearLaw::ScaleStops-1)];
                    }
                    for(const auto& D:Near.Discs)Expect+=InView(D)&&Near.Band(Near.Value[D.Slot])==0;
                    Illumination::FBrush Brush(1.f,1<<15);
                    FFolkNearPainted Out;
                    PaintFolkNear(Brush,1.f,FVector2D(1280,720),Near,nullptr,INDEX_NONE,EFolkLines::Family,nullptr,&Out);
                    LowWrong+=Out.Extremes!=Expect;Low+=Out.Extremes;
                }
                for(int A=0;A<S.Folk.Num();A++){
                    const auto& F=S.Folk[A];
                    if(!F.Alive())continue;
                    ++Persons;
                    // a. Names: the label and the house label are the simulation's name functions, with and without the id.
                    NameWrong+=FolkLabel(Map,S,F.Life.Id)!=FolkName(Map.Catalogue(),S,F.Life.Id)||FolkLabel(Map,S,F.Life.Id,false)!=FolkName(Map.Catalogue(),S,F.Life.Id,false)||
                        FolkHouseLabel(Map,S,F.House)!=FolkHouse(Map.Catalogue(),S,F.House)||!FolkLabel(Map,S,F.Life.Id).EndsWith(FString::Printf(TEXT("#%d"),F.Life.Id));
                    // b. The card.
                    FFolkRecall R;FFolkNear::Recalls(Map,V,A,R);
                    MoodWrong+=R.Mood!=Map.MoodOf(S,F)||R.Id!=F.Life.Id;
                    TArray<int> Seen;Seen.Init(0,Mind.Needs.Num());
                    NeedWrong+=R.Needs.Num()!=Mind.Needs.Num();
                    bool Calm=false;
                    for(const auto& N:R.Needs){
                        if(!Mind.Needs.IsValidIndex(N.Row)){++NeedWrong;continue;}
                        ++Seen[N.Row];
                        NeedWrong+=N.Level!=Map.Need(S,F,N.Row)||N.Wake!=Mind.Needs[N.Row].Wake||N.Pressing!=(N.Level>=N.Wake);
                        NeedOrderWrong+=N.Pressing&&Calm;Calm|=!N.Pressing;Pressing+=N.Pressing;
                    }
                    for(const int K:Seen)NeedWrong+=K!=1;
                    // The memory list filtered by still felt (oldest first within the holder), then strongest first.
                    struct FWant{FFolkMemory M;int Felt,Age;};
                    TArray<FWant> Want;
                    for(int K=0;K<S.Memories.Num();K++)if(S.Memories[K].Who==F.Life.Id)if(const int X=Map.Felt(S.Memories[K]))Want.Add({S.Memories[K],X,K});
                    Want.Sort([](const FWant& X,const FWant& Y){return FMath::Abs(X.Felt)!=FMath::Abs(Y.Felt)?FMath::Abs(X.Felt)>FMath::Abs(Y.Felt):X.Age>Y.Age;});
                    auto Same=[](const FFolkMemory& X,const FFolkMemory& Y){return X.Who==Y.Who&&X.About==Y.About&&X.Day==Y.Day&&X.Row==Y.Row&&X.Feeling==Y.Feeling&&X.Count==Y.Count;};
                    FeltWrong+=R.Felt.Num()!=Want.Num();Felt+=Want.Num();Remembering+=!Want.IsEmpty();
                    for(int K=0;K<R.Felt.Num()&&K<Want.Num();K++)FeltWrong+=!Same(R.Felt[K].Memory,Want[K].M)||R.Felt[K].Felt!=Want[K].Felt;
                    // d. Memory lines: the strongest felt memory about each living person; the dead counted.
                    TMap<int32,int> Expect;int Dead=0; // slot -> index into Want
                    for(int K=0;K<Want.Num();K++){
                        const auto& M=Want[K].M;
                        if(!Mind.Memories.IsValidIndex(M.Row)||Mind.Memories[M.Row].About!=EMemoryAbout::Other||M.About<=0)continue;
                        int To=-1;
                        for(int B=0;B<S.Folk.Num();B++)if(S.Folk[B].Alive()&&S.Folk[B].Life.Id==M.About){To=B;break;}
                        if(To<0){++Dead;continue;}
                        if(To!=A&&!Expect.Contains(To))Expect.Add(To,K);
                    }
                    AboutDead+=Dead;DeadWrong+=R.AboutDead!=Dead;
                    TSet<int32> Drawn;
                    for(const int I:R.Lines){
                        ++Lines;
                        if(!R.Felt.IsValidIndex(I)){++LineWrong;continue;}
                        const auto& It=R.Felt[I];
                        const int* K=Expect.Find(It.Slot);
                        LineWrong+=!K||!S.Folk.IsValidIndex(It.Slot)||!S.Folk[It.Slot].Alive()||S.Folk[It.Slot].Life.Id!=It.Memory.About||
                            Drawn.Contains(It.Slot)||(It.Felt>0)!=(Want[*K].Felt>0)||It.Memory.Row!=Want[*K].M.Row;
                        Drawn.Add(It.Slot);
                        ++(It.Felt>0?Fond:Pain);
                    }
                    for(const auto& E:Expect)LineMissing+=!Drawn.Contains(E.Key);
                    MostLines=FMath::Max(MostLines,R.Lines.Num());
                    if(A%3==0&&R.Lines.Num()){
                        Near.Recall=R;
                        FFolkFamily Fam;FFolkNear::Family(Map,V,A,Fam);
                        Illumination::FBrush Brush(1.f,1<<14);
                        FFolkNearPainted Out;
                        PaintFolkNear(Brush,1.f,FVector2D(1280,720),Near,&Fam,INDEX_NONE,EFolkLines::Memory,nullptr,&Out);
                        Painted+=Out.Memory;
                        for(const int I:R.Lines)Paintable+=Order[A]>=0&&Order[R.Felt[I].Slot]>=0;
                        LineWrong+=Out.Family+Out.Regard; // in the memory state nothing else is drawn
                    }
                }
            }
        }
        // a. In the view's source, the name functions are called only inside FolkLabel and FolkHouseLabel, and every label
        // call builds words (a Printf, a text draw, a words string); no layout or rule reads a name.
        int NameCalls=0,LabelCalls=0,LabelNotWords=0;
        {
            FString Source;
            FFileHelper::LoadFileToString(Source,*FPaths::Combine(FPaths::GameSourceDir(),TEXT("Godgame/FolkNear.cpp")));
            TArray<FString> Rows;Source.ParseIntoArrayLines(Rows,false);
            for(const auto& Row:Rows){
                const bool Def=Row.StartsWith(TEXT("FString FolkLabel("))||Row.StartsWith(TEXT("FString FolkHouseLabel("));
                NameCalls+=Row.Contains(TEXT("FolkName("))+Row.Contains(TEXT("FolkHouse("));
                if(Def||!(Row.Contains(TEXT("FolkLabel("))||Row.Contains(TEXT("FolkHouseLabel("))))continue;
                ++LabelCalls;
                LabelNotWords+=!(Row.Contains(TEXT("Printf"))||Row.Contains(TEXT("UI.Text("))||Row.Contains(TEXT("Who+="))||Row.Contains(TEXT("TEXT("))||
                    Row.Contains(TEXT("Tag="))||Row.Contains(TEXT("Heir="))||Row.Contains(TEXT("FString Given="))||Row.TrimStart().StartsWith(TEXT("*Folk"))); // the last: a Printf argument on its own line
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near mind people=%lld name_wrong=%lld name_calls_in_view=%d label_calls=%d label_calls_not_words=%d mood_wrong=%lld need_wrong=%lld need_order_wrong=%lld pressing=%lld remembered=%lld people_remembering=%lld remembered_wrong=%lld"),
            Persons,NameWrong,NameCalls,LabelCalls,LabelNotWords,MoodWrong,NeedWrong,NeedOrderWrong,Pressing,Felt,Remembering,FeltWrong);
        UE_LOG(LogTemp,Display,TEXT("Folk near mind lines=%lld fond=%lld painful=%lld wrong=%lld missing=%lld most_for_one=%d about_dead=%lld dead_wrong=%lld painted=%lld/%lld"),
            Lines,Fond,Pain,LineWrong,LineMissing,MostLines,AboutDead,DeadWrong,Painted,Paintable);
        UE_LOG(LogTemp,Display,TEXT("Folk near mood colour values=%lld wrong=%lld band_wrong=%lld steps=%d/%d/%d/%d/%d village_range=%d..%d very_low_bars=%lld wrong=%lld"),
            MoodValues,MoodValueWrong,MoodBandWrong,MoodSteps[0],MoodSteps[1],MoodSteps[2],MoodSteps[3],MoodSteps[4],MoodLo,MoodHi,Low,LowWrong);
        TestTrue(TEXT("Names on screen are the simulation's name functions; no layout reads a name"),Persons>=1000&&!NameWrong&&NameCalls==2&&LabelCalls>=10&&!LabelNotWords);
        TestTrue(TEXT("The card: mood is MoodOf, every need row once at its level, the pressing first; remembered is the felt list, strongest first"),
            !MoodWrong&&!NeedWrong&&!NeedOrderWrong&&!FeltWrong&&Felt>0&&Pressing>0);
        TestTrue(TEXT("Memory lines: one per living person a felt memory is about, sign and row of the strongest; the dead counted, not drawn"),
            Lines>0&&Fond>0&&Pain>0&&!LineWrong&&!LineMissing&&!DeadWrong&&AboutDead>0&&Paintable>0&&Painted==Paintable);
        TestTrue(TEXT("Colour by mood: values are MoodOf, each step holds its values, the bar marks exactly the very low"),MoodValues>=1000&&!MoodValueWrong&&!MoodBandWrong&&!LowWrong);
        // q. The aquarium points at stories, on copies of the aged map stepped day by day (and its villages' layouts).
        {
            const auto& R0=Aged.Catalogue();
            const auto& Mind=R0.Mind;
            // e. Card needs: a row shows exactly when the needs file marks it felt, under its label.
            int64 NeedRows=0,ShownWrong=0,HiddenWrong=0,ShownRows=0;
            // a. Stories.
            int64 Lists=0,Listed=0,StoryWrong=0,Extreme=0,Dupes=0,Agains=0,Skipped=0,SkipWrong=0;
            int RowsSeen[FFolkNearLaw::StoryRows]{};
            // b. Headline; d. doer first.
            int64 Days=0,KindWrong=0,DeathWrong=0,RunWrong=0,RunDaysMax=0,Sentences=0,DoerWrong=0,Doers=0;
            // c. Log.
            int64 Watched=0,LogEvents=0,LogWrong=0,LogMissing=0,Resets=0,ResetWrong=0,DiedWhileWatched=0;
            // d. Marks at the cap: boxes clear of each other.
            int64 Boxes=0,BoxOverlap=0,CapViews=0;
            auto Doer=[](const FFolkEvent& E){return E.Kind!=EFolkEvent::Act&&!(E.Kind==EFolkEvent::Inherited&&!E.Who);};
            // Whom an event involves, written here from the event's fields (FFolkEvent comments), apart from the view's Named.
            auto About=[](const FFolkEvent& E,int32 Id){
                if(E.Kind==EFolkEvent::Act)return false;
                if(E.Who==Id&&!(E.Kind==EFolkEvent::Inherited&&!E.Who))return true;
                switch(E.Kind){
                case EFolkEvent::Bond: case EFolkEvent::Grudge: return E.Whom==TieTarget(ETieTarget::Person,Id);
                case EFolkEvent::Birth: case EFolkEvent::Caught: case EFolkEvent::Lesson: case EFolkEvent::Given: case EFolkEvent::Refused:
                case EFolkEvent::TakenIn: case EFolkEvent::Taken: case EFolkEvent::Paired: case EFolkEvent::Inherited: case EFolkEvent::Visited: return E.Whom==Id&&Id;
                default: return false;
                }
            };
            int CompanyRow=-1;
            const TCHAR* Need=nullptr;for(const auto& Sr:FolkNearLaw.Stories)if(Sr.Read==EStoryRead::Lonely)Need=Sr.Need;
            if(Need)for(int K=0;K<Mind.Needs.Num()&&CompanyRow<0;K++)if(Mind.Needs[K].Id==Need||Mind.Needs[K].Also.Contains(Need))CompanyRow=K;
            FFolkMap W=Aged;
            constexpr int Sampled=4,Steps=14;
            FFolkHeadline Heads[Sampled];
            int64 Expect[Sampled][FFolkNearLaw::EventKinds]{};int ExpectDays[Sampled]{};uint8 Was[Sampled]{};
            TArray<FFolkLog> Logs[Sampled];TArray<TArray<FFolkEvent>> Want[Sampled];TArray<int32> Ids[Sampled];
            for(int Step=0;Step<Steps;Step++){
                // The rate: slowest for three days, x16 for five, slowest for two, x64 for the rest.
                const uint8 Rate=Step<3?0:Step<8?2:Step<10?0:3;
                if(Step)W.Advance(W.Day+1);
                P.Folk=MakeShared<FFolkMap>(W);
                const auto& Map=*P.Folk;
                for(int Vi=0;Vi<Sampled&&Vi<Map.Villages.Num();Vi++){
                    if(!Visit(Vi))continue;
                    auto& Near=*P.FolkNear;
                    const auto& S=Map.Villages[Vi];
                    const auto Today=S.LatestDayEvents();
                    TMap<int32,int16> SlotOf;for(int A=0;A<S.Folk.Num();A++)if(S.Folk[A].Alive())SlotOf.Add(S.Folk[A].Life.Id,int16(A));
                    // b. Headline, read twice (the second changes nothing).
                    {
                        auto& H=Heads[Vi];
                        if(H.Map)H.Map=&Map; // the same village on the next day's copy
                        if(Rate>0&&!Was[Vi]){FMemory::Memzero(Expect[Vi]);ExpectDays[Vi]=0;}
                        if(Step&&Rate>0){for(const auto& E:Today)++Expect[Vi][int(E.Kind)];++ExpectDays[Vi];}
                        if(Step&&Rate==0&&!Was[Vi]){FMemory::Memzero(Expect[Vi]);ExpectDays[Vi]=0;}
                        Was[Vi]=Rate;
                        FFolkNear::Headlines(Map,Vi,Rate,H);FFolkNear::Headlines(Map,Vi,Rate,H);
                        ++Days;
                        int Count[FFolkNearLaw::EventKinds]{};TArray<int32> Dead;
                        for(const auto& E:Today){++Count[int(E.Kind)];if(E.Kind==EFolkEvent::Death&&Dead.Num()<FolkNearLaw.HeadlineDeaths)Dead.Add(E.Who);}
                        for(int K=0;K<FFolkNearLaw::EventKinds;K++)KindWrong+=H.Count[K]!=Count[K];
                        DeathWrong+=H.Deaths.Num()!=Dead.Num();
                        const FString Words=FFolkNear::HeadlineWords(Map,S,H,false);
                        for(int K=0;K<Dead.Num()&&K<H.Deaths.Num();K++){
                            const auto* D=S.Buried(Dead[K]);
                            DeathWrong+=H.Deaths[K].Who!=Dead[K]||!D||!Words.Contains(FString::Printf(TEXT("%s, %d, %s"),*FolkName(R0,S,Dead[K],false),(D->Died-D->Born)/FMath::Max(1,Map.DaysPerYear),FolkDeathWord(D->Cause)));
                        }
                        if(H.RunFrom>=0){
                            for(int K=0;K<FFolkNearLaw::EventKinds;K++)RunWrong+=H.Run[K]!=Expect[Vi][K];
                            RunWrong+=H.RunDays!=ExpectDays[Vi];RunDaysMax=FMath::Max<int64>(RunDaysMax,H.RunDays);
                        }else RunWrong+=Rate>0&&Step>3; // a raised rate has a run once a day turned
                    }
                    // d. Every sentence names its doer first.
                    for(const auto& E:Today)if(Doer(E)){++Doers;DoerWrong+=!FolkEventWords(Map,S,E,false).StartsWith(FolkName(R0,S,E.Who,false));}
                    Sentences+=Today.Num();
                    // c. Logs for up to 30 people of the first step, and every day a new pick for the first (a reselect).
                    if(Step==0){for(int A=0;A<S.Folk.Num()&&Ids[Vi].Num()<30;A+=FMath::Max(1,S.Folk.Num()/30))if(S.Folk[A].Alive()){Ids[Vi].Add(S.Folk[A].Life.Id);Logs[Vi].AddDefaulted();Want[Vi].AddDefaulted();}}
                    for(int K=0;K<Ids[Vi].Num();K++){
                        const int16* Slot=SlotOf.Find(Ids[Vi][K]);
                        if(!Slot){if(Logs[Vi][K].Id){++DiedWhileWatched;Logs[Vi][K].Id=0;}continue;}
                        auto& Lg=Logs[Vi][K];if(Lg.Map)Lg.Map=&Map;
                        const bool Fresh=!Lg.Map;
                        FFolkNear::Logs(Map,Vi,*Slot,Lg);
                        if(Fresh)Want[Vi][K].Reset();
                        for(const auto& E:Today)if(About(E,Ids[Vi][K]))Want[Vi][K].Insert(E,0);
                    }
                    // Reselect: the first log is handed another person; it must start again at today.
                    if(Step==Steps/2&&Ids[Vi].Num()>1){
                        const int16* Other=SlotOf.Find(Ids[Vi][1]);
                        if(Other){
                            FFolkLog Lg=Logs[Vi][0];
                            FFolkNear::Logs(Map,Vi,*Other,Lg);
                            ++Resets;
                            int Expected=0;for(const auto& E:Today)Expected+=About(E,Ids[Vi][1]);
                            ResetWrong+=Lg.Id!=Ids[Vi][1]||Lg.Since!=S.DayEventsDay||Lg.Events.Num()!=Expected;
                        }
                    }
                    if(Step==Steps-1)for(int K=0;K<Ids[Vi].Num();K++){
                        const auto& Lg=Logs[Vi][K];
                        if(!Lg.Id)continue;
                        ++Watched;LogEvents+=Lg.Events.Num();
                        const auto& Wn=Want[Vi][K];
                        auto Same=[](const FFolkEvent& A,const FFolkEvent& B){return A.Day==B.Day&&A.Who==B.Who&&A.Whom==B.Whom&&A.Kind==B.Kind&&A.Detail==B.Detail&&A.Amount==B.Amount;};
                        for(int I=0;I<Lg.Events.Num();I++)LogWrong+=I>=Wn.Num()||!Same(Lg.Events[I],Wn[I]);
                        LogMissing+=FMath::Max(0,Wn.Num()-Lg.Events.Num());
                    }
                    // e. Card needs, for every living person.
                    if(Step==0)for(int A=0;A<S.Folk.Num();A++)if(S.Folk[A].Alive()){
                        FFolkRecall Rc;FFolkNear::Recalls(Map,Vi,A,Rc);
                        int FeltRows=0;
                        for(const auto& N:Rc.Needs){++NeedRows;const bool Rule=Mind.Needs[N.Row].Felt;ShownWrong+=N.Shown!=Rule;FeltRows+=Rule;ShownRows+=Rule;HiddenWrong+=Rule&&Mind.Needs[N.Row].Label.IsEmpty();}
                        HiddenWrong+=Rc.Needs.Num()!=Mind.Needs.Num()||!FeltRows;
                    }
                    // a. Stories, against values recomputed here.
                    {
                        FFolkStories St;FFolkNear::Story(Map,Vi,Near.Household,St);
                        ++Lists;
                        const int N=S.Folk.Num();
                        TArray<FFolkHouseRow> Ranked;FFolkNear::RankHouses(Map,S,Ranked);
                        auto Key=[&](int A){return Near.Household.IsValidIndex(A)&&Near.Household[A]?Near.Household[A]:-1-A;};
                        const TCHAR* StatId=nullptr; // the row's stat (folk-stats.json id), set per row below
                        int AxisId=-1;               // the row's soul axis, set per row below
                        double Centre[SoulAxes]{};   // the village's mean soul, recomputed here
                        {int Lv=0;for(const auto& F:S.Folk)if(F.Alive()){++Lv;for(int Ax=0;Ax<SoulAxes;Ax++)Centre[Ax]+=F.Soul.Q[Ax];}for(double& C2:Centre)C2/=FMath::Max(1,Lv);}
                        auto Value=[&](EStoryRead Read,int A,int64& X)->bool{
                            const auto& F=S.Folk[A];
                            auto SheetOf=[&](){TArray<FFolkStat> Sh;FolkSheet(Map,S,F,Sh);return Sh;};
                            const int32 Id=F.Life.Id;
                            auto TiesOf=[&](){int T=0;for(const auto& Tie:S.Ties)if(SlotOf.Contains(Tie.Who)){T+=Tie.Who==Id;T+=TieKind(Tie.Target)==ETieTarget::Person&&TieId(Tie.Target)==Id;}return T;};
                            auto Strongest=[&](ETieEvent On){int Best=0;bool Any=false;for(const auto& Mm:S.MemoriesOf(Id)){const int Fl=Map.Felt(Mm);if(Fl&&Mind.Memories.IsValidIndex(Mm.Row)&&Mind.Memories[Mm.Row].On==On){Any=true;Best=FMath::Max(Best,FMath::Abs(Fl));}}X=Best;return Any;};
                            switch(Read){
                            case EStoryRead::Mood: X=Map.MoodOf(S,F);return true;
                            case EStoryRead::Grief: return Strongest(ETieEvent::Bereaved);
                            case EStoryRead::Regarded: X=F.Standing;return true;
                            case EStoryRead::Resented:{X=0;for(const auto& Tie:S.Ties)if(TieKind(Tie.Target)==ETieTarget::Person&&TieId(Tie.Target)==Id)if(const int16* H=SlotOf.Find(Tie.Who))X+=Map.Regard(S,S.Folk[*H],Tie.Target,A)<0;return X>0;}
                            case EStoryRead::Hungry:{
                                int64 Sum=0;int Top=-1;
                                for(int B=0;B<N;B++)if(S.Folk[B].Alive()&&Key(B)==Key(A)){Sum+=S.Folk[B].Life.Lean;if(Top<0||S.Folk[B].Life.Lean>S.Folk[Top].Life.Lean)Top=B;}
                                X=Sum;return Sum>0&&Top==A;
                            }
                            case EStoryRead::Orphaned: return !Map.Adult(F)&&Strongest(ETieEvent::Orphaned);
                            case EStoryRead::NewParent:{
                                bool Any=false;X=0;
                                for(int B=0;B<N;B++){
                                    const auto& C=S.Folk[B];if(!C.Alive())continue;
                                    int Par=-1;for(const int16 Q:{C.Mother,C.Sire})if(Par<0&&S.Folk.IsValidIndex(Q)&&S.Folk[Q].Alive()&&(S.Folk[Q].Life.Id==C.Life.Parent||S.Folk[Q].Life.Id==C.Father))Par=Q;
                                    if(Par==A&&(!Any||C.Life.Born>X)){Any=true;X=C.Life.Born;}
                                }
                                return Any;
                            }
                            case EStoryRead::NewPair:{
                                bool Any=false;X=0;
                                const bool Partnered=S.Folk.IsValidIndex(F.Partner)&&S.Folk[F.Partner].Alive();
                                if(Partnered)for(const auto& Mm:S.MemoriesOf(Id))if(Mind.Memories.IsValidIndex(Mm.Row)&&Mind.Memories[Mm.Row].On==ETieEvent::Partnered&&Mm.About==S.Folk[F.Partner].Life.Id&&(!Any||Mm.Day>X)){Any=true;X=Mm.Day;}
                                return Any;
                            }
                            case EStoryRead::Ties: X=TiesOf();return X>0;
                            case EStoryRead::Lonely: if(!Map.Adult(F))return false;X=-int64(TiesOf())*100000+(CompanyRow>=0?Map.Need(S,F,CompanyRow):0);return true;
                            case EStoryRead::Oldest: X=Map.Age(F);return true;
                            case EStoryRead::HouseHead:{
                                if(Ranked.IsEmpty())return false;
                                const int16* Fd=SlotOf.Find(Ranked[0].House);
                                X=Ranked[0].Standing;return A==(Fd?*Fd:Ranked[0].Top);
                            }
                            case EStoryRead::Stat:{
                                const auto Sh=SheetOf();
                                for(const auto& St1:Sh)if(StatId&&R0.Sheet.Stats[St1.Row].Id==StatId){X=St1.NowPoints;return true;}
                                return false;
                            }
                            case EStoryRead::Skilled:{
                                int Top=-1;for(int T2=0;T2<Matter::TradeCount;T2++)if(F.Skill[T2]>0&&(Top<0||F.Skill[T2]>F.Skill[Top]))Top=T2;
                                if(Top<0||R0.Sheet.Ranks.IsEmpty()||F.Skill[Top]<R0.Sheet.Ranks[0].From)return false;
                                X=F.Skill[Top];return true;
                            }
                            case EStoryRead::Worn:{X=0;for(const auto& St1:SheetOf())X=FMath::Max<int64>(X,St1.InbornPoints-St1.NowPoints);return X>0;}
                            case EStoryRead::Soul: if(AxisId<0)return false;X=F.Soul.Q[AxisId];return true;
                            case EStoryRead::Unlike:{double D2=0;for(int Ax=0;Ax<SoulAxes;Ax++){const double D=F.Soul.Q[Ax]-Centre[Ax];D2+=D*D;}X=FMath::RoundToInt64(FMath::Sqrt(D2));return true;}
                            default: break;
                            }
                            return false;
                        };
                        TArray<uint8> Used;Used.Init(0,N);
                        int Next=0;
                        for(int Row=0;Row<FFolkNearLaw::StoryRows;Row++){
                            const auto& SR=FolkNearLaw.Stories[Row];
                            StatId=SR.Stat;AxisId=SR.Axis;
                            const bool Has=St.List.IsValidIndex(Next)&&St.List[Next].Row==Row;
                            int Best=-1,Free=-1;int64 BX=0,FX=0;
                            for(int A=0;A<N;A++){
                                if(!S.Folk[A].Alive())continue;
                                int64 X;if(!Value(SR.Read,A,X))continue;
                                auto Better=[&](int64 U,int64 Q){return SR.Highest?U>Q:U<Q;};
                                if(Best<0||Better(X,BX)){Best=A;BX=X;}
                                if(!Used[A]&&(Free<0||Better(X,FX))){Free=A;FX=X;}
                            }
                            if(!Has){++Skipped;SkipWrong+=Best>=0;continue;}
                            const auto& L1=St.List[Next++];
                            ++Listed;++RowsSeen[Row];
                            int64 X=0;
                            StoryWrong+=!S.Folk.IsValidIndex(L1.Slot)||!Value(SR.Read,L1.Slot,X)||X!=L1.Value||L1.Id!=S.Folk[L1.Slot].Life.Id||L1.Line.IsEmpty();
                            const int Want1=Free>=0?Free:Best;
                            Extreme+=L1.Slot!=Want1||L1.Again!=(Free<0);
                            Dupes+=Used[L1.Slot]&&!L1.Again;Agains+=L1.Again;
                            if(L1.Slot>=0&&L1.Slot<N)Used[L1.Slot]=1;
                        }
                        StoryWrong+=Next!=St.List.Num();
                    }
                    // d. Marks at the cap from today's events, words placed as the game places them (widths estimated here).
                    if(Step%4==1){
                        Near.Screen(P.FolkEye(P.FolkFitHeight,P.FolkAim),Near.Discs);
                        Near.Happenings.Reset();
                        for(const auto& E:Today){
                            if(Near.Happenings.Num()>=FolkNearLaw.HappeningsShown)break;
                            FFolkNear::FHappening H;H.E=E;H.Count=FFolkNear::Named(E,H.Ids);H.Born=Near.Clock;
                            bool Ok=H.Count>0;
                            for(int I=0;I<H.Count&&Ok;I++){const int16* Sl=SlotOf.Find(H.Ids[I]);Ok=Sl&&Near.Marks.IsValidIndex(*Sl);if(Ok){H.Slots[I]=*Sl;H.At[I]=Near.Marks[*Sl].At;}}
                            if(!Ok)continue;
                            H.Text=FolkEventWords(Map,S,E,false);
                            Near.Happenings.Add(H);
                        }
                        Illumination::FBrush Brush(1.f,1<<14);
                        TArray<FFolkNearLabel> Labels;
                        PaintHappenings(Brush,1.f,Near,P.FolkEye(P.FolkFitHeight,P.FolkAim),&Labels);
                        TArray<FBox2D> Placed;
                        for(const auto& B:Labels){
                            const float Wd=B.Text->Len()*7.f+16,Hd=22;
                            Placed.Add(FFolkNear::Settle(Placed,FBox2D(FVector2D(B.At.X,B.At.Y-Hd*.5f),FVector2D(B.At.X+Wd,B.At.Y+Hd*.5f)),Hd+2));
                        }
                        for(int I=0;I<Placed.Num();I++)for(int J=I+1;J<Placed.Num();J++)BoxOverlap+=Placed[I].Intersect(Placed[J]);
                        Boxes+=Placed.Num();CapViews+=Placed.Num()>=FolkNearLaw.HappeningsShown;
                        Near.Happenings.Reset();
                    }
                }
            }
            FString Rows;for(int Row=0;Row<FFolkNearLaw::StoryRows;Row++)Rows+=FString::Printf(TEXT(" %s=%d"),FolkNearLaw.Stories[Row].Id,RowsSeen[Row]);
            UE_LOG(LogTemp,Display,TEXT("Folk near stories lists=%lld listed=%lld wrong=%lld not_the_extreme=%lld duplicates=%lld again=%lld rows_skipped=%lld skip_wrong=%lld rows:%s"),
                Lists,Listed,StoryWrong,Extreme,Dupes,Agains,Skipped,SkipWrong,*Rows);
            UE_LOG(LogTemp,Display,TEXT("Folk near headline village_days=%lld kind_wrong=%lld death_wrong=%lld run_wrong=%lld longest_run_days=%lld sentences=%lld with_doer=%lld doer_not_first=%lld"),
                Days,KindWrong,DeathWrong,RunWrong,RunDaysMax,Sentences,Doers,DoerWrong);
            UE_LOG(LogTemp,Display,TEXT("Folk near log watched=%lld events=%lld wrong=%lld missing=%lld died_while_watched=%lld reselects=%lld reselect_wrong=%lld"),
                Watched,LogEvents,LogWrong,LogMissing,DiedWhileWatched,Resets,ResetWrong);
            UE_LOG(LogTemp,Display,TEXT("Folk near marks_placed boxes=%lld views_at_cap=%lld overlapping_pairs=%lld card_need_rows=%lld shown_felt=%lld shown_wrong=%lld label_or_rows_wrong=%lld"),
                Boxes,CapViews,BoxOverlap,NeedRows,ShownRows,ShownWrong,HiddenWrong);
            TestTrue(TEXT("Stories: every listed person fits its row and is its best fit not already listed; a row is skipped only when nobody fits"),
                Lists>=20&&Listed>0&&!StoryWrong&&!Extreme&&!Dupes&&!SkipWrong);
            TestTrue(TEXT("Headline: counts equal the day list by kind, deaths named with age and cause, running totals equal the days since the rate was raised"),
                Days>=20&&!KindWrong&&!DeathWrong&&!RunWrong&&RunDaysMax>=4);
            TestTrue(TEXT("Every sentence names its doer first"),Doers>0&&!DoerWrong);
            TestTrue(TEXT("Log: every event naming the watched person since selection, once, newest first, nothing else; a reselect starts again"),
                Watched>=40&&LogEvents>0&&!LogWrong&&!LogMissing&&Resets>0&&!ResetWrong);
            TestTrue(TEXT("Mark words at the cap never overlap"),Boxes>0&&CapViews>0&&!BoxOverlap);
            TestTrue(TEXT("Card needs: shown rows are exactly those the needs file marks felt, each with its label"),NeedRows>0&&ShownRows>0&&!ShownWrong&&!HiddenWrong);
        }
    }
    // r. Circles, the groups that ties already make. Two villages aged CircleYears local years and the live map's first eight,
    // each stepped CircleDays days. The test recomputes the circles by its own walk (every pair of the living, both regards,
    // label propagation written here), checks the panel's numbers, identity and events by membership, and reports what the
    // circles look like.
    {
        constexpr int CircleYears=20,CircleDays=40;
        const auto Kept=P.Folk;
        ON_SCOPE_EXIT{P.Folk=Kept;P.FolkVisit=-1;P.FolkNear.Reset();};
        FFolkMap AgedMap;AgedMap.Found(P,2,Members);AgedMap.Advance(CircleYears*P.Folk->DaysPerYear);
        const auto& Lw=FolkNearLaw;
        int64 Checked=0,CircleWrong=0,OfWrong=0,EdgeWrong=0,EdgeMissing=0,Twice=0,SumWrong=0,Again=0,OrderWrong=0;
        int64 PanelWrong=0,HubWrong=0,LeanWrong=0,HungryWrong=0,LinkWrong=0,Panels=0,Linked=0,CallingWrong=0,StatWrong=0,Callings=0;
        int64 Keeps=0,KeepWrong=0,EventsSeen=0,EventWrong=0,EventMissing=0;int EventKinds[int(ECircleEvent::Count)]{};
        bool BytesSame=true;
        // e. What circles look like.
        struct FSet{FString Name;int Villages=0,Living=0,Circles=0,Alone=0,OneHouse=0,Blobs=0,Largest=0;TArray<int> Sizes;TArray<int> Lives;int Lasted=0;
            int Leans=0,Beyond=0;double RealGap=0,RandomGap=0;};
        FSet Sets[2];Sets[0].Name=TEXT("aged");Sets[1].Name=TEXT("live");
        // The independent recomputation: every pair of the living, label propagation by this walk, parts, the filter.
        auto Expect=[&](const FFolkMap& Map,int Vi,TConstArrayView<int32> Household,TArray<TArray<int32>>& Out,TArray<TPair<int32,int32>>& Edges){
            const auto& S=Map.Villages[Vi];
            const int Close=Map.Catalogue().Ties.Close;
            TArray<int> Live;for(int A=0;A<S.Folk.Num();A++)if(S.Folk[A].Alive())Live.Add(A);
            Live.Sort([&](int A,int B){return S.Folk[A].Life.Id<S.Folk[B].Life.Id;});
            TMap<int,TArray<TPair<int,int>>> Nb;
            for(int I=0;I<Live.Num();I++)for(int J=I+1;J<Live.Num();J++){
                const auto& A=S.Folk[Live[I]];const auto& B=S.Folk[Live[J]];
                const int Ab=Map.Regard(S,A,TieTarget(ETieTarget::Person,B.Life.Id),Live[J]),Ba=Map.Regard(S,B,TieTarget(ETieTarget::Person,A.Life.Id),Live[I]);
                if(Ab<Close||Ba<Close)continue;
                Nb.FindOrAdd(Live[I]).Add({Live[J],FMath::Min(Ab,Ba)});Nb.FindOrAdd(Live[J]).Add({Live[I],FMath::Min(Ab,Ba)});
                Edges.Add({FMath::Min(A.Life.Id,B.Life.Id),FMath::Max(A.Life.Id,B.Life.Id)});
            }
            TMap<int,int32> Lab;for(const int A:Live)Lab.Add(A,S.Folk[A].Life.Id);
            for(int Round=0;Round<Lw.CircleRounds;Round++){
                bool Changed=false;
                for(const int A:Live){
                    const auto* List=Nb.Find(A);if(!List)continue;
                    TMap<int32,int64> W;for(const auto& E:*List)W.FindOrAdd(Lab[E.Key])+=E.Value;
                    int32 Best=Lab[A];int64 Top=-1;
                    TArray<int32> Keys;W.GetKeys(Keys);Keys.Sort();
                    for(const int32 K:Keys)if(W[K]>Top){Top=W[K];Best=K;}
                    if(Best!=Lab[A]){Lab[A]=Best;Changed=true;}
                }
                if(!Changed)break;
            }
            TSet<int> Done;
            for(const int A:Live){
                if(Done.Contains(A))continue;
                TArray<int> Part,Stack{A};Done.Add(A);
                while(Stack.Num()){const int Q=Stack.Pop();Part.Add(Q);if(const auto* List=Nb.Find(Q))for(const auto& E:*List)if(!Done.Contains(E.Key)&&Lab[E.Key]==Lab[A]){Done.Add(E.Key);Stack.Add(E.Key);}}
                TSet<int32> Homes;for(const int Q:Part)Homes.Add(Household.IsValidIndex(Q)&&Household[Q]?Household[Q]:-1-Q);
                if(Part.Num()<Lw.CircleMinPeople||Homes.Num()<Lw.CircleMinHouseholds)continue;
                TArray<int32> Ids;for(const int Q:Part)Ids.Add(S.Folk[Q].Life.Id);Ids.Sort();Out.Add(Ids);
            }
            Out.Sort([](const TArray<int32>& A,const TArray<int32>& B){return A[0]<B[0];});
        };
        auto Lists=[](const FFolkCircles& C){TArray<TArray<int32>> L;for(const auto& X:C.List)L.Add(X.Ids);L.Sort([](const TArray<int32>& A,const TArray<int32>& B){return A[0]<B[0];});return L;};
        FRandomStream Draw(20261219); // the test's own stream, for the chance comparison only
        for(int Set=0;Set<2;Set++){
            FFolkMap W=Set==0?AgedMap:FFolkMap(*Kept);
            const int Count=FMath::Min(Set==0?2:8,W.Villages.Num());
            TArray<FFolkCircles> Mine;Mine.SetNum(Count);
            TMap<int32,TPair<int,int>> Life[8]; // circle id -> first and last day seen
            for(int Day=0;Day<CircleDays;Day++){
                if(Day)W.Advance(W.Day+1);
                P.Folk=MakeShared<FFolkMap>(W);
                const auto& Map=*P.Folk;
                const bool Deep=Day%10==0; // the brute-force recomputation on these days
                // Read-only: the saved bytes before and after every village's circles are built.
                TArray<uint8> Before;if(Deep)Before=Bytes(*P.Folk);
                TArray<TArray<int32>> Homes;Homes.SetNum(Count);
                for(int Vi=0;Vi<Count;Vi++){
                    if(!Visit(Vi))continue;
                    Homes[Vi]=P.FolkNear->Household;
                    const FFolkCircles Prev=Mine[Vi];
                    FFolkNear::Circle(Map,Vi,Homes[Vi],Mine[Vi]);
                    const auto& C=Mine[Vi];
                    const auto& S=Map.Villages[Vi];
                    const int Close=Map.Catalogue().Ties.Close,Resent=Map.Catalogue().Ties.Resent;
                    // b. Every edge has both regards at or above close; nobody in two; sizes and loners sum to the living.
                    for(const auto& E:C.Edges){
                        EdgeWrong+=Map.Regard(S,S.Folk[E.A],TieTarget(ETieTarget::Person,S.Folk[E.B].Life.Id),E.B)<Close||Map.Regard(S,S.Folk[E.B],TieTarget(ETieTarget::Person,S.Folk[E.A].Life.Id),E.A)<Close;
                    }
                    TSet<int32> Seen;int Sum=C.Alone;
                    for(int I=0;I<C.List.Num();I++){Sum+=C.List[I].Members.Num();for(const int16 Q:C.List[I].Members){Twice+=Seen.Contains(S.Folk[Q].Life.Id);Seen.Add(S.Folk[Q].Life.Id);OfWrong+=C.Of[Q]!=I;}}
                    SumWrong+=Sum!=S.Living;
                    for(const auto& X:C.List){auto& L2=Life[Vi].FindOrAdd(X.Id,{Day,Day});L2.Value=Day;}
                    // c. Identity and events by membership against the previous day's circles.
                    if(Day){
                        auto Shared=[&](const TArray<int32>& A,const TArray<int32>& B){int K=0;for(const int32 Id:A)K+=B.Contains(Id);return K;};
                        auto Enough=[&](int K,int Of){return K>=FMath::Max(Lw.CircleEventPeople,FMath::CeilToInt(Lw.CircleEventShare*Of));};
                        // An old circle whose best new circle keeps more than half of it, and is that new circle's best old, keeps its id.
                        for(const auto& O:Prev.List){
                            int Best=-1,Most=0;for(int I=0;I<C.List.Num();I++){const int K=Shared(O.Ids,C.List[I].Ids);if(K>Most){Most=K;Best=I;}}
                            if(Best<0||Most*2<=O.Ids.Num())continue;
                            int BackMost=0,Back=-1;for(const auto& O2:Prev.List){const int K=Shared(O2.Ids,C.List[Best].Ids);if(K*2>O2.Ids.Num()&&(K>BackMost||(K==BackMost&&O2.Id<Prev.List[Back].Id))){BackMost=K;Back=&O2-Prev.List.GetData();}}
                            if(Back<0||Prev.List[Back].Id!=O.Id)continue;
                            ++Keeps;KeepWrong+=C.List[Best].Id!=O.Id;
                        }
                        // Every carried id keeps more than half of its old members.
                        for(const auto& N:C.List){const int O=Prev.Find(N.Id);if(O>=0)KeepWrong+=Shared(Prev.List[O].Ids,N.Ids)*2<=Prev.List[O].Ids.Num();}
                        // Events recomputed: splits, merges, new, ended.
                        TArray<TPair<int,int32>> Want;
                        for(const auto& O:Prev.List){
                            int Parts=0,Any=0;for(const auto& N:C.List)if(Enough(Shared(O.Ids,N.Ids),O.Ids.Num())){++Parts;++Any;}
                            if(Parts>=2)Want.Add({int(ECircleEvent::Split),O.Id});
                            if(!Any&&C.Find(O.Id)<0)Want.Add({int(ECircleEvent::Ended),O.Id});
                        }
                        for(const auto& N:C.List){
                            int Parts=0;bool Seeded=false;
                            for(const auto& O:Prev.List){const int K=Shared(O.Ids,N.Ids);Parts+=Enough(K,O.Ids.Num());Seeded|=Enough(K,N.Ids.Num());}
                            if(Parts>=2)Want.Add({int(ECircleEvent::Merged),N.Id});
                            if(Prev.Find(N.Id)<0&&!Seeded)Want.Add({int(ECircleEvent::New),N.Id});
                        }
                        TArray<TPair<int,int32>> Got;for(const auto& E:C.Events)if(E.Day==Map.Day)Got.Add({int(E.Kind),E.Circle});
                        EventsSeen+=Got.Num();
                        for(const auto& G:Got){EventWrong+=!Want.Contains(G);++EventKinds[G.Key];}
                        for(const auto& Wt:Want)EventMissing+=!Got.Contains(Wt);
                    }
                    if(!Deep)continue;
                    // a. The circles equal the recomputation; a second build gives the same.
                    TArray<TArray<int32>> Want;TArray<TPair<int32,int32>> WantEdges;Expect(Map,Vi,Homes[Vi],Want,WantEdges);
                    ++Checked;
                    CircleWrong+=Lists(C)!=Want;
                    {
                        TArray<TPair<int32,int32>> Got;for(const auto& E:C.Edges)Got.Add({FMath::Min(S.Folk[E.A].Life.Id,S.Folk[E.B].Life.Id),FMath::Max(S.Folk[E.A].Life.Id,S.Folk[E.B].Life.Id)});
                        Got.Sort([](const TPair<int32,int32>& A,const TPair<int32,int32>& B){return A.Key!=B.Key?A.Key<B.Key:A.Value<B.Value;});
                        WantEdges.Sort([](const TPair<int32,int32>& A,const TPair<int32,int32>& B){return A.Key!=B.Key?A.Key<B.Key:A.Value<B.Value;});
                        EdgeMissing+=Got!=WantEdges;
                    }
                    {FFolkCircles Fresh;FFolkNear::Circle(Map,Vi,Homes[Vi],Fresh);Again+=Lists(Fresh)!=Lists(C);}
                    // d. The panel's numbers.
                    double Mean[SoulAxes]{};int Lv=0;
                    for(const auto& F:S.Folk)if(F.Alive()){++Lv;for(int A=0;A<SoulAxes;A++)Mean[A]+=F.Soul.Q[A];}
                    for(double& A:Mean)A/=FMath::Max(1,Lv);
                    TMap<int32,int16> SlotOf;for(int A=0;A<S.Folk.Num();A++)if(S.Folk[A].Alive())SlotOf.Add(S.Folk[A].Life.Id,int16(A));
                    for(const auto& X:C.List){
                        ++Panels;
                        TSet<int32> Houses;double Mood=0,Soul[SoulAxes]{};
                        for(const int32 Id:X.Ids){const auto& F=S.Folk[SlotOf[Id]];Houses.Add(F.House);Mood+=Map.MoodOf(S,F);for(int A=0;A<SoulAxes;A++)Soul[A]+=F.Soul.Q[A];}
                        PanelWrong+=X.Members.Num()!=X.Ids.Num()||X.Houses!=Houses.Num()||!FMath::IsNearlyEqual(X.Mood,Mood/X.Ids.Num(),1e-9);
                        // Hub: the most close regard from the others in the circle (edges inside), of equals the lowest id.
                        int32 Hub=0;int64 HubIn=-1;
                        for(const int32 Id:X.Ids){
                            int64 In=0;
                            for(const int32 O:X.Ids)if(O!=Id){
                                const int16 A=SlotOf[O],B=SlotOf[Id];
                                const int Ab=Map.Regard(S,S.Folk[A],TieTarget(ETieTarget::Person,Id),B),Ba=Map.Regard(S,S.Folk[B],TieTarget(ETieTarget::Person,O),A);
                                if(Ab>=Close&&Ba>=Close)In+=Ab;
                            }
                            if(In>HubIn){HubIn=In;Hub=Id;}
                        }
                        HubWrong+=S.Folk[X.Hub].Life.Id!=Hub;
                        // Leanings: the two axes of largest absolute difference from the village mean.
                        TArray<int> Axes;for(int A=0;A<SoulAxes;A++)Axes.Add(A);
                        Axes.Sort([&](int A,int B){const double Da=FMath::Abs(Soul[A]/X.Ids.Num()-Mean[A]),Db=FMath::Abs(Soul[B]/X.Ids.Num()-Mean[B]);return Da!=Db?Da>Db:A<B;});
                        LeanWrong+=X.Lean[0]!=Axes[0]||X.Lean[1]!=Axes[1]||!FMath::IsNearlyEqual(X.LeanBy[0],Soul[Axes[0]]/X.Ids.Num()-Mean[Axes[0]],1e-6);
                        // Hungriest household: the household with the most unfed days inside the circle (of equals the lowest key).
                        TMap<int32,int> Unfed;for(const int32 Id:X.Ids){const int16 Q=SlotOf[Id];Unfed.FindOrAdd(Homes[Vi].IsValidIndex(Q)&&Homes[Vi][Q]?Homes[Vi][Q]:-1-Q)+=S.Folk[Q].Life.Lean;}
                        int Top=0;for(const auto& U:Unfed)Top=FMath::Max(Top,U.Value);
                        HungryWrong+=X.Unfed!=Top||(Top>0)!=(X.Hungry>=0);
                        // The commonest calling (members with one; of equals the lowest trade) and the stat furthest from the village.
                        {
                            const auto& Sh=Map.Catalogue().Sheet;
                            TMap<int,int> Trades;
                            for(const int32 Id:X.Ids){const auto& F=S.Folk[SlotOf[Id]];int Top2=-1;for(int T2=0;T2<Matter::TradeCount;T2++)if(F.Skill[T2]>0&&(Top2<0||F.Skill[T2]>F.Skill[Top2]))Top2=T2;
                                if(Top2>=0&&Sh.Ranks.Num()&&F.Skill[Top2]>=Sh.Ranks[0].From)++Trades.FindOrAdd(Top2);}
                            int WantT=-1,WantN=0;for(const auto& Tr:Trades)if(Tr.Value>WantN||(Tr.Value==WantN&&Tr.Key<WantT)){WantT=Tr.Key;WantN=Tr.Value;}
                            CallingWrong+=X.Calling!=WantT||X.CallingCount!=WantN;
                            const int Rows=Sh.Stats.Num();
                            TArray<double> Vill,Inside;Vill.Init(0,Rows);Inside.Init(0,Rows);int Lv2=0;
                            TArray<FFolkStat> One;
                            for(const auto& F:S.Folk)if(F.Alive()){++Lv2;FolkSheet(Map,S,F,One);for(int K=0;K<Rows;K++)Vill[K]+=One[K].NowPoints;}
                            for(const int32 Id:X.Ids){FolkSheet(Map,S,S.Folk[SlotOf[Id]],One);for(int K=0;K<Rows;K++)Inside[K]+=One[K].NowPoints;}
                            int Far=-1;double FarBy=0;
                            for(int K=0;K<Rows;K++){const double D=Inside[K]/X.Ids.Num()-Vill[K]/FMath::Max(1,Lv2);if(Far<0||FMath::Abs(D)>FMath::Abs(FarBy)){Far=K;FarBy=D;}}
                            StatWrong+=X.Stat!=Far||!FMath::IsNearlyEqual(X.StatBy,FarBy,1e-6);
                            Callings+=WantT>=0;
                        }
                    }
                    // Warm and cold across pairs of circles, from every directed pair of the living.
                    {
                        TMap<uint32,TPair<int,int>> Want2;
                        for(int A=0;A<S.Folk.Num();A++)for(int B=0;B<S.Folk.Num();B++){
                            if(A==B||!S.Folk[A].Alive()||!S.Folk[B].Alive()||C.Of[A]<0||C.Of[B]<0||C.Of[A]==C.Of[B])continue;
                            const int R=Map.Regard(S,S.Folk[A],TieTarget(ETieTarget::Person,S.Folk[B].Life.Id),B);
                            const uint32 K=uint32(FMath::Min(C.Of[A],C.Of[B]))<<16|uint32(FMath::Max(C.Of[A],C.Of[B]));
                            if(R>=Close)Want2.FindOrAdd(K).Key++;else if(R<=Resent)Want2.FindOrAdd(K).Value++;
                        }
                        LinkWrong+=Want2.Num()!=C.Links.Num();
                        for(const auto& Lk:C.Links){const auto* Wn=Want2.Find(uint32(Lk.A)<<16|uint32(Lk.B));LinkWrong+=!Wn||Wn->Key!=Lk.Warm||Wn->Value!=Lk.Cold;++Linked;}
                    }
                    // e. On the first day: sizes, loners, one-house circles, leanings against random circles of the same size.
                    if(Day==0){
                        auto& St=Sets[Set];
                        ++St.Villages;St.Living+=S.Living;St.Circles+=C.List.Num();St.Alone+=C.Alone;St.Blobs+=C.Blob;
                        TArray<int> Living;for(int A=0;A<S.Folk.Num();A++)if(S.Folk[A].Alive())Living.Add(A);
                        for(const auto& X:C.List){
                            St.Sizes.Add(X.Members.Num());St.OneHouse+=X.Houses==1;St.Largest=FMath::Max(St.Largest,X.Members.Num());
                            auto Gap=[&](TConstArrayView<int16> Who){double Best=0;for(int A=0;A<SoulAxes;A++){double Sm=0;for(const int16 Q:Who)Sm+=S.Folk[Q].Soul.Q[A];Best=FMath::Max(Best,FMath::Abs(Sm/Who.Num()-Mean[A]));}return Best;};
                            const double Real=Gap(X.Members);
                            int Above=0;double RandSum=0;
                            for(int T=0;T<200;T++){
                                TArray<int16> Pick;TArray<int> Pool=Living;
                                for(int K=0;K<X.Members.Num();K++){const int J=Draw.RandRange(K,Pool.Num()-1);Swap(Pool[K],Pool[J]);Pick.Add(int16(Pool[K]));}
                                const double G=Gap(Pick);RandSum+=G;Above+=G>=Real;
                            }
                            ++St.Leans;St.Beyond+=Above<10; // beyond chance at 5%
                            St.RealGap+=Real;St.RandomGap+=RandSum/200;
                        }
                    }
                    // Order of visits: the same circles built in reverse village order with fresh state.
                    if(Day==0&&Vi==Count-1){
                        for(int Vj=Count-1;Vj>=0;Vj--){FFolkCircles Fresh;FFolkNear::Circle(Map,Vj,Homes[Vj],Fresh);OrderWrong+=Lists(Fresh)!=Lists(Mine[Vj]);}
                    }
                }
                if(Deep)BytesSame&=Before==Bytes(*P.Folk);
            }
            for(int Vi=0;Vi<Count;Vi++)for(const auto& L2:Life[Vi]){
                // Lifetimes of the circles that ended before the last day (first seen after day 0 or not: days seen).
                if(L2.Value.Value<CircleDays-1)Sets[Set].Lives.Add(L2.Value.Value-L2.Value.Key+1);else ++Sets[Set].Lasted;
            }
        }
        for(const auto& St:Sets){
            TArray<int> Sz=St.Sizes;Sz.Sort();TArray<int> Lv=St.Lives;Lv.Sort();
            UE_LOG(LogTemp,Display,TEXT("Folk near circles_shape set=%s villages=%d living=%d circles=%d sizes_min=%d median=%d max=%d alone=%d (%.1f%%) one_house=%d several_houses=%d blobs=%d ended_within_%d_days=%d lifetime_median_days=%d lasted_all=%d leaning_real=%.1f random_same_size=%.1f beyond_chance_5pct=%d of %d"),
                *St.Name,St.Villages,St.Living,St.Circles,Sz.Num()?Sz[0]:0,Sz.Num()?Sz[Sz.Num()/2]:0,St.Largest,St.Alone,100.*St.Alone/FMath::Max(1,St.Living),St.OneHouse,St.Circles-St.OneHouse,St.Blobs,
                CircleDays,Lv.Num(),Lv.Num()?Lv[Lv.Num()/2]:0,St.Lasted,St.RealGap/FMath::Max(1,St.Leans),St.RandomGap/FMath::Max(1,St.Leans),St.Beyond,St.Leans);
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near circles checked=%lld wrong=%lld edges_wrong=%lld edges_missing=%lld in_two=%lld of_wrong=%lld sum_wrong=%lld second_build_differs=%lld visit_order_differs=%lld identical_bytes=%d"),
            Checked,CircleWrong,EdgeWrong,EdgeMissing,Twice,OfWrong,SumWrong,Again,OrderWrong,BytesSame);
        UE_LOG(LogTemp,Display,TEXT("Folk near circles_identity kept=%lld keep_wrong=%lld events=%lld (split %d, merged %d, new %d, ended %d) wrong=%lld missing=%lld"),
            Keeps,KeepWrong,EventsSeen,EventKinds[0],EventKinds[1],EventKinds[2],EventKinds[3],EventWrong,EventMissing);
        UE_LOG(LogTemp,Display,TEXT("Folk near circles_panel circles=%lld wrong=%lld hub_wrong=%lld lean_wrong=%lld hungry_wrong=%lld circle_pairs=%lld link_wrong=%lld with_a_calling=%lld calling_wrong=%lld stat_wrong=%lld"),
            Panels,PanelWrong,HubWrong,LeanWrong,HungryWrong,Linked,LinkWrong,Callings,CallingWrong,StatWrong);
        TestTrue(TEXT("Circles equal the recomputation from every pair's regard, on a second build and in any village order"),Checked>=40&&!CircleWrong&&!EdgeMissing&&!Again&&!OrderWrong);
        TestTrue(TEXT("Every edge is close both ways; nobody is in two circles; circles and loners sum to the living"),!EdgeWrong&&!Twice&&!OfWrong&&!SumWrong);
        TestTrue(TEXT("A circle keeping most of its members keeps its id; every reported split, merge, new and ended circle is true by membership"),Keeps>0&&!KeepWrong&&!EventWrong&&!EventMissing);
        TestTrue(TEXT("Circle panel numbers equal recomputation"),Panels>0&&!PanelWrong&&!HubWrong&&!LeanWrong&&!HungryWrong&&!LinkWrong&&!CallingWrong&&!StatWrong);
        TestTrue(TEXT("Building circles leaves the saved bytes identical"),BytesSame);
    }
    // s. The self on the circles: the sheet and calling on the card, felt needs and the mood word, esteem in lines, cores and
    // the card's esteemers, colour by a stat, the view's stat reads, visits in the day's accounting; two villages aged
    // SelfYears local years and the live map's first eight.
    {
        constexpr int SelfYears=20;
        const auto Kept=P.Folk;
        ON_SCOPE_EXIT{P.Folk=Kept;P.FolkVisit=-1;P.FolkNear.Reset();};
        FFolkMap AgedSelf;AgedSelf.Found(P,2,Members);AgedSelf.Advance(SelfYears*P.Folk->DaysPerYear);
        int64 Persons2=0,SheetWrong=0,WhyWrong=0,CallingWrong=0,Lowered=0,Called=0,MoodWordWrong=0,NeedLabelWrong=0;
        int64 WebLines=0,EsteemLines=0,EsteemWrong=0,EsteemersWrong=0,Esteemers=0,Deeds=0,DeedWrong=0,StandingWrong=0;
        int64 CoresPainted=0,CoresWrong=0,CoresMissing=0,CoreViews=0;
        int64 StatValues=0,StatValueWrong=0,StatBandWrong=0,StatColourWrong=0;int StatSteps[FFolkNearLaw::ScaleStops]{};int StatLo=1000,StatHi=-1000;
        int64 Visits=0,VisitsInHeadline=0,VisitsLogged=0,VisitNamedWrong=0;
        bool SelfBytes=true;
        const FString FarWords=TEXT("fed ");int64 FarSides=0;
        for(int Set=0;Set<2;Set++){
            P.Folk=MakeShared<FFolkMap>(Set==0?AgedSelf:*Kept);
            const auto& Map=*P.Folk;
            const auto& R=Map.Catalogue();
            const TArray<uint8> Before=Bytes(*P.Folk);
            const int Count=FMath::Min(Set==0?2:8,Map.Villages.Num());
            for(int Vi=0;Vi<Count;Vi++){
                if(!Visit(Vi))continue;
                auto& Near=*P.FolkNear;
                const auto& S=Map.Villages[Vi];
                TMap<int32,int16> SlotOf;for(int A=0;A<S.Folk.Num();A++)if(S.Folk[A].Alive())SlotOf.Add(S.Folk[A].Life.Id,int16(A));
                for(int A=0;A<S.Folk.Num();A++){
                    const auto& F=S.Folk[A];
                    if(!F.Alive())continue;
                    ++Persons2;
                    // a. The card's sheet, reasons and calling against the simulation's functions; b. the mood word, need labels.
                    FFolkRecall Rc;FFolkNear::Recalls(Map,Vi,A,Rc);
                    TArray<FFolkStat> Want;FolkSheet(Map,S,F,Want);
                    SheetWrong+=Rc.Sheet.Num()!=Want.Num()||Rc.Why.Num()!=Want.Num();
                    for(int K=0;K<Want.Num()&&K<Rc.Sheet.Num()&&K<Rc.Why.Num();K++){
                        const auto& G=Rc.Sheet[K];const auto& W=Want[K];
                        SheetWrong+=G.Row!=W.Row||G.InbornPoints!=W.InbornPoints||G.NowPoints!=W.NowPoints||G.Mark!=W.Mark||G.Costs!=W.Costs;
                        const bool Low=W.NowPoints<W.InbornPoints;Lowered+=Low;
                        WhyWrong+=Rc.Why[K]!=(Low?FolkStatWhy(Map,S,F,W):FString())||(Low&&Rc.Why[K].IsEmpty());
                    }
                    const FString Calling=FolkCalling(R,F);
                    CallingWrong+=Rc.Calling!=Calling;Called+=!Calling.IsEmpty();
                    MoodWordWrong+=Rc.Mood!=Map.MoodOf(S,F)||Rc.MoodWord!=FolkMoodWord(R,Map.MoodOf(S,F));
                    for(const auto& N:Rc.Needs)NeedLabelWrong+=N.Shown!=R.Mind.Needs[N.Row].Felt||(N.Shown&&R.Mind.Needs[N.Row].Label.IsEmpty());
                    // d. Esteem: every line's esteem part against the tie's, by a walk of the tie list here; the three who esteem them most.
                    if(A%3)continue; // a third of the people for the web (the walk below is over every tie)
                    FFolkWeb Wb;FFolkNear::Webs(Map,Vi,A,Wb);
                    StandingWrong+=Wb.Standing!=F.Standing;
                    const int32 Me=F.Life.Id,Toward=TieTarget(ETieTarget::Person,Me);
                    TArray<TPair<int,int16>> Toward3; // esteem, slot
                    int Expected=0;
                    for(const auto& T:S.Ties){
                        const int16* H=SlotOf.Find(T.Who);
                        if(!H)continue;
                        if(T.Who==Me&&TieKind(T.Target)==ETieTarget::Person){
                            const int16* To=SlotOf.Find(TieId(T.Target));if(!To||*To==A)continue;
                            ++Expected;
                            const auto* L1=Wb.Lines.FindByPredicate([&](const FFolkWeb::FLine& Ln){return !Ln.Theirs&&Ln.To==*To;});
                            EsteemWrong+=!L1||L1->Esteem!=TieEsteem(Map.Stored(F,T),T.Share);EsteemLines+=L1&&L1->Esteem>0;
                        }else if(T.Target==Toward&&*H!=A){
                            ++Expected;
                            const int E=TieEsteem(Map.Stored(S.Folk[*H],T),T.Share);
                            const auto* L1=Wb.Lines.FindByPredicate([&](const FFolkWeb::FLine& Ln){return Ln.Theirs&&Ln.To==*H;});
                            EsteemWrong+=!L1||L1->Esteem!=E;EsteemLines+=L1&&L1->Esteem>0;
                            if(E>0)Toward3.Add({E,*H});
                        }
                    }
                    WebLines+=Wb.Lines.Num();EsteemWrong+=Wb.Lines.Num()!=Expected;
                    Toward3.Sort([](const TPair<int,int16>& X,const TPair<int,int16>& Y){return X.Key!=Y.Key?X.Key>Y.Key:X.Value<Y.Value;});
                    const int Top=FMath::Min(Toward3.Num(),FolkNearLaw.CardEsteemers);
                    EsteemersWrong+=Wb.Esteemers.Num()!=Top;
                    for(int K=0;K<Top&&K<Wb.Esteemers.Num();K++){
                        ++Esteemers;
                        EsteemersWrong+=Wb.Esteemers[K].Slot!=Toward3[K].Value||Wb.Esteemers[K].Esteem!=Toward3[K].Key;
                        // The deed: the esteemer's strongest felt memory about them from a row with an esteem tie row; latest of equals.
                        const auto& By=S.Folk[Toward3[K].Value];
                        const FFolkMemory* Deed=nullptr;int Strong=0;
                        for(const auto& Mm:S.MemoriesOf(By.Life.Id)){
                            if(Mm.About!=Me||!R.Mind.Memories.IsValidIndex(Mm.Row))continue;
                            const auto& Row=R.Mind.Memories[Mm.Row];
                            bool Esteem=false;
                            for(const auto& Ev:R.Ties.Events)Esteem|=Ev.On==Row.On&&Ev.Holder==Row.Holder&&Ev.Toward==ETieToward::Other&&Ev.Esteem>0;
                            if(!Esteem||Row.About!=EMemoryAbout::Other)continue;
                            const int Fl=FMath::Abs(Map.Felt(By,Mm));
                            if(!Deed||Fl>Strong||(Fl==Strong&&Mm.Day>Deed->Day)){Deed=&Mm;Strong=Fl;}
                        }
                        const FString WantDeed=Deed?FolkRememberedBy(R,S,*Deed,*FolkName(R,S,By.Life.Id,false)):FString();
                        DeedWrong+=Wb.Esteemers[K].Deed!=WantDeed;Deeds+=!WantDeed.IsEmpty();
                    }
                    // Cores: with regard lines drawn, each painted core is a warm line with esteem, as wide as its share; every such
                    // line with both ends in view has one.
                    if(A%30==0){
                        P.FolkPerson=A;
                        Near.Web=Wb;FFolkNear::Family(Map,Vi,A,Near.Kin);
                        Near.Screen(P.FolkEye(P.FolkFitHeight,P.FolkAim),Near.Discs);
                        Illumination::FBrush Brush(1.f,1<<16);
                        FFolkNearPainted Out;
                        PaintFolkNear(Brush,1.f,FVector2D(1280,720),Near,&Near.Kin,-1,EFolkLines::Regard,&Near.Web,&Out);
                        ++CoreViews;
                        TSet<int> Seen;
                        for(const auto& C:Out.Cores){
                            ++CoresPainted;
                            if(!Wb.Lines.IsValidIndex(C.Key)){++CoresWrong;continue;}
                            const auto& Ln=Wb.Lines[C.Key];
                            const float T1=float(FMath::Min(1.,FMath::Abs(Ln.Regard)/double(R.Ties.Max)));
                            const float Width=FMath::Lerp(FolkNearLaw.WebMinU,FolkNearLaw.WebU,T1);
                            CoresWrong+=Ln.Regard<=0||Ln.Esteem<=0||!FMath::IsNearlyEqual(C.Value,FMath::Clamp(Width*float(Ln.Esteem)/Ln.Regard,FolkNearLaw.EsteemMinU,Width),1e-4f);
                            Seen.Add(C.Key);
                        }
                        TSet<int32> InView;for(const auto& D:Near.Discs)InView.Add(D.Slot);
                        for(int I=0;I<Wb.Lines.Num();I++)if(Wb.Lines[I].Regard>0&&Wb.Lines[I].Esteem>0&&InView.Contains(A)&&InView.Contains(Wb.Lines[I].To))CoresMissing+=!Seen.Contains(I);
                        P.FolkPerson=-1;
                    }
                }
                // f. Colour by each stat: values are the sheet's points now, each band holds its values, the colour is its step's.
                {
                    const auto& Sh=R.Sheet;
                    Near.Tint=EFolkTint::Stat;
                    for(int K=0;K<Sh.Stats.Num();K++){
                        Near.StatPick=K;Near.ShadedTint=EFolkTint::None;
                        Near.Shade(Map,EFolkTint::Stat,-1);
                        const int Mid=FMath::RoundToInt(Sh.Stats[K].Points);
                        for(int A=0;A<S.Folk.Num()&&A<Near.Value.Num();A++){
                            if(!S.Folk[A].Alive())continue;
                            TArray<FFolkStat> One;FolkSheet(Map,S,S.Folk[A],One);
                            const int X=One[K].NowPoints;
                            ++StatValues;StatValueWrong+=Near.Value[A]!=X||!Near.Holds[A];
                            int Band=0;while(Band+1<FFolkNearLaw::ScaleStops&&X>=Mid+FolkNearLaw.StatCuts[Band])++Band;
                            StatBandWrong+=Near.Band(Near.Value[A])!=Band;++StatSteps[Band];
                            StatColourWrong+=FolkDiscColour(Near,A)!=FolkNearLaw.StatScale[Band];
                            StatLo=FMath::Min(StatLo,X);StatHi=FMath::Max(StatHi,X);
                        }
                    }
                    Near.Tint=EFolkTint::House;
                }
                // c. Visits: today's visit events count in the headline, name both people (marks) and reach both people's logs.
                {
                    const auto Today=S.LatestDayEvents();
                    FFolkHeadline H;FFolkNear::Headlines(Map,Vi,0,H);
                    int Day=0;
                    for(const auto& E:Today)if(E.Kind==EFolkEvent::Visited){
                        ++Day;
                        int32 Ids[2];const int Nm=FFolkNear::Named(E,Ids);
                        VisitNamedWrong+=Nm!=2||Ids[0]!=E.Who||Ids[1]!=E.Whom;
                        if(const int16* Sl=SlotOf.Find(E.Who)){
                            FFolkLog Lg;Lg.Map=nullptr;FFolkNear::Logs(Map,Vi,*Sl,Lg);
                            VisitsLogged+=Lg.Events.ContainsByPredicate([&](const FFolkEvent& X){return X.Kind==EFolkEvent::Visited&&X.Who==E.Who&&X.Whom==E.Whom;});
                        }
                    }
                    Visits+=Day;VisitsInHeadline+=H.Count[int(EFolkEvent::Visited)];
                    VisitNamedWrong+=H.Count[int(EFolkEvent::Visited)]!=Day;
                }
            }
            SelfBytes&=Before==Bytes(*P.Folk);
        }
        // a. Source scan: in the view's files, stat reads (the sheet, its points, the picked stat) stand only in the functions
        // that read for drawing: the card, the stories, the circles, the colour by a stat, the legend and the panel.
        int StatReads=0;FString StatOutside;
        {
            const TCHAR* Tokens[]={TEXT("FolkSheet("),TEXT("NowPoints"),TEXT("InbornPoints"),TEXT("Sheet.Stats"),TEXT("FolkCalling"),TEXT("FolkStatWhy")};
            const TCHAR* Allowed[]={TEXT("Recalls"),TEXT("Shade"),TEXT("Story"),TEXT("Circle"),TEXT("DrawFolkNear"),TEXT("TickFolkNear"),TEXT("TickVillage"),TEXT("BuildVillagePanel"),TEXT("FolkCallingTrade"),TEXT("FolkCalling")};
            for(const TCHAR* File:{TEXT("Godgame/FolkNear.cpp"),TEXT("Godgame/FolkView.cpp")}){
                FString Source;FFileHelper::LoadFileToString(Source,*FPaths::Combine(FPaths::GameSourceDir(),File));
                TArray<FString> Rows;Source.ParseIntoArrayLines(Rows,false);
                FString Function;
                for(const auto& Row:Rows){
                    if(Row.Len()&&FChar::IsAlpha(Row[0])&&Row.Contains(TEXT("("))&&!Row.TrimEnd().EndsWith(TEXT(";"))){
                        FString Head=Row.Left(Row.Find(TEXT("(")));
                        int32 Cut;if(Head.FindLastChar(TEXT(':'),Cut))Head=Head.Mid(Cut+1);
                        if(Head.FindLastChar(TEXT(' '),Cut))Head=Head.Mid(Cut+1);
                        Function=Head;
                    }
                    bool Hit=false;for(const TCHAR* Tk:Tokens)Hit|=Row.Contains(Tk);
                    if(!Hit||Row.TrimStart().StartsWith(TEXT("//")))continue;
                    ++StatReads;
                    bool Ok=false;for(const TCHAR* Al:Allowed)Ok|=Function==Al;
                    if(!Ok)StatOutside+=FString::Printf(TEXT(" %s:%s"),File,*Function);
                }
            }
        }
        // The memory lines' far end reads the other end's wording: count felt memories of the live map whose row has it.
        UE_LOG(LogTemp,Display,TEXT("Folk near self people=%lld sheet_wrong=%lld stats_lowered=%lld why_wrong=%lld with_calling=%lld calling_wrong=%lld mood_word_wrong=%lld need_label_wrong=%lld stat_reads=%d outside_drawing=[%s] identical_bytes=%d"),
            Persons2,SheetWrong,Lowered,WhyWrong,Called,CallingWrong,MoodWordWrong,NeedLabelWrong,StatReads,*StatOutside,SelfBytes);
        UE_LOG(LogTemp,Display,TEXT("Folk near esteem web_lines=%lld with_esteem=%lld esteem_wrong=%lld standing_wrong=%lld esteemers=%lld wrong=%lld deeds_named=%lld deed_wrong=%lld core_views=%lld cores=%lld cores_wrong=%lld cores_missing=%lld"),
            WebLines,EsteemLines,EsteemWrong,StandingWrong,Esteemers,EsteemersWrong,Deeds,DeedWrong,CoreViews,CoresPainted,CoresWrong,CoresMissing);
        UE_LOG(LogTemp,Display,TEXT("Folk near stat_colour values=%lld wrong=%lld band_wrong=%lld colour_wrong=%lld steps=%d/%d/%d/%d/%d points_range=%d..%d"),
            StatValues,StatValueWrong,StatBandWrong,StatColourWrong,StatSteps[0],StatSteps[1],StatSteps[2],StatSteps[3],StatSteps[4],StatLo,StatHi);
        UE_LOG(LogTemp,Display,TEXT("Folk near visits today=%lld in_headline=%lld logged=%lld named_or_count_wrong=%lld"),Visits,VisitsInHeadline,VisitsLogged,VisitNamedWrong);
        TestTrue(TEXT("The card's sheet, reasons and calling equal the simulation's functions; the view reads stats only to draw"),Persons2>=1000&&!SheetWrong&&!WhyWrong&&!CallingWrong&&StatReads>0&&StatOutside.IsEmpty());
        TestTrue(TEXT("The card's mood word is FolkMoodWord; need rows shown are the felt rows, with their labels"),!MoodWordWrong&&!NeedLabelWrong);
        TestTrue(TEXT("Esteem: each line's esteem part is the tie's, the card's standing is the stored standing, the three who esteem them most and their deeds are right, every core is a warm line's esteem share"),
            WebLines>0&&EsteemLines>0&&!EsteemWrong&&!StandingWrong&&Esteemers>0&&!EsteemersWrong&&!DeedWrong&&CoresPainted>0&&!CoresWrong&&!CoresMissing);
        TestTrue(TEXT("Colour by each stat: values are the sheet's points now, bands and colours right"),StatValues>0&&!StatValueWrong&&!StatBandWrong&&!StatColourWrong);
        TestTrue(TEXT("Visits are counted in the headline, name both people and reach the visitor's log"),Visits>0&&!VisitNamedWrong&&VisitsLogged==Visits);
        TestTrue(TEXT("Reading the self leaves the saved bytes identical"),SelfBytes);
    }
    // t. Souls on the circles: the card's soul sheet and leanings, the village's band and mean, colour by each axis, the
    // village soul panel, the trace over day turns (births and deaths), kindred lines, the view's soul reads, read-only.
    {
        constexpr int SoulYears=20,TraceDays=60;
        const auto Kept=P.Folk;
        ON_SCOPE_EXIT{P.Folk=Kept;P.FolkVisit=-1;P.FolkNear.Reset();};
        FFolkMap AgedSoul;AgedSoul.Found(P,2,Members);AgedSoul.Advance(SoulYears*P.Folk->DaysPerYear);
        int64 InbornChecked=0,InbornWrong=0,MovedLines=0,MovedWrong=0;
        int64 SoulPeople=0,SoulRowWrong=0,LeanWrong=0,SoulVillages=0,BandWrong=0,ColourValues=0,ColourWrong=0,BandStepWrong=0;
        int64 Panels=0,PanelWrong=0,LeanWordWrong=0,GroupWrong=0,Groups=0,AlikeWrong=0;
        int64 KinChecked=0,KinWrong=0,KinLines=0;
        int SoulSteps[FFolkNearLaw::ScaleStops]{};int SoulLo=1000,SoulHi=-1000;
        double AlikeLo=1,AlikeHi=0;
        // Brute force per village: mean, standard deviation, quartiles by nearest rank, range, alikeness; houses' leanings.
        auto Recompute=[&](const FSettlement& S,FFolkSoulVillage& W,const FFolkCircles* Cs){
            W=FFolkSoulVillage();
            TArray<int> Vals[SoulAxes];
            for(const auto& F:S.Folk)if(F.Alive())for(int A=0;A<SoulAxes;A++)Vals[A].Add(F.Soul.Q[A]);
            W.Count=Vals[0].Num();if(!W.Count)return;
            double Var=0;
            for(int A=0;A<SoulAxes;A++){
                double Sum=0;for(const int X:Vals[A])Sum+=X;W.Mean[A]=Sum/W.Count;
                double S2=0;for(const int X:Vals[A])S2+=(X-W.Mean[A])*(X-W.Mean[A]);W.Spread[A]=FMath::Sqrt(S2/W.Count);Var+=S2/W.Count;
                Algo::Sort(Vals[A]);
                W.Q1[A]=int16(Vals[A][(W.Count-1)/4]);W.Q3[A]=int16(Vals[A][3*(W.Count-1)/4]);W.Lo[A]=int16(Vals[A][0]);W.Hi[A]=int16(Vals[A].Last());
            }
            W.Rms=FMath::Sqrt(Var/SoulAxes);W.Alike=FMath::Max(0.,1.-W.Rms/FolkNearLaw.SoulUniformRms);
            // Circles: members' mean minus the village's, the furthest axis, from the members themselves.
            if(Cs)for(const auto& C:Cs->List){
                int Best=-1;double By=0;
                for(int A=0;A<SoulAxes;A++){double Sm=0;for(const int16 Q:C.Members)Sm+=S.Folk[Q].Soul.Q[A];const double D=Sm/C.Members.Num()-W.Mean[A];if(Best<0||FMath::Abs(D)>FMath::Abs(By)){Best=A;By=D;}}
                W.Circles.Add({C.Id,C.Members.Num(),Best,By,C.Hub});
            }
            TMap<int32,TArray<int16>> Houses;for(int A=0;A<S.Folk.Num();A++)if(S.Folk[A].Alive())Houses.FindOrAdd(S.Folk[A].House).Add(int16(A));
            for(const auto& H:Houses){
                if(H.Value.Num()<FolkNearLaw.SoulHouseMin)continue;
                int Best=-1;double By=0;
                for(int A=0;A<SoulAxes;A++){double Sm=0;for(const int16 Q:H.Value)Sm+=S.Folk[Q].Soul.Q[A];const double D=Sm/H.Value.Num()-W.Mean[A];if(Best<0||FMath::Abs(D)>FMath::Abs(By)){Best=A;By=D;}}
                W.Houses.Add({H.Key,H.Value.Num(),Best,By,-1});
            }
            for(auto* List:{&W.Circles,&W.Houses}){
                List->Sort([](const FFolkSoulVillage::FGroup& X,const FFolkSoulVillage::FGroup& Y){return FMath::Abs(X.By)!=FMath::Abs(Y.By)?FMath::Abs(X.By)>FMath::Abs(Y.By):X.Id<Y.Id;});
                if(List->Num()>FolkNearLaw.SoulGroups)List->SetNum(FolkNearLaw.SoulGroups);
            }
        };
        bool SoulBytes=true;
        for(int Set=0;Set<2;Set++){
            P.Folk=MakeShared<FFolkMap>(Set==0?AgedSoul:*Kept);
            const auto& Map=*P.Folk;
            const TArray<uint8> Before=Bytes(*P.Folk);
            const int Count=FMath::Min(Set==0?2:8,Map.Villages.Num());
            for(int Vi=0;Vi<Count;Vi++){
                if(!Visit(Vi))continue;
                auto& Near=*P.FolkNear;
                const auto& S=Map.Villages[Vi];
                ++SoulVillages;
                // c. The village panel against the brute force (circles as the view built them).
                FFolkCircles Cs;FFolkNear::Circle(Map,Vi,Near.Household,Cs);
                FFolkSoulVillage Got,Want;FFolkNear::Souls(Map,Vi,&Cs,Got);Recompute(S,Want,&Cs);
                ++Panels;
                PanelWrong+=Got.Count!=Want.Count||!FMath::IsNearlyEqual(Got.Rms,Want.Rms,1e-6)||!FMath::IsNearlyEqual(Got.Alike,Want.Alike,1e-9);
                AlikeWrong+=FCString::Strcmp(FFolkNear::AlikeWord(Got.Alike),Want.Alike>=.7?TEXT("very alike"):Want.Alike>=.5?TEXT("alike"):Want.Alike>=.3?TEXT("mixed"):TEXT("very mixed"))!=0;
                AlikeLo=FMath::Min(AlikeLo,Got.Alike);AlikeHi=FMath::Max(AlikeHi,Got.Alike);
                for(int A=0;A<SoulAxes;A++){
                    BandWrong+=!FMath::IsNearlyEqual(Got.Mean[A],Want.Mean[A],1e-9)||!FMath::IsNearlyEqual(Got.Spread[A],Want.Spread[A],1e-6)||Got.Q1[A]!=Want.Q1[A]||Got.Q3[A]!=Want.Q3[A]||Got.Lo[A]!=Want.Lo[A]||Got.Hi[A]!=Want.Hi[A];
                    const int Of=FMath::RoundToInt(FMath::Abs(Want.Mean[A]));
                    const FString Word=Of<=FolkNearLaw.SoulNeutral?FString::Printf(TEXT("leans neither way, %d"),Of):FString::Printf(TEXT("leans %s, %d of 1000"),*FolkPoleWord(A,Want.Mean[A]>0),Of);
                    LeanWordWrong+=FFolkNear::LeanWords(A,Got.Mean[A])!=Word;
                }
                for(int Pass=0;Pass<2;Pass++){
                    const auto& G=Pass?Got.Houses:Got.Circles;const auto& W=Pass?Want.Houses:Want.Circles;
                    GroupWrong+=G.Num()!=W.Num();
                    for(int K=0;K<G.Num()&&K<W.Num();K++){++Groups;GroupWrong+=G[K].Id!=W[K].Id||G[K].Size!=W[K].Size||G[K].Axis!=W[K].Axis||!FMath::IsNearlyEqual(G[K].By,W[K].By,1e-6);}
                }
                // a. The card's soul sheet and leanings for every living person; e. kindred lines for every fifth.
                for(int A=0;A<S.Folk.Num();A++){
                    const auto& F=S.Folk[A];
                    if(!F.Alive())continue;
                    ++SoulPeople;
                    FFolkRecall Rc;FFolkNear::Recalls(Map,Vi,A,Rc);
                    SoulRowWrong+=Rc.Soul.Num()!=SoulAxes;
                    // Inborn is the stored F.Born; each axis's "what moved it" is the simulation's own line for that axis: the
                    // lines come largest move first, and each names its axis's pole and the move, recomputed here.
                    TArray<FString> Changed;FolkDriftWords(Map.Catalogue(),S,F,Changed);
                    TArray<int> ByMove;for(int K=0;K<SoulAxes;K++)if(FMath::Abs(F.Soul.Q[K]-F.Born.Q[K])>=10)ByMove.Add(K);
                    Algo::Sort(ByMove,[&](int X,int Y){const int Dx=FMath::Abs(F.Soul.Q[X]-F.Born.Q[X]),Dy=FMath::Abs(F.Soul.Q[Y]-F.Born.Q[Y]);return Dx!=Dy?Dx>Dy:X<Y;});
                    InbornChecked+=SoulAxes;MovedLines+=Changed.Num();MovedWrong+=Changed.Num()!=ByMove.Num();
                    for(int K=0;K<Rc.Soul.Num();K++){
                        SoulRowWrong+=Rc.Soul[K].Axis!=K||Rc.Soul[K].Now!=F.Soul.Q[K];
                        InbornWrong+=!Rc.Soul[K].HasInborn||Rc.Soul[K].Inborn!=F.Born.Q[K];
                        const int Rank=ByMove.Find(K);
                        if(Rank==INDEX_NONE){MovedWrong+=!Rc.Soul[K].Moved.IsEmpty();continue;}
                        const int D=F.Soul.Q[K]-F.Born.Q[K];
                        MovedWrong+=Rank>=Changed.Num()||Rc.Soul[K].Moved!=Changed[Rank]||!Rc.Soul[K].Moved.StartsWith(FString::Printf(TEXT("grew more %s (%+d)"),*FolkPoleWord(K,D>0),D));
                    }
                    TArray<int> Order;for(int K=0;K<SoulAxes;K++)Order.Add(K);
                    Algo::Sort(Order,[&](int X,int Y){return FMath::Abs(int(F.Soul.Q[X]))!=FMath::Abs(int(F.Soul.Q[Y]))?FMath::Abs(int(F.Soul.Q[X]))>FMath::Abs(int(F.Soul.Q[Y])):X<Y;});
                    Order.SetNum(FolkNearLaw.CardLeanings);
                    LeanWrong+=Rc.Leanings!=Order;
                    if(A%5)continue;
                    FFolkKindred Kn;FFolkNear::Kindreds(Map,Vi,A,Kn);
                    TArray<TPair<int64,int>> All;
                    for(int B=0;B<S.Folk.Num();B++)if(B!=A&&S.Folk[B].Alive()){int64 D2=0;for(int K=0;K<SoulAxes;K++){const int64 D=S.Folk[B].Soul.Q[K]-F.Soul.Q[K];D2+=D*D;}All.Add({D2,B});}
                    Algo::Sort(All,[](const TPair<int64,int>& X,const TPair<int64,int>& Y){return X.Key!=Y.Key?X.Key<Y.Key:X.Value<Y.Value;});
                    TArray<FFolkKindred::FLine> Expect;
                    const int Kk=FMath::Min(FolkNearLaw.KindredShown,All.Num());
                    for(int I=0;I<Kk;I++)Expect.Add({int16(All[I].Value),int(FMath::RoundToInt(FMath::Sqrt(double(All[I].Key)))),false});
                    TArray<TPair<int64,int>> Rest;for(int I=Kk;I<All.Num();I++)Rest.Add(All[I]);
                    Algo::Sort(Rest,[](const TPair<int64,int>& X,const TPair<int64,int>& Y){return X.Key!=Y.Key?X.Key>Y.Key:X.Value<Y.Value;});
                    for(int I=0;I<FMath::Min(FolkNearLaw.KindredShown,Rest.Num());I++)Expect.Add({int16(Rest[I].Value),int(FMath::RoundToInt(FMath::Sqrt(double(Rest[I].Key)))),true});
                    ++KinChecked;KinLines+=Kn.Lines.Num();
                    KinWrong+=Kn.Lines.Num()!=Expect.Num();
                    for(int I=0;I<Kn.Lines.Num()&&I<Expect.Num();I++)KinWrong+=Kn.Lines[I].To!=Expect[I].To||Kn.Lines[I].Dist!=Expect[I].Dist||Kn.Lines[I].Far!=Expect[I].Far;
                }
                // b. Colour by each axis: values are the stored soul, each band holds its values, the colour is its step's.
                Near.Tint=EFolkTint::Soul;
                for(int Ax=0;Ax<SoulAxes;Ax++){
                    Near.SoulPick=Ax;Near.ShadedTint=EFolkTint::None;
                    Near.Shade(Map,EFolkTint::Soul,-1);
                    for(int A=0;A<S.Folk.Num()&&A<Near.Value.Num();A++){
                        if(!S.Folk[A].Alive())continue;
                        const int X=S.Folk[A].Soul.Q[Ax];
                        ++ColourValues;ColourWrong+=Near.Value[A]!=X||!Near.Holds[A];
                        int Band=0;while(Band+1<FFolkNearLaw::ScaleStops&&X>=FolkNearLaw.SoulCuts[Band])++Band;
                        BandStepWrong+=Near.Band(Near.Value[A])!=Band;++SoulSteps[Band];
                        ColourWrong+=FolkDiscColour(Near,A)!=FolkNearLaw.SoulScale[Band];
                        SoulLo=FMath::Min(SoulLo,X);SoulHi=FMath::Max(SoulHi,X);
                    }
                }
                Near.Tint=EFolkTint::House;
            }
            SoulBytes&=Before==Bytes(*P.Folk);
        }
        // d. The trace over day turns in an aged village: every sample is that day's mean; between samples the sum moves by
        // exactly the souls born minus the souls that died (souls do not drift on this build); another village starts again.
        // f. Read-only: the map advanced with the trace, panel, sheet, colour and kindred read every day equals one advanced alone.
        int64 Samples=0,SampleWrong=0,MoveWrong=0,Born=0,Died=0,ResetWrong=0,Drifts=0,LivingWrong=0,FromBirthDeath=0,FromLiving=0;double Moved=0;
        bool TraceBytes=true;
        {
            FFolkMap Watched=AgedSoul,Alone=AgedSoul;
            const int Vi=0;
            // The day's changes to souls, from the simulation's own receipts (drift landings and upbringing, Row -1), per
            // holder id, gathered in village order through Later. Only the test sets the hook.
            TMap<int32,TArray<int>> DayDrift;
            Watched.Drifted=[&](const FSettlement& V,const FFolk& H,int,int32,int Axis,int Delta,int){
                if(&V!=&Watched.Villages[Vi])return;
                Watched.Later(V,[&DayDrift,&Drifts,Id=H.Life.Id,Axis,Delta]{auto& D=DayDrift.FindOrAdd(Id);if(D.Num()!=SoulAxes)D.SetNumZeroed(SoulAxes);D[Axis]+=Delta;++Drifts;});
            };
            FFolkSoulTrace Tr;FFolkSoulVillage So;FFolkCircles Cs;FFolkKindred Kn;FFolkRecall Rc;FFolkNear Shader;
            TMap<int32,FSoul> Prev;
            const int Start=Watched.Day;
            for(int D=0;D<=TraceDays;D++){
                DayDrift.Reset();
                if(D){Watched.Advance(Watched.Day+1);Alone.Advance(Alone.Day+1);}
                const auto& S=Watched.Villages[Vi];
                const bool Took=FFolkNear::TraceSouls(Watched,Vi,Tr);
                FFolkNear::TraceSouls(Watched,Vi,Tr); // a second look the same day adds nothing
                SampleWrong+=!Took||Tr.Samples.Num()!=D+1||Tr.Since!=Start;
                const auto& Sm=Tr.Samples.Last();
                int Lv=0;int64 Sum[SoulAxes]{};TMap<int32,FSoul> Now;
                for(const auto& F:S.Folk)if(F.Alive()){++Lv;Now.Add(F.Life.Id,F.Soul);for(int A=0;A<SoulAxes;A++)Sum[A]+=F.Soul.Q[A];}
                ++Samples;
                SampleWrong+=Sm.Day!=Watched.Day||Sm.Living!=Lv;
                for(int A=0;A<SoulAxes;A++)SampleWrong+=Sm.Sum[A]!=Sum[A]||!FMath::IsNearlyEqual(Sm.Mean[A],Lv?double(Sum[A])/Lv:0.,1e-9);
                if(D){
                    const auto& Was=Tr.Samples[Tr.Samples.Num()-2];
                    int64 Expect[SoulAxes];for(int A=0;A<SoulAxes;A++)Expect[A]=Was.Sum[A];
                    for(const auto& Pv:Prev)if(!Now.Contains(Pv.Key)){++Died;for(int A=0;A<SoulAxes;A++)Expect[A]-=Pv.Value.Q[A];}
                    for(const auto& Nw:Now)if(!Prev.Contains(Nw.Key)){++Born;for(int A=0;A<SoulAxes;A++)Expect[A]+=Nw.Value.Q[A];}
                    int64 Bd[SoulAxes];for(int A=0;A<SoulAxes;A++)Bd[A]=Expect[A]-Was.Sum[A];
                    // The living's change: the receipts of those alive on both days (a newborn's or the dead's own receipts
                    // already sit in the soul added or taken away), and the same measured directly from their souls.
                    int64 Receipts[SoulAxes]{},Direct[SoulAxes]{};
                    for(const auto& Nw:Now){
                        const FSoul* Was_=Prev.Find(Nw.Key);if(!Was_)continue;
                        const TArray<int>* Dd=DayDrift.Find(Nw.Key);
                        for(int A=0;A<SoulAxes;A++){Direct[A]+=Nw.Value.Q[A]-Was_->Q[A];Receipts[A]+=Dd?(*Dd)[A]:0;}
                    }
                    for(int A=0;A<SoulAxes;A++){
                        Expect[A]+=Receipts[A];
                        MoveWrong+=Expect[A]!=Sm.Sum[A];LivingWrong+=Receipts[A]!=Direct[A];
                        FromBirthDeath+=FMath::Abs(Bd[A]);FromLiving+=FMath::Abs(Receipts[A]);
                        Moved=FMath::Max(Moved,FMath::Abs(Sm.Mean[A]-Was.Mean[A]));
                    }
                }
                Prev=MoveTemp(Now);
                // The rest of the soul view read every day (display only).
                TArray<int32> Households;
                FFolkNear::Circle(Watched,Vi,Households,Cs);FFolkNear::Souls(Watched,Vi,&Cs,So);
                for(int A=0;A<S.Folk.Num();A++)if(S.Folk[A].Alive()){FFolkNear::Recalls(Watched,Vi,A,Rc);FFolkNear::Kindreds(Watched,Vi,A,Kn);break;}
                Shader.Village=Vi;Shader.Marks.SetNum(S.Folk.Num());Shader.SoulPick=D%SoulAxes;Shader.Shade(Watched,EFolkTint::Soul,-1);
                FFolkStories St;FFolkNear::Story(Watched,Vi,Households,St);
            }
            FFolkNear::TraceSouls(Watched,1,Tr);
            ResetWrong+=Tr.Village!=1||Tr.Samples.Num()!=1||Tr.Since!=Watched.Day||Tr.Dropped;
            FFolkNear::TraceSouls(Watched,Vi,Tr);
            ResetWrong+=Tr.Village!=Vi||Tr.Samples.Num()!=1;
            Watched.Drifted=nullptr;
            TraceBytes=Bytes(Watched)==Bytes(Alone);
        }
        // f. Source scan: in the view's files, reads of a soul stand only in the functions that read for drawing.
        int SoulReads=0;FString SoulOutside;
        {
            const TCHAR* Tokens[]={TEXT("Soul.Q"),TEXT(".Soul["),TEXT("F.Soul")}; // a person's stored soul (FFolk::Soul)
            const TCHAR* Allowed[]={TEXT("Shade"),TEXT("Story"),TEXT("Circle"),TEXT("Recalls"),TEXT("Souls"),TEXT("TraceSouls"),TEXT("Kindreds"),TEXT("DrawFolkNear"),TEXT("BuildVillagePanel")};
            for(const TCHAR* File:{TEXT("Godgame/FolkNear.cpp"),TEXT("Godgame/FolkView.cpp")}){
                FString Source;FFileHelper::LoadFileToString(Source,*FPaths::Combine(FPaths::GameSourceDir(),File));
                TArray<FString> Rows;Source.ParseIntoArrayLines(Rows,false);
                FString Function;
                for(const auto& Row:Rows){
                    if(Row.Len()&&FChar::IsAlpha(Row[0])&&Row.Contains(TEXT("("))&&!Row.TrimEnd().EndsWith(TEXT(";"))){
                        FString Head=Row.Left(Row.Find(TEXT("(")));
                        int32 Cut;if(Head.FindLastChar(TEXT(':'),Cut))Head=Head.Mid(Cut+1);
                        if(Head.FindLastChar(TEXT(' '),Cut))Head=Head.Mid(Cut+1);
                        Function=Head;
                    }
                    bool Hit=false;for(const TCHAR* Tk:Tokens)Hit|=Row.Contains(Tk);
                    if(!Hit||Row.TrimStart().StartsWith(TEXT("//")))continue;
                    ++SoulReads;
                    bool Ok=false;for(const TCHAR* Al:Allowed)Ok|=Function==Al;
                    if(!Ok)SoulOutside+=FString::Printf(TEXT(" %s:%s"),File,*Function);
                }
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near soul_sheet people=%lld row_wrong=%lld leanings_wrong=%lld villages=%lld band_or_mean_wrong=%lld soul_reads=%d outside_drawing=[%s] identical_bytes=%d"),
            SoulPeople,SoulRowWrong,LeanWrong,SoulVillages,BandWrong,SoulReads,*SoulOutside,SoulBytes);
        UE_LOG(LogTemp,Display,TEXT("Folk near soul_colour values=%lld wrong=%lld band_wrong=%lld steps=%d/%d/%d/%d/%d range=%d..%d"),
            ColourValues,ColourWrong,BandStepWrong,SoulSteps[0],SoulSteps[1],SoulSteps[2],SoulSteps[3],SoulSteps[4],SoulLo,SoulHi);
        UE_LOG(LogTemp,Display,TEXT("Folk near soul_panel villages=%lld wrong=%lld lean_words_wrong=%lld groups=%lld group_wrong=%lld alike_word_wrong=%lld alike_range=%.3f..%.3f"),
            Panels,PanelWrong,LeanWordWrong,Groups,GroupWrong,AlikeWrong,AlikeLo,AlikeHi);
        UE_LOG(LogTemp,Display,TEXT("Folk near soul_trace samples=%lld wrong=%lld born=%lld died=%lld drift_receipts=%lld move_wrong=%lld living_receipts_vs_souls_wrong=%lld moved_by_births_and_deaths=%lld moved_by_change_in_the_living=%lld (thousandths summed over axes and days) largest_daily_move=%.3f reset_wrong=%lld identical_bytes_with_view=%d"),
            Samples,SampleWrong,Born,Died,Drifts,MoveWrong,LivingWrong,FromBirthDeath,FromLiving,Moved,ResetWrong,TraceBytes);
        UE_LOG(LogTemp,Display,TEXT("Folk near soul_inborn values=%lld wrong=%lld moved_lines=%lld moved_wrong=%lld"),InbornChecked,InbornWrong,MovedLines,MovedWrong);
        UE_LOG(LogTemp,Display,TEXT("Folk near kindred people=%lld lines=%lld wrong=%lld"),KinChecked,KinLines,KinWrong);
        TestTrue(TEXT("The card's soul sheet is the stored soul, its leanings the largest, the village's band and mean right; the view reads souls only to draw"),
            SoulPeople>=1000&&!SoulRowWrong&&!LeanWrong&&!BandWrong&&SoulReads>0&&SoulOutside.IsEmpty());
        TestTrue(TEXT("Colour by each soul axis: values, bands and colours right"),ColourValues>0&&!ColourWrong&&!BandStepWrong);
        TestTrue(TEXT("The village soul panel equals recomputation"),Panels>0&&!PanelWrong&&!LeanWordWrong&&Groups>0&&!GroupWrong&&!AlikeWrong);
        TestTrue(TEXT("The trace samples each day's mean, moves by exactly the born, the dead and the living's receipted changes, starts again for another village"),Samples>0&&!SampleWrong&&!MoveWrong&&!LivingWrong&&(Born+Died)>0&&!ResetWrong);
        TestTrue(TEXT("The card's inborn marks are the stored inborn soul and its moved lines the simulation's own words"),InbornChecked>0&&!InbornWrong&&!MovedWrong);
        TestTrue(TEXT("Kindred lines equal a brute-force ranking"),KinChecked>0&&KinLines>0&&!KinWrong);
        TestTrue(TEXT("Reading souls leaves the saved bytes identical, trace included"),SoulBytes&&TraceBytes);
    }
    // u. A village's history and all villages at a glance. a. Rates: the fastest village rate lives two local years through the
    // game's own path (TickVillageDay) with one history row a day, none missed, the same rows and saved bytes as the days lived
    // one at a time. b. Rows against an independent count from the simulation's hooks and a recount of the records; years
    // against a grouping here; the soul trace one sample a day; deaths against the ledger. c. The villages table against a
    // recomputation, every measure and order, bands and colours. d. God acts in the log with their village and landing day (the
    // panel's markers). e. Read-only. f. Cost on the planet (a village of each size: history_cost in the cost loop).
    {
        constexpr int HxRateYears=2,HxMaxFrames=4000,HxStallFrames=60,HxYears=2,HxAgedYears=12,HxAgedVillages=8,HxReadDays=40,HxGiftDays=12;
        const auto HxKept=P.Folk;
        const int HxYear=HxKept->DaysPerYear;
        auto HxSameRow=[](const FFolkDayCount& HxA,const FFolkDayCount& HxB){
            bool HxEq=HxA.Day==HxB.Day&&HxA.Living==HxB.Living&&HxA.Births==HxB.Births&&HxA.Given==HxB.Given&&HxA.Refused==HxB.Refused&&HxA.TakenIn==HxB.TakenIn&&HxA.Taken==HxB.Taken&&
                HxA.GivenFood==HxB.GivenFood&&HxA.TakenFood==HxB.TakenFood&&HxA.Mood==HxB.Mood&&HxA.Unbedded==HxB.Unbedded&&HxA.Pantry==HxB.Pantry&&HxA.Granary==HxB.Granary&&
                HxA.Hungry==HxB.Hungry&&HxA.Missed==HxB.Missed;
            for(int HxD=0;HxD<int(EDeath::Count);HxD++)HxEq&=HxA.Deaths[HxD]==HxB.Deaths[HxD];
            return HxEq;
        };
        // a. Rates, on a copy of the live map installed as the live map, the first village visited, the clock running.
        {
            const double HxDay0=P.SystemDays;
            const bool HxPaused=P.ClockPaused,HxFlying=P.Flying;
            const uint8 HxRate0=P.FolkRate;
            const int32 HxTime0=P.TimeRate;
            ON_SCOPE_EXIT{P.Folk=HxKept;P.SetDay(HxDay0);P.ClockPaused=HxPaused;P.Flying=HxFlying;P.FolkRate=HxRate0;P.TimeRate=HxTime0;
                P.FolkVisit=-1;P.FolkNear.Reset();P.FolkFollow=false;P.FolkDayCarry=0;P.FolkBudgetBound=false;P.FolkRateLog.Reset();P.FolkRateDay=-1;};
            P.Folk=MakeShared<FFolkMap>(*HxKept);
            FFolkMap HxAlone=*HxKept;
            P.ClockPaused=false;P.Flying=false;P.TimeRate=FMath::Max(1,P.TimeRate);
            P.FolkDayCarry=0;P.FolkRateLog.Reset();P.FolkRateDay=-1;
            int HxFrames=0,HxBound=0,HxDays=0,HxRows=0,HxGaps=0,HxRowsDiffer=0;int64 HxMissed=-1;double HxAchieved=0,HxSeconds=0;bool HxSame=false;
            if(TestTrue(TEXT("Visit the first village for the rates"),Visit(0))){
                P.FolkRate=uint8(FFolkNearLaw::Rates-1);
                auto& HxMap=*P.Folk;
                const int HxStart=HxMap.Day,HxGoal=HxStart+HxRateYears*HxYear;
                const double HxT0=FPlatformTime::Seconds();
                for(;HxMap.Day<HxGoal&&HxFrames<HxMaxFrames;HxFrames++){
                    if(HxFrames==HxStallFrames&&HxMap.Day==HxStart)break; // the clock is not live: nothing lived, the check fails below
                    P.TickVillageDay(1.f/60);P.TickFolkNear(1.f/60); // the view's tick too: days passing quickly must not start the history again
                    HxBound+=P.FolkBudgetBound;
                    HxAchieved=FMath::Max(HxAchieved,P.FolkRateAchieved);
                }
                HxSeconds=FPlatformTime::Seconds()-HxT0;
                // What the next frame's start counts (a day landed outside the loop, if any), as TickVillageDay does.
                FFolkNear::CountDay(HxMap,0,P.FolkNear->History);FFolkNear::TraceSouls(HxMap,0,P.FolkNear->Trace);
                const auto& HxH=P.FolkNear->History;
                HxDays=HxMap.Day-HxStart;HxRows=HxH.Days.Num();HxMissed=HxH.Missed;
                for(int HxK=1;HxK<HxRows;HxK++)HxGaps+=HxH.Days[HxK].Day!=HxH.Days[HxK-1].Day+1||HxH.Days[HxK].Missed;
                HxGaps+=HxH.Map!=&HxMap||HxH.Village!=0||HxH.Since!=HxStart||!HxRows||(HxRows&&HxH.Days[0].Day!=HxStart)||HxH.Dropped;
                // The same days lived one at a time (x1), counted the same way.
                FFolkHistory HxSlow;FFolkNear::CountDay(HxAlone,0,HxSlow);
                while(HxAlone.Day<HxMap.Day){HxAlone.Advance(HxAlone.Day+1);FFolkNear::CountDay(HxAlone,0,HxSlow);}
                HxRowsDiffer=HxSlow.Days.Num()!=HxRows;
                for(int HxK=0;HxK<HxRows&&HxK<HxSlow.Days.Num();HxK++)HxRowsDiffer+=!HxSameRow(HxH.Days[HxK],HxSlow.Days[HxK]);
                HxSame=Bytes(HxAlone)==Bytes(HxMap);
            }
            UE_LOG(LogTemp,Display,TEXT("Folk near history_rates rate=x%d days=%d frames=%d days_per_frame=%.2f budget_bound_frames=%d achieved_days_per_s=%.1f seconds=%.2f rows=%d missed=%lld gaps=%d rows_differ_from_x1=%d identical_bytes_with_x1=%d"),
                FolkNearLaw.DayRates[FFolkNearLaw::Rates-1],HxDays,HxFrames,HxFrames?double(HxDays)/HxFrames:0.,HxBound,HxAchieved,HxSeconds,HxRows,HxMissed,HxGaps,HxRowsDiffer,HxSame);
            TestTrue(TEXT("The fastest rate lives two local years with one history row a day, none missed, the same rows and saved bytes as one day at a time"),
                HxDays>=HxRateYears*HxYear&&HxRows==HxDays+1&&HxMissed==0&&!HxGaps&&!HxRowsDiffer&&HxSame);
        }
        // b. History against an independent count: every village's rows on a copy lived one day at a time, against the
        // simulation's own hooks (set only here, every write through Later) and a recount of the records after each day.
        {
            FFolkMap Hx=*HxKept;
            const int HxN=Hx.Villages.Num(),HxStart=Hx.Day,HxDays=HxYears*HxYear;
            struct FHxDying{int Village=0;int32 Id=0;uint8 Cause=0;int Day=0;};
            TArray<TMap<int32,FFolkDayCount>> HxCount;HxCount.SetNum(HxN); // by village, by day: births, deaths by cause, answers and takings
            TArray<TMap<int32,int>> HxNoted;HxNoted.SetNum(HxN);           // by village, by day: every event noted
            TArray<FHxDying> HxDyings;
            auto HxOf=[&Hx](const FSettlement& HxV){return int(&HxV-Hx.Villages.GetData());};
            Hx.Told=[&](const FSettlement& HxV,const FFolkEvent& HxE){
                const int HxVi=HxOf(HxV);
                Hx.Later(HxV,[&HxCount,&HxNoted,HxVi,HxE]{
                    ++HxNoted[HxVi].FindOrAdd(HxE.Day);
                    auto& HxC=HxCount[HxVi].FindOrAdd(HxE.Day);
                    switch(HxE.Kind){
                    case EFolkEvent::Given:++HxC.Given;HxC.GivenFood+=HxE.Amount;break;
                    case EFolkEvent::Refused:++HxC.Refused;break;
                    case EFolkEvent::TakenIn:++HxC.TakenIn;break;
                    case EFolkEvent::Taken:++HxC.Taken;HxC.TakenFood+=HxE.Amount;break;
                    default:break;
                    }
                });
            };
            Hx.Born=[&](const FSettlement& HxV,int){
                const int HxVi=HxOf(HxV),HxDay=Hx.Day;
                Hx.Later(HxV,[&HxCount,HxVi,HxDay]{++HxCount[HxVi].FindOrAdd(HxDay).Births;});
            };
            Hx.Dying=[&](const FSettlement& HxV,int HxSlot,EDeath HxCause){
                const FHxDying HxRec{HxOf(HxV),HxV.Folk[HxSlot].Life.Id,uint8(HxCause),Hx.Day};
                Hx.Later(HxV,[&HxCount,&HxDyings,HxRec]{++HxCount[HxRec.Village].FindOrAdd(HxRec.Day).Deaths[HxRec.Cause];HxDyings.Add(HxRec);});
            };
            TArray<FFolkHistory> HxHist;HxHist.SetNum(HxN);
            FFolkSoulTrace HxTrace;
            int64 HxRowsChecked=0,HxNotAdded=0,HxFlowWrong=0,HxStateWrong=0,HxFirstWrong=0,HxListWrong=0,HxOrderWrong=0;
            int64 HxBirths=0,HxGiven=0,HxRefused=0,HxTakenIn=0,HxTaken=0,HxDeaths[int(EDeath::Count)]{};
            const bool HxHouseBeds=Hx.Catalogue().HouseholdBeds;
            for(int HxK=0;HxK<=HxDays;HxK++){
                if(HxK)Hx.Advance(Hx.Day+1);
                FFolkNear::TraceSouls(Hx,0,HxTrace);
                for(int HxVi=0;HxVi<HxN;HxVi++){
                    HxNotAdded+=!FFolkNear::CountDay(Hx,HxVi,HxHist[HxVi]);
                    HxNotAdded+=FFolkNear::CountDay(Hx,HxVi,HxHist[HxVi]); // a second count the same day adds nothing
                    HxNotAdded+=HxHist[HxVi].Days.Num()!=HxK+1;
                    const auto& HxV=Hx.Villages[HxVi];
                    const auto& HxR=HxHist[HxVi].Days.Last();
                    ++HxRowsChecked;
                    // States at the day's end, recounted from the records.
                    int HxLiving=0,HxCovered=0;int64 HxMood=0;double HxPantry=0;
                    for(const auto& HxF:HxV.Folk)if(HxF.Alive()){++HxLiving;HxMood+=Hx.MoodOf(HxV,HxF);HxPantry+=HxF.Food;HxCovered+=255-HxF.Cover;}
                    const double HxUnbedded=HxHouseBeds?HxCovered/255.:FMath::Max(0.,HxLiving-HxV.Beds);
                    HxStateWrong+=HxR.Day!=Hx.Day||HxR.Living!=HxLiving||HxR.Mood!=HxMood||!FMath::IsNearlyEqual(HxR.Pantry,HxPantry,1e-6)||HxR.Granary!=HxV.Granary||
                        HxR.Hungry!=HxV.Hungry||!FMath::IsNearlyEqual(HxR.Unbedded,HxUnbedded,1e-9)||HxR.Missed!=0;
                    if(!HxK){
                        // The day watching began has no flows.
                        HxFirstWrong+=HxR.Births||HxR.Given||HxR.Refused||HxR.TakenIn||HxR.Taken||HxR.GivenFood!=0||HxR.TakenFood!=0;
                        for(const int HxD:HxR.Deaths)HxFirstWrong+=HxD!=0;
                        continue;
                    }
                    const FFolkDayCount* HxFound=HxCount[HxVi].Find(Hx.Day);
                    const FFolkDayCount HxC=HxFound?*HxFound:FFolkDayCount();
                    bool HxBad=HxR.Births!=HxC.Births||HxR.Given!=HxC.Given||HxR.Refused!=HxC.Refused||HxR.TakenIn!=HxC.TakenIn||HxR.Taken!=HxC.Taken||
                        !FMath::IsNearlyEqual(HxR.GivenFood,HxC.GivenFood,1e-3f)||!FMath::IsNearlyEqual(HxR.TakenFood,HxC.TakenFood,1e-3f);
                    for(int HxD=0;HxD<int(EDeath::Count);HxD++){HxBad|=HxR.Deaths[HxD]!=HxC.Deaths[HxD];HxDeaths[HxD]+=HxC.Deaths[HxD];}
                    HxFlowWrong+=HxBad;
                    HxBirths+=HxC.Births;HxGiven+=HxC.Given;HxRefused+=HxC.Refused;HxTakenIn+=HxC.TakenIn;HxTaken+=HxC.Taken;
                    // The day list the flows read holds exactly the events noted that day.
                    const int* HxDayNoted=HxNoted[HxVi].Find(Hx.Day);
                    HxListWrong+=HxDayNoted?(HxV.DayEventsDay!=Hx.Day||HxV.DayEvents.Num()!=*HxDayNoted):HxV.DayEventsDay==Hx.Day;
                    HxOrderWrong+=HxR.Day!=HxHist[HxVi].Days[HxK-1].Day+1;
                }
            }
            Hx.Told=nullptr;Hx.Born=nullptr;Hx.Dying=nullptr;
            // Deaths in each village's ledger dated in the window, by cause, against the rows; every death the hook saw is buried
            // with that cause on that day.
            int64 HxLedgerWrong=0,HxBuriedWrong=0;
            for(int HxVi=0;HxVi<HxN;HxVi++){
                int HxRowDeaths[int(EDeath::Count)]{},HxLedger[int(EDeath::Count)]{};
                for(const auto& HxR:HxHist[HxVi].Days)for(int HxD=0;HxD<int(EDeath::Count);HxD++)HxRowDeaths[HxD]+=HxR.Deaths[HxD];
                for(const auto& HxDead:Hx.Villages[HxVi].Dead)if(HxDead.Died>HxStart&&HxDead.Died<=Hx.Day&&HxDead.Cause<int(EDeath::Count))++HxLedger[HxDead.Cause];
                for(int HxD=0;HxD<int(EDeath::Count);HxD++)HxLedgerWrong+=HxRowDeaths[HxD]!=HxLedger[HxD];
            }
            for(const auto& HxRec:HxDyings){const FFolkDeath* HxGrave=Hx.Villages[HxRec.Village].Buried(HxRec.Id);HxBuriedWrong+=!HxGrave||HxGrave->Cause!=HxRec.Cause||HxGrave->Died!=HxRec.Day;}
            // Years: the rows grouped here by Day / DaysPerYear, flows summed, states averaged.
            int64 HxYearRows=0,HxYearWrong=0;
            for(int HxVi=0;HxVi<HxN;HxVi++){
                const auto& HxH=HxHist[HxVi];
                TArray<FFolkYear> HxGot;FFolkNear::Years(HxH,HxYear,HxGot);
                TMap<int,TArray<int>> HxByYear;
                for(int HxK=0;HxK<HxH.Days.Num();HxK++)HxByYear.FindOrAdd(HxH.Days[HxK].Day/HxYear).Add(HxK);
                TArray<int> HxKeys;HxByYear.GetKeys(HxKeys);HxKeys.Sort();
                HxYearWrong+=HxGot.Num()!=HxKeys.Num();
                for(int HxI=0;HxI<HxGot.Num()&&HxI<HxKeys.Num();HxI++){
                    const auto& HxG=HxGot[HxI];const auto& HxIdx=HxByYear[HxKeys[HxI]];
                    ++HxYearRows;
                    int HxYb=0,HxGv=0,HxRf=0,HxTi=0,HxTk=0,HxMs=0,HxDd[int(EDeath::Count)]{};float HxGf=0,HxTf=0;
                    double HxLv=0,HxLo=1e18,HxHi=-1e18,HxMd=0,HxUb=0,HxPp=0,HxGr=0,HxHg=0;
                    for(const int HxK:HxIdx){
                        const auto& HxR=HxH.Days[HxK];
                        HxYb+=HxR.Births;HxGv+=HxR.Given;HxRf+=HxR.Refused;HxTi+=HxR.TakenIn;HxTk+=HxR.Taken;HxMs+=HxR.Missed;HxGf+=HxR.GivenFood;HxTf+=HxR.TakenFood;
                        for(int HxD=0;HxD<int(EDeath::Count);HxD++)HxDd[HxD]+=HxR.Deaths[HxD];
                        HxLv+=HxR.Living;HxLo=FMath::Min(HxLo,double(HxR.Living));HxHi=FMath::Max(HxHi,double(HxR.Living));
                        if(HxR.Living){HxMd+=double(HxR.Mood)/HxR.Living;HxUb+=HxR.Unbedded/HxR.Living;HxPp+=HxR.Pantry/HxR.Living;HxGr+=HxR.Granary/HxR.Living;}
                        HxHg+=HxR.Hungry;
                    }
                    const double HxCnt=HxIdx.Num();
                    bool HxBad=HxG.Year!=HxKeys[HxI]||HxG.First!=HxH.Days[HxIdx[0]].Day||HxG.Last!=HxH.Days[HxIdx.Last()].Day||HxG.Days!=HxIdx.Num()||
                        HxG.Births!=HxYb||HxG.Given!=HxGv||HxG.Refused!=HxRf||HxG.TakenIn!=HxTi||HxG.Taken!=HxTk||HxG.Missed!=HxMs||
                        !FMath::IsNearlyEqual(HxG.GivenFood,HxGf,1e-3f)||!FMath::IsNearlyEqual(HxG.TakenFood,HxTf,1e-3f)||
                        !FMath::IsNearlyEqual(HxG.Living,HxLv/HxCnt,1e-9)||HxG.LivingLo!=HxLo||HxG.LivingHi!=HxHi||!FMath::IsNearlyEqual(HxG.Mood,HxMd/HxCnt,1e-9)||
                        !FMath::IsNearlyEqual(HxG.Unbedded,HxUb/HxCnt,1e-9)||!FMath::IsNearlyEqual(HxG.PantryPerHead,HxPp/HxCnt,1e-9)||
                        !FMath::IsNearlyEqual(HxG.GranaryPerHead,HxGr/HxCnt,1e-9)||!FMath::IsNearlyEqual(HxG.Hungry,HxHg/HxCnt,1e-9);
                    for(int HxD=0;HxD<int(EDeath::Count);HxD++)HxBad|=HxG.Deaths[HxD]!=HxDd[HxD];
                    HxYearWrong+=HxBad;
                }
            }
            // The soul trace: one sample a day, no day skipped.
            int HxTraceWrong=HxTrace.Samples.Num()!=HxDays+1||HxTrace.Since!=HxStart||HxTrace.Dropped;
            for(int HxK=1;HxK<HxTrace.Samples.Num();HxK++)HxTraceWrong+=HxTrace.Samples[HxK].Day!=HxTrace.Samples[HxK-1].Day+1;
            int64 HxDeathsAll=0;FString HxDeathLine;
            for(int HxD=0;HxD<int(EDeath::Count);HxD++){HxDeathsAll+=HxDeaths[HxD];HxDeathLine+=FString::Printf(TEXT("%s%lld"),HxD?TEXT("/"):TEXT(""),HxDeaths[HxD]);}
            UE_LOG(LogTemp,Display,TEXT("Folk near history_count villages=%d days=%d rows=%lld births=%lld deaths_by_cause=%s given=%lld refused=%lld taken_in=%lld taken=%lld not_added=%lld first_row_wrong=%lld flow_wrong=%lld state_wrong=%lld day_list_wrong=%lld order_wrong=%lld ledger_wrong=%lld buried_wrong=%lld deaths_seen=%d years=%lld year_wrong=%lld trace_samples=%d trace_wrong=%d"),
                HxN,HxDays,HxRowsChecked,HxBirths,*HxDeathLine,HxGiven,HxRefused,HxTakenIn,HxTaken,HxNotAdded,HxFirstWrong,HxFlowWrong,HxStateWrong,HxListWrong,HxOrderWrong,
                HxLedgerWrong,HxBuriedWrong,HxDyings.Num(),HxYearRows,HxYearWrong,HxTrace.Samples.Num(),HxTraceWrong);
            TestTrue(TEXT("History rows equal an independent count from the hooks and a recount of the records, deaths match the ledger"),
                HxRowsChecked>0&&HxBirths>0&&HxDeathsAll>0&&HxDyings.Num()==HxDeathsAll&&!HxNotAdded&&!HxFirstWrong&&!HxFlowWrong&&!HxStateWrong&&!HxListWrong&&!HxOrderWrong&&!HxLedgerWrong&&!HxBuriedWrong);
            TestTrue(TEXT("Years sum and average the rows; the soul trace has one sample a day"),HxYearRows>=HxYears&&!HxYearWrong&&!HxTraceWrong);
        }
        // c. The villages table, on villages aged HxAgedYears local years (so hunger has killed) and on the live map: every cell
        // recomputed here, every measure (soul at three axes) in both orders, bands by the cuts and colours by the scales.
        {
            FFolkMap HxAged;HxAged.Found(P,HxAgedVillages,Members);HxAged.Advance(HxAgedYears*HxYear);
            auto HxValue=[](const FFolkVillageRow& HxW,EFolkMeasure HxMs,int HxAx){
                switch(HxMs){
                case EFolkMeasure::People:return double(HxW.Living);
                case EFolkMeasure::Starved:return HxW.StarvedPer1000;
                case EFolkMeasure::Mood:return HxW.Mood;
                case EFolkMeasure::Unbedded:return HxW.Unbedded;
                case EFolkMeasure::Soul:return HxW.SoulMean[HxAx];
                case EFolkMeasure::Alike:return HxW.Alike;
                default:return 0.;
                }
            };
            int64 HxTables=0,HxCells=0,HxCellWrong=0,HxOrderWrong=0,HxBandWrong=0,HxColourWrong=0,HxStarvedAll=0;int HxBandSeen[FFolkNearLaw::ScaleStops]{};
            for(int HxSet=0;HxSet<2;HxSet++){
                const FFolkMap& HxM=HxSet?*HxKept:HxAged;
                const int HxPer=FMath::Max(1,HxM.DaysPerYear);
                TArray<FFolkVillageRow> HxWant;HxWant.SetNum(HxM.Villages.Num());
                for(int HxVi=0;HxVi<HxM.Villages.Num();HxVi++){
                    const auto& HxV=HxM.Villages[HxVi];auto& HxW=HxWant[HxVi];HxW.Village=HxVi;
                    TArray<const FFolk*> HxAlive;for(const auto& HxF:HxV.Folk)if(HxF.Alive())HxAlive.Add(&HxF);
                    HxW.Living=HxAlive.Num();
                    for(const auto& HxDead:HxV.Dead)HxW.Starved+=HxDead.Cause==uint8(EDeath::Starved)&&HxDead.Died>HxM.Day-HxPer;
                    HxW.StarvedPer1000=HxW.Starved*1000./FMath::Max(1,HxW.Living);
                    HxStarvedAll+=HxW.Starved;
                    if(!HxW.Living)continue;
                    double HxMood=0,HxCover=0;
                    for(const FFolk* HxF:HxAlive){HxMood+=HxM.MoodOf(HxV,*HxF);HxCover+=(255-HxF->Cover)/255.;}
                    HxW.Mood=HxMood/HxW.Living;
                    HxW.Unbedded=(HxM.Catalogue().HouseholdBeds?HxCover:FMath::Max(0.,HxW.Living-HxV.Beds))/HxW.Living;
                    // Alikeness from the population variance per axis, two passes (mean, then squared distances).
                    double HxVar=0;
                    for(int HxA=0;HxA<SoulAxes;HxA++){
                        double HxSum=0;for(const FFolk* HxF:HxAlive)HxSum+=HxF->Soul.Q[HxA];
                        const double HxMean=HxSum/HxW.Living;HxW.SoulMean[HxA]=HxMean;
                        double HxSq=0;for(const FFolk* HxF:HxAlive)HxSq+=FMath::Square(HxF->Soul.Q[HxA]-HxMean);
                        HxVar+=HxSq/HxW.Living;
                    }
                    HxW.Alike=FMath::Max(0.,1.-FMath::Sqrt(HxVar/SoulAxes)/FolkNearLaw.SoulUniformRms);
                }
                for(int HxMi=0;HxMi<int(EFolkMeasure::Count);HxMi++){
                    const EFolkMeasure HxMs=EFolkMeasure(HxMi);
                    const bool HxIsSoul=HxMs==EFolkMeasure::Soul;
                    for(const int HxAx:{0,SoulAxes/2,SoulAxes-1})for(int HxUp=0;HxUp<2;HxUp++){
                        if(!HxIsSoul&&HxAx)continue;
                        FFolkVillageTable HxT;FFolkNear::Villages(HxM,HxMs,HxAx,HxUp==1,HxT);
                        ++HxTables;
                        HxOrderWrong+=HxT.Map!=&HxM||HxT.Day!=HxM.Day||HxT.Measure!=HxMs||HxT.Axis!=HxAx||HxT.Ascending!=(HxUp==1)||HxT.Rows.Num()!=HxWant.Num()||HxT.Order.Num()!=HxWant.Num();
                        if(HxT.Rows.Num()!=HxWant.Num())continue;
                        for(int HxVi=0;HxVi<HxWant.Num();HxVi++){
                            const auto& HxG=HxT.Rows[HxVi];const auto& HxW=HxWant[HxVi];
                            ++HxCells;
                            bool HxBad=HxG.Village!=HxVi||HxG.Living!=HxW.Living||HxG.Starved!=HxW.Starved||!FMath::IsNearlyEqual(HxG.StarvedPer1000,HxW.StarvedPer1000,1e-9)||
                                !FMath::IsNearlyEqual(HxG.Mood,HxW.Mood,1e-9)||!FMath::IsNearlyEqual(HxG.Unbedded,HxW.Unbedded,1e-9)||!FMath::IsNearlyEqual(HxG.Alike,HxW.Alike,1e-7);
                            for(int HxA=0;HxA<SoulAxes;HxA++)HxBad|=!FMath::IsNearlyEqual(HxG.SoulMean[HxA],HxW.SoulMean[HxA],1e-9);
                            HxBad|=!FMath::IsNearlyEqual(HxG.Value(HxMs,HxAx),HxValue(HxW,HxMs,HxAx),1e-7);
                            HxCellWrong+=HxBad;
                            // Band: the number of cuts (ascending) the value reaches; colour: the measure's scale at that band.
                            const double HxX=HxG.Value(HxMs,HxAx);
                            int HxBand=0;
                            for(int HxK=0;HxK<FFolkNearLaw::ScaleStops-1;HxK++)HxBand+=HxX>=(HxIsSoul?double(FolkNearLaw.SoulCuts[HxK]):FolkNearLaw.TableCuts[HxMi][HxK]);
                            HxBandWrong+=FFolkNear::MeasureBand(HxMs,HxX)!=HxBand;++HxBandSeen[HxBand];
                            const FColor HxWantColour=(HxMs==EFolkMeasure::Starved||HxMs==EFolkMeasure::Unbedded)?FolkNearLaw.StarveScale[HxBand]:HxIsSoul?FolkNearLaw.SoulScale[HxBand]:FolkNearLaw.StatScale[HxBand];
                            HxColourWrong+=FFolkNear::MeasureColour(HxMs,HxX)!=HxWantColour;
                        }
                        // The order: every village once, by value, highest first (Ascending: lowest first), ties to the lower village.
                        TArray<int> HxSeen;HxSeen.SetNumZeroed(HxWant.Num());
                        for(const int HxI:HxT.Order){if(HxSeen.IsValidIndex(HxI))++HxSeen[HxI];else ++HxOrderWrong;}
                        for(const int HxS:HxSeen)HxOrderWrong+=HxS!=1;
                        for(int HxK=1;HxK<HxT.Order.Num();HxK++){
                            const int HxP=HxT.Order[HxK-1],HxQ=HxT.Order[HxK];
                            if(!HxT.Rows.IsValidIndex(HxP)||!HxT.Rows.IsValidIndex(HxQ))continue;
                            const double HxXp=HxT.Rows[HxP].Value(HxMs,HxAx),HxXq=HxT.Rows[HxQ].Value(HxMs,HxAx);
                            HxOrderWrong+=HxXp==HxXq?HxP>HxQ:(HxUp?HxXp>HxXq:HxXp<HxXq);
                        }
                    }
                }
            }
            UE_LOG(LogTemp,Display,TEXT("Folk near history_table maps=2 aged_villages=%d aged_years=%d tables=%lld cells=%lld cell_wrong=%lld order_wrong=%lld band_wrong=%lld colour_wrong=%lld starved_last_year=%lld bands=%d/%d/%d/%d/%d"),
                HxAgedVillages,HxAgedYears,HxTables,HxCells,HxCellWrong,HxOrderWrong,HxBandWrong,HxColourWrong,HxStarvedAll,HxBandSeen[0],HxBandSeen[1],HxBandSeen[2],HxBandSeen[3],HxBandSeen[4]);
            TestTrue(TEXT("The villages table equals a recomputation for every measure and order, bands and colours by the law's cuts and scales"),
                HxTables>0&&HxCells>0&&!HxCellWrong&&!HxOrderWrong&&!HxBandWrong&&!HxColourWrong);
        }
        // d. God acts given on known days of a copy while the first village's history is counted: each is in the log with its
        // village and the day it landed, the granary takes a plenty at once, the day's counted row stays as counted, and the
        // panel's markers (the log's acts of the watched village from the day watching began) are exactly the ones given there.
        {
            FFolkMap HxGift=*HxKept;
            const auto& HxRows=HxGift.Catalogue().Acts; // folk-acts.json: row 0 the meteor gift, row 1 plenty
            const int HxGiftAt[3]{3,5,8},HxGiftVillage[3]{0,1,0},HxGiftAct[3]{0,0,1};
            const int HxActs0=HxGift.Acts.Num();
            FFolkHistory HxH;
            int HxGiven=0,HxLogWrong=0,HxGranaryWrong=0,HxRowWrong=0,HxEventWrong=0,HxMarkers=0,HxMarkersWant=0;
            int HxLanded[3]{-1,-1,-1};
            if(HxRows.Num()>=2&&HxGift.Villages.Num()>=2){
                for(int HxK=0;HxK<=HxGiftDays;HxK++){
                    if(HxK)HxGift.Advance(HxGift.Day+1);
                    FFolkNear::CountDay(HxGift,0,HxH);
                    for(int HxG=0;HxG<3;HxG++)if(HxGiftAt[HxG]==HxK){
                        const auto& HxV=HxGift.Villages[HxGiftVillage[HxG]];
                        const double HxBefore=HxV.Granary;
                        const int HxCounted=HxH.Days.Num();const FFolkDayCount HxLast=HxH.Days.Last();
                        HxLogWrong+=!HxGift.Give(HxGiftVillage[HxG],HxGiftAct[HxG]);
                        HxLanded[HxG]=HxGift.Day;++HxGiven;
                        if(HxRows[HxGiftAct[HxG]].Effect==EFolkGift::Granary)HxGranaryWrong+=HxV.Granary!=HxBefore+HxRows[HxGiftAct[HxG]].Amount;
                        // The act's event joins the day's list after the day was counted (Give lands at once, on today).
                        const int HxLog=HxActs0+HxG;
                        HxEventWrong+=HxV.DayEventsDay!=HxGift.Day||!HxV.DayEvents.ContainsByPredicate([HxLog](const FFolkEvent& HxE){return HxE.Kind==EFolkEvent::Act&&HxE.Who==HxLog;});
                        FFolkNear::CountDay(HxGift,0,HxH);
                        HxRowWrong+=HxH.Days.Num()!=HxCounted||!HxSameRow(HxH.Days.Last(),HxLast);
                    }
                }
                for(int HxG=0;HxG<3;HxG++){
                    const int HxI=HxActs0+HxG;
                    HxLogWrong+=!HxGift.Acts.IsValidIndex(HxI)||HxGift.Acts[HxI].Village!=HxGiftVillage[HxG]||HxGift.Acts[HxI].Day!=HxLanded[HxG]||HxGift.Acts[HxI].Act!=HxGiftAct[HxG];
                }
                HxLogWrong+=HxGift.Applied!=HxGift.Acts.Num();
                for(const auto& HxA:HxGift.Acts)HxMarkers+=HxA.Village==0&&HxA.Day>=HxH.Since;
                for(int HxI=0;HxI<HxActs0;HxI++)HxMarkersWant+=HxGift.Acts[HxI].Village==0&&HxGift.Acts[HxI].Day>=HxH.Since;
                for(int HxG=0;HxG<3;HxG++)HxMarkersWant+=HxGiftVillage[HxG]==0;
            }
            UE_LOG(LogTemp,Display,TEXT("Folk near history_acts act_rows=%d given=%d landed_days=%d,%d,%d since=%d log_wrong=%d granary_wrong=%d act_event_wrong=%d counted_row_changed=%d markers=%d markers_want=%d"),
                HxRows.Num(),HxGiven,HxLanded[0],HxLanded[1],HxLanded[2],HxH.Since,HxLogWrong,HxGranaryWrong,HxEventWrong,HxRowWrong,HxMarkers,HxMarkersWant);
            TestTrue(TEXT("God acts are in the log with their village and landing day; the panel's markers are the watched village's acts since watching began"),
                HxGiven==3&&!HxLogWrong&&!HxGranaryWrong&&!HxEventWrong&&!HxRowWrong&&HxMarkers>=2&&HxMarkers==HxMarkersWant);
        }
        // e. Read-only: a copy lived HxReadDays with the history, trace, years and every measure's table read every day equals
        // one lived alone.
        {
            FFolkMap HxRead=*HxKept,HxSolo=*HxKept;
            FFolkHistory HxH;FFolkSoulTrace HxTr;TArray<FFolkYear> HxY;FFolkVillageTable HxT;
            int64 HxCalls=0;
            for(int HxK=0;HxK<=HxReadDays;HxK++){
                if(HxK){HxRead.Advance(HxRead.Day+1);HxSolo.Advance(HxSolo.Day+1);}
                FFolkNear::CountDay(HxRead,0,HxH);FFolkNear::TraceSouls(HxRead,0,HxTr);FFolkNear::Years(HxH,HxRead.DaysPerYear,HxY);
                for(int HxMi=0;HxMi<int(EFolkMeasure::Count);HxMi++){
                    FFolkNear::Villages(HxRead,EFolkMeasure(HxMi),HxK%SoulAxes,HxK%2==1,HxT);
                    if(HxT.Order.Num())FFolkNear::MeasureColour(EFolkMeasure(HxMi),HxT.Rows[HxT.Order[0]].Value(EFolkMeasure(HxMi),HxK%SoulAxes));
                    ++HxCalls;
                }
            }
            const bool HxSame=Bytes(HxRead)==Bytes(HxSolo);
            UE_LOG(LogTemp,Display,TEXT("Folk near history_read_only days=%d rows=%d trace_samples=%d years=%d table_calls=%lld identical_bytes=%d"),HxReadDays,HxH.Days.Num(),HxTr.Samples.Num(),HxY.Num(),HxCalls,HxSame);
            TestTrue(TEXT("Counting history and the villages table leaves the saved bytes identical"),HxSame&&HxH.Days.Num()==HxReadDays+1);
        }
        // f. Cost on the planet (best of three): one day of the simulation, the history row after it, the villages table; and
        // so the days a frame's budget affords at the fast rates.
        {
            FFolkMap HxPlanet=*HxKept;
            FFolkHistory HxH;FFolkNear::CountDay(HxPlanet,0,HxH);FFolkVillageTable HxT;
            double HxBestAdvance=1e9,HxBestCount=1e9,HxBestTable=1e9;
            for(int HxRun=0;HxRun<3;HxRun++){
                double HxT0=FPlatformTime::Seconds();
                HxPlanet.Advance(HxPlanet.Day+1);
                HxBestAdvance=FMath::Min(HxBestAdvance,(FPlatformTime::Seconds()-HxT0)*1000.);
                HxT0=FPlatformTime::Seconds();
                FFolkNear::CountDay(HxPlanet,0,HxH);
                HxBestCount=FMath::Min(HxBestCount,(FPlatformTime::Seconds()-HxT0)*1000.);
                HxT0=FPlatformTime::Seconds();
                FFolkNear::Villages(HxPlanet,EFolkMeasure::Starved,0,false,HxT);
                HxBestTable=FMath::Min(HxBestTable,(FPlatformTime::Seconds()-HxT0)*1000.);
            }
            UE_LOG(LogTemp,Display,TEXT("Folk near history_cost planet villages=%d living=%d village0_living=%d advance_day_ms=%.3f count_day_ms=%.4f villages_table_ms=%.4f day_budget_ms=%.1f days_a_frame_affords=%.2f"),
                HxPlanet.Villages.Num(),HxPlanet.Living(),HxH.Days.Last().Living,HxBestAdvance,HxBestCount,HxBestTable,FolkNearLaw.DayBudgetMs,FolkNearLaw.DayBudgetMs/FMath::Max(1e-6,HxBestAdvance+HxBestCount));
            TestTrue(TEXT("History cost run counted a row a day"),HxH.Days.Num()==4&&!HxH.Missed);
        }
    }
    P.FolkVisit=-1;P.FolkNear.Reset();P.FolkScreen=FIntPoint(0,0);
    // f. CPU cost: positions per frame, the replan when a night falls and when a day turns, and the picture (discs,
    // house rings, family lines, the hover pick) through the fitted camera, for a village of 250 and one of 2,000.
    // Best of three runs.
    for(const int Size:{250,2000}){
        FFolkMap M;M.Found(P,1,Size);M.Advance(20);
        double BestWalk=1e9,BestPlan=1e9,BestDay=1e9,BestNightFrame=1e9,BestDayFrame=1e9;
        int Walkers=0,Living=0,NightFrames=0,DayFrames=0,SpreadWrong=0;
        // Ticks while walking until the replan has finished: the worst single frame and how many frames it took.
        auto Spread=[&](FFolkNear& N,const FFolkMap& Map,bool AtNight,double& Worst,int& Frames){
            Worst=0;Frames=0;
            do{
                const double T0=FPlatformTime::Seconds();
                N.Tick(Map,0,AtNight,EFolkTint::House,1./60.);
                Worst=FMath::Max(Worst,(FPlatformTime::Seconds()-T0)*1000.);++Frames;
            }while(!N.Rebuilt&&Frames<1000);
        };
        auto Same=[&](const FFolkNear& A,const FFolkMap& Map,bool AtNight){
            FFolkNear B;B.Tick(Map,0,AtNight,EFolkTint::House,0);
            int Wrong=A.Marks.Num()!=B.Marks.Num();
            for(int K=0;!Wrong&&K<A.Marks.Num();K++)Wrong+=A.Marks[K].Id!=B.Marks[K].Id||A.Marks[K].Goal!=B.Marks[K].Goal;
            return Wrong;
        };
        for(int Run=0;Run<3;Run++){
            // The whole replan at once (a visit starting), for night and for the next day.
            {
                FFolkNear N;N.Tick(M,0,false,EFolkTint::House,0);
                const double P0=FPlatformTime::Seconds();
                N.Tick(M,0,true,EFolkTint::House,0);
                BestPlan=FMath::Min(BestPlan,(FPlatformTime::Seconds()-P0)*1000.);
                FFolkMap Next=M;Next.Advance(Next.Day+1);
                FFolkNear D;D.Tick(M,0,false,EFolkTint::House,0);
                const double D0=FPlatformTime::Seconds();
                D.Tick(Next,0,false,EFolkTint::House,0);
                BestDay=FMath::Min(BestDay,(FPlatformTime::Seconds()-D0)*1000.);
            }
            // As played: a night falls while people walk, the replan spread over frames, then the village walks home.
            FFolkNear N;
            N.Tick(M,0,false,EFolkTint::House,0);
            double Worst;int Frames;
            Spread(N,M,true,Worst,Frames);
            BestNightFrame=FMath::Min(BestNightFrame,Worst);NightFrames=Frames;SpreadWrong+=Same(N,M,true);
            const int Walk=120;
            const double W0=FPlatformTime::Seconds();
            int Most=0;
            for(int F=0;F<Walk;F++){N.Tick(M,0,true,EFolkTint::House,1./60.);Most=FMath::Max(Most,N.Walking);}
            BestWalk=FMath::Min(BestWalk,(FPlatformTime::Seconds()-W0)*1000./Walk);
            Walkers=Most;Living=N.Living;
            // A day turns by day while people walk: new tasks, new places.
            FFolkMap Next=M;
            FFolkNear D;D.Tick(Next,0,false,EFolkTint::House,0);
            Next.Advance(Next.Day+1);
            Spread(D,Next,false,Worst,Frames);
            BestDayFrame=FMath::Min(BestDayFrame,Worst);DayFrames=Frames;SpreadWrong+=Same(D,Next,false);
        }
        // Where everyone ends up, as one checksum over every goal by day and by night (a faster replan must not move anyone).
        uint32 Sum[2]={0,0};
        for(int Night=0;Night<2;Night++){
            FFolkNear N;N.Tick(M,0,Night==1,EFolkTint::House,0);
            for(const auto& K:N.Marks)Sum[Night]=FCrc::MemCrc32(&K.Goal,sizeof(K.Goal),FCrc::MemCrc32(&K.Id,sizeof(K.Id),Sum[Night]));
        }
        UE_LOG(LogTemp,Display,TEXT("Folk near cost living=%d walking=%d frame_ms=%.4f us_per_person=%.3f night_replan_at_once_ms=%.4f day_replan_at_once_ms=%.4f spread: night_worst_frame_ms=%.4f frames=%d day_worst_frame_ms=%.4f frames=%d goals_differ_from_at_once=%d goals_day=%08x goals_night=%08x"),
            Living,Walkers,BestWalk,BestWalk*1000./FMath::Max(1,Living),BestPlan,BestDay,BestNightFrame,NightFrames,BestDayFrame,DayFrames,SpreadWrong,Sum[0],Sum[1]);
        TestTrue(TEXT("Cost run walked"),Walkers>0&&Living>0);
        TestTrue(TEXT("A replan spread over frames ends with the goals of the replan done at once"),!SpreadWrong);
        // History (best of three): a day's row right after the day turns, and the villages table.
        {
            FFolkMap HcStep=M;FFolkHistory HcH;FFolkNear::CountDay(HcStep,0,HcH);FFolkVillageTable HcT;
            double HcBestCount=1e9,HcBestTable=1e9;
            for(int HcRun=0;HcRun<3;HcRun++){
                HcStep.Advance(HcStep.Day+1);
                double HcT0=FPlatformTime::Seconds();
                FFolkNear::CountDay(HcStep,0,HcH);
                HcBestCount=FMath::Min(HcBestCount,(FPlatformTime::Seconds()-HcT0)*1000.);
                HcT0=FPlatformTime::Seconds();
                FFolkNear::Villages(HcStep,EFolkMeasure::Starved,0,false,HcT);
                HcBestTable=FMath::Min(HcBestTable,(FPlatformTime::Seconds()-HcT0)*1000.);
            }
            UE_LOG(LogTemp,Display,TEXT("Folk near history_cost living=%d count_day_ms=%.4f villages_table_ms=%.4f rows=%d missed=%lld"),
                HcH.Days.Last().Living,HcBestCount,HcBestTable,HcH.Days.Num(),HcH.Missed);
            TestTrue(TEXT("History cost run counted a row a day"),HcH.Days.Num()==4&&!HcH.Missed);
        }
        // The picture, as drawn each frame, for the person with the most lines and rings.
        const auto Kept=P.Folk;
        P.Folk=MakeShared<FFolkMap>(M);
        ON_SCOPE_EXIT{P.Folk=Kept;P.FolkVisit=-1;P.FolkNear.Reset();P.FolkScreen=FIntPoint(0,0);};
        P.FolkScreen=FIntPoint(1280,720);
        if(TestTrue(TEXT("Visit the cost village"),Visit(0))){
            auto& N=*P.FolkNear;
            const auto& Map=*P.Folk;
            int Who=-1,Most=-1;
            for(int A=0;A<Map.Villages[0].Folk.Num();A++)if(Map.Villages[0].Folk[A].Alive()){
                FFolkFamily Fam;FFolkNear::Family(Map,0,A,Fam);
                if(Fam.Lines.Num()+Fam.Members.Num()>Most){Most=Fam.Lines.Num()+Fam.Members.Num();Who=A;}
            }
            const auto E=P.FolkEye(P.FolkFitHeight,P.FolkAim);
            double BestDiscs=1e9,BestAll=1e9;
            int Tris=0,Lines=0,Rings=0;
            for(int Run=0;Run<3;Run++)for(int Family=0;Family<2;Family++){
                const int Frames=30;
                const double T0=FPlatformTime::Seconds();
                for(int F=0;F<Frames;F++){
                    N.Screen(E,N.Discs);
                    const int Hover=FFolkNear::Pick(N.Discs,Open);
                    if(Family)FFolkNear::Family(Map,0,Who,N.Kin);
                    Illumination::FBrush Brush(1.f,N.Discs.Num()*FMath::Max(6,L.DiscSides)*2+4096);
                    Lines=PaintFolkNear(Brush,1.f,FVector2D(1280,720),N,Family?&N.Kin:nullptr,Hover);
                    Tris=Brush.Batch.TriangleList.Num();
                }
                double& Best=Family?BestAll:BestDiscs;
                Best=FMath::Min(Best,(FPlatformTime::Seconds()-T0)*1000./Frames);
                Rings=N.Kin.Members.Num();
            }
            UE_LOG(LogTemp,Display,TEXT("Folk near draw_cost living=%d discs_ms=%.4f with_family_ms=%.4f lines=%d house_rings=%d triangles=%d"),
                N.Living,BestDiscs,BestAll,Lines,Rings,Tris);
            // With the regard web and colour by regard toward that person, and with event marks at the cap. The marks here are
            // cost fixtures only (ten links between people on screen, never shown); the words are drawn by the HUD, not measured.
            double BestWeb=1e9,BestShade=1e9,BestTies=1e9,BestMarks=1e9;
            int TieLines=0,MarksPainted=0;
            for(int Run=0;Run<3;Run++){
                double T0=FPlatformTime::Seconds();
                FFolkNear::Webs(Map,0,Who,N.Web);
                BestWeb=FMath::Min(BestWeb,(FPlatformTime::Seconds()-T0)*1000.);
                N.Tick(Map,0,false,EFolkTint::Regard,0);N.ShadedTint=EFolkTint::None;
                T0=FPlatformTime::Seconds();
                N.Shade(Map,EFolkTint::Regard,Who);
                BestShade=FMath::Min(BestShade,(FPlatformTime::Seconds()-T0)*1000.);
            }
            FFolkNear::Family(Map,0,Who,N.Kin);
            for(int Run=0;Run<3;Run++)for(int Marked=0;Marked<2;Marked++){
                N.Happenings.Reset();
                if(Marked){
                    N.Screen(E,N.Discs);
                    for(int K=0;K<L.HappeningsShown&&2*K+1<N.Discs.Num();K++){
                        FFolkNear::FHappening H;H.Count=2;H.Born=N.Clock;H.Text=TEXT("gave 3.2 food");
                        for(int I=0;I<2;I++){const int S=N.Discs[N.Discs.Num()-1-2*K-I].Slot;H.Slots[I]=int16(S);H.Ids[I]=N.Marks[S].Id;H.At[I]=N.Marks[S].At;}
                        N.Happenings.Add(H);
                    }
                }
                const int Frames=30;
                const double T0=FPlatformTime::Seconds();
                for(int F=0;F<Frames;F++){
                    N.Screen(E,N.Discs);
                    const int Hover=FFolkNear::Pick(N.Discs,Open);
                    N.Shade(Map,EFolkTint::Regard,Who);
                    Illumination::FBrush Brush(1.f,N.Discs.Num()*FMath::Max(6,L.DiscSides)*2+8192);
                    FFolkNearPainted Out;
                    PaintFolkNear(Brush,1.f,FVector2D(1280,720),N,&N.Kin,Hover,EFolkLines::Both,&N.Web,&Out);
                    TArray<FFolkNearLabel> Labels;
                    MarksPainted=PaintHappenings(Brush,1.f,N,E,&Labels);
                    TieLines=Out.Regard;
                }
                double& Best=Marked?BestMarks:BestTies;
                Best=FMath::Min(Best,(FPlatformTime::Seconds()-T0)*1000./Frames);
            }
            N.Happenings.Reset();
            // With the house shown: the tree of the person with the most lines and rings, its ground lines, and the tree panel.
            {
                double BestTree=1e9,BestHouse=1e9;int TreeNodes=0,Descent=0;
                const FBox2D Box(FVector2D(418,532),FVector2D(1402,714));
                for(int Run=0;Run<3;Run++){
                    double T0=FPlatformTime::Seconds();
                    FFolkNear::Trees(Map,0,Who,N.Tree);
                    BestTree=FMath::Min(BestTree,(FPlatformTime::Seconds()-T0)*1000.);
                    const int Frames=30;
                    T0=FPlatformTime::Seconds();
                    for(int F=0;F<Frames;F++){
                        N.Screen(E,N.Discs);
                        Illumination::FBrush Brush(1.f,N.Discs.Num()*FMath::Max(6,L.DiscSides)*2+8192);
                        FFolkNearPainted Out;
                        PaintFolkNear(Brush,1.f,FVector2D(1280,720),N,&N.Kin,FFolkNear::Pick(N.Discs,Open),EFolkLines::Family,nullptr,&Out,&N.Tree);
                        Illumination::FBrush Panel(1.f,N.Tree.Nodes.Num()*40+1024);
                        FFolkNear::PlaceTree(N.Tree,Box,N.TreeAt,N.TreeRadius);
                        TreeNodes=PaintFolkTree(Panel,N,N.Tree,N.TreeAt,N.TreeRadius,-1);Descent=Out.Descent;
                    }
                    BestHouse=FMath::Min(BestHouse,(FPlatformTime::Seconds()-T0)*1000./Frames);
                }
                UE_LOG(LogTemp,Display,TEXT("Folk near draw_cost_house living=%d house_members=%d generations=%d tree_build_ms=%.4f frame_with_house_ms=%.4f tree_nodes=%d descent_lines=%d"),
                    N.Living,N.Tree.Members,N.Tree.Generations,BestTree,BestHouse,TreeNodes,Descent);
            }
            // The mind: the card read for the person with the most memory lines, colour by mood, memory lines, marks at the cap.
            {
                int Mindful=-1,MostRecalled=-1;
                for(int A=0;A<Map.Villages[0].Folk.Num();A++)if(Map.Villages[0].Folk[A].Alive()){
                    FFolkRecall R;FFolkNear::Recalls(Map,0,A,R);
                    if(R.Lines.Num()>MostRecalled){MostRecalled=R.Lines.Num();Mindful=A;}
                }
                double BestRecall=1e9,BestMood=1e9,BestMind=1e9;int MemoryLines=0,Marked=0,Remembered=0;
                FFolkNear::Family(Map,0,Mindful,N.Kin);
                for(int Run=0;Run<3;Run++){
                    double T0=FPlatformTime::Seconds();
                    FFolkNear::Recalls(Map,0,Mindful,N.Recall);
                    BestRecall=FMath::Min(BestRecall,(FPlatformTime::Seconds()-T0)*1000.);
                    N.ShadedTint=EFolkTint::None;
                    T0=FPlatformTime::Seconds();
                    N.Shade(Map,EFolkTint::Mood,Mindful);
                    BestMood=FMath::Min(BestMood,(FPlatformTime::Seconds()-T0)*1000.);
                }
                N.Tick(Map,0,false,EFolkTint::Mood,0);
                N.Screen(E,N.Discs);
                N.Happenings.Reset();
                for(int K=0;K<L.HappeningsShown&&2*K+1<N.Discs.Num();K++){
                    FFolkNear::FHappening H;H.Count=2;H.Born=N.Clock;H.Text=TEXT("gave 3.2 food");
                    for(int I=0;I<2;I++){const int S=N.Discs[N.Discs.Num()-1-2*K-I].Slot;H.Slots[I]=int16(S);H.Ids[I]=N.Marks[S].Id;H.At[I]=N.Marks[S].At;}
                    N.Happenings.Add(H);
                }
                for(int Run=0;Run<3;Run++){
                    const int Frames=30;
                    const double T0=FPlatformTime::Seconds();
                    for(int F=0;F<Frames;F++){
                        N.Screen(E,N.Discs);
                        const int Hover=FFolkNear::Pick(N.Discs,Open);
                        N.Shade(Map,EFolkTint::Mood,Mindful);
                        Illumination::FBrush Brush(1.f,N.Discs.Num()*FMath::Max(6,L.DiscSides)*2+8192);
                        FFolkNearPainted Out;
                        PaintFolkNear(Brush,1.f,FVector2D(1280,720),N,&N.Kin,Hover,EFolkLines::Memory,&N.Web,&Out);
                        TArray<FFolkNearLabel> Labels;
                        Marked=PaintHappenings(Brush,1.f,N,E,&Labels);
                        MemoryLines=Out.Memory;
                    }
                    BestMind=FMath::Min(BestMind,(FPlatformTime::Seconds()-T0)*1000./Frames);
                }
                Remembered=N.Recall.Felt.Num();
                N.Happenings.Reset();
                // Stories: built at a day turn (best of three); every other frame only the headline and log checks run.
                {
                    double BestStory=1e9,BestCheck=1e9;
                    for(int Run=0;Run<3;Run++){
                        const double T0=FPlatformTime::Seconds();
                        FFolkNear::Story(Map,0,N.Household,N.Stories);
                        BestStory=FMath::Min(BestStory,(FPlatformTime::Seconds()-T0)*1000.);
                        const double T1=FPlatformTime::Seconds();
                        for(int F=0;F<100;F++){FFolkNear::Headlines(Map,0,0,N.Headline);FFolkNear::Logs(Map,0,Mindful,N.Log);}
                        BestCheck=FMath::Min(BestCheck,(FPlatformTime::Seconds()-T1)*1000./100);
                    }
                    // Circles: built at a day turn (best of three), and a frame coloured by circle with the ties inside and halos.
                    double BestCircle=1e9,BestCircleFrame=1e9;int CircleEdges=0;
                    for(int Run=0;Run<3;Run++){
                        N.Circles=FFolkCircles();
                        const double T2=FPlatformTime::Seconds();
                        FFolkNear::Circle(Map,0,N.Household,N.Circles);
                        BestCircle=FMath::Min(BestCircle,(FPlatformTime::Seconds()-T2)*1000.);
                    }
                    {
                        const EFolkTint WasTint=N.Tint;N.Tint=EFolkTint::Circle;
                        for(int Run=0;Run<3;Run++){
                            const double T3=FPlatformTime::Seconds();
                            for(int F=0;F<30;F++){
                                N.Screen(E,N.Discs);
                                Illumination::FBrush Brush(1.f,N.Discs.Num()*FMath::Max(6,L.DiscSides)*4+8192);
                                FFolkNearPainted Out;
                                PaintFolkNear(Brush,1.f,FVector2D(1280,720),N,nullptr,-1,EFolkLines::Family,nullptr,&Out);
                                CircleEdges=Out.CircleEdges;
                            }
                            BestCircleFrame=FMath::Min(BestCircleFrame,(FPlatformTime::Seconds()-T3)*1000./30);
                        }
                        N.Tint=WasTint;
                    }
                    UE_LOG(LogTemp,Display,TEXT("Folk near draw_cost_circles living=%d circles=%d edges=%d candidates=%d rounds=%d circle_build_ms=%.4f frame_coloured_by_circle_with_ties_and_halos_ms=%.4f edges_painted=%d"),
                        N.Living,N.Circles.List.Num(),N.Circles.Edges.Num(),N.Circles.Candidates,N.Circles.Rounds,BestCircle,BestCircleFrame,CircleEdges);
                    UE_LOG(LogTemp,Display,TEXT("Folk near draw_cost_stories living=%d stories=%d story_build_ms=%.4f headline_and_log_check_per_frame_ms=%.5f"),N.Living,N.Stories.List.Num(),BestStory,BestCheck);
                    // The self: the card's read (sheet, calling, needs, memories) and the web with esteemers, once per selection and
                    // day; colour by a stat, once per stat and day; a frame coloured by a stat with regard lines and esteem cores.
                    {
                        double BestSheet=1e9,BestEsteem=1e9,BestStat=1e9,BestSelf=1e9;int Cores=0;
                        for(int Run=0;Run<3;Run++){
                            double T4=FPlatformTime::Seconds();
                            FFolkNear::Recalls(Map,0,Mindful,N.Recall);
                            BestSheet=FMath::Min(BestSheet,(FPlatformTime::Seconds()-T4)*1000.);
                            T4=FPlatformTime::Seconds();
                            FFolkNear::Webs(Map,0,Mindful,N.Web);
                            BestEsteem=FMath::Min(BestEsteem,(FPlatformTime::Seconds()-T4)*1000.);
                            N.ShadedTint=EFolkTint::None;N.StatPick=Run%FMath::Max(1,Map.Catalogue().Sheet.Stats.Num());
                            T4=FPlatformTime::Seconds();
                            N.Shade(Map,EFolkTint::Stat,Mindful);
                            BestStat=FMath::Min(BestStat,(FPlatformTime::Seconds()-T4)*1000.);
                        }
                        const EFolkTint WasTint=N.Tint;N.Tint=EFolkTint::Stat;
                        for(int Run=0;Run<3;Run++){
                            const double T5=FPlatformTime::Seconds();
                            for(int F=0;F<30;F++){
                                N.Screen(E,N.Discs);
                                N.Shade(Map,EFolkTint::Stat,Mindful);
                                Illumination::FBrush Brush(1.f,N.Discs.Num()*FMath::Max(6,L.DiscSides)*2+8192);
                                FFolkNearPainted Out;
                                PaintFolkNear(Brush,1.f,FVector2D(1280,720),N,&N.Kin,-1,EFolkLines::Regard,&N.Web,&Out);
                                Cores=Out.Cores.Num();
                            }
                            BestSelf=FMath::Min(BestSelf,(FPlatformTime::Seconds()-T5)*1000./30);
                        }
                        N.Tint=WasTint;
                        UE_LOG(LogTemp,Display,TEXT("Folk near draw_cost_self living=%d card_read_with_sheet_ms=%.4f web_with_esteemers_ms=%.4f esteemers=%d stat_colour_rebuild_ms=%.4f frame_coloured_by_stat_with_regard_lines_and_esteem_cores_ms=%.4f cores=%d"),
                            N.Living,BestSheet,BestEsteem,N.Web.Esteemers.Num(),BestStat,BestSelf,Cores);
                    }
                    // Souls: the village's souls once per day (or circles change), the kindred search once per selection and day,
                    // the trace's daily look (every frame: a day check), colour by a soul axis once per axis and day, and a frame
                    // coloured by an axis with kindred lines and the card's soul sheet read.
                    {
                        double BestSouls=1e9,BestKin=1e9,BestTrace=1e9,BestColour=1e9,BestFrame=1e9;int KinPainted=0;
                        for(int Run=0;Run<3;Run++){
                            double T6=FPlatformTime::Seconds();
                            FFolkNear::Souls(Map,0,&N.Circles,N.Soul);
                            BestSouls=FMath::Min(BestSouls,(FPlatformTime::Seconds()-T6)*1000.);
                            T6=FPlatformTime::Seconds();
                            FFolkNear::Kindreds(Map,0,Mindful,N.Kindred);
                            BestKin=FMath::Min(BestKin,(FPlatformTime::Seconds()-T6)*1000.);
                            N.Trace=FFolkSoulTrace();FFolkNear::TraceSouls(Map,0,N.Trace);
                            T6=FPlatformTime::Seconds();
                            for(int F=0;F<100;F++)FFolkNear::TraceSouls(Map,0,N.Trace);
                            BestTrace=FMath::Min(BestTrace,(FPlatformTime::Seconds()-T6)*1000./100);
                            N.ShadedTint=EFolkTint::None;N.SoulPick=Run;
                            T6=FPlatformTime::Seconds();
                            N.Shade(Map,EFolkTint::Soul,Mindful);
                            BestColour=FMath::Min(BestColour,(FPlatformTime::Seconds()-T6)*1000.);
                        }
                        const EFolkTint WasTint=N.Tint;N.Tint=EFolkTint::Soul;
                        for(int Run=0;Run<3;Run++){
                            const double T7=FPlatformTime::Seconds();
                            for(int F=0;F<30;F++){
                                N.Screen(E,N.Discs);
                                N.Shade(Map,EFolkTint::Soul,Mindful);
                                Illumination::FBrush Brush(1.f,N.Discs.Num()*FMath::Max(6,L.DiscSides)*2+8192);
                                FFolkNearPainted Out;
                                PaintFolkNear(Brush,1.f,FVector2D(1280,720),N,&N.Kin,-1,EFolkLines::Kindred,&N.Web,&Out);
                                KinPainted=Out.Kindred;
                            }
                            BestFrame=FMath::Min(BestFrame,(FPlatformTime::Seconds()-T7)*1000./30);
                        }
                        N.Tint=WasTint;
                        UE_LOG(LogTemp,Display,TEXT("Folk near draw_cost_soul living=%d village_souls_ms=%.4f kindred_search_ms=%.4f trace_look_per_frame_ms=%.5f soul_colour_rebuild_ms=%.4f frame_coloured_by_soul_with_kindred_lines_ms=%.4f kindred_painted=%d"),
                            N.Living,BestSouls,BestKin,BestTrace,BestColour,BestFrame,KinPainted);
                    }
                }
                UE_LOG(LogTemp,Display,TEXT("Folk near draw_cost_mind living=%d card_read_ms=%.4f remembered=%d mood_colour_rebuild_ms=%.4f frame_with_mood_colour_memory_lines_and_marks_at_cap_ms=%.4f memory_lines=%d marks=%d"),
                    N.Living,BestRecall,Remembered,BestMood,BestMind,MemoryLines,Marked);
            }
            UE_LOG(LogTemp,Display,TEXT("Folk near draw_cost_web living=%d ties=%d web_rebuild_ms=%.4f regard_lines=%d regard_colour_rebuild_ms=%.4f frame_with_regard_lines_and_regard_colour_ms=%.4f frame_with_marks_at_cap_ms=%.4f marks=%d"),
                N.Living,Map.Villages[0].Ties.Num(),BestWeb,TieLines,BestShade,BestTies,BestMarks,MarksPainted);
        }
    }
    return true;
}
#endif
