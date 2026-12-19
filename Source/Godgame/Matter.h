#pragma once
#include "CoreMinimal.h"

namespace Biosphere::Matter
{
// A study identifies the property a trade could exploit. Sharing the study
// lets a trade recognise the same use across different habitats.
struct FStudy
{
    const TCHAR *Property,*Trade,*Product;
};
inline constexpr FStudy
    Forge{TEXT("Forgeable"),TEXT("Smith"),TEXT("Hand tools")},
    Magnet{TEXT("Magnetic"),TEXT("Navigator"),TEXT("Compass needles")},
    Wire{TEXT("Conductive"),TEXT("Artificer"),TEXT("Signal wire")},
    Leaf{TEXT("Malleable"),TEXT("Gilder"),TEXT("Metal leaf")},
    Prism{TEXT("Translucent"),TEXT("Optician"),TEXT("Prisms")},
    Resonance{TEXT("Resonant"),TEXT("Runesmith"),TEXT("Tuning stones")},
    Pigment{TEXT("Pigmented"),TEXT("Dyer"),TEXT("Cloth dye")},
    Pickle{TEXT("Preserving"),TEXT("Cook"),TEXT("Cured fish")},
    Crystals{TEXT("Crystalline"),TEXT("Alchemist"),TEXT("Purified salts")},
    Glaze{TEXT("Fusible"),TEXT("Glazier"),TEXT("Coloured glass")},
    Fired{TEXT("Fire hardening"),TEXT("Potter"),TEXT("Storage jars")},
    Brick{TEXT("Mouldable"),TEXT("Builder"),TEXT("Mud bricks")},
    Polish{TEXT("Polishable"),TEXT("Jeweller"),TEXT("Inlays")},
    Structure{TEXT("Load bearing"),TEXT("Builder"),TEXT("Foundations")},
    Joinery{TEXT("Carvable"),TEXT("Carpenter"),TEXT("Cart wheels")},
    Char{TEXT("Carbon rich"),TEXT("Collier"),TEXT("Charcoal")},
    Sweet{TEXT("Fermentable"),TEXT("Brewer"),TEXT("Fruit wine")},
    Pulp{TEXT("Fleshy"),TEXT("Cook"),TEXT("Preserves")},
    Flour{TEXT("Starchy"),TEXT("Miller"),TEXT("Flour")},
    Straw{TEXT("Fibrous"),TEXT("Weaver"),TEXT("Harvest baskets")},
    Scent{TEXT("Aromatic"),TEXT("Perfumer"),TEXT("Essence")},
    Ember{TEXT("Heat storing"),TEXT("Artificer"),TEXT("Hearthstones")},
    Lumen{TEXT("Luminous"),TEXT("Illuminator"),TEXT("Starlight ink")},
    Aura{TEXT("Aether reactive"),TEXT("Enchanter"),TEXT("Mana lenses")},
    Mordant{TEXT("Sulfurous"),TEXT("Alchemist"),TEXT("Mineral washes")};

enum class ESource : uint8 { Mineral, Tree, Plant };
// Normalized bioavailable Fe, S and Si potential in stone. In plants these
// are uptake fractions. Leaf and grazer yields describe food per unit of cover.
struct FComposition
{
    float Iron=0,Sulfur=0,Silica=0,LeafYield=0,GrazerYield=0;
    FVector Minerals() const{return {Iron,Sulfur,Silica};}
    bool Valid(ESource Source) const;
};
struct FSubstance
{
    const TCHAR* Name;
    ESource Source;
    int GramsPerSample;
    int SamplesPerSite; // Full exposed stock. Live plants use the food web instead.
    const FStudy &First,&Second;
    FComposition Tissue{};
    const FStudy* Study(int Samples,int Stage) const
    {
        if(Samples<Stage)return nullptr;
        return Stage==1?&First:Stage==2?&Second:nullptr;
    }
};
inline constexpr FSubstance
    Iron{TEXT("Iron"),ESource::Mineral,250,12,Forge,Magnet,{.94f,.08f,.06f}},
    Quartz{TEXT("Quartz"),ESource::Mineral,100,8,Prism,Resonance,{.03f,.02f,.98f}},
    Sulfur{TEXT("Sulfur"),ESource::Mineral,100,6,Pigment,Mordant,{.04f,.98f,.03f}},
    Salt{TEXT("Salt"),ESource::Mineral,100,8,Pickle,Crystals,{.05f,.25f,.08f}},
    Clay{TEXT("Clay"),ESource::Mineral,500,12,Fired,Brick,{.18f,.04f,.64f}},
    GoldSand{TEXT("Gold sand"),ESource::Mineral,50,4,Leaf,Wire,{.09f,.03f,.42f}},
    Copper{TEXT("Copper"),ESource::Mineral,250,10,Wire,Forge,{.14f,.71f,.08f}},
    Obsidian{TEXT("Obsidian"),ESource::Mineral,150,8,Polish,Glaze,{.18f,.06f,.82f}},
    NickelIron{TEXT("Nickel iron"),ESource::Mineral,250,6,Forge,Aura,{.90f,.18f,.03f}},
    Stone{TEXT("Fieldstone"),ESource::Mineral,500,8,Structure,Polish,{.06f,.04f,.19f}},
    Wood{TEXT("Heartwood"),ESource::Tree,250,6,Joinery,Char},
    SeaBerries{TEXT("Sea berries"),ESource::Plant,50,0,Pulp,Scent,{.33f,.72f,.16f,.68f,.48f}},
    Grain{TEXT("Wild grain"),ESource::Plant,50,0,Flour,Straw,{.39f,.95f,.24f,.12f,.96f}},
    Bramble{TEXT("Brambleberries"),ESource::Plant,50,0,Sweet,Pigment,{.96f,.25f,.12f,.94f,.18f}},
    Cloud{TEXT("Cloudberries"),ESource::Plant,50,0,Pulp,Sweet,{.17f,.24f,.98f,.21f,.68f}},
    Rice{TEXT("Marsh rice"),ESource::Plant,50,0,Flour,Straw,{.64f,.28f,.82f,.96f,.12f}},
    Cinder{TEXT("Cinderfruit"),ESource::Plant,50,0,Ember,Scent,{.42f,.96f,.39f,.32f,.86f}},
    Star{TEXT("Starberries"),ESource::Plant,50,0,Lumen,Aura,{.98f,.54f,.12f,.65f,.72f}};

// The one ordered list of every study and every substance. Stored knowledge
// and stocks index these lists, so append only.
inline constexpr const FStudy* Studies[]={&Forge,&Magnet,&Wire,&Leaf,&Prism,&Resonance,&Pigment,&Pickle,&Crystals,
    &Glaze,&Fired,&Brick,&Polish,&Structure,&Joinery,&Char,&Sweet,&Pulp,&Flour,&Straw,&Scent,&Ember,&Lumen,&Aura,&Mordant};
inline constexpr const FSubstance* Substances[]={&Iron,&Quartz,&Sulfur,&Salt,&Clay,&GoldSand,&Copper,&Obsidian,&NickelIron,
    &Stone,&Wood,&SeaBerries,&Grain,&Bramble,&Cloud,&Rice,&Cinder,&Star};
inline constexpr int StudyCount=UE_ARRAY_COUNT(Studies),SubstanceCount=UE_ARRAY_COUNT(Substances);
constexpr bool SameText(const TCHAR* A,const TCHAR* B){while(*A&&*A==*B){++A;++B;}return *A==*B;}
constexpr int StudyIndex(const FStudy* S){for(int I=0;I<StudyCount;I++)if(Studies[I]==S)return I;return -1;}
constexpr int SubstanceIndex(const FSubstance* S){for(int I=0;I<SubstanceCount;I++)if(Substances[I]==S)return I;return -1;}
// Trades are the distinct FStudy::Trade names, numbered by first appearance.
constexpr int TradeIndex(int Study)
{
    int Trade=0;
    for(int I=0;I<StudyCount;I++){
        int First=I;
        for(int J=0;J<I;J++)if(SameText(Studies[I]->Trade,Studies[J]->Trade)){First=J;break;}
        if(I==Study)return First==I?Trade:TradeIndex(First);
        Trade+=First==I;
    }
    return -1;
}
constexpr int CountTrades(){int N=0;for(int I=0;I<StudyCount;I++)if(TradeIndex(I)+1>N)N=TradeIndex(I)+1;return N;}
inline constexpr int TradeCount=CountTrades();
static_assert(StudyCount<=32&&SubstanceCount<=32&&TradeCount==21);
// The same indices, resolved once at compile time for per-day lookups.
struct FStudyTable
{
    int Trade[StudyCount]{};
    int First[SubstanceCount]{},Second[SubstanceCount]{};
};
inline constexpr FStudyTable StudyTable=[]{
    FStudyTable T;
    for(int I=0;I<StudyCount;I++)T.Trade[I]=TradeIndex(I);
    for(int S=0;S<SubstanceCount;S++){T.First[S]=StudyIndex(&Substances[S]->First);T.Second[S]=StudyIndex(&Substances[S]->Second);}
    return T;
}();
inline constexpr float FoodUnitsPerSample=.25f;
inline constexpr float MinimumExposure=.35f;
bool Validate(const FSubstance& Item,ESource Expected,FString& Error);
}
