#pragma once
#include "FirstDay.h"

// Test-only helpers for staging what-if animals in the first day. Production
// code never includes this: there, souls come from the range and plot records.
namespace Biosphere::FaunaTest
{
// A soul with only the bold, law and good axes set, in thousandths.
inline FSoul DaySoul(int Bold,int Law,int Good)
{
    FSoul S;
    S[ESoulAxis::Bold]=int16(Bold);S[ESoulAxis::Law]=int16(Law);S[ESoulAxis::Good]=int16(Good);
    return S;
}
// Give every subject a fresh founder soul of its kind, as another herd would carry.
inline void Reseed(FFirstDay& Day,uint32 Seed)
{
    const auto& Souls=FFaunaSouls::Shared();
    FRandomStream Dice(int32(Seed*0x9e3779b9u+0x7f4a7c15u));
    for(int I=0;I<Day.Count;I++){
        auto& A=Day.Life[I];
        const EFaunaKind Kind=A.Local()?(Day.Hunter(I)?EFaunaKind::SmallHunter:EFaunaKind::SmallPrey):
            Day.Hunter(I)?EFaunaKind::Wolf:EFaunaKind::Elk;
        A.Soul=Souls.Founder(Kind,Dice);
    }
}
}
