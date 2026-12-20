#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SmallGame.h"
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
    int64 TrailYears=0;
    TArray<int> Control,Removed;
    for(int R=0;R<Repeats;R++){
        auto Run=Fresh;
        int64 Lived=0,Small=0;
        Control.Reset();Control.Add(Count(Run,false));
        const double T0=FPlatformTime::Seconds();
        for(int Y=1;Y<=Years;Y++){
            Run.Graze(Run.Epoch+Run.Year*Y);
            Control.Add(Count(Run,false));
            Lived+=Control.Last()+Count(Run,true);
            for(const auto& C:Run.Tracks)for(const auto& A:C.Life.Trail.Small)Small+=A.Alive();
        }
        Best=FMath::Min(Best,FPlatformTime::Seconds()-T0);
        AnimalYears=Lived;
        TrailYears=Small;
    }
    {
        auto Run=Fresh;
        for(auto& C:Run.Tracks)C.Life.RemovePack();
        Removed.Add(Count(Run,false));
        for(int Y=1;Y<=Years;Y++){Run.Graze(Run.Epoch+Run.Year*Y);Removed.Add(Count(Run,false));}
    }
    FString Line;
    for(int Y=0;Y<=Years;Y++)Line+=FString::Printf(TEXT(" y%d=%d/%d"),Y,Control[Y],Removed[Y]);
    // Same survey, same first hunter and starting patch. Only the founder's gut differs.
    constexpr int Sites=4;
    for(int Site=0;Site<Sites;Site++)
    for(const TCHAR* Arm:{TEXT("empty"),TEXT("native"),TEXT("rigid"),TEXT("generalist")}){
        const int Landing=Site*Fresh.Tracks.Num()/Sites;
        auto Run=Fresh;
        const bool Empty=FCString::Strcmp(Arm,TEXT("empty"))==0;
        if(Empty&&Site)continue;
        const bool Rigid=FCString::Strcmp(Arm,TEXT("rigid"))==0;
        bool Introduced=false;
        for(auto& C:Run.Tracks){
            C.Life.RemovePack();
            auto& Trail=C.Life.Trail;
            for(auto& A:Trail.Small)if(A.Alive()&&A.Hunter){
                if(Empty||Introduced||&C!=&Run.Tracks[Landing]){
                    A=FTrailAnimal{};
                    ++Trail.Losses;
                    continue;
                }
                Introduced=true;
                if(Rigid||FCString::Strcmp(Arm,TEXT("generalist"))==0){
                    A.Gut.Plant=A.Gut.Meat=192;
                    A.Gut.Plastic=Rigid?0:255;
                }
                UE_LOG(LogTemp,Display,TEXT("Introduction arm=%s route=%u id=%d plant=%d meat=%d plastic=%d"),
                    Arm,C.Key,A.Id,A.Gut.Plant,A.Gut.Meat,A.Gut.Plastic);
            }
        }
        int HunterGone=INDEX_NONE,GrazerGone=INDEX_NONE;
        for(int Y=0;Y<=100;Y++){
            if(Y)Run.Graze(Run.Epoch+Run.Year*Y);
            int Hunters=0,Descendants=0,GrazerCount=0,Kills=0,Occupied=0,In=0,Out=0;
            bool Valid=true;
            for(const auto& C:Run.Tracks){
                const auto& Trail=C.Life.Trail;
                Valid&=C.Life.Valid()&&C.WolvesAlive()==0;
                Kills+=Trail.OtherKills;
                In+=Trail.Arrivals;
                Out+=Trail.Departures;
                const int Before=Hunters;
                for(const auto& A:Trail.Small)if(A.Alive()){
                    if(!A.Hunter){++GrazerCount;continue;}
                    ++Hunters;
                    // Hunter status and birth step survive dispersal, local parent IDs do not.
                    Descendants+=A.Born>=0;
                }
                Occupied+=Hunters>Before;
            }
            if(!Hunters&&!Empty&&HunterGone==INDEX_NONE)HunterGone=Y;
            if(!GrazerCount&&GrazerGone==INDEX_NONE)GrazerGone=Y;
            TestTrue(FString::Printf(TEXT("Introduction %s year %d conserves residents"),Arm,Y),
                Valid&&In==Out&&(Y||Hunters==int(!Empty))&&(!Empty||(!Hunters&&!Kills)));
            if(Y>1&&Y!=5&&Y!=10&&Y!=50&&Y!=100)continue;
            UE_LOG(LogTemp,Display,TEXT("Introduction arm=%s year=%d hunters=%d livingDescendants=%d occupied=%d grazers=%d kills=%d smallTransfers=%d hunterExtinctionYear=%d grazerExtinctionYear=%d landing=%d"),
                Arm,Y,Hunters,Descendants,Occupied,GrazerCount,Kills,In,HunterGone,GrazerGone,Landing+1);
        }
    }
    // A century of the same ranges: elk and wolves alive per decade, and ranges with wolves left.
    {
        auto Long=Fresh;
        FString Century;
        int Killed=0,Dependent=0,FirstMiss=0,LostOnMiss=0,Other=0,Newborn=0,Initial=0,Last=0;
        int ByParent=0,ByPack=0,Dependents=0;
        for(int Y=0;Y<=100;Y++){
            // Count a predation only at a recorded strike. Other losses
            // include both upkeep and background mortality.
            if(Y)for(int M=1;M<=Pasture.StepsPerYear;M++){
                struct FAtRisk{int Track,Slot,Id,Age;bool FirstUnfed;};
                TArray<FAtRisk> Survivors;
                int Track=0;
                for(auto& C:Long.Tracks){
                    auto& L=C.Life;
                    // Read each strike before the next decision can replace
                    // its path. All strikes leave room for handling by SearchEndS.
                    TBitArray<> Fed(false,L.Trail.Small.Num());
                    const int Before=L.Trail.PackKills+L.Trail.OtherKills;
                    int Strikes=0;
                    for(double At:{HuntEndS,SearchEndS-Web.FeedDelayS}){
                        L.Trail.Pass(L,C.Key,At);
                        for(int I=0;I<L.Trail.Moves.Num();I++){
                            const auto& Move=L.Trail.Moves[I];
                            if(!Move.Meal||Move.Target<0||(At>HuntEndS&&Move.StartS<TrailEndS))continue;
                            ++Strikes;
                            if(I<L.Trail.Small.Num())Fed[I]=true;
                            const auto& Victim=L.Trail.Small[Move.Target];
                            if(!Victim.Hunter)continue;
                            ++Killed;
                            if(I>=L.Trail.Small.Num())++ByPack;
                            else if(Move.Id==Victim.Parent){
                                ++ByParent;
                                Dependents+=L.Step-Victim.Born<TrailLaw.MatureSteps;
                            }
                        }
                    }
                    if(Strikes+Before!=L.Trail.PackKills+L.Trail.OtherKills){
                        AddError(TEXT("Opening and passing strikes must account for every kill"));return false;
                    }
                    for(int I=0;I<L.Trail.Small.Num();I++){
                        const auto& A=L.Trail.Small[I];
                        if(!A.Alive()||!A.Hunter)continue;
                        const int Age=L.Step-A.Born;
                        Survivors.Add({Track,I,A.Id,Age,A.Parent&&Age==TrailLaw.MatureSteps&&!Fed[I]});
                    }
                    ++Track;
                }
                Long.Graze(Long.Epoch+Long.Year*(Y-1.+double(M)/Pasture.StepsPerYear));
                for(const auto& C:Long.Tracks)for(const auto& A:C.Life.Trail.Small)
                    Newborn+=A.Hunter&&A.Alive()&&A.Born==C.Life.Step;
                for(const auto& A:Survivors){
                    bool Lost=A.Id!=Long.Tracks[A.Track].Life.Trail.Small[A.Slot].Id;
                    if(Lost&&M==Pasture.StepsPerYear){
                        const uint32 Home=Long.Tracks[A.Track].Key;
                        for(const auto& C:Long.Tracks)if(C.Life.Trail.Small.ContainsByPredicate(
                            [&](const auto& B){return B.Alive()&&B.BirthRoute==Home&&B.BirthId==A.Id;})){
                            Lost=false;break;
                        }
                    }
                    Other+=Lost;
                    Dependent+=Lost&&A.Age<TrailLaw.MatureSteps;
                    if(A.FirstUnfed){++FirstMiss;LostOnMiss+=Lost;}
                }
            }
            if(Y%10)continue;
            int Packs=0;
            for(const auto& C:Long.Tracks)Packs+=C.WolvesAlive()>0;
            Century+=FString::Printf(TEXT(" y%d=%d/%d/%d"),Y,Count(Long,false),Count(Long,true),Packs);
            int Browsers=0,Hunters=0,Caught=0,Occupied=0;
            double Build[2]{},Limbs[2]{},Carrion=0;
            int Meals=0,Gifts=0,Returns=0,Alarmed=0;
            for(const auto& C:Long.Tracks){
                const auto& Trail=C.Life.Trail;
                Meals+=Trail.Scavenges;Carrion+=Trail.Scavenged;
                Gifts+=Trail.Gifts;Returns+=Trail.Returns;
                Caught+=C.Life.Trail.PackKills;
                bool Present=false;
                for(const auto& A:C.Life.Trail.Small)if(A.Alive()){
                    ++(A.Hunter?Hunters:Browsers);
                    Build[A.Hunter]+=RelativeBuild(A.Trait);Present|=A.Hunter;
                    Limbs[A.Hunter]+=A.Stride;Alarmed+=A.Alarm>0;
                }
                Occupied+=Present;
            }
            if(!Y)Initial=Hunters;
            Last=Hunters;
            UE_LOG(LogTemp,Display,TEXT("Trail experience y%d meanStride=%.2f/%.2f alarmed=%d scavenges=%d rawFood=%.4f gifts=%d returns=%d"),
                Y,Limbs[0]/FMath::Max(Browsers,1),Limbs[1]/FMath::Max(Hunters,1),Alarmed,Meals,Carrion,Gifts,Returns);
            UE_LOG(LogTemp,Display,TEXT("FaunaCost trail y%d grazers=%d hunters=%d packKills=%d occupied=%d meanBuild=%.3f/%.3f"),
                Y,Browsers,Hunters,Caught,Occupied,Build[0]/FMath::Max(Browsers,1),Build[1]/FMath::Max(Hunters,1));
        }
        UE_LOG(LogTemp,Display,TEXT("Trail hunter births=%d killed=%d other=%d dependentOther=%d firstUnfed=%d lostFirstUnfed=%d"),
            Newborn,Killed,Other,Dependent,FirstMiss,LostOnMiss);
        TestTrue(TEXT("Every small hunter is accounted for over the century"),Initial+Newborn-Killed-Other==Last);
        TestTrue(TEXT("A hunter recognises its dependent offspring"),Dependents==0);
        UE_LOG(LogTemp,Display,TEXT("Trail predation wolves=%d parent=%d other=%d"),ByPack,ByParent,Killed-ByPack-ByParent);
        UE_LOG(LogTemp,Display,TEXT("FaunaCost century elk/wolves/rangesWithWolves%s"),*Century);
    }
    UE_LOG(LogTemp,Display,TEXT("FaunaCost ranges=%d elk=%d wolves=%d years=%d bestMs=%.2f msPerRangeYear=%.4f usPerAnimalYear=%.3f"),
        Fresh.Tracks.Num(),Count(Fresh,false),Count(Fresh,true),Years,Best*1000.,Best*1000./(Years*Fresh.Tracks.Num()),Best*1.e6/FMath::Max<int64>(1,AnimalYears));
    UE_LOG(LogTemp,Display,TEXT("FaunaCost experiment control/removed%s"),*Line);
    UE_LOG(LogTemp,Display,TEXT("FaunaCost all largeYears=%lld smallYears=%lld usPerAnimalYear=%.3f"),
        AnimalYears,TrailYears,Best*1.e6/FMath::Max<int64>(1,AnimalYears+TrailYears));
    int Connections=0,Linked=0;
    for(const auto& Neighbours:Fresh.Junctions){
        Connections+=Neighbours.Num()-1;
        Linked+=Neighbours.Num()>1;
    }
    UE_LOG(LogTemp,Display,TEXT("PackLab corridors radiusKm=%.0f pairs=%d ranges=%d"),RangeRules.DispersalKm,Connections/2,Linked);
    // Paired counterfactuals. Only the route keys change across replicates,
    // so terrain, founding herd sizes, sex streams within each pair and timing match.
    auto Trial=[&](const TCHAR* Arm,FPastureLaw R,uint32 Salt,bool Cull=false){
        auto Sim=Fresh;
        FHuntTally Stats;
        for(auto& C:Sim.Tracks){
            if(Salt){C.Key^=Salt;C.Life=FRangeLife{};C.Life.Start(C.Members,C.Key);}
            if(Cull)C.Life.RemovePack();
            C.Life.Tally=&Stats;
        }
        const int StartingWolves=Count(Sim,true);
        int Peak=0,Low=MAX_int32;
        int64 LateElk=0,LateWolves=0;
        FString Curve;
        int Occupied=0,Return=0;
        TBitArray<> Gone(false,Sim.Tracks.Num());
        TMap<uint64,int> Arrivals;
        bool Follow=!Salt&&!Cull&&R.Disperse&&R.LitterSize&&R.CacheMeat;
        for(int Y=1;Y<=100;Y++){
            Sim.Graze(Sim.Epoch+Sim.Year*Y,R);
            const int Elk=Count(Sim,false),Wolves=Count(Sim,true);
            if(Y<=10){
                if(Elk>Peak){Peak=Elk;Low=Elk;}
                Low=FMath::Min(Elk,Low);
            }
            if(Y>75){LateElk+=Elk;LateWolves+=Wolves;}
            Occupied=0;
            for(int I=0;I<Sim.Tracks.Num();I++){
                const auto& C=Sim.Tracks[I];
                const bool Alive=C.WolvesAlive()>0;
                if(Follow)for(const auto& A:C.Life.Abroad){
                    const uint64 Id=(uint64(A.Home)<<32)|uint32(A.Native);
                    const int Left=Arrivals.FindOrAdd(Id,Y);
                    const auto* Pup=C.Life.Wolves.FindByPredicate([&](const auto& W){
                        return W.Alive()&&W.Born==C.Life.Step&&(W.Parent==A.Local||W.Sire==A.Local);
                    });
                    if(!Pup)continue;
                    const int Slot=C.Life.Index(true,A.Local);
                    if(!TestTrue(TEXT("Tracked migrant has a living local ID"),Slot>=0))continue;
                    const auto& Parent=C.Life.Wolves[Slot];
                    UE_LOG(LogTemp,Display,TEXT("PackLab migrant origin=%u birthId=%d parents=%d/%d birthYear=%d movedYear=%d destination=%u localId=%d male=%d bold=%d pupYear=%d pupId=%d pupParents=%d/%d"),
                        A.Home,A.Native,Parent.Parent,Parent.Sire,Parent.Born/R.StepsPerYear,Left,C.Key,A.Local,Parent.Male,Parent.Soul[ESoulAxis::Bold],Y,Pup->Id,Pup->Parent,Pup->Sire);
                    Follow=false;
                    break;
                }
                Return+=Gone[I]&&Alive;
                Gone[I]=!Alive;
                Occupied+=Alive;
            }
            if(Y%10)continue;
            Curve+=FString::Printf(TEXT(" %d/%d/%d"),Elk,Wolves,Occupied);
        }
        int Pups=0,Hunted=0,Moves=0,ElkStarved=0;
        bool Valid=true;
        for(const auto& C:Sim.Tracks){
            Pups+=C.Life.Pups;Hunted+=C.Life.Hunted;Moves+=C.Life.Arrived;ElkStarved+=C.Life.Starved;
            Valid&=C.Life.Valid();
        }
        TestTrue(TEXT("Every arm conserves animals"),Valid);
        if(Cull)TestTrue(TEXT("No wolf returns after complete removal"),Count(Sim,true)==0&&Moves==0);
        auto Deaths=[&](ELoss Which){
            int64 Total=0;for(auto N:Stats.WolfDeaths[int(Which)])Total+=N;return Total;
        };
        const int64 Natural=Deaths(ELoss::Natural),Starved=Deaths(ELoss::Starved),Wounds=Deaths(ELoss::Wounds);
        TestTrue(TEXT("All wolves accounted for across ranges, including hunt injuries"),
            int64(StartingWolves)+Pups-Natural-Starved-Wounds==Count(Sim,true));
        UE_LOG(LogTemp,Display,TEXT("PackLab arm=%s seed=%u removed=%d move=%d transfers=%d returns=%d elkStarved=%d calves=%.2f litter=%d bank=%.3f ration=%.2f ranges=%d lateElk=%.1f lateWolves=%.1f pups=%d natural=%lld starved=%lld wounds=%lld kills=%d peak=%d low=%d decades%s"),
            Arm,Salt,Cull,R.Disperse,Moves,Return,ElkStarved,R.AnnualCalves,R.LitterSize,R.SeedBank,R.PackRation,Occupied,LateElk/25.,LateWolves/25.,Pups,Natural,Starved,Wounds,Hunted,Peak,Low,*Curve);
        if(R.Disperse&&R.LitterSize&&R.CacheMeat){
            int Foxes=0,Places=0,Hares=0,Meals=0;
            for(const auto& C:Sim.Tracks){
                const int Before=Foxes;
                Meals+=C.Life.Trail.OtherKills;
                for(const auto& A:C.Life.Trail.Small)if(A.Alive())++(A.Hunter?Foxes:Hares);
                Places+=Before!=Foxes;
            }
            UE_LOG(LogTemp,Display,TEXT("Trail century seed=%u removeWolves=%d grazers=%d hunters=%d occupied=%d smallKills=%d"),Salt,Cull,Hares,Foxes,Places,Meals);
            int LastFox=Foxes?INDEX_NONE:100;
            for(int Y=101;Y<=1000;Y++){
                Sim.Graze(Sim.Epoch+Sim.Year*Y,R);
                Foxes=Hares=0;
                for(const auto& C:Sim.Tracks)for(const auto& A:C.Life.Trail.Small)if(A.Alive())++(A.Hunter?Foxes:Hares);
                if(!Foxes&&LastFox==INDEX_NONE)LastFox=Y;
                if(Y%100)continue;
                int Surviving=0;
                bool Balanced=true;
                for(const auto& C:Sim.Tracks){Surviving+=C.WolvesAlive()>0;Balanced&=C.Life.Valid()&&C.Life.Step==Y*R.StepsPerYear;}
                UE_LOG(LogTemp,Display,TEXT("PackLab extension year=%d elk=%d wolves=%d ranges=%d balanced=%d smallHunters=%d grazers=%d seed=%u removed=%d firstEmpty=%d"),
                    Y,Count(Sim,false),Count(Sim,true),Surviving,Balanced,Foxes,Hares,Salt,Cull,LastFox);
                TestTrue(TEXT("Extended observation conserves animals"),Balanced);
            }
        }
    };
    for(uint32 Salt:{0u,3u,4u,5u,6u}){
        auto Old=Pasture;
        Old.SeedBank=.025;Old.PackRation=.42;
        Old.PupRation=1.;Old.CacheMeat=false;Old.FallenShare=Old.StarvedShare=0.;
        Old.LitterSize=0;Old.Disperse=false;
        Trial(TEXT("legacy"),Old,Salt);
        Trial(TEXT("legacy-removed"),Old,Salt,true);
        Old.Disperse=true;Trial(TEXT("legacy-movement"),Old,Salt);
        Old.LitterSize=Pasture.LitterSize;
        Old.Disperse=false;Trial(TEXT("legacy-pair"),Old,Salt);
        Old.Disperse=true;Trial(TEXT("legacy-both"),Old,Salt);
        auto Food=Pasture;
        Food.LitterSize=0;Food.Disperse=false;Trial(TEXT("food"),Food,Salt);
        Food.Disperse=true;Trial(TEXT("movement"),Food,Salt);
        Food.LitterSize=Pasture.LitterSize;
        Food.Disperse=false;Trial(TEXT("pair"),Food,Salt);
        Trial(TEXT("both"),Pasture,Salt);
        Trial(TEXT("removed"),Pasture,Salt,true);
    }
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
