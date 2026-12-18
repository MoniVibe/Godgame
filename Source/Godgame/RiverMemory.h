#pragma once
#include "Migration.h"

namespace Biosphere
{
// Local metres, seconds of field observation. Does not advance the orbital calendar.
struct FBankRules
{
    int ThawGenerations=12,Hz=10,PrintEvery=5,CheckpointSeconds=4;
    double Duration=44,FilmDiversion=9,TrackLife=7,MemoryLife=32;
    double BankM=16,WidthM=4,BendM=2.4,WavelengthM=13,LengthM=100;
    double DrinkReachM=.8,SeeM=8,CallM=29,ImitateM=9,SmellM=13,StandoffM=6;
    double SipS=1.4,ReturnS=7,SearchDelayS=6,PatienceS=9;
    double ScoutMps=3.6,WalkMps=2.7,TrailMps=2.8,SeparationM=1.4;
    double CostPerS=.025,BodyWater=1.,DryPenalty=.015;
    double HeightM=53,BackM=23,CloseM=11;
};
inline constexpr FBankRules Banks{};
enum class EClue:uint8 { None,Seen,Call,Parent };
struct FBankAnimal
{
    FVector2D Pos{},Facing{1,0};
    double Lane=0,Travel=0,Curiosity=0,Reserve=Banks.BodyWater;
    int Parent=-1,Known=-1,LastWet=-1,Failed=-1,LastDrink=-1;
    int DrankAt=-1,FirstNew=-1,Misses=0;
    EClue Source=EClue::None,Learned=EClue::None;
    double Sipping=0,Explore=1;
    bool Young=false,Tracking=false,Threat=false;
};
struct FPrint
{
    FVector2D Pos;
    int Tick;
};
struct FRiverFrame
{
    TArray<FBankAnimal> Group;
    TArray<FPrint> Prints;
    int Tick=0,Found=0,ByCall=0,ByParent=0,Wrong=0,TrailSteps=0,First=-1;
    double DrySeconds=0;
};
struct FRiverMemory : FRiverFrame
{
    int Route=-1,AdultsAndYoung=0,PackSize=0,SwitchAt=-1,PaintedFlow=0;
    uint32 Seed=0;
    FVector Centre{},Across{},Along{};
    TArray<FRiverFrame> Checkpoints;
    bool Social=true,Close=false;
    double Lens=0;
    int Flow()const{return SwitchAt>=0&&Tick>=SwitchAt?1:0;}
    static double Channel(int Side,double Y);
    double Water(FVector D,double Radius)const;
    void Reset();
    void Step();
    void Advance(int Target);
    void Divert(int When);
    void View(AGenesis& World,double Seconds);
    FTraveller Member(const AGenesis& World,FTraveller Body)const;
};
}
