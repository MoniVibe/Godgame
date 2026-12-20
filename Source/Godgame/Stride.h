#pragma once
#include "AnimalFocus.h"
#include "Diet.h"

namespace Biosphere
{
struct FStrideLaw
{
    double AccelerationMps2=10.,BrakeMps2=16.,TurnRadiansPerS=8.;
    double EmptyRecovery=.42; // fraction of normal wind and sleep recovery
    double DemandIntervalsPerFood=2.; // diet demand per food unit metabolised
};
inline constexpr FStrideLaw StrideLaw{};

// Return food units for the existing focus battery. Surplus calories cannot
// substitute for a missing nutrient once the battery's fuel demand is met.
inline double StrideFuel(double Food,const FDiet& Gut)
{
    const double Deficit=FMath::Max(0.,1.-DietLaw.Weakest(Gut)/DietLaw.Low);
    return FMath::Clamp(Food,0.,double(FocusLaw.FullFuel))*(1.-DietLaw.Shortfall*Deficit);
}
inline FVector2D StrideHeading(FVector2D Facing,FVector2D Desired,double MaxTurn)
{
    if(Facing.IsNearlyZero())return Desired;
    if(Desired.IsNearlyZero())return Facing;
    const double Turn=FMath::Atan2(Facing^Desired,Facing|Desired);
    return FMath::Abs(Turn)<=MaxTurn?Desired:Facing.GetRotated(FMath::RadiansToDegrees(FMath::Clamp(Turn,-MaxTurn,MaxTurn)));
}
inline FVector2D StrideVelocity(FVector2D Facing,double LastMps,FVector2D DesiredDirection,
    double TargetMps,double Dt,double TurnRadiansPerS=StrideLaw.TurnRadiansPerS)
{
    const auto Heading=StrideHeading(Facing,DesiredDirection,TurnRadiansPerS*Dt);
    const double Along=TargetMps*FMath::Max(0.,Heading|DesiredDirection);
    const double Change=FMath::Clamp(Along-LastMps,-StrideLaw.BrakeMps2*Dt,StrideLaw.AccelerationMps2*Dt);
    return Heading*(LastMps+Change);
}
}
