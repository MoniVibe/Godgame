#pragma once
#include "FirstDay.h"
#include "Migration.h"

namespace Biosphere
{
inline constexpr double HuntEndS=NurseryLaw.WindS+Web.FeedDelayS;
inline constexpr double TrailEndS=HuntEndS+TrailLaw.RoamM/Web.HareSpeedMps+Web.FeedDelayS;
// Both encounter resolutions use the same land gait and striking distance.
// The authored bite reach spans two reference bodies, measured centre to
// centre. With small quarry each body contributes its own scaled half.
inline double SmallSprint(double Size,bool Hunter,uint8 Stride=128)
{
    return (Hunter?Web.FoxSpeedMps:Foraging.SmallDashMps)*PaceFactor(Size,Hunter)*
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
