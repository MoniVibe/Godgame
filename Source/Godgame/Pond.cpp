#include "DayZero.h"
#include "Transplant.h"

namespace Primordial
{
double FPond::Rate() const
{
    // The clock encloses one sampled parcel. Other parcels and the planet keep their clocks.
    const Nursery::FField Field{{0.,0.},PondRules.FieldWidthM*.5,Fast?1.:0.,true,true};
    return Field.ClockRate();
}
void FPond::Advance(double Seconds,double DepthM)
{
    if(DepthM<PondRules.WetDepthM||Seconds<=0||Epoch>=BreathRules.Samples)return;
    Debt+=Seconds*Rate()*PondRules.MyrPerSecond/Coast.MyrPerEpoch;
    auto Climate=Habitat;
    Climate.Water=FMath::Min(1.,DepthM/Botany::Lakes.FullRootDepthM);
    if(!Climate.Hospitable()){Debt=0.;return;}
    while(Debt>=1.-1.e-8&&Epoch<BreathRules.Samples){
        Debt=FMath::Max(0.,Debt-1.);
        Life.Evolve(Climate,Seed);
        ++Epoch;
        if(Epoch==BreathRules.Samples)Debt=0.;
        // Export a fraction of the patch's production to a surface film. Grazing
        // limits its spread. The film ties up nutrients and eventually recycles them.
        auto& S=Life.Native;
        auto& Gas=S.Exchange.Gas;
        const FVector Shares=S.Shares();
        const double Density=double(S.Colony.Num())/Rules.Capacity;
        const double Grazing=S.Animal.Has(EPart::Rasp)?1.:Shares.Y;
        const double Yield=Density*S.Productivity()*S.Exchange.Light*Gas.Nutrients*
            (Shares.X+Shares.Y+Gas.Nutrients)*(1.-PondRules.GrazerLoss*Grazing);
        Mat=FMath::Clamp(Mat+PondRules.BloomResponse*(Yield-Mat),0.,1.);
        Gas.Nutrients=FMath::Clamp(Gas.Nutrients+PondRules.ReleaseRate*Mat*(1.-Gas.Nutrients)
            -PondRules.NutrientUse*Yield,0.,1.);
    }
}
void FPond::Report(int Site) const
{
    const auto& S=Life.Native;
    const auto& A=S.Animal;
    UE_LOG(LogTemp,Display,TEXT("Shore age=%d length_m=%.4f leg_pairs=%d fins=%d lift=%.3f gravity=%.3f stamina=%.3f land=%d first=%d graze=%d jumps=%d flaps=%d sprints=%d state=%s"),
        Epoch,A.Motion.LengthM,A.Body->Pairs(EPart::Foot),A.Body->Pairs(EPart::Fin),A.Lift(),A.Motion.Gravity,
        A.Motion.Stamina,A.Land(),A.FirstBeach,A.FirstGrazing,A.Motion.Jumps,A.Motion.Flaps,A.Motion.Sprints,A.GaitName());
    UE_LOG(LogTemp,Display,TEXT("Pond site=%d seed=%d epoch=%d steps=%d cells=%d divisions=%d depth=%d traits=%d form=%s cover=%.6f nutrients=%.6f oxygen=%.6f"),
        Site,Seed,Epoch,Life.CellSteps,S.Colony.Num(),S.Tree.Num()-1-A.History.Num(),
        S.Tree[A.Mask?A.Record:S.Colony[S.Focus].Record].Depth,A.History.Num(),A.Form(),Mat,S.Exchange.Gas.Nutrients,S.Exchange.Gas.Oxygen);
}
}

bool AGenesis::OpenPond()
{
    using namespace Primordial;
    if(!States.IsValidIndex(ActiveWorld)||InSystem||Comparing||Inspect>=0)return false;
    const bool AtLake=Gardening&&GardenView==Botany::EView::Lake;
    if(AtLake&&Crossing>0.)return false;
    const bool WasGarden=Gardening;
    if(!Gardening&&!OpenGarden())return false;
    const int SiteIndex=AtLake?Bank:0;
    if(!Forest->FindLakes(*this)||Forest->Now.Reservoir.Depth(SiteIndex)<PondRules.WetDepthM||
        !FClimate::Read(States[ActiveWorld]).Hospitable()){
        if(!WasGarden){Home();Refresh();}
        return false;
    }
    Bank=SiteIndex;
    const int Id=Forest->Pools[Bank].Site;
    auto& SampleSlot=Forest->Now.Samples[Bank];
    if(!SampleSlot){
        SampleSlot=MakeShared<FPond>();
        auto& Patch=*SampleSlot;
        Patch.Seed=int32(HashCombineFast(uint32(Seed),uint32(Id)));
        Patch.Habitat=FClimate::Read(States[ActiveWorld]);
        Patch.Habitat.Water=FMath::Min(1.,Forest->Now.Reservoir.Depth(Bank)/Botany::Lakes.FullRootDepthM);
        Patch.Habitat.HeatC=Forest->Ground[Id].Temperature;
        Patch.Life.Found(Patch.Habitat,Patch.Seed);
        Patch.Life.Native.Gravity=SurfaceGravity();
        auto& Gas=Patch.Life.Native.Exchange.Gas;
        Gas.Oxygen=PondRules.InitialOxygen;
        Gas.Nutrients=FMath::Clamp(Gas.Nutrients+Forest->Now.Cells[Id].Soil*PondRules.SoilFeed,0.,1.);
        Gas.Rock=FMath::Clamp(Gas.Rock+Forest->Ground[Id].Rock*PondRules.RockFeed,0.,1.);
    }
    WatchTrail=BookOpen=FastYears=ReverseGarden=false;
    WaterGesture=0;Crossing=GardenFraction=0.;
    GardenPaused=true;
    GardenView=Botany::EView::Pond;
    PondLens=FPondView{};
    PondLens.Zoom=AtLake?PondRules.SurveyZoom:0.;
    PondLens.Target=AtLake?1.:PondRules.SurveyZoom;
    Clear();
    PondTick(0.);
    return true;
}

void AGenesis::PondAction(FKey Key)
{
    using namespace Primordial;
    if(!Gardening||GardenView!=Botany::EView::Pond)return;
    if(PondLens.Trial&&Key!=EKeys::Period){
        auto& Run=*PondLens.Trial;
        if(Key==EKeys::B&&Run.Atlas){Run.Divide();return;}
        if(Run.Plots[0].Layer&&Key==EKeys::End){Run.Seek(TraceLaw.DurationS);Run.Paused=true;return;}
        if(Run.Atlas&&Key!=EKeys::N){
            if(Key==EKeys::Escape&&Run.Node<0){PondLens.Trial.Reset();return;}
            if(Key==EKeys::Home){Run.Reset();Run.Paused=true;return;}
            if(Key==EKeys::End){Run.Node=-1;Run.Seek(GenomeLaw.DurationS);Run.Paused=true;return;}
            if(Run.Node>=0||(Key!=EKeys::SpaceBar&&Key!=EKeys::P)){
                Run.Browse(Key);return;
            }
        }
        if(Key==EKeys::N||Key==EKeys::L||Key==EKeys::Escape){PondLens.Trial.Reset();return;}
        if(Key==EKeys::D&&!Run.Plots[0].Layer){Run.Swap=!Run.Swap;Run.Reset();Run.Paused=false;}
        if(Key==EKeys::Home){Run.Reset();Run.Paused=true;}
        if(Key==EKeys::SpaceBar||Key==EKeys::P){
            if(Run.Tick==Run.Steps()){Run.Reset();Run.Paused=false;}
            else Run.Paused=!Run.Paused;
        }
        if(Key==EKeys::Left||Key==EKeys::Right){
            Run.Paused=true;
            Run.Seek((Run.Tick+(Key==EKeys::Left?-1:1)*TraceLaw.SkipSteps)*TraceLaw.DurationS/TraceLaw.Steps);
        }
        return;
    }
    if(Key==EKeys::L||Key==EKeys::N){
        auto Run=MakeShared<FTransplant>();
        if(Run->Start(*Forest,*Forest->Now.Samples[Bank],Forest->Now.Reservoir.Depth(Bank),Key==EKeys::N))PondLens.Trial=Run;
        else GardenNotice=Key==EKeys::N?TEXT("Need a feeding ancestor and 100 planted sites"):TEXT("Need a fed ancestor and three planted habitats");
        return;
    }
    if(Key==EKeys::Escape){
        GardenView=Botany::EView::Lake;GardenPaused=true;
        Clear();LakeCamera();Refresh();return;
    }
    if(Key==EKeys::Period){Home();Refresh();return;}
    auto& Patch=Forest->Now.Samples[Bank];
    if(Key==EKeys::F){
        PondLens.Tracking=!PondLens.Tracking;
        PondLens.Target=PondLens.Tracking?1.:PondRules.SurveyZoom;
        return;
    }
    if(Key==EKeys::J||Key==EKeys::G){
        if(!Patch.IsUnique())Patch=MakeShared<FPond>(*Patch);
        auto& Body=Patch->Life.Native.Animal;
        if(Key==EKeys::J)Body.Motion.Leap=true;
        else Body.ChangeCourse();
        return;
    }
    if(Key==EKeys::Home){PondLens.Tracking=false;PondLens.Target=0.;return;}
    if(Key==EKeys::SpaceBar){
        PondLens.Tracking=false;
        PondLens.Target=PondLens.Target>=1.||PondLens.Target<PondRules.SurveyZoom?PondRules.SurveyZoom:1.;
        return;
    }
    if(Key==EKeys::B){
        if(!Patch.IsUnique())Patch=MakeShared<FPond>(*Patch);
        Patch->Fast=!Patch->Fast;
        PondLens.Paused=false;
    }
    if(Key==EKeys::P)PondLens.Paused=!PondLens.Paused;
}
void AGenesis::PondTick(double Seconds,double Scroll)
{
    using namespace Primordial;
    if(!Gardening||GardenView!=Botany::EView::Pond)return;
    auto& Patch=Forest->Now.Samples[Bank];
    if(PondLens.Trial){
        auto& Run=*PondLens.Trial;
        if(!Run.Paused&&Run.Tick<Run.Steps())Run.Seek(Run.Seconds+Seconds);
        return;
    }
    const auto& Basin=Forest->Pools[Bank];
    if(Scroll&&PondLens.Tracking){
        PondLens.CameraScale=FMath::Clamp(PondLens.CameraScale*FMath::Pow(double(WheelFactor),-Scroll),.72,4.);
    }else if(Scroll){
        const double Gap=PondLens.Target-PondLens.Zoom;
        const double Base=FMath::Abs(Gap)*PondRules.WheelSteps<3.&&Scroll*Gap>=0?PondLens.Target:PondLens.Zoom;
        PondLens.Target=FMath::Clamp(Base+Scroll/PondRules.WheelSteps,0.,1.);
    }
    if(!PondLens.Paused){
        if(!Patch.IsUnique())Patch=MakeShared<FPond>(*Patch);
        if(Patch->Epoch<BreathRules.Samples)Patch->Advance(Seconds,Forest->Now.Reservoir.Depth(Bank));
        else if(PondLens.Tracking){
            // The evolutionary window has closed. As in Landfall, individuals
            // can continue to feed and travel without spending further epochs.
            Patch->Debt+=Seconds/TravelLaw.StepS;
            while(Patch->Debt>=1.){Patch->Life.Native.Live(0);Patch->Debt-=1.;}
        }else PondLens.Paused=true;
    }
    PondLens.Time+=Seconds;
    LakeTime+=Seconds;
    const auto& Body=Patch->Life.Native.Animal;
    if(PondLens.Tracking&&Body.Visible()){
        PondLens.Approach=ReducedMotion?1.:FMath::Min(1.,PondLens.Approach+Seconds*TravelLaw.FollowHz);
        PondLens.Zoom=PondRules.SurfaceZoom;
        const auto Pose=ShorePose(Bank);
        const double Height=Pose.Footing.Size()-Radius();
        const auto Ahead=Basin.Along.RotateAngleAxis(TravelLaw.CameraYawDeg,Basin.Centre);
        const double Range=TravelLaw.CameraBackM*PondLens.CameraScale;
        Axis=(Pose.Footing-Ahead*Range).GetSafeNormal();
        const double Floor=Sample(Axis).SurfaceHeight();
        const double Raise=FMath::Max(FloorMetres,Height+TravelLaw.CameraHeightM*PondLens.CameraScale-Floor);
        Requested=Altitude=Raise;
        Heading=TravelLaw.CameraYawDeg;
        const double Aim=Height+Body.Motion.LengthM*.2+Body.Motion.HeightM*.62;
        PitchOffset=FMath::RadiansToDegrees(FMath::Atan2(Range,Raise+Floor-Aim))-BasePitch();
        Light=(Basin.Centre*.85+Basin.Along*.78-Basin.Across*.55).GetSafeNormal();
        Refresh();return;
    }
    PondLens.Approach=0.;
    const double Travel=Seconds/PondRules.DiveSeconds;
    PondLens.Zoom=ReducedMotion?PondLens.Target:PondLens.Zoom+FMath::Clamp(PondLens.Target-PondLens.Zoom,-Travel,Travel);
    const double Z=PondLens.Zoom;
    Axis=Basin.Centre;
    Light=(Axis*.85+Basin.Along*.78-Basin.Across*.55).GetSafeNormal();
    Heading=0;
    const double Orbit=FMath::Clamp(1.-Z/PondRules.SurveyZoom,0.,1.);
    const double Dive=FMath::Clamp((Z-PondRules.SurveyZoom)/(PondRules.SurfaceZoom-PondRules.SurveyZoom),0.,1.);
    Requested=Altitude=FMath::Exp(FMath::Lerp(FMath::Loge(PondRules.SurveyHeightM),
        Orbit>0?FMath::Loge(OrbitHeight()):FMath::Loge(FloorMetres),Orbit>0?Orbit:Dive));
    PitchOffset=-BasePitch();
    // The microscope takes over at the near limit. No planetary mesh rebuilds below it.
    if(Z<=PondRules.SurfaceZoom||!LastEye.Equals(Axis*(Radius()+Here.SurfaceHeight()+Altitude),.0001))Refresh();
}
