#pragma once
#include "Ecology.h"
#include "FirstDay.h"
#include "Async/ParallelFor.h"

namespace Biosphere
{
// A batch shares a read-only planet snapshot for one synchronous tick.
// Each plot owns its history, plants and animals. A whole encounter stays
// together so grazing order and simultaneous strikes resolve identically.
// Join workers before changing the clock, terrain, or presentation.
struct FHabitatSteps
{
    static constexpr int PlotsPerTask=16,CrossingsPerTask=2;

    static void Forage(TArrayView<FPlot> Plots,const AGenesis& Planet)
    {
        if(Plots.Num()<=PlotsPerTask){
            for(auto& Plot:Plots)Plot.Advance(Planet);
            return;
        }
        ParallelFor(TEXT("Haven food webs"),Plots.Num(),PlotsPerTask,[&](int I){
            Plots[I].Advance(Planet);
        });
    }

    // Crossings in a batch share daylight and the maternal health sample.
    static void Encounter(TArrayView<FFirstDay> Fields,double Sun,const FVitalBody& Mother)
    {
        if(Fields.Num()<=CrossingsPerTask){
            for(auto& Field:Fields)Field.Step(Sun,Mother);
            return;
        }
        ParallelFor(TEXT("Haven crossings"),Fields.Num(),CrossingsPerTask,[&](int I){
            Fields[I].Step(Sun,Mother);
        });
    }
};
}
