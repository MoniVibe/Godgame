#include "Genesis.h"
#include "HabitatSteps.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Serialization/BufferArchive.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "Internationalization/Regex.h"
// The animals' souls gate. Every range elk and wolf carries a stored,
// inherited SoulSketcher soul; the close-up day reads it; one rule set runs
// every animal in the day; far-away hunts are encounters between named
// animals; villagers get a door into the herds. Proofs a to i of the brief,
// on the live Haven survey, headless.
namespace
{
using namespace Biosphere;
TArray<uint8> Archive(FRangeMap& M)
{
    FBufferArchive Out;
    for(auto& C:M.Tracks)Out<<C.Life;
    return TArray<uint8>(Out);
}
// Compatibility fixtures for unmarked ranges, before persistent trail wildlife.
TArray<uint8> EarlierRange(FRangeMap& M,bool Travel,bool Line=false,bool Mixed=false,bool Families=false,bool Experience=false,bool Habitat=false,bool Diet=false)
{
    FBufferArchive Out;
    uint32 Tag=Diet?0x47524142:Habitat?0x47524141:Experience?0x47524139:Families?0x47524138:Mixed?0x47524137:Line?0x47524136:Travel?0x47524135:0x47524134;
    int N=M.Tracks.Num(),None=0;
    Out<<Tag<<M.Seed<<M.Age<<M.Star<<M.Epoch<<M.Through<<M.Year<<N;
    for(auto& C:M.Tracks){
        auto& L=C.Life;
        Out<<C.Key<<L.Founders<<L.Step<<L.Next<<L.Calves<<L.Pups<<L.Hunted<<L.Starved<<L.Lost<<L.PackLost
           <<L.Taken<<L.PackTaken<<L.Grass<<L.Rations<<L.LocalFood;
        if(Travel){
            int Visitors=L.Abroad.Num();
            Out<<L.Arrived<<L.Departed<<Visitors;
            for(auto& A:L.Abroad){
                Out<<A.Local<<A.Native<<A.Home;
                if(Line)Out<<A.Moved;
            }
        }
        Out<<L.Elk<<L.Wolves<<L.Dead;
        if(Line)Out<<L.EarlierWolves<<L.WolfFates;
        if(Mixed)Out<<L.Trail;
        if(Families)L.Trail.Families(Out,false);
        if(Experience)L.Trail.Experience(Out);
        if(Habitat){
            Out<<L.Trail.Arrivals<<L.Trail.Departures<<L.Trail.Season;
            for(auto& A:L.Trail.Small)Out<<A.BirthRoute<<A.BirthId<<A.BirthParent;
        }
        if(Diet){
            Out<<L.Trail.Litter<<L.Trail.Recycled;
            for(auto& A:L.Trail.Small)Out<<A.Gut;
            for(auto* Group:{&L.Elk,&L.Wolves})for(auto& A:*Group)Out<<A.Gut;
        }
        Out<<None<<None;
    }
    uint32 Sum=FCrc::MemCrc32(Out.GetData(),Out.Num());Out<<Sum;
    return TArray<uint8>(Out);
}
int Count(const FRangeMap& M,bool Pack)
{
    int Total=0;
    for(const auto& C:M.Tracks)Total+=Pack?C.WolvesAlive():C.GrazersAlive();
    return Total;
}
double Correlation(const TArray<double>& X,const TArray<double>& Y)
{
    const int N=FMath::Min(X.Num(),Y.Num());
    if(N<3)return 0;
    double Mx=0,My=0;
    for(int I=0;I<N;I++){Mx+=X[I];My+=Y[I];}
    Mx/=N;My/=N;
    double Sxy=0,Sxx=0,Syy=0;
    for(int I=0;I<N;I++){Sxy+=(X[I]-Mx)*(Y[I]-My);Sxx+=FMath::Square(X[I]-Mx);Syy+=FMath::Square(Y[I]-My);}
    return Sxx>0&&Syy>0?Sxy/FMath::Sqrt(Sxx*Syy):0;
}
// Soul terciles on the bold axis: 0 cautious, 1 middle, 2 bold.
int Tercile(const FSoul& S){const int B=S[ESoulAxis::Bold];return B< -333?0:B>333?2:1;}
double MeanBold(const FRangeMap& M)
{
    double Sum=0;int N=0;
    for(const auto& C:M.Tracks)for(const auto& A:C.Life.Elk)if(A.Alive()){Sum+=A.Soul[ESoulAxis::Bold];++N;}
    return N?Sum/N:0;
}
struct FShare
{
    int Of=0,Yes=0;
    void Add(bool Hit){++Of;Yes+=Hit;}
    double Rate() const{return Of?double(Yes)/Of:0;}
    FString Text() const{return FString::Printf(TEXT("%.3f(%d/%d)"),Rate(),Yes,Of);}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFaunaSoulsCheck,"Godgame.Genesis.FaunaSouls",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFaunaSoulsCheck::RunTest(const FString& Params)
{
    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!TestNotNull(TEXT("Genesis actor"),World))return false;
    auto& P=*World;
    const bool Original=P.LiveRanges;
    P.Director=true;P.LiveRanges=true;
    auto Maps=MoveTemp(P.Ranges);
    ON_SCOPE_EXIT {if(P.DayWatch)P.ParkFirstDay();P.ParkedWatch.Reset();P.LiveRanges=Original;P.OpenSystem();P.Ranges=MoveTemp(Maps);};
    if(!P.InSystem)P.OpenSystem();
    P.SetDay(0,true);P.CloseSystem(2);
    if(!TestTrue(TEXT("Live ranges"),P.WatchMigration()&&P.Migration->Year>0))return false;
    const auto& Souls=FFaunaSouls::Shared();
    if(!TestTrue(TEXT("Animal souls load"),Souls.Ready))return false;
    const auto Hold=P.Migration;
    auto Fresh=*Hold;
    Fresh.File.Reset();
    // Use the production founder path so both the fresh roster and a
    // pre-clock archive derive the grazing interval from the same orbit.
    for(auto& C:Fresh.Tracks)C.Life=FRangeLife{};
    Fresh.Year=0;
    Fresh.Settle(Hold->Epoch,Hold->Year);

    // a. Stored. The day reads the range records; a second viewing reads the same.
    {
        if(!TestTrue(TEXT("A living family opens the day"),P.BeginFirstDay()))return false;
        const auto& Route=P.Migration->Tracks[P.Follow];
        const auto First=P.DayWatch->Initial;
        bool FromRecords=true,Antlers=true;
        int Checked=0,Bulls=0;
        for(int I=0;I<First.Count;I++){
            const auto& A=First.Life[I];
            if(A.Local()||A.Slot<0)continue;
            const bool Wolf=First.Hunter(I);
            const auto& Record=Wolf?Route.Life.Wolves[A.Slot-Route.Members]:Route.Life.Elk[A.Slot];
            FromRecords&=FMemory::Memcmp(&Record.Soul,&A.Soul,sizeof(FSoul))==0;
            // Antlers in the day are the stored animal's: an adult bull.
            Antlers&=(A.Crown>0)==FRangeRules::Antlered(Wolf,Record.Male,Route.Life.Step-Record.Born,Pasture.AdultSteps);
            Bulls+=A.Crown>0;
            ++Checked;
        }
        TestTrue(TEXT("Every range animal in the day carries its stored soul"),FromRecords&&Checked>2);
        TestTrue(TEXT("Antlers in the day follow the stored sex and age"),Antlers);
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls sex dayAnimals=%d antlered=%d"),Checked,Bulls);
        P.ParkFirstDay();P.ParkedWatch.Reset();
        if(!TestTrue(TEXT("The same family opens again"),P.BeginFirstDay()))return false;
        const auto& Second=P.DayWatch->Initial;
        bool Same=Second.Count==First.Count;
        for(int I=0;Same&&I<First.Count;I++)
            Same=First.Life[I].Slot==Second.Life[I].Slot&&FMemory::Memcmp(&First.Life[I].Soul,&Second.Life[I].Soul,sizeof(FSoul))==0;
        TestTrue(TEXT("Viewed twice, the same animals have the same souls"),Same);
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls stored subjects=%d rangeAnimals=%d sameOnSecondView=%d"),First.Count,Checked,Same);

        auto A=Fresh,B=Fresh;
        for(int Y=1;Y<=5;Y++){A.Graze(A.Epoch+A.Year*Y);B.Graze(B.Epoch+B.Year*Y);}
        auto Other=Fresh;
        for(auto& C:Other.Tracks){C.Key^=0x51ed270bu;C.Life=FRangeLife{};C.Life.Start(C.Members,C.Key);}
        for(int Y=1;Y<=5;Y++)Other.Graze(Other.Epoch+Other.Year*Y);
        const auto Ha=Archive(A),Hb=Archive(B),Ho=Archive(Other);
        TestTrue(TEXT("The same seed gives the same history"),Ha==Hb);
        TestTrue(TEXT("Another seed gives another history"),Ha!=Ho);
        const auto File=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString()/TEXT("Ranges.bin");
        A.File=File;
        const bool Saved=A.Save();
        auto Loaded=Fresh;Loaded.File=File;
        const bool Read=Loaded.Restore();
        TestTrue(TEXT("Save and restore the souled ranges"),Saved&&Read&&Archive(Loaded)==Ha);
        for(int Y=6;Y<=8;Y++){A.Graze(A.Epoch+A.Year*Y);Loaded.Graze(Loaded.Epoch+Loaded.Year*Y);}
        TestTrue(TEXT("Save, restore, continue is byte identical"),Archive(A)==Archive(Loaded));
        // A record of the previous format is refused and left as it was.
        TArray<uint8> Bytes;
        FFileHelper::LoadFileToArray(Bytes,*File);
        const uint32 Old=0x47524132;
        FMemory::Memcpy(Bytes.GetData(),&Old,sizeof(Old));
        FFileHelper::SaveArrayToFile(Bytes,*File);
        auto Refuser=Fresh;Refuser.File=File;
        TArray<uint8> After;
        const bool Refused=!Refuser.Restore();
        FFileHelper::LoadFileToArray(After,*File);
        TestTrue(TEXT("An old range save is refused and kept intact"),Refused&&After==Bytes&&Archive(Refuser)==Archive(Fresh));
        int64 Animals=0,Living=0,Males=0,Young=0,YoungMales=0;
        for(const auto& C:A.Tracks)for(const auto* Group:{&C.Life.Elk,&C.Life.Wolves}){
            Animals+=Group->Num();
            for(const auto& X:*Group)if(X.Alive()){++Living;Males+=X.Male;if(X.Born>0){++Young;YoungMales+=X.Male;}}
        }
        // Sex is in the saved record: change one animal's and the bytes change.
        auto Flipped=A;
        bool Changed=false;
        for(auto& C:Flipped.Tracks)for(auto& X:C.Life.Elk)if(!Changed&&X.Alive()){X.Male=!X.Male;Changed=true;}
        TestTrue(TEXT("Sex is stored in the range save"),Archive(Flipped)!=Archive(A));
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls sex living=%lld maleShare=%.3f bornInRun=%lld bornMaleShare=%.3f sexBytes=%d"),
            Living,Living?double(Males)/Living:0.,Young,Young?double(YoungMales)/Young:0.,int(sizeof(bool)));
        TestTrue(TEXT("Both sexes are born"),Young>0&&YoungMales>0&&YoungMales<Young);
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls save bytesPerAnimal=%d (was %d) soulBytes=%d file=%lld animals=%lld"),
            int(sizeof(int32)*5+sizeof(float)*9+sizeof(uint8)*3+sizeof(FSoul)+sizeof(bool)),int(sizeof(int32)*4+sizeof(float)),int(sizeof(FSoul)),
            IFileManager::Get().FileSize(*File),Animals);
        A.File.Reset();
    }

    // A single large seek and monthly grazing meet the same junctions, once each.
    // Include a save after dispersal and reject a natal identity from the wrong route.
    {
        const auto& Rules=Pasture;
        auto Jump=Fresh,Monthly=Fresh,Restored=Fresh;
        constexpr int ReplayYears=8;
        Jump.Graze(Jump.Epoch+Jump.Year*ReplayYears,Rules);
        bool Moved=false,Loaded=false,CheckedId=false;
        int Visits=0,Leaves=0;
        const auto File=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString()/TEXT("Wolves.bin");
        for(int Tick=1;Tick<=ReplayYears*Rules.StepsPerYear;Tick++){
            const double Date=Fresh.Epoch+Tick*Fresh.Year/Rules.StepsPerYear;
            FRangeMap Before;
            if(!Loaded&&Tick%Rules.StepsPerYear==0){
                Before=Monthly;
                auto Still=Rules;
                Still.Disperse=false;
                Before.Graze(Date,Still);
            }
            Monthly.Graze(Date,Rules);
            if(Loaded){Restored.Graze(Date,Rules);continue;}
            if(Tick%Rules.StepsPerYear)continue;
            for(const auto& C:Monthly.Tracks)Moved|=!C.Life.Abroad.IsEmpty();
            if(!Moved)continue;
            bool Same=true;
            for(const auto& C:Monthly.Tracks)for(const auto& A:C.Life.Abroad){
                const auto* Source=Before.Tracks.FindByPredicate([&](const auto& Home){return Home.Key==A.Home;});
                const int From=Source?Source->Life.Index(true,A.Native):INDEX_NONE;
                const int To=C.Life.Index(true,A.Local);
                if(From<0||To<0){Same=false;continue;}
                const auto& Native=Source->Life.Wolves[From];
                const auto& Arrival=C.Life.Wolves[To];
                Same&=Native.Parent==Arrival.Parent&&Native.Sire==Arrival.Sire&&Native.Born==Arrival.Born&&
                    Native.Male==Arrival.Male&&Native.Lean==Arrival.Lean&&Native.Damage==Arrival.Damage&&
                    !FMemory::Memcmp(&Native.Soul,&Arrival.Soul,sizeof(FSoul));
            }
            TestTrue(TEXT("Wolves keep their sex, body, parents and soul on a new trail"),Same);
            Monthly.File=Restored.File=File;
            Loaded=Monthly.Save()&&Restored.Restore();
            if(!TestTrue(TEXT("A dispersed wolf can be saved and restored"),Loaded))return false;
            // Recover the same live roster from a GRA5 file that has
            // neither closed lives nor arrival dates. Missing facts stay missing.
            auto Imported=Fresh;
            Imported.File=FPaths::GetPath(File)/TEXT("Previous.bin");
            // Older records cannot describe crossings by small residents.
            auto Local=Fresh;
            Local.Graze(Local.Epoch+Local.Year/Rules.StepsPerYear);
            const auto DietBytes=EarlierRange(Monthly,true,true,true,true,true,true,true);
            if(!TestTrue(TEXT("GRAB restores the last pre-savanna diet and residents"),
                FFileHelper::SaveArrayToFile(DietBytes,*Imported.File)&&Imported.Restore()&&
                EarlierRange(Imported,true,true,true,true,true,true,true)==DietBytes))return false;
            const auto Habitat=EarlierRange(Monthly,true,true,true,true,true,true);
            if(!TestTrue(TEXT("GRAA restores geography before digestive inheritance"),
                FFileHelper::SaveArrayToFile(Habitat,*Imported.File)&&Imported.Restore()&&
                EarlierRange(Imported,true,true,true,true,true,true)==Habitat))return false;
            const auto Experience=EarlierRange(Local,true,true,true,true,true);
            if(!TestTrue(TEXT("GRA9 restores original bodies, memories and local numbers"),
                FFileHelper::SaveArrayToFile(Experience,*Imported.File)&&Imported.Restore()&&
                EarlierRange(Imported,true,true,true,true,true)==Experience))return false;
            const auto Bodies=EarlierRange(Local,true,true,true,true);
            if(!TestTrue(TEXT("GRA8 retains every body, site and relationship across upgrade"),
                FFileHelper::SaveArrayToFile(Bodies,*Imported.File)&&Imported.Restore()&&
                EarlierRange(Imported,true,true,true,true)==Bodies))return false;
            const auto UpgradedBodies=Archive(Imported);
            if(!TestTrue(TEXT("Reopening a GRA8 upgrade preserves the initial experience state"),
                Imported.Save()&&Imported.Restore()&&Archive(Imported)==UpgradedBodies))return false;
            const auto MixedBytes=EarlierRange(Local,true,true,true);
            if(!TestTrue(TEXT("GRA7 imports original residents without replacing any families"),
                FFileHelper::SaveArrayToFile(MixedBytes,*Imported.File)&&Imported.Restore()&&
                EarlierRange(Imported,true,true,true)==MixedBytes))return false;
            for(const auto& C:Imported.Tracks)for(const auto& A:C.Life.Trail.Small)if(A.Alive()){
                if(!TestTrue(TEXT("Recover the old visible body from its original id"),
                    A.Trait==FounderBuild(A.Id)&&A.Marks==FounderMarks(A.Id)))return false;
            }
            const auto Families=Archive(Imported);
            if(!TestTrue(TEXT("An upgraded mixed range keeps its bodies and sites"),
                Imported.Save()&&Imported.Restore()&&Archive(Imported)==Families))return false;
            const auto LineBytes=EarlierRange(Monthly,true,true);
            if(!TestTrue(TEXT("GRA6 keeps the full lineage and settles the new residents once"),
                FFileHelper::SaveArrayToFile(LineBytes,*Imported.File)&&Imported.Restore()&&
                EarlierRange(Imported,true,true)==LineBytes&&Imported.Tracks[0].Life.Trail.Small.Num()==TrailLaw.Places))return false;
            const auto Upgraded=Archive(Imported);
            if(!TestTrue(TEXT("Reopening an upgraded save leaves every resident intact"),
                Imported.Save()&&Imported.Restore()&&Upgraded==Archive(Imported)))return false;
            const auto Bytes=EarlierRange(Monthly,true);
            if(!TestTrue(TEXT("Load old arrivals without inventing their past"),
                FFileHelper::SaveArrayToFile(Bytes,*Imported.File)&&Imported.Restore()&&Imported.WolfHistoryPartial()&&
                EarlierRange(Imported,true)==Bytes))return false;
            bool Crossed=false;
            for(int T=0;T<Monthly.Tracks.Num();T++){
                const auto& L=Monthly.Tracks[T].Life;
                if(L.Abroad.IsEmpty())continue;
                const auto& Arrival=L.Abroad[0];
                const int Slot=L.Index(true,Arrival.Local);
                const uint64 Key=Monthly.WolfKey(T,Slot);
                FWolfStory Live,Earlier,Dead;
                auto Taken=Monthly;
                Crossed=Monthly.WolfStory(Key,Live)&&Live.Moved==Tick&&Live.Track==T&&Live.Home!=T&&Live.Slot==Slot&&
                    Before.WolfKey(Live.Home,Before.Tracks[Live.Home].Life.Index(true,Arrival.Native))==Key&&
                    Imported.WolfStory(Key,Earlier)&&Earlier.Moved==INDEX_NONE&&Earlier.Track==T&&
                    Taken.Take(T,true,Live.LocalId,1)&&!Taken.WolfKey(T,Slot)&&Taken.WolfStory(Key,Dead)&&
                    Dead.Moved==Tick&&Dead.Died==Tick&&Dead.Cause==ELoss::Taken&&Dead.Slot==INDEX_NONE&&
                    Live.Mother==Dead.Mother&&Live.Sire==Dead.Sire&&Live.Bold==Dead.Bold&&Live.Male==Dead.Male;
                break;
            }
            TestTrue(TEXT("A first crossing then a death retain the same animal"),Crossed);
            auto Later=Monthly;
            // GRA5 has no small residents. Isolate lineage retention from
            // the independently seeded, newly introduced food supply.
            for(int T=0;T<Later.Tracks.Num();T++){
                auto& Future=Later.Tracks[T].Life;
                const auto& Old=Imported.Tracks[T].Life;
                Future.Trail=Old.Trail;
                // GRA5 also predates settled positions and diet. Keep the
                // same migration priors on both sides of the ancestry test.
                for(int J=0;J<Future.Wolves.Num();J++){
                    Future.Wolves[J].Placed=false;Future.Wolves[J].Foot={0,0};
                    Future.Wolves[J].Gut=Old.Wolves[J].Gut;
                }
                for(int J=0;J<Future.Elk.Num();J++)Future.Elk[J].Gut=Old.Elk[J].Gut;
            }
            for(int Y=1;Y<=4;Y++){
                Later.Graze(Date+Y*Later.Year);
                Imported.Graze(Date+Y*Imported.Year);
            }
            TestTrue(TEXT("Remembering closed lives leaves the future roster unchanged"),
                EarlierRange(Imported,true)==EarlierRange(Later,true));
            auto Corrupt=Monthly;
            for(auto& C:Corrupt.Tracks)if(!C.Life.Abroad.IsEmpty()){
                C.Life.Abroad[0].Home=C.Key;
                CheckedId=!Corrupt.Save();
                break;
            }
        }
        for(const auto& C:Monthly.Tracks){Visits+=C.Life.Arrived;Leaves+=C.Life.Departed;}
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls dispersal arrivals=%d departures=%d loaded=%d"),Visits,Leaves,Loaded);
        TestTrue(TEXT("Every immigration consumes an emigrant"),Visits>0&&Visits==Leaves);
        TestTrue(TEXT("An arrival cannot name its current route as its birthplace"),CheckedId);
        TestTrue(TEXT("Batched and monthly histories agree across dispersal"),Archive(Jump)==Archive(Monthly));
        TestTrue(TEXT("Resumed movement preserves all records"),Loaded&&Archive(Monthly)==Archive(Restored));
    }

    // Find a living grandchild with both connecting lives already ended.
    // Follow the birth keys through reused slots, including after a reload.
    {
        static_assert(sizeof(FWolfFate)<=40);
        auto Line=Fresh,Reload=Fresh;
        const auto File=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString()/TEXT("Line.bin");
        Line.File=Reload.File=File;
        if(!TestTrue(TEXT("Write fresh ranges for the compatibility fixture"),Line.Save()))return false;
        auto Old=EarlierRange(Line,false);
        if(!TestTrue(TEXT("Read a GRA4 founder roster"),FFileHelper::SaveArrayToFile(Old,*File)&&Reload.Restore()&&
            !Reload.WolfHistoryPartial()&&Archive(Reload)==Archive(Line)))return false;
        Line.Graze(Line.Epoch+Line.Year*20);
        uint64 Root=0,Child=0,Grandchild=0;
        int Lives=0;
        bool Unique=true;
        TSet<uint64> Keys;
        for(int T=0;T<Line.Tracks.Num();T++){
            const auto& L=Line.Tracks[T].Life;
            Lives+=L.WolfFates.Num();
            for(int I=0;I<L.Wolves.Num();I++){
                const uint64 Key=Line.WolfKey(T,I);
                if(!Key)continue;
                Unique&=!Keys.Contains(Key);
                Keys.Add(Key);
                if(Root)continue;
                FWolfStory Young,Middle,First;
                if(!Line.WolfStory(Key,Young))continue;
                for(uint64 M:{Young.Mother,Young.Sire}){
                    if(!Line.WolfStory(M,Middle)||Middle.Died==INDEX_NONE)continue;
                    for(uint64 G:{Middle.Mother,Middle.Sire}){
                        if(!Line.WolfStory(G,First)||First.Died==INDEX_NONE)continue;
                        Root=G;Child=M;Grandchild=Key;
                        break;
                    }
                    if(Root)break;
                }
            }
        }
        if(!TestTrue(TEXT("Distinct living keys and a lineage across two deaths"),Unique&&Root&&Child&&Grandchild))return false;
        TArray<uint64> Kids,Lineage,Resumed;
        Line.WolfChildren(Root,Kids);
        Line.WolfDescendants(Root,Lineage);
        TestTrue(TEXT("Direct children include the dead, living descendants cross both deaths"),
            Kids.Contains(Child)&&!Lineage.Contains(Child)&&Lineage.Contains(Grandchild));
        TSet<uint64> Distinct;
        for(uint64 Key:Lineage){
            FWolfStory Alive;
            Unique&=!Distinct.Contains(Key)&&Line.WolfStory(Key,Alive)&&Alive.Died==INDEX_NONE&&
                Line.WolfKey(Alive.Track,Alive.Slot)==Key;
            Distinct.Add(Key);
        }
        TestTrue(TEXT("Descendants are distinct and refer to the correct live slots"),Unique);
        if(!TestTrue(TEXT("Closed lives round-trip"),Line.Save()&&Reload.Restore()&&Archive(Reload)==Archive(Line)))return false;
        Reload.WolfDescendants(Root,Resumed);
        TestTrue(TEXT("The same descendants remain in order after reload"),Lineage==Resumed);
        auto Broken=Line;
        bool Refused=false;
        for(auto& C:Broken.Tracks)if(!C.Life.WolfFates.IsEmpty()){
            C.Life.WolfFates[0].Identity.Local=C.Life.Next;
            Refused=!Broken.Save();
            break;
        }
        TestTrue(TEXT("Refuse a bad history without overwriting a valid one"),
            Refused&&Reload.Restore()&&Archive(Reload)==Archive(Line));
        UE_LOG(LogTemp,Display,TEXT("WolfLine year=20 closed=%d bytesPerRecord=%d children=%d livingDescendants=%d saveBytes=%lld"),
            Lives,int(sizeof(FWolfFate)),Kids.Num(),Lineage.Num(),IFileManager::Get().FileSize(*File));
        // Let actual births and losses fill the archive. No artificial deaths.
        for(int Y=40;Y<=1200&&!Line.WolfHistoryPartial();Y+=20)Line.Graze(Line.Epoch+Line.Year*Y);
        int Peak=0,Omitted=0;
        for(const auto& C:Line.Tracks){
            Peak=FMath::Max(Peak,C.Life.WolfFates.Num());
            Omitted+=C.Life.EarlierWolves;
        }
        TestTrue(TEXT("The record limit is explicit and survives another reload"),
            Peak==HuntLaw.WolfRecords&&Omitted>0&&Line.Save()&&Reload.Restore()&&Reload.WolfHistoryPartial()&&Archive(Reload)==Archive(Line));
        UE_LOG(LogTemp,Display,TEXT("WolfLine retention step=%d maxRecords=%d omitted=%d saveBytes=%lld"),
            Line.Tracks[0].Life.Step,Peak,Omitted,IFileManager::Get().FileSize(*File));
    }

    // b and d. Twenty years of the far-away range with every hunt noted.
    constexpr int Years=20;
    TArray<FHuntNote> Notes;
    auto Run=Fresh;
    for(auto& C:Run.Tracks)C.Life.Notes=&Notes;
    TMap<uint64,FSoul> Seen;
    auto Remember=[&](const FRangeMap& M){
        for(int T=0;T<M.Tracks.Num();T++)for(const auto* Group:{&M.Tracks[T].Life.Elk,&M.Tracks[T].Life.Wolves})
            for(const auto& A:*Group)if(A.Alive())Seen.FindOrAdd((uint64(T)<<32)|uint32(A.Id))=A.Soul;
    };
    auto Calm=Fresh;
    for(auto& C:Calm.Tracks)C.Life.RemovePack();
    Remember(Run);
    const double BoldStart=MeanBold(Run);
    TArray<double> BoldWith{BoldStart},BoldWithout{MeanBold(Calm)};
    for(int Y=1;Y<=Years;Y++){
        Run.Graze(Run.Epoch+Run.Year*Y);Calm.Graze(Calm.Epoch+Calm.Year*Y);
        Remember(Run);
        BoldWith.Add(MeanBold(Run));BoldWithout.Add(MeanBold(Calm));
    }
    for(auto& C:Run.Tracks)C.Life.Notes=nullptr;
    bool Balanced=true;
    for(const auto& C:Run.Tracks)Balanced&=C.Life.Valid();
    TestTrue(TEXT("Twenty souled range years keep every balance"),Balanced);
    {
        // Offspring against the mean of their two parents.
        TArray<double> Child,Mid,AllChild,AllMid;
        TArray<TPair<FSoul,FSoul>> Pairs;
        for(int T=0;T<Run.Tracks.Num();T++)for(const auto& A:Run.Tracks[T].Life.Elk){
            if(A.Born<=0||!A.Parent||!A.Sire)continue;
            const auto* M=Seen.Find((uint64(T)<<32)|uint32(A.Parent));
            const auto* F=Seen.Find((uint64(T)<<32)|uint32(A.Sire));
            if(!M||!F)continue;
            Pairs.Add({A.Soul,FSoul{}});
            for(int Q=0;Q<SoulAxes;Q++)Pairs.Last().Value.Q[Q]=int16((M->Q[Q]+F->Q[Q])/2);
        }
        for(const auto& Pair:Pairs){
            Child.Add(Pair.Key[ESoulAxis::Bold]);Mid.Add(FSoul(Pair.Value)[ESoulAxis::Bold]);
            for(int Q=0;Q<SoulAxes;Q++){AllChild.Add(Pair.Key.Q[Q]-Souls.Kinds[0].Centre.Q[Q]);AllMid.Add(Pair.Value.Q[Q]-Souls.Kinds[0].Centre.Q[Q]);}
        }
        TArray<double> Shuffled=Mid;
        FRandomStream Shuffle(7);
        for(int I=Shuffled.Num()-1;I>0;I--)Shuffled.Swap(I,Shuffle.RandRange(0,I));
        const double R=Correlation(Child,Mid),RAll=Correlation(AllChild,AllMid),RNone=Correlation(Child,Shuffled);
        const double Chance=Child.Num()>0?3./FMath::Sqrt(double(Child.Num())):1.;
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls inherited pairs=%d boldR=%.3f allAxesR=%.3f shuffledR=%.3f chance3sigma=%.3f"),
            Child.Num(),R,RAll,RNone,Chance);
        TestTrue(TEXT("Offspring souls sit near their parents' beyond chance"),Child.Num()>100&&R>Chance&&R>.3&&FMath::Abs(RNone)<R*.5);
        FString With,Without;
        for(int Y=0;Y<=Years;Y+=5){With+=FString::Printf(TEXT(" y%d=%.1f"),Y,BoldWith[Y]);Without+=FString::Printf(TEXT(" y%d=%.1f"),Y,BoldWithout[Y]);}
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls herdMeanBold withWolves%s"),*With);
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls herdMeanBold withoutWolves%s"),*Without);
    }
    {
        // d. Who hunts, whom they meet and what came of it.
        FShare ByHunger[4],ByWolfSoul[3],ByAge[3],ByWound[2],BySoul[3],ByAct[int(EFaunaAct::Count)+1];
        int Attempts=0,Found=0,Kills=0,Unnamed=0,HunterHurt=0,VictimHurt=0,KillsBy[3]{},KillsAge[3]{},KillsSoul[3]{};
        for(const auto& N:Notes){
            if(N.Act==EFaunaAct::Hunt||N.Act==EFaunaAct::Rest){
                ByHunger[FMath::Clamp(int(N.Hunger*4),0,3)].Add(N.Hunted);
                ByWolfSoul[Tercile(N.HunterSoul)].Add(N.Hunted);
                continue;
            }
            ++Attempts;
            if(!N.Found)continue;
            ++Found;
            const int Age=N.Age<Pasture.AdultSteps?0:N.Age>HuntLaw.OldSteps?2:1;
            ByAge[Age].Add(N.Killed);ByWound[N.Damage>0].Add(N.Killed);BySoul[Tercile(N.VictimSoul)].Add(N.Killed);
            ByAct[int(N.Act)].Add(N.Killed);
            HunterHurt+=N.HunterWounded;VictimHurt+=N.VictimWounded;
            if(!N.Killed)continue;
            ++Kills;KillsAge[Age]++;KillsSoul[Tercile(N.VictimSoul)]++;KillsBy[Tercile(N.HunterSoul)]++;
            Unnamed+=N.Hunter<=0||N.Victim<=0;
        }
        int64 Hunted=0,Ledger=0,LedgerNamed=0;
        for(const auto& C:Run.Tracks){
            Hunted+=C.Life.Hunted;
            for(const auto& D:C.Life.Dead)if(D.Cause==ELoss::Predation){++Ledger;LedgerNamed+=D.By>0&&!D.Wolf;}
        }
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls hunts attempts=%d found=%d kills=%d hunted=%lld unnamed=%d ledgerPredation=%lld named=%lld hunterWounds=%d victimWounds=%d"),
            Attempts,Found,Kills,Hunted,Unnamed,Ledger,LedgerNamed,HunterHurt,VictimHurt);
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls killRate byAge young=%s adult=%s old=%s kills=%d/%d/%d"),
            *ByAge[0].Text(),*ByAge[1].Text(),*ByAge[2].Text(),KillsAge[0],KillsAge[1],KillsAge[2]);
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls killRate byWound sound=%s wounded=%s"),*ByWound[0].Text(),*ByWound[1].Text());
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls killRate byVictimSoul cautious=%s middle=%s bold=%s kills=%d/%d/%d"),
            *BySoul[0].Text(),*BySoul[1].Text(),*BySoul[2].Text(),KillsSoul[0],KillsSoul[1],KillsSoul[2]);
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls killRate byAnswer flee=%s charge=%s hide=%s bolt=%s"),
            *ByAct[int(EFaunaAct::Flee)].Text(),*ByAct[int(EFaunaAct::Charge)].Text(),*ByAct[int(EFaunaAct::Hide)].Text(),*ByAct[int(EFaunaAct::Bolt)].Text());
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls huntShare byHunger q1=%s q2=%s q3=%s q4=%s"),
            *ByHunger[0].Text(),*ByHunger[1].Text(),*ByHunger[2].Text(),*ByHunger[3].Text());
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls huntShare byWolfSoul cautious=%s middle=%s bold=%s killsBy=%d/%d/%d"),
            *ByWolfSoul[0].Text(),*ByWolfSoul[1].Text(),*ByWolfSoul[2].Text(),KillsBy[0],KillsBy[1],KillsBy[2]);
        TestTrue(TEXT("Far-away kills happen"),Kills>0);
        TestTrue(TEXT("Every far-away kill names a hunter and a victim"),Unnamed==0&&Ledger==LedgerNamed);
        TestTrue(TEXT("No kill without an encounter"),Hunted==Kills);
        TestTrue(TEXT("Hungrier wolves hunt more often"),ByHunger[3].Rate()>ByHunger[0].Rate());
    }

    // 1, 2 and 4. A hundred years with and without wolves, counted per head.
    {
        constexpr int Century=100,Decade=10;
        FHuntTally WithT,WithoutT;
        auto With=Fresh,Without=Fresh;
        for(auto& C:With.Tracks)C.Life.Tally=&WithT;
        for(auto& C:Without.Tracks){C.Life.Tally=&WithoutT;C.Life.RemovePack();}
        // Rich and poor ranges: above and below the median founding herd (prey per wolf).
        TArray<int> Sizes;
        for(const auto& C:Fresh.Tracks)Sizes.Add(C.Members);
        Sizes.Sort();
        const int Median=Sizes[Sizes.Num()/2];
        auto PackBold=[&](const FRangeMap& M,bool Rich){
            double Sum=0;int N=0;
            for(const auto& C:M.Tracks)if((C.Members>=Median)==Rich)for(const auto& W:C.Life.Wolves)if(W.Alive()){Sum+=W.Soul[ESoulAxis::Bold];++N;}
            return FString::Printf(TEXT("%.0f(%d)"),N?Sum/N:0.,N);
        };
        auto HerdLine=[&](const FRangeMap& M){
            int N=0;for(const auto& C:M.Tracks)N+=C.Life.Living();
            return FString::Printf(TEXT("%.0f/%d"),MeanBold(M),N);
        };
        FString ElkWith=FString::Printf(TEXT(" y0=%s"),*HerdLine(With)),ElkWithout=FString::Printf(TEXT(" y0=%s"),*HerdLine(Without));
        FString PackRich=FString::Printf(TEXT(" y0=%s"),*PackBold(With,true)),PackPoor=FString::Printf(TEXT(" y0=%s"),*PackBold(With,false));
        for(int Y=1;Y<=Century;Y++){
            With.Graze(With.Epoch+With.Year*Y);Without.Graze(Without.Epoch+Without.Year*Y);
            if(Y%Decade)continue;
            ElkWith+=FString::Printf(TEXT(" y%d=%s"),Y,*HerdLine(With));ElkWithout+=FString::Printf(TEXT(" y%d=%s"),Y,*HerdLine(Without));
            PackRich+=FString::Printf(TEXT(" y%d=%s"),Y,*PackBold(With,true));PackPoor+=FString::Printf(TEXT(" y%d=%s"),Y,*PackBold(With,false));
        }
        bool Kept=true;
        for(auto* M:{&With,&Without})for(auto& C:M->Tracks){Kept&=C.Life.Valid();C.Life.Tally=nullptr;}
        TestTrue(TEXT("A hundred souled range years keep every balance"),Kept);
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls century elkMeanBold/living withWolves%s"),*ElkWith);
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls century elkMeanBold/living withoutWolves%s"),*ElkWithout);
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls century packMeanBold(living) rich(>=%d elk)%s"),Median,*PackRich);
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls century packMeanBold(living) poor(<%d elk)%s"),Median,*PackPoor);
        // Starvation per 1,000 animal-steps by soul third, with and without wolves.
        auto Per=[](int64 Hits,int64 Of){return Of?1000.*Hits/Of:0.;};
        for(const auto* T:{&WithT,&WithoutT}){
            FString Line;
            for(int K=0;K<3;K++)Line+=FString::Printf(TEXT(" third%d starved=%.2f predation=%.2f natural=%.2f steps=%lld"),K,
                Per(T->ElkDeaths[int(ELoss::Starved)][K],T->ElkSteps[K]),Per(T->ElkDeaths[int(ELoss::Predation)][K],T->ElkSteps[K]),
                Per(T->ElkDeaths[int(ELoss::Natural)][K],T->ElkSteps[K]),T->ElkSteps[K]);
            UE_LOG(LogTemp,Display,TEXT("FaunaSouls century elkDeathsPer1000 %s%s"),T==&WithT?TEXT("withWolves"):TEXT("withoutWolves"),*Line);
        }
        int Occupied=0;
        for(const auto& C:With.Tracks)Occupied+=C.WolvesAlive()>0;
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls century occupied=%d/%d wolves=%d removed=%d"),
            Occupied,With.Tracks.Num(),Count(With,true),Count(Without,true));
        TestTrue(TEXT("Packs survive on most Haven ranges for a century"),2*Occupied>With.Tracks.Num());
        TestEqual(TEXT("Removing all the wolves leaves no hidden source of replacements"),Count(Without,true),0);
        // 2. Wolves by soul third.
        {
            FString Line;
            const auto& T=WithT;
            for(int K=0;K<3;K++)Line+=FString::Printf(TEXT(" third%d wolfSteps=%lld huntShare=%.3f led=%lld kills=%lld pressed=%lld withdrew=%lld wounded=%lld woundDeaths=%lld starved=%lld natural=%lld"),
                K,T.WolfSteps[K],T.WolfSteps[K]?double(T.Hunts[K])/T.WolfSteps[K]:0.,T.Led[K],T.Kills[K],T.Pressed[K],T.Withdrew[K],T.Wounded[K],
                T.WolfDeaths[int(ELoss::Wounds)][K],T.WolfDeaths[int(ELoss::Starved)][K],T.WolfDeaths[int(ELoss::Natural)][K]);
            UE_LOG(LogTemp,Display,TEXT("FaunaSouls century wolves%s"),*Line);
            int64 Pressed=0,Withdrew=0;
            for(int K=0;K<3;K++){Pressed+=T.Pressed[K];Withdrew+=T.Withdrew[K];}
            TestTrue(TEXT("Far wolves press and withdraw at defended quarry"),Pressed>0&&Withdrew>0);
        }
        // 4. Who is taken, per head at risk.
        {
            const auto& T=WithT;
            auto Row=[&](const TCHAR* Name,const int64* R){
                return FString::Printf(TEXT(" %s steps=%lld met=%.2f chosen=%.2f killed=%.2f chosenPerMet=%.3f killedPerChosen=%.3f"),Name,R[FHuntTally::AtRisk],
                    Per(R[FHuntTally::Met],R[FHuntTally::AtRisk]),Per(R[FHuntTally::Chosen],R[FHuntTally::AtRisk]),Per(R[FHuntTally::Killed],R[FHuntTally::AtRisk]),
                    R[FHuntTally::Met]?double(R[FHuntTally::Chosen])/R[FHuntTally::Met]:0.,R[FHuntTally::Chosen]?double(R[FHuntTally::Killed])/R[FHuntTally::Chosen]:0.);
            };
            UE_LOG(LogTemp,Display,TEXT("FaunaSouls perHead age%s%s%s"),*Row(TEXT("young"),T.Age[0]),*Row(TEXT("adult"),T.Age[1]),*Row(TEXT("old"),T.Age[2]));
            UE_LOG(LogTemp,Display,TEXT("FaunaSouls perHead wound%s%s"),*Row(TEXT("sound"),T.Wound[0]),*Row(TEXT("wounded"),T.Wound[1]));
            UE_LOG(LogTemp,Display,TEXT("FaunaSouls perHead lean%s%s"),*Row(TEXT("fed"),T.Lean[0]),*Row(TEXT("lean"),T.Lean[1]));
            UE_LOG(LogTemp,Display,TEXT("FaunaSouls perHead soul%s%s%s"),*Row(TEXT("cautious"),T.Soul[0]),*Row(TEXT("middle"),T.Soul[1]),*Row(TEXT("bold"),T.Soul[2]));
            int64 Killed=0,Hunted=0;
            for(int K=0;K<3;K++)Killed+=T.Age[K][FHuntTally::Killed];
            for(const auto& C:With.Tracks)Hunted+=C.Life.Hunted;
            TestEqual(TEXT("The per-head tally counts every kill"),Killed,Hunted);
        }
    }

    // c. No seats. The day's rules name no cast place, and every animal runs them.
    {
        FString Source;
        const FString Path=FPaths::GameSourceDir()/TEXT("Godgame")/TEXT("FirstDay.cpp");
        if(!TestTrue(TEXT("Read the day's source"),FFileHelper::LoadFileToString(Source,*Path)))return false;
        const int End=Source.Find(TEXT("bool AGenesis::BeginFirstDay"));
        const int Opening=Source.Find(TEXT("void FFirstDay::Start()")),AfterOpening=Source.Find(TEXT("void FFirstDay::Note("));
        if(!TestTrue(TEXT("Find the rules in the day's source"),End>0&&Opening>0&&AfterOpening>Opening&&AfterOpening<End))return false;
        const FString Rules=Source.Left(Opening)+Source.Mid(AfterOpening,End-AfterOpening);
        TArray<FString> Found;
        const FRegexPattern Seat(TEXT("(\\bCalf\\b|\\bDam\\b|\\bFocusKin\\b|\\bFirstHunter\\b|\\bOthers\\b|\\bHerd\\b(?!Grazed|Limit)|[^.\\w]Focus\\b|Life\\[[0-9]|Slot\\s*[<>=]=?\\s*[0-9]|\\bI\\s*[<>]\\s*Pack\\b)"));
        FRegexMatcher Match(Seat,Rules);
        while(Match.FindNext()&&Found.Num()<8)Found.Add(Match.GetCaptureGroup(1));
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls seatScan bytes=%d hits=%d %s"),Rules.Len(),Found.Num(),*FString::Join(Found,TEXT(" | ")));
        TestTrue(TEXT("The day's rules name no cast seat"),Found.IsEmpty());
    }
    {
        const auto& D=*P.DayWatch;
        const auto& R=NurseryLaw;
        auto Day=D.Initial;
        // Steps by class (young with mother, keeper of a young, other adult elk, wolf) and bold tercile.
        static const TCHAR* Classes[]={TEXT("young"),TEXT("keeper"),TEXT("adult"),TEXT("wolf"),TEXT("small")};
        TMap<int,int> Steps[5][3];
        int Members[5][3]{};
        for(int I=0;I<Day.Count;I++){
            const auto& A=Day.Life[I];
            bool Keeps=false;
            for(int J=0;J<Day.Count&&!Keeps;J++)Keeps=Day.Life[J].Mother==I;
            const int Class=A.Local()?4:Day.Hunter(I)?3:A.Mother>=0?0:Keeps?1:2;
            Members[Class][Tercile(A.Soul)]++;
        }
        const int Total=FMath::FloorToInt(R.Duration/R.Step+1.e-7);
        for(int T=1;T<=Total;T++){
            const double At=D.Dawn+D.Period*T*R.Step/R.Duration;
            const double Sun=Aurum::Evaluate(P.SolarWorlds[P.ActiveWorld],P.StarMassSolar,At,P.Tilts[P.ActiveWorld]).LocalSun|D.Up;
            FHabitatSteps::Encounter(MakeArrayView(&Day,1),Sun);
            for(int I=0;I<Day.Count;I++){
                const auto& A=Day.Life[I];
                if(A.Act==EAct::Dead)continue;
                const int Class=A.Local()?4:Day.Hunter(I)?3:A.Mother>=0?0:A.Ward>=0?1:2;
                Steps[Class][Tercile(A.Soul)].FindOrAdd(int(A.Act))++;
            }
        }
        static const TCHAR* Acts[]={TEXT("Creep"),TEXT("Seize"),TEXT("Carry"),TEXT("Held"),TEXT("Rescue"),TEXT("Hide"),TEXT("Regroup"),
            TEXT("March"),TEXT("Flank"),TEXT("Search"),TEXT("Rise"),TEXT("Follow"),TEXT("Nurse"),TEXT("Graze"),TEXT("Rest"),TEXT("Watch"),
            TEXT("Run"),TEXT("Shield"),TEXT("Stalk"),TEXT("Retreat"),TEXT("Feed"),TEXT("Dead"),TEXT("Charge")};
        for(int C=0;C<5;C++)for(int B=0;B<3;B++){
            if(Steps[C][B].IsEmpty())continue;
            Steps[C][B].ValueSort([](int X,int Y){return X>Y;});
            FString Line;
            int Shown=0;
            for(const auto& Pair:Steps[C][B]){
                if(Shown++>=6)break;
                Line+=FString::Printf(TEXT(" %s=%d"),Pair.Key<UE_ARRAY_COUNT(Acts)?Acts[Pair.Key]:TEXT("?"),Pair.Value);
            }
            UE_LOG(LogTemp,Display,TEXT("FaunaSouls dayActs %s %s animals=%d%s"),Classes[C],B==0?TEXT("cautious"):B==1?TEXT("middle"):TEXT("bold"),
                Members[C][B],*Line);
        }
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls day subjects=%d deaths=%d pursuit=%.1f stands=%d withdrawals=%d hides=%d bolts=%d charges=%d rescues=%d"),
            Day.Count,Day.Deaths,Day.Pursuit,Day.Stands,Day.Withdrawals,Day.Hides,Day.Bolts,Day.Charges,Day.Rescues);
        TestTrue(TEXT("The young's mother is its range mother"),
            Day.Life[FFirstDay::Focus].Mother==FFirstDay::FocusKin&&!Day.Life[FFirstDay::FocusKin].Young);
    }

    // e. The README experiment: remove the wolves and the elk boom then starve.
    {
        constexpr int Span=10;
        TArray<int> Control,Removed;
        auto With=Fresh,Without=Fresh;
        for(auto& C:Without.Tracks)C.Life.RemovePack();
        Control.Add(Count(With,false));Removed.Add(Count(Without,false));
        for(int Y=1;Y<=Span;Y++){
            With.Graze(With.Epoch+With.Year*Y);Without.Graze(Without.Epoch+Without.Year*Y);
            Control.Add(Count(With,false));Removed.Add(Count(Without,false));
        }
        FString Line;
        int Peak=0,PeakYear=0,WithPeak=0;
        for(int Y=0;Y<=Span;Y++){
            Line+=FString::Printf(TEXT(" y%d=%d/%d"),Y,Control[Y],Removed[Y]);
            if(Removed[Y]>Peak){Peak=Removed[Y];PeakYear=Y;}
            WithPeak=FMath::Max(WithPeak,Control[Y]);
        }
        int Crash=Peak;
        for(int Y=PeakYear;Y<=Span;Y++)Crash=FMath::Min(Crash,Removed[Y]);
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls experiment control/removed%s peak=%d@y%d crash=%d"),*Line,Peak,PeakYear,Crash);
        TestTrue(TEXT("Without wolves the elk boom then starve"),Peak>WithPeak&&Peak>Removed[0]&&Crash*2<Peak);
    }

    // f. The door for villagers: who is in reach, take one, who threatens.
    {
        auto Village=*Hold;
        Village.File.Reset();
        const int T=P.Follow;
        const auto& Route=Village.Tracks[T];
        const int Slot=Route.Life.Elk.IndexOfByPredicate([](const FRangeAnimal& A){return A.Alive();});
        if(!TestTrue(TEXT("A living elk to stand beside"),Slot>=0))return false;
        const FVector Place=Route.Member(P,Village.Locate(P,T),Slot).Position;
        constexpr double ReachM=150,DangerM=3000;
        TArray<FRangeContact> Near,Danger;
        Village.Within(P,Place,ReachM,false,Near);
        bool Sorted=true,Inside=true;
        for(int I=0;I<Near.Num();I++){
            Inside&=Near[I].DistanceM<=ReachM&&!Near[I].Wolf;
            if(I)Sorted&=Near[I-1].DistanceM<=Near[I].DistanceM;
        }
        const int Prey=Route.Life.Elk[Slot].Id;
        TestTrue(TEXT("The elk beside a place are within reach of it, nearest first"),
            Near.Num()>0&&Inside&&Sorted&&Near[0].Id==Prey&&Near[0].DistanceM<1.);
        Village.Threats(P,Place,DangerM,Danger);
        bool Hungry=true,Hunters=true;
        for(int I=0;I<Danger.Num();I++){
            const auto& C=Danger[I];
            Hunters&=C.Wolf&&Village.Tracks[C.Track].Life.WillHunt(Village.Tracks[C.Track].Life.Wolves[C.Slot]);
            if(I)Hungry&=Danger[I-1].Hunger>=C.Hunger;
        }
        TestTrue(TEXT("Threats are wolves that would hunt, hungriest first"),Hunters&&Hungry);
        constexpr int Villager=9001;
        const int TakenBefore=Village.Tracks[T].Life.Taken;
        const bool Took=Village.Take(T,false,Prey,Villager);
        const auto& L=Village.Tracks[T].Life;
        const auto& Last=L.Dead.Last();
        TArray<FRangeContact> After;
        Village.Within(P,Place,ReachM,false,After);
        TestTrue(TEXT("An outside hunter takes one elk, recorded with its cause and hunter"),
            Took&&L.Index(false,Prey)==INDEX_NONE&&Last.Id==Prey&&Last.By==Villager&&Last.Cause==ELoss::Taken&&
            L.Taken==TakenBefore+1&&L.Valid()&&Village.Dirty);
        TestTrue(TEXT("The taken elk is gone from reach and cannot be taken twice"),
            !After.ContainsByPredicate([&](const FRangeContact& C){return C.Track==T&&C.Id==Prey;})&&!Village.Take(T,false,Prey,Villager));
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls door near=%d threats=%d took=%d taken=%d cause=%s"),
            Near.Num(),Danger.Num(),Took,L.Taken,LossName(Last.Cause));
    }

    // g. Cost of a souled range year and of the first day.
    {
        constexpr int Span=10,Repeats=5;
        double Best=DBL_MAX;
        int64 AnimalYears=0;
        for(int R=0;R<Repeats;R++){
            auto Timed=Fresh;
            int64 Lived=0;
            const double T0=FPlatformTime::Seconds();
            for(int Y=1;Y<=Span;Y++){Timed.Graze(Timed.Epoch+Timed.Year*Y);Lived+=Count(Timed,false)+Count(Timed,true);}
            Best=FMath::Min(Best,FPlatformTime::Seconds()-T0);
            AnimalYears=Lived;
        }
        double DayS=DBL_MAX;
        for(int R=0;R<Repeats;R++){
            P.SeekFirstDay(0);
            const double T0=FPlatformTime::Seconds();
            P.SeekFirstDay(NurseryLaw.Duration);
            DayS=FMath::Min(DayS,FPlatformTime::Seconds()-T0);
        }
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls cost bestOf5 ranges=%d msPerRangeYear=%.4f usPerAnimalYear=%.3f firstDayMs=%.2f subjects=%d"),
            Fresh.Tracks.Num(),Best*1000./(Span*Fresh.Tracks.Num()),Best*1.e6/FMath::Max<int64>(1,AnimalYears),DayS*1000.,P.DayWatch->Now.Count);
        TestTrue(TEXT("Costs are measured"),FMath::IsFinite(Best)&&Best>0&&DayS>0);
    }

    // g2. Choose's short path picks exactly what the contract's Evaluate picks.
    {
        FRandomStream Dice(0x63686f73);
        const EFaunaAct Pool[]={EFaunaAct::Flee,EFaunaAct::Leave,EFaunaAct::Guard,EFaunaAct::Charge,EFaunaAct::Hide,EFaunaAct::Bolt,
            EFaunaAct::Hunt,EFaunaAct::Rest,EFaunaAct::Press,EFaunaAct::Withdraw,EFaunaAct::Stay,EFaunaAct::Disperse};
        const int PoolN=UE_ARRAY_COUNT(Pool);
        int Cases=0,Same=0;
        for(int T=0;T<20000;T++){
            FSoul S;
            for(int A=0;A<SoulAxes;A++)S.Q[A]=int16(Dice.RandRange(-1000,1000));
            TArray<FFaunaOffer,TInlineAllocator<4>> Offers;
            const int N=Dice.RandRange(2,4);
            int First=Dice.RandRange(0,PoolN-1);
            for(int K=0;K<N;K++)Offers.Add({Pool[(First+K*5)%PoolN],Dice.RandRange(0,1000)});
            if(T%7==0)Offers[1].Worth=Offers[0].Worth; // ties
            const EFaunaAct Held=Dice.FRand()<.4f?Offers[Dice.RandRange(0,N-1)].Act:EFaunaAct::Count;
            TArray<FSoulChoice,TInlineAllocator<4>> Choices;
            for(const auto& O:Offers)Choices.Add({Souls.Option[int(O.Act)],O.Worth});
            const auto V=Souls.Policy.Evaluate(S,Choices,Held==EFaunaAct::Count?INDEX_NONE:Souls.Option[int(Held)]);
            EFaunaAct Want=Offers[0].Act;
            if(V.HasPick)for(const auto& O:Offers)if(Souls.Option[int(O.Act)]==V.Pick.Option)Want=O.Act;
            ++Cases;Same+=Souls.Choose(S,Offers,Held)==Want;
        }
        UE_LOG(LogTemp,Display,TEXT("FaunaSouls g2 choose cases=%d same_as_evaluate=%d"),Cases,Same);
        TestEqual(TEXT("Choose picks exactly what Evaluate picks"),Same,Cases);
    }
    // i. Bad data fails with file, row and field.
    {
        FString Text,Contract,Axes,Error;
        const bool Read=FFileHelper::LoadFileToString(Text,*(FPaths::ProjectContentDir()/TEXT("Seed/Souls/fauna-souls.json")))&&
            FSoulPolicy::ReadText(TEXT("soul-policy-v1.json"),Contract,Error)&&FSoulPolicy::ReadText(TEXT("axes.json"),Axes,Error);
        if(!TestTrue(TEXT("Read the animal souls file"),Read))return false;
        struct FCase{const TCHAR* From;const TCHAR* To;const TCHAR* Expect;};
        const FCase Cases[]={
            {TEXT("\"act\": \"hide\""),TEXT("\"act\": \"hid\""),TEXT("fauna-souls.json: options[4] (elk-hide): act: unknown act hid")},
            {TEXT("\"soulQ\": { \"bold\": -150"),TEXT("\"soulQ\": { \"boldd\": -150"),TEXT("fauna-souls.json: kinds[0] (elk): soulQ.boldd: unknown axis")},
            {TEXT("\"founderSpreadQ\": 1000, \"inheritSpreadQ\": 700 },\n    { \"id\": \"wolf\""),TEXT("\"founderSpreadQ\": 1000, \"inheritSpreadQ\": 7000 },\n    { \"id\": \"wolf\""),TEXT("fauna-souls.json: kinds[0] (elk): inheritSpreadQ:")},
            {TEXT("\"id\": \"elk-flee\", \"worthQ\": 500"),TEXT("\"id\": \"elk-flee\", \"worthQ\": 1500"),TEXT("fauna-souls.json: situations[0] (elk-alarm) options[0]: worthQ:")},
            {TEXT("\"id\": \"wolf-stay\", \"worthQ\": 500"),TEXT("\"id\": \"wolf-stay\", \"worthQ\": 1500"),TEXT("fauna-souls.json: situations[3] (wolf-trail) options[0]: worthQ:")},
        };
        for(const auto& Case:Cases){
            FString Broken=Text;
            const int Changed=Broken.ReplaceInline(Case.From,Case.To,ESearchCase::CaseSensitive);
            FFaunaSouls Bad;
            FString Why;
            const bool Policy=Bad.Policy.Load(Contract,Axes,Why);
            const bool Refused=Policy&&!Bad.Parse(Broken,Why);
            UE_LOG(LogTemp,Display,TEXT("FaunaSouls badData changed=%d refused=%d error=%s"),Changed,Refused,*Why);
            TestTrue(FString::Printf(TEXT("Bad data names file, row and field: %s"),Case.Expect),Changed==1&&Refused&&Why.StartsWith(Case.Expect));
        }
        FFaunaSouls Good;
        FString Why;
        TestTrue(TEXT("The shipped file parses"),Good.Policy.Load(Contract,Axes,Why)&&Good.Parse(Text,Why)&&Good.Ready);
    }
    return !HasAnyErrors();
}
#endif
