#pragma once
#include "CoreMinimal.h"
#include "Vitality.h"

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
    double TrailWidthM=48,SpacingM=4.3,PackDistanceM=17,PackLagDays=.002;
    int Columns=11,MinMembers=150,MaxMembers=296,PackSize=6,PackCount=2;
    // Regional adults use the same crown for display and contact.
    int CrownInterval=3;
    double CrownSize=.79; // minimum adult scale
    float AdultCrown(int Slot,double Scale) const{
        return Slot>=0&&CrownInterval>0&&Slot%CrownInterval==0&&Scale>CrownSize?1.f:0.f;
    }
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
    double StorageSteps=5.,SeedBank=.025,Regrowth=.97,AnnualCalves=.34;
    double CalfRation=.6,KillPerWolf=.48,PackRation=.42,AnnualPups=.18;
    double AdultMortality=.045,PackMortality=.14,CalfLoss=.1;
    int MaxSlots=8192;
};
inline constexpr FPastureLaw Pasture{};
struct FResident
{
    int Id=0,Parent=0,Born=0,Lean=0;
    float Damage=0;
    bool Alive()const{return Id>0;}
    friend FArchive& operator<<(FArchive& Ar,FResident& A){
        return Ar<<A.Id<<A.Parent<<A.Born<<A.Lean<<A.Damage;
    }
};
struct FRangeLife
{
    TArray<FResident> Elk,Wolves;
    int Founders=0,Step=0,Next=1,Calves=0,Pups=0,Hunted=0,Starved=0,Lost=0,PackLost=0;
    double Grass=0,Rations=0,LocalFood=0;
    bool Active()const{return Founders>0;}
    double Cover()const{return Active()?Grass/(Founders*Pasture.StorageSteps):1.;}
    int Living(bool Pack=false)const;
    void Start(int Count);
    void Advance(int Goal,struct FCrossing& Route,double Origin,double Year);
    void RemovePack();
    bool Valid()const;
    friend FArchive& operator<<(FArchive& Ar,FRangeLife& L);
};
struct FCrossing
{
    FRangeLife Life;
    int GrazersAlive()const{return Life.Active()?Life.Living():Members;}
    int WolvesAlive()const{return Life.Active()?Life.Living(true):RangeRules.PackSize*RangeRules.PackCount;}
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
    double Length() const {return Metres.Last();}
    FVector At(double Distance) const;
    double Progress(const AGenesis& P,double Day) const;
    double SpeedMPerDay(const AGenesis& P,double Day) const;
};
struct FPassage
{
    FVector D,Forward;
    double Distance,Speed;
    int Sign;
    double PackLagM;
    bool Shore=false;
    FRangeCensus Census{};

};
struct FTraveller
{
    FVector Position,Forward;
    double Scale,Stride;
    int Id;
    bool Wolf;
    float Thrift=0;
};
struct FRangeMap
{
    static bool Passable(const FSurfaceSample& S);
    static bool ClearLeg(const AGenesis& P,FVector A,FVector B,double Km,int& Probes);
    TArray<FCrossing> Tracks;
    TSharedPtr<struct FWinter> Winter;
    int Seed=0;
    double Age=0,Star=0;
    bool Published=false;
    double Epoch=0,Through=0,Year=0;
    FString File;
    bool Dirty=false,WriteFailed=false,Protected=false;
    void Settle(double Day,double YearDays);
    void Graze(double Day);
    bool Restore();
    bool Save();
    TSharedPtr<struct FRangeDraft> Draft;
    void Build(const AGenesis& P,bool Incremental=false);
    FPassage Locate(const AGenesis& P,int Index) const;
};
}
