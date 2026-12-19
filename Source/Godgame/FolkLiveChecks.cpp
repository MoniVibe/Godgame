#include "Folk.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "HAL/PlatformTime.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

namespace
{
using namespace Biosphere;
TArray<uint8> State(FFolkMap& Map)
{
    TArray<uint8> Out;
    FMemoryWriter Writer(Out);
    Map.Write(Writer);
    return Out;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkLiveCheck,"Godgame.Genesis.FolkLive",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkLiveCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!World)return false;
    auto& P=*World;
    // Isolated live state: Director keeps files away, LiveRanges runs the live path.
    const bool Original=P.LiveRanges,Directed=P.Director;
    auto Maps=MoveTemp(P.Ranges);
    auto People=MoveTemp(P.Peoples);
    P.Folk.Reset();
    P.Director=true;P.LiveRanges=true;
    ON_SCOPE_EXIT{P.LiveRanges=Original;P.OpenSystem();P.Ranges=MoveTemp(Maps);P.Peoples=MoveTemp(People);P.Folk.Reset();P.Director=Directed;};
    if(!P.InSystem)P.OpenSystem();
    P.SetDay(0,true);P.CloseSystem(2);

    // a. Founded on Haven by landing; forward time advances it, backward time does not.
    if(!TestTrue(TEXT("Live folk founded on Haven"),P.Folk.IsValid()&&P.Folk->World==2&&P.Folk->Living()==P.FolkVillages*P.FolkMembers&&P.Folk->Valid()))return false;
    auto& Map=*P.Folk;
    const double LocalDay=Map.LocalDay;
    UE_LOG(LogTemp,Display,TEXT("Folk live founded world=%d villages=%d living=%d epoch=%.3f local_day=%.3f days_per_year=%d per_frame=%d"),
        Map.World,Map.Villages.Num(),Map.Living(),Map.Epoch,LocalDay,Map.DaysPerYear,FolkLaw.DaysPerFrame);
    P.SetDay(Map.Epoch+3.5*LocalDay);P.AdvanceFolk(P.SystemDays);
    TestEqual(TEXT("Forward time advances folk"),Map.Day,3);
    const auto Forward=State(Map);
    P.SetDay(Map.Epoch+1.2*LocalDay);P.AdvanceFolk(P.SystemDays);
    TestTrue(TEXT("Backward time does not undo lives"),Map.Day==3&&State(Map)==Forward&&Map.Valid());
    P.SetDay(Map.Epoch+3.9*LocalDay);P.AdvanceFolk(P.SystemDays);
    TestTrue(TEXT("Returning to the lived date repeats nothing"),Map.Day==3&&State(Map)==Forward);

    // b. A long jump is bounded per frame and catches up to the unbounded state.
    {
        FFolkMap Unbounded=Map;
        const int Jump=5*Map.DaysPerYear+3;
        const int Goal=Map.Day+Jump;
        P.SetDay(Map.Epoch+(Goal+.5)*LocalDay);
        int Frames=0,Largest=0;
        while(Map.Day<Goal&&Frames<10000){
            const int Before=Map.Day;
            const double T0=FPlatformTime::Seconds();
            P.AdvanceFolk(P.SystemDays);
            Largest=FMath::Max(Largest,Map.Day-Before);
            if(!Frames)UE_LOG(LogTemp,Display,TEXT("Folk live first_frame days=%d ms=%.3f"),Map.Day-Before,(FPlatformTime::Seconds()-T0)*1000.);
            ++Frames;
        }
        Unbounded.Advance(Goal);
        UE_LOG(LogTemp,Display,TEXT("Folk live jump days=%d frames=%d largest_frame_days=%d living=%d"),Jump,Frames,Largest,Map.Living());
        TestTrue(TEXT("Jump bounded per frame"),Largest<=FolkLaw.DaysPerFrame&&Frames>=Jump/FolkLaw.DaysPerFrame);
        TestTrue(TEXT("Catch-up matches an unbounded advance"),Map.Day==Goal&&State(Map)==State(Unbounded)&&Map.Valid());
    }

    // c. Save, restore, orbit and return; a restored map continues identically.
    {
        const FString File=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString()/TEXT("Folk.bin");
        Map.File=File;
        const bool Saved=Map.Save();
        Map.File.Reset();
        FFolkMap Loaded;Loaded.File=File;
        const bool Restored=Saved&&Loaded.Restore();
        TestTrue(TEXT("Save and restore live folk"),Restored&&State(Loaded)==State(Map)&&Loaded.Myr==P.AgeMyr&&Loaded.Star==P.Luminosity);
        const auto Before=State(Map);
        const auto* Same=P.Folk.Get();
        P.OpenSystem();P.CloseSystem(2);
        TestTrue(TEXT("Orbit and return keeps the live folk"),P.Folk.Get()==Same&&State(*P.Folk)==Before);
        const int Next=Map.Day+Map.DaysPerYear;
        P.SetDay(Map.Epoch+(Next+.5)*LocalDay);
        for(int K=0;K<1000&&Map.Day<Next;K++)P.AdvanceFolk(P.SystemDays);
        Loaded.Advance(Next);
        TestTrue(TEXT("Restored timeline matches the uninterrupted live folk"),Map.Day==Next&&State(Loaded)==State(Map));
        // A damaged file is protected: the live path founds fresh state and never writes over it.
        TArray<uint8> Bytes;
        FFileHelper::LoadFileToArray(Bytes,*File);
        Bytes[Bytes.Num()/2]^=0x5a;
        FFileHelper::SaveArrayToFile(Bytes,*File);
        FFolkMap Damaged;Damaged.File=File;
        TestFalse(TEXT("Damaged file is refused"),Damaged.Restore());
        Damaged.Protected=true;
        TestFalse(TEXT("Protected file is never overwritten"),Damaged.Save());
        UE_LOG(LogTemp,Display,TEXT("Folk live save file=%s bytes=%lld"),*File,IFileManager::Get().FileSize(*File));
    }

    // h. Cost of one local-day tick on the live path at the founded size.
    {
        const int Days=Map.DaysPerYear;
        double Total=0,Worst=0;
        for(int D=0;D<Days;D++){
            P.SetDay(Map.Epoch+(Map.Day+1.5)*LocalDay);
            const double T0=FPlatformTime::Seconds();
            P.AdvanceFolk(P.SystemDays);
            const double Ms=(FPlatformTime::Seconds()-T0)*1000.;
            Total+=Ms;Worst=FMath::Max(Worst,Ms);
        }
        const FString File=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString()/TEXT("Folk.bin");
        Map.File=File;
        const double S0=FPlatformTime::Seconds();
        const bool Saved=Map.Save();
        const double SaveMs=(FPlatformTime::Seconds()-S0)*1000.;
        Map.File.Reset();
        UE_LOG(LogTemp,Display,TEXT("Folk live cost folk=%d days=%d ms_per_day=%.4f worst_ms=%.4f save_ms=%.3f save_bytes=%lld sizeof_folk=%d"),
            Map.Living(),Days,Total/Days,Worst,SaveMs,IFileManager::Get().FileSize(*File),int(sizeof(FFolk)));
        TestTrue(TEXT("Live cost run valid"),Saved&&Map.Valid());
    }
    return true;
}
#endif
