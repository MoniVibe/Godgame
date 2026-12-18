#include "PlanetLab.h"

bool FPlanetLab::BuildGrid(const AGenesis& Planet,int Rows)
{
    if(!NextRow){
        Seed=Planet.Seed;Resolution=FMath::Clamp(Planet.SurveyCells,24,160);
        SeaWeight=Planet.SeaMoistureWeight;
        if(Planet.ActiveWorld>=0)SeaWeight*=Planet.States[Planet.ActiveWorld].Humidity;
        HighlandMetres=Planet.HighlandMetres;
        LowlandMetres=Planet.LowlandMetres;MoistThreshold=Planet.MoistLowlandThreshold;FrostLimit=Planet.LowlandFrostLimit;
        Address.SetNumUninitialized(6*(Resolution+1)*(Resolution+1));
        Grid.Reserve(6*Resolution*Resolution+2);
        Tri.Reserve(36*Resolution*Resolution);
        Seam.Reserve(12*Resolution-4);
    }
    const int N=Resolution,Total=6*(N+1);
    if(NextRow==Total)return true;
    const int End=NextRow+FMath::Clamp(Rows,1,Total-NextRow);
    FRandomStream Forces(Seed);
    FVector A=Forces.VRand(),B=Forces.VRand(),C=Forces.VRand();
    for(;NextRow<End;++NextRow)for(int X=0;X<=N;X++){
        const int F=NextRow/(N+1),Y=NextRow%(N+1);
        FVector D=AGenesis::CubeDirection(F,2.*X/N-1,2.*Y/N-1);
        int I=Grid.Num();
        if(X==0||X==N||Y==0||Y==N){
            FVector Q=D*(N/D.GetAbsMax());
            FIntVector Key3(FMath::RoundToInt(Q.X),FMath::RoundToInt(Q.Y),FMath::RoundToInt(Q.Z));
            I=Seam.FindOrAdd(Key3,I);
        }
        Address[Key(F,X,Y)]=I;
        if(I==Grid.Num()){
            Grid.AddDefaulted();
            auto& V=Grid[I];V.D=D;V.Start=Planet.Sample(D);
            // Alternating relief belts are a surrogate for slow deformation.
            double Phase=9*(D|A)+3*FMath::Sin(6*(D|B));
            double Belt=.5+.5*FMath::Cos(8*(D|C)+2*FMath::Cos(13*(D|A)));
            V.SinUplift=FMath::Sin(Phase)*Belt;
            V.CosUplift=FMath::Cos(Phase)*Belt;
        }
        if(X==0||Y==0)continue;
        int L=Address[Key(F,X-1,Y)],U=Address[Key(F,X,Y-1)],K=Address[Key(F,X-1,Y-1)];
        Tri.Append({K,L,U,U,L,I});
        auto Link=[&](int P,int Q){Grid[P].Link(Q);Grid[Q].Link(P);};
        Link(K,L);Link(K,U);Link(I,U);Link(I,L);
        // Both diagonals provide a continuous choice of drainage and wind
        // on either side of a cube seam, independent of mesh triangulation.
        Link(K,I);Link(L,U);
        double Area4=1./(N*N*FMath::Pow(1+FMath::Square((2.*X-1)/N-1)+FMath::Square((2.*Y-1)/N-1),1.5));
        for(int J:{K,L,I,U})Grid[J].Area+=Area4;
    }
    if(NextRow<Total)return false;
    Seam.Empty();
    double SinMean=0,CosMean=0;
    for(auto& V:Grid){
        Area+=V.Area;Rock+=V.Area*V.Start.Height;Water+=V.Area*FMath::Max(0.,-V.Start.Height);
        SinMean+=V.Area*V.SinUplift;CosMean+=V.Area*V.CosUplift;
    }
    for(auto& V:Grid){V.SinUplift-=SinMean/Area;V.CosUplift-=CosMean/Area;}
    return true;
}
void FPlanetLab::Build(const AGenesis& Planet)
{
    BuildGrid(Planet);
    FRandomStream Hits(Seed^0x6741c2);
    for(int I=0;I<Planet.ImpactCount;I++){
        FVector D=Hits.VRand();
        double Size=FMath::Lerp(Planet.BasinRadiusKm.X,Planet.BasinRadiusKm.Y,FMath::Square(double(Hits.FRand())));
        // Spread events across the era and leave a short recovery window.
        int When=4+int(90.*(I+.5)/Planet.ImpactCount);
        Impacts.Add({D,FMath::Clamp(Size/Planet.RadiusKm,2.5/Resolution,.31),When});
    }
    Flux.SetNumZeroed(Grid.Num());Moisture.SetNumZeroed(Grid.Num());
    Restart();
}
void FPlanetLab::Restart()
{
    Age=0;LastDraw=-1;Time=0;Spin=0;
    FBranch& A=Branch[0];A=FBranch();
    A.Surface.Reserve(Grid.Num());
    for(auto& V:Grid)A.Surface.Add({V.Start.Height,0,V.Start.Rain,V.Start.Rain});
    Survey(A);Branch[1]=A;
}
void FPlanetLab::Strike(FBranch& B,const FImpact& Event,const AGenesis& Planet)
{
    const double R=Event.Radius;
    const double Depth=R*Planet.Radius()*Planet.ExcavationDepthFraction;
    double Removed=0,Weight=0;
    TArray<TPair<int32,double>> Rim;
    for(int I=0;I<Grid.Num();++I){
        auto& V=Grid[I];auto& S=B.Surface[I];
        double D2=(V.D-Event.D).SizeSquared()/(R*R);
        if(D2>=2.56)continue;
        double D=FMath::Sqrt(D2);
        if(D<1){
            double Cut=Depth*FImpact::Cut(D2);
            S.H-=Cut;Removed+=Cut*V.Area;
        }
        // A narrow raised rim and a wider ejecta apron. Neither adds rock.
        double W=FImpact::Rim(D);
        if(W>0){Rim.Emplace(I,W);Weight+=W*V.Area;}
        S.Scar=FMath::Max(S.Scar,FImpact::Scar(D));
    }
    check(Weight>0);
    for(auto& Pair:Rim)B.Surface[Pair.Key].H+=Removed*Pair.Value/Weight;
    ++B.Impacts;
}
void FPlanetLab::Rebalance(FBranch& B)
{
    // Hypsometry on a shared sea. Solve sum(area * positive water depth)
    // against the initial inventory, including the new basins.
    double Stored=0;
    for(int I=0;I<Grid.Num();I++)Stored+=Grid[I].Area*B.Surface[I].LakeM;
    double Available=FMath::Max(0.,Water-Stored);
    if(Available<=0){
        // With all water inland, the lowest bed is still a drainage sink.
        B.Sea=Water>0?B.Surface[0].H:0.;
        for(const auto& S:B.Surface)B.Sea=FMath::Min(B.Sea,S.H);
        return;
    }
    for(int Pass=0;Pass<32;Pass++){
        double Total=0,Ocean=0;
        for(int I=0;I<Grid.Num();I++){
            double Depth=B.Sea-B.Surface[I].H;
            if(Depth>0){Total+=Grid[I].Area*Depth;Ocean+=Grid[I].Area;}
        }
        if(FMath::Abs(Total-Available)<1.e-6){
            // Newly submerged lakes drain into the rising sea. Redistribute
            // their inventory only after the sea-level solve has converged.
            double Returned=0;
            for(int I=0;I<Grid.Num();I++){
                auto& S=B.Surface[I];
                if(S.LakeM<=0||S.H>B.Sea)continue;
                Returned+=S.LakeM*Grid[I].Area;
                S.LakeM=0;
            }
            if(Returned==0)break;
            Available+=Returned;
            continue;
        }
        if(Ocean==0){
            B.Sea=B.Surface[0].H;
            for(auto& S:B.Surface)B.Sea=FMath::Max(B.Sea,S.H);
        }else B.Sea+=(Available-Total)/Ocean;
    }
}
void FPlanetLab::Survey(FBranch& B)
{
    B.Land=B.Wet=B.High=B.Marked=0;
    double W=0,M=0;
    for(int I=0;I<Grid.Num();I++){
        auto& V=Grid[I];auto& S=B.Surface[I];double H=S.H-B.Sea;
        W+=S.LakeM*V.Area;
        if(H>0&&S.LakeM<=0){
            B.Land+=V.Area;
            if(H>HighlandMetres)B.High+=V.Area;
            if(H<LowlandMetres&&Rain(I,S)>MoistThreshold&&V.Start.Frost<FrostLimit)B.Wet+=V.Area;
        }else if(H<0)W-=H*V.Area;
        if(S.Scar>.2)B.Marked+=V.Area;
        M+=V.Area*S.H;
    }
    B.WaterError=(W-Water)/Area;B.RockError=(M-Rock)/Area;
    B.Land*=100/Area;B.Wet*=100/Area;B.High*=100/Area;B.Marked*=100/Area;
}
void FPlanetLab::Step(const AGenesis& P)
{
    if(Age>=Steps)return;
    Age++;
    const double Dt=P.EpochMyr;
    const double Relax=FMath::Exp(-Dt/FMath::Max(1.,P.WeatheringMyr));
    const double Phase=Age*Dt*2.*UE_DOUBLE_PI/P.UpliftCycleMyr;
    const double Uplift=Dt*P.UpliftMetresPerMyr*(P.ActiveWorld<0?1.:P.States[P.ActiveWorld].Activity);
    const double A=Uplift*FMath::Cos(Phase),C=Uplift*FMath::Sin(Phase);
    for(int Side=0;Side<2;Side++){
        FBranch& B=Branch[Side];
        FMemory::Memzero(Flux.GetData(),Flux.Num()*sizeof(double));
        for(int I=0;I<Grid.Num();++I){
            auto& V=Grid[I];auto& S=B.Surface[I];
            double H=S.H-B.Sea;
            int Low=I;
            for(int J:V.Neighbors)if(J>=0){
                if(B.Surface[J].H<B.Surface[Low].H)Low=J;
            }
            // Slow hillslope creep remains separate from channel incision.
            double K=FMath::Clamp(Dt*P.ErosionFractionPerMyr*(H>0?.16:.075),0.,.12);
            double Sediment=(S.H-B.Surface[Low].H)*K*V.Area;
            Flux[I]-=Sediment;Flux[Low]+=Sediment;
        }
        for(int I=0;I<Grid.Num();I++){
            auto& V=Grid[I];auto& S=B.Surface[I];
            S.H+=V.SinUplift*A+V.CosUplift*C+Flux[I]/V.Area;
            S.Scar*=Relax;
        }
        if(Side==1)for(const auto& Event:Impacts)if(Event.Epoch==Age)Strike(B,Event,P);
        Rebalance(B);
        Rainfall(B,P);
        Drain(B,P);
        Rebalance(B);
        Survey(B);
    }
}
void FPlanetLab::Coordinates(FVector D,int& F,double& U,double& V) const
{
    FVector Q=D/D.GetAbsMax();
    if(FMath::Abs(Q.X)>.999999999){F=Q.X>0?0:1;U=Q.Y*Q.X;V=Q.Z;}
    else if(FMath::Abs(Q.Y)>.999999999){F=Q.Y>0?2:3;U=-Q.X*Q.Y;V=Q.Z;}
    else{F=Q.Z>0?4:5;U=Q.X;V=Q.Y*Q.Z;}
    U=(U+1)*Resolution*.5;V=(V+1)*Resolution*.5;
}
void AGenesis::Overlay(FVector D,FSurfaceSample& S) const
{
    if(!Lab||Inspect<0)return;
    int F;double U,V;
    Lab->Coordinates(D,F,U,V);
    int N=Lab->Resolution;
    int X=FMath::Clamp(FMath::FloorToInt(U),0,N-1),Y=FMath::Clamp(FMath::FloorToInt(V),0,N-1);
    const auto& B=Lab->Branch[Inspect];
    double LakeWeight=0,LakeLevel=0;
    for(int J=0;J<2;J++)for(int I=0;I<2;I++){
        double W=(I?U-X:1-U+X)*(J?V-Y:1-V+Y);
        int K=Lab->Address[Lab->Key(F,X+I,Y+J)];
        const auto& L=B.Surface[K];const auto& Base=Lab->Grid[K].Start;
        S.Height+=W*(L.H-Base.Height-B.Sea);
        S.Rain+=W*Lab->MoistureDelta(K,L);
        S.River+=W*L.River;
        S.Delta+=W*L.Delta;
        if(L.LakeM>0){
            LakeWeight+=W;
            LakeLevel+=W*(L.H+L.LakeM-B.Sea);
        }
        S.Scar+=W*L.Scar;
    }
    if(LakeWeight>0&&S.Height>0)
        S.LakeM=FMath::Max(0.,LakeLevel/LakeWeight-S.Height)*FMath::SmoothStep(.15,.65,LakeWeight);
}
