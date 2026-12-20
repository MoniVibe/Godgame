#pragma once
#include "Migration.h"

namespace Biosphere
{
struct FTrailCensus
{
    static constexpr int Bands=8; // equal intervals across the inherited byte
    int Build[Bands]{},Stride[Bands]{},Count=0;
    static int Band(uint8 Value){return int(Value)*Bands/256;}
    void CountLiving(const FTrail& Trail,bool Hunter);
};
struct FTrailScope
{
    int Track=INDEX_NONE,Id=0,StartStep=0;
    uint32 Route=0;
    uint64 Birth=0;
    bool Hunter=false;
    void Select(const FTrailAnimal& A);
    void Resolve(const FRangeMap& Map);
    void EnterRange(const FRangeMap& Map,int Range);
    FTrailCensus Opening[2];
    void Open(const FRangeMap& Map,int Range);
    int Slot(const FTrail& Trail)const;
    void Cycle(const FTrail& Trail,int Direction);
};
// Session navigation only. The range remains the sole owner of animals and ancestry.
struct FWolfLens
{
    FTrailScope Scope;
    int RateIndex=0;
    uint64 Focus=0;
    FWolfStory Wolf;
    TArray<uint64> Children,Living,Back;
    TArray<FWolfStory> Page;
    int PageStart=0;
    void ReadPage(const FRangeMap& Map);
    int Step=INDEX_NONE,Cursor=0;
    bool Descendants=false,Partial=false,Finding=false;
    FString Digits,Message;
    uint32 LastNumber=0;
    int PreviousTrack=INDEX_NONE;
    bool PreviousPack=false,PreviousAnnual=false,PreviousDescent=false;
    double PreviousAltitude=0.,OrbitDeg=0.;
    FVector LastTarget=FVector::ZeroVector;
    double DetourDeg=0.;
    FVector ClearBoom(const AGenesis& P,FVector Target,FVector Boom);
    const TArray<uint64>& List()const{return Descendants?Living:Children;}
    bool Alive()const{return Wolf.Slot>=0;}
    bool Choose(const FRangeMap& Map,uint64 Key,bool Remember=true);
    void Update(const FRangeMap& Map);
};
struct FWolfViewLaw
{
    double SecondsPerRealSecond[3]={1.,60.,3600.};
    int BackLimit=64,Rows=4; // recent selections and visible relatives
    double NearM=2.8,FarM=18.; // close camera height
    double OrbitDegPerS=80.,StickDeadZone=.18;
    double ClearanceM=.58,ReturnDegPerM=18.,MaxDetourDeg=80.;
    float SubjectHeightM=.85f,MarkerGap=34.f; // nameplate clearance in sheet units
    float CardWidth=336,Gap=14,RowHeight=46;
};
inline constexpr FWolfViewLaw WolfViewLaw{};
}
