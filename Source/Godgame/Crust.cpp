#include "CelestialTerrain.h"
#include "Genesis.h"
#include "ProceduralMeshComponent.h"

namespace Celestial
{
using Strata::W;
using Strata::D;
using Strata::H;
using Strata::FSection;
constexpr double Size=Strata::Rules.CellM;
constexpr int Ring=(W+1)*(D+1);
static int Vertex(int I,int J,int K){return I+(W+1)*J+Ring*K;}
static FVector Base(int I,int J,int K){return FVector(I-W*.5,J-D*.5,-K)*Size;}

double FVisit::Mask(FVector P) const
{
    const FVector Delta=P-Anchor;
    if(Delta.SizeSquared()>FMath::Square((W+H)*Size))return 0;
    const auto V=Frame.UnrotateVector(Delta);
    const double Edge=FMath::Min(W*.5-FMath::Abs(V.X/Size),D*.5-FMath::Abs(V.Y/Size));
    return FMath::SmoothStep(.45,1.4,Edge);
}

double FVisit::HeightAt(double X,double Y) const
{
    if(Roof.IsEmpty())return 0.;
    const double U=FMath::Clamp(X/Size+W*.5,0.,double(W)),V=FMath::Clamp(Y/Size+D*.5,0.,double(D));
    const int I=FMath::Min(W-1,FMath::FloorToInt(U)),J=FMath::Min(D-1,FMath::FloorToInt(V));
    const int A=Vertex(I,J,0);
    return FMath::BiLerp(Roof[A],Roof[A+1],Roof[A+W+1],Roof[A+W+2],U-I,V-J);
}

void FVisit::Rebuild(AGenesis& P)
{
    const auto& Grid=P.Mines.Section;
    const auto& Body=Grid.Site->Body;
    const auto TraceTint=FLinearColor::MakeFromHSV8(uint8(Grid.Hue*255./360.),174,252);
    const auto OreTint=FLinearColor::MakeFromHSV8(uint8((Body.Seed>>3)&255),202,250);
    if(!Rock()&&!Roof.Num()){
        Roof.SetNumUninitialized(Ring);
        for(int J=0;J<=D;J++)for(int I=0;I<=W;I++){
            const FVector Dir=(Anchor+Frame.RotateVector(Base(I,J,0))).GetSafeNormal();
            auto S=P.Sample(Dir);
            Roof[Vertex(I,J,0)]=(Dir*(P.Radius()+S.SurfaceHeight()+S.CutM)-Anchor)|Normal;
        }
    }
    auto Solid=[&](int I,int J,int K){
        if(I<0||J<0||K<0||I>=W||J>=D||K>=H)return !Rock()&&K>=0;
        return !Grid.Cells[FSection::At(I,J,K)].Open;
    };
    // Shared nodes move towards neighbouring sign changes. Every exposed face
    // retains its source cell for picking, including overhangs and cave ceilings.
    TArray<FVector> Nodes;
    Nodes.SetNumUninitialized(Ring*(H+1));
    for(int K=0;K<=H;K++)for(int J=0;J<=D;J++)for(int I=0;I<=W;I++){
        FVector Offset=FVector::ZeroVector;
        int Changes=0;
        for(int U=-1;U<=0;U++)for(int V=-1;V<=0;V++){
            if(Solid(I-1,J+U,K+V)!=Solid(I,J+U,K+V)){Offset+=FVector(0,U+.5,-V-.5);++Changes;}
            if(Solid(I+U,J-1,K+V)!=Solid(I+U,J,K+V)){Offset+=FVector(U+.5,0,-V-.5);++Changes;}
            if(Solid(I+U,J+V,K-1)!=Solid(I+U,J+V,K)){Offset+=FVector(U+.5,V+.5,0);++Changes;}
        }
        const int At=Vertex(I,J,K);
        FRandomStream Stream(int32(Grid.Site->SiteSeed^uint32(At)*3571u));
        auto Point=Base(I,J,K);
        if(Changes&&(Rock()||(I>0&&J>0&&I<W&&J<D))){
            Point+=Offset*(Rules.SkinSmoothing*Size/Changes)+Stream.VRand()*Rules.CornerNoiseM;
        }
        if(!Rock())Point.Z+=HeightAt(Point.X,Point.Y)+.044;
        Nodes[At]=Point;
    }

    TArray<FVector> Positions,Normals;
    TArray<FVector2D> UV;
    TArray<FColor> Colors;
    TArray<int32> Indices;
    Faces.Reset();
    const FIntVector Directions[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    for(int K=0;K<H;K++)for(int J=0;J<D;J++)for(int I=0;I<W;I++){
        const int N=FSection::At(I,J,K);
        const auto& C=Grid.Cells[N];
        if(C.Open)continue;
        const float Ore=float(C.Mix.Ore)/C.Mix.Total(),Rare=float(C.Mix.Rare)/C.Mix.Total();
        for(int Side=0;Side<6;Side++){
            const auto Step=Directions[Side];
            const int X=I+Step.X,Y=J+Step.Y,Z=K+Step.Z;
            if(Solid(X,Y,Z))continue;
            int A=Vertex(FMath::Max(I,X),FMath::Max(J,Y),FMath::Max(K,Z));
            const int U=Side<2?W+1:1,V=Side<4?Ring:W+1;
            const auto& P0=Nodes[A];const auto& P1=Nodes[A+U];
            const auto& P2=Nodes[A+U+V];const auto& P3=Nodes[A+V];
            const auto Out=FVector(Step.X,Step.Y,-Step.Z);
            FRandomStream Tint(int32(C.Grain^uint32(Side)*89113u));
            const float Layer=.5f+.5f*FMath::Sin(.33f*I+J*.13f+K*.85f+Grid.Hue);
            auto Stone=FMath::Lerp(FLinearColor(.089f,.091f,.16f),FLinearColor(.41f,.24f,.19f),Layer);
            if(Airless)Stone=FMath::Lerp(Stone,FLinearColor(.44f,.46f,.57f),.58f);
            if(!Remote())Stone=FMath::Lerp(Stone,FLinearColor(.24f,.108f,.044f),.64f);
            Stone=FMath::Lerp(Stone,OreTint,FMath::Min(.41f,Ore*.84f));
            Stone=FMath::Lerp(Stone,TraceTint,FMath::Max(0.f,Rare-.026f)*4.8f);
            int Surrounded=0;
            for(const auto& Neighbour:Directions)
                Surrounded+=int(Solid(X+Neighbour.X,Y+Neighbour.Y,Z+Neighbour.Z));
            const float Ambient=Tint.FRandRange(.71f,1.07f)*(1.f-.125f*Surrounded);
            auto Tri=[&](FVector B,FVector E,FVector F,FLinearColor Col,float Glow){
                auto NormalDir=((E-B)^(F-B)).GetSafeNormal();
                if((NormalDir|Out)<0)NormalDir=-NormalDir;
                const float Lit=.28f+.87f*float(FMath::Max(0.,NormalDir|Sun))+
                    .12f*float(FMath::Max(0.,NormalDir|FVector(.23,-.69,.68)));
                const float Power=Glow>0?Glow:Lit*Ambient;
                int Start=Positions.Num();
                Positions.Append({B,E,F});Indices.Append({Start,Start+1,Start+2});
                for(float Value:{.95f,1.08f,1.f}){
                    Normals.Add(NormalDir);UV.Emplace(4.,Power*Value);
                    Colors.Add(Col.ToFColor(false));
                }
                Faces.Add({B,E,F,N});
            };
            const FVector Mid=(P0+P1+P2+P3)*.25+Out*Tint.FRandRange(.01f,.135f);
            Tri(P0,P1,Mid,Stone,0);Tri(P1,P2,Mid,Stone,0);
            Tri(P2,P3,Mid,Stone,0);Tri(P3,P0,Mid,Stone,0);
            // Inclusions stay embedded in the face and vanish with its mass.
            if(Ore>.09f||Rare>.028f){
                const auto Gem=Rare>.029f&&Tint.FRand()>.27f?TraceTint:OreTint;
                const float Span=FMath::Clamp(Ore*.39f+Rare*1.9f,.06f,.245f);
                const auto A1=(P1-P0)*.5,A2=(P3-P0)*.5;
                const auto Drift=A1*Tint.FRandRange(-.48f,.48f)+A2*Tint.FRandRange(-.48f,.48f);
                const auto Centre=Mid+Drift-Out*.045;
                const auto Major=(A1+A2*Tint.FRandRange(-.9f,.9f))*Span*Tint.FRandRange(.72f,1.54f);
                const auto Minor=A2*Span*Tint.FRandRange(.36f,.92f);
                const auto Tip=Centre+Out*(.08+Span*.57)+Major*.45;
                const auto B=Centre-Major,E=Centre+Minor,F=Centre+Major,G=Centre-Minor;
                Tri(B,E,Tip,Gem,1.42f);Tri(E,F,Tip,Gem,.38f);
                Tri(F,G,Tip,Gem,.84f);Tri(G,B,Tip,Gem,2.1f);
            }
        }
    }
    auto* Mesh=P.Crust.Get();
    Mesh->ClearAllMeshSections();
    if(!Positions.IsEmpty())Mesh->CreateMeshSection(0,Positions,Indices,Normals,UV,Colors,{},false);
}

FContact FVisit::Cast(FVector Start,FVector Direction,double MaxM) const
{
    FContact Hit{MaxM};
    for(const auto& T:Faces){
        const FVector E=T.B-T.A,F=T.C-T.A,Q=Direction^F;
        const double Den=E|Q;
        if(FMath::Abs(Den)<1.e-10)continue;
        const auto V=Start-T.A;
        const double U=(V|Q)/Den;
        if(U<-.000001||U>1.000001)continue;
        const auto R=V^E;
        const double B=(Direction|R)/Den;
        if(B<-.000001||B+U>1.000001)continue;
        const double Along=(F|R)/Den;
        if(Along>.0001&&Along<Hit.Distance)Hit={Along,T.Cell};
    }
    return Hit;
}

bool FVisit::Passable(const AGenesis& P,FVector Point) const
{
    if(Rock())return true;
    if(FMath::Abs(Point.X)<=W*.5*Size&&FMath::Abs(Point.Y)<=D*.5*Size)
        return Point.Z>=HeightAt(Point.X,Point.Y)-H*Size+Rules.ClearanceM;
    const auto Position=Anchor+Frame.RotateVector(Point);
    return Position.Size()>=P.Radius()+P.Sample(Position.GetSafeNormal()).SurfaceHeight()+Rules.ClearanceM;
}

bool FVisit::Move(const AGenesis& P,FVector Delta)
{
    const double Length=Delta.Size();
    if(Length<1.e-8)return false;
    const FVector Dir=Delta/Length;
    const auto Hit=Cast(Eye,Dir,Length+Rules.ClearanceM);
    const double Allowed=Hit.Cell<0?Length:FMath::Max(0.,Hit.Distance-Rules.ClearanceM);
    if(Allowed<1.e-6||!Passable(P,Eye+Allowed*Dir))return false;
    Eye+=Allowed*Dir;
    return true;
}
}
