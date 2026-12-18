#include "Winter.h"
#include "Genesis.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

namespace Biosphere
{
double ThermalCost(double Coat,double Cold,double Warm)
{
    const auto& R=Botany::Evolution;
    return R.Exposure*Cold*FMath::Square(1.-Coat)+(R.HeatLoad*Warm+R.InsulationUpkeep)*FMath::Square(Coat);
}

double FWinterSite::Forage(double C)const
{
    const auto& R=WinterLaw;
    const double Growing=FMath::SmoothStep(R.PlantFloorC,R.PlantPeakC,C);
    return FMath::Min(1.,Rain*R.RainGain+.24)*(R.WinterBrowse+(1.-R.WinterBrowse)*Growing)
        *(1.-FMath::SmoothStep(R.PlantPeakC,R.HeatCeilingC,C));
}
FWinterExposure FWinterSite::Exposure(double C,double Coat,double Food,double Reserve)const
{
    const auto& R=WinterLaw;
    const auto& E=Botany::Evolution;
    const double Low=C-R.WinterSwingC*(1.-Shelter),High=C+R.WinterSwingC;
    const double Cold=FMath::Clamp((E.ComfortC-Low)/(E.ComfortC-E.ColdC),0.,1.);
    const double Warm=FMath::Clamp((High-E.ComfortC)/(E.HotC-E.ComfortC),0.,1.);
    const double Liquid=FMath::Lerp(R.SnowWater,1.,FMath::SmoothStep(R.FreezeC,R.ThawC,C));
    const double Water=FMath::Min(1.,Rain*R.RainGain+Depth)*Liquid;
    const double Need=R.FoodNeed+R.ThermalLoad*ThermalCost(Coat,Cold,Warm);
    return {FMath::Max(0.,Need-Food-Reserve),
        R.WaterLoss*FMath::Max(0.,R.WaterNeed*(1.+Warm)-Water),
        R.ColdShock*FMath::Max(0.,R.ColdFloorC+R.CoatBufferC*(1.-Coat)-Low),
        R.HeatShock*FMath::Max(0.,High+R.CoatBufferC*Coat-R.HeatCeilingC),
        R.WaterRisk*FMath::Max(0.,Depth-R.SubmergedM)*Liquid};
}

namespace
{
struct FBreeders
{
    FRangeGenes Coat;
    double Number=0,Reserve=WinterLaw.Reserve,Mean=0;
    int Census()const{return FMath::RoundToInt(Number);}
    void Start(int N){
        Number=N;
        Coat.Seek(0,0);
        Mean=Coat.Count(N).Mean;
    }
    // Density-dependent recruitment, biased by the survival of each coat
    // class. Symmetric mutation cannot create animals from an empty range.
    FWinterExposure Breed(const FWinterSite& Site,double C,double Food,double Capacity,
        double Growth,double Risk,double Cost)
    {
        const auto& R=WinterLaw;
        constexpr int N=FRangeRules::Classes;
        double Next[N]{},Sum=0;
        FWinterExposure Loss{};
        if(Number==0)return Loss;
        for(int I=0;I<N;I++){
            const double Share=Coat.Frequency[I],Trait=FRangeCensus::Trait(I);
            const auto Hazard=Site.Exposure(C,Trait,Food,Reserve);
            const double Survival=FMath::Exp(-Hazard.Loss());
            const double Dead=Number*Share*(1.-Survival)/FMath::Max(1.e-12,Hazard.Loss());
            Loss.Food+=Dead*Hazard.Food;Loss.Water+=Dead*Hazard.Water;
            Loss.Cold+=Dead*Hazard.Cold;Loss.Hot+=Dead*Hazard.Hot;Loss.Drowning+=Dead*Hazard.Drowning;
            const auto& E=Botany::Evolution;
            const double Cold=FMath::Clamp((E.ComfortC-C)/(E.ComfortC-E.ColdC),0.,1.);
            const double Hot=FMath::Clamp((C-E.ComfortC)/(E.HotC-E.ComfortC),0.,1.);
            const double Fitness=Survival*Share*FMath::Exp(-R.ThermalLoad*ThermalCost(Trait,Cold,Hot));
            Next[I]+=Fitness*(1.-2.*R.Mutation);
            Next[FMath::Max(0,I-1)]+=Fitness*R.Mutation;
            Next[FMath::Min(N-1,I+1)]+=Fitness*R.Mutation;
            Sum+=Fitness;
        }
        const double Surplus=Growth*(1.-Number/FMath::Max(1.,Capacity))-Risk-Cost;
        Number=FMath::Min(Capacity,Number*Sum*FMath::Exp(Surplus));
        Reserve=FMath::Clamp(Reserve+R.Replenish*(Food-R.FoodNeed)-Cost,0.,R.Reserve);
        Mean=0.;
        if(Number<R.MinBreeders){Number=0;return Loss;}
        for(int I=0;I<N;I++){
            Coat.Frequency[I]=Next[I]/Sum;
            Mean+=Coat.Frequency[I]*FRangeCensus::Trait(I);
        }
        return Loss;
    }
};
}
double FWinter::Cooling(int G,double DropC)
{
    return -DropC*FMath::SmoothStep(0.,double(WinterLaw.CoolingGenerations),double(G));
}
void FWinter::Build(const AGenesis& World,double DropC,bool Thaw)
{
    const auto& R=WinterLaw;
    const auto& Paths=World.Migration->Tracks;
    Routes=Paths.Num();
    const int End=R.Generations+(Thaw?Banks.ThawGenerations:0);
    History.SetNumZeroed((End+1)*Routes);
    Totals.SetNumZeroed(End+1);
    OriginalLight=World.Light;
    const int Packs=RangeRules.PackCount*RangeRules.PackSize;
    for(int I=0;I<Routes;I++){
        const auto& Path=Paths[I];
        const double Origin=Path.Progress(World,World.SystemDays)*Path.Length();
        TArray<FWinterSite> Sites;
        TArray<double> Metres;
        const int Stops=FMath::Max(R.Stops,2+FMath::FloorToInt(Path.Length()*.001/R.MoveKm));
        for(int J=0;J<Stops;J++)Metres.Add(Path.Length()*J/(Stops-1));
        Metres.AddUnique(Origin);Metres.Sort();
        int Stop=Metres.IndexOfByKey(Origin);
        for(double Distance:Metres){
            const auto D=Path.At(Distance);
            const auto Site=World.Sample(D);
            const double Season=World.SeasonalRangeC*D.Z*World.Poses[World.ActiveWorld].Season;
            const double Annual=World.LocalTemperature(World.ActiveWorld,D.Z,Site.Height)-Season;
            Sites.Add({Annual,Site.Rain,Site.LakeM,FMath::Clamp(double(Site.Habitat().Trees)*.5,0.,1.)});
        }
        FBreeders Herd,Hunters;
        Herd.Start(Path.Members);Hunters.Start(Packs);
        double Travel=0;
        for(int G=0;G<=End;G++){
            const double Delta=Cooling(G,DropC)*(1.-FMath::SmoothStep(0.,double(Banks.ThawGenerations),double(G-R.Generations)));
            auto& Frame=History[G*Routes+I];
            auto& Total=Totals[G];
            if(G&&Herd.Number>0){
                int Best=Stop;
                double Score=-DBL_MAX;
                for(int J=0;J<Sites.Num();J++){
                    const double Move=FMath::Abs(Metres[J]-Metres[Stop])*.001;
                    if(Move>R.MoveKm)continue;
                    const auto& S=Sites[J];
                    const double C=S.Temperature+Delta;
                    const double Plants=S.Forage(C);
                    const auto Exposure=S.Exposure(C,Herd.Mean,Plants,Herd.Reserve);
                    const double Value=Plants-Exposure.Loss()-R.MovePenalty*Move/R.MoveKm;
                    if(Value>Score){Score=Value;Best=J;}
                }
                const double Km=FMath::Abs(Metres[Best]-Metres[Stop])*.001;
                Stop=Best;Travel+=Km;
                const auto& S=Sites[Stop];
                const double C=S.Temperature+Delta;
                const double Plants=S.Forage(C);
                const double Food=FMath::Min(1.,Plants*Path.Members/Herd.Number);
                const double Hunt=FMath::Min(1.,Herd.Number*Packs/(Path.Members*FMath::Max(1.,Hunters.Number)*R.PreyShare));
                const double Cost=Km/R.MoveKm*R.TravelCost;
                const auto GrazersLost=Herd.Breed(S,C,Food,Path.Members*Plants,R.GrazerGrowth,R.Predation*Hunters.Number/Packs,Cost);
                const auto HuntersLost=Hunters.Breed(S,C,Hunt,Packs*FMath::Min(1.,Herd.Number/(Path.Members*R.PreyShare)),R.HunterGrowth,0.,Cost);
                Frame.Hunger=GrazersLost.Food+HuntersLost.Food;
                Frame.Thirst=GrazersLost.Water+HuntersLost.Water;
                Frame.Cold=GrazersLost.Cold+HuntersLost.Cold;
                Frame.Heat=GrazersLost.Hot+HuntersLost.Hot;
                Frame.Flood=GrazersLost.Drowning+HuntersLost.Drowning;
            }
            Frame.Distance=Metres[Stop];Frame.TravelKm=Travel;
            Frame.Temperature=Sites[Stop].Temperature+Delta;
            Frame.Elk=Herd.Census();Frame.Wolves=Hunters.Census();Frame.Fur=Herd.Mean;Frame.Ruff=Hunters.Mean;
            Total.Elk+=Frame.Elk;Total.Wolves+=Frame.Wolves;
            Total.Fur+=Frame.Fur*Frame.Elk;Total.Ruff+=Frame.Ruff*Frame.Wolves;
            Total.TravelKm+=Frame.TravelKm;
            Total.Cold+=Frame.Cold;Total.Heat+=Frame.Heat;Total.Hunger+=Frame.Hunger;
            Total.Thirst+=Frame.Thirst;Total.Flood+=Frame.Flood;
        }
    }
    for(auto& A:Totals){A.Fur/=FMath::Max(1,A.Elk);A.Ruff/=FMath::Max(1,A.Wolves);}
}
bool FWinter::Start(AGenesis& World,bool Thaw)
{
    if(!World.Migration||World.Migration->Winter||!World.Migration->Tracks.IsValidIndex(World.Follow))return false;
    auto Era=MakeShared<FWinter>();
    Era->Build(World,WinterLaw.DropC,Thaw);
    if(Thaw){
        Era->Generation=Era->Totals.Num()-1;
        int Focus=World.Follow;
        // Prefer the requested survivors. Seek another occupied refuge when
        // either trophic level vanished from the selected route.
        if(!Era->At(Focus).Wolves){
            for(int I=0;I<Era->Routes;I++){
                const auto& A=Era->At(I);
                if(A.Wolves>Era->At(Focus).Wolves||(!Era->At(Focus).Elk&&A.Elk))Focus=I;
            }
        }
        if(!Era->At(Focus).Elk)return false;
        World.Follow=World.Picked=Focus;
        const auto& Route=World.Migration->Tracks[Focus];
        const auto& A=Era->At(Focus);
        Era->River=MakeShared<FRiverMemory>();
        auto& River=*Era->River;
        River.Route=Focus;River.Seed=Route.Key;
        River.Centre=Route.At(A.Distance);
        River.Along=FVector::VectorPlaneProject(FVector::UpVector,River.Centre).GetSafeNormal();
        River.Across=River.Centre^River.Along;
        River.AdultsAndYoung=FMath::Min(A.Elk,Botany::Trail.Elk);
        River.PackSize=FMath::Min(A.Wolves,RangeRules.PackSize);
        River.Reset();
    }
    World.Migration->Winter=Era;
    World.AnnualView=World.Descending=false;World.Atlas=EAtlas::Routes;
    if(Thaw){World.Clear();Era->River->View(World,0.);}
    else Era->Seek(World,0.);
    return true;
}
void FWinter::Stop(AGenesis& World)
{
    World.Light=World.Migration->Winter->OriginalLight;
    World.Migration->Winter.Reset();World.PackView=false;
    World.Clear();World.TrackMigration(1.);World.Refresh();
}
void FWinter::Seek(AGenesis& World,double Cursor)
{
    const auto& R=WinterLaw;
    Phase=FMath::Clamp(Cursor,0.,1.);
    if((Phase>=1.&&Direction>0)||(Phase<=0&&Direction<0))Paused=true;
    const double Freeze=FMath::SmoothStep(R.Map,.54,Phase);
    const double Ages=FMath::SmoothStep(.54,R.Return,Phase);
    Generation=FMath::RoundToInt(Freeze*R.CoolingGenerations+Ages*(R.Generations-R.CoolingGenerations));
    OffsetC=Cooling(Generation,R.DropC);
    const int Band=FMath::RoundToInt(OffsetC/3.);
    if(Band!=PaintBand){World.Clear();PaintBand=Band;}
    const double Zoom=1.-FMath::SmoothStep(R.Leave,R.Map,Phase)+FMath::SmoothStep(R.Return,R.Land,Phase);
    WalkM=(Phase<.5?Phase:Phase-1.)*R.TourSeconds*RangeRules.WalkMps;
    World.PackView=Pack&&At(World.Follow).Wolves>0;
    World.TrackMigration(Zoom);
    if(Phase>=R.Leave&&Phase<=R.Land){
        const auto& Path=World.Migration->Tracks[World.Follow];
        const double High=FMath::Min(Path.Length()*1.52,World.OrbitHeight()*.95);
        const double Level=FMath::SmoothStep(.45,1.,1.-Zoom);
        World.Altitude=World.Requested=FMath::Min(World.Altitude,High);
        World.Axis=FMath::Lerp(World.Axis,Path.At(Path.Length()*.5),Level).GetSafeNormal();
    }
    const auto SkyNorth=FVector::VectorPlaneProject(FVector::UpVector,World.Axis).GetSafeNormal().RotateAngleAxis(World.Heading,World.Axis);
    World.Light=(World.Axis*.72+SkyNorth*.43+(World.Axis^SkyNorth)*.48).GetSafeNormal();
    World.Refresh();
}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "RenderingThread.h"
#include "UObject/UObjectArray.h"
#include "UObject/GarbageCollection.h"
// The renderer retires resources at frame boundaries. Run as a latent test
// so both scene transitions and the samples span actual engine frames.
class FRiverRetention final : public IAutomationLatentCommand
{
    TWeakObjectPtr<AGenesis> World;
    FAutomationTestBase* Test;
    TWeakPtr<Biosphere::FWinter> Epoch;
    TWeakPtr<Biosphere::FRiverMemory> Visit;
    int I=0,Stage=-1,Settle=0;
public:
    FRiverRetention(AGenesis* In,FAutomationTestBase* Owner):World(In),Test(Owner){}
    bool Update() override
    {
        using namespace Biosphere;
        if(!World.IsValid()){Test->AddError(TEXT("Lost test world"));return true;}
        if(Settle>0){--Settle;return false;}
        auto& P=*World.Get();
        Settle=3;
        switch(Stage){
        case -1:
            if(!P.InSystem)P.OpenSystem();
            P.SetDay(0.,true);P.CloseSystem(2);
            if(!Test->TestTrue(TEXT("Retention survey"),P.WatchMigration()))return true;
            P.TrackMigration(1.);P.Refresh();
            Stage=0;Settle=10;return false;
        case 0:{
            FlushRenderingCommands();
            const int Before=GUObjectArray.GetObjectArrayNumMinusAvailable();
            const bool Sweep=I==0||I==1||I==10||I==20;
            const double Begin=FPlatformTime::Seconds();
            if(Sweep)CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS,true);
            const double Ms=(FPlatformTime::Seconds()-Begin)*1000.;
            FlushRenderingCommands();
            auto SectionBytes=[](UProceduralMeshComponent* Mesh)->uint64{
                const auto* S=Mesh->GetProcMeshSection(0);
                return S?S->ProcVertexBuffer.GetAllocatedSize()+S->ProcIndexBuffer.GetAllocatedSize():0;
            };
            uint64 Idle=0;
            for(auto* Mesh:P.Pool)Idle+=SectionBytes(Mesh);
            const auto Memory=FPlatformMemory::GetStats();
            UE_LOG(LogTemp,Display,TEXT("RetentionSample visit=%d before=%d objects=%d gc_ms=%.2f components=%d tiles=%d pool=%d idle_bytes=%llu rss=%llu private=%llu"),
                I,Before,GUObjectArray.GetObjectArrayNumMinusAvailable(),Ms,P.GetComponents().Num(),P.Tiles.Num(),P.Pool.Num(),Idle,
                uint64(Memory.UsedPhysical),uint64(Memory.UsedVirtual));
            if(I==20){
                uint64 Payload=Idle;
                for(const auto& Pair:P.Tiles)Payload+=SectionBytes(Pair.Value.Mesh);
                P.OpenSystem();
                uint64 Remaining=0;
                for(auto* Mesh:P.Pool)Remaining+=SectionBytes(Mesh);
                UE_LOG(LogTemp,Display,TEXT("RetentionOrbit surface_bytes=%llu pooled_bytes=%llu components=%d"),
                    Payload,Remaining,P.Pool.Num());
                Test->TestTrue(TEXT("Orbit releases surface buffers"),Payload>0&&Remaining==0);
                P.CloseSystem(2);
                Test->TestTrue(TEXT("Regenerate terrain after pool trim"),P.WatchMigration());
                P.TrackMigration(1.);P.Refresh();
                uint64 Restored=0;
                for(const auto& Pair:P.Tiles)Restored+=SectionBytes(Pair.Value.Mesh);
                Test->TestTrue(TEXT("Landing repopulates mesh buffers"),Restored>0);
                P.OpenSystem();return true;
            }
            ++I;Stage=1;return false;
        }
        case 1:
            if(!Test->TestTrue(TEXT("Reopen thaw"),FWinter::Start(P,true)))return true;
            Epoch=P.Migration->Winter;
            Visit=P.Migration->Winter->River;
            Visit.Pin()->Divert(FMath::RoundToInt(Banks.FilmDiversion*Banks.Hz));
            break;
        case 2:Visit.Pin()->View(P,Banks.Duration);break;
        case 3:
            Visit.Pin()->Close=true;
            Visit.Pin()->View(P,Banks.FilmDiversion*.5);
            break;
        case 4:
            Visit.Pin()->Close=false;
            Visit.Pin()->View(P,Banks.Duration);
            break;
        default:
            FWinter::Stop(P);
            Test->TestFalse(TEXT("Projection released before GC"),Epoch.IsValid()||Visit.IsValid());
            Stage=0;Settle=10;return false;
        }
        ++Stage;
        return false;
    }
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWinterCheck,"Godgame.Genesis.IceAge",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FWinterCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!World||!World->Camera)return false;
    auto& P=*World;
    // The Surface test stages an unpublished survey on this same actor.
    // Give this run private survey ownership, including on early returns.
    TGuardValue<decltype(P.Ranges)> Surveys(P.Ranges,decltype(P.Ranges){});
    TGuardValue<decltype(P.Migration)> ActiveSurvey(P.Migration,decltype(P.Migration){});
    // Returning on the surface would cause Home() in the next test to publish
    // a new crossing immediately, even with an empty cache.
    const bool StartedInOrbit=P.InSystem;
    const int32 StartingWorld=P.ActiveWorld;
    ON_SCOPE_EXIT {
        if(!P.InSystem)P.OpenSystem();
        if(!StartedInOrbit)P.CloseSystem(StartingWorld);
    };
    P.Director=true;
    // Same starting calendar as a fresh --world 3 capture, regardless of startup time.
    if(P.InSystem)P.CloseSystem(-1);
    P.HasSystem=false;
    P.OpenSystem();
    P.SetDay(0.,true);
    P.CloseSystem(2);
    if(!TestTrue(TEXT("Live routes"),P.WatchMigration()))return false;
    const auto& R=WinterLaw;
    const FWinterSite Site{12,.64,0,.25},Wet{12,.64,1.8,.25},Dry{12,0.,0,.25};
    TestTrue(TEXT("Insulation buffers exposure"),Site.Exposure(-32,.8,.8,.2).Cold<Site.Exposure(-32,.1,.8,.2).Cold);
    TestTrue(TEXT("Insulation impedes cooling"),Site.Exposure(39,.8,.8,.2).Hot>Site.Exposure(39,.1,.8,.2).Hot);
    TestTrue(TEXT("Drought and floods differ"),Dry.Exposure(12,.5,.8,.2).Water>0&&Wet.Exposure(12,.5,.8,.2).Drowning>0);
    FWinter Control;
    Control.Build(P,0.);
    if(!TestTrue(TEXT("Open winter"),FWinter::Start(P)))return false;
    const auto SavedRun=P.Migration->Winter;
    auto& Run=*SavedRun;
    bool Valid=true;
    for(int G=0;G<=R.Generations;G++){
        for(int I=0;I<Run.Routes;I++){
            const auto& A=Run.History[G*Run.Routes+I];
            if(G){
                const auto& Prev=Run.History[(G-1)*Run.Routes+I];
                Valid&=(Prev.Elk||!A.Elk)&&(Prev.Wolves||!A.Wolves);
                Valid&=FMath::Abs(A.Distance-Prev.Distance)<=R.MoveKm*1000.+1.e-5;
            }
            Valid&=A.Elk>=0&&A.Elk<=P.Migration->Tracks[I].Members&&A.Wolves>=0&&FMath::IsFinite(A.Fur)&&FMath::IsFinite(A.Ruff);
            if(G==0||G==R.Generations)
                UE_LOG(LogTemp,Display,TEXT("IceRoute gen=%d index=%d key=%u elk=%d wolves=%d coat=%.4f ruff=%.4f temp=%.2f km=%.1f"),G,I,P.Migration->Tracks[I].Key,A.Elk,A.Wolves,A.Fur,A.Ruff,A.Temperature,A.TravelKm);
        }
        if(G<=R.CoolingGenerations||G%100==0){
            for(const auto* Trial:{&Control,&Run}){
                const auto& A=Trial->Totals[G];
                UE_LOG(LogTemp,Display,TEXT("IceSurvey treatment=%s gen=%d elk=%d wolves=%d fur=%.4f ruff=%.4f km=%.1f cold=%.2f heat=%.2f hunger=%.2f thirst=%.2f flood=%.2f"),
                    Trial==&Run?TEXT("glacial"):TEXT("control"),G,A.Elk,A.Wolves,A.Fur,A.Ruff,A.TravelKm,A.Cold,A.Heat,A.Hunger,A.Thirst,A.Flood);
            }
        }
    }
    TestTrue(TEXT("Control supports both trophic levels"),Control.Totals.Last().Wolves>0&&Control.Totals.Last().Elk>0);
    TestTrue(TEXT("Bounded movement and populations without resurrection"),Valid);
    const auto& Cold=Run.Totals.Last();
    const auto& Mild=Control.Totals.Last();
    TestTrue(TEXT("Cooling changes range use"),Cold.TravelKm>Mild.TravelKm);
    TestTrue(TEXT("Haven selects for insulation under cooling"),Cold.Fur>Mild.Fur&&Cold.Ruff>Mild.Ruff);
    TestTrue(TEXT("Less prey supports fewer wolves"),Cold.Elk<Mild.Elk&&Cold.Wolves<Mild.Wolves);
    TestTrue(TEXT("Identical founders"),Run.Totals[0].Elk==Control.Totals[0].Elk&&Run.Totals[0].Wolves==Control.Totals[0].Wolves);
    Run.Seek(P,1.);
    const auto EndAxis=P.Axis;
    Run.Seek(P,0.);Run.Seek(P,1.);
    TestTrue(TEXT("Rewind restores route"),EndAxis.Equals(P.Axis)&&Run.Generation==R.Generations);
    // Start a fresh projection from the restored world. The computed history
    // must agree independently of the playback cursor.
    FWinter::Stop(P);
    FWinter Repeat;
    Repeat.Build(P,R.DropC);
    bool Matches=Repeat.History.Num()==Run.History.Num();
    for(int I=0;Matches&&I<Repeat.History.Num();I++){
        const auto& A=Repeat.History[I];
        const auto& B=Run.History[I];
        Matches=A.Elk==B.Elk&&A.Wolves==B.Wolves&&A.Distance==B.Distance&&A.Fur==B.Fur&&A.Ruff==B.Ruff;
    }
    TestTrue(TEXT("Rebuilding replays every corridor"),Matches);
    TestTrue(TEXT("Return to live map"),!P.Migration->Winter);
    const double StartThaw=FPlatformTime::Seconds();
    if(!TestTrue(TEXT("Open thaw"),FWinter::Start(P,true)))return false;
    auto& Trial=*P.Migration->Winter;
    auto& Field=*Trial.River;
    UE_LOG(LogTemp,Display,TEXT("MemoryOpen ms=%.3f census_bytes=%llu"),1000.*(FPlatformTime::Seconds()-StartThaw),
        uint64(Trial.History.GetAllocatedSize()+Trial.Totals.GetAllocatedSize()));
    const int End=FMath::RoundToInt(Banks.Duration*Banks.Hz);
    const int Shift=FMath::RoundToInt(Banks.FilmDiversion*Banks.Hz);
    TestTrue(TEXT("Thaw uses glacial survivors"),Trial.Totals[R.Generations].Elk==Cold.Elk&&Trial.Totals[R.Generations].Wolves==Cold.Wolves);
    Field.Advance(End);
    TestTrue(TEXT("No diversion, no phantom discovery"),!Field.Found&&!Field.Wrong);
    const auto Original=Field.Seed;
    // Benchmark the same steps used during playback, without camera or rendering.
    // Include one-time seeking cost and the high-water mark of retained field storage.
    for(int Pass=0;Pass<3;Pass++){
        Field.Reset();Field.Divert(Shift);
        TArray<double> Forward,Reverse;
        uint64 Peak=0;
        for(int K=1;K<=End;K++){
            const double Begin=FPlatformTime::Seconds();
            Field.Advance(K);
            Forward.Add(1.e6*(FPlatformTime::Seconds()-Begin));
            uint64 Bytes=sizeof(Field)+Field.Group.GetAllocatedSize()+Field.Prints.GetAllocatedSize()+Field.Checkpoints.GetAllocatedSize();
            for(const auto& State:Field.Checkpoints)Bytes+=State.Group.GetAllocatedSize()+State.Prints.GetAllocatedSize();
            Peak=FMath::Max(Peak,Bytes);
        }
        const auto OriginalGroup=Field.Group;
        const auto OriginalWait=Field.DrySeconds;
        for(int K=End-1;K>=0;K--){
            const double Begin=FPlatformTime::Seconds();
            Field.Advance(K);
            Reverse.Add(1.e6*(FPlatformTime::Seconds()-Begin));
        }
        Field.Advance(End);
        bool Same=Field.DrySeconds==OriginalWait&&Field.Group.Num()==OriginalGroup.Num();
        for(int I=0;Same&&I<OriginalGroup.Num();I++){
            const auto& A=Field.Group[I];
            const auto& B=OriginalGroup[I];
            Same=A.Pos==B.Pos&&A.FirstNew==B.FirstNew&&A.Reserve==B.Reserve&&A.Known==B.Known;
        }
        TestTrue(TEXT("Reversing every step preserves the group"),Same);
        for(auto* Samples:{&Forward,&Reverse}){
            Samples->Sort();
            UE_LOG(LogTemp,Display,TEXT("MemoryStep pass=%d reverse=%d count=%d p50_us=%.2f p95_us=%.2f max_us=%.2f field_peak_bytes=%llu"),
                Pass,int(Samples==&Reverse),End,(*Samples)[End/2],(*Samples)[FMath::CeilToInt(.95*End)-1],Samples->Last(),Peak);
        }
    }
    int Helped=0,Imitated=0;
    for(int SeedIndex=0;SeedIndex<12;SeedIndex++){
        Field.Seed=Original+SeedIndex;
        Field.Divert(Shift);
        for(bool Sharing:{false,true}){
            Field.Social=Sharing;Field.Reset();Field.Advance(Shift-1);
            TestTrue(TEXT("No foreknowledge"),!Field.Found&&!Field.Wrong);
            Field.Advance(End);
            double WaitForWater=0;
            for(int I=0;I<Field.AdultsAndYoung;I++){
                const auto& A=Field.Group[I];
                WaitForWater+=double((A.FirstNew<0?End:A.FirstNew)-Shift)/Banks.Hz;
            }
            WaitForWater/=Field.AdultsAndYoung;
            UE_LOG(LogTemp,Display,TEXT("MemoryTrial sample=%d seed=%u share=%d range=%d elk=%d wolves=%d missed=%d found=%d calls=%d parent=%d tracks=%d dry_s=%.2f wait_s=%.3f"),
                SeedIndex,Field.Seed,int(Sharing),Field.Route+1,Field.AdultsAndYoung,Field.PackSize,Field.Wrong,Field.Found,Field.ByCall,Field.ByParent,Field.TrailSteps,Field.DrySeconds,WaitForWater);
            TestTrue(TEXT("Exploration after a dry return"),Field.Wrong>0&&Field.Found>0&&Field.First>=0&&Field.Group[Field.First].FirstNew>Shift);
            if(!Sharing)TestTrue(TEXT("No borrowed knowledge"),Field.ByCall+Field.ByParent==0);
            else {Helped+=Field.ByCall;Imitated+=Field.ByParent;}
            const auto Count=Field.Found;
            const double Wait=Field.DrySeconds;
            Field.Advance(Shift-1);Field.Advance(End);
            TestTrue(TEXT("Replay after diversion"),Count==Field.Found&&Wait==Field.DrySeconds);
        }
    }
    TestTrue(TEXT("Animals learn from calls and parents"),Helped>0&&Imitated>0);
    Field.View(P,Banks.Duration);
    Field.View(P,0.);
    TestTrue(TEXT("Rewind restores river"),!Field.Flow()&&!Field.Found);
    const auto Left=(Field.Centre-Field.Across*Banks.BankM/P.Radius()).GetSafeNormal();
    const auto Right=(Field.Centre+Field.Across*Banks.BankM/P.Radius()).GetSafeNormal();
    TestTrue(TEXT("First bed supplied"),P.Sample(Left).Freshwater());
    Field.Divert(0);
    Field.View(P,0.);
    TestTrue(TEXT("Instant diversion changes sampled water"),P.Sample(Right).Freshwater()&&!P.Sample(Left).Freshwater());
    Field.Advance(End);
    TestTrue(TEXT("No false memory on an immediate diversion"),!Field.Wrong&&Field.Found>0);
    TestTrue(TEXT("Pack followed real tracks"),!Field.PackSize||Field.TrailSteps>0);
    FWinter::Stop(P);
    if(FParse::Param(FCommandLine::Get(),TEXT("HearthProfile"))){
        ADD_LATENT_AUTOMATION_COMMAND(FRiverRetention(World,this));
    }
    return true;
}
#endif
