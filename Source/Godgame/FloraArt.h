#pragma once
#include "CoreMinimal.h"

namespace Planet::FloraArt
{
// Mesh attributes shared with Cosmos. V stores exposure from root to tip.
inline constexpr double CrownUV=2.25,HerbUV=2.35,BloomUV=2.42;
inline constexpr double GoldenAngle=2.39996322972865;

// Visual variation only. The habitat's food, tree density, leaf pigment and
// climate still select which plants exist at a site and where they take root.
struct FWoodland
{
    double TreeMinM=4.2,TreeVariationM=10.5;
    double TrunkRadiusFraction=.052;
    double MinWidthFraction=.207,WidthVariation=.117;
    double AutumnChance=.13,BroadleafChance=.41;
    int FirWhorls=4,FirBoughs=6,LeafClusters=8;
    FColor Heartwood={53,24,20},SunlitBark={102,53,28};
    FColor Fir={4,39,31},Spruce={9,88,55};
    FColor Maple={208,45,8},Amber={250,143,19};
    FColor NewLeaf={123,187,33};
};
struct FMeadow
{
    double PatchM=5.4,PatchDetailM=1.85;
    double ClearingInnerFraction=.29,ClearingOuterFraction=.68;
    double MossThreshold=.74,PatchOcclusion=.24,ShadeFadeM=66.;
    float ShootMinM=.15f,ShootMaxM=.58f;
    double FlowerChance=.18,FernChance=.16;
    double BloomCover=.62,BloomChance=.29,UnderstoryPitchM=1.05;
    int MinBlades=5,ExtraBlades=5,FernFronds=4;
    FColor Straw={235,207,128};
    FColor Dusk={153,34,228},Coral={251,51,52},Sun={255,153,11};
    FColor Pollen={255,204,43},Cream={244,242,167};
    FColor DarkRock={49,44,54},LightRock={124,103,83},Moss={53,80,24};
    FColor Soil={19,20,13},Plum={51,11,64},Berry={234,35,33},Wheat={248,156,33};
};
inline const FWoodland Wood{};
inline const FMeadow Meadow{};
}
