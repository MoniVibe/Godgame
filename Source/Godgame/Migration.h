#pragma once
#include "CoreMinimal.h"
#include "Vitality.h"
#include "Fauna.h"

class AGenesis;
struct FSurfaceSample;
namespace Biosphere
{
// Established ranges use latitude sine, rain fraction, metres and Celsius.
// Route distances are metres along the surface. IDs are stable within a route.
struct FRangeRules
{
    // Trait classes span [0,1]. Stop long seeks once changes fall below
    // the frequency tolerance, with a hard bound for astronomical dates.
    static constexpr int Classes=13;
    int YearsPerGeneration=1,MaxGenerations=256;
    double FrequencyTolerance=1.e-8;
    int DesiredRoutes=32,Attempts=2400,MaxLegs=24,MinLegs=6;
    // Approach work per frame. Finish a whole leg before yielding.
    int SurveyRowsPerFrame=9,ProbesPerFrame=1200;
    double MinSeparationKm=490,MinLengthKm=720,CheckSpacingKm=2,MinElevM=38,PassM=2400;
    double DispersalKm=1200.; // longest direct overland leg a new adult may travel in one year
    double TrailWidthM=48,SpacingM=4.3,PackDistanceM=17,PackLagDays=.002;
    double SwayPerStride=.046,TrailFraction=.12; // lateral cycle and retained share of migration lag
    double RankM=3.2,FlankM=6.,FanM=1.6,WanderM=.65; // pack spacing and lateral variation
    double ApproachM=4.2,BufferM=3.,AlarmTurn=.62; // approach at the tail, extra clearance, steering fraction
    int Columns=11,MinMembers=150,MaxMembers=296,PackSize=6,PackCount=2;
    double CrownSize=.79; // minimum adult scale; a smaller herd member reads as young
    // Antlers follow the body: an adult bull elk carries them (FRangeAnimal::Male).
    static bool Antlered(bool Wolf,bool Male,int AgeSteps,int AdultSteps){return !Wolf&&Male&&AgeSteps>=AdultSteps;}
    double WatchRadiusM=1300,DetailM=56,ViewHeightM=3.6,ViewDistanceM=10.8;
    double WalkMps=2.6,MarchSeconds=18,YearSeconds=15,MinTravelMPerDay=1000;
    double GroundRate(double SpeedMPerDay) const{return WalkMps/FMath::Max(MinTravelMPerDay,SpeedMPerDay);}
    double SummerRangeC=16,TemperatureWeight=.32;
    FColor Gold={193,86,22},Hind={151,58,20},Cream={252,190,88},Wolf={62,76,112};
};
inline constexpr FRangeRules RangeRules{};
struct FPreference
{
    const TCHAR* Name;
    double StartMin,StartMax,EndMax,BestRain,IdealC,ReliefM,GreenupDays;
};
inline constexpr FPreference Grazers[]={
    {TEXT("Amber elk"),.21,.43,.66,.38,18,400,8},
    {TEXT("Frost elk"),.38,.54,.72,.46,9,920,15}
};
enum class EAtlas:uint8 { Off,Routes,Population,Biomes,Minerals,Count };
struct FRangeCensus
{
    int Through[FRangeRules::Classes]{};
    int Occupied=0;
    double Mean=0;
    static float Trait(int I){return float(I)/(FRangeRules::Classes-1);}
    float Resolve(int Rank) const;
};
struct FRangeGenes
{
    double Frequency[FRangeRules::Classes]{};
    int Generation=-1;
    bool Settled=false;
    void Seek(int Target,float Pressure);
    FRangeCensus Count(int Members) const;
};
// Annual recruitment into existing herd places. Distances in metres.
struct FFamilyRules
{
    double FirstCalfYears=.72,MatureYears=2.,TrialYears=.48;
    double Fertility=.87,DroughtPenalty=.28,CalfScale=.53,SpacingM=2.25;
    double AdultRisk=.055,WoundRisk=.19,DryRisk=.11,TrialEndYears=.94;
    double TourSeconds=24,Leave=.28,Orbit=.44,Return=.60,Arrive=.80,ReviewYears=4;
};
inline constexpr FFamilyRules FamilyRules{};
struct FRecruit
{
    int Parent=-1,Mate=-1,Slot=-1,Season=0;
    double Born=0,Lost=0;
    ELoss Cause=ELoss::None;
    float Thrift=0;
    bool Alive(double Day,double Year) const{
        return Day>=Born&&(Lost==0||Day<Lost)&&Day<Born+VitalLaw.AdultYears*Year;
    }
};
struct FTraveller;
struct FPassage;
// One range ration feeds one adult for one grazing interval.
struct FPastureLaw
{
    int StepsPerYear=12,LeanSteps=3,AdultSteps=18;
    // Young per breeding female per year. Only females bear; a male of the
    // group sires. (Twice the old per-adult rates, so an even herd breeds as before.)
    double StorageSteps=5.,SeedBank=.115,Regrowth=.97,AnnualCalves=.68;
    double CalfRation=.6,PackRation=.28,AnnualPups=.36;
    // Fraction of a fresh elk carcass still edible after natural death or famine.
    double FallenShare=.5,StarvedShare=.25;
    double PupRation=.6; // fraction of an adult wolf ration
    bool CacheMeat=true; // keep leftovers smaller than a full portion
    int LitterSize=4; // attempts per breeding pair per year, zero keeps the old one pup per female rule
    double PupChance=.75; // chance per attempt
    int MateQ=750; // worth of an available mate at the destination, thousandths
    int SpaceQ=750; // worth of an entire pack's worth of free territory, thousandths
    int TrailHungerQ=250; // worth of seeking new ground at full hunger, thousandths
    bool Disperse=true; // young adult wolves may follow a less crowded feeding trail at a junction
    double MaleShare=.5; // chance a newborn or founder is male, from the seeded stream
    double AdultMortality=.045,PackMortality=.14,CalfLoss=.1;
    int MaxSlots=8192;
};
inline constexpr FPastureLaw Pasture{};
// The far-level individual: id, mother, birth step, unfed steps and wound
// fraction. Folk keep this record as their life (Folk.h); keep its fields.
struct FResident
{
    int Id=0,Parent=0,Born=0,Lean=0;
    float Damage=0;
    bool Alive()const{return Id>0;}
    friend FArchive& operator<<(FArchive& Ar,FResident& A){
        return Ar<<A.Id<<A.Parent<<A.Born<<A.Lean<<A.Damage;
    }
};
// One elk or wolf of a range: the resident record plus its father (Sire, 0
// for founders) and its stored soul, founded from its kind row and inherited
// from both parents.
struct FDiet
{
    // Food or lean steps already track energy. The other stores are fractions of capacity.
    float Protein=.7f,Water=.7f,Minerals=.7f,Trace=.7f;
    uint8 Plant=0,Meat=0,Plastic=0;
    float PlantPractice=0,MeatPractice=0,Browse=0,Eaten=0;
    friend FArchive& operator<<(FArchive& Ar,FDiet& G){
        return Ar<<G.Protein<<G.Water<<G.Minerals<<G.Trace<<G.Plant<<G.Meat<<G.Plastic
            <<G.PlantPractice<<G.MeatPractice<<G.Browse<<G.Eaten;
    }
};
// The last perceived point in metres relative to the rear of the herd.
// Never refer to the current position of an animal through a stale slot.
struct FLocalMemory
{
    FVector2f Point{0,0};
    float ExpiresS=0; // within this grazing interval, zero means no observation
    bool Danger=false;
    bool Active(double Seconds)const{return ExpiresS>Seconds;}
    bool Valid()const{return !Point.ContainsNaN()&&FMath::IsFinite(ExpiresS)&&ExpiresS>=0;}
    void Remember(FVector2D At,double Until,bool Threat){Point=FVector2f(At);ExpiresS=float(Until);Danger=Threat;}
    friend FArchive& operator<<(FArchive& Ar,FLocalMemory& M){return Ar<<M.Point<<M.ExpiresS<<M.Danger;}
};
struct FRangeAnimal:FResident
{
    FDiet Gut;
    FLocalMemory Contact;
    FVector2f Foot{0,0}; // settled position in the crossing frame for animals on the trail
    bool Placed=false;
    int Sire=0;
    FSoul Soul;
    bool Male=false; // drawn at birth from the seeded stream (Pasture.MaleShare); antlers follow (FRangeRules::Antlered)
    FRangeAnimal()=default;
    FRangeAnimal(int InId,int InParent,int InSire,int InBorn){Id=InId;Parent=InParent;Sire=InSire;Born=InBorn;}
    friend FArchive& operator<<(FArchive& Ar,FRangeAnimal& A){
        return Ar<<static_cast<FResident&>(A)<<A.Sire<<A.Soul<<A.Male;
    }
};
// Grazing takes time, and watching takes it away (the vigilance-foraging
// trade-off: Lima and Dill 1990; elk in wolf country, Laundre et al. 2001).
// When the grass left cannot feed the whole herd, the elk graze it down in a
// scramble: each one's place in it is a weighted random draw (Efraimidis and
// Spirakis 2006) whose weight is the share of its grazing time it spends
// biting, so a wary elk is more often among the unfed. When the grass is
// enough for all, watching costs nothing. Near and far charge the same
// thing: in the day Watch and Run displace Graze.
struct FGrazeLaw
{
    double WatchShare=.3; // share of grazing time a fully cautious elk (caution 1) spends watching, not biting
    double Biting(double Caution) const{return FMath::Max(.01,1.-WatchShare*Caution);}
};
inline constexpr FGrazeLaw GrazeLaw{};
// Far-away hunts: a hungry wolf that chooses to hunt meets a few elk, goes for
// the most exposed and the outcome comes from both bodies and both souls'
// choices. Steps are the range's monthly steps; exposure is dimensionless.
struct FHuntLaw
{
    int FirstHuntSteps=6;          // months before leaving the family to hunt
    int MeetSample=6;              // elk a hunting wolf comes across in one step
    int AssistMax=1;               // hunting packmates that join one wolf's hunt
    double AssistShare=.5;         // strength a joining packmate adds, per unit of its condition
    double KillRate=.55;          // kill hazard per unit of party strength and victim exposure
    double YoungExposure=1.5;      // added exposure of a newborn, falling to 0 at adulthood
    double OldExposure=1.2;        // added exposure per OldSteps of age beyond OldSteps
    int OldSteps=120;              // age in steps after which an elk counts as old (ten years)
    double WoundExposure=2.;       // added exposure per unit of damage or lost leg function
    double LeanExposure=.5;        // added exposure at LeanSteps unfed steps
    double CautionCover=.6;        // exposure is divided by 1 + this x caution (the cautious notice sooner)
    // Defenders round a far quarry: the one standing (a charging bull or a
    // guarding mother) plus the herd mates within the day's group distance in
    // the march formation, filled as the herd is to its founding size.
    int FormationNeighbours=4;     // herd places within NurseryLaw.GroupM (5.2 m) of a place at RangeRules.SpacingM (4.3 m)
    float BraceDamage=.5f;         // a wound beyond this keeps an elk from bracing its antlers
    // Exposure factor of the victim's chosen act; a young's factor also takes its mother's.
    double FleeExposure=1.,ChargeExposure=.55,HideExposure=.7,BoltExposure=1.1,GuardExposure=.6,LeaveExposure=1.3;
    double ChargeWoundChance=.35,GuardWoundChance=.25; // an escape by charge or guard wounds the lead hunter
    float HunterWound=.35f;        // damage dealt to that hunter
    double EscapeWoundChance=.3;   // an escaping victim is bitten
    float VictimWound=.3f;         // damage dealt to it
    float HealPerStep=.08f;        // damage healed per step
    double HungerPerLean=.25;      // hunger per unfed step, on top of the share of the pack's food missing
    int WolfRecords=1024;         // complete wolf lives retained per range in addition to the living
    int LedgerSize=128;            // deaths kept per range, newest last
};
inline constexpr FHuntLaw HuntLaw{};
// One death in a range's ledger. By is the killer's id: a wolf of the range
// for Predation, an outside hunter's own id for Taken, 0 when nothing killed it.
struct FRangeDeath
{
    int Id=0,By=0,Step=0;
    ELoss Cause=ELoss::None;
    bool Wolf=false;
    friend FArchive& operator<<(FArchive& Ar,FRangeDeath& D){return Ar<<D.Id<<D.By<<D.Step<<D.Cause<<D.Wolf;}
};
// A note of one far-away decision or hunt, for checks. Not saved.
struct FHuntNote
{
    int Step=0,Hunter=0,Victim=0;
    bool Hunted=false,Found=false,Killed=false,HunterWounded=false,VictimWounded=false;
    float Hunger=0,Exposure=0,Damage=0;
    int Age=0;               // victim age in steps
    FSoul HunterSoul,VictimSoul;
    EFaunaAct Act=EFaunaAct::Count,Guard=EFaunaAct::Count;
    EFaunaAct Lead=EFaunaAct::Count,Help=EFaunaAct::Count; // press or withdraw when the quarry was defended
    int Helper=0;            // the packmate that joined, 0 if none
};
// Counts for checks over long runs, by class: animal-steps at risk, met by a
// hunter, chosen as quarry and killed; deaths by cause; wolves' choices and
// fates. Soul thirds split the bold axis at -333 and 333. Not saved.
struct FHuntTally
{
    enum {AtRisk,Met,Chosen,Killed,Columns};
    int64 Age[3][Columns]{};   // young, adult, old (HuntLaw.OldSteps)
    int64 Wound[2][Columns]{}; // sound, wounded (damage > 0 or lame)
    int64 Lean[2][Columns]{};  // fed, lean (an unfed step or more)
    int64 Soul[3][Columns]{};  // by soul third
    int64 ElkSteps[3]{};      // living elk-steps by soul third, wolves or not (the base of death rates)
    int64 ElkDeaths[int(ELoss::Count)][3]{};
    int64 WolfSteps[3]{},Hunts[3]{},Led[3]{},Kills[3]{},Pressed[3]{},Withdrew[3]{},Wounded[3]{},WolfDeaths[int(ELoss::Count)][3]{};
    static int Third(const FSoul& S){const int B=S[ESoulAxis::Bold];return B< -333?0:B>333?2:1;}
};
// IDs are local to a route. An immigrant carries the original route key and ID
// alongside its new local ID. Its Parent and Sire still refer to its birthplace.
struct FNatalTrail
{
    int Local=0,Native=0;
    uint32 Home=0;
    int Moved=INDEX_NONE; // grazing step, unknown on a GRA5 import
    friend FArchive& operator<<(FArchive& Ar,FNatalTrail& A){return Ar<<A.Local<<A.Native<<A.Home<<A.Moved;}
};
// Birth facts stay on the live animal. On death a single compact record
// replaces it for ancestry queries. Native==0 denotes a local lifetime.
struct FWolfFate
{
    FNatalTrail Identity;
    int Parent=0,Sire=0,Born=0,Died=0;
    int16 Bold=0;
    bool Male=false;
    ELoss Cause=ELoss::None;
    friend FArchive& operator<<(FArchive& Ar,FWolfFate& A){
        return Ar<<A.Identity<<A.Parent<<A.Sire<<A.Born<<A.Died<<A.Bold<<A.Male<<A.Cause;
    }
};
// Query result only. Birth keys combine the natal route key and native ID.
// Home and Track are survey indices. Slot indexes Life.Wolves only while alive.
struct FWolfStory
{
    uint64 Key=0,Mother=0,Sire=0;
    int Home=INDEX_NONE,Track=INDEX_NONE,Slot=INDEX_NONE,LocalId=0;
    int Born=0,Moved=INDEX_NONE,Died=INDEX_NONE,Bold=0;
    bool Male=false;
    ELoss Cause=ELoss::None;
};
// A moving encounter in the tangent plane of the trailing edge of a herd.
// Small residents have a separate, monotone id space within each range.
struct FTrailAnimal:FRangeAnimal
{
    uint32 BirthRoute=0;
    int BirthId=0,BirthParent=0; // original local numbers for dispersing adults
    bool Hunter=false;
    float Food=0;
    uint8 Trait=0,Marks=0,Stride=128,Alarm=0;
    int FedStep=INDEX_NONE,Mentor=0;
    FVector2D Feeding{0,0}; // last successful feeding site, metres
    FVector2D Home{}; // preferred feeding ground in the moving herd frame, metres
    friend FArchive& operator<<(FArchive& Ar,FTrailAnimal& A){
        return Ar<<static_cast<FRangeAnimal&>(A)<<A.Hunter<<A.Food;
    }
};
inline constexpr double WolfStrideM=2.3,GrazerStrideM=3.1;
struct FTrailMove
{
    bool Fed=false,Alarmed=false; // outcomes retained across interrupted legs
    double TravelledM=0; // distance on completed legs this interval
    FVector2D Start{},Velocity{};
    double Until=0,StartS=0;
    int Id=0,Target=INDEX_NONE,Meal=0;
    bool Fleeing=false,Returning=false;
    double MovingS(double S)const{return FMath::Max(0.,FMath::Min(S,Until)-StartS);}
    FVector2D Destination{0,0}; // next feeding or resting site after handling
    double DepartS=0,TravelMps=0;
    FVector2D At(double S)const{
        const auto End=Start+Velocity*MovingS(S);
        if(!TravelMps||S<=DepartS)return End;
        return End+(Destination-End).GetClampedToMaxSize((S-DepartS)*TravelMps);
    }
    FVector2D Pace(double S)const{
        if(TravelMps&&S>=DepartS)return (Destination-At(S)).GetSafeNormal()*TravelMps;
        return S>=StartS&&S<Until?Velocity:FVector2D::ZeroVector;
    }
    friend FArchive& operator<<(FArchive& Ar,FTrailMove& M){
        return Ar<<M.Start<<M.Velocity<<M.Until<<M.Id<<M.Target<<M.Meal<<M.Fleeing;
    }
};
struct FTrailLaw
{
    int Places=32,MatureSteps=4; // initial founders, intervals to maturity
    float CrossingFood=.09f; // reserves per full-length crossing
    int CrossingQ=180; // full-length travel penalty, thousandths
    double SecondsPerDay=86400.; // SI seconds per Earth day, independent of the planet's spin
    double PackReachM=68.,PackSpreadM=24.; // range of founding pack sites behind the crossing
    double SearchM=39.,StalkMps=.84,ForageMps=.11; // voluntary approach and browsing speeds
    double PassHours=1.; // duration of a dispersed feeding-site search
    double EffortPerM=.0006; // reserve spent per metre during a pursuit
    double TrailBurstMps=9.2; // mature uninjured pack member
    double Browse=.008,MeatShare=.035; // grass rations per grazer, fresh elk equivalents per unit of food
    float Upkeep=.11f,BirthCost=.16f; // energy per grazing interval and per offspring
    double RearM=37.,FrontM=4.; // feeding grounds behind/ahead of last rank
    double RoamM=9.,ShiftM=14.; // local forage radius and maximum home shift per interval
    float KeepMeals=2.f,WeanMeals=2.f; // adult meals retained and target meals before independence
    int MemorySteps=4,AlarmLimit=3; // grazing intervals remembered, consecutive flights
    double AlertGainM=.55; // extra warning distance per remembered flight
    float PaceSpread=.09f,CostSpread=.12f; // fractions either side of neutral limb length
    float Limb(uint8 Stride)const{return (int(Stride)-128)/128.f;}
    float Cost(uint8 Stride)const{return Upkeep*(1.f+CostSpread*Limb(Stride));}
    int DangerQ=340; // dispersal worth after a flight, thousandths
};
inline constexpr FTrailLaw TrailLaw{};
// Derived from the current legs. Rebuilt from those legs on restore.
struct FApproach
{
    double At;
    int Hunter,Prey;
};
struct FFeedingLedger
{
    // Cumulative small hunter events on this range. Adults and Eligible are
    // adult-intervals. Energy totals use the same units as the reserve.
    int Adults=0,Eligible=0,Gifts=0,Targets=0,Trips=0,Kills=0,Scavenges=0;
    int Starved=0,YoungStarved=0,Orphans=0,Distant=0,Short=0,Unfunded=0;
    int ByPack=0,ByParent=0,ByRival=0,YoungKills=0,YoungByPack=0,ByCaregiver=0;
    int EnergyLimited=0,NutrientLimited=0,LaterHunts=0,LaterKills=0,LaterMeals=0;
    double Reserve=0,GiftFood=0,Meat=0,Browse=0;
    friend FArchive& operator<<(FArchive& Ar,FFeedingLedger& F){
        return Ar<<F.Adults<<F.Eligible<<F.Gifts<<F.Targets<<F.Trips<<F.Kills<<F.Scavenges
            <<F.Starved<<F.YoungStarved<<F.Orphans<<F.Distant<<F.Short<<F.Unfunded
            <<F.ByPack<<F.ByParent<<F.ByRival<<F.YoungKills<<F.YoungByPack<<F.ByCaregiver
            <<F.EnergyLimited<<F.NutrientLimited<<F.LaterHunts<<F.LaterKills<<F.LaterMeals
            <<F.Reserve<<F.GiftFood<<F.Meat<<F.Browse;
    }
};
struct FTrail
{
    FFeedingLedger HunterFood;
    double IntervalS=0; // duration of this grazing interval from the orbit
    void ResumeFeeding(struct FRangeLife& L,uint32 Key);
    TArray<FApproach> Approaches;
    bool Scanned=false;
    TArray<FTrailAnimal> Small;
    TArray<FTrailMove> Moves; // small slots then wolf slots, stable for this interval only
    int Next=1,PackKills=0,OtherKills=0,Losses=0;
    double Seconds=0,PackMeals=0,Scavenged=0; // raw food consumed from abandoned kills
    int Scavenges=0,Gifts=0,Returns=0;
    int Arrivals=0,Departures=0;
    double Season=0;
    double Recycled=0,Litter=0; // cumulative and pending pasture rations
    void Experience(FArchive& Ar);
    void Settle(uint32 Key,int Step);
    void SeekSites(struct FRangeLife& L,uint32 Key);
    void Crossings(struct FRangeLife& L,double To);
    void Resolve(struct FRangeLife& L,double At,int I,bool Feed);
    void Begin(const struct FRangeLife& L,uint32 Key);
    void Pass(struct FRangeLife& L,uint32 Key,double To);
    void Forage(struct FRangeLife& L,uint32 Key,double LocalSeason=0.);
    void Families(FArchive& Ar,bool Legacy);
    bool Valid(const struct FRangeLife& L)const;
    friend FArchive& operator<<(FArchive& Ar,FTrail& T);
};
struct FRangeLife
{
    FTrail Trail;
    int Arrived=0,Departed=0;
    TArray<FNatalTrail> Abroad; // living wolves from other trails only
    TArray<FWolfFate> WolfFates; // newest last, independent of slot reuse
    int EarlierWolves=0; // deaths before an older save was imported, or beyond retention
    TArray<FRangeAnimal> Elk,Wolves;
    int Founders=0,Step=0,Next=1,Calves=0,Pups=0,Hunted=0,Starved=0,Lost=0,PackLost=0,Taken=0,PackTaken=0;
    double Grass=0,Rations=0,LocalFood=0;
    TArray<FRangeDeath> Dead; // the latest HuntLaw.LedgerSize deaths
    TArray<FHuntNote>* Notes=nullptr; // a check's listener; never saved
    FHuntTally* Tally=nullptr;        // a check's counter; never saved
    bool Active()const{return Founders>0;}
    double Cover()const{return Active()?Grass/(Founders*Pasture.StorageSteps):1.;}
    int Living(bool Pack=false)const;
    // Founders' souls come from the kind rows on a stream keyed by the route.
    void Start(int Count,uint32 Key);
    void Advance(int Goal,struct FCrossing& Route,double Origin,double Year,const FPastureLaw& R);
    void RemovePack();
    bool Valid()const;
    // How hungry a wolf is, 0..1: the share of its ration the pack's food
    // cannot cover this step, plus its unfed steps.
    double Hunger(const FRangeAnimal& Wolf)const;
    // A wolf's choice to hunt, through the same soul rows near and far.
    bool WillHunt(const FRangeAnimal& Wolf)const;
    int Index(bool Wolf,int Id)const;
    friend FArchive& operator<<(FArchive& Ar,FRangeLife& L);
};
struct FCrossing
{
    FRangeLife Life;
    int GrazersAlive()const{return Life.Active()?Life.Living():Members;}
    int WolvesAlive()const{return Life.Active()?Life.Living(true):RangeRules.PackSize*RangeRules.PackCount;}
    uint64 WolfKey(int Slot) const;
    bool Present(int Slot)const{
        if(!Life.Active())return true;
        return Slot<Members?Life.Elk.IsValidIndex(Slot)&&Life.Elk[Slot].Alive():
            Life.Wolves.IsValidIndex(Slot-Members)&&Life.Wolves[Slot-Members].Alive();
    }
    TArray<FVector> Nodes;
    TArray<double> Metres;
    int Kind=0,Members=0;
    uint32 Key=0;
    int RankStride=1;
    float Dryness=0;
    double SunCycle[Pasture.StepsPerYear]{}; // latitude-weighted insolation
    TArray<double> GapKm; // indexed like the surveyed junctions
    mutable FRangeGenes Genes;
    TArray<FPatient> Patients;
    TArray<FRecruit> Kin;
    int FamilySeed=1;
    int Survivor(int Parent,double Day,double Year) const;
    void Recruit(double Year);
    const FRecruit* Child(int Slot,double Day,double Year) const;
    float Thrift(int Slot,const FRangeCensus& Census,double Day,double Year) const;
    FVitalBody Health(int Slot,double Day,double YearDays) const;
    FTraveller Member(const AGenesis& P,const FPassage& Herd,int Id) const;
    bool TrailMember(const AGenesis& P,const FPassage& Herd,int Slot,struct FAnimal& Out)const;
private:
    FTraveller March(const AGenesis& P,const FPassage& Herd,int Id) const;
    void SpaceHerd(const AGenesis& P,const FPassage& Herd) const;
public:
    double Length() const {return Metres.Last();}
    FVector At(double Distance) const;
    double Progress(const AGenesis& P,double Day) const;
    double SpeedMPerDay(const AGenesis& P,double Day) const;
};
enum class EWarning:uint8 { None,Seen,Heard,Relay };
struct FTraveller
{
    FVector Position,Forward;
    double Scale,Stride;
    int Id;
    bool Wolf;
    float Thrift=0;
    bool Crowned=false; // antlers, from the stored animal (FRangeRules::Antlered)
    EWarning Warning=EWarning::None;
    bool Fleeing=false;
    int Source=INDEX_NONE; // direct wolf slot, or the elk that gave the warning
};
struct FPassage
{
    FVector D,Forward;
    double Distance,Speed;
    int Sign;
    double PackLagM;
    bool Shore=false;
    FRangeCensus Census{};
    // Only expand a passage when someone asks for an individual.
    mutable TArray<FTraveller> Travellers{};
    mutable double RearM=0;
    mutable TArray<FTrailMove> Opening{};
};
// An individual a village could reach: where it is in the range records and
// how far from the asking place, in metres along the chord.
struct FRangeContact
{
    int Track=-1,Slot=-1,Id=0;
    bool Wolf=false;
    double DistanceM=0;
    int AgeSteps=0;
    float Damage=0,Hunger=0;
};
struct FRangeMap
{
    static bool Passable(const FSurfaceSample& S);
    static bool ClearLeg(const AGenesis& P,FVector A,FVector B,double Km,int& Probes);
    TArray<FCrossing> Tracks;
    TArray<TArray<int>> Junctions; // traversable wolf trails, derived by the survey, never saved
    TSharedPtr<struct FWinter> Winter;
    int Seed=0;
    double Age=0,Star=0;
    bool Published=false;
    double Epoch=0,Through=0,Year=0;
    FString File;
    bool Dirty=false,WriteFailed=false,Protected=false;
    void Settle(double Day,double YearDays);
    void Graze(double Day,const FPastureLaw& R=Pasture);
    bool Restore();
    bool Save();
    // Zero means missing. All lookups are read-only and use immutable birth keys.
    uint64 WolfKey(int Track,int Slot) const;
    bool WolfStory(uint64 Key,FWolfStory& Out) const;
    // Direct children include the dead. Descendants are living, nearest generation first.
    // Within a generation, oldest first with birth key as the tie break.
    void WolfChildren(uint64 Key,TArray<uint64>& Out) const;
    void WolfDescendants(uint64 Key,TArray<uint64>& Out) const;
    bool WolfHistoryPartial() const;
    TSharedPtr<struct FRangeDraft> Draft;
    void Build(const AGenesis& P,bool Incremental=false);
    FPassage Locate(const AGenesis& P,int Index) const;
    // The door for villages. Place is a position in the frame of
    // FTraveller::Position. Reads only; nearest first.
    void Within(const AGenesis& P,FVector Place,double RadiusM,bool Wolves,TArray<FRangeContact>& Out) const;
    // Wolves in reach that would hunt now (their own hunger and soul), hungriest first.
    void Threats(const AGenesis& P,FVector Place,double RadiusM,TArray<FRangeContact>& Out) const;
    // An outside hunter (its own id, its own id space) takes one living
    // individual. Recorded like any other death, cause Taken. False if it is gone.
    bool Take(int Track,bool Wolf,int Id,int Hunter);
};
}
