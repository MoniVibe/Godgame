#pragma once
#include "CoreMinimal.h"
#include "Soul.h"

namespace Biosphere
{
// Gods, loaded from folk-gods.json: who they are, what draws people between two villages that share a land, how a story of
// a god is told, when a village turns, and what a god that acts for itself may do. The mechanics are in FolkGods.cpp.
struct FGodRow
{
    int32 Id=0;
    FString Label;
    FLinearColor Colour=FLinearColor::White;
    bool Hand=false; // a player's hand acts for it; else its soul chooses
    FSoul Soul;
};
// What a deed's worth reads, as a need of the god's own village (or the one next door) in thousandths.
enum class EReign:uint8 { Hunger,Wounds,Drought,Beds,Altars,HungerNext,Slipping,Count };
struct FReignRow
{
    int Option=-1,Act=-1,Work=-1; // the choice, the folk-acts.json row it lands, and what it lays out
    bool Next=false;              // lands on the village next door
    EReign Reads=EReign::Hunger;
    double Cost=0,Amount=0;       // prayer; in the act's unit
};
struct FFolkGods
{
    TArray<FGodRow> Rows;
    int PerLand=1;
    double ApartM=0,ApartNorthM=0; // from the first village's hearth to the second's: east and north
    double AweWeight=0,AweScale=0;int AweAxis=-1;
    int MoveFrom=1000,ReviewDays=1; // ReviewDays: how often a person weighs leaving home
    double FoodDays=1,Food=0,Beds=0,Beauty=0,BeautyFull=1,Follow=0;
    double TellShare=0,Stranger=0;int TellLeast=0,Told=-1; // Told: the memory row a teller keeps
    double TurnShare=1;int TurnLean=0,TurnDays=1;
    double ScarceDays=1; // stores under this many days a head read as hunger
    int ReignDays=1,Situation=-1,Spend=-1,RingTries=0;
    double RingFrom=0,RingTo=0,ArcFrom=0,ArcTo=360; // metres from the hearth, degrees from east toward north: where the ground is good
    TArray<FReignRow> Deeds;
    FString Ids;
    const FGodRow* Find(int32 Id) const{return Rows.FindByPredicate([Id](const FGodRow& G){return G.Id==Id;});}
    // Any unknown id, missing field or bad range fails with "<file>: <row>: <field>: <problem>".
    bool Parse(const FString& Text,const struct FFolkRules& R,FString& Error);
};
}
