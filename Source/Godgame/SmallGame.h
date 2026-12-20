#pragma once
#include "FirstDay.h"
#include "Migration.h"

namespace Biosphere
{
struct FOpenGait
{
    double HunterMps=10.4,EscapeMps=8.7; // reference sprint speeds on dry land
    double AccelerationLoss(double Pace)const{
        // Mean straight-line velocity over the finite burst, starting at rest.
        return Pace*Pace/(2.*StrideLaw.AccelerationMps2*NurseryLaw.WindS);
    }
};
inline constexpr FOpenGait OpenGait{};
inline const double HuntEndS=NurseryLaw.WindS+Web.FeedDelayS;
inline const double TrailEndS=HuntEndS+TrailLaw.RoamM/Web.HareSpeedMps+Web.FeedDelayS;
inline const double SearchEndS=TrailEndS+TrailLaw.PassHours*TrailLaw.SecondsPerDay/24.;
// Both encounter resolutions use the same land gait and striking distance.
// The authored bite reach spans two reference bodies, measured centre to
// centre. With small quarry each body contributes its own scaled half.
inline double SmallSprint(double Size,bool Hunter,uint8 Stride=128)
{
    return (Hunter?OpenGait.HunterMps:OpenGait.EscapeMps)*PaceFactor(Size,Hunter)*
        (1.+TrailLaw.PaceSpread*TrailLaw.Limb(Stride));
}
inline double SmallAlert(const FSoul& Soul,uint8 Alarm)
{
    return FlightDistance(Soul,true,true)+Alarm*TrailLaw.AlertGainM;
}
inline double SmallBiteM(double Hunter,double Quarry)
{
    return BiteRule.Reach*(Hunter+Quarry)*.5;
}
}
