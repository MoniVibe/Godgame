#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrbitMotion.h"
#include "Firmament.h"
#include "Ecology.h"
#include "Strata.h"
#include "CelestialTerrain.h"
#include "Migration.h"
#include "FirstDay.h"
#include "FirstTide.h"
#include "Blessing.h"
#include "Dusk.h"
#include "Chimes.h"
#include "Illumination.h"
#include "Genesis.generated.h"

namespace Nursery {struct FSession;}
namespace Biosphere {struct FWolfLens;}
namespace Biosphere {struct FPackHistory;struct FFolkMap;struct FFolkNear;struct FFolkNearFit;struct FFolkNearEye;}
namespace Coast {struct FPatch;}
class ACameraActor;
class UAudioComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class AHearthHUD;

// Integer addresses do not change when the camera or the display scale moves.
struct FGlobeTile
{
    FVector Origin;
    UProceduralMeshComponent* Mesh=nullptr;
    uint32 Used=0;
    TArray<FVector> Sightings;
    TArray<Biosphere::FSeedling> Plants;
    TArray<Biosphere::FDeposit> Deposits;
    TArray<FSphere> Blocks;
    TArray<FVector> Shoots;
    TArray<int> Sectors;
    TArray<FColor> GroundTint;
    TArray<float> ShoreCover;
    FColor PlantTint(int I,const Botany::FForest& Stand) const;
};
struct FSurfaceSample
{
    double Height=0;
    float Rain=0,Ice=0,Cloud=0,Rock=0,Patch=0,Frost=0,Scar=0;
    float River=0,LakeM=0,Delta=0,CutM=0;
    float Vent=0,Vein=0;
    float BasinRange=-1;
    Biosphere::EZone Zone=Biosphere::EZone::Barren;
    const Biosphere::FHabitat& Habitat() const{return Biosphere::Rule(Zone);}
    double SurfaceHeight() const{return FMath::Max(0.,Height+LakeM);}
    bool Freshwater() const{return LakeM>.25f||River>.32f;}
    FColor Color;
};
struct FSampleGrid
{
    int Face,Level,X,Y,Cells;
    struct FPoint {FVector D;FSurfaceSample Surface;};
    TArray<FPoint> Points;
};
USTRUCT()
struct FMoonRecipe
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FString Name;
    UPROPERTY(EditAnywhere) double RadiusRatio=.25;
    UPROPERTY(EditAnywhere) double OrbitRadii=30;
    UPROPERTY(EditAnywhere) double PeriodDays=21;
    UPROPERTY(EditAnywhere) double InitialDeg=0;
    UPROPERTY(EditAnywhere) double InclinationDeg=0;
    UPROPERTY(VisibleAnywhere) double DiskMass=0;
    UPROPERTY(VisibleAnywhere) double IceMass=0;
};
// Debris remains with the host across map swaps. Distances are in host radii.
struct FLunarDebris
{
    double Mass=0.,Ice=0.,RingRadius=0.,BasinChord=0.,Date=0.;
    double EpochMyr=0.,Severity=0.,Wet=0.;
    uint32 NativeMask=0,LostMask=0;
    FVector Site=FVector::ZeroVector;
};
// A star has one ordered catalogue. Distances and heat budgets are authored,
// while each state below is re-evaluated from the common age and light.
USTRUCT()
struct FOrbitRecipe
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FString Name;
    UPROPERTY(EditAnywhere) int32 SeedOffset=0;
    UPROPERTY(EditAnywhere) double OrbitAU=1;
    UPROPERTY(EditAnywhere) double RadiusKm=6371;
    UPROPERTY(EditAnywhere) double SeaDatumM=0;
    UPROPERTY(EditAnywhere) double InitialHeat=1;
    UPROPERTY(EditAnywhere) double CoolingMyr=1000;
    UPROPERTY(EditAnywhere) double ResidualHeat=0;
    UPROPERTY(EditAnywhere) double BlanketK=33;
    UPROPERTY(EditAnywhere) double Eccentricity=0;
    UPROPERTY(EditAnywhere) double InitialDeg=0;
    UPROPERTY(EditAnywhere) double InclinationDeg=0;
    UPROPERTY(EditAnywhere) double TiltDeg=23.4;
    UPROPERTY(EditAnywhere) double SpinHours=24;
    UPROPERTY(EditAnywhere) double SpinDeg=0;
    UPROPERTY(EditAnywhere) TArray<FMoonRecipe> Moons;
    FLunarDebris Debris{};
};

struct FWorldState
{
    double AirFraction=1.,Canopy=1.,Fauna=1.,DustLoad=0.,SinceMyr=0.;
    double Flux=1,Heat=0,Activity=0,Molten=0,MeanC=15,Freeze=0,Steam=0,Humidity=1;
    double StrikeNumber=0,Flash=0;
    double StrikeAge=0;
    double AirColumn=0,Shield=0,Wind=0,Storm=0,Aurora=0,OvalSin=0,LocalTurns=0;
    FVector Front=FVector::ForwardVector,MagneticPole=FVector::UpVector;
    FString Description() const;
};

UCLASS()
class AGenesis : public AActor
{
    GENERATED_BODY()
public:
    AGenesis();
    double UITime=0,UIAge=0;
    int32 UIContext=-1;
    mutable Illumination::FTargets HUDTargets;
    void ReadHUD(APlayerController& PC,float Dt);
    bool UIPressed(const APlayerController& PC,FKey Key) const;
    bool UIDown(const APlayerController& PC,FKey Key) const;
    bool OverHUD() const{return HUDTargets.Blocked();}
    bool Expanded=false,ReducedMotion=false,Divine=false;
    void AdvanceUI(double Dt);
    bool Twilight=false;
    double DreamStart=0,DreamFraction=0,DreamSpeed=0,DreamFlank=1;
    bool DreamPaused=false;
    int DreamRate=1;
    double AmbienceTime() const;
    double PanVelocity=0,TravelVelocity=0,HeadingDebt=0,PitchDebt=0;
    int MoteCount=0;
    bool BeginTwilight();
    void TwilightCamera(double Fraction);
    void EndTwilight();
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Wisps;
    void RenderWisps();
    void DrawTwilight(AHearthHUD& Hud,int W,int H);
    FChimes Chimes;
    Grace::FTouch Blessing;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> GraceMesh;
    bool BeginBlessing();
    void EndBlessing();
    void TickBlessing(double Dt,FVector2D Cursor,bool Held);
    void DrawGrace(AHearthHUD& Hud,int W,int H);
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UPROPERTY(EditAnywhere,Category="Planet") int32 Seed=48217;
    UPROPERTY(EditAnywhere,Category="Planet",meta=(ClampMin="500",ClampMax="25000",Units="km")) double RadiusKm=6371;
    UPROPERTY(EditAnywhere,Category="Planet",meta=(Units="m")) double SeaLevel=0;
    UPROPERTY(EditAnywhere,Category="Planet",meta=(ClampMin="0.01",ClampMax="4")) float Relief=1;
    UPROPERTY(EditAnywhere,Category="Planet",meta=(ClampMin="0.05",ClampMax="4")) float ContinentFrequency=1;
    UPROPERTY(EditAnywhere,Category="Planet",meta=(ClampMin="0.01",ClampMax="1")) float TreeDensity=.31f;
    UPROPERTY(EditAnywhere,Category="Detail",meta=(ClampMin="8",ClampMax="48")) int32 Cells=24;
    UPROPERTY(EditAnywhere,Category="Detail",meta=(ClampMin="1.4",ClampMax="5")) float Refinement=2.45f;
    UPROPERTY(EditAnywhere,Category="Flight",meta=(Units="m",ClampMin="1.5")) double FloorMetres=2.8;
    UPROPERTY(EditAnywhere,Category="Flight") float LandingTilt=76;
    UPROPERTY(EditAnywhere,Category="Flight") float FlightSeconds=18;
    UPROPERTY(EditAnywhere,Category="Flight",meta=(ClampMin="0",Units="m")) double LandingClearingM=13;
    UPROPERTY(EditAnywhere,Category="Flight") float WheelFactor=1.62f;
    UPROPERTY(EditAnywhere,Category="Geology",meta=(ClampMin="24",ClampMax="160")) int32 SurveyCells=96;
    UPROPERTY(EditAnywhere,Category="Geology",meta=(ClampMin="0",ClampMax="250")) int32 ImpactCount=64;
    UPROPERTY(EditAnywhere,Category="Geology") FVector2D BasinRadiusKm=FVector2D(340,1320);
    UPROPERTY(EditAnywhere,Category="Geology") double ExcavationDepthFraction=.008;
    UPROPERTY(EditAnywhere,Category="Geology") double UpliftMetresPerMyr=16;
    UPROPERTY(EditAnywhere,Category="Geology") double ErosionFractionPerMyr=.0038;
    UPROPERTY(EditAnywhere,Category="Geology") double WeatheringMyr=190;
    UPROPERTY(EditAnywhere,Category="Geology",meta=(ClampMin="0.01")) double EpochMyr=10;
    UPROPERTY(EditAnywhere,Category="Geology",meta=(ClampMin="1")) double UpliftCycleMyr=1200;
    UPROPERTY(EditAnywhere,Category="Geology",meta=(ClampMin="0",ClampMax="1")) double SeaMoistureWeight=.28;
    UPROPERTY(EditAnywhere,Category="Geology",meta=(ClampMin="0",ClampMax="1")) double MoistureRetentionPerCell=.78;
    UPROPERTY(EditAnywhere,Category="Geology") double HighlandMetres=1800;
    UPROPERTY(EditAnywhere,Category="Geology") double LowlandMetres=1200;
    UPROPERTY(EditAnywhere,Category="Geology") double MoistLowlandThreshold=.52;
    UPROPERTY(EditAnywhere,Category="Geology") double LowlandFrostLimit=.71;
    UPROPERTY(EditAnywhere,Category="Geology") double LabSeconds=18;
    UPROPERTY(EditAnywhere,Category="Water",meta=(ClampMin="0")) double RunoffMetresPerMyr=14;
    UPROPERTY(EditAnywhere,Category="Water",meta=(ClampMin="1")) double BankfullAreaKm2=95000;
    UPROPERTY(EditAnywhere,Category="Water",meta=(ClampMin="0")) double FluvialCutPerMyr=.012;
    UPROPERTY(EditAnywhere,Category="Water",meta=(ClampMin="0.01")) double DeltaDecayMyr=90;
    UPROPERTY(EditAnywhere,Category="Water",meta=(ClampMin="0")) double LakeLossPerMyr=.025;
    UPROPERTY(EditAnywhere,Category="Water") double PrevailingWindDeg=12;
    UPROPERTY(EditAnywhere,Category="Water",meta=(ClampMin="1")) double RainLiftMetres=1250;
    UPROPERTY(EditAnywhere,Category="Water",meta=(ClampMin="1",ClampMax="32")) int32 RainFetchCells=10;
    bool Watershed=false;
    FVector WatershedAxis=FVector::ZeroVector;
    UPROPERTY(EditAnywhere,Category="System") TArray<FOrbitRecipe> SolarWorlds;
    UPROPERTY(EditAnywhere,Category="System") double InitialAgeMyr=400;
    UPROPERTY(EditAnywhere,Category="System") double AgeStepMyr=250;
    UPROPERTY(EditAnywhere,Category="System") double StarStep=.15;
    UPROPERTY(EditAnywhere,Category="System") double ReferenceTemperatureK=255;
    UPROPERTY(EditAnywhere,Category="System") double MagmaWarmingK=170;
    UPROPERTY(EditAnywhere,Category="System") FVector2D IceRangeC=FVector2D(-42,8);
    UPROPERTY(EditAnywhere,Category="System") FVector2D VaporRangeC=FVector2D(55,110);
    UPROPERTY(EditAnywhere,Category="System") FVector2D MeltHeatRange=FVector2D(.78,1.05);
    UPROPERTY(EditAnywhere,Category="Orbits") double StarMassSolar=1;
    UPROPERTY(EditAnywhere,Category="Orbits") double DaysPerSecond=5;
    UPROPERTY(EditAnywhere,Category="Orbits") double TransferSeconds=5;
    UPROPERTY(EditAnywhere,Category="Orbits") double SeasonalRangeC=44;
    UPROPERTY(EditAnywhere,Category="Orbits") int32 BeltCount=1250;
    UPROPERTY(EditAnywhere,Category="Orbits") double BeltInnerAU=1.51;
    UPROPERTY(EditAnywhere,Category="Orbits") double BeltOuterAU=1.69;
    UPROPERTY(EditAnywhere,Category="Sky") double WindCycleDays=27.;
    UPROPERTY(EditAnywhere,Category="Sky") double WindStrength=1.;
    UPROPERTY(EditAnywhere,Category="Sky") double MagneticTiltDeg=11.;
    UPROPERTY(EditAnywhere,Category="Sky") FVector2D OvalLatitudeDeg=FVector2D(57,72);
    UPROPERTY(EditAnywhere,Category="Sky") FVector2D ConvectionRangeC=FVector2D(-4,26);
    UPROPERTY(EditAnywhere,Category="Sky") double FrontRadiusKm=780.;
    UPROPERTY(EditAnywhere,Category="Sky") double FrontDriftDegPerDay=1.2;
    UPROPERTY(EditAnywhere,Category="Sky") double FrontLongitudeDeg=142.;
    UPROPERTY(EditAnywhere,Category="Sky") double FlashesPerRotation=38.;
    UPROPERTY(EditAnywhere,Category="Sky") double RotationSeconds=180.;
    UPROPERTY(EditAnywhere,Category="Sky",meta=(ClampMin="0",ClampMax="1")) float ThunderVolume=.65f;
    TWeakObjectPtr<UAudioComponent> Thunder;
    UPROPERTY(EditAnywhere,Category="Detail",meta=(ClampMin="32",ClampMax="240",Units="m")) double ShadowSpanM=108;
    UPROPERTY(EditAnywhere,Category="Detail",meta=(ClampMin="0",ClampMax="2")) float SkyBloom=.73f;
    TSharedPtr<Coast::FPatch> Surf;
    UPROPERTY() TObjectPtr<UTexture2D> SurfMap;
    void UpdateSurf();
    double WaterLevel(FVector Point) const;
    FVector InlandDirection() const;
    UPROPERTY() TObjectPtr<UTexture2D> ShadowDepth;
    FVector ShadowAnchor=FVector::ZeroVector,ShadowSun=FVector::ZeroVector;
    void UpdateShade();
    Strata::FSurvey Mines;
    TSharedPtr<Celestial::FVisit> VisitSite;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Crust;
    bool TravelTo(Strata::EBody Kind,bool Direct=false);
    void LeaveBody();
    void TickBody(APlayerController& PC,float Dt);
    void DrawBody(AHearthHUD& Hud,int Width,int Height);
    void StreamTerrain();
    void TickMine(APlayerController& PC,float Dt);
    void DrawMine(AHearthHUD& Hud,int Width,int Height);
    void CloseMine();
    TSharedPtr<Biosphere::FPlot> Plot;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Wildlife;
    TMap<int32,TSharedPtr<Biosphere::FRangeMap>> Ranges;
    TSharedPtr<Biosphere::FRangeMap> Migration;
    Biosphere::EAtlas Atlas=Biosphere::EAtlas::Off;
    int Follow=-1,Picked=0;
    int PatientSlot=-1,PartIndex=0;
    void Examine(FKey Key);
    int FamilyRoot=-1;
    double ReturnStart=0,ReturnPhase=-1;
    void SeekReturn(double Phase);
    TSharedPtr<Biosphere::FDayWatch> DayWatch;
    TSharedPtr<Biosphere::FPackHistory> PackHistory;
    TSharedPtr<Biosphere::FDayWatch> ParkedWatch;
    TSharedPtr<Biosphere::FPlot> ParkedPlot;
    int ParkedSeed=0,ParkedWorld=-1;
    void ParkFirstDay();
    bool BeginFirstDay();
    bool OpenFamily(const FString& File);
    void SaveFamily();
    void FamilyView();
    void DrawFamily(AHearthHUD& Hud,int W,int H);
    void SeekFirstDay(double Seconds);
    void DrawFirstDay(AHearthHUD& Hud,int W,int H);
    void DrawBodyBook(AHearthHUD& Hud,int W,int H);
    double MarchTime=0;
    bool Descending=false,AnnualView=false,PackView=false;
    TSharedPtr<Biosphere::FWolfLens> WolfLens;
    bool WatchWolf(uint64 BirthKey=0);
    bool WolfAction(FKey Input);
    void TickWolf(APlayerController& PC,float Dt);
    void ResolveWolf();
    void DrawWolf(AHearthHUD& Hud,int W,int H);
    int FollowedWolfSlot() const;
    void WatchYear();
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Migrants;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> WalkFrames;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Walkers;
    TArray<FVector3f> HerdDepth;
    TArray<uint32> HerdFaces;
    int WalkerCount=0;
    int HerdDrawn=0,HerdReview=0,HerdTriangles=0;
    FVector HerdOrigin=FVector::ZeroVector;
    TMap<int,TSharedPtr<Botany::FForest>> Gardens;
    TArray<Primordial::FWorldLife> Tides;
    TSharedPtr<Botany::FForest> Forest;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Grove;
    FVector GroveBase=FVector::ZeroVector;
    TArray<FVector> GroveCrowns;
    int GroveBank=-1;
    float GroveCover=-1.f;
    int SeedPouch=-1,SeedWorld=-1,PlantFocus=-1,GroveCount=0,PaintAge=-1;
    bool Gardening=false,GardenPaused=false,ReverseGarden=false;
    double GardenSeconds=0,GardenFraction=0;
    Botany::EView GardenView=Botany::EView::Rise;
    FString GardenNotice;
    bool OpenGarden();
    bool OpenLakes();
    Primordial::FPondView PondLens;
    double SurfaceGravity() const;
    Primordial::FShorePose ShorePose(int BasinIndex) const;
    bool OpenPond();
    void PondTick(double Seconds,double Scroll=0.);
    void PondAction(FKey Key);
    void DrawPond(Illumination::FSheet& UI);
    void LakeTick(double Seconds,bool Siphon,bool Pour,bool Travel);
    void LakeCamera();
    void DrawLakes(Illumination::FSheet& UI);
    void RenderLake(int Site,TConstArrayView<FVector> Trees);
    int Bank=0,WaterGesture=0;
    TSharedPtr<Primordial::FTrial> Microcosm;
    bool BeginTide();
    void TideTick(double Seconds);
    void TideAction(FKey Key);
    void DrawTide(Illumination::FSheet& UI);
    TSharedPtr<Botany::FRadiation> Radiation;
    bool BeginRadiation(bool WithWolves=false);
    void SelectColony(int Index);
    void RadiationTick(double Seconds);
    void RadiationAction(FKey Key);
    void DrawRadiation(Illumination::FSheet& UI);
    int AncestorSteps=0;
    FVector KinMarker=FVector::ZeroVector;
    bool WatchTrail=false,BookOpen=false,FastYears=false;
    void DrawPedigree(Illumination::FSheet& UI);
    void LakeAction(FKey Key);
    double Crossing=0.,LakeTime=0.;
    UPROPERTY() TObjectPtr<UTexture2D> ReflectionMap;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> LakeMesh;
    void GardenCamera();
    void GardenTick(double Seconds);
    bool GardenAction(int Key);
    void DrawGarden(AHearthHUD& Hud,int W,int H);
    void RenderForest();
    void PrepareRanges();
    void SaveRanges();
    void AdvanceRanges(double Day);
    void SettleRanges();
    void RemoveWolves();
    void RecordEncounter();
    bool LiveRanges=false; // also gates live folk: off under -unattended, so automation never touches the player's saves
    // Folk on the live clock (FolkLive.cpp, FolkView.cpp). Founded once per seed, world, age and star.
    UPROPERTY(EditAnywhere,Category="Folk",meta=(ClampMin="0",ClampMax="400")) int32 FolkVillages=40;
    UPROPERTY(EditAnywhere,Category="Folk",meta=(ClampMin="1",ClampMax="4000")) int32 FolkMembers=250;
    TMap<int32,TSharedPtr<Biosphere::FFolkMap>> Peoples;
    TSharedPtr<Biosphere::FFolkMap> Folk;
    void SettleFolk();
    void AdvanceFolk(double Day);
    void SaveFolk();
    int FolkLiving=0; // planet total, recounted when a local day lands
    int FolkVisit=-1,FolkPerson=-1; // visited village index and journal slot
    bool FolkJournal=false;
    TSharedPtr<struct FFolkPanel> FolkPanel; // panel lines, rebuilt when the visited village changes
    bool VisitVillage(int Index); // -1 for the nearest village
    void PlaceVillageCamera(double Blend);
    void TickVillage(float Dt);
    bool GiveVillage(int Act);
    // The land one can put a hand into (ValeView): the visited village up close, in the round.
    UPROPERTY() TObjectPtr<class AVale> OpenVale;
    bool OpenLand(int Village);
    void CloseLand();
    void NextPerson(int Step);
    const FFolkPanel& BuildVillagePanel();
    void DrawVillage(AHearthHUD& Hud,int W,int H);
    // Folk up close (FolkNear.cpp): one circle per living person of the visited village.
    TSharedPtr<Biosphere::FFolkNear> FolkNear;
    bool FolkClose=true,FolkCirclesOff=false; // close view or overview; circles hidden (frame-cost comparison)
    bool FolkPanels=false;                    // full panels in the close view (folded to slim strips otherwise)
    uint8 FolkTint=2;                         // Biosphere::EFolkTint; the close view opens on what people are doing
    uint8 FolkLines=2;                        // Biosphere::EFolkLines: what the selected person's lines show (L cycles)
    bool FolkHouseShown=false;                     // the selected person's house shows: its tree panel, ground lines and card (B)
    uint8 FolkRate=0;                         // index into FolkNearLaw.DayRates: how fast local days pass in a village (- and =)
    FVector2D FolkAim{0,0};                   // close view aim, metres east and north of the village centre
    double FolkNearMs=0;                      // CPU time of the last close-view step
    void TickFolkNear(float Dt);
    void RenderFolkNear();
    void DrawFolkNear(Illumination::FSheet& UI,float LegendLeft,float LegendRight);
    float DrawFolkHistory(Illumination::FSheet& UI,float X,float Y,float Bottom); // the village's history panel; its right edge
    void DrawFolkTable(Illumination::FSheet& UI,float Left,float Top,float Bottom); // all villages: the table and the planet's dots
    Biosphere::FFolkNearFit FitFolkNear() const;
    FIntPoint FolkFitScreen{0,0};             // screen size the close view was last fitted to
    void EnterFolkClose(bool Doing);          // fit the close view to the village and the open screen; Doing: colour by what people do
    TArray<FBox2D> FolkCovers;  // screen pixels covered by the village's panels in the last drawn frame
    FIntPoint FolkScreen{0,0};  // that frame's size in pixels
    void MeasureFolkNear(int& Circles,int& Under,int& Crowded) const; // circles on screen, under a panel, overlapping another by more than half
    // Watching one person: pick, zoom, pan, follow (FolkNear.cpp, TickVillage).
    bool FolkFollow=false,FolkSteer=false,FolkRefit=false,FolkDragging=false; // following the selected person; the view was steered by hand; fit again once people stand; a press is panning
    FVector2D FolkPointer{-1,-1};             // hover point in pixels (the mouse, or a capture's set point); negative for none
    FVector2D FolkPress{-1,-1},FolkMouse{-1,-1}; // where the left press began, and the pointer last frame
    int FolkHover=-1;                         // slot of the disc under the pointer in the last drawn frame
    double FolkFitHeight=0,FolkNearHeight=0;  // the wheel zooms between these in the close view
    double FolkDrawMs=0;                      // CPU time of the last close-view drawing (discs, rings, lines, tags, legend)
    Biosphere::FFolkNearEye FolkEye(double HeightM,FVector2D Aim) const; // the close-view camera once settled at this height and aim
    FVector2D FolkOpenCentre() const;         // pixels: the middle of the screen's open area
    float FolkOpenTop() const;                // design units: the open area's upper edge
    bool FolkStories=false;                   // the stories-to-watch panel is open (O)
    bool FolkCirclesShown=false;              // the circles panel is open (G)
    uint8 FolkStat=0;
    uint8 FolkSoulAxis=0;                     // the soul axis colour by soul shows (K steps)
    bool FolkSoulShown=false;                 // the village soul panel (M), in the stories' place
    bool FolkHistoryShown=false;              // the village's history panel (Z)
    bool FolkTableShown=false;                // all villages at a glance (T): the table and the villages coloured on the planet
    uint8 FolkMeasure=1;                      // the measure the table sorts and colours by (Q steps; EFolkMeasure)
    bool FolkMeasureUp=false;                 // the table lowest first (X)
    double FolkTableAt=-1;                    // real time the table was last counted
    TArray<TPair<FBox2D,int>> FolkTableHits;  // the table's rows and the planet's dots as last drawn (pixels), and their village
    FBox2D FolkTableBox=FBox2D(ForceInit);    // the table's card as last drawn (pixels): the wheel scrolls it
    int FolkTableFirst=0;                     // the first row shown
    TArray<TPair<double,int>> FolkRateLog;    // each frame's time and the days lived in it, over the last RateWindowSeconds
    double FolkRateAchieved=0;                // local days per real second actually lived over that window
    bool FolkBudgetBound=false;               // the last frame's days were cut by DayBudgetMs
    double FolkDayCarry=0;                    // the part of a day the fast rates owe the next frame
    int32 FolkRateDay=-1;                     // the folk map's day when the rate was last measured
    bool FolkCardSoul=false;                  // the card shows the soul sheet instead of the stat sheet (Y)          // the stat colour by stat shows (folk-stats.json row); N steps it
    void ShowFolkCircle(int Circle);          // fit the close view to a circle's members (follow lets go)
    float FolkStoriesRightU=0;                // design units: the stories panel's right edge as last drawn (0: none)
    FString FolkCaption;                      // a film's caption line at the bottom (empty: none); set by capture watches only
    float FolkCardLeftU=0;                    // design units: the selected person's card's left edge as last drawn (0: none)
    float FolkLegendBottomU=0;                // design units: the close view's legend's lower edge as last drawn
    float FolkOpenBottom() const;             // design units: the open area's lower edge
    bool FolkPanelClick(FVector2D Px);
    bool FolkTreeWheel(FVector2D Px,int Notches); // the wheel over the tree panel zooms it (Notches > 0 in); true if it took the wheel
    int FolkStoryFirst=0;                     // the stories panel's first row shown (the wheel over it scrolls)
    void FolkTreePan(FVector2D DeltaPx);          // a drag on the tree panel moves it sideways
    FVector2D FolkTreePress{-1,-1};               // where a drag on the tree panel began; negative for none        // a click on the tree panel or the leading houses list: true when it took it
    FVector2D FolkFollowAim() const;          // the aim that puts the selected person at the open area's centre
    void FolkShift(FVector2D Pixels);         // slide the close view so the ground moves by -Pixels
    bool WatchMigration(bool Next=false);
    void LeaveMigration();
    void TrackMigration(double Fraction);
    void RenderMigration();
    void DrawAtlas(AHearthHUD& Hud,int W,int H);
    void UpdateEcology();
    void TickEcology(double Dt);
    void DrawEcology(AHearthHUD& Hud,float U,int W,int H);
    void RenderLife();
    void UpdateThunder(bool Discharged);
    void SolveSky(int32 Index);
    void BindSky(UMaterialInstanceDynamic* Material,int32 Index,const FQuat& Rotation=FQuat::Identity);
    bool WatchSky(bool Polar);
    UPROPERTY() TObjectPtr<UTexture2D> StarMap;
    FString CelestialNotice;
    Aurum::FReading Reading;
    Aurum::FSession Observatory;
    Aurum::FReading ReadSky(int World,FVector Observer) const;
    bool WatchHeavens(Aurum::EView View);
    bool FindShore(double MidDay,FVector& Place,double& Span) const;
    FVector ShoreAim() const;
    void LookUp(double Fraction);
    void ReturnFromSky();
    void DrawHeavens(AHearthHUD& Hud,int W,int H);
    void BindHeavens(UMaterialInstanceDynamic* Material,int Index);
    void ShowImpact();
    void BuildStarMap();
    double BasePitch() const;
    UPROPERTY() TObjectPtr<UTexture2D> StarTexture;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> MoonMeshes;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> BeltMesh;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> GlobeMeshes;
    TArray<Aurum::FPose> Poses;
    TArray<double> Tilts;
    TArray<FVector> BodyCenters;
    TArray<double> BodyRadii;
    FVector SunCenter,MapCenter,MapFocus;
    FQuat MapRotation=FQuat::Identity;
    double MapUnits=1,SystemDays=0,MapYaw=0,MapPitch=28,Zoom=0,ZoomGoal=0;
    int32 Destination=2,TimeRate=1;
    Biosphere::EBloodView BloodView=Biosphere::EBloodView::Full;
    void DrawBlood(AHearthHUD& Hud);
    bool CleanView=false;
    bool Survey=false,Guided=false,ClockPaused=false;
    double PaintedDay=0;
    TSharedPtr<Nursery::FSession> Birth;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Dust;
    bool Forming=false,Born=false;
    bool BeginBirth();
    void ReturnToAurum();
    void SeekBirth(double Fraction);
    void TickBirth(APlayerController& PC,double Dt);
    void DrawBirth(AHearthHUD& Hud);
    void DrawStar(AHearthHUD& Hud,FVector2D Pixel,float StarRadius,float Fade);
    void PositionSatellites();
    void RenderDebris();
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> DebrisMesh;
    void ReleaseSatellites();
    FVector OrbitPoint(FVector AU) const;
    FVector MoonOffset(int32 Planet,int32 Moon) const;
    static double MoonDisplayRadii(double Radii,double Approach);
    void DrawOrbits(AHearthHUD& Hud);
    void DrawSurvey(AHearthHUD& Hud);
    TSharedPtr<Primordial::FBreath> Breath;
    bool BeginBreath();
    void BreathAction(FKey Key);
    void BreathSeek(double Seconds);
    void PositionSurvey(double TurnDegrees);
    void SetDay(double Day,bool Repaint=false);
    void SetFocus(int32 Index);
    void SetApproach(double Fraction);
    void TickDay(float Dt);
    void TickVillageDay(float Dt); // TickDay at the village's day rate (FolkRate)
    double LocalTemperature(int32 World,double LatitudeSin,double HeightM) const;
    void DrawAlmanac(AHearthHUD& Hud);
    void BackToSpace();
    void ClockControls();
    TArray<FWorldState> States;
    bool InSystem=false,HasSystem=false;
    int32 ActiveWorld=-1,OriginSeed=0;
    double OriginRadius=0,OriginSea=0,AgeMyr=0,Luminosity=1,RotationDeg=0;
    bool ValidateSystem(FString& Error) const;
    void OpenSystem();
    void CloseSystem(int32 World);
    void AdvanceSystem(double DeltaMyr);
    double WorldTemperature(int32 World,double Flux) const;
    void UpdateGlobes();
    void ApplyWorld(int32 Index);
    void BuildGlobe(int32 Index,bool Approach=false);
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> GlobeBands;
    int32 DetailedWorld=INDEX_NONE;
    void RefineGlobe();
    void ReleaseGlobeDetail();
    void PositionGlobes();
    void ReleaseGlobes();
    void TickSystem(float Dt);
    void DrawSystem(AHearthHUD& Hud);
    void DiscardLab();
    double TerrainUV(const FSurfaceSample& S) const;
    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<UMaterialInterface> Atmosphere;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Air;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Sky;
    TMap<uint64,FGlobeTile> Tiles;
    TArray<UProceduralMeshComponent*> Pool;
    FVector InspectionAxis;
    FVector Axis,East,North,EyeMetres,Light,LastEye,HomeAxis;
    double Altitude=0,Requested=0,Heading=0,PitchOffset=0,FilmTime=0;
    float DrawScale=1;
    int32 Deepest=0;
    FVector2D LastPointer=FVector2D::ZeroVector;
    uint32 Generation=0;
    bool Director=false,Flying=false,Help=false,Ascending=false;
    FSurfaceSample Here;
    TSharedPtr<struct FPlanetLab> Lab;
    int32 Inspect=-1;
    bool Comparing=false;
    void OpenLab();
    void CloseLab(int32 Branch=-1);
    void RunLab(double Phase);
    void TickLab(float Dt);
    void DrawLab(AHearthHUD& Hud);
    void Overlay(FVector D,FSurfaceSample& S) const;
    UPROPERTY(EditAnywhere,Category="Geology",meta=(ClampMin="0",ClampMax="4500",Units="m")) double VolcanoHeightM=1650;
    UPROPERTY(EditAnywhere,Category="Geology",meta=(ClampMin="20",ClampMax="800",Units="km")) double VolcanoSpacingKm=185;
    UPROPERTY(EditAnywhere,Category="Geology",meta=(ClampMin="2",ClampMax="15",Units="km")) double ConeRadiusKm=6.4;
    UPROPERTY(EditAnywhere,Category="Geology",meta=(ClampMin=".025",ClampMax=".22")) double RimRadiusFraction=.108;
    FVector VentCentre(FVector D) const;
    FVector Summit=FVector::ZeroVector;
    bool WatchHabitat(FStringView Kind);
    void Paint(FSurfaceSample& S) const;
    static FVector CubeDirection(int Face,double U,double V);
    double Radius() const{return RadiusKm*1000;}
    double OrbitHeight() const{return Radius()*4.35;}
    FSurfaceSample Sample(FVector P,bool Fine=true) const;
    void Home();
    void Route(double Phase);
    void Refresh();
    void Visit(int Face,int Level,int X,int Y);
    TArray<FSampleGrid> Pending;
    void FinishTerrain();
    void Tile(int Face,int Level,int X,int Y,bool Life,const FSampleGrid* Grid=nullptr);
    void Draw(AHearthHUD& Hud);
    void Clear();
    UProceduralMeshComponent* Acquire();
};
