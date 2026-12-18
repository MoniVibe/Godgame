#pragma once
#include "FirstTide.h"
#include "Habitats.h"

namespace Primordial
{
// These steps compress a succession of local populations, not global climate epochs.
struct FTransplantRules
{
    static constexpr int Sites=3,Columns=17,Rows=7,Area=Columns*Rows;
    int Steps=480,CensusEvery=8,SkipSteps=40,YearsPerStep=10000;
    double DurationS=32.,FounderHoldS=2.,FinalHoldS=4.;
    // Resource and yield fractions. Survey ranking favours exposed veins and viable wet margins.
    double Background=.14,Outcrop=.46,Substrate=.4,LeafTrace=2.8,ColdWeight=.38;
    double RootMoisture=.43,SoilWeight=.35,Regrowth=.13,Use=.058,HerbivoreTransfer=.62;
    double MineralWeight=.58,Canopy=.35,Specialization=3.8,FoodFloor=.15;
    double SplitDistance=.155,Scarcity=.24;
    double BirthEnergy=.25,MutationChance=.38,Loss=.045,Encroach=.28,Disperse=.72,Selection=3.4;
};
inline constexpr FTransplantRules TraceLaw{};
struct FAtlasRules
{
    static constexpr int Side=10,Sites=Side*Side,Width=5,Height=3;
    int BatchSites=8,PortraitInterval=12; // Sites per worker task, simulation steps per thumbnail refresh
    int Steps=1000,YearsPerStep=100000,ArchiveEvery=100;
    double DurationS=24.,TourS=14.,WaterShade=.62;
};
inline constexpr FAtlasRules GenomeLaw{};
// Fixed experimental gradients. Food stocks, hardness and irradiance are fractions.
struct FStratum
{
    const TCHAR* Name;
    double Sun,Flow,Surface,Buried,Hardness;
};
inline constexpr FStratum Sediments[]={
    {TEXT("Sunlit reef"),1.,.94,1.,.05,.91},
    {TEXT("Twilight shelf"),.08,.43,.68,.38,.56},
    {TEXT("Flooded cave"),0.,.08,.46,.89,.34}
};
struct FSedimentRules
{
    double Recharge=.035,Extraction=.12,Harvest=.58,ToolCost=.29,VisionCost=.41,Discovery=.15;
    double ContactGain=.48,EyeGain=1.35,ToolGain=1.45;
};
inline constexpr FSedimentRules SedimentLaw{};
static_assert(UE_ARRAY_COUNT(Sediments)==TraceLaw.Sites && SedimentLaw.Recharge>0 && SedimentLaw.Extraction<=1.);
struct FFossil
{
    int Parent=-1,Era=0,Patch=-1;
    FPhenotype Animal;
};
struct FColonySite
{
    FSlide Line;
    int Family=-1,Last=-1;
    FVector Origin=FVector::ZeroVector;
    double Cover=0;
};
struct FBiomePlot
{
    const Biosphere::FHabitat* Biome=nullptr;
    int Index=-1;
    double Rain=0,Heat=0,Sun=0,Soil=0;
    FVector Ground=FVector::ZeroVector,Leaf=FVector::ZeroVector;
    const Biosphere::Matter::FSubstance* Crop=nullptr;
    int Columns=TraceLaw.Columns,Rows=TraceLaw.Rows;
    double Light=0,Current=0;
    const FStratum* Layer=nullptr;
    TArray<double> Stores; // Only allocated for surveyed sediment.
    double Harvested=0;
    TArray<FColonySite> Beds;
    int BlindCount() const;
    int DiggerCount() const;
    TArray<FFossil> Fossils;
    void Archive(int Era);
    int FindTip() const;
    FRandomStream Spread;
    int Focus=0,Count=0,Births=0,Losses=0,Mutations=0,NextFamily=1;
    int Families=0,Largest=0,Leader=0,Remodelled=0;
    double MeanCover=0;
    void Reset(const FSlide& Ancestor,const Biosphere::Matter::FSubstance& Food,int Seed);
    void Step(int Tick);
    void Census();
    double Success(int Cell) const;
};
struct FTransplant
{
    TArray<FBiomePlot> Plots;
    mutable TSharedPtr<struct FPortraitCache> Portraits;
    bool Atlas=false;
    int Site=0,Node=-1;
    int Steps() const{return Atlas?GenomeLaw.Steps:TraceLaw.Steps;}
    int PumpSite() const;
    bool Divide();
    void Browse(FKey Key);
    void DrawAtlas(Illumination::FSheet& UI,bool Clean,bool ReducedMotion) const;
    FSlide Ancestor;
    int Seed=0,Tick=0;
    double Seconds=0;
    bool Paused=false,Swap=false;
    bool Start(const Botany::FForest& Garden,const FPond& Pond,double Depth,bool Scatter=false);
    void Reset();
    void Seek(double Time);
    void Report() const;
    void Draw(Illumination::FSheet& UI,bool Clean,bool ReducedMotion) const;
};
}
