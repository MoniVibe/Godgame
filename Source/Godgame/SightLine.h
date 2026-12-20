#pragma once
#include "CoreMinimal.h"

namespace Biosphere
{
// Resolve cone and horizon in the observer's local frame. Terrain samples and
// target heights must use the same vertical datum. The endpoints belong to the bodies.
struct FSightLaw
{
    double OpenM=240.,NightM=55.,SampleM=2.;
    bool InCone(const FVector& Delta,const FVector& Look,double FullDegrees)const{
        return (Delta|Look)>=Delta.Size()*FMath::Cos(FMath::DegreesToRadians(.5*FullDegrees));
    }
    template<class Sample>
    bool Clear(double EyeZ,double TargetZ,double DistanceM,Sample HeightAtFraction,double PitchM=0.)const{
        const int Steps=FMath::CeilToInt(DistanceM/(PitchM>0?PitchM:SampleM));
        for(int I=1;I<Steps;I++){
            const double T=double(I)/Steps;
            if(HeightAtFraction(T)>FMath::Lerp(EyeZ,TargetZ,T))return false;
        }
        return true;
    }
};
inline constexpr FSightLaw SightLaw{};
}
