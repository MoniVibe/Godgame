#pragma once
#include "CoreMinimal.h"

namespace Coast
{
// Cell width, time per step, active depth limit and momentum loss per second.
// The solver caps wave speed in deep water where the full column is unresolved.
struct FScale {float CellM,StepS,DepthM,DragHz;};
struct FRules
{
    int Width=88,Height=56;
    FScale Palm{.48f,1.f/40,4.f,.37f},Beach{3.6f,1.f/24,20.f,.23f},Bore{24.f,.225f,115.f,.032f};
    float OffshoreFraction=.70f,WindHeightM=.32f,WindPeriodS=5.2f;
    float MaxLevelM=8.f,AboveM=145.f;
    float ArrivalSpanS=154.f,BoreCentreS=14.f,BoreWidthS=7.f;
    float CourantSquared=.18f,TouchSpeedMps=4.7f,BreakSlope=.26f;
    float CrossShoreTurnDeg=70.f,ShorePitchDeg=63.f,FlowSmoothing=.23f;
    float SwellToCell=.074f;
    float DryS=4.6f,FoamS=1.65f,RecenterCells=9.f;
    int HistorySteps=20,HistoryCount=40;
};
inline constexpr FRules Rules{};

struct FCell
{
    // Face discharges are signed depths transported in one fixed step.
    float Bed=0.,D=0.,X=0.,Y=0.,Limit=1.,Foam=0.,Damp=0.;
    float Level() const{return Bed+D;}
};
struct FGrid
{
    TArray<FCell> Cells;
    FScale Scale{};
    float Gravity=0.,Tide=0.;
    int Tick=0;
    void Init(FScale Size,float Acceleration);
    void Fill(float Sea);
    void Strike(float X,float Y,float RadiusM,float Strength);
    void Step(float Sea,TConstArrayView<float> Edge);
    double Volume() const;
    float Offset(int I) const;
};
enum class EScale {Beach,Touch,Flood};
struct FPatch
{
    FGrid Grid;
    EScale Mode=EScale::Beach;
    int Seed=0;
    FVector Origin,Across,Inland;
    FVector2D Centre;
    double Epoch=0.;
    float StartTide=0.;
    TArray<float> Edge;
    TArray<FGrid> History;
    FVector2D Index(FVector Point) const;
    float Offset(FVector Point) const;
};
}
