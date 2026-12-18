#pragma once
#include "BodyPlan.h"
#include "Botany.h"

// Render-only anatomy. Axes run nose to tail (+X), left to right (+Y), up (+Z).
// One model unit is 1/100 of the reference trunk length. Never stored in a save.
namespace AnimalSkin
{
using V=FVector3f;
struct FKnot {float X,Y,Z,R;};
enum class ERegion:uint8 {Axis,Muscle,Leg,Foot,Jaw,Eye,Ear,Tail,Fin,Crown,Shell,Feelers,Claw};
struct FStrand
{
    ERegion Region;
    int Socket;                  // index on the shared tail-to-head spine
    bool Paired;
    float Width,Depth,Stagger;    // Y/Z radius multipliers, far-side reach
    TArray<FKnot> Low,High;       // limits of the family shape, same joints
    float BudAt=0;                // normalized crown growth at first branching
};
struct FFamily
{
    const TCHAR* Name;
    float MinSupport,MaxSupport;
    TArray<FStrand> Strands;
    bool Terrestrial=false; // express inherited frills and leg proportions on land

};
struct FSpecimen
{
    const TCHAR* Name;
    int Family;
    float Shape;
    Botany::FAnatomy Build;
    Primordial::FBodyPlan Anatomy;
    float Plate,Whiskers;
    float Yaw,Elevation;          // orthographic review angles in degrees
};
struct FBone
{
    V At;
    float Radius;
    int Parent;
    ERegion Region;
};
struct FMesh
{
    TArray<FBone> Bones;
    TArray<V> Points;
    TArray<int> Indices;
};
// Visual response curves. Ratios are relative to the authored reference
// volume. Heights use model units, bend is inverse model units.
struct FBodyResponse
{
    float BudThreshold=.042f,LoadBase=.22f,LoadLeg=1.56f;
    float PawTop=4,Shoulder=65,LegTravel=36;
    float Narrow=.91f,CoatBulk=.31f,JawBase=.69f,JawBulk=.58f,JawLength=.42f;
    float CrownSpread=.72f,CrownLeg=.68f,CrownBend=.016f,CrownBase=.7f,CrownJaw=.72f;
};
inline constexpr FBodyResponse BodyResponse{};
struct FResolution
{
    int Across=520,CurveSteps=6;
    float JointBlend=.31f,MinThickness=1.08f;
    int FairingPasses=9;
    float FairingStep=.52f,ReturnStep=-.32f;
};
#if WITH_DEV_AUTOMATION_TESTS
int Components(const FMesh& Skin);
#endif
bool Reduce(const FMesh& Source,int Faces,FMesh& Target,FString& Error);
bool Build(const FFamily& Family,const FSpecimen& Animal,const FResolution& Resolution,FMesh& Out,FString& Error);
}
