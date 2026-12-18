#include "Firmament.h"
#include "DayZero.h"
#include "Genesis.h"
#include "Hearth.h"
#include "Illumination.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include <cmath>

namespace Aurum
{
FVector MoonVector(const FOrbitRecipe& D,const FMoonRecipe& M,double Day)
{
    return Ellipse(M.OrbitRadii,0.,D.InclinationDeg+M.InclinationDeg,
        M.InitialDeg+360.*std::remainder(Day,M.PeriodDays)/M.PeriodDays);
}
// Area of the source covered by the occulting disc, in tangent-plane units.
double Coverage(double A,double B,double D)
{
    if(D>=A+B||A<=0||B<=0)return 0;
    if(D<=FMath::Abs(A-B))return FMath::Min(1.,B*B/(A*A));
    const double X=(D*D+A*A-B*B)/(2.*D);
    return FMath::Clamp((A*A*FMath::Acos(X/A)+B*B*FMath::Acos((D-X)/B)
        -D*FMath::Sqrt(FMath::Max(0.,A*A-X*X)))/(UE_DOUBLE_PI*A*A),0.,1.);
}
double Pull(double C,double Ratio,double Dist)
{
    // Equal satellite density. The degree-two term has zero spherical mean.
    const double Scale=Ratio*SkyRules.ReferenceDistance/(Dist*SkyRules.ReferenceMoonRadius);
    return SkyRules.LunarTideM*Scale*Scale*Scale*(1.5*C*C-.5);
}
double SeaSurface(const FOrbitRecipe& D,const FPose& P,double Day,FVector Up,bool IncludeNew=true)
{
    double Level=SkyRules.SolarTideM*(1.5*FMath::Square(Up|P.LocalSun)-.5)/FMath::Pow(P.AU.Size(),3.);
    for(const auto& M:D.Moons){
        if(!IncludeNew&&M.DiskMass>0.)continue;
        const FVector Dir=P.Orientation.UnrotateVector(MoonVector(D,M,Day)).GetSafeNormal();
        Level+=Pull(Up|Dir,M.RadiusRatio,M.OrbitRadii);
    }
    return SkyRules.MaxTideM*std::tanh(Level/SkyRules.MaxTideM);
}
struct FSign
{
    const TCHAR* Name;
    double RA,Dec;
    FVector2D Points[7];
    FVector Star(int I) const
    {
        const auto P=Points[I];
        return FVector(1,P.X*.0174533,P.Y*.0174533).GetSafeNormal()
            .RotateAngleAxis(-Dec,FVector::RightVector).RotateAngleAxis(RA,FVector::UpVector);
    }
};
const FSign Figures[]={
    {TEXT("The Kestrel"),18,22,{{-13,6},{-7,5},{0,-1},{2,4},{0,-1},{7,5},{12,7}}},
    {TEXT("The Lantern"),92,-16,{{-6,2},{0,8},{5,3},{4,-5},{0,-8},{-5,-4},{-6,2}}},
    {TEXT("The Sower"),163,28,{{-10,-6},{-2,-1},{0,5},{-2,-1},{4,-4},{8,1},{12,2}}},
    {TEXT("The Chalice"),243,-25,{{-9,7},{-5,1},{0,-2},{0,-8},{0,-2},{6,0},{9,6}}},
    {TEXT("The Serpent"),313,9,{{-13,-2},{-9,3},{-6,4},{0,-1},{5,-3},{9,4},{12,3}}},
    {TEXT("The Crown"),46,56,{{-12,3},{-7,-4},{-3,-2},{0,4},{3,-1},{7,-4},{12,4}}}
};
}
void AGenesis::BuildStarMap()
{
    if(StarMap||!FApp::CanEverRender())return;
    constexpr int Width=2048,Height=1024;
    StarMap=UTexture2D::CreateTransient(Width,Height,PF_B8G8R8A8);
    StarMap->SRGB=false;StarMap->NeverStream=true;StarMap->Filter=TF_Bilinear;
    auto& Data=StarMap->GetPlatformData()->Mips[0].BulkData;
    FColor* Pixels=static_cast<FColor*>(Data.Lock(LOCK_READ_WRITE));
    FMemory::Memzero(Pixels,Width*Height*sizeof(FColor));
    for(auto& Figure:Aurum::Figures)for(int I=0;I<7;I++){
        auto D=Figure.Star(I);
        double X=(.5+FMath::Atan2(D.Y,D.X)/(2*UE_DOUBLE_PI))*Width-.5;
        double Y=(.5-FMath::Asin(D.Z)/UE_DOUBLE_PI)*Height-.5;
        for(int V=int(Y)-12;V<=int(Y)+12;V++)for(int U=int(X)-18;U<=int(X)+18;U++){
            const double DX=(U-X)*FMath::Sqrt(1.-D.Z*D.Z),DY=V-Y;
            const double R=FMath::Sqrt(DX*DX+DY*DY);
            const double Glow=FMath::Exp(-R*R*1.24)+.087*FMath::Exp(-R*.51)+.14*FMath::Exp(-FMath::Abs(DX*DY)*4.-R*.42);
            FColor& P=Pixels[V*Width+(U+Width)%Width];
            P.R=FMath::Max(P.R,uint8(FMath::Min(255.,Glow*255.)));
        }
    }
    Data.Unlock();StarMap->UpdateResource();
}
Aurum::FReading AGenesis::ReadSky(int I,FVector Observer) const
{
    using namespace Aurum;
    FReading R;
    const auto& P=Poses[I];
    const auto& D=SolarWorlds[I];
    FVector Up=Observer.GetSafeNormal(),Sun=P.LocalSun;
    R.SolarRadius=SkyRules.SolarRadiusAU/P.AU.Size();
    for(int J=0;J<D.Moons.Num();J++){
        const auto& M=D.Moons[J];
        const bool Falling=Forming&&Birth->Sling.Ground&&Birth->Sling.Stage==Nursery::EStage::Fall&&M.DiskMass>0.;
        const FVector C=P.Orientation.UnrotateVector(Falling?Birth->Sling.Inbound(D,Birth->Sling.OrbitT):MoonVector(D,M,SystemDays));
        const FVector Ray=(C-Observer)/M.RadiusRatio;
        const double Gap=FVector::Dist(Ray.GetSafeNormal(),Sun);
        if((Up|Sun)>-R.SolarRadius)R.Occulted=FMath::Max(R.Occulted,Coverage(R.SolarRadius,1./Ray.Size(),Gap));
        if(J>=2)continue;
        R.Moons[J]=Ray;
        R.Phase[J]=.5-.5*(Ray.GetSafeNormal()|Sun);
        if((C|Sun)<0)R.Shadow[J]=Coverage(FMath::Asin(M.RadiusRatio/M.OrbitRadii),
            FMath::Max(0.,FMath::Asin(1./M.OrbitRadii)-R.SolarRadius),FMath::Acos(-(C.GetSafeNormal()|Sun)));
    }
    R.Tide=States[I].Freeze>0||States[I].Steam>0||D.SeaDatumM< -5000?0.:
        SeaSurface(D,P,SystemDays,Up);
    R.UnassistedTide=R.Tide;
    if(!D.Moons.IsEmpty()&&D.Moons.Last().DiskMass>0.&&States[I].Freeze<=0&&States[I].Steam<=0&&D.SeaDatumM>=-5000)
        R.UnassistedTide=SeaSurface(D,P,SystemDays,Up,false);
    for(int J=0,K=0;J<Poses.Num();J++){
        if(J==I)continue;
        FVector Dir=P.Orientation.UnrotateVector(Poses[J].AU-P.AU);
        double Bright=FMath::Clamp((SolarWorlds[J].RadiusKm/6371.)/Dir.Size(),.42,1.8);
        R.Wanderers[K++]=Dir.GetSafeNormal()*Bright;
        if((Dir|Up)<0)continue;
        for(int B=0;B<J;B++)if(B!=I){
            const FVector Other=P.Orientation.UnrotateVector(Poses[B].AU-P.AU).GetSafeNormal();
            if((Other|Up)<0)continue;
            double Angle=FMath::RadiansToDegrees(FMath::Acos(Other|Dir.GetSafeNormal()));
            if(Angle<R.Separation){R.Separation=Angle;R.First=B;R.Second=J;}
        }
    }
    return R;
}
void AGenesis::BindHeavens(UMaterialInstanceDynamic* M,int I)
{
    using namespace Aurum;
    bool Live=!InSystem&&States.IsValidIndex(I)&&!Gardening&&!AnnualView;
    Reading=Live?ReadSky(I,EyeMetres/Radius()):FReading{};
    auto Set=[&](FName Key,FVector D){M->SetVectorParameterValue(Key,FLinearColor(D.X,D.Y,D.Z));};
    const auto Basis=Live?Poses[I].Orientation.Inverse():InSystem?MapRotation:FQuat::Identity;
    Set(TEXT("SkyX"),Basis.GetAxisX());Set(TEXT("SkyZ"),Basis.GetAxisZ());
    Set(TEXT("Sundial"),FVector(Reading.SolarRadius,Reading.Occulted,Reading.Tide));
    Set(TEXT("TidalShift"),Axis*Reading.Tide*DrawScale);
    Set(TEXT("MoonOne"),Altitude<=70000.?Reading.Moons[0]:FVector::ZeroVector);
    // The close observation lens can borrow an unused diffuse bounce channel.
    // Aim above and behind the camera. No world light or sensory input changes.
    auto Bounce=Altitude<=70000.?Reading.Moons[1]:FVector::ZeroVector;
    if(DayWatch&&Live&&SolarWorlds[I].Moons.Num()<2){
        const auto& Lens=Biosphere::NurseryLaw;
        Bounce=(Axis-North*Lens.FillTilt).GetSafeNormal()*Lens.FillDistance;
    }
    Set(TEXT("MoonTwo"),Bounce);
    FVector Ratio=FVector::ZeroVector;
    if(Live)for(int J=0;J<FMath::Min(SolarWorlds[I].Moons.Num(),2);J++)Ratio[J]=SolarWorlds[I].Moons[J].RadiusRatio;
    if(DayWatch&&Live&&SolarWorlds[I].Moons.Num()<2)Ratio.Y=1.; // Keep the fill outside planetary eclipse shading.
    Ratio.Z=Camera->GetCameraComponent()->FieldOfView/SkyRules.NormalFieldDeg;
    Set(TEXT("LunarRadii"),Ratio);
    Set(TEXT("ImpactHeat"),FVector::ZeroVector);
    for(int J=0;J<8;J++)Set(*FString::Printf(TEXT("Roamer%d"),J),Reading.Wanderers[J]);
    BuildStarMap();
    if(StarMap)M->SetTextureParameterValue(TEXT("StarMap"),StarMap);
}

// Search successive local minima then refine in orbital time. A solar
// observer sits where the shadow axis intersects the sunward hemisphere.
bool AGenesis::WatchHeavens(Aurum::EView View)
{
    using namespace Aurum;
    if(InSystem||ActiveWorld<0||Inspect>=0||Gardening)return false;
    const auto& D=SolarWorlds[ActiveWorld];
    const bool Solar=View==EView::Solar;
    bool Alignment=Solar||View==EView::Lunar;
    if((Alignment||View==EView::Rise)&&D.Moons.IsEmpty())return false;
    if(View==EView::Impact&&SolarWorlds.Num()<2)return false;
    FSession S;
    S.Peak=SystemDays;S.View=View;
    FVector Place=Axis;
    auto PoseAt=[&](double Day){return Evaluate(D,StarMassSolar,Day,Tilts[ActiveWorld]);};
    if(Alignment||View==EView::Rise){
        double Best=DBL_MAX;
        for(int J=0;J<FMath::Min(2,D.Moons.Num());J++){
            const auto& M=D.Moons[J];
            auto Miss=[&](double T){
                const FVector A=PoseAt(T).AU.GetSafeNormal();
                return (MoonVector(D,M,T)/M.OrbitRadii+(Solar?A:-A)).SizeSquared();
            };
            double Step=FMath::Min(Poses[ActiveWorld].YearDays,M.PeriodDays)/24.;
            double Mid=SystemDays+Step,Prev=Miss(SystemDays),Curr=Miss(Mid);
            for(int K=0;K<4800;K++,Mid+=Step){
                double Next=Miss(Mid+Step);
                if(Curr<Prev&&Curr<Next){
                    double L=Mid-Step,H=Mid+Step;
                    for(int It=0;It<32;It++){
                        double A=(2*L+H)/3,B=(L+2*H)/3;
                        if(Miss(A)<Miss(B))H=B;else L=A;
                    }
                    const double T=(L+H)*.5;
                    const double Offset=FMath::Sqrt(Miss(T))*M.OrbitRadii;
                    double Score=Offset;
                    if(View==EView::Rise)Score=FMath::Abs(Offset/M.OrbitRadii-.17);
                    if(Score<Best){
                        Best=Score;S.Peak=T;S.Target=J;
                        double Rate=FMath::Max(.00001,FMath::Sqrt(Miss(T+.001)-FMath::Min(Miss(T),Miss(T+.001)))*1000.);
                        S.Span=Solar?(SkyRules.SolarRadiusAU/PoseAt(T).AU.Size()+M.RadiusRatio/M.OrbitRadii)*2.65/Rate:
                            (1.+M.RadiusRatio+SkyRules.SolarRadiusAU*M.OrbitRadii)*2.2/(M.OrbitRadii*Rate);
                    }
                    if(Score<(View==EView::Rise?.035:.25))break;
                }
                Prev=Curr;Curr=Next;
            }
        }
        if(Alignment&&Best>=1.)return false;
        const auto P=PoseAt(S.Peak);
        auto Moon=P.Orientation.UnrotateVector(MoonVector(D,D.Moons[S.Target],S.Peak));
        if(Solar){
            const auto Shift=FVector::VectorPlaneProject(Moon,P.LocalSun);
            Place=(Shift+P.LocalSun*FMath::Sqrt(FMath::Max(0.,1.-Shift.SizeSquared()))).GetSafeNormal();
        }else if(View==EView::Lunar){
            Place=(Moon.GetSafeNormal()+FVector::UpVector*.58).GetSafeNormal();
        }else{
            // Choose an ocean horizon. Let the satellite rise through it.
            const FVector Dir=Moon.GetSafeNormal();
            const double C=1./Moon.Size()+.003;
            double Score=-DBL_MAX;
            for(int K=0;K<360;K++){
                auto Tangent=FRotationMatrix::MakeFromX(Dir).GetUnitAxis(EAxis::Y).RotateAngleAxis(K,Dir);
                FVector Site=Dir*C+Tangent*FMath::Sqrt(1.-C*C);
                double Speed=((PoseAt(S.Peak+.001).Orientation.UnrotateVector(MoonVector(D,D.Moons[S.Target],S.Peak+.001)).GetSafeNormal()-Dir)|Site)*1000.;
                double Merit=Speed*100.+FMath::Clamp(-Sample(Site).Height,-3000.,500.)-400*(Site|P.LocalSun);
                if(Speed>.01&&Merit>Score){Place=Site;Score=Merit;S.Span=.016/Speed;}
            }
            if(Score==-DBL_MAX)return false;
        }
    }else if(View==EView::Shore){
        if(!FindShore(SystemDays,Place,S.Span))return false;

    }else if(View==EView::Chart){
        // Find a conjunction with both wanderers above a dark horizon.
        double Best=DBL_MAX;
        for(int K=0;K<1600;K++){
            double Day=SystemDays+K*Poses[ActiveWorld].YearDays/512.;
            const auto P=PoseAt(Day);
            FVector Rays[9];
            for(int I=0;I<Poses.Num();I++)if(I!=ActiveWorld){
                Rays[I]=(Evaluate(SolarWorlds[I],StarMassSolar,Day).AU-P.AU).GetSafeNormal();
                if((Rays[I]|P.AU.GetSafeNormal())<-.45)continue;
                for(int J=0;J<I;J++)if(J!=ActiveWorld){
                    const double Gap=FVector::Dist(Rays[I],Rays[J]);
                    const double Score=FMath::Abs(Gap-.074)+.003*K/1600;
                    if(Score<Best){
                        Best=Score;S.Peak=Day;S.Target=I;S.Partner=J;
                        Place=P.Orientation.UnrotateVector((Rays[I]+P.AU.GetSafeNormal()*.96+FVector::UpVector*.28).GetSafeNormal());
                    }
                }
            }
        }
        if(Best==DBL_MAX){S.Target=-1;Place=-Poses[ActiveWorld].LocalSun;}
        S.Span=FMath::Abs(D.SpinHours)/24.*.083;
    }else if(View==EView::Impact){
        S.Partner=(ActiveWorld+1)%SolarWorlds.Num();
    }
    ReturnFromSky();
    LeaveMigration();Atlas=Biosphere::EAtlas::Off;
    S.Direction=TimeRate;S.Paused=ClockPaused;
    CelestialNotice.Reset();Observatory=S;ClockPaused=false;TimeRate=1;Flying=false;
    Summit=FVector::ZeroVector;Axis=Place;Heading=0;
    Altitude=Requested=View==EView::Shore?SkyRules.ShoreAltitudeM:View==EView::Rise?10.:140.;
    if(View==EView::Impact){
        Clear();ReleaseSatellites();
        GlobeMeshes.SetNum(SolarWorlds.Num());
        const int Original=ActiveWorld;
        for(int I:{Original,S.Partner}){ApplyWorld(I);BuildGlobe(I,true);}
        ApplyWorld(Original);
    }
    UE_LOG(LogTemp,Display,TEXT("Observatory view=%d peak_day=%.8f span=%.7f"),int(View),S.Peak,S.Span);
    LookUp(0);
    return true;
}
bool AGenesis::FindShore(double MidDay,FVector& Place,double& Span) const
{
    using namespace Aurum;
    const auto& D=SolarWorlds[ActiveWorld];
    auto PoseAt=[&](double Day){return Evaluate(D,StarMassSolar,Day,Tilts[ActiveWorld]);};
    if(States[ActiveWorld].Freeze>0||States[ActiveWorld].Steam>0||SeaLevel< -5000)return false;
    FRandomStream R(Seed);double Best=-DBL_MAX;
    const auto Now=PoseAt(MidDay);
    Span=FMath::Abs(D.SpinHours)/24.*SkyRules.ShoreRotation;
    for(int K=0;K<700;K++){
        auto A=R.VRand(),B=R.VRand();
        if(Sample(A).Height<0||Sample(B).Height>=0)continue;
        for(int J=0;J<23;J++){
            auto Mid=(A+B).GetSafeNormal();
            if(Sample(Mid).Height>0)A=Mid;else B=Mid;
        }
        if((A|Now.LocalSun)<.72&&Best>-DBL_MAX)continue;
        double High=-DBL_MAX,Low=DBL_MAX,Daylight=1.;
        for(int Step=-4;Step<=4;Step++){
            double Day=MidDay+Step*Span/8.;
            const auto Pose=PoseAt(Day);
            const double Mu=A|Pose.LocalSun;
            Daylight=FMath::Min(Mu,Daylight);
            const double Level=SeaSurface(D,Pose,Day,A);
            High=FMath::Max(High,Level);Low=FMath::Min(Low,Level);
        }
        // Measure the beach across the camera footprint. A low sandbar can
        // vanish at high water, even if its slope at the centre looks good.
        const auto Meridian=FVector::VectorPlaneProject(FVector::UpVector,A).GetSafeNormal();
        const auto Parallel=A^Meridian;
        auto Height=[&](FVector V){return Sample((A+V/Radius()).GetSafeNormal()).Height;};
        auto Grade=[&](FVector V){return Height(V*SkyRules.GradeReachM)-Height(-V*SkyRules.GradeReachM);};
        const auto Inland=(Meridian*Grade(Meridian)+Parallel*Grade(Parallel)).GetSafeNormal();
        const auto Along=A^Inland;
        double Margin=DBL_MAX;
        for(double Y:{-SkyRules.BeachHalfLengthM,0.,SkyRules.BeachHalfLengthM}){
            const double Dry=Height(Inland*SkyRules.BeachHalfWidthM+Along*Y)-High;
            const double Wet=Low-Height(-Inland*SkyRules.BeachHalfWidthM+Along*Y);
            Margin=FMath::Min(Margin,FMath::Min(Dry,Wet));
        }
        const double Score=5.*Daylight+.5*(High-Low)-.33*FMath::Abs(Grade(Inland)-SkyRules.PreferredRiseM)-.6*FMath::Abs(A.Z)
            +3.*FMath::Clamp(Margin,-4.,1.5);
        if(Score>Best){Place=A;Best=Score;}
    }
    if(Best==-DBL_MAX)return false;
    return true;
}
FVector AGenesis::InlandDirection() const
{
    const auto N=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
    const auto E=Axis^N;
    const auto Slope=[&](FVector Tangent){
        return Sample((Axis+Tangent*(Aurum::SkyRules.GradeReachM/Radius())).GetSafeNormal()).Height-
               Sample((Axis-Tangent*(Aurum::SkyRules.GradeReachM/Radius())).GetSafeNormal()).Height;
    };
    return (N*Slope(N)+E*Slope(E)).GetSafeNormal(UE_SMALL_NUMBER,N);
}
FVector AGenesis::ShoreAim() const
{
    return (-Axis*.966+InlandDirection().RotateAngleAxis(72.,Axis)*.258).GetSafeNormal();
}
void AGenesis::LookUp(double Fraction)
{
    using namespace Aurum;
    auto& S=Observatory;
    S.Fraction=FMath::Clamp(Fraction,0.,1.);
    if(S.View==EView::Impact){ShowImpact();return;}
    SetDay(S.Peak+S.Span*(S.Fraction-.5));
    FVector Aim;
    double Fov=SkyRules.ChartFieldDeg;
    if(S.View==EView::Shore){
        Aim=ShoreAim();
    }else if(S.View==EView::Chart){
        Aim=S.Target<0?Axis:Poses[ActiveWorld].Orientation.UnrotateVector((Poses[S.Target].AU-Poses[ActiveWorld].AU).GetSafeNormal());
        if(S.Partner>=0){
            const auto& P=Poses[ActiveWorld];
            Aim=(Aim+P.Orientation.UnrotateVector((Poses[S.Partner].AU-P.AU).GetSafeNormal())).GetSafeNormal();
            FVector Closest=Aim;double Best=-1.;
            for(const auto& Sign:Figures){
                FVector Centre=P.Orientation.UnrotateVector(Sign.Star(2));
                if((Centre|Axis)>.24&&(Centre|Aim)>Best){Best=Centre|Aim;Closest=Centre;}
            }
            if(Best>.69)Aim=(Aim+Closest*.72).GetSafeNormal();
            Fov=80.;
        }
    }else{
        const auto& M=SolarWorlds[ActiveWorld].Moons[S.Target];
        const auto Moon=MoonOffset(ActiveWorld,S.Target)/Radius()-Axis;
        Aim=S.View==EView::Solar?Light:Moon.GetSafeNormal();
        double Angle=S.View==EView::Solar?SkyRules.SolarRadiusAU/Poses[ActiveWorld].AU.Size():M.RadiusRatio/Moon.Size();
        if(S.View==EView::Rise){
            const FVector Flat=FVector::VectorPlaneProject(Aim,Axis).GetSafeNormal();
            Aim=(Flat+Axis*.005).GetSafeNormal();
        }
        Fov=FMath::RadiansToDegrees(Angle)*(S.View==EView::Rise?11.5:S.View==EView::Solar?8.:6.8);
    }
    Camera->GetCameraComponent()->SetFieldOfView(Fov);
    const auto Meridian=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal(UE_SMALL_NUMBER,FVector::ForwardVector);
    Heading=FMath::RadiansToDegrees(FMath::Atan2(Aim|(Axis^Meridian),Aim|Meridian));
    PitchOffset=90.+FMath::RadiansToDegrees(FMath::Asin(Aim|Axis))-BasePitch();
    Refresh();
}
void AGenesis::ReturnFromSky()
{
    if(Observatory.View==Aurum::EView::Free)return;
    if(Observatory.View==Aurum::EView::Impact)ReleaseGlobes();
    Camera->GetCameraComponent()->SetFieldOfView(Aurum::SkyRules.NormalFieldDeg);
    TimeRate=Observatory.Direction;ClockPaused=Observatory.Paused;
    Observatory={};PitchOffset=0;
}

namespace Aurum
{
// Radial encounter at constant bulk density. Integrate backwards from
// contact by the two-body energy integral. After contact the picture is a
// volume-preserving coalescence illustration, not fluid dynamics.
FEncounter Encounter(double A,double B,double Fraction)
{
    FEncounter E;
    const double R=A+B,Q=A*A*A,W=B*B*B;
    E.Ratio=W/(Q+W);
    E.FinalRadius=std::cbrt(Q+W);
    const double Mass=4.*UE_DOUBLE_PI/3.*SkyRules.BulkDensityKgM3*(Q+W);
    const double Escape2=2.*6.67430e-11*Mass/R;
    const double Start2=FMath::Square(SkyRules.ApproachMps);
    E.ContactSpeed=FMath::Sqrt(Start2+Escape2);
    E.Energy=.5*Mass*E.Ratio*(1.-E.Ratio)*(Start2+Escape2);
    E.Hours=(Fraction-.39)*R/E.ContactSpeed/3600.*(Fraction<.39?4.7:8.0);
    E.Distance=R;
    if(E.Hours<0){
        const double Step=-E.Hours*3600./64.;
        for(int I=0;I<64;I++){
            const double Mid=E.Distance+.5*Step*FMath::Sqrt(Start2+Escape2*R/E.Distance);
            E.Distance+=Step*FMath::Sqrt(Start2+Escape2*R/Mid);
        }
    }else{
        E.Distance=FMath::Max(0.,R-E.Hours*3600.*E.ContactSpeed);
        E.Heat=FMath::Exp(-E.Hours/SkyRules.CoolingHours);
    }
    return E;
}
}
void AGenesis::ShowImpact()
{
    const int A=ActiveWorld,B=Observatory.Partner;
    const double R=Radius(),Other=SolarWorlds[B].RadiusKm*1000.;
    const auto E=Aurum::Encounter(R,Other,Observatory.Fraction);
    const double Melt=1.-E.Distance/(R+Other);
    const double Sink=FMath::SmoothStep(0.,1.,FMath::Clamp(Melt,0.,1.));
    const double Unit=4100./(R+Other)*(1.+1.12*FMath::SmoothStep(.12,.74,Observatory.Fraction));
    const FVector Line(0,.97,.2431);
    Camera->GetCameraComponent()->SetFieldOfView(Aurum::SkyRules.NormalFieldDeg);
    Camera->SetActorRotation(FRotator::ZeroRotator);
    Sky->SetWorldScale3D(FVector(200000.));
    BindSky(Air,-1);
    Air->SetVectorParameterValue(TEXT("Weather"),FLinearColor(1,0,1));
    Air->SetVectorParameterValue(TEXT("Solar"),FLinearColor(-1,0,0));
    Air->SetVectorParameterValue(TEXT("Centre"),FLinearColor(-20000,0,0));
    // Project the hot ejecta shell into the sky behind the remnant.
    Air->SetVectorParameterValue(TEXT("ImpactHeat"),FLinearColor(E.Heat,FMath::Max(0.,E.Hours),Unit*E.FinalRadius/20000.));
    for(int I:{A,B}){
        const bool Host=I==A;
        auto* Mesh=GlobeMeshes[I].Get();
        Mesh->SetVisibility(Host||Sink<1.);
        if(!Mesh->IsVisible())continue;
        const double Size=Unit*(Host?std::cbrt(R*R*R+Sink*Other*Other*Other):Other*std::cbrt(1.-Sink));
        const auto Center=FVector(20000,0,0)+Line*(Unit*E.Distance*((Host?0.:1.)-E.Ratio));
        FQuat Rot=FQuat(FVector::UpVector,(Host?1.:-1.)*E.Hours*.24)*Poses[I].Orientation;
        Mesh->SetWorldTransform(FTransform(Rot,Center,FVector(Size)));
        auto* Mat=CastChecked<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
        BindSky(Mat,I,Rot);
        Mat->SetVectorParameterValue(TEXT("Centre"),FLinearColor(Center.X,Center.Y,Center.Z));
        Mat->SetVectorParameterValue(TEXT("Solar"),FLinearColor(-.57f,.54f,.61f));
        Mat->SetVectorParameterValue(TEXT("Weather"),FLinearColor(Size/(Host?R:Other),0,Size));
        Mat->SetVectorParameterValue(TEXT("ImpactHeat"),FLinearColor(E.Heat,FMath::Max(0.,Melt),Host?1.:-1.));
    }
}

void AGenesis::DrawHeavens(AHearthHUD& Hud,int W,int H)
{
    using namespace Aurum;
    using namespace Illumination;
    if(W<1||H<1)return;
    FSheet UI(Hud,*this,W,H);
    const auto& S=Observatory;
    const auto& D=SolarWorlds[ActiveWorld];
    const bool Impact=S.View==EView::Impact;
    const float Left=Theme.Margin,Right=UI.W-Theme.Margin;
    const float Top=Theme.Margin-9.f*(1.f-UI.Enter);
    FString Title,Value;
    FString Date=FString::Printf(TEXT("Day %.3f"),SystemDays);
    FString Sub=FString::Printf(TEXT("Tide    %+.2f m"),Reading.Tide);
    EGlyph Symbol=EGlyph::Moon;
    FLinearColor Accent=Gold;

    if(S.View==EView::Chart){
        Title=TEXT("The wandering stars");
        Value=TEXT("Aurum    /    Sky chart");
        Symbol=EGlyph::Star;
        const auto& P=Poses[ActiveWorld];
        auto* PC=GetWorld()->GetFirstPlayerController();
        auto Project=[&](FVector Ray,FVector2D& Mark){
            const FVector Local=P.Orientation.UnrotateVector(Ray.GetSafeNormal());
            if((Local|Axis)<=.01||(Local|Camera->GetActorForwardVector())<=.45||
                !PC->ProjectWorldLocationToScreen(Local*10000.,Mark))return false;
            Mark/=UI.U;
            return true;
        };
        // Layout in the same design space as the optics and the command strip.
        // First reserve the instruments, then label the planets before the stars.
        TArray<FBox2D> Occupied;
        Occupied.Emplace(FVector2D(0,0),FVector2D(Left+421,Top+126));
        Occupied.Emplace(FVector2D(Right-302,0),FVector2D(UI.W,Top+126));
        auto Annotate=[&](const FString& Name,const FVector2D& At,bool Planet,int Side){
            const float Size=Planet?Theme.Body:Theme.Small;
            const float Span=UI.Measure(Name,Size)+26;
            if(At.X<Left||At.X>Right||At.Y<Left||At.Y>UI.H-86)return;
            const FLinearColor Hue=Planet?Gold:Aqua;
            for(int V:{Side,-Side})for(int J:{1,-1}){
                const float X=float(At.X)+J*(26.f+Span*.5f);
                const float Y=float(At.Y)+V*33.f;
                const FVector2D Half(Span*.5f,16);
                const FBox2D Box(FVector2D(X,Y)-Half,FVector2D(X,Y)+Half);
                if(Box.Min.X<Left||Box.Max.X>Right||Box.Min.Y<Left||Box.Max.Y>UI.H-90||
                    Occupied.ContainsByPredicate([&](const FBox2D& Taken){return Taken.Intersect(Box);}))continue;
                Occupied.Add(Box);
                UI.Line(At.X+J*8,At.Y+V*8,At.X+J*29,Y,Hue);
                UI.Rect(X-Span*.5f,Y-14,Span,28,Ink);
                UI.Text(Name,X,Y,Size,Hue,.5f);
                return;
            }
        };
        for(const auto& Sign:Figures){
            FVector2D A=FVector2D::ZeroVector,B;
            bool Last=false;
            for(int K=0;K<7;K++){
                const bool On=Project(Sign.Star(K),B);
                if(On&&Last)UI.Line(A.X,A.Y,B.X,B.Y,FLinearColor(.38f,.68f,1.f,.51f),1.4f);
                if(On)A=B;
                Last=On;
            }
        }
        FVector2D At;
        for(int I=0;I<Poses.Num();I++)if(I!=ActiveWorld&&Project(Poses[I].AU-P.AU,At))
            Annotate(SolarWorlds[I].Name,At,true,I==S.Target?-1:1);
        for(const auto& Sign:Figures)if(Project(Sign.Star(2),At))Annotate(Sign.Name,At,false,1);
        if(Reading.Separation<=SkyRules.AppulseDeg){
            Value=FString::Printf(TEXT("%s  +  %s    /    %.2f° apart"),*SolarWorlds[Reading.First].Name,*SolarWorlds[Reading.Second].Name,Reading.Separation);
        }
    }else if(S.View==EView::Shore){
        Title=TEXT("The breathing sea");
        Value=FString::Printf(TEXT("Tide  %+.2f m     /     F   Touch sea"),Reading.Tide);
        Sub=FString::Printf(TEXT("%d moon%s   +   Aurum"),D.Moons.Num(),D.Moons.Num()==1?TEXT(""):TEXT("s"));
        Symbol=EGlyph::Wave;Accent=Aqua;
        if(!D.Moons.IsEmpty()&&D.Moons.Last().DiskMass>0.){
            const auto& New=D.Moons.Last();
            const double Difference=Reading.Tide-Reading.UnassistedTide;
            Sub=FString::Printf(TEXT("%s    /    %+.2f m at this shore"),*New.Name,Difference);
            const float X=Left,Y=Top+130,Width=365,Height=75;
            UI.Card(X,Y,Width,151,Aqua);
            UI.Text(FString::Printf(TEXT("With %s   %+.2f m"),*New.Name,Reading.Tide),X+16,Y+23,Theme.Small,Aqua);
            UI.Text(FString::Printf(TEXT("Without   %+.2f m"),Reading.UnassistedTide),X+Width-16,Y+23,Theme.Small,Gold,1);
            FVector2D Prev[2];
            const float Mid=Y+76;
            UI.Line(X+16,Mid,X+Width-16,Mid,Slate.CopyWithNewOpacity(.38f));
            for(int K=0;K<=80;++K){
                const double Day=S.Peak+S.Span*(K/80.-.5);
                auto Pose=Evaluate(D,StarMassSolar,Day,Tilts[ActiveWorld]);
                for(int J=0;J<2;J++){
                    const double Level=SeaSurface(D,Pose,Day,Axis,J==1);
                    FVector2D At(X+16+(Width-32)*K/80.,Mid-Level*Height/(2.*SkyRules.MaxTideM));
                    if(K>0)UI.Line(Prev[J].X,Prev[J].Y,At.X,At.Y,J?Aqua:Gold,J?2.5f:1.6f);
                    Prev[J]=At;
                }
            }
            const float Marker=X+16+(Width-32)*S.Fraction;
            UI.Line(Marker,Y+37,Marker,Y+115,Ivory,1.5f);
            UI.Text(TEXT("Same coast and date"),X+16,Y+132,Theme.Caption,Slate);
            UI.Text(FString::Printf(TEXT("%.1f days"),S.Span),X+Width-16,Y+132,Theme.Caption,Ivory,1);
        }
    }else if(Impact){
        const auto& Other=SolarWorlds[S.Partner];
        const auto E=Encounter(Radius(),Other.RadiusKm*1000.,S.Fraction);
        Title=FString::Printf(TEXT("%s   /   %s"),*D.Name,*Other.Name);
        Value=E.Hours<0?TEXT("On approach"):E.Distance>0?TEXT("First contact"):TEXT("Molten remnant");
        Date=FString::Printf(TEXT("%+.2f h from contact"),E.Hours);
        Sub=FString::Printf(TEXT("%.2f km/s    /    %.2e J"),E.ContactSpeed*.001,E.Energy);
        Symbol=EGlyph::Bolt;Accent=E.Hours<0?Gold:Rose;
    }else{
        const auto& Name=D.Moons[S.Target].Name;
        if(S.View==EView::Solar){
            Title=Reading.Occulted>.999?TEXT("Totality"):TEXT("Solar eclipse");
            Value=FString::Printf(TEXT("%s   /   %.1f%% of Aurum covered"),*Name,Reading.Occulted*100.);
            Symbol=EGlyph::Sun;
        }else{
            const bool Rising=S.View==EView::Rise;
            Title=Rising?TEXT("Amber moonrise"):Reading.Shadow[S.Target]>.95?TEXT("Blood moon"):TEXT("Lunar eclipse");
            Value=FString::Printf(TEXT("%s    %.0f%% full    %.0f%% in shadow"),*Name,Reading.Phase[S.Target]*100.,Reading.Shadow[S.Target]*100.);
            if(!Rising)Accent=FMath::Lerp(Aqua,Rose,float(Reading.Shadow[S.Target]));
        }
    }
    UI.Card(Left,Top,407,112,Accent);
    const float CX=Left+50,CY=Top+56;
    UI.Arc(CX,CY,30,0,360,FLinearColor(.13f,.23f,.33f,.72f),2);
    if(S.Fraction>0)UI.Arc(CX,CY,30,-90,-90+float(S.Fraction)*360,Accent,2.5f);
    UI.Icon(Symbol,CX,CY,35,Accent);
    UI.Text(Impact?FString(TEXT("COLLISION STUDY")):D.Name.ToUpper()+TEXT("    /    OBSERVATORY"),
        Left+97,Top+24,Theme.Caption,Accent,0,289);
    UI.Text(Title,Left+97,Top+55,Theme.Head,Ivory,0,289);
    UI.Text(Value,Left+97,Top+87,Theme.Small,Aqua,0,289);

    UI.Card(Right-288,Top,288,112,Aqua);
    const TCHAR* Mode=ClockPaused?TEXT("Paused"):TimeRate<0?TEXT("Reversing"):TEXT("Tracking");
    UI.Icon(EGlyph::Clock,Right-257,Top+26,20,Aqua);
    UI.Text(Mode,Right-236,Top+26,Theme.Small,Aqua);
    UI.Text(FString::Printf(TEXT("%.0f%%"),S.Fraction*100.),Right-20,Top+26,Theme.Small,Slate,1);
    UI.Text(Date,Right-267,Top+56,23,Ivory,0,247);
    UI.Text(Sub,Right-267,Top+87,Theme.Small,Gold,0,247);
    const FHint Play{TEXT("P"),ClockPaused?TEXT("Resume"):TEXT("Pause")};
    const FHint Reverse{TEXT("J"),TimeRate<0?TEXT("Forward"):TEXT("Reverse")};
    if(Impact)UI.Dock({{TEXT("X"),TEXT("Change world")},Play,Reverse,{TEXT("Space"),TEXT("Replay")},{TEXT("Esc"),TEXT("Return")}});
    else UI.Dock({{TEXT("1"),TEXT("Lunar")},{TEXT("2"),TEXT("Solar")},{TEXT("3"),TEXT("Rise")},{TEXT("4"),TEXT("Tides")},
        {TEXT("5"),TEXT("Stars")},{TEXT("6"),TEXT("Impact")},Play,Reverse,{TEXT("Space"),TEXT("Replay")},{TEXT("Esc"),TEXT("Return")}});
}
