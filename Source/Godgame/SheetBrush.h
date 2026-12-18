#pragma once
#include "Hearth.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "GlobalRenderResources.h"

namespace Illumination
{
// ACanvas line primitives ignore alpha. A small textured triangle batch
// gives each motif a translucent edge, even over a bright sky.
struct FBrush
{
    FCanvasTriangleItem Batch;
    float Scale;
    FBrush(float Unit,int Reserve)
        :Batch(FVector2D::ZeroVector,FVector2D::ZeroVector,FVector2D::ZeroVector,GWhiteTexture),Scale(Unit)
    {
        Batch.BlendMode=SE_BLEND_Translucent;
        Batch.TriangleList.Reset(Reserve);
    }
    void Tri(FVector2D A,FVector2D B,FVector2D C,FLinearColor X,FLinearColor Y,FLinearColor Z)
    {
        FCanvasUVTri& T=Batch.TriangleList.AddDefaulted_GetRef();
        T.V0_Pos=A*Scale;T.V1_Pos=B*Scale;T.V2_Pos=C*Scale;
        T.V0_UV=T.V1_UV=T.V2_UV=FVector2D::ZeroVector;
        T.V0_Color=X;T.V1_Color=Y;T.V2_Color=Z;
    }
    void Ribbon(FVector2D A,FVector2D B,FVector2D C,FVector2D D,FLinearColor Inner,FLinearColor Outer)
    {
        Tri(A,B,C,Inner,Inner,Outer);Tri(C,D,A,Outer,Outer,Inner);
    }
    void Stroke(FVector2D A,FVector2D B,FLinearColor Color,float Width)
    {
        const FVector2D Direction=(B-A).GetSafeNormal();
        const FVector2D Out(Direction.Y,-Direction.X);
        const float Feather=.86f/Scale;
        const FVector2D Core=Out*FMath::Max(0.f,.5f*(Width-Feather));
        const FVector2D Edge=Core+Out*Feather;
        const FLinearColor Clear=Color.CopyWithNewOpacity(0);
        A-=Direction*Width*.11;B+=Direction*Width*.11;
        Ribbon(A+Core,B+Core,B+Edge,A+Edge,Color,Clear);
        if(Width>Feather)Ribbon(A-Core,B-Core,B+Core,A+Core,Color,Color);
        Ribbon(A-Core,B-Core,B-Edge,A-Edge,Color,Clear);
    }
    void Ring(FVector2D Centre,float R,float Start,float End,FLinearColor Tint,float Thickness)
    {
        int Count=FMath::Clamp(FMath::CeilToInt(FMath::Abs(End-Start)*(.052f+.0017f*R)),3,70);
        FVector2D A=Centre;
        for(int I=0;I<=Count;I++){
            const float Theta=FMath::DegreesToRadians(Start+(End-Start)*I/Count);
            FVector2D B=Centre+FVector2D(FMath::Cos(Theta),FMath::Sin(Theta))*R;
            if(I)Stroke(A,B,Tint,Thickness);
            A=B;
        }
    }
    void Fill(FVector2D Centre,FVector2D Radius,FLinearColor Tint,int Steps=14)
    {
        FVector2D A=Centre+FVector2D(Radius.X,0);
        for(int I=1;I<=Steps;I++){
            const float T=2*UE_PI*I/Steps;
            const FVector2D B=Centre+FVector2D(Radius.X*FMath::Cos(T),Radius.Y*FMath::Sin(T));
            Tri(Centre,A,B,Tint,Tint,Tint);A=B;
        }
    }
    void Submit(AHearthHUD& Hud){Hud.SheetCanvas()->DrawItem(Batch);}
};
}
