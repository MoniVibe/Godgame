#include "Hearth.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "UnrealClient.h"
#include "ProceduralMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHearthChecks,"Godgame.FirstLight",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FHearthChecks::RunTest(const FString& Parameters)
{
    AFirstLight* Level=nullptr;
    for(const auto& C:GEngine->GetWorldContexts())
        if(C.WorldType==EWorldType::Game&&C.World())
            Level=Cast<AFirstLight>(UGameplayStatics::GetActorOfClass(C.World(),AFirstLight::StaticClass()));
    if(!Level||Level->State.People.Num()!=18){AddError(TEXT("Run in standalone -game on Hearthmere"));return false;}
    auto& G=*Level;
    auto& S=G.State;
    TestTrue(TEXT("Terrain query"),G.Floor(FVector::ZeroVector).Z>0);
    TestTrue(TEXT("Mesh groups"),G.Parts.Num()>40);
    G.ResetWorld();G.Display(0);
    auto Run=[&](int N){for(int I=0;I<N;I++)G.Step();};
    Run(9000);
    TestTrue(TEXT("Nim delivers construction stones"),G.Built());
    TestTrue(TEXT("Ori teaches Nim"),S.People[0].Calling==ECalling::Mage);
    TestEqual(TEXT("Bounded rewind"),G.Past.Num(),1080);
    G.ResetWorld();G.Display(0);Run(3);
    for(int I=10;I<14;I++){
        G.Tool=0;G.Hover=I;G.Press();S.People[I].P=G.Site;G.Release(false);
    }
    TestTrue(TEXT("Hand construction"),G.Built());
    G.Back=true;Run(1);G.Back=false;
    TestEqual(TEXT("Undo construction"),S.Stones,0);
    G.Tool=1;G.Hover=10;G.Pointer=S.People[10].P;G.Press();
    G.Pointer+=FVector(250,-120,0);G.Charge=.8f;G.Release(true);
    TestTrue(TEXT("Queued stone"),S.People[10].Sequence>0);
    S.Volley=S.Frame+1;Run(5);
    TestTrue(TEXT("Launch"),S.People[10].Flying);
    Run(280);TestFalse(TEXT("Settle"),S.People[10].Flying);
    G.Tool=2;G.Pointer=S.People[0].P;G.Press();Run(25);G.Release(false);
    TestTrue(TEXT("Channeled heal"),S.People[0].Health>48);
    G.Tool=5;G.Pointer=S.People[0].P;G.Press();FVector Before=S.People[0].P;Run(9);G.Release(false);
    TestTrue(TEXT("Retrace"),FVector::Dist(Before,S.People[0].P)>1);
    G.ResetWorld();G.Display(0);G.Pointer=S.People[0].P;G.Tool=3;G.Press();Run(60);
    TestTrue(TEXT("Slow inside"),S.People[0].Age<.25);
    TestTrue(TEXT("Normal outside"),S.People[5].Age>.99);
    G.Tool=2;G.Hover=-1;G.Display(0);
    if(FApp::CanEverRender())FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("FirstLight.png"),false,false);
    return true;
}
#endif
