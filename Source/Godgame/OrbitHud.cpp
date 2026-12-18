#include "Genesis.h"
#include "Hearth.h"
#include "Illumination.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void AGenesis::DrawSystem(AHearthHUD& Hud)
{
    if(Survey){if(!CleanView)DrawSurvey(Hud);return;}
    DrawOrbits(Hud);
}
void AGenesis::DrawOrbits(AHearthHUD& Hud)
{
    using namespace Illumination;
    auto* PC=GetWorld()->GetFirstPlayerController();int W,H;PC->GetViewportSize(W,H);
    if(W<=0||H<=0||!BodyCenters.IsValidIndex(Destination))return;
    FSheet UI(Hud,*this,W,H);
    const double F=.5*W/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
    auto Pixel=[&](FVector V){return FVector2D(.5*W+F*V.Y/V.X,.5*H-F*V.Z/V.X);};
    const float Opacity=1.f-FMath::SmoothStep(.015,.32,Zoom);
    if(!CleanView&&Opacity>0){
        for(int I=0;I<States.Num();I++){
            const auto& Ring=SolarWorlds[I];
            const bool Selected=I==Destination;
            const auto Tint=(Selected?Aqua:Slate).CopyWithNewOpacity(Opacity*(Selected?.48f:.23f));
            FVector Prev=FVector::ZeroVector;
            for(int J=0;J<=144;J++){
                FVector V=OrbitPoint(Aurum::Ellipse(Ring.OrbitAU,Ring.Eccentricity,Ring.InclinationDeg,J*2.5));
                if(J&&V.X>100&&Prev.X>100){
                    FVector2D A=Pixel(Prev),B=Pixel(V);
                    bool ClearLine=true;
                    for(int K=0;K<States.Num();K++){
                        auto& Body=BodyCenters[K];
                        if(Body.X>0&&(Pixel(Body)-(A+B)*.5).Size()<F*BodyRadii[K]/Body.X+5*UI.U){ClearLine=false;break;}
                    }
                    if(ClearLine)UI.Line(A.X/UI.U,A.Y/UI.U,B.X/UI.U,B.Y/UI.U,Tint,Selected?1.3f:1.f);
                }
                Prev=V;
            }
        }
    }
    if(Zoom<.52&&SunCenter.X>100){
        float StarR=F*MapUnits*Aurum::MapStarRadiusAU/SunCenter.X*FMath::Pow(Luminosity,.18);
        DrawStar(Hud,Pixel(SunCenter),StarR,1.-FMath::SmoothStep(.28,.52,Zoom));
    }
    if(CleanView)return;
    const auto& D=SolarWorlds[Destination];const auto& Current=Poses[Destination];
    const float Left=Theme.Margin-12*(1-UI.Enter),Right=UI.W-Left,Top=Theme.Margin;
    const bool Approaching=Zoom>.001;
    if(Opacity>0){
        // The selected world gets first choice of label. Reserve the corners
        // and sun before placing neighbours in descending visual priority.
        TArray<FBox2D,TInlineAllocator<12>> Used;
        Used.Emplace(FVector2D(0.,0.),FVector2D(Left+346,Top+(Expanded?260:135)));
        Used.Emplace(FVector2D(Right-305,0.),FVector2D(UI.W,Top+(Expanded?251:135)));
        for(int N=0;N<States.Num();N++){
            const int I=(N+Destination)%States.Num();
            const auto C=BodyCenters[I];if(C.X<100)continue;
            const auto P=Pixel(C)/UI.U;
            const float R=F*BodyRadii[I]/(C.X*UI.U);
            const bool Selected=I==Destination;
            const auto Tint=(Selected?Aqua:Ivory).CopyWithNewOpacity(Opacity);
            if(Selected){
                const float Swivel=360.f*UI.Time/Theme.OrbitSeconds;
                for(int K=0;K<4;K++){
                    const float Phase=Swivel+90*K;
                    UI.Arc(P.X,P.Y,R+8,Phase,Phase+48,Tint,1.6f);
                }
            }
            const auto& Name=SolarWorlds[I].Name;
            const FVector2D Span(FMath::Min(153.f,UI.Measure(Name,Theme.Body)+47.f)*.5,15);
            for(auto Dir:{FVector2D(0,1),FVector2D(0,-1),FVector2D(1,0),FVector2D(-1,0),
                         FVector2D(.707,.707),FVector2D(-.707,-.707),FVector2D(.707,-.707),FVector2D(-.707,.707)}){
                const FVector2D A=P+Dir*(R+14)+Dir*Span;
                FBox2D Box(A-Span-FVector2D(3,2),A+Span+FVector2D(3,2));
                bool OK=A.Y>24&&A.Y<UI.H-95&&A.X>Span.X+16&&A.X<UI.W-Span.X-16;
                for(auto& Other:Used)if(Other.Intersect(Box))OK=false;
                for(int J=0;J<BodyCenters.Num();J++){
                    const auto Body=BodyCenters[J];
                    if(Body.X>0&&Box.ComputeSquaredDistanceToPoint(Pixel(Body)/UI.U)<FMath::Square(F*BodyRadii[J]/(Body.X*UI.U)))OK=false;
                }
                if(SunCenter.X>0&&Box.ComputeSquaredDistanceToPoint(Pixel(SunCenter)/UI.U)<FMath::Square(F*MapUnits*.205/(SunCenter.X*UI.U)))OK=false;
                if(!OK)continue;
                Used.Add(Box);
                const float X=A.X-Span.X;
                auto Base=Selected?FLinearColor(.013f,.088f,.102f,.93f*Opacity):Ink.CopyWithNewOpacity(.89f*Opacity);
                if(!Director&&Zoom==0.&&ZoomGoal==0.){
                    const auto Command=CommandFor(FString::FromInt(I+1));
                    const float Glow=UI.Action(Box.Min.X,Box.Min.Y,Box.GetSize().X,Box.GetSize().Y,Command,I);
                    Base=FMath::Lerp(Base,FLinearColor(.038f,.188f,.18f,.97f),Glow);
                }
                if(Selected)UI.Plate(X-1,A.Y-16,Span.X*2+2,32,11,Tint,Tint.CopyWithNewOpacity(.22f*Opacity));
                UI.Plate(X,A.Y-15,Span.X*2,30,10,Base,Base);
                UI.Text(FString::FromInt(I+1),X+14,A.Y,Theme.Small,Gold.CopyWithNewOpacity(Opacity),.5f);
                UI.Line(X+26,A.Y-7,X+26,A.Y+7,Slate.CopyWithNewOpacity(Opacity*.37f));
                UI.Text(Name,X+35,A.Y,Theme.Body,Tint,0,Span.X*2-45);
                break;
            }
        }
    }

    UI.Card(Left,Top,326,115);
    const float SunX=Left+45,SunY=Top+42;
    UI.Icon(EGlyph::Sun,SunX,SunY,39);
    UI.Arc(SunX,SunY,25,0,360,Gold.CopyWithNewOpacity(.38f));
    const float Arc=2*UE_PI*UI.Time/Theme.OrbitSeconds;
    UI.Icon(EGlyph::Star,SunX+25*FMath::Cos(Arc),SunY+25*FMath::Sin(Arc),11,Aqua);
    UI.Text(Approaching?TEXT("I N   T R A N S I T"):TEXT("G E N E S I S"),Left+88,Top+24,Theme.Caption,Gold);
    UI.Text(Approaching?D.Name:(Born?TEXT("Dawn system"):TEXT("Aurum system")),Left+87,Top+52,Theme.Head,Ivory,0,219);
    UI.Line(Left+20,Top+76,Left+306,Top+76,Slate.CopyWithNewOpacity(.27f));
    UI.Text(FString::Printf(TEXT("Day %.1f"),SystemDays),Left+20,Top+94,Theme.Body,Aqua,0,148);
    const FString Rate=Approaching?FString::Printf(TEXT("Approach   %.0f%%"),Zoom*100):ClockPaused?TEXT("Paused"):
        FString::Printf(TEXT("%+.1f days / s"),DaysPerSecond*TimeRate);
    UI.Text(Rate,Left+306,Top+94,Theme.Body,Ivory,1,133);
    if(Approaching)UI.Bar(Left+4,Top+113,318,Zoom);
    if(!Approaching&&Expanded){
        UI.Card(Left,Top+127,326,125);
        UI.Text(FString::Printf(TEXT("%.0f million years"),AgeMyr),Left+21,Top+151,Theme.Body);
        UI.Text(FString::Printf(TEXT("Sun   %.0f%%"),Luminosity*100),Left+305,Top+151,Theme.Body,Gold,1);
        UI.Text(TEXT("Left / right   Age      Up / down   Sun"),Left+21,Top+185,Theme.Small,Slate,0,283);
        UI.Text(TEXT("[  ]   Season       ,  .   Axial tilt"),Left+21,Top+222,Theme.Small,Slate);
    }
    if(Zoom<.76){
        UI.Card(Right-292,Top,292,115,Aqua);
        UI.Icon(EGlyph::Orbit,Right-250,Top+42,38,Aqua);
        UI.Text(D.Name,Right-213,Top+30,26,Ivory,0,190);
        UI.Text(FString::Printf(TEXT("%s in the north"),*Current.NorthSeason()),Right-213,Top+58,Theme.Small,Slate,0,190);
        UI.Line(Right-272,Top+76,Right-20,Top+76,Slate.CopyWithNewOpacity(.27f));
        UI.Text(FString::Printf(TEXT("%.2f AU"),Current.AU.Size()),Right-272,Top+94,Theme.Body,Aqua);
        UI.Text(States[Destination].Description(),Right-20,Top+94,Theme.Body,Ivory,1,150);
        if(Expanded&&!Approaching){
            UI.Card(Right-292,Top+127,292,120,Aqua);
            FString Moons;
            for(const auto& Moon:D.Moons){if(!Moons.IsEmpty())Moons+=TEXT("  +  ");Moons+=Moon.Name;}
            UI.Text(Moons.IsEmpty()?TEXT("No moons"):Moons,Right-272,Top+151,Theme.Body,Gold,0,252);
            UI.Text(FString::Printf(TEXT("%.1f° tilt     %.0f day year"),Tilts[Destination],Current.YearDays),Right-272,Top+186,Theme.Body,Ivory,0,252);
            UI.Text(FString::Printf(TEXT("%+.0f °C average"),States[Destination].MeanC),Right-272,Top+221,Theme.Body,Slate);
        }
    }
    if(Director){
        const FString Legend=FString::Printf(TEXT("%d planets     /     %d moons     /     %d asteroids     /     Scale compressed"),States.Num(),MoonMeshes.Num(),BeltCount);
        UI.Card((UI.W-614)*.5f,UI.H-76,614,49,Aqua);
        UI.Text(Legend,UI.W*.5f,UI.H-51,Theme.Body,Ivory,.5f,578);
    }else if(Approaching){
        UI.Dock({{TEXT("Space"),Guided?TEXT("Pause flight"):TEXT("Resume flight")},{TEXT("Wheel"),TEXT("Zoom")},{TEXT("Tab"),TEXT("Exit")}});
    }else{
        UI.Dock({{FString::Printf(TEXT("1–%d"),States.Num()),TEXT("Visit world")},{TEXT("Wheel"),TEXT("Zoom")},
            {TEXT("B"),Born?TEXT("Aurum"):TEXT("Day Zero")},{TEXT("C"),TEXT("Survey")},{TEXT("P"),ClockPaused?TEXT("Resume"):TEXT("Pause")},{TEXT("J"),TEXT("Reverse")},
            {TEXT("F1"),Expanded?TEXT("Less"):TEXT("Details")},{TEXT("Tab"),TEXT("Exit")}});
    }
}

void AGenesis::DrawAlmanac(AHearthHUD& Hud)
{
    using namespace Illumination;
    int W,H;GetWorld()->GetFirstPlayerController()->GetViewportSize(W,H);
    if(W<=0||H<=0)return;
    FSheet UI(Hud,*this,W,H);
    const float X=UI.W-Theme.Margin-292+12*(1-UI.Enter),Y=Theme.Margin;
    const auto& P=Poses[ActiveWorld];
    const auto& S=States[ActiveWorld];
    const bool Night=(Light|Axis)<0;
    UI.Card(X,Y,292,115,Aqua);
    UI.Icon(Night?EGlyph::Moon:EGlyph::Sun,X+41,Y+42,37,Night?Aqua:Gold);
    UI.Text(FString::Printf(TEXT("Day %.1f"),SystemDays),X+79,Y+30,25,Ivory,0,193);
    UI.Text(FString::Printf(TEXT("%s in the north"),*P.NorthSeason()),X+79,Y+58,Theme.Small,Slate,0,193);
    UI.Line(X+20,Y+76,X+272,Y+76,Slate.CopyWithNewOpacity(.27f));
    UI.Text(FString::Printf(TEXT("%+.0f °C"),LocalTemperature(ActiveWorld,Axis.Z,Here.Height)),X+20,Y+94,Theme.Body,Aqua);
    UI.Text(Flying?TEXT("Tracking"):ClockPaused?TEXT("Paused"):TimeRate<0?TEXT("Reversing"):Night?TEXT("Night"):TEXT("Daylight"),X+272,Y+94,Theme.Body,Ivory,1);
    if(!Expanded||Flying)return;
    UI.Card(X,Y+127,292,147,Aqua);
    auto Row=[&](int I,const TCHAR* Label,double Field){
        const float T=Y+151+33*I;
        UI.Text(Label,X+20,T,Theme.Small,Slate);
        UI.Bar(X+130,T-2,77,Field);
        UI.Text(FString::Printf(TEXT("%.0f%%"),Field*100),X+272,T,Theme.Small,Ivory,1);
    };
    Row(0,TEXT("Atmosphere"),S.AirColumn);Row(1,TEXT("Field"),S.Shield);
    Row(2,TEXT("B   Storm"),S.Storm);Row(3,TEXT("G   Aurora"),S.Aurora);
}
