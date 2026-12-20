#pragma once
#include "Ecology.h"
#include "Migration.h"
#include "Matter.h"

namespace Biosphere
{
// One unit is a reference meal, irrespective of the mass scale of the eater.
// Energy is posted to the existing reserve. The other yields fill fractional stores.
struct FMealProfile{float Protein,Water,Minerals,Trace;};
struct FDietLaw
{
    FMealProfile Leaves{.22f,.44f,.27f,.22f},Flesh{.53f,.33f,.21f,.24f};
    FMealProfile Demand{.050f,.070f,.045f,.040f}; // per grazing interval
    int Preferred=248,Alternative=40,Flexibility=80,Spread=18; // founder byte centres and half-width
    float Learn=.68f,Forget=.12f; // response per meal and decay per interval
    float BreadthCost=.055f,FlexCost=.025f; // fractional metabolic load
    float Low=.22f,Shortfall=.20f; // reserve threshold and extra upkeep at depletion
    float ExploreBelow=.44f,MinimumYield=.07f; // energetic thresholds
    float Reclaim=.32f,Decay=.23f; // recoverable fraction and turnover per interval
    float MinimumStore=.035f; // fraction needed to reproduce

    FDiet Founder(uint32 Key,bool Hunter)const{
        FDiet G;
        auto Vary=[&](int Centre,uint32 Salt){
            return uint8(FMath::Clamp(Centre+int(FounderBuild(Key^Salt))*(2*Spread+1)/256-Spread,0,255));
        };
        G.Plant=Vary(Hunter?Alternative:Preferred,0xb8192u);
        G.Meat=Vary(Hunter?Preferred:Alternative,0x5a1f3u);
        G.Plastic=Vary(Flexibility,0x951bdu);
        return G;
    }
    FDiet Child(const FDiet& A,const FDiet& B,uint32 Key)const{
        FDiet G;
        G.Plant=MutateBuild((int(A.Plant)+B.Plant)/2,Key^0xb8192u);
        G.Meat=MutateBuild((int(A.Meat)+B.Meat)/2,Key^0x5a1f3u);
        G.Plastic=MutateBuild((int(A.Plastic)+B.Plastic)/2,Key^0x951bdu);
        return G;
    }
    float Efficiency(const FDiet& G,bool Animal)const{
        const float Base=(Animal?G.Meat:G.Plant)/255.f;
        return Base+(1.f-Base)*(Animal?G.MeatPractice:G.PlantPractice)*(G.Plastic/255.f);
    }
    float Weakest(const FDiet& G)const{
        return FMath::Min(FMath::Min(G.Protein,G.Water),FMath::Min(G.Minerals,G.Trace));
    }
    float Load(const FDiet& G)const{
        return 1.f+(FlexCost*G.Plastic+BreadthCost*FMath::Min(G.Plant,G.Meat))/255.f+
            Shortfall*FMath::Max(0.f,1.f-Weakest(G)/Low);
    }
    void Spend(FDiet& G)const{
        G.Protein=FMath::Max(0.f,G.Protein-Demand.Protein);
        G.Water=FMath::Max(0.f,G.Water-Demand.Water);
        G.Minerals=FMath::Max(0.f,G.Minerals-Demand.Minerals);
        G.Trace=FMath::Max(0.f,G.Trace-Demand.Trace);
        G.PlantPractice*=1.f-Forget;G.MeatPractice*=1.f-Forget;
    }
    // Return usable reference meals. Acclimation follows exposure, so the
    // current bite cannot benefit from what it teaches the gut.
    float Eat(FDiet& G,bool Animal,float Meals,const Matter::FComposition* Tissue=nullptr)const{
        if(Meals<=0)return 0;
        const float Used=Meals*Efficiency(G,Animal);
        auto P=Animal?Flesh:Leaves;
        if(Tissue){
            // Resolve local uptake when the actual plant is known.
            P.Minerals*=Tissue->Silica;
            P.Trace*=.5f*(Tissue->Iron+Tissue->Sulfur);
        }
        G.Protein=FMath::Min(1.f,G.Protein+Used*P.Protein);
        G.Water=FMath::Min(1.f,G.Water+Used*P.Water);
        G.Minerals=FMath::Min(1.f,G.Minerals+Used*P.Minerals);
        G.Trace=FMath::Min(1.f,G.Trace+Used*P.Trace);
        float& Practice=Animal?G.MeatPractice:G.PlantPractice;
        Practice+=(1.f-Practice)*FMath::Min(1.f,Learn*Meals);
        (Animal?G.Eaten:G.Browse)+=Meals;
        return Used;
    }
    bool TryFood(const FTrailAnimal& A,bool Animal)const{
        const float Yield=Efficiency(A.Gut,Animal);
        if(Yield<MinimumYield)return false;
        const float Deficit=Animal?A.Gut.Protein:FMath::Min(A.Gut.Water,A.Gut.Minerals);
        if(A.Food>=ExploreBelow&&Deficit>=Low)return false;
        const auto& Souls=FFaunaSouls::Shared();
        const float Need=FMath::Max(1.f-A.Food,FMath::Max(0.f,1.f-Deficit/Low));
        const FFaunaOffer Offers[]={
            {EFaunaAct::Press,Souls.Worth(EFaunaAct::Press,FMath::RoundToInt(FaunaLaw.HungerQ*Need*Yield))},
            {EFaunaAct::Withdraw,Souls.Worth(EFaunaAct::Withdraw,FMath::RoundToInt(FaunaLaw.HungerQ*(1.f-Need)))}};
        return Souls.Choose(A.Soul,Offers)==EFaunaAct::Press;
    }
    bool Valid(const FDiet& G)const{
        for(float V:{G.Protein,G.Water,G.Minerals,G.Trace,G.PlantPractice,G.MeatPractice})
            if(!FMath::IsFinite(V)||V<0||V>1)return false;
        return FMath::IsFinite(G.Browse)&&FMath::IsFinite(G.Eaten)&&G.Browse>=0&&G.Eaten>=0;
    }
};
inline constexpr FDietLaw DietLaw{};
}
