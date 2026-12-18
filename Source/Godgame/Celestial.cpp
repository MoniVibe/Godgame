#include "Genesis.h"
#include "Camera/CameraActor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace Celestial
{
static double LogDistance(double A,double B,double T)
{
    return FMath::Exp(FMath::Lerp(FMath::Loge(A),FMath::Loge(B),T));
}
static FVector Bend(FVector A,FVector B,double T)
{
    const FQuat Turn=FQuat::FindBetweenNormals(A.GetSafeNormal(),B.GetSafeNormal());
    return FQuat::Slerp(FQuat::Identity,Turn,T).RotateVector(A.GetSafeNormal())*LogDistance(A.Size(),B.Size(),T);
}
static FQuat Face(FVector D)
{
    return FRotationMatrix::MakeFromXZ(D,FVector::UpVector).ToQuat();
}
static FLinearColor RGB(FVector V){return FLinearColor(V.X,V.Y,V.Z);}
static void Globe(UProceduralMeshComponent* Mesh,FVector Offset,FQuat Rotation,double Radius,FVector Solar)
{
    const double Scale=Rules.ShellDistance/FMath::Max(1.,Offset.Size()+Radius);
    const auto Centre=Offset*Scale;
    const double Size=Radius*Scale;
    Mesh->SetVisibility(Size>.15);
    if(!Mesh->IsVisible())return;
    Mesh->SetWorldTransform(FTransform(Rotation,Centre,FVector(Size)));
    auto* Mat=CastChecked<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
    Mat->SetVectorParameterValue(TEXT("Centre"),RGB(Centre));
    Mat->SetVectorParameterValue(TEXT("Weather"),FLinearColor(Scale,0,Size));
    Mat->SetVectorParameterValue(TEXT("Solar"),RGB(Solar));
}
}

bool AGenesis::TravelTo(Strata::EBody Kind,bool Direct)
{
    using namespace Celestial;
    if(VisitSite||!Poses.IsValidIndex(ActiveWorld)||!Mines.Open(*this,Kind))return false;
    const auto& Site=*Mines.Section.Site;
    if(Site.Body.Gas())return true;
    Flying=false;PanVelocity=TravelVelocity=HeadingDebt=PitchDebt=0;
    VisitSite=MakeShared<FVisit>();
    auto& V=*VisitSite;
    V.Kind=Kind;V.ReturnAxis=Axis;V.ReturnHeight=Altitude;V.ReturnHeading=Heading;
    V.ReturnPitch=PitchOffset;V.ReturnLight=Light;V.StartView=Camera->GetActorQuat();
    V.HostRadius=Radius();V.HomePlot=Plot;
    Crust=Acquire();Crust->ClearAllMeshSections();Crust->SetVisibility(false);
    const auto& Pose=Poses[ActiveWorld];
    V.Star=Pose.Orientation.UnrotateVector(-Pose.AU)*Rules.AUtoM;
    V.ExitPoint=Axis*FMath::Max(EyeMetres.Size(),V.HostRadius*Rules.DepartureRadii);
    V.Waypoint=V.ExitPoint;
    V.HomeMoon=FVector::ZeroVector;
    const auto& Moons=SolarWorlds[ActiveWorld].Moons;
    if(V.Remote()&&Moons.Num()){
        V.MoonSlot=Mines.MoonIndex%Moons.Num();
        V.HomeMoon=MoonOffset(ActiveWorld,V.MoonSlot);
        V.MoonRadius=V.HostRadius*Moons[V.MoonSlot].RadiusRatio;
        const FVector Radial=V.HomeMoon.GetSafeNormal();
        const FVector Side=(Radial^FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
        V.Waypoint=V.HomeMoon+(-Radial+Side).GetSafeNormal()*V.MoonRadius*Rules.FlybyRadii;
        PositionSatellites();
    }
    if(V.Rock()){
        V.Origin=Pose.Orientation.UnrotateVector(Site.Body.OrbitAU-Pose.AU)*Rules.AUtoM;
        V.Normal=(V.Origin-V.Star).GetSafeNormal();
        V.Anchor=V.Normal*(Strata::H*Strata::Rules.CellM*.5);
    }else if(V.Remote()){
        V.Origin=V.HomeMoon;
        V.BodyToHost=FRotationMatrix::MakeFromXZ(-V.HomeMoon.GetSafeNormal(),FVector::UpVector).ToQuat();
        const auto Sunshine=V.BodyToHost.UnrotateVector((V.Star-V.Origin).GetSafeNormal());
        V.Normal=(Sunshine+FVector(.68,.32,.21)).GetSafeNormal();
    }else V.Normal=Site.Normal;
    V.Frame=V.Remote()?FRotationMatrix::MakeFromZ(V.Normal).ToQuat():
        FRotationMatrix::MakeFromZX(V.Normal,Site.Across).ToQuat();
    V.Sun=V.Frame.UnrotateVector(V.Remote()?V.BodyToHost.UnrotateVector((V.Star-V.Origin).GetSafeNormal()):Light);
    V.Place(*this,Direct||!V.Remote()||ReducedMotion?1.:0.);
    return true;
}

void AGenesis::LeaveBody()
{
    if(!VisitSite)return;
    auto V=MoveTemp(VisitSite);
    Crust->DestroyComponent();Crust=nullptr;
    ReleaseGlobes();ReleaseSatellites();Clear();
    ApplyWorld(ActiveWorld);
    Axis=V->ReturnAxis;Altitude=Requested=V->ReturnHeight;Light=V->ReturnLight;
    Heading=V->ReturnHeading;PitchOffset=V->ReturnPitch;Plot=V->HomePlot;
    const bool Rebuild=Mines.Dirty;
    CloseMine();
    if(!Rebuild)Refresh();
}

namespace Celestial
{
void FVisit::Place(AGenesis& P,double T)
{
    Transfer=FMath::Clamp(T,0.,1.);
    if(Remote()&&T<Rules.LiftEnd){
        const double U=FMath::SmoothStep(0.,Rules.LiftEnd,T);
        P.Altitude=P.Requested=LogDistance(ReturnHeight,FMath::Max(ReturnHeight,ExitPoint.Size()-HostRadius),U);
        P.Refresh();
        P.Camera->SetActorRotation(FQuat::Slerp(StartView,Face(-ReturnAxis),U));
        return;
    }
    if(!Departed){
        Departed=true;
        if(Remote()){
            P.GlobeMeshes.SetNum(P.States.Num());P.BuildGlobe(P.ActiveWorld,true);
            auto* Mat=CastChecked<UMaterialInstanceDynamic>(P.GlobeMeshes[P.ActiveWorld]->GetMaterial(0));
            P.BindSky(Mat,P.ActiveWorld);
            for(auto Mesh:P.MoonMeshes)Mesh->SetVisibility(false);
        }
        P.Clear();
    }
    const double Along=FMath::SmoothStep(Rules.LiftEnd,Rules.Flyby,T);
    const FVector Delta=HomeMoon.IsNearlyZero()?Origin:HomeMoon;
    FVector Route=ExitPoint;
    if(!HomeMoon.IsNearlyZero()){
        // Change reference at the midpoint so the final metres of the flyby
        // get screen time even when the moon orbits far from the planet.
        const auto Midway=HomeMoon*.5;
        const double Switch=FMath::Lerp(Rules.LiftEnd,Rules.Flyby,Rules.DepartureFraction);
        Route=T<Switch?Bend(ExitPoint,Midway,FMath::SmoothStep(Rules.LiftEnd,Switch,T)):
            HomeMoon+Bend(-Midway,Waypoint-HomeMoon,FMath::SmoothStep(Switch,Rules.Flyby-Rules.FlybyHold,T));
    }
    const FQuat Heading=FQuat::Slerp(Face(-ReturnAxis),Face(Delta-Route),FMath::SmoothStep(0.,.47,Along));
    if(T<Rules.Flyby){
        Eye=Route;View=Heading;
        Show(P);return;
    }
    if(!Streaming){
        Streaming=true;
        if(Remote()&&!Rock()){
            Airless=true;
            P.Seed=int32(P.Mines.Section.Site->Body.Seed);
            Relief.Emplace(uint32(P.Seed));
            P.RadiusKm=MoonRadius*(1.-Rules.MoonDatum)/1000.;
            P.MoonMeshes[MoonSlot]->SetVisibility(false);
        }
        if(!Rock()){
            const auto Ground=P.Sample(Normal);
            Anchor=Normal*(P.Radius()+Ground.SurfaceHeight()+Ground.CutM);
        }
        Rebuild(P);
    }
    const double Approach=FMath::SmoothStep(Rules.Flyby,Rules.OrbitStart,T);
    const double Orbit=FMath::SmoothStep(Rules.OrbitStart,Rules.Hover,T);
    const double Zoom=FMath::SmoothStep(Rules.Hover,1.,T);
    const auto ToSite=(BodyToHost*Frame).Inverse();
    const FVector Initial=ToSite.RotateVector(Waypoint-Origin);
    const FVector Offset=Frame.UnrotateVector(Anchor);
    FVector Right=FVector::RightVector;
    if(Rock()){
        const auto Angle=FRotator(FMath::Lerp(Rules.OrbitPitchDeg,90.,Zoom),
            (Orbit-1.)*Rules.OrbitSweepDeg-90.,0.);
        Right=-Angle.Quaternion().GetAxisY();
        const FVector OrbitEye=Angle.Vector()*FMath::Lerp(Rules.RockOrbitM,Offset.Z+Rules.LandingM,Zoom);
        Eye=Bend(Initial,OrbitEye,Approach)-Offset;
    }else{
        const double Landing=FMath::SmoothStep(Rules.OrbitStart,1.,T);
        const double Height=Remote()?LogDistance(Initial.Size()-Offset.Z,Rules.LandingM,Landing):Rules.LandingM;
        Eye=Bend(Initial,FVector::UpVector*(Offset.Z+Height),Approach).GetSafeNormal()*(Offset.Z+Height)-Offset;
    }
    const auto Look=FRotationMatrix::MakeFromXY(-(Eye+Offset),Right).ToQuat();
    View=FQuat::Slerp(ToSite*Heading,Look,FMath::SmoothStep(0.,.48,Approach));
    Show(P);
}

void FVisit::Show(AGenesis& P)
{
    const FVector Local=Streaming?Anchor+Frame.RotateVector(Eye):Eye;
    const FVector Host=Streaming?Origin+BodyToHost.RotateVector(Local):Eye;
    P.Camera->SetActorRotation(Streaming?Frame*View:View);
    const FQuat Rotation=Streaming?BodyToHost.Inverse():FQuat::Identity;
    P.Light=Remote()?Rotation.RotateVector((Star-Host).GetSafeNormal()):ReturnLight;
    if(Remote()){
        Globe(P.GlobeMeshes[P.ActiveWorld],Rotation.RotateVector(-Host),Rotation,HostRadius,Rotation.RotateVector(ReturnLight));
        if(!HomeMoon.IsNearlyZero()&&!Airless){
            const auto Rot=FRotationMatrix::MakeFromXZ(-HomeMoon.GetSafeNormal(),FVector::UpVector).ToQuat();
            Globe(P.MoonMeshes[MoonSlot],HomeMoon-Host,Rot,MoonRadius,ReturnLight);
        }
    }
    P.EyeMetres=Local;
    P.Axis=Local.GetSafeNormal(UE_SMALL_NUMBER,Normal);
    const bool Surface=Streaming&&!Rock();
    if(Surface)P.Here=P.Sample(P.Axis);
    P.Altitude=P.Requested=Surface?FMath::Max(P.FloorMetres,Local.Size()-P.Radius()-P.Here.SurfaceHeight()):Local.Size();
    P.DrawScale=100./FMath::Max(1.,P.Altitude/650.);
    P.BindSky(P.Air,Remote()?-1:P.ActiveWorld);
    P.Air->SetVectorParameterValue(TEXT("Solar"),RGB(P.Light));
    P.Air->SetVectorParameterValue(TEXT("Centre"),RGB(Surface?-Local*P.DrawScale:FVector(0,0,-1.e7)));
    P.Air->SetVectorParameterValue(TEXT("Weather"),FLinearColor(P.DrawScale,Remote()?0.:FMath::Exp(-P.Altitude/33000.),
        Surface?P.Radius()*P.DrawScale:1.));
    P.Sky->SetWorldScale3D(FVector(Surface?(P.Altitude+P.Radius()*2.8)*P.DrawScale:Rules.ShellDistance*2));
    if(Surface&&!Local.Equals(P.LastEye,.00001)){
        P.LastEye=Local;
        P.StreamTerrain();
        if(!Remote())P.UpdateShade();
    }
    P.Crust->SetVisibility(Streaming&&Eye.Size()<Rules.MaxRangeM);
    if(P.Crust->IsVisible()){
        P.Crust->SetWorldTransform(FTransform(Frame,-Frame.RotateVector(Eye)*P.DrawScale,FVector(P.DrawScale)));
        const auto Hit=Cast(Eye,View.GetAxisX(),Rules.ProbeReachM);
        Range=Hit.Distance;Selected=Hit.Cell;
    }else Selected=INDEX_NONE;
}

bool FVisit::Dig(AGenesis& P)
{
    const auto Hit=Cast(Eye,View.GetAxisX(),Rules.ProbeReachM);
    if(!P.Mines.Excavate(Hit.Cell))return false;
    Rebuild(P);
    return true;
}

void FVisit::Step(AGenesis& P,double Dt)
{
    if(Transfer<1.){
        if(!Paused)Place(P,FMath::Min(1.,Transfer+Dt/Rules.TransferS));
        return;
    }
    if(!Boring)return;
    const auto Forward=View.GetAxisX();
    const auto Hit=Cast(Eye,Forward,Rules.ProbeReachM);
    if(Hit.Cell>=0&&Hit.Distance<Rules.DrillLeadM&&!Dig(P)){Boring=false;return;}
    const double Advance=FMath::Min(Dt,.1)*Rules.BoreMps;
    BoreTime+=Advance;
    if(!Move(P,Forward*Advance)||BoreTime>Rules.ProbeReachM||
        Eye.Z<-(Strata::H*Strata::Rules.CellM+Rules.ExitM))Boring=false;
    Show(P);
}
}

void AGenesis::TickBody(APlayerController& PC,float Dt)
{
    using Strata::EBody;
    auto& V=*VisitSite;
    auto Key=[&](FKey K){return UIPressed(PC,K);};
    if(Key(EKeys::Tab)){LeaveBody();OpenSystem();return;}
    if(Key(EKeys::Escape)&&!V.Chart){LeaveBody();return;}
    if(V.Transfer<1.){
        if(Key(EKeys::Enter))V.Place(*this,1.);
        else if(Key(EKeys::SpaceBar))V.Paused=!V.Paused;
        V.Step(*this,Dt);return;
    }
    if(Key(EKeys::C)||(Key(EKeys::N)&&V.Remote())){
        auto Kind=V.Kind;
        if(Key(EKeys::C)){
            Kind=EBody(int(Kind)+1);
            if(Kind==EBody::Moon&&!SolarWorlds[ActiveWorld].Moons.Num())Kind=EBody::Belt;
            if(Kind==EBody::Belt&&!BeltCount)Kind=EBody::Corona;
        }else if(V.Rock())++Mines.BeltIndex;
        else ++Mines.MoonIndex;
        LeaveBody();TravelTo(Kind,true);return;
    }
    if(V.Chart){
        const int Count=Mines.Section.Site->Removed.Num();
        TickMine(PC,Dt);
        if(Count!=Mines.Section.Site->Removed.Num()){
            V.Rebuild(*this);
            if(Count>Mines.Section.Site->Removed.Num())V.Place(*this,1.);
            else V.Show(*this);
        }
        if(!V.Chart)Mines.Section.Route.Reset();
        return;
    }
    if(Key(EKeys::M)&&!CleanView){
        V.Chart=true;V.Boring=false;
        if(V.Selected>=0)Mines.Section.Aim(V.Selected);
        return;
    }
    if(Key(EKeys::Home)){
        V.Boring=V.Paused=false;
        V.Place(*this,V.Rock()&&!ReducedMotion?Celestial::Rules.OrbitStart:1.);return;
    }
    if(Key(EKeys::J)&&Mines.Act(EKeys::J)){V.Boring=false;V.Rebuild(*this);V.Place(*this,1.);return;}
    if(Key(EKeys::SpaceBar)){V.Boring=!V.Boring;V.BoreTime=0;}
    if(Key(EKeys::Enter)||Key(EKeys::LeftMouseButton)){V.Dig(*this);V.Show(*this);}
    float MX,MY;
    if(PC.GetMousePosition(MX,MY)){
        const FVector2D Mouse(MX,MY);
        if(UIDown(PC,EKeys::RightMouseButton)&&!Key(EKeys::RightMouseButton)){
            const auto Drag=(Mouse-V.Pointer)*FMath::DegreesToRadians(Celestial::Rules.TurnDeg);
            V.View=(V.View*FQuat(FVector::UpVector,Drag.X)*FQuat(FVector::RightVector,Drag.Y)).GetNormalized();
            V.Show(*this);
        }
        V.Pointer=Mouse;
    }
    auto Pair=[&](FKey A,FKey B){return int(UIDown(PC,A))-int(UIDown(PC,B));};
    const auto Shift=V.View.RotateVector(FVector(Pair(EKeys::W,EKeys::S),Pair(EKeys::D,EKeys::A),Pair(EKeys::E,EKeys::Q)));
    const double Scroll=int(Key(EKeys::MouseScrollUp))-int(Key(EKeys::MouseScrollDown));
    const double Speed=Celestial::Rules.FlightMps*(UIDown(PC,EKeys::LeftShift)?Celestial::Rules.ShiftSpeedFactor:1.);
    if(V.Move(*this,Shift.GetSafeNormal()*Speed*Dt+V.View.GetAxisX()*Scroll*Strata::Rules.CellM))V.Show(*this);
    V.Step(*this,Dt);
}
void AGenesis::DrawBody(AHearthHUD& Hud,int Width,int Height)
{
    using namespace Illumination;
    FSheet UI(Hud,*this,Width,Height);
    auto& V=*VisitSite;
    auto& Grid=Mines.Section;
    const auto& Site=*Grid.Site;
    const auto& Body=Site.Body;
    UI.Card(28,26,390,94,Aqua);
    UI.Icon(V.Rock()?EGlyph::Crystal:V.Remote()?EGlyph::Moon:EGlyph::Peak,72,72,42,Gold);
    const bool EnRoute=V.Transfer<1.;
    UI.Text(EnRoute?TEXT("IN TRANSIT"):V.Boring?TEXT("DRILL ACTIVE"):V.Rock()?TEXT("ASTEROID"):V.Remote()?TEXT("MOON"):TEXT("PLANET"),112,52,16,Aqua);
    UI.Text(Body.Name,111,86,27,Ivory,0,288);
    if(EnRoute){
        UI.Bar(43,110,354,V.Transfer,Aqua);
        UI.Dock({{TEXT("Space"),V.Paused?TEXT("Resume"):TEXT("Pause")},{TEXT("Enter"),TEXT("Land")},{TEXT("Esc"),TEXT("Return")}});
        return;
    }
    const auto X=UI.W*.5f,Y=UI.H*.5f;
    const bool Hit=V.Selected>=0;
    const float Right=UI.W-28;
    UI.Card(Right-304,26,304,94,Gold);
    UI.Text(FString::Printf(TEXT("%lld kg   /   %d cuts"),Site.Stock.Total(),Site.Removed.Num()),Right-282,54,22,Gold);
    FString ReadingText=TEXT("No rock in reach");
    if(Hit){
        const auto& Mix=Grid.Cells[V.Selected].Mix;
        ReadingText=FString::Printf(TEXT("%.1f m    /    %s  %.1f%%"),V.Range,Body.Ore->Name,100.*Mix.Ore/Mix.Total());
    }
    UI.Text(ReadingText,Right-282,89,18,Ivory,0,268);
    UI.Arc(X,Y,10,0,360,Ink,4);
    UI.Arc(X,Y,10,0,360,Hit?Aqua:Ivory,1.8f);
    if(Hit)UI.Rect(X-1.5f,Y-1.5f,3,3,Gold);
    UI.Dock({{TEXT("WASD"),TEXT("Fly")},{TEXT("RMB"),TEXT("Look")},{TEXT("Enter"),TEXT("Cut")},{TEXT("Space"),V.Boring?TEXT("Stop"):TEXT("Bore")},
        {TEXT("J"),TEXT("Undo")},{TEXT("M"),TEXT("Survey")},{TEXT("C"),TEXT("Body")},{TEXT("N"),TEXT("Next")},{TEXT("Home"),TEXT("Reset")},{TEXT("Esc"),TEXT("Return")}});
}
