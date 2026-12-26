#pragma once
#include "FirstDay.h"

namespace Biosphere
{
// Game calibration. Food remains the sole reserve. Its energy and the
// equivalent carried fat are derived quantities, never extra inventories.
struct FWorkLaw
{
    double LeanKg=40.,MuscleShare=.42,ReserveKcalPerLeanKg=360.,FatKcalPerKg=7700.;
    double LateralNPerMuscleKg=32.,Efficiency=.24,GravityMps2=9.81,JoulesPerKcal=4184.;
};
inline constexpr FWorkLaw Work{};
struct FStrideWork
{
    double LeanKg,MuscleKg,FatKg,TotalKg;
    static double Lean(double Scale){return Work.LeanKg*FMath::Cube(Scale);}
    static double Fat(double LeanKg,double Food){
        return LeanKg*Work.ReserveKcalPerLeanKg*FMath::Max(0.,Food)/Work.FatKcalPerKg;
    }
    FStrideWork(const FSubject& A,const FSubject* Load)
    {
        LeanKg=Lean(A.Scale);
        MuscleKg=LeanKg*Work.MuscleShare*A.Body.Walk;
        FatKg=Fat(LeanKg,A.Food);
        TotalKg=LeanKg+FatKg;
        if(Load){
            const double Kg=Lean(Load->Scale);
            TotalKg+=Kg+Fat(Kg,Load->Food);
        }
    }
    double Turn(double Mps,double Limit)const{
        // lateral force = mass * speed * yaw rate
        return Mps>UE_SMALL_NUMBER?FMath::Min(Limit,MuscleKg*Work.LateralNPerMuscleKg/(TotalKg*Mps)):Limit;
    }
    double Cost(double Metres,double Rise,double Before,double After)const{
        const double Lift=Work.GravityMps2*FMath::Max(0.,Rise);
        const double Launch=.5*FMath::Max(0.,After*After-Before*Before);
        const double Kcal=TotalKg*(Lift+Launch)/(Work.JoulesPerKcal*Work.Efficiency);
        return NurseryLaw.StrideCost*Metres*TotalKg/LeanKg+Kcal/(LeanKg*Work.ReserveKcalPerLeanKg);
    }
};
}
