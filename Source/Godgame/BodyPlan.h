#pragma once

#include "CoreMinimal.h"
#include "OrganTraits.h"

namespace Primordial
{
enum class EPart:uint8 { Bond, Gut, Muscle, Eye, Fin, Rasp, Jaw, Sail, Burst, Field, Shell, Foot, Air, Root, Count };
constexpr uint32 Bit(EPart P){return 1u<<uint8(P);}
// Segment order runs from tail to head. Each socket expresses a mirrored pair.
// All dimensions are relative to the resting body, independent of the camera.
struct FBodyRules
{
    static constexpr int MaxSegments=11, Rows=6, Branches=Rows*Rows;
    // Duration in coast steps. Fractions and mutation limits are dimensionless.
    int BudSteps=28;
    float WorkingLimb=.5f,CoatDrift=.19f,CoatSelection=.38f,CoatCost=.00006f;
    float PigmentDose=.42f,PigmentFade=.004f,PreyRetention=.72f,MeadowWash=.32f;
    float RockUptake=1.65f,PlantUptake=.75f,RedOxygen=.28f,DietSelection=.18f;
    // Ratios to the ancestral organ. Pupil width and fringing are fractions.
    float OrganStep=.24f,MinOrgan=.45f,MaxOrgan=1.85f;
    float LensGain=.31f,ThrustGain=.26f,TouchGain=.022f,DragCost=.000012f;
    float OrganSelection=.72f,OrganCost=.28f;
    float DimThreshold=.04f,EyeRelief=.000016f,ScoopDemand=.000055f; // light fraction, energy per step
    int MinSegments=4,Trials=4;
    float MaxShift=.21f,DivisionMutation=.45f,Duplicate=.21f,Delete=.15f;
    float Short=.54f,Long=1.18f,Narrow=.46f,Broad=1.52f;
    float MinRadius=.46f,MaxRadius=1.46f,MinSpan=.48f,MaxSpan=1.44f;
    float Basal=.8f,PairGain=.08f,ReachGain=.24f,ExtraCost=.000018f;
    float TraitPressure=.11f,Crowding=.25f,Specialization=.48f; // Maximum fraction of flexible diet redirected at a population split
};
inline constexpr FBodyRules BodyRules{};
struct FSegment
{
    float Radius=1,Span=1;
    uint32 Pairs=0;
    bool Bears(EPart P) const{return (Pairs&Bit(P))!=0;}
};
struct FBodyPlan
{
    FSegment Spine[FBodyRules::MaxSegments];
    int Count=6;
    float Length=.88f,Girth=1,Taper=.5f,Sweep=.5f,Claw=1,Hue=.5f;
    int Tail=2,Mark=0;
    float Coat=0;
    float Lens=1,Pupil=.5f,FinLength=1,FinBreadth=1,Feeler=1,Fringe=.5f;
    Biosphere::FOrganKit Organs{0};
    bool Regressed=false,Scoops=false; // Dormant eye sockets and digging appendages.
    int Eyes() const{return Regressed?0:2*Pairs(EPart::Eye);}
    void VaryOrgans(uint32 Mask,uint32 Seed);
    double OrganFit(double Light,double Flow) const;
    int Vary(FRandomStream& Stream);
    void Express(EPart Part,FRandomStream& Stream);
    int Pairs(EPart Part) const;
    double Strength(EPart Part) const;
    double Burden() const;
    double Fitness(FVector Diet,double Shore,double Rock) const;
    uint32 Signature() const;
};
}
