#include "AirVision.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Genesis.h"
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAirVisionCheck,"Godgame.Genesis.AirVision",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FAirVisionCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    AGenesis* World=nullptr;
    for(const auto& C:GEngine->GetWorldContexts())
        if(C.WorldType==EWorldType::Game&&C.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(C.World(),AGenesis::StaticClass()));
    if(!World)return false;
    const FVector Up=World->Axis.GetSafeNormal();
    FVector Ahead,Side;
    Up.FindBestAxisVectors(Ahead,Side);
    const auto Site=World->Sample(Up);
    const double Floor=World->Radius()+Site.SurfaceHeight();
    FPlot Field;
    Field.Centre=Up*Floor;
    Field.Ledges.Add({Field.Centre,Ahead,FlightLaw.MinDropM});
    const FVector Eye=Field.Centre+Up*8.;
    FAnimal Bird{Eye,Ahead,Site.Zone,true,Web.FoxStart,0,Web.MatureSeconds,0,1,{},ELocomotion::Flyer,0};
    FAnimal Prey{Field.Centre+Ahead*10.,Ahead,Site.Zone,false,Web.HareStart,0,Web.MatureSeconds,0,2};
    auto Flat=[&](FVector){return Floor;};
    int Rays=0;
    TestTrue(TEXT("Down and forward"),AirVision.Sees(Field,Bird,Prey,Up,Rays,Flat));
    TestFalse(TEXT("Intervening ridge"),AirVision.Sees(Field,Bird,Prey,Up,Rays,[&](FVector D){
        return Floor+((D|Ahead)*Floor>4.&&(D|Ahead)*Floor<7.?9.:0.);
    }));
    auto High=Prey;
    High.Position=Eye+Ahead+Up*8.;
    TestFalse(TEXT("Outside vertical cone"),AirVision.Sees(Field,Bird,High,Up,Rays,Flat));
    Rays=AirVision.RaysPerTick;
    TestFalse(TEXT("Budget exhausted"),AirVision.Sees(Field,Bird,Prey,Up,Rays,Flat));

    // Same live grid and planner, varying heading and a single tree.
    Field.Now.Animals={Bird,Prey};
    Field.Advance(*World);
    TestTrue(TEXT("Visible prey starts pursuit"),Field.Now.Animals[0].Activity==EActivity::Hunt);
    Field.Rewind();
    Field.Now.Animals[0].Heading=-Ahead;
    Field.Advance(*World);
    TestTrue(TEXT("Rear blind spot causes search"),Field.Now.Animals[0].Activity==EActivity::Watch);
    Field.Rewind();
    Field.Now.Animals[0].Heading=Ahead;
    Field.TreeBlocks.Add(Field.Blocks.Emplace(Field.Centre+Ahead*5.+Side,6.*Planet::FloraArt::Wood.TrunkRadiusFraction));
    Field.Advance(*World);
    TestTrue(TEXT("Offset crown interrupts pursuit"),Field.Now.Animals[0].Activity==EActivity::Watch);
    constexpr int N=1024;
    int Seen=0;
    const double Begin=FPlatformTime::Seconds();
    for(int I=0;I<N;++I){
        Rays=0;
        auto Other=Prey;
        Other.Position+=Side*(I%2?-6.:0.);
        Seen+=AirVision.Sees(Field,Bird,Other,Up,Rays,[&](FVector D){return World->Radius()+World->Sample(D).Height;});
    }
    const double Us=(FPlatformTime::Seconds()-Begin)*1.e6/N;
    AddInfo(FString::Printf(TEXT("One tree, %d prey queries, %d visible, %.3f us/query, cap %d per hunting flyer per tick"),N,Seen,Us,AirVision.RaysPerTick));
    return true;
}
#endif
