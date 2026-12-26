#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Vale.h"
#include "ValeView.generated.h"

namespace Illumination{struct FSheet;}
class ACameraActor;
class AGenesis;
class AHearthHUD;
class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
class USceneCaptureComponent2D;
class USkyLightComponent;
class UTextureRenderTarget2D;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

// One kind of thing drawn many times. Refilled each frame it changes; unused places shrink to nothing.
USTRUCT()
struct FLandBatch
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> C;
    TArray<FTransform> X;
    TArray<float> Data;
    uint32 Mark=0;
    void Begin(){X.Reset();Data.Reset();}
    void Push(const FTransform& At,FLinearColor Tint=FLinearColor::White,float Lit=0,float Shape=0){X.Add(At);Data.Append({Tint.R,Tint.G,Tint.B,Lit,Shape});}
    void Flush();
};
struct FLandMote {FVector P,V;FLinearColor C;float Age=0,Life=1,Size=1,Grow=0,Fall=0,Drag=0;uint8 Shape=0;bool Veil=false;};

// The land one can put a hand into: draws an FVale, holds its camera and light, and turns the mouse into the hand's words.
UCLASS()
class AVale : public AActor
{
    GENERATED_BODY()
public:
    AVale();
    static AVale* Enter(AGenesis& World,int Village); // null when there is no such village or its rules failed
    void Leave();
    void Play(APlayerController& PC,float Dt);        // a frame of the game
    void Frame(float Dt,const Vale::FHandInput& In);  // the same without a mouse (films)
    void Draw(AHearthHUD& Hud,int W,int H);
    Vale::FVale Land;
    TWeakObjectPtr<AGenesis> World;
    // The camera over the land: what it looks at, from how far, which way.
    FVector2D Focus=FVector2D(0,2),Drift=FVector2D::ZeroVector;
    double Distance=88,Yaw=90,Pitch=36,Near=88; // Yaw: the way it faces, degrees from east; Near eases to Distance
    void Look();
    const Vale::FVale& Home() const{const auto* O=Land.Across();return !Land.Ours()&&O&&O->Ours()?*O:Land;} // the town that prays to us
    Vale::FHandInput Aim(FVector2D Ground,bool Hold) const; // the hand's words for a point on the land, from this camera
    int Rate=1;bool Paused=false,Help=false;
    // The two menus: miracles open as a wheel about the hand, building as a tray from below. One at a time.
    enum class EMenu:uint8 {None,Miracles,Build};
    EMenu Menu=EMenu::None;
    FVector2D MenuAt=FVector2D(-1,-1); // the wheel's middle, in pixels
    float MenuOpen=0;
    bool Snap=false;                                  // take the portraits again
    void OpenMenu(EMenu Which,FVector2D Pixel);
    void CloseMenu(){Menu=EMenu::None;}
    // Films: a scripted take in the same words as the mouse.
    void Film(const FString& Take,double Seconds,float Dt);
    struct FReel;TSharedPtr<FReel> Reel;
private:
    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Terrain;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Sea;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Dome;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> HandMesh;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Ghost;
    UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
    UPROPERTY() TArray<TObjectPtr<UDirectionalLightComponent>> Fill; // sky and ground light, without shadows
    UPROPERTY() TObjectPtr<USkyLightComponent> Sky;
    UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Fog;
    UPROPERTY() TObjectPtr<UPointLightComponent> HandLight;
    UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> Lamps;
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> HandPose;
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> WorkMesh;
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> SiteMesh;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> WorkBody;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> WorkSite;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> WorkSkin;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Shields;
    UPROPERTY() TMap<FName,TObjectPtr<UMaterialInstanceDynamic>> Skin;
    UPROPERTY() TMap<FName,FLandBatch> Batch;
    UPROPERTY() TArray<TObjectPtr<UTexture2D>> Paint; // a town each
    UPROPERTY() TArray<TObjectPtr<UTextureRenderTarget2D>> Picture; // a portrait of each building, taken of the building itself
    UPROPERTY() TArray<TObjectPtr<AActor>> Hid;
    TWeakObjectPtr<AActor> Before;
    TArray<FLandMote> Motes;
    FRandomStream Dice;
    float PaintAge=1,Emit=0,Bright=1;
    int Shows=0;
    bool MenuClick=false;
    bool Grabbing=false,Turning=false;
    FVector2D GrabAt=FVector2D::ZeroVector,LastMouse=FVector2D::ZeroVector;
    double GrabZ=0;
    int SavedDay=-1;
    FString Label;
    // Two towns are drawn one after the other, each in its own metres; Shift is where the one being drawn stands.
    FVector2D Shift=FVector2D::ZeroVector;
    FVector Out(const FVector& P) const;
    FTransform Set(const FVector& At,double Turn=0,double Scale=1) const;
    void EachTown(TFunctionRef<void(Vale::FVale& Town,int Index)> Draw);
    bool Build();
    UMaterialInstanceDynamic* Mid(const TCHAR* Name,int Town=0); // the ground and the grass of each town wear its own paint
    FLandBatch& Add(FName Name,UStaticMesh* Mesh,UMaterialInterface* Material,bool Shadow=true);
    void BuildGround();
    FBox2D Bounds() const;                // both towns' grids
    double Hill(double X,double Y) const; // the land past its north edge
    void ScatterGrass();
    void Show(float Dt);
    void ShowLight(float Dt,double Hour);
    void TakePictures();
    void DrawTray(struct Illumination::FSheet& UI,AHearthHUD& Hud);
    void DrawWheel(struct Illumination::FSheet& UI);
    void ShowWorks();
    void ShowThings(float Dt);
    void ShowPeople();
    void ShowHand(float Dt);
    void ShowAir(float Dt);
    void Puff(const FVector& P,const FVector& V,FLinearColor C,float Life,float Size,float Grow=0,float Fall=0,uint8 Shape=0,bool Veil=false,float Drag=.8f);
};
