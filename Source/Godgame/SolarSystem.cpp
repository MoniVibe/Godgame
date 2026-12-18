#include "DayZero.h"
#include "Transplant.h"
#include "Hearth.h"
#include "Illumination.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "ProceduralMeshComponent.h"

// These names are readings. No generation or simulation rule branches on a name.
FString FWorldState::Description() const
{
    if(Molten>.5)return TEXT("Lava fields");
    if(Freeze>.76&&Activity>.36)return TEXT("Active under ice");
    if(Activity<.06)return TEXT("Near dormant");
    if(Steam>.5)return TEXT("Steam shroud");
    if(Humidity<.19)return TEXT("Parched");
    if(Freeze>.1)return TEXT("Partial freeze");
    if(Humidity<.3&&MeanC<32)return TEXT("Dry steppe");
    if(MeanC>32)return TEXT("Hot lowlands");
    return TEXT("Temperate");
}
bool AGenesis::ValidateSystem(FString& Error) const
{
    if(!Biosphere::Validate(Error))return false;
    const auto& GaitRules=Primordial::TravelLaw;
    if(GaitRules.StepS<=0||GaitRules.MapM<=0||GaitRules.MaxRiseM<=0||GaitRules.VisibleM<=0||
        GaitRules.AdultM<GaitRules.VisibleM||GaitRules.LogGrowth<=0||GaitRules.Takeoff<=0||GaitRules.Takeoff>1||
        GaitRules.SprintPerS<=0||GaitRules.FlapPerS<=0||GaitRules.RecoveryPerS<0){
        Error=TEXT("Check animal growth, gait costs and flight limits");return false;
    }
    const auto& PatchLaw=Primordial::PondRules;
    if(PatchLaw.SurveyZoom<=0||PatchLaw.SurveyZoom>=PatchLaw.SurfaceZoom||PatchLaw.SurfaceZoom>=1||
        PatchLaw.DiveSeconds<=0||PatchLaw.WheelSteps<=0||PatchLaw.MyrPerSecond<=0||PatchLaw.SurveyHeightM<=FloorMetres||
        PatchLaw.CellRadiusM<=0||PatchLaw.FieldWidthM<=2.*PatchLaw.CellRadiusM||PatchLaw.WetDepthM<=0||
        PatchLaw.BloomResponse<=0||PatchLaw.BloomResponse>1||PatchLaw.Rafts<=0){
        Error=TEXT("Check pond zoom, local time and surface film rules");return false;
    }
    const auto& PlotRules=Primordial::TraceLaw;
    if(PlotRules.Steps<=0||PlotRules.DurationS<=0||PlotRules.YearsPerStep<=0||PlotRules.SkipSteps<=0||
        PlotRules.CensusEvery<=0||PlotRules.Selection<=0||PlotRules.HerbivoreTransfer<=0||
        PlotRules.FoodFloor<=0||PlotRules.LeafTrace<0||PlotRules.Specialization<0||PlotRules.SplitDistance<=0||PlotRules.Scarcity<0){
        Error=TEXT("Check transplant time, census and nutrition rates");return false;
    }
    for(double Fraction:{PlotRules.BirthEnergy,PlotRules.MutationChance,PlotRules.Loss,PlotRules.Encroach,
        PlotRules.Disperse,PlotRules.RootMoisture,PlotRules.Regrowth,PlotRules.Use,PlotRules.HerbivoreTransfer}){
        if(!FMath::IsWithinInclusive(Fraction,0.,1.)){Error=TEXT("Transplant fraction outside 0 to 1");return false;}
    }
    const auto& AtlasRules=Primordial::GenomeLaw;
    if(AtlasRules.BatchSites<1||AtlasRules.PortraitInterval<1||AtlasRules.Steps<=0||AtlasRules.ArchiveEvery<=0||AtlasRules.Steps%AtlasRules.ArchiveEvery||
        AtlasRules.DurationS<=0||AtlasRules.YearsPerStep<=0||AtlasRules.TourS<=0||
        !FMath::IsWithinInclusive(AtlasRules.WaterShade,0.,1.)){
        Error=TEXT("Check genome sampling, archive interval and water clarity");return false;
    }
    const auto& Shape=Primordial::BodyRules;
    if(Shape.MinOrgan<=0||Shape.MinOrgan>=1||Shape.MaxOrgan<=1||Shape.OrganStep<=0||
        Shape.LensGain<=0||Shape.ThrustGain<=0||Shape.TouchGain<=0||Shape.DragCost<0||
        Shape.OrganSelection<=0||Shape.OrganCost<=0){
        Error=TEXT("Check inherited organ ranges, selection and running costs");return false;
    }
    if(Shape.BudSteps<=0||Shape.BudSteps*Primordial::Coast.GrowthRate>Primordial::Coast.Threshold||
        Shape.WorkingLimb<=0||Shape.WorkingLimb>1||Shape.CoatDrift<0||Shape.CoatSelection<0||Shape.CoatCost<0||
        Shape.PigmentDose<=0||Shape.PigmentDose>1||Shape.PigmentFade<0||Shape.PigmentFade>1||
        Shape.PreyRetention<0||Shape.PreyRetention>1||Shape.MeadowWash<0||Shape.MeadowWash>1||
        Shape.RockUptake<0||Shape.PlantUptake<0||Shape.RedOxygen<=0||Shape.DietSelection<0||
        Shape.MinSegments<4||Shape.MinSegments>Primordial::FBodyPlan{}.Count||Shape.Trials<1||
        Shape.Duplicate<0||Shape.Delete<0||Shape.Duplicate+Shape.Delete>1||Shape.MaxShift<=0||
        Shape.Specialization<0||Shape.Specialization>1||Shape.DivisionMutation<0||Shape.DivisionMutation>1||
        Shape.MinSpan<=0||Shape.MinSpan>=Shape.MaxSpan||Shape.MinRadius<=0||Shape.MinRadius>=Shape.MaxRadius||
        Shape.Narrow<=0||Shape.Narrow>=Shape.Broad||Shape.Short<=0||Shape.Short>=Shape.Long||
        Shape.Crowding<0||Shape.ExtraCost<0||Shape.Basal<=0||Shape.PairGain<0||Shape.ReachGain<0){
        Error=TEXT("Check inherited anatomy bounds, mutation probabilities and feeding budget");return false;
    }
    const auto& Law=Primordial::BreathRules;
    if(Law.Samples<1||Law.Jump<1||Law.DurationSeconds<=0||Law.OxygenDemand<=0||Law.FullMeal<=0||
        Law.MaxOxygen+Law.MaxCarbon+Law.MaxMethane>1||Law.MinimumSize<=0||Law.MinimumSize>=Law.MaximumSize){
        Error=TEXT("Check Breath of Life time, gas limits and growth rules");return false;
    }
    for(const auto& SkyMix:Primordial::Skies)if(!SkyMix.Initial.Valid()){
        Error=FString::Printf(TEXT("Invalid atmosphere or ocean stocks in %s"),SkyMix.Name);return false;
    }
    if(!FMath::IsWithinInclusive(ConeRadiusKm,2.,15.)||!FMath::IsWithinInclusive(RimRadiusFraction,.025,.22)
        ||!FMath::IsWithinInclusive(VolcanoHeightM,0.,4500.)||!FMath::IsWithinInclusive(VolcanoSpacingKm,20.,800.)
        ||!FMath::IsWithinInclusive(ShadowSpanM,32.,240.)||!FMath::IsWithinInclusive(SkyBloom,0.f,2.f)){
        Error=TEXT("Check volcano height and spacing, shadow span and bloom");return false;
    }
    auto Range=[](FVector2D V){return !V.ContainsNaN()&&V.X<V.Y;};
    if(SolarWorlds.Num()<1||SolarWorlds.Num()>9||!Range(IceRangeC)||!Range(VaporRangeC)||!Range(MeltHeatRange)
        ||!FMath::IsWithinInclusive(InitialAgeMyr,0.,10000.)||!FMath::IsWithinInclusive(AgeStepMyr,1.,10000.)
        ||!FMath::IsWithinInclusive(StarStep,.01,3.)||!FMath::IsWithinInclusive(ReferenceTemperatureK,1.,1000.)
        ||!FMath::IsWithinInclusive(MagmaWarmingK,0.,2000.)){
        Error=TEXT("Check star controls, ascending heat ranges and 1-9 orbits");return false;
    }
    if(!FMath::IsWithinInclusive(StarMassSolar,.01,100.)||!FMath::IsWithinInclusive(DaysPerSecond,.01,100.)
       ||!FMath::IsWithinInclusive(TransferSeconds,.2,60.)||!FMath::IsWithinInclusive(SeasonalRangeC,0.,200.)
       ||BeltCount<0||BeltCount>25000||!(BeltInnerAU>0&&BeltOuterAU>BeltInnerAU&&BeltOuterAU<1000.)){
        Error=TEXT("Invalid orbital clock, star mass, seasonal range or belt limits");return false;
    }
    if(!FMath::IsWithinInclusive(ThunderVolume,0.f,1.f)||!Range(OvalLatitudeDeg)||OvalLatitudeDeg.X<20||OvalLatitudeDeg.Y>88||!Range(ConvectionRangeC)
        ||!FMath::IsWithinInclusive(WindCycleDays,.1,10000.)||!FMath::IsWithinInclusive(WindStrength,0.,10.)
        ||!FMath::IsWithinInclusive(MagneticTiltDeg,0.,70.)||!FMath::IsWithinInclusive(FrontRadiusKm,10.,5000.)
        ||!FMath::IsWithinInclusive(FrontDriftDegPerDay,-90.,90.)||!FMath::IsFinite(FrontLongitudeDeg)
        ||!FMath::IsWithinInclusive(FlashesPerRotation,0.,180.)||!FMath::IsWithinInclusive(RotationSeconds,10.,36000.)){
        Error=TEXT("Check wind, magnetic latitude, convection and sky timing ranges");return false;
    }
    double Last=0;
    TSet<int32> Keys;TSet<FString> Names;
    for(auto& D:SolarWorlds){
        if(!Aurum::Valid(D)||D.Name.TrimStartAndEnd().IsEmpty()||Names.Contains(D.Name)||Keys.Contains(D.SeedOffset)
            ||!FMath::IsWithinInclusive(D.OrbitAU,.05,100.)||D.OrbitAU<=Last
            ||!FMath::IsWithinInclusive(D.RadiusKm,500.,25000.)||!FMath::IsWithinInclusive(D.SeaDatumM,-50000.,50000.)
            ||!FMath::IsWithinInclusive(D.CoolingMyr,1.,100000.)||!FMath::IsWithinInclusive(D.InitialHeat,0.,10.)
            ||!FMath::IsWithinInclusive(D.ResidualHeat,0.,2.)||!FMath::IsWithinInclusive(D.BlanketK,0.,1000.)){
            Error=FString::Printf(TEXT("Invalid orbit %d (%s). Check unique name and offset, ascending AU, radius, datum, heat and cooling."),Keys.Num()+1,*D.Name);return false;
        }
        for(const auto& Moon:D.Moons){
            if(Moon.Name.TrimStartAndEnd().IsEmpty()||!FMath::IsWithinInclusive(Moon.RadiusRatio,.01,.9)
               ||!FMath::IsWithinInclusive(Moon.OrbitRadii,2.,1000.)||!FMath::IsWithinInclusive(Moon.PeriodDays,.1,10000.)
               ||!FMath::IsFinite(Moon.DiskMass)||Moon.DiskMass<0.||!FMath::IsWithinInclusive(Moon.IceMass,0.,Moon.DiskMass)
               ||!FMath::IsFinite(Moon.InitialDeg)||!FMath::IsFinite(Moon.InclinationDeg)){
                Error=FString::Printf(TEXT("Check moon %s on %s"),*Moon.Name,*D.Name);return false;
            }
        }
        Names.Add(D.Name);Keys.Add(D.SeedOffset);Last=D.OrbitAU;
    }
    return true;
}

double AGenesis::WorldTemperature(int32 World,double Flux) const
{
    return ReferenceTemperatureK*FMath::Sqrt(FMath::Sqrt(Flux))-273.15+SolarWorlds[World].BlanketK+MagmaWarmingK*States[World].Molten;
}
void AGenesis::AdvanceSystem(double DeltaMyr)
{
    AgeMyr=FMath::Clamp(AgeMyr+DeltaMyr,0.,10000.);
    if(Tilts.Num()!=SolarWorlds.Num()){
        Tilts.Reset();for(auto& D:SolarWorlds)Tilts.Add(D.TiltDeg);
    }
    const int Samples=FMath::FloorToInt(AgeMyr/Primordial::Coast.MyrPerEpoch);
    Tides.SetNum(SolarWorlds.Num());
    States.SetNum(SolarWorlds.Num());Poses.SetNum(States.Num());
    for(int I=0;I<States.Num();I++){
        auto& S=States[I];const auto& D=SolarWorlds[I];
        Poses[I]=Aurum::Evaluate(D,StarMassSolar,SystemDays,Tilts[I]);
        S.Flux=Luminosity/Poses[I].AU.SizeSquared();
        auto ClimateAt=[&](double When){
            S.Heat=D.InitialHeat*FMath::Exp(-When/D.CoolingMyr)+D.ResidualHeat;
            S.Activity=1.-FMath::Exp(-1.65*S.Heat);
            S.Molten=FMath::SmoothStep(MeltHeatRange.X,MeltHeatRange.Y,S.Heat);
            const auto& R=D.Debris;
            const auto& Rule=Nursery::Recovery;
            S.SinceMyr=FMath::Max(0.,When-R.EpochMyr)+FMath::Max(0.,SystemDays-R.Date)/(Rule.DaysPerYear*Rule.YearsPerMyr);
            S.AirFraction=S.Canopy=S.Fauna=1.;S.DustLoad=0.;
            S.MeanC=WorldTemperature(I,S.Flux);
            if(R.Severity>0.){
                const double Recharge=S.Activity*(1.-FMath::Exp(-S.SinceMyr/Rule.RegasMyr));
                S.AirFraction=1.-Rule.StripFraction*R.Severity*(1.-Recharge);
                S.DustLoad=R.Severity*FMath::Exp(-S.SinceMyr/Rule.AshMyr);
                S.MeanC-=D.BlanketK*(1.-S.AirFraction)+S.DustLoad*Rule.AshCoolingK;
                const double Shelter=FMath::Square(1.-R.Severity);
                const double Open=FMath::Max(0.,S.SinceMyr-Rule.PioneerMyr*R.Severity);
                const double Viable=FMath::SmoothStep(.2,.75,S.AirFraction)*FMath::SmoothStep(-20.,8.,S.MeanC);
                S.Canopy=Shelter+(1.-Shelter)*Viable*(1.-FMath::Exp(-Open/Rule.ForestMyr));
                S.Fauna=S.Canopy*(1.-(1.-Shelter)*FMath::Exp(-Open/Rule.FaunaMyr));
            }
            S.Freeze=1.-FMath::SmoothStep(IceRangeC.X,IceRangeC.Y,S.MeanC);
            if(R.Severity>0.)S.Freeze*=FMath::SmoothStep(0.,Rule.FreezeLagYears,S.SinceMyr*Rule.YearsPerMyr);
            // Supply estimate from the ocean datum. No claim of a solved water cycle.
            double Supply=FMath::Clamp(1.+D.SeaDatumM/4500.,0.,1.);
            double Vapor=FMath::SmoothStep(VaporRangeC.X,VaporRangeC.Y,S.MeanC);
            S.Steam=Supply*Vapor;
            S.Humidity=Supply*(1.-S.Freeze)*(1.-Vapor)*S.AirFraction;
            SolveSky(I);
        };
        auto& Tide=Tides[I];
        const int32 Key=int32(uint32(OriginSeed)+uint32(D.SeedOffset));
        if(Samples<Tide.Past.Num())Tide.Rewind(Samples,Key);
        while(Tide.Past.Num()<Samples){
            ClimateAt((Tide.Past.Num()+1)*Primordial::Coast.MyrPerEpoch);
            Tide.Past.Add(Primordial::FClimate::Read(S));
            Tide.Evolve(Tide.Past.Last(),Key);
        }
        ClimateAt(AgeMyr);
    }
}
void AGenesis::ApplyWorld(int32 Index)
{
    ActiveWorld=Index;
    if(Index<0){Seed=OriginSeed;RadiusKm=OriginRadius;SeaLevel=OriginSea;return;}
    auto& D=SolarWorlds[Index];
    Seed=int32(uint32(OriginSeed)+uint32(D.SeedOffset));
    RadiusKm=D.RadiusKm;SeaLevel=D.SeaDatumM;
}
void AGenesis::UpdateGlobes()
{
    const int32 Previous=ActiveWorld;
    for(int I=0;I<States.Num();I++){
        ApplyWorld(I);BuildGlobe(I);
        auto& S=States[I];
        UE_LOG(LogTemp,Display,TEXT("Orbit %s seed=%d age_myr=%.0f star=%.2f flux=%.3f temp_C=%.2f activity=%.4f ice=%.4f humidity=%.4f"),
            *SolarWorlds[I].Name,Seed,AgeMyr,Luminosity,S.Flux,S.MeanC,S.Activity,S.Freeze,S.Humidity);
    }
    ApplyWorld(Previous);PaintedDay=SystemDays;PositionGlobes();
}
void AGenesis::OpenSystem()
{
    EndTwilight();
    if(Divine)EndBlessing();
    ReturnFromSky();
    FString Error;
    if(!ValidateSystem(Error)){UE_LOG(LogTemp,Error,TEXT("%s"),*Error);return;}
    if(ActiveWorld<0){
        OriginSeed=Seed;OriginRadius=RadiusKm;OriginSea=SeaLevel;
    }
    if(!HasSystem){Tides.Reset();Tilts.Reset();AgeMyr=InitialAgeMyr;Luminosity=1.;RotationDeg=SystemDays=0;HasSystem=true;TimeRate=1;ClockPaused=false;}
    Destination=FMath::Clamp(ActiveWorld>=0?ActiveWorld:Destination,0,SolarWorlds.Num()-1);
    Gardening=false;Forest.Reset();
    LeaveMigration();Migration.Reset();
    Flying=Help=Survey=Guided=false;Zoom=ZoomGoal=0;Inspect=-1;InSystem=true;
    Clear();
    // Keep reusable components, but release the surface vertex/index arrays
    // while the orrery owns the view. Landing always rebuilds these sections.
    for(auto* Mesh:Pool)if(Mesh->GetNumSections())Mesh->ClearAllMeshSections();
    DiscardLab();ReleaseSatellites();
    GlobeMeshes.SetNum(SolarWorlds.Num());
    AdvanceSystem(0);UpdateGlobes();
}
void AGenesis::CloseSystem(int32 World)
{
    if(!InSystem||World< -1||World>=States.Num())return;
    Breath.Reset();ReleaseSatellites();ReleaseGlobes();InSystem=Guided=Survey=false;Zoom=ZoomGoal=0;
    ApplyWorld(World);Home();Refresh();
}
void AGenesis::DrawSurvey(AHearthHUD& Hud)
{
    using namespace Illumination;
    auto* PC=GetWorld()->GetFirstPlayerController();
    int W,H;
    PC->GetViewportSize(W,H);
    if(W<=0||H<=0||States.IsEmpty())return;
    FSheet UI(Hud,*this,W,H);
    if(Breath){Breath->Draw(UI,*this);return;}
    const float CentreX=UI.W*.5f;
    const float Column=UI.W/States.Num();
    const float Rail=UI.H*.24f;
    const float Top=UI.H*.61f;
    const float Span=FMath::Min(256.f,Column*.87f);
    const float Slide=(1.f-UI.Enter)*9.f;
    UI.Icon(EGlyph::Orbit,CentreX-113,UI.H*.059f-Slide,25,Aqua);
    UI.Text(TEXT("PLANETARY  SURVEY"),CentreX+12,UI.H*.059f-Slide,Theme.Small,Aqua,.5f);
    UI.Text(TEXT("The Aurum system"),CentreX,UI.H*.113f-Slide,42,Ivory,.5f);
    UI.Text(FString::Printf(TEXT("%.0f million years     /     %.0f%% star power     /     Seed %d"),AgeMyr,Luminosity*100.,OriginSeed),
        CentreX,UI.H*.17f-Slide,Theme.Body,Slate,.5f,UI.W*.88f);

    // Match the full-width, equal hit columns used by TickSystem and PositionSurvey.
    float MX=0,MY=0;
    const bool Hover=!Director&&PC->GetMousePosition(MX,MY)&&MX>=0&&MX<W&&MY>H*.24f&&MY<H*.88f;
    const int Focus=Hover?int(MX/Column/UI.U):Destination;
    const FLinearColor Thread(.19f,.33f,.47f,.6f);
    UI.Line(Column*.5f,Rail,UI.W-Column*.5f,Rail,Thread,1.5f);
    for(int I=0;I<States.Num();I++){
        const auto& S=States[I];
        const auto& D=SolarWorlds[I];
        const bool Chosen=I==Focus;
        const float X=Column*(I+.5f);
        const FLinearColor Accent=Chosen?Gold:Slate;
        UI.Icon(EGlyph::Spark,X,Rail,Chosen?19:12,Accent);
        UI.Text(FString::Printf(TEXT("%.2f AU"),D.OrbitAU),X,Rail-21,Theme.Small,Accent,.5f,Span);
        const float TopY=Top+Slide-(Chosen?5:0);
        if(Chosen)UI.Card(X-Span*.5f,TopY,Span,185,Gold);
        if(!Director)UI.Action(X-Column*.5f,Rail,Column,UI.H*.64f,Illumination::CommandFor(FString::FromInt(I+1)),I);
        const auto Title=FString::Printf(TEXT("%d   %s"),I+1,*D.Name);
        UI.Text(Title,X,TopY+27,27,Chosen?Gold:Ivory,.5f,Span-15);
        UI.Text(S.Description(),X,TopY+56,Theme.Body,Aqua,.5f,Span-14);
        UI.Text(FString::Printf(TEXT("%+.0f °C"),S.MeanC),X,TopY+84,23,Ivory,.5f,Span-12);
        const float X0=X-Span*.5f+15;
        auto Gauge=[&](float Y,double Amount,FLinearColor Hue){
            UI.Bar(X0,Y,Span-83,float(Amount),Hue);
            UI.Text(FString::Printf(TEXT("%.0f%%"),Amount*100.),X+Span*.5f-14,Y,Theme.Small,Hue,1,48);
        };
        Gauge(TopY+114,S.Activity,Gold);
        Gauge(TopY+137,S.Humidity,Aqua);
        const auto& Tide=Tides[I];
        const auto Climate=Primordial::FClimate::Read(S);
        const double Lens=FMath::Min(Span*.23f,UI.H*.061f);
        Tide.Portrait(UI,FVector2D(X+Span*.265,TopY-Lens*1.24),Lens,
            ReducedMotion||Tide.HostileMyr>0||!Climate.Hospitable()?0.:UI.Time);
        UI.Text(Tide.Status(Climate),X,TopY+164,Theme.Body,
            Tide.Native.Colony.IsEmpty()?Slate:Gold,.5f,Span-14);
    }
    const float KeyY=Top+209;
    UI.Icon(EGlyph::Peak,CentreX-194,KeyY,22,Gold);
    UI.Text(TEXT("Geological activity"),CentreX-173,KeyY,Theme.Body,Ivory);
    UI.Icon(EGlyph::Wave,CentreX+27,KeyY,22,Aqua);
    UI.Text(TEXT("Available moisture"),CentreX+48,KeyY,Theme.Body,Ivory);
    if(Director){
        UI.Text(TEXT("Native life     /     One sample per world     /     Illustrative scale"),CentreX,UI.H-44,Theme.Body,Slate,.5f,UI.W-56);
    }else{
        UI.Dock({{TEXT("B"),TEXT("Breath of Life")},{FString::Printf(TEXT("1-%d"),States.Num()),TEXT("Visit")},{TEXT("C"),TEXT("Orbits")},
            {TEXT("Left"),TEXT("Younger")},{TEXT("Right"),TEXT("Older")},{TEXT("Up"),TEXT("Brighter")},{TEXT("Down"),TEXT("Dimmer")},{TEXT("Tab"),TEXT("Exit")}});
    }
}
