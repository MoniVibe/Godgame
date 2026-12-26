#include "ValeArt.h"
#include "Generators/MarchingCubes.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace Vale
{
namespace
{
using V=FVector3f;
using L=FLinearColor;
L Lamp(float R,float G,float B){return L(R,G,B,0);}
const L White(.86f,.80f,.69f),Clay(.62f,.20f,.09f),Beam(.25f,.14f,.07f),Thatch(.62f,.45f,.18f),Pale(.72f,.68f,.60f),Slab(.50f,.47f,.42f),Door(.16f,.08f,.04f),
    Glass=Lamp(1.f,.62f,.22f),Blue(.12f,.30f,.52f),Goldish(.86f,.55f,.14f),Leafy(.16f,.36f,.08f);
V Turned(V P,float Yaw){const float A=FMath::DegreesToRadians(Yaw),S=FMath::Sin(A),C=FMath::Cos(A);return {P.X*C-P.Y*S,P.X*S+P.Y*C,P.Z};}
float Capsule(const FDab& D,V P)
{
    const V Ab=D.B-D.A;
    const float Q=Ab.SizeSquared(),T=Q>1e-8f?FMath::Clamp(V::DotProduct(P-D.A,Ab)/Q,0.f,1.f):0;
    return (P-(D.A+Ab*T)).Size()-FMath::Lerp(D.Ra,D.Rb,T);
}
float Field(TArrayView<const FDab> Dabs,V P)
{
    // Smooth union (Inigo Quilez's polynomial smooth minimum).
    float D=1e9f;
    for(const auto& B:Dabs){
        const float Q=Capsule(B,P),H=FMath::Max(B.K-FMath::Abs(D-Q),0.f)/B.K;
        D=FMath::Min(D,Q)-H*H*B.K*.25f;
    }
    return D;
}
}
void FShape::Tri(int A,int B,int D)
{
    const V Face=(P[D]-P[A])^(P[B]-P[A]);
    if((Face|(N[A]+N[B]+N[D]))>=0)T.Append({A,B,D});else T.Append({A,D,B});
}
void FShape::Quad(V A,V B,V D,V E,L Colour,V Out)
{
    const int I=Point(A,Out,Colour,{0,0});Point(B,Out,Colour,{1,0});Point(D,Out,Colour,{1,1});Point(E,Out,Colour,{0,1});
    Tri(I,I+1,I+2);Tri(I,I+2,I+3);
}
void FShape::Box(V At,V Half,L Colour,float Yaw,float Pitch)
{
    const FQuat4f Q=FQuat4f(FRotator3f(Pitch,Yaw,0));
    for(int A=0;A<3;A++)for(int S=-1;S<=1;S+=2){
        V N0=V::ZeroVector,U=N0,W=N0;N0[A]=float(S);U[(A+1)%3]=Half[(A+1)%3];W[(A+2)%3]=Half[(A+2)%3];
        const V C0=N0*Half[A];
        // Undersides and feet stand in their own shade.
        const L Tint=A==2&&S<0?L(Colour.R*.6f,Colour.G*.6f,Colour.B*.6f,Colour.A):Colour;
        Quad(At+Q.RotateVector(C0-U-W),At+Q.RotateVector(C0+U-W),At+Q.RotateVector(C0+U+W),At+Q.RotateVector(C0-U+W),Tint,Q.RotateVector(N0));
    }
}
void FShape::Gable(V At,V Half,float Rise,L Roof,L Wall,float Yaw)
{
    // Half: eaves half length (X), half width (Y), and Z the overhang beyond the walls.
    const float X=Half.X,Y=Half.Y,O=Half.Z;
    auto Q=[&](float A,float B,float C){return At+Turned({A,B,C},Yaw);};
    for(int S=-1;S<=1;S+=2){
        const V Out=Turned(V(0,S*Rise,Y).GetSafeNormal(),Yaw);
        const float Drop=-O*Rise/Y;
        Quad(Q(-X-O,S*(Y+O),Drop),Q(X+O,S*(Y+O),Drop),Q(X+O,0,Rise),Q(-X-O,0,Rise),Roof,Out);
        Quad(Q(-X-O,S*(Y+O),Drop-.12f),Q(X+O,S*(Y+O),Drop-.12f),Q(X+O,S*(Y+O),Drop),Q(-X-O,S*(Y+O),Drop),Roof*.7f,Turned(V(0,float(S),0),Yaw));
        // Tile courses: darker lips down the slope.
        for(int K=1;K<5;K++){
            const float F=K/5.f;
            const V Lift=Out*.035f;
            Quad(Q(-X-O,S*(Y+O)*(1-F),FMath::Lerp(Drop,Rise,F))+Lift,Q(X+O,S*(Y+O)*(1-F),FMath::Lerp(Drop,Rise,F))+Lift,
                 Q(X+O,S*(Y+O)*(1-F-.05f),FMath::Lerp(Drop,Rise,F+.05f))+Lift,Q(-X-O,S*(Y+O)*(1-F-.05f),FMath::Lerp(Drop,Rise,F+.05f))+Lift,Roof*.72f,Out);
        }
        const V E=Turned(V(float(S),0,0),Yaw);
        const int I=Point(Q(S*X,-Y,0),E,Wall);Point(Q(S*X,Y,0),E,Wall);Point(Q(S*X,0,Rise),E,Wall);Tri(I,I+1,I+2);
    }
}
void FShape::Lathe(V At,TArrayView<const FVector2f> Profile,int Sides,L Colour,bool Smooth)
{
    for(int K=0;K+1<Profile.Num();K++){
        const FVector2f A=Profile[K],B=Profile[K+1];
        const FVector2f E=B-A;
        const FVector2f Nr=FVector2f(E.Y,-E.X).GetSafeNormal();
        const int First=P.Num();
        for(int I=0;I<=Sides;I++){
            const float W=I*2*PI/Sides,C0=FMath::Cos(W),S=FMath::Sin(W);
            const float Wn=Smooth?W:(FMath::Min(I,Sides-1)+.5f)*2*PI/Sides;
            const V Out(FMath::Cos(Wn)*Nr.X,FMath::Sin(Wn)*Nr.X,Nr.Y);
            Point(At+V(A.X*C0,A.X*S,A.Y),Out,Colour,{float(I)/Sides,0});
            Point(At+V(B.X*C0,B.X*S,B.Y),Out,Colour,{float(I)/Sides,1});
        }
        for(int I=0;I<Sides;I++){
            const int Q=First+I*2;
            if(A.X>1e-4f)Tri(Q,Q+2,Q+1);
            if(B.X>1e-4f)Tri(Q+1,Q+2,Q+3);
        }
    }
}
void FShape::Blob(TArrayView<const FDab> Dabs,float Cell,TFunctionRef<L(V,V,L)> Paint)
{
    using namespace UE::Geometry;
    FMarchingCubes M;
    FAxisAlignedBox3d Box=FAxisAlignedBox3d::Empty();
    for(const auto& D:Dabs)for(const auto& E:{TPair<V,float>(D.A,D.Ra),TPair<V,float>(D.B,D.Rb)}){
        Box.Contain(FVector3d(E.Key)-FVector3d(E.Value+D.K+Cell));Box.Contain(FVector3d(E.Key)+FVector3d(E.Value+D.K+Cell));
    }
    M.Bounds=Box;M.CubeSize=Cell;M.RootMode=ERootfindingModes::LerpSteps;M.RootModeSteps=2;
    M.Implicit=[&](FVector3d Q){return -double(Field(Dabs,V(Q)));};
    M.Generate();
    const int First=P.Num();
    float Low=1e9f,High=-1e9f;
    for(const auto& Q:M.Vertices){Low=FMath::Min(Low,float(Q.Z));High=FMath::Max(High,float(Q.Z));}
    for(const auto& Q:M.Vertices){
        const V At(Q);
        const float E=Cell*.4f;
        const V Out=V(Field(Dabs,At+V(E,0,0))-Field(Dabs,At-V(E,0,0)),Field(Dabs,At+V(0,E,0))-Field(Dabs,At-V(0,E,0)),Field(Dabs,At+V(0,0,E))-Field(Dabs,At-V(0,0,E))).GetSafeNormal();
        // Colour runs from blob to blob as the shapes do.
        L Sum(0,0,0,0);float W=0;
        for(const auto& D:Dabs){const float F=FMath::Exp(-FMath::Max(0.f,Capsule(D,At))*9.f/FMath::Max(.05f,D.K));Sum+=D.C*F;W+=F;}
        Point(At,Out,Paint(At,Out,Sum*(1/FMath::Max(W,1e-6f))),{0,High>Low?(At.Z-Low)/(High-Low):0});
    }
    for(const auto& Q:M.Triangles)if(Q.A!=Q.B&&Q.B!=Q.C&&Q.A!=Q.C)Tri(First+Q.A,First+Q.B,First+Q.C);
}
void FShape::Bend(float Height){for(int I=0;I<P.Num();I++)UV[I].Y=FMath::Square(FMath::Clamp(P[I].Z/Height,0.f,1.f));}
void FShape::Move(V By,float Yaw,float Scale){for(int I=0;I<P.Num();I++){P[I]=Turned(P[I]*Scale,Yaw)+By;N[I]=Turned(N[I],Yaw);}}
void FShape::Add(const FShape& O){const int K=P.Num();P.Append(O.P);N.Append(O.N);UV.Append(O.UV);C.Append(O.C);for(int I:O.T)T.Add(I+K);}
UStaticMesh* FShape::Upload(UMaterialInterface* Material) const
{
    FMeshDescription D;
    FStaticMeshAttributes Attr(D);
    Attr.Register();
    auto Points=Attr.GetVertexPositions();
    auto Normals=Attr.GetVertexInstanceNormals();
    auto Tangents=Attr.GetVertexInstanceTangents();
    auto Signs=Attr.GetVertexInstanceBinormalSigns();
    auto Colours=Attr.GetVertexInstanceColors();
    auto Uvs=Attr.GetVertexInstanceUVs();
    const auto Group=D.CreatePolygonGroup();
    D.ReserveNewVertices(P.Num());D.ReserveNewVertexInstances(P.Num());D.ReserveNewTriangles(T.Num()/3);
    for(int I=0;I<P.Num();I++){
        const auto Id=D.CreateVertex();
        const auto Corner=D.CreateVertexInstance(Id);
        Points[Id]=P[I]*100;
        Normals[Corner]=N[I];
        Tangents[Corner]=(N[I]^(FMath::Abs(N[I].Z)<.96f?V::UpVector:V::RightVector)).GetSafeNormal();
        Signs[Corner]=1;
        Colours[Corner]=FVector4f(C[I].R,C[I].G,C[I].B,C[I].A);
        Uvs.Set(Corner,0,UV[I]);
    }
    for(int J=0;J<T.Num();J+=3){
        const V Face=(P[T[J+2]]-P[T[J]])^(P[T[J+1]]-P[T[J]]);
        if(Face.SizeSquared()<1e-14f)continue;
        FVertexInstanceID Corners[]={FVertexInstanceID(T[J]),FVertexInstanceID(T[J+1]),FVertexInstanceID(T[J+2])};
        D.CreateTriangle(Group,Corners);
    }
    auto* Asset=NewObject<UStaticMesh>(GetTransientPackage(),NAME_None,RF_Transient);
    Asset->GetStaticMaterials().Add(FStaticMaterial(Material));
    UStaticMesh::FBuildMeshDescriptionsParams Settings;
    Settings.bFastBuild=true;Settings.bMarkPackageDirty=false;Settings.bCommitMeshDescription=false;
    return Asset->BuildFromMeshDescriptions({&D},Settings)?Asset:nullptr;
}
namespace Art
{
namespace
{
// Light from above and shade below, baked into the colour: soft shapes read without costly lighting.
auto Shaded(float Low,float High,float Dark=.55f)
{
    return [=](V P,V N,L C){const float S=FMath::Lerp(Dark,1.f,Rise<float>(Low,High,P.Z))*(.86f+.16f*N.Z);return L(C.R*S,C.G*S,C.B*S,C.A);};
}
FVector2f R2(float R,float H){return {R,H};}
}
FShape Ball()
{
    FShape S;
    TArray<FVector2f> Q;
    for(int I=0;I<=14;I++){const float A=-PI/2+I*PI/14;Q.Add({FMath::Cos(A)*.5f,FMath::Sin(A)*.5f+.5f});}
    S.Lathe({0,0,0},Q,22,L::White);
    for(int I=0;I<S.P.Num();I++){S.N[I]=((S.P[I]-V(0,0,.5f))*2).GetSafeNormal();const float D=.72f+.28f*Rise<float>(.0f,.7f,S.P[I].Z);S.C[I]=L(D,D,D,1);}
    return S;
}
FShape Card()
{
    FShape S;
    S.Quad({0,-.5f,-.5f},{0,.5f,-.5f},{0,.5f,.5f},{0,-.5f,.5f},L::White,{1,0,0});
    return S;
}
FShape Tuft(int Look)
{
    FShape S;
    FRandomStream D(91+Look);
    const int Blades=Look==0?7:5;
    for(int K=0;K<Blades;K++){
        const float A=D.FRand()*2*PI,Q=D.FRand()*.22f,H=D.FRandRange(.26f,.52f)*(Look?1.1f:1.f),W=.036f;
        const V Root(FMath::Cos(A)*Q,FMath::Sin(A)*Q,-.06f),Side=V(-FMath::Sin(A),FMath::Cos(A),0)*W,Lean=V(FMath::Cos(A),FMath::Sin(A),0)*H*.42f;
        const V Up(0,0,1);
        const L C0=L::White;
        const int I=S.Point(Root-Side,Up,C0,{0,0});S.Point(Root+Side,Up,C0,{1,0});S.Point(Root+Lean*.4f+V(0,0,H*.62f)+Side*.7f,Up,C0,{1,.6f});
        S.Point(Root+Lean*.4f+V(0,0,H*.62f)-Side*.7f,Up,C0,{0,.6f});S.Point(Root+Lean+V(0,0,H),Up,C0,{.5f,1});
        S.T.Append({I,I+1,I+2,I,I+2,I+3,I+3,I+2,I+4});
        if(Look&&K<3){
            const V Head=Root+Lean+V(0,0,H);
            const L Petal=L(3.2f,2.7f,3.f);
            const int F=S.P.Num();
            S.Point(Head,Up,L(2.6f,1.7f,.3f),{.5f,1});
            for(int J=0;J<=6;J++){const float B=J*PI/3;S.Point(Head+V(FMath::Cos(B)*.085f,FMath::Sin(B)*.085f,.03f),Up,Petal,{.5f,1});}
            for(int J=0;J<6;J++)S.T.Append({F,F+1+J,F+2+J});
        }
    }
    return S;
}
FShape Tree(int Look,L Leaf)
{
    FShape S;
    FRandomStream D(17+Look*31);
    const L Bark(.23f,.135f,.075f),Light=Leaf*1.22f;
    TArray<FDab> Trunk,Crown;
    if(Look==1){
        // A poplar: a flame of leaves.
        Trunk.Add({{0,0,-.4f},{0,0,1.6f},.26f,.16f,Bark,.2f});
        Crown.Add({{0,0,1.5f},{0,0,6.2f},.92f,.22f,Leaf,.5f});
        for(int K=0;K<6;K++){const float A=K*2.4f,H=1.6f+K*.62f;Crown.Add({{FMath::Cos(A)*.45f,FMath::Sin(A)*.45f,H},{FMath::Cos(A)*.3f,FMath::Sin(A)*.3f,H+1},.62f-.05f*K,.3f,K&1?Leaf:Light,.35f});}
    }else{
        const float H=Look==0?2.3f:1.8f;
        Trunk.Add({{0,0,-.4f},{.08f,.05f,H},.34f,.2f,Bark,.25f});
        const int N=Look==0?8:6;
        for(int K=0;K<4;K++){const float A=K*PI/2+.5f;Trunk.Add({{0,0,.05f},{FMath::Cos(A)*.62f,FMath::Sin(A)*.62f,-.25f},.17f,.07f,Bark,.25f});}
        for(int K=0;K<N;K++){
            const float A=K*2.399f,Q=K==0?0.f:(Look==0?1.12f:1.02f)*D.FRandRange(.85f,1.2f),Z=H+(K==0?1.75f:D.FRandRange(.15f,1.25f)),R=K==0?1.25f:D.FRandRange(.80f,1.12f);
            const V At(FMath::Cos(A)*Q,FMath::Sin(A)*Q,Z);
            Crown.Add({At,At+V(0,0,.12f),R,R*.92f,K%3==1?Light:Leaf,.42f});
            if(K&&K<5)Trunk.Add({{.05f,.03f,H-.7f},At*.72f+V(0,0,.4f),.14f,.07f,Bark,.2f});
        }
    }
    S.Blob(Trunk,.13f,Shaded(-.3f,1.5f,.6f));
    S.Blob(Crown,.20f,[&](V P,V N,L C){
        // Leaf clumps: a ripple of light and dark, dark beneath.
        const float R=FMath::PerlinNoise3D(FVector(P)*2.3)*.30f+FMath::PerlinNoise3D(FVector(P)*5.1)*.22f;
        const float Q=(.50f+.62f*Rise<float>(-.9f,.8f,N.Z)+R)*FMath::Lerp(.72f,1.08f,Rise<float>(1.4f,4.6f,P.Z));
        return L(C.R*Q*(1+.25f*FMath::Max(0.f,N.Z)),C.G*Q,C.B*Q*.92f,1);
    });
    // Rough the crown so its edge is leafy, not a balloon.
    for(int I=0;I<S.P.Num();I++)if(S.P[I].Z>1.4f&&FVector2f(S.P[I].X,S.P[I].Y).Size()>.35f){
        const float R=FMath::PerlinNoise3D(FVector(S.P[I])*3.7)*.17f+FMath::PerlinNoise3D(FVector(S.P[I])*8.3)*.09f;
        S.P[I]+=S.N[I]*R;S.N[I]=(S.N[I]+V(FMath::PerlinNoise3D(FVector(S.P[I])*6.1),FMath::PerlinNoise3D(FVector(S.P[I])*6.1+FVector(9)),0)*.75f).GetSafeNormal();
    }
    S.Bend(Look==1?7.f:5.5f);
    return S;
}
FShape Rock(int Look)
{
    FShape S;
    FRandomStream D(5+Look*13);
    TArray<FDab> Q;
    for(int K=0;K<4;K++){const V A(D.FRandRange(-.45f,.45f),D.FRandRange(-.45f,.45f),D.FRandRange(.05f,.45f));Q.Add({A,A+V(D.FRandRange(-.3f,.3f),D.FRandRange(-.3f,.3f),D.FRandRange(0,.3f)),float(D.FRandRange(.42f,.72f)),float(D.FRandRange(.25f,.45f)),L(1,1,1),.16f});}
    S.Blob(Q,.15f,[](V P,V N,L C){const float R=.62f+.35f*Rise<float>(-.3f,.9f,P.Z)+.35f*FMath::PerlinNoise3D(FVector(P)*3.1);return L(R,R,R,1);});
    // Chip it: normals snap toward a few planes.
    for(int I=0;I<S.P.Num();I++){V N=S.N[I];for(int A=0;A<3;A++)N[A]=FMath::RoundToFloat(N[A]*2.2f)/2.2f;S.N[I]=(N+S.N[I]*.35f).GetSafeNormal();}
    return S;
}
FShape Hut()
{
    FShape S;
    const FVector2f Wall[]={R2(2.02f,-.6f),R2(2.0f,.1f),R2(1.92f,1.55f)};
    const FVector2f Skirt[]={R2(2.14f,-.6f),R2(2.12f,.34f),R2(1.99f,.38f)};
    const FVector2f Roof[]={R2(1.6f,1.42f),R2(2.72f,1.18f),R2(2.62f,1.36f),R2(1.72f,2.15f),R2(.86f,2.95f),R2(.12f,3.55f),R2(0,3.62f)};
    const FVector2f Knot[]={R2(.0f,3.3f),R2(.24f,3.42f),R2(.17f,3.62f),R2(.10f,3.9f),R2(0,4.02f)};
    S.Lathe({0,0,0},Wall,18,White);S.Lathe({0,0,0},Skirt,18,Slab);S.Lathe({0,0,0},Roof,18,Thatch);S.Lathe({0,0,0},Knot,10,Beam);
    for(auto& C:S.C)if(C.Equals(Thatch))C=Thatch;
    for(int K=0;K<18;K++){const float A=K*20.f;const V Q=Turned({2.2f,0,1.62f},A);S.Box(Q,{.62f,.035f,.03f},Thatch*.62f,A,-33);}
    S.Box({1.93f,0,.62f},{.13f,.46f,.80f},Beam);S.Box({2.02f,0,.58f},{.08f,.36f,.70f},Door);
    for(int K=-1;K<=1;K+=2){const V Q=Turned({1.96f,0,.95f},K*62.f);S.Box(Q,{.07f,.27f,.25f},Beam,K*62.f);S.Box(Turned({2.01f,0,.95f},K*62.f),{.06f,.2f,.18f},Glass,K*62.f);}
    return S;
}
double WorkHeight(const FString& Id){return Id==TEXT("shrine")?9.5:Id==TEXT("school")?8.6:Id==TEXT("storehouse")?7.6:Id==TEXT("field")?1.9:7.4;}
FShape Work(const FString& Id,double Radius)
{
    FShape S;
    auto Window=[&](V At,float Yaw,float W=.26f,float H=.34f){S.Box(At,{.08f,W+.09f,H+.09f},Beam,Yaw);S.Box(At+Turned({.05f,0,0},Yaw),{.07f,W,H},Glass,Yaw);};
    if(Id==TEXT("house")){
        S.Box({0,0,-.35f},{4.0f,3.5f,.62f},Slab);
        S.Box({-.5f,-.5f,1.75f},{2.6f,2.1f,1.6f},White);S.Gable({-.5f,-.5f,3.35f},{2.6f,2.1f,.42f},1.65f,Clay,White);
        S.Box({1.6f,1.35f,2.35f},{1.35f,1.45f,2.2f},White);S.Gable({1.6f,1.35f,4.55f},{1.35f,1.45f,.36f},1.35f,Clay*1.12f,White,90);
        S.Box({-2.1f,.6f,4.8f},{.32f,.32f,1.2f},Slab);S.Box({-2.1f,.6f,6.05f},{.42f,.42f,.12f},Clay);
        for(int K=-1;K<=1;K+=2)S.Box({1.6f+K*1.36f,1.35f,2.35f},{.08f,.1f,2.2f},Beam);
        S.Box({2.12f,-1.0f,1.05f},{.12f,.52f,.95f},Beam);S.Box({2.17f,-1.0f,1.0f},{.1f,.42f,.86f},Door);
        S.Box({2.75f,-1.0f,2.2f},{.75f,.95f,.07f},Clay,0,-14);for(int K=-1;K<=1;K+=2)S.Box({3.3f,-1.0f+K*.8f,1.2f},{.07f,.07f,.98f},Beam);
        Window({2.96f,1.35f,3.25f},0);Window({2.96f,1.35f,1.35f},0,.36f);Window({-.9f,-2.62f,1.8f},-90);Window({.7f,-2.62f,1.8f},-90);Window({-3.12f,-.5f,1.9f},180);Window({1.6f,2.82f,2.9f},90);
        for(int K=0;K<5;K++)S.Box({3.4f,1.0f+K*.42f,.45f},{.18f,.18f,.16f},K&1?L(.8f,.24f,.2f):Leafy);
    }else if(Id==TEXT("storehouse")){
        S.Box({0,0,-.3f},{6.2f,4.5f,.62f},Slab);
        S.Box({0,0,2.1f},{5.3f,3.5f,1.85f},Thatch*.72f);
        for(int K=0;K<7;K++)for(int J=-1;J<=1;J+=2)S.Box({-5.1f+K*1.7f,J*3.55f,2.1f},{.13f,.12f,1.9f},Beam);
        // A round barn roof, in ribs.
        const int N=12;
        for(int K=0;K<N;K++){
            const float A=PI*K/N,B=PI*(K+1)/N;
            const V P0(0,FMath::Cos(A)*4.05f,3.85f+FMath::Sin(A)*3.2f),P1(0,FMath::Cos(B)*4.05f,3.85f+FMath::Sin(B)*3.2f);
            const V Out=V(0,FMath::Cos((A+B)/2),FMath::Sin((A+B)/2));
            S.Quad(P0+V(-5.9f,0,0),P0+V(5.9f,0,0),P1+V(5.9f,0,0),P1+V(-5.9f,0,0),K&1?Clay:Clay*.86f,Out);
            for(int J=-1;J<=1;J+=2){const V E(float(J),0,0);const int I=S.Point(P0+V(J*5.3f,0,0),E,Thatch*.8f);S.Point(P1+V(J*5.3f,0,0),E,Thatch*.8f);S.Point({J*5.3f,0,3.85f},E,Thatch*.8f);S.Tri(I,I+1,I+2);}
        }
        S.Box({5.34f,0,1.75f},{.1f,1.5f,1.55f},Door);for(int K=-1;K<=1;K+=2){S.Box({5.7f,K*2.0f,1.75f},{.09f,.75f,1.5f},Beam,K*28.f);}
        S.Box({5.4f,0,5.1f},{.12f,.5f,.5f},Glass);
        const FVector2f Barrel[]={R2(0,0),R2(.42f,0),R2(.54f,.5f),R2(.42f,1.0f),R2(0,1.0f)};
        for(int K=0;K<4;K++)S.Lathe({3.4f+K*.95f,-4.05f-(K&1)*.35f,.32f},Barrel,12,Beam*1.5f);
    }else if(Id==TEXT("field")){
        FRandomStream D(41);
        const float R=float(Radius)*.86f;
        for(float X=-R;X<=R;X+=.62f)for(float Y=-R;Y<=R;Y+=.5f){
            if(X*X+Y*Y>R*R)continue;
            const V Q(X+D.FRandRange(-.12f,.12f),Y+D.FRandRange(-.14f,.14f),0);
            const float H=D.FRandRange(1.0f,1.4f),A=D.FRand()*PI;
            const V Side(FMath::Cos(A)*.17f,FMath::Sin(A)*.17f,0),Up(0,0,1);
            const L Low(.30f,.27f,.06f),Top(.95f,.66f,.17f);
            for(int K=0;K<2;K++){
                const V Z=K?V(-Side.Y,Side.X,0):Side;
                const int I=S.Point(Q-Z*.5f,Up,Low,{0,0});S.Point(Q+Z*.5f,Up,Low,{1,0});S.Point(Q+Z+V(0,0,H),Up,Top,{1,1});S.Point(Q-Z+V(0,0,H),Up,Top,{0,1});
                S.T.Append({I,I+1,I+2,I,I+2,I+3});
            }
        }
        const int Posts=30;
        for(int K=0;K<Posts;K++){
            if(K%Posts<2)continue; // the gate
            const float A=K*360.f/Posts;const V Q=Turned({float(Radius)*.95f,0,0},A);
            S.Box(Q+V(0,0,.45f),{.08f,.08f,.75f},Beam,A);S.Box(Turned({float(Radius)*.95f,1.05f,.75f},A),{.04f,1.12f,.06f},Beam*1.3f,A);
        }
        S.Box({0,0,1.2f},{.07f,.07f,1.3f},Beam);S.Box({0,0,1.75f},{.06f,.85f,.06f},Beam);S.Box({0,0,1.55f},{.14f,.42f,.42f},L(.55f,.12f,.1f));
        const FVector2f Hat[]={R2(.62f,2.38f),R2(.3f,2.46f),R2(.24f,2.75f),R2(0,2.82f)},Face[]={R2(0,2.0f),R2(.26f,2.15f),R2(.28f,2.35f),R2(0,2.5f)};
        S.Lathe({0,0,0},Face,10,Thatch);S.Lathe({0,0,0},Hat,12,Thatch*.8f);
    }else if(Id==TEXT("school")){
        const FVector2f Base[]={R2(6.2f,-.8f),R2(6.2f,.2f),R2(5.7f,.22f),R2(5.7f,.55f),R2(0,.56f)};
        const FVector2f Drum[]={R2(3.7f,.5f),R2(3.7f,3.7f),R2(5.3f,3.75f),R2(5.3f,4.15f),R2(3.8f,4.2f),R2(3.8f,4.75f)};
        const FVector2f Dome[]={R2(3.95f,4.7f),R2(3.85f,5.5f),R2(3.35f,6.4f),R2(2.45f,7.15f),R2(1.2f,7.6f),R2(.3f,7.75f),R2(.25f,8.2f),R2(0,8.6f)};
        S.Lathe({0,0,0},Base,28,Pale);S.Lathe({0,0,0},Drum,28,White);S.Lathe({0,0,0},Dome,28,Blue);
        for(int K=0;K<14;K++){
            const float A=(K+.5f)*360.f/14;
            const FVector2f Column[]={R2(.34f,.5f),R2(.34f,.75f),R2(.24f,.85f),R2(.21f,3.45f),R2(.36f,3.6f),R2(.36f,3.8f)};
            S.Lathe(Turned({4.85f,0,0},A),Column,10,White*1.08f);
            if(K&1)Window(Turned({3.68f,0,2.25f},A-13),A-13,.3f,.6f);
            S.Box(Turned({3.7f,0,5.4f},A),{.12f,.07f,.62f},Goldish,A,16);
        }
        S.Box({3.68f,0,1.75f},{.16f,.85f,1.3f},Beam);S.Box({3.75f,0,1.7f},{.14f,.7f,1.18f},Door);
        for(int K=0;K<3;K++)S.Box({6.1f+K*.42f,0,.12f-K*.24f},{.42f,1.7f,.22f},Pale);
    }else if(Id==TEXT("shrine")){
        const FVector2f Step[]={R2(8.4f,-.9f),R2(8.4f,.18f),R2(7.5f,.2f),R2(7.5f,.5f),R2(6.6f,.52f),R2(6.6f,.82f),R2(0,.84f)};
        S.Lathe({0,0,0},Step,36,Pale);
        const FVector2f Ring[]={R2(5.7f,.845f),R2(5.5f,.875f),R2(5.3f,.845f)};S.Lathe({0,0,0},Ring,36,Goldish);
        // A stone hand opens out of the ground and holds up a light.
        TArray<FDab> Q;
        const L Stone(.66f,.61f,.53f);
        Q.Add({{-.2f,0,.4f},{0,0,1.9f},1.35f,1.25f,Stone,.6f});Q.Add({{0,-.75f,2.2f},{0,.75f,2.2f},.95f,.95f,Stone,.6f});
        const float Lean[]={-50,-17,17,50};
        const float Tall[]={2.5f,3.1f,3.0f,2.2f};
        for(int K=0;K<4;K++){
            const float A=FMath::DegreesToRadians(Lean[K]);
            const V Side(0,FMath::Sin(A),0),B(-.35f,-1.2f+K*.8f,2.8f);
            const V M=B+V(-.72f,Side.Y*.75f,Tall[K]*.55f),E=M+V(.42f,Side.Y*.15f,Tall[K]*.52f);
            Q.Add({B,M,.46f,.40f,Stone,.22f});Q.Add({M,E,.40f,.26f,Stone,.16f});
        }
        Q.Add({{.35f,-1.35f,1.9f},{1.25f,-1.75f,3.3f},.52f,.42f,Stone,.35f});Q.Add({{1.25f,-1.75f,3.3f},{1.35f,-1.2f,4.4f},.42f,.27f,Stone,.18f});
        S.Blob(Q,.17f,[](V P,V N,L C){const float R=(.62f+.42f*Rise<float>(.6f,4.6f,P.Z))*(.92f+.22f*FMath::PerlinNoise3D(FVector(P)*2.1));return L(C.R*R,C.G*R,C.B*R,1);});
        const FVector2f Gem[]={R2(0,3.75f),R2(.72f,4.75f),R2(.72f,5.05f),R2(0,6.1f)};
        S.Lathe({.45f,0,0},Gem,6,Lamp(1.f,.80f,.42f),false);
        for(int K=0;K<9;K++){
            const float A=K*40.f+20;
            const FVector2f Post[]={R2(.36f,.8f),R2(.30f,1.0f),R2(.24f,2.1f),R2(.38f,2.25f),R2(.38f,2.4f),R2(0,2.42f)},Flame[]={R2(0,2.42f),R2(.17f,2.6f),R2(.10f,2.85f),R2(0,3.1f)};
            S.Lathe(Turned({5.95f,0,0},A),Post,10,White);S.Lathe(Turned({5.95f,0,0},A),Flame,8,Lamp(1.f,.55f,.18f));
        }
    }
    return S;
}
FShape Scaffold(double Radius,double Height)
{
    // Stakes and string round the plot, poles and planks where walls will be.
    FShape S;
    const float R=float(Radius)*.93f,H=float(Height)*.62f;
    for(int K=0;K<12;K++){const float A=K*30.f;S.Box(Turned({R,0,.35f},A),{.08f,.08f,.6f},Beam*1.4f,A);S.Box(Turned({R*.966f,0,.72f},A+15),{.03f,R*.262f,.03f},L(.8f,.68f,.42f),A+15);}
    const float Q=R*.62f;
    for(int K=0;K<4;K++){
        const float A=K*90.f+45;
        S.Box(Turned({Q,0,H*.5f},A),{.09f,.09f,H*.5f+.3f},Beam*1.6f,A);
        for(int J=1;J<3;J++)S.Box(Turned({Q*.707f,0,H*J/3.f+.3f},A+45),{.36f,Q*.72f,.05f},Thatch,A+45);
        S.Box(Turned({Q*.707f,0,H*.42f},A+45),{.05f,Q*.86f,.05f},Beam*1.4f,A+45,0);
    }
    return S;
}
FShape Log(){FShape S;const FVector2f Q[]={R2(0,-1),R2(.2f,-1),R2(.22f,-.9f),R2(.2f,1),R2(0,1)};S.Lathe({0,0,0},Q,9,L(.42f,.25f,.13f));for(int I=0;I<S.P.Num();I++){if(FMath::Abs(S.N[I].Z)>.8f)S.C[I]=L(.82f,.60f,.34f);Swap(S.P[I].X,S.P[I].Z);Swap(S.N[I].X,S.N[I].Z);}for(int I=0;I<S.T.Num();I+=3)Swap(S.T[I+1],S.T[I+2]);return S;}
FShape Stone(){FShape S=Rock(2);S.Move({0,0,0},0,.52f);return S;}
FShape Fruit()
{
    FShape S;
    const FVector2f Q[]={R2(0,0),R2(.2f,.02f),R2(.32f,.16f),R2(.33f,.32f),R2(.22f,.46f),R2(.05f,.45f),R2(0,.42f)};
    S.Lathe({0,0,0},Q,12,L::White);S.Box({0,0,.5f},{.02f,.02f,.08f},Beam);
    return S;
}
FShape Sheaf(){FShape S;const FVector2f Q[]={R2(.34f,0),R2(.14f,.42f),R2(.36f,.95f),R2(0,1.0f)};S.Lathe({0,0,0},Q,10,L(.9f,.62f,.16f));return S;}
FShape Cloud(int Look)
{
    FShape S;
    FRandomStream D(23+Look*7);
    TArray<FDab> Q;
    for(int K=0;K<9;K++){const V A(D.FRandRange(-4.6f,4.6f),D.FRandRange(-2.6f,2.6f),D.FRandRange(0,1.0f));const float R=D.FRandRange(1.2f,2.2f)*(1-.09f*FMath::Abs(A.X));Q.Add({A,A+V(D.FRandRange(-.8f,.8f),0,0),R,R*.9f,L(.95f,.96f,1),.7f});}
    S.Blob(Q,.42f,[](V P,V N,L C){const float R=.45f+.55f*Rise<float>(-1.6f,1.4f,P.Z);return L(C.R*R,C.G*R,C.B*(R*.94f+.06f),1);});
    return S;
}
FShape Dome()
{
    FShape S;
    TArray<FVector2f> Q;
    for(int I=0;I<=12;I++){const float A=I*PI/24;Q.Add({FMath::Cos(A),FMath::Sin(A)});}
    S.Lathe({0,0,0},Q,48,L::White);
    for(int I=0;I<S.P.Num();I++)S.N[I]=S.P[I].GetSafeNormal();
    return S;
}
FShape Hearth()
{
    FShape S;
    for(int K=0;K<11;K++){FShape R=Rock(K%3);R.Move(Turned({1.75f,0,-.05f},K*360.f/11),K*77.f,.42f);for(auto& C:R.C)C=C*L(.55f,.50f,.46f);S.Add(R);}
    for(int K=0;K<5;K++){FShape G=Log();G.Move(Turned({.5f,0,.32f},K*72.f),K*72.f,.7f);S.Add(G);}
    for(int K=0;K<6;K++){const float A=K*60.f+30;S.Box(Turned({4.2f,0,.28f},A),{.3f,1.1f,.12f},Beam*1.5f,A);for(int J=-1;J<=1;J+=2)S.Box(Turned({4.2f,J*.8f,.08f},A),{.2f,.12f,.24f},Beam,A);}
    return S;
}
FShape Hand(float G)
{
    // Bones as capsules, skin as their smooth union; Grip curls the joints.
    FShape S;
    TArray<FDab> Q;
    const L Skin(.60f,.335f,.215f),Tip(.68f,.335f,.235f),Nail(.80f,.54f,.45f),Band(.95f,.62f,.16f);
    auto Mix=[&](float A,float B){return FMath::Lerp(A,B,G);};
    // Palm, back and wrist.
    Q.Add({{-.55f,-.42f,0},{.72f,-.55f,.03f},.36f,.29f,Skin,.24f});Q.Add({{-.6f,0,.03f},{.82f,-.12f,.08f},.38f,.30f,Skin,.24f});
    Q.Add({{-.6f,.32f,0},{.74f,.32f,.05f},.36f,.28f,Skin,.24f});Q.Add({{-.5f,.45f,-.04f},{.58f,.64f,0},.32f,.25f,Skin,.24f});
    Q.Add({{-.55f,-.5f,-.16f},{.1f,-.74f,-.2f},.30f,.26f,Skin,.2f}); // the ball of the thumb
    Q.Add({{-.65f,0,0},{-1.75f,0,.05f},.42f,.37f,Skin,.35f});Q.Add({{-1.7f,.14f,.04f},{-2.45f,.05f,.06f},.34f,.33f,Skin,.3f});Q.Add({{-1.7f,-.14f,.04f},{-2.45f,-.05f,.06f},.34f,.33f,Skin,.3f});
    const float By[]={-.60f,-.20f,.21f,.60f},Bx[]={.84f,.94f,.88f,.72f},Len[]={1.42f,1.62f,1.50f,1.18f},Rad[]={.205f,.212f,.20f,.172f},Fan[]={-9,-2,5,14};
    for(int F=0;F<4;F++){
        V At(Bx[F],By[F],.06f);
        const float Yaw=Fan[F]*(1-.75f*G);
        float Pitch=Mix(-3,F==0?46.f:52.f+F*2);
        const float Add[]={Mix(13,64),Mix(11,46)},Part[]={.46f,.31f,.25f};
        // Knuckle.
        Q.Add({At-V(.12f,0,-.03f),At,Rad[F]*1.12f,Rad[F]*1.05f,Skin,.16f});
        for(int J=0;J<3;J++){
            const float A=FMath::DegreesToRadians(Pitch);
            const V Dir=Turned({FMath::Cos(A),0,-FMath::Sin(A)},Yaw),End=At+Dir*Len[F]*Part[J];
            const float R0=Rad[F]*(1-.08f*J),R1=Rad[F]*(1-.08f*(J+1))*(J==2?.86f:1.f);
            Q.Add({At,End,R0,R1,J==2?Tip:Skin,J==0?.09f:.05f});
            if(J==2){const V Up=Turned({FMath::Sin(A),0,FMath::Cos(A)},Yaw);Q.Add({At+Dir*Len[F]*.10f+Up*R1*.62f,End+Dir*.02f+Up*R1*.55f,R1*.50f,R1*.52f,Nail,.03f});}
            At=End;
            if(J<2)Pitch+=Add[J];
        }
    }
    {
        V At(.02f,-.72f,-.10f);
        const V A=V(Mix(.74f,.70f),Mix(-.62f,-.10f),Mix(-.10f,-.62f)).GetSafeNormal(),B=V(Mix(.92f,.72f),Mix(-.28f,.52f),Mix(-.14f,-.46f)).GetSafeNormal();
        const V M=At+A*.66f,E=M+B*.54f;
        Q.Add({At,M,.27f,.225f,Skin,.2f});Q.Add({M,E,.225f,.175f,Tip,.06f});
    }
    S.Blob(Q,.062f,[&](V P,V N,L C){
        // Creases darken, the cuff end fades to light.
        const float R=.84f+.18f*Rise<float>(-.4f,.5f,N.Z)+.05f*FMath::PerlinNoise3D(FVector(P)*3);
        return L(C.R*R,C.G*R*.98f,C.B*R*.97f,1);
    });
    // Gold at the wrist.
    for(int B=0;B<2;B++){
        FShape Ring;
        TArray<FVector2f> Round;
        for(int I=0;I<=10;I++){const float A=I*2*PI/10;Round.Add({.525f+B*.02f+FMath::Cos(A)*.05f,FMath::Sin(A)*(B?.05f:.10f)});}
        Ring.Lathe({0,0,0},Round,28,Band);
        for(int I=0;I<Ring.P.Num();I++){const V O=Ring.P[I],M=Ring.N[I];Ring.P[I]=V(-1.78f-B*.24f+O.Z,O.X,O.Y*.96f+.05f);Ring.N[I]=V(M.Z,M.X,M.Y);}
        const int K=S.P.Num();
        S.P.Append(Ring.P);S.N.Append(Ring.N);S.UV.Append(Ring.UV);S.C.Append(Ring.C);
        for(int I=0;I<Ring.T.Num();I+=3)S.Tri(K+Ring.T[I],K+Ring.T[I+1],K+Ring.T[I+2]);
    }
    return S;
}
}
}
