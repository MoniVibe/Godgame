#include "Genesis.h"
#include "Transplant.h"
#include "CreatureSkin.h"
#include "SheetBrush.h"
#include "CanvasTypes.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "UObject/StrongObjectPtr.h"

namespace Primordial
{
using namespace Illumination;
using V=FVector2D;
using L=FLinearColor;

static V Polar(double A,double R=1.){return {R*FMath::Cos(A),R*FMath::Sin(A)};}
static L Tint(L Col,double Opacity){return Col.CopyWithNewOpacity(FMath::Clamp(Opacity,0.,1.));}
static void Bloom(FBrush& B,V P,double R,L Col,double Opacity,int N=16)
{
    V A=P+V(R,0);
    for(int J=1;J<=N;J++){
        V D=P+Polar(2.*UE_DOUBLE_PI*J/N,R);
        B.Tri(P,A,D,Tint(Col,Opacity),Tint(Col,0),Tint(Col,0));
        A=D;
    }
}
static const L Sun(1.f,.57f,.076f),Leaf(.10f,1.f,.53f),Hunt(.86f,.26f,1.f);
static L Dye(FVector Genes)
{
    L C=Sun*Genes.X+Leaf*Genes.Y+Hunt*Genes.Z;
    // A translucent blue membrane shows through before strong pigmentation develops.
    const float Clear=FMath::Clamp(float(3.*Genes.GetMin()),0.f,1.f);
    return Tint(FMath::Lerp(C*C,L(.045f,.76f,1.f),Clear*.85f),1.);
}
static void Organism(FBrush& B,V P,double R,FVector Genes,double Time,double Angle,double TailRoom)
{
    const bool Detail=R>54;
    const double X=Genes.X,Y=Genes.Y,Z=Genes.Z;
    const L C=Dye(Genes),Bright=C*.59f+Ivory*.41f;
    const L Night(.002f,.008f,.048f);
    const int N=Detail?180:24;
    auto Rim=[&](double A){
        const double Flute=.10*FMath::Sin(3*A+Time)+(.043+.21*Y)*FMath::Cos(5*A-Time*.8)
            +.052*FMath::Sin(7*A+.9*Time)+(.012+.078*X)*FMath::Cos(12*A-Time)
            +.022*FMath::Cos(19*A+Time*.8);
        V D=Polar(A,1.+Flute+.029*FMath::Sin(2*Time));
        // Paired feeding lobes extend as a cell invests in pursuit.
        D.X+=.32*Z*Z*FMath::Pow(FMath::Max(0.,FMath::Cos(A)),12.)*
            (.36-FMath::Cos(A*12)*(.71+.26*FMath::Sin(Time*2.4)));
        D.X*=.95+.50*Z;
        D.Y*=1.05-.39*Z;
        return D.GetRotated(FMath::RadiansToDegrees(Angle))*R;
    };
    Bloom(B,P,R*1.9,C,.26,32);
    // A fork of swimming threads on the trailing side, with a travelling wave.
    const int Tails=1+FMath::RoundToInt(Z*Z*6);
    for(int J=0;J<Tails;J++){
        const double Side=(J-(Tails-1)*.5);
        V Root=P+Rim(UE_DOUBLE_PI+Side*.19)*.95;
        V A=Root;
        int Steps=Detail?54:9;
        for(int K=1;K<=Steps;K++){
            double T=double(K)/Steps;
            V D=Root+Polar(Angle+UE_DOUBLE_PI,R*T*(.4+Z*1.38)*TailRoom)+
                Polar(Angle+UE_DOUBLE_PI*.5,R*T*(.19*FMath::Sin(10*T-4*Time+J)+Side*.20));
            if(Detail)B.Stroke(A,D,Tint(C,.21*(1.-T)),R*.058*(1.-T));
            B.Stroke(A,D,Tint(Bright,.81-.67*T),R*.017*(1.-T)+.55);
            A=D;
        }
    }
    V Prev=Rim(0.);
    for(int I=1;I<=N;I++){
        const double A=2.*UE_DOUBLE_PI*I/N;
        V D=Rim(A);
        auto Band=[&](double Lo,double Hi,L Inner,L Outer){
            B.Ribbon(P+Prev*Lo,P+D*Lo,P+D*Hi,P+Prev*Hi,Inner,Outer);
        };
        const double Shine=.5+.5*FMath::Sin(A*5.+Time);
        B.Tri(P,P+Prev,P+D,Tint(Night,.93),Tint(C,.58),Tint(C,.58));
        Band(.74,1.,Tint(C,0),Tint(C,.64));
        Band(.98,1.16,Tint(C,.4),Tint(C,0));
        Band(.983,1.002,Tint(Bright,.88),Tint(Ivory,.4+.55*Shine));
        if(Detail){
            Band(.90,.91,Tint(C,.16),Tint(Bright,.35));
            if(I%3==0){
                V Tip=P+D*(1.065+.16*X+.057*FMath::Sin(13*A+4*Time))+
                    Polar(A+Angle+1.57,R*.041*FMath::Sin(A*7+Time*3.));
                B.Stroke(P+D,Tip,Tint(C,.54),1.45f);
                Bloom(B,Tip,3.+3.*X,Bright,.75,7);
            }
            if(I%5==0)Bloom(B,P+D*.958,R*.021,Bright,.86,8);
        }
        Prev=D;
    }
    if(Detail){
        FRandomStream Noise(7129);
        for(int J=0;J<225;J++){
            const double Theta=Noise.FRand()*6.283+Time*.055;
            const double Size=R*(.004+.022*FMath::Square(Noise.FRand()));
            V Q=P+Rim(Theta)*(.13+.74*FMath::Sqrt(Noise.FRand()));
            Bloom(B,Q,Size*1.5,J%5?Bright:C,.27+.57*Noise.FRand(),7);
            if(J%13==0)B.Ring(Q,Size*1.8,0,360,Tint(Bright,.5),1.);
        }
        // Radial collectors, grazing cups and motile vesicles share the cell's budget.
        for(int J=0;J<18;J++){
            const double A=J*2.*UE_DOUBLE_PI/18.+Time*.12;
            const V D=Rim(A),Q=P+D*(.71+.059*FMath::Cos(Time+A*6));
            const double Rad=R*(.032+X*.060);
            Bloom(B,Q,Rad*2.,Sun,.12+.46*X);
            for(int K=-2;K<=2;K++){
                V H=Q+D.GetSafeNormal()*K*Rad*.33;
                V Tangent=Polar(A+Angle+1.57,Rad*(1.-.12*FMath::Abs(K)));
                B.Stroke(H-Tangent,H+Tangent,Tint(Sun,.045+.94*X),Rad*.22);
            }
        }
        for(int J=0;J<9;J++){
            const double A=J*2.*UE_DOUBLE_PI/9.-Time*.18;
            V Q=P+Rim(A)*(.44+.13*FMath::Sin(A*3.+Time));
            const double Rad=R*(.052+.10*Y+.021*FMath::Cos(A*4));
            L Col=J%3?FMath::Lerp(Leaf,Hunt,float(Z*Z)):Hunt;
            Bloom(B,Q,Rad*1.9,Col,.33);
            B.Fill(Q,V(Rad,Rad),Tint(Night,.64),20);
            B.Ring(Q,Rad,0,360,Tint(Col,.57),1.32f);
            B.Ring(Q,Rad*.79,203,288,Tint(Ivory,.82),1.64f);
            Bloom(B,Q+Polar(A*3.,Rad*.27),Rad*.72,Col,.95);
        }
    }
    const V Core=P+Polar(Angle+2.53+.22*FMath::Sin(Time),R*.12);
    const double Radius=R*(.194+.016*FMath::Sin(3.*Time));
    Bloom(B,Core,Radius*2.,C,.92);
    B.Fill(Core,V(Radius,Radius),Tint(Night,.88),Detail?42:10);
    Bloom(B,Core,Radius,Hunt,.82);
    if(Detail){
        B.Ring(Core,Radius,0,360,Tint(Bright,.91),2.3f);
        for(int J=0;J<5;J++){
            V Spot=Core+Polar(Time*.8+J*2.4,Radius*(J*.15));
            Bloom(B,Spot,Radius*.42,J%2?Hunt:C,.96);
            Bloom(B,Spot,Radius*.18,Ivory,.99);
        }
        B.Ring(Core,Radius*.86,201,284,Tint(Ivory,.67),2.8f);
    }
}
static void Sea(FBrush& B,V Size,double T,const FSlide& S,double Fade,double LensScale)
{
    const V Centre=Size*.5;
    L Hue=FMath::Lerp(L(.016f,.34f,.42f),L(.139f,.085f,.50f),S.Niche.Cold);
    Hue=FMath::Lerp(Hue,L(.49f,.146f,.10f),S.Niche.Warm);
    if(S.Shade)Hue*=.25f;
    B.Ribbon({0,0},{Size.X,0},Size,{0,Size.Y},Tint(Hue*.20f,Fade),Tint(L(.001f,.002f,.016f),Fade));
    Bloom(B,Centre-V(40,172),Size.Y*.94,Hue,.43*Fade,50);
    FRandomStream Noise(601);
    for(int J=0;J<16;J++){
        V P(Size.X*(.12+Noise.FRand()*.78)+22*FMath::Cos(J+.26*T),0);
        V End=P+V(-Size.Y*.38,Size.Y*.92);
        double W=Noise.FRand()*60+8;
        B.Ribbon(P,P+V(W,0),End+V(W*2,0),End,Tint(Hue,Fade*.076),Tint(Hue,0));
    }
    for(int J=0;J<488;J++){
        const double Depth=Noise.FRand();
        V Q=Centre+V((Noise.FRand()-.5)*Size.X,(Noise.FRand()-.5)*Size.Y)*(1.+.45*LensScale);
        Q+=V(34*FMath::Sin(T*.21+J),27*FMath::Cos(T*.28+J*3))*Depth;
        double R=J<42?10.+55.*Depth:1.2+Depth*3.;
        const L Col=J%7?Aqua:Gold;
        const double A=(J<42?.074:.48)*(.67+.32*FMath::Sin(T+J))*Fade;
        Bloom(B,Q,R,Col,A,J<42?18:6);
        if(J>=42&&J%5==0)Bloom(B,Q,R*4,Col,A*.45,9);
    }
}
static void Field(FBrush& B,V Centre,const FSlide& S,double T)
{
    // The square is one periodic sample. Nothing crowds the observation cards.
    constexpr double Size=630.;
    for(auto& M:S.Plankton){
        if(M.Cooldown)continue;
        const V Q=Centre+M.Point*Size;
        L Col=M.Swimmer?Hunt:Leaf;
        Bloom(B,Q,16,Col,.48);
        if(M.Swimmer)B.Stroke(Q,Q-M.Velocity*1350,Tint(Col,.68),3.2f);
        B.Fill(Q,V(3.6,3.6),Col);
        Bloom(B,Q,3,Ivory,.88,7);
    }
    for(int I=0;I<S.Colony.Num();I++){
        const auto& Cell=S.Colony[I];
        V Q=Centre+Cell.Point*Size;
        if(I==S.Focus)B.Ring(Q,29,0,360,Tint(Gold,.8),1.5);
        if(Cell.Flash>0)B.Ring(Q,33.-Cell.Flash*2.,0,360,Tint(Aqua,.10*Cell.Flash),2);
        Organism(B,Q,16.,Cell.Budget,T+I,FMath::Atan2(Cell.Velocity.Y,Cell.Velocity.X),1.);
    }
}
// A bowed ribbon with two independently curved edges, used for fins, leaves and plates.
static void Petal(FBrush& B,V Root,V Tip,double Width,double Bow,L Base,L Edge,int Steps=14)
{
    V D=Tip-Root,N=V(-D.Y,D.X).GetSafeNormal(),Prev=Root,Other=Root;
    for(int J=1;J<=Steps;J++){
        float F=float(J)/Steps;
        double H=FMath::Sin(UE_PI*F);
        V Q=Root+D*F+N*H*Bow,A=Q+N*H*Width,C=Q-N*H*Width;
        B.Ribbon(Prev,Other,C,A,FMath::Lerp(Base,Edge,(J-1.f)/Steps),FMath::Lerp(Base,Edge,F));
        Prev=A;Other=C;
    }
}
static L Pigment(const FPhenotype& A)
{
    return Tint(Leaf*A.Affinity.Y+Sun*A.Affinity.X+Hunt*A.Affinity.Z,1.);
}
L FoodColor(FVector Mix,L Base)
{
    const L Dye=L(.09f,.76f,.36f)*Mix.X+L(1.f,.55f,.045f)*Mix.Y+L(.92f,.14f,.058f)*Mix.Z;
    return Tint(Base*(1.-Mix.X-Mix.Y-Mix.Z)+Dye,1.);
}
L BodyColor(const FPhenotype& A,const FGrowingSkin& G)
{
    const L Swatch=L::MakeFromHSV8(uint8(G.Hue*255),201,245);
    const L Mixture=FMath::Lerp(Swatch,Pigment(A),.27f);
    const L Skin=FoodColor(A.Stores*.66,Tint(Mixture*Mixture,1.));
    return FMath::Lerp(Skin,L(.16f,.76f,.97f),float(A.Minerals.Z/(1.+A.Minerals.Z)));
}
L BodyAccent(const FPhenotype& A,const FGrowingSkin& G)
{
    const L Edge=FMath::Lerp(Gold,L::MakeFromHSV8(uint8(FMath::Frac(G.Hue+.29f)*255),170,255),.73f);
    return FMath::Lerp(FoodColor(A.Stores,Edge),L(.18f,1.f,1.f),float(A.Expression(EPart::Field)));
}
// All projections use these same inherited sockets, including acquisition snapshots.
static void Anatomy(FBrush& B,V P,double Scale,const FPhenotype& A,double T,bool Still,bool Silhouette=false)
{
    const FGrowingSkin G(A);
    const bool Detail=Scale>.22;
    const int Steps=Detail?12:5;
    const L Deep(.004f,.009f,.035f),Pearl(.93f,1.f,.96f);
    const L Hue=BodyColor(A,G),Glow=FMath::Lerp(Hue,Pearl,.49f);
    const L Shade=FMath::Lerp(Deep,Hue,.22f);
    const L Accent=BodyAccent(A,G);
    const double Beat=T*(A.Dashing()?10.:3.6)+G.Hue*2.*UE_DOUBLE_PI;
    auto Dot=[&](V Q,double R,L Color){B.Fill(Q,V(R*Scale),Color,Detail?22:10);};
    auto Dome=[&](V Q,double R,L Center,L Rim){
        const int Sides=Detail?32:10;
        V Prev=Q+V(R,0);
        for(int J=1;J<=Sides;J++){
            const V Vertex=Q+Polar(2.*UE_DOUBLE_PI*J/Sides,R);
            B.Tri(Q+V(.18,-.24)*R,Prev,Vertex,Center,Rim,Rim);
            Prev=Vertex;
        }
    };
    auto& Mesh=B.Batch.TriangleList;
    auto Bud=[&](int Begin,V Socket,double Fraction){
        if(Fraction>=1.)return;
        const auto Place=[&](auto& Pt){Pt=FMath::Lerp(Socket*B.Scale,V(Pt),Fraction);};
        for(int J=Begin;J<Mesh.Num();J++){
            auto& Face=Mesh[J];
            Place(Face.V0_Pos);Place(Face.V1_Pos);Place(Face.V2_Pos);
        }
    };
    const double Joined=FMath::Max3(A.Expression(EPart::Gut),A.Expression(EPart::Shell),A.Expression(EPart::Fin));
    auto Cluster=[&](int J){
        const double F=G.Axis[J],Theta=F*UE_DOUBLE_PI+T*.28;
        return P+FMath::Lerp(V((F-.5)*235*G.Length,26*FMath::Sin(Beat+F*5)),Polar(Theta,62*G.Girth),double(G.Sweep))*Scale;
    };
    if(Joined<1.){
        // The bonded colony unfolds along a curvature inherited from the founder.
        for(int J=0;J<G.Count;J++){
            const double Theta=G.Axis[J]*UE_DOUBLE_PI+T*.28;
            const V Q=FMath::Lerp(Cluster(J),P+V(TrunkX(G,J),0)*Scale,Joined);
            const double R=G.Spine[J].Radius*38.*(1.-Joined);
            Petal(B,Q,Q+Polar(Theta+.25*FMath::Sin(Beat+J),R*2.6*Scale),R*.22*Scale,R*.32*Scale,Hue,Accent,Steps);
            Dot(Q,R,Tint(Glow,.75));Dome(Q,R*.89*Scale,Glow,Shade);
            Dot(Q+V(.12,-.14)*R*Scale,R*.32,Accent);
            if(Detail){
                Dot(Q+V(.32,-.28)*R*Scale,R*.12,Pearl);
                for(int K=0;K<4;K++)Dot(Q+Polar(Theta+K,Scale*R*.68),R*.072,Glow);
            }
        }
        if(Joined<=0.)return;
    }
    const double Walking=A.Land()?1.:Still?A.Expression(EPart::Foot):0.;
    V Node[FBodyRules::MaxSegments];
    double Width[FBodyRules::MaxSegments];
    for(int I=0;I<G.Count;I++){
        const double U=G.Axis[I];
        Node[I]=P+V(TrunkX(G,I),FMath::Lerp(19.,4.,Walking)*(1.12-U)*FMath::Sin(Beat+U*5))*Scale;
        Node[I]=FMath::Lerp(Cluster(I),Node[I],Joined);
        Width[I]=TrunkRadius(G,I)*Scale*Joined;
    }
    const V Head=Node[G.Count-1],Base=Node[0];
    const double Crown=Width[G.Count-1];
    const V Snout=Head+V(Crown*.78,0);
    for(int K=0;K<G.Tail;K++){
        const int Begin=Mesh.Num();
        const double Spread=G.Fan[K];
        const V Tip=Base+V(-79*G.Spine[0].Span,Spread*(19+G.Sweep*49)+FMath::Sin(Beat-.8)*24)*Scale;
        Petal(B,Base+V(20,0)*Scale,Tip,Scale*(G.Tail==1?24:11),-13*Spread*Scale,Shade,Accent,Steps);
        if(Detail)Petal(B,Base,Tip,3*Scale,-13*Spread*Scale,Hue,Glow,Steps);
        if(A.Has(EPart::Burst))Dot(Tip,A.Dashing()?9:4,Pearl);
        Bud(Begin,Base,Joined*G.TailSpan[K]);
    }
    for(int Side:{-1,1}){
        bool FirstFin=Side<0;
        for(int I=0;I<G.Count;I++){
            const auto& Site=G.Spine[I];
            const V N=Node[I],Out(0,Side);
            const double W=Width[I],Limb=Scale*Site.Span;
            const double Step=FMath::Sin(Beat+I*1.81+Side*UE_DOUBLE_PI*.5);
            V Start=N+Out*W*.56;
            int Begin=Mesh.Num();
            if(Site.Bears(EPart::Root)){
                const V Tip=N+Out*W+Polar(Side*(2.6-2.1*I/G.Count+.11*Step),98*Limb);
                Petal(B,Start,Tip,6*Scale,Step*21*Scale,Shade,Glow,Steps);Dot(Tip,5,Accent);
            }
            Bud(Begin,Start,A.Expression(EPart::Root));
            Begin=Mesh.Num();
            if(Site.Bears(EPart::Foot)){
                const V Joint=N+Out*W+V(Step*18+22,Side*28)*Limb;
                const V Heel=Joint+V(Step*17-29,Side*(39+10*Step))*Limb;
                Petal(B,Start,Joint,12*Scale,-Side*8*Scale,Shade,Hue,Steps);
                Dot(Joint,7,Accent);Petal(B,Joint,Heel,6*Scale,-Side*7*Scale,Hue,Glow,Steps);
                Petal(B,Heel,Heel+V(20,Side*5)*Limb,4*Scale,-Side*5*Scale,Glow,Accent,Steps);
            }
            Bud(Begin,Start,A.Expression(EPart::Foot));
            Begin=Mesh.Num();
            const bool Damaged=FirstFin&&Site.Bears(EPart::Fin);
            if(Damaged)FirstFin=false;
            const double FinSize=Damaged?A.FinFraction():1.;
            if(Site.Bears(EPart::Fin)||Site.Bears(EPart::Sail)){
                const bool Sail=Site.Bears(EPart::Sail);
                V Tip=N+Out*W+V(-98*G.Sweep+Step*18,Side*(Sail?83:57)*G.FinLength)*Limb;
                const double Bow=-Side*(7+10*G.Taper)*Limb;
                Petal(B,Start,Tip,(Sail?26:17)*G.FinBreadth*Limb,Bow,Shade,Tint(Sail?Accent:Glow,.78),Steps);
                if(Detail)for(int Vane=-1;Vane<=1;Vane++)Petal(B,Start,Tip,1.35*Scale,Bow+Vane*11*Limb*G.FinBreadth,Hue,Glow,Steps);
                if(Site.Bears(EPart::Fin)&&Sail&&FinSize>0.)
                    Petal(B,Start,FMath::Lerp(Start,Tip-V(39,Side*16)*Limb,FinSize),10*Limb*FinSize,Bow*FinSize,Shade,Glow,Steps);
            }
            Bud(Begin,Start,FMath::Max(Site.Bears(EPart::Fin)?A.Expression(EPart::Fin)*FinSize:0.,
                Site.Bears(EPart::Sail)?A.Expression(EPart::Sail):0.));
            Begin=Mesh.Num();
            if(Site.Bears(EPart::Shell))Petal(B,Start,N+Out*W+V(-36,Side*23)*Limb,15*Scale,-Side*6*Scale,Deep,Accent,Steps);
            Bud(Begin,Start,A.Expression(EPart::Shell));
            if(G.Coat>.01&&Detail){
                for(int K=0;K<5;K++){
                    const V BaseFur=N+Out*W*.86-V(K*4,0)*Scale;
                    Petal(B,BaseFur,BaseFur+V(-15-K,Side*(28-K*2))*G.Coat*Scale,3*Scale,2*Scale,Hue,Glow,6);
                }
            }
        }
        int JawStart=Mesh.Num();
        const double Open=Side*(19+6*FMath::Sin(Beat*.73))*FMath::Lerp(1.,Grasp.ClosedGap,A.Closure());
        if(A.Has(EPart::Jaw)){
            V Root=Snout+V(-7,Open*.62)*Scale,Tip=Snout+V(57*G.Claw,Open*.38)*Scale;
            Petal(B,Root,Tip,10*Scale,Open*Scale,Shade,Accent,Steps);
            if(Detail)for(int J=1;J<4;J++){
                V Q=Root+V(13*G.Claw*J,Open*.72)*Scale;
                Petal(B,Q,Q+V(5,-Side*11)*Scale,3*Scale,0,Accent,Pearl,5);
            }
        }
        Bud(JawStart,Snout,A.Expression(EPart::Jaw));
        JawStart=Mesh.Num();
        if(A.Has(EPart::Rasp)){
            V Tip=Snout+V(43*G.Claw,Open*.55)*Scale;
            Petal(B,Snout,Tip,10*Scale,Side*10*Scale,Hue,Gold,Steps);
            if(Detail)for(int K=0;K<5;K++){
                const V Tooth=Tip+V(-4*K,Side*4)*Scale;
                Petal(B,Tooth,Tooth+V(7,Side*(11+K))*Scale,1.7*Scale,0,Gold,Pearl,4);
            }
            Dot(Tip,6,Glow);
        }
        Bud(JawStart,Snout,A.Expression(EPart::Rasp));
    }
    // Contiguous skin, with shading across the spine and overlapping scale edges.
    Dome(Base,Width[0],Hue,Shade);
    Dome(Head,Crown,Glow,Shade);
    for(int I=1;I<G.Count;I++)for(int Side:{-1,1}){
        const V D=V(0,Side)*Width[I-1],E=V(0,Side)*Width[I];
        const V U=Node[I-1],Vtx=Node[I];
        B.Ribbon(U,Vtx,Vtx+E*.74,U+D*.74,Glow,Hue);
        B.Ribbon(U+D*.74,Vtx+E*.74,Vtx+E,U+D,Hue,Shade);
        const auto& Site=G.Spine[I];
        const bool Plate=Site.Bears(EPart::Shell);
        if(Plate||G.Mark==0||G.Mark==2){
            Petal(B,Vtx,U+D*.89,(Plate?14:6)*Scale,Side*7*Scale,Plate?Accent:Shade,Plate?Shade:Hue,Steps);
        }else Dot(Vtx+E*.55,FMath::Min(Width[I]*.27/Scale,9.),G.Mark==1?Accent:Deep);
    }
    // The small grid leaves the internal organs to the inspection lens.
    if(Detail){
        const auto& Kit=G.Organs;
        const double Growth=A.Maturity();
        for(int K=0;K<Kit.Hearts;K++){
            const V Point=Node[(K+1)*G.Count/(Kit.Hearts+1)];
            const double R=(K<A.ParentForm->Organs.Hearts?1.:Growth)*(8.+1.4*FMath::Sin(Beat*2.-K));
            Dot(Point,R*1.26,Deep);Dot(Point,R,L(1.f,.06f,.17f));
            Dot(Point+V(-.23,-.3)*R*Scale,R*.35,Pearl);
        }
        if(Kit.Venom)for(int Side:{-1,1}){
            const double R=A.ParentForm->Organs.Venom?1.:Growth;
            const V Sac=Head+V(.12,.69*Side)*Crown;
            Dot(Sac,10*R,Deep);Dot(Sac,8*R,L(.55f,1.f,.03f));Dot(Sac,3*R,Pearl);
        }
        if(Kit.Regrows){
            const double R=A.ParentForm->Organs.Regrows?1.:Growth;
            for(int Side:{-1,1})Dot(Base+V(0,Side*.43)*Width[0],6*R,Aqua);
        }
    }
    for(int I=0;I<G.Count;I++)for(int Side:{-1,1}){
        const auto& Site=G.Spine[I];
        const V N=Node[I],Out(0,Side);
        int Begin=Mesh.Num();
        if(Detail||I==G.Count-1){
            // Lateral line follows the body wall between the armor and the fin roots.
            const V Spot=N+Out*Width[I]*.88;
            Dot(Spot,2.4,Accent);
            Dot(Spot+V(-5,0)*Scale,1.3,Pearl);
            if(I==G.Count-1){
                const V Cheek=N+V(.61,Side*.44)*Crown;
                Petal(B,Cheek,Snout,3*Scale,Side*3*Scale,Shade,Deep,8);
                const V Feeler=Cheek+V(57,Side*(Crown/Scale*.43+22+7*FMath::Sin(Beat)))*Scale*G.Feeler;
                if(Detail)for(int J=0;J<6;J++){
                    const V Point=FMath::Lerp(Cheek,Feeler,(J+1.)/7.);
                    const double Reach=G.Fringe*G.Fringe*Scale*(24-2*J);
                    Petal(B,Point,Point+V(-.41,Side)*Reach,1.65*Scale,Side*3*Scale,Glow,Accent,5);
                }
                Petal(B,Cheek,Feeler,2.5*Scale,Side*7*Scale,Shade,Glow,10);
                if(A.Glowing&&!Silhouette)Bloom(B,Feeler,68*Scale,Aqua,.75);
                Dot(Feeler,3+4*G.Fringe,A.Glowing&&!Silhouette?Ivory:Accent);
            }
        }
        Bud(Begin,N,Joined);
        Begin=Mesh.Num();
        if(Site.Bears(EPart::Air)){
            const V Q=N+Out*(Width[I]*.8);
            Petal(B,Q,Q+V(-21,Side*8)*Scale,5*Scale,Side*4*Scale,Deep,Rose,Steps);
        }
        Bud(Begin,N,A.Expression(EPart::Air));
        Begin=Mesh.Num();
        if(Site.Bears(EPart::Field)){
            const V Q=N+Out*(Width[I]*.38);
            if(Detail&&!Silhouette)Bloom(B,Q,22*Scale,Accent,.83);
            Dot(Q,7,Deep);Dot(Q,5,Accent);Dot(Q,2,Pearl);
        }
        Bud(Begin,N,A.Expression(EPart::Field));
        Begin=Mesh.Num();
        if(I==G.Count-1&&G.Scoops){
            const V Wrist=N+V(.15,Side*.78)*Crown;
            const V Palm=Wrist+V(26,Side*28)*G.Claw*Scale;
            Petal(B,Wrist,Palm,13*Scale,Side*6*Scale,Shade,Gold,Steps);
            for(int J=-1;J<=1;J++)
                Petal(B,Palm+Out*J*7*Scale,Palm+V(25-3*J,Side*10+J*12)*Scale*G.Claw,
                    5*Scale,Side*6*Scale,Gold,Pearl,Steps);
            Bud(Begin,Wrist,A.ParentForm->Scoops?1.:A.Maturity());
            Begin=Mesh.Num();
        }
        if(Site.Bears(EPart::Eye)){
            const V Q=N+Out*FMath::Max(9*Scale,Width[I]*.66);
            const double R=(9*Site.Span+3)*G.Lens;
            Dot(Q,R+2,Glow);Dot(Q,R,Deep);
            if(Detail){
                Dot(Q+V(R*.09,0)*Scale,R*.74,Hue);
                B.Fill(Q+V(R*.15,0)*Scale,V(R*(.14+.47*G.Pupil),R*.62)*Scale,Deep,18);
            }
            Dot(Q+V(.3,-.32)*Scale*R,.36*R,Pearl);
        }
        const double OpenEye=FMath::Lerp(A.ParentForm->Regressed?0.:1.,G.Regressed?0.:1.,A.Maturity());
        Bud(Begin,N,A.Expression(EPart::Eye)*OpenEye);
    }
    if(A.Pulsing()&&!Still){
        const double Phase=double(A.Clock-A.NextPulse+Coast.Recharge)/Coast.FlashSteps;
        for(int K=0;K<3;K++)B.Ring(Head,(70+Phase*195+K*12)*Scale*A.Body->Strength(EPart::Field),0,360,Tint(Accent,.9-Phase*.85),2.4*Scale);
        for(int J=0;J<7;J++){
            V Prev=Head;
            for(int K=1;K<10;K++){
                V Tip=Head+Polar(J*.898+.086*FMath::Sin(K*15.+J+T*21),K*(9.+Phase*18)*Scale);
                B.Stroke(Prev,Tip,Tint(Ivory,1.-Phase),1.6*Scale);Prev=Tip;
            }
        }
    }
}
static void Beast(FBrush& B,V P,double Scale,const FSlide& S,double T,bool Still=false,bool Silhouette=false)
{
    if(!S.Animal.Has(EPart::Bond))Organism(B,P,88*Scale,S.Colony[S.Focus].Budget,T,-.17,.85);
    else Anatomy(B,P,Scale,S.Animal,T,Still,Silhouette);
}
void FWorldLife::Portrait(FSheet& UI,V Centre,double Radius,double Time) const
{
    if(Native.Colony.IsEmpty())return;
    FBrush Brush(UI.U,3000);
    const auto& A=Native.Animal;
    const auto Genes=Native.Colony[Native.Focus].Budget;
    const L Hue=A.Mask?Pigment(A):Dye(Genes);
    Brush.Fill(Centre,V(Radius),L(.002f,.009f,.036f,.96f),56);
    Bloom(Brush,Centre,Radius,Hue,.23,36);
    Brush.Ring(Centre,Radius,0,360,Tint(Hue,.72f),1.6f);
    if(A.Mask)Beast(Brush,Centre+V(Radius*.12,0),Radius*.00372,Native,Time,true);
    else Organism(Brush,Centre,Radius*.39,Genes,Time,-.36,.42);
    Brush.Submit(UI.Hud);
}
static void CoastView(FBrush& B,V Size,const FSlide& S,double T,bool Ancestor)
{
    const auto& A=S.Animal;
    const double Units=1760.,Scale=.86;
    // Track the centre of the body. All scenery stays anchored in pool coordinates.
    const V Centre=Size*.5,PoolOrigin=Centre-A.Point*Units;
    auto Map=[&](V P){return PoolOrigin+P*Units;};
    const L Deep=FMath::Lerp(L(.003f,.028f,.107f),L(.039f,.008f,.117f),S.Niche.Cold);
    const L Reef=FMath::Lerp(L(.004f,.21f,.27f),L(.108f,.052f,.327f),S.Niche.Cold);
    const L Surf(.041f,.58f,.61f),Foam(.59f,1.f,.92f),Sand(.94f,.64f,.29f);
    const L Moss=A.Dry?L(.52f,.161f,.042f):L(.18f,.421f,.093f);
    const L Grass=A.Dry?L(.31f,.071f,.03f):L(.018f,.124f,.108f);
    const L Dark(.002f,.012f,.044f);
    B.Ribbon({0,0},{Size.X,0},Size,{0,Size.Y},Deep,Dark);
    // Parallel depth bands follow the same coves as the simulation.
    V Last=V::ZeroVector;
    constexpr int Segments=170;
    for(int I=0;I<=Segments;I++){
        double Y=(I*Size.Y/Segments-PoolOrigin.Y)/Units;
        V Q=Map({A.Line(Y),Y});
        if(I){
            auto Band=[&](double Lo,double Hi,L Near,L Far){
                B.Ribbon(Last+V(Lo,0),Q+V(Lo,0),Q+V(Hi,0),Last+V(Hi,0),Near,Far);
            };
            Band(-Size.X-Units,-419,Deep,Reef);
            Band(-419,-70,Reef,Surf);
            Band(-70,0,Surf,FMath::Lerp(Sand,Surf,.56f));
            Band(0,57,Sand,L(.76f,.43f,.17f));
            Band(57,101,L(.76f,.43f,.17f),Moss);
            Band(101,269,Moss,Grass);
            Band(269,Size.X+Units,Grass,Grass);
            for(int J=0;J<3;J++){
                const double Wave=FMath::Sin(T*2.7+Y*48+J*3.)*5+FMath::Cos(Y*143+T)*2-J*34;
                const V D(Wave,0);
                B.Stroke(Last+D,Q+D,Tint(Foam,(.7-.18*J)*(.74+.26*FMath::Cos(Y*85.-T*4))),3.5-J);
                if(!J)Band(Wave-25,Wave,Tint(Foam,0),Tint(Foam,.45));
            }
        }
        Last=Q;
    }
    FRandomStream Noise(S.BranchSeed);
    for(int J=0;J<1450;J++){
        const V W(Noise.FRand()*2.-.55,Noise.FRand()-.5);
        const V Q=Map(W);
        double R=Noise.FRand(),F=Noise.FRand(),D=(W.X-A.Line(W.Y))*Units;
        if(Q.X< -100||Q.Y< -100||Q.X>Size.X+100||Q.Y>Size.Y+100)continue;
        bool Wet=D<0.;
        if(J<128){
            Bloom(B,Q,48+112*R,J%2?Dark:Wet?Aqua:Gold,J%2?.26:.095,20);
        }else if(J<285){
            double Radius=7+R*27;
            V Axis(Radius,Radius*.78);
            B.Fill(Q+V(6,7),Axis*1.08,Tint(Dark,.31),8);
            B.Fill(Q,Axis,FMath::Lerp(Dark,Wet?Reef:Moss,float(F*.65)),8);
            B.Fill(Q-V(2,5),Axis*.9,FMath::Lerp(Wet?Reef:Grass,Slate,float(F*.35)),8);
            Petal(B,Q-V(Radius*.8,1),Q+V(2,-Radius*.78),1.7,-4,Tint(Ivory,.31),Tint(Ivory,.06),7);
        }else if(J<524&&FMath::Abs(D)>83){
            const double H=R*38.+17.;
            L Tips=Wet?(J%4?Aqua:J%8?Hunt:Gold):A.Dry?Gold:J%3?Leaf:Gold;
            Bloom(B,Q+V(6,6),H*1.38,Dark,.66,10);
            for(int I=0;I<8;I++){
                double Theta=J+I*2.4+.13*FMath::Sin(T+I);
                V End=Q+Polar(Theta,H*(1.-I*.066));
                Petal(B,Q,End,H*.14,5.*FMath::Sin(double(J+I)),Wet?Deep:Grass,Tint(Tips,.84),6);
                if(J%5==0){Bloom(B,End,9.,Tips,.85,7);B.Fill(End,V(2.5,2.5),Ivory,6);}
            }
        }else if(Wet){
            V Glint=Q+Polar(J+T*.4,8.);
            Bloom(B,Glint,2.+R*4,Foam,F*.89,7);
            if(J%6==0)B.Ring(Glint,4+6*R,0,295,Tint(Foam,.27),1.);
            if(J%4==0){
                V End=Glint+Polar(J*.1+T*.23,37+48*F);
                Petal(B,Glint,End,1.6,16,Tint(Foam,.14),Tint(Aqua,0),9);
            }
        }else{
            V End=Q+Polar(J,8+12*R);
            Petal(B,Q,End,2.8,1.,Tint(Dark,.32),Tint(Gold,.44),6);
        }
    }
    const V Aim=Polar(A.Angle),Side(-Aim.Y,Aim.X);
    const bool Anchored=A.Has(EPart::Root);
    const V Body=Centre+Aim*18;
    if(!A.Seeking&&!A.Returning&&!A.Settled&&!Anchored){
        V Q=Map(A.Food);
        if(A.Has(EPart::Jaw)){
            const V Dir=Polar(A.Clock*Coast.PreyTurn),Out(-Dir.Y,Dir.X);
            Bloom(B,Q,58,Hunt,.64);
            for(int Sign:{-1,1})Petal(B,Q,Q-Dir*36+Out*(Sign*15),6,3,Hunt,Ivory);
            Petal(B,Q-Dir*19,Q+Dir*20,11,0,Hunt,A.Pulsing()?Ivory:Rose);
            B.Fill(Q+Dir*9,V(4,4),Dark);
            if(A.Pulsing())B.Ring(Q,26,0,360,Aqua,2.);
        }else{
            Bloom(B,Q,48,Leaf,.81);
            for(int J=0;J<7;J++)B.Fill(Q+Polar(J*2.4+T,11.),V(5.,6.),Leaf);
            B.Fill(Q,V(7,7),Ivory);
        }
    }
    if(A.Has(EPart::Sail)){
        for(int J=0;J<14;J++){
            double F=FMath::Frac(J/14.+T*.36);
            V Ray=Body+Polar(J*2.4+.28*T,173-96*F);
            Bloom(B,Ray,14,Gold,.7*FMath::Sin(F*UE_PI),9);
            Bloom(B,Ray,4,Ivory,.9*FMath::Sin(F*UE_PI),7);
        }
    }
    if(!Anchored&&!A.Settled){
        for(int J=0;J<20;J++){
            double F=FMath::Frac(J/20.+T*.75);
            const V Q=Body-Aim*(100.+F*165)+Side*((J%2?1:-1)*(22+32*F+16*FMath::Sin(J+F*4)));
            if(A.Dashing())B.Stroke(Q,Q-Aim*89,Tint(Aqua,.57*(1-F)),2.);
            else Bloom(B,Q,4+F*8,A.Land()?Sand:Foam,.55*(1.-F),8);
        }
    }
    if(A.Seeking||A.Settled){
        V Q=Map({Coast.Meadow,-Coast.Cove})+(A.Settled?Aim*102.:V::ZeroVector);
        Bloom(B,Q,77,Leaf,.42);
        for(int J=0;J<12;J++)Petal(B,Q,Q+Polar(J*2.4,67-J*2),9,7,Grass,A.Dry?Sand:Leaf,9);
    }
    Bloom(B,Body+V(7,16),186,Dark,.83,24);
    if(Ancestor){Organism(B,Body,100,S.Colony[S.Focus].Budget,T,A.Angle,.78);return;}
    // Turn the complete dorsal skeleton, including the attached VFX, in map space.
    int Begin=B.Batch.TriangleList.Num();
    Beast(B,Body,Scale,S,T);
    const V Pivot=Body*B.Scale;
    auto Rotate=[&](auto& Vertex){
        V Delta=V(Vertex)-Pivot;
        Vertex=Pivot+Aim*Delta.X+Side*Delta.Y;
    };
    for(int J=Begin;J<B.Batch.TriangleList.Num();J++){
        auto& Triangle=B.Batch.TriangleList[J];
        Rotate(Triangle.V0_Pos);Rotate(Triangle.V1_Pos);Rotate(Triangle.V2_Pos);
    }
}
static void Landfall(FSheet& UI,const AGenesis& P,const FTrial& R)
{
    const auto& S=R.Slides[R.Selected];
    const auto& A=S.Animal;
    const V Size(UI.W,UI.H);
    const float M=Theme.Margin,X=UI.W-M-292;
    const double T=P.ReducedMotion?0.:A.Clock/Rules.EpochsPerSecond;
    const double Start=Rules.MyrPerEpoch*Rules.Epochs;
    const FString AgeText=FString::Printf(TEXT("%.0f million years"),Start+R.Era*Coast.MyrPerEpoch);
    FBrush Brush(UI.U,30000);
    if(R.SideBySide){
        const float Span=FMath::Min(480.f,(UI.W-50)/R.Slides.Num()),Left=(UI.W-Span*R.Slides.Num())*.5f,CY=UI.H*.48f;
        Sea(Brush,Size,T,R.Slides[0],1.,1.);
        for(int I=0;I<R.Slides.Num();I++){
            const auto& B=R.Slides[I];
            V Q(Left+(I+.55)*Span,CY+7.*FMath::Sin(T+I));
            Bloom(Brush,Q,Span*.59,Pigment(B.Animal),.25,30);
            if(I)Brush.Stroke(V(Left+I*Span,CY-223),V(Left+I*Span,CY+223),Tint(Slate,.28),1.);
            Beast(Brush,Q,Span*.00184,B,T+I*1.5,true);
        }
        Brush.Submit(UI.Hud);
        if(P.CleanView)return;
        UI.Text(TEXT("L A N D F A L L"),UI.W*.5f,52,20,Gold,.5);
        UI.Text(TEXT("One ancestor    /    ")+AgeText,UI.W*.5f,99,34,Ivory,.5);
        for(int I=0;I<R.Slides.Num();I++){
            const auto& B=R.Slides[I];
            const auto& Body=B.Animal;
            float Mid=Left+(I+.5f)*Span;
            UI.Text(P.SolarWorlds[B.World].Name,Mid,CY-181,28,Ivory,.5,Span-30);
            UI.Text(B.Diet(),Mid,CY-146,18,Slate,.5,Span-30);
            UI.Text(Body.Form(),Mid,CY+151,32,Pigment(Body),.5,Span-24);
            UI.Text(Body.FirstGrazing?TEXT("Amphibious"):Body.Has(EPart::Root)?TEXT("Anchored"):TEXT("Aquatic"),Mid,CY+189,Theme.Body,Ivory,.5,Span-24);
            FString Detail;
            for(const auto& E:Body.History)if(E.Part==EPart::Field||E.Part==EPart::Shell||E.Part==EPart::Air||
                E.Part==EPart::Sail||E.Part==EPart::Burst||E.Part==EPart::Foot||E.Part==EPart::Root){
                if(!Detail.IsEmpty())Detail+=TEXT("   /   ");
                Detail+=Parts[int(E.Part)].Label;
            }
            UI.Text(Detail,Mid,CY+228,Theme.Small,Slate,.5,Span-30);
        }
        UI.Dock({{TEXT("Tab"),TEXT("Follow")},{TEXT("P"),R.Playing?TEXT("Pause"):TEXT("Resume")},{TEXT("R"),TEXT("Replay")},{TEXT("Esc"),TEXT("Orbit")}});
        return;
    }
    CoastView(Brush,Size,S,T,R.Original);
    Brush.Submit(UI.Hud);
    if(P.CleanView)return;
    const auto Hue=Pigment(A);
    UI.Card(M,M,303,113,Hue);
    UI.Icon(EGlyph::Wave,M+29,M+26,21,Hue);
    UI.Text(TEXT("LANDFALL    /    ")+P.SolarWorlds[S.World].Name.ToUpper(),M+50,M+26,Theme.Small,Hue,0,233);
    UI.Text(R.Original?TEXT("Ancestral cell"):A.Form(),M+20,M+60,29,Ivory,0,264);
    UI.Text(FString::Printf(TEXT("%s    /    cell #%d"),S.Diet(),A.Source),M+20,M+91,Theme.Small,Slate,0,260);
    UI.Card(X,M,292,113,Gold);
    UI.Text(!R.Playing?TEXT("PAUSED"):R.Era==Coast.Epochs?TEXT("PRESENT DAY"):TEXT("DEEP TIME"),X+19,M+25,Theme.Caption,Gold);
    UI.Text(AgeText,X+19,M+58,26,Ivory,0,254);
    UI.Bar(X+19,M+89,254,float(R.Era)/Coast.Epochs,Gold);
    if(R.Wide){
        const float Panel=UI.W-M-355;
        UI.Card(Panel,156,355,418,Gold);
        UI.Text(TEXT("OTHER BRANCHES"),Panel+19,184,Theme.Small,Gold);
        UI.Text(TEXT("REQUIRES"),Panel+337,184,Theme.Caption,Slate,1);
        int Row=0;
        for(int I=0;I<UE_ARRAY_COUNT(Parts);I++){
            if(A.Has(EPart(I)))continue;
            FString Missing;
            for(int J=0;J<UE_ARRAY_COUNT(Parts);J++){
                if(!(Parts[I].Needs&Bit(EPart(J)))||A.Has(EPart(J)))continue;
                if(!Missing.IsEmpty())Missing+=TEXT(" + ");
                Missing+=Parts[J].Label;
            }
            const float LineY=215+Row++*23;
            UI.Text(Parts[I].Label,Panel+19,LineY,Theme.Small,Ivory,0,138);
            UI.Text(Missing.IsEmpty()?TEXT("Ready"):Missing,Panel+337,LineY,Theme.Caption,Missing.IsEmpty()?Aqua:Slate,1,170);
        }
        const FString Growth=FString::Printf(TEXT("Growth  %.0f%%     /     Gene reserve  %.0f%%"),
            100*A.Progress/Coast.Threshold,100*A.Stored/Coast.StoreLimit);
        UI.Text(A.History.Num()==Coast.Slots?TEXT("All trait slots are filled"):R.Era>=Coast.Epochs?
            TEXT("Adaptation window closed"):Growth,Panel+19,550,Theme.Small,Gold,0,316);
        UI.Card(M,156,303,418,Hue);
        UI.Text(TEXT("INHERITED TRAITS"),M+21,184,Theme.Small,Hue);
        for(int I=0;I<Coast.Slots;I++){
            float Y=225+I*38;
            if(I)UI.Line(M+25,Y-32,M+25,Y-5,Tint(Slate,.48),2);
            if(A.History.IsValidIndex(I)){
                const auto& E=A.History[I];
                UI.Icon(EGlyph::Spark,M+25,Y,14,Gold);
                UI.Text(Parts[int(E.Part)].Label,M+44,Y,Theme.Body,Ivory,0,155);
                UI.Text(FString::Printf(TEXT("%.0f Myr"),Start+E.Epoch*Coast.MyrPerEpoch),M+279,Y,Theme.Small,Slate,1);
            }else UI.Text(R.Era==Coast.Epochs?TEXT("Unused"):TEXT("Open"),M+44,Y,Theme.Small,Slate);
        }
    }
    float Y=UI.H-203;
    UI.Card(M,Y,303,104,Hue);
    UI.Text(A.Dry?TEXT("DROUGHT"):A.Land()?TEXT("ON LAND"):TEXT("TIDAL SEA"),M+21,Y+25,Theme.Caption,A.Dry?Rose:Aqua);
    UI.Text(FString::Printf(TEXT("Water  %.0f%%"),A.Water*100),M+282,Y+25,Theme.Caption,Slate,1);
    UI.Text(A.State(),M+21,Y+60,23,Ivory,0,262);
    UI.Bar(M+21,Y+84,261,A.Water,A.Water<Coast.TurnBack?Rose:Aqua);
    UI.Card(X,Y,292,104,Hue);
    UI.Text(FString::Printf(TEXT("ADAPTATIONS    %d / %d"),A.History.Num(),Coast.Slots),X+20,Y+25,Theme.Caption,Hue);
    UI.Text(A.History.Num()?Parts[int(A.History.Last().Part)].Label:TEXT("First division"),X+20,Y+60,23,Ivory);
    UI.Text(FString::Printf(TEXT("Energy  %.0f%%"),A.Energy*100),X+272,Y+25,Theme.Caption,Slate,1);
    UI.Bar(X+20,Y+84,252,A.Energy,Hue);
    UI.Dock({{TEXT("P"),R.Playing?TEXT("Pause"):TEXT("Resume")},{TEXT("Right"),TEXT("World")},{TEXT("Tab"),TEXT("Compare")},
        {TEXT("N"),TEXT("Traits")},{TEXT("G"),A.Has(EPart::Root)?TEXT("Rooted"):A.Seeking||A.Settled?TEXT("Return"):TEXT("Seek land")},{TEXT("K"),A.Dry?TEXT("Rain"):TEXT("Drought")},
        {TEXT("Space"),R.Original?TEXT("Present"):TEXT("Ancestor")},{TEXT("R"),TEXT("Replay")},{TEXT("Esc"),TEXT("Orbit")}});
}
static void Compare(FSheet& UI,const AGenesis& P,const FTrial& R,double T)
{
    const int Count=R.Slides.Num();
    const float Span=FMath::Min(485.f,(UI.W-50)/Count),Left=(UI.W-Span*Count)*.5f,CY=UI.H*.48f;
    FBrush Brush(UI.U,50000);
    Sea(Brush,{UI.W,UI.H},T,R.Slides[0],1.,1.);
    for(int I=0;I<Count;I++){
        const V Q(Left+(I+.56)*Span,CY+6.*FMath::Sin(T+I));
        const L Hue=Dye(R.Portraits[I]);
        Bloom(Brush,Q,Span*.63,Hue,.27,40);
        if(I)Brush.Stroke(V(Left+I*Span,CY-230),V(Left+I*Span,CY+230),Tint(Slate,.28),1.);
        Organism(Brush,Q,Span*.208,R.Portraits[I],T+I*1.35,-.25+.16*FMath::Sin(T*.6),.60);
    }
    Brush.Submit(UI.Hud);
    if(P.CleanView)return;
    UI.Text(TEXT("T H E    F I R S T    T I D E"),UI.W*.5f,51,Theme.Small,Gold,.5);
    UI.Text(FString::Printf(TEXT("One ancestor    /    %.1f million years"),R.Age*Rules.MyrPerEpoch),UI.W*.5f,97,36,Ivory,.5);
    for(int I=0;I<Count;I++){
        const auto& Branch=R.Slides[I];
        const float Mid=Left+(I+.5f)*Span;
        const FVector F=Branch.Shares();
        UI.Text(P.SolarWorlds[Branch.World].Name,Mid,CY-194,27,Ivory,.5,Span-22);
        UI.Text(FString::Printf(TEXT("%+.1f C    /    %s"),Branch.Niche.HeatC,Branch.Shade?TEXT("Shaded"):TEXT("Open sky")),Mid,CY-161,Theme.Small,Slate,.5,Span-22);
        UI.Text(Branch.Diet(),Mid,CY+177,29,Ivory,.5,Span-22);
        const float W=Span*.68f;
        float Start=Mid-W*.5f;
        auto Part=[&](float Amount,L Col){if(Amount>0)UI.Rect(Start,CY+210,Amount*W,6,Col);Start+=Amount*W;};
        Part(F.X,Sun);Part(F.Y,Leaf);Part(F.Z,Hunt);
        UI.Text(FString::Printf(TEXT("%.1f%% light    %.1f%% algae    %.1f%% prey"),F.X*100,F.Y*100,F.Z*100),Mid,CY+244,Theme.Small,Slate,.5,W);
    }
    UI.Dock({{TEXT("M"),TEXT("Multicellular")},{TEXT("Tab"),TEXT("Microscope")},{TEXT("P"),R.Age==Rules.Epochs?TEXT("Restart"):R.Playing?TEXT("Pause"):TEXT("Evolve")},{TEXT("Esc"),TEXT("Orbit")}});
}
}

void AGenesis::DrawTide(Illumination::FSheet& UI)
{
    using namespace Primordial;
    using namespace Illumination;
    auto& R=*Microcosm;
    if(R.Many){Primordial::Landfall(UI,*this,R);return;}
    const auto& S=R.Slides[R.Selected];
    const auto& C=S.Colony[S.Focus];
    const auto& Law=Primordial::Rules;
    const bool Founder=R.Original||!R.Age;
    const double T=ReducedMotion?0.:R.Seconds;
    if(R.SideBySide){Primordial::Compare(UI,*this,R,T);return;}
    const double Under=R.Seconds-Law.DiveSeconds;
    const bool Ready=Under>=Law.FocusSeconds;
    const float M=Theme.Margin,X=UI.W-M-286;
    const V Size(UI.W,UI.H),Centre=Size*.5;
    const FString& Name=SolarWorlds[S.World].Name;
    if(Under>-1.68){
        FBrush Brush(UI.U,17000);
        const double Fade=FMath::SmoothStep(-1.68,-.35,Under);
        const double LensScale=FMath::SmoothStep(0.,Law.FocusSeconds,Under);
        Sea(Brush,Size,T,S,Fade,LensScale);
        if(R.Wide)Field(Brush,Centre,S,T);
        else if(LensScale>0.){
            const V Q=Centre+V(46.+16.*FMath::Sin(.65*T),13.*FMath::Cos(.92*T)-18);
            Organism(Brush,Q,LensScale*176,Founder?R.Founder.Budget:R.Portraits[R.Selected],T,-.24+.17*FMath::Sin(.62*T),.85);
        }
        Brush.Submit(UI.Hud);
    }
    if(CleanView)return;
    UI.Card(M,M,292,105,Aqua);
    UI.Icon(EGlyph::Wave,M+30,M+26,22,Aqua);
    UI.Text(TEXT("THE FIRST TIDE"),M+53,M+27,Theme.Small,Aqua);
    UI.Text(Name,M+20,M+68,Theme.Head,Ivory,0,166);
    UI.Text(FString::Printf(TEXT("%+.1f C"),S.Niche.HeatC),M+272,M+68,Theme.Body,Slate,1);
    if(!Ready){
        UI.Card(X,M,286,105,Gold);
        UI.Text(Under<0?TEXT("ORBIT TO OCEAN"):TEXT("FOCUSING"),X+20,M+27,Theme.Small,Gold);
        UI.Text(Under<0?(Altitude>=1000?FString::Printf(TEXT("%.1f km"),Altitude/1000.):
            FString::Printf(TEXT("%.1f m"),Altitude)):FString(TEXT("A single drop")),X+20,M+68,Theme.Head);
        UI.Dock({{TEXT("Esc"),TEXT("Return to orbit")}});
        return;
    }
    const bool Done=R.Age>=Law.Epochs;
    UI.Card(X,M,286,119,Gold);
    UI.Text(Done?TEXT("TRIAL COMPLETE"):R.Playing?TEXT("DEEP TIME"):R.Age?TEXT("PAUSED"):TEXT("COMMON ANCESTOR"),X+20,M+25,Theme.Caption,Gold);
    UI.Text(FString::Printf(TEXT("%.1f million years"),R.Age*Law.MyrPerEpoch),X+20,M+59,27,Ivory,0,246);
    UI.Bar(X+20,M+93,246,float(R.Age)/Law.Epochs,Gold);
    const float Y=UI.H-291;
    UI.Card(M,Y,292,191,Aqua);
    UI.Text(Founder&&!R.Wide?TEXT("FOUNDER   /   TRAIT BUDGET"):TEXT("COLONY   /   RECENT ENERGY"),M+20,Y+26,Theme.Caption,Aqua);
    UI.Text(Founder&&!R.Wide?TEXT("First amoeba"):S.Diet(),M+20,Y+60,27);
    const FVector Food=S.Shares();
    const FVector Shares=Founder&&!R.Wide?R.Founder.Budget:Food;
    const L Colors[]={Sun,Leaf,Hunt};
    const TCHAR* Labels[]={TEXT("Light"),TEXT("Algae"),TEXT("Prey")};
    for(int I=0;I<3;I++){
        float Row=Y+97+I*31;
        UI.Text(Labels[I],M+20,Row,Theme.Small,Slate);
        UI.Bar(M+85,Row-3,118,Shares[I],Colors[I]);
        UI.Text(FString::Printf(TEXT("%.1f%%"),Shares[I]*100),M+270,Row,Theme.Small,Colors[I],1);
    }
    UI.Card(X,Y+42,286,149,Slate);
    UI.Text(FString::Printf(TEXT("WORLD  %d / %d    ג€¢    %s"),R.Selected+1,R.Slides.Num(),S.Shade?TEXT("SHADED"):TEXT("OPEN SKY")),X+20,Y+69,Theme.Caption,Slate);
    UI.Text(FString::Printf(TEXT("%d %s    /    %d %s"),S.Colony.Num(),S.Colony.Num()==1?TEXT("cell"):TEXT("cells"),
        S.Tree.Num()-1,S.Tree.Num()==2?TEXT("split"):TEXT("splits")),X+20,Y+106,Theme.Body);
    UI.Text(R.Wide?TEXT("Gold ring marks the parent"):R.Original?TEXT("Original specimen"):
        FString::Printf(TEXT("Lineage depth    %d"),S.Tree[C.Record].Depth),X+20,Y+150,Theme.Small,Aqua);
    UI.Dock({{TEXT("P"),Done?TEXT("Restart"):R.Playing?TEXT("Pause"):R.Age?TEXT("Resume"):TEXT("Transplant & evolve")},
        {TEXT("M"),TEXT("Multicellular")},{TEXT("Right"),TEXT("Next world")},{TEXT("Tab"),TEXT("Compare")},{TEXT("G"),R.Wide?TEXT("Close up"):TEXT("Colony")},
        {TEXT("Space"),R.Original?TEXT("Descendant"):TEXT("Ancestor")},{TEXT("K"),S.Shade?TEXT("Restore light"):TEXT("Shade")},
        {TEXT("Esc"),TEXT("Orbit")}});
}

namespace Primordial
{
// Fit a portrait by its actual extremities. Never trim long feelers to a fixed mask.
static void FramePortrait(FBrush& B,int Begin,V Center,V Box,bool Monochrome)
{
    auto& List=B.Batch.TriangleList;
    if(Begin==List.Num())return;
    FBox2D Bounds(ForceInit);
    for(int J=Begin;J<List.Num();J++){
        const auto& Face=List[J];
        Bounds+=V(Face.V0_Pos);Bounds+=V(Face.V1_Pos);Bounds+=V(Face.V2_Pos);
    }
    const V Size=Bounds.GetSize(),Mid=Bounds.GetCenter();
    const double K=FMath::Min(1.,FMath::Min(Box.X*B.Scale/FMath::Max(1.,Size.X),Box.Y*B.Scale/FMath::Max(1.,Size.Y)));
    auto Fit=[&](auto& Vertex){Vertex=Center*B.Scale+(V(Vertex)-Mid)*K;};
    for(int J=Begin;J<List.Num();J++){
        auto& Face=List[J];
        Fit(Face.V0_Pos);Fit(Face.V1_Pos);Fit(Face.V2_Pos);
        if(Monochrome)Face.V0_Color=Face.V1_Color=Face.V2_Color=L(.008f,.017f,.036f);
    }
}
void FBreath::DrawGallery(FSheet& UI,const AGenesis& P) const
{
    constexpr int Rows=FBodyRules::Rows,Count=UE_ARRAY_COUNT(Skies);
    const bool Focused=Ocean>=0;
    const float W=UI.W,H=UI.H,Span=Focused?W*.49f:W/Count,Pitch=Span/Rows;
    const float Row=H*.65f/Rows;
    const double T=P.ReducedMotion?0.:Seconds;
    const L Paper(.86f,.83f,.73f),Etching(.008f,.017f,.036f);
    const L Title=Silhouette?Etching:Ivory,Caption=Silhouette?Etching:Slate,Highlight=Silhouette?Etching:Gold;
    const L Tone[]={Aqua,Rose,L(.59f,.54f,1.f)};
    UI.Rect(0,0,W,H,Silhouette?Paper:L(.002f,.006f,.017f));
    UI.Text(TEXT("The Cambrian Atlas"),W*.035,H*.061,38,Title);
    UI.Text(FString::Printf(TEXT("One founder     /     %d million years"),Epoch),W*.964,H*.061,22,Highlight,1.f);
    UI.Line(W*.035,H*.112,W*.965,H*.112,Tint(Caption,.24),1);
    UI.Line(W*.035,H*.112,W*(.035+.93*Epoch/BreathRules.Samples),H*.112,Highlight,2);
    for(int I=0;I<Count;I++){
        if(Focused&&I!=Ocean)continue;
        const float X=Focused?0:I*Span;
        const L Color=Silhouette?Etching:Tone[I];
        if(X)UI.Line(X,H*.15,X,H*.87,Tint(Caption,.2),1);
        UI.Text(FString::Printf(TEXT("%d    %s"),I+1,Skies[I].Name),X+Span*.5,H*.16,25,Color,.5f);
        FBrush B(UI.U,23000);
        TSet<uint32> Masks;
        const int Total=Kin[I].Num()+1;
        for(int J=0;J<Total;J++){
            const V Q(X+Pitch*(.5+J%Rows),H*.195+Row*(.5+J/Rows));
            const auto& S=Specimen(I,J);
            Masks.Add(S.Animal.Mask);
            const float Size=FMath::Min(Pitch,Row);
            if(!Silhouette)Bloom(B,Q,Size*.61,Color,.055);
            if(Focused&&J==Selection)B.Ring(Q,Size*.47,0,360,Highlight,1.8f);
            const int Begin=B.Batch.TriangleList.Num();
            Beast(B,Q,Size/413.,S,T+J*.73,true);
            FramePortrait(B,Begin,Q,V(Pitch*.847,Row*.83),Silhouette);
        }
        B.Submit(UI.Hud);
        UI.Text(Total==1?TEXT("Before the split"):FString::Printf(TEXT("%d branches    /    %d ability sets"),Total,Masks.Num()),
            X+Span*.5,H*.875,19,Caption,.5f);
    }
    if(Focused){
        const float M=W*.745;
        const auto& S=Specimen(Ocean,Selection);
        const auto& A=S.Animal;
        const auto& G=*A.Body;
        UI.Line(Span,H*.15,Span,H*.87,Tint(Caption,.28),1);
        UI.Text(FString::Printf(TEXT("%02d    /    %s"),Kin[Ocean].IsEmpty()?1:Selection+1,A.Form()),M,H*.169,30,Title,.5f);
        FBrush B(UI.U,7000);
        V Centre(M,H*.414);
        if(!Silhouette){
            Bloom(B,Centre,H*.303,Tone[Ocean],.11,60);
            for(int J=0;J<3;J++)B.Ring(Centre,H*(.125+J*.038),0,360,Tint(Tone[Ocean],.12),1);
        }
        const int Closeup=B.Batch.TriangleList.Num();
        Beast(B,Centre,H*.00119,S,T+Selection*.73,true,Silhouette);
        FramePortrait(B,Closeup,Centre,V(Span*.86,H*.389),Silhouette);
        const int N=A.History.Num();
        const float Step=FMath::Min(W*.05f,W*.45f/FMath::Max(1,N));
        for(int J=0;J<N;J++){
            const auto& Event=A.History[J];
            const V Q(M+Step*(J-(N-1)*.5),H*.838);
            FAnimal Ancestor;
            Ancestor.Body=Event.Body;
            Ancestor.Stores=Event.Stores;
            Ancestor.Affinity=A.Affinity;
            for(int K=0;K<=J;K++)Ancestor.Mask|=Bit(A.History[K].Part);
            const int Begin=B.Batch.TriangleList.Num();
            Anatomy(B,Q,Step/424.,Ancestor,T+Selection*.73,true);
            FramePortrait(B,Begin,Q,V(Step*.86,H*.078),Silhouette);
            UI.Text(Parts[int(Event.Part)].Label,Q.X,H*.89,15,Caption,.5f,Step*.94);
        }
        B.Submit(UI.Hud);
        if(A.Has(EPart::Gut)||A.Has(EPart::Fin)||A.Has(EPart::Shell)){
            UI.Text(FString::Printf(TEXT("%d segments    /    %d eyes    /    %d fins    /    %d feet"),G.Count,
                2*G.Pairs(EPart::Eye),2*G.Pairs(EPart::Fin),2*G.Pairs(EPart::Foot)),M,H*.655,22,Title,.5f,Span*.9);
            UI.Text(FString::Printf(TEXT("Sight %.1f%%    /    Swim %.2f%% per step    /    Guard %.0f%%"),
                A.Sight()*100,A.SwimSpeed()*100,A.Guard()*100),M,H*.703,19,Caption,.5f,Span*.9);
        }else UI.Text(A.Has(EPart::Bond)?TEXT("Bonded cells"):TEXT("Single cell"),M,H*.68,22,Title,.5f);
        UI.Line(M-Span*.42,H*.758,M+Span*.42,H*.758,Tint(Caption,.22),1);
        if(!N)UI.Text(TEXT("Awaiting the first adaptation"),M,H*.83,19,Caption,.5f);
    }
    UI.Dock({{TEXT("1 2 3"),TEXT("Oceans")},{TEXT("Up Down"),TEXT("Branch")},{TEXT("S"),Silhouette?TEXT("Color"):TEXT("Silhouette")},
        {TEXT("Left Right"),TEXT("Time")},{TEXT("Space"),Epoch==BreathRules.Samples?TEXT("Replay"):Paused?TEXT("Resume"):TEXT("Pause")},{TEXT("G"),TEXT("Planets")}});
}
void FBreath::Draw(FSheet& UI,const AGenesis& P) const
{
    if(Gallery){DrawGallery(UI,P);return;}
    const float W=UI.W,H=UI.H,Mid=W*.5f;
    const float Span=W/UE_ARRAY_COUNT(Skies);
    const double Fraction=double(Epoch)/BreathRules.Samples;
    const double Time=P.ReducedMotion?0.:Seconds;
    UI.Text(TEXT("The Breath of Life"),Mid,H*.052,41,Ivory,.5f);
    UI.Text(FString::Printf(TEXT("%s     /     One founder     /     %d million years"),*P.SolarWorlds[Source].Name,Epoch),Mid,H*.103,20,Gold,.5f);
    UI.Line(Mid-W*.28,H*.135,Mid+W*.28,H*.135,Tint(Slate,.32),2);
    UI.Line(Mid-W*.28,H*.135,Mid-W*.28+W*.56*Fraction,H*.135,Gold,2);
    UI.Icon(EGlyph::Spark,Mid-W*.28+W*.56*Fraction,H*.135,13,Gold);
    for(int I=0;I<UE_ARRAY_COUNT(Skies);I++){
        const auto& World=Worlds[I];
        const auto& S=World.Native;
        const auto& A=S.Animal;
        const auto& G=S.Exchange.Gas;
        const float X=Span*(I+.5f),Width=FMath::Min(Span*.79f,395.f);
        const L Hue=FMath::Lerp(FMath::Lerp(Aqua,Gold,float(G.Rock)),L(.53f,.52f,1.f),float(G.Methane*5.));
        if(I)UI.Line(I*Span,H*.19,I*Span,H*.852,Tint(Slate,.23),1);
        UI.Text(Skies[I].Name,X,H*.169,25,Hue,.5f,Width);
        FBrush Brush(UI.U,5000);
        const V Planet(X,H*.342);
        const float R=H*.143;
        // Atmospheric tint is a composition overlay on identical terrain.
        const L Haze=FMath::Lerp(L(.48f,.11f,.015f),L(.01f,.64f,1.f),float(G.Oxygen/BreathRules.MaxOxygen));
        const double Pigment=BreathRules.PigmentBenefit*G.Nutrients;
        for(int J=0;J<96;J++){
            const V U=Polar(J*UE_DOUBLE_PI/48),D=Polar((J+1)*UE_DOUBLE_PI/48);
            Brush.Ribbon(Planet+U*R,Planet+D*R,Planet+D*R*1.22,Planet+U*R*1.22,Tint(Haze,.32),Tint(Haze,0));
        }
        Brush.Fill(Planet,V(R),Tint(Haze,.06+G.Methane*1.6),64);
        const double Lens=FMath::Min(H*.116,Span*.224);
        const V Centre(X,H*.557);
        Brush.Fill(Centre,V(Lens),L(.002f,.012f,.036f,.966f),72);
        Bloom(Brush,Centre,Lens,Hue,.12+Pigment*.32,40);
        // Clip the same moving coastline used for hydration to the specimen lens.
        if(A.Has(EPart::Foot)){
            constexpr int Bands=64;
            auto Bank=[&](double VPos,V& Start,V& End){
                const double Edge=FMath::Sqrt(FMath::Max(0.,1.-VPos*VPos));
                const double Distance=(A.Line(A.Point.Y+VPos*Coast.Cove)-A.Point.X)/Coast.Cove;
                Start=Centre+V(FMath::Clamp(Distance,-Edge,Edge),VPos)*Lens;
                End=Centre+V(Edge,VPos)*Lens;
                return Distance;
            };
            V Start,End;
            double Previous=Bank(-1,Start,End);
            for(int J=1;J<=Bands;J++){
                V U,D;
                const double Position=Bank(2.*J/Bands-1.,U,D);
                Brush.Ribbon(Start,U,D,End,L(.12f,.24f,.09f,.94f),L(.025f,.12f,.065f,.94f));
                if(FMath::Abs(Position)<1&&FMath::Abs(Previous)<1)Brush.Stroke(Start,U,Tint(Gold,.65),2.5f);
                Start=U;End=D;Previous=Position;
            }
        }
        if(A.Pulsing()){
            const double Phase=double(A.Clock-A.NextPulse+Coast.Recharge)/Coast.FlashSteps;
            Brush.Ring(Centre,Lens*(.33+.65*Phase),0,360,Tint(Aqua,1.-Phase),2.f);
        }
        Brush.Ring(Centre,Lens,0,360,Tint(Hue,.63),1.35f);
        for(int J=0;J<23;J++){
            const V Speck=Centre+Polar(J*2.4+Time*.1,Lens*(.46+.48*FMath::Abs(FMath::Sin(J*1.2))));
            Brush.Fill(Speck,V(.6+G.Nutrients),Tint(Hue,.5),6);
        }
        if(A.Mask){
            const int Begin=Brush.Batch.TriangleList.Num();
            Beast(Brush,Centre,Lens*.0024*A.Size,S,Time,true);
            FramePortrait(Brush,Begin,Centre,V(Lens*1.65,Lens*1.48),false);
        }
        else Organism(Brush,Centre,Lens*.31,S.Colony[S.Focus].Budget,Time,-.23,.40);
        Brush.Submit(UI.Hud);
        UI.Text(Epoch?World.Status(Climate):TEXT("Founder cell"),X,H*.706,29,Ivory,.5f,Width);
        const TCHAR* Trait=A.History.IsEmpty()?(Epoch?S.Diet():TEXT("Shared origin")):Parts[int(A.History.Last().Part)].Label;
        if(A.Settled||A.Seeking||A.Returning||A.Pulsing()||A.PinchSteps||A.Touching||A.Heard||A.Scented||A.Glowing||A.Envenomed())Trait=A.State();
        UI.Text(FString::Printf(TEXT("%s    /    %.2fx size    /    %d %s"),Trait,A.Size,
            A.History.Num(),A.History.Num()==1?TEXT("trait"):TEXT("traits")),X,H*.749,Theme.Body,Slate,.5f,Width);
        if(Details){
            UI.Text(FString::Printf(TEXT("O2 %.1f%%    CO2 %.1f%%    CH4 %.1f%%    N2 %.1f%%"),
                G.Oxygen*100,G.Carbon*100,G.Methane*100,G.Nitrogen()*100),X,H*.80,Theme.Body,Hue,.5f,Width);
            UI.Text(FString::Printf(TEXT("Nutrients %.0f%%    /    Minerals %.0f%%    /    %+.1f C"),
                G.Nutrients*100,G.Rock*100,S.Niche.HeatC),X,H*.851,Theme.Small,Slate,.5f,Width);
        }else{
            UI.Text(FString::Printf(TEXT("Oxygen  %.1f%%"),100*G.Oxygen),X-Width*.5,H*.806,Theme.Body,Hue);
            const float Left=X-Width*.5f+140,Right=X+Width*.5f;
            UI.Line(Left,H*.833,Right,H*.833,Tint(Slate,.38),1.5f);
            auto Plot=[&](int N){return V(Left+(Right-Left)*N/BreathRules.Samples,
                H*(.833-.065*Oxygen[I][N]/BreathRules.MaxOxygen));};
            FBrush Graph(UI.U,1000);
            for(int N=0;N<Epoch;N+=5)Graph.Stroke(Plot(N),Plot(FMath::Min(Epoch,N+5)),Hue,2.4f);
            Graph.Fill(Plot(Epoch),V(3.),Hue);
            Graph.Submit(UI.Hud);
            UI.Text(FString::Printf(TEXT("Nutrients  %.0f%%    /    Minerals  %.0f%%"),
                G.Nutrients*100,G.Rock*100),X,H*.866,Theme.Small,Slate,.5f,Width);
        }
    }
    if(P.Director)UI.Text(TEXT("Identical terrain and sunlight     /     Different air and ocean chemistry"),Mid,H*.942,19,Slate,.5f);
    else UI.Dock({{TEXT("G"),TEXT("Family tree")},{TEXT("Space"),Epoch==BreathRules.Samples?TEXT("Replay"):Paused?TEXT("Resume"):TEXT("Pause")},
        {TEXT("Left"),TEXT("Earlier")},{TEXT("Right"),TEXT("Later")},{TEXT("N"),Details?TEXT("History"):TEXT("Chemistry")},
        {TEXT("R"),TEXT("Restart")},{TEXT("Esc"),TEXT("Survey")}});
}
}

void AGenesis::DrawPond(Illumination::FSheet& UI)
{
    using namespace Illumination;
    using namespace Primordial;
    if(PondLens.Trial){PondLens.Trial->Draw(UI,Director,ReducedMotion);return;}
    const auto& Patch=*Forest->Now.Samples[Bank];
    const auto& S=Patch.Life.Native;
    const auto& A=S.Animal;
    const auto& Cell=S.Colony[S.Focus];
    const auto& G=S.Exchange.Gas;
    const auto& R=PondRules;
    const V Size(UI.W,UI.H),Mid=Size*.5;
    const double T=ReducedMotion?0.:PondLens.Time;
    const double Z=PondLens.Zoom;
    const bool Following=PondLens.Tracking&&A.Visible();
    const double Fade=Following?0.:FMath::SmoothStep(R.SurfaceZoom-.04,R.SurfaceZoom+.07,Z);
    const double Focus=FMath::SmoothStep(R.SurfaceZoom,1.,Z);
    const bool Fast=Patch.Fast;
    const L Lilac(.69f,.43f,1.f),Accent=Fast?Lilac:Aqua;
    const float M=Theme.Margin;
    const double Age=Patch.Epoch+Patch.Debt;
    const double Close=1.-FMath::SmoothStep(0.,6.,Age);
    const double Window=FMath::Lerp(R.FieldWidthM,R.CellRadiusM*5.2,Close);
    const double View=FMath::Exp(FMath::Lerp(FMath::Loge(FloorMetres),FMath::Loge(Window),Focus));
    if(Fade>0.){
        FBrush B(UI.U,23000);
        Sea(B,Size,T,S,Fade,Focus);
        // Successive scales of suspended flecks give a continuous optical approach.
        FRandomStream Flecks(Patch.Seed);
        for(int I=0;I<360;I++){
            const double Phase=FMath::Frac(Flecks.FRand()+Focus*2.7);
            const double Turn=Flecks.FRand()*UE_DOUBLE_PI;
            const V Q=Mid+Polar(Turn,Size.X*FMath::Square(Phase)*.71);
            const double Alpha=Fade*FMath::Sin(Phase*UE_DOUBLE_PI);
            const L Tone=I%5?Aqua:Gold;
            Bloom(B,Q,Phase*12,Tone,.27*Alpha,8);
            if(I%3==0)B.Fill(Q,V(Phase*2.8),Tint(Tone,Alpha*.6),6);
        }
        const double Magnification=FMath::Min(1.,Window/View);
        const double Radius=Size.Y*.385*Magnification;
        if(Radius>2.){
            const double Span=Radius*1.36;
            const V Drift=V(FMath::Sin(T*.83)*6,FMath::Cos(T*.57)*8)*Magnification;
            if(!A.Mask){
                for(const auto& Food:S.Plankton){
                    if(Food.Cooldown)continue;
                    const V Point=Mid+Food.Point*Span;
                    const L Col=Food.Swimmer?Hunt:Leaf;
                    Bloom(B,Point,16*Magnification,Col,.52);
                    B.Fill(Point,V(3.4*Magnification),Col,8);
                }
                for(int J=0;J<S.Colony.Num();J++){
                    const auto& Live=S.Colony[J];
                    const V Q=Mid+Live.Point*Span+Drift*Close;
                    const double Width=FMath::Lerp(Span*R.CellRadiusM/R.FieldWidthM,Radius*.53,Close);
                    const double Angle=Live.Velocity.IsNearlyZero()?-.28:FMath::Atan2(Live.Velocity.Y,Live.Velocity.X);
                    if(J==S.Focus&&Close<.5)B.Ring(Q,Width*1.66,0,360,Tint(Gold,.86),1.5f);
                    Organism(B,Q,Width,Live.Budget,T+J,Angle,.76);
                }
            }else{
                // Keep the selected branch readable as its anatomy develops.
                const double Grown=FMath::SmoothStep(0.,30.,double(A.Clock-A.History[0].Epoch));
                const V Q=Mid+Drift+V(A.Point.X-.38,A.Point.Y)*Radius*.44;
                const int Begin=B.Batch.TriangleList.Num();
                Beast(B,Q,Radius*(.001+.0032*Grown)*FMath::Sqrt(A.Size),S,T);
                FramePortrait(B,Begin,Q,V(Radius*1.46,Radius*1.2),false);
                if(A.Pulsing()){
                    const double Phase=double(A.Clock-A.NextPulse+Primordial::Coast.Recharge)/Primordial::Coast.FlashSteps;
                    B.Ring(Q,Radius*(.58+Phase*.42),0,360,Tint(Aqua,.93-Phase*.91),2.2f);
                }
            }
            for(int J=0;J<4;J++)B.Ring(Mid,Radius,J*90.+20,J*90.+70,Tint(Accent,.55),1.4f);
            if(Fast){
                const double Spin=FMath::Fmod(T*23.,360.);
                for(int K=1;K<=7;K++)B.Ring(Mid,Radius*(1.+.009*K),0,360,Tint(Lilac,.23/K),3.f);
                for(int K=0;K<60;K++){
                    const double Turn=(K*6+Spin)*UE_DOUBLE_PI/180.;
                    const V Q=Mid+Polar(Turn,Radius);
                    if(K%5==0){
                        Bloom(B,Q,17,Lilac,.88);
                        B.Fill(Q,V(2.6),Ivory,10);
                    }
                    B.Stroke(Q,Mid+Polar(Turn,Radius*(K%5?.988:.951)),Tint(Ivory,.72),1.5f);
                }
                for(int K=0;K<3;K++){
                    const double Phase=FMath::Frac(T*.59+K/3.);
                    B.Ring(Mid,Radius*(.77+.23*Phase),0,360,Tint(Lilac,Phase*.45),2.1f);
                }
            }
        }
        B.Submit(UI.Hud);
    }
    if(CleanView)return;
    if(Following&&PondLens.Approach<1.)UI.Rect(0,0,UI.W,UI.H,Tint(Aqua,1.-PondLens.Approach));
    const bool Micro=Z>R.SurfaceZoom+.07;
    const float Right=UI.W-M-292;
    UI.Card(M,M,292,119,Aqua);
    UI.Icon(Micro?EGlyph::Eye:EGlyph::Wave,M+31,M+25,23,Aqua);
    UI.Text(FString::Printf(TEXT("%s   /   %s"),*SolarWorlds[ActiveWorld].Name,Bank?TEXT("Oasis"):TEXT("Pond")),M+54,M+26,Theme.Small,Aqua);
    UI.Text(Following?A.GaitName():Micro?(A.Mask?A.Form():Patch.Epoch?S.Diet():TEXT("Founder cell")):
        Z<R.SurveyZoom*.75?TEXT("Water survey"):Patch.Mat>.12?TEXT("Living bloom"):TEXT("Open water"),M+20,M+63,Theme.Head,Ivory,0,252);
    const FString ScaleLabel=Z<=R.SurfaceZoom?
        (Altitude>1000.?FString::Printf(TEXT("%.1f km above site"),Altitude*.001):FString::Printf(TEXT("%.1f m above site"),Altitude)):
        View>.001?FString::Printf(TEXT("%.2f mm field"),View*1.e3):FString::Printf(TEXT("%.0f microns across"),View*1.e6);
    UI.Text(Following?FString::Printf(TEXT("%.2f m    /    %d legs    /    %d fins"),A.Motion.LengthM,
        A.Body->Pairs(EPart::Foot)*2,A.Body->Pairs(EPart::Fin)*2):
        Micro&&A.Motion.LengthM>0?FString::Printf(TEXT("Body length   %.2f mm"),A.Motion.LengthM*1000.):ScaleLabel,M+20,M+97,Theme.Body,Slate,0,253);
    UI.Card(Right,M,292,119,Accent);
    UI.Icon(EGlyph::Clock,Right+29,M+25,22,Accent);
    UI.Text(Fast?TEXT("TIME BUBBLE"):TEXT("LOCAL TIME"),Right+50,M+25,Theme.Small,Accent);
    UI.Text(PondLens.Paused?TEXT("Paused"):FString::Printf(TEXT("%.0fx"),Patch.Rate()),Right+273,M+25,Theme.Small,Gold,1);
    UI.Text(FString::Printf(TEXT("%d million years"),Patch.Epoch),Right+18,M+63,Theme.Head,Ivory,0,256);
    UI.Text(TEXT("Planet clock held"),Right+18,M+97,Theme.Body,Slate);
    const float Bottom=UI.H-Theme.Margin-154;
    UI.Card(M,Bottom,292,92,Leaf);
    UI.Text(Following?TEXT("STAMINA"):TEXT("POND SURFACE"),M+19,Bottom+22,Theme.Small,Leaf);
    UI.Text(Following?FString::Printf(TEXT("%.0f%%"),A.Motion.Stamina*100):FString::Printf(TEXT("%.0f%% bloom"),Patch.Mat*100),M+18,Bottom+55,Theme.Head,Ivory,0,253);
    UI.Bar(M+19,Bottom+78,251,Following?A.Motion.Stamina:Patch.Mat,Leaf);
    UI.Card(Right,Bottom,292,92,Gold);
    const int Record=A.Mask?A.Record:Cell.Record;
    UI.Text(FString::Printf(TEXT("LINEAGE    /    DEPTH %d"),S.Tree[Record].Depth),Right+18,Bottom+22,Theme.Small,Gold);
    if(A.Mask){
        UI.Text(Micro?Parts[int(A.History.Last().Part)].Label:A.Form(),Right+18,Bottom+54,Theme.Head,Ivory,0,187);
        UI.Text(FString::Printf(TEXT("%d / %d"),A.History.Num(),Primordial::Coast.Slots),Right+272,Bottom+55,Theme.Body,Slate,1);
        UI.Bar(Right+18,Bottom+78,251,double(A.History.Num())/Primordial::Coast.Slots,Gold);
    }else{
        UI.Text(FString::Printf(TEXT("%d %s"),S.Colony.Num(),S.Colony.Num()==1?TEXT("cell"):TEXT("cells")),Right+18,Bottom+54,Theme.Head);
        UI.Bar(Right+18,Bottom+78,251,double(S.Colony.Num())/Primordial::Rules.Capacity,Gold);
    }
    if(Following){
        const bool Fly=A.Lift()>=A.Motion.Gravity;
        UI.Plate(UI.W*.5-197,Bottom+39,394,45,14,Ink,Ink);
        UI.Text(!A.Has(EPart::Foot)?(A.Has(EPart::Fin)?TEXT("Swimming fins"):TEXT("Body undulation")):!A.CanLeap()?TEXT("Developing legs"):
            Fly?TEXT("Swim   /   Sprint   /   Jump   /   Fly"):TEXT("Swim   /   Sprint   /   Jump"),
            UI.W*.5,Bottom+62,20,Gold,.5f,368);
    }else if(!Micro&&Z>=R.SurveyZoom-.05&&Z<R.SurfaceZoom){
        UI.Plate(UI.W*.5-187,Bottom+39,374,45,14,Ink,Ink);
        UI.Text(FString::Printf(TEXT("Nutrients %.0f%%    /    Oxygen %.1f%%"),G.Nutrients*100,G.Oxygen*100),
            UI.W*.5,Bottom+63,20,Ivory,.5f);
    }
    if(!Director&&Following)UI.Dock({{TEXT("N"),TEXT("DNA")},{TEXT("L"),TEXT("Biomes")},{TEXT("F"),TEXT("Pond")},{TEXT("G"),A.Settled||A.Seeking?TEXT("Return"):TEXT("Seek shore")},
        {TEXT("J"),TEXT("Jump")},{TEXT("B"),Fast?TEXT("Release"):TEXT("Bubble")},{TEXT("P"),PondLens.Paused?TEXT("Resume"):TEXT("Pause")},{TEXT("Esc"),TEXT("Lake")}});
    else if(!Director)UI.Dock({{TEXT("N"),TEXT("DNA")},{TEXT("L"),TEXT("Biomes")},{TEXT("F"),PondLens.Tracking?TEXT("Awaiting growth"):TEXT("Follow")},{TEXT("Wheel"),TEXT("Zoom")},{TEXT("Space"),PondLens.Target>=1.?TEXT("Pond"):TEXT("Dive")},
        {TEXT("B"),Fast?TEXT("Release"):TEXT("Time bubble")},{TEXT("P"),PondLens.Paused?TEXT("Resume"):TEXT("Pause")},
        {TEXT("Home"),TEXT("Orbit")},{TEXT("Esc"),TEXT("Lake")}});
}

namespace Primordial
{
// One render target per open lens. Redraw a staggered slice of the grid
// as growth progresses, and settle every tile on pause or the last step.
struct FPortraitCache
{
    TStrongObjectPtr<UTextureRenderTarget2D> Texture;
    int Updated[FAtlasRules::Sites];
    int Focus[FAtlasRules::Sites];
    int Highlight=-1;
    bool Still=false;
    FPortraitCache(int W,int H,bool Reduced):Texture(NewObject<UTextureRenderTarget2D>()),Still(Reduced)
    {
        Texture->ClearColor=FLinearColor(.004f,.012f,.028f);
        Texture->InitCustomFormat(W,H,PF_B8G8R8A8,true);
        Texture->UpdateResourceImmediate(true);
        for(int& Stamp:Updated)Stamp=-1;
        for(int& Index:Focus)Index=-1;
    }
};
void FTransplant::DrawAtlas(FSheet& UI,bool Clean,bool ReducedMotion) const
{
    const auto& R=GenomeLaw;
    const auto& P=Plots[Site];
    const bool Tree=Node>=0;
    const auto* Sample=Tree?&P.Fossils[Node].Animal:P.Focus<0?nullptr:&P.Beds[P.Focus].Line.Animal;
    const float W=UI.W,H=UI.H,Left=W*.037f,Edge=W*.593f,X=W*.79f,Room=W*.35f;
    const L Fog(.40f,.59f,.71f),InkBlue(.004f,.012f,.028f),TileBlue(.013f,.036f,.064f);
    const double T=ReducedMotion?0.:Seconds+UI.Time*.3;
    const double StepMyr=R.YearsPerStep/1.e6;
    const int Age=Tree?P.Fossils[Node].Era*R.ArchiveEvery:Tick;
    int Living=0;
    for(const auto& Region:Plots)Living+=Region.Count>0;
    UI.Rect(0,0,W,H,InkBlue);
    UI.Text(TEXT("The Code of Life"),Left,H*.057,36,Ivory);
    UI.Text(FString::Printf(TEXT("%d / %d sites alive"),Living,Plots.Num()),W*.49,H*.058,21,Aqua,.5);
    UI.Text(FString::Printf(TEXT("%.1f million years"),StepMyr*Tick),W-Left,H*.057,27,Gold,1);
    UI.Line(Left,H*.108,W-Left,H*.108,Tint(Fog,.23),2);
    UI.Line(Left,H*.108,Left+(W-2*Left)*Tick/R.Steps,H*.108,Aqua,3);
    UI.Line(Edge,H*.145,Edge,H*.883,Tint(Fog,.24),1.5);
    FBrush B(UI.U,Tree?6400:96);
    const float Width=Edge-Left*1.7f;
    if(!Tree){
        UI.Text(TEXT("One ancestor   /   100 habitats"),Left,H*.16,23,Ivory);
        UI.Text(TEXT("Cold to warm"),Left+Width,H*.16,18,Fog,1);
        const int PixelW=FMath::CeilToInt(Width*UI.U),PixelH=FMath::CeilToInt(H*.675f*UI.U);
        if(!Portraits||Portraits->Texture->SizeX!=PixelW||Portraits->Texture->SizeY!=PixelH||Portraits->Still!=ReducedMotion)
            Portraits=MakeShared<FPortraitCache>(PixelW,PixelH,ReducedMotion);
        auto& Cache=*Portraits;
        const V GridOrigin=V(FMath::RoundToInt(Left*UI.U),FMath::RoundToInt(H*.202*UI.U))/UI.U;
        const double DX=PixelW/(UI.U*R.Side),DY=PixelH/(UI.U*R.Side);
        FBrush Tiles(UI.U,0);
        for(int I=0;I<Plots.Num();I++){
            const auto& Plot=Plots[I];
            const bool Selected=I==Site;
            const int Last=Cache.Updated[I];
            const bool Due=Last!=Tick&&(Paused||Tick==R.Steps||Selected||
                (Last+I)/R.PortraitInterval!=(Tick+I)/R.PortraitInterval);
            if(Last>=0&&!Due&&Plot.Focus==Cache.Focus[I]&&Selected==(Cache.Highlight==I))continue;
            Cache.Updated[I]=Tick;
            Cache.Focus[I]=Plot.Focus;
            const V Centre((I%R.Side+.5)*DX,(I/R.Side+.5)*DY);
            const L Tone=FMath::Lerp(Aqua,Rose,float(I)/(Plots.Num()-1));
            const V Offset(DX*.46,DY*.46);
            const V NW=Centre-Offset,NE=Centre+V(Offset.X,-Offset.Y),SE=Centre+Offset,SW=Centre+V(-Offset.X,Offset.Y);
            Tiles.Ribbon(NW,NE,SE,SW,InkBlue,InkBlue);
            Tiles.Ribbon(NW,NE,SE,SW,Selected?Tint(Gold,.22):TileBlue,Selected?Tint(Gold,.045):Tint(Tone,.021));
            if(Plot.Focus>=0){
                const int Begin=Tiles.Batch.TriangleList.Num();
                Anatomy(Tiles,Centre,.205,Plot.Beds[Plot.Focus].Line.Animal,T,true);
                FramePortrait(Tiles,Begin,Centre,V(DX*.82,DY*.81),false);
            }else{
                Tiles.Stroke(Centre-V(5),Centre+V(5),Rose,2);
                Tiles.Stroke(Centre-V(-5,5),Centre+V(-5,5),Rose,2);
            }
        }
        Cache.Highlight=Site;
        if(!Tiles.Batch.TriangleList.IsEmpty()){
            auto* World=UI.Hud.GetWorld();
            FCanvas Target(Cache.Texture->GameThread_GetRenderTargetResource(),nullptr,World,World->GetFeatureLevel());
            Target.DrawItem(Tiles.Batch);
            Target.Flush_GameThread();
        }
        FCanvasTileItem Grid(GridOrigin*UI.U,Cache.Texture->GetResource(),V(PixelW,PixelH),L::White);
        Grid.BlendMode=SE_BLEND_Opaque;
        UI.Hud.SheetCanvas()->DrawItem(Grid);
        for(int Y:{-1,1})for(int Side:{-1,1}){
            const V Corner=GridOrigin+V((Site%R.Side+.5+.46*Side)*DX,(Site/R.Side+.5+.46*Y)*DY);
            B.Stroke(Corner,Corner-V(Side*12,0),Gold,3);
            B.Stroke(Corner,Corner-V(0,Y*12),Gold,3);
        }
    }else{
        UI.Text(TEXT("Family tree"),Left,H*.16,25,Ivory);
        UI.Text(TEXT("Gold   ancestry      /      Grey   lost branches"),Left+Width,H*.16,18,Fog,1,Width*.68);
        const int Levels=R.Steps/R.ArchiveEvery+1;
        TArray<int> Counts,Rank;
        Counts.Init(0,Levels);Rank.Init(0,Levels);
        const auto& Book=P.Fossils;
        TArray<int> Status;
        Status.Init(0,Book.Num());
        for(const auto& Fossil:Book)++Counts[Fossil.Era];
        for(const auto& Bed:P.Beds)if(Bed.Family>=0)Status[Bed.Last]=1;
        Status[Node]=2;
        for(int I=Book.Num()-1;I>0;I--){
            const int Parent=Book[I].Parent;
            Status[Parent]=FMath::Max(Status[Parent],Status[I]);
        }
        auto At=[&](int Era){return Left+Width*(.03f+.94f*Era/(Levels-1));};
        for(int K=0;K<Levels;K++){
            const float U=At(K);
            B.Stroke(V(U,H*.24),V(U,H*.817),Tint(Fog,.12),1);
            UI.Text(FString::FromInt(FMath::RoundToInt(K*R.ArchiveEvery*StepMyr)),U,H*.855,17,Fog,.5);
        }
        UI.Text(TEXT("Million years since dispersal"),Left+Width*.5,H*.9,17,Fog,.5);
        TArray<V> Spots;
        for(int I=0;I<Book.Num();I++){
            const int K=Book[I].Era;
            const double Spacing=H*.58/FMath::Max(Counts[K],4);
            const V End(At(K),H*.53+(Rank[K]++-(Counts[K]-1)*.5)*Spacing);
            Spots.Add(End);
            if(!I)continue;
            const V Start=Spots[Book[I].Parent];
            const L Tone=Status[I]==2?Gold:Status[I]?Aqua:Fog;
            const auto DyeLine=Tint(Tone,Status[I]?1.:.34);
            const V Elbow=Start+V((End.X-Start.X)*.25,0);
            B.Stroke(Start,Elbow,DyeLine,Status[I]?3:1.5);
            B.Stroke(Elbow,End,DyeLine,Status[I]?3:1.5);
        }
        for(int I=0;I<Book.Num();I++){
            B.Fill(Spots[I],V(Status[I]?6.:4.),Status[I]==2?Gold:Status[I]?Aqua:Tint(Fog,.68),14);
            if(I==Node)B.Ring(Spots[I],11,0,360,Ivory,2);
        }
    }
    B.Submit(UI.Hud);
    UI.Text(FString::Printf(TEXT("%03d    /    %s"),Site+1,P.Biome->Name),X,H*.16,26,Aqua,.5,Room);
    UI.Text(FString::Printf(TEXT("%.1f C     /     %s     /     %s"),P.Heat,P.Biome->Mineral.Name,P.Crop->Name),X,H*.211,19,Ivory,.5,Room);
    const V C(X,H*.414);
    const double Radius=FMath::Min(H*.169f,Room*.33f);
    FBrush Lens(UI.U,18000);
    Bloom(Lens,C,Radius*1.18,Aqua,.16,80);
    Lens.Ring(C,Radius,0,360,Tint(Aqua,.26),1.8f);
    Lens.Ring(C,Radius*.95,0,360,Tint(Fog,.14),1.);
    if(Sample){
        const int Begin=Lens.Batch.TriangleList.Num();
        Anatomy(Lens,C,Radius*.0075,*Sample,T,true);
        FramePortrait(Lens,Begin,C,V(Radius*2.28,Radius*1.61),false);
    }
    Lens.Submit(UI.Hud);
    UI.Text(Sample?Sample->Form():TEXT("Locally extinct"),X,H*.62,27,Ivory,.5);
    if(Sample){
        const auto& G=*Sample->Body;
        UI.Text(FString::Printf(TEXT("Body  %08X     /     %.1f Myr"),G.Signature(),StepMyr*Age),X,H*.667,18,Gold,.5);
        const FString Stats[]={
            Sample->Has(EPart::Eye)?FString::Printf(TEXT("%d    /    %.2fx lens"),2*G.Pairs(EPart::Eye),G.Lens):TEXT("Absent"),
            Sample->Has(EPart::Fin)?FString::Printf(TEXT("%d    /    %.2fx span"),2*G.Pairs(EPart::Fin)-int(Sample->LostSteps!=0),G.FinLength):TEXT("Absent"),
            FString::Printf(TEXT("%.2fx reach"),G.Feeler)};
        const TCHAR* PartsHere[]={TEXT("Eyes"),TEXT("Fins"),TEXT("Antennae")};
        for(int I=0;I<3;I++){
            const float Y=H*(.707f+I*.037f);
            UI.Text(PartsHere[I],X-Room*.42,Y,20,Fog);
            UI.Text(Stats[I],X+Room*.42,Y,20,Ivory,1);
        }
        const auto& Kit=G.Organs;
        UI.Text(FString::Printf(TEXT("%d %s    /    %s    /    %s"),Kit.Hearts,
            Kit.Hearts==1?TEXT("heart"):TEXT("hearts"),Kit.Venom?TEXT("Venom glands"):TEXT("No venom"),
            !Kit.Regrows?(Sample->LostSteps?TEXT("Fin lost"):TEXT("No regrowth")):Sample->LostSteps?TEXT("Fin regrowing"):TEXT("Regrowth")),
            X,H*.832,18,Aqua,.5,Room);
    }
    UI.Text(FString::Printf(TEXT("Light %.0f%%    /    Current %.0f%%    /    %d families now"),100.*P.Light,100.*P.Current,P.Families),
        X,H*.88,18,Fog,.5,Room);
    if(Clean)UI.Text(Tree?TEXT("Sampled ancestry    /    One column every 10 million years"):TEXT("Each portrait follows one population. A cross marks local extinction."),W*.5,H*.96,18,Fog,.5);
    else if(Tree)UI.Dock({{TEXT("Left / Right"),TEXT("Parent / Child")},{TEXT("Up / Down"),TEXT("Peers")},{TEXT("Esc"),TEXT("Habitats")}});
    else UI.Dock({{TEXT("Arrows"),TEXT("Habitat")},{TEXT("Enter"),TEXT("Ancestry")},{TEXT("Space"),Tick==Steps()?TEXT("Replay"):Paused?TEXT("Resume"):TEXT("Pause")},
        {TEXT("B"),TEXT("Reef / cave")},{TEXT("End"),TEXT("Finish")},{TEXT("Esc"),TEXT("Pond")}});
}
void FTransplant::Draw(FSheet& UI,bool Clean,bool ReducedMotion) const
{
    if(Atlas){DrawAtlas(UI,Clean,ReducedMotion);return;}
    const float W=UI.W,H=UI.H,Pad=W*.033f,Span=(W-2*Pad)/TraceLaw.Sites;
    const float Space=Span*.91f;
    const L Paper(.006f,.014f,.034f),Faint(.37f,.53f,.68f);
    const L Bands[]={L(1.f,.32f,.19f),L(1.f,.74f,.13f),L(.18f,.85f,1.f)};
    const TCHAR* Names[]={TEXT("Fe"),TEXT("S"),TEXT("Si")};
    const auto& R=TraceLaw;
    const double T=ReducedMotion?0.:Seconds;
    UI.Rect(0,0,W,H,Paper);
    const bool Depths=Plots[0].Layer!=nullptr;
    UI.Text(Depths?TEXT("The cost of complexity"):TEXT("The Living Periodic Table"),Pad,H*.055,35,Ivory);
    UI.Text(Depths?FString::Printf(TEXT("Founder   %08X"),Ancestor.Animal.Body->Signature()):FString(Swap?TEXT("Rotated diets"):TEXT("Local diets")),W*.59,H*.055,21,Swap?Gold:Aqua,.5);
    const FString Time=Tick==0?TEXT("Common ancestor"):FString::Printf(TEXT("%.2f million years"),Tick*R.YearsPerStep/1.e6);
    UI.Text(Time,W-Pad,H*.055,26,Gold,1);
    UI.Line(Pad,H*.101,W-Pad,H*.101,Tint(Faint,.28),2);
    UI.Line(Pad,H*.101,Pad+(W-Pad*2)*Tick/R.Steps,H*.101,Aqua,3);
    for(int I=0;I<R.Sites;I++){
        const auto& P=Plots[I];
        const float X=Pad+Span*(I+.5f),Left=X-Space*.5f;
        const int Primary=P.Leaf.X>P.Leaf.Y?(P.Leaf.X>P.Leaf.Z?0:2):(P.Leaf.Y>P.Leaf.Z?1:2);
        const auto Tone=Depths?L::MakeFromHSV8(uint8(105+I*43),140,255):Bands[Primary];
        const auto* Line=P.Focus>=0?&P.Beds[P.Focus].Line:nullptr;
        const float Radius=FMath::Min(Span*.337f,H*.165f);
        const V C(X,H*.387);
        if(I)UI.Line(X-Span*.5f,H*.136,X-Span*.5f,H*.888,Tint(Faint,.2),1);
        UI.Text(Depths?P.Layer->Name:P.Biome->Name,X,H*.153,30,Tone,.5,Space);
        UI.Text(Depths?FString::Printf(TEXT("%.0f%% light   /   %.0f%% food   /   %.0f%% buried"),
            P.Light*100,P.Layer->Surface*100,P.Layer->Buried*100):FString::Printf(TEXT("%.0f C    /    %s    /    %s"),P.Heat,P.Biome->Mineral.Name,P.Crop->Name),X,H*.202,20,Ivory,.5,Space);
        FBrush B(UI.U,17000);
        Bloom(B,C,Radius*1.28,Tone,.134,80);
        B.Fill(C,V(Radius),Tint(Tone,.045),96);
        B.Ring(C,Radius,0,360,Tint(Tone,.33),1.5);
        B.Ring(C,Radius*.94,0,360,Tint(Tone,.13),1.);
        FRandomStream Dots(P.Index);
        for(int J=0;J<60;J++){
            const auto Spot=C+Polar(Dots.FRand()*UE_DOUBLE_PI*2+T*.039,Radius*FMath::Sqrt(Dots.FRand()));
            B.Fill(Spot,V(.65+Dots.FRand()*1.6),Tint(Tone,.12+Dots.FRand()*.31),6);
        }
        if(Line){
            const int Begin=B.Batch.TriangleList.Num();
            Beast(B,C,Radius*.0061,*Line,T,true);
            FramePortrait(B,Begin,C,V(Radius*1.86,Radius*1.58),false);
        }
        const double Pitch=FMath::Min(Space*.55/R.Columns,H*.134/R.Rows);
        const V First(X-Pitch*(R.Columns-1)*.5,H*.793-Pitch*(R.Rows-1)*.5);
        for(int J=0;J<R.Area;J++){
            const auto& Bed=P.Beds[J];
            const V Spot=First+V(J%R.Columns,J/R.Columns)*Pitch;
            const L DyeTag=Bed.Family==0?Ivory:L::MakeFromHSV8(uint8(Bed.Family*97),164,255);
            const L Tag=Bed.Family<0?Tint(Faint,.31):Tint(DyeTag,Bed.Family==P.Leader?1.:.61);
            B.Fill(Spot,V(Pitch*(Bed.Family<0?.095+.08*Bed.Cover:Bed.Family==P.Leader?.405:.31)),Tag,10);
            if(J==P.Focus)B.Ring(Spot,Pitch*.53,0,360,Ivory,1.4f);
        }
        B.Submit(UI.Hud);
        UI.Text(Line?Line->Animal.Form():TEXT("Extinct"),X,H*.585,24,Ivory,.5,Space);
        if(Line){
            const auto& A=Line->Animal;
            const auto& G=*A.Body;
            UI.Text(Depths?FString::Printf(TEXT("%d eyes   /   %d %s   /   %s"),G.Eyes(),G.Organs.Hearts,
                G.Organs.Hearts==1?TEXT("heart"):TEXT("hearts"),G.Scoops?TEXT("Scoop claws"):TEXT("No claws")):
                FString::Printf(TEXT("%d fins    /    %d legs    /    %.0f%% coat"),2*G.Pairs(EPart::Fin),
                2*G.Pairs(EPart::Foot),100.*G.Coat),X,H*.626,18,Faint,.5,Space);
        }
        if(Depths&&P.Count){
            UI.Text(FString::Printf(TEXT("Eyeless  %.0f%%      /      Diggers  %.0f%%"),100.*P.BlindCount()/P.Count,
                100.*P.DiggerCount()/P.Count),X,H*.68,20,Tone,.5,Space);
        }
        if(!Depths)for(int K=0;K<3;K++){
            const float Start=Left+Space*(K+.04f)/3.f,Size=Space*.201f;
            UI.Text(Names[K],Start,H*.682,18,Bands[K]);
            UI.Line(Start+26,H*.682,Start+26+Size,H*.682,Tint(Faint,.23),5);
            UI.Line(Start+26,H*.682,Start+26+Size*P.Leaf[K],H*.682,Bands[K],5);
        }
        UI.Text(FString::Printf(TEXT("%d/%d patches    %d %s    Largest %.0f%%"),P.Count,R.Area,P.Families,
            P.Families==1?TEXT("family"):TEXT("families"),100.*P.Largest/FMath::Max(1,P.Count)),
            X,H*.889,19,Ivory,.5,Space);
    }
    if(Depths)UI.Text(Clean?TEXT("Each dot is a population    /    Colour marks family    /    Ring marks a common form"):
        TEXT("Space   Pause / play      Left / Right   Time      Home   Founder      End   Finish      Esc   Pond"),W*.5,H*.957,18,Faint,.5,W*.95);
    else if(Clean)UI.Text(TEXT("Plant uptake      Fe   Iron       S   Sulfur       Si   Silica            /            Colour marks family    /    Ring marks the specimen"),
        W*.5,H*.957,18,Faint,.5,W*.95);
    else UI.Dock({{TEXT("Space"),Tick==R.Steps?TEXT("Replay"):Paused?TEXT("Resume"):TEXT("Pause")},
        {TEXT("D"),Swap?TEXT("Local diet"):TEXT("Swap diets")},{TEXT("Left / Right"),TEXT("Time")},{TEXT("Home"),TEXT("Ancestor")},{TEXT("Esc"),TEXT("Pond")}});
}
}
