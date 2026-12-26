#include "Genesis.h"
#include "Winter.h"
#include "PackHistory.h"
#include "Misc/ScopeExit.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "DayZero.h"
#include "PlanetLab.h"
#include "FloraArt.h"
#include "TrailTrees.h"
#include "Async/ParallelFor.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "HerdSkin.h"
#include "ShoreSkin.h"

namespace Planet
{
static uint32 Mix(uint32 K)
{
    K^=K>>16;K*=0x7feb352d;K^=K>>15;K*=0x846ca68b;return K^(K>>16);
}
// Value noise on a global 3D lattice avoids UV seams and float precision loss at ground level.
static double Field(FVector P,uint32 Seed)
{
    int32 X=FMath::FloorToInt(P.X),Y=FMath::FloorToInt(P.Y),Z=FMath::FloorToInt(P.Z);
    auto Smooth=[](double T){return T*T*(3-2*T);};
    double A=Smooth(P.X-X),B=Smooth(P.Y-Y),C=Smooth(P.Z-Z);
    constexpr uint32 DX=0xa511e9b3,DY=0x63d83595,DZ=0x9e3779b9;
    auto Row=[&](uint32 K){return FMath::Lerp(double(Mix(K)),double(Mix(K+DX)),A);};
    uint32 K=Seed+X*DX+Y*DY+Z*DZ;
    return FMath::Lerp(FMath::Lerp(Row(K),Row(K+DY),B),FMath::Lerp(Row(K+DZ),Row(K+DY+DZ),B),C)/2147483648.-1;
}
static double Fade(double A,double B,double X)
{
    double S=FMath::Clamp((X-A)/(B-A),0.,1.);
    return S*S*(3-2*S);
}
static FColor Blend(FColor A,FColor B,double T)
{
    auto Channel=[T](double L,double R){return uint8(L+(R-L)*T+.5);};
    return FColor(Channel(A.R,B.R),Channel(A.G,B.G),Channel(A.B,B.B));
}
// One continuous field across tile seams. The habitat owns living forage
// sites. This field clusters only their appearance and the surrounding herbs.
static double MeadowCover(FVector SurfaceM,uint32 Seed)
{
    using namespace FloraArt;
    const double Cluster=Field(SurfaceM/Meadow.PatchM,Seed^0x523a7b11u);
    const double Lobe=Field(SurfaceM/Meadow.PatchDetailM,Seed^0xbd94652du);
    return Fade(-.18,.41,Cluster+.41*Lobe);
}
// Static foliage and edible fruit share the same five branch endpoints.
struct FBramble
{
    FVector Up,Forward;
    double Scale,Patch;
    FBramble(FVector Normal,FVector Ahead,double Height,double Cover)
        :Up(Normal),Forward(Ahead),Scale(.42+.50*Height+.32*Cover),Patch(Cover){}
    FColor Fruit() const
    {
        return Blend(FloraArt::Meadow.Plum,FloraArt::Meadow.Berry,Fade(.05,.92,Patch));
    }
    FVector End(int Sector) const
    {
        const FVector Arm=Forward.RotateAngleAxis(144*Sector,Up);
        return (Arm*.174+Up*(.24+.036*((Sector+1)%3)))*Scale;
    }
};
static FVector Dir(int F,double U,double V)
{
    FVector D;
    switch(F){
        case 0:D={1,U,V};break;case 1:D={-1,-U,V};break;
        case 2:D={-U,1,V};break;case 3:D={U,-1,V};break;
        case 4:D={U,V,1};break;default:D={U,-V,-1};
    }
    return D.GetSafeNormal();
}
struct FChunk
{
    TArray<FVector> V,N;
    TArray<FVector2D> UV,CoatUV,HideUV;
    TArray<FColor> C;
    TArray<int32> Tri;
    void Vertex(FVector P,FVector Normal,FColor Col,double Type=2,double Detail=0)
    {
        V.Add(P);N.Add(Normal);C.Add(Col);UV.Emplace(Type,Detail);
    }
    void Face(int A,int B,int D){Tri.Add(A);Tri.Add(D);Tri.Add(B);}
    // A round limb, shared by decorative trees and growing nursery plants.
    void Limb(FVector From,FVector To,FVector Reference,double Root,double Tip,
        FColor Bark,int Sides,FColor End,double Type=2.,double ExposureA=0.,double ExposureB=0.)
    {
        const FVector Z=(To-From).GetSafeNormal();
        const FVector A=(Z^Reference).GetSafeNormal(),B=Z^A;
        const int First=V.Num();
        for(int I=0;I<Sides;I++){
            const double Phase=2.*UE_DOUBLE_PI*I/Sides;
            const FVector Side=A*FMath::Cos(Phase)+B*FMath::Sin(Phase);
            Vertex(From+Side*Root,Side,Bark,Type,ExposureA);
            Vertex(To+Side*Tip,Side,End,Type,ExposureB);
        }
        for(int I=0;I<Sides;I++){
            const int L=First+2*I,R=First+2*((I+1)%Sides);
            Face(L,R,L+1);Face(R,R+1,L+1);
        }
    }
    // Irregular, closed leaf masses with a shadowed skirt and a bright upper plane.
    void Cloud(FVector Centre,FVector Up,FVector Along,FVector Extent,
        FColor Leaf,FColor Tip,uint32 Shape)
    {
        using namespace FloraArt;
        constexpr int Sides=6;
        const FVector Across=Up^Along;
        const int Bottom=V.Num();
        Vertex(Centre-Up*Extent.Z,-Up,Leaf,CrownUV,.15);
        for(int I=0;I<Sides;I++){
            const double A=2.*UE_DOUBLE_PI*I/Sides;
            const FVector Side=Along*FMath::Cos(A)+Across*FMath::Sin(A);
            const FVector Reach=Along*(FMath::Cos(A)*Extent.X)+Across*(FMath::Sin(A)*Extent.Y);
            const double Variation=Mix(Shape+I)/4294967296.;
            Vertex(Centre+Reach*(.82+.35*Variation)-Up*(Extent.Z*(.42-.33*Variation)),
                (Side-Up*.44).GetSafeNormal(),Leaf,CrownUV,.27+.24*Variation);
            Vertex(Centre+Reach*(.99-.32*Variation)+Up*(Extent.Z*(.31+.42*Variation)),
                (Side+Up*.65).GetSafeNormal(),Tip,CrownUV,.89-.28*Variation);
        }
        const int Top=V.Num();
        Vertex(Centre+Up*Extent.Z+Along*(Extent.X*.12),Up,Tip,CrownUV,.98);
        for(int I=0;I<Sides;I++){
            const int L=Bottom+1+I*2,R=Bottom+1+2*((I+1)%Sides);
            Face(Bottom,R,L);Face(L,R,L+1);Face(R,R+1,L+1);Face(Top,L+1,R+1);
        }
    }
    void Crown(FVector Base,FVector Up,double H,uint32 Shape,bool Gold,const FSurfaceSample& S)
    {
        using namespace FloraArt;
        const FVector East=(Up^FVector(.35,.8,.21)).GetSafeNormal(),North=Up^East;
        auto Variation=[Shape](int I){return Mix(Shape+I)/4294967296.;};
        auto Radial=[&](double Angle){return East*FMath::Cos(Angle)+North*FMath::Sin(Angle);};
        const double Turn=Shape*(2.*UE_DOUBLE_PI/4294967296.);
        const bool Broad=Variation(8)<Wood.BroadleafChance*Fade(.06,.82,S.Rain)*(1.-S.Ice);
        const double Width=H*(Wood.MinWidthFraction+Wood.WidthVariation*Variation(1));
        const FVector Lean=Radial(Turn)*(H*(.032+.064*Variation(9)));
        const FColor Bark=Blend(Wood.Heartwood,Wood.SunlitBark,Variation(3));
        const FColor Leaf=Gold?Blend(Wood.Maple,Wood.Amber,Variation(4)):
            Blend(Blend(Wood.Fir,Wood.Spruce,Variation(6)),S.Habitat().Leaves,Broad?.65:.18);
        const FColor Tip=Blend(Leaf,Gold?Wood.Amber:Wood.NewLeaf,(Broad?.31:.08)+.18*Variation(7));
        const FVector Joint=Base+Up*H*(Broad?.34:.275)+Lean*.17;
        const FVector Leader=Base+Up*H*(Broad?.766:.86)+Lean;
        const double Trunk=H*Wood.TrunkRadiusFraction;
        Limb(Base-Up*Trunk,Joint,East,Trunk,Trunk*.61,Wood.Heartwood,5,Bark);
        Limb(Joint,Leader,East,Trunk*.62,Trunk*.12,Bark,5,Wood.SunlitBark);
        if(Broad){
            for(int J=0;J<Wood.LeafClusters;J++){
                const double T=double(J)/Wood.LeafClusters;
                const FVector Dir=Radial(Turn+GoldenAngle*J);
                const FVector Fork=FMath::Lerp(Joint,Leader,T*.76);
                const FVector End=Fork+Dir*(Width*(.87-.37*T))+Up*H*(.12+.13*Variation(21+J));
                Limb(Fork,End,Up,Trunk*.42,Trunk*.1,Bark,3,Wood.SunlitBark);
                Cloud(End,Up,Dir,FVector(Width*.71,Width*.68,H*(.14+.062*Variation(41+J))),
                    Leaf,Tip,Mix(Shape+J));
            }
            Cloud(Leader+Up*(H*.08),Up,East,{Width*.84,Width*.8,H*.193},Leaf,Tip,Shape);
            return;
        }
        // A folded fan per bough. Offset tips droop past a recessed, jagged
        // edge, revealing the dark underside as the camera moves under it.
        const int Tiers=Wood.FirWhorls+int(Shape&1);
        const int Count=Wood.FirBoughs+int((Shape>>2)&1);
        for(int K=0;K<Tiers;K++){
            const double T=double(K)/(Tiers-1);
            const double R=Width*(1.-.62*T);
            const double Rise=H*(.32-.064*T);
            const FVector Centre=Base+Up*H*(.24+.51*T)+Lean*(.11+.89*T);
            const int Axis=V.Num();
            Vertex(Centre+Up*Rise+Lean*.18,Up,Tip,CrownUV,.66+.34*T);
            Vertex(Centre-Up*(R*.125),-Up,Leaf,CrownUV,.12+.19*T);
            for(int I=0;I<Count;I++){
                const double A=(2.*UE_DOUBLE_PI*I)/Count+Turn+K*GoldenAngle;
                const FVector D=Radial(A),Edge=Radial(A-UE_DOUBLE_PI/Count);
                const double Vary=Variation(71+K*Count+I);
                const double Reach=R*(.73+.59*Vary);
                // A small secondary spray breaks up each conical tier.
                const FVector Fork=Centre+D*(.65*Reach)+Up*(Rise*.19);
                const FVector Twig=Fork+Edge*(.48*Reach)-Up*(R*.24);
                const FVector Spread=(Up^Edge)*(.17*R);
                const int Sprig=V.Num();
                Vertex(Fork+Spread,D,Leaf,CrownUV,.32);
                Vertex(Fork-Spread,Edge,Leaf,CrownUV,.32);
                Vertex(Twig,(Edge+Up*.4).GetSafeNormal(),Tip,CrownUV,.78);
                Face(Sprig,Sprig+1,Sprig+2);
                Vertex(Centre+Edge*(R*.57)+Up*Rise*(.08+.19*Vary),
                    (Edge+Up*.32).GetSafeNormal(),Leaf,CrownUV,.20+.36*T);
                Vertex(Centre+D*(Reach*.75)+Up*(Rise*(.20+.10*Vary)),
                    (D+Up*.69).GetSafeNormal(),Tip,CrownUV,.46+.34*T);
                Vertex(Centre+D*Reach-Up*(R*(.27-.18*Vary)),
                    (D+Up*.32).GetSafeNormal(),Tip,CrownUV,.49+.23*Vary+.25*T);
            }
            for(int I=0;I<Count;I++){
                const int L=Axis+5+I*6,Next=Axis+5+((I+1)%Count)*6;
                Face(Axis,L,L+1);Face(Axis,L+1,Next);
                Face(L,L+2,L+1);Face(L+1,L+2,Next);
                Face(Axis+1,L+2,L);Face(Axis+1,Next,L+2);
            }
        }
    }
    void Boulder(FVector Base,FVector Up,FVector Along,double H,const FSurfaceSample& S,uint32 Salt,double Patch)
    {
        using namespace FloraArt;
        // Keep the footprint within the existing obstacle radius, even on the long axis.
        const FVector Across=Up^Along;
        const double Fertile=S.Habitat().Food?Fade(.15,.76,S.Rain)*(1.-S.Rock):0.;
        const bool Buried=Mix(Salt+73)/4294967296.<Fertile*(Meadow.MossThreshold+.21*Patch);
        const FColor Rock=Buried?Blend(Meadow.Soil,Meadow.Moss,.46):Blend(Meadow.DarkRock,Meadow.LightRock,Mix(Salt)/4294967296.);
        const FColor Cap=Buried?Blend(Meadow.Moss,Wood.NewLeaf,.22+.23*Patch):Blend(Rock,Meadow.Moss,.75*Fertile);
        const double Rise=Buried?.22+.29*Patch:1.-.28*Fertile;
        const int First=V.Num();
        constexpr int Count=6;
        for(int I=0;I<Count;I++){
            const double A=I*2.*UE_DOUBLE_PI/Count;
            const double Noise=Mix(Salt+I)/4294967296.;
            const auto Normal=Along*FMath::Cos(A)+Across*FMath::Sin(A);
            const auto Side=(Along*(1.45*FMath::Cos(A))+Across*FMath::Sin(A))*H;
            Vertex(Base+Side*(.84+.16*Noise)-Up*(H*.3),Normal,Buried?Meadow.Soil:Meadow.DarkRock);
            Vertex(Base+Side*(.43+.37*Noise)+Along*(H*.16)+Up*((.76+.37*Noise)*H*Rise),
                (Normal+Up*.85).GetSafeNormal(),Buried||I%3==0?Cap:Rock);
        }
        Vertex(Base+Along*(H*.16)+Up*(1.25*H*Rise),Up,Cap);
        for(int I=0;I<Count;I++){
            const int L=First+2*I,R=First+2*((I+1)%Count);
            Face(L,R,L+1);Face(R,R+1,L+1);Face(L+1,R+1,First+2*Count);
        }
        if(Buried&&Patch>.24)
            GroundCover(Base+Up*(H*.88*Rise),Up,Along,H*.82,Patch,Salt,false,false,S);
    }
    void GroundCover(FVector Base,FVector Up,FVector Along,double H,double Patch,
        uint32 Salt,bool Flower,bool Honey,const FSurfaceSample& S,const FVector* Bend=nullptr)
    {
        using namespace FloraArt;
        const FVector Across=Up^Along;
        auto Radial=[&](double Angle){return Along*FMath::Cos(Angle)+Across*FMath::Sin(Angle);};
        auto Noise=[Salt](int I){return Mix(Salt+I)/4294967296.;};
        const auto& Habitat=S.Habitat();
        const double Wet=FMath::Clamp(.78*S.Rain+.5*S.Delta-.45*S.Rock+.4*Patch-.16,0.,1.);
        const FColor Green=Blend(Blend(Habitat.Leaves,Meadow.Moss,.36),Meadow.Soil,.38+.14*Wet);
        const FColor Shoot=Blend(Habitat.Leaves,Wood.NewLeaf,.49+.31*Noise(1));
        const FColor Light=Blend(Shoot,Meadow.Straw,(1.-Wet)*Fade(Meadow.ShootMinM,Meadow.ShootMaxM,H));
        const double Scale=H*(.5+.51*Wet+.22*Patch);
        const FVector Root=Base-Up*(.11*H);
        const bool Fern=!Bend&&!Flower&&Noise(2)<Meadow.FernChance*Wet;
        if(Fern){
            // A single zig-zag strip casts the silhouette of many paired leaflets.
            for(int J=0;J<Meadow.FernFronds;J++){
                const FVector Axis=Radial(GoldenAngle*J),Side=Up^Axis;
                const double L=Scale*(.82+.64*Noise(3+J));
                const int Start=V.Num();
                for(int K=0;K<5;K++){
                    const double T=K*.20;
                    const FVector Joint=Root+(Axis*(.72*T)+Up*(1.55*T-1.06*T*T))*L;
                    const double W=K==0?.026:K%2?.17:.064;
                    for(int Sign:{-1,1}){
                        const auto LeafNormal=(Up+Side*(Sign*.31)-Axis*(.73-T)).GetSafeNormal();
                        Vertex(Joint+(Side*(Sign*W)+Axis*(.4*W))*L,LeafNormal,K<2?Green:Light,HerbUV,.18+T*.72);
                    }
                    if(K==0)continue;
                    const int A=Start+2*K;
                    Face(A-2,A,A-1);Face(A-1,A,A+1);
                }
                Vertex(Root+(Axis*.84+Up*.43)*L,Up,Light,HerbUV,.94);
                Face(Start+8,Start+10,Start+9);
            }
            return;
        }
        // Vary tuft size in clumps to leave readable paths of bare soil.
        const int Count=Meadow.MinBlades+(Bend?0:int(Meadow.ExtraBlades*Patch));
        for(int I=0;I<Count;I++){
            const FVector Axis=Radial(GoldenAngle*I),Side=Up^Axis;
            const double Length=Scale*(.41+.76*Noise(7+I));
            const FVector Foot=Root+Axis*(Scale*(.043+.52*Noise(14+I)));
            const FVector Width=Side*(Scale*(.089+.079*Wet));
            FVector Tip=Foot+(Axis*(.21+.49*Noise(22+I))+Up*(.69+.26*Noise(30+I)))*Length;
            if(Bend)Tip+=(*Bend-Up*(.58*Bend->Size()))*Length;
            const int A=V.Num();
            Vertex(Foot-Width,Axis,Green,HerbUV,.14);
            Vertex(Foot+Width,Axis,Green,HerbUV,.14);
            // Keep ground contact fixed while the middle bends out and the tip curls.
            const FVector Arch=FMath::Lerp(Foot,Tip,.58)+(Up*.136-Axis*.118)*Length;
            const FVector Fold=Width*.52+Axis*(.035*Length);
            const FVector LeafNormal=(Up*.56-Axis).GetSafeNormal();
            const double Flex=Bend?.14+.76*Fade(0.,.12,Scale):.90;
            Vertex(Arch-Fold,LeafNormal,Blend(Green,Light,.51),HerbUV,Flex*.6);
            Vertex(Arch+Fold,LeafNormal,Blend(Green,Light,.68),HerbUV,Flex*.6);
            Vertex(Tip,(Up-Axis*.55).GetSafeNormal(),Light,HerbUV,Flex);
            Face(A,A+1,A+2);Face(A+1,A+3,A+2);Face(A+2,A+3,A+4);
        }
        if(!Flower)return;
        const double Tall=H*(.89+.47*Wet);
        const FVector Head=Base+Up*Tall+Along*(.105*Tall);
        const double Radius=.057+.11*H;
        for(FVector Side:{Along,Across}){
            const auto StemNormal=Up^Side;
            const int A=V.Num();
            Vertex(Root-Side*.014,StemNormal,Green,HerbUV,.14);
            Vertex(Root+Side*.014,StemNormal,Green,HerbUV,.14);
            Vertex(Head+Side*.009,StemNormal,Light,HerbUV,.86);
            Vertex(Head-Side*.009,StemNormal,Light,HerbUV,.86);
            Face(A,A+1,A+2);Face(A,A+2,A+3);
        }
        const FColor FaceColor=Honey?Blend(Meadow.Coral,Meadow.Sun,Wet):
            Blend(Meadow.Dusk,Meadow.Cream,Fade(.31,.83,Patch*.54+Noise(44)*.68));
        const FColor Petal=Blend(FaceColor,Habitat.Ore,.21);
        const FColor Edge=Blend(Petal,Meadow.Cream,.30);
        const int Petals=5+int(Noise(45)*3.);
        const FVector Normal=(Up+Along*.51).GetSafeNormal();
        const auto Slope=Across^Normal;
        const int Centre=V.Num();
        Vertex(Head-Normal*(.11*Radius),Normal,Petal,BloomUV,.86);
        for(int I=0;I<Petals;I++){
            const double A=I*2.*UE_DOUBLE_PI/Petals;
            const auto Ray=Slope*FMath::Cos(A)+Across*FMath::Sin(A);
            const auto Tangent=Normal^Ray;
            Vertex(Head+(Ray*.46-Tangent*.27+Normal*.34)*Radius,Normal,Petal,BloomUV,.86);
            const auto Lip=Head+(Ray+Normal*(.48+.34*Noise(50+I)))*Radius;
            const auto Tilt=(Normal-Ray*.34).GetSafeNormal();
            Vertex(Lip-Tangent*(Radius*.23),Tilt,Edge,BloomUV,1.);
            Vertex(Lip+(Ray*.14-Normal*.07)*Radius,Tilt,Edge,BloomUV,1.);
            Vertex(Lip+Tangent*(Radius*.23),Tilt,Edge,BloomUV,1.);
        }
        const int Pollen=V.Num();
        Vertex(Head+Normal*(.62*Radius),Normal,Meadow.Pollen,BloomUV,.92);
        for(int I=0;I<Petals;I++){
            const int L=Centre+1+I*4,R=Centre+1+4*((I+1)%Petals);
            Face(Centre,R,L);Face(L,L+1,L+2);Face(L,L+2,L+3);Face(L,L+3,R);Face(L,R,Pollen);
        }
    }
    // Keep the silhouette and endpoints, dropping the two shoulder rings
    // for distant herd geometry. The joints and gait use the same pose.
    bool CompactBuds=false;
    // Faceted ellipsoids in a shared local frame, batched in the life tile.
    void Bud(FVector At,FVector Along,FVector Up,FVector Size,FColor Pigment,
        double Type=2.,double Exposure=0.)
    {
        const FVector Side=Up^Along;
        constexpr int Ring=7;
        static const auto Directions=[](){
            TStaticArray<FVector2D,Ring> Result;
            for(int I=0;I<Result.Num();I++){
                const double Angle=I*(2.*UE_DOUBLE_PI/Result.Num());
                Result[I]={FMath::Cos(Angle),FMath::Sin(Angle)};
            }
            return Result;
        }();
        const int Bands=CompactBuds?0:1;
        int First=V.Num();
        Vertex(At-Up*Size.Z,-Up,Pigment,Type,Exposure);
        for(int J=-Bands;J<=Bands;J++)for(int I=0;I<Ring;I++){
            const double X=Directions[I].X*(J?.68:1.),Y=Directions[I].Y*(J?.68:1.),Z=J*.73;
            const auto Normal=(Along*(X/Size.X)+Side*(Y/Size.Y)+Up*(Z/Size.Z)).GetSafeNormal();
            Vertex(At+Along*(X*Size.X)+Side*(Y*Size.Y)+Up*(Z*Size.Z),Normal,Pigment,Type,Exposure);
        }
        const int Top=V.Num();
        Vertex(At+Up*Size.Z,Up,Pigment,Type,Exposure);
        for(int I=0;I<Ring;I++){
            const int A=First+1+I,B=First+1+(I+1)%Ring;
            Face(First,B,A);Face(Top,A+2*Bands*Ring,B+2*Bands*Ring);
            for(int K=0;K<2*Bands;K++){
                const int L=A+K*Ring,R=B+K*Ring;
                Face(L,R,R+Ring);Face(L,R+Ring,L+Ring);
            }
        }
    }
    void Hare(FVector Base,FVector Ahead,FVector Up,const Biosphere::FHabitat& Rule,double Listen,double Chew,const AnimalSkin::FSmallPose& Pose)
    {
        const FVector Right=Up^Ahead;
        const double Scale=Rule.HareLengthM;
        auto Part=[&](double X,double Y,double Z,FVector Extent,FColor Pigment){
            const double Shift=X>.25?-.13*Chew:.0;
            Bud(Base+(Ahead*X+Right*Y+Up*(Z+Shift))*Scale,Ahead,Up,Extent*Scale,Pigment);
        };
        const FColor Cream(246,216,165),Black(4,2,5);
        const FColor Fur=Rule.Fur;
        Part(-.09,0,.33,{.43,.268,.329},Fur);
        Part(-.52,0,.29,{.12,.115,.12},Cream);
        Part(.296,0,.534,{.253,.22,.234},Fur);
        Part(.469,0,.472,{.134,.15,.116},Cream);
        Part(.59,0,.51,{.033,.045,.032},Black);
        for(int K:{-1,1}){
            const double Reach=Pose.Bound?AnimalSkin::Motion.BoundReach:.09*K;
            Part(-.22+.68*Reach*Pose.Rear,.157*K,.217,{.242,.154,.224},Fur);
            Part(.204+Reach*Pose.Front,.134*K,.084,{.185,.104,.148},Cream);
            Part(.406,.184*K,.577,{.052,.043,.056},Black);
            Part(.43,.213*K,.60,{.016,.014,.016},Cream);
            const FVector Ear=(Up-Ahead*(.29+.42*Listen)+Right*(K*.27+.21*Listen)).GetSafeNormal();
            const auto Front=FVector::VectorPlaneProject(Ahead,Ear).GetSafeNormal();
            const auto Root=Base+(Up*(.89-.13*Chew)+Ahead*.196+Right*(.145*K))*Scale;
            Bud(Root,Front,Ear,FVector(.065,.093,.315)*Scale,Fur);
            Bud(Root+Front*(Scale*.047),Front,Ear,FVector(.029,.057,.238)*Scale,FColor(226,84,74));
        }
    }
    void Spire(FVector Base,FVector Up,double H,double R,FColor Color,int Count)
    {
        FVector E=(Up^FVector(.35,.8,.21)).GetSafeNormal(),F=Up^E;
        int Start=V.Num();
        for(int I=0;I<Count;I++){
            double A=2*PI*I/Count;
            FVector Side=E*FMath::Cos(A)+F*FMath::Sin(A);
            Vertex(Base+Side*R,(Side+Up*.46).GetSafeNormal(),Color);
        }
        Vertex(Base+Up*H,Up,Color);
        for(int I=0;I<Count;I++)Face(Start+I,Start+(I+1)%Count,Start+Count);
    }
};
}
FVector AGenesis::CubeDirection(int Face,double U,double V){return Planet::Dir(Face,U,V);}
// A shared 3D lattice avoids seams across cube faces. Keep projected
// centres well inside their cell, even including the largest allowed cone.
FVector AGenesis::VentCentre(FVector D) const
{
    const double Scale=RadiusKm/VolcanoSpacingKm;
    const FVector Cell=(D*Scale).GridSnap(1.);
    if(FMath::Abs(Cell.Size()-Scale)>.32)return FVector::ZeroVector;
    const auto Centre=Cell.GetSafeNormal();
    const double Province=Planet::Field(Centre*Scale*.41,uint32(Seed)*16777619u+88u*41387u);
    return Province>.19?Centre:FVector::ZeroVector;
}
FSurfaceSample AGenesis::Sample(FVector P,bool Fine) const
{
    using namespace Planet;
    auto Noise=[this](FVector Q,uint32 K){return Field(Q,uint32(Seed)*16777619u+K*41387u);};
    FVector S=P*ContinentFrequency;
    FVector Q=S+FVector(Noise(S*5,1),Noise(S*5,2),Noise(S*5,3))*.059;
    double Base=Noise(Q*3.45,4)+.47*Noise(Q*8,5)+.26*Noise(Q*17,6)+.13*Noise(Q*36,7)-.105;
    double Belt=Fade(.18,.80,Noise(Q*6.1,8)+.29*Noise(S*25,9));
    double Hills=0,Freq=72,Weight=870;
    for(int I=0;I<17;I++,Freq*=2.075,Weight*=.535)
    {
        double F=Noise(P*Freq,12+I);
        Hills+=Weight*(F+.92*Belt*(.53-FMath::Abs(F)));
    }
    double Mountains=4700*Belt*FMath::Square(1-FMath::Abs(Noise(Q*22,11)));
    FSurfaceSample R;
    R.Height=(Base*(Base>0?2460:6200)+Mountains+Hills)*Relief-SeaLevel;
    if(VisitSite&&VisitSite->Airless){
        double Rock;FVector Normal;
        const double Shell=VisitSite->Relief->Height(P,Rock,Normal);
        const double Rugged=Hills*.36+Mountains*.085;
        R.Height=FMath::Max(1.,VisitSite->MoonRadius*Shell-Radius()+Rugged);
        R.Zone=Biosphere::EZone::Barren;
        R.Rock=1;R.Vein=Fade(Biosphere::VeinMin,Biosphere::VeinRich,Noise(P*(RadiusKm/42.),90));
        FVector Tint=VisitSite->Relief->Tone*(Rock*(.67+.24*Noise(P*32.,87)+.12*Noise(P*190.,105)+.045*Noise(P*3350.,117)));
        R.Color=FLinearColor(Tint.X,Tint.Y,Tint.Z).ToFColor(false);
        return R;
    }
    // Regional heat selects vents, but does not set a lake of lava's radius.
    const double Activity=ActiveWorld>=0?States[ActiveWorld].Activity:1.;
    if(VolcanoHeightM>0&&Activity>Biosphere::MinVentActivity){
        const FVector Centre=VentCentre(P);
        const double Range=FMath::Min(ConeRadiusKm,.13*VolcanoSpacingKm);
        const double R2=(P-Centre).SizeSquared()*FMath::Square(RadiusKm/Range);
        if(R2<1.){
            const double Heat=Fade(Biosphere::MinVentActivity,.54,Activity);
            const double X=FMath::Sqrt(R2);
            const double Ragged=.12*Noise(P*RadiusKm*1.7,89)+.043*Noise(P*RadiusKm*6.,92);
            const double Radial=X*(1.+Ragged*(1.-X));
            const double FromRim=FMath::Clamp((Radial-RimRadiusFraction)/(1.-RimRadiusFraction),0.,1.);
            const double Flank=FMath::Pow(1.-FromRim,1.95);
            const double Bowl=1.-Fade(.46,1.,Radial/RimRadiusFraction);
            const double Uplift=Flank*(1.-.28*Bowl+.028*Noise(P*RadiusKm*3.,93));
            R.Height+=VolcanoHeightM*Relief*Heat*Uplift;
            R.Vent=Heat*(.48*Flank+.52*(1.-Fade(.38,1.25,Radial/RimRadiusFraction)));
        }
    }
    if(ActiveWorld>=0){
        const auto& Debris=SolarWorlds[ActiveWorld].Debris;
        if(Debris.BasinChord>0.){
            const double D2=(P-Debris.Site).SizeSquared()/FMath::Square(Debris.BasinChord);
            if(D2<2.56){
                const double D=FMath::Sqrt(D2);
                const double Depth=Debris.BasinChord*Radius()*ExcavationDepthFraction;
                R.Height+=Depth*(FImpact::RimScale*FImpact::Rim(D)-FImpact::Cut(D2));
                R.Scar=FImpact::Scar(D);
            }
        }
    }
    if(Inspect>=0)Overlay(P,R);
    else if(Forest&&Forest->Pools[0].Site>=0&&!VisitSite){
        using namespace Botany;
        for(int I=0;I<2;I++){
            const auto& Pond=Forest->Pools[I];
            const FVector Delta=(P-Pond.Centre)*Radius();
            if(Delta.SizeSquared()>FMath::Square(Lakes.RadiusM*Lakes.BlendScale*1.3))continue;
            const double X=Pond.Range(Delta);
            if(X>=Lakes.BlendScale)continue;
            R.BasinRange=X;
            const double Depth=Lakes.DepthM*(1.-FMath::Square(FMath::Min(X,Lakes.RimScale)));
            R.Height=FMath::Lerp(Pond.RimM-Depth,R.Height,Fade(Lakes.RimScale,Lakes.BlendScale,X));
            if(X<1.)R.LakeM=FMath::Max(0.,Depth-Lakes.DepthM+Forest->Now.Reservoir.Depth(I));
            break;
        }
    }
    if(Migration&&Migration->Winter&&Migration->Winter->River){
        const auto& Field=*Migration->Winter->River;
        const double Water=Field.Water(P,Radius());
        R.River=FMath::Max(R.River,float(Water));
        R.Rain+=float(Water*.3);
    }
    if(!Fine)return R;
    double Climate=Noise(Q*4.2,66)+.28*Noise(P*21,67);
    const float SurveyRainDelta=R.Rain;
    R.Rain=Fade(-.57,.47,Climate+.16);
    R.Frost=FMath::Abs(P.Z)+.05*Noise(Q*35,68);
    double C=Noise(Q*11,70)+.55*Noise(Q*27,71)+.26*Noise(P*72,72)+.19*Noise(P*166,73);
    R.Cloud=Fade(.35,1.04,C)*.89;
    R.Patch=Noise(P*331,40)*.25+Noise(P*3370,41)*.14+Noise(P*44310,47)*.16+Noise(P*270000,43)*.08;
    R.Patch+=Noise(P*1237803,50)*.077+Noise(P*6542307,51)*.028;
    if(ActiveWorld>=0){
        const auto& W=States[ActiveWorld];
        const double SeasonalC=SeasonalRangeC*P.Z*Poses[ActiveWorld].Season;
        R.Frost-=SeasonalC/100.;
        if(Migration&&Migration->Winter){
            const double SnowTemp=LocalTemperature(ActiveWorld,P.Z,R.Height);
            R.Frost+=.85*FMath::SmoothStep(-6.,10.,-SnowTemp)*FMath::Clamp(-Migration->Winter->OffsetC/18.,0.,1.);
        }
        R.Rain*=FMath::Clamp(W.Humidity*(1.+SeasonalC/100.),0.,1.);
        R.Frost+=(W.Freeze*.98-FMath::Clamp((W.MeanC-16.)/90.,0.,1.));
        R.Cloud*=W.Humidity+.6*W.Steam;
    }
    // The surveyed moisture change is relative to the climate-adjusted
    // starting rainfall. Apply it only once, after seasonal scaling.
    R.Rain=FMath::Clamp(R.Rain+SurveyRainDelta,0.f,1.f);
    // Broad rock belts with local breaks in exposure, independent of life.
    const double Ore=Noise(P*(RadiusKm/42.),90)+.37*Noise(P*(RadiusKm/4.),91);
    R.Vein=Fade(Biosphere::VeinMin,Biosphere::VeinRich,Ore+.71*R.Scar+.58*R.Vent+.22*R.Delta);
    Paint(R);
    if(Migration&&Migration->Winter&&Migration->Winter->River){
        const auto& Field=*Migration->Winter->River;
        const auto Delta=(P-Field.Centre)*Radius();
        const auto& BankRule=Biosphere::Banks;
        if(Delta.SizeSquared()<BankRule.LengthM*BankRule.LengthM){
            const double Y=Delta|Field.Along;
            const double Bed=FMath::Abs((Delta|Field.Across)-Field.Channel(1-Field.Flow(),Y))/BankRule.WidthM;
            const double Mud=(1.-Fade(.65,1.15,Bed+R.Patch*.18))*(1.-Fade(.7,1.,FMath::Abs(Y)/BankRule.LengthM));
            R.Color=Blend(R.Color,Blend(FColor(44,24,17),FColor(138,85,39),.5+R.Patch),Mud*.87);
        }
    }
    using namespace Biosphere;
    const auto* Atmos=ActiveWorld<0?nullptr:&States[ActiveWorld];
    const double Heat=Atmos?LocalTemperature(ActiveWorld,P.Z,R.Height):15.;
    const bool Viable=Heat>=MinGrowingC&&Heat<=MaxGrowingC&&R.Rain>=MinRain&&R.Ice<MaxIce
        &&(!Atmos||Atmos->Humidity>0.);
    if(Atmos&&Atmos->Molten>.5)R.Zone=EZone::Lava;
    else if(Atmos&&Atmos->Steam>.5)R.Zone=EZone::Steam;
    else if(R.Ice>=MaxIce||(Atmos&&Atmos->Freeze>=.99))R.Zone=EZone::Ice;
    else if(R.Height<=0||R.Freshwater()){
        if(R.Scar>=WeatheredScar&&R.LakeM>.25)R.Zone=EZone::CraterLake;
        else R.Zone=R.Height<=0?EZone::Ocean:R.LakeM>.25?EZone::Lake:EZone::River;
    }
    else if(R.Scar>=WeatheredScar)R.Zone=Viable&&R.Scar<FreshScar?EZone::CraterGarden:EZone::Ejecta;
    else if(R.Vent>.57)R.Zone=EZone::Caldera;
    else if(!Viable)R.Zone=EZone::Barren;
    else if(R.Vent>.16)R.Zone=EZone::Ash;
    else if(R.Delta>.05)R.Zone=EZone::Delta;
    else if(R.Rock>.42)R.Zone=EZone::Alpine;
    else if(R.Height<80)R.Zone=EZone::Coast;
    else R.Zone=R.Rain>=TreeRain?EZone::Woodland:EZone::Steppe;
    if(ActiveWorld>=0&&Inspect<0&&!Mines.Visited.IsEmpty()){
        R.CutM=Mines.SurfaceCut(Seed,P,Radius());
        if(R.CutM>0){
            R.Height-=R.CutM;
            R.Color=Blend(R.Color,FColor(59,31,25),Fade(0.,.55,R.CutM));
        }
    }
    return R;
}
void AGenesis::Paint(FSurfaceSample& R) const
{
    using namespace Planet;
    R.Ice=Fade(.71,.87,R.Frost+FMath::Max(0.,R.Height-1700)/4700);
    R.Rock=Fade(1100,3300,R.Height);
    FVector Color;
    if(R.Height<=0){
        Color=FMath::Lerp(FVector(.014,.56,.52),FVector(.005,.051,.19),Fade(0,1350,-R.Height));
        Color=FMath::Lerp(Color,FVector(.004,.014,.064),Fade(1300,6600,-R.Height));
    }else{
        double Patch=R.Patch;
        Color=FMath::Lerp(FVector(.64,.32,.092),FVector(.275,.50,.079),Fade(.05,.55,R.Rain+Patch));
        Color=FMath::Lerp(Color,FVector(.021,.166,.059),Fade(.40,.96,R.Rain+Patch));
        Color=FMath::Lerp(Color,FVector(.32,.25,.21),R.Rock);
        Color=FMath::Lerp(FVector(.84,.655,.305),Color,Fade(0,85,R.Height));
    }
    if(R.Height>0){
        if(R.Vent>0)Color=FMath::Lerp(Color,FVector(.074,.053,.062),Fade(.025,.235,R.Vent));
        if(R.Vent>.78)Color=FMath::Lerp(Color,FVector(.91,.13,.018),Fade(.78,.99,R.Vent+R.Patch*.23));
        Color=FMath::Lerp(Color,FVector(.32,.115,.046),R.Scar);
        if(ActiveWorld>=0)Color=FMath::Lerp(FVector(.069,.039,.033),Color,States[ActiveWorld].Canopy);
    }
    Color=FMath::Lerp(Color,FVector(.89,.95,1.),R.Ice);
    if(ActiveWorld>=0){
        const auto& W=States[ActiveWorld];
        double Dry=FMath::Clamp(-SeaLevel/7000.,0.,1.);
        double Ash=FMath::Clamp(.33+R.Patch*.9+R.Height/40000,.12,.8);
        FVector CrustColor=FMath::Lerp(FVector(.21,.19,.22),FVector(.83,.225,.06),FMath::Clamp((W.MeanC+50)/140,0.,1.))*Ash;
        Color=FMath::Lerp(Color,CrustColor,Dry);
        if(R.Height<0){
            Color=FMath::Lerp(Color,FVector(.87,.85,.78),W.Steam);
            Color=FMath::Lerp(Color,FVector(.17,.62,.82),W.Freeze*(1.-R.Ice));
        }
        if(W.Freeze>0&&Dry<1){
            // Exposed mountain ice is pale. Thinner ocean ice reads blue at depth.
            double Deep=Fade(-500,4200,-R.Height+R.Patch*3300.);
            Color=FMath::Lerp(Color,FVector(.045,.34,.57),Deep*W.Freeze*R.Ice);
        }
        double Exposure=Fade(.025,.33,-R.Patch+.035+(R.Height+SeaLevel)/13000.)*W.Molten;
        Color*=1.-.8*W.Molten;
        Color=FMath::Lerp(Color,FVector(1.,.07+.44*Exposure,.009),Exposure);
    }
    // Fresh deltas green the banks. Inland water has its own surface,
    // independent of the sea datum and the orbital ocean shader.
    if(R.Height>=0&&R.Delta>0)
        Color=FMath::Lerp(Color,FVector(.078,.47,.105),Fade(0.,.25,R.Delta)*(1.-R.Ice));
    if(R.Height>=0&&(R.River>.1||R.LakeM>0)){
        // At regional scale a drainage cell represents wet banks as well
        // as a channel. Feather the boundary using the interpolated discharge.
        const double Coverage=FMath::Max(Fade(.1,.58,R.River),Fade(0.,1.,R.LakeM));
        const FVector Water=FMath::Lerp(FVector(.009,.46,.51),FVector(.005,.098,.265),Fade(0.,220.,R.LakeM+R.River*119.));
        Color=FMath::Lerp(Color,FMath::Lerp(Water,FVector(.54,.82,.96),double(R.Ice)),Coverage);
    }
    R.Color=FLinearColor(Color.X,Color.Y,Color.Z).ToFColor(false);
}
double AGenesis::TerrainUV(const FSurfaceSample& S) const
{
    if(S.BasinRange>=0)return 2.;
    if((VisitSite&&VisitSite->Airless)||S.Freshwater())return 2.;
    // Use the computed pigment on worlds where the material's Earth ocean
    // would replace the ice, dry crust or steam with blue water.
    if(ActiveWorld>=0&&(States[ActiveWorld].Freeze>0||States[ActiveWorld].Steam>0||SeaLevel< -5000))return 2.;
    return FMath::Clamp(S.Height/14000.,-1.,1.);
}
UProceduralMeshComponent* AGenesis::Acquire()
{
    if(!Pool.IsEmpty()){
        auto* M=Pool.Pop(EAllowShrinking::No);M->SetVisibility(true);return M;
    }
    auto* M=NewObject<UProceduralMeshComponent>(this);
    M->SetupAttachment(RootComponent);
    M->SetCanEverAffectNavigation(false);M->SetCastShadow(false);
    M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    M->SetBoundsScale(2.3f);M->SetMaterial(0,Air);M->RegisterComponent();return M;
}
void AGenesis::Clear()
{
    if(Wisps)Wisps->SetVisibility(false);
    for(auto& T:Tiles){T.Value.Mesh->SetVisibility(false);Pool.Add(T.Value.Mesh);}
    if(Grove)Grove->SetVisibility(false);
    if(LakeMesh)LakeMesh->SetVisibility(false);
    GroveBank=-1;GroveCrowns.Reset();
    PaintAge=-1;
    if(Migrants)Migrants->SetVisibility(false);
    for(int I=0;I<WalkerCount;I++)Walkers[I]->SetVisibility(false);
    WalkerCount=0;
    Plot.Reset();if(Wildlife)Wildlife->SetVisibility(false);
    Tiles.Reset();ShadowAnchor=FVector::ZeroVector;LastEye=FVector::ZeroVector;
}
void AGenesis::Visit(int Face,int L,int X,int Y)
{
    double W=2./(1<<L);
    FVector D=Planet::Dir(Face,-1+(X+.5)*W,-1+(Y+.5)*W);
    double Size=Radius()*W;
    double Dist=(EyeMetres-D*(Radius()+Here.SurfaceHeight())).Size();
    // Keep the horizon covered even when the view is nearly parallel to the ground.
    if(L>=2&&Dist>FMath::Sqrt(Altitude*(2*Radius()+Altitude))+FMath::Sqrt(Radius()*22000.)+Size*1.3)return;
    if(L<2||(L<23&&Dist<Size*Refinement)){
        if(Size>=135&&Size<270&&!(VisitSite&&VisitSite->Airless))Tile(Face,L,X,Y,true);
        if(Size>=16.875&&Size<33.75&&!(VisitSite&&VisitSite->Airless))Tile(Face,L,X,Y,true);
        for(int I=0;I<4;I++)Visit(Face,L+1,2*X+(I&1),2*Y+(I>>1));
    }else{
        Deepest=FMath::Max(Deepest,L);Tile(Face,L,X,Y,false);
    }
}
static FVector TileDirection(int Face,double W,int X,int Y,double I,double J)
{
    return Planet::Dir(Face,-1+(X+I)*W,-1+(Y+J)*W);
}
void AGenesis::FinishTerrain()
{
    if(Pending.IsEmpty())return;
    // The time lapse shades the whole coast in one pass. Keep the underlying
    // pigment continuous across LOD changes while live habitats resample.
    TOptional<TGuardValue<FWorldState>> Palette;
    if(Forming&&Birth->Sling.Ground&&ActiveWorld==Birth->Target&&!InSystem)
        Palette.Emplace(States[ActiveWorld],Birth->Sling.CoastClimate);
    // Only pure field reads and separate point buffers run off the game thread.
    // ParallelFor joins before the original traversal order commits any meshes.
    ParallelFor(Pending.Num(),[this](int Index){
        using namespace Planet::FloraArt;
        auto& G=Pending[Index];
        double W=2./(1<<G.Level);
        const double Shade=Meadow.PatchOcclusion*(1.-Planet::Fade(Meadow.ShadeFadeM*.22,Meadow.ShadeFadeM,Radius()*W));
        int N=G.Cells;
        G.Points.SetNum((N+1)*(N+1));
        for(int J=0;J<=N;J++)for(int I=0;I<=N;I++){
            auto& Pt=G.Points[J*(N+1)+I];
            Pt.D=TileDirection(G.Face,W,G.X,G.Y,double(I)/N,double(J)/N);
            Pt.Surface=Sample(Pt.D);
            if(Shade>0.&&Inspect<0&&Pt.Surface.Height>1.&&!Pt.Surface.Freshwater()&&Pt.Surface.Habitat().Food){
                const double Cover=Planet::MeadowCover(Pt.D*Radius(),uint32(Seed));
                Pt.Surface.Color=Planet::Blend(Pt.Surface.Color,Meadow.Soil,Shade*Cover);
            }
        }
    });
    for(auto& G:Pending)Tile(G.Face,G.Level,G.X,G.Y,false,&G);
    Pending.Reset();
}
FColor FGlobeTile::PlantTint(int I,const Botany::FForest& Stand) const
{
    const auto Original=GroundTint[I];
    const auto Plant=Stand.Tint(Sectors[I],Original);
    if(ShoreCover.IsEmpty()||ShoreCover[I]<0)return Plant;
    return Planet::Blend(Original,Plant,ShoreCover[I]);
}
Planet::FTreeSites::FTreeSites(const AGenesis& World):P(World)
{
    const int Level=FMath::CeilToInt(FMath::Log2(P.Radius()*2./270.));
    Resolution=1<<(Level+4);
    Step=2./Resolution;
    Crown=P.ActiveWorld>=0?P.States[P.ActiveWorld].Canopy:1.;
}
bool Planet::FTreeSites::Tree(int Face,int A,int B,FVector& D,double& H)const
{
    const auto& Wood=FloraArt::Wood;
    const uint32 K=Mix(uint32(A)*109951u+uint32(B)*191431u+uint32(Face)*61799u+uint32(P.Seed));
    if(double(K)/4294967296.>P.TreeDensity)return false;
    D=Dir(Face,-1+(A+.12+.76*Mix(K+1)/4294967296.)*Step,-1+(B+.12+.76*Mix(K+2)/4294967296.)*Step);
    H=Wood.TreeMinM+Mix(K+3)/4294967296.*Wood.TreeVariationM;
    return true;
}
bool Planet::FTreeSites::CanGrow(const FSurfaceSample& S,int A,int B)const
{
    return S.Height+S.CutM>=9&&S.Rock<=.77&&S.Habitat().Trees>0&&
        Mix(uint32(A)*3779u+uint32(B)*7901u+uint32(P.Seed))/4294967296.<S.Habitat().Trees*Crown;
}
void Planet::FTreeSites::Pass(FVector& Position,FVector& Facing,double Scale)const
{
    using namespace Biosphere;
    const FVector Normal=Position.GetSafeNormal(),Side=Normal^Facing;
    int Face;double U,V;
    CubeCell(Normal,Resolution,Face,U,V);
    const int X=FMath::FloorToInt(U),Y=FMath::FloorToInt(V);
    double Shift=0.,Turn=0.;
    for(int J=FMath::Max(Y-1,0);J<=FMath::Min(Y+1,Resolution-1);J++)
    for(int I=FMath::Max(X-1,0);I<=FMath::Min(X+1,Resolution-1);I++){
        FVector D;double H;
        if(!Tree(Face,I,J,D,H))continue;
        const auto Delta=(Normal-D)*P.Radius();
        const double Along=Delta|Facing,Across=Delta|Side;
        const double Gap=H*FloraArt::Wood.TrunkRadiusFraction+BodyClearanceM*Scale;
        const double Lead=RangeRules.SpacingM;
        if(FMath::Abs(Across)>=Gap||FMath::Abs(Along)>=Lead||FVector::Dist(D,P.HomeAxis)*P.Radius()<P.LandingClearingM)continue;
        const auto Ground=P.Sample(D);
        if(Ground.Freshwater()||Ground.CutM>0||!CanGrow(Ground,I,J))continue;
        // Bend into the nearer open lane before reaching the trunk, then
        // smoothly recover the walking line. Heading follows the derivative.
        const double T=Along/Lead;
        const double Offset=FMath::Sign(Across==0.?1.:Across)*(Gap-FMath::Abs(Across));
        const double Move=Offset*FMath::Square(1.-T*T);
        if(FMath::Abs(Move)<=FMath::Abs(Shift))continue;
        Shift=Move;Turn=-4.*Offset*T*(1.-T*T)/Lead;
    }
    if(Shift==0.)return;
    const auto D=(Position+Side*Shift).GetSafeNormal();
    Position=D*(P.Radius()+P.Sample(D,false).Height);
    Facing=FVector::VectorPlaneProject(Facing+Side*Turn,D).GetSafeNormal();
}

void AGenesis::Tile(int Face,int L,int X,int Y,bool Life,const FSampleGrid* Grid)
{
    using namespace Planet;
    using namespace Planet::FloraArt;
    uint64 Key=(uint64(Life)<<60)|(uint64(Face)<<55)|(uint64(L)<<48)|(uint64(X)<<24)|uint64(Y);
    if(auto* Found=Tiles.Find(Key)){Found->Used=Generation;return;}
    if(!Life&&!Grid){Pending.Add(FSampleGrid{Face,L,X,Y,L<5?Cells*2:Cells,{}});return;}
    double W=2./(1<<L),Size=Radius()*W;
    auto Unit=[&](double I,double J){return TileDirection(Face,W,X,Y,I,J);};
    FVector Centre=Unit(.5,.5);
    FGlobeTile& T=Tiles.Add(Key);T.Used=Generation;
    T.Origin=Centre*(Radius()+FMath::Max(0.,Sample(Centre,false).Height));
    FChunk Chunk;
    // These keys are shared between the canopy and its soft footprint in the terrain.
    const FTreeSites Sites(*this);
    const double TreeStep=Sites.Step,CrownFraction=Sites.Crown;
    const double Fauna=ActiveWorld>=0?States[ActiveWorld].Fauna:1.;
    const uint32 Lost=ActiveWorld>=0?SolarWorlds[ActiveWorld].Debris.LostMask:0;
    // Seasonal floodplain. Both beds and the bar between them stay open
    // when the stream switches sides. Mature trees cannot spring up on a dry bed.
    auto Clearing=[&](const FVector& D){
        if(FVector::Dist(D,HomeAxis)*Radius()<LandingClearingM)return true;
        if(!Migration||!Migration->Winter||!Migration->Winter->River)return false;
        const auto& Field=*Migration->Winter->River;
        const auto Delta=(D-Field.Centre)*Radius();
        const auto& BankRule=Biosphere::Banks;
        return Delta.SizeSquared()<BankRule.LengthM*BankRule.LengthM&&
            FMath::Abs(Delta|Field.Across)<BankRule.BankM+BankRule.WidthM+BankRule.BendM;
    };
    if(Life){
        FRandomStream Rand(Mix(uint32(Key)^Mix(uint32(Key>>32))^uint32(Seed)));
        const bool Trees=Size>100;
        const int Slots=Trees?16:20;
        TArray<FVector,TInlineAllocator<8>> Rest;
        TArray<FSphere,TInlineAllocator<64>> Obstacles;
        for(int J=0;J<Slots;J++)for(int I=0;I<Slots;I++){
            double H=0;FVector D;
            if(Trees){
                if(!Sites.Tree(Face,X*Slots+I,Y*Slots+J,D,H))continue;
            }else{
                if(Rand.FRand()>.74f)continue;
                D=Unit((I+Rand.FRand())/Slots,(J+Rand.FRand())/Slots);
            }
            auto S=Sample(D);
            if(VisitSite&&VisitSite->Streaming&&VisitSite->Mask(D*(Radius()+S.SurfaceHeight()))>.1)S.CutM=1.f;
            if(Forest&&Trees){
                if(S.CutM<=0&&!S.Freshwater()&&S.Height>1&&S.Vent<.45f)T.Shoots.Add(D*(Radius()+S.Height));
                continue;
            }
            if(Forest&&!Trees&&Forest->Now.Nursery>=0&&FVector::Dist(D,Forest->Direction(Forest->Now.Nursery))*Radius()<6.5)continue;
            if(S.Freshwater()||S.Height+S.CutM<1||(Trees&&!Sites.CanGrow(S,X*Slots+I,Y*Slots+J)))continue;
            FVector Base=D*(Radius()+S.Height)-T.Origin;
            if(Trees){
                if(Clearing(D))continue;
                const bool Gold=Rand.FRand()<Wood.AutumnChance;
                if(S.CutM>0)continue;
                T.Blocks.Emplace(Base+T.Origin,H*Wood.TrunkRadiusFraction);
                const uint32 Form=Mix(uint32(Seed)^uint32(X*Slots+I)*109951u^uint32(Y*Slots+J)*191431u);
                Chunk.Crown(Base,D,H,Form,Gold,S);
                const auto& Timber=Biosphere::Matter::Wood;
                T.Deposits.Add({Base+T.Origin,&Timber,Timber.SamplesPerSite});
            }else{
                H=Rand.FRandRange(Meadow.ShootMinM,Meadow.ShootMaxM);
                const auto& Site=S.Habitat();
                // Child streams leave grass placement unchanged by critter and ore rolls.
                const uint32 Salt=Mix(uint32(Key)^Mix(uint32(Key>>32))^uint32(Seed)^Mix(J*Slots+I));
                FRandomStream Local(Salt);
                const double Angle=Local.FRand()*360.;
                const auto Ahead=(D^FVector(.35,.8,.21)).GetSafeNormal().RotateAngleAxis(Angle,D);
                const auto Side=D^Ahead;
                const bool Flower=Rand.FRand()<Meadow.FlowerChance;
                const bool Honey=Flower&&Rand.FRand()<.5;
                const bool Rock=Rand.FRand()<.04;
                // Consume the usual placement stream even when excavation removed this site.
                if(S.CutM>0)continue;
                const double Patch=Site.Food?MeadowCover(D*Radius(),uint32(Seed)):0.;
                if(Local.FRand()<S.Vein*Biosphere::OutcropRate){
                    const auto& Ore=Site.Mineral;
                    const float Exposure=FMath::Lerp(Biosphere::Matter::MinimumExposure,1.f,S.Vein);
                    T.Deposits.Add({Base+T.Origin,&Ore,FMath::CeilToInt(Ore.SamplesPerSite*Exposure)});
                    Obstacles.Emplace(Base,.78);
                    Chunk.Spire(Base-D*.14,D,.63,.78,FColor(52,44,54),7);
                    for(int K=-1;K<=1;K++){
                        const FVector Stem=(D+Side*(.42*K)).GetSafeNormal();
                        Chunk.Spire(Base+D*.16+Side*(.2*K),Stem,K?.68:1.05,.178,Site.Ore,5);
                    }
                }else if(Local.FRand()<Site.HareRate*Fauna&&!(Lost&(1u<<uint32(S.Zone)))){
                    Rest.Add(D);
                }else if(Local.FRand()<Site.ForageRate*CrownFraction){
                    Obstacles.Emplace(Base,.39);
                    T.Plants.Add({Base+T.Origin,Ahead,S.Zone,S.Rain,float(H)});
                    const bool Grain=S.Zone==Biosphere::EZone::Steppe||S.Zone==Biosphere::EZone::Delta;
                    const FBramble Bush(D,Ahead,H,Patch);
                    const auto RootColour=Blend(Site.Leaves,Meadow.Soil,.58);
                    const auto LeafColour=Blend(Site.Leaves,Wood.NewLeaf,.12+.38*Patch);
                    for(int K=0;K<5;K++){
                        const FVector Dir=Ahead.RotateAngleAxis(144*K,D);
                        if(Grain){
                            Chunk.Spire(Base+Dir*.11-D*.04,D,.84,.043,Site.Leaves,4);
                        }else{
                            const FVector Tip=Base+Bush.End(K);
                            Chunk.Cloud(Tip-D*(.131*Bush.Scale),D,Dir,FVector(.161,.153,.208)*Bush.Scale,
                                RootColour,K%2?LeafColour:Site.Leaves,Mix(Salt+K));
                        }
                    }
                }else if(Rock){
                    Obstacles.Emplace(Base,H*1.5);
                    Chunk.Boulder(Base,D,Ahead,H,S,Salt,Patch);
                    T.Deposits.Add({Base+T.Origin,&Site.Loose,Site.Loose.SamplesPerSite});
                }else if(Site.Food){
                    const double Away=LandingClearingM>0?Fade(Meadow.ClearingInnerFraction,Meadow.ClearingOuterFraction,
                        FVector::Dist(D,HomeAxis)*Radius()/LandingClearingM):1.;
                    // A faint fringe in the glades, luxuriant overlapping clumps on fertile ground.
                    const double Cover=Away*Fade(.14,.86,Patch);
                    if(Mix(Salt+91)/4294967296.>(.045+.91*Cover)*CrownFraction)continue;
                    const bool Bloom=Away>.5&&(Flower||(Cover>Meadow.BloomCover&&Mix(Salt+94)/4294967296.<Meadow.BloomChance));
                    Chunk.GroundCover(Base,D,Ahead,H*(.57+.51*Cover),Cover,Salt,Bloom,Honey,S);
                }
            }
        }
        for(auto& Obstacle:Obstacles)T.Blocks.Emplace(Obstacle.Center+T.Origin,Obstacle.W);
        // Resolve after all props, so an outcrop placed later in the tile
        // cannot engulf an earlier hare. Reserve space on both sides of seams.
        if(!Rest.IsEmpty()){
            const FVector Corners[]={Unit(0,0),Unit(1,0),Unit(1,1),Unit(0,1)};
            const double Ratio=W/TreeStep;
            for(int J=FMath::FloorToInt(Y*Ratio)-1;J<=(Y+1)*Ratio+1;J++)
            for(int I=FMath::FloorToInt(X*Ratio)-1;I<=(X+1)*Ratio+1;I++){
                FVector D;double Height=0;
                if(!Sites.Tree(Face,I,J,D,Height)||Clearing(D))continue;
                const auto Ground=Sample(D);
                if(Ground.CutM<=0&&Sites.CanGrow(Ground,I,J))Obstacles.Emplace(D*(Radius()+Ground.Height)-T.Origin,Height*Wood.TrunkRadiusFraction);
            }
            for(const auto& D:Rest){
                const auto S=Sample(D);
                const double Body=S.Habitat().HareLengthM*.66;
                const FVector Base=D*(Radius()+S.Height)-T.Origin;
                bool Blocked=false;
                for(int K=0;K<4;K++){
                    auto Plane=(Corners[K]^Corners[(K+1)%4]).GetSafeNormal(1.e-22);
                    if(FMath::Abs(Plane|D)*Radius()<Body+.88)Blocked=true;
                }
                for(const auto& Obstacle:Obstacles){
                    const auto Offset=FVector::VectorPlaneProject(Base-Obstacle.Center,D);
                    if(Offset.SizeSquared()<FMath::Square(Body+Obstacle.W)){Blocked=true;break;}
                }
                if(Blocked)continue;
                Obstacles.Emplace(Base,Body);
                T.Sightings.Add(D);

            }
        }
    }else{
        int N=Grid->Cells,Stride=N+1;
        for(const auto& Pt:Grid->Points){
            const FVector& D=Pt.D;
            const auto& S=Pt.Surface;
            // A separate moving surface leaves a permanent, exposed lake bed.
            FVector P=D*(Radius()+(S.BasinRange>=0?S.Height:S.SurfaceHeight()));
            if(VisitSite&&VisitSite->Streaming)
                P-=D*(VisitSite->Mask(P)*(Strata::H+2)*Strata::Rules.CellM);
            // Negative values separate heat from cloud cover even across a triangle.
            const bool Hot=S.Height>0&&!S.Freshwater()&&S.Ice<.52&&S.Vent>.04&&S.Scar<.07;
            FColor Soil=S.Color;
            if(S.BasinRange>=0){
                const auto Sand=Blend(FColor(156,74,29),FColor(251,178,76),FMath::Clamp(.6+S.Patch,0.,1.));
                Soil=Blend(Sand,Soil,Fade(1.6,Botany::Lakes.BlendScale,S.BasinRange));
            }
            Chunk.Vertex(P-T.Origin,D,Soil,TerrainUV(S),Hot?-.46*S.Vent:Inspect>=0?0.:S.Cloud);
        }
        for(int J=0;J<=N;J++)for(int I=0;I<=N;I++){
            int A=J*Stride+I;
            if(I<N&&J<N){
                Chunk.Face(A,A+1,A+Stride);Chunk.Face(A+1,A+Stride+1,A+Stride);
            }
            auto DX=Chunk.V[A+(I<N)]-Chunk.V[A-(I>0)];
            auto DY=Chunk.V[A+(J<N)*Stride]-Chunk.V[A-(J>0)*Stride];
            Chunk.N[A]=(DX^DY).GetSafeNormal(1.e-22);
        }
        // Drop radial skirts below adjacent coarser cells to cover T junctions.
        if(!Forest&&!(VisitSite&&VisitSite->Airless)&&Size<260&&T.Origin.Size()>Radius()-300){
            double CellRatio=W/TreeStep;

            for(int J=FMath::FloorToInt(Y*CellRatio)-2;J<=(Y+1)*CellRatio+2;J++)
            for(int I=FMath::FloorToInt(X*CellRatio)-2;I<=(X+1)*CellRatio+2;I++){
                FVector D;double H=0;
                if(!Sites.Tree(Face,I,J,D,H)||FVector::Dist(D,Centre)*Radius()>Size+H*1.6||Clearing(D))continue;
                auto S=Sample(D);
                if(S.CutM>0||!Sites.CanGrow(S,I,J))continue;
                FVector Base=D*(Radius()+S.Height)-T.Origin;
                const double Ix=(I/CellRatio-X)*N,Iy=(J/CellRatio-Y)*N;
                double R=N*TreeStep/W*2.7;
                for(int Y0=FMath::Max(0,FMath::FloorToInt(Iy-R));Y0<=FMath::Min(double(N),Iy+R);Y0++)
                for(int X0=FMath::Max(0,FMath::FloorToInt(Ix-R));X0<=FMath::Min(double(N),Ix+R);X0++){
                    int A=Y0*Stride+X0;
                    FVector Rl=Base-Chunk.V[A];
                    double Occlusion=1-Fade(0.,H*H*.054,Rl.SizeSquared());
                    double Factor=1.-.52*Occlusion;
                    auto& C=Chunk.C[A];C.R*=Factor;C.G*=Factor;C.B*=.25+.75*Factor;
                }
            }
        }
        auto Skirt=[&](int First,int Delta){
            for(int I=0;I<=N;I++){
                int A=First+I*Delta,B=Chunk.V.Num();
                FVector D=(T.Origin+Chunk.V[A]).GetSafeNormal();
                Chunk.Vertex(Chunk.V[A]-D*(Size*.021),Chunk.N[A],Chunk.C[A],Chunk.UV[A].X,Chunk.UV[A].Y);
                if(I){Chunk.Face(A-Delta,A,B);Chunk.Face(B,B-1,A-Delta);}
            }
        };
        Skirt(0,1);Skirt(N*Stride,1);Skirt(0,Stride);Skirt(N,Stride);
    }
    if(Forest&&!Life){
        T.GroundTint=Chunk.C;
        T.Sectors.Reserve(Chunk.V.Num());
        for(int I=0;I<Chunk.V.Num();I++){
            const auto Position=T.Origin+Chunk.V[I];
            int Index=Position.Size()>Radius()+2?Forest->Nearest(Position):-1;
            if(Forest->Pools[0].Site>=0)for(const auto& Pond:Forest->Pools)if(Index==Pond.Site){
                const double R=Pond.Range((Position.GetSafeNormal()-Pond.Centre)*Radius());
                if(R>=Botany::Lakes.RootsEnd)Index=-1;
                else{
                    if(T.ShoreCover.IsEmpty())T.ShoreCover.Init(-1,Chunk.V.Num());
                    const double Fringe=.08*(Chunk.C[I].G/255.-.5);
                    T.ShoreCover[I]=Fade(.93,1.18,R+Fringe)*(1.-Fade(1.55,Botany::Lakes.RootsEnd,R));
                }
            }
            T.Sectors.Add(Index);
            Chunk.C[I]=T.PlantTint(I,*Forest);
        }
    }
    T.Mesh=Acquire();
    if(Chunk.V.IsEmpty()){T.Mesh->ClearAllMeshSections();T.Mesh->SetVisibility(false);return;}
    T.Mesh->CreateMeshSection(0,Chunk.V,Chunk.Tri,Chunk.N,Chunk.UV,Chunk.C,{},false);
}

static void DrawSmall(Planet::FChunk& Life,const Biosphere::FAnimal& A,FVector Origin,double Scale,bool Down,double SeaRadiusM=0.,double Seconds=0.,bool Distant=false,const Biosphere::FAxialRig& Rig={},const Biosphere::FSwimPath& Path={},bool Bones=false,const Biosphere::FInjury* Injury=nullptr,Biosphere::EBloodView Level=Biosphere::EBloodView::Full)
{
    using namespace Biosphere;
    const FVector Ground=A.Position.GetSafeNormal();
    const FVector Ahead=FVector::VectorPlaneProject(A.Heading,Ground).GetSafeNormal();
    const bool Fighting=A.Activity==EActivity::Struggle&&!Down;
    const double Twist=Fighting&&Seconds>0?FMath::Sin(2.*UE_DOUBLE_PI*Mouth.TwistHz*Seconds+A.Id):0.;
    const FVector Up=Down?Ground.RotateAngleAxis(90.,Ahead):
        Fighting?Ground.RotateAngleAxis(Mouth.RollDeg+Mouth.TwistDeg*Twist,Ahead):Ground;
    const FVector Side=Up^Ahead;
    if(A.Mode!=ELocomotion::Land){
        const double RigSize=Scale/SmallScale(A.Hunter)*A.BuildScale();
        const double Lift=FMath::Max(0.,SeaRadiusM-A.Position.Size()-A.DepthM);
        const double Offset=A.Mode==ELocomotion::Flyer?0.:A.Hunter?.30:A.Activity==EActivity::Hide?.025:.21;
        AnimalSkin::DrawCoast(Life,A,A.Position-Origin+Ground*(A.DepthM+Lift+Offset),Ahead,Up,RigSize,Seconds,Distant,Rig,Path,Bones,Injury,Level);
        return;
    }
    const double Size=Scale*(A.Hunter?Foraging.HunterMesh:Foraging.GrazerMesh);
    auto Appearance=Rule(A.Zone);
    Appearance.Fur=Planet::Blend(Appearance.Fur,AnimalSkin::CoastArt.Ink,.30*double(A.Marks)/255.);
    const double Chew=A.Activity==EActivity::Feed?.5+.5*FMath::Cos(Seconds*12.+A.Id):0.;
    const double Listen=FMath::Sin(Seconds*4.+A.Id)*(A.Activity==EActivity::Watch?.95:.38);
    auto Pose=AnimalSkin::FSmallPose::Sample(A.Activity,A.Stride,Down);
    if(Fighting)Pose={Twist,-Twist,0.,false};
    const double Hop=Pose.Rise;
    // Roll about the ribcage, keeping its supporting side above the ground.
    const FVector Base=A.Position-Origin+(Down||Fighting?
        Ground*.09+(Ground-Up)*(Fighting?AnimalSkin::HerdArt.RollPivot:0.):Ground*((A.Hunter?.03:.116)*Hop-.048))*Size;
    if(!A.Hunter){
        Appearance.HareLengthM*=Size;
        Life.Hare(Base,Ahead,Up,Appearance,Listen,Chew,Pose);
        return;
    }
    const FColor Russet=Planet::Blend({209,52,8},Appearance.Fur,.43),Ivory(252,217,154),Socks(24,11,16);
    auto Part=[&](double X,double Y,double Z,FVector Extent,FColor C){
        Life.Bud(Base+(Ahead*X+Side*(Y+(X<-.65?Listen*.22:0.))+Up*(Z-(X>.37?.14*Chew:0.)))*Size,Ahead,Up,Extent*Size,C);
    };
    Part(0,0,.43,{.52,.216,.26},Russet);
    Part(.38,0,.48,{.21,.19,.284},Ivory);
    Part(.49,0,.71,{.25,.239,.228},Russet);
    Part(.69,0,.66,{.208,.142,.113},Ivory);
    Part(.877,0,.69,{.052,.065,.048},Socks);
    Part(-.72,0,.39,{.45,.14,.167},Russet);
    Part(-1.1,0,.38,{.169,.103,.13},Ivory);
    for(int K:{-1,1}){
        const double Reach=Pose.Bound?AnimalSkin::Motion.BoundReach:AnimalSkin::Motion.StepReach*K;
        auto Leg=[&](double Hip,double Swing,double Width){
            const auto Axis=(Up*.47-Ahead*Swing).GetSafeNormal();
            const auto Forward=FVector::VectorPlaneProject(Ahead,Axis).GetSafeNormal();
            const auto Centre=Base+(Ahead*(Hip+Swing*.5)+Side*(.115*K)+Up*.235)*Size;
            Life.Bud(Centre,Forward,Axis,FVector(Width,Width*.9,.255)*Size,Socks);
        };
        Leg(.33,Pose.Front*Reach,.08);
        Leg(-.32,Pose.Rear*Reach,.108);
        Part(.647,.163*K,.775,{.041,.043,.049},Socks);
        Life.Spire(Base+(Ahead*.416+Side*(.135*K)+Up*.823)*Size,(Up+Side*(.31*K)).GetSafeNormal(),.29*Size,.12*Size,Russet,4);
    }
}

void AGenesis::RenderLife()
{
    using namespace Biosphere;
    Planet::FChunk Life;
    const auto& State=Plot->Now;
    Life.CompactBuds=Altitude>AnimalSkin::CoastArt.DetailM;
    const int Estimate=State.Animals.Num()*(Life.CompactBuds?580:1500)+Plot->Plants.Num()*36;
    Life.V.Reserve(Estimate);Life.N.Reserve(Estimate);Life.UV.Reserve(Estimate);
    Life.C.Reserve(Estimate);Life.Tri.Reserve(Estimate*5);
    const auto* Last=!ReducedMotion&&TimeRate>0?Plot->Previous():nullptr;
    const double Mix=Last?Plot->PoseAlpha():1.;
    const double ReefTime=ReducedMotion?0.:(State.Ticks-1.+Mix)*Web.StepSeconds;
    const bool Coast=Plot->SeaFruit!=INDEX_NONE;
    for(int K=0;K<Plot->Reefs.Num();K++){
        const auto& Rock=Plot->Reefs[K];
        const auto Normal=Rock.Center.GetSafeNormal();
        const auto Base=Normal*(Radius()+Reading.Tide)-Plot->Centre;
        FVector X,Y;Normal.FindBestAxisVectors(X,Y);
        const double R=Rock.W;
        Life.Bud(Base,X,Normal,FVector(R,R,.58*R),{33,58,76});
        for(int J=0;J<6;J++){
            const auto D=X.RotateAngleAxis(137.5*J+K*73.,Normal);
            const auto At=Base+D*R*.44+Normal*R*.34;
            Life.Bud(At,D,Normal,FVector(.52,.49,.34)*R,J%2?FColor(65,92,106):FColor(79,116,115));
            for(int Q=0;Q<3;Q++){
                const auto Tip=At+(D*.37+X*(Q-1)*.17+Normal*.55)*R;
                Life.Limb(At,Tip,Normal,.067*R,.038*R,{163,51,38},5,{243,141,83});
                Life.Bud(Tip,D,Normal,FVector(.076)*R,{255,161,94});
            }
        }
    }
    if(Coast){
        const FColor Pearl(244,232,198),Foam(140,255,228),Petal(250,94,137);
        auto Ring=[&](FVector Mid,FVector Up,FVector Ray,double Radius,double Width,FColor Colour,int Segments){
            for(int I=0;I<Segments;I++){
                const auto A=Ray.RotateAngleAxis(I*360./Segments,Up);
                const auto B=Ray.RotateAngleAxis((I+.74)*360./Segments,Up);
                Life.Limb(Mid+A*Radius,Mid+B*Radius,Up,Width,Width*.54,Colour,4,Colour,4.,4.4,1.1);
            }
        };
        auto SurfacePoint=[&](const FSeedling& P){
            return P.Base-Plot->Centre+P.Base.GetSafeNormal()*(P.DepthM+FMath::Max(0.,Reading.Tide)+.086);
        };
        if(!CleanView&&!Plot->Notebook&&State.Samples[Plot->SeaFruit]>=Reef.Samples&&State.Gardens.Num()<Reef.MaxGardens){
            const int Site=Plot->ReefSite(Axis*(Radius()+Here.SurfaceHeight()));
            if(Site!=INDEX_NONE){
                const auto& H=Plot->Plants[Site];
                Ring(SurfacePoint(H),H.Base.GetSafeNormal(),H.Forward,.65,.045,Pearl,12);
            }
        }
        for(const auto& Bed:State.Gardens){
            const auto& H=Plot->Plants[Bed.Anchor];
            const auto Base=SurfacePoint(H);
            const auto Up=H.Base.GetSafeNormal();
            const double G=Bed.Growth();
            const double Span=.4+G*(Reef.ShelterM-.4);
            const double Sway=.05*FMath::Sin(2.*ReefTime);
            // Long fans spread into shallows. The perimeter is the actual safe radius.
            for(int I=0;I<18;I++){
                const double T=(I+.5)/18.;
                const auto Ray=H.Forward.RotateAngleAxis(I*137.508,Up);
                const auto Side=Up^Ray;
                const auto Root=Base+Ray*(Span*T*.83);
                const double Size=(.35+.8*G)*(1.-.52*T);
                const auto Stem=Root+(Up*.40+Ray*(.34+Sway))*Size;
                const auto Tone=Planet::Blend({106,49,126},Petal,T);
                Life.Bud(Root,Ray,Up,FVector(.44,.23,.15)*Size,{29,95,107});
                Life.Limb(Root,Stem,Side,.12*Size,.075*Size,Tone,6,Petal);
                for(int Sign:{-1,1}){
                    const auto Tip=Stem+(Side*(.30*Sign)+Ray*.24+Up*(.15+Sway))*Size;
                    Life.Limb(Stem,Tip,Up,.085*Size,.048*Size,Petal,5,Pearl);
                    Life.Bud(Tip,Ray,Up,FVector(.088)*Size,I%2?Pearl:Foam,4.,1.+G*1.8);
                }
            }
            Life.Bud(Base+Up*(.43+.48*G),H.Forward,Up,FVector(.14+.27*G),Pearl,4.,1.2+G*3.);
            if(G>=1.)Ring(Base,Up,H.Forward,Span,.026,Foam,38);
            if(Bed.Flash>0){
                const double Phase=1.-Bed.Flash/Reef.FlashS;
                if(!ReducedMotion){
                    const double Radius=Reef.PulseM*(1.-FMath::Square(1.-Phase));
                    Ring(Base+Up*.12,Up,H.Forward,FMath::Max(.23,Radius),.14*(1.-Phase),Foam,62);
                    Ring(Base+Up*.15,Up,H.Forward,FMath::Max(.18,Radius*.76),.068*(1.-Phase),Petal,44);
                    for(int J=0;J<32;J++){
                        const auto Ray=H.Forward.RotateAngleAxis(137.508*J,Up);
                        const auto At=Base+Ray*(Radius*(.37+.14*(J%5)))+Up*((1.+.14*(J%7))*FMath::Sin(Phase*UE_DOUBLE_PI));
                        Life.Bud(At,Ray,Up,FVector(.11,.11,.28)*(1.-Phase),J%2?Pearl:Foam,4.,6.);
                    }
                }
            }
        }
    }
    for(const auto& L:Plot->Ledges){
        const auto D=L.Base.GetSafeNormal();
        const auto Site=L.Base-Plot->Centre;
        const auto Across=D^L.Out;
        for(int I=0;I<8;I++){
            const double T=I/7.;
            const double Phase=L.Base.X*13.+I*2.61;
            const auto Stone=Planet::Blend({59,46,66},{161,120,88},.46+.36*FMath::Sin(Phase));
            Life.Bud(Site-D*(.34+T*FlightLaw.OutcropM)-L.Out*(.22*T),
                L.Out.RotateAngleAxis(24.*FMath::Cos(Phase),D),D,
                {1.04+.17*FMath::Cos(Phase),1.13+.17*FMath::Sin(Phase),.41},Stone);
            const auto Spur=L.Out.RotateAngleAxis(I*137.5,D);
            Life.Bud(Site-D*(1.82+.59*FMath::Sin(Phase))+Spur*.76,Spur,D,
                {.65,.64,1.13},I%3?Stone:FColor(76,99,61));
        }
        for(int I=0;I<27;I++){
            const auto Radial=Across.RotateAngleAxis(137.508*I,D);
            const auto Tangent=D^Radial;
            const auto At=Site+Radial*(.49+.06*FMath::Sin(double(I))) + D*(.13+.075*FMath::Cos(I*3.));
            Life.Limb(At-Tangent*.35,At+Tangent*.35,D,.054,.026,{103,57,32},5,{232,175,92});
        }
    }
    for(int I=0;I<Plot->Plants.Num();I++){
        const auto& Plant=Plot->Plants[I];
        const auto D=Plant.Base.GetSafeNormal();
        const auto Ahead=Plant.Forward;
        const int Local=DayWatch&&DayWatch->PlantIndex.IsValidIndex(I)?DayWatch->PlantIndex[I]:-1;
        const float Amount=Local>=0?float(DayWatch->Now.Forage[Local].Stock):State.Herbs[I].Food;
        const auto Base=Plant.Base-Plot->Centre;
        if(Plant.DepthM>0){
            for(int K=0;K<4&&Amount>.1*K;K++){
                const auto Blade=Ahead.RotateAngleAxis(99.*K,D);
                Life.Bud(Base+D*(Plant.DepthM+FMath::Max(0.,Reading.Tide)+.045)+Blade*.12,Blade,D,
                    FVector(.25,.083,.046)*FMath::Sqrt(Amount),K%2?FColor(62,157,111):FColor(124,195,89));
            }
            continue;
        }
        const bool Grain=Plant.Zone==EZone::Steppe||Plant.Zone==EZone::Delta;
        const Planet::FBramble Bush(D,Ahead,Plant.Height,Planet::MeadowCover(D*Radius(),uint32(Seed)));
        for(int K=0;K<5;K++){
            const double Growth=FMath::Clamp(Amount*5.-K,0.,1.);
            if(Growth<.035)break;
            const FVector Dir=Ahead.RotateAngleAxis(144*K,D);
            if(Grain)Life.Bud(Base+D*(.475+Plant.Height*.34)+Dir*.146,Ahead,D,
                FVector(.063,.063,.214)*Growth,Planet::FloraArt::Meadow.Wheat);
            else Life.Bud(Base+Bush.End(K)+Dir*(.068*Bush.Scale),Ahead,D,
                FVector(.070,.070,.08)*(Growth*Bush.Scale),Bush.Fruit());
        }
    }
    for(const auto& R:State.Scraps){
        const auto Normal=R.At.GetSafeNormal();
        const auto Base=Normal*(Radius()+Reading.Tide+.065)-Plot->Centre;
        FVector X,Y;Normal.FindBestAxisVectors(X,Y);
        const double Age=R.Age/double(Biosphere::Surf.TraceTicks);
        const double RadiusM=.12+1.42*Age;
        for(int J=0;J<3&&R.Food>0;J++){
            const auto Dir=X.RotateAngleAxis(137.5*J+38*Age,Normal);
            const auto At=Base+Dir*RadiusM*FMath::Sqrt((J+1.)/22.);
            Life.Bud(At,Dir,Normal,FVector(.11,.055,.046)*(1.-Age),FColor(186,154,123));
        }
    }
    // Survivors and births are ordered by ID. Merge with the existing
    // rewind sample once, never interpolate across a death or an ID change.
    const auto View=Camera->GetActorQuat().Inverse();
    const double Slope=FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
    int Cursor=0;
    for(int I=0;I<State.Animals.Num();I++){
        // A settled encounter indexes the range residents, not the shore or sky in this plot.
        if(DayWatch&&(!Migration||Migration->Year<=0)&&DayWatch->AnimalIndex.IsValidIndex(I)&&DayWatch->AnimalIndex[I]>=0)continue;
        auto A=State.Animals[I];
        // Use horizontal FOV only. Leave room for a wing, a wake, and
        // interpolated motion around the edge of the viewport.
        if(Coast){
            const auto Relative=View.RotateVector(A.Position-EyeMetres);
            if(Relative.X< -5.||FMath::Abs(Relative.Y)>Slope*FMath::Max(0.,Relative.X)+5.)continue;
        }
        if(Last){
            while(Cursor<Last->Animals.Num()&&Last->Animals[Cursor].Id<A.Id)++Cursor;
            if(Cursor<Last->Animals.Num()&&Last->Animals[Cursor].Id==A.Id){
                const auto& Old=Last->Animals[Cursor++];
                A.Position=FMath::Lerp(Old.Position,A.Position,Mix);
                A.Stride=FMath::Lerp(Old.Stride,A.Stride,float(Mix));
                A.Bend=int8(FMath::Lerp(double(Old.Bend),double(A.Bend),Mix));
                A.DepthM=FMath::Lerp(Old.DepthM,A.DepthM,float(Mix));
                const auto Normal=A.Position.GetSafeNormal();
                const double Arc=FMath::Atan2((Old.Heading^A.Heading)|Normal,Old.Heading|A.Heading);
                A.Heading=Old.Heading.RotateAngleAxisRad(Arc*Mix,Normal);
            }
        }
        FSwimPath Path;
        if(const auto* Motion=State.Motion.Find(A.Id)){
            Path=Motion->Path;
            if(Last)if(const auto* Old=Last->Motion.Find(A.Id)){
                for(int K=1;K<=FSwimPath::N;K++)Path.Lag[K]=FMath::Lerp(Old->Path.Lag[K],Path.Lag[K],float(Mix));
                Path.Stroke=FMath::Lerp(Old->Path.Stroke,Path.Stroke,float(Mix));
            }
        }else if(A.Stride>0)Path.Stroke=.87f;
        double Remnant=1.;
        if(A.Activity==EActivity::Struggle){
            if(const auto* Held=State.Motion.Find(A.Id))if(const auto* Captor=State.Motion.Find(Held->Owner)){
                const double Left=FMath::Clamp((Captor->Grip+1.-Mix)/Biosphere::Surf.HoldTicks,0.,1.);
                Remnant=FMath::Sqrt(Left);
                const auto Normal=A.Position.GetSafeNormal();
                const auto Centre=Normal*(Radius()+Reading.Tide+.075)-Plot->Centre;
                FVector X,Y;Normal.FindBestAxisVectors(X,Y);
                if(!ReducedMotion)for(int J=0;J<16;J++){
                    const double Phase=FMath::Frac(2.6*ReefTime+.37*J);
                    const auto Dir=X.RotateAngleAxis(137.5*J,Normal);
                    const auto At=Centre+Dir*(.19+Phase*.86)+Normal*(.38*FMath::Sin(PI*Phase));
                    Life.Bud(At,Dir,Normal,FVector(.09,.052,.061)*(1.-Phase),{203,248,255});
                }
            }
        }
        if(A.Activity==EActivity::Struggle&&!ReducedMotion)
            A.Heading=A.Heading.RotateAngleAxis(19.*FMath::Sin(24.*ReefTime),A.Position.GetSafeNormal());
        if(A.Mode!=ELocomotion::Swimmer&&A.Activity==EActivity::Watch&&!ReducedMotion)
            A.Heading=A.Heading.RotateAngleAxis(24.*FMath::Sin(ReefTime*4.+A.Id),A.Position.GetSafeNormal());
        if(Coast&&A.DepthM>0&&A.Stride>0&&!ReducedMotion&&
           (A.Activity==EActivity::Flee||A.Activity==EActivity::Burst||A.Activity==EActivity::School)){
            const auto Up=A.Position.GetSafeNormal();
            const auto Mid=A.Position-Plot->Centre+Up*(A.DepthM+FMath::Max(0.,Reading.Tide)+.05);
            const auto Side=Up^A.Heading;
            const double Size=A.Hunter?1.24:.8;
            for(int Sign:{-1,1}){
                const auto From=Mid+Size*(A.Heading*.28+Side*(Sign*.14));
                const auto To=Mid+Size*(-A.Heading*(.89+.08*FMath::Sin(ReefTime*5.+A.Id))+Side*(Sign*.49));
                Life.Limb(From,To,Up,.026,.004,{196,239,240},4,{75,178,190});
            }
        }
        DrawSmall(Life,A,Plot->Centre,EncounterScale(A)*Remnant,false,Radius()+Reading.Tide,ReefTime,
            FVector::DistSquared(A.Position,EyeMetres)>FMath::Square(AnimalSkin::CoastArt.DetailM),Plot->Rig(A),Path,Plot->Skeleton&&A.Hunter,State.Injuries.Find(A.Id),BloodView);
    }
    if(Life.V.IsEmpty())Wildlife->ClearAllMeshSections();
    else Wildlife->CreateMeshSection(0,Life.V,Life.Tri,Life.N,Life.UV,Life.C,{},false);
}

// Clip only the low stalking pose into thin bands in camera space. Matching
// bands across every layer leave real gaps through overlapping fur and limbs.
// The existing opaque animal shader still handles daylight, weather and night.
static void StalkingPose(const Planet::FChunk& Source,Planet::FChunk& Out,FVector Eye,const FQuat& View)
{
    const auto& Law=Biosphere::Foraging;
    const FVector Forward=View.GetAxisX(),Up=View.GetAxisZ();
    struct FEdgePoint {FVector P,N;FVector2D Tex;double Depth,Height;};
    TArray<FEdgePoint> Corners;
    Corners.Reserve(Source.V.Num());
    for(int I=0;I<Source.V.Num();I++){
        const FVector Offset=Source.V[I]-Eye;
        Corners.Add({Source.V[I],Source.N[I],Source.UV[I],Offset|Forward,(Offset|Up)/Law.BandSlope});
    }
    auto Slice=[](const FEdgePoint* In,int Number,FEdgePoint* OutPoints,double Edge,bool Above){
        int Written=0;
        for(int I=0;I<Number;I++){
            const auto& A=In[I];
            const auto& B=In[(I+1)%Number];
            const double DA=A.Height-Edge*A.Depth,DB=B.Height-Edge*B.Depth;
            if((DA>=0)==Above)OutPoints[Written++]=A;
            if((DA>=0)==(DB>=0))continue;
            const double T=DA/(DA-DB);
            OutPoints[Written++]={FMath::Lerp(A.P,B.P,T),FMath::Lerp(A.N,B.N,T),FMath::Lerp(A.Tex,B.Tex,T),
                FMath::Lerp(A.Depth,B.Depth,T),FMath::Lerp(A.Height,B.Height,T)};
        }
        return Written;
    };
    for(int I=0;I<Source.Tri.Num();I+=3){
        const FEdgePoint Face[]={Corners[Source.Tri[I]],Corners[Source.Tri[I+1]],Corners[Source.Tri[I+2]]};
        if(FMath::Min3(Face[0].Depth,Face[1].Depth,Face[2].Depth)<=Biosphere::NurseryLaw.ClearanceM)continue;
        const double A=Face[0].Height/Face[0].Depth,B=Face[1].Height/Face[1].Depth,C=Face[2].Height/Face[2].Depth;
        const double Limit=1./Law.BandSlope;
        const int First=FMath::FloorToInt(FMath::Max(-Limit,FMath::Min3(A,B,C)));
        const int Last=FMath::FloorToInt(FMath::Min(Limit,FMath::Max3(A,B,C)));
        for(int K=First;K<=Last;K++){
            FEdgePoint Bottom[4],Strip[5];
            const int N=Slice(Face,3,Bottom,K,true);
            const int M=Slice(Bottom,N,Strip,K+Law.Alpha,false);
            if(M<3)continue;
            const int Start=Out.V.Num();
            for(int J=0;J<M;J++){
                const auto& V=Strip[J];
                Out.Vertex(V.P,V.N.GetSafeNormal(),Source.C[Source.Tri[I]],V.Tex.X,V.Tex.Y);
            }
            for(int J=2;J<M;J++)Out.Face(Start,Start+J,Start+J-1);
        }
    }
}

bool PrepareHerdSkins()
{
    // No UObjects in the skin builder. Start while the orbit is still on screen.
    static const auto Warmup=UE::Tasks::Launch(UE_SOURCE_LOCATION,[]{AnimalSkin::HerdSkins();});
    return Warmup.IsCompleted();
}
void AGenesis::RenderMigration()
{
    const int LastCount=WalkerCount;
    WalkerCount=HerdDrawn=HerdReview=HerdTriangles=0;
    HerdDepth.Reset();HerdFaces.Reset();
    if(Air)Air->SetVectorParameterValue(TEXT("FootA"),FLinearColor::Black);
    ON_SCOPE_EXIT{for(int I=WalkerCount;I<LastCount;I++)Walkers[I]->SetVisibility(false);};
    using namespace Biosphere;
    const auto& R=RangeRules;
    const FVector Foot=Axis*(Radius()+Here.SurfaceHeight());
    const bool Visible=Migrants&&Migrants->IsVisible();
    // Neither the hand nor a moving waterline changes the dry bank. Keep the
    // stationary mesh and its shadow through paused pickups and pours.
    if(Visible&&Gardening&&GardenView==Botany::EView::Lake&&GardenPaused&&
        Crossing==0.&&GroveBank==Bank&&Foot.Equals(HerdOrigin,.00001))return;
    KinMarker=FVector::ZeroVector;
    if(Visible){
        Migrants->SetVisibility(false);
        ShadowAnchor=FVector::ZeroVector;
    }
    if(!Migration||InSystem||Comparing||Inspect>=0)return;
    if(Altitude>R.WatchRadiusM){
        if(Follow>=0&&(Descending||ReturnPhase>=0)&&FApp::CanEverRender()&&PrepareHerdSkins())
            AnimalSkin::HerdSkins().Warm(*this);
        return;
    }
    Planet::FChunk Solid,Veil;
    struct FTrack { FVector Root,Forward; };
    TArray<FTrack,TInlineAllocator<16>> Tracks;
    const auto Look=Camera->GetActorForwardVector();
    const auto* Branch=Radiation?&Radiation->Branches[Radiation->Selected]:nullptr;
    const auto& Rules=Botany::Evolution;
    const auto& Race=Botany::Rivals;
    const bool Duel=Branch&&Radiation->Paired;
    const auto* Den=PackHistory.Get();
    // Leader display of the last completed window, separate from the hunt rolls.
    const int Hunter=Duel&&!Radiation->Original&&Branch->Contact&&Branch->Leader>=0&&Branch->Pack.Leader>=0?
        Radiation->DisplayLead:0;
    // Close tracking can put a paused herd between the lens and a tiny subject.
    // Omit only the overlapping render instances. The herd stays in place.
    const bool Following=Gardening&&GardenView==Botany::EView::Pond&&PondLens.Approach>0.;
    const FVector Focus=Following?ShorePose(Bank).Footing:Foot;
    // Resolve the actual grips after their carriers regardless of roster order.
    TMap<int,FVector> Jaws;
    TArray<int,TInlineAllocator<4>> Held;
    auto Draw=[&](const FCrossing& Route,const FPassage& H,int Begin,int End,const FWinterFrame* Range=nullptr,bool Payload=false){
        const FVector Diet=!Den&&!Branch&&!H.Shore?AnimalSkin::RangeDiet(*this,Route):FVector::ZeroVector;
        for(int Id=Begin;Id<End;Id++){
            if(!Range&&!Branch&&!DayWatch&&!H.Shore&&!Route.Present(Id))continue;
            if(DayWatch&&!Den&&DayWatch->Now.Life[Id].Slot==INDEX_NONE)continue;
            FTraveller A;
            const bool Canid=(Duel&&Id==1)||(Den&&Den->Generation>0);
            const double Side=Canid?-1.:1.;
            const bool Initiator=Hunter==Side;
            double Pounce=0,Lift=0,Bound=0;
            if(Duel){
                const double Phase=FMath::Fmod(Radiation->Time/Race.PeriodSeconds,1.);
                const double Start=Initiator?.15:.27;
                if(Hunter&&!ReducedMotion){
                    const double In=FMath::SmoothStep(Start,.43,Phase);
                    const double Out=FMath::SmoothStep(.46,.81,Phase);
                    Pounce=In-Out;
                    Bound=FMath::Sin(PI*Pounce);
                    Lift=Bound*(Initiator?.37:.17);
                }
                const double Shift=Pounce*(Initiator?Race.ChargeM:-Race.DodgeM);
                const FVector Spot=(HomeAxis+East*(Side*(Shift-Race.GapM)/Radius())).GetSafeNormal();
                const FVector Facing=(Side*East-North*(.29+.13*FMath::Sin(Phase*2.*PI))).GetSafeNormal();
                A={Spot*(Radius()+Sample(Spot).Height+Lift),Facing,1.,2.*PI*Phase+Id*.8,Id,Canid};
            }else if(Branch){
                const double Phase=Radiation->Time*2.*UE_DOUBLE_PI/Rules.DisplaySeconds;
                A={HomeAxis*(Radius()+Sample(HomeAxis).Height),
                    (East-North*(.32+.24*FMath::Sin(.43*Phase))).GetSafeNormal(),1.,Phase,Id,false};
            }else if(Den)A=Den->Pose(*this,Id);
            else if(DayWatch)A=DayWatch->Pose(*this,Id);
            else{
                A=Route.Member(*this,H,Id);
                if(Range&&Migration->Winter->River)A=Migration->Winter->River->Member(*this,A);
            }
            const auto* Actor=DayWatch&&!Den?&DayWatch->Now.Life[Id]:nullptr;
            auto& Batch=Actor&&Actor->Act==EAct::Creep&&Camera?Veil:Solid;
            if(Actor&&Actor->Grip>=0&&Actor->Act!=EAct::Carry){
                if(!Payload){Held.Add(Id);continue;}
                if(const auto* Jaw=Jaws.Find(Id))
                    A.Position=Foot+*Jaw-(A.Forward+A.Position.GetSafeNormal())*(A.Scale*Mouth.ScruffShare);
            }
            if(Actor&&Actor->Local()){
                if(Actor->Act==EAct::Dead&&Actor->Meat<=0)continue;
                FAnimal Small{};
                if(Migration->Year>0){
                    if(!Route.TrailMember(*this,H,Actor->PlotSlot,Small)||Small.Id!=uint32(Actor->Slot))continue;
                }else{
                    if(!Plot||!Plot->Now.Animals.IsValidIndex(Actor->PlotSlot))continue;
                    Small=Plot->Now.Animals[Actor->PlotSlot];
                }
                Small.Activity=Actor->Act==EAct::Held&&Actor->Mother!=Actor->Grip?EActivity::Struggle:
                    Actor->Grip>=0?EActivity::Watch:Actor->Speed>NurseryLaw.Walk?EActivity::Burst:Actor->Speed>0?EActivity::Explore:
                    Actor->Act==EAct::Feed||Actor->Act==EAct::Graze?EActivity::Feed:
                    Actor->Act==EAct::Rest?EActivity::Rest:EActivity::Watch;
                Small.Position=A.Position;Small.Heading=A.Forward;Small.Stride=Actor->Stride/UE_DOUBLE_PI;
                Small.Rest=Actor->Speed>0?0.f:1.f;
                if(Actor->Act==EAct::Carry)Jaws.Add(Actor->Grip,A.Position-Foot+
                    (A.Forward*Mouth.ReachM+A.Position.GetSafeNormal()*Mouth.GripHeightM)*Actor->Scale);
                DrawSmall(Batch,Small,Foot,Actor->Scale,Actor->Trauma.State()>=EAwareness::Unconscious,0.,ReducedMotion?0.:DayWatch->Seconds);
                continue;
            }
            const double View=FVector::Dist(A.Position,EyeMetres);
            if(View>R.WatchRadiusM||A.Position.Size()<=Radius())continue;
            if(Following&&FMath::PointDistToSegment(A.Position,Foot,Focus)<Primordial::TravelLaw.HerdClearanceM)continue;
            const FVector Z=A.Position.GetSafeNormal(),X=A.Forward,Y=Z^X;
            Batch.CompactBuds=&Batch==&Veil||(!Branch&&!H.Shore&&View>R.DetailM*.5);
            const bool Wolf=A.Wolf;
            const auto* Family=H.Shore&&!Wolf?&Forest->Now.Herd:nullptr;
            const auto* KinElk=Family?&Forest->Ledger[Family->First+Id]:nullptr;
            if(Canid&&!Den){
                if(Radiation->Original||!Radiation->Elapsed)KinElk=&Radiation->WolfAncestor;
                else if(Branch->Pack.Leader>=0)KinElk=&Radiation->WolfPortrait;
                else continue;
            }else if(Branch){
                if(Radiation->Original||!Radiation->Elapsed)KinElk=&Radiation->Ancestor;
                else if(Branch->Leader>=0)KinElk=&Radiation->Portrait;
                else continue;
            }
            const double Size=KinElk?KinElk->Scale()*(Canid?Race.WolfScale:1.):A.Scale;
            if(Family&&Family->Focus==Family->First+Id)KinMarker=A.Position+Z*(Size*3.3);
            const auto Base=A.Position-Foot-Z*.04;
            const bool Evolved=Branch||(Den&&Den->Generation);
            const auto Anatomy=Den&&Den->Generation?Den->History[Den->Generation].Pack[Den->Selected].Body():
                Branch?KinElk->Body:Botany::FAnatomy{};
            const double Frost=Evolved?FMath::SmoothStep(.23,.88,double(Anatomy.Coat)):0.;
            const double Sail=Evolved?FMath::SmoothStep(.16,.9,double(Anatomy.Fin)):0.;
            const double Jaw=Evolved?FMath::SmoothStep(.22,.92,double(Anatomy.Jaw)):0.;
            const double Crown=Evolved?FMath::SmoothStep(.31,.91,double(Anatomy.Crown)):0.;
            auto Tint=[&](FColor Original,FColor Ice,FColor Flame,FColor ForestHue){
                if(!Evolved)return Original;
                auto Color=FMath::Lerp(FLinearColor(Original),FLinearColor(Ice),float(Frost));
                Color=FMath::Lerp(Color,FLinearColor(Flame),float(Sail));
                return FMath::Lerp(Color,FLinearColor(ForestHue),float(Crown)).ToFColorSRGB();
            };
            const float Silver=Den&&!Den->Generation&&Den->OnStage(Id)<2?DenLaw.SilverShare*
                FMath::SmoothStep(DenLaw.SilverStart,1.f,float(Den->Year)/FMath::Max(1,Den->Death)):0.f;
            const FColor Coat=Silver>0?FMath::Lerp(FLinearColor(R.Wolf),FLinearColor(R.Cream),Silver).ToFColorSRGB():R.Wolf;
            const FColor Pelt=Canid||Wolf?Coat:FMath::Lerp(FLinearColor(Botany::Kin.Bronze),
                FLinearColor(Botany::Kin.Sand),KinElk?KinElk->Thrift:A.Thrift).ToFColorSRGB();
            const FColor Hide=Canid?Tint(Pelt,{35,17,86},{92,8,35},{30,22,65}):Tint(Pelt,{70,150,214},{239,58,9},{5,97,69});
            const FColor Chest=Canid?Tint({202,196,193},{155,138,242},{255,168,59},{174,165,228}):Tint(Wolf?FColor(176,187,210):R.Cream,{243,254,255},{255,214,110},{242,209,136});
            const FColor Dark=Canid?FColor(6,4,21):Tint(Wolf?FColor(26,28,54):FColor(74,31,21),{8,14,56},{77,4,31},{3,26,33});
            const FColor Jewel=Canid?FColor(255,69,30):Tint({255,200,125},{86,247,255},{255,224,66},{132,255,164});
            const FColor Ink(15,11,23);
            auto Point=[&](double U,double V,double W){return Base+(X*U+Y*V+Z*W)*Size;};
            auto Form=[&](FVector Where,double L,double B,double T,FColor Color){
                Batch.Bud(Where,X,Z,FVector(L,B,T)*Size,Color,2.05);
            };
            auto Bone=[&](FVector From,FVector To,double Thick,FColor Color,double Radiance=0.){
                const FVector Up=(To-From).GetSafeNormal();
                Batch.Bud((To+From)*.5,(Y^Up).GetSafeNormal(),Up,
                    FVector(Thick*Size,Thick*Size,FVector::Dist(From,To)*.62),Color,2.05,Radiance);
            };
            const bool Regional=!Evolved&&!H.Shore&&!Wolf;
            const auto Health=Range?FVitalBody{}:Actor?Actor->Body:
                Regional&&!Route.Patients.IsEmpty()?Route.Health(Id,SystemDays,Poses[ActiveWorld].YearDays):FVitalBody{};
            if(!Den&&!Branch&&!H.Shore){
                if(!Actor&&Health.Expired)continue;
                const double Depth=(A.Position-EyeMetres)|Look;
                if(Depth+4.<View*.51)continue;
                const double Year=Poses[ActiveWorld].YearDays;
                const auto* Kid=Wolf||Actor||Range?nullptr:Route.Child(Id,SystemDays,Year);
                const bool LiveWolf=Wolf&&!Actor&&!Range&&!H.Shore&&!Branch&&Route.Life.Wolves.IsValidIndex(Id-Route.Members);
                const bool SelectedWolf=LiveWolf&&WolfLens&&Migration->Tracks.IsValidIndex(Follow)&&
                    &Route==&Migration->Tracks[Follow]&&Id-Route.Members==FollowedWolfSlot();
                const float Young=LiveWolf?1.f-FMath::Clamp(float(Route.Life.Step-Route.Life.Wolves[Id-Route.Members].Born)/Pasture.AdultSteps,0.f,1.f):
                    Actor?float(Id==FFirstDay::Calf):Kid?1.-FMath::SmoothStep(0.,FamilyRules.MatureYears,(SystemDays-Kid->Born)/Year):
                    !Wolf&&Size<RangeRules.CrownSize?1.f:0.f;
                double HandlingS=-1;
                FVector Socket=A.Position-Foot+(X*Mouth.ReachM+Z*Mouth.GripHeightM)*A.Scale;
                const int HeldId=Actor&&Actor->Act==EAct::Carry?Actor->Grip:INDEX_NONE;
                FVector Pin{};
                bool Contact=false;
                const auto& Trail=Route.Life.Trail;
                const int HunterSlot=Trail.Small.Num()+Id-Route.Members;
                const FTrailMove* Path=nullptr;
                if(LiveWolf&&Trail.Moves.IsValidIndex(HunterSlot)&&Trail.Moves[HunterSlot].Id==Route.Life.Wolves[Id-Route.Members].Id){
                    Path=&Trail.Moves[HunterSlot];
                    const auto& M=Trail.Moves[HunterSlot];
                    const double Since=Trail.Seconds-M.Until;
                    if(M.Target>=0&&Since>=-BiteRule.Windup&&Since<Web.FeedDelayS+BiteRule.Recovery&&
                       (Since<0||M.Meal)){
                        FAnimal B{};
                        if(Route.TrailMember(*this,H,M.Target,B)){
                            const double Gap=FVector::Dist(A.Position,B.Position);
                            const double Close=SmallBiteM(A.Scale,EncounterScale(B))+M.Velocity.Size()*BiteRule.Windup;
                            if(Gap<=Close){
                                const double Lower=FMath::SmoothStep(-BiteRule.Windup,0.,Since);
                                const double RaiseHead=FMath::SmoothStep(double(Web.FeedDelayS),Web.FeedDelayS+BiteRule.Recovery,Since);
                                HandlingS=Lower*(1.-RaiseHead)/NurseryLaw.HeadRate;
                                Pin=B.Position-Foot+B.Position.GetSafeNormal()*EncounterScale(B)*GripLaw.LiftM;
                                Contact=true;
                            }
                        }
                    }
                }
                if(AnimalSkin::HerdSkins().Draw(*this,Actor?Id<=FFirstDay::Dam:PatientSlot==Id||SelectedWolf,Batch,A,Health,Actor,A.Position-Foot,X,Y,Z,View,Young,AnimalSkin::Express(A,Route,Kid,Diet,Hide,Young,Range?(Wolf?Range->Ruff:Range->Fur):-1.f),HerdReview,HandlingS,Path,Trail.Seconds,HeldId>=0?&Socket:nullptr,Contact?&Pin:nullptr)){
                    if(HeldId>=0)Jaws.Add(HeldId,Socket);
                    ++HerdDrawn;
                    if(!ReducedMotion&&View<16.&&Tracks.Num()<16)
                        Tracks.Add(FTrack{A.Position-Foot,X});
                    if(!Actor&&FamilyRoot<0&&PatientSlot==Id&&Regional)
                        Batch.Spire(Point(0,0,3.),-Z,.31,.13,FColor(255,206,64),6);
                    if(Health.Blessed)Form(Point(.2,0,1.38),.18,.15,.08,FColor(255,205,62));
                    continue;
                }
            }
            const auto* Subject=Actor;
            const double Stumble=Subject&&Subject->Trauma.State()==EAwareness::Staggered?
                FMath::Min(1.,Subject->Trauma.Stagger/TraumaLaw.StaggerS):0.;
            const double Fold=Subject?FMath::Max3(Subject->Down,Stumble*.55,Subject->Act==EAct::Creep?Foraging.Crouch:0.):0.;
            const double Strike=Subject&&Subject->Opponent>=0&&!ReducedMotion?
                FMath::Sin(UE_DOUBLE_PI*.5*Subject->Windup/Subject->Attack().Windup):0.;
            const double Gait=Den?0.:Subject?FMath::Min(1.,Subject->Speed):Duel?Bound:Evolved?0.:H.Shore?H.Speed:Health.Walk;
            const double Wave=Gait*FMath::Sin(A.Stride),Bob=.045*Wave*Wave;
            const double Breath=Evolved||Den?.032*FMath::Sin(A.Stride):0.;
            const double Body=(Wolf?.77:1.23)*(1.-.61*Fold)+Bob+Breath+(Evolved?(Anatomy.Leg-.35)*.86:0.);
            const double Long=Canid?.77+.17*Jaw:Wolf?.64:.93+Jaw*.33;
            Form(Point(0,0,Body),Long,Canid?.28+.06*Frost:Wolf?.237:.346+.10*Frost,Canid?.33+.04*Frost:Wolf?.28:.42+.13*Frost,Hide);
            if(Subject&&View<R.DetailM){
                // Follow the ellipsoid and breathing pose. A spotted calf and dark saddle
                // keep family members readable when they turn across the camera.
                if(Id==FFirstDay::Calf){
                    for(int Flank:{-1,1})for(int Spot=0;Spot<9;Spot++){
                        const double U=(Spot-4)*.14;
                        const double W=.09+(Spot%3)*.078;
                        const double Offset=.346*FMath::Sqrt(1.-FMath::Square(U/Long)-FMath::Square(W/.42));
                        Form(Point(U,Flank*Offset,Body+W),.072,.047,.053,Chest);
                    }
                }else if(Wolf){
                    for(int Tuft=0;Tuft<6;Tuft++){
                        const double U=.42-.15*Tuft;
                        const double W=Body+.255*FMath::Sqrt(1.-FMath::Square(U/Long));
                        Form(Point(U,0,W),.144,.103,.065,Dark);
                    }
                }
            }
            if(Regional&&FamilyRoot<0&&PatientSlot==Id&&Migration->Tracks.IsValidIndex(Follow)&&(&Route==&Migration->Tracks[Follow])){
                const auto Tip=Point(0,0,Body+2.58);
                Batch.Spire(Tip,-Z,.31,.13,FColor(255,206,64),6);
            }
            if(Health.Blessed)Form(Point(.2,0,Body+.43),.18,.15,.08,FColor(255,205,62));
            if(View>230)continue;
            const bool Downed=Subject&&Subject->Trauma.State()>=EAwareness::Unconscious;
            const double Browse=Den?.14+.12*FMath::Cos(A.Stride):Subject?FMath::Min(1.,.91*Subject->Head+(Downed?1.:.82)*Fold+.36*Strike):Evolved?0.:(1.-Gait)*FMath::SmoothStep(-.3,.9,FMath::Sin(Id*2.3+(ReducedMotion?0.:GardenSeconds)));
            const double Dip=Evolved?.14*FMath::Square(FMath::Cos(A.Stride))+Pounce*(Initiator?.22:-.09):0.;
            const double Head=Canid?Body+.39+Breath-Dip*.68:Evolved?Body+.81+Breath-Dip-.39*Jaw:(Wolf?1.:2.04)+Bob*1.3-Browse*(Wolf?.46:1.48);
            const double Nose=Canid?Long+.27+.08*Pounce:Evolved?Long+.12+.22*Jaw+Dip*.5:(Wolf?.84:1.05)+Browse*.19;
            const auto Skull=Point(Nose,0,Head);
            Bone(Point(Long*.48,0,Body),Skull,.267,Dark);
            Form(Skull,.31,.199,.261,Hide);
            if(View>R.DetailM*1.9)continue;
            const auto Snout=Point(Nose+.26,0,Head-.105-Browse*.16);
            Form(Snout,Canid?.31:.24,.151,.149,Chest);
            Form(Snout+X*(Canid?.254:.168)*Size,.111,.139,.109,Ink);
            Form(Point(-Long*.78,0,Body+.058),.261,.269,.286,Chest);
            if(!Canid)Bone(Point(-Long*.8,0,Body+.104),Point(-Long*(Wolf?1.96:1.14),Wave*.145,Body-.225),Wolf?.118:.093,Hide);
            if(Canid){
                // Wolves express the same thermal and defence traits in the
                // brush, ear fans, neck ruff and overlapping dorsal spines.
                Form(Point(.48,0,Body+.06),.42,.31,.395,Hide);
                FVector Joint=Point(-.65,0,Body+.05);
                for(int J=1;J<=10;J++){
                    const double T=J*.1;
                    const auto Tip=Point(-.65-1.04*T,.12*T*FMath::Sin(A.Stride),Body+.05-.36*FMath::Sin(PI*T)+
                        (.26+.22*FMath::Sin(A.Stride)-.26*Pounce)*T);
                    const double Width=.088+(.09+.06*Frost)*FMath::Sin(PI*T);
                    Batch.Limb(Joint,Tip,Y,Width*Size,(J==10?.012:Width)*Size,J>7?Chest:Hide,7,J==10?Jewel:J>6?Chest:Hide,2.05);
                    Joint=Tip;
                }
            }else if(Evolved){
                // Tail and heat sail follow the same spine as the legs and coat.
                const double Plume=FMath::Max(Frost,Sail);
                Form(Point(.47,0,Body+.09),.44,.355+.1*Frost,.44+.13*Frost,Hide);
                Bone(Point(.62,0,Body-.11),Point(Nose+.08,0,Head-.155),.18,Chest);
                if(Plume>.01){
                    FVector Prev=Point(-Long*.74,0,Body+.1);
                    for(int I=1;I<=9;I++){
                        const double T=I/9.;
                        auto Tip=Point(-Long*.74-Plume*1.47*T,T*.18*FMath::Sin(A.Stride-T),
                            Body+.1-Plume*(.44*FMath::Sin(3.6*T)-T*.2*FMath::Sin(A.Stride)));
                        Bone(Prev,Tip,Plume*(.10+.125*FMath::Sin(PI*T)),I>7?Chest:I%3?Hide:Dark);
                        Prev=Tip;
                    }
                }
                if(Sail>.01){
                    for(int I=0;I<=12;I++){
                        const double T=I/12.,Arc=FMath::Sin(T*PI);
                        const double U=.76-1.52*T;
                        const auto Root=Point(U,0,Body+.21);
                        const auto Tip=Point(U-Sail*(.4+.49*T),Sail*.09*FMath::Sin(A.Stride+T*3),
                            Body+.23+Sail*(.3+Arc*1.02));
                        Bone(Root,Tip,.141*Sail,I%3?FColor(205,8,24):Dark);
                        Bone(FMath::Lerp(Root,Tip,.69),Tip,.15*Sail,I%3?Chest:Jewel,.45);
                    }
                }
            }
            for(int K:{-1,1}){
                const auto Ear=Point(Nose-.094,.14*K,Head+.159);
                if(Canid){
                    const auto EarTip=Ear+Size*(Z*(.31+.22*Sail)+Y*K*(.09+.21*Sail)-X*(.18+.2*Pounce));
                    Batch.Limb(Ear,EarTip,Y,.129*Size,.006*Size,Dark,5,Chest,2.05);
                    Batch.Limb(Ear+Y*K*.045*Size,EarTip,Y,.087*Size,.002*Size,Jewel,5,Dark,2.05);
                }else Batch.Spire(Ear,(Z+Y*(K*.59)-X*.41).GetSafeNormal(),.276*Size,.112*Size,Hide,5);
                if(View<R.DetailM){
                    Form(Point(Nose+.137,.175*K,Head+.054),.051,.037,.062,Ink);
                    Form(Point(Nose+.155,.197*K,Head+.077),.017,.013,.017,FColor::White);
                    if(Evolved){
                        const double Shine=.61+.28*FMath::Sin(A.Stride*2.);
                        auto Spike=[&](FVector From,FVector To,double Width,FColor Start,FColor Tip,double Glow){
                            Batch.Limb(From,To,Y,Width*Size,.003*Size,Start,7,Tip,2.05,0.,Glow);
                        };
                        Bone(Point(Nose-.14,.167*K,Head-.01),Point(Nose+.11,.177*K,Head+.117),.041,Dark);
                        Batch.Bud(Point(Nose+.145,.207*K,Head+.059),X,Z,FVector(.033,.016,.033)*Size,Jewel,2.05,Shine);
                        if(Canid){
                            const double Growth=Den?FMath::SmoothStep(0.f,DenLaw.CrestSpread,
                                FMath::Max3(FMath::Abs(Anatomy.Leg-Race.Hunters.Start.Leg),FMath::Abs(Anatomy.Coat-Race.Hunters.Start.Coat),
                                FMath::Abs(Anatomy.Crown-Race.Hunters.Start.Crown))):1.;
                            const double Crest=Growth*(.14+.45*Anatomy.Crown+.22*Frost);
                            for(int J=0;J<=9;J++){
                                const double T=J/9.;
                                const auto Root=Point(.79-1.35*T,K*.115,Body+.23);
                                const auto Tip=Root+Size*((-X*.73+Z*(1.-T*.6))*Crest+Y*(K*.09));
                                if(Growth>0)Spike(Root,Tip,.121*Growth,Hide,J%3?Chest:Jewel,J%3?.08:Shine);
                                const auto Band=Point(.7-1.28*T,K*.235,Body+.126);
                                Spike(Band,Band+Size*(-X*.29+Y*(K*.066)-Z*(.14+.21*Frost)),
                                    .096*Growth,Dark,J%3?Hide:Chest,.08);
                            }
                            for(int J=0;J<4;J++){
                                const auto Ruff=Point(Nose-.164,K*.121,Head+.1-J*.075);
                                Spike(Ruff,Ruff+Size*(-X*.39+Y*(K*.17)-Z*(.10+.04*J)),.115,Hide,Chest,.09);
                            }
                            Form(Point(Nose+.24,.066*K,Head-.20-Pounce*.047),.28,.063,.082,Dark);
                            Spike(Point(Nose+.35,.141*K,Head-.115),Point(Nose+.33,.153*K,Head-.15-.24*Jaw),
                                .061,Chest,FColor::White,.15);
                        }else for(int J=0;J<7;J++){
                            const double U=J/6.;
                            Bone(Point(-.69+U*1.25,(.235+.09*Frost)*K,Body+.19+.07*Frost),
                                Point(-.54+U*1.19,(.34+.09*Frost)*K,Body+.06-.12*(J%2)),.038+.025*Jaw,J%2?Chest:Dark);
                        }
                        if(!Canid&&Jaw>.01){
                            Form(Point(Nose+.18,.107*K,Head-.19),.23,.107,.128,Dark);
                            Spike(Point(Nose+.33,.144*K,Head-.133),
                                Point(Nose+.26,.19*K,Head-.13-Jaw*.44),.079*Jaw,Chest,FColor::White,.23);
                        }
                        if(!Canid&&Frost>.01)for(int J=0;J<14;J++){
                            const double T=J/13.;
                            const auto Mane=Point(1.4-T*1.57,K*(.13+.15*T),Body+.51-.22*T);
                            Spike(Mane,Mane+Size*Frost*(-X*(.37+.29*T)+Y*(K*.18)+Z*(.22+.34*FMath::Sin(PI*T))),
                                Frost*.193,Dark,J%3?Chest:Jewel,J%3?.1:Shine);
                            const auto Ruff=Point(1.21-T*1.8,K*.297,Body+.15);
                            Spike(Ruff,Ruff+Size*Frost*(-X*.38+Y*(K*.17)-Z*(.44+.16*(J%2))),Frost*.17,Hide,Chest,.1);
                        }
                        if(!Canid&&Anatomy.Crown>.11){
                            const double Reach=.21+.86*Anatomy.Crown;
                            auto Previous=Point(Nose-.065,.098*K,Head+.146);
                            for(int J=1;J<=6;J++){
                                const double T=J/6.;
                                const auto Next=Point(Nose-.065-Reach*1.15*T*T,(.098+Reach*.53*T)*K,
                                    Head+.146+Reach*(.89*T+.13*FMath::Sin(PI*T)));
                                Bone(Previous,Next,(.071-.035*T)*Reach,J%2?Dark:Chest,.09);
                                if(J%2||Crown>.45){
                                    const auto Tip=Next+Size*Reach*(X*(.27-.45*T)+Y*(K*.137)+Z*(.26+.21*Crown));
                                    Spike(Next,Tip,Reach*.061,Chest,Jewel,Shine*1.5);
                                    if(Crown>.45)Spike((Next+Tip)*.5,Tip+Size*X*.21*Crown,.036,Chest,Jewel,Shine);
                                }
                                Previous=Next;
                            }
                        }
                    }else if(!Wolf&&(Actor?Actor->Crown>0:!DayWatch&&A.Crowned)){
                        const auto Root=Point(Nose-.07,.096*K,Head+.17);
                        const auto Fork=Point(Nose-.282,.43*K,Head+.61);
                        const FColor Horn(251,193,103);
                        // Local stride phases a bioluminescent flush up the antlers.
                        const double Shine=.78+.22*FMath::Sin(.09*A.Stride+Id*2.71);
                        Bone(Root,Fork,.061,Horn,Shine*.36);
                        Bone(Fork,Point(Nose-.464,.52*K,Head+.91),.035,Horn,Shine);
                        Bone(Fork,Point(Nose-.03,.466*K,Head+.87),.032,Horn,Shine);
                        Bone((Root+Fork)*.5,Point(Nose+.147,.311*K,Head+.66),.031,Horn,Shine*.8);
                    }
                }
                for(int Leg:{-1,1}){
                    const double U=Long*.62*Leg+(Evolved?-.086*K:0.),V=K*(Wolf?.137:.21);
                    const double Swing=Duel?Leg*Bound*.97:K*Leg*Wave+(Leg<0&&!Wolf&&Subject&&Subject->Act!=EAct::Charge?-Strike:0.);
                    const double Pull=Duel?Bound*.82:Gait*FMath::Max(0.,K*Leg*FMath::Cos(A.Stride))+Strike;
                    const auto Hip=Point(U,V,Body-.08);
                    const auto Knee=Point(U+.154*Swing-.124*Leg+.29*Leg*Fold,V+.14*Fold*K,Body*.43+.13*Pull);
                    const auto Hoof=Point(U+.32*Swing+.52*Leg*Fold,V+.22*Fold*K,.101+.195*Pull);
                    const FOrganState* Limb=nullptr;
                    if(Health.Marked)for(int Part=0;Part<UE_ARRAY_COUNT(Organs);Part++)
                        if(Organs[Part].Fore==Leg&&Organs[Part].Side==K)Limb=&Health.Parts[Part];
                    if(Limb&&(Limb->Scar||Limb->Injury>0))Form(Hip,.144,.14,.11,Limb->Injury>0?FColor(196,77,44):FColor(249,221,171));
                    if(Limb&&Limb->Missing){
                        Bone(Hip,FMath::Lerp(Hip,Knee,.55),.13,Hide);
                        continue;
                    }
                    Bone(Hip,Knee,Wolf?.097:.13+.06*Jaw,Hide);
                    Bone(Knee,Hoof,.067,Dark);
                    Form(Hoof,Canid?.154:.107+.084*Jaw,.082+.045*Jaw,.105,Ink);
                    if(Duel&&Pounce>.05&&Lift<.17){
                        for(int J=0;J<4;J++){
                            const double T=J*.25;
                            const auto Dust=Point(U-.25*T,V+.15*K*T,.035+T*T*.19);
                            Batch.Bud(Dust,X,Z,FVector(.09,.06,.04)*Pounce,Chest,2.05,.15);
                        }
                    }
                }
            }
        }
    };
    const int Wolves=R.PackCount*R.PackSize;
    double GroundCover=1.;
    if(DayWatch){
        const auto H=!Den&&Migration->Year>0?Migration->Locate(*this,Follow):FPassage{};
        Draw(Migration->Tracks[Follow],H,0,Den?Den->Models():DayWatch->Now.Count);
        for(int Id:Held)Draw(Migration->Tracks[Follow],H,Id,Id+1,nullptr,true);
    }
    else if(Branch)Draw(Branch->Stock.Corridor,FPassage{},0,Duel?2:1);
    else for(int I=0;I<Migration->Tracks.Num();I++){
        if(Migration->Winter&&Migration->Winter->River&&Migration->Winter->River->Route!=I)continue;
        const auto H=Migration->Locate(*this,I);
        if(FVector::Dist(H.D,Axis)*Radius()>R.WatchRadiusM+300)continue;
        const auto& Route=Migration->Tracks[I];
        if(Migration->Winter){
            const auto& Life=Migration->Winter->At(I);
            const auto* Field=Migration->Winter->River.Get();
            Draw(Route,H,0,Field?Field->AdultsAndYoung:Life.Elk,&Life);
            Draw(Route,H,Route.Members,Route.Members+(Field?Field->PackSize:Life.Wolves),&Life);
        }else{
            GroundCover=FMath::Min(GroundCover,Route.Life.Cover());
            Draw(Route,H,0,Route.Members+(Route.Life.Active()?Route.Life.Wolves.Num():Wolves));
            if(Migration->Year>0&&Altitude<=R.DetailM){
                const auto& Trail=Route.Life.Trail;
                for(int Slot=0;Slot<Trail.Small.Num();Slot++){
                    FAnimal Small{};
                    if(!Route.TrailMember(*this,H,Slot,Small))continue;
                    const double Gap2=FVector::DistSquared(Small.Position,EyeMetres);
                    if(Gap2>FMath::Square(R.DetailM))continue;
                    Solid.CompactBuds=Gap2>FMath::Square(R.DetailM*.5);
                    DrawSmall(Solid,Small,Foot,EncounterScale(Small),!Trail.Small[Slot].Alive(),0.,ReducedMotion?0.:Trail.Seconds);
                }
            }
        }
    }
    if(!Migration->Winter&&!DayWatch&&!Branch&&Forest&&Forest->Now.Herd.Count>0){
        using namespace Botany;
        const auto& Route=Forest->Corridor;
        const int Sign=Forest->Now.Wildlife.Direction;
        for(int I=0;I<2;I++){
            const auto& Pond=Forest->Pools[I];
            if(FVector::Dist(Pond.Centre,Axis)*Radius()>R.WatchRadiusM)continue;
            for(bool Pack:{false,true}){
                const double T=Forest->TrailPosition(Pack,GardenFraction,ReverseGarden);
                const double Phase=(T-I)/Trail.BankFraction;
                if(FMath::Abs(Phase)>=1.)continue;
                const double X=Phase*Trail.WalkM;
                const FVector D=(Pond.Centre*Radius()-Pond.Along*Trail.ShoreM+Pond.Across*X).GetSafeNormal();
                const double Gait=FMath::SmoothStep(0.,.08,FMath::Abs(Phase));
                const FPassage H{D,Pond.Across*Sign,X,Gait,Sign,0.,true};
                Draw(Route,H,Pack?Route.Members:0,Pack?Route.Members+Wolves:Forest->Now.Herd.Count);
            }
        }
    }
    // A small, world-anchored understory. Fixed blade counts retain the herd's
    // mesh update path. The trailing bend is evaluated in metres, without history.
    if(HerdDrawn&&Altitude<15.&&Here.Habitat().Food&&!Here.Freshwater()){
        using namespace Planet::FloraArt;
        const double PitchM=Meadow.UnderstoryPitchM;
        const FVector Origin=Axis*Radius(),PatchCentre=Origin+FVector::VectorPlaneProject(Look,Axis).GetSafeNormal()*5.;
        int Up=FMath::Abs(Axis.X)>FMath::Abs(Axis.Y)?0:1;
        if(FMath::Abs(Axis.Z)>FMath::Abs(Axis[Up]))Up=2;
        const int U=(Up+1)%3,V=(Up+2)%3;
        const int I0=FMath::FloorToInt(PatchCentre[U]/PitchM),J0=FMath::FloorToInt(PatchCentre[V]/PitchM);
        for(int I=I0-6;I<=I0+6;I++)for(int J=J0-6;J<=J0+6;J++){
            const uint32 Salt=Planet::Mix(uint32(I)*0xa511e9b3u+uint32(J)*0x63d83595u+uint32(Seed));
            FVector Offset=FVector::ZeroVector;
            Offset[U]=(I+.1+.8*(Salt&255)/255.)*PitchM-Origin[U];
            Offset[V]=(J+.1+.8*((Salt>>8)&255)/255.)*PitchM-Origin[V];
            Offset[Up]=-(Offset|Axis)/Axis[Up];
            const FVector D=(Origin+Offset).GetSafeNormal();
            double FadeIn=(1.-Planet::Fade(4.,6.7,(Origin+Offset-PatchCentre).Size()))*(1.-Planet::Fade(8.,15.,Altitude));
            const auto Ground=FadeIn>0.?Sample(D,false):Here;
            if(Ground.Height<=0.||Ground.CutM>0.||Ground.Freshwater()||!Ground.Habitat().Food)FadeIn=0.;
            const FVector Base=D*(Radius()+Ground.Height)-Foot;
            FVector Bend=FVector::ZeroVector;
            double Best=0.;
            for(const auto& Track:Tracks){
                const FVector Delta=Base-Track.Root;
                const double Along=FMath::Clamp(Delta|Track.Forward,-1.8,.25);
                const double Weight=Planet::Fade(-1.8,-.4,Along)*
                    (1.-Planet::Fade(.22,1.05,(Delta-Track.Forward*Along).Size()));
                if(Weight>Best){Best=Weight;Bend=Track.Forward*Weight;}
            }
            const double Patch=Planet::MeadowCover(D*Radius(),uint32(Seed));
            if((Salt&65535)/65536.>GroundCover)continue;
            const double Height=FadeIn*(Meadow.ShootMinM+.5*Patch*(Meadow.ShootMaxM-Meadow.ShootMinM));
            const auto Along=(D^FVector(.35,.8,.21)).GetSafeNormal().RotateAngleAxis(double(Salt>>16)*360./65536.,D);
            Solid.GroundCover(Base,D,Along,Height,Patch,Salt,false,false,Ground,&Bend);
        }
    }
    if(!Veil.V.IsEmpty())StalkingPose(Veil,Solid,EyeMetres-Foot,Camera->GetActorQuat());
    if(Solid.V.IsEmpty()&&!WalkerCount)return;
    HerdTriangles+=Solid.Tri.Num()/3;
    if(!Migrants)Migrants=Acquire();
    HerdOrigin=Foot;
    Migrants->SetVisibility(true);
    Migrants->SetWorldTransform(FTransform(FQuat::Identity,(Foot-EyeMetres)*DrawScale,FVector(DrawScale)));
    if(!Solid.CoatUV.IsEmpty()){
        Solid.CoatUV.SetNumZeroed(Solid.V.Num());
        Solid.HideUV.SetNumZeroed(Solid.V.Num());
    }
    const auto* Previous=Migrants->GetProcMeshSection(0);
    if(HerdDrawn&&Previous&&!Solid.Tri.IsEmpty()&&Previous->ProcVertexBuffer.Num()==Solid.V.Num()&&
        Previous->ProcIndexBuffer.Num()==Solid.Tri.Num()&&
        !FMemory::Memcmp(Previous->ProcIndexBuffer.GetData(),Solid.Tri.GetData(),Solid.Tri.Num()*sizeof(int32)))
        Migrants->UpdateMeshSection(0,Solid.V,Solid.N,Solid.UV,Solid.CoatUV,Solid.HideUV,{},Solid.C,{});
    else Migrants->CreateMeshSection(0,Solid.V,Solid.Tri,Solid.N,Solid.UV,Solid.CoatUV,Solid.HideUV,{},Solid.C,{},false);
    ShadowAnchor=FVector::ZeroVector;
}

namespace Planet
{
// Low-poly whorls, petals and seed pods share the wildlife mesh builder.
// All dimensions are fractions of the mature height, so the same plant can
// unroll from a seedling without exchanging models.
static void GrowPlant(FChunk& M,FVector Base,FVector Up,uint32 Gene,
    const Botany::FSpecies& Plant,double Growth,bool Detailed)
{
    const double H=Plant.HeightM*Growth*(.78+.45*Mix(Gene+22)/4294967296.);
    if(H<.06)return;
    const auto X=(Up^FVector(.23,.68,.12)).GetSafeNormal();
    const auto Y=Up^X;
    const double Turn=Gene*(2.*UE_DOUBLE_PI/4294967296.);
    auto Radial=[&](double Angle){return X*FMath::Cos(Angle)+Y*FMath::Sin(Angle);};
    using namespace FloraArt;
    auto Stem=[&](FVector From,FVector To,double Root,double End,FColor Bark){
        M.Limb(From,To,X,Root*H,End*H,Bark,Detailed?6:4,Bark);
    };
    auto Pod=[&](FVector P,FVector Side,FVector Extent){
        M.Bud(P,Side,Up,Extent*H,Plant.Flower,BloomUV,.94);
    };
    // Colour travels from a ribbed, dark root to a curled outer lip. The
    // last full-width station also anchors the pendant stalks of lanterns.
    auto Frond=[&](FVector From,FVector To,FVector Side,double Width,double Curl){
        const FVector Normal=((To-From)^Side).GetSafeNormal();
        const int First=M.V.Num();
        FVector Lip=From;
        for(int J=0;J<4;J++){
            const double T=double(J)*.25;
            const FVector Rib=FMath::Lerp(From,To,T)+Normal*(Curl*(T*T-T)*4.);
            const double Stretch=Width*(J==0?.14:J==1?.73:J==2?1.:.71);
            const auto Colour=Blend(Plant.Leaf,Plant.Tip,.18+.79*T);
            Lip=Rib;
            for(int K=-1;K<=1;K++){
                const FVector P=Rib+Side*(Stretch*K)+Normal*(Stretch*.37*K*K);
                const FVector N=(Normal-Side*(.35*K)).GetSafeNormal();
                M.Vertex(P,N,K?Colour:Blend(Colour,Plant.Flower,.29),CrownUV,.35+.63*T);
            }
            if(J==0)continue;
            for(int K=0;K<2;K++){
                const int A=First+(J-1)*3+K;
                M.Face(A,A+3,A+1);M.Face(A+1,A+3,A+4);
            }
        }
        M.Vertex(To,Normal,Plant.Tip,CrownUV,.98);
        M.Face(First+9,First+12,First+10);M.Face(First+10,First+12,First+11);
        return Lip;
    };
    const double Bloom=FMath::SmoothStep(.26,.83,Growth);
    const FVector Lean=Radial(Turn)*(.084*H);
    const FVector Joint=Base+Up*(H*.38)+Lean*.68;
    const FVector Crown=Base+Up*(H*.82)+Lean;
    Stem(Base-Up*.094,Joint,.049,.032,Plant.Bark);
    Stem(Joint,Crown,.032,.016,Plant.Bark);
    if(Detailed)for(int I=0;I<4;I++){
        const auto V=Radial(Turn+1.57*I);
        Stem(Base+Up*(.16*H),Base+V*(.123*H)-Up*.08,.041,.008,Plant.Bark);
    }
    if(Growth<.16){
        for(int K=0;K<4;K++){
            const auto V=Radial(Turn+1.571*K);
            const auto Blade=(V+Up*(.29+K*.27)).GetSafeNormal();
            const auto Foot=FMath::Lerp(Joint,Crown,.16*K);
            Frond(Foot,Foot+Blade*(.51*H),Up^V,.13*H,.07*H);
        }
        Pod(Crown,X,{.092,.092,.156});
        return;
    }
    if(!Detailed){
        if(Plant.Form==Botany::EForm::Bough){
            M.Cloud(Crown,Up,X,FVector(.33,.31,.29)*H,Plant.Leaf,Plant.Tip,Gene);
            M.Cloud(Joint+Up*(H*.21),Up,Y,FVector(.42,.4,.19)*H,Plant.Leaf,Plant.Tip,Mix(Gene));
        }else if(Plant.Form==Botany::EForm::Lantern){
            M.Bud(Crown,X,Up,FVector(.37,.37,.14)*H,Plant.Tip,CrownUV,.72);
            M.Bud(Joint+Up*(H*.16),Y,Up,FVector(.35,.35,.117)*H,Plant.Leaf,CrownUV,.51);
            Pod(Crown+Up*(H*.115),X,{.062,.062,.081});
        }else{
            for(int I=0;I<5;I++){
                const FVector V=Radial(Turn+I*GoldenAngle);
                const auto Root=Joint+Up*(H*.066*I);
                Frond(Root,Root+(V*.34+Up*.41)*H,Up^V,.13*H,.051*H);
            }
        }
        return;
    }
    if(Plant.Form==Botany::EForm::Bough){
        for(int I=0;I<9;I++){
            const auto V=Radial(Turn+I*GoldenAngle);
            const double Level=(I%5)*.19;
            const auto End=Joint+Up*(H*(.23+.37*Level))+V*(H*(.25-.12*Level));
            Stem(Joint+Up*(.23*H*Level),End,.024,.007,Plant.Bark);
            M.Cloud(End,Up,V,FVector(.205,.189,.167)*H,Plant.Leaf,Plant.Tip,Mix(Gene+I));
            M.Cloud(End+Up*(H*.086)+V*(H*.055),Up,V,FVector(.144,.129,.113)*H,
                Blend(Plant.Leaf,Plant.Tip,.36),Plant.Tip,Mix(Gene+I+10));
            if(Bloom>.1)for(int J:{-1,1})
                Pod(End+V*(.164*H)+((Up^V)*(.078*H*J))-Up*(H*.085),V,FVector(.031,.031,.044)*Bloom);
        }
        M.Cloud(Crown+Up*(.139*H),Up,X,FVector(.213,.207,.181)*H,Plant.Leaf,Plant.Tip,Gene);
    }else if(Plant.Form==Botany::EForm::Lantern){
        // Bell-shaped translucent-looking bracts over a ring of pendant fruit.
        for(int J=0;J<3;J++){
            const auto V=Radial(Turn+J*2.62);
            const auto Centre=J?Joint+V*(H*.23)+Up*(H*(.26-.076*J)):Crown;
            if(J)Stem(Joint,Centre,.023,.012,Plant.Bark);
            const double R=J?.194:.34;
            M.Bud(Centre+Up*(R*.19*H),V,Up,FVector(R*.69,R*.69,R*.41)*H,Plant.Leaf,CrownUV,.59);
            const int Petals=11;
            for(int K=0;K<Petals;K++){
                const auto Side=Radial(Turn+K*(2.*UE_DOUBLE_PI/Petals)+J);
                const auto Arc=Side*(.92+.32*Bloom)+Up*(.87-.56*Bloom+.25*FMath::Sin(K*7.3));
                const auto Lip=Frond(Centre,Centre+Arc*(R*H),Up^Side,R*.32*H,R*.23*H);
                if(Bloom>.08&&!(K%2)){
                    const auto End=Lip-Up*(H*(.065+.074*Bloom+.038*FMath::Cos(K*5.)));
                    // Match the last rib and the seed pod at both ends of the tether.
                    M.Limb(Lip,End,X,.006*H,.003*H,Plant.Tip,Detailed?6:4,Plant.Tip,CrownUV,.35+.63*.75,.94);
                    Pod(End,Side,FVector(.022,.022,.044)*Bloom);
                }
            }
            Pod(Centre+Up*(.55*R*H),V,{.068,.068,.096});
        }
    }else{
        for(int I=0;I<15;I++){
            const auto V=Radial(Turn+I*GoldenAngle);
            const auto Blade=(V+Up*(.43+I*.145)).GetSafeNormal();
            const auto Root=FMath::Lerp(Joint,Crown,(I%4)*.23);
            const auto Tip=Root+Blade*(.46*H);
            Frond(Root,Tip,Up^V,.115*H,.062*H);
            if(Bloom>.05)Pod(Tip,V,FVector(.034,.034,.068)*Bloom);
        }
        M.Spire(Crown,Up,.37*H,.076*H,Plant.Flower,7);
    }
}
}
void AGenesis::RenderForest()
{
    using namespace Botany;
    if(LakeMesh)LakeMesh->SetVisibility(false);
    if(!Forest||InSystem||Comparing||Inspect>=0)return;
    auto& G=*Forest;
    const bool NewStand=PaintAge!=G.Now.Age;
    if(NewStand){
        // Retint the existing mesh using the same sectors the ground trees read.
        // No new height, erosion or terrain samples are generated by succession.
        TArray<FVector> Positions;TArray<FColor> Tint;
        for(auto& Pair:Tiles){
            auto& Tile=Pair.Value;
            if(Tile.Sectors.IsEmpty())continue;
            auto* Section=Tile.Mesh->GetProcMeshSection(0);
            if(!Section||Section->ProcVertexBuffer.Num()!=Tile.Sectors.Num())continue;
            Tint.Reset(Tile.Sectors.Num());bool Changed=false;
            for(int I=0;I<Tile.Sectors.Num();I++){
                const auto C=Tile.PlantTint(I,G);
                Changed|=C!=Section->ProcVertexBuffer[I].Color;
                Tint.Add(C);
            }
            if(!Changed)continue;
            Positions.Reset(Tint.Num());
            for(auto& V:Section->ProcVertexBuffer)Positions.Add(V.Position);
            Tile.Mesh->UpdateMeshSection(0,Positions,{}, {},Tint,{});
        }
        PaintAge=G.Now.Age;
    }
    int Basin=-1;
    if(G.Pools[0].Site>=0)for(int I=0;I<2;I++)
        if(FVector::Dist(Axis,G.Pools[I].Centre)*Radius()<FMath::Max(Altitude*2.,Rules.RadiusM*2))Basin=I;
    const bool LakeView=Gardening&&GardenView==EView::Lake;
    // The locked camera sees one survey cell. Reproject its crowns on
    // moving water. A flight, generation change or tile clear invalidates them.
    const int Locked=LakeView&&Crossing==0.&&Basin==Bank?Basin:-1;
    if(Locked>=0){
        const float Cover=G.VisualCover(G.Pools[Locked].Site,GardenFraction,ReverseGarden);
        if(!NewStand&&Locked==GroveBank&&Grove&&Grove->IsVisible()&&
            GroveBase.Equals(Axis*(Radius()+Here.SurfaceHeight()),.00001)&&
            FMath::IsNearlyEqual(Cover,GroveCover,1.e-4f)){
            RenderLake(Locked,GroveCrowns);
            return;
        }
        GroveCover=Cover;
    }
    GroveBank=Locked;
    GroveCrowns.Reset();
    GroveCount=0;
    if(Grove&&Grove->IsVisible()){
        Grove->SetVisibility(false);
        ShadowAnchor=FVector::ZeroVector;
    }
    if(Altitude>Rules.RadiusM*2){
        if(LakeView||Basin>=0)RenderLake(Basin,{});
        return;
    }
    auto& Crowns=GroveCrowns;
    Planet::FChunk Batch;
    GroveBase=Axis*(Radius()+Here.SurfaceHeight());
    const int Nursery=G.Now.Nursery;
    const FVector Focus=Nursery<0?FVector::ZeroVector:G.Direction(Nursery);
    auto Grow=[&](FVector Where,int Id,uint32 Gene,bool Founder){
        const double Dist=FVector::Dist(Where,GroveBase);
        if(Dist>Rules.RadiusM||Id<0)return;
        const auto& C=G.Now.Cells[Id];
        if(C.Cover()<=0)return;
        const double Chance=Planet::Mix(Gene+23)/4294967296.;
        const double Roll=Planet::Mix(Gene+7)/4294967296.*C.Cover();
        double Pick=0;int K=0;
        for(;K<Types;K++){Pick+=C.Leaf[K];if(Pick>Roll)break;}
        if(K==Types)return;
        const double Wave=FMath::Clamp(FVector::Dist(Where.GetSafeNormal(),Focus)*Radius()/Rules.RadiusM,0.,1.);
        const double Threshold=Founder?0.:.22+.60*Chance+.19*Wave;
        const double Cover=Gardening?G.VisualCover(Id,GardenFraction,ReverseGarden):C.Cover();
        const double Height=FMath::Pow(FMath::Clamp((Cover-Threshold)/(.58*(1.-Threshold)+.054),0.,1.),.77);
        if(Height<.03)return;
        if(Basin>=0&&Id==G.Pools[Basin].Site){
            const auto& Pond=G.Pools[Basin];
            const FVector Delta=(Where.GetSafeNormal()-Pond.Centre)*Radius();
            const double R=Pond.Range(Delta);
            if(R<Lakes.RootsStart||R>Lakes.RootsEnd||((Delta|Pond.Along)<-Lakes.RadiusM*.52&&FMath::Abs(Delta|Pond.Across)<Lakes.RadiusM))return;
            Crowns.Add(Where+Pond.Centre*(Height*Flora[K].HeightM*.77));
        }
        Planet::GrowPlant(Batch,Where-GroveBase,Where.GetSafeNormal(),Gene,Flora[K],Height,Founder||Dist<46||(Basin>=0&&Dist<155));
        ++GroveCount;
    };
    if(Nursery>=0&&FVector::Dist(Focus,Axis)*Radius()<Rules.RadiusM+12){
        const auto Northward=FVector::VectorPlaneProject(FVector::UpVector,Focus).GetSafeNormal();
        const auto Across=Focus^Northward;
        for(int I=0;I<Rules.Seeds;I++){
            const double DX=(I-.5*(Rules.Seeds-1))*4.8;
            const auto D=(Focus+(Across*DX+Northward*(I%2?-.8:2.4))/Radius()).GetSafeNormal();
            Grow(D*(Radius()+Sample(D,false).Height),Nursery,Planet::Mix(uint32(Seed)+I*9487),true);
        }
    }
    for(auto& Pair:Tiles)for(auto& V:Pair.Value.Shoots){
        if(FVector::DistSquared(V,GroveBase)>FMath::Square(Rules.RadiusM))continue;
        const auto D=V.GetSafeNormal();
        if(FVector::Dist(D,Focus)*Radius()<9.)continue;
        const uint32 Gene=Planet::Mix(uint32(Seed)^GetTypeHash(FIntVector(V)));
        Grow(V,G.Nearest(D),Gene,false);
    }
    if(Basin>=0)for(const auto& Root:G.Pools[Basin].Shoots){
        Grow(Root,G.Pools[Basin].Site,Planet::Mix(uint32(Seed)^GetTypeHash(FIntVector(Root))),false);
    }
    if(LakeView||Basin>=0)RenderLake(Basin,Crowns);
    if(Batch.V.IsEmpty())return;
    if(!Grove)Grove=Acquire();
    Grove->SetVisibility(true);
    Grove->SetWorldTransform(FTransform(FQuat::Identity,(GroveBase-EyeMetres)*DrawScale,FVector(DrawScale)));
    Grove->CreateMeshSection(0,Batch.V,Batch.Tri,Batch.N,Batch.UV,Batch.C,{},false);
    ShadowAnchor=FVector::ZeroVector;
}
