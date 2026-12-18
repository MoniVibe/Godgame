#pragma once
#include "CoreMinimal.h"
#include "Migration.h"
class AGenesis;
struct FPlanetLab;
namespace Primordial {struct FPond;}

namespace Botany
{
enum class EForm:uint8 { Bough, Lantern, Fan };
struct FSpecies
{
    const TCHAR* Name;
    EForm Form;
    // Degrees Celsius, relative moisture and stellar flux, then growth per succession step.
    float OptimumC,SpanC,Water,WaterLimit,Light,LightSpan,Vigour,HeightM;
    FColor Bark,Leaf,Tip,Flower,Map;
};
inline const FSpecies Flora[]={
    {TEXT("Sunwood"),EForm::Bough,18,28,.65f,1,1,1.04f,.86f,13,
        {79,32,16},{6,94,30},{97,198,34},{255,167,16},{7,141,41}},
    {TEXT("Veilbell"),EForm::Lantern,1,24,.5f,1,.59f,.72f,.99f,15,
        {52,31,100},{25,40,155},{205,35,211},{46,255,223},{177,29,207}},
    {TEXT("Ember fan"),EForm::Fan,36,29,.13f,.31f,1.56f,1.14f,.84f,10,
        {89,22,43},{182,27,14},{245,113,5},{252,213,47},{227,67,12}}
};
inline constexpr int Types=UE_ARRAY_COUNT(Flora);
struct FRules
{
    int Seeds=3,YearsPerStep=10,WindInterval=29,WindAttempts=5,Remember=32;
    float Founder=.019f,Minimum=.00015f,Established=.055f,Fruit=.29f;
    float Spread=.43f,WindKm=2350,Shade=.41f,WaterUse=.16f,Recycle=.21f;
    float Irrigation=.62f,TemperatureC=16,Compost=.39f;
    double GroundSeconds=7,FlightSeconds=4.5,StepsPerSecond=15,GroundRate=1.65;
    double GroundHeightM=3.65,RadiusM=185;
};
inline constexpr FRules Rules{};
struct FCell
{
    float Leaf[Types]={};
    float Soil=.65f,Water=0,Detritus=0;
    float Cover() const {float C=0;for(float V:Leaf)C+=V;return C;}
    int Dominant() const;
};
struct FSite
{
    float Rain=0,Rock=0,Temperature=0,Sun=0;
    bool Land=false;
};
struct FWeather
{
    bool Rain=false,Compost=false;
    int Heat=0;
};
// Local basins resolve small lakes within a planet-scale survey cell.
// Metres, cubic metres, seconds of play and fractions per succession step.
struct FLakeRules
{
    double RadiusM=42.,DepthM=6.,WidthRatio=.79,RimScale=1.34,BlendScale=3.2;
    double SiphonSeconds=2.,TravelSeconds=1.6,CameraBackM=88.,CameraHeightM=25.;
    double StepsPerSecond=4.,DryLoss=.022,Runoff=.055,FullRootDepthM=2.4;
    float MaxDryRain=.17f,RootMoisture=.91f,InitialCover=.82f;
    int MirrorSize=192,Segments=96,Rings=18,ShoreTrees=75;
    double RootsStart=1.01,RootsEnd=2.4,MarkerWidthM=.54;
    double CapacityM3() const{return .5*UE_DOUBLE_PI*RadiusM*RadiusM*WidthRatio*DepthM;}
};
inline constexpr FLakeRules Lakes{};
struct FBasin
{
    int Site=-1;
    FVector Centre=FVector::ZeroVector,Across=FVector::ZeroVector,Along=FVector::ZeroVector;
    double RimM=0.,Phase=0.;
    TArray<FVector> Shoots;
    double Shape(double Angle) const;
    double Range(FVector Delta) const;
};
struct FReservoir
{
    int SeedType=-1;
    double Water[2]={},Held=0,WeatherExchange=0,DrunkM3=0;
    double Depth(int I) const{return Lakes.DepthM*FMath::Sqrt(Water[I]/Lakes.CapacityM3());}
    double Stock() const{return Water[0]+Water[1]+Held;}
};
// A range shift spans generations. Only the moving, rewindable state lives in a stand.
struct FTrailRules
{
    int Elk=22,SurveyLimit=96,CellsPerStep=14,MarchSteps=10,TrackDelaySteps=2;
    double LeaveDepthM=1.1,DrinkDepthM=2.1,ForageCover=.12,WatchStepsPerSecond=1.3;
    double PackBackM=16.,FlankM=4.,WolfSpacingM=2.2,ElkSpacingM=2.95,LaneM=4.;
    double WatchBackM=73.,WatchHeightM=13.,AimHeightM=2.55,ShoreM=44.,WalkM=58.,BankFraction=.43;
};
inline constexpr FTrailRules Trail{};
struct FProcession
{
    int Home=0,Checked=0,Direction=1;
    int Herd=0,Pack=0;
    bool Moving=false;
};
// One cohort per succession step. Capacities are local forage cover and m3.
// Thrift trades adult size and reproductive advantage in wet years for lower demand.
struct FKinRules
{
    float InitialLow=.16f,InitialHigh=.79f,Mutation=.085f,Selection=7.f;
    float Saving=.56f,BodyReduction=.34f,LargeScale=1.17f;
    float BrowseCover=.00048f,DrinkM3=.38f,AccessibleShare=.76f;
    float TransitCost=.24f,RefugeLoss=.055f,Recovery=.35f,ReserveAtStart=1.f;
    float Predation=.065f,Vulnerable=.10f,Recruitment=.93f;
    int CycleSteps=30,WetSteps=20;
    double YearsPerSecond=260.;
    FColor Bronze={139,49,26},Sand={248,203,127};
};
inline constexpr FKinRules Kin{};
inline float ThriftScore(float Trait,float Pressure)
{
    return -Kin.Selection*FMath::Square(Trait-Pressure);
}
// Unit traits. Zero is the short, smooth, browsing end of each range.
struct FAnatomy
{
    float Leg=.35f,Coat=.18f,Crown=.29f,Jaw=.07f,Fin=.09f;
};
struct FRadiationRules
{
    int Generations=240000,StepsPerFrame=800;
    double YearsPerSecond=120000.,CameraBackM=6.4,EyeM=2.85,AimM=1.58;
    float Mutation=.00142f,Selection=6.f,MinimumMoisture=.05f;
    float ColdC=0,ComfortC=14,HotC=44,PlantGain=.33f,PreyGain=.24f,Browse=.075f,Hunt=.105f;
    float Strike=.19f,Deflect=.88f,MeatMin=.28f,MeatMax=.71f;
    // Normalized log reproductive costs per generation. Heat exchange is
    // proportional to exposed area, rack load to the square of its reach.
    float Exposure=6.f,HeatLoad=7.f,InsulationUpkeep=.48f;
    float RackFood=1.6f,RackWeight=3.6f,ContestReturn=5.f;
    float FamilyVariation=.028f;
    float FleeceAt=.43f,CrestAt=.48f,FrillAt=.4f;
    // Dimensionless food stocks and habitat response per generation.
    float WinterLoss=.94f,PreyBase=.104f,DryGame=.156f,WinterGame=.71f;
    float PackBase=.27f,PackFood=.85f,Refuges=.64f,Intake=.55f;
    float Stance=.42f,Reach=.52f,Crouch=.32f,GuardShare=.8f;
    float LeaderCover=.32f;
    double DisplaySeconds=4.2,BlendSeconds=.24,CrownRoomM=2.1,CrownAimM=.55,LowAimM=.32;
    const TCHAR* Grazer=TEXT("Crownwarden");
    const TCHAR* Hunter=TEXT("Rimefang");
    const TCHAR* Runner=TEXT("Sunstrider");
};
inline constexpr FRadiationRules Evolution{};
// Encounter rates per decade. Mass is relative to one adult grazer.
// A lineage shares the same trait space, with different founding bodies.
struct FLineageRules
{
    FAnatomy Start;
    float Mass,MeatBias,Pursuit,Armour;
};
struct FRivalRules
{
    FLineageRules Grazers={{},1.f,0.f,0.f,1.f};
    FLineageRules Hunters={{.48f,.26f,.08f,.84f,.05f},.62f,.72f,.27f,.76f};
    float BirthSpread=.042f,PackCoordination=.32f,AttackCap=1.12f;
    float Evasion=.54f,Quills=.72f,Contest=.24f,MealYield=.74f;
    float DensityScale=.62f,Refill=1.3f,ThreatScale=.72f;
    int WindowSteps=2000;
    float LeadShare=.54f;
    double BackM=10.1,AimM=1.51,GapM=2.48,ChargeM=1.13,DodgeM=.58,PeriodSeconds=3.15;
    float WolfScale=1.14f;
    const TCHAR* Boreal=TEXT("Glassmane");
    const TCHAR* Desert=TEXT("Emberfox");
    const TCHAR* Lowland=TEXT("Duskrunner");
};
inline constexpr FRivalRules Rivals{};
struct FNiche;
struct FPedigree
{
    FAnatomy Body;
    int ParentA=-1,ParentB=-1;
    float Thrift=0;
    bool Family=false;
    void InheritThrift(float A,float B,FRandomStream& Dice){
        Thrift=FMath::Clamp(.5f*(A+B)+Dice.FRandRange(-Kin.Mutation,Kin.Mutation),0.f,1.f);
    }
    float Demand() const{return 1.f-Kin.Saving*Thrift;}
    float Scale() const{return Kin.LargeScale-Kin.BodyReduction*Thrift;}
};
struct FCohort
{
    int First=0,Count=0,Generation=0,Focus=-1,Founder=-1,Predated=0;
    float Mean=0,OriginalMean=0,Reserve=Kin.ReserveAtStart,Food=1,Drink=1;
    bool Monsoon=false;
    bool Wet() const{return Monsoon&&Generation%Kin.CycleSteps<Kin.WetSteps;}
    int End() const{return First+Count;}
};
struct FStand
{
    int Age=0;
    FWeather Care;
    FReservoir Reservoir;
    TSharedPtr<Primordial::FPond> Samples[2];
    FProcession Wildlife;
    FCohort Herd;
    bool Raining() const{return Care.Rain||Herd.Wet();}
    TArray<FCell> Cells;
    int Nursery=-1;
};
struct FForest
{
    TSharedPtr<FPlanetLab> Survey;
    int Seed=0,Native=-1,First=-1,Land=0;
    double RadiusKm=0,Star=0,Era=0,LandArea=0,Area[Types]={};
    int Sites[Types]={};
    TArray<FSite> Ground;
    TArray<int> SoilSites;
    FBasin Pools[2];
    Biosphere::FCrossing Corridor;
    TArray<int> Search[2];
    // IDs index a single birth ledger. Snapshots hold its high-water mark.
    TArray<FPedigree> Ledger;
    TArray<float> ThriftHistory;
    int Ancestor(int Steps) const;
    void FoundHerd();
    void FoundPack(uint32 RouteKey);
    void Breed(FStand& Next);
    void Recruit(FCohort& H,const FCohort& Old,float Pressure,bool Wolves,const FNiche* Range,TConstArrayView<float> Success={},int PairBirths=0);
    void ShiftRange(FStand& Next) const;
    double TrailPosition(bool Wolves,double Phase,bool Reverse) const;
    bool FindLakes(const AGenesis& P);
    void ExchangeWater(FStand& Next) const;
    double Transfer(int I,double RequestM3);
    void Remember();
    FStand Now;
    TArray<FStand> History;
    int Head=0,Available=0;
    void Build(const AGenesis& P);
    void Advance();
    void Rewind();
    void Count();
    bool Sow(int At,int Type,bool Focus=true);
    int Nearest(FVector D) const;
    float VisualCover(int Id,double Phase,bool Reverse) const;
    FVector Direction(int At) const;
    float Fitness(int At,int Type) const;
    FColor Tint(int At,FColor Base) const;
    double Percent(int Type) const {return LandArea>0?100.*Area[Type]/LandArea:0.;}
};
// A closed transplant trial. Terrain and climate are sampled from the live system.
// Only the last breeding cohort stays resident during long runs.
struct FNiche
{
    float Warm=0,Cold=0,Water=0,Plant=1,Prey=1,Packs=0,Predators=1;
    float Capacity=0,Game=0,HeatC=0,GroupCover=0;
    FAnatomy Optimum;
    const FLineageRules* Lineage=nullptr;
    bool Set(const AGenesis& P,int World);
    void SetClimate(float Moisture,float MeanC);
    void Adapt();
    void Cycle(float Meat,float Density);
    float Protection(const FAnatomy& Form) const;
    float Fitness(const FAnatomy& Form) const;
};
struct FPopulation
{
    int Leader=0;
    int64 Births=0;
    FForest Stock;
    FNiche Range;
    float Meat=0,Defense=0,Meal=0;
    void SelectLeader();
    int Breed(TConstArrayView<float> Success={},TArray<FIntPoint>* Parents=nullptr,int PairBirths=0);
    float PressureOn(const FPopulation& Other) const;
    void Respond(const FPopulation& Other,float Threat,bool Contact);
};
struct FHunts
{
    int Elk=0,Wolves=0;
    int Total() const{return Elk+Wolves;}
    float Share() const{return Total()?float(Elk)/Total():.5f;}
    int Lead() const{return Share()>Rivals.LeadShare?1:Share()<1.f-Rivals.LeadShare?-1:0;}
};
struct FColony : FPopulation
{
    int World=-1;
    FPopulation Pack;
    bool Contact=true;
    FHunts Recent,Counting;
    TArray<FHunts> History;
    int FirstReversal=0,SampleSteps=0;
    void Evolve();
    void SetContact(bool Enabled);
};
struct FRadiation
{
    TArray<FColony> Branches;
    FPedigree Ancestor,Portrait,WolfAncestor,WolfPortrait;
    bool Paired=false,PauseOnLead=false;
    int DisplayLead=0;
    int Source=-1,Founder=-1,SourceGen=0,Selected=0,Elapsed=0;
    double Fraction=0,Time=0;
    bool Original=false,Paused=true;
    void Advance(int Steps);
    bool Plant(const AGenesis& P,const FForest& G,bool WithWolves=false);
};
enum class EView:uint8 { Free, Rise, Grove, Globe, Lake, Pond };
bool Validate(FString& Error);
}
