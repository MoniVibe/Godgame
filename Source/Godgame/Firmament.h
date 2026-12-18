#pragma once
#include "CoreMinimal.h"

struct FOrbitRecipe;
struct FMoonRecipe;
namespace Aurum
{
// All observatory views use the normal system date. The impact experiment
// instead measures elapsed seconds relative to first contact.
enum class EView { Free, Lunar, Solar, Rise, Shore, Chart, Impact };
struct FObservatoryRules
{
    double SolarRadiusAU=.00425;
    double LunarTideM=2.8, SolarTideM=1.16, MaxTideM=8.;
    double ReferenceMoonRadius=.27, ReferenceDistance=60.;
    double EclipseSeconds=14., ShoreSeconds=18., ChartSeconds=24.;
    double ShoreAltitudeM=104.,ShoreRotation=.405;
    double GradeReachM=48.,BeachHalfWidthM=44.,BeachHalfLengthM=32.,PreferredRiseM=10.;
    double AppulseDeg=12., ChartFieldDeg=66., NormalFieldDeg=63.;
    double ImpactSeconds=13., BulkDensityKgM3=5150., ApproachMps=5400., CoolingHours=3.;
};
inline constexpr FObservatoryRules SkyRules{};
struct FReading
{
    FVector Moons[2]={},Wanderers[8]={};
    double Phase[2]={},Shadow[2]={};
    double Tide=0,UnassistedTide=0,Occulted=0,SolarRadius=0,Separation=180.;
    int First=-1,Second=-1;
};
struct FSession
{
    EView View=EView::Free;
    double Peak=0,Span=0,Fraction=0;
    int Target=0,Partner=-1;
    bool Paused=false;
    int Direction=1;
    double Duration() const{
        return View==EView::Shore?SkyRules.ShoreSeconds:View==EView::Chart?SkyRules.ChartSeconds:
            View==EView::Impact?SkyRules.ImpactSeconds:SkyRules.EclipseSeconds;
    }
};
FVector MoonVector(const FOrbitRecipe& Host,const FMoonRecipe& Moon,double Day);
double Coverage(double Star,double Body,double Gap);
double Pull(double Cosine,double RadiusRatio,double DistanceRadii);
struct FEncounter
{
    double Ratio=0,ContactSpeed=0,Hours=0,Energy=0,FinalRadius=0;
    double Distance=0,Heat=0;
};
FEncounter Encounter(double RadiusA,double RadiusB,double Fraction);
}
