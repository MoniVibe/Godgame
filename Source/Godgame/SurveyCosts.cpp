#include "PlanetLab.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Camera/CameraActor.h"
#include "Engine/Engine.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisCosts,"Godgame.Genesis.Costs",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FGenesisCosts::RunTest(const FString& Params)
{
    AGenesis* Planet=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            Planet=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!Planet||!Planet->Camera){AddError(TEXT("Requires Genesis in -game"));return false;}
    auto& P=*Planet;
    const bool WasDirector=P.Director;
    P.Director=true;
    if(P.InSystem)P.CloseSystem(-1);
    const int32 Seed=P.Seed;
    UE_LOG(LogTemp,Display,TEXT("GenesisCost seed=%d radius_km=%.1f cells=%d refinement=%.2f game-thread call times only, excludes GPU and between-frame waits"),Seed,P.RadiusKm,P.Cells,P.Refinement);

    // Same large camera jumps as Genesis.Surface. Measure terrain requests, not FPS.
    auto Flight=[&](const TCHAR* Stage){
        const double Start=FPlatformTime::Seconds();
        P.Home();
        const double HomeMs=(FPlatformTime::Seconds()-Start)*1000.;
        TArray<double,TInlineAllocator<33>> Times;
        double TotalMs=0;
        int32 PeakTiles=0;
        for(int Step=0;Step<=32;++Step){
            const double Begin=FPlatformTime::Seconds();
            P.Route(Step/32.);
            P.Refresh();
            const double Ms=(FPlatformTime::Seconds()-Begin)*1000.;
            Times.Add(Ms);
            TotalMs+=Ms;
            PeakTiles=FMath::Max(PeakTiles,P.Tiles.Num());
        }
        const double FirstMs=Times[0];
        Times.Sort();
        UE_LOG(LogTemp,Display,TEXT("GenesisCost flight=%s home_ms=%.3f poses=%d first_ms=%.3f median_ms=%.3f worst_ms=%.3f total_ms=%.3f peak_active_tiles=%d"),
            Stage,HomeMs,Times.Num(),FirstMs,Times[Times.Num()/2],Times.Last(),TotalMs,PeakTiles);
        TestEqual(TEXT("Flight uses original seed"),P.Seed,Seed);
        TestEqual(TEXT("Reached ground"),P.Altitude,P.FloorMetres,.001);
    };
    Flight(TEXT("first"));
    const FVector Landing=P.Axis;
    const double Height=P.Here.Height;

    // Also sample the same 18 s x 30 Hz path as the packaged flight capture.
    TArray<double> FrameTimes;
    P.Home();P.Refresh();
    double Sum=0;int WorstPose=0;
    for(int F=0;F<540;++F){
        const double TickStart=FPlatformTime::Seconds();
        P.Route(F/539.);P.Refresh();
        FrameTimes.Add((FPlatformTime::Seconds()-TickStart)*1000.);
        Sum+=FrameTimes.Last();
        if(FrameTimes.Last()>FrameTimes[WorstPose])WorstPose=F;
    }
    FrameTimes.Sort();
    UE_LOG(LogTemp,Display,TEXT("GenesisCost continuous=540 mean_ms=%.3f median_ms=%.3f p95_ms=%.3f worst_ms=%.3f worst_pose=%d"),
        Sum/540,FrameTimes[270],FrameTimes[512],FrameTimes.Last(),WorstPose);
    P.Home();P.Refresh();
    const bool Cached=P.Lab.IsValid()&&P.Lab->Seed==P.Seed;
    double Begin=FPlatformTime::Seconds();
    P.OpenLab();
    const double LabMs=(FPlatformTime::Seconds()-Begin)*1000.;
    auto& L=*P.Lab;
    if(Cached)L.Restart();
    Begin=FPlatformTime::Seconds();
    for(int Step=0;Step<L.Steps;++Step)L.Step(P);
    const double PairMs=(FPlatformTime::Seconds()-Begin)*1000.;
    const int64 ArrayBytes=L.Grid.GetAllocatedSize()+L.Address.GetAllocatedSize()+L.Tri.GetAllocatedSize()
        +L.Impacts.GetAllocatedSize()+L.Flux.GetAllocatedSize()+L.Moisture.GetAllocatedSize()
        +L.Branch[0].Surface.GetAllocatedSize()+L.Branch[1].Surface.GetAllocatedSize();
    UE_LOG(LogTemp,Display,TEXT("GenesisCost lab_open_ms=%.3f cached=%d nodes=%d paired_array_bytes=%lld epochs=%d pair_total_ms=%.3f pair_mean_ms=%.3f no_redraw"),
        LabMs,int32(Cached),L.Grid.Num(),ArrayBytes,L.Steps,PairMs,PairMs/L.Steps);
    TestEqual(TEXT("Completed both histories"),L.Age,L.Steps);
    TestEqual(TEXT("Applied scheduled impacts"),L.Branch[1].Impacts,P.ImpactCount);
    L.Restart();
    P.CloseLab();

    Flight(TEXT("before_1"));
    Flight(TEXT("before_2"));
    P.Home();P.Refresh();
    Begin=FPlatformTime::Seconds();
    P.OpenSystem();
    const double OpenMs=(FPlatformTime::Seconds()-Begin)*1000.;
    constexpr int Advances=1000;
    Begin=FPlatformTime::Seconds();
    for(int Step=0;Step<Advances;++Step)P.AdvanceSystem(1.);
    const double UpdateUs=(FPlatformTime::Seconds()-Begin)*1.e6;
    P.AdvanceSystem(-double(Advances));
    Begin=FPlatformTime::Seconds();
    P.CloseSystem(-1);
    const double CloseMs=(FPlatformTime::Seconds()-Begin)*1000.;
    UE_LOG(LogTemp,Display,TEXT("GenesisCost system_open_ms=%.3f advances=%d step_myr=1 total_us=%.3f mean_us=%.3f scalar_only system_close_ms=%.3f"),
        OpenMs,Advances,UpdateUs,UpdateUs/Advances,CloseMs);
    Flight(TEXT("after_1"));
    Flight(TEXT("after_2"));
    TestTrue(TEXT("Original coordinates after system"),P.Axis.Equals(Landing,1.e-10));
    TestEqual(TEXT("Original terrain after system"),P.Here.Height,Height,.001);
    P.Home();P.Refresh();
    P.Director=WasDirector;
    return true;
}
#endif
