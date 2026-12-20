#pragma once
#include "CoreMinimal.h"
#include "OrganTraits.h"

namespace Biosphere
{
// Game physiology, with time in system days and capacity in fractions.
enum class ECase : uint8 { Wound, Fever, Loss, Grace };
struct FOrganRule
{
    const TCHAR* Name;
    double RecoveryDays;
    int Fore=0,Side=0;
    const TCHAR* Illness=nullptr;
    double Days=0;
    float Severity=0;
};
inline constexpr FOrganRule Organs[]={
    {TEXT("Heart"),18},{TEXT("Lungs"),12,0,0,TEXT("Mist fever"),9,.58f},{TEXT("Stomach"),8,0,0,TEXT("Ash bloat"),6,.47f},
    {TEXT("Left foreleg"),24,1,-1},{TEXT("Right foreleg"),24,1,1},
    {TEXT("Left hindleg"),24,-1,-1},{TEXT("Right hindleg"),24,-1,1}
};
struct FVitalRules
{
    int MaxCases=32,MaxMarked=12,AdultYears=14;
    double ReviewDays=3;
    float Injury=.72f,Scar=.08f,MissingCost=.38f;
    double StraggleM=6,CameraM=6.4,AimM=1.57,PanelOffset=.14;
};
inline constexpr FVitalRules VitalLaw{};
struct FBodyEvent
{
    double Day;
    int Organ;
    ECase Kind;
};
struct FOrganState
{
    float Injury=0,Sickness=0;
    bool Scar=false,Missing=false;
    float Capacity() const{return Missing?0.f:(1.f-FMath::Max(Injury,Scar?VitalLaw.Scar:0.f))*(1-Sickness);}
};
struct FVitalBody
{
    FOrganState Parts[UE_ARRAY_COUNT(Organs)]{};
    float Stamina=1,Walk=1;
    bool Marked=false,Expired=false,Blessed=false;
    int Records=0;
    void Evaluate(const FOrganKit& Kit={});
    const TCHAR* Condition(int Index) const;
};
// Fast local encounters use fractional condition and accelerated seconds.
enum class EImpact:uint8 { Tear,Blunt,Claw };
enum class EAwareness:uint8 { Clear,Dazed,Staggered,Stunned,Unconscious,Dead };
struct FTraumaRule
{
    const TCHAR* Wound;
    double HideFactor,BoneFactor,Pain,BleedPerS,Shock,StunS;
};
inline constexpr FTraumaRule TraumaRules[]={
    {TEXT("Tear"),1.,.85,.57,.115,.26,.22},
    {TEXT("Bruise"),.23,1.65,.41,0.,.96,.95},
    {TEXT("Claw"),.84,.88,.5,.081,.34,.3}
};
struct FTraumaLaw
{
    // Loss of footing from one wound. Recovery protects against chained delays.
    double StaggerAt=.23,StaggerS=.18,StaggerPerSeverityS=.62,FootingS=.72;
    double DazeAt=.21,StunAt=.32,BlackoutAt=.79,CollapseBlood=.32;
    double PainFadePerS=.044,ShockFadePerS=.21,ClotPerS=.0045;
    double PainDrag=.31,DazePace=.66,DazeSight=.65,LostBloodDrag=.48;
};
inline constexpr FTraumaLaw TraumaLaw{};
enum class EBloodView:uint8 { Full,Reduced,Off };
struct FFluidLaw
{
    int MaxWounds=5,MaxTraces=96;
    double FlinchS=.32,ScabS=6,ScarS=18,WaterLifeS=6,GroundLifeS=23;
    double CellM=2.5,SmellM=9.,WashRate=5,Fade=.004;
    static constexpr int SourcesPerCell=6;
    int MaxTracks=768,SniffSteps=8; // sample ground every 0.4 s at the standard encounter step
    double TrackStrideM=1.,TrackLifeS=12.,TrackReachM=6.,UpwindFraction=.5;
    double SwimHide=.08,SwimBone=.25,BiteForce=.45,SlipForce=.28,SlipDelayS=2.1;
    double KnockMps=2.2,WakeFraction=.13,MinLoss=.00001;
    FVector2D Current{.16,.08},Breeze{.32,-.09};
};
inline const FFluidLaw Fluid{};
struct FIchor { FColor Colour; float Glow; };
inline const FIchor Pigments[]={{{127,12,27},0},{{147,13,36},0},{{13,135,200},.38f}};
struct FLesion
{
    FVector2D Direction;
    float Site,Side,Depth,Size,Age;
    int Part;
    EImpact Type;
    FColor Tint(uint8 Pigment)const;
};
struct FStain
{
    FVector2D At,Velocity;
    uint32 Source;
    float Volume,Age;
    uint8 Pigment;
    bool Wet;
};
struct FGroundMark
{
    FVector2D At;
    uint32 Source;
    float Scale,Jaw,Age;
};
struct FBloodField
{
    FVector2D Breeze=Fluid.Breeze; // local m/s in the plane of the encounter
    TArray<FStain> Drops;
    TArray<FGroundMark> Tracks; // oldest first, independent of shed volume
    void Track(uint32 Source,FVector2D From,FVector2D To,double Scale,double Jaw);
    double Dispersed=0;
    void Age(double Dt,bool Rain);
    void Shed(uint32 Source,FVector2D At,FVector2D Velocity,double Loss,bool Wet,uint8 Pigment);
};
struct FScentGrid
{
    struct FCell { FVector2D At{0,0}; double Strength=0;uint32 Source=MAX_uint32; };
    TMap<FIntPoint,FCell> Cells;
    struct FReading { FCell Danger,Quarry; };
    using FMarks=TArray<FGroundMark,TInlineAllocator<FFluidLaw::SourcesPerCell>>;
    TMap<FIntPoint,FMarks> Ground;
    FReading ReadTracks(FVector2D At,uint32 Ignore,double Scale,double Jaw)const;
    FVector2D Wind;
    explicit FScentGrid(const FBloodField& Field,bool ReadGround=true);
    FCell Sense(FVector2D At,uint32 Ignore)const;
};
struct FTrauma
{
    TArray<FLesion> Wounds;
    double Recoil=0;
    FVector2D Kick{0,0};
    void Startle(FVector2D Direction,double Strength);
    double Blood=1,Pain=0,Bleed=0,Shock=0,Stun=0,Stagger=0,Footing=0;
    EAwareness State() const;
    bool Disabled() const{return State()>=EAwareness::Stunned;}
    double Pace() const;
    void Advance(double Dt);
    double Receive(FVitalBody& Body,int Part,EImpact Type,double Force,double Hide,double Bone,FVector2D Direction=FVector2D(1,0),double Site=.5,double Side=1);
};
// Why an animal died. Starved, Natural (age and accident), Wounds, Taken (by
// a hunter from outside the range) and Removed (a god's act) are written by
// the live range; Drought by the older family model.
enum class ELoss:uint8 {None,Predation,Drought,Starved,Natural,Wounds,Taken,Removed,Count};
inline const TCHAR* LossName(ELoss Cause)
{
    switch(Cause){
    case ELoss::Predation:return TEXT("Predators");
    case ELoss::Drought:return TEXT("Drought");
    case ELoss::Starved:return TEXT("Hunger");
    case ELoss::Natural:return TEXT("Age and illness");
    case ELoss::Wounds:return TEXT("Wounds");
    case ELoss::Taken:return TEXT("Hunters");
    case ELoss::Removed:return TEXT("A god");
    default:return TEXT("Death");
    }
}
struct FPatient
{
    int Slot=-1;
    float Thrift=0;
    TArray<FBodyEvent> Events;
    double DeathDay=DBL_MAX;
    ELoss Cause=ELoss::None;
    FVitalBody At(double Day,double YearDays) const;
    bool Record(FBodyEvent Event,double YearDays);
};
}
