#pragma once

#include "CoreMinimal.h"

struct FOrbitRecipe;

namespace Aurum
{
inline constexpr double MapStarRadiusAU=.185;
struct FBeltRock
{
    double A,E,Inclination,Phase,Scale,Tone;
    FVector Axis;
    float Radii[6];
    FVector PositionAU(double Days,double MassSolar) const;
    FBeltRock(FRandomStream& Stream,double Inner,double Outer)
    {
        A=FMath::Lerp(Inner,Outer,double(Stream.FRand()));
        E=Stream.FRand()*.035;
        Inclination=Stream.FRandRange(-3.f,3.f);
        Phase=Stream.FRand()*360.;
        Scale=.003+.009*FMath::Square(double(Stream.FRand()));
        Tone=Stream.FRand();
        Axis=Stream.VRand();
        for(auto& R:Radii)R=Stream.FRandRange(.68f,1.18f);
    }
};
inline FRandomStream BeltStream(int32 Seed){return FRandomStream(int32(uint32(Seed)^0x5c51871u));}
inline uint32 MoonSeed(int32 Seed,int32 Offset,const FString& Name){return uint32(Seed)^uint32(Offset)^GetTypeHash(Name);}

struct FPose
{
    FVector AU=FVector::ZeroVector;         // From star to planet, inertial frame
    FVector LocalSun=FVector::ForwardVector; // From planet to star, body frame
    FQuat Orientation=FQuat::Identity;      // Body to inertial, including spin
    double YearDays=0;
    double SolarLatitudeDeg=0;
    double Season=0;                       // Signed north pole insolation cosine
    double SolarLongitudeDeg=-1;           // From northern spring equinox, −1 for no seasons

    FString NorthSeason() const;
};

bool Valid(const FOrbitRecipe& Recipe);
double YearDays(double OrbitAU,double MassSolar);
// A is the semi-major axis. Return units match A, so moons can use km.
FVector Ellipse(double A,double E,double InclinationDeg,double MeanDegrees);
FPose Evaluate(const FOrbitRecipe& Recipe,double MassSolar,double Days,TOptional<double> TiltOverride={});
}
