#include "ValeView.h"
#include "ValeArt.h"
#include "Genesis.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"

// Land metres (x east, y north, z up) to Unreal centimetres; north is -Y there.
namespace
{
using namespace Vale;
FORCEINLINE FVector U(const FVector& P){return {P.X*100,-P.Y*100,P.Z*100};}
FORCEINLINE FVector Dir(const FVector& P){return {P.X,-P.Y,P.Z};}
FORCEINLINE FVector Back(const FVector& P){return {P.X*.01,-P.Y*.01,P.Z*.01};}
FTransform Put(const FVector& At,double Yaw=0,double Scale=1){return FTransform(FRotator(0,-Yaw,0),U(At),FVector(Scale));}
FLinearColor Mix(FLinearColor A,FLinearColor B,float T){return FMath::Lerp(A,B,FMath::Clamp(T,0.f,1.f));}
constexpr int Wood(){return Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::Wood);}
constexpr int HandPoses=9;
FLinearColor StoneTint(int S)
{
    const auto& M=Biosphere::Matter::Substances;
    const FString Name=M[S]->Name;
    FRandomStream D(int32(FCrc::StrCrc32(*Name)));
    if(S==Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::Stone))return {.62f,.58f,.52f};
    if(S==Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::NickelIron))return {.36f,.37f,.42f};
    return FLinearColor(float(D.FRandRange(.38f,.72f)),float(D.FRandRange(.36f,.56f)),float(D.FRandRange(.32f,.56f)));
}
}
void FLandBatch::Flush()
{
    if(!C)return;
    const uint32 Now=FCrc::MemCrc32(Data.GetData(),Data.Num()*sizeof(float),FCrc::MemCrc32(X.GetData(),X.Num()*sizeof(FTransform),X.Num()+1));
    if(Now==Mark)return;
    Mark=Now;
    const int Held=C->GetInstanceCount();
    if(X.Num()>Held){
        const int More=FMath::Max(X.Num(),Held+Held/2)-Held;
        TArray<FTransform> Empty;Empty.Init(FTransform(FQuat::Identity,FVector(0,0,-50000),FVector(.0001)),More);
        C->AddInstances(Empty,false,true);
    }
    const int All=C->GetInstanceCount();
    if(!All)return;
    while(X.Num()<All){X.Add(FTransform(FQuat::Identity,FVector(0,0,-50000),FVector(.0001)));Data.Append({0,0,0,0,0});}
    C->BatchUpdateInstancesTransforms(0,X,true,true,true);
    C->SetCustomData(0,All-1,Data); // tells the renderer; writing the array alone leaves new things black
}
AVale::AVale()
{
    PrimaryActorTick.bCanEverTick=false;
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent->SetMobility(EComponentMobility::Movable);
}
AVale* AVale::Enter(AGenesis& Planet,int Village)
{
    if(!Planet.Folk||!Planet.Folk->Villages.IsValidIndex(Village))return nullptr;
    auto* L=Planet.GetWorld()->SpawnActor<AVale>();
    if(!L)return nullptr;
    L->World=&Planet;
    // A land is come to from the side of the town that prays to us, whichever was looked at.
    const auto& All=Planet.Folk->Villages;
    if(const int N=All[Village].Neighbour;All[Village].God!=FVale::Us&&All.IsValidIndex(N)&&All[N].God==FVale::Us)Village=N;
    if(!L->Land.Open(*Planet.Folk,Village)||(FApp::CanEverRender()&&!L->Build())){L->Destroy();return nullptr;}
    // The day here starts at the hour it is over the village.
    const auto& M=*Planet.Folk;
    if(M.LocalDay>0)L->Land.Part=FMath::Clamp(FMath::Frac((Planet.SystemDays-M.Epoch)/M.LocalDay),0.,.999);
    if(L->Land.Part>.7||L->Land.Part<.08)L->Land.Part=.12; // arrive by daylight
    L->SavedDay=M.Day;
    if(auto* PC=Planet.GetWorld()->GetFirstPlayerController()){
        L->Before=PC->GetViewTarget();
        if(L->Camera)PC->SetViewTarget(L->Camera);
    }
    // The planet waits, unseen.
    L->Hid.Add(&Planet);
    for(TActorIterator<AActor> It(Planet.GetWorld());It;++It)if((It->IsA<ALight>()||It->IsA<ASkyLight>())&&!It->IsHidden())L->Hid.Add(*It);
    for(auto& A:L->Hid)A->SetActorHiddenInGame(true);
    L->Look();
    if(L->Camera)L->Show(0);
    return L;
}
void AVale::Leave()
{
    for(auto& A:Hid)if(A)A->SetActorHiddenInGame(false);
    if(auto* PC=GetWorld()->GetFirstPlayerController())if(Before.IsValid())PC->SetViewTarget(Before.Get());
    // The planet's clock catches up with the days lived here, at the same time of day.
    if(World.IsValid()&&World->Folk){
        auto& M=*World->Folk;
        if(M.LocalDay>0)World->SetDay(FMath::Max(World->SystemDays,M.Epoch+(M.Day+FMath::Clamp(Land.Part,0.,.999))*M.LocalDay));
        World->SaveFolk();
    }
    if(Camera)Camera->Destroy();
    Destroy();
}
FVector AVale::Out(const FVector& P) const{return U(P+FVector(Shift,0));}
FTransform AVale::Set(const FVector& At,double Turn,double Scale) const{return Put(At+FVector(Shift,0),Turn,Scale);}
void AVale::EachTown(TFunctionRef<void(FVale& Town,int Index)> Draw)
{
    Draw(Land,0);
    if(!Land.Next)return;
    Shift=Land.Other;
    Draw(*Land.Next,1);
    Shift=FVector2D::ZeroVector;
}
UMaterialInstanceDynamic* AVale::Mid(const TCHAR* Name,int Town)
{
    auto& M=Skin.FindOrAdd(Town?FName(*FString::Printf(TEXT("%s@%d"),Name,Town)):FName(Name));
    if(!M)if(auto* Base=LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/Hearth/Land/%s.%s"),Name,Name)))M=UMaterialInstanceDynamic::Create(Base,this);
    if(!M)UE_LOG(LogTemp,Error,TEXT("Land material missing: %s"),Name);
    return M;
}
FLandBatch& AVale::Add(FName Name,UStaticMesh* Mesh,UMaterialInterface* Material,bool Shadow)
{
    auto& B=Batch.Add(Name);
    B.C=NewObject<UInstancedStaticMeshComponent>(this);
    B.C->SetMobility(EComponentMobility::Movable);
    B.C->SetStaticMesh(Mesh);B.C->SetMaterial(0,Material);
    B.C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    B.C->SetCastShadow(Shadow);
    B.C->SetNumCustomDataFloats(5);
    B.C->SetupAttachment(RootComponent);
    B.C->RegisterComponent();
    return B;
}
bool AVale::Build()
{
    const double T0=FPlatformTime::Seconds();
    for(const TCHAR* Name:{TEXT("M_Land"),TEXT("M_Thing"),TEXT("M_Bead"),TEXT("M_Leaf"),TEXT("M_Grass"),TEXT("M_Raise"),TEXT("M_Sea"),TEXT("M_Sky"),TEXT("M_Spark"),TEXT("M_Veil"),TEXT("M_Ghost"),TEXT("M_Hand")})if(!Mid(Name))return false;
    Dice=FRandomStream(int32(Land.V().Key));
    auto* Thing=Mid(TEXT("M_Thing"));
    auto Mesh=[&](Vale::FShape S,UMaterialInterface* M){return S.Upload(M);};
    // The habitat's own leaf colour, brightened toward spring.
    const FLinearColor Raw=FLinearColor(Biosphere::Rule(Land.V().Zone).Leaves);
    const float Top=FMath::Max3(Raw.R,Raw.G,Raw.B);
    const FLinearColor Leaf=Mix(FLinearColor(.17f,.36f,.075f),Raw*(.34f/FMath::Max(.05f,Top)),.35f);
    for(int K=0;K<3;K++)Add(*FString::Printf(TEXT("Tree%d"),K),Mesh(Art::Tree(K,K==1?Mix(Leaf,FLinearColor(.07f,.22f,.09f),.6f):K==2?Mix(Leaf,FLinearColor(.36f,.40f,.10f),.5f):Leaf),Mid(TEXT("M_Leaf"))),Mid(TEXT("M_Leaf")));
    Add(TEXT("Far"),Batch[TEXT("Tree1")].C->GetStaticMesh(),Mid(TEXT("M_Leaf")),false);
    for(int K=0;K<2;K++)Add(*FString::Printf(TEXT("Rock%d"),K),Mesh(Art::Rock(K),Thing),Thing);
    Add(TEXT("Hut"),Mesh(Art::Hut(),Thing),Thing);
    Add(TEXT("Folk"),Mesh(Art::Ball(),Mid(TEXT("M_Bead"))),Mid(TEXT("M_Bead")));
    Add(TEXT("Log"),Mesh(Art::Log(),Thing),Thing);
    Add(TEXT("Stone"),Mesh(Art::Stone(),Thing),Thing);
    Add(TEXT("Fruit"),Mesh(Art::Fruit(),Mid(TEXT("M_Bead"))),Mid(TEXT("M_Bead")));
    Add(TEXT("Hearth"),Mesh(Art::Hearth(),Thing),Thing);
    for(int K=0;K<2;K++){auto& B=Add(*FString::Printf(TEXT("Cloud%d"),K),Mesh(Art::Cloud(K),Thing),Thing,true);B.C->SetVisibility(true);}
    auto* Flat=Mesh(Art::Card(),Mid(TEXT("M_Spark")));
    Add(TEXT("Spark"),Flat,Mid(TEXT("M_Spark")),false).C->SetTranslucentSortPriority(4);
    Add(TEXT("Veil"),Flat,Mid(TEXT("M_Veil")),false).C->SetTranslucentSortPriority(3);
    UStaticMesh* Tuft[2]={Mesh(Art::Tuft(0),Mid(TEXT("M_Grass"))),Mesh(Art::Tuft(1),Mid(TEXT("M_Grass")))};
    EachTown([&](FVale&,int Town){for(int K=0;K<2;K++)Add(*FString::Printf(TEXT("Tuft%d"),Town*2+K),Tuft[K],Mid(TEXT("M_Grass"),Town),false).C->SetCullDistances(9000,15000);});
    for(const auto& W:Land.Folk().Works.Rows){
        auto* Skin0=Mid(TEXT("M_Raise"));
        WorkMesh.Add(Mesh(Art::Work(W.Id,W.RadiusM),Skin0));
        SiteMesh.Add(Mesh(Art::Scaffold(W.RadiusM,W.Id==TEXT("field")?.6:Art::WorkHeight(W.Id)),Thing));
    }
    HandPose.SetNum(HandPoses);
    for(int K=0;K<HandPoses;K++)HandPose[K]=Mesh(Art::Hand(K/float(HandPoses-1)),Mid(TEXT("M_Hand")));
    auto Solo=[&](UStaticMesh* M,UMaterialInterface* Mat,bool Shadow){
        auto* C=NewObject<UStaticMeshComponent>(this);
        C->SetMobility(EComponentMobility::Movable);C->SetStaticMesh(M);C->SetMaterial(0,Mat);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCastShadow(Shadow);
        C->SetupAttachment(RootComponent);C->RegisterComponent();return C;
    };
    HandMesh=Solo(HandPose[0],Mid(TEXT("M_Hand")),true);
    Ghost=Solo(WorkMesh[0],Mid(TEXT("M_Ghost")),false);Ghost->SetVisibility(false);
    for(int K=0;K<6;K++){auto* C=Solo(Mesh(Art::Dome(),Mid(TEXT("M_Ghost"))),UMaterialInstanceDynamic::Create(Mid(TEXT("M_Ghost"))->GetMaterial(),this),false);C->SetVisibility(false);Shields.Add(C);}
    Dome=Solo(Mesh(Art::Ball(),Mid(TEXT("M_Sky"))),Mid(TEXT("M_Sky")),false);
    Dome->SetWorldTransform(FTransform(FQuat::Identity,FVector(0,0,-400000),FVector(8000)));
    BuildGround();
    Sun=NewObject<UDirectionalLightComponent>(this);
    Sun->SetMobility(EComponentMobility::Movable);Sun->SetupAttachment(RootComponent);
    Sun->DynamicShadowDistanceMovableLight=30000;Sun->DynamicShadowCascades=4;Sun->CascadeDistributionExponent=2.4f;Sun->LightSourceAngle=1.2f;Sun->ShadowBias=.4f;
    Sun->bAtmosphereSunLight=false;
    Sun->RegisterComponent();
    for(int K=0;K<2;K++){
        auto* C=NewObject<UDirectionalLightComponent>(this);
        C->SetMobility(EComponentMobility::Movable);C->SetupAttachment(RootComponent);C->SetCastShadows(false);C->bAtmosphereSunLight=false;C->SpecularScale=0;C->ForwardShadingPriority=-1;
        C->RegisterComponent();Fill.Add(C);
    }
    Sky=NewObject<USkyLightComponent>(this);
    Sky->SetMobility(EComponentMobility::Movable);Sky->SetupAttachment(RootComponent);
    Sky->bRealTimeCapture=true;Sky->bLowerHemisphereIsBlack=true;Sky->LowerHemisphereColor=FLinearColor(.10f,.12f,.05f);
    Sky->RegisterComponent();
    Fog=NewObject<UExponentialHeightFogComponent>(this);
    Fog->SetupAttachment(RootComponent);Fog->RegisterComponent();
    Fog->SetFogDensity(.007f);Fog->SetFogHeightFalloff(.05f);Fog->SetStartDistance(9000);Fog->SetFogMaxOpacity(.86f);
    auto Lamp=[&](float Reach){auto* C=NewObject<UPointLightComponent>(this);C->SetMobility(EComponentMobility::Movable);C->SetupAttachment(RootComponent);C->SetCastShadows(false);C->bUseInverseSquaredFalloff=false;C->LightFalloffExponent=2.4f;C->SetAttenuationRadius(Reach);C->RegisterComponent();return C;};
    HandLight=Lamp(1800);
    for(int K=0;K<7;K++)Lamps.Add(Lamp(1500));
    EachTown([&](FVale& L,int Town){
        auto* T=UTexture2D::CreateTransient(FVale::Splat,FVale::Splat,PF_B8G8R8A8);
        T->SRGB=false;T->AddressX=T->AddressY=TA_Clamp;T->Filter=TF_Bilinear;T->MipGenSettings=TMGS_NoMipmaps;T->UpdateResource();
        Paint.Add(T);
        for(const TCHAR* Name:{TEXT("M_Land"),TEXT("M_Grass")}){auto* M=Mid(Name,Town);M->SetTextureParameterValue(TEXT("Paint"),T);M->SetScalarParameterValue(TEXT("Span"),float(L.Ground.Extent*2));}
        Mid(TEXT("M_Land"),Town)->SetVectorParameterValue(TEXT("At"),FLinearColor(float(Shift.X),float(Shift.Y),0));
        Mid(TEXT("M_Grass"),Town)->SetVectorParameterValue(TEXT("Origin"),FLinearColor(Out(FVector::ZeroVector)));
    });
    Mid(TEXT("M_Sea"))->SetScalarParameterValue(TEXT("Span"),1);
    ScatterGrass();
    Camera=GetWorld()->SpawnActor<ACameraActor>();
    auto* Lens=Camera->GetCameraComponent();
    Lens->SetFieldOfView(58);Lens->bConstrainAspectRatio=false;
    Lens->bOverrideAspectRatioAxisConstraint=true;Lens->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
    // Soft and warm: a wide gentle bloom, a little more colour, light shadows.
    auto& Post=Lens->PostProcessSettings;
    Post.bOverride_BloomIntensity=true;Post.BloomIntensity=.95f;
    Post.bOverride_BloomThreshold=true;Post.BloomThreshold=-1;
    Post.bOverride_BloomSizeScale=true;Post.BloomSizeScale=5.5f;
    Post.bOverride_VignetteIntensity=true;Post.VignetteIntensity=.26f;
    Post.bOverride_AutoExposureBias=true;Post.AutoExposureBias=0;
    Post.bOverride_ColorSaturation=true;Post.ColorSaturation=FVector4(1.04,1.04,1.04,1);
    Post.bOverride_ColorGainHighlights=true;Post.ColorGainHighlights=FVector4(1.05,1.01,.95,1);
    Post.bOverride_ColorGammaShadows=true;Post.ColorGammaShadows=FVector4(1.02,1.03,1.09,1.03);
    Post.bOverride_AmbientOcclusionIntensity=true;Post.AmbientOcclusionIntensity=.55f;
    Post.bOverride_AmbientOcclusionRadius=true;Post.AmbientOcclusionRadius=120;
    UE_LOG(LogTemp,Display,TEXT("Land built in %.0f ms village=%d zone=%d"),(FPlatformTime::Seconds()-T0)*1000,Land.Village,int(Land.V().Zone));
    return true;
}
FBox2D AVale::Bounds() const
{
    const FVector2D E(Land.Ground.Extent,Land.Ground.Extent);
    return {FVector2D::Min(FVector2D::ZeroVector,Land.Other)-E,FVector2D::Max(FVector2D::ZeroVector,Land.Other)+E};
}
double AVale::Hill(double X,double Y) const
{
    const auto& G=Land.Ground;
    const double Far=Rise<double>(G.Extent,G.Extent+260.,Y);
    const double Ridge=FMath::Abs(FMath::PerlinNoise2D(FVector2D(X,Y)*.0046+FVector2D(G.Key%53,2)));
    return FMath::Lerp(G.Shape(X,Y),20+130*(1-Ridge*1.8)*Rise<double>(1000.,240.,FMath::Abs(X-Land.Other.X*.5))+FMath::PerlinNoise2D(FVector2D(X,Y)*.021)*16,Far);
}
void AVale::BuildGround()
{
    using EZ=Biosphere::EZone;
    // A pleasant meadow first, leaning toward what the habitat is.
    FLinearColor Grass(.165f,.265f,.062f),High(.31f,.29f,.12f),Rock(.33f,.29f,.25f),Sand(.74f,.62f,.41f);
    switch(Land.Ground.Zone){
    case EZ::Steppe:Grass=FLinearColor(.27f,.30f,.065f);break;
    case EZ::Alpine:Grass=FLinearColor(.14f,.24f,.085f);Rock=FLinearColor(.36f,.37f,.41f);break;
    case EZ::Ash:Grass=FLinearColor(.12f,.21f,.06f);Rock=FLinearColor(.15f,.13f,.14f);Sand=FLinearColor(.24f,.21f,.21f);break;
    case EZ::Delta:Grass=FLinearColor(.15f,.28f,.07f);break;
    default:break;
    }
    auto Shade=[&](double X,double Y,double H,const FVector& N){
        X+=Shift.X;Y+=Shift.Y;
        FLinearColor C=Mix(Grass,High,float(Rise<double>(16.,40.,H)));
        C=Mix(C,Rock,float(Rise<double>(.88,.70,N.Z)));
        C=Mix(C,FLinearColor(.80f,.83f,.90f),float(Rise<double>(44.,58.,H)*Rise<double>(.62,.8,N.Z)));
        C=Mix(C,Sand,float(1-Rise<double>(.45,1.35,H+FMath::PerlinNoise2D(FVector2D(X,Y)*.09)*.8)));
        return Mix(C,FLinearColor(.16f,.24f,.20f),float(Rise<double>(-.4,-4.,H))*.8f);
    };
    Terrain=NewObject<UProceduralMeshComponent>(this);
    Terrain->SetMobility(EComponentMobility::Movable);Terrain->SetupAttachment(RootComponent);Terrain->SetCollisionEnabled(ECollisionEnabled::NoCollision);Terrain->RegisterComponent();
    auto Sheet=[&](UProceduralMeshComponent* To,const FVale& L,int Section,int Nx,int Ny,auto At,auto Col,UMaterialInterface* M,double Sink){
        const auto& G=L.Ground;
        TArray<FVector> P,N;TArray<FVector2D> Uv;TArray<FLinearColor> C;TArray<int32> T;
        for(int J=0;J<=Ny;J++)for(int I=0;I<=Nx;I++){
            const FVector Q=At(I,J);
            const double D=1.4;
            const FVector Nm=FVector(G.Shape(Q.X-D,Q.Y)-G.Shape(Q.X+D,Q.Y),G.Shape(Q.X,Q.Y-D)-G.Shape(Q.X,Q.Y+D),2*D).GetSafeNormal();
            P.Add(Out(Q-FVector(0,0,Sink)));N.Add(Dir(Nm));
            Uv.Emplace((Q.X+G.Extent)/(2*G.Extent),(Q.Y+G.Extent)/(2*G.Extent));C.Add(Col(Q,Nm));
        }
        for(int J=0;J<Ny;J++)for(int I=0;I<Nx;I++){
            const int A=J*(Nx+1)+I,B=A+1,D=A+Nx+1,E=D+1;
            if(!Sink&&!L.Mine(FVector2D(At(I,J)+At(I+1,J+1))*.5))continue; // the other town's grid carries on from here, point for point
            T.Append({A,B,D,B,E,D}); // seen from above, north toward -Y
        }
        To->CreateMeshSection_LinearColor(Section,P,T,N,Uv,C,{},false,false);
        To->SetMaterial(Section,M);
    };
    auto Tint=[&](const FVector& Q,const FVector& N){return Shade(Q.X,Q.Y,Q.Z,N);};
    const int N=FGround::Cells;
    EachTown([&](FVale& L,int Town){
        const auto& G=L.Ground;
        Sheet(Terrain,L,Town?2:0,N,N,[&](int I,int J){const double X=I*G.Cell-G.Extent,Y=J*G.Cell-G.Extent;return FVector(X,Y,G.Heights[J*(N+1)+I]);},Tint,Mid(TEXT("M_Land"),Town),0);
    });
    const FBox2D Box=Bounds();
    // Far hills, north of what a hand can reach.
    Sheet(Terrain,Land,1,160,70,[&](int I,int J){
        const double X=(I-80)*13.+Land.Other.X*.5,Y=Land.Ground.Extent-3+J*13.;
        return FVector(X,Y,Hill(X,Y));
    },[&](const FVector& Q,const FVector&){
        const float H=float(Q.Z);
        FLinearColor C=Mix(Mix(Grass*.8f,FLinearColor(.10f,.24f,.07f),.5f),Rock,Rise<double>(38.f,84.f,H+14*FMath::PerlinNoise2D(FVector2D(Q)*.03)));
        return Mix(C,FLinearColor(.84f,.87f,.94f),Rise<double>(86.f,112.f,H+12*FMath::PerlinNoise2D(FVector2D(Q)*.05)));
    },Mid(TEXT("M_Land")),.35);
    // The sea: fine over the bay, coarse to the horizon.
    Sea=NewObject<UProceduralMeshComponent>(this);
    Sea->SetMobility(EComponentMobility::Movable);Sea->SetupAttachment(RootComponent);Sea->SetCollisionEnabled(ECollisionEnabled::NoCollision);Sea->SetCastShadow(false);Sea->RegisterComponent();
    TArray<FVector> P,Nr;TArray<FVector2D> Uv;TArray<FLinearColor> C;TArray<int32> T;
    auto Lines=[](double From,double To){
        TArray<double> Out;
        for(double X:{-9000.,-3000.,-1000.,-250.,-70.})Out.Add(From+X);
        for(double X=From-6;X<To+6;X+=2.75)Out.Add(X);
        for(double X:{6.,70.,250.,1000.,3000.,9000.})Out.Add(To+X);
        return Out;
    };
    const auto Lx=Lines(Box.Min.X,Box.Max.X),Ly=Lines(Box.Min.Y,Box.Max.Y);
    const auto& G=Land.Ground;
    for(double Y:Ly)for(double X:Lx){
        const bool In=Box.IsInsideOrOn({X,Y});
        const double H=In?G.Height(X,Y):Y>G.Extent?G.Shape(X,Y):-12;
        P.Add(U({X,Y,0}));Nr.Add(FVector::UpVector);Uv.Emplace(X,Y);
        C.Add(FLinearColor(float(FMath::Clamp(1+H/7.5,0.,1.)),0,0,1));
    }
    const int K=Lx.Num();
    for(int J=0;J+1<Ly.Num();J++)for(int I=0;I+1<K;I++){const int A=J*K+I;T.Append({A,A+K,A+1,A+1,A+K,A+K+1});}
    Sea->CreateMeshSection_LinearColor(0,P,T,Nr,Uv,C,{},false,false);
    Sea->SetMaterial(0,Mid(TEXT("M_Sea")));
}
void AVale::ScatterGrass()
{
    FRandomStream D(int32(Land.V().Key^0x77u));
    static const FLinearColor Petals[]={{1.f,1.f,1.f},{1.f,.42f,.36f},{1.f,.80f,.25f},{.62f,.48f,1.f}};
    EachTown([&](FVale& L,int Town){
    const auto& G=L.Ground;
    FLandBatch* Tuft[2];
    for(int K=0;K<2;K++){Tuft[K]=&Batch[*FString::Printf(TEXT("Tuft%d"),Town*2+K)];Tuft[K]->Begin();}
    for(int I=0;I<26000;I++){
        const double Q=FMath::Pow(D.FRand(),.62)*(G.Extent-14),A=D.FRand()*2*PI;
        const FVector2D P(FMath::Cos(A)*Q,FMath::Sin(A)*Q);
        if(!L.Mine(P))continue;
        const double H=G.Height(P.X,P.Y);
        if(H<1.7||H>30||G.Normal(P.X,P.Y).Z<.84)continue;
        const double Lush=FMath::PerlinNoise2D(P*.05+FVector2D(4,8)),Bloom=FMath::PerlinNoise2D(P*.034+FVector2D(31,2));
        if(D.FRand()>.45+Lush)continue;
        const bool Flower=Bloom>.18&&D.FRand()<.42;
        const float S=float(D.FRandRange(1.05f,1.95f)*(1+.35*Lush));
        FLinearColor Tint=Mix(FLinearColor(.18f,.30f,.07f),FLinearColor(.36f,.40f,.12f),float(.5+Lush)+D.FRandRange(-.25f,.25f));
        if(Flower)Tint=Mix(Tint,Petals[int(FMath::Abs(FMath::PerlinNoise2D(P*.021+FVector2D(9,9)))*9)%4]*.30f,.62f);
        Tuft[Flower]->Push(FTransform(FRotator(0,D.FRand()*360,0),Out({P.X,P.Y,H}),FVector(S,S,S*D.FRandRange(.8f,1.25f))),Tint);
    }
    for(auto* B:Tuft)B->Flush();
    });
    // Forest on the hills past the land's edge: a view, not stock.
    auto& Far=Batch[TEXT("Far")];
    Far.Begin();
    for(int I=0;I<9000&&Far.X.Num()<1500;I++){
        const double X=D.FRandRange(-620.,620.)+Land.Other.X*.5,Y=Land.Ground.Extent+8+D.FRand()*D.FRand()*420;
        const double H=Hill(X,Y);
        if(H<2||H>64||FMath::PerlinNoise2D(FVector2D(X,Y)/70+FVector2D(3,Land.Ground.Key%71))<-.08)continue;
        Far.Push(FTransform(FRotator(0,D.FRand()*360,0),U({X,Y,H-.5}),FVector(D.FRandRange(1.1f,2.1f))),Mix(FLinearColor(.80f,.92f,.86f),FLinearColor(1.1f,1.f,.74f),D.FRand()*D.FRand()));
    }
    Far.Flush();
}
bool AGenesis::OpenLand(int Village)
{
    if(OpenVale)return true;
    OpenVale=AVale::Enter(*this,Village);
    if(!OpenVale)CelestialNotice=TEXT("This land cannot be opened");
    return OpenVale!=nullptr;
}
void AGenesis::CloseLand()
{
    if(!OpenVale)return;
    auto* L=OpenVale.Get();
    OpenVale=nullptr;
    L->Leave();
    if(Camera&&FolkVisit>=0)Refresh();
}
// ---- Camera ----
void AVale::Look()
{
    const double A=FMath::DegreesToRadians(Yaw),P=FMath::DegreesToRadians(Pitch);
    const FBox2D Box=Bounds();
    Focus=Box.ExpandBy(-12).GetClosestPointTo(Focus);
    const FVector At=Land.Ground.At(Focus.X,Focus.Y);
    const FVector To(FMath::Cos(A)*FMath::Cos(P),FMath::Sin(A)*FMath::Cos(P),-FMath::Sin(P));
    FVector Eye=FVector(At.X,At.Y,FMath::Max(0.,At.Z)+1.2)-To*Near;
    const double Floor=(Box.IsInside(FVector2D(Eye))?FMath::Max(0.,Land.Ground.Height(Eye.X,Eye.Y)):0)+2.4;
    Eye.Z=FMath::Max(Eye.Z,Floor);
    if(Camera)Camera->SetActorLocationAndRotation(U(Eye),Dir(To).Rotation());
}
FHandInput AVale::Aim(FVector2D Ground,bool Hold) const
{
    FHandInput In;
    const FVector To=Land.Ground.At(Ground.X,Ground.Y);
    const double A=FMath::DegreesToRadians(Yaw),P=FMath::DegreesToRadians(Pitch);
    In.Origin=Camera?Back(Camera->GetActorLocation()):To+FVector(-FMath::Cos(A),-FMath::Sin(A),FMath::Tan(P))*60;
    In.Direction=(FVector(To.X,To.Y,FMath::Max(0.,To.Z))-In.Origin).GetSafeNormal();
    In.Hold=Hold;
    return In;
}
void AVale::Play(APlayerController& PC,float Dt)
{
    auto& P=*World;
    auto Key=[&](FKey K){return P.UIPressed(PC,K);};
    auto Down=[&](FKey K){return P.UIDown(PC,K);};
    const auto& R=FRules::Shared();
    const auto& Works=Land.Folk().Works.Rows;
    if(Key(EKeys::Escape)){
        if(Menu!=EMenu::None)CloseMenu();
        else if(Land.Grasp().Hand.Tool!=ETool::Hand)Land.Pick(ETool::Hand);
        else{P.CloseLand();return;}
    }
    const FKey Digits[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
    FVector2D Pixel(-1,-1);
    {float Px=0,Py=0;if(PC.GetMousePosition(Px,Py))Pixel=FVector2D(Px,Py);}
    if(Key(EKeys::B))OpenMenu(EMenu::Build,Pixel);
    if(Key(EKeys::M))OpenMenu(EMenu::Miracles,Pixel);
    // Numbers choose from the open menu; with none open they reach straight for a miracle.
    auto Take=[&](ETool Tool,int Row){Land.Pick(Tool,Row);CloseMenu();};
    for(int K=0;K<UE_ARRAY_COUNT(Digits);K++)if(Key(Digits[K])){
        if(Menu==EMenu::Build){if(K<Works.Num())Take(ETool::Place,K);}
        else if(K<R.Miracles.Num())Take(ETool::Miracle,K);
        break;
    }
    if(Key(EKeys::R))Take(ETool::Road,0);
    if(Key(EKeys::Delete))Take(ETool::Raze,0);
    if(Menu!=EMenu::None&&(Key(EKeys::LeftMouseButton)||Key(EKeys::RightMouseButton))){CloseMenu();MenuClick=true;} // a click beside it closes it, and does nothing else
    if(MenuClick&&!PC.IsInputKeyDown(EKeys::LeftMouseButton)&&!PC.IsInputKeyDown(EKeys::RightMouseButton))MenuClick=false;
    if(Key(EKeys::F1))Help=!Help;
    if(Key(EKeys::SpaceBar))Paused=!Paused;
    static const int Rates[]={1,4,15,60};
    if(Key(EKeys::Equals))for(int K:Rates)if(K>Rate){Rate=K;break;}
    if(Key(EKeys::Hyphen))for(int K=3;K>=0;K--)if(Rates[K]<Rate){Rate=Rates[K];break;}
    if(Key(EKeys::Home)){Focus=FVector2D(0,2);Distance=88;Yaw=90;Pitch=36;Drift=FVector2D::ZeroVector;}
    Land.Speed=Paused?0:Rate;
    // The ray under the pointer.
    FHandInput In;
    float X=0,Y=0;
    const bool On=PC.GetMousePosition(X,Y);
    FVector O=U(In.Origin),D=FVector(0,0,-1);
    if(On)PC.DeprojectScreenPositionToWorld(X,Y,O,D);
    else{const auto Same=Aim(FVector2D(Land.Palm().Point),false);O=U(Same.Origin);D=Dir(Same.Direction);}
    In.Origin=Back(O);In.Direction=FVector(D.X,-D.Y,D.Z);
    In.Hold=On&&!MenuClick&&Menu==EMenu::None&&Down(EKeys::RightMouseButton);
    const FVector2D Mouse(X,Y);
    // Left button takes hold of the land itself and pulls it past; let go moving and it glides on.
    if(On&&!MenuClick&&Key(EKeys::LeftMouseButton)){
        FVector Hit;
        if(Land.Ground.Hit(In.Origin,In.Direction,Hit)&&FVector2D::Distance(FVector2D(Hit.X,Hit.Y),Focus)<Near*4){Grabbing=true;GrabAt=FVector2D(Hit.X,Hit.Y);GrabZ=Hit.Z;Drift=FVector2D::ZeroVector;}
    }
    if(!Down(EKeys::LeftMouseButton))Grabbing=false;
    if(Grabbing&&On&&In.Direction.Z<-.03){
        const FVector Hit=In.Origin+In.Direction*((GrabZ-In.Origin.Z)/In.Direction.Z);
        const FVector2D By=(GrabAt-FVector2D(Hit.X,Hit.Y)).GetClampedToMaxSize(Near*.6);
        Focus+=By;
        Drift=FMath::Lerp(Drift,By/FMath::Max(Dt,.001f),.35);
    }else if(!Grabbing){Focus+=Drift*Dt;Drift*=FMath::Exp(-Dt*4.5);}
    if(Down(EKeys::MiddleMouseButton)&&On){
        if(Turning){Yaw-=(Mouse.X-LastMouse.X)*.22;Pitch=FMath::Clamp(Pitch+(Mouse.Y-LastMouse.Y)*.16,9.,82.);}
        Turning=true;
    }else Turning=false;
    LastMouse=Mouse;
    Yaw+=(int(Down(EKeys::Q))-int(Down(EKeys::E)))*70*Dt;
    const double A=FMath::DegreesToRadians(Yaw);
    const FVector2D Ahead(FMath::Cos(A),FMath::Sin(A)),Right(FMath::Sin(A),-FMath::Cos(A));
    Focus+=(Ahead*(int(Down(EKeys::W))-int(Down(EKeys::S)))+Right*(int(Down(EKeys::D))-int(Down(EKeys::A))))*Near*.85*Dt;
    // The wheel goes toward what the hand is over.
    const int Wheel=int(Key(EKeys::MouseScrollUp))-int(Key(EKeys::MouseScrollDown));
    if(Wheel){
        const double Was=Distance;
        Distance=FMath::Clamp(Distance*FMath::Pow(.82,double(Wheel)),11.,240.);
        if(Wheel>0)Focus+=(FVector2D(Land.Palm().Point)-Focus)*(1-Distance/Was)*.8;
    }
    Frame(Dt,In);
}
void AVale::Frame(float Dt,const FHandInput& In)
{
    Near=FMath::Lerp(Near,Distance,1-FMath::Exp(-Dt*9));
    MenuOpen=Menu==EMenu::None?0:FMath::Min(1.f,MenuOpen+Dt*6);
    Land.Step(Dt,In);
    if(Land.Map->Day!=SavedDay){SavedDay=Land.Map->Day;if(World.IsValid()){World->FolkLiving=Land.Map->Living();World->SaveFolk();}}
    Look();
    if(Camera)Show(Dt);
}
// ---- Drawing ----
void AVale::Show(float Dt)
{
    PaintAge+=Dt;
    if(PaintAge>.12f||Dt<=0)EachTown([&](FVale& L,int Town){
        if(!L.PaintDirty)return;
        PaintAge=0;L.PaintDirty=false;
        auto* Bytes=new uint8[FVale::Splat*FVale::Splat*4];
        FMemory::Memcpy(Bytes,L.Paint.GetData(),FVale::Splat*FVale::Splat*4);
        auto* Region=new FUpdateTextureRegion2D(0,0,0,0,FVale::Splat,FVale::Splat);
        Paint[Town]->UpdateTextureRegions(0,1,Region,FVale::Splat*4,4,Bytes,[](uint8* Data,const FUpdateTextureRegion2D* Regions){delete[] Data;delete Regions;});
    });
    if((Picture.IsEmpty()&&++Shows>4)||(Snap&&!Picture.IsEmpty())){TakePictures();Snap=false;} // once the first frames have settled
    // What each part costs, once every few seconds with -LandCost.
    static const bool Cost=FParse::Param(FCommandLine::Get(),TEXT("LandCost"))||FParse::Param(FCommandLine::Get(),TEXT("HearthProfile"));
    double T[7]={FPlatformTime::Seconds()};
    ShowLight(Dt,Land.Hour());T[1]=FPlatformTime::Seconds();
    ShowWorks();T[2]=FPlatformTime::Seconds();
    ShowThings(Dt);T[3]=FPlatformTime::Seconds();
    ShowPeople();T[4]=FPlatformTime::Seconds();
    ShowHand(Dt);T[5]=FPlatformTime::Seconds();
    ShowAir(Dt);T[6]=FPlatformTime::Seconds();
    if(Cost&&Shows++%60==20)UE_LOG(LogTemp,Display,TEXT("Land cost ms light=%.2f works=%.2f things=%.2f people=%.2f hand=%.2f air=%.2f motes=%d"),(T[1]-T[0])*1e3,(T[2]-T[1])*1e3,(T[3]-T[2])*1e3,(T[4]-T[3])*1e3,(T[5]-T[4])*1e3,(T[6]-T[5])*1e3,Motes.Num());
}
void AVale::OpenMenu(EMenu Which,FVector2D Pixel)
{
    if(Menu==Which){CloseMenu();return;}
    Menu=Which;MenuAt=Pixel;MenuOpen=0;
    if(Which==EMenu::Build)Snap=true; // a fresh portrait each time: the first ones can be taken before everything has loaded
}
void AVale::TakePictures()
{
    // Each building stands for its portrait on a green far above the land, in mid-morning light.
    const FVector Stage(0,0,3000);
    auto Solo=[&](UStaticMesh* M,UMaterialInterface* Mat){
        auto* C=NewObject<UStaticMeshComponent>(this);
        C->SetMobility(EComponentMobility::Movable);C->SetStaticMesh(M);C->SetMaterial(0,Mat);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetupAttachment(RootComponent);C->RegisterComponent();return C;
    };
    FShape Green;
    const FVector2f Edge[]={{420,-3},{410,-.2f},{0,0}};
    Green.Lathe({0,0,0},Edge,40,FLinearColor(.17f,.27f,.07f));
    auto* Floor=Solo(Green.Upload(Mid(TEXT("M_Thing"))),Mid(TEXT("M_Thing")));
    Floor->SetWorldLocation(U(Stage));
    auto* Skin0=UMaterialInstanceDynamic::Create(Mid(TEXT("M_Raise"))->GetMaterial(),this);
    Skin0->SetScalarParameterValue(TEXT("Reveal"),1);
    auto* Body=Solo(WorkMesh[0],Skin0);
    auto* Eye=NewObject<USceneCaptureComponent2D>(this);
    Eye->SetupAttachment(RootComponent);
    Eye->bCaptureEveryFrame=false;Eye->bCaptureOnMovement=false;Eye->CaptureSource=ESceneCaptureSource::SCS_FinalColorLDR;
    Eye->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;Eye->FOVAngle=30;
    Eye->ShowFlags.SetFog(false);Eye->ShowFlags.SetBloom(false);Eye->ShowFlags.SetMotionBlur(false);Eye->ShowFlags.SetVignette(false);
    Eye->PostProcessSettings.bOverride_AutoExposureMethod=true;Eye->PostProcessSettings.AutoExposureMethod=AEM_Manual;
    Eye->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure=true;Eye->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure=false;
    Eye->PostProcessBlendWeight=1;
    Eye->ShowOnlyComponent(Floor);Eye->ShowOnlyComponent(Body);Eye->ShowOnlyComponent(Dome);
    Eye->RegisterComponent();
    ShowLight(0,9.4);Fill[0]->SetIntensity(1.3f);Fill[1]->SetIntensity(.8f);
    for(int K=0;K<WorkMesh.Num();K++){
        const auto& Row=Land.Folk().Works.Rows[K];
        UTextureRenderTarget2D* T=Picture.IsValidIndex(K)?Picture[K].Get():nullptr;
        if(!T){T=NewObject<UTextureRenderTarget2D>(this);T->RenderTargetFormat=RTF_RGBA8_SRGB;T->ClearColor=FLinearColor::Black;T->InitAutoFormat(384,264);T->UpdateResourceImmediate(true);Picture.Add(T);}
        Body->SetStaticMesh(WorkMesh[K]);Body->SetMaterial(0,Skin0);
        Body->SetWorldTransform(Put(Stage,-52));
        const double Tall=Art::WorkHeight(Row.Id),Back0=FMath::Max(Row.RadiusM*2.15,Tall*1.5)/FMath::Tan(FMath::DegreesToRadians(15.));
        const FVector To=FVector(-.18,.92,-.34).GetSafeNormal();
        Eye->SetWorldLocationAndRotation(U(Stage+FVector(0,0,Tall*.40)-To*Back0*.62),Dir(To).Rotation());
        Eye->TextureTarget=T;
        Eye->CaptureScene();
    }
    Eye->DestroyComponent();Body->DestroyComponent();Floor->DestroyComponent();
}
void AVale::ShowLight(float Dt,double H)
{
    // The sun crosses the south; by night a moon stands where it was.
    const double T=(H-6)/13;
    const bool Up=T>0&&T<1;
    const double El=Up?FMath::Sin(T*PI)*58:-8,Az=FMath::Lerp(8.,-188.,FMath::Clamp(T,0.,1.));
    const double MoonT=FMath::Frac((H-19)/11+1);
    const float Day=float(Rise<double>(-2.,15.,El)),Dusk=float(Rise<double>(30.,5.,El)*Rise<double>(-7.,2.,El));
    const float Grace=float(Home().Grace()),Dark=FMath::Max(0.f,-Grace);
    const double E=FMath::DegreesToRadians(Up?FMath::Max(El,3.5):28+20*FMath::Sin(MoonT*PI)),Z=FMath::DegreesToRadians(Up?Az:-60-60*MoonT);
    const FVector Toward(FMath::Cos(E)*FMath::Cos(Z),FMath::Cos(E)*FMath::Sin(Z),FMath::Sin(E));
    FLinearColor Light=Mix(FLinearColor(1.f,.90f,.72f),FLinearColor(1.f,.52f,.24f),Dusk);
    FLinearColor Low=Mix(Mix(FLinearColor(.035f,.06f,.14f),FLinearColor(.58f,.76f,.93f),Day),FLinearColor(1.05f,.52f,.26f),Dusk*.72f);
    FLinearColor High=Mix(Mix(FLinearColor(.006f,.012f,.045f),FLinearColor(.085f,.27f,.68f),Day),FLinearColor(.20f,.20f,.46f),Dusk*.6f);
    // A god held dear has clear gold light; one who is feared, a bruised sky.
    Light=Mix(Light,Light*FLinearColor(1.05f,1.f,.90f),FMath::Max(0.f,Grace));
    Low=Mix(Low,FLinearColor(.42f,.25f,.24f)*(.15f+Day),Dark*.65f);High=Mix(High,FLinearColor(.13f,.08f,.12f)*(.15f+Day),Dark*.6f);
    Sun->SetWorldRotation((-Dir(Toward)).Rotation());
    Sun->SetLightColor(Up?Light:FLinearColor(.42f,.58f,1.f));
    Sun->SetIntensity(Up?FMath::Lerp(2.6f,4.1f,Day)*(1-.3f*Dark):1.05f);
    Sky->SetIntensity(FMath::Lerp(1.5f,.55f,Day));
    // The sky lights from above; the sunlit ground gives some back from the side away from the sun.
    Fill[0]->SetWorldRotation(FRotator(-78,Dir(Toward).Rotation().Yaw+160,0));
    Fill[0]->SetLightColor(Mix(Mix(FLinearColor(.26f,.40f,.95f),FLinearColor(.55f,.74f,1.f),Day),FLinearColor(.80f,.58f,.78f),Dusk*.8f));
    Fill[0]->SetIntensity(FMath::Lerp(.30f,.34f,FMath::Max(Day,Dusk*.75f)));
    Fill[1]->SetWorldRotation(FRotator(-12,Dir(Toward).Rotation().Yaw,0));
    Fill[1]->SetLightColor(Mix(FLinearColor(.30f,.44f,1.f),Mix(FLinearColor(.95f,.92f,.72f),FLinearColor(1.f,.62f,.52f),Dusk),Day));
    Fill[1]->SetIntensity(FMath::Lerp(.12f,.20f,FMath::Max(Day,Dusk*.75f)));
    Fog->SetFogInscatteringColor(Low*(.55f+.25f*Day));
    Fog->SetDirectionalInscatteringColor(Light*(Up?.14f+.16f*Dusk:.02f));Fog->SetDirectionalInscatteringExponent(7);Fog->SetDirectionalInscatteringStartDistance(6000);
    const FLinearColor D(FVector(Dir(Toward)));
    const float Night=1-Day;
    const FLinearColor Disc=Up?Light:FLinearColor(.30f,.36f,.48f)*.3f;
    for(const TCHAR* Name:{TEXT("M_Sky"),TEXT("M_Sea")}){auto* M=Mid(Name);M->SetVectorParameterValue(TEXT("Dir"),D);M->SetVectorParameterValue(TEXT("Sun"),Disc);M->SetScalarParameterValue(TEXT("Day"),Day);}
    Mid(TEXT("M_Sky"))->SetVectorParameterValue(TEXT("Low"),Low);Mid(TEXT("M_Sky"))->SetVectorParameterValue(TEXT("High"),High);
    Mid(TEXT("M_Sea"))->SetVectorParameterValue(TEXT("Sky"),Mix(Low,High,.42f));
    Mid(TEXT("M_Veil"))->SetScalarParameterValue(TEXT("Day"),FMath::Max(.12f,Day));
    for(const TCHAR* Name:{TEXT("M_Thing"),TEXT("M_Bead"),TEXT("M_Leaf"),TEXT("M_Grass")})Mid(Name)->SetScalarParameterValue(TEXT("Night"),Night);
    EachTown([&](FVale& L,int Town){Mid(TEXT("M_Grass"),Town)->SetScalarParameterValue(TEXT("Night"),Night);Mid(TEXT("M_Land"),Town)->SetScalarParameterValue(TEXT("Ember"),L.Fires.IsEmpty()?0.f:1.f);});
    Mid(TEXT("M_Bead"))->SetScalarParameterValue(TEXT("Sheen"),FMath::Lerp(.05f,.15f,Day));
    for(auto& M:WorkSkin)if(M)M->SetScalarParameterValue(TEXT("Night"),Night);
    // Fires give light; the hearth first.
    int Lit=0;
    auto Shine=[&](const FVector& P,float Power,FLinearColor C){if(Lit<Lamps.Num()){Lamps[Lit]->SetWorldLocation(Out(P));Lamps[Lit]->SetIntensity(Power);Lamps[Lit]->SetLightColor(C);Lit++;}};
    const float Flick=1+.12f*float(FMath::Sin(Land.Seconds*11)+FMath::Sin(Land.Seconds*17.3));
    EachTown([&](FVale& L,int){Shine(L.Ground.At(0,0,2.2),(.8f+5.5f*Night)*Flick,{1.f,.52f,.20f});});
    EachTown([&](FVale& L,int){
        for(const auto& F:L.Fires)Shine(F.P+FVector(0,0,3),7*Flick,{1.f,.42f,.12f});
        for(const auto& B:L.Bodies)if(B.Kind==EThing::Orb||B.Kind==EThing::Meteor)Shine(B.P,9,FRules::Shared().Miracles[B.Id].Colour);
    });
    for(;Lit<Lamps.Num();Lit++)Lamps[Lit]->SetIntensity(0);
}
void AVale::ShowWorks()
{
    const auto& Rows=Land.Folk().Works.Rows;
    int Base=0;
    EachTown([&](FVale& L,int){
    const auto& Works=L.V().Works;
    while(WorkBody.Num()<Base+Works.Num()){
        auto Solo=[&]{auto* C=NewObject<UStaticMeshComponent>(this);C->SetMobility(EComponentMobility::Movable);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetupAttachment(RootComponent);C->RegisterComponent();return C;};
        WorkBody.Add(Solo());WorkSite.Add(Solo());
        WorkSkin.Add(UMaterialInstanceDynamic::Create(Mid(TEXT("M_Raise"))->GetMaterial(),this));
        WorkBody.Last()->SetMaterial(0,WorkSkin.Last());
    }
    for(int I=0;I<Works.Num();I++){
        const auto& W=Works[I];
        const int K=Base+I;
        const float S=L.Shown[I];
        const bool Here=W.Stands();
        WorkBody[K]->SetVisibility(Here&&S>.01f);
        WorkSite[K]->SetVisibility(Here&&S<.97f);
        if(!Here)continue;
        if(WorkBody[K]->GetStaticMesh()!=WorkMesh[W.Kind]){WorkBody[K]->SetStaticMesh(WorkMesh[W.Kind]);WorkSite[K]->SetStaticMesh(SiteMesh[W.Kind]);WorkBody[K]->SetMaterial(0,WorkSkin[K]);}
        const FTransform At=Set(L.Ground.At(W.X,W.Y,.12),W.Turn);
        WorkBody[K]->SetWorldTransform(At);WorkSite[K]->SetWorldTransform(At);
        auto* M=WorkSkin[K].Get();
        M->SetVectorParameterValue(TEXT("Origin"),FLinearColor(At.GetLocation()));
        M->SetScalarParameterValue(TEXT("Tall"),float(Art::WorkHeight(Rows[W.Kind].Id)*100));
        M->SetScalarParameterValue(TEXT("Reveal"),S>=.999f?1.f:S*.98f);
        M->SetScalarParameterValue(TEXT("Bless"),&L==&Land.Grasp()&&L.Hand.Tool==ETool::Raze&&L.WorkAt({L.Hand.Point.X,L.Hand.Point.Y})==I?.6f:0.f);
    }
    Base+=Works.Num();
    });
    for(;Base<WorkBody.Num();Base++){WorkBody[Base]->SetVisibility(false);WorkSite[Base]->SetVisibility(false);}
}
void AVale::ShowThings(float Dt)
{
    const auto& R=FRules::Shared();
    const FName TreeName[]={TEXT("Tree0"),TEXT("Tree1"),TEXT("Tree2")},RockName[]={TEXT("Rock0"),TEXT("Rock1")};
    for(auto N:TreeName)Batch[N].Begin();
    for(auto N:RockName)Batch[N].Begin();
    for(auto N:{TEXT("Hut"),TEXT("Log"),TEXT("Stone"),TEXT("Fruit"),TEXT("Hearth"),TEXT("Cloud0"),TEXT("Cloud1")})Batch[N].Begin();
    const FHand Away;
    EachTown([&](FVale& L,int){
    const auto& H=&L==&Land.Grasp()?L.Hand:Away;
    // Another god's people live under its colour.
    const auto* God=L.Ours()?nullptr:L.Folk().Gods.Find(L.V().God);
    const FLinearColor Cloth=God?Mix(FLinearColor::White,God->Colour,.9f)*1.1f:FLinearColor::White;
    for(int I=0;I<L.Trees.Num();I++){
        const auto& T=L.Trees[I];
        if(T.Grown<=.01f)continue;
        const uint32 K=uint32(I)*2654435761u;
        const float A=(K%97)/97.f;
        const bool Hover=H.Hovers==EThing::Tree&&H.HoverIndex==I;
        const FLinearColor Tint=Mix(FLinearColor(.88f,.98f,.86f),FLinearColor(1.22f,1.08f,.72f),A*A)*(.9f+.2f*((K>>9)%61)/61.f);
        Batch[TreeName[T.Look]].Push(Set(L.Ground.At(T.At.X,T.At.Y),T.Turn,T.Size*FMath::Sqrt(T.Grown)),Tint,Hover?.42f:0.f);
    }
    for(int I=0;I<L.Rocks.Num();I++){
        const auto& K=L.Rocks[I];
        if(K.Grown<=.01f)continue;
        Batch[RockName[I&1]].Push(Set(L.Ground.At(K.At.X,K.At.Y),K.Turn,K.Size*K.Grown),StoneTint(K.Substance),H.Hovers==EThing::Rock&&H.HoverIndex==I?.45f:0.f);
    }
    for(const auto& Q:L.Huts)if(Q.Grown>.01f){
        FTransform X=Set(L.Ground.At(Q.At.X,Q.At.Y),Q.Turn);
        X.SetScale3D(FVector(1,1,Q.Grown));
        Batch[TEXT("Hut")].Push(X,Cloth*(.92f+.14f*FMath::Frac(Q.Turn*.137f)));
    }
    Batch[TEXT("Hearth")].Push(Set(L.Ground.At(0,0)));
    // Heaps: as many logs, stones and fruit as there is wood, stone and food, stacked.
    auto Logs=[&](const FVector& At,double Amount,float Lit){
        const int N=FMath::Clamp(FMath::CeilToInt(Amount/1.5),Amount>.05?1:0,45); // a pyramid nine wide holds 45
        int K=0;
        for(int Row=0;K<N&&Row<9;Row++)for(int J=0;J<9-Row&&K<N;J++,K++)
            Batch[TEXT("Log")].Push(FTransform(FRotator(0,90+(K*37%7)-3,0),Out(At+FVector((J-(8-Row)*.5)*.42,.04*(K%3),.2+Row*.36)),FVector(1.15,1,1)),FLinearColor::White*(.85f+.05f*(K%5)),Lit);
    };
    auto Stones=[&](const FVector& At,double Amount,int S,float Lit){
        const int N=FMath::Clamp(FMath::CeilToInt(Amount/2.5),Amount>.05?1:0,40);
        for(int K=0;K<N;K++){
            const double Q=.44*FMath::Sqrt(double(K%18)),A=K*2.4;
            Batch[TEXT("Stone")].Push(FTransform(FRotator(0,K*71,0),Out(At+FVector(FMath::Cos(A)*Q,FMath::Sin(A)*Q,.1+(K/18)*.48+.18*FMath::Max(0.,1.4-Q))),FVector(.95)),StoneTint(S),Lit);
        }
    };
    auto Food=[&](const FVector& At,double Amount,float Lit){
        const int N=FMath::Clamp(FMath::CeilToInt(Amount/22),Amount>.5?1:0,90);
        static const FLinearColor Kind[]={{.86f,.13f,.06f},{.95f,.52f,.08f},{.94f,.78f,.16f},{.42f,.62f,.10f}};
        for(int K=0;K<N;K++){
            const double Q=.31*FMath::Sqrt(double(K%34)),A=K*2.4;
            Batch[TEXT("Fruit")].Push(FTransform(FRotator(0,K*50,0),Out(At+FVector(FMath::Cos(A)*Q,FMath::Sin(A)*Q,(K/34)*.42+.28*FMath::Max(0.,1.7-Q))),FVector(.92)),Kind[(K*7)%4],Lit);
        }
    };
    const auto& S=L.V();
    double Loose[FGodAct::Food+1]={};
    for(const auto& P:L.Piles)Loose[P.What]+=P.Amount;
    double StoneSum=0;int StoneMost=Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::Stone);
    for(int I=0;I<Biosphere::Matter::SubstanceCount;I++)if(FFolkWorks::Bin(I)==1){StoneSum+=S.Goods[I]-Loose[I];if(S.Goods[I]>S.Goods[StoneMost])StoneMost=I;}
    const FVector2D St=L.Store();
    auto Lit0=[&](int I){return H.Hovers==EThing::Pile&&H.HoverIndex==I?.4f:0.f;};
    Logs(L.Ground.At(St.X-3.6,St.Y),S.Goods[Wood()]-Loose[Wood()],Lit0(-1));
    Stones(L.Ground.At(St.X,St.Y),StoneSum,StoneMost,Lit0(-2));
    Food(L.Ground.At(St.X+3.6,St.Y),S.Granary-Loose[FGodAct::Food],Lit0(-3));
    auto Heap=[&](const FVector& At,uint8 What,double Amount,float Lit){if(What==FGodAct::Food)Food(At,Amount,Lit);else if(What==Wood())Logs(At,Amount,Lit);else Stones(At,Amount,What,Lit);};
    for(int I=0;I<L.Piles.Num();I++)Heap(L.Ground.At(L.Piles[I].At.X,L.Piles[I].At.Y),L.Piles[I].What,L.Piles[I].Amount,Lit0(I));
    // Material brought to a site waits beside it.
    for(int I=0;I<S.Works.Num();I++){
        const auto& W=S.Works[I];
        if(!W.Stands()||W.Done)continue;
        const double Q=L.Folk().Works.Rows[W.Kind].RadiusM+.6,A=FMath::DegreesToRadians(W.Turn);
        const float Left=1-L.Shown[I];
        const FVector2D Side(-FMath::Sin(A),FMath::Cos(A));
        const FVector2D P=FVector2D(W.X,W.Y)+Side*Q,P2=FVector2D(W.X,W.Y)-Side*Q;
        Logs(L.Ground.At(P.X,P.Y),W.Wood*Left,0);Stones(L.Ground.At(P2.X,P2.Y),W.Stone*Left,Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::Stone),0);
    }
    // What the hand holds, and what flies.
    auto Body=[&](EThing Kind,const FVector& P,float Spin,uint8 What,uint8 Look,float Size,double Amount){
        if(Kind==EThing::Tree){
            const int N=FMath::Clamp(FMath::RoundToInt(Amount/R.WoodPerTree),1,9);
            for(int K=0;K<N;K++)Batch[TreeName[Look]].Push(FTransform(FRotator(FMath::RadiansToDegrees(Spin)+24+K*9,K*47,K*13),Out(P+FVector(FMath::Cos(K*2.4),FMath::Sin(K*2.4),-.6)*(.32*FMath::Sqrt(double(K)))),FVector(Size*(N>1?.8:1))),FLinearColor::White);
        }else if(Kind==EThing::Rock){
            const int N=FMath::Clamp(FMath::RoundToInt(Amount/R.StonePerRock),1,7);
            for(int K=0;K<N;K++)Batch[TEXT("Rock0")].Push(FTransform(FRotator(FMath::RadiansToDegrees(Spin),K*70+20,0),Out(P+FVector(FMath::Cos(K*2.1),FMath::Sin(K*2.1),0)*(K?.9:0.)),FVector(Size)),StoneTint(What));
        }else if(Kind==EThing::Pile)Heap(P-FVector(0,0,.9),What,Amount*.6,0);
        else if(Kind==EThing::Meteor)Batch[TEXT("Rock1")].Push(FTransform(FRotator(FMath::RadiansToDegrees(Spin),30,50),Out(P),FVector(Size)),FLinearColor(.9f,.35f,.16f),3.2f);
    };
    if(H.Holds==EThing::Tree||H.Holds==EThing::Rock||H.Holds==EThing::Pile)Body(H.Holds,H.P-FVector(0,0,H.Holds==EThing::Tree?2.6:1.3),0,H.What,H.Look,H.Size,H.Amount);
    for(const auto& B:L.Bodies)Body(B.Kind,B.P,B.Spin,B.What,B.Look,B.Size,B.Amount);
    for(const auto& C:L.Rains){
        const float In=FMath::Min(1.f,C.Left*.7f);
        for(int K=0;K<5;K++){
            const double A=K*2.4,Q=K*2.6;
            Batch[K&1?TEXT("Cloud1"):TEXT("Cloud0")].Push(FTransform(FRotator(0,K*60,0),Out(L.Ground.At(C.At.X+FMath::Cos(A)*Q,C.At.Y+FMath::Sin(A)*Q,24+(K%3)*1.3+.5*FMath::Sin(L.Seconds*.7+K))),FVector(1.15*In)),FLinearColor(.56f,.62f,.74f));
        }
    }
    });
    for(auto N:TreeName)Batch[N].Flush();
    for(auto N:RockName)Batch[N].Flush();
    for(auto N:{TEXT("Hut"),TEXT("Hearth"),TEXT("Cloud0"),TEXT("Cloud1")})Batch[N].Flush(); // loads join the rest in ShowPeople
}
void AVale::ShowPeople()
{
    auto& B=Batch[TEXT("Folk")];
    B.Begin();
    const FHand Away;
    EachTown([&](FVale& L,int){
    const auto& H=&L==&Land.Grasp()?L.Hand:Away;
    const auto& Works=L.Folk().Works;
    for(int I=0;I<L.People.Num();I++){
        const auto& P=L.People[I];
        if(!P.Id)continue;
        const auto& F=L.V().Folk[I];
        const float Go=float(FMath::Min(1.,P.V.Size2D()/3));
        const bool Air=P.Pose==EPose::Held||P.Pose==EPose::Flying;
        const float Hop=Air?0:FMath::Abs(FMath::Sin(P.Bob*8.5f))*Go,Work=P.Pose==EPose::Work&&!L.Night()?FMath::Max(0.f,FMath::Sin(P.Bob*5.f)):0;
        float Tall=1.06f+.13f*Hop-.10f*Work,Wide=1.06f-.05f*Hop+.06f*Work;
        if(P.Pose==EPose::Down){Tall=.62f;Wide=1.24f;}
        if(P.Pose==EPose::Flying)Tall=1.2f;
        const uint32 K=FolkMix(uint32(P.Id));
        const FLinearColor Plain=Mix(FLinearColor(.80f,.47f,.25f),FLinearColor(.92f,.72f,.46f),(K%89)/89.f);
        FLinearColor Tint=F.Calling&&Works.Disciplines.IsValidIndex(F.Calling-1)?Mix(Works.Disciplines[F.Calling-1].Colour,Plain,.04f):Plain;
        if(F.Flags&FFolk::BodyFlag)Tint=Mix(Tint,FLinearColor(.55f,.12f,.10f),.35f);
        const bool Hover=H.Hovers==EThing::Person&&H.HoverIndex==I;
        const float S=P.Size*1.35f;
        const FVector At=P.P+FVector(0,0,Hop*.34*P.Size-(Air?.5*S:0));
        FTransform X(P.Pose==EPose::Flying?FRotator(P.Bob*400,0,P.Bob*170):FRotator(0,(K%360),Air?14*FMath::Sin(P.Bob*9):0),Out(At),FVector(S*Wide,S*Wide,S*Tall));
        B.Push(X,Tint,FMath::Max(P.Glow*.6f,Hover?.55f:0.f));
        if(P.Load&&!Air){
            const FVector Top=At+FVector(0,0,S*Tall*1.02);
            const double Turn=FMath::RadiansToDegrees(FMath::Atan2(P.V.Y,P.V.X));
            if(P.Load==1)Batch[TEXT("Log")].Push(FTransform(FRotator(0,-Turn+90,0),Out(Top+FVector(0,0,.1)),FVector(.8)));
            else if(P.Load==2)Batch[TEXT("Stone")].Push(FTransform(FRotator(0,K%90,0),Out(Top),FVector(.72)),FLinearColor(.6f,.57f,.52f));
            else if(P.Load==4){
                // All they own: a bedroll across a bundle.
                Batch[TEXT("Stone")].Push(FTransform(FRotator(0,K%90,0),Out(Top+FVector(0,0,.02)),FVector(1.25,1.25,.85)),Mix(FLinearColor(.66f,.40f,.22f),FLinearColor(.40f,.46f,.62f),(K%53)/53.f));
                Batch[TEXT("Log")].Push(FTransform(FRotator(0,-Turn+90,0),Out(Top+FVector(0,0,.62)),FVector(.72)),FLinearColor(1.25f,1.05f,.80f));
            }
            else for(int J=0;J<3;J++)Batch[TEXT("Fruit")].Push(FTransform(FRotator::ZeroRotator,Out(Top+FVector(FMath::Cos(J*2.1)*.17,FMath::Sin(J*2.1)*.17,0)),FVector(.62)),J==0?FLinearColor(.86f,.13f,.06f):J==1?FLinearColor(.95f,.6f,.1f):FLinearColor(.5f,.66f,.12f));
        }
    }
    });
    B.Flush();
    for(auto N:{TEXT("Log"),TEXT("Stone"),TEXT("Fruit")})Batch[N].Flush();
}
void AVale::ShowHand(float Dt)
{
    const FHand H=Land.Palm();
    const auto& R=FRules::Shared();
    const float Grace=float(Home().Grace());
    const bool Working=H.Tool==ETool::Miracle;
    const FLinearColor Power=Working&&R.Miracles.IsValidIndex(H.Row)?R.Miracles[H.Row].Colour:FLinearColor(1,.7f,.35f);
    // Fingers point away from the eye, the wrist toward it; it banks as it sweeps.
    const double A=FMath::DegreesToRadians(Yaw);
    const FVector2D Right(FMath::Sin(A),-FMath::Cos(A)),Ahead(FMath::Cos(A),FMath::Sin(A));
    const double Side=FVector2D::DotProduct({H.V.X,H.V.Y},Right),Fore=FVector2D::DotProduct({H.V.X,H.V.Y},Ahead);
    const double Scale=FMath::Clamp(FMath::Pow(Near/70,.8)*2.1,.7,4.6);
    const FRotator Turn(FMath::Clamp(10-Fore*.5,-30.,34.)-(H.Holds==EThing::None?0:12),-(Yaw+36+FMath::Clamp(-Side*.7,-28.,28.)),FMath::Clamp(Side*1.1,-34.,34.));
    // The palm rides over what it holds; the fingertips lead to the point.
    const FVector At=H.P+FVector(-Ahead.X,-Ahead.Y,0)*(H.Holds==EThing::None?1.35*Scale:.15*Scale)+FVector(0,0,(H.Holds==EThing::None?.15:.55)*Scale+.10*FMath::Sin(Land.Seconds*1.7));
    HandMesh->SetStaticMesh(HandPose[FMath::Clamp(FMath::RoundToInt(H.Grip*(H.Holds==EThing::None||H.Holds==EThing::Person?.86f:.62f)*(HandPoses-1)),0,HandPoses-1)]);
    HandMesh->SetWorldTransform(FTransform(Turn,U(At),FVector(Scale)));
    const FLinearColor Good(1.f,.80f,.42f),Bad(.75f,.06f,.03f);
    FLinearColor Glow=Mix(Mix(Good*.38f,Bad,FMath::Clamp(-Grace*1.4f,0.f,1.f)),Good*1.1f,FMath::Clamp(Grace,0.f,1.f));
    if(Working)Glow=Mix(Glow,Power*1.4f,.75f);
    auto* M=Mid(TEXT("M_Hand"));
    M->SetVectorParameterValue(TEXT("Glow"),Glow);
    M->SetVectorParameterValue(TEXT("Skin"),Mix(FLinearColor(1,1,1),FLinearColor(.52f,.30f,.28f),FMath::Clamp(-Grace,0.f,1.f)));
    HandLight->SetWorldLocation(U(H.Point+FVector(0,0,3)));
    HandLight->SetLightColor(Working?Power:Mix(FLinearColor(1,.78f,.46f),FLinearColor(1,.2f,.1f),FMath::Max(0.f,-Grace)));
    HandLight->SetIntensity((Working?3.4f:1.3f)*(Land.Night()?1.7f:1.f));
    // What placing here would raise.
    Ghost->SetVisibility(H.Tool==ETool::Place);
    if(H.Tool==ETool::Place){
        Ghost->SetStaticMesh(WorkMesh[H.Row]);Ghost->SetMaterial(0,Mid(TEXT("M_Ghost")));
        Ghost->SetWorldTransform(Put(Land.Ground.At(H.Point.X,H.Point.Y,.15),H.Turn));
        Mid(TEXT("M_Ghost"))->SetVectorParameterValue(TEXT("Tint"),H.Fits?FLinearColor(.35f,1.f,.55f):FLinearColor(1.f,.18f,.10f));
        Mid(TEXT("M_Ghost"))->SetScalarParameterValue(TEXT("Fill"),.22f);
    }
    int I=0;
    EachTown([&](FVale& L,int){for(const auto& D:L.Domes){
        if(I>=Shields.Num())return;
        Shields[I]->SetVisibility(true);
        const double Open=FMath::Clamp((FRules::Shared().Miracles[FMath::Max(0,R.Miracle(TEXT("shield")))].Amount-D.Left)*2.2,0.02,1.);
        Shields[I]->SetWorldTransform(FTransform(FQuat::Identity,Out(L.Ground.At(D.At.X,D.At.Y,-.5)),FVector(D.Radius*Open)));
        if(auto* S=Cast<UMaterialInstanceDynamic>(Shields[I]->GetMaterial(0))){S->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.45f,.85f,1.f));S->SetScalarParameterValue(TEXT("Fill"),.035f);S->SetScalarParameterValue(TEXT("Power"),FMath::Min(1.f,D.Left*.5f)*FMath::Lerp(.85f,.38f,float(Rise<double>(6.,9.,L.Hour())*Rise<double>(-19.,-17.,-L.Hour()))));}
        I++;
    }});
    for(;I<Shields.Num();I++)Shields[I]->SetVisibility(false);
}
void AVale::Puff(const FVector& P,const FVector& V,FLinearColor C,float Life,float Size,float Grow,float Fall,uint8 Shape,bool Veil,float Drag)
{
    if(Motes.Num()>=2600)return;
    FLandMote M;M.P=P+FVector(Shift,0);M.V=V;M.C=C;M.Life=Life;M.Size=Size;M.Grow=Grow;M.Fall=Fall;M.Shape=Shape;M.Veil=Veil;M.Drag=Drag;
    Motes.Add(M);
}
void AVale::ShowAir(float Dt)
{
    const auto& R=FRules::Shared();
    auto& Spark=Batch[TEXT("Spark")];auto& Veil=Batch[TEXT("Veil")];
    Spark.Begin();Veil.Begin();
    const FVector From=Back(Camera->GetActorLocation());
    FVector Eye=From;
    const FVale* Town=&Land;
    auto Rnd=[&](double S){return FVector(Dice.FRandRange(-1.,1.),Dice.FRandRange(-1.,1.),Dice.FRandRange(-1.,1.))*S;};
    auto Each=[&](double PerSecond){double N=PerSecond*Dt;int K=int(N);return K+(Dice.FRand()<N-K?1:0);};
    auto Card=[&](FLandBatch& B,const FVector& P,double Size,FLinearColor C,float A,int Shape){
        const FVector To=Dir((Eye-P).GetSafeNormal());
        B.Push(FTransform(FRotationMatrix::MakeFromXZ(To,FVector::UpVector).ToQuat(),Out(P),FVector(1,Size,Size)),C,A,float(Shape));
    };
    auto Beam=[&](const FVector& A,const FVector& B,double Wide,FLinearColor C,float Op){
        const FVector M=(A+B)*.5,Z=Dir((B-A).GetSafeNormal()),To=Dir((Eye-M).GetSafeNormal());
        Spark.Push(FTransform(FRotationMatrix::MakeFromZX(Z,To).ToQuat(),Out(M),FVector(1,Wide,(B-A).Size()*1.12)),C,Op,1);
    };
    auto Ring=[&](const FVector& P,double Size,FLinearColor C,float A){
        const FVector N=Dir(Town->Ground.Normal(P.X,P.Y));
        Spark.Push(FTransform(FRotationMatrix::MakeFromX(N).ToQuat(),Out(P+FVector(0,0,.35)),FVector(1,Size,Size)),C,A,2);
    };
    EachTown([&](FVale& L,int){
    Town=&L;Eye=From-FVector(Shift,0);
    // The town's god: its colour on the ground about the hearth, and in what rises there.
    if(const auto* God=L.Folk().Gods.Find(L.V().God)){
        Ring(L.Ground.At(0,0),21,God->Colour*1.5f,.34f);
        for(int K=Each(L.Ours()?3:7);K>0;K--){const double A=Dice.FRand()*2*PI,Q=Dice.FRandRange(3.,9.);Puff(L.Ground.At(FMath::Cos(A)*Q,FMath::Sin(A)*Q,.4),FVector(0,0,Dice.FRandRange(.9,2.2)),God->Colour*2.f,3.f,.24f,0,-.2f,0,false,.1f);}
    }
    // One known for speaking well of us carries a light; one who speaks against us, a dark ember.
    for(int I=0;I<L.People.Num()&&I<L.Voice.Num();I++)if(L.Voice[I]&&L.People[I].Id){
        const bool Good=L.Voice[I]>0;
        Card(Spark,L.People[I].P+FVector(0,0,1.1),Good?4.2:3.4,Good?FLinearColor(2.2f,1.6f,.6f):FLinearColor(1.6f,.10f,.16f),.55f,0);
        for(int K=Each(3);K>0;K--)Puff(L.People[I].P+FVector(0,0,1.7)+Rnd(.35),FVector(0,0,1.1),Good?FLinearColor(3.f,2.2f,.8f):FLinearColor(2.2f,.10f,.2f),1.2f,.2f,0,-.2f,0,false,.1f);
    }
    // Each flash bursts once.
    for(auto& F:L.Flashes){
        if(!F.Shown){
            F.Shown=true;
            switch(F.Kind){
            case EFlash::Puff:for(int K=0;K<9;K++)Puff(F.P+Rnd(.5*F.Size),Rnd(2.2*F.Size)+FVector(0,0,1.5*F.Size),Mix(F.Tint,FLinearColor(.95f,.92f,.86f),.35f),Dice.FRandRange(.6f,1.3f),.9f*F.Size,1.6f*F.Size,-.3f,0,true,2.2f);break;
            case EFlash::Leaves:for(int K=0;K<12;K++)Puff(F.P+Rnd(1),Rnd(2.5)+FVector(0,0,2),FLinearColor(.35f,.55f,.14f),1.3f,.22f,0,4,0,true,1.5f);break;
            case EFlash::Splash:for(int K=0;K<30;K++)Puff(F.P+Rnd(.6),Rnd(3.)+FVector(0,0,Dice.FRandRange(4.,10.)),FLinearColor(.85f,.95f,1.f),1.1f,.5f,.3f,14,0,true,.3f);break;
            case EFlash::Spark:for(int K=0;K<30;K++)Puff(F.P,Rnd(12),F.Tint*3,.6f,.35f,0,4,0,false,2);break;
            case EFlash::Heal:for(int K=0;K<90;K++){const double A=Dice.FRand()*2*PI,Q=FMath::Sqrt(Dice.FRand())*F.Size;Puff(F.P+FVector(FMath::Cos(A)*Q,FMath::Sin(A)*Q,.3),FVector(0,0,Dice.FRandRange(1.5,4.5)),F.Tint*2.2f,Dice.FRandRange(.9f,1.8f),.4f,0,-.6f,0,false,.4f);}break;
            case EFlash::Gold:for(int K=0;K<110;K++){const double A=Dice.FRand()*2*PI,Q=Dice.FRand()*F.Size;Puff(F.P+FVector(FMath::Cos(A)*Q,FMath::Sin(A)*Q,Dice.FRandRange(3.,9.)),FVector(0,0,-2)+Rnd(.8),FLinearColor(3.f,1.9f,.5f),1.6f,.32f,0,1.5f,0,false,.4f);}break;
            case EFlash::Called:for(int K=0;K<36;K++){const double A=K*2*PI/36;Puff(F.P,FVector(FMath::Cos(A)*4,FMath::Sin(A)*4,2.5),F.Tint*2.6f,.95f,.42f,0,2.f,0,false,2.6f);}break;
            case EFlash::Raised:for(int K=0;K<80;K++){const double A=Dice.FRand()*2*PI;Puff(F.P+FVector(FMath::Cos(A),FMath::Sin(A),.1)*F.Size,FVector(FMath::Cos(A)*2.4,FMath::Sin(A)*2.4,Dice.FRandRange(1.,6.)),K&1?FLinearColor(2.8f,1.9f,.8f):FLinearColor(.9f,.8f,.62f),1.4f,K&1?.36f:1.6f,K&1?0:1.8f,K&1?1.f:-.2f,0,!(K&1),1.5f);}break;
            case EFlash::Heart:for(int K=0;K<14;K++)Puff(F.P+Rnd(.4),FVector(0,0,Dice.FRandRange(1.2,3.)),F.Tint*1.5f,2.2f,.4f,0,-.4f,0,false,.2f);break;
            case EFlash::Crater:
                for(int K=0;K<int(34*F.Size);K++){const FVector V0=Rnd(1).GetSafeNormal()*Dice.FRandRange(3.,9.)*FMath::Sqrt(F.Size);Puff(F.P+Rnd(F.Size*.15),FVector(V0.X,V0.Y,FMath::Abs(V0.Z)*1.5),K%3?FLinearColor(5.f,1.5f,.32f):FLinearColor(.24f,.20f,.18f),Dice.FRandRange(.5f,1.6f),K%3?.7f:2.2f,K%3?-.2f:2.6f,K%3?6.f:-1.f,0,K%3==0,1.6f);}
                break;
            default:break;
            }
        }
        if(F.Kind==EFlash::Bolt){
            // A jagged stroke, redrawn while it lasts.
            FRandomStream J(int32(F.Age*24)+7);
            FVector A=F.P+FVector(J.FRandRange(-9.,9.),J.FRandRange(-9.,9.),70);
            const float Op=FMath::Max(0.f,1-F.Age*2.1f);
            for(int K=0;K<11;K++){const double T=(K+1)/11.;FVector B=FMath::Lerp(A,F.P,1./(11-K));if(K<10)B+=FVector(J.FRandRange(-2.6,2.6),J.FRandRange(-2.6,2.6),0);Beam(A,B,1.5,F.Tint*14,Op);Beam(A,B,6,F.Tint*2.4f,Op*.5f);A=B;(void)T;}
            Card(Spark,F.P+FVector(0,0,1.5),16*(1-F.Age),F.Tint*5,Op,0);
        }else if(F.Kind==EFlash::Heal||F.Kind==EFlash::Raised||F.Kind==EFlash::Called||F.Kind==EFlash::Gold||F.Kind==EFlash::Crater){
            const float T=F.Age/(F.Kind==EFlash::Crater?.6f:1.2f);
            if(T<1)Ring(F.P,F.Size*2.6*FMath::Sqrt(T),F.Tint*3,(1-T)*(1-T));
            if(F.Kind==EFlash::Crater&&F.Age<.4f)Card(Spark,F.P+FVector(0,0,1.5),F.Size*3.4,FLinearColor(6,2.6f,.8f),1-F.Age*2.5f,0);
        }
    }
    // Hearth, chimneys, fires.
    auto Flame=[&](const FVector& P,double S,int N){for(int K=0;K<N;K++)Puff(P+Rnd(.45*S),FVector(0,0,Dice.FRandRange(1.8,3.6)*S)+Rnd(.35*S),Mix(FLinearColor(5.2f,1.7f,.32f),FLinearColor(4.f,.7f,.10f),Dice.FRand()),Dice.FRandRange(.35f,.75f),1.25f*float(S),-1.0f*float(S),-1,0,false,.6f);};
    const FVector Fire=L.Ground.At(0,0,.5);
    Flame(Fire,.85,Each(30));
    for(int K=Each(1.6);K>0;K--)Puff(Fire+FVector(0,0,2),FVector(.5,.25,1.7),FLinearColor(.52f,.50f,.50f)*.8f,5,1,1.0f,0,0,true,.05f);
    for(const auto& F:L.Fires){
        const double S=F.Kind==EThing::Tree?1.9:F.Kind==EThing::None?2.6:.9;
        Flame(F.P+FVector(0,0,F.Kind==EThing::Tree?1.6:.3),S,Each(26));
        // A burning tree is alight all over its crown, outside the leaves where it can be seen.
        if(F.Kind==EThing::Tree&&L.Trees.IsValidIndex(F.Index))for(int K=Each(80);K>0;K--){
            const double A=Dice.FRand()*2*PI,Q=L.Trees[F.Index].Size,H=Dice.FRandRange(1.8,5.0)*Q;
            Flame(F.P+FVector(FMath::Cos(A)*2.1*Q,FMath::Sin(A)*2.1*Q,H),1.15*Q,1);
        }
        for(int K=Each(3);K>0;K--)Puff(F.P+FVector(0,0,3*S),FVector(.7,.3,3.2),FLinearColor(.10f,.09f,.09f),3.6f,1.6f,1.8f,0,0,true,.1f);
        for(int K=Each(3);K>0;K--)Puff(F.P+FVector(0,0,2),FVector(0,0,5)+Rnd(2),FLinearColor(6,2.2f,.4f),1.5f,.14f,0,-.5f,0,false,.2f);
    }
    if(L.Night())for(int I=0;I<L.Huts.Num();I++)if(L.Huts[I].Grown>.9f&&I%3==0)for(int K=Each(.8);K>0;K--)Puff(L.Ground.At(L.Huts[I].At.X,L.Huts[I].At.Y,4),FVector(.35,.2,.9),FLinearColor(.5f,.5f,.55f)*.6f,4,.5f,.7f,0,0,true,.05f);
    // Rain.
    const int RainRow=FMath::Max(0,R.Miracle(TEXT("rain")));
    for(const auto& C:L.Rains)for(int K=Each(260);K>0;K--){const double A=Dice.FRand()*2*PI,Q=FMath::Sqrt(Dice.FRand())*R.Miracles[RainRow].RadiusM;const FVector P=L.Ground.At(C.At.X+FMath::Cos(A)*Q,C.At.Y+FMath::Sin(A)*Q,23);Puff(P,FVector(.6,.3,-34),FLinearColor(.55f,.78f,1.f)*.75f,float((P.Z-FMath::Max(0.,L.Ground.Height(P.X,P.Y)))/34),.9f,0,0,1,false,0);}
    // The miracle in the hand, those in flight, and what is poured.
    const auto& H=L.Hand;
    if(&L!=&Land.Grasp()){}
    else if(H.Tool==ETool::Miracle){
        const auto& M=R.Miracles[H.Row];
        const FVector P=H.P-FVector(0,0,1.0);
        Card(Spark,P,2.6+.25*FMath::Sin(L.Seconds*6),M.Colour*2.4f,.9f,0);Card(Spark,P,1.1,FLinearColor(3,3,3),.8f,0);
        for(int K=Each(26);K>0;K--){const FVector D=Rnd(1).GetSafeNormal()*1.9;Puff(P+D,-D*1.6+H.V*.4,M.Colour*2.2f,.6f,.26f,0,0,0,false,0);}
        Ring(H.Point,M.RadiusM*2.1,M.Colour*1.7f,L.Prayer()>=M.Cost?.55f:.12f);
    }else if(H.Tool==ETool::Road)Ring(H.Point,R.RoadWidthM*1.6,FLinearColor(1.6f,1.1f,.5f),.8f);
    else if(H.Tool==ETool::Place)Ring(H.Point,L.Folk().Works.Rows[H.Row].RadiusM*2.2,H.Fits?FLinearColor(.4f,1.6f,.7f):FLinearColor(2,.3f,.15f),.7f);
    else if(H.Holds==EThing::Person&&H.Calls&&L.Folk().Works.Disciplines.IsValidIndex(H.Calls-1))Ring(H.Point,3.6+.3*FMath::Sin(L.Seconds*5),L.Folk().Works.Disciplines[H.Calls-1].Colour*2.4f,.95f);
    else if(H.Site>=0&&H.Holds!=EThing::None)Ring({L.V().Works[H.Site].X,L.V().Works[H.Site].Y,L.Ground.Height(L.V().Works[H.Site].X,L.V().Works[H.Site].Y)},L.Folk().Works.Rows[L.V().Works[H.Site].Kind].RadiusM*2.4,FLinearColor(1.8f,1.2f,.45f),.6f);
    else Ring(H.Point,2.0,FLinearColor(1.f,.8f,.45f)*.8f,.35f);
    if(&L==&Land.Grasp()&&H.Pouring&&H.Tool==ETool::Hand&&H.Site>=0)for(int K=Each(70);K>0;K--){
        const auto& W=L.V().Works[H.Site];
        const double Q=L.Folk().Works.Rows[W.Kind].RadiusM*.7,A=Dice.FRand()*2*PI;
        const FVector To=L.Ground.At(W.X+FMath::Cos(A)*Q*Dice.FRand(),W.Y+FMath::Sin(A)*Q*Dice.FRand(),Dice.FRand()*4),V0=(To-H.P)/.55;
        Puff(H.P-FVector(0,0,1),V0+FVector(0,0,2.2),K%3?FLinearColor(2.8f,1.6f,.5f):H.What==Wood()?FLinearColor(1.f,.6f,.25f):FLinearColor(.9f,.9f,.85f),.55f,K%3?.28f:.55f,0,8,0,false,0);
    }
    for(const auto& B:L.Bodies){
        if(B.Kind==EThing::Orb){const auto& M=R.Miracles[B.Id];Card(Spark,B.P,3.6,M.Colour*3,1,0);Card(Spark,B.P,1.4,FLinearColor(4,4,4),1,0);for(int K=Each(70);K>0;K--)Puff(B.P+Rnd(.4),Rnd(1.2),M.Colour*2.4f,.8f,.6f,-.5f,0,0,false,.5f);}
        else if(B.Kind==EThing::Meteor){Card(Spark,B.P,15,FLinearColor(5,1.9f,.5f),1,0);for(int K=Each(240);K>0;K--){const FVector P=B.P-B.V*Dice.FRand()*.03+Rnd(1.6);Puff(P,Rnd(2)-B.V*.04,K%3?FLinearColor(5,1.5f,.3f):FLinearColor(.2f,.17f,.16f),K%3?.7f:2.2f,K%3?2.4f:2.2f,K%3?-2.4f:2.4f,-.5f,0,K%3==0,.4f);}}
        else if(B.V.Size()>12)for(int K=Each(24);K>0;K--)Puff(B.P+Rnd(.3),Rnd(.4),FLinearColor(1.f,.85f,.6f)*.7f,.5f,.5f,-.4f,0,0,false,.4f);
    }
    // Prayer rises from those at worship and is drawn to the hand.
    const auto& Rows=L.Folk().Works.Rows;
    for(const auto& W:L.V().Works)if(W.Done&&W.Stands()&&Rows[W.Kind].Effect==EWorkEffect::Altar){
        const int N=L.CountDoing(EFolkAct::Worship);
        const FVector Gem=L.Ground.At(W.X,W.Y,5);
        Card(Spark,Gem,4.6+.5*FMath::Sin(L.Seconds*1.8),FLinearColor(2.f,1.35f,.55f),.55f,0);
        for(int K=Each(4+FMath::Min(N,40)*1.2);K>0;K--){const double A=Dice.FRand()*2*PI;const FVector P=L.Ground.At(W.X+FMath::Cos(A)*6.6,W.Y+FMath::Sin(A)*6.6,1.2);Puff(P,(Gem+FVector(0,0,3)-P)/2.2,FLinearColor(2.4f,1.7f,.7f),2.2f,.24f,0,-.4f,0,false,0);}
    }
    });
    Town=&Land;Eye=From;
    // Motes and butterflies in the sun, fireflies after dark.
    for(int K=Each(Land.Night()?16:9);K>0;K--){const FVector P=Land.Ground.At(Focus.X+Dice.FRandRange(-45.,45.),Focus.Y+Dice.FRandRange(-45.,45.),Dice.FRandRange(.6,5.));if(P.Z>1.5)Puff(P,Rnd(.7),Land.Night()?FLinearColor(1.5f,2.2f,.5f):FLinearColor(1.5f,1.25f,.75f)*.6f,4,Land.Night()?.24f:.16f,0,-.02f,0,false,.1f);}
    for(int I=Motes.Num()-1;I>=0;I--){
        auto& M=Motes[I];
        M.Age+=Dt;
        if(M.Age>=M.Life){Motes.RemoveAtSwap(I,EAllowShrinking::No);continue;}
        M.V.Z-=M.Fall*Dt;M.V*=FMath::Exp(-M.Drag*Dt);M.P+=M.V*Dt;
        const float T=M.Age/M.Life,Size=FMath::Max(.02f,M.Size+M.Grow*M.Age);
        const float Op=FMath::Min(1.f,M.Age*10)*(M.Shape==1?.55f:M.Veil?.42f*(1-T):1-T*T);
        if(M.Shape==1){
            const FVector Z=Dir(M.V.GetSafeNormal()),To=Dir((Eye-M.P).GetSafeNormal());
            Spark.Push(FTransform(FRotationMatrix::MakeFromZX(Z,To).ToQuat(),U(M.P),FVector(1,.10,M.Size*1.9)),M.C,Op,1);
        }else Card(M.Veil?Veil:Spark,M.P,Size,M.C,Op,0);
    }
    Spark.Flush();Veil.Flush();
}
