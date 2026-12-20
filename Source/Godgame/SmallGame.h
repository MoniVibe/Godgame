#pragma once
#include "FirstDay.h"

namespace Biosphere
{
// Both encounter resolutions use the same land gait and striking distance.
// The authored bite reach spans two reference bodies, measured centre to
// centre. With small quarry each body contributes its own scaled half.
inline double SmallSprint(double Size,bool Hunter)
{
    return (Hunter?Web.FoxSpeedMps:Foraging.SmallDashMps)*PaceFactor(Size,Hunter);
}
inline double SmallBiteM(double Hunter,double Quarry)
{
    return BiteRule.Reach*(Hunter+Quarry)*.5;
}
}
