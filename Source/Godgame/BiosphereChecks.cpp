#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Serialization/BufferArchive.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTrailCheck,"Godgame.Genesis.Biosphere",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FTrailCheck::RunTest(const FString& Params)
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
        P.LiveRanges=false;P.OpenSystem();P.SetDay(Day,true);
        P.Ranges=MoveTemp(Maps);P.LiveRanges=Live;P.Director=Director;P.ClockPaused=Paused;
    };
    if(!P.InSystem)P.OpenSystem();
    P.SetDay(0,true);P.CloseSystem(2);
    if(!TestTrue(TEXT("Isolated live survey"),P.WatchMigration()&&P.Migration&&
        P.Migration->Year>0&&P.Migration->File.IsEmpty()))return false;
    auto& Map=*P.Migration;
    auto Bytes=[](FRangeMap& M){
        FBufferArchive Out;
        for(auto& C:M.Tracks)Out<<C.Key<<C.Life;
        return TArray<uint8>(Out);
    };
    const auto Fresh=Map;
    auto Unwatched=Fresh,Removed=Fresh,Full=Fresh;
    for(auto& C:Removed.Tracks)C.Life.RemovePack();
    for(auto& C:Full.Tracks)C.Life.LocalFood=C.Life.Living(true);
    const double End=Map.Epoch+(NurseryLaw.WindS+Web.FeedDelayS)/TrailLaw.SecondsPerDay;
    Unwatched.Graze(End);Removed.Graze(End);Full.Graze(End);
    int Kills=0,Escaped=0,Warned=0,Sated=0,Absent=0,Named=0,Films=0,Contested=0;
    bool Balanced=true,Contact=true,Handled=false;
    int Rivals=0;
    for(int I=0;I<Map.Tracks.Num();I++){
        const auto& C=Unwatched.Tracks[I];
        const auto& T=C.Life.Trail;
        const auto H=Map.Locate(P,I);
        for(int Slot=0;Slot<T.Small.Num();Slot++){
            FAnimal A{};
            if(!Map.Tracks[I].TrailMember(P,H,Slot,A)||(!A.Hunter&&Rule(A.Zone).HareLengthM<=0)){
                AddError(FString::Printf(TEXT("No visible body on range %d slot %d"),I,Slot));
                return false;
            }
        }
        Sated+=Full.Tracks[I].Life.Trail.PackKills;
        Absent+=Removed.Tracks[I].Life.Trail.PackKills;
        Kills+=T.PackKills;
        Balanced&=C.Life.Valid()&&C.Life.LocalFood==T.PackMeals;
        TSet<int> Paid,Targets;
        for(int J=0;J<T.Moves.Num();J++){
            const auto& M=T.Moves[J];
            Warned+=M.Fleeing;
            if(M.Target<0)continue;
            if(Targets.Contains(M.Target))++Contested;
            Targets.Add(M.Target);
            if(!M.Meal){Escaped+=T.Small[M.Target].Alive();continue;}
            Balanced&=!Paid.Contains(M.Meal)&&M.Meal==T.Moves[M.Target].Id&&!T.Small[M.Target].Alive();
            Paid.Add(M.Meal);
            const double Hit=M.Until;
            Contact&=FVector2D::Distance(M.At(Hit),T.Moves[M.Target].At(Hit))<=BiteRule.Reach+UE_KINDA_SMALL_NUMBER;
            if(J<T.Small.Num())continue;
            ++Named;
            Rivals+=T.Small[M.Target].Hunter;
            if(!Handled){
                // Isolate the interval between a natural strike and feeding.
                auto Copy=Fresh.Tracks[I].Life;
                auto& U=Copy.Trail;
                U.Pass(Copy,C.Key,Hit);
                const bool Down=!U.Small[M.Target].Alive()&&U.Small[M.Target].Food>0&&U.Moves[J].Meal==M.Meal;
                const double PaidBefore=U.PackMeals;
                U.Pass(Copy,C.Key,Hit+Web.FeedDelayS);
                Handled=Down&&U.Small[M.Target].Food==0&&U.PackMeals>PaidBefore&&Copy.Valid();
            }
            const double Rate=RangeRules.GroundRate(H.Speed)*TrailLaw.SecondsPerDay;
            if((H.D|P.Poses[P.ActiveWorld].LocalSun)>NurseryLaw.Dark&&Hit/Rate>.65&&Hit/Rate<9&&Films++<8)
                UE_LOG(LogTemp,Display,TEXT("Biosphere film birth=%u/%d target=%d hunter=%d hit=%.3fs daylight=%.2f"),
                    C.Key,M.Id,M.Meal,T.Small[M.Target].Hunter,Hit/Rate,H.D|P.Poses[P.ActiveWorld].LocalSun);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Biosphere pack=%d full=%d absent=%d escapes=%d warned=%d contested=%d"),
        Kills,Sated,Absent,Escaped,Warned,Contested);
    TestTrue(TEXT("Hunger and presence matter, some prey escape"),Kills>0&&Named==Kills&&Sated<Kills&&Absent==0&&Escaped&&Warned);
    TestTrue(TEXT("Contested prey pay only one hunter at physical contact"),Contested&&Balanced&&Contact);
    TestTrue(TEXT("Food is only available after handling a real carcass"),Handled);
    UE_LOG(LogTemp,Display,TEXT("Biosphere pack prey grazers=%d smallHunters=%d"),Named-Rivals,Rivals);
    TestTrue(TEXT("Both small grazers and smaller predators are taken"),Rivals>0&&Rivals<Named);
    const auto File=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString()/TEXT("Trail.bin");
    auto Revisit=Fresh;
    Map.File=Revisit.File=File;
    for(int Frame=1;Frame<=30;Frame++){
        Map.Graze(FMath::Lerp(Map.Epoch,End,Frame/30.));
        if(Frame==3){
            if(!TestTrue(TEXT("Mid-chase save restores complete state"),Map.Save()&&Revisit.Restore()&&Bytes(Revisit)==Bytes(Map)))return false;
            Revisit.Graze(End);
        }
        const auto H=Map.Locate(P,P.Follow);
        const auto& Route=Map.Tracks[P.Follow];
        for(int I=0;I<Route.Life.Trail.Small.Num();I++){
            FAnimal A{};
            const bool Found=Route.TrailMember(P,H,I,A);
            const auto& B=Route.Life.Trail.Small[I];
            if(Found!=(B.Alive()||B.Food>0)||(Found&&((B.Alive()&&A.Id!=uint32(B.Id))||A.Hunter!=B.Hunter||A.Energy!=B.Food)))return false;
        }
    }
    TestTrue(TEXT("Watching, jumping and resuming yield identical deaths and meals"),
        Bytes(Map)==Bytes(Unwatched)&&Bytes(Map)==Bytes(Revisit));
    if(!TestTrue(TEXT("Save after a meal preserves absent prey"),Map.Save()&&Revisit.Restore()&&Bytes(Map)==Bytes(Revisit)))return false;
    for(auto* Run:{&Map,&Revisit,&Unwatched})Run->Graze(Run->Epoch+Run->Year);
    TestTrue(TEXT("Year end and offspring agree"),Bytes(Map)==Bytes(Revisit)&&Bytes(Map)==Bytes(Unwatched));
    int Born=0,Hunters=0,Living=0;
    for(const auto& C:Map.Tracks)for(const auto& A:C.Life.Trail.Small)if(A.Alive()){
        ++Living;Hunters+=A.Hunter;Born+=A.Parent>0&&A.Parent<A.Id;
    }
    UE_LOG(LogTemp,Display,TEXT("Biosphere year one living=%d hunters=%d offspring=%d"),Living,Hunters,Born);
    TestTrue(TEXT("Small families persist by descent"),Born>0&&Hunters>0);
    Map=Fresh;
    if(!TestTrue(TEXT("Live encounter opens"),P.BeginFirstDay()))return false;
    const auto& Route=Map.Tracks[P.Follow];
    const auto& D=P.DayWatch->Now;
    int Residents=0;
    for(int I=0;I<D.Count;I++){
        const auto& A=D.Life[I];
        if(A.Local()){
            if(!Route.Life.Trail.Small.IsValidIndex(A.PlotSlot)||A.Slot!=Route.Life.Trail.Small[A.PlotSlot].Id)return false;
            ++Residents;
        }
    }
    TestTrue(TEXT("The detailed day admits the same residents"),Residents==Route.Life.Trail.Small.Num());
    P.SeekFirstDay(NurseryLaw.Duration);
    const int Lost=D.SmallKills;
    const int Pack=D.PackSmallKills;
    double Eaten=0;
    for(int I=0;I<D.Count;I++)if(D.PackMember(I))Eaten+=D.Life[I].MeatEaten;
    P.RecordEncounter();
    const auto Settled=Bytes(Map);
    P.ParkFirstDay();
    const auto& Trail=Route.Life.Trail;
    UE_LOG(LogTemp,Display,TEXT("Biosphere day deaths=%d pack=%d eaten=%.4f credit=%.5f"),Lost,Pack,Eaten,Trail.PackMeals);
    TestTrue(TEXT("Day meals and deaths post exactly once"),Lost>0&&Pack>0&&Eaten>0&&Trail.PackKills==Pack&&
        Trail.OtherKills+Trail.PackKills+Trail.Losses==Lost&&FMath::IsNearlyEqual(Trail.PackMeals,Eaten*Web.FoxEfficiency*TrailLaw.MeatShare,1.e-6)&&
        Route.Life.Valid()&&Settled==Bytes(Map));
    Map.File=File;
    if(!TestTrue(TEXT("Detailed range settlements survive a return"),Map.Save()&&Revisit.Restore()&&Settled==Bytes(Revisit)))return false;
    Revisit.Graze(Revisit.Epoch+Revisit.Year/Pasture.StepsPerYear);
    for(const auto& A:Revisit.Tracks[P.Follow].Life.Trail.Small)
        if(!A.Alive()&&A.Food>0)return false;
    return true;
}
#endif
