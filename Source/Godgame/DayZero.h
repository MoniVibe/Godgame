#pragma once
#include "Genesis.h"

namespace Nursery
{
// Epochs are fractions of the flight or of the formation interval as marked.
// Weights represent fractions of a local feeding zone, not individual grains.
struct FRecipe
{
    double DurationS=30, ApproachAt=.56, OrbitAt=.73, SeekStep=.035;
    double Collapse=.14,Ignition=.31,StarFed=.45,FirstCore=.37,LastCore=.94,Clearing=.88;
    double RevealAt=.835, MoltenUntil=.31, CooledAt=.87, LandingTiltDeg=9.;
    double DisplayYears=1.12, StartPitchDeg=51, EndPitchDeg=26, SweepDeg=37;
    int ParcelsPerZone=760, GasStreams=2700;
    double ZoneFraction=.38, InnerIceAU=.78, OuterIceAU=1.83,IceDeliveryM=1450;
    double MassSpread=.24, OrbitSpread=.12, SpinSpreadDeg=8,HeatSpread=.09;
    double SettlingWidth=.046, CaptureSpan=.11;
    double GrainRadiusAU=.0048, KnotRadiusAU=.019;
};
inline constexpr FRecipe Rules{};

struct FBrushRules
{
    double Epoch=.5,StepSeconds=1./120.,MaxFrameS=.1;
    double MinRadiusAU=.14,MaxRadiusAU=1.35,DefaultAU=.66,Strength=.78;
    double GravityAUPerS2=15.,DragPerS=4.5,GrabRatePerS=18.,MaxSpeedAUPerS=4.5;
    double ClockPerS=.52,MaxReachOuter=1.24,MinReachInner=.54,StopAUPerS=.002;
    double CursorAUPerS=1.8,SliderStep=.05,WakeSeconds=.54,TrailS=.039;
    int UndoLimit=10;
};
inline constexpr FBrushRules Brush{};
struct FFieldRules
{
    int Limit=8;
    double BurstRate=4.,StopAt=.75,CoreAU=.105;
    double MinCoreFraction=.005,MaxCoreFraction=.0125;
    double SlingRadii=42.,MinOrbitRadii=26.,MaxOrbitRadii=55.,ClearanceRadii=5.;
    double DefaultPull=.94,MaxPull=1.48,DragHeight=.24,PullStep=.02;
    double Zoom=.68,TransferS=3.,SweepS=5.,DiveS=6.,DiveMapFraction=.31,Revolutions=1.15;
    double StartDeg=90.,GravitySI=6.67430e-11;
    double BreakRadii=2.44,HitPull=.20,GrazePull=.29;
    double FallS=3.6,DebrisS=4.6,VistaS=4.2;
    double RingHalfWidth=.17,ShearTurns=2.7,RingViewLatitudeDeg=42.,RingViewHeightM=22.,RingLookDownDeg=8.;
    int RingBands=68,ArcSteps=180,Fragments=1900;
    double BasinPerMoon=1.78,ViewRimFraction=.96,CraterViewHeightM=3600.,CoolingDays=120.;
    double EncounterFovDeg=35.,CraterLookDownDeg=8.,VistaPanDeg=12.,VistaSpanDays=.012;
    const TCHAR* MoonName=TEXT("Lyra");
};
inline constexpr FFieldRules Fields{};
// Game-scale response coefficients. Time is geological except where marked.
struct FSuccessionRules
{
    double FlyInS=4.5,DisasterS=7.,GrowthS=12.,StartAnomaly=.954;
    double WitnessHeightM=92.,CoastReachM=650.,LookDownDeg=10.;
    double FastForwardMyr=5.,YearsPerMyr=1.e6,DaysPerYear=365.25;
    double FullLossChord=.43,StripFraction=.68,RegasMyr=1.4,AshMyr=.075;
    double PioneerMyr=.091,ForestMyr=1.15,FaunaMyr=1.48;
    double WaveHeightM=171.,WaveSpeedMps=210.,FadeKm=6400.;
    double MinRefugeHeightM=85.,MinRefugeRain=.18,MinRefugeShare=.0024,AshCoolingK=26.;
    double MinSeparationRad=.51,MaxSeparationRad=.86,LandingHeightM=17.;
    double CoastLookS=2.,FreezeLagYears=10.,LandwardM=265.;
    int LifePerFrame=3;
    double SettleFraction=.76,InlandTurnDeg=152.;
    int SurveyPoints=3600,ShoreSamples=1200,SuccessionSteps=22;
};
inline constexpr FSuccessionRules Recovery{};
struct FField
{
    FVector2D At;
    double Radius,Strength;
    bool Clock,Inverse;
    double ClockRate() const{
        return Inverse?1.+Strength*(Fields.BurstRate-1.):FMath::Max(0.,1.-Strength/Fields.StopAt);
    }
};
enum class ETouch : uint8 { Gather, Scatter, Throw, Time };
struct FGrain
{
    FVector2D XY=FVector2D::ZeroVector,Velocity=FVector2D::ZeroVector,Offset=FVector2D::ZeroVector;
    double Wake=0;
    bool Loose=false,Held=false,Moved=false,Satellite=false;
};
struct FParcel
{
    double RadiusAU,Weight,Ice;
    float Angle,HeightAU,End,Light;
    int Zone;
    FGrain Grain;
};
struct FZone
{
    double Total=0,Locked=0,Ice=0,MassFactor=0,Moment=0;
    double Fraction() const{return Total>0?Locked/Total:0.;}
};
struct FCloud
{
    TArray<FParcel> Stream;
    TArray<FZone> Zones;
    TArray<FOrbitRecipe> Worlds,Profiles;
    bool Sculpting=false;
    double Phase=0,Fire=0,Mist=1,Gathered=0,Gas=0,GasLocked=0;
    uint32 Pattern=0;
    void Generate(const TArray<FOrbitRecipe>& Template,int Seed);
    void Weigh();
    FVector Point(const FParcel& Q,const AGenesis& P,double Drift) const;
    void Resolve(double Fraction);
    void Render(AGenesis& P) const;
};

struct FStroke
{
    TArray<FParcel> Stream;
    TArray<FField> Pins;
};
struct FBrush
{
    ETouch Tool=ETouch::Gather;
    double Radius=Brush.DefaultAU,Strength=Brush.Strength,Debt=0;
    FVector2D Cursor=FVector2D::ZeroVector;
    bool Visible=false,Down=false,Virtual=false;
    int Slider=0,Affected=0;
    TArray<FStroke> Undo;
    TArray<FField> Pins;
    FString Notice;
    TArray<FOrbitRecipe> Original;
    TArray<double> OriginalMass;
    void Open(AGenesis& P);
    void Remember(const FCloud& C);
    void Pin(AGenesis& P,FVector2D At,bool Clock,bool Inverse);
    void Unpin(AGenesis& P,FVector2D At);
    int Core(const FCloud& C,TArray<int>* Selection=nullptr) const;
    bool Condense(AGenesis& P);
    void Stroke(AGenesis& P,FVector2D At,bool Press,bool Reverse,double Dt);
    void Restore(AGenesis& P,bool Reset);
    void Close(AGenesis& P,bool Resume);
    void Input(AGenesis& P,APlayerController& PC,double Dt);
    void Draw(AGenesis& P,Illumination::FSheet& UI) const;
};
enum class EStage { Idle, Transfer, Aim, Orbit, Fall, Breakup, Dive, Vista, Flood, Regrowth };
enum class EFate { Blocked, Orbit, Impact, Ring };
struct FSling
{
    EStage Stage=EStage::Idle;
    double ArrivalHeading=0.,SourceRadiusKm=0.;
    double Clock=0.,Pull=Fields.DefaultPull,Mass=0.,Ice=0.,StartDay=0.,CoastSpan=0.;
    FVector Shore=FVector::ZeroVector;
    FVector2D Anchor=FVector2D::ZeroVector;
    bool Drawing=false;
    bool Active() const{return Stage!=EStage::Idle;}
    double Orbit() const{return Fields.SlingRadii*Pull*Pull;}
    EFate Fate=EFate::Blocked;
    double Near() const{return Orbit()/(2.-Pull*Pull);}
    EFate Predict(const FOrbitRecipe& D) const;
    bool Miss() const{return Fate==EFate::Ring||Fate==EFate::Impact;}
    FMoonRecipe Cargo;
    FVector Inbound(const FOrbitRecipe& D,double T,double* Days=nullptr) const;
    static FVector MapFall(FVector Relative,double Ratio,double Zoom);
    void ResolveMiss(AGenesis& P);
    void FrameDebris(AGenesis& P,double Down) const;
    double Unfold() const{return Stage==EStage::Flood?FMath::Min(1.,Clock/Fields.DebrisS):Stage==EStage::Breakup?FMath::Min(1.,Clock/Fields.DebrisS):1.;}
    bool Release(AGenesis& P,bool FromGround=false);
    bool Ground=false;
    FVector StrikeAxis=FVector::ZeroVector;
    double DaylightDays=0.,ArrivalS=0.,FloodMetres=0.,SurgeM=0.,OrbitT=0.;
    int LastGrowth=-1;
    FWorldState CoastClimate;
    TArray<uint64> LifeQueue;
    void RenewLife(AGenesis& P);
    void SelectCoast(AGenesis& P);
    void Witness(AGenesis& P,double T);
    void SurveyLife(AGenesis& P,FLunarDebris& Event);
    void AdvanceSurface(AGenesis& P);
    void DrawSurface(AGenesis& P,Illumination::FSheet& UI) const;
    void Cancel(AGenesis& P);
    void Input(AGenesis& P,APlayerController& PC,double Dt);
    void Advance(AGenesis& P,double Dt);
    void Draw(AGenesis& P,Illumination::FSheet& UI) const;
};
// Swap the two star maps, including local progression, without replacing
// either system's sites or planting the old garden in a different landscape.
struct FSession
{
    FCloud Cloud;
    FBrush Hand;
    FSling Sling;
    bool Landed=false;
    TArray<FOrbitRecipe> Worlds;
    TArray<double> Tilts;
    TMap<int,TSharedPtr<Botany::FForest>> Gardens;
    TArray<Primordial::FWorldLife> Tides;
    TMap<int,TSharedPtr<Biosphere::FRangeMap>> Ranges;
    Strata::FSurvey Mines;
    double Age=0,Day=0,Power=1,Pitch=28,Yaw=0;
    int Seed=0,Focus=0,Rate=1,Pouch=-1,Source=-1;
    bool Stopped=false;
    double Time=0,EndDay=0,EndAge=0,EndPower=1;
    bool Paused=false,Reverse=false;
    int Target=0;
    void Switch(AGenesis& P);
};
}
