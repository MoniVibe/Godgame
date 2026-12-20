#pragma once
#include "FirstDay.h"
#include "Botany.h"

namespace Biosphere
{
// Local years for the watched pair. Subsequent steps are breeding generations.
// Effort and food are expressed in the same units as the crossing.
struct FPackRules
{
    int StartAge=2,LastAge=VitalLaw.AdultYears,Generations=5000;
    int FirstLitterMin=2,FirstLitterMax=5,Encounters=5,FastStep=250;
    float MinimumFood=.24f,Upkeep=.36f,Senescence=.055f,Accident=.025f;
    float VitalFloor=.28f,HuntYield=.89f,RegionalPrey=.38f;
    float PracticeCost=.24f,RestSeconds=2.4f,Selection=5.f,Specialism=2.7f;
    float Diversity=.25f,Feedback=.032f,Hazard=.18f;
    float AgeSeconds=1.15f,EpochSeconds=19.f,FirstYears=2,Juvenile=.38f;
    double BackM=6.5,HighM=2.9,AimM=.95,SpacingM=1.18,OffsetM=1.15;
    double FamilyLiftM=1.36,RearM=1.14,FrontM=.82,AdultLane=1.26,PupLane=2.14;
    float SilverStart=.54f,SilverShare=.78f,CrestSpread=.21f;
    int GraphBins=128;
};
inline constexpr FPackRules DenLaw{};
struct FFounder
{
    FAnimalFocus Mind;
    float Food=0,Walk=0,Blood=0,Bleed=0,Meals=0;
    FSoul Soul; // the wolf's stored soul, copied from the day
    int Slot=-1;
};
struct FFamilySeed
{
    uint32 Route=0;
    int World=-1,Seed=0,Variant=0,Tick=0;
    double Date=0;
    float Rain=0,Heat=0,Cover=0,Game=0;
    FVector Ground=FVector::ZeroVector,Forward=FVector::ZeroVector;
    FFounder Pair[2];
};
struct FSeason
{
    FFounder Pair[2];
    bool Alive(int Id) const{return Pair[Id].Blood>0;}
};
// Both indices refer to the previous cohort. Only the active cohort needs
// full precision for reproduction. Historic entries are display data.
struct FKinPrint
{
    uint8 A=255,B=255,Form[5]{},Skill[FAnimalFocus::Channels]{};
    int8 Talent[FAnimalFocus::Channels]{};
    bool Family=false;
    Botany::FAnatomy Body() const;
    int Best() const;
};
struct FKinYear
{
    TArray<FKinPrint> Pack;
    int Relatives=0,Featured=-1;
    int Specialists[FAnimalFocus::Channels]{};
};
struct FPackHistory
{
    FFamilySeed Root;
    TArray<FSeason> Years;
    TArray<FKinYear> History;
    Botany::FPopulation Range;
    TArray<FAnimalFocus> Minds;
    int Born=-1,Litter=0,Death=-1,Lost=-1;
    int Generation=0,Selected=0,Year=0;
    float Time=0;
    bool Paused=false,Durable=false,WriteFailed=false;
    FString Path;
    void Found(const AGenesis& P);
    void Start();
    void Advance(int Target);
    void Record(TConstArrayView<FIntPoint> Parents);
    void Seek(float Seconds);
    void Action(FKey Key);
    void Select(int Epoch,int Slot=-1);
    float EndTime() const{return Years.Num()*DenLaw.AgeSeconds+DenLaw.EpochSeconds;}
    float EpochTime(int Epoch) const;
    int Id(int Epoch,int Slot) const{return Epoch*Range.Stock.Corridor.Members+Slot+1;}
    int OnStage(int Index) const;
    int Models() const;
    float Size(int Index) const;
    FTraveller Pose(const AGenesis& P,int Index) const;
    TArray<uint8> Encode() const;
    bool Decode(const TArray<uint8>& Bytes,int World,int Seed);
    bool Save(const FString& File) const;
    bool Load(const FString& File,int World,int Seed);
};
}
