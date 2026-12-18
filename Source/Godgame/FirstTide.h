#pragma once
#include "Botany.h"
#include "BreathRules.h"
#include "BodyPlan.h"

struct FWorldState;
namespace Illumination {struct FSheet;}
namespace Primordial
{
// Evolution is sampled in epochs. Distances use the short side of the wrapped slide.
// Each trait spends a share of one budget on light, algae or moving prey.
struct FRules
{
    double DiveSeconds=6.,FocusSeconds=3.,EpochsPerSecond=30.,MyrPerEpoch=.5;
    int Epochs=600,Capacity=26,FoodSlots=100,DivideEvery=2,RestEpochs=6;
    float LightYield=.055f,ShadeTransmission=.04f,AlgaeYield=1.55f,PreyYield=1.85f;
    float AlgaeCover=.9f,WinterShade=.85f,PreyCover=.12f,ColdBloom=.84f;
    float Reach=.039f,Swim=.014f,Pursuit=.018f,Drift=.008f;
    float Memory=.95f,Inheritance=.68f,Variation=.14f,MinimumShare=.02f;
    // Per-cell food energy per epoch, then the surplus fraction saved across divisions.
    float DivisionFloor=.01f,CellUpkeep=.024f,SurplusShare=.008f;
    int BondGroup=6;
    float Specialist=.65f,LightMix=.18f,FoodMix=.18f;
};
inline constexpr FRules Rules{};
void VaryDiet(FVector& Budget,FRandomStream& Random);
// Copies share an immutable genome by descent. Only a mutation allocates
// another body. The displayed fingerprint is never used for identity.
using FGenome=TSharedRef<const FBodyPlan>;
inline const FGenome& FounderGenome()
{
    static const FGenome Initial=MakeShared<FBodyPlan>();
    return Initial;
}
struct FCell
{
    FVector2D Point=FVector2D::ZeroVector,Velocity=FVector2D::ZeroVector;
    FVector Budget=FVector(1./3.);
    double Reserve=0;
    int Record=0,Flash=0;
    FGenome Blueprint=FounderGenome();
};
struct FDescent {int Parent=-1,Depth=0;};
struct FMorsel
{
    FVector2D Point,Velocity;
    bool Swimmer=false;
    int Cooldown=0;
};
// Inherited adaptations. Affinity weights the actual light, algae and prey
// shares blended with the parent's anatomy. Upkeep is energy per sample step.
struct FNode
{
    const TCHAR* Label;
    uint32 Needs;
    float Sun,Green,Meat,Shore,Upkeep;
};
inline constexpr FNode Parts[]={
    {TEXT("Cell bonds"),0,1,1,1,0,0},
    {TEXT("Shared gut"),Bit(EPart::Bond),1,1,1,0,.0002f},
    {TEXT("Muscle"),Bit(EPart::Bond),.85f,1,1,0,.0003f},
    {TEXT("Eyes"),Bit(EPart::Gut),.42f,.78f,.88f,0,.0001f},
    {TEXT("Fins"),Bit(EPart::Muscle),.52f,.7f,.95f,0,.0002f},
    {TEXT("Rasp"),Bit(EPart::Gut),.05f,1.4f,0,.08f,.0002f},
    {TEXT("Grasping jaws"),Bit(EPart::Gut),0,0,1.32f,0,.0003f},
    {TEXT("Sun fans"),Bit(EPart::Gut),1.6f,0,0,0,.0001f},
    {TEXT("Burst swim"),Bit(EPart::Fin)|Bit(EPart::Eye),.02f,.05f,1.11f,0,.0003f},
    {TEXT("Electric field"),Bit(EPart::Burst)|Bit(EPart::Jaw),0,0,1.25f,0,.0004f},
    {TEXT("Armor"),Bit(EPart::Muscle),.95f,.56f,.52f,.11f,.0002f},
    {TEXT("Paired feet"),Bit(EPart::Fin)|Bit(EPart::Muscle),0,.18f,0,.94f,.0003f},
    {TEXT("Air sacs"),Bit(EPart::Foot),0,.22f,0,.98f,.0003f},
    {TEXT("Anchor fronds"),Bit(EPart::Sail),1.4f,0,0,0,.0001f}
};
static_assert(UE_ARRAY_COUNT(Parts)==int(EPart::Count));
struct FCoastRules
{
    int Epochs=600,Slots=9,FlashSteps=15,Recharge=76,BurstSteps=12,Recover=55;
    double MyrPerEpoch=1.,ParentWeight=.26,MinBenefit=.32,Variation=.055;
    // Energy per adaptation, storage ceiling and maximum transfer per epoch.
    double RecoveryFloor=.3,SaveShare=.68;
    double Threshold=.06,StoreLimit=.15,GrowthRate=.0015,Maintenance=.0004;
    double InitialEnergy=.72,LightGain=.012,Bite=.22,Drift=.0024;
    double Mouth=.028,Vision=.235,PulseRadius=.14,Dash=.010,Swim=.0031,FinSpeed=.002,Walk=.0034;
    // Positions in normalized map coordinates. Speed per epoch and angles in radians.
    double Coast=.56,Tide=.025,PeriodSteps=270,Reef=.12,Shelf=.388,Meadow=.78,Cove=.093;
    double BayDepth=.041,BayFrequency=14.,RippleDepth=.013,RippleFrequency=38.;
    double TurnRadians=.17,PreyTurn=.091,CoveSpacing=2.24;
    double DryLoss=.034,AirSaving=.8,Recovery=.043,TurnBack=.32,WetLimit=.58,DroughtMoisture=.04;
    double Damage=.09,Guard=.76,LandGain=.012;
    double ForageMemory=.985,TravelCost=.001;
    int HazardPeriod=67;
    // Sensory distances in pool coordinates, costs in energy per use.
    double ScentRange=.17,SoundRange=.105,SearchTurn=.065;
    double LampFringe=.65,LampLight=.016,LampCost=.00018,PulseCost=.008;
    double FangReach=1.36,FangCost=.002,VenomCost=.003;
    int FangSteps=8,FangRecovery=18;
    // Fraction of assimilated surplus diverted to heritable growth.
    double DigestionBonus=.18;
};
inline constexpr FCoastRules Coast{};
// Contact distances in coast map units, energy in reserve fractions.
// A paired grasping jaw is a pincer. Length trades reach against closing time.
struct FGraspRules
{
    double MinClaw=.8,ReachGain=.72,MinFacing=.55,Cost=.004;
    int CloseSteps=3,RecoverySteps=6;
    double ClosedGap=.13;
};
inline constexpr FGraspRules Grasp{};
struct FAcquisition { EPart Part;int Epoch;int Record; FGenome Body; FVector Stores; };
// One step of the coasts' locomotion solver. Physical time is independent
// of the geological years represented by a sample.
struct FTravelRules
{
    double StepS=.05,MapM=29.,VisibleM=.18,AdultM=1.52,LogGrowth=.093;
    double FeedFloor=.27,GroundM=.075,LaunchM=.22;
    double GallopGain=1.82,JumpMps=3.9,AirGain=1.65,MembraneLift=7.5;
    double PlatingLoad=.42,AirDrag=2.4,MinRun=.064,MinHop=.042;
    double RecoveryPerS=.21,SprintPerS=.23,Takeoff=.22,FlapPerS=.39;
    double SprintReserve=.42,MaxRiseM=2.2,CameraBackM=2.85,CameraHeightM=2.9;
    double HerdClearanceM=2.6,CameraYawDeg=61.,StepHeight=.066,FollowHz=4.2;
};
inline constexpr FTravelRules TravelLaw{};
enum class EGait:uint8 { Rest,Swim,Crawl,Sprint,Jump,Fly };
struct FMotion
{
    double Stamina=1,HeightM=0,VerticalMps=0,DistanceM=0,LengthM=0;
    double Gravity=0,Air=1;
    bool Leap=false;
    EGait Gait=EGait::Rest;
    int Jumps=0,Flaps=0,Sprints=0;
};
// An ancestry sample keeps enough information to draw the precise stage of
// growth and pigmentation, without movement, food, RNG or organ history.
struct FPhenotype
{
    int Clock=0,NextPulse=0,NextBurst=0;
    FVector2D Point{Coast.Reef,Coast.Cove};
    uint32 Mask=0;
    FVector Affinity=FVector::ZeroVector;
    FGenome Body=FounderGenome(),ParentForm=FounderGenome();
    int GrowthStart=-1,Junction=0;
    EPart Bud=EPart::Count;
    // Damage to the first fin on the left. Stored in existing alignment space.
    uint8 LostSteps=0,PinchSteps=0;
    bool Glowing=false;
    int CloseTime() const{return FMath::Max(1,FMath::CeilToInt(Grasp.CloseSteps*Body->Claw));}
    double Closure() const{return FMath::Min(1.,double(PinchSteps)/CloseTime());}
    double FinFraction() const{return 1.-double(LostSteps)/Biosphere::OrganLaw.RepairSteps;}
    FVector Minerals=FVector::ZeroVector;
    double Maturity() const;
    double Expression(EPart Part) const;
    // Tissue pigments absorbed from recent food. Channels are green, amber and rust.
    FVector Stores=FVector::ZeroVector;
    bool Has(EPart Part) const{return (Mask&Bit(Part))!=0;}
    double Line(double Y) const{
        return Coast.Coast+Coast.Tide*FMath::Sin(2*UE_DOUBLE_PI*Clock/Coast.PeriodSteps)
            +Coast.BayDepth*FMath::Sin(Y*Coast.BayFrequency)+Coast.RippleDepth*FMath::Cos(Y*Coast.RippleFrequency);
    }
    bool Land() const{return Point.X>Line(Point.Y);}
    bool Dashing() const{return Clock<NextBurst-Coast.Recover+Coast.BurstSteps;}
    bool Pulsing() const{return Clock<NextPulse-Coast.Recharge+Coast.FlashSteps;}
    const TCHAR* Form() const;
};
struct FAnimal : FPhenotype
{
    TArray<FAcquisition> History;
    FMotion Motion;
    bool Visible() const{return Has(EPart::Gut)&&Motion.LengthM>=TravelLaw.VisibleM;}
    bool CanLeap() const;
    double Lift() const;
    double AdvanceGait(double Speed,double Gap);
    const TCHAR* GaitName() const;
    void ChangeCourse();
    void Grow();
    double Cold=0;
    FRandomStream Variation;
    double TouchReach() const;
    double Sight(double Illumination=1.) const;
    double PinchReach() const;
    bool Touching=false,Heard=false,Scented=false;
    int FangUntil=0,NextFang=0,FangHits=0;
    double MealGenes=0;
    bool Envenomed() const{return Clock<FangUntil;}
    int NextPinch=0,Pinches=0,Escapes=0;
    double SwimSpeed() const;
    double Stride() const;
    double ShockRange() const;
    double Contact() const;
    double Guard() const;
    double Maintenance() const;
    int Source=0,Record=0,Shocks=0,Dashes=0,Meals=0,Scars=0;
    int FirstBeach=0,FirstGrazing=0,Retreats=0;
    FVector2D Food{Coast.Shelf,-Coast.Cove};
    double Angle=0,Water=1,Energy=Coast.InitialEnergy,Progress=0,Cost=0;
    double Stored=0,ReefYield=0;
    double Size=1,Feeding=0;
    bool StayAtReef=false;
    bool Dry=false,Seeking=false,Returning=false,Settled=false;
    bool Available(EPart Part) const{return !Has(Part)&&(Mask&Parts[int(Part)].Needs)==Parts[int(Part)].Needs;}
    const TCHAR* State() const;
};
struct FSlide
{
    FAnimal Animal;
    FExchange Exchange;
    void ContinueLine();
    double Wetness() const;
    void Inherit(const FBodyPlan& Heir,int Junction,EPart Part);
    void Adapt(int Epoch);
    void Live(int Epoch,double Illumination=1.);
    int World=-1,Focus=0;
    double Surplus=0,FoodShare=1,Gravity=0;
    float Flux=0,Air=1;
    double Productivity() const;
    bool Shade=false;
    Botany::FNiche Niche;
    FRandomStream Random;
    int BranchSeed=0;
    FRandomStream Inheritance;
    TArray<FCell> Colony;
    TArray<FMorsel> Plankton;
    TArray<FDescent> Tree;
    FVector Intake=FVector::ZeroVector;
    void Seed(const FCell& Ancestor,int SeedValue);
    void RefreshFood();
    void Step(int Epoch);
    const TCHAR* Diet() const;
    FVector Shares() const {return Intake/FMath::Max(1.e-9,Intake.X+Intake.Y+Intake.Z);}
};
// A native tide follows the system clock. Only its climate inputs need replay storage.
struct FOriginRules
{
    double MinAir=.05,OpportunityMyr=34.,DormancyMyr=60.;
    // Fractions at which local prey and grazing stocks can fully replenish.
    double FoodAir=.3,FoodWater=.2,FoodFlux=.5;
    double FullAir=.55,FullWater=.65,FullFlux=1.;
};
inline constexpr FOriginRules Origin{};
struct FClimate
{
    float Water,Air,HeatC,Flux;
    static FClimate Read(const FWorldState& State);
    bool Hospitable() const;
};
struct FWorldLife
{
    TArray<FClimate> Past;
    FSlide Native;
    double Opportunity=0,HostileMyr=0;
    int CellSteps=0;
    void Portrait(Illumination::FSheet& UI,FVector2D Centre,double Radius,double Time) const;
    void Found(FClimate Climate,int Seed);
    void Evolve(FClimate Climate,int Seed);
    void Rewind(int Count,int Seed);
    const TCHAR* Status(FClimate Climate) const;
};
// A reservoir owns one representative, wrapped patch of water. The local clock
// advances in the same geological epochs as the rest of the native life survey.
struct FPondRules
{
    double SurveyZoom=.5,SurfaceZoom=.64,SurveyHeightM=133.,DiveSeconds=11.;
    double FieldWidthM=.00024,CellRadiusM=.000009,WheelSteps=42.;
    double MyrPerSecond=10.,BloomResponse=.014,NutrientUse=.00022;
    double ReleaseRate=.0012,ShoreRecycling=.085,GrazerLoss=.31;
    double WetDepthM=.08,InitialOxygen=.235,SoilFeed=.44,RockFeed=.18;
    int Rafts=230;
};
inline constexpr FPondRules PondRules{};
struct FPond
{
    FWorldLife Life;
    FClimate Habitat{};
    int Seed=0,Epoch=0;
    double Debt=0,Mat=0;
    bool Fast=false;
    double Rate() const;
    void Advance(double Seconds,double DepthM);
    void Report(int Site) const;
};
struct FTransplant;
struct FPondView
{
    TSharedPtr<FTransplant> Trial;
    double Zoom=0,Target=0,Time=0;
    bool Paused=true,Tracking=false;
    double Approach=0,CameraScale=1;
};
struct FShorePose
{
    FVector Footing,Forward,Side,Up;
    double WaterM=0;
};
struct FBreath
{
    FWorldLife Worlds[UE_ARRAY_COUNT(Skies)];
    TArray<float> Oxygen[UE_ARRAY_COUNT(Skies)];
    FClimate Climate{};
    int Seed=0,Source=0,Epoch=0;
    double Seconds=0;
    bool Paused=false,Details=false,Gallery=false,Silhouette=false;
    int Ocean=-1,Selection=0;
    TArray<FSlide> Kin[UE_ARRAY_COUNT(Skies)];
    const FSlide& Specimen(int Habitat,int Index) const;
    void DrawGallery(Illumination::FSheet& UI,const AGenesis& P) const;
    void Seek(double Time);
    void Report() const;
    void Draw(Illumination::FSheet& UI,const AGenesis& P) const;
};
struct FTrial
{
    FCell Founder;
    TArray<FVector> Portraits;
    TArray<FSlide> Slides;
    FVector PreviousHome;
    int Selected=0,Age=0;
    double Seconds=0,Debt=0;
    bool SideBySide=false,Playing=false,Original=false,Wide=false;
    bool Many=false;
    int Era=0;
    void ContinueLife();
    void LifeReport(const AGenesis& P) const;
    void Advance(double Dt);
    void Report(const AGenesis& P) const;
};
}
