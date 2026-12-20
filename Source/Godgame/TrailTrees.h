#pragma once
#include "CoreMinimal.h"

class AGenesis;
struct FSurfaceSample;
namespace Planet
{
// Inverse of the planet's cube projection, shared with geological surveys.
inline void CubeCell(FVector D,int Resolution,int& F,double& U,double& V)
{
    const FVector Q=D/D.GetAbsMax();
    if(FMath::Abs(Q.X)>.999999999){F=Q.X>0?0:1;U=Q.Y*Q.X;V=Q.Z;}
    else if(FMath::Abs(Q.Y)>.999999999){F=Q.Y>0?2:3;U=-Q.X*Q.Y;V=Q.Z;}
    else{F=Q.Z>0?4:5;U=Q.X;V=Q.Y*Q.Z;}
    U=(U+1)*Resolution*.5;V=(V+1)*Resolution*.5;
}

// The same tree locations for terrain, shadows and travellers. No tile
// streaming, mesh visibility or camera distance enters a movement decision.
struct FTreeSites
{
    static constexpr double BodyClearanceM=.8; // lateral clearance at adult scale
    const AGenesis& P;
    int Resolution;
    double Step,Crown;
    explicit FTreeSites(const AGenesis& Planet);
    bool Tree(int Face,int A,int B,FVector& D,double& H)const;
    bool CanGrow(const FSurfaceSample& S,int A,int B)const;
    void Pass(FVector& Position,FVector& Facing,double Scale)const;
};
}
