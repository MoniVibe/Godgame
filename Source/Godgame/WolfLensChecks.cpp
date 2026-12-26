#include "Genesis.h"
#include "WolfLens.h"
#include "FirstDay.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Serialization/BufferArchive.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWolfLensCheck,"Godgame.Genesis.WolfLens",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FWolfLensCheck::RunTest(const FString& Params)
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
    const int FirstTrack=P.Follow;
    const double Started=FPlatformTime::Seconds();
    int Placed=0;
    for(int T=0;T<Map.Tracks.Num();T++){
        const auto H=Map.Locate(P,T);
        const auto& C=Map.Tracks[T];
        for(int I=0;I<C.Members+C.Life.Wolves.Num();I++)Placed+=C.Member(P,H,I).Forward.IsNormalized();
    }
    UE_LOG(LogTemp,Display,TEXT("WolfLens placement routes=%d travellers=%d total_ms=%.3f"),
        Map.Tracks.Num(),Placed,1000.*(FPlatformTime::Seconds()-Started));
    const bool WasAnnual=P.AnnualView,WasPack=P.PackView;
    const double PreviousAltitude=P.Altitude;
    auto Control=Map;
    // Hold the terrain, souls and daylight fixed. Empty and full caches
    // change wolves' decisions. No reaction should survive removing the pack.
    int Seen=0,Heard=0,Relayed=0,Fled=0,Quiet=0,Rested=0,Approached=0;
    double Nearest=DBL_MAX,RestGap=DBL_MAX;
    bool Local=true,SameGround=true;
    for(int T=0;T<Map.Tracks.Num();T++){
        auto Route=Map.Tracks[T];
        TArray<FVector> Positions;
        Positions.SetNum(Route.Life.Wolves.Num());
        auto Observe=[&](bool Removed){
            const auto H=Map.Locate(P,T);
            const auto First=Route.Member(P,H,0);
            if(!H.Travellers.Num())return false;
            const auto& Group=H.Travellers;
            for(int I=0;I<Route.Members;I++){
                const auto& A=Group[I];
                if(!A.Forward.IsNormalized())return false;
                if(Removed){
                    if(A.Warning!=EWarning::None||A.Fleeing)return false;
                    continue;
                }
                if(A.Warning==EWarning::Relay){
                    if(!Route.Life.Elk.IsValidIndex(A.Source)||!Group[A.Source].Fleeing||A.Fleeing)return false;
                    ++Relayed;
                }else if(A.Warning!=EWarning::None){
                    if(!Route.Life.Wolves.IsValidIndex(A.Source)||!Route.Life.Wolves[A.Source].Alive())return false;
                    if(A.Warning==EWarning::Seen)++Seen;else ++Heard;
                    Fled+=A.Fleeing;
                }else ++Quiet;
            }
            if(!Removed)for(int J=0;J<Route.Life.Wolves.Num();J++){
                const auto& Animal=Route.Life.Wolves[J];
                if(!Animal.Alive()||Route.Life.Step-Animal.Born<Pasture.AdultSteps)continue;
                const auto& W=Group[Route.Members+J];
                const bool Hunt=Route.Life.WillHunt(Animal);
                // The elk can react differently to a charge. Test each
                // wolf's position rather than a gap to a moving elk.
                if(Route.Life.LocalFood==0.)Positions[J]=W.Position;
                else SameGround&=Positions[J].Equals(W.Position,1.e-5);
                double Gap=DBL_MAX;
                for(int I=0;I<Route.Members;I++)Gap=FMath::Min(Gap,FVector::Dist(W.Position,Group[I].Position));
                if(Hunt){Nearest=FMath::Min(Nearest,Gap);++Approached;}
                else{RestGap=FMath::Min(RestGap,Gap);++Rested;}
            }
            return First.Position==Route.Member(P,H,0).Position;
        };
        Route.Life.LocalFood=0.;Local&=Observe(false);
        Route.Life.LocalFood=Route.WolvesAlive()*Pasture.PackRation;Local&=Observe(false);
        Route.Life.RemovePack();Local&=Observe(true);
    }
    UE_LOG(LogTemp,Display,TEXT("WolfLens herd saw=%d heard=%d relay=%d fled=%d quiet=%d hunting=%d nearest_m=%.2f resting=%d rest_min_m=%.2f"),
        Seen,Heard,Relayed,Fled,Quiet,Approached,Nearest,Rested,RestGap);
    TestTrue(TEXT("Direct alarms, local warnings and untouched grazers coexist"),Local&&Seen&&Heard&&Relayed&&Fled&&Quiet>0);
    TestTrue(TEXT("Choosing to hunt does not teleport the pack"),Rested&&Approached&&SameGround);
    TestTrue(TEXT("A silent approach behind the herd is hidden outside contact"),!InSightArc(NurseryLaw.AlertM,-NurseryLaw.AlertM,NurseryLaw.ElkArc)&&
        HearingDistance(0.)==0.&&HearingDistance(RangeRules.WalkMps)>NurseryLaw.ContactM);
    auto Roster=[](FRangeMap& M){
        FBufferArchive Out;
        for(auto& C:M.Tracks)Out<<C.Key<<C.Members<<C.Life;
        return TArray<uint8>(Out);
    };
    auto Same=[&](){
        return TestTrue(TEXT("Watching preserves the unwatched range history"),Map.File.IsEmpty()&&
            FMath::IsNearlyEqual(Map.Through,Control.Through,1.e-7)&&Roster(Map)==Roster(Control));
    };
    auto Press=[&](const FKey& Key){
        return TestTrue(FString::Printf(TEXT("Wolf input %s"),*Key.ToString()),P.WolfAction(Key));
    };
    int Years=0;
    auto StepYear=[&](){
        if(!Press(EKeys::SpaceBar))return false;
        Control.Graze(Control.Epoch+Control.Year*++Years);
        return TestTrue(TEXT("Space advances a year and pauses"),P.ClockPaused&&P.WolfLens&&
            P.WolfLens->Step==Years*Pasture.StepsPerYear)&&Same();
    };
    auto Following=[&](uint64 Key){
        if(!P.WolfLens||!P.WolfLens->Alive()||P.WolfLens->Focus!=Key||P.AnnualView||
           P.Follow!=P.WolfLens->Wolf.Track||Map.WolfKey(P.Follow,P.FollowedWolfSlot())!=Key)return false;
        const auto& C=Map.Tracks[P.Follow];
        const auto Animal=C.Member(P,Map.Locate(P,P.Follow),C.Members+P.FollowedWolfSlot());
        return FVector::Dist(Animal.Position.GetSafeNormal(),P.Axis)*P.Radius()<2.*VitalLaw.CameraM;
    };
    // Look ahead on the same Haven survey. Read the raw arrival and litter
    // records independently of the family browser, then replay with the camera.
    uint64 Father=0,Pup=0;
    int Born=0,Moved=0,LitterYear=0;
    {
        auto Preview=Control;
        for(int Y=1;Y<=12&&!Father;Y++){
            Preview.Graze(Preview.Epoch+Y*Preview.Year);
            for(const auto& C:Preview.Tracks){
                const auto& L=C.Life;
                for(const auto& Arrival:L.Abroad){
                    const int Slot=L.Index(true,Arrival.Local);
                    if(Slot==INDEX_NONE||!L.Wolves[Slot].Male||L.Wolves[Slot].Born<=0)continue;
                    const int Child=L.Wolves.IndexOfByPredicate([&](const auto& W){
                        return W.Alive()&&W.Born==L.Step&&W.Sire==Arrival.Local;
                    });
                    if(Child==INDEX_NONE)continue;
                    Father=C.WolfKey(Slot);
                    Pup=C.WolfKey(Child);
                    Born=L.Wolves[Slot].Born;
                    Moved=Arrival.Moved;
                    LitterYear=Y;
                    break;
                }
                if(Father)break;
            }
        }
    }
    if(!TestTrue(TEXT("A migrant sires a litter in twelve years"),Father&&Pup))return false;
    if(!TestTrue(TEXT("Enter from the migration view"),P.WatchWolf()&&P.WolfLens&&Following(P.WolfLens->Focus))||
       !Same())return false;
    {
        const uint64 WolfId=P.WolfLens->Focus;
        if(!Press(EKeys::E))return false;
        const auto& Scope=P.WolfLens->Scope;
        const auto& Trail=Map.Tracks[P.Follow].Life.Trail;
        const int Original=Scope.Id;
        auto Framed=[&](){
            const int Slot=Scope.Slot(Trail);
            FAnimal Body{};
            return Slot>=0&&Map.Tracks[P.Follow].TrailMember(P,Map.Locate(P,P.Follow),Slot,Body)&&
                Body.Id==uint32(Scope.Id)&&P.FollowedWolfSlot()==INDEX_NONE&&
                FVector::Dist(Body.Position.GetSafeNormal(),P.Axis)*P.Radius()<2.*VitalLaw.CameraM;
        };
        if(!TestTrue(TEXT("Observatory selects a living grazer in this range"),
            Scope.Track==P.Follow&&!Scope.Hunter&&Framed()))return false;
        for(const auto& Census:Scope.Opening){
            int Builds=0,Strides=0;
            for(int I=0;I<FTrailCensus::Bands;++I){
                Builds+=Census.Build[I];Strides+=Census.Stride[I];
            }
            if(!TestTrue(TEXT("Each resident contributes once to each distribution"),
                Census.Count>0&&Builds==Census.Count&&Strides==Census.Count))return false;
        }
        if(!Press(EKeys::Right)||!TestTrue(TEXT("Browse another grazer"),Scope.Id!=Original)||
           !Press(EKeys::Left)||!TestTrue(TEXT("Reverse selection"),Scope.Id==Original)||
           !Press(EKeys::Tab)||!TestTrue(TEXT("Inspect predators"),Scope.Hunter&&Scope.Slot(Trail)>=0&&
           Trail.Small[Scope.Slot(Trail)].Hunter&&Framed()))return false;
        {
            auto M=Map;
            auto Watch=Scope;
            auto& Source=M.Tracks[Watch.Track].Life.Trail;
            auto Traveller=Source.Small[Watch.Slot(Source)];
            const int Destination=(Watch.Track+1)%M.Tracks.Num();
            auto& Target=M.Tracks[Destination].Life.Trail;
            Traveller.BirthRoute=Watch.Route;
            Traveller.BirthId=Watch.Id;
            Traveller.Id=Target.Next++;
            Source.Small.Reset();
            Target.Small.Add(Traveller);
            Watch.Resolve(M);
            if(!TestTrue(TEXT("Selection follows the arrival after local renumbering"),
                Watch.Track==Destination&&Watch.Id==Traveller.Id&&Watch.Birth==Scope.Birth&&
                Watch.Slot(Target)==Target.Small.Num()-1))return false;
            Target.Small.Last().BirthRoute=0;
            Watch.Resolve(M);
            if(!TestTrue(TEXT("An unrelated resident with the same local ID cannot inherit focus"),
                Watch.Slot(Target)==INDEX_NONE&&Watch.Birth==Scope.Birth))return false;
            Watch.Open(M,Scope.Track);
            Watch.Cycle(Source,-1);
            if(!TestTrue(TEXT("An empty range has no selection"),!Watch.Id&&!Watch.Birth&&
                !Watch.Opening[0].Count&&!Watch.Opening[1].Count))return false;
        }
        auto Replacement=Trail;
        Replacement.Small[Scope.Slot(Trail)].Id=Replacement.Next++;
        if(!TestTrue(TEXT("Reused place cannot inherit selection"),Scope.Slot(Replacement)==INDEX_NONE)||
           !Press(EKeys::Escape)||!TestTrue(TEXT("Back to the same wolf"),Scope.Track==INDEX_NONE&&Following(WolfId))||!Same())return false;
    }
    while(Years*Pasture.StepsPerYear<Born)if(!StepYear())return false;
    if(!TestTrue(TEXT("Choose the newborn before dispersal"),P.WatchWolf(Father)&&Following(Father)))return false;
    const auto Birth=P.WolfLens->Wolf;
    if(!TestTrue(TEXT("Birth range and local identity"),Birth.Home==Birth.Track&&Birth.Born==Born&&Birth.Mother&&Birth.Sire&&
        Birth.Male&&Birth.LocalId==int(uint32(Father))&&Birth.Moved==INDEX_NONE))return false;
    // Change only age on a copy of the birth cohort with an empty cache.
    // Eligibility must open the choice without prescribing a particular soul's answer.
    int Newborns=0,TooSoon=0,EligibleHunters=0;
    for(const auto& C:Control.Tracks){
        auto Hungry=C.Life;
        Hungry.LocalFood=0.;
        for(const auto& W:Hungry.Wolves)if(W.Alive()&&W.Born==Born){
            ++Newborns;
            Hungry.Step=Born;
            TooSoon+=Hungry.WillHunt(W);
            Hungry.Step=Born+HuntLaw.FirstHuntSteps-1;
            TooSoon+=Hungry.WillHunt(W);
            ++Hungry.Step;
            EligibleHunters+=Hungry.WillHunt(W);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("WolfLens birthStep=%d cohort=%d firstHuntSteps=%d premature=%d atThreshold=%d"),
        Born,Newborns,int(HuntLaw.FirstHuntSteps),TooSoon,EligibleHunters);
    if(!TestTrue(TEXT("Hungry pups cannot hunt until hunting age, when some do"),
        Birth.Born==P.WolfLens->Step&&Newborns>0&&TooSoon==0&&EligibleHunters>0))return false;
    if(!Press(EKeys::E))return false;
    const uint64 ObservedBirth=P.WolfLens->Scope.Birth;
    while(Years<LitterYear){
        if(!StepYear()||!TestTrue(TEXT("Track the wolf in the background while observing the selected animal"),
            P.Follow==P.WolfLens->Scope.Track&&P.WolfLens->Focus==Father&&P.WolfLens->Alive()&&
            Map.WolfKey(P.WolfLens->Wolf.Track,P.WolfLens->Wolf.Slot)==Father))return false;
    }
    if(!TestTrue(TEXT("Dispersal keeps the selected resident"),
        P.WolfLens->Scope.Birth==ObservedBirth))return false;
    {
        const auto& Scope=P.WolfLens->Scope;
        const auto& Trail=Map.Tracks[Scope.Track].Life.Trail;
        // Only a living pair is navigable. A depleted range can have none.
        bool Visited=false;
        for(int Group=0;Group<2&&!Visited;++Group){
            if(Group&&!Press(EKeys::Tab))return false;
            for(int I=0;I<Trail.Small.Num();++I){
                if(!Press(EKeys::Right))return false;
                if(!Scope.Id)break;
                const int ParentId=Scope.Id;
                if(!Trail.Small.ContainsByPredicate([&](const auto& A){return A.Alive()&&A.Parent==ParentId;}))continue;
                if(!Press(EKeys::Two)||!TestTrue(TEXT("Follow a living child"),Scope.Slot(Trail)>=0&&
                    Trail.Small[Scope.Slot(Trail)].Parent==ParentId)||!Press(EKeys::One)||
                    !TestTrue(TEXT("Return to its parent"),Scope.Id==ParentId))return false;
                Visited=true;break;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("WolfLens trail kin visited=%d"),int(Visited));
        if(!TestTrue(TEXT("The Haven survey exercised a living parent and child"),Visited))return false;
    }
    if(!Press(EKeys::E)||!TestTrue(TEXT("Camera returns to the migrant in his new range"),Following(Father))||!Same())return false;
    const auto Adult=P.WolfLens->Wolf;
    if(!TestTrue(TEXT("Arrival inherited the same parents, soul and birth identity"),
        Birth.Home==Adult.Home&&Adult.Track!=Adult.Home&&Adult.Born==Born&&Adult.Moved==Moved&&
        Moved-Born>=Pasture.AdultSteps&&Moved<LitterYear*Pasture.StepsPerYear&&
        Adult.Mother==Birth.Mother&&Adult.Sire==Birth.Sire&&Adult.Bold==Birth.Bold&&Adult.Male==Birth.Male&&
        Map.Tracks[Adult.Track].Key==uint32(Pup>>32)&&P.WolfLens->Children.Contains(Pup)))return false;

    auto TypeNumber=[&](int Value){
        const FKey Digits[]={EKeys::Zero,EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,
                             EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
        for(TCHAR Digit:FString::FromInt(Value))if(!Press(Digits[Digit-'0']))return false;
        return true;
    };
    // A first-time sire need not share his number with an earlier birth.
    // Exercise cycling on a real collision, then look up the migrant exactly.
    TSet<uint32> First;
    uint64 Match=0;
    for(const auto& C:Map.Tracks){
        for(int J=0;J<C.Life.Wolves.Num();J++){
            const auto Key=C.WolfKey(J);
            if(!Key||uint32(Key>>32)!=C.Key)continue;
            if(First.Contains(uint32(Key))){Match=Key;break;}
            First.Add(uint32(Key));
        }
        if(Match)break;
    }
    if(!TestTrue(TEXT("Living wolves have a duplicate birth number in distinct ranges"),Match!=0))return false;
    if(!Press(EKeys::Right)||!Press(EKeys::G)||!TypeNumber(int(uint32(Match)))||!Press(EKeys::Enter))return false;
    int NextMatches=0;
    while(P.WolfLens->Focus!=Match&&NextMatches<Map.Tracks.Num()){
        if(!TestTrue(TEXT("Find matches the same number in another range"),uint32(P.WolfLens->Focus)==uint32(Match))||
           !Press(EKeys::N))return false;
        ++NextMatches;
    }
    if(!TestTrue(TEXT("Find cycles to the correct birth range"),NextMatches>0&&Following(Match)))return false;
    if(!Press(EKeys::Left)||!Press(EKeys::G)||!TypeNumber(Birth.Home+1)||!Press(EKeys::Period)||
       !TypeNumber(Birth.LocalId)||!Press(EKeys::Enter))return false;
    if(!TestTrue(TEXT("Exact range and number resolve the migrant"),Following(Father)))return false;
    const FVector SideView=P.Axis;
    P.WolfLens->OrbitDeg=90.;P.TrackMigration(-1);
    if(!TestTrue(TEXT("Orbit moves around the same subject"),Following(Father)&&FVector::Dist(SideView,P.Axis)*P.Radius()>VitalLaw.CameraM))return false;
    UE_LOG(LogTemp,Display,TEXT("WolfLens year=%d birth=%u/%u home=%d track=%d route=%u local=%d movedYear=%d children=%d living=%d nextMatches=%d"),
        Years,uint32(Father>>32),uint32(Father&MAX_uint32),Adult.Home+1,Adult.Track+1,Map.Tracks[Adult.Track].Key,
        Adult.LocalId,Adult.Moved/Pasture.StepsPerYear,P.WolfLens->Children.Num(),P.WolfLens->Living.Num(),NextMatches);
    if(!Press(EKeys::Tab)||!TestTrue(TEXT("Living offspring tab"),P.WolfLens->Descendants&&P.WolfLens->List().Contains(Pup)))return false;
    const int Index=P.WolfLens->List().IndexOfByKey(Pup);
    if(!Index&&(!Press(EKeys::Down)||!Press(EKeys::Up)))return false;
    for(int I=0;I<Index;I++)if(!Press(EKeys::Down))return false;
    const int Row=P.WolfLens->Cursor-P.WolfLens->PageStart;
    if(!TestTrue(TEXT("Displayed row matches the selected child"),
        P.WolfLens->Page.IsValidIndex(Row)&&P.WolfLens->Page[Row].Key==Pup))return false;
    if(!Press(EKeys::Enter)||!TestTrue(TEXT("Follow the selected child"),Following(Pup)&&P.WolfLens->Wolf.Sire==Father))return false;
    const uint64 Mother=P.WolfLens->Wolf.Mother;
    if(!Press(EKeys::Two)||!TestTrue(TEXT("Sire leads to the migrant"),Following(Father))||
       !Press(EKeys::B)||!TestTrue(TEXT("Back to the pup"),Following(Pup))||
       !Press(EKeys::One)||!TestTrue(TEXT("Mother leads to the other parent"),Mother&&P.WolfLens->Focus==Mother)||
       !Press(EKeys::B)||!Press(EKeys::B)||!TestTrue(TEXT("Return to the original father"),Following(Father))||!Same())return false;

    // Observe a real death. Prefer this father, with a second naturally
    // bereaved family if his descendants all die before him.
    auto Ahead=Control;
    uint64 Witness=0;
    int Stop=0;
    for(int Y=Years+1;Y<=24;Y++){
        Ahead.Graze(Ahead.Epoch+Y*Ahead.Year);
        auto Bereaved=[&](uint64 Key){
            FWolfStory Parent;
            if(!Key||!Ahead.WolfStory(Key,Parent)||Parent.Died==INDEX_NONE)return false;
            TArray<uint64> Living;
            Ahead.WolfDescendants(Key,Living);
            return !Living.IsEmpty();
        };
        if(Bereaved(Father)){Witness=Father;Stop=Y;break;}
        for(const auto& C:Map.Tracks){
            if(Witness)break;
            for(int I=0;I<C.Life.Wolves.Num();I++){
                const uint64 Key=C.WolfKey(I);
                if(Bereaved(Key)){Witness=Key;Stop=Y;break;}
            }
        }
    }
    if(!TestTrue(TEXT("A living parent has an observed succession"),Witness&&P.WatchWolf(Witness)&&Following(Witness)))return false;
    while(Years<Stop)if(!StepYear())return false;
    const auto& Lens=*P.WolfLens;
    if(!TestTrue(TEXT("A death holds the identity and leaves the close camera empty"),
        Lens.Focus==Witness&&!Lens.Alive()&&Lens.Wolf.Died>=0&&P.FollowedWolfSlot()==INDEX_NONE&&P.AnnualView&&
        Lens.Descendants&&Lens.List().IsValidIndex(Lens.Cursor)))return false;
    const uint64 Heir=Lens.List()[Lens.Cursor];
    UE_LOG(LogTemp,Display,TEXT("WolfLens death year=%d step=%d birth=%u/%u cause=%s children=%d living=%d heir=%u/%u"),
        Years,Lens.Wolf.Died,uint32(Witness>>32),uint32(Witness),LossName(Lens.Wolf.Cause),
        Lens.Children.Num(),Lens.Living.Num(),uint32(Heir>>32),uint32(Heir));
    if(!Press(EKeys::Enter)||!TestTrue(TEXT("Only explicit selection follows the surviving descendant"),Following(Heir)))return false;
    // Report the observed line separately. Its size or survival is never a target.
    auto Chronicle=Control;
    for(int Y=Years;Y<=20;Y++){
        Chronicle.Graze(Chronicle.Epoch+Chronicle.Year*Y);
        FWolfStory Ancestor;
        if(!Chronicle.WolfStory(Father,Ancestor))break;
        TArray<uint64> Direct,Living;
        Chronicle.WolfChildren(Father,Direct);
        Chronicle.WolfDescendants(Father,Living);
        FWolfStory Young;
        int Later=0;
        for(uint64 Key:Living)if(!Direct.Contains(Key)){
            if(!Later)Chronicle.WolfStory(Key,Young);
            ++Later;
        }
        UE_LOG(LogTemp,Display,TEXT("WolfLine sample year=%d died=%d cause=%s children=%d living=%d beyond=%d firstLater=%u/%u range=%d dam=%u sire=%u"),
            Y,Ancestor.Died,LossName(Ancestor.Cause),Direct.Num(),Living.Num(),Later,uint32(Young.Key>>32),uint32(Young.Key),Young.Track+1,
            uint32(Young.Mother),uint32(Young.Sire));
    }
    if(!Press(EKeys::G)||!Press(EKeys::Escape)||!TestTrue(TEXT("Escape cancels Find first"),Following(Heir)&&!P.WolfLens->Finding))return false;
    Control.Graze(Control.Epoch+(Control.Tracks[0].Life.Step+1)*Control.Year/Pasture.StepsPerYear);
    if(!Press(EKeys::F)||!Same()||!P.ClockPaused)return false;
    const double ClockStart=P.SystemDays;
    P.ClockPaused=false;
    double Elapsed=0;
    for(int Rate=0;Rate<UE_ARRAY_COUNT(WolfViewLaw.SecondsPerRealSecond);Rate++){
        if(Rate&&!Press(EKeys::Equals))return false;
        P.TickDay(.1f);
        Elapsed+=double(.1f)*WolfViewLaw.SecondsPerRealSecond[Rate];
        if(!TestTrue(TEXT("Wolf clock advances system and ranges together"),
            FMath::IsNearlyEqual((P.SystemDays-ClockStart)*TrailLaw.SecondsPerDay,Elapsed,.001)&&
            FMath::IsNearlyEqual(P.SystemDays,Map.Through,1.e-7)))return false;
    }
    Control.Graze(P.SystemDays);
    P.ClockPaused=true;
    P.TickDay(.1f);
    if(!Same()||!Press(EKeys::Hyphen)||P.WolfLens->RateIndex!=1)return false;
    auto Returned=[&](){
        return TestTrue(TEXT("Restore the original migration view"),!P.WolfLens&&P.Follow==FirstTrack&&
            P.AnnualView==WasAnnual&&P.PackView==WasPack&&FMath::IsNearlyEqual(P.Altitude,PreviousAltitude,1.e-7));
    };
    if(!Press(EKeys::Escape)||!Returned()||!TestTrue(TEXT("Reopen close view"),P.WatchWolf())||!Press(EKeys::L)||!Returned())return false;
    return Same()&&!HasAnyErrors();
}
#endif
