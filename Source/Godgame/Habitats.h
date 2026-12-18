#pragma once
#include "Matter.h"

namespace Biosphere
{
enum class EZone : uint8
{
    Barren, Ice, Steam, Ocean, Lake, River, Coast, Steppe, Woodland, Alpine, Delta,
    Ash, Caldera, Lava, Ejecta, CraterGarden, CraterLake, Count
};

// Authored catalogue. Rates are probabilities per small-detail placement site.
// Animal sizes are in metres. A zero rate means that population is absent.
struct FHabitat
{
    EZone Id;
    const TCHAR* Name;
    const Matter::FSubstance& Mineral;
    const Matter::FSubstance* Food;
    const TCHAR* Animal;
    FColor Ore,Leaves,Fur;
    float Trees,ForageRate,HareRate,HareLengthM;
    const Matter::FSubstance& Loose=Matter::Stone;
};
inline const FHabitat Table[]={
    {EZone::Barren,TEXT("Barrens"),Matter::Iron,nullptr,nullptr,{191,66,29},{},{},0,0,0,0},
    {EZone::Ice,TEXT("Ice fields"),Matter::Quartz,nullptr,nullptr,{122,211,255},{},{},0,0,0,0},
    {EZone::Steam,TEXT("Steam vents"),Matter::Sulfur,nullptr,nullptr,{243,185,19},{},{},0,0,0,0},
    {EZone::Ocean,TEXT("Ocean"),Matter::Salt,nullptr,nullptr,{200,223,237},{},{},0,0,0,0},
    {EZone::Lake,TEXT("Lake"),Matter::Clay,nullptr,nullptr,{166,72,35},{},{},0,0,0,0},
    {EZone::River,TEXT("River"),Matter::GoldSand,nullptr,nullptr,{250,167,29},{},{},0,0,0,0},
    {EZone::Coast,TEXT("Coast"),Matter::Salt,&Matter::SeaBerries,TEXT("Dune hare"),{230,216,185},{42,123,72},{202,146,74},.28f,.047f,.004f,.68f},
    {EZone::Steppe,TEXT("Steppe"),Matter::Copper,&Matter::Grain,TEXT("Grass hare"),{18,173,129},{131,139,29},{193,98,32},.24f,.064f,.009f,.8f},
    {EZone::Woodland,TEXT("Woodland"),Matter::Iron,&Matter::Bramble,TEXT("Wood hare"),{190,68,29},{12,96,38},{168,75,24},1,.024f,.005f,.79f},
    {EZone::Alpine,TEXT("Highlands"),Matter::Quartz,&Matter::Cloud,TEXT("Snow hare"),{147,199,249},{57,95,70},{223,229,244},.14f,.032f,.006f,.71f},
    {EZone::Delta,TEXT("Delta"),Matter::GoldSand,&Matter::Rice,TEXT("Reed hare"),{248,181,31},{74,155,21},{133,76,40},.22f,.092f,.013f,.84f,Matter::Clay},
    {EZone::Ash,TEXT("Ash meadow"),Matter::Obsidian,&Matter::Cinder,TEXT("Ash hare"),{96,39,164},{59,64,42},{66,49,56},.16f,.046f,.005f,.72f},
    {EZone::Caldera,TEXT("Caldera"),Matter::Sulfur,nullptr,nullptr,{252,181,13},{},{},0,0,0,0},
    {EZone::Lava,TEXT("Lava fields"),Matter::Obsidian,nullptr,nullptr,{69,21,105},{},{},0,0,0,0},
    {EZone::Ejecta,TEXT("Impact rim"),Matter::NickelIron,nullptr,nullptr,{66,137,164},{},{},0,0,0,0},
    {EZone::CraterGarden,TEXT("Crater grove"),Matter::NickelIron,&Matter::Star,TEXT("Silver hare"),{78,161,172},{37,94,68},{116,157,181},.52f,.081f,.01f,.77f},
    {EZone::CraterLake,TEXT("Crater lake"),Matter::NickelIron,nullptr,nullptr,{66,137,164},{},{},0,0,0,0}
};
static_assert(UE_ARRAY_COUNT(Table)==int(EZone::Count));
inline const FHabitat& Rule(EZone Zone){return Table[int(Zone)];}
inline constexpr float MinRain=.14f,TreeRain=.5f,MaxIce=.52f,FreshScar=.40f,WeatheredScar=.07f;
inline constexpr double MinGrowingC=-8,MaxGrowingC=43,MinVentActivity=.12;
inline constexpr double VeinMin=.29,VeinRich=.74,OutcropRate=.0055;
// Survey ranking favours a rich, sunlit patch with other gatherable goods nearby.
inline constexpr double ExposureWeight=2.,MixedSiteBonus=.8;
bool Validate(FString& Error);
}
