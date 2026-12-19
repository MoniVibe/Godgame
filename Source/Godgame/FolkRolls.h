#pragma once
#include "CoreMinimal.h"
#include "Math/RandomStream.h"

namespace Biosphere
{
// Intent and attempt (folk-checks.json): one check for every deed and every turn of the mind.
// Sources: the d20 check of D&D (a die plus a modifier against a difficulty) with the four degrees of success of
// Pathfinder 2e (a margin of 10 or more above the difficulty is a critical success, 10 or more below a critical
// failure; a natural 20 raises the degree by one, a natural 1 lowers it by one). An opposed check rolls both sides
// from one draw: the margin is (die + modifier) - (the other's die + modifier), critical at +-Critical, a success
// from +1, so the margin of A against B has exactly the mirrored distribution of B against A (no natural rule there).
// A modifier is the weighted stat-sheet points a row names ((points - StatMean) / StatPerMod, rounded down, as an
// ability modifier) plus the skill of the deed in hand (0..SkillMost) plus what the roller is doing (while rows).
// Every number and every row is data; the code asks for a use, never for a row by name.
enum class EDegree:uint8 { CritFail,Fail,Success,CritSuccess,Count };
// What the code asks a check for (one row per use; a use with no row keeps the step before this one).
enum class ECheckUse:uint8 { Forage,Gather,Study,Make,Build,Mend,Learn,Teach,Take,Guard,Force,Resist,Fight,Drive,Stand,Persuade,Hold,
    Notice,Judge,WatchNotice,WatchLearn,Count };
// What a degree does, each a factor (1 = as before) or worth points:
// yield: what the deed brings (food, handling, beds, products; under a half, nothing; a lesson is learned at a half or more);
// days: the deed's length; skill: practice gained; harm: the roller's injury chance in the deed today, or with an
// injury row an injury now at 1 or more; hurt: with an injury row, the other party takes an injury at 1 or more;
// drift: the share of a soul push that lands (hold; negative hardens the other way); sway: worth points a persuasion
// adds to the answerer's yes options; error: worth points of a judging error.
struct FCheckDegree { double Yield=1,Days=1,Skill=1,Harm=1,Hurt=0,Drift=1;int Sway=0,Error=0; };
struct FCheckRow
{
    FString Id;
    ECheckUse Use=ECheckUse::Count;
    TArray<TPair<int,double>> Stats; // stat sheet rows (folk-stats.json) and weights
    double Weight=0;                 // sum of the weights
    bool Skill=false;                // the deed's trade skill adds up to SkillMost
    int Dc=10;                       // difficulty when unopposed
    int Against=-1;                  // opposed: the row the other party rolls
    int Injury=-1;                   // folk-bodies.json injury row an injury degree lands with (fights)
    TArray<TPair<int,int>> While;    // act (EFolkAct) and modifier while the roller is doing it
    int LeanPer=0;                   // hold: +1 per this many thousandths the soul already leans against the push
    TArray<int> Options;             // persuade: the answer options its sway lands on; judge: the options judged
    TArray<int> Danger;              // judge: options whose error a critical failure turns upward (a danger read as a chance)
    FCheckDegree Degree[int(EDegree::Count)];
    const FCheckDegree& Of(EDegree D) const{return Degree[int(D)];}
};
struct FCheckResult { EDegree Degree=EDegree::Fail; int Margin=0,Die=0,Other=0; };
struct FFolkChecks
{
    int Die=20,Critical=10,StatMean=10,StatPerMod=2,SkillMost=8;
    bool Natural=true;
    TArray<FCheckRow> Rows;
    int Of[int(ECheckUse::Count)];
    int NoticeDc[256];               // per option: the notice difficulty, -1 always noticed
    int NeedEase=0;                  // notice difficulty lowered by this at full urgency (1000), in proportion below
    uint8 Judged[256]{},Danger[256]{}; // per option: judged (1) and a danger (1)
    uint8 Sways[256]{};              // per option: a persuasion's sway lands on it
    bool Active=false;               // any row: false is the step before this one (the NoRolls control)
    FString Ids;                     // for the save catalogue
    FFolkChecks(){for(int& I:Of)I=-1;for(int& I:NoticeDc)I=-1;}
    const FCheckRow* Find(ECheckUse U) const{return Of[int(U)]>=0?&Rows[Of[int(U)]]:nullptr;}
    // Any unknown id, missing field or bad range fails with "<file>: <row>: <field>: <problem>".
    bool Parse(const FString& Text,TFunctionRef<int(const FString&)> StatOf,TFunctionRef<int(const FString&)> ActOf,
        TFunctionRef<int(const FString&)> OptionOf,TFunctionRef<int(const FString&)> InjuryOf,FString& Error,const TCHAR* File=TEXT("folk-checks.json"));
    // The check, one draw each. Roll: the die plus Mod against Dc. Opposed: Mod against the other's OtherMod.
    FCheckResult Roll(int Mod,int Dc,FRandomStream& Dice) const{return Read(Dice.RandRange(1,Die),Mod,Dc);}
    FCheckResult Read(int Rolled,int Mod,int Dc) const; // a die already rolled, read against one difficulty (one roll, several difficulties)
    FCheckResult Opposed(int Mod,int OtherMod,FRandomStream& Dice) const;
    EDegree DegreeOf(int Die,int Margin) const;        // unopposed, with the natural rule
    EDegree OpposedDegree(int Margin) const;
    // The exact chance of each degree, for the tests.
    void Exact(int Mod,int Dc,double (&Out)[int(EDegree::Count)]) const;
    void ExactOpposed(int Mod,int OtherMod,double (&Out)[int(EDegree::Count)]) const;
    static const TCHAR* UseName(ECheckUse U);
    static const TCHAR* DegreeName(EDegree D);
};
}
