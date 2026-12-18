#include "DayZero.h"
#include <cmath>
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"
#include "Materials/MaterialInstanceDynamic.h"

// Dimensionless proxies. The atmosphere is recalculated from the date, so
// reversing the clock never depends on how many frames were simulated.
void AGenesis::SolveSky(int32 Index)
{
    const auto& D=SolarWorlds[Index];
    const auto& P=Poses[Index];
    auto& S=States[Index];
    auto Unit=[](double V){return FMath::Clamp(V,0.,1.);};
    const double SpinDays=FMath::Abs(D.SpinHours)/24.;
    S.LocalTurns=SystemDays/SpinDays;
    const double Phase=2*UE_DOUBLE_PI*std::remainder(SystemDays,WindCycleDays)/WindCycleDays;
    const double Pulse=.48+.52*FMath::Pow(.5+.5*FMath::Cos(Phase),4.);
    S.Wind=WindStrength*Pulse/P.AU.SizeSquared();
    S.Shield=Unit(S.Activity*FMath::Sqrt(10./SpinDays)*(1.-.55*S.Molten));
    const double Retention=Unit((D.RadiusKm/6371.)*FMath::Sqrt(D.BlanketK/33.));
    S.AirColumn=S.AirFraction*Unit((Retention+.24*S.Steam)/(1.+.32*(1.-S.Shield)*S.Flux));
    S.MagneticPole=FVector::UpVector.RotateAngleAxis(MagneticTiltDeg,FVector::RightVector)
        .RotateAngleAxis(std::remainder(D.SeedOffset*37.,360.),FVector::UpVector);
    const double Excitation=1.-FMath::Exp(-2.4*S.Wind);
    S.OvalSin=FMath::Sin(FMath::DegreesToRadians(FMath::Lerp(OvalLatitudeDeg.Y,OvalLatitudeDeg.X,Excitation)));
    S.Aurora=Unit(1.6*S.Shield*S.AirColumn*FMath::Sqrt(Excitation));

    // One broad, drifting convergence zone per world. Seasonal heat shifts
    // the belt and daytime heating is retained into the evening over water.
    const double Drift=std::remainder(SystemDays*FrontDriftDegPerDay,360.);
    const double Longitude=FrontLongitudeDeg+D.SeedOffset*19.+FMath::Sign(D.SpinHours)*Drift;
    const double Latitude=FMath::Asin(P.Season)*.48;
    S.Front=FVector(FMath::Cos(Latitude),0,FMath::Sin(Latitude)).RotateAngleAxis(Longitude,FVector::UpVector);
    const double Heat=LocalTemperature(Index,S.Front.Z,0.);
    const double Instability=FMath::SmoothStep(ConvectionRangeC.X,ConvectionRangeC.Y,Heat);
    const double Lift=.45+.55*FMath::SmoothStep(-.42,.28,S.Front|P.LocalSun);
    S.Storm=Unit(S.AirColumn*S.Humidity*Instability*Lift);
    const double Beat=S.LocalTurns*FlashesPerRotation;
    // Vary spacing without a random walk. Adjacent cycles remain ordered.
    const double Clock=Beat+.18*FMath::Sin(std::remainder(Beat,2*UE_DOUBLE_PI/2.7)*2.7);
    S.StrikeNumber=FMath::FloorToDouble(Clock);
    const double Age=Clock-S.StrikeNumber;
    S.StrikeAge=Age;
    // A leader followed by one or two short return strokes on the same path.
    const double Echo=.5+.5*FMath::Sin(std::remainder(S.StrikeNumber,4096.)*73.7+Index);
    S.Flash=FlashesPerRotation>0?FMath::Exp(-Age*34.)
        +(.41+.44*Echo)*FMath::Exp(-FMath::Abs(Age-.051)*128.)
        +Echo*.61*FMath::Exp(-FMath::Abs(Age-.103)*113.):0;
}

void AGenesis::BindSky(UMaterialInstanceDynamic* Material,int32 Index,const FQuat& Rotation)
{
    FLinearColor Heat=FLinearColor::Black;
    FLinearColor Haze=FLinearColor::Black;
    if(SolarWorlds.IsValidIndex(Index)&&!VisitSite){
        const auto& D=SolarWorlds[Index].Debris;
        if(D.BasinChord>0.){
            const auto Site=Rotation.RotateVector(D.Site)*D.BasinChord;
            Material->SetVectorParameterValue(TEXT("LunarBasin"),FLinearColor(Site.X,Site.Y,Site.Z));
            const double Phase=Forming?Birth->Sling.Unfold():1.;
            const auto& Rule=Nursery::Recovery;
            const auto& State=States[Index];
            Haze.R=State.DustLoad;
            const double Days=State.SinceMyr*Rule.DaysPerYear*Rule.YearsPerMyr;
            Heat=FLinearColor(FMath::Exp(-Days/Nursery::Fields.CoolingDays),
                Phase*2.,(1.-Phase)*(1.-Phase));
        }
    }
    if(Forming&&Birth->Sling.Ground&&!InSystem&&Index==ActiveWorld){
        const auto& Cast=Birth->Sling;
        Haze.G=Cast.Stage==Nursery::EStage::Fall?Cast.OrbitT:States[Index].Canopy-1.;
        if(Cast.Stage==Nursery::EStage::Flood){
            Haze.B=FMath::Exp(-Cast.Clock*2.);
        }
    }
    Material->SetVectorParameterValue(TEXT("Afterglow"),Haze);
    Material->SetVectorParameterValue(TEXT("LunarHeat"),Heat);
    if(Material==Air){
        Material->SetVectorParameterValue(TEXT("Natal"),FLinearColor::Black);
        BindHeavens(Material,Index);
        UpdateSurf();
        const bool Active=States.IsValidIndex(Index)&&!InSystem&&Altitude<1000.;
        const double Power=Active&&!ReducedMotion?Dusk::Rules.BranchSwayM*(1.+1.3*States[Index].Storm*
            (1.-FMath::SmoothStep(.2,1.,FVector::Dist(Axis,States[Index].Front)*RadiusKm/FrontRadiusKm))):0.;
        const FVector Wind=(Axis^FVector(.24,.17,1.)).GetSafeNormal();
        const FVector Shift=Wind*Power*DrawScale;
        const double SeedPhase=FMath::Fmod(EyeMetres|FVector(.227,.157,.095),200.*UE_DOUBLE_PI);
        // Keep fine brush marks and foam precise at planetary distances.
        const auto Wrap=[](double P){return float(std::remainder(P,512.));};
        Material->SetVectorParameterValue(TEXT("GroundOffset"),FLinearColor(Wrap(EyeMetres.X),Wrap(EyeMetres.Y),Wrap(EyeMetres.Z)));
        Material->SetVectorParameterValue(TEXT("Breeze"),FLinearColor(Shift.X,Shift.Y,Shift.Z));
        Material->SetVectorParameterValue(TEXT("Drift"),FLinearColor(Active?AmbienceTime()*1.63+SeedPhase:0.,
            Power>0?Dusk::Rules.GrassSwayM/Dusk::Rules.BranchSwayM:0.,1./DrawScale));
    }
    if(!States.IsValidIndex(Index)){
        Material->SetVectorParameterValue(TEXT("Climate"),FLinearColor::Black);
        Material->SetVectorParameterValue(TEXT("Palette"),FLinearColor::Black);
        Material->SetVectorParameterValue(TEXT("Pulse"),FLinearColor::Black);
        Material->SetVectorParameterValue(TEXT("Strike"),FLinearColor::Black);
        return;
    }
    auto Direction=[&](FVector D){
        const FVector V=Rotation.RotateVector(D);
        return FLinearColor(V.X,V.Y,V.Z);
    };
    const auto& S=States[Index];
    Material->SetVectorParameterValue(TEXT("Front"),Direction(S.Front));
    Material->SetVectorParameterValue(TEXT("Pole"),Direction(S.MagneticPole));
    Material->SetVectorParameterValue(TEXT("Climate"),FLinearColor(S.AirColumn,S.Storm,S.Aurora));
    // The same rotating body uses the same palette at every scale. The
    // stellar cycle drifts smoothly across it, even under clock reversal.
    FRandomStream Art(int32(uint32(OriginSeed)+uint32(SolarWorlds[Index].SeedOffset)));
    const float Hue=Art.FRand(),Offset=Art.FRand()*61.f;
    const double Phase=std::remainder(SystemDays,WindCycleDays)/WindCycleDays;
    const double Tide=.5-.5*FMath::Cos(Phase*UE_DOUBLE_PI*2.);
    Material->SetVectorParameterValue(TEXT("Palette"),FLinearColor(Hue,Offset,Tide));
    if(Material==Air){
        // A stylised dust stream keyed to each world's year and seed.
        const double Season=FMath::Cos(2.*UE_DOUBLE_PI*SystemDays/Poses[Index].YearDays+Offset);
        const double Debris=FMath::Clamp(BeltCount/Dusk::Rules.FullShowerBelt,0.,1.);
        const double Density=(.36+.64*FMath::Pow(.5+.5*Season,5.))*Debris;
        const double Beat=S.LocalTurns*RotationSeconds/Dusk::Rules.MeteorIntervalS+.145;
        const double Slot=FMath::FloorToDouble(Beat);
        const double Age=(Beat-Slot)*Dusk::Rules.MeteorIntervalS/Dusk::Rules.MeteorDurationS;
        Material->SetVectorParameterValue(TEXT("Meteor"),FLinearColor(
            ReducedMotion||InSystem||Altitude>30000.?0.:Density,Age,std::remainder(Slot,4096.)));
    }
    Material->SetScalarParameterValue(TEXT("StrikeAge"),S.StrikeAge);
    const double Turns=S.LocalTurns;
    Material->SetVectorParameterValue(TEXT("Pulse"),FLinearColor(
        std::remainder(Turns,256.)*180.,S.OvalSin,FMath::Clamp(FrontRadiusKm/SolarWorlds[Index].RadiusKm,.002,.6)));
    Material->SetVectorParameterValue(TEXT("Strike"),FLinearColor(
        S.Flash*(ReducedMotion?.15:1.),std::remainder(S.StrikeNumber,4096.),S.Humidity+.7*S.Steam));
}

// A single finite procedural voice, triggered only by crossing a discharge
// during local playback. Jumping across seasons never queues old strikes.
void AGenesis::UpdateThunder(bool Discharged)
{
    const bool Local=ActiveWorld>=0&&!InSystem&&Inspect<0&&!Comparing&&Altitude<20000.;
    const double Distance=Local?FVector::Dist(Axis,States[ActiveWorld].Front)*RadiusKm/FrontRadiusKm:1.;
    if(Thunder.IsValid()){
        if(!Local||Distance>1.||TimeRate<0||Flying){
            Thunder->Stop();Thunder.Reset();
        }else if(Thunder->bIsPaused!=ClockPaused)Thunder->SetPaused(ClockPaused);
    }
    if(!Discharged||!Local||Distance>=1.||ThunderVolume<=0||!GetWorld()->AllowAudioPlayback())return;
    const auto& S=States[ActiveWorld];
    const float Volume=ThunderVolume*S.Storm*(1.-FMath::SmoothStep(.28,1.,Distance));
    if(Volume<.01f)return;
    constexpr int Hz=22050;
    constexpr float Duration=3.4f;
    auto* Wave=NewObject<USoundWaveProcedural>(this);
    Wave->NumChannels=1;Wave->SetSampleRate(Hz);Wave->Duration=Duration;
    FRandomStream Noise(Seed^int32(std::remainder(S.StrikeNumber,65536.)));
    TArray<int16> Samples;Samples.SetNumZeroed(int(Hz*Duration));
    const int Delay=int(Hz*(.21+.86*Distance));
    float Low=0,Mid=0,Drift=0,Envelope=1;
    for(int I=Delay;I<Samples.Num();I++){
        const float T=(I-Delay)/float(Hz);
        const float White=2*Noise.FRand()-1;
        Mid+=.17f*(White-Mid);
        Low+=.031f*(Mid-Low);Drift+=.006f*(Low-Drift);
        const float Roll=.65f+.29f*FMath::Sin(T*12.f)+.15f*FMath::Sin(T*23.f);
        const float Sound=(Low-Drift)*4.1f*Roll+Mid*FMath::Max(0.f,1.f-5*T)*.65f;
        const float Fade=FMath::Min(1.f,T*48.f)*FMath::Min(1.f,(Samples.Num()-I)/float(Hz/4));
        Samples[I]=int16(30000*FMath::Clamp(Sound*Envelope*Fade,-1.f,1.f));
        Envelope*=.999951f;
    }
    Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()),Samples.Num()*sizeof(int16));
    if(Thunder.IsValid())Thunder->Stop();
    Thunder=UGameplayStatics::SpawnSound2D(this,Wave,Volume);
    if(Thunder.IsValid())Thunder->StopDelayed(Duration);
}

bool AGenesis::WatchSky(bool Polar)
{
    if(!States.IsValidIndex(ActiveWorld)||InSystem||Inspect>=0||Comparing)return false;
    const auto& S=States[ActiveWorld];
    Summit=FVector::ZeroVector;
    FVector Target=S.Front;
    if(Polar){
        // Face the darker magnetic pole from just outside the emission band.
        Target=(Light|S.MagneticPole)>0?-S.MagneticPole:S.MagneticPole;
        const FVector Night=FVector::VectorPlaneProject(-Light,Target).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
        const double Latitude=FMath::Asin(S.OvalSin)-FMath::DegreesToRadians(4.);
        Axis=(Target*FMath::Sin(Latitude)+Night*FMath::Cos(Latitude)).GetSafeNormal();
    }else{
        Axis=(Target-FVector::UpVector*(24000./Radius())).GetSafeNormal();
    }
    // Seek a natural foreground on the night arc or within the rain band.
    // Terrain and weather are sampled as-is. Only the observer moves.
    double Best=-DBL_MAX;
    const FVector Anchor=Axis;
    const FVector Tangent=FVector::VectorPlaneProject(FVector::UpVector,Target).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
    for(int I=0;I<512;I++){
        const double Arc=I*137.507764;
        const double Window=FMath::Min(.6,FrontRadiusKm/RadiusKm);
        const double Angle=Window*(.04+.55*I/512.);
        const FVector Candidate=Polar?Anchor.RotateAngleAxis(Arc,Target):
            (Target*FMath::Cos(Angle)+Tangent.RotateAngleAxis(Arc,Target)*FMath::Sin(Angle));
        if(Polar&&(Candidate|Light)>-.13)continue;
        const auto Surface=Sample(Candidate);
        const double Ground=Surface.Height;
        const FVector Look=FVector::VectorPlaneProject(Target,Candidate).GetSafeNormal();
        const double Ridge=Sample((Candidate+Look*(1700./Radius())).GetSafeNormal(),false).Height;
        const double Fore=Sample((Candidate+Look*(120./Radius())).GetSafeNormal(),false).Height;
        double Score=-.16*FMath::Abs(Ground-310.)-2.*FMath::Abs(Ridge-Ground-185.)-29.*FMath::Abs(Fore-Ground-4.);
        if(Ground<20.)Score-=4200.;
        if(Surface.Height>=9&&Surface.Rock<.77)Score+=1450.*Surface.Habitat().Trees;
        if(Polar)Score+=-360.*(Light|Candidate);
        if(Score>Best){Best=Score;Axis=Candidate;}
    }
    const FVector Ahead=FVector::VectorPlaneProject(Target,Axis).GetSafeNormal();
    const FVector Meridian=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
    Heading=FMath::RadiansToDegrees(FMath::Atan2(Ahead|(Axis^Meridian),Ahead|Meridian));
    Altitude=Requested=FMath::Max(FloorMetres,Polar?14.:17.);
    PitchOffset=(Polar?102.:98.)-BasePitch();
    Flying=false;Ascending=true;FilmTime=0;
    Refresh();
    UE_LOG(LogTemp,Display,TEXT("Sky watch %s ground_m=%.1f moist=%.2f field=%.3f air=%.3f storm=%.3f aurora=%.3f"),
        Polar?TEXT("oval"):TEXT("front"),Here.Height,Here.Rain,S.Shield,S.AirColumn,S.Storm,S.Aurora);
    return true;
}
