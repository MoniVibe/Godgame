#include "DayZero.h"
#include "Hearth.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include <cmath>

namespace Nursery
{
static double Capture(double Phase,const FParcel& Q)
{
    return FMath::SmoothStep(Q.End-Rules.SettlingWidth,double(Q.End),Phase);
}
void FCloud::Generate(const TArray<FOrbitRecipe>& Template,int Seed)
{
    *this=FCloud{};
    Worlds=Template;
    Zones.SetNum(Worlds.Num());
    const double Outer=Worlds.Last().OrbitAU;
    FRandomStream GasSource(int32(uint32(Seed)^0xa56b31e9u));
    Pattern=GasSource.GetUnsignedInt();
    Stream.Reserve(Rules.GasStreams+Rules.ParcelsPerZone*Worlds.Num());
    for(int N=0;N<Rules.GasStreams;++N){
        auto& Q=Stream.AddDefaulted_GetRef();
        Q.Zone=INDEX_NONE;
        Q.Angle=GasSource.FRand()*2*UE_PI;
        Q.RadiusAU=Outer*GasSource.FRandRange(.06f,1.5f);
        Q.HeightAU=Outer*GasSource.FRandRange(-.77f,.77f);
        Q.Weight=GasSource.FRandRange(.3f,1.7f);
        Q.End=GasSource.FRandRange(Rules.Collapse,Rules.StarFed);
        Q.Light=GasSource.FRand();Q.Ice=0;
        Gas+=Q.Weight;
    }
    for(int I=0;I<Worlds.Num();I++){
        auto& D=Worlds[I];
        FRandomStream Field(int32(uint32(Seed)^uint32(D.SeedOffset)*0x85ebca6bu));
        const double Span=Rules.ZoneFraction*FMath::Min(
            D.OrbitAU-(I?Template[I-1].OrbitAU:0.),
            I+1<Worlds.Num()?Template[I+1].OrbitAU-D.OrbitAU:D.OrbitAU);
        const double Density=1.+Rules.MassSpread*Field.FRandRange(-1.f,1.f);
        const double Bias=Span*Rules.OrbitSpread*Field.FRandRange(-1.f,1.f);
        const double Start=Rules.FirstCore+Rules.CaptureSpan*D.OrbitAU/Outer;
        for(int N=0;N<Rules.ParcelsPerZone;N++){
            auto& Q=Stream.AddDefaulted_GetRef();
            Q.Zone=I;
            Q.RadiusAU=D.OrbitAU+Bias+Span*Field.FRandRange(-1.f,1.f);
            Q.Angle=Field.FRand()*2*UE_PI;
            Q.HeightAU=Field.FRandRange(-.49f,.49f)*Outer;
            Q.Light=Field.FRand();
            Q.End=FMath::Lerp(Start,Rules.LastCore,double(Field.FRand()));
            Q.Weight=Density*Field.FRandRange(.26f,1.74f);
            Q.Ice=FMath::SmoothStep(Rules.InnerIceAU,Rules.OuterIceAU,double(Q.RadiusAU))*Field.FRand();
            Q.Grain.Loose=Q.End>Brush.Epoch+Rules.CaptureSpan;
        }
        D.TiltDeg=FMath::Clamp(D.TiltDeg+Rules.SpinSpreadDeg*Field.FRandRange(-1.f,1.f),0.,90.);
        D.InitialDeg=Field.FRandRange(0.f,360.f);
    }
    Profiles=Worlds;
    Weigh();
    Resolve(0.);
}

void FCloud::Weigh()
{
    Worlds=Profiles;
    for(auto& Z:Zones)Z={};
    for(const auto& Q:Stream){
        if(Q.Zone<0||Q.Grain.Satellite)continue;
        auto& Z=Zones[Q.Zone];
        Z.Total+=Q.Weight;Z.Ice+=Q.Weight*Q.Ice;Z.Moment+=Q.Weight*FMath::Sqrt(Q.RadiusAU);
    }
    for(int I=0;I<Worlds.Num();++I){
        auto& D=Worlds[I];auto& Z=Zones[I];
        if(Z.Total<=0.)continue;
        // Circularisation at the mass-weighted specific angular momentum.
        // Each zone inherits its baseline density and atmosphere from the map.
        Z.MassFactor=Z.Total/Rules.ParcelsPerZone;
        D.OrbitAU=FMath::Square(Z.Moment/Z.Total);
        D.RadiusKm=FMath::Clamp(D.RadiusKm*std::cbrt(Z.MassFactor),500.,25000.);
        D.SeaDatumM=FMath::Clamp(D.SeaDatumM+Rules.IceDeliveryM*Z.Ice/Z.Total,-50000.,50000.);
        D.InitialHeat=FMath::Clamp(D.InitialHeat+Rules.HeatSpread*(Z.MassFactor-1.),0.,10.);
    }
}

void FCloud::Resolve(double Fraction)
{
    Phase=FMath::Clamp(Fraction,0.,1.);
    for(auto& Z:Zones)Z.Locked=0;
    GasLocked=0;
    for(const auto& Q:Stream){
        if(Q.Grain.Satellite)continue;
        const double Amount=Capture(Phase,Q)*Q.Weight;
        if(Q.Zone<0)GasLocked+=Amount;else Zones[Q.Zone].Locked+=Amount;
    }
    double Mass=0;
    Gathered=0;
    for(auto& Z:Zones){Gathered+=Z.Locked;Mass+=Z.Total;}
    Gathered/=Mass;
    const double Threshold=(Rules.Ignition-Rules.Collapse)/(Rules.StarFed-Rules.Collapse);
    Fire=FMath::SmoothStep(Threshold-.19,Threshold+.1,GasLocked/Gas);
    Mist=1.-FMath::SmoothStep(.18,Rules.Clearing,Gathered);
}

static FLinearColor RGB(FVector V){return FLinearColor(V.X,V.Y,V.Z);}
FVector FCloud::Point(const FParcel& Q,const AGenesis& P,double Drift) const
{
    const bool GasOnly=Q.Zone<0;
    const double Flat=FMath::SmoothStep(.01,Rules.FirstCore,Phase);
    const double Angle=Q.Angle+Phase*(3.+6./(.41+Q.RadiusAU));
    double SN,CS;FMath::SinCos(&SN,&CS,Angle);
    const double R=Q.RadiusAU*(1.42-.42*Flat)*(GasOnly?1.-Drift:1.);
    const double Z=Q.HeightAU*(1.-.96*Flat)*(GasOnly?1.-Drift:1.);
    FVector Point(R*CS,R*SN,Z);
    if(!GasOnly){
        const auto& Orbit=P.Poses[Q.Zone];
        // Close the angular separation along the disk rather than cutting
        // across the star when a parcel is on the far side of its orbit.
        const auto End=Orbit.AU;
        const double Shear=Phase*2.*(Worlds[Q.Zone].OrbitAU/Q.RadiusAU-1.);
        double Turn=FMath::Atan2(End.Y,End.X)+(Q.Angle-UE_DOUBLE_PI+Shear)*(1.-Drift);
        if(Q.Grain.Moved||(Sculpting&&Q.Grain.Loose)){
            // Keep the release point in inertial space, then spiral toward its new recipient.
            const double Free=FMath::Atan2(Q.Grain.XY.Y,Q.Grain.XY.X)+(Phase-Brush.Epoch)*2.*Worlds[Q.Zone].OrbitAU/Q.RadiusAU;
            Turn=Free+Drift*FMath::FindDeltaAngleRadians(Free,FMath::Atan2(End.Y,End.X));
        }
        const auto Rad=FMath::Lerp(R,End.Size2D(),Drift);
        Point=FVector(Rad*FMath::Cos(Turn),Rad*FMath::Sin(Turn),FMath::Lerp(Z,End.Z,Drift));
    }
    return Point;
}

void FCloud::Render(AGenesis& P) const
{
    const double Outer=Worlds.Last().OrbitAU;
    const double Unit=P.MapUnits*Outer;
    P.Air->SetVectorParameterValue(TEXT("Natal"),FLinearColor(1.-FMath::SmoothStep(Rules.RevealAt,1.,Phase),Phase,(Pattern%1777)*.013));
    P.Air->SetVectorParameterValue(TEXT("Assembly"),FLinearColor(Sculpting?.54:Fire,Sculpting?.38*Mist:Mist,Gathered));
    P.Air->SetVectorParameterValue(TEXT("CloudCentre"),RGB(P.MapCenter/Unit));
    P.Air->SetVectorParameterValue(TEXT("DiskX"),RGB(P.MapRotation.GetAxisX()));
    P.Air->SetVectorParameterValue(TEXT("DiskZ"),RGB(P.MapRotation.GetAxisZ()));
    FLinearColor Lanes[]={FLinearColor(-1,-1,-1),FLinearColor(-1,-1,-1),FLinearColor(-1,-1,-1)};
    for(int I=0;I<Worlds.Num();++I){
        Lanes[I/3].Component(I%3)=Worlds[I].OrbitAU/Outer;
        auto* Mat=CastChecked<UMaterialInstanceDynamic>(P.GlobeMeshes[I]->GetMaterial(0));
        const double Heat=1.-FMath::SmoothStep(Rules.MoltenUntil,Rules.CooledAt,Zones[I].Fraction());
        Mat->SetVectorParameterValue(TEXT("ImpactHeat"),FLinearColor(Heat,1.,0.));
    }
    P.Air->SetVectorParameterValue(TEXT("LanesA"),Lanes[0]);
    P.Air->SetVectorParameterValue(TEXT("LanesB"),Lanes[1]);
    P.Air->SetVectorParameterValue(TEXT("LanesC"),Lanes[2]);

    // A single batch of tapered streaks. Scattered gas spirals into the star,
    // ice and rock settle into the orbit that will actually receive their mass.
    if(!P.Dust){
        P.Dust=P.Acquire();
        P.Dust->SetWorldTransform(FTransform::Identity);
        P.Dust->SetMaterial(0,P.Air);
    }
    const double Flat=FMath::SmoothStep(.01,Rules.FirstCore,Phase);
    TArray<FVector> V,Normals;
    TArray<FColor> Colors;
    TArray<FVector2D> UV;
    TArray<int32> Tri;
    V.Reserve(Stream.Num()*4);
    for(auto& Q:Stream){
        if(Q.Grain.Satellite)continue;
        const double Open=1.-Capture(Phase,Q);
        if(Open<=.001)continue;
        const bool GasOnly=Q.Zone<0;
        const double Drift=FMath::SmoothStep(double(Q.End)-Rules.CaptureSpan,double(Q.End),Phase);
        const auto PointAU=Point(Q,P,Drift);
        const auto C=P.OrbitPoint(PointAU);
        if(C.X<=0)continue;
        const double Wake=Sculpting&&Q.Grain.Loose?Q.Grain.Wake:0.;
        const double Scale=Sculpting?(Q.Grain.Loose?1.43+1.19*Wake:.6):1.;
        const double Size=Scale*P.MapUnits*Open*(Rules.GrainRadiusAU+Rules.KnotRadiusAU*FMath::Pow(double(Q.Light),13.))*
            (.23+.77*Flat)*(GasOnly?.72:1.);
        const auto Tangent=P.MapRotation.RotateVector(FVector(-PointAU.Y,PointAU.X,0));
        const auto A=FVector(0.,Tangent.Y,Tangent.Z).GetSafeNormal()*Size;
        const auto B=(FVector::ForwardVector^A)*(Sculpting?.48:.64);
        const auto Trail=Sculpting?P.MapRotation.RotateVector(FVector(Q.Grain.Velocity,0.))*P.MapUnits*Brush.TrailS:FVector::ZeroVector;
        const int Base=V.Num();
        V.Append({C+A,C+B,C-A*(1.4+2.2*Drift)-Trail,C-B});
        Tri.Append({Base,Base+1,Base+2,Base,Base+2,Base+3});
        auto Color=FMath::Lerp(FLinearColor(1.f,.48f,.19f),FLinearColor(.26f,.74f,1.f),Q.Ice);
        if(Sculpting&&Q.Grain.Loose)
            Color=FMath::Lerp(Q.Ice>.2?FLinearColor(.05f,.72f,1.f):FLinearColor(1.f,.28f,.04f),FLinearColor(.07f,1.f,.87f),Wake);
        const auto Tint=Color.ToFColor(false);
        for(float Glow:{1.f,.62f,.045f,.55f}){
            Colors.Add(Tint);Normals.Add(-FVector::ForwardVector);
            UV.Emplace(4.,(1.+Wake*3.)*Glow*(.26+Q.Light*Q.Light*2.7)*(.3+Fire));
        }
    }
    P.Dust->SetVisibility(V.Num()>0);
    if(V.Num())P.Dust->CreateMeshSection(0,V,Tri,Normals,UV,Colors,{},false);
}

void FSession::Switch(AGenesis& P)
{
    if(!P.InSystem)P.OpenSystem();
    P.ReleaseSatellites();P.ReleaseGlobes();
    P.LeaveMigration();P.Migration.Reset();P.Forest.Reset();
    P.ApplyWorld(-1);
    Swap(Worlds,P.SolarWorlds);Swap(Seed,P.OriginSeed);Swap(Tilts,P.Tilts);
    Swap(Age,P.AgeMyr);Swap(Power,P.Luminosity);Swap(Day,P.SystemDays);
    Swap(Pitch,P.MapPitch);Swap(Yaw,P.MapYaw);Swap(Focus,P.Destination);
    Swap(Stopped,P.ClockPaused);Swap(Rate,P.TimeRate);
    Swap(Mines,P.Mines);Swap(Ranges,P.Ranges);Swap(Gardens,P.Gardens);Swap(Tides,P.Tides);
    Swap(Pouch,P.SeedPouch);Swap(Source,P.SeedWorld);
    P.Seed=P.OriginSeed;
    P.OpenSystem();
}
}

bool AGenesis::BeginBirth()
{
    if(!InSystem||Survey||Zoom>0||Born||Forming||!SolarWorlds.IsValidIndex(Destination))return false;
    if(!Birth){
        Birth=MakeShared<Nursery::FSession>();
        auto& S=*Birth;
        S.Seed=int32(uint32(OriginSeed)^0x4fb1c725u);
        S.Cloud.Generate(SolarWorlds,S.Seed);
        S.Worlds=S.Cloud.Worlds;S.Age=InitialAgeMyr;S.Focus=Destination;
        Swap(SolarWorlds,S.Worlds);
        FString Error;
        const bool Valid=ValidateSystem(Error);
        Swap(SolarWorlds,S.Worlds);
        if(!Valid){
            UE_LOG(LogTemp,Error,TEXT("Day Zero seed %d invalid: %s"),S.Seed,*Error);
            Birth.Reset();return false;
        }
    }
    auto& S=*Birth;
    S.Target=Destination;
    S.Switch(*this);
    Born=Forming=true;
    S.EndDay=SystemDays;S.EndAge=AgeMyr;S.EndPower=Luminosity;
    S.Reverse=false;S.Paused=ReducedMotion&&!Director;
    SeekBirth(0.);
    return true;
}

void AGenesis::ReturnToAurum()
{
    if(!Born)return;
    if(Birth->Sling.Active())Birth->Sling.Cancel(*this);
    if(Birth->Cloud.Sculpting)Birth->Hand.Close(*this,false);
    if(Dust){Dust->DestroyComponent();Dust=nullptr;}
    if(Forming){
        AgeMyr=Birth->EndAge;SystemDays=Birth->EndDay;Luminosity=Birth->EndPower;
    }
    Born=Forming=false;
    Birth->Switch(*this);
}

void AGenesis::SeekBirth(double Fraction)
{
    using namespace Nursery;
    if(!Forming||!FMath::IsFinite(Fraction))return;
    auto& S=*Birth;
    const double Previous=S.Time;
    S.Time=FMath::Clamp(Fraction,0.,1.);
    const double T=S.Time;
    if(T<Rules.OrbitAt&&!InSystem)OpenSystem();
    if(T<Rules.ApproachAt){
        const double A=T/Rules.ApproachAt;
        auto& Cloud=S.Cloud;
        Cloud.Resolve(A);
        Zoom=ZoomGoal=0.;Guided=false;
        Destination=S.Target;
        MapPitch=FMath::Lerp(Rules.StartPitchDeg,Rules.EndPitchDeg,FMath::SmoothStep(0.,1.,A));
        MapYaw=Rules.SweepDeg*(A-1.);
        const double Form=FMath::SmoothStep(Rules.Collapse,1.,A);
        const double Age=S.EndAge*FMath::Pow(A,4.);
        Luminosity=S.EndPower*(.01+.99*Cloud.Fire);
        SystemDays=S.EndDay-(1.-Form)*Aurum::YearDays(1.,StarMassSolar)*Rules.DisplayYears;
        AdvanceSystem(Age-AgeMyr);
        // Repaint growing worlds in age bands. Position and size are continuous.
        if(Previous>=Rules.ApproachAt||(A==0.&&!Dust)||FMath::FloorToInt(Previous*32./Rules.ApproachAt)!=FMath::FloorToInt(A*32.))
            UpdateGlobes();
        else PositionGlobes();
        Cloud.Render(*this);
        return;
    }
    if(Previous<Rules.ApproachAt||Dust){
        if(Dust){Dust->DestroyComponent();Dust=nullptr;}
        S.Cloud.Resolve(1.);
        MapPitch=Rules.EndPitchDeg;MapYaw=0;
        SystemDays=S.EndDay;Luminosity=S.EndPower;
        AdvanceSystem(S.EndAge-AgeMyr);UpdateGlobes();
    }
    if(InSystem){
        if(ActiveWorld!=S.Target||Previous<Rules.ApproachAt||Previous>=Rules.OrbitAt)SetFocus(S.Target);
        SetApproach((T-Rules.ApproachAt)/(Rules.OrbitAt-Rules.ApproachAt));
    }
    if(T>=Rules.OrbitAt){
        FilmTime=(T-Rules.OrbitAt)/(1.-Rules.OrbitAt);
        Route(FilmTime);
        PitchOffset=Rules.LandingTiltDeg*FMath::SmoothStep(.75,1.,FilmTime);
        Refresh();
        if(T>=1.){
            S.Landed=true;S.Hand.Undo.Reset();
            Forming=false;Flying=false;
            UE_LOG(LogTemp,Display,TEXT("Day Zero landed %s seed=%d orbit=%.5f AU radius=%.1f km height=%.2f m LOD=%d"),
                *SolarWorlds[ActiveWorld].Name,Seed,SolarWorlds[ActiveWorld].OrbitAU,RadiusKm,Altitude,Deepest);
        }
    }
}

void AGenesis::TickBirth(APlayerController& PC,double Dt)
{
    using namespace Nursery;
    auto Key=[&](FKey K){return UIPressed(PC,K);};
    if(Birth->Sling.Active()){Birth->Sling.Input(*this,PC,Dt);return;}
    if(Key(EKeys::Escape)||Key(EKeys::Tab)||Key(EKeys::Gamepad_FaceButton_Right)){ReturnToAurum();return;}
    auto& S=*Birth;
    if(S.Cloud.Sculpting){S.Hand.Input(*this,PC,Dt);return;}
    if(!S.Landed&&S.Time<Rules.ApproachAt&&(Key(EKeys::G)||Key(EKeys::Gamepad_Special_Right))){
        S.Hand.Open(*this);return;
    }
    if(Key(EKeys::Enter)||Key(EKeys::Gamepad_FaceButton_Top)){SeekBirth(1.);return;}
    if(Key(EKeys::SpaceBar)||Key(EKeys::Gamepad_FaceButton_Bottom))S.Paused=!S.Paused;
    if(Key(EKeys::J)||Key(EKeys::Gamepad_FaceButton_Left)){S.Reverse=!S.Reverse;S.Paused=false;}
    if(Key(EKeys::Home)){S.Reverse=false;SeekBirth(0.);return;}
    if(S.Time<Rules.ApproachAt){
        const int Delta=int(Key(EKeys::Gamepad_DPad_Right))-int(Key(EKeys::Gamepad_DPad_Left));
        S.Target=Destination=(S.Target+Delta+SolarWorlds.Num())%SolarWorlds.Num();
        for(int I=0;I<SolarWorlds.Num();I++)
            if(Key(Illumination::CommandFor(FString::FromInt(I+1))))S.Target=Destination=I;
    }
    const int Seek=int(Key(EKeys::Right)||Key(EKeys::MouseScrollUp)||Key(EKeys::Gamepad_RightShoulder))-int(Key(EKeys::Left)||Key(EKeys::MouseScrollDown)||Key(EKeys::Gamepad_LeftShoulder));
    if(Seek)SeekBirth(S.Time+Seek*Rules.SeekStep);
    else if(!S.Paused)SeekBirth(S.Time+(S.Reverse?-1.:1.)*FMath::Min(Dt,.1)/Rules.DurationS);
    if(S.Time<=0.&&S.Reverse){S.Reverse=false;S.Paused=true;}
}

void AGenesis::DrawBirth(AHearthHUD& Hud)
{
    using namespace Illumination;
    const auto& S=*Birth;const auto& B=Nursery::Rules;
    auto* PC=GetWorld()->GetFirstPlayerController();
    int W,H;PC->GetViewportSize(W,H);
    if(W<1||H<1)return;
    const double T=S.Time;
    const auto& Cloud=S.Cloud;
    const auto& D=SolarWorlds[S.Target];
    const double F=.5*W/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
    auto Pixel=[&](FVector P){return FVector2D(.5*W+F*P.Y/P.X,.5*H-F*P.Z/P.X);};
    if(InSystem&&Cloud.Phase>B.RevealAt&&Zoom<.52&&SunCenter.X>100)
        DrawStar(Hud,Pixel(SunCenter),F*MapUnits*Aurum::MapStarRadiusAU/SunCenter.X,FMath::SmoothStep(B.RevealAt,1.,Cloud.Phase)*(1.-FMath::SmoothStep(.28,.52,Zoom)));
    if(CleanView)return;
    FSheet UI(Hud,*this,W,H);
    if(S.Sling.Active()){Birth->Sling.Draw(*this,UI);return;}
    if(Cloud.Sculpting)Birth->Hand.Draw(*this,UI);
    const float L=Theme.Margin,R=UI.W-L;
    const bool Choosing=T<B.ApproachAt;
    if(!Cloud.Sculpting){
        const auto Label=T>=B.OrbitAt?TEXT("First landfall"):!Choosing?TEXT("Into orbit"):
            Cloud.Phase<B.Collapse?TEXT("Molecular cloud"):Cloud.Fire<.25?TEXT("Collapse"):
            Cloud.Phase<B.FirstCore?TEXT("First light"):Cloud.Gathered<.15?TEXT("Dust and ice"):
            Cloud.Gathered<B.Clearing?TEXT("Accretion"):TEXT("New worlds");
        UI.Card(L,L,306,112,Gold);
        UI.Icon(EGlyph::Spark,L+41,L+48,36,Gold);
        UI.Text(S.Paused?TEXT("DAY ZERO    /    PAUSED"):S.Reverse?TEXT("DAY ZERO    /    REVERSE"):TEXT("D A Y   Z E R O"),L+78,L+26,Theme.Caption,Gold);
        UI.Text(Label,L+77,L+57,26,Ivory,0,219);
        UI.Bar(L+20,L+91,266,T,Gold);
        UI.Card(R-260,L,260,112,Aqua);
        UI.Text(FString::Printf(TEXT("LANDFALL    /    %02d"),S.Target+1),R-239,L+24,Theme.Caption,Aqua);
        UI.Text(D.Name,R-240,L+54,26,Ivory,0,220);
        const FString Status=Choosing?FString::Printf(TEXT("%.0f%% assembled"),100.*Cloud.Zones[S.Target].Fraction()):
            InSystem?FString::Printf(TEXT("%.3f AU"),D.OrbitAU):Altitude<1000.?FString::Printf(TEXT("%.1f m above ground"),Altitude):FString::Printf(TEXT("%.1f km above ground"),Altitude/1000.);
        UI.Text(Status,R-239,L+87,Theme.Small,Slate);
    }
    if(Choosing){
        const auto C=BodyCenters[S.Target];
        if(!Cloud.Sculpting&&C.X>0&&BodyRadii[S.Target]>1){
            const auto Loc=Pixel(C)/UI.U;
            for(int J=0;J<4;J++)UI.Arc(Loc.X,Loc.Y,8+F*BodyRadii[S.Target]/(C.X*UI.U),90*J+18,90*J+67,Aqua,1.5f);
        }
        const float Step=54;
        for(int I=0;I<SolarWorlds.Num();I++){
            const float X=UI.W*.5f+Step*(I-(SolarWorlds.Num()-1)*.5f);
            const auto Num=FString::FromInt(I+1);
            const auto Tint=I==S.Target?Aqua:Slate;
            UI.Plate(X-22,UI.H-134,44,36,12,Ink,Ink);
            UI.Action(X-22,UI.H-134,44,36,CommandFor(Num));
            UI.Text(Num,X,UI.H-116,Theme.Body,Tint,.5f);
            if(I==S.Target)UI.Line(X-12,UI.H-100,X+12,UI.H-100,Tint,2);
        }
    }
    if(Cloud.Sculpting)return;
    if(Choosing&&!S.Landed){
        const float X=.5f*UI.W-87;
        UI.Card(X,L,174,46,Aqua);
        const float Glow=UI.Action(X,L,174,46,EKeys::G);
        UI.Key(TEXT("G"),X+13,L+23,30);
        UI.Text(TEXT("Sculpt disk"),X+53,L+23,Theme.Body,Glow>0?Gold:Aqua);
    }
    UI.Dock({{TEXT("Space"),S.Paused?TEXT("Resume"):TEXT("Pause")},{TEXT("J"),S.Reverse?TEXT("Forward"):TEXT("Reverse")},
        {TEXT("Left"),TEXT("Earlier")},{TEXT("Right"),TEXT("Later")},{TEXT("Enter"),TEXT("Land")},{TEXT("Esc"),TEXT("Aurum")}});
}
