#pragma once

#include "FirstTide.h"

namespace Primordial
{
// Both projections use the same resting spine, cross sections and pigments.
// Insertion opens at its parent's socket. Fusion closes at the surviving
// neighbour. Both projections use the larger of the two socket grids.
struct FGrowingSkin : FBodyPlan
{
    double Axis[FBodyRules::MaxSegments]{};
    double TailSpan[4]{},Fan[4]{};
    explicit FGrowingSkin(const FPhenotype& A);
};
FLinearColor BodyColor(const FPhenotype& A,const FGrowingSkin& G);
FLinearColor BodyAccent(const FPhenotype& A,const FGrowingSkin& G);
FLinearColor FoodColor(FVector Mix,FLinearColor Base);
inline double TrunkRadius(const FGrowingSkin& G,int I)
{
    const double U=G.Axis[I],Arch=FMath::Sin(UE_DOUBLE_PI*.5*U);
    return (18+Arch*33+U*9+(U-.5)*31*(G.Taper-.5))*G.Girth*G.Spine[I].Radius;
}
inline double TrunkX(const FGrowingSkin& G,int I)
{
    return (G.Axis[I]-.5)*228*G.Length;
}
}
