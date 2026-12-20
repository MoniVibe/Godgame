#include "DayZero.h"
#include "Winter.h"
#include "FirstDay.h"
#include "WolfLens.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

FVector AGenesis::OrbitPoint(FVector AU) const
{
    return MapCenter+MapRotation.RotateVector(AU-MapFocus)*MapUnits;
}
double AGenesis::MoonDisplayRadii(double Radii,double Approach)
{
    return FMath::Lerp(1.35+.23*FMath::Sqrt(Radii),Radii,FMath::SmoothStep(.68,1.,Approach));
}
FVector Nursery::FSling::MapFall(FVector Relative,double Ratio,double Zoom)
{
    // Compress distant trajectories with the atlas. Keep the near pass at
    // true scale so contact and the ring's inner edge match the globe.
    const double Start=AGenesis::MoonDisplayRadii(Fields.SlingRadii,Zoom);
    const double Edge=FMath::Max(1.+Ratio,Fields.BreakRadii);
    const double Distance=Relative.Size();
    if(Distance<=Edge)return Relative;
    return Relative.GetSafeNormal()*FMath::Lerp(Edge,Start,FMath::Sqrt((Distance-Edge)/(Fields.SlingRadii-Edge)));
}
FVector AGenesis::MoonOffset(int32 Planet,int32 Moon) const
{
    const auto& D=SolarWorlds[Planet];const auto& M=D.Moons[Moon];
    if(InSystem&&Forming&&M.DiskMass>0.&&Birth->Sling.Stage==Nursery::EStage::Fall){
        const auto& Cast=Birth->Sling;
        const auto Relative=Cast.Inbound(D,FMath::Min(Cast.Clock/Nursery::Fields.FallS,1.));
        return MapRotation.RotateVector(Cast.MapFall(Relative,M.RadiusRatio,Zoom)*BodyRadii[Planet]);
    }
    // Spread compressed moon orbits out to their physical scale on approach.
    double Display=MoonDisplayRadii(M.OrbitRadii,Zoom);
    double Distance=InSystem?Display*BodyRadii[Planet]:M.OrbitRadii*Radius();
    FVector Delta=Aurum::MoonVector(D,M,SystemDays)*(Distance/M.OrbitRadii);
    return InSystem?MapRotation.RotateVector(Delta):Poses[Planet].Orientation.UnrotateVector(Delta);
}
void AGenesis::PositionGlobes()
{
    if(Survey){RefineGlobe();PositionSurvey(RotationDeg);return;}
    int W=0,H=0;GetWorld()->GetFirstPlayerController()->GetViewportSize(W,H);
    if(W<=0||H<=0){W=1600;H=900;}
    const double Depth=20000.;
    double Scale=FMath::Min(1.,1.78*H/W);
    const auto& Focus=Poses[Destination];
    const double FocusBlend=FMath::SmoothStep(0.,.64,Zoom);
    const double Push=FMath::SmoothStep(.22,1.,Zoom);
    const double Align=FMath::SmoothStep(Forming&&Birth->Sling.Active()?Nursery::Fields.Zoom:.50,1.,Zoom);
    const double Isolate=FMath::SmoothStep(.47,.69,Zoom);
    // At the final pose the world frame and the camera agree exactly with
    // the body-fixed, terrain-relative renderer. Only the length unit changes.
    FQuat View=FQuat::Identity;
    if(Align>0){
        const FVector E=(Axis^FVector::UpVector).GetSafeNormal();
        View=FQuat::Slerp(FQuat::Identity,FRotationMatrix::MakeFromXY(-Axis,E).ToQuat(),Align);
    }
    Camera->SetActorRotation(View);
    FQuat Plane=FQuat(FVector::RightVector,FMath::DegreesToRadians(-MapPitch))*FQuat(FVector::UpVector,FMath::DegreesToRadians(MapYaw));
    MapRotation=FQuat::Slerp(Plane,Focus.Orientation.Inverse(),Align);
    MapFocus=Focus.AU*FocusBlend;
    double Outer=SolarWorlds.Last().OrbitAU*(1+SolarWorlds.Last().Eccentricity);
    const double BaseScale=Depth*.444*Scale/Outer;
    MapUnits=BaseScale*FMath::Exp(Push*FMath::Loge(13.));
    MapCenter=View.RotateVector(FVector(Depth,0,Depth*.054*(1.-FocusBlend)*Scale));
    SunCenter=OrbitPoint(FVector::ZeroVector);
    Sky->SetVisibility(true);
    Sky->SetWorldTransform(FTransform(FQuat::Identity,FVector::ZeroVector,FVector(300000.)));
    auto RGB=[](FVector V){return FLinearColor(V.X,V.Y,V.Z);};
    BindSky(Air,-1);
    Air->SetVectorParameterValue(TEXT("Centre"),RGB(-MapCenter));
    Air->SetVectorParameterValue(TEXT("Solar"),RGB(-MapCenter.GetSafeNormal()));
    Air->SetVectorParameterValue(TEXT("Weather"),FLinearColor(1,0,1));
    BodyCenters.SetNum(States.Num());BodyRadii.SetNum(States.Num());
    for(int I=0;I<States.Num();I++){
        const auto& D=SolarWorlds[I];const auto& Pose=Poses[I];
        const double R=BaseScale*.108*FMath::Clamp(FMath::Pow(D.RadiusKm/6371.,.68),.56,1.32);
        const FVector C=BodyCenters[I]=OrbitPoint(Pose.AU);
        const bool Selected=I==Destination;
        const double Growth=Forming?FMath::Pow(Birth->Cloud.Zones[I].Fraction(),1./3.):1.;
        const double Size=BodyRadii[I]=Growth*(Selected?
            FMath::Exp(FMath::Lerp(FMath::Loge(R),FMath::Loge(Depth/(1.+OrbitHeight()/Radius())),Push)):
            R*(1.-Isolate));
        auto* Mesh=GlobeMeshes[I].Get();
        Mesh->SetVisibility(Size>.01&&(Selected||Isolate<1.)&&View.UnrotateVector(C).X>Size);
        if(!Mesh->IsVisible())continue;
        const FQuat Orientation=MapRotation*Pose.Orientation;
        const FVector Sun=Orientation.RotateVector(Pose.LocalSun);
        Mesh->SetWorldTransform(FTransform(Orientation,C,FVector(Size)));
        auto* M=CastChecked<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
        BindSky(M,I,Orientation);
        M->SetVectorParameterValue(TEXT("ImpactHeat"),FLinearColor::Black);
        M->SetVectorParameterValue(TEXT("Centre"),RGB(C));
        M->SetVectorParameterValue(TEXT("Solar"),RGB(Sun));
        M->SetVectorParameterValue(TEXT("Weather"),FLinearColor(Size/(D.RadiusKm*1000.),0,Size));
        if(Selected&&Zoom>.73){
            BindSky(Air,I,Orientation);
            Air->SetVectorParameterValue(TEXT("Centre"),RGB(C));
            Air->SetVectorParameterValue(TEXT("Solar"),RGB(Sun));
            Air->SetVectorParameterValue(TEXT("Weather"),FLinearColor(Size/Radius(),0,Size));
        }
    }
    PositionSatellites();
    RefineGlobe();
}
void AGenesis::SetFocus(int32 Index)
{
    if(!InSystem||!States.IsValidIndex(Index))return;
    if(Survey){Survey=false;ReleaseSatellites();}
    Destination=Index;ApplyWorld(Index);Home();
    Zoom=0;ZoomGoal=0;Guided=false;
    BuildGlobe(Index);PositionGlobes();
}
void AGenesis::SetApproach(double Fraction)
{
    const double Previous=Zoom;
    Zoom=FMath::Clamp(Fraction,0.,1.);
    if(Zoom>=1.){
        const bool Continue=Guided;
        CloseSystem(Destination);
        Flying=Continue;
    }else{
        if(Zoom==0.)LeaveMigration();
        else if(Zoom>=Previous)PrepareRanges();
        PositionGlobes();
    }
}
void AGenesis::BackToSpace()
{
    const int32 I=ActiveWorld;
    if(I<0)return;
    const FVector Previous=Axis;
    OpenSystem();SetFocus(I);Axis=Previous;Zoom=.9999;ZoomGoal=0;PositionGlobes();
}
double AGenesis::LocalTemperature(int32 World,double LatitudeSin,double HeightM) const
{
    const auto& P=Poses[World];
    const double Change=World==ActiveWorld&&Migration&&Migration->Winter?Migration->Winter->OffsetC:0.;
    return States[World].MeanC+Change+SeasonalRangeC*LatitudeSin*P.Season
        +18.-54.*LatitudeSin*LatitudeSin-.0065*FMath::Max(0.,HeightM);
}
void AGenesis::SetDay(double Day,bool Repaint)
{
    if(!FMath::IsFinite(Day))return;
    if(!DayWatch&&!Gardening&&!Forming&&!Twilight)AdvanceRanges(Day);
    SystemDays=Day;AdvanceSystem(0);
    if(ActiveWorld>=0&&Inspect<0)Light=Poses[ActiveWorld].LocalSun;
    if(InSystem){
        if(Repaint){UpdateGlobes();return;}
        PositionGlobes();
    }else if(ActiveWorld>=0&&Inspect<0){
        // A surveyed crossing holds indices into the current plot. Clear()
        // would discard its animals and rebuild the terrain mid-pursuit.
        // Leave PaintedDay unchanged so the next free clock update catches up.
        const bool Surveyed=DayWatch&&DayWatch->Surveyed;
        if(Repaint||(!Surveyed&&FMath::Abs(PaintedDay-Day)>Poses[ActiveWorld].YearDays/64.)){
            Clear();PaintedDay=Day;
        }
    }
}
void AGenesis::ClockControls()
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto Key=[&](FKey K){return UIPressed(*PC,K);};
    if(Key(EKeys::P))ClockPaused=!ClockPaused;
    if(Key(EKeys::J))TimeRate=-TimeRate;
    int TiltStep=int(Key(EKeys::Period))-int(Key(EKeys::Comma));
    if(TiltStep){
        int I=InSystem?Destination:ActiveWorld;
        Tilts[I]=FMath::Clamp(Tilts[I]+TiltStep*5.,0.,90.);
        SetDay(SystemDays,true);
    }
    int Quarter=int(Key(EKeys::RightBracket))-int(Key(EKeys::LeftBracket));
    if(Quarter){
        const int I=InSystem?Destination:ActiveWorld;
        SetDay(SystemDays+Quarter*Poses[I].YearDays*.25,true);
        ClockPaused=true;
    }
}
void AGenesis::TickDay(float Dt)
{
    if(!ClockPaused&&!Flying&&ActiveWorld>=0){
        const double Previous=States[ActiveWorld].StrikeNumber;
        double Rate=FMath::Abs(SolarWorlds[ActiveWorld].SpinHours)/(24.*RotationSeconds);
        if(AnnualView)Rate=Poses[ActiveWorld].YearDays/Biosphere::RangeRules.YearSeconds;
        else if(WolfLens)Rate=Biosphere::WolfViewLaw.SecondsPerRealSecond[WolfLens->RateIndex]/Biosphere::TrailLaw.SecondsPerDay;
        else if(Follow>=0&&Migration){
            const auto H=Migration->Locate(*this,Follow);
            const double GroundRate=Biosphere::RangeRules.GroundRate(H.Speed);
            Rate=FMath::Min(Rate,GroundRate*FMath::Max(1.,Altitude/100.));
        }
        SetDay(SystemDays+TimeRate*FMath::Min(.1f,Dt)*Rate);
        UpdateThunder(!AnnualView&&States[ActiveWorld].StrikeNumber>Previous);
    }else UpdateThunder(false);
}
void AGenesis::TickSystem(float Dt)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto Key=[&](FKey K){return UIPressed(*PC,K);};
    auto Down=[&](FKey K){return UIDown(*PC,K);};
    if(Breath){
        for(const auto& K:{EKeys::Escape,EKeys::B,EKeys::C,EKeys::SpaceBar,EKeys::Left,EKeys::Right,EKeys::R,EKeys::N,EKeys::G,EKeys::S,EKeys::One,EKeys::Two,EKeys::Three,EKeys::Up,EKeys::Down})
            if(Key(K)){BreathAction(K);return;}
        if(!Breath->Paused&&Breath->Epoch<Primordial::BreathRules.Samples)BreathSeek(Breath->Seconds+Dt);
        return;
    }
    if(Survey&&Key(EKeys::B)){BeginBreath();return;}
    if(Key(EKeys::Escape)||Key(EKeys::Tab)||Key(EKeys::M)){CloseSystem(-1);return;}
    const FKey Keys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
    if((Key(EKeys::B)||Key(EKeys::Gamepad_FaceButton_Top))&&Zoom==0.&&!Survey){
        if(Born)ReturnToAurum();else BeginBirth();
        return;
    }
    if(Key(EKeys::C)){
        LeaveMigration();
        Survey=!Survey;Zoom=ZoomGoal=0;Guided=false;
        ReleaseSatellites();PositionGlobes();return;
    }
    int Choice=-1;
    for(int I=0;I<States.Num();I++)if(Key(Keys[I]))Choice=I;
    float X,Y;int W,H;PC->GetViewportSize(W,H);
    if(PC->GetMousePosition(X,Y)&&W>0&&Choice<0&&!OverHUD()){
        if(Survey&&Key(EKeys::LeftMouseButton)&&Y>.24*H&&Y<.88*H)Choice=FMath::Clamp(int(X*States.Num()/W),0,States.Num()-1);
        else if(!Survey&&Zoom==0.&&ZoomGoal==0.){
            double Best=FMath::Square(W*.038);
            for(int I=0;I<BodyCenters.Num();I++){
                FVector2D Center;
                if(!PC->ProjectWorldLocationToScreen(BodyCenters[I],Center))continue;
                double D=(Center-FVector2D(X,Y)).SizeSquared();
                if(D<Best){Best=D;Destination=I;if(Key(EKeys::LeftMouseButton))Choice=I;}
            }
        }
    }
    if(Choice>=0){
        SetFocus(Choice);Guided=true;ZoomGoal=1;return;
    }
    if(Key(EKeys::Home)){
        LeaveMigration();
        Tides.Reset();Tilts.Reset();Luminosity=1;AgeMyr=InitialAgeMyr;MapPitch=28;MapYaw=RotationDeg=0;
        Zoom=ZoomGoal=0;Guided=ClockPaused=false;TimeRate=1;SetDay(0,true);return;
    }
    if(Zoom==0.){
        ClockControls();
        int Era=int(Key(EKeys::Right))-int(Key(EKeys::Left));
        int Bright=int(Key(EKeys::Up))-int(Key(EKeys::Down));
        if(Era||Bright){
            Luminosity=FMath::Clamp(Luminosity+Bright*StarStep,.1,4.);
            AdvanceSystem(Era*AgeStepMyr);UpdateGlobes();return;
        }
    }
    if(Survey){RotationDeg+=Dt*8.;PositionSurvey(RotationDeg);return;}
    if(Zoom==0.&&Down(EKeys::RightMouseButton)){
        float DX,DY;PC->GetInputMouseDelta(DX,DY);MapYaw+=DX*.35;MapPitch=FMath::Clamp(MapPitch+DY*.25,14.,36.);
    }
    int Wheel=int(Key(EKeys::MouseScrollUp))-int(Key(EKeys::MouseScrollDown));
    int Hold=int(Down(EKeys::R))-int(Down(EKeys::E));
    if(Key(EKeys::SpaceBar)){
        if(Zoom==0.)SetFocus(Destination);
        Guided=!Guided;ZoomGoal=Guided?1.:Zoom;
    }
    if(Wheel||Hold){
        if(Zoom==0.&&ZoomGoal==0.)SetFocus(Destination);
        Guided=false;ZoomGoal=FMath::Clamp(ZoomGoal+Wheel*.16+Hold*Dt*.66,0.,1.);
    }
    if(Zoom>0||ZoomGoal>0){
        double Rate=Guided?1./TransferSeconds:.8;
        SetApproach(FMath::FInterpConstantTo(Zoom,ZoomGoal,double(Dt),Rate));return;
    }
    if(!ClockPaused){
        double Next=SystemDays+FMath::Min(.1f,Dt)*DaysPerSecond*TimeRate;
        SetDay(Next);
        // Repaint one world at a time, keeping all six orbital poses live.
        int I=int(Generation++%States.Num()),Prev=ActiveWorld;
        ApplyWorld(I);BuildGlobe(I);ApplyWorld(Prev);
    }else PositionGlobes();
}
