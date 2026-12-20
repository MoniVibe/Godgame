#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Winter.h"
#include "PackHistory.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "HerdSkin.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHerdGaitCheck,"Godgame.Genesis.Gait",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FHerdGaitCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    using namespace AnimalSkin;
    FTraveller A{};
    A.Scale=1.;
    FSubject Subject{};
    const auto& Skins=HerdSkins();
    if(!TestTrue(TEXT("Stock rigs prepared"),Skins.Ready))return false;
    for(int Shape=0;Shape<FHerdSkins::Count;Shape++){
        A.Wolf=Shape==FHerdSkins::Hunter;
        const auto& Model=Skins.Models[Shape];
        for(const auto* Mesh:{&Model.Review,&Model.Herd,&Model.Far}){
            const double Height=Mesh->Height*(A.Wolf?HerdArt.HunterMetres:HerdArt.GrazerMetres);
            auto Day=[&](double Seconds){return FHerdPose::Sample(A,&Subject,nullptr,Seconds,Height,false,false);};
            Subject=FSubject{};
            Subject.Act=EAct::Run;
            TestTrue(TEXT("Blocked run plants feet"),Day(0).Nearest()==FHerdPose::Stand);
            Subject.Speed=NurseryLaw.Walk;
            Subject.Stride=UE_DOUBLE_PI*Height*Motion.Walk.Stride*.25;
            const auto Walk=Day(0);
            Subject.Speed=NurseryLaw.Dash;
            Subject.Stride=UE_DOUBLE_PI*Height*Motion.Run.Stride*.25;
            const auto Run=Day(0);
            TestTrue(TEXT("Quarter cycles use actual travel"),Walk.Nearest()==FHerdPose::Samples/4&&
                Run.Nearest()==FHerdPose::Samples+Walk.Nearest()&&Day(4).Nearest()==Run.Nearest());
            Subject.Speed=0;Subject.Act=EAct::Rest;Subject.Down=1.;
            const auto Bed=Day(0);
            TestTrue(TEXT("Sleep breath uses simulation seconds"),Bed.Nearest()==FHerdPose::Bed&&
                Day(.25/Motion.BreathHz).Breath>Bed.Breath);
            Subject.Act=EAct::Dead;
            TestFalse(TEXT("Death is not rest"),Day(0).Resting);
            const auto& Standing=Mesh->Frames[FHerdPose::Stand];
            float Floor=FLT_MAX,Drop=0,Spread=0;
            for(int I=0;I<Standing.Num();I++){
                const auto& Sleeping=Mesh->Frames[Bed.Nearest()][I].Point;
                Floor=FMath::Min(Floor,Sleeping.Z);
                Drop=FMath::Max(Drop,Standing[I].Point.Z-Sleeping.Z);
                Spread=FMath::Max(Spread,(Mesh->Frames[Run.Nearest()][I].Point-Mesh->Frames[Walk.Nearest()][I].Point).Size());
            }
            TestTrue(TEXT("Sprint geometry differs and resting trunk lowers over planted feet"),
                Spread>.1f*Mesh->Height&&Drop>.4f*Mesh->Height&&FMath::Abs(Floor)<.05f*Mesh->Height);
        }
    }
    FTrailMove Path{};
    Path.Velocity=FVector2D(SightLaw.PursuitMps,0);Path.Until=2;
    Path.TravelMps=TrailLaw.StalkMps;Path.DepartS=10;Path.Destination=FVector2D(50,0);
    auto Trail=[&](double S,bool Eating=false){return FHerdPose::Sample(A,nullptr,&Path,S,1.,Eating,false);};
    TestTrue(TEXT("Burst, quiet recovery, departure"),Trail(1).First==FHerdPose::Samples&&
        Trail(5).Nearest()==FHerdPose::Bed&&!Trail(5,true).Resting&&Trail(11).First==0);
    return !HasAnyErrors();
}
