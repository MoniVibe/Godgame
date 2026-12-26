#pragma once
#include "CoreMinimal.h"
#include "FolkTies.h"
#include "FolkBody.h"
#include "FolkGenes.h"

namespace Biosphere
{
// The mind line of the individual's sheet, loaded from folk-needs.json and folk-mind.json.
// Needs are rows (decaying motive meters, as in The Sims and RimWorld's needs): each row reads its level from a
// mechanic that already exists (a source) or from a meter stored on the person that rises per local day and is eased
// by what really happens. Mood is derived (RimWorld's mood: a base, minus unmet needs, plus remembered feelings).
// Memories are a sparse capped list per village, formed by the same event dispatch that moves ties. Every number
// and every row is data; the code knows sources, meters and events, never a need, mood or memory by name.
// Capacities of the tables (rows), not authored numbers.
struct FMindCaps { static constexpr int Needs=16,Meters=4,Eases=12,Bands=8,Memories=64,Tilts=4,Cap=16,Full=255*256,DriftMost=15; }; // DriftMost: SoulSketcher R97, |deltaQ| <= 15 per axis per mutation // Full: a meter at 255 ticks, stored x 256
// Where a need row reads its level (thousandths): the household food need, tiredness, cold or shelter, the strongest
// product need (craft), the village's unfed share, the asker's food need (read by the one asked), a child's state
// (care), a constant, a stored meter, the strongest wrong still felt against a living person (grudge: the most negative
// memory feeling about another, full at Full mood points), or the food one holds (store: own pantry in days of one's
// ration, full at Full days).
enum class ENeedSource:uint8 { Food,Rest,Warmth,Craft,Neighbours,Asker,Care,Constant,Meter,Grudge,Store,Count };
// Conditions a meter rises or is eased under: no living partner, no living child of one's own, someone at home
// (a partner, an own child or a living provider), nobody at home.
enum class EMindWhile:uint8 { Unpartnered,Childless,Household,Alone,Count };
enum class EEaseRole:uint8 { Doer,Done,Any };
// What a dead person was to the one who lost them (the Bereaved and Orphaned detail).
enum class EMindKin:uint8 { Partner,Child,Parent,Sibling,Count };
// What eases a meter: an event (for the doer, the done or either), an act the person finished, or a day spent while
// a condition holds. Amount in meter ticks (0..255), stored x 256.
struct FNeedEase
{
    ETieEvent On=ETieEvent::Count;
    EEaseRole Role=EEaseRole::Any;
    int Act=-1,While=-1;
    int Amount=0; // ticks x 256
};
struct FNeedRow
{
    FString Id;
    FString Label;               // the need's words in the journal and the view; no rule reads it
    bool Felt=false;             // a need the person feels (shown as theirs), against a context row an option reads (craft, asker)
    TArray<FString> Also;        // other names options may use for this row
    ENeedSource Source=ENeedSource::Constant;
    int Level=0;                 // constant: thousandths
    double Full=1;               // grudge: mood points of a wrong felt in full; store: days of food in full
    int Floor=0,Young=0;         // care: the least level; the level a newborn own child adds, falling to 0 at care age
    int Explore=-1;              // craft: the need row whose level drives handling a material not yet understood
    int Meter=-1;                // meter: the person's meter slot
    double Rise=0;               // meter ticks a local day (x 256 in Rise256)
    int Rise256=0;
    int Axis=-1;double AxisScale=0; // rise x (1 + scale x axis / 1000, at least 0)
    int Trait=-1;double TraitPower=1; // rise x the trait factor of an EFolkScale rule, to a power
    int Bands=0;
    double BandFrom[FMindCaps::Bands]{},BandFactor[FMindCaps::Bands]{}; // rise x the factor of the last band begun (body age, local years)
    uint8 RisesWhile=0;          // bit per EMindWhile: rises only while one holds; 0 always
    TArray<FNeedEase> Eases;
    int Wake=1001,Wake256=MAX_int32; // thousandths; crossing it upward wakes a decision (the need-threshold event)
    int Start=0,Born=0;          // founders' meter at most (spread by id), a newborn's meter; thousandths
    double Mood=0;int MoodFrom=0; // mood points lost at a full need, counted above From
};
struct FMoodTilt { int Option=-1;double Low=0,High=0; };   // worth points at full low and full high mood
struct FMoodRule { int Rule=-1;double Low=1,High=1; };     // factor on an EBodyRule at full low and full high mood
// A memory row: when On happens, Holder remembers it about the other party, the event's detail, the god or nothing.
// Feeling (mood points when fresh) x (1 + Scale x axis / 1000, at least 0) x (regard toward the other / RegardUnit, with
// ByRegard) x (Low + (1 - Low) x need, act rows); it fades linearly to zero over Lasts local days and stays in the story
// until pushed out. Keep resists being pushed out. Tilts move the worth of options while the feeling lasts.
enum class EMemoryAbout:uint8 { Other,Detail,God,None };
struct FMemoryTilt { int Option=-1;bool Same=false;double Amount=0;int Axis=-1;double Scale=0; };
struct FMemoryDrift { int Axis=-1,Amount=0,From=1; }; // soul axis, signed thousandths per landing, the times this row must have formed
struct FMemoryRow
{
    FString Id,Text;             // Text: the words the journal and the life story use; no rule reads them
    FString Other;               // the same memory in the words of the one it is about ({holder}: the one who remembers); empty: none
    ETieEvent On=ETieEvent::Count;
    ETieRole Holder=ETieRole::Done;
    EMemoryAbout About=EMemoryAbout::None;
    int Kin=-1,Act=-1;           // bereaved/orphaned: only this EMindKin; act: only this god act
    ETieNeed Need=ETieNeed::None;double Low=1;
    double Feeling=0;
    int Lasts=1,Keep=0;
    int Axis=-1;double Scale=0;
    bool ByRegard=false;
    TArray<FMemoryTilt> Tilts;
    TArray<FMemoryDrift> Drift;  // soul drift when this memory forms or refreshes at or past each entry's repeat gate
    FString Cause;               // the drift's cause in words, counted ("robbed 3 times"); no rule reads it
    bool Wrong=false;            // a wrong done to the holder by the one it is about: the grudge need reads it, and it can be confronted, driven off or let go
    bool Shun=false;             // while felt, the holder keeps away from the one it is about (not asked, visited, taken from or courted)
    int Awe=0;                   // about a god: awe points while felt, whatever the feeling (folk-gods.json awe): fear binds as love does
    int Story=-1;                // about a god: the row someone told of this takes away; -1: not a thing people tell
    TArray<int> Ends;            // memory rows about the same person whose feeling this one ends when it forms (a wrong made good, paid back, let go)
};
// One memory: 12 bytes. Day is the local day modulo 65536 (a memory never outlives its holder). Row, feeling and the
// repeat count share 16 bits: row 0..63 (FMindCaps::Memories), feeling -63..63 mood points when fresh, and Count the
// times it repeated after the first, saturating at 7 (SoulSketcher's repetition-gated drift reads it next step; in
// this step only the journal and the tests do).
struct FFolkMemory
{
    static constexpr int MaxFeeling=63,MaxCount=7;
    int32 Who=0,About=0;         // holder id; a person id, the event's detail, a god or 0
    uint16 Day=0;
    uint16 Row:6;
    int16 Feeling:7;
    uint16 Count:3;
    FFolkMemory():Row(0),Feeling(0),Count(0){}
    FFolkMemory(int32 InWho,int32 InAbout,uint16 InDay,int InRow,int InFeeling,int InCount=0):Who(InWho),About(InAbout),Day(InDay),
        Row(uint16(InRow)),Feeling(int16(FMath::Clamp(InFeeling,-MaxFeeling,MaxFeeling))),Count(uint16(FMath::Clamp(InCount,0,MaxCount))){}
    friend FArchive& operator<<(FArchive& Ar,FFolkMemory& M)
    {
        uint16 Packed=uint16(M.Row|(uint16(M.Feeling)&0x7f)<<6|uint16(M.Count)<<13);
        Ar<<M.Who<<M.About<<M.Day<<Packed;
        if(Ar.IsLoading()){M.Row=Packed&63;M.Feeling=int16(int16(Packed<<3)>>9);M.Count=Packed>>13;}
        return Ar;
    }
};
static_assert(sizeof(FFolkMemory)==12);
static_assert(FMindCaps::Memories<=64);
struct FFolkMind
{
    TArray<FNeedRow> Needs;
    int MeterRow[FMindCaps::Meters]{};
    int Meters=0;
    int CraftExplore=-1;        // the craft row's explore row, -1 none
    double MoodBase=0,MoodScale=100;
    TArray<TPair<int,FString>> MoodWords; // mood words: each from a mood (points) upward, in rising order; the view's and the journal's
    TArray<FMoodTilt> MoodTilts;
    TArray<FMoodRule> MoodRules;
    int MoodTiltOf[256];
    uint8 TiltOn[256]{};          // per option: 1 a mood tilt, 2 a memory row tilts it by name (read first, so options nothing tilts cost nothing)
    bool SameTilt=false;          // a memory row tilts the task it happened in (any option)
    TArray<uint8> MoodRows;       // need rows with a mood weight
    uint8 WhileUsed=0;            // bit per EMindWhile that any meter rise or ease reads (the rest are not worked out each day)
    float RuleLow[int(EBodyRule::Count)],RuleHigh[int(EBodyRule::Count)];
    uint32 MoodRuleBits=0;
    TArray<FMemoryRow> Memories;
    TArray<uint8> MemoryOn[int(ETieEvent::Count)];
    TArray<TPair<uint8,uint8>> EaseOn[int(ETieEvent::Count)]; // need row, ease
    TArray<TPair<uint8,uint8>> EaseOfAct[32];
    TArray<TPair<uint8,uint8>> EaseWhile[FMindCaps::Meters];  // meter slot: need row, ease
    int Cap=0;
    double RegardUnit=500;
    double UpShare=0;int UpMost=0; // upbringing: share of the gap to the raiser's current soul per raising day, at most UpMost per axis
    bool Active=false;           // any meter, mood row or memory row: false is today's constants (the NoMind control)
    bool Tilted=false;           // any mood or memory tilt
    bool Bereaving=false;        // anything hangs on bereaved or orphaned
    bool Shuns=false;            // any memory row shuns
    int GrudgeRow=-1;            // the grudge need row, -1 none (its level is read for options and the trouble lab)
    FString Ids;                 // for the save catalogue
    int Need(const FString& Name) const; // row by id or also-name, -1 if none
    // Any unknown id, missing field or bad range fails with "<file>: <row>: <field>: <problem>".
    bool ParseNeeds(const FString& Text,TFunctionRef<int(const FString&)> ActOf,FString& Error,const TCHAR* File=TEXT("folk-needs.json"));
    bool ParseMind(const FString& Text,TFunctionRef<int(const FString&)> OptionOf,TFunctionRef<int(const FString&)> GodActOf,FString& Error,const TCHAR* File=TEXT("folk-mind.json"));
    static const TCHAR* KinName(int Kin);
};
}
