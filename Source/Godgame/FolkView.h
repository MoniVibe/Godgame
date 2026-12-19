#pragma once
#include "CoreMinimal.h"

// The visited village and person as text rows, rebuilt only when the village's
// local day, the visited village, the read person or the act log changes.
struct FFolkPanel
{
    struct FRow {FString Label;TArray<FString> Items;};
    const void* Map=nullptr;
    int Day=-1,Village=-1,Person=-1,Acts=-1;
    FString Title,Habitat,Clock,Name,Who;
    TArray<FRow> Rows,Journal;
    TArray<FString> Feed;
    double BuildMs=0; // CPU time of the last rebuild
};
// A soul axis's pole word from the shared SoulSketcher axes (axes.json), the same words the journal uses: "Warlike" / "Peaceful".
FString FolkPoleWord(int Axis,bool Positive);
