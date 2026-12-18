#pragma once
#include "CoreMinimal.h"

namespace Biosphere
{
// Relative payoffs in the population census, energy per coast step elsewhere.
struct FOrganLaw
{
    int MaxHearts=3,RepairSteps=24;
    float MutationChance=.43f,LossChance=.30f;
    double HeartCost=.000028,VenomCost=.000042,RepairCost=.000035,RebuildCost=.001;
    double FlowGain=.39,HuntGain=.52,RepairGain=.34,SpecialisationCost=.16;
    double PreySlow=.55,CaptureGain=.22,ReserveGain=.10,LostThrust=.34;
    int InjuryEvery=4;
};
inline constexpr FOrganLaw OrganLaw{};
struct FOrganKit
{
    uint8 Hearts=1;
    bool Venom=false,Regrows=false;
    int Extra() const{return FMath::Max(0,int(Hearts)-1);}
    uint32 Code() const{return Hearts|(uint32(Venom)<<8)|(uint32(Regrows)<<9);}
    float Circulation(float Primary) const{return Hearts?1.f-(1.f-Primary)/Hearts:Primary;}
    double Upkeep() const{
        return Extra()*OrganLaw.HeartCost+Venom*OrganLaw.VenomCost+Regrows*OrganLaw.RepairCost;
    }
    // Marginal benefit falls with extra pumps. Scores can be negative.
    double Fit(double Flow,double Prey,double Exposure) const{
        const auto& R=OrganLaw;
        const double Pump=Extra()?R.FlowGain*Flow*2.*Extra()/Hearts:0.;
        return Pump+Venom*R.HuntGain*Prey+Regrows*R.RepairGain*Exposure
            -R.SpecialisationCost*(Extra()+int(Venom)+int(Regrows));
    }
};
}
