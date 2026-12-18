#pragma once
#include "Strata.h"

class AGenesis;
class UProceduralMeshComponent;
namespace Biosphere {struct FPlot;}
namespace Celestial
{
struct FTravelRules
{
    double TransferS=11.,BoreMps=3.8,ClearanceM=.19,FlightMps=5.8,TurnDeg=.22;
    double RockOrbitM=78,LandingM=4.,MaxRangeM=4000.,ProbeReachM=38.;
    double SkinSmoothing=.76,CornerNoiseM=.096;
    double LiftEnd=.17,Flyby=.49,OrbitStart=.74,Hover=.84;
    double DepartureRadii=2.6,FlybyRadii=4.2,OrbitPitchDeg=29,OrbitSweepDeg=103;
    double DrillLeadM=1.6,ExitM=5;
    double DepartureFraction=.36,FlybyHold=.064,ShiftSpeedFactor=4.;
    double MoonDatum=.04;
    double ShellDistance=168000,AUtoM=149597870700.;
};
inline constexpr FTravelRules Rules{};

struct FMoonRelief
{
    struct FBasin {FVector Centre;double Radius;};
    FBasin Basins[16];
    FVector Tone,Axis;
    explicit FMoonRelief(uint32 Seed);
    double Height(FVector Direction,double& Rock,FVector& Normal) const;
};

struct FFace
{
    FVector A,B,C;
    int Cell=INDEX_NONE;
};
struct FContact
{
    double Distance;
    int Cell=INDEX_NONE;
};
// Coordinates are metres in a fixed tangent frame. The parent renderer and the
// drill use the same outward faces, even when the camera is inside a chamber.
struct FVisit
{
    Strata::EBody Kind=Strata::EBody::Ground;
    FVector ReturnAxis,ReturnLight,HomeMoon,Star,Normal,Anchor,Eye,Sun;
    double ReturnHeight=0,ReturnHeading=0,ReturnPitch=0,HostRadius=0,MoonRadius=0;
    FQuat Frame,View,StartView,BodyToHost=FQuat::Identity;
    bool Departed=false;
    FVector Origin=FVector::ZeroVector;
    FVector Waypoint,ExitPoint;
    TSharedPtr<Biosphere::FPlot> HomePlot;
    int MoonSlot=0,Selected=INDEX_NONE;
    double Transfer=0,Range=0,BoreTime=0;
    bool Paused=false,Chart=false,Streaming=false,Boring=false,Airless=false;
    TOptional<FMoonRelief> Relief;
    TArray<FFace> Faces;
    TArray<double> Roof;
    FVector2D Pointer=FVector2D::ZeroVector;
    bool Rock() const{return Kind==Strata::EBody::Belt;}
    bool Remote() const{return Kind!=Strata::EBody::Ground;}
    double Mask(FVector Position) const;
    double HeightAt(double X,double Y) const;
    void Rebuild(AGenesis& P);
    FContact Cast(FVector Start,FVector Direction,double MaxM) const;
    bool Passable(const AGenesis& P,FVector Point) const;
    void Place(AGenesis& P,double T);
    void Show(AGenesis& P);
    void Step(AGenesis& P,double Dt);
    bool Dig(AGenesis& P);
    bool Move(const AGenesis& P,FVector Delta);
};
}
