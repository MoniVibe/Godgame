#pragma once
#include "Ecology.h"
#include "SightLine.h"
#include "FloraArt.h"

namespace Biosphere
{
struct FAirVisionRules
{
    double ConeDegrees=142.,DownDegrees=32.,SearchDegreesPerS=78.;
    double BodyCentreM=.22,CrownCentreFraction=.73;
    int RaysPerTick=6;

    // The live grid visits nearby cells first. If clutter consumes the scan,
    // keep the best confirmed contact or continue sweeping on the next tick.
    template<class Ground>
    bool Sees(const FPlot& Field,const FAnimal& Bird,const FAnimal& Prey,const FVector& Up,
              int& Rays,Ground RadiusAt)const{
        if(Rays>=RaysPerTick)return false;
        const FVector Eye=Bird.Position;
        const FVector Target=Prey.Position+Up*(BodyCentreM*Prey.BuildScale()*Prey.Maturity());
        const FVector Delta=Target-Eye;
        const double Pitch=FMath::DegreesToRadians(DownDegrees);
        const FVector Look=FVector::VectorPlaneProject(Bird.Heading,Up).GetSafeNormal()*FMath::Cos(Pitch)-Up*FMath::Sin(Pitch);
        if(!SightLaw.InCone(Delta,Look,ConeDegrees))return false;
        ++Rays;
        // Test narrow obstacles continuously, including crowns above the terrain samples.
        for(int I:Field.TreeBlocks){
            const auto& B=Field.Blocks[I];
            const auto& Wood=Planet::FloraArt::Wood;
            const double H=B.W/Wood.TrunkRadiusFraction;
            const FVector Crown=B.Center+Up*(H*CrownCentreFraction);
            if(FMath::PointDistToSegmentSquared(Crown,Eye,Target)<=FMath::Square(H*(Wood.MinWidthFraction+Wood.WidthVariation)))return false;
            FVector RayPoint,TrunkPoint;
            FMath::SegmentDistToSegmentSafe(Eye,Target,B.Center,Crown,RayPoint,TrunkPoint);
            if(FVector::DistSquared(RayPoint,TrunkPoint)<=FMath::Square(B.W))return false;
        }
        for(const auto& B:Field.Blocks)
            if(FMath::PointDistToSegmentSquared(B.Center,Eye,Target)<=FMath::Square(B.W))return false;
        return SightLaw.Clear(Eye|Up,Target|Up,Delta.Size(),[&](double T){
            const FVector D=(Eye+Delta*T).GetSafeNormal();
            return RadiusAt(D)*(D|Up);
        });
    }
};
inline constexpr FAirVisionRules AirVision{};
}
