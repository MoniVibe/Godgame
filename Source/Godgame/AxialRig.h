#pragma once
#include "BodyPlan.h"

namespace Biosphere
{
// Dimensionless relative to the original pelagic founder. One shared rig per
// lineage, never one skeleton or physics component per animal.
struct FAxialRig
{
    double Length=1,Beam=1,Flex=.5,Fin=1,Drive=1,Steer=1,Cost=1,Eye=1;
    int Rings=6;
    static FAxialRig Express(const Primordial::FBodyPlan& G);
    static FAxialRig Blend(const FAxialRig& A,const FAxialRig& B,double T);
};
struct FWatercourse
{
    const TCHAR* Route;
    double StraightM,Turns,GapWidths,ReachM,Light;
};
inline constexpr FWatercourse Courses[]={
    {TEXT("ocean"),90,1,8,0,1},
    {TEXT("reef"),8,12,1.9,.1,.78},
    {TEXT("river"),12,5,.75,1.85,.015}
};
struct FAxialLaw
{
    int Generations=96,PortraitS=7;
    double Metabolic=.31,Collision=4.,MissedFood=6.,Vision=.55;
    double WaveRadPerM=2.65,IdleRadS=2.65,TurnRad=1.12,FinBeat=.14;
};
inline constexpr FAxialLaw AxialLaw{};
Primordial::FBodyPlan PelagicAncestor();
TArray<FAxialRig> Descend(const FWatercourse& Water,int Seed,bool Report);
}
