#pragma once
#include "CoreMinimal.h"

class UStaticMesh;
class UMaterialInterface;

// The land's shapes, made in code: smooth ones as blended blobs, built ones from plain solids. Metres; a door faces +X.
namespace Vale
{
// Smooth step that also runs downward (A above B); FMath::SmoothStep does not.
template<typename T> T Rise(T A,T B,T X){const T F=FMath::Clamp((X-A)/(B-A),T(0),T(1));return F*F*(3-2*F);}
struct FDab {FVector3f A,B;float Ra=1,Rb=1;FLinearColor C=FLinearColor::White;float K=.12f;}; // a capsule with two radii
struct FShape
{
    TArray<FVector3f> P,N;TArray<FVector2f> UV;TArray<FLinearColor> C;TArray<int> T;
    int Point(FVector3f At,FVector3f Normal,FLinearColor Colour,FVector2f Uv={0,0}){Colour.A=Colour.A>.01f?1:0;P.Add(At);N.Add(Normal);C.Add(Colour);UV.Add(Uv);return P.Num()-1;}
    void Tri(int A,int B,int D);        // turned to face its normals
    void Quad(FVector3f A,FVector3f B,FVector3f D,FVector3f E,FLinearColor Colour,FVector3f Out);
    void Box(FVector3f At,FVector3f Half,FLinearColor Colour,float YawDeg=0,float PitchDeg=0);
    void Gable(FVector3f At,FVector3f Half,float Rise,FLinearColor Roof,FLinearColor Wall,float YawDeg=0); // ridge along local X
    void Lathe(FVector3f At,TArrayView<const FVector2f> Profile,int Sides,FLinearColor Colour,bool Smooth=true); // profile: radius, height
    void Blob(TArrayView<const FDab> Dabs,float Cell,TFunctionRef<FLinearColor(FVector3f,FVector3f,FLinearColor)> Paint);
    void Blob(TArrayView<const FDab> Dabs,float Cell){Blob(Dabs,Cell,[](FVector3f,FVector3f,FLinearColor C){return C;});}
    void Bend(float Height);            // sway grows with height
    void Move(FVector3f By,float YawDeg=0,float Scale=1);
    void Add(const FShape& Other);
    UStaticMesh* Upload(UMaterialInterface* Material) const; // in centimetres
};
namespace Art
{
FShape Ball();FShape Card();FShape Tuft(int Look);FShape Tree(int Look,FLinearColor Leaf);FShape Rock(int Look);FShape Hut();FShape Work(const FString& Id,double Radius);
FShape Scaffold(double Radius,double Height);FShape Log();FShape Stone();FShape Fruit();FShape Sheaf();FShape Cloud(int Look);FShape Dome();FShape Hearth();
FShape Hand(float Grip);                 // 0 open .. 1 closed, fingers along +X, palm down
double WorkHeight(const FString& Id);
}
}
