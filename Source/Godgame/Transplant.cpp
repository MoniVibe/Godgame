#include "Transplant.h"
#include "Async/ParallelFor.h"
#include "PlanetLab.h"

namespace Primordial
{
bool FTransplant::Start(const Botany::FForest& Garden,const FPond& Pond,double Depth,bool Scatter)
{
    if(!Garden.Survey||Depth<PondRules.WetDepthM)return false;
    // Start all divisions at precisely the same age. Never advance the source garden.
    auto Source=Pond;
    while(Source.Epoch<BreathRules.Samples&&(!Source.Life.Native.Animal.Has(EPart::Gut)||
            !Source.Life.Native.Animal.Has(EPart::Muscle)||Source.Life.Native.Animal.Maturity()<1.)){
        const int Before=Source.Epoch;
        Source.Advance(Coast.MyrPerEpoch/(PondRules.MyrPerSecond*Source.Rate()),Depth);
        if(Source.Epoch==Before)break;
    }
    Ancestor=Source.Life.Native;
    if(!Ancestor.Animal.Has(EPart::Gut))return false;
    Seed=Source.Seed;
    Atlas=Scatter;
    Plots.SetNum(Atlas?GenomeLaw.Sites:TraceLaw.Sites);
    auto Substrate=[&](int Id){
        const auto& S=Garden.Survey->Grid[Id].Start;
        return S.Habitat().Mineral.Tissue.Minerals()*
            (TraceLaw.Background+TraceLaw.Outcrop*S.Vein+TraceLaw.Substrate*Garden.Ground[Id].Rock);
    };
    TArray<int> Eligible;
    for(int Id:Garden.SoilSites)if(Garden.Survey->Grid[Id].Start.Habitat().Food)Eligible.Add(Id);
    if(Eligible.Num()<Plots.Num())return false;
    if(Atlas){
        // One real soil sample per temperature quantile. Break ties by survey cell.
        Eligible.Sort([&](int A,int B){
            const auto X=Garden.Ground[A].Temperature,Y=Garden.Ground[B].Temperature;
            return X==Y?A<B:X<Y;
        });
    }
    for(int K=0;K<Plots.Num();K++){
        auto& Plot=Plots[K];
        if(Atlas){
            Plot.Index=Eligible[((2*K+1)*Eligible.Num())/(2*Plots.Num())];
            Plot.Columns=GenomeLaw.Width;Plot.Rows=GenomeLaw.Height;
        }else{
            double Best=-DBL_MAX;
            for(int Id:Eligible){
                const auto& S=Garden.Survey->Grid[Id].Start;
                const auto& Habitat=S.Habitat();
                bool Used=false;
                for(int J=0;J<K;J++)Used|=Plots[J].Biome==&Habitat;
                if(Used)continue;
                const auto& Cell=Garden.Now.Cells[Id];
                const FVector Available=Substrate(Id)*Habitat.Food->Tissue.Minerals();
                const double Score=Available[K]+(K==2?TraceLaw.ColdWeight*S.Frost:0.)+
                    TraceLaw.Background*(Cell.Soil+Cell.Water);
                if(Score<=Best)continue;
                Best=Score;Plot.Index=Id;
            }
            if(Plot.Index<0)return false;
        }
        const int Id=Plot.Index;
        const auto& SiteData=Garden.Ground[Id];
        Plot.Biome=&Garden.Survey->Grid[Id].Start.Habitat();Plot.Ground=Substrate(Id);
        Plot.Heat=SiteData.Temperature;Plot.Sun=SiteData.Sun;Plot.Rain=SiteData.Rain;
        Plot.Soil=Garden.Now.Cells[Id].Soil;
        // Rainfall is a proxy for current and suspended material in the water.
        Plot.Current=FMath::Clamp(Plot.Rain,0.,1.);
        Plot.Light=FMath::Clamp(Plot.Sun*(1.-GenomeLaw.WaterShade*Plot.Current),0.,1.);
    }
    Reset();
    return true;
}
int FTransplant::PumpSite() const
{
    // For the reef/cave comparison prefer a founder with functional eyes.
    // Manual transplants can still start with any selected lineage.
    bool Sighted=false;
    int Pick=-1,Most=-1;
    double Best=-1.;
    for(int I=0;I<Plots.Num();I++){
        const auto& P=Plots[I];
        if(P.Focus<0)continue;
        const auto& A=P.Beds[P.Focus].Line.Animal;
        const auto& G=*A.Body;
        const bool Vision=G.Eyes()>0&&A.Sight(1.)>A.Sight(0.);
        if(Sighted&&!Vision)continue;
        if(Vision&&!Sighted){Most=-1;Sighted=true;}
        const double Score=G.Feeler*G.Fringe;
        if(G.Organs.Hearts>Most||(G.Organs.Hearts==Most&&Score>Best)){
            Pick=I;Most=G.Organs.Hearts;Best=Score;
        }
    }
    return Pick;
}
bool FTransplant::Divide()
{
    if(!Atlas||Node>=0||Plots[Site].Focus<0)return false;
    const auto& Source=Plots[Site];
    Ancestor=Source.Beds[Source.Focus].Line;
    const auto* Habitat=Source.Biome;
    const FVector Minerals=Source.Ground;
    const double Temperature=Source.Heat;
    const int Id=Source.Index;
    Plots.Reset();
    for(const auto& Layer:Sediments){
        auto& P=Plots.AddDefaulted_GetRef();
        P.Index=Id;P.Biome=Habitat;P.Ground=Minerals;P.Heat=Temperature;
        P.Light=P.Sun=Layer.Sun;P.Current=Layer.Flow;
        P.Soil=Layer.Surface;P.Rain=1.;P.Layer=&Layer;
    }
    Atlas=Paused=Swap=false;
    Site=0;
    Reset();
    return true;
}
int FBiomePlot::BlindCount() const
{
    int N=0;
    for(const auto& B:Beds)if(B.Family>=0&&!B.Line.Animal.Body->Eyes())++N;
    return N;
}
int FBiomePlot::DiggerCount() const
{
    int N=0;
    for(const auto& B:Beds)if(B.Family>=0&&B.Line.Animal.Body->Scoops)++N;
    return N;
}
void FTransplant::Reset()
{
    Seconds=0;Tick=0;Node=-1;Portraits.Reset();
    for(int K=0;K<Plots.Num();K++){
        auto& Plot=Plots[K];
        Plot.Reset(Ancestor,*Plots[(K+int(Swap))%Plots.Num()].Biome->Food,Atlas?int(HashCombineFast(Seed,Plot.Index)):Seed);
        if(Atlas){
            Plot.Fossils.Reserve(1+Plot.Beds.Num()*(GenomeLaw.Steps/GenomeLaw.ArchiveEvery));
            Plot.Archive(0);
        }
    }
}
void FTransplant::Seek(double Time)
{
    const double End=Atlas?GenomeLaw.DurationS:TraceLaw.DurationS;
    const double At=FMath::Clamp(Time,0.,End);
    const int Goal=FMath::FloorToInt(At*Steps()/End+1.e-8);
    if(Goal<Tick)Reset();
    Seconds=At;
    if(Tick==Goal)return;
    // Each habitat owns its RNG and population. Keep its chronological order,
    // then join all sites before exposing the new clock to the lens.
    ParallelFor(TEXT("Haven habitats"),Plots.Num(),GenomeLaw.BatchSites,[&](int I){
        auto& Plot=Plots[I];
        for(int Step=Tick+1;Step<=Goal;Step++){
            Plot.Step(Step);
            if(Atlas&&Step%GenomeLaw.ArchiveEvery==0)Plot.Archive(Step/GenomeLaw.ArchiveEvery);
        }
    },Plots.Num()<=GenomeLaw.BatchSites?EParallelForFlags::ForceSingleThread:EParallelForFlags::None);
    Tick=Goal;
}
void FBiomePlot::Reset(const FSlide& Ancestor,const Biosphere::Matter::FSubstance& Food,int Seed)
{
    Crop=&Food;
    Leaf=Ground*Food.Tissue.Minerals();
    Spread.Initialize(Seed);
    Fossils.Reset();Beds.Reset();Beds.SetNum(Columns*Rows);
    Harvested=0;
    if(Layer)Stores.Init(Layer->Buried,Beds.Num());
    Focus=Beds.Num()/2;
    Count=Families=Largest=NextFamily=1;
    Leader=Births=Losses=Mutations=Remodelled=0;
    MeanCover=0;
    for(auto& B:Beds){
        B.Cover=FMath::Clamp(Soil*TraceLaw.SoilWeight+Rain*TraceLaw.RootMoisture+Spread.FRand()*TraceLaw.Background,0.,1.);
        MeanCover+=B.Cover/Beds.Num();
    }
    auto& Root=Beds[Focus];
    Root.Family=0;
    Root.Origin=Ancestor.Animal.Affinity;
    Root.Line=Ancestor;
    // The feeding stage never returns to the cellular arena. Keep the real
    // ancestry indices but don't replicate inactive cells and plankton.
    Root.Line.Colony.Empty();
    Root.Line.Plankton.Empty();
}
double FBiomePlot::Success(int Cell) const
{
    const auto& S=Beds[Cell].Line;
    const auto& A=S.Animal;
    const FVector Food=A.Affinity*S.Exchange.Forage;
    const double Match=(Food.X+Food.Y+Food.Z)/(1.+TraceLaw.Specialization);
    const double Feeding=FMath::Min(1.,A.Feeding/BreathRules.FullMeal);
    const double Prey=Food.Z/FMath::Max(UE_DOUBLE_SMALL_NUMBER,Food.X+Food.Y+Food.Z);
    const double Exposure=Current*(1.-A.Guard());
    double Budget=0;
    if(Layer){
        const auto& G=*A.Body;
        const auto& D=SedimentLaw;
        const double Scarcity=1.-Layer->Surface;
        const double Vision=FMath::Min(1.,Light/BodyRules.DimThreshold);
        if(G.Eyes())Budget+=D.EyeGain*Vision-D.VisionCost*(1.+Scarcity);
        if(G.Scoops)Budget+=D.ToolGain*Stores[Cell]*(1.-Layer->Hardness)*G.Claw-D.ToolCost;
        Budget+=D.ContactGain*(1.-Vision)*(G.Feeler*(.5+G.Fringe)-1.)-Scarcity*G.Organs.Upkeep()/Coast.Maintenance;
    }
    const double Advantage=FMath::Exp(Budget+BodyRules.OrganSelection*
        (A.Body->OrganFit(Light,Current)+A.Body->Organs.Fit(Current,Prey,Exposure)));
    return Advantage*A.Energy*(TraceLaw.FoodFloor+Match+Feeding+S.Wetness()*A.Body->Strength(EPart::Foot)*A.Expression(EPart::Foot)
        +A.Guard()*A.Minerals.Z)/(1.+FMath::Abs(A.Body->Coat-A.Cold));
}
void FBiomePlot::Step(int Tick)
{
    const auto& R=TraceLaw;
    const auto& Meal=Crop->Tissue;
    const double Water=FMath::Lerp(Rain,1.,R.RootMoisture);
    const double Capacity=Layer?Layer->Surface:FMath::Min(1.,(Water+Soil*R.SoilWeight)*Sun+Leaf.Size()*R.MineralWeight);
    MeanCover=0;
    for(int Cell=0;Cell<Beds.Num();Cell++){
        auto& B=Beds[Cell];
        if(Layer)Stores[Cell]+=SedimentLaw.Recharge*(Layer->Buried-Stores[Cell]);
        B.Cover+=R.Regrowth*(Capacity-B.Cover);
        if(B.Family>=0){
            auto& S=B.Line;
            auto& A=S.Animal;
            auto& E=S.Exchange;
            S.Flux=Sun;S.Niche.SetClimate(Water,Heat);
            E.Balance(S.Air,Water,Heat,A.Affinity.X,A.Affinity.Y,A.Affinity.Z);
            E.Trace=Leaf*R.LeafTrace;
            const double Grazing=B.Cover*Meal.LeafYield,Prey=B.Cover*Meal.GrazerYield;
            E.Forage=FVector(R.Canopy*Sun, Grazing,Prey)*R.Specialization+FVector(R.FoodFloor);
            // Surface detritus and buried invertebrates are separate, finite inputs.
            double Dug=0;
            if(Layer&&A.Body->Scoops){
                Dug=Stores[Cell]*FMath::Min(1.,SedimentLaw.Extraction*A.Body->Claw*(1.-Layer->Hardness));
                Stores[Cell]-=Dug;
                Harvested+=Dug;
                E.Forage.Z+=Dug*R.Specialization;
            }
            E.Algae*=E.Forage.Y;
            E.Swimmers*=E.Forage.Z*R.HerbivoreTransfer;
            E.Light*=E.Forage.X;
            E.Gas.Rock=FMath::Lerp(E.Gas.Rock,FMath::Min(1.,Leaf.Size()),R.Regrowth);
            const int Meals=A.Meals;
            S.FoodShare=B.Cover;
            S.Live(A.Clock+1,Light);
            A.Energy=FMath::Min(1.,A.Energy+Dug*SedimentLaw.Harvest*(A.Affinity.Y+A.Affinity.Z));
            const double Demand=A.Has(EPart::Jaw)?1./R.HerbivoreTransfer:1.;
            const double Taken=R.Use*Demand*(int(A.Meals>Meals)+int(A.Settled)+A.Affinity.Y);
            B.Cover=FMath::Max(0.,B.Cover-Taken);
        }
        MeanCover+=B.Cover/Beds.Num();
    }
    if(Tick%R.CensusEvery==0)Census();
}
void FBiomePlot::Census()
{
    const auto& R=TraceLaw;
    // Evaluate the whole previous generation before settling any migrants.
    TArray<double,TInlineAllocator<GenomeLaw.Width*GenomeLaw.Height>> Scores,Weights;
    Scores.Reserve(Beds.Num());Weights.Reserve(Beds.Num());
    for(int I=0;I<Beds.Num();I++){
        const double Score=Beds[I].Family>=0?Success(I):0.;
        Scores.Add(Score);
        Weights.Add(FMath::Pow(Score,R.Selection));
    }
    // Stage just the changed patches. Never move or overwrite a potential
    // parent before all draws against this generation have completed.
    TArray<FColonySite,TInlineAllocator<4>> Changed;
    TArray<int,TInlineAllocator<GenomeLaw.Width*GenomeLaw.Height>> Patches;
    for(int I=0;I<Beds.Num();I++){
        const auto& Old=Beds[I];
        const bool Occupied=Old.Family>=0;
        const double Defense=Scores[I];
        const bool Dead=Occupied&&(Old.Line.Animal.Energy<=0.||Spread.FRand()<(R.Loss+R.Scarcity*FMath::Square(1.-Old.Cover))/(1.+Defense));
        if(Occupied&&!Dead&&Spread.FRand()>=R.Encroach)continue;
        double Total=0;
        int Parent=-1;
        const int X=I%Columns,Y=I/Columns;
        for(int J:{X?I-1:-1,X+1<Columns?I+1:-1,Y?I-Columns:-1,Y+1<Rows?I+Columns:-1}){
            if(J<0||Beds[J].Family<0||Beds[J].Line.Animal.Energy<R.BirthEnergy)continue;
            const double Weight=Weights[J];
            Total+=Weight;
            if(Spread.FRand()*Total<Weight)Parent=J;
        }
        bool Birth=Parent>=0&&Spread.FRand()<R.Disperse*Old.Cover;
        if(Birth&&Occupied&&!Dead){
            const double Attack=Weights[Parent];
            Birth=Spread.FRand()*(Attack+Weights[I])<Attack;
        }
        if(Occupied&&!Birth&&!Dead)continue;
        Losses+=Occupied;
        Patches.Add(I);
        if(!Birth){
            Changed.AddDefaulted_GetRef().Cover=Old.Cover;
            continue;
        }
        ++Births;
        auto& Dest=Changed[Changed.Add(Beds[Parent])];
        Dest.Cover=Old.Cover;
        auto& Child=Dest.Line;
        Child.Animal.LostSteps=0; // Acquired injuries stay with the parent.
        Child.BranchSeed=Spread.GetUnsignedInt();
        Child.Random.Initialize(Child.BranchSeed);
        Child.Animal.Variation.Initialize(Child.BranchSeed);
        if(Spread.FRand()<R.MutationChance){
            const FVector Before=Child.Animal.Affinity;
            VaryDiet(Child.Animal.Affinity,Spread);
            if(Child.Animal.Affinity!=Before){
                ++Mutations;
                auto& A=Child.Animal;
                if(FVector::DistSquared(A.Affinity,Dest.Origin)>=FMath::Square(R.SplitDistance)){
                    Dest.Family=NextFamily++;
                    Dest.Origin=A.Affinity;
                }
                // Old organs can vary even when all acquisition slots are full.
                // Never interrupt a developing bud or displace an upcoming one.
                if(A.Maturity()>=1.&&(A.History.Num()>=Coast.Slots||
                    A.Progress+BodyRules.BudSteps*Coast.GrowthRate<Coast.Threshold)){
                    auto Heir=*A.Body;
                    const int Junction=Heir.Vary(A.Variation);
                    Heir.VaryOrgans(A.Mask,A.Variation.GetCurrentSeed());
                    if(Layer){
                        // Independent developmental switches. Neither roll reads local light or food.
                        FRandomStream Loci(HashCombineFast(Child.BranchSeed,0x317A5EDu));
                        if(Loci.FRand()<SedimentLaw.Discovery&&Heir.Pairs(EPart::Eye))Heir.Regressed=!Heir.Regressed;
                        if(Loci.FRand()<SedimentLaw.Discovery&&(A.Has(EPart::Fin)||A.Has(EPart::Foot)))Heir.Scoops=!Heir.Scoops;
                    }
                    Child.Inherit(Heir,Junction,EPart::Count);
                    ++Remodelled;
                }
            }
        }
    }
    for(int I=0;I<Patches.Num();I++)Beds[Patches[I]]=MoveTemp(Changed[I]);
    TMap<int,int> Frequency;
    Largest=Count=0;Leader=-1;
    int First=-1;
    for(int I=0;I<Beds.Num();I++){
        if(Beds[I].Family<0)continue;
        ++Count;
        const int N=++Frequency.FindOrAdd(Beds[I].Family);
        if(N>Largest){Largest=N;Leader=Beds[I].Family;First=I;}
    }
    Families=Frequency.Num();
    if(Focus<0||Beds[Focus].Family<0)Focus=First;
    // Follow a living example of the most common sensory and digging combination.
    // Keep the previous specimen on ties to reduce visual churn.
    if(Layer&&Count){
        auto Group=[](const FColonySite& B){
            const auto& G=*B.Line.Animal.Body;
            return int(G.Eyes()>0)+2*int(G.Scoops);
        };
        int Groups[4]={};
        for(const auto& B:Beds)if(B.Family>=0)++Groups[Group(B)];
        for(int I=0;I<Beds.Num();I++)
            if(Beds[I].Family>=0&&Groups[Group(Beds[I])]>Groups[Group(Beds[Focus])])Focus=I;
    }
}
void FBiomePlot::Archive(int Era)
{
    // Preserve descent even when the parent's patch is later replaced. Siblings
    // stay adjacent within each layer, so links can be followed without crossings.
    TArray<int,TInlineAllocator<GenomeLaw.Width*GenomeLaw.Height>> Order;
    for(int I=0;I<Beds.Num();I++)if(Beds[I].Family>=0)Order.Add(I);
    Order.Sort([&](int A,int B){return Beds[A].Last==Beds[B].Last?A<B:Beds[A].Last<Beds[B].Last;});
    for(int I:Order){
        auto& Bed=Beds[I];
        Bed.Last=Fossils.Add(FFossil{Bed.Last,Era,I,Bed.Line.Animal});
    }
}
int FBiomePlot::FindTip() const
{
    return Focus>=0?Beds[Focus].Last:Fossils.Num()-1;
}
void FTransplant::Browse(FKey Key)
{
    const auto& P=Plots[Site];
    if(Key==EKeys::Enter||Key==EKeys::Escape){
        if(Node>=0)Node=-1;
        else{Node=P.FindTip();Paused=true;}
        return;
    }
    const int X=int(Key==EKeys::Right)-int(Key==EKeys::Left);
    const int Y=int(Key==EKeys::Down)-int(Key==EKeys::Up);
    if(Node<0){
        Site=(Site+X+Y*GenomeLaw.Side+Plots.Num())%Plots.Num();
        return;
    }
    const auto& F=P.Fossils[Node];
    if(X<0&&F.Parent>=0)Node=F.Parent;
    if(X>0){
        for(int I=Node+1;I<P.Fossils.Num();I++)if(P.Fossils[I].Parent==Node){Node=I;break;}
    }
    if(Y&&P.Fossils.IsValidIndex(Node+Y)&&P.Fossils[Node+Y].Era==F.Era)Node+=Y;
}
void FTransplant::Report() const
{
    for(const auto& P:Plots){
        const auto& A=P.Focus>=0?P.Beds[P.Focus].Line.Animal:Ancestor.Animal;
        if(P.Layer){
            UE_LOG(LogTemp,Display,TEXT("DepthSurvey tick=%d layer=%s body=%08X occupied=%d blind=%d scoops=%d dug=%.3f eyes=%d hearts=%d feeler=%.2f"),
                Tick,P.Layer->Name,A.Body->Signature(),P.Count,P.BlindCount(),P.DiggerCount(),P.Harvested,A.Body->Eyes(),A.Body->Organs.Hearts,A.Body->Feeler);
            continue;
        }
        if(Atlas){
            UE_LOG(LogTemp,Display,TEXT("Genome tick=%d site=%d biome=%s mineral=%s crop=%s heat=%.2f light=%.3f flow=%.3f occupied=%d families=%d births=%d losses=%d fossils=%d body=%08X form=%s eyes=%d lens=%.3f pupil=%.3f fins=%d reach=%.3f breadth=%.3f feeler=%.3f fringe=%.3f"),
                Tick,P.Index,P.Biome->Name,P.Biome->Mineral.Name,P.Crop->Name,P.Heat,P.Light,P.Current,P.Count,P.Families,P.Births,P.Losses,P.Fossils.Num(),
                P.Count?A.Body->Signature():0,P.Count?A.Form():TEXT("Extinct"),2*A.Body->Pairs(EPart::Eye),A.Body->Lens,A.Body->Pupil,
                2*A.Body->Pairs(EPart::Fin),A.Body->FinLength,A.Body->FinBreadth,A.Body->Feeler,A.Body->Fringe);
            continue;
        }
        UE_LOG(LogTemp,Display,TEXT("Transplant tick=%d swap=%d site=%d biome=%s soil=%s plant=%s Fe/S/Si=%s temp=%.1f occupied=%d births=%d losses=%d mutations=%d remodels=%d families=%d largest=%d body=%u traits=%u form=%s coat=%.3f pigment=%s"),
            Tick,Swap,P.Index,P.Biome->Name,P.Biome->Mineral.Name,P.Crop->Name,*P.Leaf.ToString(),P.Heat,
            P.Count,P.Births,P.Losses,P.Mutations,P.Remodelled,P.Families,P.Largest,A.Body->Signature(),A.Mask,
            P.Count?A.Form():TEXT("Extinct"),A.Body->Coat,*A.Stores.ToString());
    }
}
}
