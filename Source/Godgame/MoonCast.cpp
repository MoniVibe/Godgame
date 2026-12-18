#include "DayZero.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include <cmath>

namespace Nursery
{
// Only matter actually drawn into a well can become a satellite. Select
// deterministically from the densest core, keeping a small moon-sized budget.
int FBrush::Core(const FCloud& C,TArray<int>* Selection) const
{
    TArray<int> Best;
    for(const auto& Pin:Pins){
        if(Pin.Clock||Pin.Inverse||Pin.Strength<=0.)continue;
        TArray<int> Inside;
        for(int I=0;I<C.Stream.Num();I++){
            const auto& Q=C.Stream[I];
            if(Q.Grain.Moved&&!Q.Grain.Satellite&&Q.End>Brush.Epoch+Rules.CaptureSpan&&
                (Q.Grain.XY-Pin.At).SizeSquared()<=FMath::Square(Fields.CoreAU))Inside.Add(I);
        }
        if(Inside.Num()>Best.Num())Best=MoveTemp(Inside);
    }
    double Mass=0.;
    int Count=0;
    for(int I:Best){
        if(Mass+C.Stream[I].Weight>Fields.MaxCoreFraction*Rules.ParcelsPerZone)continue;
        Mass+=C.Stream[I].Weight;
        if(Selection)Selection->Add(I);
        ++Count;
    }
    return Mass>=Fields.MinCoreFraction*Rules.ParcelsPerZone?Count:0;
}

static double Period(double OrbitRadii,double MassRatio)
{
    const double Mu=4.*UE_DOUBLE_PI/3.*Fields.GravitySI*Aurum::SkyRules.BulkDensityKgM3*(1.+MassRatio);
    return 2.*UE_DOUBLE_PI*FMath::Sqrt(OrbitRadii*OrbitRadii*OrbitRadii/Mu)/86400.;
}
bool FBrush::Condense(AGenesis& P)
{
    auto& S=*P.Birth;
    auto& C=S.Cloud;
    if(!C.Sculpting||S.Sling.Active())return false;
    const int Host=S.Target;
    auto& Natural=C.Profiles[Host].Moons;
    if(Natural.Num()>=2||Natural.ContainsByPredicate([](const auto& M){return M.Name==Fields.MoonName;})){
        Notice=TEXT("Select a freer orbit");return false;
    }
    TArray<int> Grains;
    if(!Core(C,&Grains))return false;
    FString Error;
    if(!P.ValidateSystem(Error)){Notice=TEXT("Restore the disk first");return false;}
    Close(P,true);
    Remember(C);
    S.Sling=FSling{};
    auto& Cast=S.Sling;
    for(const int I:Grains){
        auto& Q=C.Stream[I];
        Q.Grain.Satellite=true;
        Cast.Mass+=Q.Weight;
        Cast.Ice+=Q.Ice*Q.Weight;
    }
    C.Weigh();
    auto& D=C.Worlds[Host];
    auto& M=D.Moons.AddDefaulted_GetRef();
    M.Name=Fields.MoonName;
    Cast.SourceRadiusKm=D.RadiusKm;
    M.DiskMass=Cast.Mass;M.IceMass=Cast.Ice;
    const double Fraction=Cast.Mass/C.Zones[Host].Total;
    M.RadiusRatio=std::cbrt(Fraction);
    M.OrbitRadii=Fields.SlingRadii;
    M.PeriodDays=Period(M.OrbitRadii,Fraction);
    M.InitialDeg=Fields.StartDeg-360.*S.EndDay/M.PeriodDays;
    P.ReleaseSatellites();P.SolarWorlds=C.Worlds;
    Cast.Stage=EStage::Transfer;
    S.Paused=false;S.Reverse=false;
    if(!P.ValidateSystem(Error)){
        Cast.Cancel(P);Notice=TEXT("Try a different world");return false;
    }
    P.SeekBirth(S.Time);
    return true;
}

EFate FSling::Predict(const FOrbitRecipe& D) const
{
    if(!FMath::IsFinite(Pull)||Pull<0.||Pull*Pull>=2.||D.Moons.IsEmpty())return EFate::Blocked;
    // Test first passage before the assisted circular capture. A trajectory
    // through the surface deposits the whole cluster, even if it starts breaking up.
    const double Q=Near();
    if(Q<=1.+D.Moons.Last().RadiusRatio)return EFate::Impact;
    if(Q<=Fields.BreakRadii)return EFate::Ring;
    if(Orbit()<Fields.MinOrbitRadii||Orbit()>Fields.MaxOrbitRadii)return EFate::Blocked;
    for(const auto& Other:D.Moons){
        if(Other.DiskMass>0.)continue;
        if(Other.OrbitRadii>=FMath::Min(Fields.SlingRadii,Q)-Fields.ClearanceRadii&&
           Other.OrbitRadii<=FMath::Max(Fields.SlingRadii,Q)+Fields.ClearanceRadii)return EFate::Blocked;
    }
    return EFate::Orbit;
}

// Starting at apoapsis. Present the last part of the fall in slow motion
// by stepping in eccentric anomaly, with the world clock following Kepler.
FVector FSling::Inbound(const FOrbitRecipe& D,double T,double* Days) const
{
    const double A=.5*(Fields.SlingRadii+Near()),E=1.-Pull*Pull;
    const double Stop=FMath::Max(Near(),1.+Cargo.RadiusRatio);
    const double Arc=T*FMath::Acos(FMath::Clamp((Stop/A-1.)/E,-1.,1.));
    const double U=A*(FMath::Cos(Arc)+E),V=A*FMath::Sqrt(1.-E*E)*FMath::Sin(Arc);
    if(Days)*Days=Period(A,FMath::Pow(Cargo.RadiusRatio,3.))*(Arc+E*FMath::Sin(Arc))/(2.*UE_DOUBLE_PI);
    const double Tilt=D.InclinationDeg+Cargo.InclinationDeg;
    return U*Aurum::Ellipse(1.,0.,Tilt,Fields.StartDeg)+V*Aurum::Ellipse(1.,0.,Tilt,Fields.StartDeg+90.);
}

void FSling::ResolveMiss(AGenesis& P)
{
    auto& S=*P.Birth;
    auto& Host=S.Cloud.Worlds[S.Target];
    const auto Contact=Inbound(Host,1.).GetSafeNormal();
    auto& Remains=Host.Debris;
    Remains.Mass=Mass;Remains.Ice=Ice;Remains.Date=P.SystemDays;
    Remains.Site=P.Poses[S.Target].Orientation.UnrotateVector(Contact);
    Host.Moons.Pop();
    if(Fate==EFate::Ring){
        Remains.RingRadius=Near();
    }else{
        Remains.BasinChord=Cargo.RadiusRatio*Fields.BasinPerMoon;
        const double R=Host.RadiusKm*1000.;
        SurveyLife(P,Remains);
        Host.RadiusKm=Aurum::Encounter(R,R*Cargo.RadiusRatio,0.).FinalRadius/1000.;
    }
    P.ReleaseSatellites();
    P.SolarWorlds[S.Target]=Host;
    P.ApplyWorld(S.Target);
    P.Ranges.Remove(S.Target);
    Stage=Ground?EStage::Flood:EStage::Breakup;Clock=0.;
    if(P.InSystem)P.BuildGlobe(S.Target);
    else {P.Clear();P.Migration.Reset();}
    P.SetDay(Remains.Date);
    UE_LOG(LogTemp,Display,TEXT("Moon remnant %s host=%s day=%.5f peri_R=%.5f mass=%.5f ice=%.5f basin_km=%.2f ring_R=%.5f moons=%d"),
        Fate==EFate::Impact?TEXT("impact"):TEXT("ring"),*Host.Name,Remains.Date,Near(),Mass,Ice,
        Remains.BasinChord*Host.RadiusKm,Remains.RingRadius,Host.Moons.Num());
}

static FVector RingPole(const AGenesis& P,int I)
{
    const FVector Pole=FQuat(FVector::RightVector,FMath::DegreesToRadians(P.SolarWorlds[I].InclinationDeg)).RotateVector(FVector::UpVector);
    return P.Poses[I].Orientation.UnrotateVector(Pole);
}

static FVector Lookout(AGenesis& P,EFate Fate)
{
    const auto& R=P.SolarWorlds[P.ActiveWorld].Debris;
    const bool Ring=Fate==EFate::Ring;
    const auto Pole=Ring?RingPole(P,P.ActiveWorld):R.Site;
    const auto Base=FVector::VectorPlaneProject(P.Light,Pole).GetSafeNormal(UE_SMALL_NUMBER,FVector::ForwardVector);
    const double Incline=Ring?90.-Fields.RingViewLatitudeDeg:
        FMath::RadiansToDegrees(2.*FMath::Asin(.5*R.BasinChord*Fields.ViewRimFraction));
    FVector Best=Pole;
    double Score=-DBL_MAX;
    for(int Side:{1,-1}){
        if(!Ring&&Side<0)continue;
        for(int K=0;K<180;K++){
            const FVector Axis=(Pole*Side).RotateAngleAxis(Incline,Base.RotateAngleAxis(2.*K,Pole));
            auto S=P.Sample(Axis);
            const double Sun=Axis|P.Light;
            const double Merit=Ring? -FMath::Abs(Sun-.04)+(S.Height>0?.35:0.)+.15*S.Rain : Sun;
            if(Merit>Score){Score=Merit;Best=Axis;}
        }
    }
    return Best;
}

void FSling::FrameDebris(AGenesis& P,double Down) const
{
    const auto& Debris=P.SolarWorlds[P.ActiveWorld].Debris;
    const bool Ring=Debris.RingRadius>0.;
    const auto Pole=Ring?RingPole(P,P.ActiveWorld):Debris.Site;
    const auto Along=FVector::VectorPlaneProject(Shore,Pole).GetSafeNormal();
    const auto Target=Ring?Along*Debris.RingRadius:Debris.Site;
    const auto N=FVector::VectorPlaneProject(FVector::UpVector,Shore).GetSafeNormal();
    const double Blend=FMath::SmoothStep(.24,1.,Down);
    P.Axis=Shore;
    P.Altitude=P.Requested=FMath::Exp(FMath::Lerp(FMath::Loge(P.OrbitHeight()),
        FMath::Loge(Ring?Fields.RingViewHeightM:Fields.CraterViewHeightM),Down));
    P.Heading=Blend*FMath::RadiansToDegrees(FMath::Atan2(Target|(Shore^N),Target|N));
    const double Elevation=FMath::RadiansToDegrees(FMath::Asin((Target-Shore).GetSafeNormal()|Shore));
    P.PitchOffset=Blend*(90.+(Ring?Elevation-Fields.RingLookDownDeg:-Fields.CraterLookDownDeg))-P.BasePitch();
}
bool FSling::Release(AGenesis& P,bool FromGround)
{
    auto& S=*P.Birth;
    auto& D=S.Cloud.Worlds[S.Target];
    if(Stage!=EStage::Aim)return false;
    Fate=Predict(D);
    if(Fate==EFate::Blocked||(FromGround&&Fate!=EFate::Impact))return false;
    Ground=FromGround;
    auto& M=D.Moons.Last();
    Cargo=M;
    if(Miss()){
        StartDay=P.SystemDays;S.Paused=false;
        Stage=EStage::Fall;Clock=0.;Drawing=false;
        P.SetDay(StartDay);
        if(Ground){
            P.CloseSystem(S.Target);
            SelectCoast(P);
            Witness(P,0.);
        }
        return true;
    }
    M.OrbitRadii=Orbit();
    M.PeriodDays=Period(M.OrbitRadii,Mass/S.Cloud.Zones[S.Target].Total);
    M.InitialDeg=Fields.StartDeg-360.*P.SystemDays/M.PeriodDays;
    P.SolarWorlds[S.Target]=D;
    StartDay=P.SystemDays;S.Paused=false;
    Stage=EStage::Orbit;Clock=0.;Drawing=false;
    P.SetDay(StartDay);
    UE_LOG(LogTemp,Display,TEXT("Moon cast %s -> %s mass=%.5f ice=%.5f radius_ratio=%.5f pull=%.3f orbit_R=%.4f days=%.5f"),
        *M.Name,*D.Name,Mass,Ice,M.RadiusRatio,Pull,M.OrbitRadii,M.PeriodDays);
    return true;
}
void FSling::Cancel(AGenesis& P)
{
    if(!Active())return;
    auto& S=*P.Birth;
    if(Ground){
        P.Ranges.Remove(S.Target);
        Ground=false;
    }
    Stage=EStage::Idle;
    P.Camera->GetCameraComponent()->SetFieldOfView(Aurum::SkyRules.NormalFieldDeg);
    if(!P.InSystem)P.OpenSystem();
    S.Cloud.Sculpting=true;
    if(!P.Dust)P.SeekBirth(Brush.Epoch*Rules.ApproachAt);
    P.ReleaseSatellites();
    S.Hand.Restore(P,false);
    P.ApplyWorld(S.Target);P.BuildGlobe(S.Target);
    S.Cloud.Sculpting=false;
    S.Hand.Open(P);
}

static constexpr double AtSling=Rules.ApproachAt+(Rules.OrbitAt-Rules.ApproachAt)*Fields.Zoom;
void FSling::Advance(AGenesis& P,double Dt)
{
    auto& S=*P.Birth;
    if(!Active()||Stage==EStage::Aim||S.Paused)return;
    Clock+=Dt;
    if(Ground){AdvanceSurface(P);return;}
    if(Stage==EStage::Transfer){
        const double T=FMath::SmoothStep(0.,Fields.TransferS,Clock);
        P.SeekBirth(FMath::Lerp(Brush.Epoch*Rules.ApproachAt,AtSling,T));
        if(Clock>=Fields.TransferS){
            Stage=EStage::Aim;Clock=0.;S.Paused=true;
        }
    }else if(Stage==EStage::Fall){
        const double T=FMath::Min(1.,Clock/Fields.FallS);
        P.Camera->GetCameraComponent()->SetFieldOfView(FMath::Lerp(Aurum::SkyRules.NormalFieldDeg,Fields.EncounterFovDeg,FMath::SmoothStep(0.,.92,T)));
        double Days;
        Inbound(P.SolarWorlds[S.Target],T,&Days);
        P.SetDay(StartDay+Days);
        if(T>=1.)ResolveMiss(P);
    }else if(Stage==EStage::Breakup){
        P.PositionGlobes();
        if(Unfold()>=1.){
            Stage=EStage::Dive;Clock=0.;
            Shore=Lookout(P,Fate);P.Axis=Shore;
        }
    }else if(Stage==EStage::Vista){
        const double U=FMath::SmoothStep(0.,Fields.VistaS,Clock);
        if(!P.ReducedMotion)P.Heading=ArrivalHeading+Fields.VistaPanDeg*U;
        P.SetDay(P.SolarWorlds[S.Target].Debris.Date+Fields.VistaSpanDays*U);
        P.Refresh();
        if(Clock<Fields.VistaS)return;
        Stage=EStage::Idle;S.Landed=true;S.Hand.Undo.Reset();P.Forming=P.Flying=false;
    }else if(Stage==EStage::Orbit){
        const double T=FMath::Min(1.,Clock/Fields.SweepS);
        P.SetDay(StartDay+T*Fields.Revolutions*P.SolarWorlds[S.Target].Moons.Last().PeriodDays);
        if(T>=1.){
            Stage=EStage::Dive;Clock=0.;
            const double HalfSpan=.5*Aurum::SkyRules.ShoreRotation*FMath::Abs(P.SolarWorlds[S.Target].SpinHours)/24.;
            if(!P.FindShore(P.SystemDays+HalfSpan,Shore,CoastSpan)){
                CoastSpan=0.;Shore=P.HomeAxis;
            }
            P.Axis=Shore;
        }
    }else if(Stage==EStage::Dive){
        const double T=FMath::Min(1.,Clock/Fields.DiveS);
        const double MapPart=Fields.DiveMapFraction;
        if(Miss())P.Camera->GetCameraComponent()->SetFieldOfView(FMath::Lerp(Fields.EncounterFovDeg,Aurum::SkyRules.NormalFieldDeg,FMath::SmoothStep(0.,MapPart,T)));
        if(P.InSystem){
            P.Axis=Shore;
            P.SetApproach(FMath::Lerp(Fields.Zoom,1.,FMath::SmoothStep(0.,MapPart,T)));
        }
        if(P.InSystem)return;
        const double Down=FMath::SmoothStep(MapPart,1.,T);
        P.FilmTime=Down;
        if(Miss())FrameDebris(P,Down);
        else if(CoastSpan>0.){
            P.Axis=Shore;
            P.Altitude=P.Requested=FMath::Exp(FMath::Lerp(FMath::Loge(P.OrbitHeight()),FMath::Loge(Aurum::SkyRules.ShoreAltitudeM),Down));
            const FVector Aim=P.ShoreAim();
            const auto North=FVector::VectorPlaneProject(FVector::UpVector,Shore).GetSafeNormal();
            const double Turn=FMath::SmoothStep(.35,1.,Down);
            P.Heading=Turn*FMath::RadiansToDegrees(FMath::Atan2(Aim|(Shore^North),Aim|North));
            P.PitchOffset=Turn*(90.+FMath::RadiansToDegrees(FMath::Asin(Aim|Shore)))-P.BasePitch();
        }else P.Route(Down);
        P.Refresh();
        if(T>=1.){
            if(Miss()){
                Stage=EStage::Vista;Clock=0.;ArrivalHeading=P.Heading;
                UE_LOG(LogTemp,Display,TEXT("Remnant vista world=%d altitude_m=%.1f height_m=%.2f scar=%.4f"),
                    P.ActiveWorld,P.Altitude,P.Here.Height,P.Here.Scar);
                return;
            }
            Stage=EStage::Idle;S.Landed=true;S.Hand.Undo.Reset();
            P.Forming=P.Flying=false;
            if(CoastSpan>0.){
                P.SetDay(P.SystemDays+CoastSpan*.5);
                if(P.WatchHeavens(Aurum::EView::Shore))return;
            }
            P.CelestialNotice=TEXT("No liquid shore on this world");
        }
    }
}

void FSling::Input(AGenesis& P,APlayerController& PC,double Dt)
{
    auto Key=[&](FKey K){return P.UIPressed(PC,K);};
    if(Stage==EStage::Vista&&Key(EKeys::Enter)){Clock=Fields.VistaS;P.Birth->Paused=false;}
    auto& S=*P.Birth;
    if(Key(EKeys::Escape)||Key(EKeys::Gamepad_FaceButton_Right)){Cancel(P);return;}
    const bool Action=Key(EKeys::SpaceBar)||Key(EKeys::Gamepad_FaceButton_Bottom);
    if(Stage==EStage::Aim){
        const int Step=int(Key(EKeys::Right)||Key(EKeys::MouseScrollUp)||Key(EKeys::Gamepad_DPad_Right))-
            int(Key(EKeys::Left)||Key(EKeys::MouseScrollDown)||Key(EKeys::Gamepad_DPad_Left));
        Pull=FMath::Clamp(Pull+Fields.PullStep*Step,0.,Fields.MaxPull);
        if(Key(EKeys::F)||Key(EKeys::Gamepad_FaceButton_Top)){Release(P,true);return;}
        float X=0,Y=0;int W,H;PC.GetViewportSize(W,H);
        if(PC.GetMousePosition(X,Y)&&H>0){
            if(Key(EKeys::LeftMouseButton)){Anchor=FVector2D(X,Y);Drawing=true;}
            if(Drawing){
                Pull=FMath::Min(Fields.MaxPull,(Anchor-FVector2D(X,Y)).Size()/(Fields.DragHeight*H));
                if(!PC.IsInputKeyDown(EKeys::LeftMouseButton)){
                    Drawing=false;
                    Release(P);
                }
            }
        }else Drawing=false;
        if(Action)Release(P);
        return;
    }
    if(Action)S.Paused=!S.Paused;
    Advance(P,FMath::Min(Dt,Brush.MaxFrameS));
}

void FSling::Draw(AGenesis& P,Illumination::FSheet& UI) const
{
    using namespace Illumination;
    if(Ground){DrawSurface(P,UI);return;}
    const auto& S=*P.Birth;
    const auto& D=P.SolarWorlds[S.Target];
    const auto& M=Miss()?Cargo:D.Moons.Last();
    const bool Aim=Stage==EStage::Aim;
    const auto Outcome=Aim?Predict(D):Stage==EStage::Transfer?EFate::Orbit:Fate;
    const bool Safe=Outcome==EFate::Orbit,Ring=Outcome==EFate::Ring,Hit=Outcome==EFate::Impact;
    const bool InboundShot=Stage==EStage::Fall;
    const bool After=Miss()&&!InboundShot;
    const auto Tint=Safe?Aqua:Ring?Gold:Rose;
    const float L=Theme.Margin;
    UI.Card(L,L,324,115,Gold);
    UI.Icon(EGlyph::Moon,L+39,L+56,43,Gold);
    UI.Text(TEXT("D A Y   Z E R O    /    M O O N"),L+76,L+25,Theme.Caption,Gold);
    UI.Text(M.Name+TEXT("   /   ")+D.Name,L+76,L+56,Theme.Head,Ivory,0,229);
    UI.Text(FString::Printf(TEXT("Radius  %.0f km    /    %.0f%% ice"),M.RadiusRatio*SourceRadiusKm,100.*Ice/Mass),
        L+76,L+88,Theme.Small,Slate,0,232);
    const float R=UI.W-L-300;
    UI.Card(R,L,300,115,Tint);
    const bool Dive=Stage==EStage::Dive;
    const FString Caption=Ring?(Aim?TEXT("TIDAL BREAKUP"):InboundShot?TEXT("GRAZING PASS"):Dive?TEXT("BENEATH THE RINGS"):TEXT("DEBRIS RING")):
        Hit?(Aim?TEXT("ON COLLISION COURSE"):InboundShot?TEXT("FINAL APPROACH"):Dive?TEXT("TO THE IMPACT RIM"):TEXT("IMPACT BASIN")):
        Aim?TEXT("TANGENTIAL LAUNCH"):Stage==EStage::Transfer?TEXT("CONDENSING"):
        Dive?(CoastSpan>0.?TEXT("TO THE SHORE"):TEXT("TO THE SURFACE")):TEXT("ORBIT CAPTURED");
    UI.Text(Caption,R+21,L+24,Theme.Caption,Tint);
    const double Radii=Ring||Hit?Near():Aim?Orbit():M.OrbitRadii;
    const FString Value=Hit&&After?FString::Printf(TEXT("%.0f km radius"),D.Debris.BasinChord*D.RadiusKm):
        FString::Printf(TEXT("%.2f  planet radii"),Radii);
    UI.Text(Value,R+20,L+56,25,Ivory);
    const FString Sub=Ring?(After?TEXT("Ice and rock in orbit"):TEXT("Closest approach   /   Ring")):
        Hit?(After?TEXT("Raised rim and ejecta"):TEXT("Closest approach   /   Impact")):
        Aim?(Safe?TEXT("Within capture range"):Pull*Pull>=2.?TEXT("Escape trajectory"):TEXT("Outside capture range")):
        FString::Printf(TEXT("Orbital period    %.2f days"),M.PeriodDays);
    UI.Text(Sub,R+21,L+88,Theme.Small,Tint);
    if(Aim||Stage==EStage::Orbit){
        const double F=.5*UI.W/FMath::Tan(FMath::DegreesToRadians(.5*P.Camera->GetCameraComponent()->FieldOfView));
        auto Project=[&](FVector V){return FVector2D(UI.W*.5+F*V.Y/V.X,UI.H*.5-F*V.Z/V.X);};
        const auto Host=P.BodyCenters[S.Target];
        const double Size=P.BodyRadii[S.Target];
        const FVector2D Mid=Project(Host);
        const double Rpx=F*Size/Host.X;
        FVector2D Previous=Mid;
        for(int K=0;K<=120;K++){
            const auto Unit=Aurum::Ellipse(1.,0.,D.InclinationDeg+M.InclinationDeg,K*3.);
            FVector Route=Unit*AGenesis::MoonDisplayRadii(Radii,P.Zoom);
            if(Ring||Hit){
                auto Preview=*this;
                Preview.Cargo=M;
                Route=Preview.Inbound(D,K/120.);
                Route=Preview.MapFall(Route,M.RadiusRatio,P.Zoom);
            }
            const auto Offset=P.MapRotation.RotateVector(Route*Size);
            const auto Next=Project(Host+Offset);
            if(K&&K%3!=0&&(Offset.X<0.||(Next-Mid).Size()>Rpx+4.))
                UI.Line(Previous.X,Previous.Y,Next.X,Next.Y,Tint.CopyWithNewOpacity(.72f),1.55f);
            Previous=Next;
        }
        const auto Ball=Project(Host+P.MoonOffset(S.Target,D.Moons.Num()-1));
        if((Ball-Mid).Size()>Rpx||P.MoonOffset(S.Target,D.Moons.Num()-1).X<0.)
            for(int K=0;K<4;K++)UI.Arc(Ball.X,Ball.Y,Rpx*M.RadiusRatio+9,90*K+14,90*K+70,Gold,2.);
        if(Aim){
            // Show the drawn sling on the same axis as the pull gauge.
            const double Stretch=Pull/Fields.MaxPull;
            const float Gap=Rpx*M.RadiusRatio+12;
            const float Tip=Ball.Y-Gap-Stretch*UI.H*.17;
            for(float Side:{-1.f,1.f}){
                UI.Line(Ball.X+Side*Gap,Ball.Y,Ball.X,Tip,Tint.CopyWithNewOpacity(.24f),5.f);
                UI.Line(Ball.X+Side*Gap,Ball.Y,Ball.X,Tip,Tint,1.6f);
                UI.Line(Ball.X+Side*7,Ball.Y+Gap+9,Ball.X,Ball.Y+Gap+18,Tint,2.f);
            }
            UI.Arc(Ball.X,Tip,5,0,360,Gold,2.);
            const float X=UI.W*.5f-215,Y=UI.H-199;
            UI.Card(X,Y,430,101,Tint);
            UI.Text(TEXT("Pull back and release to sling"),X+20,Y+23,Theme.Body,Ivory);
            UI.Text(FString::Printf(TEXT("%.0f%%"),100.*Pull),X+410,Y+23,Theme.Body,Tint,1);
            const float W=390;
            UI.Rect(X+20,Y+48,W,7,Slate.CopyWithNewOpacity(.38f));
            auto Sample=*this;
            for(int K=0;K<130;K++){
                Sample.Pull=Fields.MaxPull*(K+.5)/130.;
                const auto Choice=Sample.Predict(D);
                if(Choice!=EFate::Blocked)UI.Rect(X+20+K*3,Y+48,3,7,Choice==EFate::Impact?Rose:Choice==EFate::Ring?Gold:Aqua);
            }
            UI.Rect(X+18+W*Pull/Fields.MaxPull,Y+42,4,19,Ivory);
            UI.Text(TEXT("Impact     /     Ring     /     Stable orbit"),X+20,Y+78,Theme.Small,Slate);
            if(Predict(D)==EFate::Impact)
                UI.Dock({{TEXT("Left"),TEXT("Less")},{TEXT("Right"),TEXT("More")},{TEXT("F"),TEXT("Watch from coast")},{TEXT("Space"),TEXT("Orbit view")},{TEXT("Esc"),TEXT("Return dust")}});
            else UI.Dock({{TEXT("Left"),TEXT("Less")},{TEXT("Right"),TEXT("More")},{TEXT("Space"),TEXT("Launch")},{TEXT("Esc"),TEXT("Return dust")}});
            return;
        }
    }
    if(Stage==EStage::Vista){
        UI.Dock({{TEXT("Enter"),TEXT("Explore")},{TEXT("Space"),S.Paused?TEXT("Resume"):TEXT("Pause")},{TEXT("Esc"),TEXT("Return dust")}});
        return;
    }
    UI.Dock({{TEXT("Space"),S.Paused?TEXT("Resume"):TEXT("Pause")},{TEXT("Esc"),TEXT("Return dust")}});
}
}
