#pragma once
#include "Folk.h"
#if WITH_DEV_AUTOMATION_TESTS
namespace Biosphere
{
// Cohort lab for folk lives (FolkLivesChecks.cpp). Test-only: it watches a map through its
// test hooks and never changes state. Shared by the standing gate and the -FolkLab cohort run.
enum class EStarveCase:uint8 { Famine,Orphan,NotGathered,ForagingShort,HouseholdEmpty,Scarce,Count };
struct FFolkLabLaw
{
    double FamineReach=.1;    // forage reach (FFolkMap Work) below this is exhausted
    double ReachableReach=.25; // at or above this, standing forage is within reach
    int Records=3;            // starvation records logged in full per case and run
};
inline constexpr FFolkLabLaw FolkLabLaw{};
struct FFolkCohort
{
    static constexpr int Span=1100,Bins=2*Span+1; // match-term bins in thousandths
    int Salt=0,Days=0,Founded=0,Living=0,Births=0,Studies=0,Heads=0;
    int64 Made=0,Asks=0,Gifts=0,Refusals=0,TakenIn=0;
    double PersonYears=0,MsPerDay=0;
    int Deaths[int(EDeath::Count)]{};
    int Starve[int(EStarveCase::Count)]{};
    int StarveAge[4]{}; // under 6, 6 to 13, 14 to 44, 45 and over (local years)
    int StarveKin=0;    // a living parent, keeper or partner existed
    int StarveStocked=0; // granary and other pantries held a ration per head outside the household
    int StarveHolding=0; // own pantry held a ration at death: food came after the meal
    TArray<int64> Decisions; // per FFolkRules situation
    TArray<int64> Picked;    // per option, in its own situation
    TArray<int32> StarvePick,StarveRunner; // per option, plus a last slot for none: the responsible adult's receipt
    TArray<int64> Offered,Chosen; // option*Bins+match bin
    TArray<int64> Contested,ContestedChosen,Only; // the same for decisions with at least two options; per option, offers as the only option
    struct FVillage
    {
        double Good=0,Bold=0,PersonYears=0; // founders' mean souls
        int Explored=0; // local day every nearby source had been explored, 0 if not yet
        int Starved=0,Shares=0,Keeps=0,Given=0,Refused=0,TakenIn=0,Left=0,Explores=0,Finds=0;
    };
    TArray<FVillage> Villages;
    TArray<FString> Records;
    int Kept[int(EStarveCase::Count)]{}; // records kept per case
    void Add(const FFolkCohort& O);
    double Lean(int Option,bool OnlyContested=false,double* Rates=nullptr) const; // Rates: bottom-third rate, top-third rate, mean match // choice share in the top match third over the bottom third; -1 when unmeasured
    double Share(int Option) const; // picks over decisions in the option's situation
};
int FolkSituationOf(int Option); // first folk situation that offers the option, -1 if none
// The rules a lab run uses: Souls, or the folder under Content/Seed named by -FolkData=<folder> (a what-if with no rebuild).
const FFolkRules& FolkLabRules();
void FolkLabAttach(FFolkMap& Map,FFolkCohort& C);
void FolkLabAdvance(FFolkMap& Map,int Goal,FFolkCohort& C);
void FolkLabClose(FFolkMap& Map,FFolkCohort& C);
void FolkLabLog(const FString& Label,const FFolkCohort& C);
void FolkLabVillages(const FString& Label,const TArray<const FFolkCohort*>& Runs);
}
#endif
