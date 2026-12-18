#include "Genesis.h"

namespace Primordial
{
FClimate FClimate::Read(const FWorldState& S)
{
    return {S.Steam>=1.||S.Molten>=1.?0.f:float(S.Humidity),float(S.AirColumn),float(S.MeanC),float(S.Flux)};
}
bool FClimate::Hospitable() const
{
    return Air>=Origin.MinAir&&Water>=Botany::Evolution.MinimumMoisture&&Flux>0;
}
const TCHAR* FWorldLife::Status(FClimate Climate) const
{
    if(!Native.Colony.IsEmpty()){
        if(!Climate.Hospitable()||HostileMyr>0)return TEXT("Dormant");
        return Native.Animal.Mask?Native.Animal.Form():Native.Diet();
    }
    if(Climate.Air<Origin.MinAir)return TEXT("Thin air");
    if(Climate.Water<Botany::Evolution.MinimumMoisture)return TEXT("No liquid water");
    return TEXT("Prebiotic");
}
void FWorldLife::Found(FClimate Climate,int Seed)
{
    Native.Flux=Climate.Flux;
    Native.Air=Climate.Air;
    Native.Niche.SetClimate(Climate.Water,Climate.HeatC);
    Native.Seed(FCell{},Seed);
}
void FWorldLife::Evolve(FClimate Climate,int Seed)
{
    if(!Climate.Hospitable()){
        Opportunity=FMath::Max(0.,Opportunity-Coast.MyrPerEpoch);
        if(!Native.Colony.IsEmpty()){
            HostileMyr+=Coast.MyrPerEpoch;
            if(HostileMyr>=Origin.DormancyMyr){
                Native=FSlide{};
                CellSteps=0;
                Opportunity=0;
            }
        }
        return;
    }
    HostileMyr=0;
    if(Native.Colony.IsEmpty()){
        // Each world has a reproducible opportunity cost. Marginal seas accumulate it slowly.
        Opportunity+=Coast.MyrPerEpoch*FMath::Min(1.,Climate.Water/Origin.FullWater)
            *FMath::Min(1.,Climate.Air/Origin.FullAir)*FMath::Min(1.,Climate.Flux/Origin.FullFlux);
        if(Opportunity<Origin.OpportunityMyr*(1.+FRandomStream(Seed).FRand()))return;
    }
    if(Native.Colony.IsEmpty())Found(Climate,Seed);
    const FVector Diet=Native.Animal.Clock?Native.Animal.Affinity*Native.Animal.Energy:Native.Shares();
    Native.Exchange.Balance(Climate.Air,Climate.Water,Climate.HeatC,Diet.X,Diet.Y,Diet.Z);
    Native.Flux=Climate.Flux;
    Native.Air=Climate.Air;
    Native.Niche.SetClimate(Climate.Water,Climate.HeatC+Native.Exchange.Heat);
    if(!Native.Animal.Clock&&Native.Surplus<Coast.Threshold){
        Native.RefreshFood();
        constexpr int Next=int(Coast.MyrPerEpoch/Rules.MyrPerEpoch);
        static_assert(Next>0&&Next*Rules.MyrPerEpoch==Coast.MyrPerEpoch);
        for(int J=0;J<Next;J++)Native.Step(++CellSteps);
        return;
    }
    if(!Native.Animal.Clock)Native.ContinueLine();
    Native.Live(Native.Animal.Clock+1);
}
void FWorldLife::Rewind(int Count,int Seed)
{
    Past.SetNum(Count,EAllowShrinking::No);
    Native=FSlide{};
    CellSteps=0;
    Opportunity=HostileMyr=0;
    for(const auto& Sample:Past)Evolve(Sample,Seed);
}
}
