#pragma once
#include "RiverMemory.h"

namespace Biosphere
{
// Breeding seasons on a fixed survey. Temperatures in C, distances in km,
// reserves in units of one generation's maintenance ration.
struct FWinterLaw
{
    int Generations=3000,CoolingGenerations=48,Stops=17;
    double TourSeconds=30,DropC=32,WinterSwingC=10,MoveKm=185;
    double Mutation=.045,TravelCost=.055,MinBreeders=2;
    double ColdFloorC=-32,HeatCeilingC=43,CoatBufferC=25;
    double PlantFloorC=-16,PlantPeakC=12,FreezeC=-7,ThawC=4;
    double Reserve=.42,Replenish=.45,FoodNeed=.44,WaterNeed=.24;
    double ThermalLoad=.18,ColdShock=.055,HeatShock=.07,WaterLoss=1.3;
    double RainGain=1.55,SnowWater=.44,SubmergedM=.8,WaterRisk=.8;
    double GrazerGrowth=.68,HunterGrowth=.52,Predation=.12,PreyShare=.52;
    double MovePenalty=.09,WinterBrowse=.10,CoatPuff=.16;
    double Leave=.16,Map=.34,Return=.69,Land=.85;
};
inline constexpr FWinterLaw WinterLaw{};
double ThermalCost(double Coat,double Cold,double Warm);
struct FWinterExposure
{
    double Food,Water,Cold,Hot,Drowning;
    double Loss()const{return Food+Water+Cold+Hot+Drowning;}
};
struct FWinterSite
{
    double Temperature=0,Rain=0,Depth=0,Shelter=0;
    double Forage(double C)const;
    FWinterExposure Exposure(double C,double Coat,double Food,double Reserve)const;
};
struct FWinterFrame
{
    double Distance=0,Temperature=0,TravelKm=0;
    int Elk=0,Wolves=0;
    float Fur=0,Ruff=0;
    float Hunger=0,Thirst=0,Cold=0,Heat=0,Flood=0;
};
struct FWinter
{
    TArray<FWinterFrame> History;
    TArray<FWinterFrame> Totals;
    int Routes=0,Generation=0,Direction=1,PaintBand=0;
    double Phase=0,OffsetC=0,WalkM=0;
    bool Paused=false,Pack=false;
    FVector OriginalLight;
    TSharedPtr<FRiverMemory> River;
    static double Cooling(int Generation,double DropC);
    void Build(const AGenesis& World,double DropC,bool Thaw=false);
    const FWinterFrame& At(int Index)const{return History[Generation*Routes+Index];}
    void Seek(AGenesis& World,double Cursor);
    static bool Start(AGenesis& World,bool Thaw=false);
    static void Stop(AGenesis& World);
};
}
