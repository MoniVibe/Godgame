#include "Genesis.h"
#include "HerdSpace.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHerdSpaceCheck,"Godgame.Genesis.HerdSpace",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FHerdSpaceCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!TestNotNull(TEXT("Genesis actor"),World))return false;
    auto& P=*World;
    const bool Live=P.LiveRanges,Director=P.Director,Paused=P.ClockPaused;
    const double Day=P.SystemDays;
    auto Maps=MoveTemp(P.Ranges);
    P.Director=P.LiveRanges=true;
    ON_SCOPE_EXIT {
        P.LiveRanges=false;
        P.OpenSystem();P.SetDay(Day,true);
        P.Ranges=MoveTemp(Maps);
        P.LiveRanges=Live;P.Director=Director;P.ClockPaused=Paused;
    };
    if(!P.InSystem)P.OpenSystem();
    P.SetDay(0,true);P.CloseSystem(2);
    if(!TestTrue(TEXT("Isolated live Haven survey"),P.WatchMigration()&&P.Migration&&
        P.Migration->Year>0&&P.Migration->File.IsEmpty()&&P.Migration->Seed==48217))return false;
    auto& Map=*P.Migration;
    int Animals=0,Pairs=0,Family=0,Alarms=0,FarSeen=0,Close=0;
    double WithKin=0.,WithoutKin=0.,Seconds=0.;
    bool Stable=true,Quiet=true;
    for(int T=0;T<Map.Tracks.Num();T++){
        auto C=Map.Tracks[T];
        if(!C.Life.Active()||!C.Present(0))continue;
        const auto H=Map.Locate(P,T);
        const auto Repeat=H;
        const double Start=FPlatformTime::Seconds();
        C.Member(P,H,0);
        Seconds+=FPlatformTime::Seconds()-Start;
        C.Member(P,Repeat,0);
        if(!TestTrue(TEXT("Route expanded live roster"),H.Travellers.Num()>=C.Members))return false;
        for(int I=0;I<C.Members;I++)if(C.Present(I)){
            ++Animals;
            const auto& A=H.Travellers[I];
            const auto& B=Repeat.Travellers[I];
            Stable&=A.Position==B.Position&&A.Forward==B.Forward&&A.Warning==B.Warning&&A.Source==B.Source;
            Alarms+=A.Warning!=EWarning::None;
            if(A.Warning==EWarning::Seen)
                FarSeen+=FVector::Dist(A.Position,H.Travellers[C.Members+A.Source].Position)>NurseryLaw.WatchM;
        }
        C.Life.RemovePack();
        const auto Calm=Map.Locate(P,T);
        C.Member(P,Calm,0);
        for(int I=0;I<C.Members;I++)if(C.Present(I)){
            const auto& A=Calm.Travellers[I];
            Quiet&=A.Warning==EWarning::None&&!A.Fleeing;
            double Nearest=DBL_MAX;
            for(int J=0;J<C.Members;J++)if(J!=I&&C.Present(J))
                Nearest=FMath::Min(Nearest,FVector::Dist(A.Position,Calm.Travellers[J].Position));
            Pairs+=Nearest<NurseryLaw.RallyM;
            Close+=Nearest<NurseryLaw.CrowdM;
        }
        for(int I=0;I<C.Members;I++)if(C.Present(I)){
            auto& Young=C.Life.Elk[I];
            const int Parent=C.Life.Index(false,Young.Parent);
            if(Parent<0||Young.Born!=C.Life.Step)continue;
            ++Family;
            WithKin+=FVector::Dist(Calm.Travellers[I].Position,Calm.Travellers[Parent].Position);
            Young.Parent=0;
            const auto Apart=Map.Locate(P,T);
            C.Member(P,Apart,I);
            WithoutKin+=FVector::Dist(Apart.Travellers[I].Position,Apart.Travellers[Parent].Position);
            break;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("HerdSpace seed=48217 elk=%d company=%d crowded=%d families=%d parent_m=%.2f unrelated_m=%.2f alerts=%d distant_seen=%d us_per_elk=%.3f"),
        Animals,Pairs,Close,Family,WithKin/FMath::Max(1,Family),WithoutKin/FMath::Max(1,Family),Alarms,FarSeen,Seconds*1.e6/FMath::Max(1,Animals));
    TestTrue(TEXT("Repeated passages agree exactly"),Animals&&Stable);
    TestTrue(TEXT("Most elk have nearby company and few crowd"),Pairs>Animals*.85&&Close<Animals*.05);
    TestTrue(TEXT("Newborns remain closer to a known parent"),Family&&WithKin<WithoutKin&&WithKin<Family*NurseryLaw.GroupM);
    TestTrue(TEXT("Distant sightings and quiet after pack removal"),FarSeen&&Quiet);
    return true;
}
#endif
