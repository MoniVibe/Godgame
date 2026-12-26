#include "Genesis.h"
#include "ValeView.h"
#include "Winter.h"
#include "PackHistory.h"
#include "Misc/ScopeExit.h"
#include "Components/AudioComponent.h"
#include "Hearth.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

AGenesis::AGenesis()
{
    // Name, seed offset, orbit (AU), radius (km), sea datum (m),
    // primordial heat, cooling Myr, residual heat, warming K, eccentricity,
    // mean anomaly, inclination and tilt (degrees), spin hours, spin angle, satellites.
    // Moons use parent radius units for size and distance, days for period.
    SolarWorlds={
        {TEXT("Vesta"),  31,.52,5040,-13400,1.58,  850,.06, 31,.055, 36, 2,  9, 380, 70,{}},
        {TEXT("Ochre"),  57,.78,4310, -3550, .83,  285,.04, 34,.035,198,-2, 14,-310, 30,{{TEXT("Flint"),.19,20,14,72,11}}},
        {TEXT("Haven"),   0,1.0,6371,     0, .73, 1750,.04, 33,.017,113, 0, 23.4, 240,210,{{TEXT("Luma"),.27,60,27.3,42,8}}},
        {TEXT("Orison"), 73,1.3,5810,  -950, .92,  540,.05, 44,.065,317, 3, 42, 390, 60,{{TEXT("Mica"),.16,19,9,70,3},{TEXT("Cairn"),.21,47,35,223,-12}}},
        {TEXT("Nacre"), 101,1.9,7380,   800, .45,  890,.41, 28,.04,243,-4, 64, 320, 20,{{TEXT("Pearl"),.26,24,12,42,21},{TEXT("Veil"),.17,54,40,212,6}}},
        {TEXT("Morrow"),147,2.8,3260,-13500, .31,  145,.00,  6,.072, 64, 2,  4, 590,100,{{TEXT("Rime"),.28,28,18,125,-7}}}
    };
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("PlanetFrame"));
    PrimaryActorTick.bCanEverTick=true;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> M(TEXT("/Game/Hearth/M_Cosmos.M_Cosmos"));
    Atmosphere=M.Object;
}
void AGenesis::BeginPlay()
{
    Super::BeginPlay();
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(!PC||!Atmosphere)return;
    // Last frame's occlusion answers refer to different positions after rebasing.
    // Tag the setting so it is removed on travel or when PIE ends.
    if(auto* Queries=IConsoleManager::Get().FindConsoleVariable(TEXT("r.AllowOcclusionQueries")))
        Queries->Set(false,ECVF_SetByPluginHighPriority,TEXT("GodgameGenesis"));
    extern bool PrepareHerdSkins();
    if(FApp::CanEverRender())PrepareHerdSkins();
    Air=UMaterialInstanceDynamic::Create(Atmosphere,this);
    Sky=Acquire();
    TArray<FVector> V,N;TArray<FVector2D> UV;TArray<FColor> Col;
    for(int I=0;I<8;I++){
        V.Emplace(I&1?1:-1,I&2?1:-1,I&4?1:-1);N.Add(-V.Last().GetSafeNormal());
        UV.Emplace(3,0); Col.Add(FColor::White);
    }
    TArray<int32> Id={0,1,2,1,3,2,4,5,6,5,7,6,0,1,4,1,5,4,2,3,6,3,7,6,0,2,4,2,6,4,1,3,5,3,7,5};
    Sky->CreateMeshSection(0,V,Id,N,UV,Col,{},false);
    Camera=GetWorld()->SpawnActor<ACameraActor>();
    auto* Lens=Camera->GetCameraComponent();
    Lens->SetFieldOfView(Aurum::SkyRules.NormalFieldDeg);Lens->bConstrainAspectRatio=false;
    // The map, survey and in-world pointers project from the horizontal FOV.
    Lens->bOverrideAspectRatioAxisConstraint=true;
    Lens->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
    auto& Post=Lens->PostProcessSettings;
    Post.bOverride_AutoExposureBias=true;Post.AutoExposureBias=0;
    Post.bOverride_BloomIntensity=true;Post.BloomIntensity=SkyBloom;
    Post.bOverride_VignetteIntensity=true;Post.VignetteIntensity=.18f;
    PC->bAutoManageActiveCameraTarget=false;PC->SetViewTarget(Camera);
    PC->bShowMouseCursor=true;PC->DefaultMouseCursor=EMouseCursor::Default;
    FInputModeGameAndUI InputMode;InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    InputMode.SetHideCursorDuringCapture(false);
    PC->SetInputMode(InputMode);
    // Automation owns an isolated in-memory world, never the player's files.
    FString Take;
    LiveRanges=!FParse::Param(FCommandLine::Get(),TEXT("unattended"))&&
        !FParse::Value(FCommandLine::Get(),TEXT("HearthTake="),Take);
    Home();Refresh();
    OpenSystem();
    UE_LOG(LogTemp,Display,TEXT("Genesis seed %d radius %.0f km, landing %.2f m, rainfall %.2f"),Seed,RadiusKm,Here.Height,Here.Rain);
}
void AGenesis::EndPlay(const EEndPlayReason::Type Reason)
{
    if(auto* Queries=IConsoleManager::Get().FindConsoleVariable(TEXT("r.AllowOcclusionQueries")))
        Queries->Unset(ECVF_SetByPluginHighPriority,TEXT("GodgameGenesis"));
    if(OpenVale)CloseLand();
    RecordEncounter();SaveRanges();SaveFolk();
    SaveFamily();
    Chimes.Stop();
    Super::EndPlay(Reason);
}
void AGenesis::Home()
{
    CelestialNotice.Reset();
    PanVelocity=TravelVelocity=HeadingDebt=PitchDebt=0;
    EndTwilight();
    if(Divine)EndBlessing();
    ReturnFromSky();
    PondLens.Trial.Reset();
    Gardening=false;Forest.Reset();
    if(ActiveWorld>=0&&Gardens.Contains(ActiveWorld)){
        auto& Stand=Gardens[ActiveWorld];
        if(Stand->Seed==Seed&&Stand->Era==AgeMyr&&Stand->Star==Luminosity)Forest=Stand;
    }
    LeaveMigration();Migration.Reset();
    FolkVisit=-1;FolkJournal=false;
    Inspect=-1;Summit=FVector::ZeroVector;
    Clear();
    // Rank candidate landfalls deterministically without forcing a landmass into the terrain.
    double Best=-1.e30;
    const bool Orbital=ActiveWorld>=0&&Poses.IsValidIndex(ActiveWorld);
    const FVector Sun=Orbital?Poses[ActiveWorld].LocalSun:FVector::ForwardVector;
    const double Longitude=FMath::RadiansToDegrees(FMath::Atan2(Sun.Y,Sun.X));
    for(int I=0;I<640;I++){
        FVector P=FVector(1,(I%32-15.5)*.054,(I/32-8.5)*.055).GetSafeNormal();
        if(Orbital)P=P.RotateAngleAxis(Longitude,FVector::UpVector);
        auto S=Sample(P);
        double Score=-FMath::Abs(S.Height-187)-500*FMath::Abs(S.Rain-.62)-S.Cloud*89;
        if(S.Height>50&&S.Height<630){
            auto Ahead=(P+FVector(0,0,.007)).GetSafeNormal();
            if(Sample(Ahead,false).Height<0)Score+=160;
            if(Sample((P+FVector(0,0,.000035)).GetSafeNormal(),false).Height<S.Height)Score+=60;
        }
        if(Orbital)Score-=FMath::Max(0.,.52-(Sun|P))*8000.;
        if(Score>Best){Best=Score;HomeAxis=P;}
    }
    Light=Orbital?Sun:(HomeAxis*.87+FVector(0,1.08,.55)).GetSafeNormal();
    Axis=HomeAxis;Altitude=Requested=OrbitHeight();Heading=0;PitchOffset=0;Flying=false;Ascending=false;FilmTime=0;Route(0);
}
void AGenesis::Route(double Phase)
{
    double T=FMath::Clamp((Phase-.045)/.88,0.,1.);
    double Ease=T*T*(3-2*T);
    // Interpolate log clearance so each order of magnitude gets screen time.
    double Travel=.53*Ease+.47*T;
    Altitude=Requested=FMath::Exp(FMath::Lerp(FMath::Loge(OrbitHeight()),FMath::Loge(FloorMetres),Travel));
    Axis=Inspect>=0?InspectionAxis:HomeAxis.RotateAngleAxis(-26*FMath::Pow(FMath::Max(0.,1-Phase*4),3.),FVector::UpVector);
    Heading=10*FMath::Sin(Phase*PI*2);PitchOffset=0;
}
double AGenesis::BasePitch() const
{
    return LandingTilt*FMath::Clamp(1.-FMath::Loge(Altitude/FloorMetres)/FMath::Loge(180000./FloorMetres),0.,1.);
}
void AGenesis::Refresh()
{
    if(!Camera)return;
    Here=Sample(Axis);
    double Surface=Here.SurfaceHeight();
    if(ActiveWorld>=0&&!InSystem&&Inspect<0&&!Gardening&&!AnnualView&&Surface<Aurum::SkyRules.MaxTideM&&Altitude<20.)
        Surface=FMath::Max(Surface,ReadSky(ActiveWorld,Axis).Tide);
    EyeMetres=Axis*(Radius()+Surface+Altitude);
    North=(FVector::UpVector-Axis*Axis.Z).GetSafeNormal();
    if(North.IsNearlyZero())North=FVector::ForwardVector;
    North=North.RotateAngleAxis(Heading,Axis);
    East=(Axis^North).GetSafeNormal();
    double A=FMath::DegreesToRadians(FMath::Clamp(BasePitch()+PitchOffset,0.,Observatory.View==Aurum::EView::Free?136.:180.));
    FVector Forward=-Axis*FMath::Cos(A)+North*FMath::Sin(A);
    Camera->SetActorRotation(FRotationMatrix::MakeFromXY(Forward,East).Rotator());
    if(ActiveWorld>=0&&!InSystem&&Inspect<0){
        DrawScale=100./FMath::Max(1.,Altitude/650.);PositionSatellites();
    }
    BindSky(Air,Inspect<0?ActiveWorld:-1);
    if(ActiveWorld>=0&&!InSystem&&Inspect<0&&!Migration)PrepareRanges();
    if(ActiveWorld>=0&&!InSystem&&Inspect<0)SettleFolk();
    RenderWisps();
    RenderFolkNear();
    if(EyeMetres.Equals(LastEye,.00001)){
        Air->SetVectorParameterValue(TEXT("Solar"),FLinearColor(Light.X,Light.Y,Light.Z));UpdateEcology();RenderMigration();RenderForest();UpdateShade();return;
    }
    LastEye=EyeMetres;DrawScale=100./FMath::Max(1.,Altitude/650.);
    auto RGB=[](FVector V){return FLinearColor(V.X,V.Y,V.Z);};
    Air->SetVectorParameterValue(TEXT("Centre"),RGB(-EyeMetres*DrawScale));
    Air->SetVectorParameterValue(TEXT("Solar"),RGB(Light));
    Air->SetVectorParameterValue(TEXT("Weather"),FLinearColor(DrawScale,FMath::Exp(-Altitude/33000.),Radius()*DrawScale));
    Sky->SetWorldScale3D(FVector((Altitude+Radius()*2.8)*DrawScale));
    StreamTerrain();
    UpdateEcology();RenderMigration();RenderForest();UpdateShade();
}
void AGenesis::StreamTerrain()
{
    ++Generation;Deepest=0;
    for(int F=0;F<6;F++)Visit(F,0,0,0);
    FinishTerrain();
    for(auto It=Tiles.CreateIterator();It;++It){
        auto& T=It.Value();
        if(T.Used!=Generation){
            T.Mesh->SetVisibility(false);Pool.Add(T.Mesh);It.RemoveCurrent();
        }else{
            T.Mesh->SetWorldTransform(FTransform(FQuat::Identity,(T.Origin-EyeMetres)*DrawScale,FVector(DrawScale)));
        }
    }
}
void AGenesis::Tick(float Dt)
{
    Super::Tick(Dt);if(!Camera||Director)return;
    // Folk follow forward solar time every frame, so a backlog drains even while the clock is paused.
    // Time-lapse views move the sky temporarily and are skipped, as for ranges in SetDay.
    if(!DayWatch&&!Gardening&&!Forming&&!Twilight)AdvanceFolk(SystemDays);
    ON_SCOPE_EXIT { AdvanceUI(Dt);Chimes.Update(*this); };
    auto* PC=GetWorld()->GetFirstPlayerController();
    if(PC->WasInputKeyJustPressed(EKeys::F2)||
        (CleanView&&(PC->WasInputKeyJustPressed(EKeys::H)||PC->WasInputKeyJustPressed(EKeys::Escape)))){
        CleanView=!CleanView;
        PC->DefaultMouseCursor=CleanView?EMouseCursor::None:EMouseCursor::Default;
        PC->CurrentMouseCursor=PC->DefaultMouseCursor;
        UIContext=-1;
        if(CleanView)Help=false;
    }
    ReadHUD(*PC,Dt);
    if(OpenVale){OpenVale->Play(*PC,Dt);return;}
    auto Key=[&](FKey K){return UIPressed(*PC,K);};
    auto Down=[&](FKey K){return UIDown(*PC,K);};
    if(Migration&&Migration->Winter){
        auto& Era=*Migration->Winter;
        if(Key(EKeys::Escape)||Key(EKeys::F6)){Biosphere::FWinter::Stop(*this);return;}
        if(!Era.River&&Key(EKeys::F7)){Biosphere::FWinter::Stop(*this);Biosphere::FWinter::Start(*this,true);return;}
        if(Key(EKeys::P))Era.Paused=!Era.Paused;
        if(Key(EKeys::J)){Era.Direction*=-1;Era.Paused=false;}
        if(Era.River){
            auto& Field=*Era.River;
            if(Key(EKeys::Home)){
                Era.Direction=1;Era.Paused=false;Field.SwitchAt=-1;
                Field.Reset();Field.View(*this,0.);return;
            }
            if(Key(EKeys::R)&&!Field.Flow()){Field.Divert(Field.Tick);}
            if(Key(EKeys::C))Field.Close=!Field.Close;
            if(Key(EKeys::L)){Field.Social=!Field.Social;Field.Reset();}
            Field.View(*this,Era.Phase*Biosphere::Banks.Duration+(Era.Paused?0.:Era.Direction*Dt));
            return;
        }
        if(Key(EKeys::Home)){Era.Direction=1;Era.Paused=false;Era.Seek(*this,0.);return;}
        if(Key(EKeys::X))Follow=Picked=(Follow+1)%Migration->Tracks.Num();
        if(Key(EKeys::C))Era.Pack=!Era.Pack;
        Era.Seek(*this,Era.Phase+(Era.Paused?0.:Era.Direction*Dt/Biosphere::WinterLaw.TourSeconds));
        return;
    }
    if(Follow>=0&&PatientSlot<0&&!DayWatch&&!Gardening&&!Help&&!Divine&&(Key(EKeys::F6)||Key(EKeys::F7))){
        Biosphere::FWinter::Start(*this,Key(EKeys::F7));return;
    }
    if(DayWatch){
        auto& Watch=*DayWatch;
        if(PackHistory){
            auto& Family=*PackHistory;
            if(Key(EKeys::Escape)||Key(EKeys::L)){
                SaveFamily();
                if(Family.WriteFailed)CelestialNotice=TEXT("Could not save this family. Previous save preserved.");
                PackHistory.Reset();Watch.Paused=true;
                SeekFirstDay(Watch.Seconds);return;
            }
            bool Changed=false;
            for(const auto& K:{EKeys::SpaceBar,EKeys::Tab,EKeys::A,EKeys::B,EKeys::Left,EKeys::Right,
                EKeys::Up,EKeys::Down,EKeys::Home,EKeys::End}){
                if(Key(K)){Family.Action(K);Changed=true;break;}
            }
            if(!Family.Paused){
                const int Before=Family.Generation;
                Family.Seek(Family.Time+FMath::Min(Dt,.1f));
                Changed|=Family.Paused||(Before==0&&Family.Generation>0);
            }
            if(Changed)SaveFamily();
            FamilyView();return;
        }
        if(Key(EKeys::L)){
            const FString File=FPaths::ProjectSavedDir()/TEXT("SaveGames")/
                FString::Printf(TEXT("Pack_%d_%d_%d.den"),Seed,ActiveWorld,Watch.Variant);
            OpenFamily(File);return;
        }
        if(Key(EKeys::Escape)){
            if(!Migration||Migration->Year<=0)SetDay(Watch.Original);
            Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias=0;
            if(Plot)Plot->Dirty=true;
            ParkFirstDay();TrackMigration(1);Refresh();return;
        }
        if(Key(EKeys::F1)){Expanded=Watch.Journal||!Expanded;Watch.Journal=false;Watch.Inspect=-1;}
        const auto& Law=Biosphere::NurseryLaw;
        if(Key(EKeys::J)){
            Watch.Journal=!Watch.Journal;
            if(Watch.TrackHunt)SeekFirstDay(Watch.Seconds);
            else Watch.Inspect=-1;
        }
        if(Key(EKeys::P)){
            Watch.TrackHunt=!Watch.TrackHunt;Watch.Inspect=-1;Watch.Journal=true;
            SeekFirstDay(Watch.Seconds);
        }
        if(Key(EKeys::Tab)){
            Watch.NextSubject();
            if(Watch.TrackHunt)SeekFirstDay(Watch.Seconds);
        }
        const bool Persistent=Migration&&Migration->Year>0;
        if(!Persistent&&Key(EKeys::V)){
            Watch.ChangeSouls();
            if(Plot)Plot->Dirty=true;
            SeekFirstDay(0);
            return;
        }
        if(Key(EKeys::N)&&Watch.Seconds>=Watch.Days*Law.Duration){
            ++Watch.Days;Watch.Paused=false;
        }
        if(Key(EKeys::W)&&Watch.Seconds<Watch.Days*Law.Duration)Watch.Ward();
        if(!Persistent&&Key(EKeys::Home))Watch.Wards.Reset();
        if(Key(EKeys::SpaceBar)){
            if(Watch.Seconds>=Watch.Days*Law.Duration){if(Persistent)++Watch.Days;else SeekFirstDay(0);Watch.Paused=false;}
            else Watch.Paused=!Watch.Paused;
        }
        if((!Persistent&&(Key(EKeys::Home)||Key(EKeys::Left)))||Key(EKeys::Right)||Key(EKeys::End)){
            Watch.Paused=true;
            SeekFirstDay(Key(EKeys::Home)?0.:Key(EKeys::End)?Watch.Days*Law.Duration:
                Watch.Seconds+(Key(EKeys::Left)?-Law.Skip:Law.Skip));
        }
        if(!Watch.Paused)SeekFirstDay(Watch.Seconds+FMath::Min(Dt,.1f));
        return;
    }
    if(Microcosm){
        for(const FKey& K:{EKeys::Escape,EKeys::C,EKeys::P,EKeys::Tab,EKeys::M,EKeys::G,EKeys::N,EKeys::R,EKeys::Left,EKeys::Right,EKeys::SpaceBar,EKeys::K}){
            if(Key(K)){TideAction(K);break;}
        }
        if(Microcosm)TideTick(Dt);
        return;
    }
    if(Radiation){
        for(const FKey& K:{EKeys::Escape,EKeys::E,EKeys::Left,EKeys::Right,EKeys::P,EKeys::SpaceBar,EKeys::K,EKeys::R}){
            if(Key(K)){RadiationAction(K);break;}
        }
        if(Radiation)RadiationTick(Dt);
        return;
    }
    if(!Down(EKeys::RightMouseButton)&&!Down(EKeys::LeftMouseButton)&&!Down(EKeys::W)&&!Down(EKeys::A)&&!Down(EKeys::S)&&!Down(EKeys::D)&&
       (InSystem||Flying||Gardening||Follow>=0||Twilight||Observatory.View!=Aurum::EView::Free||Help))
        PanVelocity=TravelVelocity=HeadingDebt=PitchDebt=0;
    if(Key(EKeys::F9))ReducedMotion=!ReducedMotion;
    if(Key(EKeys::F11)){
        BloodView=Biosphere::EBloodView((int(BloodView)+1)%3);
        if(Plot)Plot->Dirty=true;
        UE_LOG(LogTemp,Display,TEXT("Blood display %s"),BloodView==Biosphere::EBloodView::Full?TEXT("Full"):
            BloodView==Biosphere::EBloodView::Reduced?TEXT("Reduced"):TEXT("Off"));
    }
    if(Key(EKeys::F1))Expanded=!Expanded;
    if(Thunder.IsValid()&&(Comparing||InSystem||Inspect>=0||ActiveWorld<0))UpdateThunder(false);
    if(Forming){TickBirth(*PC,Dt);return;}
    if(VisitSite){TickBody(*PC,Dt);return;}
    if(Comparing){TickLab(Dt);return;}
    if(InSystem){TickSystem(Dt);return;}
    if(Mines.Active()){TickMine(*PC,Dt);return;}
    if(FolkVisit>=0&&!Help&&ActiveWorld>=0){TickVillage(Dt);return;}
    if(WolfLens){TickWolf(*PC,Dt);return;}
    if(Follow>=0&&PatientSlot<0&&LiveRanges&&!Help&&!Gardening&&!Divine&&ActiveWorld>=0&&
        (Key(EKeys::L)||Key(EKeys::Gamepad_FaceButton_Top))){
        if(!WatchWolf())CelestialNotice=TEXT("No wolves recorded here");
        return;
    }
    if(ActiveWorld>=0&&!Help&&!Gardening&&!Twilight&&!Divine&&Inspect<0&&Follow<0&&
        Atlas==Biosphere::EAtlas::Off&&Observatory.View==Aurum::EView::Free&&Key(EKeys::C)){
        if(!BeginTide())CelestialNotice=TEXT("First Tide needs a living sea");
        return;
    }
    if(ActiveWorld>=0&&Inspect<0&&!Help&&!Twilight&&!Gardening&&!Divine&&Observatory.View==Aurum::EView::Free&&
        (Key(EKeys::Eight)||Key(EKeys::Nine))){
        if(!TravelTo(Key(EKeys::Eight)?Strata::EBody::Moon:Strata::EBody::Belt))
            CelestialNotice=Key(EKeys::Eight)?TEXT("This world has no moons"):TEXT("No belt rocks in this system");
        else CelestialNotice.Reset();
        return;
    }
    if(!Help&&!Flying&&!Divine&&!Gardening&&!CleanView&&!Twilight&&ActiveWorld>=0&&Inspect<0&&
        Observatory.View==Aurum::EView::Free&&Follow<0&&Atlas==Biosphere::EAtlas::Off&&
        (Key(EKeys::Down)||(Key(EKeys::M)&&Plot&&Plot->Notebook&&Altitude<=Biosphere::Web.ActiveHeightM))){
        if(Altitude>Biosphere::Web.ActiveHeightM&&!WatchHabitat(TEXT("prospect"))){
            Route(1.);Refresh();
        }
        TravelTo(Strata::EBody::Ground);
        return;
    }
    if(Follow>=0&&Migration&&!Twilight&&!Help&&!Gardening&&(PatientSlot>=0||Key(EKeys::Enter))){
        if(ReturnPhase>=0&&!Key(EKeys::Escape)){
            ReturnPhase=FMath::Min(1.,ReturnPhase+FMath::Min(double(Dt),.1)/Biosphere::FamilyRules.TourSeconds);
            SeekReturn(ReturnPhase);Refresh();return;
        }
        for(const FKey& Input:{EKeys::Enter,EKeys::Escape,EKeys::K,EKeys::Tab,EKeys::N,EKeys::Left,EKeys::Right,EKeys::Up,EKeys::Down,
            EKeys::W,EKeys::D,EKeys::A,EKeys::B,EKeys::LeftBracket,EKeys::RightBracket}){
            if(Key(Input)){Examine(Input);break;}
        }
        if(Key(EKeys::P))ClockPaused=!ClockPaused;
        if(Key(EKeys::J))TimeRate=-TimeRate;
        if(ReturnPhase>=0){SeekReturn(0);Refresh();return;}
        TickDay(Dt);TrackMigration(-1);TickEcology(Dt);Refresh();
        return;
    }
    if(Key(EKeys::Tab)||Key(EKeys::M)){OpenSystem();return;}
    if(Help){
        if(Key(EKeys::Escape)||Key(EKeys::H))Help=false;
        else if(Key(EKeys::Q))UKismetSystemLibrary::QuitGame(this,PC,EQuitPreference::Quit,false);
        return;
    }
    if(Twilight){
        if(Key(EKeys::Escape)||Key(EKeys::Home)){Home();Refresh();return;}
        if(Key(EKeys::P))ClockPaused=!ClockPaused;
        if(Key(EKeys::J)){TimeRate=-TimeRate;ClockPaused=false;}
        if(Key(EKeys::SpaceBar)){TimeRate=1;ClockPaused=false;TwilightCamera(0);return;}
        if(!ClockPaused)TwilightCamera(DreamFraction+TimeRate*FMath::Min(.1f,Dt)/Dusk::Rules.Seconds);
        return;
    }
    if(ActiveWorld>=0&&!Help&&!Gardening&&Inspect<0&&Observatory.View==Aurum::EView::Free){
        if(Key(EKeys::F)||(Divine&&Key(EKeys::Escape))){
            if(Divine){EndBlessing();Refresh();}
            else if(Follow>=0||Atlas!=Biosphere::EAtlas::Off){LeaveMigration();Refresh();}
            else BeginBlessing();
            return;
        }
        if(Divine&&(Key(EKeys::T)||Key(EKeys::Zero)||Key(EKeys::SpaceBar)||Key(EKeys::B)||Key(EKeys::G)
            ||Key(EKeys::F10)||Key(EKeys::F8)||Key(EKeys::L)||Key(EKeys::K)||Key(EKeys::I)||Key(EKeys::Y)||Key(EKeys::X)||Key(EKeys::U)
            ||Key(EKeys::O)||Key(EKeys::V)||Key(EKeys::One)||Key(EKeys::Two)||Key(EKeys::Three)
            ||Key(EKeys::Four)||Key(EKeys::Five)||Key(EKeys::Six)||Key(EKeys::Seven)))EndBlessing();
        if(Key(EKeys::Seven)){
            if(!BeginTwilight())CelestialNotice=TEXT("No twilight migration here");
            return;
        }
    }
    if(ActiveWorld>=0&&!Help&&!Gardening&&Inspect<0){
        using Aurum::EView;
        const FKey Keys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six};
        for(int K=0;K<UE_ARRAY_COUNT(Keys);K++)if(Key(Keys[K])){
            if(!WatchHeavens(EView(K+1)))CelestialNotice=TEXT("No suitable event or shore on this world");
            return;
        }
        if(Observatory.View!=EView::Free){
            if(Observatory.View==EView::Shore&&Key(EKeys::F)){BeginBlessing();return;}
            if(Key(EKeys::Escape)||Key(EKeys::Home)){Home();Refresh();return;}
            if(Key(EKeys::P))ClockPaused=!ClockPaused;
            if(Key(EKeys::J)){TimeRate=-TimeRate;ClockPaused=false;}
            if(Key(EKeys::SpaceBar)){LookUp(0);TimeRate=1;ClockPaused=false;return;}
            if(Observatory.View==EView::Impact&&Key(EKeys::X)){
                int& Other=Observatory.Partner;
                do{Other=(Other+1)%SolarWorlds.Num();}while(Other==ActiveWorld);
                const int Original=ActiveWorld;
                ReleaseGlobes();GlobeMeshes.SetNum(SolarWorlds.Num());
                for(int I:{Original,Other}){ApplyWorld(I);BuildGlobe(I,true);}
                ApplyWorld(Original);LookUp(0);ClockPaused=false;TimeRate=1;return;
            }
            if(!ClockPaused){
                double T=Observatory.Fraction+TimeRate*FMath::Min(.1f,Dt)/Observatory.Duration();
                LookUp(T);
                if(T<=0||T>=1)ClockPaused=true;
            }
            return;
        }
    }
    if(Gardening&&GardenView==Botany::EView::Pond){
        for(const FKey& K:{EKeys::Escape,EKeys::Home,EKeys::B,EKeys::P,EKeys::SpaceBar,EKeys::Period,EKeys::F,EKeys::G,EKeys::J,EKeys::L,EKeys::N,EKeys::Enter,EKeys::End,EKeys::Up,EKeys::Down,EKeys::D,EKeys::Left,EKeys::Right}){
            if(Key(K)){PondAction(K);break;}
        }
        if(Gardening&&GardenView==Botany::EView::Pond){
            const double Scroll=int(Key(EKeys::MouseScrollUp))-int(Key(EKeys::MouseScrollDown))+
                (int(Down(EKeys::R))-int(Down(EKeys::E)))*Dt*5.2;
            PondTick(Dt,Scroll);
        }
        return;
    }
    if(ActiveWorld>=0&&Inspect<0&&!Help&&!Divine&&
        (Key(EKeys::Period)||(Gardening&&GardenView==Botany::EView::Lake&&!BookOpen&&Key(EKeys::M)))){
        if(!OpenPond())GardenNotice=CelestialNotice=TEXT("A wet basin is needed for the pond lens");
        return;
    }
    if(Key(EKeys::T)){OpenLab();return;}
    if(ActiveWorld>=0&&!Help&&Inspect<0&&Key(EKeys::Zero)){
        if(!Gardening)OpenGarden();
        else{Gardening=false;Light=Poses[ActiveWorld].LocalSun;Refresh();}
        return;
    }
    if(Gardening){
        if(Key(EKeys::Escape)||Key(EKeys::Home)){Home();Refresh();return;}
        if(Key(EKeys::P))GardenPaused=!GardenPaused;
        if(Key(EKeys::J)){ReverseGarden=!ReverseGarden;GardenPaused=false;}
        if(GardenView==Botany::EView::Lake){
            if(Key(EKeys::F)){
                GardenView=Botany::EView::Grove;GardenPaused=true;
                PlantFocus=Forest->Now.Nursery;GardenCamera();Refresh();return;
            }
            if(BookOpen&&Key(EKeys::W)&&BeginRadiation(true))return;
            if(BookOpen&&Key(EKeys::E)&&BeginRadiation())return;
            for(const FKey& K:{EKeys::C,EKeys::B,EKeys::T,EKeys::R,EKeys::Left,EKeys::Right})if(Key(K))LakeAction(K);
            LakeTick(FMath::Min(.1f,Dt),Down(EKeys::LeftMouseButton),Down(EKeys::RightMouseButton),Key(EKeys::SpaceBar));
            return;
        }
        if(Key(EKeys::F)){OpenLakes();return;}
        const FKey Keys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
        for(int I=0;I<UE_ARRAY_COUNT(Keys);I++)if(Key(Keys[I]))GardenAction(I+1);
        const double ZoomStep=int(Key(EKeys::MouseScrollDown))-int(Key(EKeys::MouseScrollUp))+
            (int(Down(EKeys::E))-int(Down(EKeys::R)))*Dt*5.2;
        const double Pan=int(Down(EKeys::D))-int(Down(EKeys::A));
        const double Travel=int(Down(EKeys::W))-int(Down(EKeys::S));
        if(ZoomStep||Pan||Travel){
            GardenView=Botany::EView::Free;
            Altitude=Requested=FMath::Clamp(Altitude*FMath::Pow(double(WheelFactor),ZoomStep),FloorMetres,OrbitHeight());
            Axis=(Axis+(East*Pan+North*Travel)*Dt*.59*FMath::Min(1.9,Altitude/Radius())).GetSafeNormal();
            PitchOffset=-BasePitch();
            Light=Axis;
        }
        GardenTick(FMath::Min(.15f,Dt));Refresh();return;
    }
    if(ActiveWorld>=0&&!Help&&Inspect<0){
        ClockControls();
        if(Key(EKeys::Y)||Key(EKeys::X)){WatchMigration(Key(EKeys::X));return;}
        if(Key(EKeys::Up)){if(!VisitVillage(-1))CelestialNotice=TEXT("No villages on this world");return;}
        if(Follow>=0&&Key(EKeys::F2)&&Down(EKeys::LeftShift)){RemoveWolves();Refresh();return;}
        if(Follow>=0&&Key(EKeys::R)){BeginFirstDay();return;}
        if(Key(EKeys::U)){WatchYear();return;}
        if(Key(EKeys::C)&&(Follow>=0||Atlas!=Biosphere::EAtlas::Off)){
            if(Follow<0&&!WatchMigration())return;
            if(AnnualView){AnnualView=false;Light=Poses[ActiveWorld].LocalSun;}
            PackView=!PackView;
            Descending=false;Requested=Altitude=Biosphere::RangeRules.ViewHeightM;
        }
        if(Key(EKeys::O)){
            using Biosphere::EAtlas;
            Atlas=EAtlas((int(Atlas)+1)%int(EAtlas::Count));
        }
        TickDay(Dt);
        if(Key(EKeys::B)||Key(EKeys::G)){
            LeaveMigration();
            if(WatchSky(Key(EKeys::G)))return;
        }
        if(Altitude>=OrbitHeight()*.98&&(Key(EKeys::MouseScrollDown)||Down(EKeys::E))){BackToSpace();return;}
    }
    if(!Help&&(Key(EKeys::F10)||Key(EKeys::F8)||Key(EKeys::L)||Key(EKeys::K)||Key(EKeys::I))){
        if(Key(EKeys::F8)&&Plot&&Plot->SeaFruit!=INDEX_NONE&&
           (Down(EKeys::LeftControl)||Down(EKeys::RightControl))){
            Plot->CycleCourse(Seed);Refresh();return;
        }
        const TCHAR* Kind=Key(EKeys::F10)?TEXT("rookery"):Key(EKeys::F8)?(Down(EKeys::LeftShift)?TEXT("fangs"):TEXT("shallows")):Key(EKeys::L)?TEXT("wildlife"):Key(EKeys::K)?TEXT("volcano"):TEXT("crater");
        LeaveMigration();
        if(!WatchHabitat(Kind))UE_LOG(LogTemp,Display,TEXT("No matching %s site on this survey"),Kind);
        return;
    }
    if(!Help&&!Divine&&Key(EKeys::Q)&&(Atlas==Biosphere::EAtlas::Minerals||
        (Altitude>Biosphere::Web.ActiveHeightM&&Follow<0&&Atlas==Biosphere::EAtlas::Off))){
        LeaveMigration();
        if(!WatchHabitat(TEXT("prospect")))UE_LOG(LogTemp,Display,TEXT("No exposed outcrop on this survey"));
        return;
    }
    if(!Help&&Plot&&Altitude<=Biosphere::Web.ActiveHeightM){
        if(Key(EKeys::Z))Plot->CycleWeather();
        if(Plot->Tracked!=INDEX_NONE&&!Plot->Notebook&&!Divine){
            if(Key(EKeys::F7)){Plot->Skeleton=!Plot->Skeleton;Plot->Dirty=true;}
            if(Key(EKeys::F6)&&TimeRate>0){
                const auto Meridian=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
                const auto Side=Meridian.RotateAngleAxis(Heading+90.,Axis);
                Plot->Push(Plot->Tracked,Side*Biosphere::SwimLaw.ImpulseMps*(Down(EKeys::LeftShift)?-1.:1.));
            }
        }
        if(!Plot->Notebook&&!CleanView&&!Divine&&!Flying&&Follow<0&&Atlas==Biosphere::EAtlas::Off&&
           (Key(EKeys::Left)||Key(EKeys::Right))){
            WatchHabitat(Key(EKeys::Right)?TEXT("next-animal"):TEXT("previous-animal"));return;
        }
        if(!CleanView&&!Divine&&!Flying&&Follow<0&&Atlas==Biosphere::EAtlas::Off&&!Plot->Materials.IsEmpty()){
            if(!Plot->Notebook&&TimeRate>0&&Plot->SeaFruit!=INDEX_NONE){
                using Biosphere::EReefAction;
                const auto From=Axis*(Radius()+Here.SurfaceHeight());
                if(Key(EKeys::F3))Plot->Tend(EReefAction::Gather,From);
                else if(Key(EKeys::F4))Plot->Tend(EReefAction::Plant,From);
                else if(Key(EKeys::F5))Plot->Tend(EReefAction::Bloom,From);
            }
            if(Key(EKeys::Q))Plot->Notebook=!Plot->Notebook;
            if(Plot->Notebook){
                if(Key(EKeys::Escape)){Plot->Notebook=false;return;}
                const int Count=Plot->Materials.Num();
                const int Move=int(Key(EKeys::Right))-int(Key(EKeys::Left));
                Plot->Selected=(Plot->Selected+Move+Count)%Count;
                if(Key(EKeys::Enter)&&TimeRate>0)Plot->Gather(Plot->Selected,Axis*(Radius()+Here.SurfaceHeight()));
            }
        }
    }
    if(ActiveWorld<0||Inspect>=0){
        if(Key(EKeys::P))ClockPaused=!ClockPaused;
        if(Key(EKeys::J))TimeRate=-TimeRate;
    }
    if(Key(EKeys::Escape)||Key(EKeys::H)){
        if(Divine)TickBlessing(0.,FVector2D(-1.,-1.),false);
        Help=true;return;
    }
    if(Key(EKeys::V)){UGameplayStatics::OpenLevel(this,FName(TEXT("Hearthmere")));return;}
    if(Key(EKeys::Home))Home();
    if(Key(EKeys::N)){
        if(Born){ReturnToAurum();CloseSystem(-1);}
        if(ActiveWorld>=0){ApplyWorld(-1);DiscardLab();ReleaseSatellites();}
        Birth.Reset();HasSystem=false;Seed=Seed==MAX_int32?0:Seed+1;Home();
    }
    if(Key(EKeys::SpaceBar)&&Follow>=0)Descending=!Descending;
    else if(Key(EKeys::SpaceBar)){
        if(!Flying&&FilmTime>=1){Ascending=!Ascending;FilmTime=0;}
        Flying=!Flying;
    }
    double ZoomDelta=int(Key(EKeys::MouseScrollDown))-int(Key(EKeys::MouseScrollUp))+
        (int(Down(EKeys::E))-int(Down(EKeys::R)))*Dt*5.2;
    float DX=0,DY=0,MX=0,MY=0;
    if(PC->GetMousePosition(MX,MY)){
        DX=MX-LastPointer.X;DY=LastPointer.Y-MY;
        LastPointer={MX,MY};
    }else PC->GetInputMouseDelta(DX,DY);
    double Side=(int(Down(EKeys::D))-int(Down(EKeys::A)))*Dt*.59;
    double Ahead=(int(Down(EKeys::W))-int(Down(EKeys::S)))*Dt*.59;
    if(!Divine&&Down(EKeys::LeftMouseButton)){Side-=DX*.0016;Ahead-=DY*.0016;}
    const auto& Feel=Dusk::Rules;
    const bool Look=Down(EKeys::RightMouseButton);
    const double Ease=ReducedMotion?1.:1.-FMath::Exp(-Dt*Feel.WheelResponseHz*2.15);
    if(Look){HeadingDebt+=DX*Feel.HeadingRate;PitchDebt-=DY*Feel.PitchRate;}
    if(Look||FMath::Abs(HeadingDebt)+FMath::Abs(PitchDebt)>.002){
        Heading+=HeadingDebt*Ease;
        PitchOffset=FMath::Clamp(PitchOffset+PitchDebt*Ease,-85.,85.);
        HeadingDebt*=1.-Ease;PitchDebt*=1.-Ease;
    }
    if(!Flying&&Follow<0&&Dt>0){
        PanVelocity=FMath::Lerp(PanVelocity,Side/Dt,Ease);
        TravelVelocity=FMath::Lerp(TravelVelocity,Ahead/Dt,Ease);
        if(FMath::Abs(PanVelocity)<.0003)PanVelocity=0;
        if(FMath::Abs(TravelVelocity)<.0003)TravelVelocity=0;
        Side=PanVelocity*Dt;Ahead=TravelVelocity*Dt;
    }
    if(ZoomDelta||Side||Ahead||Down(EKeys::RightMouseButton)){
        if(Plot)Plot->Tracked=INDEX_NONE;
        Summit=FVector::ZeroVector;
        Descending=false;
        if(AnnualView){
            AnnualView=false;Light=Poses[ActiveWorld].LocalSun;
        }
        if(Side||Ahead||Down(EKeys::RightMouseButton)){Follow=-1;PackView=false;}
        Flying=false;FilmTime=0;Ascending=Altitude<FMath::Sqrt(OrbitHeight()*FloorMetres);
    }
    if(Flying){
        FilmTime=FMath::Min(1.,FilmTime+Dt/FMath::Max(1.f,FlightSeconds));
        Route(Ascending?1.-FilmTime:FilmTime);if(FilmTime>=1)Flying=false;
    }else{
        Requested=FMath::Clamp(Requested*FMath::Pow(double(WheelFactor),ZoomDelta),FloorMetres,OrbitHeight()*(ActiveWorld>=0?1.:1.6));
        Altitude=FMath::Exp(FMath::Lerp(FMath::Loge(Altitude),FMath::Loge(Requested),1.-FMath::Exp(-Dt*Feel.WheelResponseHz)));
        if(FMath::Abs(Altitude-Requested)<Requested*.00005)Altitude=Requested;
        Axis=(Axis+(East*Side+North*Ahead)*FMath::Min(1.9,Altitude/Radius())).GetSafeNormal();
    }
    if(Follow>=0){
        if(Descending)MarchTime=FMath::Min(1.,MarchTime+Dt/Biosphere::RangeRules.MarchSeconds);
        TrackMigration(Descending?MarchTime:-1.);
        if(MarchTime>=1.)Descending=false;
    }
    TickEcology(Dt);
    Refresh();
    if(Divine){
        int W,H;PC->GetViewportSize(W,H);
        const bool OnScreen=W>0&&H>0&&PC->GetMousePosition(MX,MY)&&!OverHUD();
        TickBlessing(Dt,OnScreen?FVector2D(MX/W,MY/H):FVector2D(-1.,-1.),OnScreen&&Down(EKeys::LeftMouseButton));
    }
    if(ActiveWorld>=0&&Inspect<0&&Ascending&&!Flying&&FilmTime>=1.)BackToSpace();
}
