#pragma once
#include "CoreMinimal.h"

namespace Biosphere
{
// Folk bodies, loaded from folk-bodies.json. The meanings are the elk's (Vitality.h): a healthy body
// stores nothing; a wound, sickness, loss or wear is a mark on a part; a part's state turns into
// capacities; capacities scale rules. The numbers and the parts are data; the code holds the mechanics.
// Capacities of the tables (rows), not authored numbers.
struct FBodyCaps { static constexpr int Capacities=16,Parts=32,Plans=8,Injuries=24,Wear=16,Illnesses=8; };
// The rules a capacity can scale, named in data. Each sits beside a trait rule (FolkGenes.h EFolkScale)
// where one exists: yield for foraging, gathering and building; learning for learning and studying;
// fertility for conceiving. Rules that divide (tiredness, rations upward) are named in folk-bodies.json.
enum class EBodyRule:uint8 { Foraging,Gathering,Building,Making,Finding,Tiredness,Rations,Learning,Studying,Teaching,Courting,Asking,Conceiving,Count };
// What a mark on a part is. Wound, bleed and sickness heal; scar, loss and wear stay; immune counts down
// the days a recovered person cannot catch the same illness again. Later kinds (an implant) are more rows.
enum class EMark:uint8 { Wound,Scar,Loss,Bleed,Wear,Sick,Immune,Count };
// What gives a person an illness when nobody passed it on: the cold need over its threshold, eating
// from a granary that spoils, or an open wound.
enum class ECatch:uint8 { Cold,Spoil,Wound,Count };
// One mark on a part of one person, in a per-village sparse list sorted by person id. 12 bytes.
struct FFolkMark
{
    int32 Who=0,Day=0;      // person id; local day it landed or last changed
    uint8 Part=0;           // the plan's part row
    EMark Kind=EMark::Wound;
    uint8 Severity=0;       // share of the part's function lost, 0..255 (immune: days left)
    uint8 Row=0;            // the row that caused it: injury, wear or illness row; for a bleed, the part that bled
    friend FArchive& operator<<(FArchive& Ar,FFolkMark& M){uint8 K=uint8(M.Kind);Ar<<M.Who<<M.Day<<M.Part<<K<<M.Severity<<M.Row;M.Kind=EMark(K);return Ar;}
};
struct FBodyCapacity
{
    FString Id,Label;
    bool Min=false;   // weakest group (min) or weighted mean of groups (mean)
    bool Fatal=false; // the person dies when it reaches zero
    float AtZero[int(EBodyRule::Count)]; // factor on each rule at zero capacity; 1 where it scales nothing
    uint16 Rules=0;   // bit per rule it scales
};
struct FBodyPart
{
    FString Id,Label,Group; // parts of one group back each other up (two eyes, two hearts)
    float Exposure=0;       // weight of this part when an injury picks where it lands
    float RecoveryDays=1;   // local days a wound of full severity takes to heal at the base rate
    int8 Sex=-1;            // -1 every body; 0 male, 1 female (FFolk::Sex)
    uint8 Group_=0;         // group index within the plan
    float Supply[FBodyCaps::Capacities]{}; // weight 0..1 onto each capacity
};
struct FBodyPlan
{
    FString Id,Label;
    TArray<FBodyPart> Parts;
    int Pool=-1; // the part bleeds drain (rules.bleedsInto)
    int Groups=0;
    TArray<uint8> Feeds[FBodyCaps::Capacities]; // parts that supply each capacity
};
struct FInjuryRow
{
    FString Id;
    int Act=-1;           // EFolkAct index the task runs; -1 child (not grown), -2 any other moment
    double PerYear=0;     // injuries per local year while this applies
    float SevLow=0,SevHigh=1;
    float Weight[FBodyCaps::Plans][FBodyCaps::Parts]{}; // target weight times exposure, per plan part
    float Total[FBodyCaps::Plans]{};
};
struct FWearRow
{
    FString Target;
    double PerYear=0,OnsetYears=0,ScaleYears=1; // steps per local year at onset body age, growing e-fold per ScaleYears
    uint8 Step=0;                               // severity added per step
    uint32 Parts[FBodyCaps::Plans]{};            // bit per matching part
};
struct FIllness
{
    FString Id,Label,Target;
    ECatch Cause=ECatch::Cold;
    double Catch=0;    // chance per local day while the cause holds
    double Passes=0;   // chance per contact per local day that a sick person passes it on
    int Contacts=0;    // sampled neighbours a sick person meets a day, besides the household
    double Days=1;     // local days a sickness of the row's severity lasts at the base rate
    float Severity=0;  // share of the part's function lost at its peak, before hardiness
    int RiseDays=0;    // local days it worsens to its peak before it heals (0: at once)
    int ImmuneDays=0;  // local days a recovered person cannot catch it again
    float WoundFrom=0; // cause wound: the least open wound that can fester
    uint32 Parts[FBodyCaps::Plans]{};
};
struct FFolkAnatomy
{
    TArray<FBodyCapacity> Capacities;
    TArray<FBodyPlan> Plans;
    TArray<FInjuryRow> Injuries;
    TArray<FWearRow> Wear;
    TArray<FIllness> Illnesses;
    int InjuryOfAct[32]; // injury row per EFolkAct, -1 none (the any row applies)
    int ChildRow=-1,AnyRow=-1;
    float Unable[FBodyCaps::Capacities]; // below this capacity a person cannot do work; -1 not a work capacity
    // rules: severity at or over BleedAt bleeds into the pool part by (s-BleedAt)/(1-BleedAt)*BleedMax;
    // at or over DestroyAt the part is lost; a healed wound of at least ScarFrom leaves ScarShare as a scar.
    // Severity draws are lo+(hi-lo)*u^Skew. Healing runs HealRest times faster resting, HealUnfed while unfed,
    // and by hardiness. Floor: the least a body factor falls to.
    float BleedAt=1,BleedMax=0,DestroyAt=1,ScarFrom=1,ScarShare=0,Skew=1,HealRest=1,HealUnfed=1,Floor=.05f;
    FString Ids; // for the save catalogue
    int Capacity(const FString& Id) const;
    int Plan(const FString& Id) const;
    // Any unknown id, missing field or bad range fails with "<file>: <row>: <field>: <problem>".
    // Act names an injury row's task; it returns the EFolkAct index or -1.
    bool Parse(const FString& Text,TFunctionRef<int(const FString&)> Act,FString& Error,const TCHAR* File=TEXT("folk-bodies.json"));
};
// Derived for a person with marks: what their body can do now. Rebuilt when a mark lands, heals or is
// eased; never saved. Healthy people have none and read every factor as 1.
struct FFolkBody
{
    int16 Slot=-1;
    bool Unable=false;
    uint8 Cap[FBodyCaps::Capacities]; // 0..255 per capacity
    float Factor[int(EBodyRule::Count)];
    int8 Failed=-1,FailedPart=-1;     // a fatal capacity at zero and the part that failed it
};
// A part's function from its marks: lost is 0; wounds, scars, wear, bleeds and the worst sickness add up to its loss.
float FolkPartState(const FFolkMark* Marks,int Count,int Part);
// Rule factors and whether the person can work, from capacity values 0..1 (one per capacity row).
void FolkFactors(const FFolkAnatomy& A,const float* Value,FFolkBody& Out);
// Capacities, rule factors, whether the person can work and whether a fatal capacity failed. Marks: one person's.
void FolkEvaluate(const FFolkAnatomy& A,int Plan,uint8 Sex,const FFolkMark* Marks,int Count,FFolkBody& Out);
}
