#include "DayZero.h"

namespace Primordial
{
static double GravityAt(double RadiusM)
{
    return (4.*UE_DOUBLE_PI/3.)*Nursery::Fields.GravitySI*Aurum::SkyRules.BulkDensityKgM3*RadiusM;
}

void FAnimal::Grow()
{
    // Length is a lineage scale. The same sustained feeding and respiration
    // that determine Size bound both the rate and the adult carrying size.
    const auto& R=TravelLaw;
    const double Intake=FMath::Min(1.,Feeding/BreathRules.FullMeal);
    const double Ration=FMath::Lerp(R.FeedFloor,1.,Intake)*FMath::Min(1.,Energy/Coast.RecoveryFloor);
    const double Adult=R.AdultM*FMath::Lerp(ParentForm->Length,Body->Length,Maturity())*Size;
    const double Start=FMath::Max(PondRules.CellRadiusM*2,Motion.LengthM);
    Motion.LengthM=FMath::Min(Adult,Start*FMath::Exp(R.LogGrowth*Ration));
}
void FAnimal::ChangeCourse()
{
    if(Has(EPart::Root))return;
    Returning=Settled||Seeking||(Land()&&!Returning);
    StayAtReef=Returning;
    Seeking=!Returning&&Expression(EPart::Foot)>=BodyRules.WorkingLimb&&Motion.LengthM>=TravelLaw.GroundM;
    Settled=false;
}
bool FAnimal::CanLeap() const
{
    return Has(EPart::Muscle)&&Expression(EPart::Foot)>=BodyRules.WorkingLimb&&!Has(EPart::Root)&&
        Body->Pairs(EPart::Foot)>0&&Motion.LengthM>=TravelLaw.LaunchM;
}
double FAnimal::Lift() const
{
    if(!Has(EPart::Fin)||!Has(EPart::Air)||!Has(EPart::Muscle))return 0.;
    double Area=0.;
    for(int I=0;I<Body->Count;I++)if(Body->Spine[I].Bears(EPart::Fin)){
        // Only one side of the first pair is affected.
        const double Pair=Area>0?1.:(1.+FMath::Square(FinFraction()))*.5;
        Area+=Pair*FMath::Square(Body->Spine[I].Span);
    }
    const double Load=FMath::Lerp(ParentForm->Girth,Body->Girth,Maturity())*FMath::Max(Motion.LengthM,TravelLaw.LaunchM)*(1.+TravelLaw.PlatingLoad*Guard());
    return Expression(EPart::Fin)*Expression(EPart::Air)*TravelLaw.MembraneLift*Area*Motion.Air/Load;
}
double FAnimal::AdvanceGait(double Speed,double Gap)
{
    const auto& R=TravelLaw;
    auto& M=Motion;
    const bool Ground=Land(),Moving=Speed>0.;
    const double Gravity=M.Gravity>0?M.Gravity:GravityAt(FOrbitRecipe{}.RadiusKm*1000.);
    const bool Running=Ground&&Moving&&Expression(EPart::Foot)>=BodyRules.WorkingLimb&&Has(EPart::Muscle)&&
        M.LengthM>=R.GroundM&&Gap>R.MinRun&&M.Stamina>R.SprintReserve;
    const bool Spring=M.Leap||(Running&&Point.X-Line(Point.Y)>R.MinHop&&M.Gait==EGait::Sprint);
    M.Leap=false;
    if(Spring&&CanLeap()&&Ground&&M.HeightM<=0&&M.Stamina>=R.Takeoff){
        M.VerticalMps=R.JumpMps*Body->Strength(EPart::Foot);
        M.Stamina-=R.Takeoff;
        ++M.Jumps;
    }
    if(M.HeightM>0||M.VerticalMps>0){
        const double Thrust=Lift();
        const bool Powered=Moving&&Thrust>=Gravity&&Gap>R.MinHop&&M.Stamina>=R.FlapPerS*R.StepS;
        const double Flare=FMath::Clamp(1.-M.HeightM/R.MaxRiseM,0.,1.);
        const double Accel=Powered?FMath::Min(Thrust,Gravity*R.AirGain)*Flare-R.AirDrag*M.VerticalMps:0.;
        M.VerticalMps+=(Accel-Gravity)*R.StepS;
        M.HeightM=FMath::Max(0.,M.HeightM+M.VerticalMps*R.StepS);
        if(M.HeightM<=0.)M.VerticalMps=0;
        M.Gait=Powered?EGait::Fly:EGait::Jump;
        if(Powered){M.Stamina-=R.FlapPerS*R.StepS;++M.Flaps;}
        return Speed*R.AirGain;
    }
    if(Running){
        if(M.Gait!=EGait::Sprint)++M.Sprints;
        M.Gait=EGait::Sprint;
        M.Stamina=FMath::Max(0.,M.Stamina-R.SprintPerS*R.StepS);
        return Speed*R.GallopGain;
    }
    M.Gait=!Moving?EGait::Rest:Ground?EGait::Crawl:EGait::Swim;
    if(!Moving||!Ground)M.Stamina=FMath::Min(1.,M.Stamina+R.StepS*R.RecoveryPerS*Energy*(1.+Body->Organs.Extra()*Biosphere::OrganLaw.ReserveGain));
    return Speed;
}
const TCHAR* FAnimal::GaitName() const
{
    switch(Motion.Gait){
        case EGait::Swim:return TEXT("Swimming");
        case EGait::Crawl:return TEXT("Crawling");
        case EGait::Sprint:return TEXT("Sprinting");
        case EGait::Jump:return TEXT("Leaping");
        case EGait::Fly:return TEXT("Wingbeats");
        default:return State();
    }
}
}

double AGenesis::SurfaceGravity() const
{
    return Primordial::GravityAt(Radius());
}

Primordial::FShorePose AGenesis::ShorePose(int BasinIndex) const
{
    // Map the slide's signed shore distance to the wet contour of this exact
    // reservoir. The open south bank is the clearing used by the lake camera.
    const auto& Basin=Forest->Pools[BasinIndex];
    const auto& Animal=Forest->Now.Samples[BasinIndex]->Life.Native.Animal;
    const double Depth=Forest->Now.Reservoir.Depth(BasinIndex);
    const double Angle=-.5*UE_DOUBLE_PI+Animal.Point.Y*Primordial::TravelLaw.MapM/Botany::Lakes.RadiusM;
    const FVector Ray=Basin.Across*FMath::Cos(Angle)+Basin.Along*(Botany::Lakes.WidthRatio*FMath::Sin(Angle));
    const FVector Outward=Ray.GetSafeNormal();
    const double Edge=Botany::Lakes.RadiusM*Basin.Shape(Angle)*FMath::Sqrt(Depth/Botany::Lakes.DepthM);
    const double Distance=(Animal.Point.X-Animal.Line(Animal.Point.Y))*Primordial::TravelLaw.MapM;
    const FVector Offset=Outward*FMath::Max(0.,Edge*Ray.Size()+Distance);
    const FVector Normal=(Basin.Centre*Radius()+Offset).GetSafeNormal();
    const double Water=Basin.RimM-Botany::Lakes.DepthM+Depth;
    const auto Ground=Sample(Normal,false).Height;
    const auto Aim=Outward.RotateAngleAxis(-FMath::RadiansToDegrees(Animal.Angle),Normal);
    return {Normal*(Radius()+FMath::Max(Ground,Water)),Aim,Normal^Aim,Normal,FMath::Max(0.,Water-Ground)};
}
