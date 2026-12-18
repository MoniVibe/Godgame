#pragma once
#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include <initializer_list>

class AHearthHUD;
class AGenesis;

namespace Illumination
{
inline const FLinearColor Ivory(.995f,.956f,.836f),Gold(1.f,.716f,.275f),Aqua(.224f,.94f,.806f),
    Slate(.553f,.72f,.85f),Ink(.005f,.013f,.034f,.927f),Rose(1.f,.40f,.39f);

enum class EGlyph { Sun,Moon,Orbit,Leaf,Peak,Paw,Wave,Crystal,Spark,Hand,Clock,Star,Eye,Bolt };
struct FHint
{
    FString Key,Action;
};
struct FTheme
{
    float DesignWidth=1440,DesignHeight=810,Margin=28;
    float Head=31,Body=19,Small=16,Caption=15;
    float EnterSeconds=.38f,OrbitSeconds=14.f;
    float HoverSeconds=.14f;
};
inline constexpr FTheme Theme{};
FKey CommandFor(const FString& Hint);

// Pixel coordinates from the last frame shown to the player. Blank areas
// on panels participate too, so a mouse press cannot pass through to land.
struct FTargets
{
    struct FArea {FBox2D Bounds;FKey Key;int Orbit;};
    TArray<FArea,TInlineAllocator<32>> Areas;
    FIntPoint Viewport=FIntPoint::ZeroValue;
    FKey Pressed,Hover,Previous;
    int HoverOrbit=INDEX_NONE;
    float Light=0,Trail=0;
    bool Inside=false,Captured=false,RightCaptured=false;
    void Add(FBox2D Bounds,FKey Key={},int Orbit=INDEX_NONE);
    const FArea* Find(FVector2D Pixel) const;
    FKey Hit(FVector2D Pixel) const;
    void Step(FVector2D Pixel,bool Click,bool Held,float Dt);
    bool Blocked() const{return Inside||Captured;}
    float Highlight(FKey Key) const;
};

// Positions use design units. Rectangles start at their top left.
// Text is aligned about its horizontal pivot and vertical centre.
struct FSheet
{
    AHearthHUD& Hud;
    FTargets& Targets;
    float U,W,H,Enter,Time;
    FSheet(AHearthHUD& In,const AGenesis& Scene,int WidthPx,int HeightPx);
    void Text(const FString& S,float X,float Y,float Height,FLinearColor Tint=Ivory,float Pivot=0,float MaxWidth=0) const;
    float Measure(const FString& S,float Height) const;
    void Line(float X,float Y,float X2,float Y2,FLinearColor Tint,float Thickness=1) const;
    void Rect(float X,float Y,float Width,float Height,FLinearColor Tint) const;
    void Card(float X,float Y,float Width,float Height,FLinearColor Accent=Gold) const;
    void Icon(EGlyph Glyph,float X,float Y,float Size,FLinearColor Tint=Gold) const;
    void Dock(std::initializer_list<FHint> Hints) const;
    void Bar(float X,float Y,float Width,float Progress,FLinearColor Accent=Aqua) const;
    void Key(const FString& KeyName,float X,float Y,float Width,float Height=26) const;
    float Action(float X,float Y,float Width,float Height,FKey Command,int Orbit=INDEX_NONE) const;
    void Arc(float X,float Y,float Radius,float BeginDeg,float EndDeg,FLinearColor Color,float Thickness=1) const;
    void Plate(float X,float Y,float Width,float Height,float Radius,FLinearColor Top,FLinearColor Bottom) const;
private:
    FLinearColor Fade(FLinearColor Tint) const;
};
}
