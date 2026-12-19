#pragma once
#include "CoreMinimal.h"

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
FString FolkRemembers(const FFolkRules& R,const FSettlement& V,const struct FFolkMemory& M,const TCHAR* Who=nullptr); // Who: words for {who} (default: the name)
const TCHAR* FolkDoing(int Act); // an act as the words of doing it ("foraging"), EFolkAct order
}
