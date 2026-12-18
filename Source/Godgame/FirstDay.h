#pragma once
#include "Migration.h"
#include "Ecology.h"

namespace Biosphere
{
// Accelerated local seconds. Distances in metres, reserves in food units.
// A bounded, detailed window on a migratory crossing.
struct FDayRules
{
    double Duration=48,Step=.05,Skip=4,CameraM=8.6,ElevationM=5.6,FocusM=.5,CalfScale=.49;
    int SolarSamples=96;
    // Follow camera orbit in degrees, eased over a fraction of the rotation.
    double CameraArcDeg=-62,PanBegin=.32,PanEnd=.64;
    double ChaseView=1.85,ChaseLift=2.15;
    // Distances in metres, timers in seconds, speeds in metres per second.
    double GroupM=5.2,CrowdM=1.7,AlertM=8.7,WarningM=7,SafeS=5.5;
    double RallyM=9,Flight=3.05,March=.74,CoverM=1.12,TurnBackM=2.8;
    double RecoverS=2.7,ThreatM=5.1,SupportM=5.8;
    double CutOffM=2.7,LeadS=.78,WindS=8.8,RestS=5.7,Tired=.14;
    double GenePerFood=1,Backup=.56,AdultPower=.26;
    double SizeBias=1.8,LimpBias=3.1,DistanceCost=.10,NumbersCost=.44,Fixation=.46;
    double Drift=.21,CalfPace=2.51,Press=.86,AdultHide=.34;
    int SoulMargin=35,BoldWeight=240,OrderWeight=180,CareWeight=125;
    int FlightWorth=535,CoverWorth=545,StandWorth=560,CompanyBonus=42,InjuryCost=240;
    int DefenceBonus=95,PackRisk=54,FleeWorth=460;
    double Sunrise=.24,Dark=.02,WatchM=15,NightM=9,GuardM=2.1,ReachM=1.15;
    // Local distances and elevation in m, speeds in m/s and arcs in degrees.
    int GridRadius=26;
    double CellM=1,RoamM=24,GradeLimit=.92,WadeM=.53,SlopeCost=1.8,ClearanceM=.21;
    double EyeM=1.44,PupEyeM=.57,HunterEyeM=.84,ElkArc=272,WolfArc=132;
    double HearingM=3.1,NoisePerMps=1.65,ContactM=1.55,Shade=.56,CoverBreakM=5.04,TraceS=3.5,FlightHoldS=1.25;
    double ReachFoodM=1.44,NoticeFoodM=10,MealDistance=3,SeedValue=.67,LeafValue=.33;
    double PatrolM=5.5,FlankM=3.6,CallM=12,PackCommit=.11;
    double FatigueDrag=.24,StrideCost=.002,Practice=.07,TrackGain=.13,TurnCost=.5;
    // Dimensionless tissue resistance, impact and practice. Energy in forage units.
    double Jaw=.76,Hide=.22,Bone=.36,Charge=.24;
    double GuardDrain=.028,Meat=2.9,FeedRate=.48,ContactPace=.52;
    double FlankAngle=62,SlideAngle=36,BlockHeight=1.5,ScanRate=1.7;
    double RangeFood=.25,KeepUpM=2.7;
    double Walk=1.12,Dash=3.65,Stalk=3.32,RetreatM=7,Memory=20;
    double MilkRate=.078,BiteRate=.095,Metabolism=.014,MilkYield=.78,BrowseBite=.18;
    double Hungry=.59,Full=.86,SleepAt=.73,WakeAt=.12,Fatigue=.034,Recovery=.082;
    double FirstSteps=1.6,HeadRate=3,LearnRate=.28,ChaseCost=.035;
    double CalfFood=.35,DamFood=.81,HuntAt=.66,WolfFood=.82,WolfGap=.055;
    double TurnRadiansPerS=8,MilkDip=.18,WatchOffsetM=1.3;
    double FillDistance=10000,FillTilt=.46; // Off-camera light, in apparent disc radii.
    FVector2D DamStart={.85,.3},Den={-12.4,-2.3},PackSpacing={-1.1,4.6};
};
inline const FDayRules NurseryLaw{};
// Relative sizes and food units in the detailed encounter. Body size also
// bounds viable quarry, tissue resistance, meal yield and defensive reach.
struct FForagingLaw
{
    double GrazerScale=.19,HunterScale=.42,SmallEyeM=.27,FoxEyeM=.61,SmallArc=320;
    double SmallHide=.08,SmallBone=.14,FoxJaw=.43,DefendScale=.65,SizeLimit=1.12;
    double RivalScale=.62,RivalRisk=.74;
    double ShockLimit=1.65,BloodPerExcess=.76; // tissue overload and blood fraction per excess
    double GripMinScale=.35,MealFloor=.12,MealWorth=.56,InterceptWorth=1.75;
    double CrowdScale=.60,SmallDangerM=5.4,SmallDashMps=3.05,SmallTurnM=2.4;
    double CreepMps=1.50,SpringM=3.65,BrushM=1.45,BrushHeightM=.86;
    double BaseStealth=.46,BrushBonus=.34,MaxStealth=.87;
    double FadeS=.38,NoiseCut=.84,Crouch=.46,Alpha=.48;
    double BandSlope=.0045; // tangent of the vertical angle per stripe
};
inline constexpr FForagingLaw Foraging{};
inline double EncounterScale(const FAnimal& Animal)
{
    return (Animal.Hunter?Foraging.HunterScale:Foraging.GrazerScale)*
        Animal.Maturity();
}
enum class EAct:uint8 { Creep,Seize,Carry,Held,Rescue,Hide,Regroup,March,Flank,Search,Rise,Follow,Nurse,Graze,Rest,Watch,Run,Shield,Stalk,Retreat,Feed,Dead,Charge };
struct FDayPlant
{
    FVector2D Point;
    const Matter::FSubstance* Type=nullptr;
    double Stock=0,Height=0;
    int Index=-1;
    double Yield() const;
};
struct FDayCell {double Z=0,Depth=0;};
struct FDayObstacle {FVector2D Point;double Radius=0;};
enum class EBreak:uint8 { None,Guard,Crowd,Wind,Full,Ward };
struct FDaySoul
{
    // Bipolar thousandths. Positive poles are bold, orderly and caring.
    int Bold=0,Order=0,Care=0;
    int Score(int Worth,int Courage,int Cohesion,int Kindness) const;
};
// Contact ranges in metres, action times in seconds. One record per transition.
struct FContactRule
{
    const TCHAR* Verb;
    EImpact Type;
    double Reach,Windup,Recovery,Cost,Power;
};
inline constexpr FContactRule BiteRule={TEXT("Bite"),EImpact::Tear,1.62,.20,.68,.08,.89};
inline constexpr FContactRule KickRule={TEXT("Kick"),EImpact::Blunt,2.04,.15,1.35,.12,1.13};
inline constexpr FContactRule ChargeRule={TEXT("Antler charge"),EImpact::Blunt,2.04,.1,1.72,.23,.78};
struct FChargeLaw
{
    // Travel in metres, approach in m/s. Remaining values are fractions
    // except for temperament (signed thousandths) and contact power.
    double RunUpM=.76,MinMps=1.7,MaxMps=4.6,Heading=.81,PowerAtCap=1.12;
    double Wind=.49,Footing=.64,MinCrown=.48,HeadDip=.67;
    int StandBold=160;
};
inline constexpr FChargeLaw ChargeLaw{};
// Grip power is the supported volume fraction per unit of jaw strength.
inline constexpr FContactRule GripRule={TEXT("Grabbing"),EImpact::Tear,1.42,.30,.85,.09,.29};
struct FGripLaw
{
    double MinWind=.30,CarryPace=.81,LoadDrag=.24,DrainPerS=.095;
    double StrugglePerS=.21,HoldS=7.,StuckS=.65,FreeS=4.,MuzzleM=1.19,LiftM=.23;
    double GuardWalk=.56,RescueWalk=.32,ScreenM=3.2,ScreenWorth=1.25;
};
inline constexpr FGripLaw GripLaw{};
enum class EIncident:uint8 { Stalked,Grabbed,Carried,Rescue,Freed,Dropped,Slipped,SetDown,Alarm,Nursed,Grazed,Hid,Shielded,Protected,Fled,Fed,Miss,Dodged,Critical,Blocked,Hit,Struck,Status,Recovered,Charged };
struct FIncident
{
    uint32 Tick=0;
    EIncident Kind=EIncident::Alarm;
    int8 Other=-1,Part=-1;
    EImpact Type=EImpact::Tear;
    EAwareness State=EAwareness::Clear;
    uint8 Severity=0;
};
struct FChronicle
{
    static constexpr int Limit=8;
    FIncident Entries[Limit];
    uint8 Next=0,Used=0;
    const FIncident& Recent(int Age) const{return Entries[(Next+Limit-1-Age)%Limit];}
    void Record(FIncident Entry){
        Entries[Next]=Entry;
        Next=(Next+1)%Limit;
        if(Used<Limit)++Used;
    }
};
struct FSubject
{
    FVector2D At{0,0},Facing{1,0};
    EAct Act=EAct::Watch;
    double Food=0,Debt=0,Alarm=0,Elapsed=0,Stride=0,Speed=0,Head=0,Down=0;
    int Target=-1;
    FVector2D LastKnown{0,0};
    double Trace=0,Travel=0,Practice=0,LastSpeed=0,BiteDelay=0,MeatEaten=0;
    FDaySoul Soul;
    int Slot=-1,Quarry=-1,PlotSlot=-1;
    double Conceal=0,Brush=0;
    FAnimalFocus Focus;
    float Sight=0,Hearing=0,Strike=0;
    bool Local() const{return PlotSlot>=0;}
    EBreak Reason=EBreak::None;
    FVector2D Course{0,0},Escape{0,0},Home{0,0};
    double Wind=1,Scale=1,GenePoints=0,Meat=0,FoodAtDeath=0,Panic=0;
    float Thrift=0;
    int SteerSide=1;
    double EyeHeight=0,Arc=0,Jaw=0,Hide=0,Bone=0;
    FVitalBody Body;
    FTrauma Trauma;
    FChronicle History;
    int Opponent=-1,Protector=-1,LastAttacker=-1;
    double Windup=0,Closing=0;
    float Crown=0;
    double RunUp=0; // contiguous, aligned metres towards Target
    bool CanBrace() const{
        return Crown>=ChargeLaw.MinCrown&&Body.Walk>=ChargeLaw.Footing&&Body.Stamina>0&&
            !Trauma.Disabled()&&Act!=EAct::Dead;
    }
    // Symmetric only while held. An unfinished grab has no claim.
    int Grip=-1;
    double FreeTime=0,Struggle=0,Stuck=0;
    bool Busy() const{return Grip>=0||Trauma.State()>=EAwareness::Staggered||Opponent>=0;}
    const FContactRule& Attack() const{return Act==EAct::Charge?ChargeRule:Act==EAct::Seize?GripRule:Jaw>0?BiteRule:KickRule;}
    bool Seen=false,Heard=false;
};
struct FFirstDay
{
    static constexpr int Calf=0,Dam=1,Pack=2,Herd=4,HerdLimit=Herd+22,Capacity=HerdLimit+Web.MaxHares+Web.MaxFoxes;
    static bool PackMember(int I){return I>=Pack&&I<Herd;}
    bool Hunter(int I) const{return Life[I].Jaw>0;}
    int Partner(int I) const{return PackMember(I)?Pack+Herd-1-I:I;}
    double CoverAt(FVector2D Point) const;
    void Include(const FAnimal& Animal,int Index,FVector2D Point,FVector2D Forward);
    int SmallKills=0,PackSmallKills=0,SmallBites=0;
    double SmallMeals=0,Sneaking=0,DeepestCover=0;
    int Count=Herd,Deaths=0,Stands=0,Bolts=0,Hides=0,Withdrawals=0;
    double Pursuit=0,Vigil=0,HerdGrazed=0;
    bool Raining=false;
    FBloodField BloodField;
    int ScentSteps=0;
    uint32 StepIndex=0;
    int LastContact=-1,Kicks=0,Misses=0,Charges=0;
    void Note(int Id,EIncident Kind,int Other=-1,int Part=-1,EImpact Type=EImpact::Tear,double Severity=0);
    void CheckCondition(int Id,EAwareness Before);
    void BeginContact(int Id,int Target,double Closing);
    int Grabs=0,Rescues=0,Staggers=0;
    double CarriedM=0;
    bool Opening(int Id,int Target) const;
    void Release(int Id,EIncident Why);
    void ResolveContacts();
    int Nearby(int Id,double Range) const;
    int PickPrey(int Id,double Range) const;
    void Souls(uint32 Seed);
    TArray<FSubject> Life;
    FFirstDay(){Life.SetNum(HerdLimit);}
    TArray<FDayPlant> Forage;
    TArray<FDayObstacle> Blocks;
    TArray<FDayCell> Grid;
    TFunction<FDayCell(int,int)> SampleTerrain;
    mutable TMap<FIntPoint,FDayCell> Fringe;
    int GridExtent=NurseryLaw.GridRadius;
    double RangeM=NurseryLaw.RoamM;
    FVector Minerals=FVector::ZeroVector;
    int Bites=0,Calls=0,Flanks=0,Meals=0;
    FDayCell Cell(FVector2D At) const;
    bool Visible(const FSubject& Observer,const FSubject& Other,double Range) const;
    bool Audible(const FSubject& Observer,const FSubject& Other) const;
    void Move(FSubject& A,FVector2D Goal,double Speed);
    void Survey(const AGenesis& P,FVector Up,FVector Along);
    int Browse(const FSubject& Grazer) const;
    double Learned=0,Nursed=0,Grazed=0,Guarded=0,Slept=0;
    int Repels=0,Interrupts=0;
    bool Alive=true;
    void Start();
    void Step(double Sun,const FVitalBody& Health);
};
struct FDayWatch
{
    FFirstDay Now,Initial;
    bool Surveyed=false;
    TArray<int> PlantIndex,AnimalIndex;
    FVector Up,Along;
    double Original=0,Dawn=0,Period=1,Seconds=0,CameraAngleDeg=0;
    int Tick=0,Variant=0,Inspect=-1,Days=1;
    bool Journal=false,TrackHunt=false;
    int FocusId() const{return Inspect>=0?Inspect:FFirstDay::Pack;}
    int Subject() const{return TrackHunt?FocusId():Inspect>=0?Inspect:FMath::Max(0,Now.LastContact);}
    void NextSubject(){Inspect=(Subject()+1)%Now.Count;Journal=true;}
    uint32 Key=0;
    void ChangeSouls();
    bool Paused=false;
    TArray<int> Wards;
    void Ward();
    FTraveller Pose(const AGenesis& P,int Id) const;
};
}
