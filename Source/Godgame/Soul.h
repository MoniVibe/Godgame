#pragma once
#include "CoreMinimal.h"

class FJsonObject;
namespace Biosphere
{
// SoulSketcher axes in the order of Content/Seed/Souls/axes.json. Values are
// signed thousandths, +1000 at the positive pole.
enum class ESoulAxis:uint8 { War,Auth,Spirit,Xeno,Law,Good,Pure,Bold,Might,Veng,Count };
inline constexpr int SoulAxes=int(ESoulAxis::Count);
struct FSoul
{
    int16 Q[SoulAxes]{};
    int16& operator[](ESoulAxis A){return Q[int(A)];}
    int operator[](ESoulAxis A) const{return Q[int(A)];}
    friend FArchive& operator<<(FArchive& Ar,FSoul& S){
        for(auto& V:S.Q)Ar<<V;
        return Ar;
    }
};
using FSoulTags=FSoul; // option tags use the same axes and scale
struct FSoulOption
{
    FString Id,Label;
    bool ObeysOrder=true;
    FSoulTags Tags;
    int Rank=0; // ordinal position of Id among all options, for ties
    uint8 Tagged[SoulAxes]{},TagCount=0; // axes with a nonzero tag
    TSharedPtr<FJsonObject> Data; // the authored record, for catalogue fields
};
struct FSoulChoice {int Option=-1,Worth=0;};
struct FSoulSituation
{
    FString Id,Label,Description;
    TArray<FSoulChoice> Options;
};
struct FSoulScore
{
    int Option=-1,Worth=0,Score=0,OrderCost=0;
    int Terms[SoulAxes]{};
};
enum class ESoulReason:uint8 { Utility,Commitment,Tie,OnlyOption,NoOptions,Invalid };
struct FSoulVerdict
{
    FSoulScore Pick,RunnerUp;
    bool HasPick=false,HasRunnerUp=false;
    int Margin=0;
    ESoulReason Reason=ESoulReason::NoOptions;
    TArray<int,TInlineAllocator<4>> Blocked; // option indices, ordinal order
};
// Port of SoulSketcher toys/soul-policy.js (contract SoulPolicyV1). Integer
// thousandths throughout; division truncates toward zero as Math.trunc does.
struct FSoulPolicy
{
    int Scale=0,CommitmentMargin=0,OrderMinimumCost=0,OrderResistanceCost=0;
    int Weights[SoulAxes]{};
    TArray<FSoulOption> Options;
    TMap<FString,int> Index;
    TArray<FSoulSituation> Situations;
    bool Load(const FString& PolicyText,const FString& AxesText,FString& Error);
    // A catalogue in the contract's option/situation shape. Weights and margin
    // stay with the contract; a catalogue only adds options and situations.
    bool AddCatalog(const FString& Text,FString& Error);
    int Find(const FString& Id) const{const int* I=Index.Find(Id);return I?*I:INDEX_NONE;}
    int Situation(const FString& Id) const;
    int Match(const FSoul& S,const FSoulTags& T) const{
        int Sum=0;
        for(int A=0;A<SoulAxes;A++)Sum+=S.Q[A]*T.Q[A]*Weights[A]/(Scale*Scale);
        return Sum;
    }
    // Score of an order-obeying option with this worth.
    int Score(const FSoul& S,const FSoulTags& T,int Worth) const{return Worth*(Scale+Match(S,T))/Scale;}
    FSoulVerdict Evaluate(const FSoul& S,TConstArrayView<FSoulChoice> Choices,int Standing=INDEX_NONE) const;
    static FString Folder();
    static bool ReadText(const TCHAR* Name,FString& Text,FString& Error);
    // SoulSketcher contract and axes, loaded once from Content/Seed/Souls.
    static const FSoulPolicy& Shared();
private:
    bool ReadOptions(const FJsonObject& Root,FString& Error);
    void Rerank();
};
}
