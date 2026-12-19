#pragma once
#include "CoreMinimal.h"

namespace Biosphere
{
struct FFolk;
// Heredity: traits, genes and kinds, loaded from folk-genes.json and folk-kinds.json.
// A person carries two byte copies of every gene (one from each parent); genes express
// traits; a trait is a multiplier on one existing rule. A kind is a row that seeds genes.
// Capacities of the fixed person record (bytes per person), not authored numbers.
// murmur3 finaliser. FRandomStream is an LCG whose raw low bits repeat with short periods (bit 0
// alternates), so gene-stream seeds and the copy-pick bits pass through this first.
inline uint32 FolkMix(uint32 H){H^=H>>16;H*=0x85ebca6bu;H^=H>>13;H*=0xc2b2ae35u;H^=H>>16;return H;}
struct FFolkCaps { static constexpr int Genes=16,Traits=16,Kinds=16,KinBar=2,Lineage=7; }; // Lineage: self, parents, grandparents
// The rule a trait scales, named by the trait row's "scales". Yield, rations, ageing (pace),
// fertility, learning (speed) and finding multiply; tiredness and risk divide (a high trait
// tires less, risks less); making divides the days a product takes and multiplies the skill it gives.
// Esteem multiplies the esteem a person's deeds earn from others (presence); memory multiplies how long a memory's
// feeling lasts for its holder.
enum class EFolkScale:uint8 { Yield,Tiredness,Rations,Risk,Ageing,Fertility,Learning,Making,Finding,Esteem,Memory,Count };
enum class EGeneDominance:uint8 { Blend,High,Low };
enum class EFolkLine:uint8 { Father,Mother };
struct FFolkTrait
{
    FString Id,Label,High,Low; // High, Low: the words for a strong and a weak expression
    EFolkScale Rule=EFolkScale::Yield;
    double Min=1,Max=1; // multiplier at the lowest and highest expression; 1.0 at the centre
    int Weight=0;       // sum of |gene weights| onto this trait, thousandths
    double Factor[256]{}; // multiplier for each stored trait byte (128 is 1.0)
};
struct FFolkGene
{
    FString Id,Label;
    EGeneDominance Dominance=EGeneDominance::Blend;
    int ChanceQ=0,Step=0; // mutation: chance per copy per birth in 1/65536, largest step in byte units
    int Weight[FFolkCaps::Traits]{}; // signed thousandths onto each trait
    // Where its copies are rolled. Shared: the village's one gene stream, in row order (the first rows' order, kept so
    // their history stays the same). Keyed (the default): a stream of its own keyed by its id, so adding a gene row
    // moves no other gene's roll.
    bool Shared=false;
    uint32 Key=0; // FolkMix of the id's CRC
};
struct FFolkKind
{
    FString Id,Label;
    uint8 Mean[FFolkCaps::Genes]{},Spread[FFolkCaps::Genes]{}; // founders' copies: mean +- spread (uniform), byte units
    int Pool=0;        // per-village pool offset per gene, +- byte units
    double Founders=0; // share of founders drawn as this kind
    EFolkLine House=EFolkLine::Father;
    int KinBar=1;      // shared ancestor within this many generations bars courting (1: parent, sibling; 2: grandparent, aunt, cousin)
    FString Plan;      // body plan id in folk-bodies.json, resolved when the rules load
};
struct FFolkHeredity
{
    TArray<FFolkTrait> Traits;
    TArray<FFolkGene> Genes;
    TArray<FFolkKind> Kinds;
    double Chance[FFolkCaps::Kinds][FFolkCaps::Kinds]{}; // conceiving chance multiplier by mother and father kind (same kind 1, unlisted 0)
    uint8 ChildKind[FFolkCaps::Kinds][FFolkCaps::Kinds]{}; // the child's kind
    uint32 Rules[int(EFolkScale::Count)]{};             // bit per trait that scales each rule
    int8 Only[int(EFolkScale::Count)]{};               // the one trait that scales a rule, -1 when none or several
    FString Ids; // gene, trait and kind ids for the save catalogue
    // Parses both files; any unknown id, missing field or bad range fails with "<file>: <row>: <field>: <problem>".
    bool Parse(const FString& GenesText,const FString& KindsText,FString& Error,const TCHAR* GenesFile=TEXT("folk-genes.json"),const TCHAR* KindsFile=TEXT("folk-kinds.json"));
    int Kind(const FString& Id) const;
    int Gene(const FString& Id) const;
    int Expressed(const FFolk& F,int Gene) const; // 0..255 by the gene's dominance
    void Express(FFolk& F) const;                 // stores every trait byte from the genes
    bool Expresses(const FFolk& F) const;         // the stored trait bytes match the genes
    // Founder copies from the kind's spread plus the village pool offset.
    void Seed(FFolk& F,int Kind,const int8 (&Pool)[FFolkCaps::Genes],FRandomStream& Draw) const;
    // A child: one copy from each of the mother's pairs and one from the father's, rare integer mutation,
    // the pair row's kind. Every gene mixes, whatever the kind. Sets genes, kind and traits; not the house.
    void Inherit(const FFolk& Mother,const FFolk& Father,FFolk& Child,FRandomStream& Draw) const;
    int Draw(FRandomStream& Draw) const; // a founder's kind by the founders shares
};
}
