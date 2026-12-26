#include "Genesis.h"
#include "Mouth.h"
#include "TrailHabitat.h"
#include "Diet.h"
#include "SightLine.h"
#include "WolfLens.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Serialization/BufferArchive.h"
#include "Serialization/MemoryReader.h"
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
    {
        FFirstDay Plain;
        Plain.Start();
        Plain.LiveRange=true;
        Plain.Grid.SetNum(FMath::Square(Plain.GridExtent*2+1));
        auto& Doe=Plain.Life[1];
        auto& Cat=Plain.Life[2];
        Doe.At={0,0};Doe.Facing={1,0};Doe.Act=EAct::Watch;
        Cat.At={100,0};Cat.Act=EAct::Watch;
        TestTrue(TEXT("Movement in the open across a hundred metres"),Plain.Visible(Doe,Cat,SightLaw.OpenM));
        Plain.SampleTerrain=[](int X,int){return FDayCell{X==50?3.:0.,0.};};
        Plain.Fringe.Reset();
        TestFalse(TEXT("The same target beyond the ridge"),Plain.Visible(Doe,Cat,SightLaw.OpenM));
        Cat.At={20,0};
        Plain.Blocks.Add({{10,0},2.});
        TestFalse(TEXT("An intervening rock screens the wolf"),Plain.Visible(Doe,Cat,SightLaw.OpenM));
        Plain.Blocks.Reset();
        Plain.Forage.Add({{18,0},&Matter::Grain,1.,.75,0});
        const bool Upright=Plain.Visible(Doe,Cat,SightLaw.OpenM);
        Cat.Act=EAct::Creep;
        TestTrue(TEXT("Crouching behind a live grass clump breaks sight"),Upright&&!Plain.Visible(Doe,Cat,SightLaw.OpenM));
        Plain.Forage[0].Stock=0;
        TestTrue(TEXT("Consuming the cover restores sight"),Plain.Visible(Doe,Cat,SightLaw.OpenM));
    }
    auto Unwatched=Fresh,Removed=Fresh,Full=Fresh;
    for(auto& C:Removed.Tracks)C.Life.RemovePack();
    for(auto& C:Full.Tracks)C.Life.LocalFood=C.Life.Living(true);
    const double End=Map.Epoch+(NurseryLaw.WindS+Web.FeedDelayS)/TrailLaw.SecondsPerDay;
    Unwatched.Graze(End);Removed.Graze(End);Full.Graze(End);
    int Kills=0,Escaped=0,Warned=0,Sated=0,Absent=0,Named=0,Films=0,Contested=0;
    bool Balanced=true,Contact=true,Handled=false;
    int Rivals=0,Late=0;
    double PendingS=0;
    int GripRoute=INDEX_NONE,GripSlot=INDEX_NONE,Victim=INDEX_NONE;
    bool Planted=false;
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
            if(M.StartS>0&&M.Fleeing){
                ++Late;
                Contact&=M.At(M.StartS)==M.Start&&M.At(M.Until)!=M.Start&&M.Fleeing;
            }
            if(M.Target<0)continue;
            if(Targets.Contains(M.Target))++Contested;
            Targets.Add(M.Target);
            if(!M.Meal){Escaped+=T.Small[M.Target].Alive();continue;}
            Balanced&=!Paid.Contains(M.Meal)&&M.Meal==T.Moves[M.Target].Id&&!T.Small[M.Target].Alive();
            Paid.Add(M.Meal);
            const double Hit=M.Until;
            const auto& Prey=T.Small[M.Target];
            const double Hunter=J<T.Small.Num()?SmallScale(true)*RelativeBuild(T.Small[J].Trait):1.;
            const double Reach=SmallBiteM(Hunter,SmallScale(Prey.Hunter)*RelativeBuild(Prey.Trait));
            Contact&=FVector2D::Distance(M.At(Hit),T.Moves[M.Target].At(Hit))<=Reach+UE_KINDA_SMALL_NUMBER;
            if(J<T.Small.Num())continue;
            ++Named;
            Rivals+=T.Small[M.Target].Hunter;
            if(!Handled){
                // Isolate the interval between a natural strike and feeding.
                auto Copy=Fresh.Tracks[I].Life;
                auto& U=Copy.Trail;
                U.Pass(Copy,C.Key,Hit);
                const bool Held=Mouth.Holding(U.Moves[J],U)&&Copy.Valid();
                auto Broken=Copy;
                Broken.Wolves[J-U.Small.Num()].Damage=1.;
                Broken.Trail.Pass(Broken,C.Key,Hit+Web.FeedDelayS);
                const bool Released=Broken.Trail.Small[M.Target].Alive()&&!Broken.Trail.Moves[J].Fed;
                U.Pass(Copy,C.Key,Hit+Mouth.PressureS());
                const bool Down=Held&&Released&&!U.Small[M.Target].Alive()&&U.Small[M.Target].Food>0&&U.Moves[J].Meal==M.Meal;
                const double PaidBefore=U.PackMeals;
                const float Available=U.Small[M.Target].Food;
                U.Pass(Copy,C.Key,Hit+Web.FeedDelayS);
                const float Left=U.Small[M.Target].Food;
                const float Portion=FMath::Min(Available,float(NurseryLaw.FeedRate*NurseryLaw.Jaw*Web.FeedDelayS));
                Handled=Down&&Left>=0&&FMath::IsNearlyEqual(Available-Left,Portion,1.e-6f)&&
                    U.Moves[J].Fed&&U.PackMeals>PaidBefore&&Copy.Valid();
                if(Handled){
                    PendingS=Hit+Mouth.PressureS()*.5;
                    GripRoute=I;GripSlot=C.Members+J-T.Small.Num();Victim=M.Target;
                }
                if(Handled){
                    auto Route=Fresh.Tracks[I];
                    auto& L=Route.Life;
                    auto Pose=[&](double Seconds,FVector& Body){
                        P.SystemDays=Fresh.Epoch+Seconds/TrailLaw.SecondsPerDay;
                        L.Trail.Pass(L,Route.Key,Seconds);
                        const auto Frame=Map.Locate(P,I);
                        FAnimal Small{};
                        Route.TrailMember(P,Frame,M.Target,Small);
                        Body=Small.Position;
                        return Route.Member(P,Frame,Route.Members+J-T.Small.Num()).Position;
                    };
                    const double Prior=P.SystemDays;
                    FVector A,B;
                    const auto Standing=Pose(TrailEndS-.1,A);
                    const auto Resting=Pose(TrailEndS+5.,B);
                    P.SystemDays=Prior;
                    const double Drift=FVector::Distance(Standing,Resting);
                    const double Remains=FVector::Distance(A,B);
                    UE_LOG(LogTemp,Display,TEXT("Rest drift wolf=%.6fm carcass=%.6fm"),Drift,Remains);
                    Planted=Drift<.01&&Remains<.01;
                }
            }
            if((H.D|P.Poses[P.ActiveWorld].LocalSun)>NurseryLaw.Dark&&Hit>.65&&Hit<9&&Films++<8)
                UE_LOG(LogTemp,Display,TEXT("Biosphere film birth=%u/%d target=%d hunter=%d hit=%.3fs daylight=%.2f"),
                    C.Key,M.Id,M.Meal,T.Small[M.Target].Hunter,Hit,H.D|P.Poses[P.ActiveWorld].LocalSun);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Biosphere pack=%d full=%d absent=%d escapes=%d warned=%d contested=%d"),
        Kills,Sated,Absent,Escaped,Warned,Contested);
    TestTrue(TEXT("Hunger and presence matter, some prey escape"),Kills>0&&Named==Kills&&Sated<Kills&&Absent==0&&Escaped&&Warned);
    TestTrue(TEXT("Contested prey pay only one hunter at physical contact"),Contested&&Balanced&&Contact);
    TestTrue(TEXT("Pressure requires an uninterrupted grip before death and feeding"),Handled);
    TestTrue(TEXT("Recovery keeps both animal and carcass within a centimetre across the leg boundary"),Planted);
    UE_LOG(LogTemp,Display,TEXT("Biosphere pack prey grazers=%d smallHunters=%d"),Named-Rivals,Rivals);
    // A fast quarry can escape every opening attack. Count both kinds of
    // physical capture over a full seasonal cycle with the same population.
    int AnnualPrey=0,AnnualRivals=0;
    TestTrue(TEXT("Approaches trigger real flight after the opening survey"),Late>0&&Contact);
    const auto File=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString()/TEXT("Trail.bin");
    auto Revisit=Fresh;
    {
        auto Fine=Fresh,Jump=Fresh,Resume=Fresh;
        Fine.File=Resume.File=File;
        const double Hour=TrailLaw.SecondsPerDay/24.;
        for(int I=1;I<=60;I++){
            const double Now=Fresh.Epoch+(Hour*I/60.)/TrailLaw.SecondsPerDay;
            Fine.Graze(Now);
            if(I==1){
                if(!TestTrue(TEXT("Restore during the foraging leg"),Fine.Save()&&Resume.Restore()))return false;
            }
        }
        Jump.Graze(Fine.Through);Resume.Graze(Fine.Through);
        TestTrue(TEXT("A single hour, sixty minutes and resumed travel agree"),Bytes(Fine)==Bytes(Jump)&&Bytes(Fine)==Bytes(Resume));
        // Follow an unscripted mid-leg contact from before detection through
        // the handling delay, then rebuild its queue from a mid-chase save.
        int Pursuits=0,LateMeals=0,Flights=0;
        bool ReloadedChase=false;
        for(int K=0;K<Fine.Tracks.Num();K++){
            const auto& T=Fine.Tracks[K].Life.Trail;
            for(int I=0;I<T.Moves.Num();I++){
                const auto& M=T.Moves[I];
                if(M.StartS<TrailEndS)continue;
                Flights+=M.Fleeing;
                if(M.Target<0)continue;
                ++Pursuits;LateMeals+=M.Meal>0;
                if(I>=T.Small.Num()&&M.Meal){
                    const auto H=Map.Locate(P,K);
                    UE_LOG(LogTemp,Display,TEXT("Late catch birth=%u/%d start=%.3f hit=%.3f prey=%d sun=%.2f"),
                        Fine.Tracks[K].Key,M.Id,M.StartS,M.Until,M.Meal,H.D|P.Poses[P.ActiveWorld].LocalSun);
                }
                if(ReloadedChase||M.Until<=M.StartS)continue;
                auto C=Fresh.Tracks[K];
                auto& L=C.Life;
                L.Trail.Pass(L,C.Key,(M.StartS+M.Until)*.5);
                const auto& Mid=L.Trail.Moves[I];
                const auto& Cue=I<T.Small.Num()?L.Trail.Small[I].Contact:L.Wolves[I-T.Small.Num()].Contact;
                if(!TestTrue(TEXT("The close pass actually starts a pursuit and remembers its contact"),
                    Mid.Target==M.Target&&!Mid.Meal&&Cue.ExpiresS>Mid.StartS&&L.Valid()))return false;
                FBufferArchive MidBytes;
                MidBytes<<L;
                FMemoryReader Reader(MidBytes);
                FRangeLife Reload;
                Reader<<Reload;
                if(!TestTrue(TEXT("Contact and cue survive the archive"),
                    !Reader.IsError()&&Reload.Valid()&&Reload.Trail.Approaches.IsEmpty()))return false;
                Reload.Trail.Pass(Reload,C.Key,Hour);
                L.Trail.Pass(L,C.Key,Hour);
                FBufferArchive A,B;A<<L;B<<Reload;
                ReloadedChase=static_cast<const TArray<uint8>&>(A)==static_cast<const TArray<uint8>&>(B);
                if(!TestTrue(TEXT("Reload derives the same remaining events and meal payments"),ReloadedChase))return false;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Local crossings pursuits=%d meals=%d flights=%d"),Pursuits,LateMeals,Flights);
        TestTrue(TEXT("Approaches after the opening sprint cause real choices"),Pursuits&&Flights&&ReloadedChase);
        const double Search=SearchEndS;
        const double Recheck=Fresh.Epoch+Search/TrailLaw.SecondsPerDay;
        int Avoided=0;
        for(const auto& C:Fine.Tracks){
            auto Near=C.Life,Far=C.Life;
            auto& Out=Far.Trail;
            for(int I=0;I<Out.Moves.Num();I++)if(I>=Out.Small.Num()||Out.Small[I].Hunter){
                auto& M=Out.Moves[I];
                M.Start.Y+=SightLaw.OpenM;M.Destination.Y+=SightLaw.OpenM;
            }
            Near.Trail.Pass(Near,C.Key,Search);Out.Pass(Far,C.Key,Search);
            for(int I=0;I<Out.Small.Num();I++)if(Out.Small[I].Alive()&&!Out.Small[I].Hunter){
                const auto& M=Near.Trail.Moves[I];
                const auto& Control=Out.Moves[I];
                if(!M.Fleeing||M.DepartS!=Search||M.Until!=0)continue;
                if(!TestTrue(TEXT("Moving predators out of range removes the new flight without moving the grazer"),
                    !(Control.Fleeing&&Control.Until==0&&Control.DepartS==Search)&&M.Start==Control.At(Search)))return false;
                ++Avoided;
            }
        }
        TestTrue(TEXT("Real approaches caused the feeding site alarms"),Avoided>0);
        Fine.Graze(Recheck);
        Fine.Graze(Recheck+NurseryLaw.Step/TrailLaw.SecondsPerDay);
        Jump.Graze(Fine.Through);
        if(!TestTrue(TEXT("Feeding site alarms do not depend on a tick at the scan boundary"),
            Bytes(Fine)==Bytes(Jump)&&Fine.Save()&&Resume.Restore()&&Bytes(Resume)==Bytes(Fine)))return false;
        int Moving=0,Matched=0,Retreats=0;
        for(auto& C:Fine.Tracks){
            const auto& T=C.Life.Trail;
            for(const auto& M:T.Moves){
                Moving+=M.At(Hour)!=M.At(TrailEndS);
                if(M.Fleeing&&M.DepartS==Search&&M.Until==0){
                    ++Retreats;
                    if(!TestTrue(TEXT("An alarm at the feeding site produces real travel"),
                        M.At(Search)==M.Start&&M.At(Search+NurseryLaw.WindS)!=M.Start))return false;
                }
            }
            auto Next=C;
            C.Life.Trail.Pass(C.Life,C.Key,Fine.Year*TrailLaw.SecondsPerDay/Pasture.StepsPerYear);
            Next.Life.Advance(1,Next,Fine.Epoch,Fine.Year,Pasture);
            Next.Life.Trail.Begin(Next.Life,Next.Key);
            for(int I=0;I<T.Small.Num();I++)if(T.Small[I].Alive()&&T.Small[I].Id==Next.Life.Trail.Small[I].Id){
                ++Matched;
                if(!T.Moves[I].At(Fine.Year*TrailLaw.SecondsPerDay/Pasture.StepsPerYear).Equals(
                    Next.Life.Trail.Moves[I].Start,1.e-4))return false;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Savanna hour moved=%d continuous=%d retreats=%d"),Moving,Matched,Retreats);
        TestTrue(TEXT("Some neighbours notice danger after changing feeding sites"),Retreats>0);
        TestTrue(TEXT("Residents move beyond the chase and keep their exit positions"),Moving&&Matched);
        // Resume holds the archive taken just after the site alarm.
        const double Period=Fine.Year/Pasture.StepsPerYear;
        int Later=0,Recovered=0,AfterDay=0;
        for(const auto& C:Fine.Tracks){
            const auto& T=C.Life.Trail;
            Later+=T.HunterFood.LaterKills;
            for(const auto& M:T.Moves){
                Recovered+=M.Alarmed&&(M.StartS>=RecoveryS||M.TravelMps>0);
                AfterDay+=M.StartS>TrailLaw.SecondsPerDay&&M.Target>=0;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Foraging recovered=%d laterKills=%d pursuitsAfterDay=%d"),Recovered,Later,AfterDay);
        TestTrue(TEXT("Interrupted paths resume and real contacts extend beyond a day"),Recovered&&Later&&AfterDay);
        for(int DayIndex=1;DayIndex<Period;DayIndex++){
            Resume.Graze(Fine.Epoch+DayIndex);
            if(DayIndex==1&&!TestTrue(TEXT("Save during continued foraging"),Resume.Save()&&Resume.Restore()))return false;
        }
        for(auto* Run:{&Fine,&Jump,&Resume})Run->Graze(Fine.Epoch+Period);
        if(!TestTrue(TEXT("Daily steps, a month jump and restored paths settle identically"),
            Bytes(Fine)==Bytes(Jump)&&Bytes(Jump)==Bytes(Resume)))return false;
    }
    Map.File=Revisit.File=File;
    if(PendingS>0){
        auto Pending=Fresh,Reloaded=Fresh;
        Pending.File=Reloaded.File=File;
        Pending.Graze(Pending.Epoch+PendingS/TrailLaw.SecondsPerDay);
        if(!TestTrue(TEXT("Save between a natural strike and feeding"),
            Pending.Save()&&Reloaded.Restore()&&Bytes(Pending)==Bytes(Reloaded)))return false;
        const int PriorFollow=P.Follow;
        const double PriorDay=P.SystemDays;
        Map=Reloaded;P.Follow=GripRoute;P.SystemDays=Pending.Through;
        if(!TestTrue(TEXT("Visit the range during a bite"),P.BeginFirstDay()))return false;
        const auto& Close=P.DayWatch->Now;
        bool Matched=false;
        for(int K=0;K<Close.Count;K++){
            const auto& W=Close.Life[K];
            if(W.Local()||W.Slot!=GripSlot||W.Act!=EAct::Carry||W.Grip<0)continue;
            const auto& B=Close.Life[W.Grip];
            Matched=B.Grip==K&&B.Act==EAct::Held&&B.PlotSlot==Victim&&
                FMath::IsNearlyEqual(W.Elapsed,Mouth.PressureS()*.5,.001);
        }
        TestTrue(TEXT("Detailed visit retains the grip owner and living victim with elapsed pressure"),Matched);
        P.ParkFirstDay();
        P.Follow=PriorFollow;P.SystemDays=PriorDay;
        Map=Fresh;Map.File=File;
        Reloaded.Graze(End);
        TestTrue(TEXT("Resuming a pending meal neither loses nor doubles the proceeds"),
            Bytes(Reloaded)==Bytes(Unwatched));
    }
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
            if(Found!=(B.Alive()||B.Food>0)||(Found&&((B.Alive()&&A.Id!=uint32(B.Id))||
                A.Hunter!=B.Hunter||A.Energy!=B.Food||A.Trait!=B.Trait||A.Marks!=B.Marks)))return false;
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
    // Walk the real population one interval at a time. For each eligible
    // juvenile try the same forage with just that relationship removed.
    auto Families=Fresh;
    auto Isolated=Fresh;
    for(auto& C:Isolated.Tracks)C.GapKm.Reset();
    Isolated.Graze(Isolated.Epoch+Isolated.Year);
    int Crossed=0,Peak=0;
    bool Intact=true;
    double Winter=1.,Summer=-1.;
    int Gifts=0,Shifts=0,Kept=0,Inherited=0,Changed=0,Limbs=0,Alarms=0;
    bool Conserved=true,Related=true;
    int Trips=0;
    // Gifts are rare. Compare the same natural family with and without kinship.
    auto CheckCare=[&](const FCrossing& C){
        const auto& L=C.Life;
        const int Month=L.Step+1;
        for(int I=0;I<L.Trail.Small.Num();I++){
            const auto& A=L.Trail.Small[I];
            if(!A.Alive()||!A.Parent||Month-A.Born>TrailLaw.MatureSteps)continue;
            const int J=L.Trail.Small.IndexOfByPredicate([&](const auto& B){return B.Id==A.Parent;});
            if(J<0)continue;
            auto Care=L,Alone=L;
            Alone.Trail.Small[I].Parent=0;
            for(auto* Arm:{&Care,&Alone}){
                ++Arm->Step;Arm->Trail.Forage(*Arm,C.Key);
            }
            const auto& Fed=Care.Trail.Small;
            const auto& Solo=Alone.Trail.Small;
            // Unrelated births do not change the two food balances.
            auto Bred=[&](const auto& B){return B.Parent==A.Parent&&B.Born==Month;};
            if(Fed.ContainsByPredicate(Bred)||Solo.ContainsByPredicate(Bred)||Fed[I].Id!=A.Id||
                Solo[I].Id!=A.Id||Fed[J].Id!=A.Parent||Solo[J].Id!=A.Parent)continue;
            const double Gain=Fed[I].Food-Solo[I].Food;
            if(Gain<=0)continue;
            ++Gifts;
            const auto& Paths=L.Trail.Moves;
            Conserved&=Fed[I].Mentor==A.Parent&&FVector2D::Distance(
                Paths[I].At(L.Trail.Seconds),Paths[J].At(L.Trail.Seconds))<=TrailLaw.RoamM;
            Conserved&=FMath::IsNearlyEqual(Gain,double(Solo[J].Food-Fed[J].Food),1.e-6)&&Fed[J].Food>0;
        }
    };
    int FirstGrazerMeal=0;
    bool ResumedTrip=false;
    for(int Month=1;Month<=Pasture.StepsPerYear;Month++){
        for(auto& C:Families.Tracks){
            auto& L=C.Life;
            auto& Trail=L.Trail;
            Trail.Pass(L,C.Key,HuntEndS);
            const auto BeforeTrip=Trail.Small;
            const auto Outbound=Trail.Moves;
            const double FoodBefore=Trail.Scavenged;
            Trail.Pass(L,C.Key,HuntEndS+Web.FeedDelayS*.5);
            Conserved&=Trail.Scavenged==FoodBefore&&L.Valid();
            if(!ResumedTrip&&Trail.Moves.ContainsByPredicate([](const auto& M){return M.StartS==HuntEndS;})){
                FBufferArchive Mid;
                Mid<<L;
                FMemoryReader Reader(Mid);
                FRangeLife Loaded;
                Reader<<Loaded;
                if(!TestTrue(TEXT("A scavenger in transit restores"),!Reader.IsError()&&Loaded.Valid()))return false;
                Loaded.Trail.Pass(Loaded,C.Key,TrailEndS);
                auto Direct=L;
                Direct.Trail.Pass(Direct,C.Key,TrailEndS);
                FBufferArchive Expected,Actual;
                Expected<<Direct;Actual<<Loaded;
                ResumedTrip=static_cast<const TArray<uint8>&>(Expected)==static_cast<const TArray<uint8>&>(Actual);
                if(!TestTrue(TEXT("A restored trip pays exactly once"),ResumedTrip))return false;
            }
            Trail.Pass(L,C.Key,TrailEndS);
            double Lost=0,Gained=0,ExpectedGain=0,Consumed=0;
            for(int I=0;I<Trail.Small.Num();I++){
                const auto& A=Trail.Small[I];
                if(!A.Alive()){Lost+=BeforeTrip[I].Food-A.Food;continue;}
                const auto& Path=Outbound[I];
                const double Effort=Trail.Moves[I].StartS==HuntEndS?
                    Path.MovingS(HuntEndS)*Path.Velocity.Size()*TrailLaw.EffortPerM:0.;
                const double Gain=A.Food-FMath::Max(0.f,BeforeTrip[I].Food-float(Effort));
                if(Gain<=0)continue;
                ++Trips;Gained+=Gain;
                const auto& Previous=BeforeTrip[I].Gut;
                const double Taken=A.Gut.Eaten-Previous.Eaten;
                Consumed+=Taken;
                if(!A.Hunter&&Taken>0&&!FirstGrazerMeal)FirstGrazerMeal=Month;
                ExpectedGain+=Taken*Web.FoxEfficiency*DietLaw.Efficiency(Previous,true);
                const auto& M=Trail.Moves[I];
                Conserved&=M.StartS==HuntEndS&&M.Target>=0&&!Trail.Small[M.Target].Alive()&&
                    FVector2D::Distance(M.At(M.Until),Trail.Moves[M.Target].At(M.Until))<UE_KINDA_SMALL_NUMBER;
            }
            Conserved&=FMath::IsNearlyEqual(Lost,Trail.Scavenged-FoodBefore,1.e-5)&&
                FMath::IsNearlyEqual(Consumed,Lost,1.e-5)&&FMath::IsNearlyEqual(Gained,ExpectedGain,1.e-5);
            CheckCare(C);
            Trail.Pass(L,C.Key,Trail.IntervalS);
        }
        const auto Before=Families;
        Families.Graze(Families.Epoch+Families.Year*Month/Pasture.StepsPerYear);
        for(int T=0;T<Families.Tracks.Num();T++){
            const auto& Now=Families.Tracks[T].Life.Trail;
            const auto& Past=Before.Tracks[T].Life.Trail;
            for(int I=0;I<Now.Small.Num();I++){
                const auto& A=Now.Small[I];
                if(!A.Alive())continue;
                if(Past.Small.IsValidIndex(I)&&A.Id==Past.Small[I].Id){
                    ++(A.Home==Past.Small[I].Home?Kept:Shifts);
                    Related&=A.Trait==Past.Small[I].Trait&&A.Marks==Past.Small[I].Marks&&A.Stride==Past.Small[I].Stride;
                    if(A.Alarm>Past.Small[I].Alarm){
                        ++Alarms;
                        Related&=SmallAlert(A.Soul,A.Alarm)>SmallAlert(A.Soul,Past.Small[I].Alarm);
                    }
                    continue;
                }
                if(A.BirthId){
                    const int Source=Isolated.Tracks.IndexOfByPredicate([&](const auto& C){return C.Key==A.BirthRoute;});
                    if(Source<0||Source==T||!Families.Junctions[Source].Contains(T))return false;
                    const auto* Original=Isolated.Tracks[Source].Life.Trail.Small.FindByPredicate(
                        [&](const auto& B){return B.Id==A.BirthId;});
                    Intact&=Original&&Original->Parent==A.BirthParent&&Original->Stride==A.Stride&&
                        Original->Born==A.Born&&Original->Food>A.Food&&Original->Hunter==A.Hunter&&
                        !FMemory::Memcmp(&Original->Soul,&A.Soul,sizeof(FSoul));
                    ++Crossed;
                    continue;
                }
                const auto* Parent=Now.Small.FindByPredicate([&](const auto& B){return B.Id==A.Parent;});
                if(!Parent||!A.Parent)return false;
                ++Inherited;Changed+=A.Trait!=Parent->Trait;
                Limbs+=A.Stride!=Parent->Stride;
                Related&=FMath::Abs(int(A.Gut.Plant)-Parent->Gut.Plant)<=FlightLaw.MutationSteps&&
                    FMath::Abs(int(A.Gut.Meat)-Parent->Gut.Meat)<=FlightLaw.MutationSteps&&
                    FMath::Abs(int(A.Gut.Plastic)-Parent->Gut.Plastic)<=FlightLaw.MutationSteps&&
                    A.Gut.PlantPractice==0&&A.Gut.MeatPractice==0;
                Related&=FMath::Abs(int(A.Stride)-Parent->Stride)<=FlightLaw.MutationSteps&&
                    A.FedStep==INDEX_NONE&&A.Mentor==0&&A.Alarm==0;
                Related&=Parent->Home==A.Home&&(Parent->Marks>>2)==(A.Marks>>2)&&
                    FMath::Abs(int(A.Trait)-Parent->Trait)<=FlightLaw.MutationSteps;
            }
            if(T==0){Winter=FMath::Min(Winter,Now.Season);Summer=FMath::Max(Summer,Now.Season);}
            int Alive=0;
            for(const auto& Resident:Now.Small)Alive+=Resident.Alive();
            Peak=FMath::Max(Peak,Alive);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Habitat firstYear crossings=%d peakResidents=%d seasonalRange=%.4f/%.4f"),
        Crossed,Peak,Winter,Summer);
    TestTrue(TEXT("Actual crossings preserve the individual and spend reserves"),Crossed>0&&Intact);
    for(const auto& C:Families.Tracks){
        AnnualPrey+=C.Life.Trail.PackKills;
        AnnualRivals+=C.Life.Trail.HunterFood.ByPack;
    }
    UE_LOG(LogTemp,Display,TEXT("Savanna year pack prey=%d predators=%d"),AnnualPrey,AnnualRivals);
    TestTrue(TEXT("Both small grazers and smaller predators are taken in a year"),AnnualRivals>0&&AnnualRivals<AnnualPrey);
    auto LaterFamilies=Families;
    for(int Month=Pasture.StepsPerYear+1;(!Gifts||!FirstGrazerMeal)&&Month<=5*Pasture.StepsPerYear;Month++){
        for(auto& C:LaterFamilies.Tracks){
            auto& T=C.Life.Trail;
            T.Pass(C.Life,C.Key,HuntEndS);
            const auto Before=T.Small;
            T.Pass(C.Life,C.Key,TrailEndS);
            for(int I=0;I<T.Small.Num()&&!FirstGrazerMeal;I++){
                const auto& A=T.Small[I];
                if(!A.Hunter&&A.Alive()&&A.Gut.Eaten>Before[I].Gut.Eaten&&A.Food>Before[I].Food)FirstGrazerMeal=Month;
            }
            if(!Gifts)CheckCare(C);
        }
        LaterFamilies.Graze(LaterFamilies.Epoch+LaterFamilies.Year*Month/Pasture.StepsPerYear);
    }
    int Browsers=0,Scavengers=0;
    double Returned=0;
    for(const auto& C:Families.Tracks){
        Returned+=C.Life.Trail.Recycled;
        for(const auto& A:C.Life.Trail.Small)if(A.Alive()){
            Browsers+=A.Hunter&&A.Gut.Browse>0;
            Scavengers+=!A.Hunter&&A.Gut.Eaten>0;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Diet year one browsingHunters=%d scavengingGrazers=%d recycled=%.5f"),Browsers,Scavengers,Returned);
    // Census survivors exclude animals that ate and died before the first winter.
    UE_LOG(LogTemp,Display,TEXT("Diet first verified grazer carrion meal month=%d"),FirstGrazerMeal);
    TestTrue(TEXT("Alternative food reaches residents and litter returns to grass"),Browsers>0&&FirstGrazerMeal>0&&Returned>0);
    // Withhold just the accumulated litter. Compare grass left plus grass eaten.
    double Released=0,Available=0;
    for(const auto& C:Families.Tracks){
        auto With=C,Without=C;
        Without.Life.Trail.Litter=0;
        for(auto* Copy:{&With,&Without})
            Copy->Life.Advance(C.Life.Step+1,*Copy,Families.Epoch,Families.Year,Pasture);
        Released+=With.Life.Trail.Recycled-Without.Life.Trail.Recycled;
        Available+=With.Life.Grass-Without.Life.Grass+With.Life.Rations-Without.Life.Rations;
    }
    TestTrue(TEXT("Recycling supplies the measured extra pasture exactly once"),
        Released>0&&FMath::IsNearlyEqual(Released,Available,1.e-6));
    auto Flexible=DietLaw.Founder(1,false);
    Flexible.Plastic=255;
    auto Fixed=Flexible;
    Fixed.Plastic=0;
    const float First=DietLaw.Eat(Flexible,true,1);
    const float Rigid=DietLaw.Eat(Fixed,true,1);
    const float Learned=DietLaw.Efficiency(Flexible,true);
    DietLaw.Spend(Flexible);
    TestTrue(TEXT("Exposure improves later digestion at a cost and fades without use"),
        First==Rigid&&Learned>DietLaw.Efficiency(Flexible,true)&&DietLaw.Efficiency(Flexible,true)>First&&
        DietLaw.Efficiency(Fixed,true)==Rigid&&DietLaw.Load(Flexible)>DietLaw.Load(Fixed));
    auto Berry=Fixed,GrainDiet=Fixed;
    DietLaw.Eat(Berry,false,1,&Matter::Cloud.Tissue);
    DietLaw.Eat(GrainDiet,false,1,&Matter::Grain.Tissue);
    TestTrue(TEXT("Equal bites reflect the plant's own mineral uptake"),
        Berry.Minerals>GrainDiet.Minerals&&Berry.Trace<GrainDiet.Trace);
    const float BeforeFast=DietLaw.Load(Fixed);
    for(int Interval=0;Interval<2*Pasture.StepsPerYear;Interval++)DietLaw.Spend(Fixed);
    TestTrue(TEXT("Depletion changes upkeep and fertility"),
        DietLaw.Load(Fixed)>BeforeFast&&DietLaw.Weakest(Fixed)<=DietLaw.MinimumStore);
    bool Followed=false;
    for(int To=0;To<Families.Tracks.Num()&&!Followed;++To){
        const auto& Trail=Families.Tracks[To].Life.Trail;
        for(const auto& A:Trail.Small)if(A.Alive()&&A.BirthId){
            const int From=Isolated.Tracks.IndexOfByPredicate([&](const auto& C){return C.Key==A.BirthRoute;});
            if(From<0)return false;
            const auto& Native=Isolated.Tracks[From].Life.Trail;
            const auto* Origin=Native.Small.FindByPredicate([&](const auto& B){return B.Id==A.BirthId;});
            if(!Origin)return false;
            FTrailScope Lens;
            Lens.Open(Isolated,From);Lens.Select(*Origin);
            Lens.Resolve(Families);
            Followed=Lens.Track==To&&Lens.Id==A.Id&&Lens.Slot(Trail)>=0;
            if(!TestTrue(TEXT("Selection resolves to the matching arrival"),Followed))return false;
            auto Bad=Families;
            Bad.File=File;
            Bad.Tracks[To].Life.Trail.Small[Lens.Slot(Trail)].BirthRoute=Families.Tracks[To].Key;
            if(!TestFalse(TEXT("A migrant cannot claim its destination as its birth range"),Bad.Save()))return false;
            break;
        }
    }
    TestTrue(TEXT("The observatory follows a naturally dispersing resident"),Followed);
    TestTrue(TEXT("Birth and immigration can exceed the founder count"),Peak>TrailLaw.Places);
    const auto& H=TrailHabitat;
    const int Mid=H.Across/2;
    FTrailAnimal Light{},Heavy{};
    Heavy.Trait=Heavy.Stride=255;Light.Stride=0;
    TestTrue(TEXT("Local seasons reverse patch yield and body advantages depend on habitat"),
        Winter<0&&Summer>0&&H.Yield(0,Winter)>H.Yield(Mid,Winter)&&H.Yield(0,Summer)<H.Yield(Mid,Summer)&&
        H.Fit(Light,0)>H.Fit(Heavy,0)&&H.Fit(Light,Mid)<H.Fit(Heavy,Mid));
    // Same positions, reserves, souls and random streams. Change only the
    // seasonal input at settlement, before births and route crossings.
    int Redirected=0,MealsChanged=0;
    for(const auto& C:Fresh.Tracks){
        auto Cold=C.Life;
        Cold.Trail.Pass(Cold,C.Key,TrailEndS);
        ++Cold.Step;
        auto Warm=Cold;
        Cold.Trail.Forage(Cold,C.Key,Winter);
        Warm.Trail.Forage(Warm,C.Key,Summer);
        for(int I=0;I<C.Life.Trail.Small.Num();++I){
            const auto& A=Cold.Trail.Small[I];
            const auto& B=Warm.Trail.Small[I];
            if(!A.Alive()||A.Id!=B.Id||A.Id!=C.Life.Trail.Small[I].Id)continue;
            Redirected+=A.Home!=B.Home;
            MealsChanged+=A.Food!=B.Food;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Habitat paired homes=%d reserves=%d"),Redirected,MealsChanged);
    TestTrue(TEXT("Seasonal browse changes real meals and home choices"),Redirected>0&&MealsChanged>0);
    UE_LOG(LogTemp,Display,TEXT("Biosphere late=%d births=%d changed=%d gifts=%d shifted=%d kept=%d"),
        Late,Inherited,Changed,Gifts,Shifts,Kept);
    UE_LOG(LogTemp,Display,TEXT("Biosphere scavenging trips=%d limbChanges=%d learnedAlarms=%d"),Trips,Limbs,Alarms);
    TestTrue(TEXT("Parents and scavengers account for every transfer"),ResumedTrip&&Trips>0&&Gifts>0&&Conserved);
    TestTrue(TEXT("Longer limbs carry a real speed and maintenance tradeoff"),
        Limbs>0&&SmallSprint(Foraging.HunterScale,true,255)>SmallSprint(Foraging.HunterScale,true,0)&&
        TrailLaw.Cost(255)>TrailLaw.Cost(0));
    TestTrue(TEXT("Survivors remember danger"),Alarms>0);
    TestTrue(TEXT("Bodies persist, young inherit their site and build with variation"),Related&&
        Inherited&&Changed&&Kept&&Shifts&&Bytes(Families)==Bytes(Map));
    int Reoccupied=0,MaxWolves=0,MaxHunters=0;
    for(int Y=2;Y<=100;Y++){
        auto HunterCount=[](const auto& C){
            int Count=0;
            for(const auto& Animal:C.Life.Trail.Small)Count+=Animal.Alive()&&Animal.Hunter;
            return Count;
        };
        TArray<int> Prior;
        for(const auto& C:Families.Tracks)Prior.Add(HunterCount(C));
        Families.Graze(Families.Epoch+Families.Year*Y);
        for(int I=0;I<Families.Tracks.Num();++I){
            const auto& C=Families.Tracks[I];
            Reoccupied+=!Prior[I]&&HunterCount(C)>0;
            MaxWolves=FMath::Max(MaxWolves,C.WolvesAlive());
            MaxHunters=FMath::Max(MaxHunters,HunterCount(C));
        }
        if(Y%10==0){
            int Total=0,Foxes=0,Occupied=0;
            for(const auto& C:Families.Tracks){
                for(const auto& A:C.Life.Trail.Small)Total+=A.Alive();
                Foxes+=HunterCount(C);Occupied+=HunterCount(C)>0;
            }
            UE_LOG(LogTemp,Display,TEXT("Habitat year=%d grazers=%d hunters=%d occupied=%d"),Y,Total-Foxes,Foxes,Occupied);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Habitat century reoccupied=%d peakWolves=%d peakFoxes=%d"),Reoccupied,MaxWolves,MaxHunters);
    TestTrue(TEXT("Resident hunters and wolves can both exceed their founder counts"),
        MaxHunters>TrailLaw.Places/Web.PreyPerFox&&MaxWolves>RangeRules.PackCount*RangeRules.PackSize);
    TestTrue(TEXT("Hunters can return to empty ranges"),Reoccupied>0);
    int Places=0,Descendants=0,Scavenges=0,Returns=0;
    double Scavenged=0;
    for(const auto& C:Families.Tracks){
        Scavenges+=C.Life.Trail.Scavenges;Returns+=C.Life.Trail.Returns;
        Scavenged+=C.Life.Trail.Scavenged;
        const int Before=Descendants;
        for(const auto& A:C.Life.Trail.Small)Descendants+=A.Alive()&&A.Hunter&&A.Parent>0;
        Places+=Before!=Descendants;
    }
    UE_LOG(LogTemp,Display,TEXT("Habitat century sites returns=%d scavenges=%d"),Returns,Scavenges);
    TestTrue(TEXT("Haven sustains multiple small hunter lineages over a century"),Places>1);
    TestTrue(TEXT("Wild encounters produce actual scavenged food and returns to known sites"),
        Scavenges>0&&Scavenged>0&&Returns>0);
    Families.File=File;
    if(!TestTrue(TEXT("A century of experience survives a save"),
        Families.Save()&&Revisit.Restore()&&Bytes(Families)==Bytes(Revisit)))return false;
    auto Invalid=Fresh.Tracks[0].Life;
    Invalid.Trail.Small[0].Home.X=TrailLaw.FrontM+TrailLaw.RoamM;
    TestFalse(TEXT("Reject an out-of-range family site"),Invalid.Valid());
    Invalid=Fresh.Tracks[0].Life;
    Invalid.Elk[0].Gut.Protein=-1;
    TestFalse(TEXT("Reject invalid nutrient stores"),Invalid.Valid());
    Map=Fresh;
    if(!TestTrue(TEXT("Live encounter opens"),P.BeginFirstDay()))return false;
    const auto& Route=Map.Tracks[P.Follow];
    const auto& D=P.DayWatch->Now;
    int Residents=0;
    for(int I=0;I<D.Count;I++){
        const auto& A=D.Life[I];
        if(A.Local()){
            if(!Route.Life.Trail.Small.IsValidIndex(A.PlotSlot)||A.Slot!=Route.Life.Trail.Small[A.PlotSlot].Id)return false;
            const auto& Small=Route.Life.Trail.Small[A.PlotSlot];
            if(A.LimbLength!=Small.Stride||A.TrailAlarm!=Small.Alarm)return false;
            if(!FMath::IsNearlyEqual(A.Scale,SmallScale(Small.Hunter)*RelativeBuild(Small.Trait)))return false;
            ++Residents;
        }
    }
    TestTrue(TEXT("The detailed day admits the same residents"),Residents==Route.Life.Trail.Small.Num());
    P.SeekFirstDay(NurseryLaw.Duration);
    TestTrue(TEXT("A live second advances one second of the planet clock"),
        FMath::IsNearlyEqual((P.SystemDays-P.DayWatch->Dawn)*TrailLaw.SecondsPerDay,NurseryLaw.Duration,.001));
    const bool CalfAlive=D.Alive(),MotherAlive=D.Life[FFirstDay::FocusKin].Act!=EAct::Dead;
    const int CalfSlot=D.Life[FFirstDay::Focus].Slot;
    const int ElkLost=D.Deaths;
    const int Lost=D.SmallKills;
    const int Pack=D.PackSmallKills;
    double Eaten=0;
    for(int I=0;I<D.Count;I++)if(D.PackMember(I))Eaten+=D.Life[I].MeatEaten;
    P.RecordEncounter();
    for(const auto& Body:D.Life)if(Body.Local()){
        const auto& Resident=Route.Life.Trail.Small[Body.PlotSlot];
        const auto& Move=Route.Life.Trail.Moves[Body.PlotSlot];
        if(Resident.Alive()&&!Move.At(Route.Life.Trail.Seconds).Equals(Move.Start,.001))return false;
        if(Resident.Alive()&&(Resident.Gut.Browse!=Body.Gut.Browse||Resident.Gut.Eaten!=Body.Gut.Eaten))return false;
    }
    const auto Settled=Bytes(Map);
    P.ParkFirstDay();
    const auto& Trail=Route.Life.Trail;
    UE_LOG(LogTemp,Display,TEXT("Biosphere day deaths=%d pack=%d eaten=%.4f credit=%.5f"),Lost,Pack,Eaten,Trail.PackMeals);
    TestTrue(TEXT("Day meals and deaths post exactly once"),Lost>0&&Pack>0&&Eaten>0&&Trail.PackKills==Pack&&
        Trail.OtherKills+Trail.PackKills+Trail.Losses==Lost&&FMath::IsNearlyEqual(Trail.PackMeals,Eaten*Web.FoxEfficiency*TrailLaw.MeatShare,1.e-6)&&
        Route.Life.Valid()&&Settled==Bytes(Map));
    Map.File=File;
    if(!TestTrue(TEXT("Detailed range settlements survive a return"),Map.Save()&&Revisit.Restore()&&Settled==Bytes(Revisit)))return false;
    UE_LOG(LogTemp,Display,TEXT("Encounter exit calf=%d mother=%d deaths=%d"),CalfAlive,MotherAlive,ElkLost);
    TestTrue(TEXT("A lost calf stays lost through settlement and save"),
        CalfAlive==Revisit.Tracks[P.Follow].Life.Elk[CalfSlot].Alive());

    // The only calf can die during the full-day trial. Independently test
    // re-entry early enough for the original family to still be present.
    Map=Fresh;
    P.SetDay(Map.Epoch,true);
    if(!TestTrue(TEXT("Open the short visit"),P.BeginFirstDay()))return false;
    P.SeekFirstDay(1.);
    P.ParkFirstDay();
    const auto ContactVisit=Bytes(Map);
    const auto& ShortRoute=Map.Tracks[P.Follow];
    const auto& ShortTrail=ShortRoute.Life.Trail;
    if(!TestTrue(TEXT("Re-enter the same crossing"),P.BeginFirstDay()))return false;
    int Recalled=0;
    const auto& Again=P.DayWatch->Now;
    for(int I=0;I<Again.Count;I++){
        const auto& Body=Again.Life[I];
        if(Body.ScentS<=0)continue;
        const auto& Memory=Body.Local()?ShortTrail.Small[Body.PlotSlot].Contact:
            Again.Hunter(I)?ShortRoute.Life.Wolves[Body.Slot-ShortRoute.Members].Contact:ShortRoute.Life.Elk[Body.Slot].Contact;
        if(Memory.Active(ShortTrail.Seconds)&&Body.Quarry<0&&
            FMath::IsNearlyEqual(Body.ScentS,Memory.ExpiresS-ShortTrail.Seconds,.001))++Recalled;
    }
    UE_LOG(LogTemp,Display,TEXT("Biosphere contacts carried=%d"),Recalled);
    TestTrue(TEXT("Exit and return retain expiring locations without granting a target"),Recalled>0);
    P.ParkFirstDay();
    TestTrue(TEXT("A zero-time visit makes no further payments"),ContactVisit==Bytes(Map));
    Revisit.Graze(Revisit.Epoch+Revisit.Year/Pasture.StepsPerYear);
    for(const auto& A:Revisit.Tracks[P.Follow].Life.Trail.Small)
        if(!A.Alive()&&A.Food>0)return false;

    // The first actual litter can enter with its dam. Check identity in
    // the detailed roster without paying or changing a day for the visit.
    Map=Fresh;
    const int PreviousFollow=P.Follow;
    int Pups=0;
    for(int Year=1;Year<=4&&!Pups;Year++){
        P.SetDay(Fresh.Epoch+Year*Fresh.Year,true);
        Map.Graze(P.SystemDays);
        for(int I=0;I<Map.Tracks.Num()&&!Pups;I++){
            const auto& C=Map.Tracks[I];
            if(!C.Life.Wolves.ContainsByPredicate([&](const auto& W){
                return W.Alive()&&W.Parent&&C.Life.Step-W.Born<HuntLaw.FirstHuntSteps;}))continue;
            P.Follow=I;
            if(!P.BeginFirstDay())continue;
            const auto& Field=P.DayWatch->Now;
            for(int K=0;K<Field.Count;K++){
                const auto& Kid=Field.Life[K];
                if(!Field.PackMember(K)||!Kid.Young||Kid.Mother<0)continue;
                const auto& Pup=C.Life.Wolves[Kid.Slot-C.Members];
                TestTrue(TEXT("Young pack member belongs to this dam and cannot hunt"),
                    Field.PackMember(Kid.Mother)&&C.Life.Wolves[Field.Life[Kid.Mother].Slot-C.Members].Id==Pup.Parent&&
                    !C.Life.WillHunt(Pup));
                ++Pups;
            }
            P.ParkFirstDay();
        }
    }
    P.Follow=PreviousFollow;
    TestTrue(TEXT("A wild litter joined its parent in a live encounter"),Pups>0);
    return true;
}
#endif
