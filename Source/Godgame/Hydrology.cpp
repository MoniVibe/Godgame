#include "PlanetLab.h"

// Priority flood from all coastlines. The first spill rim reaching a pit
// is the lowest one. DrainageOrder puts receivers before their catchments.
// A FIFO inside each depression keeps all its cells contiguous for storage.
void FPlanetLab::Route(FBranch& B)
{
    auto& Bed=B.Surface;
    DrainageOrder.Reset();Basins.Reset();Frontier.Reset();
    const auto Lower=[&](int A,int C){
        return Bed[A].H==Bed[C].H?A<C:Bed[A].H<Bed[C].H;
    };
    constexpr int Unvisited=-2;
    for(int I=0;I<Bed.Num();I++){
        auto& S=Bed[I];
        S.Downstream=-1;
        if(S.H<=B.Sea)continue;
        S.Downstream=Unvisited;
        for(int J:Grid[I].Neighbors)if(J>=0&&Bed[J].H<=B.Sea){
            S.Downstream=J;
            Frontier.HeapPush(I,Lower);
            break;
        }
    }
    while(!Frontier.IsEmpty()){
        int Outlet;
        Frontier.HeapPop(Outlet,Lower,EAllowShrinking::No);
        DrainageOrder.Add(Outlet);
        const double Spill=Bed[Outlet].H;
        for(int J:Grid[Outlet].Neighbors){
            if(J<0||Bed[J].Downstream!=Unvisited)continue;
            Bed[J].Downstream=Outlet;
            if(Bed[J].H>=Spill){
                Frontier.HeapPush(J,Lower);
                continue;
            }
            const int First=DrainageOrder.Add(J);
            for(int Pos=First;Pos<DrainageOrder.Num();Pos++){
                const int Pit=DrainageOrder[Pos];
                for(int K:Grid[Pit].Neighbors){
                    if(K<0||Bed[K].Downstream!=Unvisited)continue;
                    Bed[K].Downstream=Pit;
                    if(Bed[K].H<Spill)DrainageOrder.Add(K);
                    else Frontier.HeapPush(K,Lower);
                }
            }
            Basins.Add({First,DrainageOrder.Num(),Outlet});
        }
    }
}

void FPlanetLab::Drain(FBranch& B,const AGenesis& P)
{
    auto& Bed=B.Surface;
    const double Dt=P.EpochMyr;
    const double Survival=FMath::Exp(-P.LakeLossPerMyr*Dt);
    const double Fertility=FMath::Exp(-Dt/FMath::Max(.01,P.DeltaDecayMyr));
    const double Lowland=FMath::Max(1.,LowlandMetres);
    double OldWater=0,RainArea=0;
    for(int I=0;I<Grid.Num();I++){
        auto& S=Bed[I];
        OldWater+=Grid[I].Area*S.LakeM;
        if(S.H>B.Sea)RainArea+=S.Rainfall*Grid[I].Area;
        S.River=0;
        S.Delta*=Fertility;
        S.Downstream=-1;
    }
    // The sea and evaporated lake water fund runoff. All unused water and
    // ocean discharge return to the common inventory in Rebalance.
    const double Target=P.RunoffMetresPerMyr*Dt;
    const double Budget=FMath::Max(0.,Water-Survival*OldWater);
    const double RainDepth=RainArea>0?FMath::Min(Target,Budget/RainArea):0.;
    if(RainDepth<=0&&OldWater<=0){
        for(auto& S:Bed)S.Moisture=S.Rainfall;
        return;
    }

    Route(B);
    // Reuse the epoch scratch buffers. Moisture now stores runoff as
    // metres times steradians. Flux stores sediment in the same units.
    for(int I=0;I<Grid.Num();I++){
        auto& S=Bed[I];
        Moisture[I]=(RainDepth*S.Rainfall+S.LakeM*Survival)*Grid[I].Area;
        Flux[I]=0;
        S.LakeM=0;
    }
    const double Bankfull=Target*P.BankfullAreaKm2/FMath::Square(P.RadiusKm);
    int Lake=Basins.Num()-1;
    for(int Pos=DrainageOrder.Num()-1;Pos>=0;){
        if(Lake>=0&&Pos+1==Basins[Lake].End){
            const auto& Range=Basins[Lake--];
            double Inflow=0;
            for(int K=Range.First;K<Range.End;K++){
                const int I=DrainageOrder[K];
                Bed[I].H+=Flux[I]/Grid[I].Area;
                Inflow+=Moisture[I];
            }
            // Solve the horizontal waterline by successively excluding
            // uncovered banks. Only overflow can feed the outlet channel.
            double Level=Bed[Range.Outlet].H;
            for(int Pass=0;Pass<=Range.End-Range.First;Pass++){
                double Held=0,Wetted=0;
                for(int K=Range.First;K<Range.End;K++){
                    const int I=DrainageOrder[K];
                    const double Depth=Level-Bed[I].H;
                    if(Depth>0){Held+=Depth*Grid[I].Area;Wetted+=Grid[I].Area;}
                }
                if(Held<=Inflow||Wetted==0){
                    Moisture[Range.Outlet]+=Inflow-Held;
                    break;
                }
                const double Lower=Level-(Held-Inflow)/Wetted;
                if(Level-Lower<1.e-9)break;
                Level=Lower;
            }
            for(int K=Range.First;K<Range.End;K++){
                auto& S=Bed[DrainageOrder[K]];
                S.LakeM=FMath::Max(0.,Level-S.H);
            }
            Pos=Range.First-1;
            continue;
        }

        const int I=DrainageOrder[Pos--];
        auto& S=Bed[I];
        const int J=S.Downstream;
        auto& Next=Bed[J];
        // A shoal may emerge partway through this pass. The receiver
        // remains an ocean sink until the next topology update.
        const bool Mouth=Next.Downstream<0;
        S.River=Bankfull>0?FMath::Clamp(Moisture[I]/Bankfull,0.,1.):0.;
        Moisture[J]+=Moisture[I];
        const double Drop=FMath::Max(0.,S.H-FMath::Max(B.Sea,Next.H));
        const double Cut=Drop*FMath::Min(.35,Dt*P.FluvialCutPerMyr*S.River);
        S.H-=Cut;S.IncisionM+=Cut;
        const double Load=Flux[I]+Cut*Grid[I].Area;
        if(Mouth){
            // Deposition straddles the shoreline. Silt both fertilises
            // the head of the delta and builds a shoal seaward.
            const double Deposit=Load*FMath::Clamp(S.H-B.Sea,0.,Lowland)/(2.*Lowland);
            S.H+=Deposit/Grid[I].Area;
            Next.H+=(Load-Deposit)/Grid[J].Area;
            const double Supply=FMath::Clamp(Load/(Grid[I].Area*Lowland),0.,1.);
            const double Coastal=1.-FMath::SmoothStep(0.,Lowland,S.H-B.Sea);
            S.Delta=FMath::Min(1.,S.Delta+Coastal*FMath::Sqrt(Supply*S.River));
            Next.Delta=FMath::Max(Next.Delta,S.Delta);
        }else Flux[J]+=Load;
    }
    for(int I=0;I<Grid.Num();I++){
        auto& S=Bed[I];
        const double Fresh=S.LakeM>0?1.:FMath::Max(S.River,S.Delta);
        S.Moisture=FMath::Clamp(FMath::Lerp(double(Grid[I].Start.Rain),S.Rainfall,SeaWeight)+Fresh,0.,1.);
    }
}
