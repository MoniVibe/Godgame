#include "Dusk.h"
#include "Genesis.h"
#include "Hearth.h"
#include "Illumination.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include <cmath>

void AGenesis::AdvanceUI(double Dt)
{
    const int Scene=Comparing?1:InSystem?2+int(Survey):Gardening?4:Divine?5:Twilight?6:
        Observatory.View!=Aurum::EView::Free?8+int(Observatory.View):
        Follow>=0?16+int(AnnualView):20+int(Atlas);
    const int Context=Scene+32*int(Expanded)+64*int(Help)+128*(ActiveWorld+1);
    UITime+=Dt;
    UIAge=Context==UIContext?UIAge+Dt:0.;
    UIContext=Context;
}
double AGenesis::AmbienceTime() const
{
    if(Twilight)return DreamFraction*Dusk::Rules.Seconds;
    if(Gardening&&Forest)return Forest->Now.Age+(ReverseGarden?-GardenFraction:GardenFraction);
    if(States.IsValidIndex(ActiveWorld))return std::remainder(States[ActiveWorld].LocalTurns,256.)*RotationSeconds;
    return 0.;
}

bool AGenesis::BeginTwilight()
{
    using namespace Dusk;
    if(InSystem||ActiveWorld<0||Inspect>=0||Gardening||Divine||Twilight)return false;
    PrepareRanges();
    if(!Migration||Migration->Tracks.IsEmpty())return false;
    // Scout the next rotation for open ground, a moving herd and a low
    // sidelight. Only evaluate candidates, never move an animal for the shot.
    const auto& D=SolarWorlds[ActiveWorld];
    const double Date=SystemDays;
    double Best=-DBL_MAX;
    int Route=-1;
    for(int J=0;J<=Rules.LookAheadSteps;J++){
        SystemDays=Date+FMath::Abs(D.SpinHours)/24.*J/Rules.LookAheadSteps;
        const auto Pose=Aurum::Evaluate(D,StarMassSolar,SystemDays,Tilts[ActiveWorld]);
        for(int K=0;K<Migration->Tracks.Num();K++){
            const auto H=Migration->Locate(*this,K);
            if(H.Speed<100.)continue;
            const double Sun=Pose.LocalSun|H.D;
            if(FMath::Abs(Sun-Rules.SunSin)>.25)continue;
            const auto S=Sample(H.D);
            if(!S.Habitat().Food||S.Height<5.)continue;
            const auto Side=H.D^H.Forward;
            const double Rim=Side|Pose.LocalSun;
            const double Score=2.1*FMath::Abs(Rim)-9.*FMath::Abs(Sun-Rules.SunSin)
                -1.6*S.Habitat().Trees-S.Cloud-.3*S.Rock+FMath::Min(1.,H.Speed/20000.);
            if(Score>Best){
                Best=Score;Route=K;DreamStart=SystemDays;
                DreamSpeed=Biosphere::RangeRules.WalkMps/H.Speed;
                DreamFlank=Rim>0.?-1.:1.;
            }
        }
    }
    SystemDays=Date;
    if(Route<0)return false;
    LeaveMigration();
    Twilight=true;DreamPaused=ClockPaused;DreamRate=TimeRate;
    TimeRate=1;ClockPaused=false;Follow=Picked=Route;Flying=false;FilmTime=0;Ascending=false;
    Summit=FVector::ZeroVector;CelestialNotice.Reset();
    TwilightCamera(0);
    UE_LOG(LogTemp,Display,TEXT("Twilight route=%d day=%.8f grazing_speed_days_per_s=%.8f sun_sin=%.4f"),
        Follow,DreamStart,DreamSpeed,Light|Axis);
    return true;
}
void AGenesis::TwilightCamera(double Fraction)
{
    using namespace Dusk;
    if(!Twilight)return;
    DreamFraction=FMath::Clamp(Fraction,0.,1.);
    if(Fraction>=1.||Fraction<0.)ClockPaused=true;
    SetDay(DreamStart+DreamFraction*Rules.Seconds*DreamSpeed);
    const auto H=Migration->Locate(*this,Follow);
    const auto Side=H.D^H.Forward;
    const double Dive=FMath::SmoothStep(0.,Rules.GlideEnd,DreamFraction);
    const double Glide=FMath::SmoothStep(.33,1.,DreamFraction);
    const double Drop=FMath::SmoothStep(.12,.60,DreamFraction);
    const double Pull=FMath::Lerp(1.55,.77,Glide);
    const auto Focus=(H.D+H.Forward*(Rules.TrailLengthM/Radius())).GetSafeNormal();
    const double Angle=ReducedMotion?0.:FMath::Lerp(-24.,17.,Glide);
    const auto Shoulder=(Side*DreamFlank).RotateAngleAxis(Angle,H.D);
    const double High=FMath::Loge(Radius()*2.6),Low=FMath::Loge(FMath::Max(FloorMetres,Rules.EyeM));
    Altitude=Requested=FMath::Exp(FMath::Lerp(High,Low,Dive));
    // Sweep in along the terminator. A bounded arc keeps the herd in view
    // while the horizon enters frame, then blends into the close chase.
    const double Horizon=Rules.WideArcRadians*Radius();
    const double Fade=FMath::SmoothStep(.14,.31,DreamFraction)*FMath::SmoothStep(6.,Rules.LowArcHeightM,Altitude);
    const double Arc=ReducedMotion?0.:Fade*Horizon*FMath::Tanh(Rules.StandOffHeights*Altitude/Horizon);
    const double Back=Rules.TrackingM*Pull*Drop+Arc;
    Axis=(Focus+Shoulder*(Back/Radius())).GetSafeNormal();
    const FVector NorthPole=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal(UE_SMALL_NUMBER,FVector::ForwardVector);
    const auto Target=(Focus-Shoulder*(1./Radius())).GetSafeNormal();
    const auto Aim=FVector::VectorPlaneProject(Target,Axis).GetSafeNormal(1.e-24,-Shoulder);
    Heading=FMath::RadiansToDegrees(FMath::Atan2(Aim|(Axis^NorthPole),Aim|NorthPole));
    const auto AimPoint=Focus*(Radius()+Sample(Focus,false).SurfaceHeight()+1.68);
    const auto CameraPoint=Axis*(Radius()+Sample(Axis,false).SurfaceHeight()+Altitude);
    const double GroundAngle=FMath::RadiansToDegrees(FMath::Atan2((AimPoint-CameraPoint)|Aim,
        FMath::Max(.2,(CameraPoint-AimPoint)|Axis)));
    PitchOffset=GroundAngle-BasePitch();
    Refresh();
}
void AGenesis::EndTwilight()
{
    if(!Twilight)return;
    Twilight=false;LeaveMigration();ClockPaused=DreamPaused;TimeRate=DreamRate;
    if(Wisps)Wisps->SetVisibility(false);
}

// Seeded insect swarms use an absolute-time path so pause and rewind work
// without particle history. A second set of trajectories lifts off the grass
// in the wake of individual hooves sampled from the live herd.
void AGenesis::RenderWisps()
{
    using namespace Dusk;
    MoteCount=0;
    if(Wisps)Wisps->SetVisibility(false);
    if(InSystem||Comparing||Inspect>=0||ActiveWorld<0||Altitude>Rules.MaxAltitudeM||AnnualView||
        Observatory.View!=Aurum::EView::Free||!Here.Habitat().Food||!FApp::CanEverRender())return;
    const double Evening=1.-FMath::SmoothStep(.075,.53,Axis|Light);
    const double Life=FMath::Clamp(.32+Here.Rain,0.,1.)*(1.-Here.Ice);
    const double Time=AmbienceTime();
    const double Fade=Life*(1.-FMath::SmoothStep(Rules.MaxAltitudeM*.48,Rules.MaxAltitudeM,Altitude));
    const FVector Origin=Axis*Radius();
    const auto Facing=Camera->GetActorForwardVector();
    const FVector Right=Camera->GetActorRightVector(),Up=Camera->GetActorUpVector();
    TArray<FVector> V,N;TArray<FVector2D> UV;TArray<FColor> C;TArray<int32> Id;
    auto Mote=[&](FVector P,double Phase,double LightPower,bool Teal){
        const FVector At=P-EyeMetres;
        if((At|Facing)<1.5||At.SizeSquared()>FMath::Square(Rules.SwarmRadiusM*1.45))return;
        double R=Rules.MoteRadiusM*(.62+.38*FMath::Sin(Phase*.71))*(1.+At.Size()*.012);
        R*=FMath::SmoothStep(1.5,4.,At.Size())*(1.-FMath::SmoothStep(28.,48.,At.Size()));
        if(R<.002)return;
        const int Start=V.Num();
        const auto Glow=Teal?FColor(29,255,201):FColor(255,169,44);
        const double Bright=Fade*LightPower*(.56+.44*FMath::Sin(Time*2.31+Phase));
        if(Bright<.075)return;
        V.Append({At+Right*R,At+Up*R*1.54,At-Right*R,At-Up*R*1.54,At});
        for(int K=0;K<4;K++){
            N.Add(-Facing);UV.Emplace(4.,Bright*.29);C.Add(Glow);
            Id.Append({Start+K,Start+(K+1)%4,Start+4});
        }
        N.Add(-Facing);UV.Emplace(4.,Bright*2.85);C.Add(FColor(255,240,161));
        ++MoteCount;
    };
    const double Drift=ReducedMotion?0.:Rules.DriftM;
    const FVector Reference=Follow>=0&&Migration?Migration->Locate(*this,Follow).D:Axis;
    // Generate in the two least foreshortened planet coordinates. Solve
    // the third on the sphere before sampling terrain. A seed belongs to
    // a cell, so the camera can fly through a swarm or retrace its path.
    const auto Abs=Axis.GetAbs();
    const int Z=Abs.Z>Abs.X&&Abs.Z>Abs.Y?2:Abs.X>Abs.Y?0:1;
    const int X=(Z+1)%3,Y=(Z+2)%3;
    const int HomeX=FMath::FloorToInt(Origin[X]/Rules.CellM),HomeY=FMath::FloorToInt(Origin[Y]/Rules.CellM);
    const int Reach=FMath::CeilToInt((Rules.SwarmRadiusM+Drift)/Rules.CellM);
    const double Population=FMath::Lerp(double(Rules.PollenCount),double(Rules.SwarmCount),Evening);
    const double Density=Population*FMath::Square(Rules.CellM/Rules.SwarmRadiusM)/(UE_DOUBLE_PI*Abs[Z]);
    for(int I=HomeX-Reach;I<=HomeX+Reach;I++)for(int J=HomeY-Reach;J<=HomeY+Reach;J++){
        FRandomStream Stream(Seed^int32(uint32(I)*73856093u)^int32(uint32(J)*19349663u)^Z);
        for(int K=0;K<Density;++K){
            FVector Q;
            Q[X]=(I+Stream.FRand())*Rules.CellM;
            Q[Y]=(J+Stream.FRand())*Rules.CellM;
            Q[Z]=FMath::Sign(Axis[Z])*FMath::Sqrt(FMath::Square(Radius())-Q[X]*Q[X]-Q[Y]*Q[Y]);
            const double Phase=Stream.FRand()*87.,Height=.52+Stream.FRand()*4.35;
            const double D=FVector::Dist(Q,Origin)/Rules.SwarmRadiusM;
            if(D>1.||((Q-Origin)|Facing)<-7.)continue;
            const double S=Time*(.65+.24*FMath::Sin(Phase))+Phase;
            const FVector U=Q/Radius();
            FVector P=U*(Radius()+Sample(U,false).SurfaceHeight()+Height);
            P[X]+=Drift*FMath::Sin(S);P[Y]+=Drift*FMath::Cos(1.3*S);
            P+=U*(Drift*.6*FMath::Cos(S*1.7));
            const double Bloom=FMath::Clamp(Density-K,0.,1.)*(1.-FMath::SmoothStep(.74,1.,D));
            Mote(P,Phase,(.93+Evening*Rules.LanternLight)*Bloom,Evening>.32&&K%4==1);
        }
    }
    if(Follow>=0&&Migration&&Evening>.12&&Reference.Equals(Axis,Rules.SwarmRadiusM*3./Radius())){
        const auto Herd=Migration->Locate(*this,Follow);
        const auto& Cattle=Migration->Tracks[Follow];
        for(int K=0;K<Cattle.Members;K++){
            auto Elk=Cattle.Member(*this,Herd,K);
            if((Elk.Position-EyeMetres).SizeSquared()>FMath::Square(Rules.SwarmRadiusM))continue;
            for(int J=0;J<Rules.ThreadsPerElk;J++){
                const double Phase=K*17.63+J*3.75;
                const double T=FMath::Frac(FMath::Abs(Elk.Stride*.037+Phase));
                const double Lift=FMath::Sin(T*UE_DOUBLE_PI);
                const FVector Spot=Elk.Position-Herd.Forward*(T*4.)+Axis*(.16+Lift*(1.6+FMath::Cos(Phase)))+
                    (Axis^Herd.Forward)*FMath::Sin(Phase+T*2.);
                Mote(Spot,Phase,Evening*Rules.LanternLight*Lift*Lift*1.9,K%3!=0);
            }
        }
    }
    if(V.IsEmpty())return;
    if(!Wisps)Wisps=Acquire();
    Wisps->SetWorldTransform(FTransform(FQuat::Identity,FVector::ZeroVector,FVector(DrawScale)));
    Wisps->SetVisibility(true);
    Wisps->CreateMeshSection(0,V,Id,N,UV,C,{},false);
}


void AGenesis::DrawGrace(AHearthHUD& Hud,int W,int H)
{
    using namespace Illumination;
    const auto& B=Blessing;
    FSheet UI(Hud,*this,W,H);
    const auto Accent=B.Water?Aqua:Gold;
    float X=Theme.Margin-18*(1-UI.Enter),Y=Theme.Margin;
    UI.Card(X,Y,325,126,Accent);
    UI.Icon(EGlyph::Hand,X+36,Y+46,38,Accent);
    UI.Text(TEXT("DIVINE TOUCH"),X+72,Y+24,Theme.Caption,Accent);
    UI.Text(B.Water?TEXT("Ripple"):TEXT("First bloom"),X+72,Y+54,Theme.Head,Ivory);
    UI.Text(ClockPaused?TEXT("Press P to resume"):TimeRate<0?TEXT("Press J to move forward"):
        !B.Valid?TEXT("Find nearby ground"):B.Held?TEXT("Release to cast"):B.Water?TEXT("Touch the water"):
        B.Fertile?FString::Printf(TEXT("%d flowers in bloom"),B.Flowers):TEXT("No fertile soil"),X+23,Y+88,Theme.Small,Slate);
    UI.Bar(X+23,Y+106,279,B.Charge,Accent);
    UI.Dock({{TEXT("Hold LMB"),TEXT("Gather")},{TEXT("Release"),TEXT("Cast")},{TEXT("P"),ClockPaused?TEXT("Play"):TEXT("Pause")},
        {TEXT("J"),TimeRate<0?TEXT("Forward"):TEXT("Rewind")},{TEXT("F"),TEXT("Return")}});
}
void AGenesis::DrawTwilight(AHearthHUD& Hud,int W,int H)
{
    using namespace Illumination;
    FSheet UI(Hud,*this,W,H);
    const auto& Herd=Migration->Tracks[Follow];
    float X=Theme.Margin,Y=Theme.Margin-14*(1-UI.Enter);
    UI.Card(X,Y,335,110,Aqua);
    UI.Icon(EGlyph::Paw,X+35,Y+46,34,Gold);
    UI.Text(TEXT("AT TWILIGHT"),X+72,Y+24,Theme.Caption,Gold);
    UI.Text(TEXT("The lantern herd"),X+72,Y+53,Theme.Head,Ivory);
    UI.Text(FString::Printf(TEXT("%s    /    %d %s"),*SolarWorlds[ActiveWorld].Name,Herd.Members,
        Biosphere::Grazers[Herd.Kind].Name),X+23,Y+86,Theme.Small,Aqua);
    UI.Bar(UI.W*.5f-184,UI.H-91,368,DreamFraction);
    UI.Dock({{TEXT("P"),ClockPaused?TEXT("Play"):TEXT("Pause")},{TEXT("J"),TimeRate<0?TEXT("Forward"):TEXT("Rewind")},
        {TEXT("Space"),TEXT("Replay")},{TEXT("Esc"),TEXT("Return")}});
}
