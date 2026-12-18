#include "Genesis.h"

namespace Primordial
{
void FExchange::Balance(double Air,double Water,double Temp,double LightDiet,double Grazing,double Predation)
{
    const auto& R=BreathRules;
    auto& G=Gas;
    const double Producers=LightDiet+Grazing*G.Nutrients;
    const double Consumers=Grazing+Predation;
    const double Rust=FMath::Min(G.Rock,R.Weathering*G.Rock*G.Oxygen/R.OxygenDemand);
    const double Burn=R.Oxidation*G.Methane*G.Oxygen;
    const double Made=FMath::Min(G.Carbon,R.OxygenYield*Producers*Water);
    const double Used=FMath::Min(G.Oxygen,R.BreathDraw*Consumers*Supply);
    Oxidized+=Rust;
    G.Rock-=Rust;
    G.Oxygen=FMath::Clamp(G.Oxygen+Made-Used-Rust-Burn,0.,R.MaxOxygen);
    G.Methane=FMath::Clamp(G.Methane+R.Release*G.Rock-Burn,0.,R.MaxMethane);
    G.Carbon=FMath::Clamp(G.Carbon+R.Outgas*G.Rock+Used+Burn-Made-R.Burial*G.Carbon,0.,R.MaxCarbon);
    G.Nutrients=FMath::Clamp(G.Nutrients+(R.NutrientGain*G.Rock+R.Recycle*Consumers)*(1.-G.Nutrients)
        -R.BloomCost*Producers*G.Nutrients,0.,1.);
    // Heat anomaly relative to the composition already represented in the climate model.
    Heat=R.CarbonHeatC*(G.Carbon-Skies[0].Initial.Carbon)+R.MethaneHeatC*(G.Methane-Skies[0].Initial.Methane);
    Supply=FMath::Clamp(R.BaseSupply+Air*G.Oxygen/R.OxygenDemand/
        (1.+R.WarmLossPerC*FMath::Max(0.,Temp+Heat)),R.BaseSupply,R.FullSupply);
    Light=(1.+R.LightCarbon*G.Carbon)/(1.+R.Haze*G.Methane);
    Algae=R.GreenFeed*G.Nutrients*Light*Supply;
    Swimmers=R.ReefFeed*G.Nutrients+R.RockFood*G.Rock;
}

const FSlide& FBreath::Specimen(int Habitat,int Index) const
{
    return Kin[Habitat].IsValidIndex(Index-1)?Kin[Habitat][Index-1]:Worlds[Habitat].Native;
}
void FBreath::Seek(double Time)
{
    Seconds=FMath::Clamp(Time,0.,BreathRules.DurationSeconds);
    const int Target=FMath::FloorToInt(Seconds/BreathRules.DurationSeconds*BreathRules.Samples+1.e-8);
    if(Target<Epoch||Worlds[0].Native.Colony.IsEmpty()){
        Epoch=0;
        FWorldLife Founder;
        Founder.Found(Climate,Seed);
        for(int I=0;I<UE_ARRAY_COUNT(Skies);I++){
            Kin[I].Reset();
            Worlds[I]=Founder;
            Worlds[I].Native.Exchange.Gas=Skies[I].Initial;
            Oxygen[I].Reset();
            Oxygen[I].Add(Skies[I].Initial.Oxygen);
        }
    }
    while(Epoch<Target){
        for(int I=0;I<UE_ARRAY_COUNT(Skies);I++){
            auto& Pool=Kin[I];
            const auto& Parent=Worlds[I].Native;
            if(Pool.IsEmpty()&&!Parent.Animal.Clock&&Parent.Surplus>=Coast.Threshold){
                // Split at the actual transition. Sample siblings from the same microbial ledger.
                for(int J=1;J<FBodyRules::Branches;J++){
                    auto& Line=Pool.Add_GetRef(Parent);
                    Line.Focus=(Parent.Focus+J)%Parent.Colony.Num();
                    Line.Random.Initialize(int32(HashCombineFast(uint32(Seed),uint32(J))));
                    Line.ContinueLine();
                    // A new niche reallocates part of the flexible feeding budget.
                    auto& Larva=Line.Animal;
                    const int NicheIndex=Larva.Variation.RandRange(0,2);
                    const double Share=Larva.Variation.FRand()*BodyRules.Specialization;
                    const FVector Flexible=Larva.Affinity-FVector(Rules.MinimumShare);
                    Larva.Affinity-=Flexible*Share;
                    Larva.Affinity[NicheIndex]+=(Flexible.X+Flexible.Y+Flexible.Z)*Share;
                    Line.Plankton.Empty();
                }
            }
            Worlds[I].Evolve(Climate,Seed);
            // Each parallel shoal competes for a fixed share of the reference food web.
            // Normalize foraging success before movement so execution order cannot favor a sibling.
            double Total=0;
            for(auto& Line:Pool){
                const auto& Body=Line.Animal;
                Line.FoodShare=1.+BodyRules.Crowding*(Body.Energy+Body.Sight()+Body.SwimSpeed()/Coast.Swim);
                Total+=Line.FoodShare;
            }
            for(auto& Line:Pool){
                Line.FoodShare*=Pool.Num()/Total;
                Line.Exchange=Parent.Exchange;
                Line.Niche=Parent.Niche;
                Line.Live(Line.Animal.Clock+1);
            }
            Oxygen[I].Add(Worlds[I].Native.Exchange.Gas.Oxygen);
        }
        ++Epoch;
    }
}
void FBreath::Report() const
{
    for(int I=0;I<UE_ARRAY_COUNT(Skies);I++){
        const auto& S=Worlds[I].Native;
        const auto& G=S.Exchange.Gas;
        TSet<uint32> Shapes;
        TSet<uint32> Plans;
        for(int J=0;J<FBodyRules::Branches;J++){
            const auto& Creature=Specimen(I,J).Animal;
            if(!Creature.Mask)continue;
            Shapes.Add(Creature.Body->Signature());
            Plans.Add(Creature.Mask);
        }
        UE_LOG(LogTemp,Display,TEXT("Cambrian %s Myr=%d shapes=%d abilitySets=%d"),Skies[I].Name,Epoch,Shapes.Num(),Plans.Num());
        const auto& A=S.Animal;
        UE_LOG(LogTemp,Display,TEXT("Breath %s seed=%d Myr=%d O2=%.5f CO2=%.5f CH4=%.5f N2=%.5f rock=%.4f nutrients=%.4f size=%.4f diet=%s form=%s nodes=%d mask=%u meals=%d ashore=%d"),
            Skies[I].Name,Seed,Epoch,G.Oxygen,G.Carbon,G.Methane,G.Nitrogen(),G.Rock,G.Nutrients,
            A.Size,S.Diet(),A.Form(),A.History.Num(),A.Mask,A.Meals,A.FirstGrazing);
    }
}
}
