#include "PlanetLab.h"

void FPlanetLab::Rainfall(FBranch& B,const AGenesis& P)
{
    const int32 World=P.ActiveWorld;
    const FWorldState* Sky=P.States.IsValidIndex(World)?&P.States[World]:nullptr;
    const double Supply=Sky?Sky->Humidity*Sky->AirColumn:1.;
    if(Water<=0.||Supply<=0.){
        for(auto& S:B.Surface){S.Rainfall=0.;S.Shadow=0.;}
        return;
    }

    // Select the nearest incoming edge in the local tangent plane. Welding
    // makes a face boundary an ordinary edge. Both histories share this map.
    const bool Retrograde=Sky&&P.SolarWorlds[World].SpinHours<0.;
    const double Heading=P.PrevailingWindDeg+(Retrograde?180.:0.);
    if(Upwind.Num()!=Grid.Num()||CachedWindDeg!=Heading){
        CachedWindDeg=Heading;
        Upwind.SetNumUninitialized(Grid.Num());
        double NorthWeight,EastWeight;
        FMath::SinCos(&NorthWeight,&EastWeight,FMath::DegreesToRadians(Heading));
        for(int32 I=0;I<Grid.Num();++I){
            const auto& Node=Grid[I];
            const FVector East=(FVector::UpVector^Node.D).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
            const FVector From=-East*EastWeight-(Node.D^East)*NorthWeight;
            double Best=-2.;
            Upwind[I]=I;
            for(int32 J:Node.Neighbors)if(J>=0){
                const double Alignment=From|(Grid[J].D-Node.D).GetSafeNormal();
                if(Alignment>Best){Best=Alignment;Upwind[I]=J;}
            }
        }
    }

    // Each epoch estimates the prevailing climate from the current relief.
    // Rates are relative, not additional water stores. Runoff and storage
    // are accounted for by the branch's drainage and sea-level solve.
    const double Retention=FMath::Clamp(P.MoistureRetentionPerCell,0.,1.);
    const double LiftScale=FMath::Max(1.,P.RainLiftMetres);
    const int32 Fetch=FMath::Clamp(P.RainFetchCells,1,32);
    const double FrontWidth=FMath::Clamp(P.FrontRadiusKm/P.RadiusKm,.002,.6);
    auto Evaporation=[&](int32 Index,double Height){
        const auto& Node=Grid[Index];
        if(!Sky)return 1.-double(Node.Start.Ice);
        const double Temperature=P.LocalTemperature(World,Node.D.Z,Height);
        return FMath::SmoothStep(P.IceRangeC.X,P.IceRangeC.Y,Temperature);
    };
    for(int32 I=0;I<Grid.Num();++I){
        auto& S=B.Surface[I];
        const auto& Node=Grid[I];
        const double Height=FMath::Max(0.,S.H+S.LakeM-B.Sea);
        const auto& Prev=B.Surface[Upwind[I]];
        const double Rise=Height-FMath::Max(0.,Prev.H+Prev.LakeM-B.Sea);
        const double Lift=FMath::Clamp(Rise/LiftScale,0.,1.);
        double Vapor=0.,Barrier=0.;
        if(S.H<B.Sea||S.LakeM>0.){
            Vapor=Evaporation(I,Height);
        }else{
            // Look back only as far as the first evaporating basin. A lake
            // downwind of a ridge can restore moisture to its own lee shore.
            double Weight=1.;
            int32 J=I;
            for(int32 Travel=0;Travel<Fetch;++Travel){
                J=Upwind[J];
                if(J==I)break;
                const auto& Source=B.Surface[J];
                const double Level=Source.H+Source.LakeM-B.Sea;
                if(Source.H<B.Sea||Source.LakeM>0.){
                    Vapor=Weight*Evaporation(J,FMath::Max(0.,Level));
                    break;
                }
                Barrier=FMath::Max(Barrier,(Level-Height)*Weight);
                Weight*=Retention;
            }
        }
        S.Shadow=Barrier/(Barrier+LiftScale);
        const double Regional=FMath::Min(Supply,double(Node.Start.Rain));
        const double Moist=FMath::Lerp(Regional,Supply*Vapor,SeaWeight);
        double Condensed=Moist+(Supply-Moist)*Lift*Vapor;
        if(Sky&&Sky->Storm>0.){
            const double DistanceSq=(Node.D-Sky->Front).SizeSquared();
            const double Influence=1.-FMath::SmoothStep(0.,FrontWidth*FrontWidth,DistanceSq);
            Condensed=FMath::Lerp(Condensed,Supply,Influence*Sky->Storm);
        }
        S.Rainfall=FMath::Clamp(Condensed*(1.-S.Shadow),0.,1.);
    }
}
