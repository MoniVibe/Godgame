#include "DayZero.h"
#include "Illumination.h"
#include "ProceduralMeshComponent.h"

namespace Nursery
{
// Census the pre-impact terrain. A lineage can only recolonise from viable,
// moist uplands on the sheltered hemisphere. Store the losses on the body.
void FSling::SurveyLife(AGenesis& P,FLunarDebris& R)
{
    const int I=P.Birth->Target;
    P.ApplyWorld(I);
    R.EpochMyr=P.AgeMyr;
    R.Severity=FMath::Clamp(R.BasinChord/Recovery.FullLossChord,0.,1.);
    static_assert(uint32(Biosphere::EZone::Count)<=32);
    int Refuge[int(Biosphere::EZone::Count)]={};
    FRandomStream Sites(P.Seed);
    int Sea=0,NearSite=0;
    for(int K=0;K<Recovery.SurveyPoints;K++){
        const FVector A=FVector(Sites.VRand());
        const auto B=P.Sample(A);
        if((A-R.Site).SizeSquared()<FMath::Square(R.BasinChord)){
            NearSite++;
            Sea+=B.Height<=0.;
        }
        if(!B.Habitat().Animal)continue;
        R.NativeMask|=1u<<uint32(B.Zone);
        if((A|R.Site)<0.&&B.Height>Recovery.MinRefugeHeightM&&B.Rain>Recovery.MinRefugeRain)
            Refuge[int(B.Zone)]++;
    }
    for(int J=0;J<int(Biosphere::EZone::Count);J++){
        if(Refuge[J]*(1.-R.Severity)<Recovery.SurveyPoints*Recovery.MinRefugeShare*R.Severity)
            R.LostMask|=R.NativeMask&(1u<<J);
    }
    const auto& State=P.States[I];
    R.Wet=(1.-State.Freeze)*(1.-State.Steam)*FMath::Sqrt(double(Sea)/FMath::Max(1,NearSite));
    UE_LOG(LogTemp,Display,TEXT("Impact survey native=%u extinct=%u wet=%.3f severity=%.3f"),
        R.NativeMask,R.LostMask,R.Wet,R.Severity);
}

static double Azimuth(FVector A,FVector Target)
{
    const auto N=FVector::VectorPlaneProject(FVector::UpVector,A).GetSafeNormal();
    return FMath::RadiansToDegrees(FMath::Atan2(Target|(A^N),Target|N));
}

void FSling::SelectCoast(AGenesis& P)
{
    const int I=P.Birth->Target;
    const auto& D=P.SolarWorlds[I];
    double Days;
    const auto Contact=Inbound(D,1.,&Days);
    const auto Pose=Aurum::Evaluate(D,P.StarMassSolar,StartDay+Days,P.Tilts[I]);
    StrikeAxis=Pose.Orientation.UnrotateVector(Contact.GetSafeNormal());
    FRandomStream Rand(P.Seed);
    FVector X,Y;
    StrikeAxis.FindBestAxisVectors(X,Y);
    Shore=StrikeAxis.RotateAngleAxisRad(Recovery.MinSeparationRad,X);
    double Best=-DBL_MAX;
    for(int K=0;K<Recovery.ShoreSamples;K++){
        const auto W=X.RotateAngleAxis(360.*Rand.FRand(),StrikeAxis);
        auto A=StrikeAxis.RotateAngleAxisRad(Recovery.MaxSeparationRad,W);
        auto B=StrikeAxis.RotateAngleAxisRad(Recovery.MinSeparationRad,W);
        if(P.Sample(A,false).Height<=0.||P.Sample(B,false).Height>0.)continue;
        for(int J=0;J<19;J++){
            const auto C=(A+B).GetSafeNormal();
            if(P.Sample(C).Height>0.)A=C;else B=C;
        }
        const auto Along=FVector::VectorPlaneProject(StrikeAxis,A).GetSafeNormal()/P.Radius();
        const auto Land=(A-Along*Recovery.LandwardM).GetSafeNormal();
        const auto Patch=P.Sample(Land);
        const auto Water=P.Sample((A+Along*Recovery.CoastReachM).GetSafeNormal());
        const auto Inland=P.Sample((Land-Along*Recovery.CoastReachM).GetSafeNormal());
        const double Score=(Land|Pose.LocalSun)*3.+Patch.Habitat().Trees*3.+Patch.Rain*4.
            +Inland.Habitat().Trees*4.+Inland.Rain*2.-FMath::Abs(Land.Z)*2.
            -FMath::Abs(Patch.Height-20.)*.035-4.*Patch.Ice-(Water.Height>0.?5.:0.)-(Patch.Height<=0.?6.:0.)
            -3.*FMath::Acos(Land|StrikeAxis);
        if(Score>Best){Shore=Land;Best=Score;}
    }
    ArrivalS=P.Radius()*FMath::Acos(Shore|StrikeAxis)/Recovery.WaveSpeedMps;
    const double Transit=ArrivalS/86400.;
    DaylightDays=Transit;
    double Noon=-DBL_MAX;
    for(int K=0;K<32;K++){
        const double Time=Transit+FMath::Abs(D.SpinHours)*K/(24.*32.);
        const double Sun=Shore|Aurum::Evaluate(D,P.StarMassSolar,StartDay+Days+Time,P.Tilts[I]).LocalSun;
        if(Sun>Noon){Noon=Sun;DaylightDays=Time;}
    }
    CoastClimate=P.States[I];LifeQueue.Reset();LastGrowth=-1;SurgeM=FloodMetres=0.;
    UE_LOG(LogTemp,Display,TEXT("Coastal witness score=%.2f site_m=%.2f flight_h=%.2f sun=%.3f noon=%.3f"),Best,P.Sample(Shore).Height,ArrivalS/3600.,Shore|Pose.LocalSun,Noon);
}

void FSling::Witness(AGenesis& P,double T)
{
    const int I=P.Birth->Target;
    OrbitT=FMath::Lerp(Recovery.StartAnomaly,1.,T);
    double Days;
    const auto C=Inbound(P.SolarWorlds[I],OrbitT,&Days);
    P.SetDay(StartDay+Days);
    const auto Ray=(P.Poses[I].Orientation.UnrotateVector(C)-Shore).GetSafeNormal();
    P.Axis=Shore;
    P.Altitude=P.Requested=Recovery.WitnessHeightM;
    ArrivalHeading=P.Heading=Azimuth(Shore,Ray);
    P.PitchOffset=90.+FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(Ray|Shore)),0.,40.)-P.BasePitch();
    P.Refresh();
}

// Seed patches at different times, using the same tile generator as normal travel.
void FSling::RenewLife(AGenesis& P)
{
    if(LifeQueue.IsEmpty()){
        for(const auto& Pair:P.Tiles)if(Pair.Key&(1ull<<60))LifeQueue.Add(Pair.Key);
    }
    for(int N=0;N<Recovery.LifePerFrame&&!LifeQueue.IsEmpty();N++){
        const auto Key=LifeQueue.Pop(EAllowShrinking::No);
        if(auto* Tile=P.Tiles.Find(Key)){
            Tile->Mesh->SetVisibility(false);
            P.Pool.Add(Tile->Mesh);
            P.Tiles.Remove(Key);
        }
    }
    P.LastEye=FVector::ZeroVector;
}

void FSling::AdvanceSurface(AGenesis& P)
{
    auto& S=*P.Birth;
    const auto& R=P.SolarWorlds[S.Target].Debris;
    if(Stage==EStage::Fall){
        const double T=FMath::Min(1.,Clock/Recovery.FlyInS);
        Witness(P,T);
        if(T>=1.){ResolveMiss(P);P.Refresh();}
        return;
    }
    if(Stage==EStage::Flood){
        const double Pan=FMath::SmoothStep(0.,Recovery.CoastLookS,Clock);
        const double Local=FMath::SmoothStep(Recovery.CoastLookS,Recovery.DisasterS,Clock);
        const double Km=ArrivalS*Recovery.WaveSpeedMps*.001;
        FloodMetres=Recovery.WaveHeightM*R.Wet*R.Severity*FMath::Exp(-Km/Recovery.FadeKm);
        SurgeM=FloodMetres*Pan;
        P.SetDay(R.Date+Pan*ArrivalS/86400.);
        P.PitchOffset=90.-Recovery.LookDownDeg*(Pan+Local)-P.BasePitch();
        P.Refresh();
        if(Clock>=Recovery.DisasterS){Stage=EStage::Regrowth;Clock=0.;}
        return;
    }
    const double T=FMath::Min(1.,Clock/Recovery.GrowthS);
    const int Step=FMath::FloorToInt(FMath::Min(1.,T/Recovery.SettleFraction)*Recovery.SuccessionSteps);
    if(Step!=LastGrowth){
        LastGrowth=Step;
        const double Progress=double(Step)/Recovery.SuccessionSteps;
        P.AdvanceSystem(R.EpochMyr+Recovery.FastForwardMyr*Progress*Progress-P.AgeMyr);
        P.ShadowAnchor=FVector::ZeroVector;P.Plot.Reset();P.Migration.Reset();
        const auto& B=P.States[S.Target];
        UE_LOG(LogTemp,Display,TEXT("Succession step=%d Myr=%.5f air=%.4f dust=%.4f cover=%.4f fauna=%.5f crest_m=%.1f"),Step,B.SinceMyr,B.AirFraction,B.DustLoad,B.Canopy,B.Fauna,FloodMetres);
    }
    const double Turn=FMath::SmoothStep(0.,.37,T);
    P.SetDay(R.Date+FMath::Lerp(ArrivalS/86400.,DaylightDays,FMath::SmoothStep(0.,.18,T)));
    if(!P.ReducedMotion)P.Heading=ArrivalHeading+Turn*Recovery.InlandTurnDeg;
    P.Altitude=P.Requested=FMath::Lerp(Recovery.WitnessHeightM,Recovery.LandingHeightM,Turn);
    P.PitchOffset=90.-Recovery.LookDownDeg*(2.-Turn)-P.BasePitch();
    if(T<1.&&T<=Recovery.SettleFraction)RenewLife(P);
    if(T>=1.){
        P.Clear();LifeQueue.Reset();
        Stage=EStage::Idle;S.Landed=true;S.Hand.Undo.Reset();P.Forming=P.Flying=Ground=false;
    }
    P.Refresh();
}

void FSling::DrawSurface(AGenesis& P,Illumination::FSheet& UI) const
{
    using namespace Illumination;
    const auto& S=*P.Birth;
    const auto& D=P.SolarWorlds[S.Target];
    const auto& B=P.States[S.Target];
    const bool Before=Stage==EStage::Fall,Life=Stage==EStage::Regrowth;
    const auto Tint=Life?Aqua:Rose;
    UI.Card(24,24,308,114,Tint);
    UI.Text(Before?TEXT("I N B O U N D"):Life?TEXT("A F T E R L I G H T"):TEXT("I M P A C T"),44,48,Theme.Caption,Tint);
    UI.Text(Before?Cargo.Name+TEXT("   /   ")+D.Name:Life?FString::Printf(TEXT("+ %.2f million years"),B.SinceMyr):
        FString::Printf(TEXT("+ %.2f hours"),24.*(P.SystemDays-D.Debris.Date)),44,80,Theme.Head,Ivory,0,270);
    UI.Text(Before?TEXT("Watching from the surface"):Life?FString::Printf(TEXT("Cover %.0f%%     Wildlife %.0f%%"),100.*B.Canopy,100.*B.Fauna):
        FString::Printf(TEXT("Offshore wave   %.1f m"),FloodMetres),44,112,Theme.Small,Tint);
    if(!Before){
        const float X=UI.W-302;
        const uint32 Left=D.Debris.NativeMask&~D.Debris.LostMask;
        const bool Last=FPlatformMath::CountBits(Left)==1;
        UI.Card(X,24,278,Last?122:90,Tint);
        if(Last){
            const auto Zone=Biosphere::EZone(FPlatformMath::CountTrailingZeros(Left));
            UI.Text(FString::Printf(TEXT("Survivor    %s"),Biosphere::Rule(Zone).Animal),X+18,118,Theme.Small,Aqua);
        }
        UI.Text(FString::Printf(TEXT("Atmosphere   %.0f%%"),100.*B.AirFraction),X+18,53,Theme.Body,Ivory);
        UI.Text(FString::Printf(TEXT("Hare lineages lost   %d / %d"),int(FPlatformMath::CountBits(D.Debris.LostMask)),int(FPlatformMath::CountBits(D.Debris.NativeMask))),X+18,86,Theme.Small,Tint);
    }
    UI.Dock({{TEXT("Space"),S.Paused?TEXT("Resume"):TEXT("Pause")},{TEXT("Esc"),TEXT("Return dust")}});
}
}
