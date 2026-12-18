#include "Hearth.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

AHearthMode::AHearthMode()
{
    DefaultPawnClass=nullptr;
    HUDClass=AHearthHUD::StaticClass();
}
AFirstLight::AFirstLight()
{
    RootComponent=CreateDefaultSubobject<USceneComponent>("Origin");
    PrimaryActorTick.bCanEverTick=true;
    Names={TEXT("Nim"),TEXT("Ori"),TEXT("Fenn"),TEXT("Moss"),TEXT("Lio"),TEXT("Vale"),TEXT("Kip"),TEXT("Rue"),TEXT("Pip"),TEXT("Ash")};
    Health={48,87,100,65,100,70,100,60,100,100};
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> A(TEXT("/Game/Hearth/M_Meadow.M_Meadow"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> B(TEXT("/Game/Hearth/M_Dawn.M_Dawn"));
    Meadow=A.Object; Dawn=B.Object;
}
void AFirstLight::OnConstruction(const FTransform& T)
{
    Super::OnConstruction(T);
    if (!IsRunningCookCommandlet()) BuildIsland();
}
void AFirstLight::BuildIsland()
{
    // Each block has a 16-byte key, pivot in cm, material slot and triangle-list size.
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes,*(FPaths::ProjectContentDir()/TEXT("Seed/Grove.bin"))))
    {
        UE_LOG(LogTemp,Error,TEXT("Missing island mesh archive"));return;
    }
    Parts.Reset();
    int32 Pos=0;
    auto Read=[&](void* Dest,int32 N){ FMemory::Memcpy(Dest,Bytes.GetData()+Pos,N); Pos+=N; };
    while(Pos+36<=Bytes.Num())
    {
        ANSICHAR Key[17]={};Read(Key,16);
        FString Name=FString(ANSI_TO_TCHAR(Key)).TrimEnd();
        FVector3f Offset; Read(&Offset,12);
        int32 Slot,N; Read(&Slot,4);Read(&N,4);
        if(N<3||N%3||N>(Bytes.Num()-Pos)/16||Slot<0||Slot>1){UE_LOG(LogTemp,Error,TEXT("Invalid mesh %s"),*Name);return;}
        UProceduralMeshComponent* Part=Parts.FindRef(Name);
        if (!Part)
        {
            Part=NewObject<UProceduralMeshComponent>(this,MakeUniqueObjectName(this,UProceduralMeshComponent::StaticClass(),FName(*Name)));
            Part->CreationMethod=EComponentCreationMethod::UserConstructionScript;
            Part->SetupAttachment(RootComponent);
            Part->SetRelativeLocation(FVector(Offset));
            Part->SetCanEverAffectNavigation(false);
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->RegisterComponent();
            Parts.Add(Name,Part);
        }
        TArray<FVector> V,Normals;
        TArray<int32> Tris; TArray<FColor> Colors;
        V.Reserve(N);Normals.Reserve(N);Tris.Reserve(N);Colors.Reserve(N);
        for(int32 I=0;I<N;I++)
        {
            FVector3f P; uint8 C[4]; Read(&P,12); Read(C,4);
            V.Add(FVector(P)); Tris.Add(I);Colors.Emplace(C[0],C[1],C[2],C[3]);
            if(I%3==2)
            {
                FVector Face=FVector::CrossProduct(V[I]-V[I-2],V[I-1]-V[I-2]).GetSafeNormal();
                Normals.Add(Face);Normals.Add(Face);Normals.Add(Face);
            }
        }
        bool Ground=Name==TEXT("Terrain");
        bool Solid=Ground||Name.StartsWith(TEXT("Home"))||Name==TEXT("Mill")||Name==TEXT("Guild");
        Part->SetMaterial(Slot,Slot?Dawn:Meadow);
        Part->CreateMeshSection(Slot,V,Tris,Normals,{},Colors,{},Solid);
        if(Solid){
            Part->SetCollisionResponseToAllChannels(ECR_Ignore);
            Part->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
            if(Ground) Part->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
            Part->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        }
        if(Name==TEXT("Guild")||Name.StartsWith(TEXT("Hat")))Part->SetVisibility(false);
        if(Name==TEXT("Guild"))Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
}
void AFirstLight::BeginPlay()
{
    Super::BeginPlay();
    if(!Parts.Contains(TEXT("Terrain"))||!IsValid(Parts.FindRef(TEXT("Terrain")))) BuildIsland();
    if(!Parts.Contains(TEXT("Body17"))||Names.Num()!=10||Health.Num()!=10){
        UE_LOG(LogTemp,Error,TEXT("Hearthmere requires ten person identities and eight stones"));SetActorTickEnabled(false);return;
    }
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC)return;
    // Imported artwork uses sRGB. Unreal vertex colors are linear UNorm.
    for(auto& Entry:Parts){
        auto* Mesh=Entry.Value.Get();
        for(int Section=0;Section<Mesh->GetNumSections();Section++){
            if(auto* Buffer=Mesh->GetProcMeshSection(Section))
                for(auto& Vertex:Buffer->ProcVertexBuffer){
                    Vertex.Color=FLinearColor::FromSRGBColor(Vertex.Color).ToFColor(false);
                    if(Entry.Key==TEXT("Sea")){
                        // Stretch only the deep water past the widest orbit and pan.
                        auto Extend=[](double X){return X+FMath::Sign(X)*FMath::Max(0.,FMath::Abs(X)-3200.)*48.;};
                        Vertex.Position.X=Extend(Vertex.Position.X);
                        Vertex.Position.Y=Extend(Vertex.Position.Y);
                    }
                }
        }
        Mesh->MarkRenderStateDirty();
    }
    Eye=GetWorld()->SpawnActor<ACameraActor>();
    auto* Camera=Eye->GetCameraComponent();
    Camera->bConstrainAspectRatio=false;
    Camera->SetFieldOfView(43);
    auto& Post=Camera->PostProcessSettings;
    Post.bOverride_AutoExposureBias=true;Post.AutoExposureBias=.15f;
    Post.bOverride_BloomIntensity=true; Post.BloomIntensity=.66f;
    Post.bOverride_VignetteIntensity=true;Post.VignetteIntensity=.32f;
    Post.bOverride_ColorSaturation=true;Post.ColorSaturation=FVector4(1,1,1,1.08);
    Sun=Cast<ADirectionalLight>(UGameplayStatics::GetActorOfClass(this,ADirectionalLight::StaticClass()));
    if(!Sun)Sun=GetWorld()->SpawnActor<ADirectionalLight>();
    Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
    PC->bAutoManageActiveCameraTarget=false;
    PC->SetViewTarget(Eye);
    PC->bShowMouseCursor=true;
    PC->CurrentMouseCursor=EMouseCursor::None;
    PC->DefaultMouseCursor=EMouseCursor::None;
    FInputModeGameAndUI InputMode;
    InputMode.SetHideCursorDuringCapture(false);InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    PC->SetInputMode(InputMode);
    ResetWorld();Display(0);
    UE_LOG(LogTemp,Display,TEXT("First Light ready. Mesh groups %d, inhabitants %d, items %d"),Parts.Num(),Names.Num(),State.People.Num()-Names.Num());
}
void AFirstLight::ResetWorld()
{
    State=FValley();Past.Reset();Recalled.Reset();Homes.Reset();
    for(int32 I=0;I<6;I++) Homes.Add(Parts[FString::Printf(TEXT("Home%d"),I)]->GetComponentLocation());
    Site=Parts[TEXT("Site")]->GetComponentLocation();
    for(int32 I=0;I<18;I++){
        FHearthBody B;
        B.P=Parts[FString::Printf(TEXT("Body%d"),I)]->GetRelativeLocation();
        if(Human(I))B.Health=Health[I];
        B.Calling=I==0?ECalling::Builder:I==1?ECalling::Teacher:ECalling::Wanderer;
        State.People.Add(B);
    }
    SavedGrip=State.People;
}
void AFirstLight::Display(float Dt)
{
    if(!Eye||!Sun)return;
    FRotator View(-Pitch,Azimuth,0);
    int32 W,H; GetWorld()->GetFirstPlayerController()->GetViewportSize(W,H);
    double Fit=FMath::Max(1.,W/FMath::Max(1.,H*1.68));
    Eye->SetActorLocationAndRotation(Focus+FVector(0,0,55)-View.Vector()*Distance*Fit,View);
    float Day=FMath::Clamp(.18f+1.6f*FMath::Sin((State.Hour-6)*PI/12),0.f,1.f);
    Sun->SetActorRotation(FRotator(-15-40*Day,State.Hour*12-80,0));
    Sun->GetLightComponent()->SetIntensity(.08f+Day*4.1f);
    Sun->GetLightComponent()->SetLightColor(FLinearColor(.52f+.48f*Day,.6f+.28f*Day,1-.27f*Day));
    Parts[TEXT("Sails")]->SetRelativeRotation(FRotator(0,0,38*State.Mill));
    auto* Hall=Parts[TEXT("Guild")].Get();
    Hall->SetVisibility(Built());
    auto Collision=Built()?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision;
    if(Hall->GetCollisionEnabled()!=Collision)Hall->SetCollisionEnabled(Collision);
    Parts[TEXT("Site")]->SetVisibility(!Built());Parts[TEXT("Gem")]->SetVisibility(!Built());
    Parts[TEXT("Gem")]->SetRelativeRotation(FRotator(0,State.Frame*1.7,0));
    Hand=State.Throws*.12>FMath::Max(State.Stones*.17,State.Mercy)?3:State.Mercy>State.Stones*.17?2:State.Stones?1:0;
    for(int32 I=0;I<6;I++)Parts[FString::Printf(TEXT("Flag%d"),I)]->SetRelativeScale3D(FVector(1,1+.17*Hand,1));
    for(int32 I=0;I<State.People.Num();I++){
        auto& B=State.People[I];auto* Part=Parts[FString::Printf(TEXT("Body%d"),I)].Get();
        FVector Pos=B.P+FVector(0,0,Human(I)?FMath::Abs(FMath::Sin(B.Walk*11))*7:0);
        FRotator Rot(B.Flying?B.Age*222:0,B.Facing,0);
        Part->SetVisibility(!B.Spent);
        Part->SetWorldLocationAndRotation(Pos,Rot);
        if(Human(I)){
            auto* Hat=Parts[FString::Printf(TEXT("Hat%d"),I)].Get();
            Hat->SetVisibility(B.Calling==ECalling::Teacher||B.Calling==ECalling::Mage);
            Hat->SetWorldLocationAndRotation(Pos,Rot);
        }
    }
    Burst=FMath::Max(0.f,Burst-Dt);
}
