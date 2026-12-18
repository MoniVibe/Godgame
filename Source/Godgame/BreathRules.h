#pragma once

namespace Primordial
{
// Fractions of a shared dry atmosphere. The remaining gas is inert nitrogen.
// Rock and nutrients are normalized stocks in the sampled ocean.
struct FReservoir
{
    double Oxygen,Carbon,Methane,Rock,Nutrients;
    double Nitrogen() const{return 1.-Oxygen-Carbon-Methane;}
    bool Valid() const{
        return Oxygen>=0&&Carbon>=0&&Methane>=0&&Nitrogen()>=0&&
            Rock>=0&&Rock<=1&&Nutrients>=0&&Nutrients<=1;
    }
};
struct FExperiment { const TCHAR* Name; FReservoir Initial; };
inline constexpr FExperiment Skies[]={
    {TEXT("Unaltered"),       {.115,.042,.009,.22,.42}},
    {TEXT("Volcanic"),       {.012,.125,.087,.96,.23}},
    {TEXT("Oxygen rich"),    {.335,.022,.002,.09,.94}}
};
struct FBreathRules
{
    int Samples=1000,Jump=50;
    double DurationSeconds=36.,TurnDegrees=135.;
    // Exchange per million years. A game-scale reservoir model.
    double OxygenYield=.00042,BreathDraw=.00016,Weathering=.00067,Oxidation=.009;
    double Outgas=.000085,Release=.000045,Burial=.00012,Recycle=.000058;
    double NutrientGain=.00021,BloomCost=.00032,MaxOxygen=.45,MaxCarbon=.24,MaxMethane=.16;
    double CarbonHeatC=48.,MethaneHeatC=81.,WarmLossPerC=.009;
    // Ecological response and the cost of maintaining larger bodies.
    double OxygenDemand=.21,BaseSupply=.32,FullSupply=1.45;
    double GreenFeed=1.9,ReefFeed=1.45,RockFood=2.6,LightCarbon=8.,Haze=6.;
    double PigmentBenefit=.56,ShellBenefit=.73,HuntBenefit=.57;
    double MinimumSize=.63,MaximumSize=1.72,SizeResponse=.009,IdleSize=.65;
    double SizeDemand=.00065,MealMemory=.98,FullMeal=.0032;
};
inline constexpr FBreathRules BreathRules{};
struct FExchange
{
    FReservoir Gas=Skies[0].Initial;
    double Supply=1,Algae=1,Swimmers=1,Light=1,Heat=0,Oxidized=0;
    FVector Trace=FVector::ZeroVector,Forage=FVector::OneVector;
    FVector PlantMix() const;
    void Balance(double Air,double Water,double Temp,double LightDiet,double Grazing,double Predation);
};
}
