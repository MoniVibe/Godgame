#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
// Diagnostic, not a gate: the cost of a range year and of the first day at the
// README head-counts, and the README's wolf-removal experiment, on the live
// Haven survey. Uses only range and watch calls that predate stored souls, so
// the same file measures before and after.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFaunaCostCheck,"Godgame.Genesis.FaunaCost",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFaunaCostCheck::RunTest(const FString& Params)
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
    auto Fresh=*Hold;
    Fresh.File.Reset();
    for(auto& C:Fresh.Tracks){C.Life=FRangeLife{};C.Life.Start(C.Members,C.Key);}
    Fresh.Through=Fresh.Epoch;
    auto Count=[](const FRangeMap& M,bool Pack){
        int Total=0;
        for(const auto& C:M.Tracks)Total+=Pack?C.WolvesAlive():C.GrazersAlive();
        return Total;
    };
    constexpr int Years=10,Repeats=5;
    double Best=DBL_MAX;
    int64 AnimalYears=0;
    TArray<int> Control,Removed;
    for(int R=0;R<Repeats;R++){
        auto Run=Fresh;
        int64 Lived=0;
        Control.Reset();Control.Add(Count(Run,false));
        const double T0=FPlatformTime::Seconds();
        for(int Y=1;Y<=Years;Y++){
            Run.Graze(Run.Epoch+Run.Year*Y);
            Control.Add(Count(Run,false));
            Lived+=Control.Last()+Count(Run,true);
        }
        Best=FMath::Min(Best,FPlatformTime::Seconds()-T0);
        AnimalYears=Lived;
    }
    {
        auto Run=Fresh;
        for(auto& C:Run.Tracks)C.Life.RemovePack();
        Removed.Add(Count(Run,false));
        for(int Y=1;Y<=Years;Y++){Run.Graze(Run.Epoch+Run.Year*Y);Removed.Add(Count(Run,false));}
    }
    FString Line;
    for(int Y=0;Y<=Years;Y++)Line+=FString::Printf(TEXT(" y%d=%d/%d"),Y,Control[Y],Removed[Y]);
    // A century of the same ranges: elk and wolves alive per decade, and ranges with wolves left.
    {
        auto Long=Fresh;
        FString Century;
        for(int Y=0;Y<=100;Y++){
            if(Y)Long.Graze(Long.Epoch+Long.Year*Y);
            if(Y%10)continue;
            int Packs=0;
            for(const auto& C:Long.Tracks)Packs+=C.WolvesAlive()>0;
            Century+=FString::Printf(TEXT(" y%d=%d/%d/%d"),Y,Count(Long,false),Count(Long,true),Packs);
        }
        UE_LOG(LogTemp,Display,TEXT("FaunaCost century elk/wolves/rangesWithWolves%s"),*Century);
    }
    UE_LOG(LogTemp,Display,TEXT("FaunaCost ranges=%d elk=%d wolves=%d years=%d bestMs=%.2f msPerRangeYear=%.4f usPerAnimalYear=%.3f"),
        Fresh.Tracks.Num(),Count(Fresh,false),Count(Fresh,true),Years,Best*1000.,Best*1000./(Years*Fresh.Tracks.Num()),Best*1.e6/FMath::Max<int64>(1,AnimalYears));
    UE_LOG(LogTemp,Display,TEXT("FaunaCost experiment control/removed%s"),*Line);
    if(!TestTrue(TEXT("Resident family opens"),P.BeginFirstDay()))return false;
    const int Subjects=P.DayWatch->Now.Count;
    int Elk=0,Wolves=0;
    for(int I=0;I<Subjects;I++){
        const auto& A=P.DayWatch->Now.Life[I];
        if(A.Local()||A.Act==EAct::Dead)continue;
        if(P.DayWatch->Now.Hunter(I))++Wolves;else ++Elk;
    }
    // Best of the same number of runs as the range year, each from dawn.
    double Day=DBL_MAX;
    for(int R=0;R<Repeats;R++){
        P.SeekFirstDay(0);
        const double T0=FPlatformTime::Seconds();
        P.SeekFirstDay(NurseryLaw.Duration);
        Day=FMath::Min(Day,FPlatformTime::Seconds()-T0);
    }
    const int Steps=FMath::FloorToInt(NurseryLaw.Duration/NurseryLaw.Step+1.e-7);
    UE_LOG(LogTemp,Display,TEXT("FaunaCost firstDay subjects=%d elk=%d wolves=%d steps=%d bestMs=%.2f usPerSubjectStep=%.3f deaths=%d pursuit=%.1f"),
        Subjects,Elk,Wolves,Steps,Day*1000.,Day*1.e6/(Steps*FMath::Max(1,Subjects)),P.DayWatch->Now.Deaths,P.DayWatch->Now.Pursuit);
    P.ParkFirstDay();
    return true;
}
#endif
