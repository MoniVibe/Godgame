#pragma once
#include "AnimalSkin.h"
namespace AnimalSkin
{
struct FVertex {V Point,Normal;};
struct FContact
{
    int Chain,Vertex;
    float Travel;
};
struct FGait
{
    // Cycles per second, stance fraction, travel and swing height per limb height.
    float Rate,Duty,Stride,Lift,Heave,Sway;
    float Lower=0; // shoulder drop in limb heights, feet stay planted
};
struct FMovementRules
{
    FGait Idle={.6f,1,0,0,.006f,.008f};
    FGait Walk={1,.65f,.65f,.12f,.025f,.039f};
    FGait Run={2.5f,.32f,1.48f,.23f,.072f,.046f};
    FGait Stand={0,1,0,0,0,0};
    FGait Bed={0,1,0,0,0,0,.53f};
    int StepRadPerM=6,BoundRadPerM=4; // small land stride phase per metre
    double WalkRise=.32,BoundReach=.21,StepReach=.12; // fractions of stride lift and mesh length
    float BedReach=.24f,BedSpread=.12f; // limb heights
    float BreathHz=.33f,BreathRise=.018f,HeadRest=.4f; // cycles/s, limb heights, browse fraction
    float RunLead=.085f,WalkLead=.25f,SocketArea=.43f,MinimumArea=.2f;
    float Pin=.105f,BlendEnd=.96f,ToeRadius=.20f,Flex=.35f,SwingWidth=.44f;
    int VerticesPerPass=220,MinPasses=10,MaxPasses=120,ConstraintPasses=8,AreaPasses=8;
};
inline constexpr FMovementRules Motion{};
struct FChain
{
    int First,Count;
    float Front,Side,Offset,Floor;
};
struct FInfluence {int Limb;float Weight,Along;};
struct FBind
{
    TArray<FInfluence,TInlineAllocator<2>> Influences;
    float Strength=0;
};
struct FSocketFacet {int A,B,C;V Normal;float Area;bool MoveA,MoveB,MoveC;};
struct FRig
{
    FMesh Surface;
    TArray<FChain> Legs;
    TArray<FBind> Bindings;
    TArray<FSocketFacet> Sockets;
    float Height=0,Length=0;
    FBox3f Bounds{ForceInit};
    void Bind(FMesh&& Rest);
    float Pose(const FGait& Gait,float Cycle,TArray<FVertex>& Skin,TArray<FContact>* Contacts=nullptr) const;
};
}
