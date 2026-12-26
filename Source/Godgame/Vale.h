#pragma once
#include "CoreMinimal.h"
#include "Folk.h"

// A visited village as a land one can put a hand into (docs/GODS_HAND.md). The village itself is the far simulation's
// (FFolkMap): who lives, what they decide, every stock. This lays it out in metres, walks its people through the day they
// chose, and turns the hand's doings into logged god acts. It draws nothing (AVale does), so tests run it bare.
// x is east and y north of the village's heart; z is height over the sea.
namespace Vale
{
using namespace Biosphere;

struct FMiracleRow {FString Id,Label;double Cost=0,Pour=0,RadiusM=0,Amount=0;FLinearColor Colour=FLinearColor::White;};
enum class ENear:uint8 { None,Site,Shrine,School,Field,Tree,Rock,Hearth,Home,Meadow };
struct FDropRow {ENear Near=ENear::None;double ReachM=0;uint8 Call=0;};
#define VALE_NUMBERS(X) X(DaySeconds)X(NightFrom)X(Dawn)X(WalkMps)X(RoadGain)X(FleeMps)X(DwellSeconds)X(WoodPerTree)X(StonePerRock)X(GrowSeconds)\
    X(ExtentM)X(Gravity)X(ThrowGain)X(ThrowMostMps)X(LiftM)X(SafeMps)X(DeadlyMps)X(RockCrushPerMps)X(HitRadiusM)X(ScoopSamples)X(ScoopPerSecond)X(PourPerSecond)\
    X(ScoopFood)X(ScoopFoodPerSecond)X(HandSamples)X(HandFood)X(WoodsWithinM)X(SweepM)X(SweepSeconds)X(TapSeconds)X(RoadStepM)X(RoadWidthM)X(PathWear)X(PathHeal)X(BurnSeconds)X(SpreadPerSecond)X(SpreadM)\
    X(FireHarm)X(HouseBurn)X(MostFires)X(RevealPerSecond)X(WitnessM)X(FearSeconds)
struct FRules
{
#define X(Name) double Name=0;
    VALE_NUMBERS(X)
#undef X
    TArray<FDropRow> Drops;
    TArray<FMiracleRow> Miracles;
    bool Valid=false;
    FString Error;
    int Miracle(const TCHAR* Id) const{return Miracles.IndexOfByPredicate([&](const FMiracleRow& M){return M.Id==Id;});}
    static const FRules& Shared(); // Content/Seed/Land/land.json
};

// The ground: a height for every place, sea level at zero.
struct FGround
{
    static constexpr int Cells=240;
    double Extent=170,Cell=1;
    uint32 Key=0;
    EZone Zone=EZone::Coast;
    TArray<float> Heights;                 // (Cells+1)^2
    void Lay(uint32 Key,EZone Zone,double Extent);
    double Shape(double X,double Y) const; // the field the grid samples
    double Height(double X,double Y) const;
    FVector At(double X,double Y,double Lift=0) const{return {X,Y,Height(X,Y)+Lift};}
    FVector Normal(double X,double Y) const;
    bool Dry(double X,double Y) const{return FMath::Abs(X)<Extent-4&&FMath::Abs(Y)<Extent-4&&Height(X,Y)>.6;}
    bool Hit(const FVector& Origin,const FVector& Direction,FVector& Out) const; // where a ray meets land or sea
};

struct FTree {FVector2D At;float Size=1,Turn=0,Grown=0;uint8 Look=0;bool Stands=false;};
struct FRock {FVector2D At;float Size=1,Turn=0,Grown=0;uint8 Substance=0;bool Stands=false;};
struct FHut {FVector2D At;float Turn=0,Grown=0;bool Stands=false;};
struct FPile {FVector2D At;uint8 What=0;double Amount=0;};     // a heap set down away from the store; part of the village's goods
enum class EPose:uint8 { Walk,Work,Held,Flying,Down,Gone };
struct FPerson
{
    int32 Id=0;
    FVector P=FVector::ZeroVector,V=FVector::ZeroVector;
    FVector2D Goal=FVector2D::ZeroVector;
    TArray<FVector2D> Way;                 // corners left to walk, last is the goal
    float Dwell=0,Bob=0,Fear=0,Glow=0,Size=1;
    uint8 Leg=0,Load=0;                    // which half of the errand; what is on their back (0 none, 1 wood, 2 stone, 3 food)
    EPose Pose=EPose::Walk;
    bool Seeks=true;                       // needs a goal
};
enum class EThing:uint8 { None,Person,Tree,Rock,Pile,Orb,Meteor };
struct FBody                               // something in the air, or rolling
{
    EThing Kind=EThing::None;
    FVector P=FVector::ZeroVector,V=FVector::ZeroVector;
    float Spin=0,Age=0,Size=1;
    int32 Id=0;                            // person id, or miracle row for an orb
    uint8 What=0;double Amount=0;
    uint8 Look=0;
    int Bounces=0;
};
struct FFire {EThing Kind=EThing::None;int Index=-1;FVector P=FVector::ZeroVector;float Age=0,Next=0;}; // Kind None with Index>=0: a work
struct FDome {FVector2D At;float Left=0,Radius=0;};
enum class EFlash:uint8 { Puff,Spark,Heal,Bolt,Crater,Splash,Leaves,Heart,Raised,Gold,Called };
struct FFlash {EFlash Kind=EFlash::Puff;FVector P=FVector::ZeroVector;float Age=0,Size=1;FLinearColor Tint=FLinearColor::White;bool Shown=false;};
struct FRainCloud {FVector2D At;float Left=0;};

// What the player's hand is told each frame. A film and a test speak to the hand in the same words as the mouse.
struct FHandInput
{
    FVector Origin=FVector::ZeroVector,Direction=FVector(0,0,-1); // the ray under the cursor
    bool Hold=false;                                             // the right button
};
enum class ETool:uint8 { Hand,Road,Place,Miracle,Raze };
struct FHand
{
    FVector P=FVector::ZeroVector,V=FVector::ZeroVector,Point=FVector::ZeroVector; // where it floats, its smoothed speed, the ground under it
    ETool Tool=ETool::Hand;
    int Row=0;                      // the building or miracle chosen
    float Turn=0;                   // a building's turn
    EThing Holds=EThing::None;
    int32 Id=0;uint8 What=0,Look=0;float Size=1;double Amount=0;
    EThing Hovers=EThing::None;int HoverIndex=-1; // what a grab would take
    int Site=-1;                    // the open site under the hand
    uint8 Calls=0;ENear Near=ENear::None; // what setting the held person down here would make them
    bool Held=false,Fits=false,Pouring=false,Grabbed=false,Moved=false,Gathered=false; // gathered: this hold swept more into the bundle
    double HeldFor=0;
    FVector2D RoadFrom=FVector2D::ZeroVector;bool Drawing=false;
    double Owed=0;                  // part of a sample or of prayer not yet taken
    float Grip=0;                   // 0 open .. 1 closed, for the drawn hand
};

struct FVale
{
    FFolkMap* Map=nullptr;
    int Village=-1;
    double Part=0;                  // share of the local day gone
    double Speed=1;
    FGround Ground;
    TArray<FTree> Trees;TArray<FRock> Rocks;TArray<FHut> Huts;TArray<FPile> Piles;
    TArray<FPerson> People;         // by village slot
    TArray<FBody> Bodies;TArray<FFire> Fires;TArray<FDome> Domes;TArray<FFlash> Flashes;TArray<FRainCloud> Rains;
    TArray<float> Shown;            // by work: how much of it the eye has seen go up, 0..1
    FHand Hand;
    FString Notice;float NoticeFor=0;
    double Seconds=0;
    int64 Thrown=0,Caught=0;        // for the checks
    FRandomStream Dice;             // looks only; nothing the village does reads it
    static constexpr int Splat=256;
    TArray<FColor> Paint;           // the ground's paint: red path, green scorch, blue lush, alpha field
    bool PaintDirty=true;

    bool Open(FFolkMap& Map,int Village);
    void Step(double Dt,const FHandInput& In);
    FSettlement& V() const{return Map->Villages[Village];}
    const FFolkRules& Folk() const{return Map->Catalogue();}
    bool Night() const;
    double Hour() const;            // 0..24, the short night squeezed in
    double Grace() const;           // how the village holds this god, -1..1
    double Prayer() const{return V().Prayer;}
    FVector2D Store() const{return {9,-7};}
    FVector2D Shore() const{return ShoreAt;}
    int SlotOf(int32 Id) const;
    int CountCalled(int Calling) const;
    int CountDoing(EFolkAct Act) const;
    // What the hand does; the mouse, a film and a test all come through Step, which calls these.
    bool Do(EFolkGift Gift,double Amount,int32 Who=0,uint8 What=0,FVector2D A=FVector2D::ZeroVector,FVector2D B=FVector2D::ZeroVector);
    void Pick(ETool Tool,int Row=0);
    bool CanPlace(int Row,FVector2D At) const;
    uint8 CallAt(FVector2D At,int32 Person,ENear& Near) const;
    int WorkAt(FVector2D At,double Slack=0) const;
    double WorkShare(int Work) const;
    void Say(const FString& Text){Notice=Text;NoticeFor=3.5f;}
    void Flash(EFlash Kind,const FVector& P,float Size=1,FLinearColor Tint=FLinearColor::White);
    void Cast(int Row,const FVector& At);
    void Brush(FVector2D At,double Radius,int Channel,double Amount,double Most=1);
    float PaintAt(FVector2D At,int Channel) const;
private:
    FVector2D ShoreAt=FVector2D::ZeroVector;
    TArray<int32> Beside;            // next in the same neighbour bucket, while people make room
    TArray<uint8> Cost;             // the walking grid: 0 closed, else cost
    static constexpr int WalkCells=96;
    int PathsLeft=0,SeenDay=-1,SeenWorks=-1,SeenRoads=-1;
    bool WalksStale=true;
    double WearDebt=0,BurnDebt=0;
    void Lay();
    void Reconcile(bool Now);       // trees, rocks, huts and heaps to the stocks they stand for
    void PaintRoads();
    void Walks();
    bool Path(FVector2D From,FVector2D To,TArray<FVector2D>& Out);
    FVector2D ErrandGoal(int Slot,bool& Outward);
    void MovePeople(double Dt);
    void MoveBodies(double Dt);
    void Burn(double Dt);
    void MoveHand(double Dt,const FHandInput& In);
    void Seek();
    void Grab();
    void Release(bool Throws);
    void Pour(double Dt);
    void Impact(FBody& B,double Fast);
    void Hurt(int32 Id,double Percent);
    void Break(int Work,double Percent);
    void Ignite(FVector2D At,double Radius);
    void Settle(FBody& B);
    void Frighten(FVector2D At,double Radius);
    void Witness(FVector2D At,bool Kind);
    bool Shielded(FVector2D At) const;
    FVector2D HomeOf(int Slot) const;
};
const TCHAR* NearWord(ENear Near);
}
