#pragma once
#include "Habitats.h"
#include "AnimalFocus.h"
#include "AxialRig.h"
#include "Vitality.h"
#include "Fauna.h"

class AGenesis;
namespace Biosphere
{
// A unit represents the nutrients in one fully laden plant. Rates are per
// second of accelerated local play. Rain and ground moisture range from 0 to 1.
struct FFoodWebRules
{
    double StepSeconds=.10,RadiusM=34,RefocusM=16,ActiveHeightM=30;
    double CellM=5.;
    int RewindBytes=16*1024*1024;
    int ShoalAttempts=160,ShoalSize=32,Newts=10;
    float NurseryDepthM=6,SwimDepthM=1.2f,SwimSpeedFactor=1.22f,WadeSpeedFactor=.82f;
    int HistorySteps=300,PreyPerFox=8,MaxFoxes=4,MaxHares=72;
    float InitialFood=.69f,InitialSoil=.86f,InitialLitter=.32f;
    float Recharge=.46f,WaterLoss=.19f,WaterPerUnit=.27f;
    float Growth=.23f,Wither=.32f,Rot=.22f,Germination=.12f;
    float Bite=.34f,Assimilation=.64f,FoxEfficiency=.57f;
    float HareBurn=.038f,FoxBurn=.046f,HareStart=.56f,FoxStart=.74f;
    float HareSpeedMps=1.66f,EscapeMps=3.55f,FoxSpeedMps=4.7f;
    float FleeRangeM=3.9f,BiteRangeM=.82f,CatchRangeM=1.08f;
    float Sated=.86f,Reproduce=1.02f,FeedDelayS=1.25f,HuntDelayS=4.2f;
    float YoungEnergy=.37f,MatureSeconds=9.f;
};
inline constexpr FFoodWebRules Web{};
struct FSeedling
{
    FVector Base,Forward;
    EZone Zone;
    float Rain,Height;
    float DepthM=0;
};
struct FDeposit
{
    FVector Base;
    const Matter::FSubstance* Item;
    int Capacity;
};
struct FReading
{
    int Sites=0,Available=0,Nearest=INDEX_NONE;
    double DistanceM=DBL_MAX;
};
struct FHerb
{
    float Food=0,Water=0;
};
enum class ELocomotion:uint8 { Land,Swimmer,Amphibian,Flyer };
enum class EActivity:uint8 { Rest,Watch,Explore,School,Forage,Feed,Hunt,Flee,Hide,Home,Perch,Notice,Cluster,Stalk,Burst,Strike,Hold,Struggle,Yield,Contest,Scavenge,Track,Recoil };
struct FDispositionRules
{
    double RelayGain=.76;
    float NervousM=1.35f,SocialRangeM=5.5f,PersonalSpaceM=1.4f,ScoutM=4.5f;
    float DriftMps=.72f,SchoolMps=1.3f,SeekCoverM=7.f,FeedingS=.65f;
    int AlertTicks=17,PatrolTicks=46,PoseHz=30;
    float Small=.73f,Large=1.32f;
};
inline constexpr FDispositionRules Habit{};
inline uint8 FounderBuild(uint32 Key){return uint8((Key*2654435761u)>>24);}
inline uint8 FounderMarks(uint32 Key){return uint8((Key*2246822519u+3266489917u)>>21);}
inline float RelativeBuild(uint8 Trait){return FMath::Lerp(Habit.Small,Habit.Large,float(Trait)/255.f);}
struct FAnimal
{
    FVector Position,Heading;
    EZone Zone;
    bool Hunter=false;
    float Energy=0,Rest=0,Age=0,Stride=0;
    uint32 Id=0;
    FAnimalFocus Focus{};
    ELocomotion Mode=ELocomotion::Land;
    uint8 Roost=255;
    bool Returning=false;
    uint8 Trait=FounderBuild(Id);
    float DepthM=0;
    // Independent inherited markings and disposition. Activity and alarm
    // are transient, and travel with the animal through the rewind ring.
    uint8 Marks=FounderMarks(Id);
    // The animal's stored soul. Founders draw it on a stream keyed by their
    // id; young inherit it from the parent (Ecology.cpp, births).
    FSoul Soul=FFaunaSouls::Settled(Hunter,Id);
    uint8 Alarm=0;
    int8 Bend=0;
    EActivity Activity=EActivity::Rest;
    // Views of the soul in 0..1: boldness, and order (keeping company).
    float Bold()const{return float(Soul[ESoulAxis::Bold]+1000)/2000.f;}
    float Social()const{return float(Soul[ESoulAxis::Law]+1000)/2000.f;}
    bool Aquatic()const{return Mode==ELocomotion::Swimmer||Mode==ELocomotion::Amphibian;}
    double Maturity()const{return .51+.49*FMath::Min(1.f,Age/Web.MatureSeconds);}
    float BuildScale()const{return RelativeBuild(Trait);}
    // Continuous size variation within a shared body plan.
    float Variation()const{return float(Trait)/255.f;}
};
struct FFlightRules
{
    int MaxPairs=5,ProbeCount=72,MutationSteps=16;
    double ProbeM=8.,MinDropM=1.15,OutcropM=2.6,SpacingM=3.,CruiseM=3.8,LandingM=.45;
    float ShortSpanM=1.5f,LongSpanM=3.3f,CruiseMps=7.2f,RestS=2.4f;
    float BeakM=.48f,GraspM=.58f,JawM=.27f,SwimGain=.36f;
    float Span(const FAnimal& A)const{return FMath::Lerp(ShortSpanM,LongSpanM,A.Variation());}
    float Reach(const FAnimal& A)const{
        return (A.Mode==ELocomotion::Flyer?BeakM:A.Mode==ELocomotion::Amphibian?GraspM:
            A.Mode==ELocomotion::Swimmer?JawM:0.f)*A.Variation();
    }
};
inline constexpr FFlightRules FlightLaw{};
// Preserve the family palette and marking type. Vary detail and adult build.
inline uint8 MutateBuild(uint8 Build,uint32 Key)
{
    const int Shift=FMath::RoundToInt((2.f*FounderBuild(Key)/255.f-1.f)*FlightLaw.MutationSteps);
    return uint8(FMath::Clamp(int(Build)+Shift,0,255));
}
inline void InheritBody(uint8 Build,uint8 Coat,uint32 Key,uint8& Trait,uint8& Marks)
{
    Marks=(Coat&0xfc)|(FounderMarks(Key)&3);
    Trait=MutateBuild(Build,Key);
}
struct FLedge {FVector Base,Out;double DropM;};
struct FReefRules
{
    int Samples=2,MaxGardens=4;
    double RangeM=5.5,SpacingM=3.,ShelterM=2.75,PulseM=10.;
    float GrowthPerS=.24f,Capacity=1.5f,Release=1.f,FlashS=1.6f;
};
inline constexpr FReefRules Reef{};
struct FGarden
{
    int Anchor;
    float Reserve,Flash=0;
    float Growth()const{return FMath::Clamp((Reserve-Reef.Samples*Matter::FoodUnitsPerSample)/Reef.Release,0.f,1.f);}
};
enum class EReefAction:uint8 { Gather,Plant,Bloom };
enum class EWeather : uint8 { Local, Drought, Rain };
// Warning carries the last observation, never a live lock on an unseen hunter.
inline double RelayAlarm(double Strength,double DistanceM,double RangeM)
{
    return Strength*Habit.RelayGain*FMath::Max(0.,1.-DistanceM/RangeM);
}
struct FSurfRules
{
    double FishM=.0095,NewtM=.011,HunterScale=1.44,YoungScale=.94,Growth=.17;
    double StrikeM=13,KillM=16,ChaseM=7,WarningM=6,TraceM=9;
    float Panic=.53f,Turn=.26f,Look=.095f,DecayPerS=.32f;
    float BurstM=4.8f,WalkMps=1.85f,BurstMps=6.8f,DartMps=4.8f;
    double YawDegS=230,AccelerationMps2=10,StrikeDot=.63,SlackM=.48;
    int NoticeTicks=4,HoldTicks=18,MissTicks=7,TraceTicks=63;
    float ScrapShare=.17f;
};
inline constexpr FSurfRules Surf{};
inline double SkinUnit(const FAnimal& A){
    return (A.Mode==ELocomotion::Swimmer?Surf.FishM:Surf.NewtM)*
        (A.Hunter?Surf.HunterScale:Surf.YoungScale+Surf.Growth*A.Variation());
}
// Angles are relative to the skull. External translation never enters the
// distance history. The same section frames drive collision, skin and bones.
struct FSwimLaw
{
    double Pivot=32,End=160,JointSoftRad=.11,JointLooseRad=.39;
    double DragPerS=2.6,ImpulseMps=4.5,MaxDriftMps=6,StillRelax=.15;
    double AvoidM=2.2,MarginM=.26;
    int RunSeconds=12,PushTick=30;
};
inline constexpr FSwimLaw SwimLaw{};
struct FSwimPath
{
    static constexpr int N=12;
    float Lag[N+1]{};
    float Stroke=.33f;
    double Sample(double T)const{
        const double X=FMath::Clamp(T*N,0.,double(N));
        const int K=FMath::Min(int(X),N-1);
        return FMath::Lerp(double(Lag[K]),double(Lag[K+1]),X-K);
    }
    FSwimPath Follow(double TurnRad,double TravelM,double TailM,double Flex)const{
        FSwimPath Next=*this;
        const double Shift=TravelM/FMath::Max(.001,TailM);
        const double Limit=FMath::Lerp(SwimLaw.JointSoftRad,SwimLaw.JointLooseRad,Flex);
        for(int J=1;J<=N;J++){
            const double T=double(J)/N;
            const double Raw=T<Shift?TurnRad*T/Shift:TurnRad+Sample(T-Shift);
            const double Prev=Next.Lag[J-1];
            Next.Lag[J]=float(FMath::Clamp(Raw,Prev-Limit,Prev+Limit));
        }
        return Next;
    }
};
struct FSwimCurve
{
    static constexpr int Links=24;
    static constexpr double Step=8.,First=-16.;
    FVector2D Axis[Links+1],Lateral[Links+1];
    void Build(const FSwimPath& Path,const FAxialRig& Rig,double Wave){
        Axis[0]=FVector2D::ZeroVector;
        for(int J=0;J<=Links;J++){
            const double T=FMath::Clamp((First+J*Step-SwimLaw.Pivot)/(SwimLaw.End-SwimLaw.Pivot),0.,1.);
            const double Envelope=FMath::Lerp(T*T,T,Rig.Flex);
            const double Arc=Path.Sample(T)+FMath::Sin(Wave-T*(3.6+5.8*Rig.Flex))*
                Envelope*(.49+.65*Rig.Flex)*Path.Stroke;
            double Sn,Cs;
            FMath::SinCos(&Sn,&Cs,Arc);
            Lateral[J]=FVector2D(Sn,Cs);
            if(J){
                const auto Mid=(Lateral[J]+Lateral[J-1]).GetSafeNormal();
                Axis[J]=Axis[J-1]+FVector2D(-Mid.Y,Mid.X)*(Step*Rig.Length);
            }
        }
        const auto Centre=Axis[int((SwimLaw.Pivot-First)/Step)];
        for(auto& P:Axis)P-=Centre;
    }
    FVector2D At(double U,double Width=0)const{
        const double Location=(U-First)/Step;
        const int J=FMath::Clamp(FMath::FloorToInt(Location),0,Links-1);
        const double T=Location-J;
        return FMath::Lerp(Axis[J],Axis[J+1],T)+FMath::Lerp(Lateral[J],Lateral[J+1],T)*Width;
    }
};
inline double StrokePhase(const FAnimal& A,double Seconds){
    return A.Id+Seconds*AxialLaw.IdleRadS+A.Stride*AxialLaw.WaveRadPerM;
}
struct FSurfMotion
{
    FSwimPath Path;
    FVector Drift=FVector::ZeroVector;
    FVector Danger=FVector::ZeroVector;
    float Speed=0,Fear=0;
    int Delay=0,Grip=0,Miss=0;
    uint32 Victim=MAX_uint32,Owner=MAX_uint32;
};
enum class ESignal:uint8 { Rush,Strike,Kill,Warning };
struct FSignal { FVector At,Source; double Range,Force; ESignal Kind; };
struct FRemains { FVector At; int Age; float Food; };
struct FInjury { FVitalBody Body; FTrauma Trauma; uint8 Pigment=1; };
struct FCommunity
{
    TMap<uint32,FInjury> Injuries;
    FBloodField Blood;
    int Escapes=0,ScentSteps=0;
    FAxialRig Lineage;
    int CourseIndex=INDEX_NONE;
    TMap<uint32,FSurfMotion> Motion;
    TArray<FSignal> Sounds;
    TArray<FRemains> Scraps;
    TArray<FHerb> Herbs;
    TArray<FGarden> Gardens;
    TArray<FAnimal> Animals;
    TArray<int> Remaining; // Per deposit, in whole samples
    TArray<int> Samples;   // Per local material, including picked forage
    double PickedFood=0;
    double Soil=0,Litter=0;
    uint32 NextId=0;
    int Ticks=0,Meals=0,Kills=0,Births=0,Lost=0;
    int Crossings=0,WaterMeals=0,WaterKills=0,Landings=0,AirMeals=0;
    EWeather Weather=EWeather::Local;
    double Stock() const;
    double Forage() const;
    int Hunters() const;
};
struct FPlot
{
    bool OnTrail=false;
    const FAxialRig& Rig(const FAnimal& A)const{
        static const FAxialRig Standard;
        return A.Mode==ELocomotion::Swimmer&&A.Hunter?Now.Lineage:Standard;
    }
    double RadiusM=Web.RadiusM;
    FVector Centre;
    TArray<FSeedling> Plants;
    TArray<FSphere> Blocks;
    TArray<int> TreeBlocks; // Indices into Blocks for trunk and crown sight tests.
    TArray<FSphere> Reefs;
    bool Skeleton=false;
    FVector2D LocalPoint(FVector Position)const{
        FVector X,Y;Centre.GetSafeNormal().FindBestAxisVectors(X,Y);
        return {(Position-Centre)|X,(Position-Centre)|Y};
    }
    FVector WorldPoint(FVector2D At)const{
        FVector X,Y;Centre.GetSafeNormal().FindBestAxisVectors(X,Y);
        return Centre+X*At.X+Y*At.Y;
    }
    bool Push(uint32 Id,FVector Impulse);
    TArray<FLedge> Ledges;
    TArray<FDeposit> Deposits;
    TArray<const Matter::FSubstance*> Materials;
    int SeaFruit=INDEX_NONE;
    int ReefSite(const FVector& From) const;
    bool Tend(EReefAction Action,const FVector& From);
    int Tracked=INDEX_NONE;
    FVector CameraOffset=FVector::ZeroVector;
    bool Notebook=false;
    int Selected=0;
    FReading Survey(int Material,const FVector& From) const;
    bool Gather(int Material,const FVector& From);
    void Remember();
    void CycleCourse(int Seed);
    FCommunity Now;
    TArray<FCommunity> History;
    int Head=0,Count=0,HistoryLimit=0;
    double Accum=0;
    int PoseFrame=0;
    const FCommunity* Previous() const{
        if(Count==0)return nullptr;
        const auto& Last=History[(Head+HistoryLimit-1)%HistoryLimit];
        return Last.Ticks==Now.Ticks-1?&Last:nullptr;
    }
    double PoseAlpha() const{return FMath::Clamp(Accum/Web.StepSeconds,0.,1.);}
    bool Dirty=true;
    void Start(const AGenesis& P);
    void Advance(const AGenesis& P);
    void Rewind();
    void CycleWeather();
};
}
