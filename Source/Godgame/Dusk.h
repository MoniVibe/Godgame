#pragma once
#include "CoreMinimal.h"

namespace Dusk
{
// Authoring units are metres and seconds of presentation time.
struct FDirection
{
    double Seconds=24., GlideEnd=.53, EyeM=3.05, TrackingM=23., SunSin=-.030;
    double StandOffHeights=3.8, WideArcRadians=.046, LowArcHeightM=19.;
    double TrailLengthM=26., SwarmRadiusM=34., DriftM=.65;
    int SwarmCount=310, PollenCount=84, LookAheadSteps=120, ThreadsPerElk=3;
    double MaxAltitudeM=65., BranchSwayM=.105, GrassSwayM=.063;
    double WheelResponseHz=8., HeadingRate=.29, PitchRate=.21;
    double MeteorIntervalS=5.6, MeteorDurationS=1.02, FullShowerBelt=1250.;
    double LanternLight=7.7, MoteRadiusM=.044, CellM=12.;
};
inline constexpr FDirection Rules{};
}
