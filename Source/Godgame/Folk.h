#pragma once
#include "CoreMinimal.h"
#include "Migration.h"
#include "Habitats.h"
#include "Soul.h"
#include "FolkGenes.h"
#include "FolkBody.h"
#include "FolkTies.h"
#include "FolkMind.h"
#include "FolkNames.h"
#include "FolkRolls.h"
#include "FolkGods.h"

class AGenesis;
namespace Biosphere
{
// Far-distance village life. One step is one local day (one turn of the
// planet). Food is in food units (one adult ration a day is RationUnits),
// materials in samples, needs in ticks of 0..255, ages and chances per local
// year unless a name says otherwise. First-pass balance.
struct FFolkLaw
{
    static constexpr int ClimateSamples=12,NearbySources=4,MaxProducts=16,MaxActs=48,KeyedActs=9,Events=12; // Events: ring per village
    // Founding sites: kilometres, metres, attempts.
    double SpacingKm=160,MinHeightM=1,ExploreRadiusKm=45;
    int SiteAttempts=60000;
    // Founders: shares, years, soul spread in thousandths, handling counts.
    double FounderChildShare=.34,FounderMaxYears=55,FounderPairShare=.72;
    int VillageSoulSpread=300,FounderSoulSpread=650,FounderHandling=12,FounderSkill=60;
    double FounderPantryDays=8,FounderBedsPerHead=.55;
    // Ages in local years.
    double AdultYears=14,CourtYears=16,FertileYears=17,FertileEndYears=42,CareYears=6;
    // Food.
    double RationUnits=1,ChildRation=.6,SpoilPerDay=.035,ComfortPantryDays=8,SurplusPantryDays=14,KeepPantryDays=6;
    int StarveDays=4; // consecutive unfed local days
    // Households: a provider keeps this many of their own rations when a dependant draws on their pantry
    // (a day's ration and what spoils overnight, with room to spare).
    double KeepOwnRations=1.5;
    // Asking for food: the food need (thousandths) from which a person may ask. A neighbour who can be
    // asked holds AskSpareDays of their own household's rations, keeps AskKeepDays and gives up to
    // AskGiftDays of the asker's.
    int AskNeedQ=850;
    double AskSpareDays=5,AskKeepDays=3,AskGiftDays=3;
    // Forage: capacity in food units at the reference habitat rate, logistic regrowth per growing day.
    double ForageUnits=24000,ReferenceForageRate=.05,MinForageScale=.45,MaxForageScale=1.8,RainReference=.5;
    double ForageRegrowth=.11,SeedBank=.025,ForagePerDay=3.2,DepletionCover=.5;
    // Materials: exposed samples per authored FSubstance::SamplesPerSite, gathering per day.
    double StockPerSample=30,GatherPerDay=1.2,StudyHandling=3;
    int HandlingPerLevel=8; // handled samples per FSubstance::Study level
    // Skill (0..255): points per practised day at zero skill, output bonus at full skill.
    double PracticePerDay=8,SkillBonus=1,SkillSpeed=.5;
    int ToolHold=2; // items of one kind a person keeps
    double ToolLifeDays=45;
    // Needs (0..255 ticks).
    int TiredAt=150,ColdAt=110,ColdLimit=255;
    double TiredRecovery=18,TiredDrag=.45,ComfortC=12,ColdPerDegree=3,WarmRecovery=26,Insulation=.85,CareWarmth=.5;
    // Shelter.
    double HutBeds=3,HutSamples=2,ShelterDecayPerYear=.08;
    int RoofSteps=2; // household beds: providers a roofless person''s search climbs (a parent, then a grandparent)
    // Family.
    double BirthsPerYear=.38,BirthSpacingYears=1.6;
    int MutationQ=60,CareDays=3;
    // Bodies (folk-bodies.json holds the rows): body ages with a precomputed daily wear chance; injury
    // chance multipliers for a child someone tends and for an exhausted person.
    double AgeTableYears=130,CaredChildRisk=.3,ExhaustedRisk=3;
    // Cost budgets the tests hold: milliseconds for one local day of 10,000 folk, best of three.
    // DayBudgetMs: the day as the game runs it, villages side by side on every worker (0.65 on 24 threads when the
    // mind landed, 2026-12-19; the budget was 4 while the day ran on one thread).
    // DayWorkBudgetMs: the same day on one worker, the work itself, so more cores cannot hide growth (4.50 when the
    // mind landed). Many watched places share the cores, so this is the number a new behaviour has to state.
    double DayBudgetMs=1.5,DayWorkBudgetMs=6;
    // Decisions: urgency floor in thousandths, sampled candidates per search. The urges that were constants
    // (curiosity, longing, care) are need rows in folk-needs.json.
    int UrgencyFloorQ=300,Candidates=6;
    int SearchWaitDays=6; // local days before asking around again after a failed teach, learn, court or visit search
    double NeighbourGain=3,ExploreFind=.4;
    // Live clock: local days one map may advance in one frame; the rest waits for later frames.
    int DaysPerFrame=8;
};
inline constexpr FFolkLaw FolkLaw{};
// Seize: take food from another's pantry without asking (Take is taking an orphan in). Visit: keep someone company
// for a day (whom: the ties file's visit seek row, else a sampled neighbour the visitor does not resent).
// Watch: keep an eye on one's own store; Confront: face the one who wronged you; Forgive: let a wrong go; Drive: drive
// someone off; Force: take food openly by force; Amends and Stand: the answers of one confronted (make the wrong good, or
// stand one's ground). Works: a day on what the village is building together; Worship: a day at a shrine (FolkHands.cpp).
// Move: pack up and leave for the village next door (FolkGods.cpp).
enum class EFolkAct:uint8 { None,Forage,Gather,Study,Make,Build,Teach,Learn,Rest,Court,Raise,Explore,Share,Keep,Ask,Give,Refuse,Take,Leave,Seize,Visit,Decline,
    Watch,Confront,Forgive,Drive,Force,Amends,Stand,Works,Worship,Move };
enum class EFolkEffect:uint8 { Tools,Baskets,Keep,Shelter };
// Age and Mishap were dice causes; bodies replaced them and they stay zero. A body death names what landed
// last: an injury, wear of age or a sickness; the ledger keeps the capacity and the part that failed.
enum class EDeath:uint8 { Starved,Exposure,Age,Mishap,Taken,Injury,Wear,Sickness,Count };
struct FFolkProduct
{
    int Study=-1; // Matter::Studies index
    EFolkEffect Effect=EFolkEffect::Tools;
    double Amount=0,Samples=0;
    int Days=1;
    uint32 Materials=0; // bit per substance whose study list holds Study
};
// A god act from folk-acts.json: which stock of a village it changes and by how much.
// The rest are what a god does with the hand (docs/GODS_HAND.md): move stocks through the hand (take, put, pour), lay out and
// undo works and roads, call a person to a discipline, hurt or heal one person, rain, burn, break, spend prayer, and a sign
// (a deed only seen: no stock changes, only regard).
enum class EFolkGift:uint8 { Ground,Granary,Mend,Take,Put,Pour,Place,Raze,Road,Call,Harm,Ease,Rain,Burn,Break,Spend,Sign,Carry };
enum class EFolkFelt:uint8 { None,One,All }; // whose regard an act moves
struct FFolkActRow
{
    FString Id,Label,Unit;
    EFolkGift Effect=EFolkGift::Ground;
    int Substance=-1; // Matter::Substances index for ground
    double Amount=0;  // samples for ground, food units for granary, percent of every wound, bleed and sickness eased for mend
    bool Hand=false,Told=true; // Hand: done in the land view with its own amount, no number key; Told: the village feed mentions it
    EFolkFelt Felt=EFolkFelt::All;
};
// One logged act. The log replays: the same seed with the same log gives the same history.
struct FGodAct
{
    int32 Day=0,Village=0; // local day it is logged on (the last day the map lived), village index
    // When an act takes effect: FFolkMap::Give applies it at once, between days, so the first day lived with it is the next
    // one (Day+FeltAfterDays); a replay lands it (FFolkMap::Land) at the start of that same day.
    static constexpr int FeltAfterDays=1;
    int32 FeltFrom() const{return Day+FeltAfterDays;}
    uint8 Act=0;           // folk-acts.json row
    double Amount=0;       // in the row's unit, as given
    int32 God=1;           // who acted; many gods may share a galaxy
    // A hand act's particulars. What: a substance (Food for food), a work kind or a discipline; Who: a person id, a work index
    // or a place (EHandPlace); X, Y to X2, Y2: metres east and north of the village's heart (a road's ends; X2 a work's turn in degrees).
    static constexpr uint8 Food=255;
    uint8 What=0;
    int32 Who=0;
    float X=0,Y=0,X2=0,Y2=0;
    friend FArchive& operator<<(FArchive& Ar,FGodAct& A){return Ar<<A.Day<<A.Village<<A.Act<<A.Amount<<A.God<<A.What<<A.Who<<A.X<<A.Y<<A.X2<<A.Y2;}
};
enum class EHandPlace:int32 { Land,Store }; // where a hand act takes from or puts to: what stands on the land, or the village's gathered goods
// folk-works.json: what a god may call a person to, what a village builds together, and what prayer brings.
struct FFolkDiscipline
{
    FString Id,Label;
    FLinearColor Colour=FLinearColor::White; // the view's bead colour
    TArray<TPair<int,int>> Options;          // option, worth added in thousandths
    uint32 Gather=0;                         // bit per substance this calling looks for
    int Tilt(int Option) const{for(const auto& O:Options)if(O.Key==Option)return O.Value;return 0;}
};
enum class EWorkEffect:uint8 { Beds,Keep,Field,Altar,Learn };
struct FFolkWorkRow
{
    FString Id,Label;
    double Wood=0,Stone=0,Labour=0,Amount=0,RadiusM=5,Beauty=0; // Beauty: what it adds to how fair the village looks from next door
    EWorkEffect Effect=EWorkEffect::Beds;
    double Needs(int Bin) const{return Bin?Stone:Wood;}
};
struct FFolkWorks
{
    int UrgeQ=0,WorksUrgeQ=0,WorshipUrgeQ=0;
    double Enough=0,CarryPerDay=0,HaulGain=0,JoinM=0;
    double PrayerStart=0,PrayerCap=0,PrayerPerAltar=0,PrayerWorship=0,PrayerTrickle=0;
    TArray<FFolkDiscipline> Disciplines;
    TArray<FFolkWorkRow> Rows;
    FString Ids;
    bool Parse(const FString& Text,TFunctionRef<int(const FString&)> OptionOf,FString& Error);
    int Discipline(const TCHAR* Id) const{return Disciplines.IndexOfByPredicate([&](const FFolkDiscipline& D){return D.Id==Id;})+1;} // 0 none
    int Row(const TCHAR* Id) const{return Rows.IndexOfByPredicate([&](const FFolkWorkRow& D){return D.Id==Id;});}
    // Which of a work's two materials a substance is: 0 wood, 1 stone, -1 neither.
    static int Bin(int Substance){return !(Substance>=0&&Substance<Matter::SubstanceCount)?-1:Matter::Substances[Substance]==&Matter::Wood?0:Matter::Substances[Substance]->Source==Matter::ESource::Mineral?1:-1;}
};
// One thing a village is building or has built, where it stands. Saved with the village; far days and the land view both work on it.
struct FFolkWork
{
    static constexpr uint8 Razed=255;
    static constexpr int Most=250;
    uint8 Kind=Razed;
    bool Done=false;
    float X=0,Y=0,Turn=0,Wood=0,Stone=0,Labour=0; // metres from the heart, degrees, samples in place, person-days put in
    bool Stands() const{return Kind!=Razed;}
    float& In(int Bin){return Bin?Stone:Wood;}
    float In(int Bin) const{return Bin?Stone:Wood;}
    friend FArchive& operator<<(FArchive& Ar,FFolkWork& W){return Ar<<W.Kind<<W.Done<<W.X<<W.Y<<W.Turn<<W.Wood<<W.Stone<<W.Labour;}
};
struct FFolkRoad
{
    float X=0,Y=0,X2=0,Y2=0;
    double Off(double AtX,double AtY) const; // metres from its centre line
    friend FArchive& operator<<(FArchive& Ar,FFolkRoad& R){return Ar<<R.X<<R.Y<<R.X2<<R.Y2;}
};
// Loaded once per data folder: the shared SoulSketcher contract plus the folk catalogue, products,
// god acts, genes, traits and kinds.
struct FFolkRules
{
    FSoulPolicy Policy;
    FFolkHeredity Heredity;
    FFolkAnatomy Body;
    FFolkTies Ties;
    FFolkMind Mind;   // needs, mood and memories (folk-needs.json, folk-mind.json)
    FFolkNames Names; // folk-names.json; read by the view only
    FFolkSheet Sheet; // folk-stats.json: the stat sheet and callings; read by the view, the life story and check rows
    FFolkWorks Works;   // folk-works.json: disciplines, buildings, prayer
    FFolkGods Gods;     // folk-gods.json: gods, and what people make of them
    FFolkChecks Checks; // folk-checks.json: intent and attempt (no rows: the step before it)
    uint8 Plan[FFolkCaps::Kinds]{};      // body plan of each kind
    uint8 NameTable[FFolkCaps::Kinds]{}; // name table of each kind
    // Homes and land (folk-land.json): beds held by households and read per person, or the village's pool (the old rule); wood
    // regrowth toward the habitat's standing wood, share of it per local year.
    bool HouseholdBeds=false;double WoodRegrowth=0,WoodStand=1,WoodLeave=0,StoneStand=1,StoneLeave=0,ForageScale=1; // ForageScale: a site's standing forage times this (what-ifs of scarce or rich land)
    int Day=-1,Surplus=-1,Asked=-1,Orphan=-1,Courted=-1,Confronted=-1; // situations (courted and confronted are optional: without courted a courtship is offered as before)
    TArray<EFolkAct> Act;
    TArray<int8> Need; // the need row whose level scales each option's worth, -1 none (full urgency)
    TArray<int> Days,Tired;
    TArray<uint8> Lead; // strongest tagged axis
    static constexpr uint8 NeedsWork=1,NeedsWrong=2,NeedsPrompt=4,NeedsSearch=8,NeedsHunger=16;
    TArray<uint8> Requirements; // prerequisites shared by actions, resolved from the catalogue
    TArray<FFolkProduct> Products;
    TArray<FFolkActRow> Acts;
    int ProductOf[32]; // study -> product row or -1
    int OptionOf[32]; // first option running each EFolkAct
    int Base[256]; // authored worth of each option in its situation, -1 if none
    double Bonus[4]; // strongest authored amount of each EFolkEffect
    uint32 Catalog=0; // CRC of the option, act, gene, trait and kind ids, stored in saves
    uint32 Hangs=0;   // bit per ETieEvent: some tie, memory or meter row hangs on it
    bool Valid=false;
    FString Folder,Error; // data folder under Content/Seed, and why it failed to load
    static const FFolkRules& Shared(); // Content/Seed/Souls
    // Any folder under Content/Seed, loaded once and kept. A file the folder lacks is read from Souls,
    // so a what-if folder holds only the files it changes.
    static const FFolkRules& From(const FString& Folder);
    static bool Load(const FString& Folder,FFolkRules& Out);
    static int ActIndex(const FString& Name); // EFolkAct by its data name, -1 if none
    int Gift(const TCHAR* Id) const{return Acts.IndexOfByPredicate([&](const FFolkActRow& A){return A.Id==Id;});}
    int Gift(EFolkGift Effect) const{return Acts.IndexOfByPredicate([&](const FFolkActRow& A){return A.Effect==Effect;});}
    int Keyed() const{int N=0;while(N<Acts.Num()&&N<FFolkLaw::KeyedActs&&!Acts[N].Hand)N++;return N;} // rows with a number key
};
// FResident is the far-level individual. Folk keep its meaning: Id, mother
// (Parent), Born (local day), Lean (unfed days) and Damage.
struct FFolk
{
    FResident Life;
    int32 Father=0;
    float Food=0; // own pantry
    float Beds=0; // beds this person holds for their household (folk-homes.json beds "household"); 0 when beds are the village's
    FSoul Soul;
    FSoul Born; // the soul they were born with (nature); Soul - Born is what life added, the sum of their drift events. Children inherit from Born
    uint32 Known=0; // bit per Matter::Studies index
    int32 Keeper=0; // id of the adult who took this orphan in, 0 for none
    int32 House=0;  // a line of descent: the id of its founder
    int16 Partner=-1,Target=-1,Mother=-1,Sire=-1,Child=-1,Kept=-1; // village slots, checked against ids; Kept is the keeper's
    int16 Margin=0; // receipt of the last SoulSketcher decision: margin in thousandths
    int16 Standing=0; // what others' stored ties toward this person add up to, as of the village's last refresh (saved, so a restore continues exactly)
    int16 Mood=0;     // MoodOf as the person last took stock (a decision); the derived sum is the only truth; saved, read by mood rows
    uint16 Raised=0;  // bit per soul axis that upbringing moved (so a story can name upbringing as a cause); saved
    int32 FeltUntil=0; // derived, not saved: no memory of theirs is felt or tilts a choice from this local day on (an upper bound; rebuilt on restore)
    int32 WrongOrShunUntil=0; // same upper bound restricted to memories that can prompt a response to a wrong or avoidance
    uint16 Meter[FMindCaps::Meters]{}; // need meters (folk-needs.json meter rows), ticks 0..255 x 256
    uint8 Trait[FFolkCaps::Traits]{};      // expressed trait bytes, derived from Genes at birth and read every day; not saved
    uint8 Skill[Matter::TradeCount]{};
    uint8 Handled[Matter::SubstanceCount]{};
    uint8 Sex=0,Option=255,Days=0,Subject=0,Tired=0,Cold=0,Tools=0,Baskets=0,Care=0,Flags=0,Wait=0;
    uint8 Pick=255,Runner=255,Reason=uint8(ESoulReason::NoOptions); // receipt: option ids (255 none) and ESoulReason
    uint8 Mouths=0,Feeding=0; // dependants' rations drawn on this pantry yesterday and today, in tenths of a ration
    uint8 Kind=0;                          // folk-kinds.json row
    uint8 Calling=0;                       // the discipline a god called them to (folk-works.json row + 1), 0 none
    uint8 Cover=255;                       // derived, not saved: the share of their household with a bed (x255), rebuilt each day and on restore
    uint8 Genes[FFolkCaps::Genes][2]{};    // copy 0 from the mother, copy 1 from the father; read only at conception
    static constexpr uint8 WakeFlag=1;     // in Flags: something happened to them; they decide again on their next day
    static constexpr uint8 BodyFlag=16;    // in Flags: the person has marks in the village list (the village's Bodies hold what they can do)
    static constexpr uint8 TieFlag=32;     // in Flags: the person holds stored ties in the village list
    static constexpr uint8 MemoryFlag=64;  // in Flags: the person holds memories in the village list
    bool Alive() const{return Life.Alive();}
    bool MayFeelWrongOrShun(int32 Day) const{return Day<WrongOrShunUntil&&(Flags&MemoryFlag);}
    void ExtendFeelings(const FMemoryRow& Row,int32 Until){
        // Ending or forgetting a memory may leave a bound high. The live memory still decides the answer.
        FeltUntil=FMath::Max(FeltUntil,Until);
        if(Row.Wrong||Row.Shun)WrongOrShunUntil=FMath::Max(WrongOrShunUntil,Until);
    }
    friend FArchive& operator<<(FArchive& Ar,FFolk& F);
};
// One death in a village's ledger, kept so a line can be traced past the living.
struct FFolkDeath
{
    int32 Id=0,Mother=0,Father=0,House=0,Born=0,Died=0; // ids and local days
    uint8 Kind=0,Cause=0;
    uint8 Failed=255,Part=255; // a body death: the fatal capacity at zero and the part that failed it; 255 otherwise
    uint8 Sex=0;               // so the dead keep their names (FolkNames.h)
    friend FArchive& operator<<(FArchive& Ar,FFolkDeath& D){return Ar<<D.Id<<D.Mother<<D.Father<<D.House<<D.Born<<D.Died<<D.Kind<<D.Cause<<D.Failed<<D.Part<<D.Sex;}
};
// A village's recent history for the panel; a small ring, saved with the village.
// Taken: Who took food from Whom. Bond, Grudge: Who's regard toward Whom (a packed tie target) crossed the close or
// resent word (feed and chronicle only; no rule reads them). Inherited: Who (0 the granary) inherited from Whom. Paired: Who and Whom became partners.
// Visited: Who went to keep Whom company (noted when the visit begins, one per visit counted).
enum class EFolkEvent:uint8 { Birth,Death,Discovery,Lesson,Made,Act,Given,Refused,TakenIn,Injured,Caught,Recovered,Taken,Bond,Grudge,Inherited,Paired,Visited,
    Left,Arrived,Turned }; // Left, Arrived: Who and theirs (Detail: how many) moved to or from the village next door; Turned: the village took the god Whom
struct FFolkEvent
{
    int32 Day=0,Who=0,Whom=0; // local day; person id, or the act's log index; the other person, if any (a lesson's teacher)
    EFolkEvent Kind=EFolkEvent::Birth;
    uint8 Detail=0;    // death cause, study, product row, act row, the injured part, illness row or recovered part; tools and baskets inherited (tools + 16 x baskets)
    float Amount=0;    // food given, taken or inherited, or the gift a refusal withheld; the regard after a bond or grudge
};
struct FSettlement
{
    uint32 Key=0;
    FVector Direction=FVector::ZeroVector;
    EZone Zone=EZone::Barren;
    float Rain=0,Vein=0,HeightM=0;
    float Climate[FFolkLaw::ClimateSamples]{}; // Celsius through the local year
    uint8 Plant=255; // the site's food plant
    uint8 Sources[FFolkLaw::NearbySources]{255,255,255,255}; // substances an explorer can find, 255 for none
    float SourceSamples[FFolkLaw::NearbySources]{};
    uint8 Found=0;
    // Stocks: standing forage and stores in food units, materials in samples.
    double ForageCap=0,Forage=0,Granary=0,Beds=0,Keep=0;
    float Ground[Matter::SubstanceCount]{}; // exposed and finite
    float Kept[Matter::SubstanceCount]{};  // of the ground, what its people leave: seed trees, boulders past their strength; a god may take it
    float Goods[Matter::SubstanceCount]{};  // gathered, ready to use
    // A god's hand over this village: what it holds, what is being built, roads, and the prayer miracles are paid with.
    float Hand[Matter::SubstanceCount]{};   // samples in the hand
    double HandFood=0,Prayer=0;
    bool Touched=false;                     // a god has laid a hand here: prayer is counted from then on
    TArray<FFolkWork> Works;                // indices stay; a work undone keeps its row as Razed
    TArray<FFolkRoad> Roads;
    int Altars=0,Learning=0;double Haul=1,Beauty=0;  // derived from Works and Roads (Reckon); not saved
    // Two villages may share a land (FolkGods.cpp): whose god each keeps, who lives next door, and who came and went.
    int32 God=1;                            // the god this village prays to
    int32 Neighbour=-1;                     // the village index next door, -1 none
    float Swayed=0;                         // share of its grown people who lean to the god next door, as last counted (turning.days)
    int32 Arrivals=0,Departures=0;          // people, by moving
    TArray<FFolkDeath> Abroad;              // people known here who live elsewhere, so names and kin still resolve; sorted by id, Died the day they were last here
    // How a village looks to someone weighing where to live, taken before each day is lived; not saved.
    struct FLook{int32 God=0;int Living=0;double FoodDays=0,Cover=0,Beauty=0,Hungry=0;} Look,Beyond;
    TArray<FFolk> Folk;
    TArray<int16> Vacant;
    TArray<FFolkDeath> Dead; // ledger of everyone who died here, sorted by id
    TArray<FFolkMark> Marks; // body marks of the living, sorted by person id; a healthy body has none
    TArray<FFolkTie> Ties;   // stored ties of the living, sorted by holder id then target; no history stores nothing
    TArray<FFolkMemory> Memories; // memories of the living, sorted by holder id, oldest first within a holder; capped per person
    TMap<int32,FFolkBody> Bodies; // what each person with marks can do now, by id; derived from Marks, rebuilt on restore, not saved
    // Household beds: whose roof each slot sleeps under, decided when something changes (a death, a birth, a pairing, an orphan
    // taken in, a first bed, coming of age), not searched every day. Derived, not saved; Stale forces a new search.
    // The day just lived in this village, counted as it happens (derived, not saved; zeroed when the village's day starts,
    // read after it for the history panel): requests for food made, takings (by stealth and by force), takings foiled,
    // confrontations, fights (a confrontation or driving off that came to an opposed check), days spent watching a store.
    struct FDayCounts{uint16 Asks=0,Takes=0,Foiled=0,Confronts=0,Fights=0,Watches=0;} Today;
    TArray<int16> Roof;int32 RoofGrows=0;bool RoofStale=true; // RoofGrows: the map day the next child here comes of age
    int32 StandingDay=0;     // local day standing was last refreshed
    uint8 TiesMoved=0;       // a tie moved since then
    TArray<int16> Leaders;   // the most regarded living slots, by standing, as of the last refresh; saved (deriving them on restore read another living set)
    int MeanStanding=0;      // the living's mean standing at the last refresh; saved with Leaders
    const FFolkDeath* Buried(int32 Id) const;
    const FFolkDeath* Known(int32 Id) const; // someone no longer here: the dead, else those who live elsewhere
    TArrayView<const FFolkMark> MarksOf(int32 Id) const;
    TArrayView<const FFolkTie> TiesOf(int32 Id) const;
    int TieRange(int32 Id,int& Last) const; // first index of the holder's ties; Last one past them
    TArrayView<const FFolkMemory> MemoriesOf(int32 Id) const;
    int MemoryRange(int32 Id,int& Last) const;
    int Founders=0,Living=0,Births=0;
    int Deaths[int(EDeath::Count)]{};
    float Hungry=0,Stored=0; // yesterday's unfed share and food held
    int32 Made[FFolkLaw::MaxProducts]{}; // products finished here, by product row
    FFolkEvent Events[FFolkLaw::Events];
    uint8 EventNext=0,EventCount=0;
    // Every event of the latest day that noted any (the saved ring above keeps only the last few). Not saved, read by
    // nothing that decides; cleared when the next day's first event lands. For the view.
    TArray<FFolkEvent> DayEvents;
    int DayEventsDay=-1;
    TConstArrayView<FFolkEvent> LatestDayEvents() const{return DayEvents;}
    void Note(int Day,EFolkEvent Kind,int Who,int Detail,int Whom=0,float Amount=0);
    bool Has(int Substance) const;
    double Supply(int Substance) const; // samples available at the site
    friend FArchive& operator<<(FArchive& Ar,FSettlement& S);
};
// Intent and attempt counters: options noticed and missed, judged and misjudged (a danger read as a chance), takings
// foiled (and foiled by a keeper on watch), watches kept, confrontations and how they ended, wrongs let go, people driven
// off and those who stood firm, takings by force and those resisted, techniques picked up by watching, soul pushes held,
// hardened against and yielded to, answers swayed by persuasion.
enum class EFolkRoll:uint8 { Noticed,Unnoticed,Judged,Overrated,Foiled,FoiledWatching,Watches,Confronts,Amends,Paybacks,Rebuffs,Forgives,
    Drives,DrivenOff,Forced,ForceFoiled,WatchLearned,Held,Hardened,Yielded,Persuaded,FightHurts,Count };
// Counters the test and README read. Not part of the saved state.
struct FFolkStats
{
    int64 Decisions=0,Offers=0,Lessons=0,Discoveries=0,Shares=0,Keeps=0,Courtships=0,Finds=0,Days=0,Asks=0,Gifts=0,Refusals=0,TakenIn=0;
    int64 Made[FFolkLaw::MaxProducts]{};
    int64 Injuries=0,Bleeds=0,Losses=0,Wears=0,Caught=0,Passed=0,Recovered=0,Mended=0;
    int64 Takes=0,TieMoves=0,TieInserts=0,TieEvictions=0,Bonds=0,Grudges=0,Inherited=0,ToGranary=0,Refreshes=0;
    int64 Happened[int(ETieEvent::Count)]{};
    int64 Drifts=0,Upbringings=0,Declines=0; // soul drift landings (memory rows), upbringing days that moved a soul, courtships turned down
    int64 Remembered=0,Refreshed=0,Forgotten=0,Dropped=0,Visits=0,Woken=0; // memories formed, refreshed, pushed out, not kept (full of stronger); visits begun; meter wakes
    TArray<int64> Chosen; // option * 3 + band of the option's lead axis (low, middle, high third)
    int64 Checks[int(ECheckUse::Count)][int(EDegree::Count)]{}; // checks rolled per use and degree
    int64 Roll[int(EFolkRoll::Count)]{};
    // What each trait-scaled rule gave each time it ran, by the person's kind: yield factor, tiredness
    // gained, ration, mishap chance, age risk, conceiving chance, handling per study, days per product, find chance.
    double Rule[int(EFolkScale::Count)][FFolkCaps::Kinds]{};
    int64 Ran[int(EFolkScale::Count)][FFolkCaps::Kinds]{};
    void Add(const FFolkStats& O); // every count and sum of O (one village's day, added in village order)
};
// A child conceived today, placed at the day's end: genes, kind, traits and house already drawn.
struct FFolkConception {int16 Mother=-1,Father=-1;int32 FatherId=0;FSoul Soul;FFolk Child;};
// One village's share of a day. A day runs in two parts (FFolkMap::Advance): the village part lives every village at
// once on several workers, each reading and writing only its own village; the ordered part then commits, one village
// after another in village order, everything that is shared. Not saved.
struct FFolkDayPart
{
    FFolkStats Stats;                  // this village's counts and rule sums today, added to the map's in the ordered part
    TArray<TFunction<void()>> Later;   // listeners' writes to shared things (FFolkMap::Later), run in the ordered part
    FRandomStream Dice;                // the village's dice for today, carried from its day to its births
    TArray<FFolkConception,TInlineAllocator<16>> Conceived;
    int Hungry=0;double Stored=0;      // today's unfed count and food held, for the village's tail
    TArray<int32> Leaving;             // who packed up today: they cross in the ordered part
    int32 FirstId=0;                   // the first id today's births here take, given out in village order
};
// The kin a roofless adult lodges with, indexed once a day (Homes): the lowest slot of a living, bedded adult per
// mother id and per father id. Gives exactly the answers of RoofOf's scan over the village.
struct FRoofKin { TMap<int32,int16> ByMother,ByFather; bool Built=false; void Build(const struct FFolkMap& M,const FSettlement& V); };
struct FFolkMap
{
    friend struct FFolkStory;
    int Seed=0,World=-1,DaysPerYear=0,Day=0,Next=1;
    double Epoch=0,LocalDay=1,Radius=1;
    double Myr=0,Star=0; // geological age (Myr) and luminosity the map was founded under; part of its save key
    TArray<FSettlement> Villages;
    FFolkStats Stats;
    FString File;
    bool Protected=false,WriteFailed=false; // a damaged or incompatible file is kept, never overwritten
    double Through() const{return Epoch+Day*LocalDay;} // system day (Earth days) the map has lived to
    TArray<FGodAct> Acts; // every god act, in order; Applied of them have landed
    int Applied=0;
    // A god's act on a village, recorded in the log and applied now. Changes a stock only (and, through the ties
    // file's act rows, the regard of the people it touched toward that god).
    bool Give(int Village,int Act,int32 God=1);
    bool Give(FGodAct Act); // the same with particulars; false when it cannot be done now (nothing to take, no prayer, ...)
    bool Can(const FGodAct& Act) const;
    void Land(); // applies logged acts whose day has come
    // What the gods that act for themselves did on the last day any did, for the view. Not in the log: the same history has them do it again.
    TArray<FGodAct> Deeds;
    double PrayerCap(const FSettlement& V) const;
    void Reckon(FSettlement& V) const; // Altars, Learning and Haul from what stands and the roads
    // Hooks, not saved. Audit sees every decision after its receipt is stored, with the choices it
    // weighed and its situation (FFolkRules situation index, -1 for a reply to someone's offer).
    // Dying sees a death before it is applied.
    // A hook is called at the moment it names, on the worker living that village, and may read anything in that
    // village and the map: it sees exactly what a one-village-at-a-time day would show. Calls for one village come in
    // order; different villages run at the same time. So a listener keeps per-village state, or writes anything
    // shared (a tally, a list, a file line) through Later, which runs it in the ordered part in village order.
    void Later(const FSettlement& V,TFunction<void()>&& Then) const;
    int Threads=0; // workers for a day's village part; 0 takes -FolkThreads=N or every worker. A property of the run: any count gives the same history
    TFunction<void(const FSettlement&,const FFolk&,TConstArrayView<FSoulChoice>,int Standing,int Situation)> Audit;
    TFunction<void(const FSettlement&,int Slot,EDeath Cause)> Dying;
    TFunction<void(const FSettlement&,int Slot)> Born; // a child placed in its slot
    TFunction<void(const FSettlement&,const FFolkMark&,int32 From)> Marked; // a mark landed (From: who passed a sickness on)
    TFunction<void(const FSettlement&,const FFolkEvent&)> Told; // every event noted in a village, before what follows from it
    // Every event the one dispatch carries (FolkTies.h), before its rows land; Detail as the event names it.
    TFunction<void(const FSettlement&,ETieEvent,int Doer,int Done,int Detail)> Happened;
    TFunction<void(const FSettlement&,const FFolkMemory&,bool Refreshed)> Remembered; // a memory formed or refreshed
    TFunction<void(const FSettlement&,const FFolk& Roller,ECheckUse,EDegree,int Margin)> Checked; // a check rolled (the roller; opposed: the one who started it)
    TFunction<void(const FSettlement&,const FFolk&,EFolkAct,double Got)> Worked; // a day of foraging or gathering (food or samples got) or study (handling)
    // A soul moved: Row is the memory row (-1: upbringing by About, the raiser), Delta the change actually applied on Axis,
    // Times how often the row had formed for the holder. Current minus inborn is the sum of these, always.
    TFunction<void(const FSettlement&,const FFolk& Holder,int Row,int32 About,int Axis,int Delta,int Times)> Drifted;
    // Mind (folk-needs.json, folk-mind.json). A need row's level in thousandths; the food need (the food source).
    int Need(const FSettlement& V,const FFolk& F,int Row) const;
    int Hunger(const FSettlement& V,const FFolk& F) const;
    int MoodOf(const FSettlement& V,const FFolk& F) const;      // derived now: base, unmet needs, felt memories
    int Felt(const FFolkMemory& M) const;                       // a memory's feeling faded to today (finds its holder for the memory trait)
    int Felt(const FFolk& Holder,const FFolkMemory& M) const;   // the same, with the holder at hand
    double MemoryFactor(const FFolk& Holder) const;             // the memory trait: how long feelings last for this holder (1 when no trait scales it)
    int Lasts(const FFolk& Holder,int Row) const;               // local days a memory row's feeling lasts for this holder
    static int LastsAt(double Factor,int Lasts){return Factor==1.?Lasts:FMath::Max(1,FMath::RoundToInt(Lasts*Factor));}
    int Lived(const FFolkMemory& M) const{return Day-uint16(uint16(Day)-M.Day);} // the local day it formed
    double MoodShare(const FFolk& F,bool High) const;           // how far the cached mood is toward full low or full high, 0..1
    int Tilt(const FSettlement& V,const FFolk& F,int Option) const; // worth mood and felt memories add to an option now
    struct FFolkTilts {
        static constexpr int Most=16;
        int N=0;
        double Low=0,High=0;
        uint64 Affected[4]{}; // one bit per option. Keep the original term order for rounding.
        uint8 Option[Most];
        double Amount[Most];
    };
    int Feel(const FSettlement& V,const FFolk& F,FFolkTilts* Out) const; // MoodOf, gathering memory tilts in the same pass
    void TakeStock(const FSettlement& V,FFolk& F,FFolkTilts& Out) const; // at each decision: F.Mood = MoodOf now, and the tilts
    int Tilt(const FFolk& F,int Option,const FFolkTilts& Mem) const;
    void Remember(FSettlement& V,int Slot,int Row,int32 About,int Feeling);
    void Drift(FSettlement& V,int Slot,int Row,int32 About);   // the row's soul drift, when its repeat gate is met
    void Upbring(FSettlement& V,int Raiser,int Child);           // a raising day nudges the child toward the raiser's current soul
    void Homes(FSettlement& V) const; // each person's Cover from their household's beds and members (household beds only)
    static void Rehouse(FSettlement& V){V.RoofStale=true;} // something that decides who sleeps where changed
    void Housed(FSettlement& V,int Slot) const; // a newborn's roof, settled alone
    static void Bed(FSettlement& V,int Holder,double Beds); // beds built or made for a household
    int32 GrowsUp(const FFolk& F,int Grown) const; // the map day this person's body comes of age
    int HouseholdOf(const FSettlement& V,int Slot) const; // the slot whose beds the person sleeps under (themselves, partner pair's lower slot, or their provider's)
    int RoofOf(const FSettlement& V,int Slot,int Step,struct FRoofKin* Kin=nullptr) const; // HouseholdOf's search, Step providers up; Kin answers the kin scan from an index
    void Meters(FSettlement& V,int Slot,bool& Event); // daily (Live): meters rise and household eases land; a crossed wake wakes a decision
    // Ties. Regard is the derived kinship base plus the stored event part, faded to today. Target is packed (TieTarget);
    // Hint is the target person's slot if known (-1 looks it up from the store or the ledger).
    int BaseRegard(const FSettlement& V,const FFolk& Holder,int32 Target,int Hint=-1) const;
    int Stored(const FFolk& Holder,const FFolkTie& T) const; // the event part faded to today
    int Regard(const FSettlement& V,const FFolk& Holder,int32 Target,int Hint=-1) const;
    int StoredToward(const FSettlement& V,const FFolk& Holder,int32 Target) const;
    // A tie moves: the holder's regard toward Target by Delta (faded first, clamped, capped; the weakest leaves when full).
    // Esteem: how much of a positive move is esteem (FolkTies.h), already scaled; 0 for affection.
    void Tie(FSettlement& V,int Holder,int32 Target,double Delta,int Hint=-1,double Esteem=0);
    int Esteem(const FFolk& Holder,const FFolkTie& T) const{return TieEsteem(Stored(Holder,T),T.Share);} // the esteem part faded to today
    // Something happened between two people (or a god and a person): every row of the ties file naming it moves.
    // An act names its row in folk-acts.json and God; Eased is how much the act eased the done's body (0 or 1).
    // The same dispatch forms memories and eases need meters (folk-mind.json, folk-needs.json); Detail is the event's detail.
    void Happen(FSettlement& V,ETieEvent Event,int Doer,int Done,int32 God=0,double Eased=0,int Act=-1,int Detail=-1);
    // Worth a tie adds to an option weighed by Holder about Target (a slot or -1), per the option's weight row.
    FORCEINLINE int Shift(const FSettlement& V,const FFolk& Holder,int Option,int Target) const{
        if(Option<0||Option>=256)return 0;
        const auto& X=Catalogue().Ties;
        const int W=X.WeightOf[Option];
        if(W<0||(Target<0&&!X.Weights[W].Village))return 0; // no row, or a row about a person with nobody in mind
        return ShiftBy(V,Holder,W,Target);
    }
    int ShiftBy(const FSettlement& V,const FFolk& Holder,int Row,int Target) const; // one weight row
    double StandingWeight(const FFolk& Holder) const; // the holder's authority multiplier on others' standing
    void RefreshStanding(FSettlement& V);              // standing and leaders from the store now
    void Lead(FSettlement& V) const;                   // leaders from the stored standing
    int64 HouseStanding(const FSettlement& V,int32 House) const;
    // Who would inherit from this person now, in the order of the heir rows (the granary, last, is not listed).
    void Heirs(const FSettlement& V,int Slot,TArray<int16,TInlineAllocator<16>>& Out) const;
    int BodyCount() const; // people with marks across the map (each village's Bodies)
    // Founds Count villages of Members on habitable sites of the active world. Salt picks another
    // founding draw on the same planet; 0 is the canonical one. With picks another data folder's rules.
    // Returns how many distinct sites were found; the rest reuse them with new keys.
    // PerLand 2 founds them in pairs: two villages on one site, each under its own god.
    int Found(const AGenesis& P,int Count,int Members,int Salt=0,const FFolkRules* With=nullptr,int PerLand=1);
    // Gods and the village next door (FolkGods.cpp).
    int Awe(const FSettlement& V,const FFolk& F,int32 God) const;  // thousandths: what they still feel of its deeds, as awe
    int Lean(const FSettlement& V,const FFolk& F,int32 God) const; // regard and awe together
    int Pull(const FSettlement& V,const FFolk& F) const;           // how much the village next door draws them, thousandths
    const FFolkMemory* StoryOf(const FSettlement& V,const FFolk& F,int32 God=0) const; // their strongest felt memory of a god that people tell (God 0: of any)
    int Cross(int From,int To,int32 Id); // this person and those who go with them; how many went
    FORCEINLINE const FFolkRules& Catalogue() const{return Rules?*Rules:FFolkRules::Shared();}
    // Trait multiplier: the one read every rule makes. Scale is the product of the traits that feed a rule.
    FORCEINLINE double Trait(const FFolk& F,int Index) const{return Catalogue().Heredity.Traits[Index].Factor[F.Trait[Index]];}
    FORCEINLINE double Scale(const FFolk& F,EFolkScale Rule) const{
        const auto& H=Catalogue().Heredity;
        const int Only=H.Only[int(Rule)];
        if(Only>=0)return H.Traits[Only].Factor[F.Trait[Only]];
        double M=1;
        for(uint32 Bits=H.Rules[int(Rule)];Bits;Bits&=Bits-1)M*=Trait(F,FMath::CountTrailingZeros(Bits));
        return M;
    }
    // The one read a body-fed rule makes: the trait factor beside it times the capacity factor from the body.
    double Scale(const FFolk& F,EBodyRule Rule) const;
    FORCEINLINE const FFolkBody* BodyOf(const FFolk& F) const{
        if(&F==Here.PeekFor)return Here.Peek.Marks;
        if(!(F.Flags&FFolk::BodyFlag))return nullptr;
        return Here.V?Here.V->Bodies.Find(F.Life.Id):FindBody(F);
    }
    bool Unable(const FFolk& F) const{const auto* B=BodyOf(F);return B&&B->Unable;}
    int Plan(const FFolk& F) const{return Catalogue().Plan[F.Kind];}
    // A mark lands on a person: merged with their marks, their body re-evaluated; a fatal capacity at zero
    // kills them with Cause. True when they died. Injuries, wear and sickness all land through here.
    bool Hurt(FSettlement& V,int Slot,const FFolkMark& Mark,EDeath Cause,int32 From=0);
    // Local days a healing mark needs at the person's present rate; -1 for marks that stay.
    int HealDays(const FFolk& F,const FFolkMark& Mark) const;
    void Rebuild(); // every body from the village marks (after a restore)
    // A child of these parents: genes, kind, traits and house. The one birth path, used by Live.
    void Conceive(const FFolk& Mother,const FFolk& Father,int MotherHouse,int FatherHouse,FFolk& Child,FRandomStream& Genes) const;
    // Self, parents and grandparents by id (0 unknown), from living slots and the ledger; bounded lookups.
    void Lineage(const FSettlement& V,const FFolk& F,int32 (&Out)[FFolkCaps::Lineage]) const;
    bool Kin(const FSettlement& V,const FFolk& A,const FFolk& B) const; // within the stricter kind's kin bar
    void Advance(int Goal);
    bool Valid() const;
    int Living() const;
    bool CanMake(const FSettlement& V,int Product) const;
    static bool Learn(FFolk& F,int Study); // true when the study is new to this head
    void Remove(FSettlement& V,int Slot,EDeath Cause,int Failed=-1,int Part=-1);
    void Write(FArchive& Ar);
    bool Save();
    bool Restore();
    static FString SetAside(const FString& File); // renames a record of an older format; where it went, empty when it was left alone
    friend FArchive& operator<<(FArchive& Ar,FFolkMap& M);
    int Age(const FFolk& F) const{return Day-F.Life.Born;}
    // Age of the body in local days: lived days at the person's pace of ageing. Life stages and age risk read it.
    FORCEINLINE int BodyAge(const FFolk& F) const{return &F==Here.PeekFor?Here.Peek.Body:FMath::FloorToInt(Age(F)*Scale(F,EFolkScale::Ageing));}
    FORCEINLINE bool Adult(const FFolk& F) const{return BodyAge(F)>=Years(FolkLaw.AdultYears);}
    int Years(double Y) const{return FMath::RoundToInt(Y*DaysPerYear);}
    static FORCEINLINE bool Linked(const FSettlement& V,int16 Other,int Id){
        return Other>=0&&Other<V.Folk.Num()&&V.Folk[Other].Alive()&&V.Folk[Other].Life.Id==Id;
    }
    void Inherit(FSettlement& V,int Slot); // the dead's belongings and a share of the regard held for them pass on (public: the self gate calls it on a set-up case)
    // A check's modifier: the row's weighted stat points as an ability modifier, the trade's skill, the doing modifiers (public: the rolls gate reads it).
    int Mod(const FSettlement& V,const FFolk& F,const FCheckRow& C,int Trade=-1) const;
private:
    // Hands (FolkHands.cpp).
    void LandHand(FSettlement& V,const FGodAct& A,const FFolkActRow& Row,TArray<int16>& Eased);
    int OpenWork(const FSettlement& V,const FFolk& F) const;      // the site a builder can do something on today, -1 none
    int CalledGather(const FSettlement& V,const FFolk& F) const;  // the substance a calling looks for, -1 none
    void WorkOn(FSettlement& V,FFolk& F,double Yield,double Carry);
    void Bunks(FSettlement& V,double Beds) const;                 // beds to the households worst off, one at a time
    void Raise(FSettlement& V,int Work);                          // finishes a work whose materials and labour are in
    void Unmake(FSettlement& V,int Work);                         // its effect ends
    void Pray(FSettlement& V) const;                              // the day's trickle, and the cap
    void LandAct(const FGodAct& A,int Log);         // one act, now; Log: its index in Acts, -1 for a god's own deed
    void Survey();                                  // Look and Beyond of every paired village, before the day is lived
    void Between();                                 // after it: people cross, villages turn, gods act
    void Reign(int Village);
    void Tell(FSettlement& V,int Teller,int Hearer);
    void Live(FSettlement& V,FFolkDayPart& Part);   // the village part of a day: everything up to the births
    void Bear(FSettlement& V,FFolkDayPart& Part);   // the births (ids given out in the ordered part) and the day's tail
    void Each(void (FFolkMap::*Step)(FSettlement&,FFolkDayPart&)); // one step over every village, on the workers
    const FFolkBody* FindBody(const FFolk& F) const; // outside a day: the village holding F, then its body
    void Decide(FSettlement& V,int Slot,FRandomStream& Dice);
    bool Start(FSettlement& V,int Slot,int Option,int Subject,FRandomStream& Dice);
    bool Offer(FSettlement& V,int Slot,int Option,int From,int Press=-1); // Press: how much it presses on the one asked; -1 reads their own urgency
    int Seek(FSettlement& V,int Slot,EFolkAct Act,TFunctionRef<bool(const FFolk&)> Fits); // best tied or regarded candidate, -1 none
    int Victim(const FSettlement& V,int Slot,EFolkAct Act=EFolkAct::Seize) const; // whom a person would take from or drive off (that act's seek row), -1 none
    int Wronged(const FSettlement& V,const FFolk& F,int* Felt=nullptr) const; // the living slot of the strongest wrong F still feels, -1 none
    bool Shuns(const FSettlement& V,const FFolk& F,int32 Id) const; // a felt memory keeps F away from this person
    int SlotOf(const FSettlement& V,const FFolk& F,int32 Id) const;  // a person F holds a tie toward, by id: their slot, -1 none
    // Intent and attempt (folk-checks.json). Mod: the row's stats, the deed's skill (Trade, -1 none) and what the
    // roller is doing. Check: one draw from Dice, counted per use and degree.
    FCheckResult Check(const FSettlement& V,const FFolk& F,const FCheckRow& C,int Trade,int Dc,FRandomStream& Dice);
    FCheckResult Contest(const FSettlement& V,const FFolk& F,const FFolk& Other,const FCheckRow& C,int Trade,FRandomStream& Dice);
    FRandomStream* DiceHere(); // the village's dice inside its day part, null outside
    double Moved(const FFolk& F,EBodyRule Rule) const; // the mood's factor on a rule only (a checked deed's stats enter through the check)
    void Raised(FSettlement& V,int Slot);  // a newborn takes a share of its parents' group and god ties
    void Note(FSettlement& V,EFolkEvent Kind,int Who,int Detail,int Whom=0,float Amount=0);
    void Word(FSettlement& V,const FFolk& Holder,int32 Target,int Before,int After); // bond and grudge feed lines
    // Work and Finish return the days of exposure to the deed's injury row they add (a checked deed: its degree's harm),
    // or -1 for a deed with no check row (the step before: the daily chance as it was).
    double Work(FSettlement& V,int Slot,FRandomStream& Dice);
    double Finish(FSettlement& V,int Slot,FRandomStream& Dice);
    void Watching(FSettlement& V,int Watcher,int Maker,int Study,FRandomStream& Dice); // pick up a technique by watching someone work
    bool Lesson(FSettlement& V,int Teacher,int Learner,FRandomStream& Dice); // a lesson's check; true when learned
    void Trouble(FSettlement& V,int Slot,int Other,EFolkAct Act,FRandomStream& Dice); // confront, forgive, drive off: the deed against Other
    void Kin(FSettlement& V,int Harmed,int Doer,ETieEvent Event); // the harmed one's close kin learn of it (KinWronged)
    void Surplus(FSettlement& V,int Slot);
    int Answer(FSettlement& V,int Slot,int Situation,int Asker,FRandomStream* Dice=nullptr); // a neighbour's pick about the asker's slot, -1 for none; with Dice the asker's persuasion sways it
    bool Provided(const FSettlement& V,const FFolk& F) const; // a living parent or keeper feeds this child
    double Daily(const FFolk& F) const; // food units a day for the person and the dependants they fed
    int Urgency(const FSettlement& V,const FFolk& F,int Option) const;
    int Urgency(const FSettlement& V,const FFolk& F,int Option,int& Subject,int HungerQ) const; // after shared prerequisites, -1 when not possible now
    void Ease(FFolk& F,int Row,int Ease);
    void Grieve(FSettlement& V,int Slot);              // the dying's close kin: bereaved and orphaned
    bool Hangs(ETieEvent E) const{return Rules->Hangs>>int(E)&1;}
    // One decision reads the same few things about the person many times (body age, marks, hunger, the village's
    // shelter need). They are worked out once while the decision is weighed, a span in which nothing they depend on
    // changes; the scope ends before the pick is acted on. Hunger is keyed by the mood it was read under (a mood
    // row may scale the ration rule), so taking stock cannot leave a stale value.
    struct FFolkLook{int Body=0;const FFolkBody* Marks=nullptr;int Hunger=-1;int16 HungerMood=0;int Shelter=-1;
        int Wronged=-2,WrongFelt=0;int VictimRow[2]={-1,-1},Victim[2]={-1,-1};}; // -2: not read yet
    // What the worker running this thread is living now: the village, its share of the day, and the look of the one
    // person deciding. Per thread, so villages on different workers never share it; empty outside a day.
    struct FFolkHere{FSettlement* V=nullptr;FFolkDayPart* Part=nullptr;FFolkLook Peek;const FFolk* PeekFor=nullptr;};
    static thread_local FFolkHere Here;
    struct FHereScope{
        FHereScope(FSettlement& V,FFolkDayPart* Part){Here.V=&V;Here.Part=Part;Here.PeekFor=nullptr;}
        ~FHereScope(){Here.V=nullptr;Here.Part=nullptr;Here.PeekFor=nullptr;}
    };
    struct FLookScope{
        FLookScope(const FFolkMap& Map,const FFolk& F){
            Here.PeekFor=nullptr;
            FFolkLook L;L.Body=Map.BodyAge(F);L.Marks=Map.BodyOf(F);
            Here.Peek=L;Here.PeekFor=&F;
        }
        ~FLookScope(){Here.PeekFor=nullptr;}
    };
    TArray<FFolkDayPart> DayParts; // one per village, reused day after day
    // Counts go to the village's share of the day inside it, to the map's outside (god acts, direct calls).
    FORCEINLINE FFolkStats& Tally(){FFolkDayPart* P=Here.Part;return P?P->Stats:Stats;}
    int EffectNeed(const FSettlement& V,const FFolk& F,EFolkEffect Effect) const;
    int ChooseGather(const FSettlement& V,const FFolk& F,int& Urge) const;
    int ChooseStudy(const FSettlement& V,const FFolk& F) const;
    int ChooseMake(const FSettlement& V,const FFolk& F,int& Urge) const;
    void Reveal(FSettlement& V,FFolk& F,int Substance);
    void Decided(const FSettlement& V,FFolk& F,const FSoulVerdict& Verdict,TConstArrayView<FSoulChoice> Choices,int Standing,int Situation) const;
    double Output(const FFolk& F,int Trade,EBodyRule Rule) const;
    // Bodies.
    void Heal(FSettlement& V,FRandomStream& Dice); // daily: wounds, bleeds and sickness heal; wounds fester; sickness passes on
    bool AddMark(FSettlement& V,const FFolkMark& Mark); // merge into the list; false when it changes nothing
    bool Settle(FSettlement& V,int Slot,EDeath Cause);  // re-evaluate one body; true when a fatal capacity killed them
    void Refresh(FSettlement& V,int Slot);
    bool Catch(FSettlement& V,int Slot,int Illness,int32 From,FRandomStream* Dice=nullptr); // true when they died of it
    bool Injure(FSettlement& V,int Slot,bool Grown,FRandomStream& Dice,int Row=-1,int Doing=-2); // Row: an injury row by index (fights); Doing: the option it happened in (-2: what they are doing)
    bool WearDown(FSettlement& V,int Slot,int Lived,FRandomStream& Dice);
    void Mend(FSettlement& V,double Share,TArray<int16>& Eased,int32 Only=0); // Eased: the slots whose bodies it eased
    double InjuryChance(const FFolk& F,bool Grown) const;
    double InjuryChance(const FFolk& F,bool Grown,int Act,double Exposure) const; // a checked deed: its row's daily chance x days of exposure
    double WearAt(int Lived,int Row) const; // daily wear steps of one row at a body age in days
    bool Resting(const FFolk& F) const;
    void Practice(FFolk& F,int Trade,double Gain=1) const;
    void Ran(const FFolk& F,EFolkScale Rule,double Value){
        FFolkStats& S=Tally();
        S.Rule[int(Rule)][F.Kind]+=Value;S.Ran[int(Rule)][F.Kind]++;
    }
    bool Busy(const FFolk& F) const;
    TArray<double> WearRisk; // daily chance of any wear step by body age in days; derived from the rows, not saved
    const FFolkRules* Rules=nullptr;
};
}
