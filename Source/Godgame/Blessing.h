#pragma once

#include "CoreMinimal.h"

namespace Biosphere { struct FPlot; }

// The same local clock drives the gesture, its cast history and the moving
// flower front. Ecological effects join the existing plot's fixed-step history.
namespace Grace
{
struct FPlan
{
    double ReachM=175.,ViewHeightM=6.6,ViewPitchDeg=54.,ReframeAboveM=210.;
    double ChargeSeconds=1.25,WaveSeconds=1.54,BloomSeconds=12.,PetalSeconds=.65;
    double MinRadiusM=2.45,MaxRadiusM=7.8,HerbRecharge=.87;
    double PalmSpan=0.063,CursorDepthM=.87,SparkSeconds=2.65;
    int CastLimit=18,ShootLimit=102,DisplayLimit=5,Fireflies=48;
};
inline constexpr FPlan Rules{};

struct FSprout
{
    FVector Base,Direction;
    double Reach,HeightM;
    FColor Leaves,Petals;
};
struct FImpulse
{
    FVector Origin=FVector::ZeroVector;
    TWeakPtr<Biosphere::FPlot> LocalPlot;
    int HydrateTick=-1;
    double Start=0.,Power=0.,RadiusM=0.;
    bool Water=false;
    TArray<FSprout> Shoots;
};
struct FTouch
{
    TArray<FImpulse> Casts;
    FVector Target=FVector::ZeroVector;
    double Seconds=0.,Charge=0.;
    int Flowers=0;
    bool Valid=false,Water=false,Fertile=false,Held=false;
};
void Irrigate(Biosphere::FPlot& Plot,const FTouch& Touch);
}
