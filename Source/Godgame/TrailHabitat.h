#pragma once
#include "Migration.h"

namespace Biosphere
{
struct FTrailHabitat
{
    static constexpr double Length=TrailLaw.FrontM+TrailLaw.RearM,Width=RangeRules.TrailWidthM;
    static constexpr int Across=int(Width/TrailLaw.RoamM)+1,Along=int(Length/TrailLaw.RoamM)+1;
    static constexpr int Patches=Across*Along;
    double BrowseShare=.61,SeasonSpread=.75; // share of a full browse, seasonal fraction either side
    double DenPrey=11.; // grazer signs per hunting household for full reproductive investment
    double BrushDrag=.55; // extra travel time per excess body scale through dense margins
    double EdgeScreen=.88; // fraction of sight range lost in sheltered margins
    double DenHerdShare=1.35; // herd relative to initial pasture demand needed for a new wolf den
    double SettleShare=.15; // fraction of a full trip spent establishing a new home
    double BuildGain=.28,StrideGain=.13; // fractional advantage at either habitat extreme
    double Trampling=.10; // share of browse disturbed per extra mouth at a feeding site
    double BirthChance=.66,Crowding=.55; // per fed adult per interval, pressure per extra neighbour
    double RearingShare=.32; // reproductive effort relative to grazing households
    int SaveRows=65536; // archive allocation guard only, rows per range

    int Patch(FVector2D At)const{
        const int X=FMath::Clamp(int(Along*(At.X+TrailLaw.RearM)/Length),0,Along-1);
        const int Y=FMath::Clamp(int(Across*(At.Y+Width*.5)/Width),0,Across-1);
        return X*Across+Y;
    }
    FVector2D Centre(int P)const{
        return {(P/Across+.5)*Length/Along-TrailLaw.RearM,(P%Across+.5)*Width/Across-Width*.5};
    }
    // Open herd track in the middle, sheltered margins on both sides.
    double Exposure(int P)const{
        const int EdgeDistance=FMath::Min(P%Across,Across-1-P%Across);
        constexpr int CentreDistance=(Across-1)/2;
        static_assert(CentreDistance>0);
        return 2.*EdgeDistance/CentreDistance-1.;
    }
    double Yield(int P,double Season)const{
        return BrowseShare*(1.+SeasonSpread*Season*Exposure(P));
    }
    double Fit(const FTrailAnimal& A,int P)const{
        const double Build=2.*A.Trait/MAX_uint8-1.;
        return 1.+Exposure(P)*(BuildGain*Build+StrideGain*TrailLaw.Limb(A.Stride));
    }
};
inline constexpr FTrailHabitat TrailHabitat{};
}
