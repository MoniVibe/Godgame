#include "OrbitMotion.h"
#include "Genesis.h"
#include <cmath>

namespace Aurum
{
FVector FBeltRock::PositionAU(double Days,double MassSolar) const
{
    return Ellipse(A,E,Inclination,Phase+360.*Days/YearDays(A,MassSolar));
}

bool Valid(const FOrbitRecipe& D)
{
    return FMath::IsFinite(D.OrbitAU)&&D.OrbitAU>0
        && D.Eccentricity>=0&&D.Eccentricity<1
        && FMath::Abs(D.InclinationDeg)<=180&&FMath::Abs(D.TiltDeg)<=180
        && FMath::IsFinite(D.InitialDeg)&&FMath::IsFinite(D.SpinDeg)
        && FMath::IsFinite(D.SpinHours)&&FMath::Abs(D.SpinHours)>=1;
}

double YearDays(double OrbitAU,double MassSolar)
{
    checkSlow(OrbitAU>0&&MassSolar>0);
    return 365.25*FMath::Sqrt(OrbitAU*OrbitAU*OrbitAU/MassSolar);
}

FVector Ellipse(double A,double E,double InclinationDeg,double MeanDegrees)
{
    // Kepler's equation is monotone for a bound orbit. Keep Newton's step
    // bracketed even for highly eccentric paths close to periapsis.
    const double Mean=FMath::DegreesToRadians(std::remainder(MeanDegrees,360.));
    double Anomaly=Mean,Lo=-UE_DOUBLE_PI,Hi=UE_DOUBLE_PI;
    if(E>0){
        for(int I=0;I<48;I++){
            const double Error=Anomaly-E*FMath::Sin(Anomaly)-Mean;
            const double Step=Error/(1.-E*FMath::Cos(Anomaly));
            if(FMath::Abs(Step)<1.e-13)break;
            if(Error<0)Lo=Anomaly;else Hi=Anomaly;
            const double Trial=Anomaly-Step;
            Anomaly=(Trial>Lo&&Trial<Hi)?Trial:(Lo+Hi)*.5;
        }
    }
    const double X=A*(FMath::Cos(Anomaly)-E);
    const double Y=A*FMath::Sqrt(1.-E*E)*FMath::Sin(Anomaly);
    const double Inclination=FMath::DegreesToRadians(InclinationDeg);
    return FVector(X*FMath::Cos(Inclination),Y,-X*FMath::Sin(Inclination));
}

FPose Evaluate(const FOrbitRecipe& D,double MassSolar,double Days,TOptional<double> TiltOverride)
{
    const double TiltAngle=TiltOverride.Get(D.TiltDeg);
    checkSlow(Valid(D));
    FPose P;
    P.YearDays=YearDays(D.OrbitAU,MassSolar);
    // Reduce full turns before adding the authored phases. Absolute time
    // gives a reversible pose independent of frame rate and time direction.
    const double Mean=std::remainder(D.InitialDeg,360.)+360.*std::remainder(Days,P.YearDays)/P.YearDays;
    const double SpinDays=D.SpinHours/24.;
    const double Spin=std::remainder(D.SpinDeg,360.)+360.*std::remainder(Days,SpinDays)/SpinDays;
    P.AU=Ellipse(D.OrbitAU,D.Eccentricity,D.InclinationDeg,Mean);
    const FQuat Pole(FVector::RightVector,FMath::DegreesToRadians(D.InclinationDeg+TiltAngle));
    P.Orientation=Pole*FQuat(FVector::UpVector,FMath::DegreesToRadians(Spin));
    P.LocalSun=P.Orientation.UnrotateVector(-P.AU/P.AU.Size());
    P.Season=FMath::Clamp(P.LocalSun.Z,-1.,1.);
    P.SolarLatitudeDeg=FMath::RadiansToDegrees(FMath::Asin(P.Season));

    // In the orbital plane, positive tilt points north toward periapsis.
    // True longitude follows the position, so seasons can be unequal in length.
    const double Tilt=FMath::Sin(FMath::DegreesToRadians(TiltAngle));
    if(FMath::Abs(Tilt)>1.e-6){
        const double I=FMath::DegreesToRadians(D.InclinationDeg);
        const double X=P.AU.X*FMath::Cos(I)-P.AU.Z*FMath::Sin(I);
        double Longitude=FMath::RadiansToDegrees(FMath::Atan2(-X,P.AU.Y));
        if(Tilt<0)Longitude+=180.;
        // Snap a numerical tie at an equinox or solstice to the new season.
        P.SolarLongitudeDeg=FMath::Fmod(Longitude+360.+1.e-10,360.);
    }
    return P;
}

FString FPose::NorthSeason() const
{
    if(SolarLongitudeDeg<0)return TEXT("No seasons");
    if(SolarLongitudeDeg<90)return TEXT("Spring");
    if(SolarLongitudeDeg<180)return TEXT("Summer");
    if(SolarLongitudeDeg<270)return TEXT("Autumn");
    return TEXT("Winter");
}
}
