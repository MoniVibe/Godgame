#pragma once
#include "CoreMinimal.h"

namespace Biosphere
{
// Ties, loaded from folk-ties.json. A tie is a signed regard one person holds toward a person, a house, the
// village or a god. Kinship gives a base regard that is derived, never stored; the store keeps only what events
// added on top, per village, sorted by holder, capped per person, and fading toward the base. Every number and
// every row is data; the code holds the mechanics (AGENTS.md laws 2 and 7).
// Capacities of the tables (rows), not authored numbers.
struct FTieCaps { static constexpr int Events=48,Weights=24,Seeks=8,Heirs=8,Cap=16; };
enum class ETieTarget:uint8 { Person,House,Village,God,Count };
// What really happens between two parties: a doer acts on the done. Given, Refused (a neighbour asked for food),
// Taken (food taken from a pantry), Lesson (doer taught, done learned), TakenIn (doer took the orphan in),
// Partnered (a courtship ended in a pair), Born (the mother's child by the father), Shared (doer put surplus in
// the granary), Granary (the done ate from the granary), Act (a god's act touched the done).
// The events a life needs (memories and need meters hang rows on them too, FolkMind.h): Bereaved (the doer, dying,
// was close kin of the done; detail: what the dead was to them, EMindKin), Orphaned (the same for a child losing a
// parent), Injured (the done was hurt; detail: the option they were doing, 255 none), FellIll and Recovered (detail:
// the illness row), Unfed (the done went a day without a ration), Discovered (detail: the study), Parent (the done
// became a parent of the doer, a newborn), Inherited (the done inherited from the doer, dying), Visited (the doer
// kept the done company for a day), Declined (the doer turned down the done's courtship). Single-party events have no doer.
enum class ETieEvent:uint8 { Given,Refused,Taken,Lesson,TakenIn,Partnered,Born,Shared,Granary,Act,
    Bereaved,Orphaned,Injured,FellIll,Recovered,Unfed,Discovered,Parent,Inherited,Visited,Declined,
    // Intent and attempt: a taking foiled (doer the taker, done the keeper); a wrong made good (doer the one who made amends,
    // done the wronged); payback taken (doer the wronged who won the fight, done the one beaten); justice denied (doer the
    // wronged who lost, done the one who stood their ground); a wrong let go (doer the forgiver, done the one forgiven);
    // driven off (doer the driver, done the one driven off); taken by force (doer the taker, done the one robbed); a kin
    // wronged (doer the one who harmed, done the kin who learns of it; detail the event); a technique learned by watching
    // (doer the one watched, done the watcher; detail the study).
    Foiled,MadeGood,PaidBack,Rebuffed,Forgave,DrivenOff,Forced,KinWronged,Watched,
    // Told: the doer told the done of a god (detail: the memory row the done takes from it). Moved: the done left for the village next door.
    Told,Moved,Count };
static_assert(int(ETieEvent::Count)<=32); // FFolkRules::Hangs holds a bit per event
// The doer is absent (single party) or about to leave the living: no row may move regard toward them.
inline bool TieAlone(ETieEvent E){return E==ETieEvent::Shared||E==ETieEvent::Granary||E==ETieEvent::Injured||E==ETieEvent::FellIll||
    E==ETieEvent::Recovered||E==ETieEvent::Unfed||E==ETieEvent::Discovered||E==ETieEvent::Moved;}
inline bool TieDying(ETieEvent E){return E==ETieEvent::Bereaved||E==ETieEvent::Orphaned||E==ETieEvent::Inherited;}
enum class ETieRole:uint8 { Doer,Done };
// Whom the holder's regard moves toward: the other party, the other party's house, the village, or the god who acted.
enum class ETieToward:uint8 { Other,House,Village,God };
enum class ETieKin:uint8 { Partner,Parent,Child,Sibling,House,Village,Count };
// What scales an act row: nothing, the person's food need at the moment, or whether the act eased their body.
enum class ETieNeed:uint8 { None,Food,Eased };
enum class ETieHeir:uint8 { Partner,Child,House,Granary };
// One stored tie: 16 bytes. Target packs its kind in the top 4 bits (TieTarget). Slot is the target person's
// village slot when the tie was made (a living person never changes slot; checked against the id before use).
// Esteem is the part of a positive regard won by deeds the holder benefited from (prestige as freely conferred
// deference, Henrich and Gil-White 2001), as against affection. It is kept as a share of the stored part
// (Share/255), so it fades with the regard; a fall in regard below the esteem takes the esteem down with it.
struct FFolkTie
{
    int32 Who=0,Target=0;       // holder id, packed target
    int32 Day:24;               // local day it last moved (up to 8.3 million local days)
    uint32 Share:8;             // esteem as a share of a positive stored part, 0..255
    int16 Strength=0;           // event part of the regard on top of the base, signed thousandths of full regard
    int16 Slot=-1;              // target person's slot, -1 for a group or a god
    FFolkTie():Day(0),Share(0){}
    FFolkTie(int32 InWho,int32 InTarget,int32 InDay,int16 InStrength,int16 InSlot,uint8 InShare=0)
        :Who(InWho),Target(InTarget),Day(InDay),Share(InShare),Strength(InStrength),Slot(InSlot){}
    friend FArchive& operator<<(FArchive& Ar,FFolkTie& T)
    {
        int32 D=T.Day;uint8 S=uint8(T.Share);
        Ar<<T.Who<<T.Target<<D<<S<<T.Strength<<T.Slot;
        if(Ar.IsLoading()){if(D<0||D>=(1<<23))Ar.SetError();T.Day=D;T.Share=S;}
        return Ar;
    }
};
static_assert(sizeof(FFolkTie)==16);
// The esteem in a stored part S with share Q (0 for a grudge).
inline int TieEsteem(int S,int Q){return S>0?(S*Q+127)/255:0;}
inline int32 TieTarget(ETieTarget Kind,int32 Id){return int32(uint32(Kind)<<28|(uint32(Id)&0x0fffffffu));}
inline ETieTarget TieKind(int32 Target){return ETieTarget(uint32(Target)>>28);}
inline int32 TieId(int32 Target){return int32(uint32(Target)&0x0fffffffu);}
// An event row: when On happens, the Holder's regard toward Toward moves by Amount, times (1 + Scale x the holder's
// Axis / 1000, at least 0). A move toward another person also lands House of it on that person's house and Village
// of it on the village (people generalise from one member to the group). An act row names its god act and need:
// Amount x (Low + (1 - Low) x need).
struct FTieEventRow
{
    FString Id;
    ETieEvent On=ETieEvent::Given;
    ETieRole Holder=ETieRole::Done;
    ETieToward Toward=ETieToward::Other;
    double Amount=0,Scale=0,House=0,Village=0,Low=1;
    double Esteem=0;    // share of a positive move toward the other person that is esteem (0 affection .. 1 all esteem)
    int Axis=-1,Act=-1; // soul axis, folk-acts.json row (act rows only)
    ETieNeed Need=ETieNeed::None;
};
// Fading toward the base, in thousandths per local day: affection (Up) and grudges (Down) separately, each times
// (1 + its scale x the holder's Axis / 1000, at least MinFade of the rate).
struct FTieFade { double Up=0,Down=0,UpScale=0,DownScale=0; int Axis=-1; };
// How a tie tilts one option's worth (worth points at full regard): toward the decision's target person, the dead
// parents of an orphan (Parents x the stronger), the target's standing (per StandingUnit, times the authority
// scale), the village and the target's house.
struct FTieWeight { int Option=-1; double Regard=0,Parents=0,Standing=0,Village=0,House=0; };
// Whom a person seeks first for an act (ask, learn, teach, court, seize): their own tied people and, with Leaders,
// the village's most regarded, scored Regard x regard + Standing x standing. For every act but seize, candidates
// scoring at least Least are tried in score order before the old search; for seize, the lowest score at most Least.
struct FTieSeek { int Act=-1; double Regard=1,Standing=0; int Least=0; bool Leaders=false; };
struct FFolkTies
{
    int Cap=0;             // stored ties per person; when full the weakest leaves
    int Max=1000;          // a regard's range, +-
    int Base[int(ETieKin::Count)]{}; // derived base regard by kinship, strongest matching row
    int BaseLow=0,BaseHigh=0;        // the lowest and highest any base can be (0 included: groups and gods)
    FTieFade Fade[int(ETieTarget::Count)];
    double MinFade=.1;
    TArray<FTieEventRow> Events;
    TArray<uint8> On[int(ETieEvent::Count)]; // rows per event
    TArray<FTieWeight> Weights;
    int WeightOf[256];     // option -> weight row, -1 none
    TArray<FTieSeek> Seeks;
    int SeekOf[32];        // EFolkAct -> seek row, -1 none
    int InsideAxis=-1;     // positive regard toward one's own house is times (1 + InsideScale x axis/1000), toward others (1 - ...)
    double InsideScale=0;
    int StandingAxis=-1;   // standing's weight in choices is times (1 + StandingScale x axis/1000, at least 0)
    double StandingScale=0,StandingUnit=1000;
    int StandingDays=1,Leaders=0; // standing refresh at most every StandingDays local days and only when ties moved; leaders kept per village
    int AskFloor=-1000;    // a hungry person does not ask someone they regard below this
    TArray<ETieHeir> Heirs; // inheritance order; empty means today's rule: food to the granary
    bool HeirAdult[FTieCaps::Heirs]{};
    double RegardShare=0;  // share of the regard others held for the dead that passes to a person heir
    double HeirEsteem=0;   // share of the esteem in that passed regard the heir keeps as esteem
    bool StandingEsteem=true; // standing counts others' esteem (standing.counts esteem) or their whole stored regard (regard, the old sum)
    double Upbringing=0;   // share of the parents' group and god ties a child starts with
    double TakeDays=0,TakeLeaveDays=0,TakeFromDays=0; // seize: the taker's days taken, the victim's own days left, the least the victim holds
    int Close=0,Resent=0,Believe=0; // words the view, the feed and the lab put on a regard; no rule reads them
    bool Active=false;     // any row: false makes every tie mechanic inert (the NoTies control)
    FString Ids;           // for the save catalogue
    // Any unknown id, missing field or bad range fails with "<file>: <row>: <field>: <problem>".
    bool Parse(const FString& Text,TFunctionRef<int(const FString&)> OptionOf,TFunctionRef<int(const FString&)> ActOf,
        TFunctionRef<int(const FString&)> GodActOf,FString& Error,const TCHAR* File=TEXT("folk-ties.json"));
    static int AxisOf(const FString& Name);
    static int EventOf(const FString& Name);       // ETieEvent by its data name, -1 if none
    static const TCHAR* EventName(ETieEvent Event);
};
}
