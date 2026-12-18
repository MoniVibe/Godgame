#pragma once

#include "CoreMinimal.h"

namespace Primordial
{
// Store mutation steps as multiples of 2^-16. This keeps a change exact
// through inheritance even when the two build targets contract float math.
inline float AlleleStep(FRandomStream& Stream,double Amplitude)
{
    constexpr int Units=1<<16;
    const int Distance=FMath::RoundToInt(Amplitude*Units);
    const double Delta=(double(Stream.FRand())*2.-1.)*Distance;
    return float(FMath::RoundToInt(Delta))/Units;
}
}
