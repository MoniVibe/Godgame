#pragma once
#include "CoreMinimal.h"

namespace Biosphere
{
// Resolve cone and horizon in the observer's local frame. Terrain samples and
// target heights must use the same vertical datum. The endpoints belong to the bodies.
struct FSightLaw
{
    double OpenM=240.,NightM=55.,SampleM=2.;
    double CrouchShare=.52; // eye-height fraction lost when creeping
    double AssessmentS=4.; // projected time for a closing hunter to reach the grazer
    int DistantScanSteps=10; // interleaved half-second scans outside immediate range
    double ScreenReachM=12.; // search radius for a covered approach
    double PursuitMps=9.2,FlightMps=11.4; // open-ground adult paces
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
