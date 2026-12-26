#include <bit>
#include "Folk.h"
#include "Genesis.h"
#include "HAL/FileManager.h"

// Folk on the live clock. Same pattern as the elk ranges (RangeLife.cpp): one map per
// world keyed by seed, world, geological age and star; it only moves forward with
// SystemDays, a frame advances a bounded number of local days, and a damaged or
// incompatible file is protected, never overwritten.
void AGenesis::SettleFolk()
{
    using namespace Biosphere;
    // Not during time-lapse views, which move the sky away from the live date.
    if(!LiveRanges||ActiveWorld<0||InSystem||Inspect>=0||Comparing||Forming||DayWatch||Gardening||Twilight)return;
    auto& Map=Peoples.FindOrAdd(ActiveWorld);
    if(Map&&Map->Seed==Seed&&Map->Myr==AgeMyr&&Map->Star==Luminosity){if(Folk!=Map){Folk=Map;FolkLiving=Map->Living();}return;}
    if(Map&&!Map->Villages.IsEmpty()&&!Map->File.IsEmpty()&&!Map->Protected&&(Map->WriteFailed=!Map->Save()))
        UE_LOG(LogTemp,Warning,TEXT("Could not save %s"),*Map->File);
    Map=MakeShared<FFolkMap>();
    Folk=Map;
    auto& M=*Map;
    // Offline captures and automation use the same rules with isolated state.
    if(!Director)M.File=FPaths::ProjectSavedDir()/TEXT("SaveGames")/
        FString::Printf(TEXT("Folk_%d_%d_%016llx_%016llx.bin"),Seed,ActiveWorld,std::bit_cast<uint64>(AgeMyr),std::bit_cast<uint64>(Luminosity));
    if(!M.File.IsEmpty()&&IFileManager::Get().FileExists(*M.File)){
        const FString File=M.File;
        if(M.Restore()&&M.Seed==Seed&&M.World==ActiveWorld&&M.Myr==AgeMyr&&M.Star==Luminosity){
            UE_LOG(LogTemp,Display,TEXT("Folk restored %s day=%d living=%d"),*File,M.Day,M.Living());
            FolkLiving=M.Living();
            if(M.Through()>SystemDays){SystemDays=M.Through();AdvanceSystem(0);}
            return;
        }
        // A record of an older make steps aside under its own name, so the new people can be kept; a damaged one is never touched.
        const FString Aside=FFolkMap::SetAside(File);
        M=FFolkMap{};M.File=File;M.Protected=M.WriteFailed=Aside.IsEmpty();
        UE_LOG(LogTemp,Warning,TEXT("Incompatible folk record preserved %s"),Aside.IsEmpty()?*File:*Aside);
    }
    const int Sites=M.Found(*this,FolkVillages,FolkMembers,0,nullptr,FFolkRules::Shared().Gods.PerLand);
    M.Seed=Seed;M.World=ActiveWorld;M.Myr=AgeMyr;M.Star=Luminosity;FolkLiving=M.Living();
    UE_LOG(LogTemp,Display,TEXT("Folk founded world=%d sites=%d villages=%d living=%d day=%.2f"),ActiveWorld,Sites,M.Villages.Num(),M.Living(),SystemDays);
    if(!M.Villages.IsEmpty()&&!M.File.IsEmpty()&&!M.Protected&&(M.WriteFailed=!M.Save()))
        UE_LOG(LogTemp,Warning,TEXT("Could not save %s"),*M.File);
}
void AGenesis::AdvanceFolk(double Day)
{
    using namespace Biosphere;
    if(!LiveRanges||!FMath::IsFinite(Day))return;
    for(const auto& Entry:Peoples){
        if(!Entry.Value||Entry.Value->Villages.IsEmpty()||Entry.Value->LocalDay<=0)continue;
        auto& M=*Entry.Value;
        // Forward only: moving the sky back does not undo lives. A huge jump keeps its backlog.
        const double Target=FMath::Clamp(FMath::FloorToDouble((Day-M.Epoch)/M.LocalDay+1.e-9),0.,double(MAX_int32/2));
        const int Goal=int(Target);
        if(Goal<=M.Day)continue;
        const int Step=FMath::Min(Goal,M.Day+FolkLaw.DaysPerFrame);
        M.Advance(Step);
        if(Entry.Value==Folk)FolkLiving=M.Living();
        // Save once caught up, not on every frame of a catch-up.
        if(Step==Goal&&!M.File.IsEmpty()&&!M.Protected&&(M.WriteFailed=!M.Save()))
            UE_LOG(LogTemp,Warning,TEXT("Could not save %s"),*M.File);
    }
}
void AGenesis::SaveFolk()
{
    for(const auto& Entry:Peoples){
        if(!Entry.Value)continue;
        auto& M=*Entry.Value;
        if(M.Villages.IsEmpty()||M.File.IsEmpty()||M.Protected)continue;
        M.WriteFailed=!M.Save();
        if(M.WriteFailed)UE_LOG(LogTemp,Warning,TEXT("Could not save %s"),*M.File);
    }
}
bool AGenesis::GiveVillage(int Act)
{
    // The live god act: the same FFolkMap::Give a thrown asteroid will call. The change saves at once.
    if(!Folk||!Folk->Give(FolkVisit,Act))return false;
    auto& M=*Folk;
    if(!M.File.IsEmpty()&&!M.Protected&&(M.WriteFailed=!M.Save()))UE_LOG(LogTemp,Warning,TEXT("Could not save %s"),*M.File);
    const auto& Row=Biosphere::FFolkRules::Shared().Acts[Act];
    UE_LOG(LogTemp,Display,TEXT("Folk act %s village=%d day=%d amount=%.1f %s"),*Row.Id,FolkVisit,M.Day,Row.Amount,*Row.Unit);
    return true;
}