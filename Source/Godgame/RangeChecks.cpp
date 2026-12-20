#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Serialization/BufferArchive.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPastureCheck,"Godgame.Genesis.RangeContinuity",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FPastureCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!World)return false;
    auto& P=*World;
    const bool Original=P.LiveRanges;
    P.Director=true;P.LiveRanges=true;
    auto Maps=MoveTemp(P.Ranges);
    ON_SCOPE_EXIT {P.LiveRanges=Original;P.OpenSystem();P.Ranges=MoveTemp(Maps);};
    if(!P.InSystem)P.OpenSystem();
    P.SetDay(0,true);P.CloseSystem(2);
    if(!TestTrue(TEXT("Live ranges"),P.WatchMigration()&&P.Migration->Year>0))return false;
    const auto Hold=P.Migration;
    auto& Map=*Hold;
    if(!TestTrue(TEXT("Resident family opens"),P.BeginFirstDay()))return false;
    P.SeekFirstDay(2.);
    const auto Meals=P.DayWatch->Now.Grazed+P.DayWatch->Now.HerdGrazed;
    const auto CountBefore=Map.Tracks[P.Follow].GrazersAlive();
    // Fatal blood loss exercises the live death and departure path.
    P.DayWatch->Now.Life[0].Trauma.Blood=.01;
    P.DayWatch->Now.Life[0].Trauma.Bleed=1.;
    P.SeekFirstDay(2.2);
    P.ParkFirstDay();
    const auto& After=Map.Tracks[P.Follow];
    TestTrue(TEXT("Local loss and grazing committed"),After.GrazersAlive()==CountBefore-1&&After.Life.Rations>=Meals);
    if(!TestFalse(TEXT("Absent calf cannot be replayed"),P.BeginFirstDay()))return false;
    // Restore the identical initial survey for both comparison arms.
    for(auto& C:Map.Tracks){C.Life=FRangeLife{};C.Life.Start(C.Members,C.Key);}
    P.SetDay(Map.Epoch);Map.Through=Map.Epoch;
    P.Examine(EKeys::Enter);P.Examine(EKeys::W);P.Examine(EKeys::Escape);
    auto Control=Map;
    const double Origin=Map.Through;
    const int Focus=P.Follow;
    P.RemoveWolves();
    auto Count=[](const FRangeMap& M){
        int Total=0;
        for(const auto& C:M.Tracks)Total+=C.GrazersAlive();
        return Total;
    };
    int Peak=0,WithPeak=0;
    const int First=Count(Map);
    double Low=1.;
    int Starved=0,Hungry=0;
    for(int Y=0;Y<=10;Y++){
        const double At=Origin+Map.Year*Y;
        Control.Graze(At);P.SetDay(At);
        Starved=Hungry=0;double Cover=0,Normal=0;
        for(const auto& C:Map.Tracks){
            if(!TestTrue(TEXT("Resident balance and removal"),C.Life.Valid()&&!C.WolvesAlive()))return false;
            Cover+=C.Life.Cover();Starved+=C.Life.Starved;
        }
        for(const auto& C:Control.Tracks){Normal+=C.Life.Cover();Hungry+=C.Life.Starved;}
        const auto& L=Map.Tracks[Focus].Life;
        Peak=FMath::Max(Peak,Count(Map));WithPeak=FMath::Max(WithPeak,Count(Control));
        Low=FMath::Min(Low,Cover/Map.Tracks.Num());
        UE_LOG(LogTemp,Display,TEXT("Pasture year=%d control=%d cover=%.3f hungry=%d removed=%d cover=%.3f hungry=%d follow=%d living=%d grass=%.3f starved=%d"),
            Y,Count(Control),Normal/Map.Tracks.Num(),Hungry,Count(Map),Cover/Map.Tracks.Num(),Starved,Focus,L.Living(),L.Cover(),L.Starved);
    }
    TestTrue(TEXT("Release then overshoot"),Peak>WithPeak&&Peak>First&&Count(Map)<Peak&&Low<.25&&Starved>Hungry);
    const auto File=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString()/TEXT("Ranges.bin");
    Map.File=File;
    TestTrue(TEXT("Save populated ranges"),Map.Save());
    Map.File.Reset();
    auto Loaded=Control;Loaded.File=File;
    FString Resume;
    if(FParse::Value(FCommandLine::Get(),TEXT("ResumeRange="),Resume)){
        FGuid Session;
        if(!FGuid::ParseExact(Resume,EGuidFormats::Digits,Session))return false;
        Loaded.File=FPaths::ProjectSavedDir()/TEXT("Automation")/Session.ToString()/TEXT("Ranges.bin");
        UE_LOG(LogTemp,Display,TEXT("Reading earlier process range file %s"),*Loaded.File);
    }
    if(!TestTrue(TEXT("Load committed ranges"),Loaded.Restore()&&Count(Loaded)==Count(Map)))return false;
    TestTrue(TEXT("Marked animal and kin survive reload"),Loaded.Tracks[Focus].Patients.Num()==1&&
        Loaded.Tracks[Focus].Kin.Num()==Map.Tracks[Focus].Kin.Num());
    const int Before=Count(Map);
    P.TrackMigration(1);P.Refresh();P.TrackMigration(0);P.Refresh();
    P.OpenSystem();P.CloseSystem(2);
    if(!TestTrue(TEXT("Orbit and return"),P.Migration&&Count(*P.Migration)==Before&&!P.Migration->Tracks[Focus].WolvesAlive()))return false;
    const double Next=Loaded.Through+Loaded.Year;
    Loaded.Graze(Next);P.SetDay(Next);
    FBufferArchive A,B;
    for(auto& C:Loaded.Tracks)A<<C.Life;
    for(auto& C:P.Migration->Tracks)B<<C.Life;
    TestTrue(TEXT("Restored timeline matches uninterrupted range state"),A.Num()==B.Num()&&!FMemory::Memcmp(A.GetData(),B.GetData(),A.Num()));
    return true;
}
#endif
