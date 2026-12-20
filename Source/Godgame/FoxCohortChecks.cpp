#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "SmallGame.h"
#include "WolfLens.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFoxCohortCheck,"Godgame.Genesis.FoxCohort",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFoxCohortCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!World)return false;
    auto& P=*World;
    const bool Original=P.LiveRanges,Director=P.Director;
    P.Director=true;P.LiveRanges=true;
    auto Maps=MoveTemp(P.Ranges);
    ON_SCOPE_EXIT {P.LiveRanges=Original;P.OpenSystem();P.Ranges=MoveTemp(Maps);P.Director=Director;};
    if(!P.InSystem)P.OpenSystem();
    P.SetDay(0,true);P.CloseSystem(2);
    if(!TestTrue(TEXT("Live Haven survey"),P.WatchMigration()&&P.Migration->Year>0))return false;
    auto Fresh=*P.Migration;
    Fresh.File.Reset();
    for(auto& C:Fresh.Tracks){C.Life=FRangeLife{};C.Life.Start(C.Members,C.Key);}
    Fresh.Through=Fresh.Epoch;

    // Age is measured at interval entry. Separate the very first independent
    // hunt from subsequent adult intervals. Founders already start mature.
    constexpr int Years=100,Mature=TrailLaw.MatureSteps;
    struct FBand {int Risk=0,Killed=0,Settlement=0;};
    struct FEntry {int Born;uint32 Route;bool AfterHunt=false;};
    for(bool Removed:{false,true}){
        auto Run=Fresh;
        if(Removed)for(auto& C:Run.Tracks)C.Life.RemovePack();
        FBand Bands[Mature+2]{};
        TMap<uint64,FEntry> Living,Next;
        FTrailScope Lens;
        int Initial=0,Births=0,Matured=0,Transfers=0;
        int BirthHistory[Mature+1]{};
        int YoungPredation=0,Predation=0,Settlement=0,YoungDeaths=0,YoungSettlement=0;
        for(int Step=0;Step<=Years*Pasture.StepsPerYear;Step++){
            if(Step){
                // Advance's exact Pass boundary. Only predation can remove a
                // resident here. Settlement and slot reuse happen in Graze.
                for(auto& C:Run.Tracks){
                    auto& L=C.Life;
                    auto& T=L.Trail;
                    T.IntervalS=Run.Year*TrailLaw.SecondsPerDay/Pasture.StepsPerYear;
                    T.Pass(L,C.Key,T.IntervalS);
                    Lens.Route=C.Key;
                    for(const auto& A:T.Small)if(A.Alive()&&A.Hunter){
                        Lens.Select(A);
                        auto* Survivor=Living.Find(Lens.Birth);
                        if(!Survivor||Survivor->AfterHunt){AddError(TEXT("Untracked hunt survivor"));return false;}
                        Survivor->AfterHunt=true;
                    }
                }
                Run.Graze(Run.Epoch+Run.Year*Step/Pasture.StepsPerYear);
            }
            Next.Reset();
            int Young=0;
            for(const auto& C:Run.Tracks){
                if(C.Life.Step!=Step||(Removed&&C.WolvesAlive())){AddError(TEXT("Unexpected range clock or pack"));return false;}
                Lens.Route=C.Key;
                for(const auto& A:C.Life.Trail.Small)if(A.Alive()&&A.Hunter){
                    Lens.Select(A);
                    if(Next.Contains(Lens.Birth)){AddError(TEXT("Duplicate living birth identity"));return false;}
                    Next.Add(Lens.Birth,FEntry{A.Born,C.Key});
                    Young+=Step-A.Born<Mature;
                    if(!Step){++Initial;continue;}
                    if(A.Born==Step){++Births;continue;}
                    const auto* Prior=Living.Find(Lens.Birth);
                    if(!Prior||!Prior->AfterHunt||Prior->Born!=A.Born){AddError(TEXT("Untracked survivor"));return false;}
                    Transfers+=Prior->Route!=C.Key;
                    Matured+=Step-A.Born==Mature;
                }
            }
            for(const auto& Pair:Living){
                const int Age=Step-1-Pair.Value.Born;
                auto& Band=Bands[FMath::Min(Age,Mature+1)];
                ++Band.Risk;
                if(Next.Contains(Pair.Key))continue;
                YoungDeaths+=Age<Mature;
                if(!Pair.Value.AfterHunt){++Band.Killed;++Predation;YoungPredation+=Age<Mature;}
                else {++Band.Settlement;++Settlement;YoungSettlement+=Age<Mature;}
            }
            Swap(Living,Next);
            // Count whole birth cohorts with enough follow-up, including early deaths.
            BirthHistory[Step%(Mature+1)]=Births;
            const int Followed=BirthHistory[(Step+1)%(Mature+1)];
            if(Step%Pasture.StepsPerYear)continue;
            FFeedingLedger F{};
            for(const auto& C:Run.Tracks){
                const auto& H=C.Life.Trail.HunterFood;
                F.Adults+=H.Adults;F.Eligible+=H.Eligible;F.Reserve+=H.Reserve;
                F.Targets+=H.Targets;F.Trips+=H.Trips;F.Kills+=H.Kills;F.Scavenges+=H.Scavenges;
                F.Meat+=H.Meat;F.Browse+=H.Browse;F.Gifts+=H.Gifts;F.GiftFood+=H.GiftFood;
                F.Short+=H.Short;F.Orphans+=H.Orphans;F.Distant+=H.Distant;F.Unfunded+=H.Unfunded;
                F.ByPack+=H.ByPack;F.ByParent+=H.ByParent;F.YoungKills+=H.YoungKills;F.YoungByPack+=H.YoungByPack;
                F.Starved+=H.Starved;F.YoungStarved+=H.YoungStarved;
                F.ByRival+=H.ByRival;F.EnergyLimited+=H.EnergyLimited;F.NutrientLimited+=H.NutrientLimited;
                F.LaterHunts+=H.LaterHunts;F.LaterKills+=H.LaterKills;F.LaterMeals+=H.LaterMeals;
            }
            const int Year=Step/Pasture.StepsPerYear;
            UE_LOG(LogTemp,Display,TEXT("FoxCohort removed=%d year=%d alive=%d founders=%d births=%d matured=%d fullFollowupBirths=%d immatureAlive=%d immatureDeaths=%d transfers=%d predation=%d byPack=%d byParent=%d youngKilled=%d youngByPack=%d settlement=%d starved=%d youngStarved=%d adultSteps=%d meanReserve=%.5f eligible=%d targets=%d kills=%d trips=%d scavenges=%d meat=%.4f browse=%.4f short=%d orphan=%d distant=%d unfunded=%d gifts=%d giftFood=%.4f"),
                Removed,Year,Living.Num(),Initial,Births,Matured,Followed,Young,YoungDeaths,Transfers,Predation,F.ByPack,F.ByParent,F.YoungKills,F.YoungByPack,Settlement,F.Starved,F.YoungStarved,
                F.Adults,F.Reserve/FMath::Max(1,F.Adults),F.Eligible,F.Targets,F.Kills,F.Trips,F.Scavenges,F.Meat,F.Browse,
                F.Short,F.Orphans,F.Distant,F.Unfunded,F.Gifts,F.GiftFood);
            UE_LOG(LogTemp,Display,TEXT("Recovery removed=%d year=%d energyLimited=%d nutrientLimited=%d laterHunts=%d laterKills=%d laterMeals=%d"),
                Removed,Year,F.EnergyLimited,F.NutrientLimited,F.LaterHunts,F.LaterKills,F.LaterMeals);
            if(!TestTrue(TEXT("Cumulative fox census, maturity and settlement reconcile"),
                Initial+Births==Living.Num()+Settlement+Predation&&Births==Matured+Young+YoungDeaths&&
                Matured<=Followed&&F.YoungKills==YoungPredation&&F.ByPack+F.ByParent+F.ByRival==Predation&&F.Adults==F.Eligible+F.EnergyLimited+F.NutrientLimited&&(!Removed||!F.ByPack)&&
                F.Starved<=Settlement&&F.YoungStarved<=YoungSettlement&&Births<=F.Eligible&&F.Eligible<=F.Adults))return false;
        }
        for(int Age=0;Age<=Mature+1;Age++){
            const auto& B=Bands[Age];
            UE_LOG(LogTemp,Display,TEXT("FoxCohort removed=%d ageSteps=%d%s exposed=%d predation=%d settlement=%d survived=%d"),
                Removed,Age,Age>Mature?TEXT("+"):TEXT(""),B.Risk,B.Killed,B.Settlement,B.Risk-B.Killed-B.Settlement);
        }
    }
    return true;
}
#endif
