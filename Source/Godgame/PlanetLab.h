#pragma once
#include "Genesis.h"

// Geology uses one welded cube-sphere survey. Heights are metres above
// the initial sea datum. Areas are in steradians (common R^2 cancels).
struct FSurveyNode
{
    FVector D;
    FSurfaceSample Start;
    double Area=0,SinUplift=0,CosUplift=0;
    int Neighbors[8]={-1,-1,-1,-1,-1,-1,-1,-1};
    void Link(int I){
        for(int& N:Neighbors){if(N==I)return;if(N<0){N=I;return;}}
        checkNoEntry();
    }
};
struct FStoneColumn
{
    double H=0,Scar=0,Moisture=0;
    double Rainfall=0,Shadow=0,River=0,LakeM=0,Delta=0,IncisionM=0;
    int32 Downstream=-1;
};
struct FBranch
{
    TArray<FStoneColumn> Surface;
    int Impacts=0;
    double Sea=0,Land=0,High=0,Wet=0,Marked=0,WaterError=0,RockError=0;
};
struct FImpact
{
    FVector D;
    double Radius;
    int Epoch;
    static double Cut(double D2){return FMath::Square(FMath::Max(0.,1.-D2));}
    static double Rim(double D){
        return FMath::Max(0.,1-FMath::Abs(D-1.055)/.24)+.19*FMath::Max(0.,1-FMath::Abs(D-1.19)/.41);
    }
    static double Scar(double D){return FMath::Clamp((1.6-D)*2,0.,1.);}
    // Integral of d * Cut(d*d) divided by integral of d * Rim(d)
    // in chord coordinates, whose spherical area element is 2 pi d dd.
    static constexpr double RimScale=(1./6.)/(1.055*.24+.19*1.19*.41);
};
struct FSurveyBasin
{
    int32 First,End,Outlet;
};
struct FPlanetLab
{
    static constexpr int Steps=100;
    int Resolution=0,Age=0,Seed=0,LastDraw=-1;
    bool Playing=true;
    double Time=0,Spin=0,Water=0,Rock=0,Area=0;
    TArray<FSurveyNode> Grid;
    TArray<int32> Address,Tri;
    TArray<FImpact> Impacts;
    TArray<double> Flux,Moisture;
    TArray<int32> Upwind,DrainageOrder,Frontier;
    TArray<FSurveyBasin> Basins;
    double CachedWindDeg=0;
    FBranch Branch[2];
    UProceduralMeshComponent* Globes[2]={};
    UProceduralMeshComponent* Skies[2]={};
    UMaterialInstanceDynamic* Material[2]={};
    int Key(int F,int I,int J) const{return (F*(Resolution+1)+J)*(Resolution+1)+I;}
    void Coordinates(FVector D,int& Face,double& U,double& V) const;
    // Only face edges need welding across rows. Release the index at completion.
    TMap<FIntVector,int32> Seam;
    int NextRow=0;
    bool BuildGrid(const AGenesis& Planet,int Rows=MAX_int32);
    void Build(const AGenesis& Planet);
    void Restart();
    void Step(const AGenesis& Planet);
    void Rainfall(FBranch& B,const AGenesis& P);
    void Drain(FBranch& B,const AGenesis& P);
    void Route(FBranch& B);
    void Strike(FBranch& B,const FImpact& Event,const AGenesis& Planet);
    void Rebalance(FBranch& B);
    double SeaWeight=0,HighlandMetres=0,LowlandMetres=0,MoistThreshold=0,FrostLimit=0;
    double MoistureDelta(int I,const FStoneColumn& S) const{return S.Moisture-Grid[I].Start.Rain;}
    double Rain(int I,const FStoneColumn& S) const{return S.Moisture;}
    static constexpr double StartPhase=.055,Duration=.845;
    static double Progress(double Phase){return FMath::Clamp((Phase-StartPhase)/Duration,0.,1.);}
    static double PhaseForAge(int Index){return StartPhase+Duration*FMath::Clamp(Index,0,Steps)/Steps;}
    void Survey(FBranch& B);
    void Redraw(AGenesis& Planet,int Index);
    void Position(AGenesis& Planet);
};
