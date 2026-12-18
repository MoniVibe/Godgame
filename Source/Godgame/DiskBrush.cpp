#include "DayZero.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"

namespace Nursery
{
// Work in the disk plane. The moment that is frozen is late enough for the
// star to be visible, early enough for every ring to have free material.
static void PinFreeGrains(AGenesis& P)
{
    auto& C=P.Birth->Cloud;
    for(auto& Q:C.Stream){
        auto& G=Q.Grain;
        if(!G.Loose)continue;
        if(!G.Moved)G.XY=FVector2D(C.Point(Q,P,0.));
        G.Held=false;G.Velocity=FVector2D::ZeroVector;G.Wake=0;
    }
}

void FBrush::Open(AGenesis& P)
{
    auto& S=*P.Birth;
    auto& C=S.Cloud;
    if(S.Landed||C.Sculpting||!P.Forming)return;
    S.Paused=true;S.Reverse=false;
    P.SeekBirth(Brush.Epoch*Rules.ApproachAt);
    if(Original.IsEmpty()){
        Original=C.Worlds;
        for(auto& Z:C.Zones)OriginalMass.Add(Z.Total);
        PinFreeGrains(P);
    }
    Down=Virtual=Visible=false;Slider=Affected=0;Debt=0;
    Cursor=FVector2D(Original[S.Target].OrbitAU,0);
    C.Sculpting=true;
    C.Render(P);
}

// Derive the world forecasts from the same mass integrals as an untouched
// formation. The orbit meshes read the new poses now, terrain is rebuilt
// just once on release of the global clock.
static void Forecast(AGenesis& P)
{
    auto& C=P.Birth->Cloud;
    C.Weigh();C.Resolve(Brush.Epoch);
    P.SolarWorlds=C.Worlds;
    P.AdvanceSystem(0);
    P.PositionGlobes();
    C.Render(P);
}
void FBrush::Remember(const FCloud& C)
{
    if(Undo.Num()>=Brush.UndoLimit)Undo.RemoveAt(0);
    Undo.Add(FStroke{C.Stream,Pins});
}
void FBrush::Pin(AGenesis& P,FVector2D At,bool Clock,bool Inverse)
{
    if(!P.Birth->Cloud.Sculpting||At.ContainsNaN())return;
    if(Pins.Num()>=Fields.Limit){Notice=TEXT("Remove a field first");return;}
    Remember(P.Birth->Cloud);
    Pins.Add({At,Radius,Strength,Clock,Inverse});
    Notice.Reset();
}
void FBrush::Unpin(AGenesis& P,FVector2D At)
{
    if(Pins.IsEmpty()||!P.Birth->Cloud.Sculpting)return;
    int Closest=0;
    for(int I=1;I<Pins.Num();I++)
        if((Pins[I].At-At).SizeSquared()<(Pins[Closest].At-At).SizeSquared())Closest=I;
    Remember(P.Birth->Cloud);
    Pins.RemoveAt(Closest);Notice.Reset();
}
void FBrush::Restore(AGenesis& P,bool Reset)
{
    auto& S=*P.Birth;
    auto& C=S.Cloud;
    if(!C.Sculpting)return;
    if(Reset){
        C.Generate(S.Worlds,P.OriginSeed);
        P.SolarWorlds=C.Worlds;P.AdvanceSystem(0);
        PinFreeGrains(P);
        C.Sculpting=true;
        Undo.Reset();Pins.Reset();
    }else if(Undo.Num()){
        auto Record=Undo.Pop();
        C.Stream=MoveTemp(Record.Stream);Pins=MoveTemp(Record.Pins);
        for(auto& Q:C.Stream)Q.Grain.Held=false;
    }
    Notice.Reset();
    Down=false;Debt=0;Affected=0;
    Forecast(P);
}
void FBrush::Close(AGenesis& P,bool Resume)
{
    auto& S=*P.Birth;
    if(!S.Cloud.Sculpting)return;
    FString Error;
    if(!P.ValidateSystem(Error)){
        UE_LOG(LogTemp,Warning,TEXT("Invalid sculpt, restoring original disk: %s"),*Error);
        Restore(P,true);
    }
    for(auto& Q:S.Cloud.Stream)Q.Grain.Held=false;
    S.Cloud.Sculpting=false;
    S.Paused=!Resume;
    Down=Visible=false;Slider=0;
    P.UpdateGlobes();
    S.Cloud.Render(P);
}

static int Receiver(const TArray<FOrbitRecipe>& Profiles,double RadiusAU)
{
    int I=0;
    while(I+1<Profiles.Num()&&2.*RadiusAU>Profiles[I].OrbitAU+Profiles[I+1].OrbitAU)++I;
    return I;
}

void FBrush::Stroke(AGenesis& P,FVector2D At,bool Press,bool Reverse,double Dt)
{
    auto& C=P.Birth->Cloud;
    if(!C.Sculpting||At.ContainsNaN()||!FMath::IsFinite(Dt))return;
    const bool Start=Press&&!Down;
    if(Start){
        Remember(C);Notice.Reset();
        Cursor=At;
    }
    const double H=Brush.StepSeconds;
    const double Span=FMath::Clamp(Dt,0.,Brush.MaxFrameS);
    double Next=H-Debt;
    Debt+=Span;
    const double Inner=FMath::Max(.05,C.Profiles[0].OrbitAU*Brush.MinReachInner);
    const double Outer=FMath::Min(100.,C.Profiles.Last().OrbitAU*Brush.MaxReachOuter);
    if(Start||!Press){
        for(auto& Q:C.Stream){
            auto& G=Q.Grain;
            G.Held=Start&&Tool==ETouch::Throw&&G.Loose&&Q.End>Brush.Epoch+Rules.CaptureSpan&&
                FVector2D::DistSquared(G.XY,At)<=Radius*Radius;
            if(G.Held)G.Offset=G.XY-At;
        }
    }
    bool Changed=false;
    while(Debt+1.e-10>=H){
        Debt-=H;
        const auto Aim=FMath::Lerp(Cursor,At,FMath::Clamp(Next/FMath::Max(Span,1.e-8),0.,1.));
        Next+=H;
        Affected=0;
        for(auto& Q:C.Stream){
            auto& G=Q.Grain;
            if(!G.Loose||G.Satellite)continue;
            if(G.Wake>0){G.Wake=FMath::Max(0.,G.Wake-H/Brush.WakeSeconds);Changed=true;}
            const auto Delta=Aim-G.XY;
            const double Falloff=1.-FMath::SmoothStep(0.,Radius,Delta.Size());
            const bool Free=Q.End>Brush.Epoch+Rules.CaptureSpan;
            double Rate=1.;
            FVector2D Force=FVector2D::ZeroVector;
            for(const auto& Field:Pins){
                const auto Offset=Field.At-G.XY;
                const double Dist=Offset.Size();
                if(Dist>=Field.Radius)continue;
                if(Field.Clock){
                    Rate*=Field.ClockRate();
                }else if(Free){
                    const auto Weight=Field.Strength*(1.-FMath::SmoothStep(0.,Field.Radius,Dist));
                    Force+=Offset.GetSafeNormal()*((Field.Inverse?-1.:1.)*Brush.GravityAUPerS2*Weight);
                }
            }
            const double Step=H*FMath::Min(Rate,Fields.BurstRate);
            const bool Hit=Tool==ETouch::Throw&&Press?G.Held:Falloff>0&&(Free||Tool==ETouch::Time);
            if(Hit)++Affected;
            if(Press&&Hit&&Strength>0){
                Changed=true;
                G.Wake=1.;
                if(Tool==ETouch::Time){
                    // Alter the capture date of these parcels only. Their
                    // free positions remain the handles for the inverse cast.
                    Q.End=FMath::Clamp(double(Q.End)+(Reverse?1.:-1.)*Brush.ClockPerS*Strength*Step*Falloff,Brush.Epoch,Rules.LastCore);
                    G.Velocity=FVector2D::ZeroVector;
                }else if(G.Held){
                    G.Velocity=(Delta+G.Offset)*Brush.GrabRatePerS*Strength;
                }else{
                    const bool Repel=(Tool==ETouch::Scatter)!=Reverse;
                    G.Velocity+=Delta.GetSafeNormal()*((Repel?-1.:1.)*Brush.GravityAUPerS2*Strength*Step*Falloff);
                }
            }
            if(Step==0.)continue;
            if(!Force.IsNearlyZero())G.Wake=FMath::Max(G.Wake,.5);
            if(!G.Held&&!(Press&&Hit&&Tool==ETouch::Time))G.Velocity+=Force*Step;
            if(G.Velocity.IsNearlyZero(Brush.StopAUPerS)){G.Velocity=FVector2D::ZeroVector;continue;}
            Changed=true;
            G.Velocity=G.Velocity.GetClampedToMaxSize(Brush.MaxSpeedAUPerS);
            const auto Trial=G.XY+G.Velocity*Step;
            const double Distance=Trial.Size();
            if(Distance<Inner||Distance>Outer)G.Velocity=FVector2D::ZeroVector;
            else G.Velocity*=FMath::Exp(-Brush.DragPerS*Step);
            Q.RadiusAU=FMath::Clamp(Distance,Inner,Outer);
            G.XY=(Distance>1.e-9?Trial/Distance:G.XY.GetSafeNormal())*Q.RadiusAU;
            G.Moved=true;
            Q.Zone=Receiver(C.Profiles,Q.RadiusAU);
        }
    }
    Cursor=At;Down=Press;
    if(Changed)Forecast(P);
}

using namespace Illumination;
struct FPower { ETouch Tool; FKey Key; EGlyph Icon; const TCHAR* Title; const TCHAR* Hint; FLinearColor Color; };
static const FPower Powers[]={
    {ETouch::Gather,EKeys::Q,EGlyph::Orbit,TEXT("Gather"),TEXT("Hold to draw dust inward"),Aqua},
    {ETouch::Scatter,EKeys::W,EGlyph::Sun,TEXT("Push"),TEXT("Hold to clear a path"),Rose},
    {ETouch::Throw,EKeys::E,EGlyph::Hand,TEXT("Throw"),TEXT("Drag a cluster, flick to cast"),Gold},
    {ETouch::Time,EKeys::T,EGlyph::Clock,TEXT("Time"),TEXT("Age dust   /   Right to reverse"),FLinearColor(.77f,.59f,1.f)}
};
static constexpr float Panel=324,Track=Panel-48;
static double Focal(const AGenesis& P,double Width)
{
    return .5*Width/FMath::Tan(FMath::DegreesToRadians(P.Camera->GetCameraComponent()->FieldOfView*.5));
}
static FVector2D DiskHit(const AGenesis& P,float X,float Y,int W,int H)
{
    const FVector Ray(Focal(P,W),X-W*.5,H*.5-Y);
    const auto N=P.MapRotation.GetAxisZ();
    const double D=N|Ray;
    if(FMath::Abs(D)<1.e-6)return FVector2D(1000.,1000.);
    return FVector2D(P.MapRotation.UnrotateVector(Ray*((N|P.MapCenter)/D)-P.MapCenter)/P.MapUnits);
}
void FBrush::Input(AGenesis& P,APlayerController& PC,double Dt)
{
    auto Key=[&](FKey K){return P.UIPressed(PC,K);};
    auto Held=[&](FKey K){return P.UIDown(PC,K);};
    auto& S=*P.Birth;
    if(Key(EKeys::G)||Key(EKeys::SpaceBar)||Key(EKeys::Gamepad_Special_Right)){Close(P,true);return;}
    if(Key(EKeys::Enter)||Key(EKeys::Gamepad_FaceButton_Top)){Close(P,true);P.SeekBirth(1.);return;}
    if(Key(EKeys::Z)||Key(EKeys::Gamepad_FaceButton_Left)){Restore(P,false);return;}
    if(Key(EKeys::R)||Key(EKeys::Gamepad_Special_Left)){Restore(P,true);return;}
    const int N=P.SolarWorlds.Num();
    int Index=(S.Target+N+int(Key(EKeys::Gamepad_DPad_Right))-int(Key(EKeys::Gamepad_DPad_Left)))%N;
    for(int I=0;I<N;I++)if(Key(CommandFor(FString::FromInt(I+1))))Index=I;
    if(S.Target!=Index){Notice.Reset();P.Destination=S.Target=Index;P.PositionGlobes();S.Cloud.Render(P);}
    if(!Down){
        for(const auto& Power:Powers)if(Key(Power.Key))Tool=Power.Tool;
        constexpr int Count=UE_ARRAY_COUNT(Powers);
        Tool=Powers[(int(Tool)+Count+int(Key(EKeys::Gamepad_RightShoulder))-int(Key(EKeys::Gamepad_LeftShoulder)))%Count].Tool;
    }
    float X=0,Y=0,DX=0,DY=0;int W=0,H=0;
    PC.GetViewportSize(W,H);
    const bool Mouse=W>0&&H>0&&PC.GetMousePosition(X,Y);
    PC.GetInputMouseDelta(DX,DY);
    const bool Left=PC.IsInputKeyDown(EKeys::LeftMouseButton);
    if(DX||DY||Left||PC.IsInputKeyDown(EKeys::RightMouseButton))Virtual=false;
    if(!Left||!Mouse||P.CleanView)Slider=0;
    else if(P.HUDTargets.Pressed==EKeys::LeftBracket)Slider=1;
    else if(P.HUDTargets.Pressed==EKeys::RightBracket)Slider=2;
    const bool Shift=Held(EKeys::LeftShift)||Held(EKeys::RightShift);
    const int Wheel=int(Key(EKeys::MouseScrollUp))-int(Key(EKeys::MouseScrollDown));
    const int Pad=int(Key(EKeys::Gamepad_DPad_Up))-int(Key(EKeys::Gamepad_DPad_Down));
    const int Step=int(Key(EKeys::RightBracket))-int(Key(EKeys::LeftBracket));
    const double Range=Brush.MaxRadiusAU-Brush.MinRadiusAU;
    const bool Intensity=Shift||Held(EKeys::Gamepad_LeftTrigger);
    if(Slider){
        const double U=FMath::Min(W/Theme.DesignWidth,H/Theme.DesignHeight);
        const double V=FMath::Clamp((X/U-Theme.Margin-24)/Track,0.,1.);
        if(Slider==1)Radius=Brush.MinRadiusAU+V*Range;
        else Strength=V;
    }else if(Intensity)Strength=FMath::Clamp(Strength+(Wheel+Step+Pad)*Brush.SliderStep,0.,1.);
    else Radius=FMath::Clamp(Radius+(Wheel+Step+Pad)*Brush.SliderStep*Range,Brush.MinRadiusAU,Brush.MaxRadiusAU);
    FVector2D Motion(PC.GetInputAnalogKeyState(EKeys::Gamepad_LeftX)+int(Held(EKeys::Right))-int(Held(EKeys::Left)),
                     PC.GetInputAnalogKeyState(EKeys::Gamepad_LeftY)+int(Held(EKeys::Up))-int(Held(EKeys::Down)));
    if(Motion.IsNearlyZero(.14))Motion=FVector2D::ZeroVector;
    if(!Motion.IsZero()||Held(EKeys::F)||Held(EKeys::Gamepad_FaceButton_Bottom))Virtual=true;
    auto At=Cursor;
    Visible=!P.CleanView&&(Virtual||(Mouse&&!P.OverHUD()&&!Slider));
    if(Virtual){
        const auto Aim=FVector2D(P.MapRotation.UnrotateVector(FVector(0,Motion.X,0)))+
            FVector2D(P.MapRotation.UnrotateVector(FVector(0,0,Motion.Y))).GetSafeNormal()*FMath::Abs(Motion.Y);
        At=(At+Aim*Brush.CursorAUPerS*Dt).GetClampedToMaxSize(S.Cloud.Profiles.Last().OrbitAU*Brush.MaxReachOuter);
    }else if(Visible)At=DiskHit(P,X,Y,W,H);
    if(!Down){
        if(Key(EKeys::V)||Key(EKeys::Gamepad_RightThumbstick))Pin(P,At,false,Intensity);
        if(Key(EKeys::B)||Key(EKeys::Gamepad_LeftThumbstick))Pin(P,At,true,Intensity);
        if(Key(EKeys::X))Unpin(P,At);
        if(Key(EKeys::C)||Key(EKeys::Gamepad_RightTrigger)){Condense(P);return;}
    }
    const bool Right=Held(EKeys::RightMouseButton);
    const bool Press=Visible&&(Virtual?(Held(EKeys::F)||Held(EKeys::Gamepad_FaceButton_Bottom)):Held(EKeys::LeftMouseButton)||Right);
    Stroke(P,At,Press,Right||Intensity,Dt);
}

void FBrush::Draw(AGenesis& P,FSheet& UI) const
{
    const auto& S=*P.Birth;
    const auto& C=S.Cloud;
    const int I=S.Target;
    const auto& D=C.Worlds[I];
    const auto& Active=Powers[int(Tool)];
    const auto Accent=Active.Color;
    const auto Center=UI.W*.5f;
    const double F=Focal(P,UI.W);
    auto Project=[&](FVector2D XY){
        const auto V=P.OrbitPoint(FVector(XY,0.));
        return FVector2D(Center+F*V.Y/V.X,.5*UI.H-F*V.Z/V.X);
    };
    auto Ring=[&](FVector2D Origin,double Size,FLinearColor Tint,bool Guide){
        auto A=Project(Origin+FVector2D(Size,0.));
        for(int K=1;K<=96;K++){
            const double Theta=K*(2.*UE_DOUBLE_PI)/96.;
            const auto B=Project(Origin+FVector2D(FMath::Cos(Theta),FMath::Sin(Theta))*Size);
            if(!Guide||K%3==0){
                UI.Line(A.X,A.Y,B.X,B.Y,Ink.CopyWithNewOpacity(.74f),Guide?3.8:4.);
                UI.Line(A.X,A.Y,B.X,B.Y,Tint,Guide?1.7:2.);
            }
            A=B;
        }
    };
    Ring(FVector2D::ZeroVector,D.OrbitAU,Aqua,true);
    for(const auto& Field:Pins){
        const auto Hue=Field.Clock?FLinearColor(.76f,.56f,1.f):Field.Inverse?Rose:Aqua;
        const auto At=Project(Field.At);
        Ring(Field.At,Field.Radius,Hue,false);
        if(!P.ReducedMotion){
            const double Cycle=FMath::Frac(UI.Time*.72);
            Ring(Field.At,Field.Radius*(Field.Inverse?Cycle:1.-Cycle),Hue,true);
        }
        UI.Arc(At.X,At.Y,10,0,360,Hue.CopyWithNewOpacity(.65f),1.5f);
        const FString Tag=Field.Clock?(Field.Inverse?TEXT("Fast"):Field.Strength>=Fields.StopAt?TEXT("Frozen"):TEXT("Slow")):
            Field.Inverse?TEXT("Repel"):TEXT("Well");
        UI.Plate(At.X-46,At.Y+20,92,25,8,Ink,Ink);
        UI.Icon(Field.Clock?EGlyph::Clock:EGlyph::Orbit,At.X-30,At.Y+32,16,Hue);
        UI.Text(Tag,At.X+10,At.Y+32,Theme.Small,Hue,.5);
    }
    if(Visible){
        if(Tool==ETouch::Throw&&Down){
            // Sum the same per-step drag as Stroke. This is the free coast
            // of the mass centre, before any grain meets a disk boundary.
            FVector2D Held=FVector2D::ZeroVector,Speed=FVector2D::ZeroVector;
            double Mass=0.;
            for(const auto& Q:C.Stream)if(Q.Grain.Held){
                Mass+=Q.Weight;Held+=Q.Grain.XY*Q.Weight;Speed+=Q.Grain.Velocity*Q.Weight;
            }
            if(Mass>0.){
                const auto Start=Project(Held/Mass);
                const auto End=Project((Held+Speed*(Brush.StepSeconds/(1.-FMath::Exp(-Brush.DragPerS*Brush.StepSeconds))))/Mass);
                const auto Path=End-Start;
                if(Path.Size()>16.){
                    for(int K=1;K<=8;K++){
                        const auto Mark=Start+Path*(K/8.);
                        UI.Arc(Mark.X,Mark.Y,2,0,360,Ink,5);
                        UI.Arc(Mark.X,Mark.Y,2,0,360,Gold,3);
                    }
                    UI.Arc(End.X,End.Y,8,0,360,Ink,5);
                    UI.Arc(End.X,End.Y,8,0,360,Gold,2);
                }
            }
        }
        Ring(Cursor,Radius,Accent,false);
        const auto Mid=Project(Cursor);
        if(Down&&!P.ReducedMotion){
            const double T=FMath::Frac(UI.Time*1.4);
            Ring(Cursor,Radius*(Tool==ETouch::Gather?1.-T:T),Accent.CopyWithNewOpacity(.7f),true);
        }
        UI.Arc(Mid.X,Mid.Y,11,0,360,Ink,5);
        UI.Arc(Mid.X,Mid.Y,11,0,360,Accent,2);
        UI.Arc(Mid.X,Mid.Y,3,0,360,Ink,4);
        UI.Arc(Mid.X,Mid.Y,3,0,360,Ivory,2);
    }
    const float L=Theme.Margin,Y=L+82;
    UI.Card(L,L,Panel,378,Accent);
    UI.Text(TEXT("D A Y   Z E R O    /    S C U L P T"),L+22,L+25,Theme.Caption,Gold);
    UI.Text(Active.Hint,L+22,L+54,Theme.Body,Ivory,0,Panel-36);
    for(int J=0;J<UE_ARRAY_COUNT(Powers);J++){
        const auto& A=Powers[J];
        const float Top=Y+J*39;
        const float Hover=UI.Action(L+12,Top-2,Panel-24,38,A.Key);
        if(A.Tool==Tool||Hover>0){
            const float Alpha=A.Tool==Tool?.23f:.12f*Hover;
            UI.Plate(L+12,Top,Panel-24,35,9,A.Color.CopyWithNewOpacity(Alpha),A.Color.CopyWithNewOpacity(Alpha*.38f));
        }
        UI.Icon(A.Icon,L+33,Top+17,21,A.Color);
        UI.Text(A.Title,L+56,Top+17,Theme.Body,A.Tool==Tool?A.Color:Ivory);
        UI.Key(A.Key.ToString(),L+Panel-42,Top+17,29,23);
    }
    auto SliderRow=[&](float Top,const TCHAR* Name,const FString& Value,double Amount,FKey Key){
        UI.Action(L+10,Top+14,Panel-20,36,Key);
        UI.Text(Name,L+24,Top,Theme.Small,Slate);
        UI.Text(Value,L+Panel-24,Top,Theme.Body,Ivory,1);
        UI.Bar(L+24,Top+28,Track,Amount,Accent);
        const float X=L+24+Track*Amount;
        UI.Plate(X-8,Top+22,16,16,8,Ivory,Accent);
    };
    SliderRow(L+258,TEXT("Brush radius"),FString::Printf(TEXT("%.2f AU"),Radius),(Radius-Brush.MinRadiusAU)/(Brush.MaxRadiusAU-Brush.MinRadiusAU),EKeys::LeftBracket);
    SliderRow(L+320,TEXT("Intensity"),FString::Printf(TEXT("%.0f%%"),100.*Strength),Strength,EKeys::RightBracket);

    const float R=UI.W-L-280;
    const auto Delta=100.*(C.Zones[I].Total/OriginalMass[I]-1.);
    UI.Card(R,L,280,211,Aqua);
    UI.Text(TEXT("P L A N E T    /    F O R E C A S T"),R+21,L+24,Theme.Caption,Aqua);
    UI.Text(D.Name,R+20,L+58,Theme.Head,Ivory,0,175);
    UI.Icon(EGlyph::Orbit,R+239,L+56,39,Aqua);
    auto Reading=[&](int Row,const TCHAR* Name,const FString& Value,FLinearColor Tint){
        UI.Text(Name,R+21,L+97+Row*29,Theme.Small,Slate);
        UI.Text(Value,R+258,L+97+Row*29,Theme.Body,Tint,1);
    };
    Reading(0,TEXT("Mass change"),FString::Printf(TEXT("%+.1f%%"),Delta),Delta<0?Rose:Aqua);
    Reading(1,TEXT("Sea level shift"),FString::Printf(TEXT("%+.0f m"),D.SeaDatumM-Original[I].SeaDatumM),Ivory);
    Reading(2,TEXT("Final radius"),FString::Printf(TEXT("%.0f km"),D.RadiusKm),Ivory);
    Reading(3,TEXT("Assembled"),FString::Printf(TEXT("%.1f%%"),C.Zones[I].Fraction()*100.),Gold);
    UI.Card(L,UI.H-88,Panel,58,Accent);
    UI.Icon(Active.Icon,L+30,UI.H-59,25,Accent);
    UI.Text(!Visible?TEXT("Aim over a ring"):FString::Printf(TEXT("%d grains  /  %s"),Affected,Down?Active.Title:TEXT("in reach")),L+54,UI.H-59,Theme.Body,Ivory,0,Panel-65);
    const int Count=Core(C);
    const auto Halo=Count?Gold:Slate;
    UI.Card(R,L+226,280,95,Halo);
    UI.Icon(EGlyph::Moon,R+26,L+252,24,Halo);
    UI.Text(!Notice.IsEmpty()?Notice:Count?FString::Printf(TEXT("%d grains ready"),Count):TEXT("Gather in a well"),
        R+50,L+251,Theme.Body,Ivory,0,212);
    UI.Plate(R+14,L+273,252,36,9,Halo.CopyWithNewOpacity(.27f),Halo.CopyWithNewOpacity(.1f));
    UI.Action(R+14,L+273,252,36,EKeys::C);
    UI.Text(TEXT("C    Condense moon"),R+140,L+291,Theme.Body,Halo,.5);
    const float Top=L+392;
    UI.Card(L,Top,Panel,98,Aqua);
    const FHint FieldKeys[]={{TEXT("V"),TEXT("Well")},{TEXT("B"),TEXT("Bubble")},{TEXT("X"),TEXT("Lift")}};
    for(int J=0;J<3;++J){
        const float X=L+14+J*101;
        UI.Action(X,Top+8,98,43,CommandFor(FieldKeys[J].Key));
        UI.Key(FieldKeys[J].Key,X+2,Top+30,27);
        UI.Text(FieldKeys[J].Action,X+38,Top+30,Theme.Small,Ivory);
    }
    UI.Text(TEXT("Shift to repel or speed up"),L+20,Top+71,Theme.Small,Slate);
    UI.Text(FString::Printf(TEXT("%d / %d"),Pins.Num(),Fields.Limit),L+Panel-20,Top+71,Theme.Small,Aqua,1);
    UI.Dock({{TEXT("Z"),TEXT("Undo")},{TEXT("R"),TEXT("Reset")},{TEXT("Space"),TEXT("Resume")},{TEXT("Enter"),TEXT("Land")}});
}
}
