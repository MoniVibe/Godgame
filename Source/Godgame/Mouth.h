#pragma once
#include "SmallGame.h"

namespace Biosphere
{
// A carrying jaw supports a load. A killing bite can still pin heavier
// quarry against the ground. Neither grip gives the attacker food.
struct FMouthLaw
{
    double GripS=.90; // pressure before a small quarry succumbs, within handling
    double GripHeightM=.72,ReachM=.93; // standing reference muzzle
    double TwistHz=4.,RollDeg=65.,TwistDeg=21.;
    double ScruffShare=.32; // fraction of body scale from centre to neck
    double Load(double Scale,double Jaw,double Walk,double Quarry)const{
        return FMath::Cube(Quarry/Scale)/FMath::Max(UE_SMALL_NUMBER,Jaw*GripRule.Power*Walk);
    }
    double PressureS()const{return FMath::Min(GripS,double(Web.FeedDelayS));}
    bool Holding(const FTrailMove& M,const FTrail& T)const{
        return !M.Fed&&M.Meal&&T.Small.IsValidIndex(M.Target)&&M.Meal==T.Small[M.Target].Id;
    }
};
inline constexpr FMouthLaw Mouth{};
}
