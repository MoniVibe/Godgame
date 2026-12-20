#pragma once
#include "Soul.h"

namespace Biosphere
{
// Animal souls: SoulSketcher souls stored on every individual animal record,
// founded from a kind row and inherited from the parents. Decisions go
// through the shared contract (FSoulPolicy::Evaluate) on options and
// situations authored in Content/Seed/Souls/fauna-souls.json.
enum class EFaunaKind:uint8 { Elk,Wolf,SmallPrey,SmallHunter,Count };
// The mechanic an option runs. Option rows name one with "act".
enum class EFaunaAct:uint8 { Flee,Leave,Guard,Charge,Hide,Bolt,Hunt,Rest,Press,Withdraw,Stay,Disperse,Count };
inline constexpr int FaunaActs=int(EFaunaAct::Count);
struct FFaunaKind
{
    FSoul Centre;
    int FounderSpreadQ=0; // half-width of a founder's uniform spread around the centre, thousandths
    int InheritSpreadQ=0; // half-width of the uniform spread around the parents' mean, thousandths
};
struct FFaunaOffer {EFaunaAct Act;int Worth;};
struct FFaunaSouls
{
    FSoulPolicy Policy;
    FFaunaKind Kinds[int(EFaunaKind::Count)];
    int Option[FaunaActs]; // option index per act
    int Base[FaunaActs];   // authored worth per act, thousandths, from its situation row
    bool Ready=false;
    // The shared SoulSketcher contract, then fauna-souls.json from Content/Seed/<Folder>.
    bool Load(const FString& Folder,FString& Error);
    // fauna-souls.json text over a policy that already holds the contract.
    // Errors name the file, the row and the field.
    bool Parse(const FString& Text,FString& Error);
    static const FFaunaSouls& Shared();
    FSoul Founder(EFaunaKind Kind,FRandomStream& Dice) const;
    FSoul Child(EFaunaKind Kind,const FSoul& Mother,const FSoul& Father,FRandomStream& Dice) const;
    // A founder of a plot's small animals, from a stream keyed by its id.
    static FSoul Settled(bool Hunter,uint32 Id);
    // SoulSketcher picks among the offered acts. Worth is the authored base
    // plus the caller's state modifier, clamped to the contract scale. A held
    // act stays inside the contract's commitment margin.
    EFaunaAct Choose(const FSoul& Soul,TConstArrayView<FFaunaOffer> Offers,EFaunaAct Held=EFaunaAct::Count) const;
    int Worth(EFaunaAct Act,int Modifier) const{return FMath::Clamp(Base[int(Act)]+Modifier,0,Policy.Scale);}
};
// State modifiers on authored worths, thousandths of the contract scale.
struct FFaunaLaw
{
    int HungerQ=600;      // hunt gains this per unit of hunger, rest the same per unit of fullness (neutral wolf hunts past .34 hunger)
    int PackSupportQ=132; // hunt gains this while a hungry packmate is within calling distance
    int WolfWoundQ=400;   // hunt loses this per unit of the hunter's own damage
    int NerveQ=500;       // press gains this per unit of jaw nerve, withdraw per unit of defending power
    int PressHungerQ=600; // press gains this per unit of the hunter's hunger (the scale of HungerQ)
};
inline constexpr FFaunaLaw FaunaLaw{};
// Signed thousandths to a [0,1] disposition, for rules that scale a distance.
inline double Caution(const FSoul& S){return FMath::Max(0.,-S[ESoulAxis::Bold]/1000.);}
// A hunter at a defended quarry presses on or withdraws, near and far (the
// wolf-crowd row). Nerve: its jaw, raised by a packmate's backup; defence: the
// defenders' power; hunger 0..1.
inline EFaunaAct PressOrWithdraw(const FSoul& Soul,double Nerve,double Defence,double Hunger)
{
    const auto& S=FFaunaSouls::Shared();
    const auto& L=FaunaLaw;
    const FFaunaOffer Offers[]={
        {EFaunaAct::Press,S.Worth(EFaunaAct::Press,FMath::RoundToInt(L.NerveQ*Nerve+L.PressHungerQ*Hunger))},
        {EFaunaAct::Withdraw,S.Worth(EFaunaAct::Withdraw,FMath::RoundToInt(L.NerveQ*Defence))}};
    return S.Choose(Soul,Offers);
}
}
