#include "Genesis.h"
#include "Hearth.h"
#include "Engine/Texture2D.h"

namespace
{
// Distances in this image are measured in stellar radii. Leave room for
// scattered light beyond the bright limb without drawing a full-screen pass.
constexpr float CoronaExtent=3.f;

FColor StellarPixel(const FVector2D& P)
{
    const float R=float(P.Size());
    if(R>=CoronaExtent)return FColor::Transparent;
    if(R<1.f){
        // Foreshorten the fine granulation and darken towards the limb.
        const float Mu=FMath::Sqrt(1.f-R*R);
        const FVector2D Surface=P/(.6f+.4f*Mu);
        const float Grain=FMath::PerlinNoise2D(Surface*7.)+.5f*FMath::PerlinNoise2D(Surface*23.);
        const float Heat=FMath::Clamp(Mu+.28f*Grain,0.f,1.f);
        return FLinearColor(1.f,.43f+.56f*Heat,.046f+.78f*Heat*Heat).ToFColorSRGB();
    }

    const float H=R-1.f;
    const FVector2D Ray=P/R;
    // Sampling by unit direction avoids a seam at the polar angle wrap.
    float Plume=0.f;
    if(H<.95f){
        const FVector2D Filament=Ray*12.+P*1.7;
        const float Jet=FMath::PerlinNoise2D(Filament)+.58f*FMath::PerlinNoise2D(Filament*3.4);
        Plume=FMath::Exp(-H/FMath::Clamp(.095f+.155f*Jet,.023f,.28f))*(1.f-FMath::SmoothStep(.68f,.95f,H));
    }
    // Hot loops of plasma peeking above the limb.
    float Loop=0.f;
    if(H<.4f){
        for(const FVector2D& Root:{FVector2D(-.76,-.59),FVector2D(.87,-.46),FVector2D(.4,.89)}){
            const float D=float((P-Root).Size());
            Loop=FMath::Max(Loop,1.f-FMath::SmoothStep(.0f,.044f,FMath::Abs(D-.22f)));
        }
    }
    const float Glow=FMath::Exp(-2.14f*H)*(1.f-FMath::SmoothStep(1.25f,2.f,H));
    const float Hot=FMath::Min(1.f,Plume+.59f*Loop);
    const float Alpha=FMath::Min(1.f,.46f*Glow+.68f*Hot);
    // Keep RGB straight. The canvas translucent pass applies alpha.
    return FLinearColor(1.f,.14f+.35f*Hot,.008f+.055f*Hot,Alpha).ToFColorSRGB();
}
}

void AGenesis::DrawStar(AHearthHUD& Hud,FVector2D Pixel,float DiscPx,float Fade)
{
    if(Fade<=0.f||DiscPx<=0.f)return;
    if(!StarTexture){
        constexpr int32 Size=384;
        TArray<FColor> Texels;
        Texels.SetNumUninitialized(Size*Size);
        for(int32 Y=0;Y<Size;Y++)for(int32 X=0;X<Size;X++){
            const FVector2D P(X+.5-Size*.5,Y+.5-Size*.5);
            Texels[Y*Size+X]=StellarPixel(P*(2.*CoronaExtent/Size));
        }
        TConstArrayView64<uint8> Bytes(reinterpret_cast<const uint8*>(Texels.GetData()),Texels.Num()*sizeof(FColor));
        StarTexture=UTexture2D::CreateTransient(Size,Size,PF_B8G8R8A8,NAME_None,Bytes);
        if(!StarTexture)return;
        StarTexture->SRGB=true;
        StarTexture->Filter=TF_Bilinear;
        StarTexture->UpdateResource();
    }
    const float Half=DiscPx*CoronaExtent;
    Hud.DrawTexture(StarTexture,Pixel.X-Half,Pixel.Y-Half,2*Half,2*Half,0,0,1,1,
        FLinearColor(1,1,1,FMath::Min(Fade,1.f)),BLEND_Translucent);
}
