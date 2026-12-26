#pragma once
#include "CoreMinimal.h"
#include "Soul.h"

namespace Biosphere
{
struct FFolkRules;
struct FSettlement;
// Names, loaded from folk-names.json: syllable tables per kind. A person's given name is derived from their id and
// sex, a house's name from its founder's id, both by a seeded hash; nothing is stored and no rule reads a name.
// Every kind row in folk-kinds.json names its table ("names"), so later kinds get their own sounds by data.
struct FFolkNamePart
{
    TArray<FString> Head,Middle,Tail; // a name is a head, sometimes a middle, and a tail (a tail may be empty)
    int MiddleQ=0;                     // chance of a middle, thousandths
};
struct FFolkNameTable
{
    FString Id;
    FFolkNamePart Given[2]; // by FFolk::Sex: 0 male, 1 female
    FFolkNamePart House;
};
struct FFolkNames
{
    TArray<FFolkNameTable> Tables;
    FString Ids; // for the save catalogue
    int Table(const FString& Id) const;
    // Any unknown field, missing list or empty syllable fails with "<file>: <row>: <field>: <problem>".
    bool Parse(const FString& Text,FString& Error,const TCHAR* File=TEXT("folk-names.json"));
};
FString FolkGivenName(const FFolkNameTable& Table,int32 Id,uint8 Sex);
FString FolkHouseName(const FFolkNameTable& Table,int32 Founder);
// The view's names, for the journal, the feed, the panel, the chronicle and the life story: "Mira Velkwick #6602" for a
// living or dead person of the village (WithId adds the id), "#6602" when the village does not know them.
FString FolkName(const FFolkRules& R,const FSettlement& V,int32 Id,bool WithId=true);
FString FolkHouse(const FFolkRules& R,const FSettlement& V,int32 Founder); // "Velkwick"
// A memory in plain words, from its row's text: "{who}" is the one it is about, "{what}" its detail (the task they were
// doing, the illness, what they found out). Words only; no rule reads them.
FString FolkGod(const FFolkRules& R,int32 God); // a god's name in words (folk-gods.json)
FString FolkRemembers(const FFolkRules& R,const FSettlement& V,const struct FFolkMemory& M,const TCHAR* Who=nullptr); // Who: words for {who} (default: the name)
// The same memory from the other end, in the words of the one it is about ("fed Mira Velk #6602"); empty when the row has none.
FString FolkRememberedBy(const FFolkRules& R,const FSettlement& V,const struct FFolkMemory& M,const TCHAR* Holder=nullptr);
const TCHAR* FolkDoing(int Act); // an act as the words of doing it ("foraging"), EFolkAct order
// The word for a mood (folk-mind.json mood words): the band the mood falls in.
const FString& FolkMoodWord(const FFolkRules& R,int Mood);

// The stat sheet, loaded from folk-stats.json: six derived numbers per person, for the view and the life story only. No
// rule reads a stat's points (a test scans for it). A stat reads traits (weights; its inborn multiplier is their weighted
// mean, genes only) and body capacities (weights; now is inborn times their weighted mean today, so a mark only lowers it).
// Points: Points at a multiplier of 1.0, PerUnit points per 1.0 of multiplier, shown within Low..High.
struct FStatRow
{
    FString Id,Label;
    TArray<TPair<int,double>> Traits;     // trait row, weight
    TArray<TPair<int,double>> Capacities; // capacity row, weight
    double Points=10,PerUnit=10;
    int Low=1,High=20;
};
struct FCallingRank { int From=0; FString Word; }; // a calling's rank word from this skill (0..255) upward
struct FFolkSheet
{
    TArray<FStatRow> Stats;
    TArray<FCallingRank> Ranks; // rising; below the first a person has no calling yet
    // Any unknown id, missing field or bad range fails with "<file>: <row>: <field>: <problem>".
    bool Parse(const FString& Text,TFunctionRef<int(const FString&)> TraitOf,TFunctionRef<int(const FString&)> CapacityOf,FString& Error,
        const TCHAR* File=TEXT("folk-stats.json"));
    int Points(const FStatRow& Row,double Multiplier) const{return FMath::Clamp(FMath::RoundToInt(Row.Points+Row.PerUnit*(Multiplier-1.)),Row.Low,Row.High);}
};
struct FFolk;
struct FFolkMap;
struct FFolkMark;
// One stat of one person: the multipliers and points inborn and now, and the mark that costs it most (index into the
// person's marks, -1 none) with the points it costs.
struct FFolkStat { int Row=-1; double Inborn=1,Now=1; int InbornPoints=0,NowPoints=0,Mark=-1,Costs=0; };
void FolkSheet(const FFolkMap& M,const FSettlement& V,const FFolk& F,TArray<FFolkStat>& Out);
double FolkStatValue(const FFolkMap& M,const FFolk& F,int Row); // one stat's multiplier now (inborn x body)
int FolkStatPoints(const FFolkMap& M,const FFolk& F,int Row); // one stat's points now (the sheet's Now), as check rows read them
FString FolkStatWhy(const FFolkMap& M,const FSettlement& V,const FFolk& F,const FFolkStat& S); // the costly mark in words ("a wound to the left hand"), "" none
FString FolkMarkWords(const FFolkRules& R,int Plan,const FFolkMark& Mark);
// The calling: the trade a person is most skilled at, with its rank word ("skilled cook"); "" before the first rank.
int FolkCallingTrade(const FFolk& F); // the trade (Matter trade index) of the highest skill, -1 none
FString FolkCalling(const FFolkRules& R,const FFolk& F);
// The soul in words: its strongest poles, strongest first ("Peaceful, Xenophilic, Good"), each with "very" past 600,
// "" when none reaches Least. Inborn reads F.Born, current reads F.Soul.
FString FolkSoulWords(const FSoul& S,int Most=3,int Least=150);
// What life changed: one line per axis where current and inborn differ by at least Least, largest first, with the causes the
// person still remembers ("grew more Vengeful (+36): robbed 3 times, turned away twice"); upbringing when a raiser moved them.
// The causes are upbringing (F.Raised) and the memory rows held now: when neither explains it, the causes were pushed out
// of memory and read as "things now forgotten".
void FolkDriftWords(const FFolkRules& R,const FSettlement& V,const FFolk& F,TArray<FString>& Out,int Least=10);
// A check in words (view only, never read by a rule): "a critical failure", "a success"; a deed attempt with its outcome
// ("foraged well", "spoiled the work"); a confrontation from the starter's side ("faced Mira Velk #6602 and was beaten off").
enum class EDegree:uint8;enum class ECheckUse:uint8;enum class ETieEvent:uint8;
FString FolkDegreeWords(EDegree D);
FString FolkAttemptWords(ECheckUse U,EDegree D);
FString FolkTroubleWords(ETieEvent E,const FString& Other);
FString FolkTimes(int N); // "once", "twice", "3 times"
}
