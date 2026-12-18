#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "Hearth.generated.h"

class UProceduralMeshComponent;
class ACameraActor;
class ADirectionalLight;

UCLASS()
class AHearthMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AHearthMode();
};

enum class ECalling : uint8 { Wanderer, Builder, Teacher, Student, Mage };
struct FHearthBody
{
    FVector P{}, V{};
    float Age=0, Health=100, Lesson=0, Walk=0, Facing=0;
    ECalling Calling=ECalling::Wanderer;
    int32 Destination=0, Cargo=-1, Sequence=0;
    bool Flying=false, Spent=false;
};
struct FGrace
{
    FVector From{},To{};
    float Progress=0;
};
struct FValley
{
    TArray<FHearthBody> People;
    TArray<FGrace> Orbs;
    FVector Pocket{};
    int32 Frame=0, Order=0, Volley=0, Stones=0, Throws=0;
    float Mana=76, Hour=9, Rate=1, Mill=0, Mercy=0;
};

UCLASS()
class AFirstLight : public AActor
{
    GENERATED_BODY()
public:
    AFirstLight();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY(EditAnywhere,Category="Cosmos",meta=(ClampMin="0.01")) float PlanetMassEarths=1;
    UPROPERTY(EditAnywhere,Category="Cosmos",meta=(ClampMin="0.1")) float PlanetRadiusEarths=1;
    UPROPERTY(EditAnywhere,Category="Cosmos",meta=(ClampMin="1")) float DaySeconds=240;
    UPROPERTY(EditAnywhere,Category="Miracles",meta=(ClampMin="0.05",ClampMax="1")) float StillRate=.16f;
    UPROPERTY(EditAnywhere,Category="Miracles",meta=(ClampMin="1",ClampMax="6")) float HasteRate=4;
    UPROPERTY(EditAnywhere,Category="Miracles",meta=(ClampMin="50")) float PocketRadius=340;
    UPROPERTY(EditAnywhere,Category="Miracles") float ThrowSpeed=1200;
    UPROPERTY(EditAnywhere,Category="Miracles") float MendRadius=280;
    UPROPERTY(EditAnywhere,Category="Miracles") float HealPerSecond=34;
    UPROPERTY(EditAnywhere,Category="Miracles") float ChannelCost=9;
    UPROPERTY(EditAnywhere,Category="Miracles") float OrbCost=12;
    UPROPERTY(EditAnywhere,Category="Miracles") float OrbHealing=65;
    UPROPERTY(EditAnywhere,Category="Miracles") float PocketCost=8;
    UPROPERTY(EditAnywhere,Category="Village") float WalkSpeed=78;
    UPROPERTY(EditAnywhere,Category="Village") float CarrySpeed=32;
    UPROPERTY(EditAnywhere,Category="Village") float TeachingSeconds=4;
    UPROPERTY(EditAnywhere,Category="Village",meta=(ClampMin="1",ClampMax="8")) int32 StonesNeeded=4;
    UPROPERTY(EditAnywhere,Category="Village") TArray<FString> Names;
    UPROPERTY(EditAnywhere,Category="Village") TArray<float> Health;
    UPROPERTY(EditAnywhere,Category="Village") float FaithPerSecond=.09f;
    UPROPERTY(EditAnywhere,Category="Village") float MageFaithPerSecond=.45f;
    UPROPERTY(EditAnywhere,Category="Island") TObjectPtr<UMaterialInterface> Meadow;
    UPROPERTY(EditAnywhere,Category="Island") TObjectPtr<UMaterialInterface> Dawn;
    UPROPERTY(VisibleAnywhere,Category="Island") TMap<FString,TObjectPtr<UProceduralMeshComponent>> Parts;
    UPROPERTY() TObjectPtr<ACameraActor> Eye;
    UPROPERTY() TObjectPtr<ADirectionalLight> Sun;
    FValley State;
    TArray<FValley> Past;
    TArray<FHearthBody> SavedGrip;
    TArray<int32> Recalled;
    TArray<FVector> Homes;
    FVector Site{}, Pointer{}, Anchor{}, Pull{}, Flick{}, Focus{};
    FVector2D Mouse{};
    int32 Tool=0, Grip=-1, Hover=-1, RecallFrame=0, Hand=0;
    bool Pause=false, Slow=false, Back=false, Active=false, Lob=false, Book=false, Dial=false, RewindButton=false;
    float Azimuth=-10, Pitch=42, Distance=4850, Debt=0, Charge=0, Burst=0;
    FVector Pulse{};
    bool Built() const { return State.Stones>=StonesNeeded; }
    bool Human(int32 I) const {return I<Names.Num();}
    float Radius(int32 I) const {return Human(I)?37:48;}
    float ScaleAt(FVector P) const;
    FVector Floor(FVector P,float Lift=0) const;
    FVector Sling() const;
    bool Advance(FHearthBody& B,float RadiusCm,float Dt) const;
    void BuildIsland();
    void Controls(float Dt);
    void ResetWorld();
    void Resolve(int32 Id);
    void MoveLife(int32 Id,float Dt);
    void Heal(FVector P,float Amount);
    void Step();
    void Display(float Dt);
    void Cancel();
    void Press();
    void Release(bool Queue);
};

UCLASS()
class AHearthHUD : public AHUD
{
    GENERATED_BODY()
public:
    UCanvas* SheetCanvas() const {return Canvas.Get();}
    UPROPERTY() TObjectPtr<AFirstLight> Island;
    UPROPERTY() TObjectPtr<class AGenesis> Planet;
    UPROPERTY() TArray<TObjectPtr<UTexture2D>> Icons;
    virtual void BeginPlay() override;
    virtual void DrawHUD() override;
};
