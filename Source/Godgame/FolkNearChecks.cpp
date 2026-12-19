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
        }
    }
    return true;
}
#endif
