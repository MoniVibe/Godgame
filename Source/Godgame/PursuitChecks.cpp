#include "FirstDay.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisPursuitCheck,"Godgame.Genesis.Pursuit",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FGenesisPursuitCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    const auto& R=NurseryLaw;
    FFirstDay Day;
    Day.Start();
    const int N=Day.GridExtent;
    Day.Grid.SetNum((2*N+1)*(2*N+1));
    const FVector2D Goal(6,0),Rock(2,0);
    constexpr double Radius=.68;
    auto Runner=[&](bool Hunting){
        auto A=Day.Life[Hunting?FFirstDay::FirstHunter:FFirstDay::Focus];
        A.At={0,0};A.Facing={1,0};A.SteerSide=1;
        A.Act=Hunting?EAct::Stalk:EAct::Run;
        return A;
    };
    auto Advance=[&](FSubject& A){
        A.LastSpeed=A.Speed;A.Speed=0;
        Day.Move(A,Goal,R.Stalk);
    };
    for(bool Hunting:{false,true}){
        auto Straight=Runner(Hunting);
        Advance(Straight);
        TestTrue(TEXT("Open ground preserves direct heading"),Straight.At.X>0&&Straight.At.Y==0);
        Day.Blocks.Add({Rock,Radius});
        auto A=Runner(Hunting);
        Advance(A);
        TestTrue(TEXT("Turn before impact"),A.At.Y>0);
        double Least=FVector2D::Distance(A.At,Rock);
        for(int I=0;I<80;I++){
            Advance(A);
            Least=FMath::Min(Least,FVector2D::Distance(A.At,Rock));
        }
        TestTrue(TEXT("Pass rock and rejoin route"),Least>=Radius+R.ClearanceM&&FVector2D::Distance(A.At,Goal)<R.ClearanceM);
        Day.Blocks.Reset();
    }
    auto& Barrier=Day.Grid[N*(2*N+1)+N+2];
    Barrier.Z=R.GradeLimit*R.CellM+1.;
    auto Climber=Runner(true);
    Advance(Climber);
    TestTrue(TEXT("Avoid steep grade"),Climber.At.Y>0);
    Barrier={0,R.WadeM+1.};
    auto Flight=Runner(false);
    Advance(Flight);
    TestTrue(TEXT("Avoid deep water"),Flight.At.Y>0);
    Day.Forage.Add({FVector2D(R.LookCells*R.CellM,0).GetRotated(-R.SlideAngle),nullptr,1.,Foraging.BrushHeightM});
    Flight=Runner(false);
    Advance(Flight);
    TestTrue(TEXT("Live cover breaks equal detour tie"),Flight.At.Y<0);
    Day.Forage.Reset();
    for(bool Blocked:{false,true}){
        Barrier={0,Blocked?R.WadeM+1.:0.};
        constexpr int Runs=256,Steps=48;
        const double Start=FPlatformTime::Seconds();
        for(int I=0;I<Runs;I++){
            auto A=Runner(I%2==0);
            for(int J=0;J<Steps;J++)Advance(A);
        }
        const double Us=(FPlatformTime::Seconds()-Start)*1.e6/(Runs*Steps);
        AddInfo(FString::Printf(TEXT("Pursuit blocked=%d %d moves incl. runner setup %.3f us/animal/step"),int(Blocked),Runs*Steps,Us));
    }
    // Once lost, a distant quarry disappearing cannot erase the observer's memory.
    Day.Start();
    Day.Grid.SetNum((2*N+1)*(2*N+1));
    Day.Count=2;
    Day.Life[1]=Day.Life[FFirstDay::FirstHunter];
    auto& W=Day.Life[1];
    W.At={0,0};W.Facing={1,0};W.Quarry=0;W.Trace=R.TraceS;W.LastKnown=Goal;
    Day.Life[0].Mother=-1;Day.Life[0].At={-R.RoamM,0};Day.Life[0].Act=EAct::Dead;
    Day.Step(1.);
    TestTrue(TEXT("Unobserved loss ages trace normally"),!W.Seen&&!W.Heard&&W.Quarry==0&&
        W.LastKnown==Goal&&FMath::IsNearlyEqual(W.Trace,R.TraceS-R.Step));
    return true;
}
#endif
