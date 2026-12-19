#pragma once
#include "Folk.h"

// The feed's words, shared (FolkWords.cpp): an event as a sentence with the doer first, a death cause, a body part, a tie target.
namespace Biosphere
{
FString FolkEventWords(const FFolkMap& M,const FSettlement& V,const FFolkEvent& E,bool WithId=true); // names with their id, or bare
const TCHAR* FolkDeathWord(int Cause);                                  // EDeath order
int FolkPlanOf(const FFolkRules& R,const FSettlement& V,int32 Id);      // the body plan of a person by id (living, else the ledger)
FString FolkPartName(const FFolkRules& R,int Plan,int Part);
FString FolkTieName(const FFolkRules& R,const FSettlement& V,int32 Target);
FString FolkWhole(double V);
FString FolkFood(double V); // food units in words: one decimal ("3.0")
}
