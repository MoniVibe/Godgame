#pragma once
#include "Folk.h"
#include "Dom/JsonObject.h"

namespace Biosphere
{
// Role indices address the sheet. Only a stable resident id crosses Advance.
using FStoryRow=TSharedPtr<FJsonObject>;
struct FStoryBook
{
    FSoulPolicy Policy;
    FStoryRow Rules,Sheet;
    TMap<FString,FStoryRow> Tags,Crafts,Things,Ways,Natures,Places,Seats;
    TArray<FStoryRow> Cast,Wants,Outcomes,Variants;
    TArray<FString> Roles,Villages,Axes,Positive,Negative;
    TMap<FString,int> Worth;
    TSet<FString> Persuade;
    FString Error;
    static FString Folder();
    static FStoryRow Read(const FString& Text);
    bool Load(const FFolkRules& R,const FString& File,const FString& Text,const FString& Variant=FString());
    int Law(const FString& Field) const{return int(Rules->GetNumberField(Field));}
    FString Label(const FString& Id) const;
};
struct FStoryBelief { bool Yes; int Source,Day,Cause; };
struct FStoryWant
{
    FString Goal,Verb;
    int For=-1,Cause=-1,Worth=0,Deal=-1;
};
struct FStoryNeed
{
    FString Kind,Item,Fact;
    int Other=-1;
};
struct FStoryBeat
{
    int Day,Actor,Other,Cause;
    FString Verb,Text,Axis,Pole,Item;
    TArray<int> Also;
    int Margin=0;
    bool Open=true,False=false,Mattered=false,Choice=false;
    bool operator==(const FStoryBeat&) const=default;
};
struct FStoryPerson
{
    int Id=0,Village=-1,Slot=-1,Coins=0,Next=0,Captor=-1;
    FString Name,Soul;
    TMap<FString,FStoryBelief> Beliefs;
    TMap<FString,int> Tags; // source of the effect, for control
    TMap<FString,int> Progress,Attempts,Wear;
    TSet<FString> Exposed,Confidences;
    TMap<FString,int> Blocked; // failed commission -> beat, until a new lead or delivery
    int Standing=-1;
    int HarmCause=-1;
    bool Adult=false;
    TSet<FString> Tried;
    bool Alive() const{return Slot>=0;}
};
struct FStoryItem
{
    int Owner=-1,Maker=-1;
    FString Place,Nature;
    int Cause=-1;
};
struct FStoryDeal
{
    int Client,Worker,For,Price,Cause;
    FString Item,Goal,Hold,End;
    int Asked=-1,Named=0;
};
struct FStoryWork
{
    int Actor,Helper,Due,Cause;
    FString Item,Fact,Goal,Kind;
    int For=-1,Deal=-1,From=-1,To=-1;
};
struct FStoryPick : FSoulVerdict
{
    FString Axis,Pole;
    int Cause=-1;
};
struct FFolkStory
{
    FFolkMap& Map;
    const FStoryBook& Book;
    TArray<FStoryPerson> People;
    TMap<FString,FStoryItem> Items;
    TArray<FStoryBeat> Beats;
    TArray<FRandomStream> Streams;
    TArray<FStoryDeal> Deals;
    TArray<FStoryWork> Jobs;
    TMap<FString,int> Evidence;
    TArray<int> Consequences;
    TArray<TPair<int,int>> Meetings;
    int Seen=0,Redirected=0,Interrupted=-1,Raids=0;
    FSoul Mind(int A) const;
    void Death(int A,bool Wear);
    void Meet(const FStoryWork& J);
    void Finish(const FStoryWork& J,int N);
    void Progress(int A,const FString& Goal,int N);
    void Also(int N,int Cause);
    int Seek(int A,TFunctionRef<bool(int)> Fits) const;
    int Sway(int A);
    TArray<int> Matches() const;
    int Trace(TArray<int>& Chain);
    FCheckResult Check(int A,ECheckUse Use,int B=-1,int Dc=-1,int Bonus=0);
    FStoryPick Pick(int A,const TArray<TPair<FString,int>>& Options,const FString& Reason=TEXT("need"),int SwayQ=0,int Standing=-1);
    FString Verb(const FSoulVerdict& V) const;
    int Beat(int A,const FString& V,int B,const FString& Item,int Cause,const FStoryPick* Choice=nullptr,bool False=false);
    void MoveTie(int A,int B,const FString& Verb);
    void Tag(int A,const FString& K,int Source,bool On,int Cause);
    void Give(int A,const FString& K,int Cause);
    void Observe();
    void Rule();
    void Think(int A);
    void Work();
    void Close(int D,int Cause,const FString& End);
    void Tell();
    FString Hold(int A,int B) const;
    int Child(int A) const;
    void Coins(int A,int Change);
    void Wear(int A,const FString& K,int Amount);
    void Expose(int A,const FString& Fact,int N);
    void Harm(int A,int Cause);
    bool Busy(int A) const;
    int FalseBeliefs=0;
    FFolkStory(FFolkMap& M,const FStoryBook& B):Map(M),Book(B){}
    bool Cast(FString& Error);
    void Locate();
    bool Twisted(const FString& Item) const;
    void Advance();
    FSettlement& Village(int A) const{return Map.Villages[People[A].Village];}
    FFolk& Folk(int A) const{return Village(A).Folk[People[A].Slot];}
    FRandomStream& Dice(int A){return Streams[People[A].Village];}
    int Role(const FString& Id) const{return Book.Roles.IndexOfByKey(Id);}
    const FString& Id(int A) const{return Book.Roles[A];}
    int Regard(int A,int B) const;
    bool True(const FString& Fact) const;
    bool Believes(int A,const FString& Fact) const;
    void Learn(int A,const FString& Fact,bool Yes=true,int Source=-1,int Cause=-1);
    TArray<FStoryWant> Wants(int A) const;
    FStoryNeed Need(int A,const FStoryWant& Want) const;
};
}
