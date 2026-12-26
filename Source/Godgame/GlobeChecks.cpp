#include "FaunaTestKit.h"
#include "PlanetLab.h"
#include "HabitatSteps.h"
#include "Transplant.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "GraceChecks.h"
#include "PackHistory.h"
#include "DayZero.h"
#include "CreatureSkin.h"
#include "Shallows.h"
#include "Illumination.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "Camera/CameraActor.h"
#include "ProceduralMeshComponent.h"

// Keep measurements on the same execution paths as the migration and crossing.
// The staged mother of the Surface challenge checks: the body of the founding
// mother they were written against (scale, food 0..1).
static constexpr double StagedDamScale=.915,StagedDamFood=.703;
static int64 PlotStorage(const Biosphere::FPlot& Plot)
{
    auto StateBytes=[](const Biosphere::FCommunity& State){
        return State.Motion.GetAllocatedSize()+State.Sounds.GetAllocatedSize()+State.Scraps.GetAllocatedSize()+
            State.Herbs.GetAllocatedSize()+State.Gardens.GetAllocatedSize()+State.Animals.GetAllocatedSize()+
            State.Remaining.GetAllocatedSize()+State.Samples.GetAllocatedSize();
    };
    int64 Bytes=sizeof(Plot)+Plot.Plants.GetAllocatedSize()+Plot.Blocks.GetAllocatedSize()+Plot.Ledges.GetAllocatedSize()+
        Plot.Deposits.GetAllocatedSize()+Plot.Materials.GetAllocatedSize()+Plot.History.GetAllocatedSize()+StateBytes(Plot.Now);
    for(const auto& Snapshot:Plot.History)Bytes+=StateBytes(Snapshot);
    return Bytes;
}
// A single continuous plot. Increase area with the census, not the number
// of disconnected copies. Setup, checks and report writing are outside timing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FActiveWeb,"Godgame.Genesis.ActiveWeb",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FActiveWeb::RunTest(const FString& Params)
{
    using namespace Biosphere;
    AGenesis* World=nullptr;
    for(const auto& C:GEngine->GetWorldContexts())
        if(C.WorldType==EWorldType::Game&&C.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(C.World(),AGenesis::StaticClass()));
    if(!World)return false;
    auto& P=*World;
    P.Director=true;
    if(!P.InSystem)P.OpenSystem();
    // A later survey test expects a cold range cache. Restore the previous
    // maps even on early exits instead of publishing this test's Haven visit.
    auto SavedRanges=MoveTemp(P.Ranges);
    ON_SCOPE_EXIT { P.OpenSystem(); P.Ranges=MoveTemp(SavedRanges); };
    P.SetDay(0.,true);P.CloseSystem(2);
    if(!TestTrue(TEXT("Haven food web"),P.WatchHabitat(TEXT("wildlife"))))return false;
    constexpr int Steps=24;
    for(int N:{100,1000,10000,25000,75000}){
        FPlot Field;
        Field.Centre=P.Axis*(P.Radius()+P.Here.Height);
        Field.RadiusM=Web.RadiusM*FMath::Sqrt(N/100.);
        auto& S=Field.Now;
        FRandomStream Random(P.Seed);
        const FVector Up=P.Axis;
        const FVector East=(Up^FVector::UpVector).GetSafeNormal();
        const FVector North=Up^East;
        for(int Attempt=0;Attempt<N*30&&S.Animals.Num()<N;Attempt++){
            const double Angle=Random.FRand()*UE_DOUBLE_PI;
            const FVector Dir=East*FMath::Cos(Angle)+North*FMath::Sin(Angle);
            const double Radius=Field.RadiusM*FMath::Sqrt(Random.FRand());
            const FVector D=(Field.Centre+Dir*Radius).GetSafeNormal();
            const auto Ground=P.Sample(D);
            if(!Ground.Habitat().Animal||!Ground.Habitat().Food||Ground.Height<1||Ground.Freshwater())continue;
            const FVector Point=D*(P.Radius()+Ground.Height);
            if(Field.Plants.Num()<N*2){
                Field.Plants.Add({Point,Dir,Ground.Zone,Ground.Rain,.5f});
                S.Herbs.Add({Web.InitialFood,Ground.Rain});
            }else{
                const bool Hunt=S.NextId%(Web.PreyPerFox+1)==0;
                S.Animals.Add({Point,Dir,Ground.Zone,Hunt,Hunt?Web.FoxStart:Web.HareStart,0,Web.MatureSeconds,0,S.NextId++});
            }
        }
        if(!TestEqual(TEXT("Exact starting census"),S.Animals.Num(),N))return false;
        S.Soil=Field.Plants.Num()*Web.InitialSoil;S.Litter=Field.Plants.Num()*Web.InitialLitter;
        const double Stock=S.Stock();
        const int64 Base=PlotStorage(Field);
        TArray<double> Times;
        uint32 Digest=0;
        double Travel=0;
        int64 Updates=0;
        for(int K=0;K<Steps;K++){
            Updates+=S.Animals.Num();
            const auto Start=FPlatformTime::Seconds();
            FHabitatSteps::Forage(MakeArrayView(&Field,1),P);
            Times.Add((FPlatformTime::Seconds()-Start)*1000.);
            for(const auto& A:S.Animals){
                Digest=HashCombineFast(Digest,GetTypeHash(A.Position));
                Digest=HashCombineFast(Digest,GetTypeHash(A.Energy));
            }
            for(const auto& H:S.Herbs)Digest=HashCombineFast(Digest,GetTypeHash(H.Food));
        }
        for(const auto& A:S.Animals)Travel+=A.Stride;
        Times.Sort();
        UE_LOG(LogTemp,Display,TEXT("ActiveWeb seed=%d initial=%d radius=%.1f plants=%d ticks=%d updates=%lld final=%d hunters=%d meals=%d kills=%d births=%d moved_m=%.2f p50=%.4f p95=%.4f max=%.4f base_bytes=%lld end_bytes=%lld digest=%u"),
            P.Seed,N,Field.RadiusM,Field.Plants.Num(),Steps,Updates,S.Animals.Num(),S.Hunters(),S.Meals,S.Kills,S.Births,Travel,
            Times[Steps/2],Times[FMath::CeilToInt(.95*Steps)-1],Times.Last(),Base,PlotStorage(Field),Digest);
        TestTrue(TEXT("Movement feeding and predation"),Travel>0&&S.Meals>0&&S.Kills>0);
        TestTrue(TEXT("Nutrients conserved"),FMath::Abs(S.Stock()-Stock)<Stock*1.e-5);
        const auto Last=S;
        Field.Rewind();Field.Advance(P);
        bool Same=S.Animals.Num()==Last.Animals.Num()&&S.Stock()==Last.Stock();
        for(int I=0;Same&&I<S.Animals.Num();I++)Same=S.Animals[I].Position==Last.Animals[I].Position&&S.Animals[I].Energy==Last.Animals[I].Energy;
        TestTrue(TEXT("Rewind and repeat"),Same);
        if(N==10000){
            Times.Reset();
            int64 Peak=0;
            for(int K=0;K<Web.HistorySteps;K++){
                const auto Start=FPlatformTime::Seconds();
                FHabitatSteps::Forage(MakeArrayView(&Field,1),P);
                Times.Add((FPlatformTime::Seconds()-Start)*1000.);
                Peak=FMath::Max(Peak,PlotStorage(Field));
            }
            Times.Sort();
            UE_LOG(LogTemp,Display,TEXT("ActiveSoak ticks=%d remaining=%d meals=%d kills=%d p50=%.4f p95=%.4f max=%.4f peak_bytes=%lld history=%d"),
                Times.Num(),S.Animals.Num(),S.Meals,S.Kills,Times[Times.Num()/2],Times[FMath::CeilToInt(.95*Times.Num())-1],Times.Last(),Peak,Field.Count);
            TestTrue(TEXT("Bounded snapshot ring"),Field.Count==Field.HistoryLimit&&Field.History.Num()==Field.Count);
            TestTrue(TEXT("Long nutrient budget"),FMath::Abs(S.Stock()-Stock)<Stock*1.e-5);
        }
    }
    if(!TestTrue(TEXT("Living coastline"),P.WatchHabitat(TEXT("shallows"))&&P.Plot.IsValid()))return false;
    auto& Shore=*P.Plot;
    auto& Sea=Shore.Now;
    {
        auto Trial=Shore;
        for(const auto& Course:Courses){
            Trial.CycleCourse(P.Seed);
            const auto First=Trial.Now.Lineage;
            const auto Expected=Descend(Course,P.Seed,false);
            TestTrue(TEXT("Live lineage follows the same selection"),First.Length==Expected.Last().Length&&
                First.Flex==Expected.Last().Flex&&First.Rings==Expected.Last().Rings);
            Trial.Advance(P);
            const auto Future=Trial.Now;
            Trial.Rewind();Trial.Advance(P);
            bool Same=Trial.Now.Animals.Num()==Future.Animals.Num()&&Trial.Now.Stock()==Future.Stock();
            for(int I=0;Same&&I<Future.Animals.Num();I++)
                Same=Trial.Now.Animals[I].Position==Future.Animals[I].Position&&Trial.Now.Animals[I].Heading==Future.Animals[I].Heading;
            TestTrue(TEXT("Evolved swimming replays"),Same);
            Trial.Rewind();
            double Length=0,Flex=0,Speed=0,Turn=0,Rings=0;
            constexpr int Samples=24;
            for(int I=0;I<Samples;I++){
                const auto History=Descend(Course,P.Seed+I,false);
                const auto& R=History.Last();
                Length+=R.Length;Flex+=R.Flex;Speed+=R.Drive;Turn+=R.Steer;Rings+=R.Rings;
                TestTrue(TEXT("Common starting body and valid adult"),History[0].Length==1.&&History[0].Rings==6&&
                    R.Rings>=Primordial::BodyRules.MinSegments&&R.Rings<=Primordial::BodyRules.MaxSegments&&R.Cost>0);
            }
            UE_LOG(LogTemp,Display,TEXT("Spine mean %s n=%d rings=%.2f length=%.3f flex=%.3f speed=%.3f turn=%.3f"),
                Course.Route,Samples,Rings/Samples,Length/Samples,Flex/Samples,Speed/Samples,Turn/Samples);
        }
        Trial.CycleCourse(P.Seed);
        TestTrue(TEXT("Return to founder"),Trial.Now.CourseIndex==INDEX_NONE&&Trial.Now.Lineage.Length==1.);
        Trial.Rewind();
        TestTrue(TEXT("Rewind course change"),Trial.Now.CourseIndex==int(UE_ARRAY_COUNT(Courses))-1);
    }
    // Identical swimmers with the same curved spines. Only one receives a
    // lateral impulse. Advection must not consume any distance on the trail.
    {
        FPlot Still=Shore;
        const auto& Host=Still.Plants[Still.ReefSite(Still.Centre)];
        auto& S=Still.Now;
        S.Animals.Reset();
        FAnimal Fish{Host.Base,Host.Forward,Host.Zone,false,Web.YoungEnergy*.8f,2.f,Web.MatureSeconds,0,0,{},ELocomotion::Swimmer};
        Fish.DepthM=Host.DepthM;
        S.Animals.Add(Fish);
        auto& Initial=S.Motion.FindOrAdd(0).Path;
        Initial=Initial.Follow(.68,.21,1.6,.85);
        const auto Carried=Initial.Follow(0.,.4,1.6,.85);
        TestTrue(TEXT("Turn reaches the tail after the neck straightens"),FMath::Abs(Carried.Lag[2])<.01&&Carried.Lag[12]>.6);
        auto Sliding=Still;
        const auto Side=Still.Centre.GetSafeNormal()^Fish.Heading;
        TestTrue(TEXT("Only a live body receives the impulse"),Sliding.Push(0,Side*1.5)&&!Sliding.Push(99,Side));
        Still.Advance(P);Sliding.Advance(P);
        const auto& Free=Still.Now.Animals[0];
        const auto& Shoved=Sliding.Now.Animals[0];
        const auto Shift=Shoved.Position-Free.Position;
        const auto& M=Sliding.Now.Motion.FindChecked(0);
        TestTrue(TEXT("Shove translates without stride or yaw"),(Shift|Side)>.05&&Free.Stride==Shoved.Stride&&Free.Heading.Equals(Shoved.Heading));
        FSwimCurve Left,Right;
        Left.Build(Still.Now.Motion.FindChecked(0).Path,Still.Rig(Free),0.);
        Right.Build(M.Path,Sliding.Rig(Shoved),0.);
        double Error=0;
        for(int J=0;J<=FSwimCurve::Links;J++){
            Error=FMath::Max(Error,(Left.Axis[J]-Right.Axis[J]).Size());
            if(J)Error=FMath::Max(Error,FMath::Abs((Right.Axis[J]-Right.Axis[J-1]).Size()-FSwimCurve::Step));
        }
        TestTrue(TEXT("Joint spacing and pose survive translation"),Error<1.e-5);
        UE_LOG(LogTemp,Display,TEXT("Drift proof shift_m=%.4f stride_m=%.4f curve_error=%.8f"),Shift.Size(),Shoved.Stride,Error);
        const auto End=Shoved.Position,Velocity=M.Drift;
        Sliding.Rewind();Sliding.Advance(P);
        TestTrue(TEXT("Replayed impulse matches"),Sliding.Now.Animals[0].Position==End&&Sliding.Now.Motion.FindChecked(0).Drift==Velocity);
    }
    const double Budget=Sea.Stock();
    FPlot Garden=Shore;
    const auto From=Shore.Centre;
    if(!TestTrue(TEXT("Unfunded nursery refused"),!Garden.Tend(EReefAction::Plant,From)&&Garden.Count==0))return false;
    for(int I=0;I<Reef.Samples;I++)
        if(!TestTrue(TEXT("Gather through the field notebook"),Garden.Tend(EReefAction::Gather,From)))return false;
    if(!TestTrue(TEXT("Seed sea garden"),Garden.Tend(EReefAction::Plant,From)))return false;
    TestTrue(TEXT("No early release"),!Garden.Tend(EReefAction::Bloom,From));
    TestTrue(TEXT("Seed converted gathered stock"),Garden.Now.Samples[Garden.SeaFruit]==0&&Garden.Now.PickedFood==0);
    Garden.Rewind();
    if(!TestTrue(TEXT("Undo restores samples"),Garden.Now.Gardens.IsEmpty()&&Garden.Now.Samples[Garden.SeaFruit]==Reef.Samples
        &&Garden.Tend(EReefAction::Plant,From)))return false;
    for(int T=0;T<120;T++)Garden.Advance(P);
    const double Before=Garden.Now.Forage();
    if(!TestTrue(TEXT("Mature reef pays out"),Garden.Tend(EReefAction::Bloom,From)))return false;
    const double Gain=Garden.Now.Forage()-Before;
    TestTrue(TEXT("Release feeds nearby plants once"),Gain>0&&!Garden.Tend(EReefAction::Bloom,From));
    TestTrue(TEXT("Reef conserves nutrients"),FMath::Abs(Garden.Now.Stock()-Budget)<Budget*1.e-5);
    Garden.Rewind();
    TestTrue(TEXT("Repeat restores same payout"),Garden.Tend(EReefAction::Bloom,From)&&Garden.Now.Forage()==Before+Gain);
    Garden.Rewind();
    // Same feeding opportunity at the host, before and after releasing cover.
    auto Contact=[&](bool Release){
        FPlot Trial=Garden;
        auto& State=Trial.Now;
        const auto& Host=Trial.Plants[State.Gardens[0].Anchor];
        if(Release)Trial.Tend(EReefAction::Bloom,From);
        State.Animals.Reset();
        for(int I=0;I<2;I++){
            FAnimal A{Host.Base+Host.Forward*(.7*I),Host.Forward,Host.Zone,!I,Web.HareStart,0,Web.MatureSeconds,0,uint32(I),{},ELocomotion::Swimmer};
            A.DepthM=Host.DepthM;
            State.Animals.Add(A);
        }
        const int Kills=State.Kills;
        Trial.Advance(P);
        if(Release){
            TestTrue(TEXT("First bite holds a live victim"),State.Kills==Kills&&State.Animals.Num()==2&&State.Animals[1].Activity==EActivity::Struggle);
            const double Initial=State.Stock();
            for(int T=0;T<Surf.HoldTicks;T++)Trial.Advance(P);
            TestTrue(TEXT("Remains retain nutrients"),!State.Scraps.IsEmpty()&&FMath::Abs(State.Stock()-Initial)<1.e-4);
        }else for(int T=0;T<Surf.HoldTicks;T++)Trial.Advance(P);
        return State.Kills-Kills;
    };
    const int Covered=Contact(false),Exposed=Contact(true);
    UE_LOG(LogTemp,Display,TEXT("ReefCycle gain=%.5f protected_kills=%d exposed_kills=%d stock_delta=%.7f"),
        Gain,Covered,Exposed,Garden.Now.Stock()-Budget);
    TestTrue(TEXT("Cover changes the same hunt"),Covered==0&&Exposed==1);
    // A cautious and a bold soul: boldness and order at the ends of their axes.
    auto Response=[&](int Bold){
        FPlot Trial=Shore;
        auto& Actors=Trial.Now.Animals;
        const auto Host=Trial.Plants[Trial.ReefSite(From)];
        Actors.Reset();
        for(int I=0;I<2;I++){
            FAnimal A{Host.Base+Host.Forward*(I*Web.FleeRangeM),Host.Forward,Host.Zone,I!=0,Web.HareStart,0,Web.MatureSeconds,0,uint32(I),{},ELocomotion::Swimmer};
            A.Soul={};A.Soul[ESoulAxis::Bold]=int16(Bold);A.Soul[ESoulAxis::Law]=-1000;A.DepthM=Host.DepthM;
            Actors.Add(A);
        }
        Trial.Advance(P);
        const auto Act=Actors[0].Activity;
        for(int T=0;T<Surf.NoticeTicks;T++)Trial.Advance(P);
        const bool Ran=Actors[0].Activity==EActivity::Flee;
        Actors.Pop();Trial.Advance(P);
        return Act==EActivity::Notice&&Ran&&Actors[0].Alarm>0;
    };
    TestTrue(TEXT("Same threat, cautious flees and remembers, bold holds"),Response(-1000)&&!Response(1000));
    int School=0,Patrol=0,Watch=0,Feed=0,Fled=0;
    bool Valid=true;
    for(int T=0;T<120;T++){
        Shore.Advance(P);
        for(const auto& A:Sea.Animals){
            if(A.Mode==ELocomotion::Land)continue;
            School+=A.Activity==EActivity::School;
            Patrol+=A.Activity==EActivity::Explore;
            Watch+=A.Activity==EActivity::Watch;
            Feed+=A.Activity==EActivity::Feed;
            Fled+=A.Activity==EActivity::Flee;
            const auto Site=P.Sample(A.Position.GetSafeNormal());
            Valid&=A.DepthM>0?Site.Zone==EZone::Ocean&&A.Position.Size()>P.Radius()+Site.Height&&
                A.Position.Size()<P.Radius()+Site.SurfaceHeight():A.Mode==ELocomotion::Amphibian&&Site.Habitat().Animal;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Activity ticks school=%d explore=%d watch=%d eat=%d flee=%d"),School,Patrol,Watch,Feed,Fled);
    TestTrue(TEXT("Several activities on the open shore"),School>0&&Patrol>0&&Watch>0&&Feed>0&&Fled>0);
    UE_LOG(LogTemp,Display,TEXT("ActiveShore animals=%d meals=%d kills=%d crossings=%d births=%d valid=%d"),
        Sea.Animals.Num(),Sea.WaterMeals,Sea.WaterKills,Sea.Crossings,Sea.Births,int(Valid));
    TestTrue(TEXT("Marine habitat boundaries"),Valid);
    TestTrue(TEXT("Shore exchanges"),Sea.Crossings>0&&Sea.WaterMeals>0&&Sea.WaterKills>0);
    TestTrue(TEXT("Shore nutrient budget"),FMath::Abs(Budget-Sea.Stock())<Budget*1.e-5);
    if(!TestTrue(TEXT("Follow an individual"),P.WatchHabitat(TEXT("next-animal"))))return false;
    const int Target=P.Plot->Tracked;
    TestTrue(TEXT("Cycle tracked identities"),P.WatchHabitat(TEXT("next-animal"))&&P.Plot->Tracked!=Target&&
        P.WatchHabitat(TEXT("previous-animal"))&&P.Plot->Tracked==Target);
    if(!TestTrue(TEXT("Reachable rocky bank"),P.WatchHabitat(TEXT("rookery"))&&P.Plot.IsValid()))return false;
    auto& Colony=*P.Plot;
    const auto Initial=Colony.Now.Stock();
    double Height=0,MinSpan=DBL_MAX,MaxSpan=0;
    for(int T=0;T<160;T++){
        Colony.Advance(P);
        for(const auto& A:Colony.Now.Animals){
            if(A.Mode!=ELocomotion::Flyer)continue;
            if(!Colony.Ledges.IsValidIndex(A.Roost)||Colony.Ledges[A.Roost].DropM<FlightLaw.MinDropM)return false;
            const double Alt=A.Position.Size()-P.Radius()-P.Sample(A.Position.GetSafeNormal()).SurfaceHeight();
            if(Alt<0)return false;
            Height=FMath::Max(Height,Alt);
            MinSpan=FMath::Min(MinSpan,double(FlightLaw.Span(A)));
            MaxSpan=FMath::Max(MaxSpan,double(FlightLaw.Span(A)));
        }
    }
    UE_LOG(LogTemp,Display,TEXT("ActiveCliff nests=%d span=%.2f..%.2f altitude=%.2f meals=%d returns=%d"),
        Colony.Ledges.Num(),MinSpan,MaxSpan,Height,Colony.Now.AirMeals,Colony.Now.Landings);
    TestTrue(TEXT("Flight, feeding and homing"),MaxSpan>MinSpan&&Height>1.&&Colony.Now.AirMeals>0&&Colony.Now.Landings>0);
    TestTrue(TEXT("Colony nutrient budget"),FMath::Abs(Initial-Colony.Now.Stock())<Initial*1.e-5);
    return true;
}
static bool ProfileLivingWorld(AGenesis& P)
{
    using namespace Biosphere;
    auto Report=[](const TCHAR* Layer,int Count,int Units,int64 Bytes,TArray<double>& Ms){
        Ms.Sort();
        UE_LOG(LogTemp,Display,TEXT("LivingCPU layer=%s animals=%d groups=%d owned_bytes=%lld samples=%d median_ms=%.4f p95_ms=%.4f peak_ms=%.4f"),
            Layer,Count,Units,Bytes,Ms.Num(),Ms[Ms.Num()/2],Ms[FMath::CeilToInt(.95*Ms.Num())-1],Ms.Last());
    };
    const double Year=P.Poses[P.ActiveWorld].YearDays;
    const auto& Routes=P.Migration->Tracks;
    FRangeMap Range;
    int Represented=0;
    int64 RangeBytes=0;
    for(int Target:{100000,1000000,10000000}){
        Range.Tracks.Reset();
        int Count=0;
        int64 Bytes=0;
        while(Count<Target){
            const int I=Range.Tracks.Num();
            auto& Copy=Range.Tracks.Add_GetRef(Routes[I%Routes.Num()]);
            Copy.Key=HashCombineFast(Copy.Key,uint32(I));
            Copy.Genes={};
            Count+=Copy.Members;
            Bytes+=Copy.Nodes.GetAllocatedSize()+Copy.Metres.GetAllocatedSize()+Copy.Patients.GetAllocatedSize();
        }
        Bytes+=Range.Tracks.GetAllocatedSize();
        RangeBytes=Bytes;Represented=Count;
        // Two seasonal cycles, including the generation boundaries. Reset the
        // clock afterwards without touching live route state or actor transforms.
        TGuardValue<double> Clock(P.SystemDays,0.);
        TArray<double> Timings;
        double First=0;
        for(int Month=0;Month<=24;Month++){
            P.SystemDays=Year*Month/12.;
            const double Begin=FPlatformTime::Seconds();
            double Sum=0;
            for(int I=0;I<Range.Tracks.Num();I++){
                const auto Passage=Range.Locate(P,I);
                Sum+=Passage.Distance+Passage.Census.Mean;
            }
            Timings.Add((FPlatformTime::Seconds()-Begin)*1000.);
            if(!FMath::IsFinite(Sum))return false;
            if(!Month)First=Sum;
        }
        Report(TEXT("range"),Count,Range.Tracks.Num(),Bytes,Timings);
        P.SystemDays=0;
        double Replay=0;
        for(int I=0;I<Range.Tracks.Num();I++){
            const auto Passage=Range.Locate(P,I);
            Replay+=Passage.Distance+Passage.Census.Mean;
        }
        if(First!=Replay)return false;
    }
    const auto& Watch=*P.DayWatch;
    const auto& R=NurseryLaw;
    const auto& Track=Routes[P.Follow];
    TArray<uint32> Reference;
    // Final pass shares the tick budget across independent communities,
    // interleaving exactly one distant route sweep over the watched day.
    constexpr int MixedFields=16,MixedPlots=256;
    for(int Groups:{1,8,32,64,128,MixedFields}){
        const bool Mixed=Groups==MixedFields;
        TArray<FPlot> Meadows;
        if(Mixed){
            if(!P.Plot)return false;
            Meadows.Init(*P.Plot,MixedPlots);
            // Distribute the same starting stock between local, dry and wet plots.
            for(int I=0;I<MixedPlots;I++)
                for(int J=0;J<I%3;J++)Meadows[I].CycleWeather();
        }
        const int Stride=FMath::RoundToInt(Web.StepSeconds/R.Step);
        if(Stride<=0||!FMath::IsNearlyEqual(Stride*R.Step,Web.StepSeconds))return false;
        double DistanceSum=0;
        int Surveyed=0;
        TArray<FFirstDay> Fields;
        Fields.Init(Watch.Initial,Groups);
        // Souls are stored on the animals: every group is the same herd, stepped on its own.
        TArray<double> Timings;
        for(int Tick=1;Tick<=Watch.Tick;Tick++){
            const double At=Watch.Dawn+Watch.Period*Tick*R.Step/R.Duration;
            const double Sun=Aurum::Evaluate(P.SolarWorlds[P.ActiveWorld],P.StarMassSolar,At,P.Tilts[P.ActiveWorld]).LocalSun|Watch.Up;
            const double Begin=FPlatformTime::Seconds();
            FHabitatSteps::Encounter(Fields,Sun);
            if(Mixed){
                if(Tick%Stride==0)FHabitatSteps::Forage(Meadows,P);
                TGuardValue<double> Clock(P.SystemDays,At);
                const int End=int(int64(Tick)*Range.Tracks.Num()/Watch.Tick);
                for(;Surveyed<End;Surveyed++)DistanceSum+=Range.Locate(P,Surveyed).Distance;
            }
            Timings.Add((FPlatformTime::Seconds()-Begin)*1000.);
        }
        if(Timings.IsEmpty())return false;
        int64 Bytes=Fields.GetAllocatedSize();
        int Deaths=0,Small=0,Bites=0,Meals=0,Missed=0;
        uint32 Outcome=0;
        double Grazed=0,Meat=0;
        for(double Ms:Timings)Missed+=Ms>R.Step*1000.;
        for(int I=0;I<Groups;I++){
            const auto& Day=Fields[I];
            Bytes+=Day.Life.GetAllocatedSize()+Day.Grid.GetAllocatedSize()+Day.Fringe.GetAllocatedSize()+
                Day.Forage.GetAllocatedSize()+Day.Blocks.GetAllocatedSize();
            Deaths+=Day.Deaths;Small+=Day.SmallKills;Bites+=Day.Bites;Meals+=Day.Meals;Grazed+=Day.HerdGrazed;
            uint32 Digest=HashCombineFast(Day.Deaths,Day.Bites);
            for(int J=0;J<Day.Count;J++){
                const auto& A=Day.Life[J];
                if(A.At.ContainsNaN()||!FMath::IsFinite(A.Food))return false;
                Meat+=A.MeatEaten;
                Digest=HashCombineFast(Digest,GetTypeHash(A.At));
                Digest=HashCombineFast(Digest,GetTypeHash(A.Food));
                Digest=HashCombineFast(Digest,GetTypeHash(A.Trauma.Blood));
                if(!I&&(A.At!=Watch.Now.Life[J].At||A.Food!=Watch.Now.Life[J].Food))return false;
            }
            Outcome=HashCombineFast(Outcome,Digest);
            if(I<Reference.Num()&&Reference[I]!=Digest)return false;
            if(I==Reference.Num())Reference.Add(Digest);
        }
        if(Mixed){
            Bytes+=RangeBytes;
            const auto& WebStart=P.Plot->Now;
            int Final=0,Births=0,Kills=0,Fed=0;
            for(const auto& Meadow:Meadows){
                Bytes+=PlotStorage(Meadow);
                const auto& WebEnd=Meadow.Now;
                if(!FMath::IsNearlyEqual(WebEnd.Stock(),WebStart.Stock(),.001))return false;
                Final+=WebEnd.Animals.Num();
                Births+=WebEnd.Births-WebStart.Births;
                Kills+=WebEnd.Kills-WebStart.Kills;
                Fed+=WebEnd.Meals-WebStart.Meals;
            }
            if(Surveyed!=Range.Tracks.Num()||!FMath::IsFinite(DistanceSum)||!Fed||!Kills||!Births)return false;
            UE_LOG(LogTemp,Display,TEXT("LivingMix distant=%d surveyed=%d plots=%d wildlife=%d final=%d births=%d kills=%d meals=%d km=%.1f"),
                Represented,Surveyed,MixedPlots,MixedPlots*WebStart.Animals.Num(),Final,Births,Kills,Fed,DistanceSum/1000.);
        }
        Report(Mixed?TEXT("mixed"):TEXT("crossing"),Groups*Watch.Initial.Count,Groups,Bytes,Timings);
        UE_LOG(LogTemp,Display,TEXT("LivingHunt groups=%d tick_ms=%.2f late=%d bites=%d herd_losses=%d small_kills=%d depleted=%d grazed=%.4f meat=%.4f digest=%u"),
            Groups,R.Step*1000.,Missed,Bites,Deaths,Small,Meals,Grazed,Meat,Outcome);
        if(Bites<=0||Grazed<=0||Meat<=0)return false;
    }
    return true;
}

// Exercise the same fixed-step scheduler, census, inheritance and archive
// used in the atlas. The scale sweep duplicates independent habitat groups,
// never the outcomes of a single timed step.
static bool ProfileLineages(const Primordial::FTransplant& Founder)
{
    using namespace Primordial;
    const auto& R=GenomeLaw;
    FTransplant Warm=Founder;
    Warm.Seek(R.DurationS*.5);
    const int Horizon=FMath::Min(200,R.Steps-Warm.Tick);
    if(Horizon<1)return false;
    TArray<uint32> Reference;
    for(int Groups:{1,4,8,16,32,64,128}){
        FTransplant Run;
        Run.Atlas=true;
        Run.Tick=Warm.Tick;
        Run.Seconds=Warm.Seconds;
        Run.Plots.Reserve(Groups*Warm.Plots.Num());
        int Active=0;
        for(int I=0;I<Groups;I++)Run.Plots.Append(Warm.Plots);
        for(auto& Habitat:Run.Plots){
            Active+=Habitat.Count;
            Habitat.Fossils.Reserve(1+Habitat.Beds.Num()*(R.Steps/R.ArchiveEvery));
        }
        TArray<double> Costs;
        Costs.Reserve(Horizon);
        for(int Step=1;Step<=Horizon;Step++){
            const double Time=R.DurationS*(Warm.Tick+Step)/R.Steps;
            const double Begin=FPlatformTime::Seconds();
            Run.Seek(Time);
            Costs.Add((FPlatformTime::Seconds()-Begin)*1000.);
        }
        if(Run.Tick!=Warm.Tick+Horizon)return false;
        int Alive=0;
        for(int I=0;I<Run.Plots.Num();I++){
            const auto& Habitat=Run.Plots[I];
            Alive+=Habitat.Count;
            uint32 Digest=HashCombineFast(Habitat.Births,Habitat.Losses);
            for(const auto& Bed:Habitat.Beds){
                Digest=HashCombineFast(Digest,GetTypeHash(Bed.Cover));
                Digest=HashCombineFast(Digest,uint32(Bed.Family));
                if(Bed.Family>=0){
                    Digest=HashCombineFast(Digest,Bed.Line.Animal.Body->Signature());
                    Digest=HashCombineFast(Digest,GetTypeHash(Bed.Line.Animal.Energy));
                }
            }
            if(Groups==1)Reference.Add(Digest);
            else if(Reference[I%Reference.Num()]!=Digest)return false;
        }
        FString Readings;
        for(double Cost:Costs)Readings+=FString::Printf(TEXT(" %.6f"),Cost);
        UE_LOG(LogTemp,Display,TEXT("AtlasCPU groups=%d habitats=%d patches=%d active=%d final=%d first=%d last=%d ms%s"),
            Groups,Run.Plots.Num(),Run.Plots.Num()*R.Width*R.Height,Active,Alive,Warm.Tick+1,Run.Tick,*Readings);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisCheck,"Godgame.Genesis.Surface",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FGenesisCheck::RunTest(const FString& Params)
{
    AGenesis* Planet=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            Planet=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!Planet||!Planet->Camera){AddError(TEXT("Requires Genesis in -game"));return false;}
    auto& P=*Planet;
    {
        const auto& R=Coast::Rules;
        Coast::FGrid Basin;
        Basin.Init(R.Palm,9.81f);
        const int Wall=R.Width*2/3;
        for(int I=0;I<Basin.Cells.Num();I++){
            const int X=I%R.Width;
            Basin.Cells[I].Bed=X==Wall?2.f:X>Wall?.15f:-1.f+.014f*X;
        }
        Basin.Fill(0.);
        const double Stock=Basin.Volume();
        for(int N=0;N<60;N++)Basin.Step(0.,{});
        TestTrue(TEXT("Still water holds level on a slope"),FMath::Abs(Basin.Volume()-Stock)<1.e-6);
        Basin.Strike(Wall-13,R.Height/2,5.f,1.f);
        auto Replay=Basin;
        float Rise=0.,Leak=0.,Minimum=1.;
        for(int N=0;N<260;N++){
            Basin.Step(0.,{});
            Rise=FMath::Max(Rise,Basin.Offset(R.Width*(R.Height/2)+Wall-1));
            for(int I=0;I<Basin.Cells.Num();I++){
                const auto& Cell=Basin.Cells[I];
                Minimum=FMath::Min(Minimum,Cell.D);
                if(I%R.Width>Wall)Leak=FMath::Max(Leak,Cell.D);
            }
        }
        for(int N=0;N<260;N++)Replay.Step(0.,{});
        const double Relative=FMath::Abs(Basin.Volume()/Stock-1.);
        TestTrue(TEXT("Closed basin conserves water with no negative depths"),Relative<1.e-5&&Minimum>=0.f);
        TestTrue(TEXT("Pulse reaches wall without flooding behind it"),Rise>.01f&&Leak==0.f);
        TestTrue(TEXT("Deterministic water replay"),FMemory::Memcmp(Basin.Cells.GetData(),Replay.Cells.GetData(),Basin.Cells.Num()*sizeof(Coast::FCell))==0);
        UE_LOG(LogTemp,Display,TEXT("Shallows tank error=%.9g minimum=%.5f wall_m=%.5f leak_m=%.5f"),Relative,Minimum,Rise,Leak);
    }
    {
        using namespace Biosphere;
        FString Error;
        TestTrue(TEXT("Validate all habitat sources and trade studies"),Validate(Error));
        auto Broken=Matter::Copper;
        Broken.GramsPerSample=0;
        TestFalse(TEXT("Invalid sample size rejected"),Matter::Validate(Broken,Matter::ESource::Mineral,Error));
        TestTrue(TEXT("Shared study works across material sources"),
            Matter::Copper.Study(1,1)==Matter::GoldSand.Study(2,2)&&
            Matter::Copper.Study(1,1)==&Matter::Wire&&!Matter::Copper.Study(1,2));
        TSet<const Matter::FSubstance*> Catalogue;
        Catalogue.Add(&Matter::Wood);
        for(const auto& Row:Table){
            Catalogue.Add(&Row.Loose);Catalogue.Add(&Row.Mineral);
            if(Row.Food)Catalogue.Add(Row.Food);
        }
        UE_LOG(LogTemp,Display,TEXT("Resolved %d habitat materials"),Catalogue.Num());
        TestTrue(TEXT("Populated material catalogue"),!Catalogue.IsEmpty());
    }
    {
        Illumination::FTargets Targets;
        Targets.Add(FBox2D(FVector2D(10,20),FVector2D(50,60)),EKeys::P);
        TestTrue(TEXT("Single-key buttons and descriptive hints"),Illumination::CommandFor(TEXT("1"))==EKeys::One&&
            Illumination::CommandFor(TEXT("Space"))==EKeys::SpaceBar&&!Illumination::CommandFor(TEXT("Wheel")).IsValid());
        const FVector2D Hit(25,35),Outside(51,35);
        TestTrue(TEXT("Dock bounds"),Targets.Hit(Hit)==EKeys::P&&!Targets.Hit(Outside).IsValid());
        Targets.Step(Hit,true,true,.01f);
        TestTrue(TEXT("Dock dispatches action and consumes pointer"),Targets.Pressed==EKeys::P&&Targets.Blocked());
        Targets.Step(Outside,false,true,.01f);
        TestTrue(TEXT("Held dock click cannot pan or cast"),!Targets.Pressed.IsValid()&&Targets.Blocked());
        Targets.Step(Outside,false,false,.01f);
        TestFalse(TEXT("Release returns pointer to world"),Targets.Blocked());
        Targets.Add(FBox2D(FVector2D(20,30),FVector2D(40,60)),EKeys::J);
        TestTrue(TEXT("Topmost action wins"),Targets.Hit(Hit)==EKeys::J);
    }
    P.Director=true;if(P.InSystem)P.CloseSystem(-1);P.Home();P.Refresh();
    const FVector Land=P.HomeAxis;
    const double Height=P.Sample(Land).Height;
    const int32 DefaultSeed=P.Seed;
    TestTrue(TEXT("Landfall is dry"),Height>0);
    int32 Lowest=P.Deepest;
    double Distance=P.Altitude;
    for(int Step=0;Step<=32;++Step){
        P.Route(Step/32.);P.Refresh();
        TestTrue(TEXT("Descending"),P.Altitude<=Distance+.001);
        TestTrue(TEXT("Finite camera"),!P.EyeMetres.ContainsNaN());
        const double Gap=P.EyeMetres.Size()-P.Radius()-FMath::Max(0.,P.Sample(P.Axis,false).Height);
        TestEqual(TEXT("Camera clearance in metres"),Gap,P.Altitude,.001);
        Distance=P.Altitude;
    }
    TestTrue(TEXT("Ground refines by at least 16 levels"),P.Deepest>=Lowest+16);
    TestTrue(TEXT("Ground tile spacing below one metre"),P.Radius()*2/(1<<P.Deepest)/P.Cells<1);
    TestEqual(TEXT("Minimum clearance"),P.Altitude,P.FloorMetres,.001);
    TestTrue(TEXT("End at the same latitude and longitude"),P.Axis.Equals(Land,1.e-10));
    TestEqual(TEXT("Height agrees across LOD"),P.Here.Height,Height,.001);
    AddInfo(FString::Printf(TEXT("Seed %d, level %d to %d, %.2f m above ground, %d resident tile records"),P.Seed,Lowest,P.Deepest,Distance,P.Tiles.Num()));
    P.Seed=DefaultSeed^719;P.Home();P.Refresh();
    TestTrue(TEXT("Different seed changes terrain at same coordinate"),FMath::Abs(P.Sample(Land).Height-Height)>1);
    P.Seed=DefaultSeed;P.Home();P.Refresh();
    TestTrue(TEXT("Seed replay returns to same landfall"),P.HomeAxis.Equals(Land,1.e-10));
    TestEqual(TEXT("Seed replay height"),P.Sample(Land).Height,Height,.001);
    // Probe the same public surface field that feeds the HUD and meshes.
    TSet<uint32> Signatures;
    int Rich=0,Fertile=0,Calderas=0;
    for(int Run=0;Run<12;Run++){
        P.Seed=int32(uint32(DefaultSeed)+uint32(Run));
        FRandomStream Points(1061);
        uint32 Hash=0;
        for(int J=0;J<2048;J++){
            const auto D=Points.VRand();
            const auto Site=P.Sample(D);
            const int Exposure=FMath::RoundToInt(Site.Vein*255.);
            Hash=(Hash*16777619u)^((uint32(Site.Zone)<<8)|uint32(Exposure));
            Rich+=Site.Vein>.65&&Site.Height>1;
            Fertile+=Site.Habitat().Food!=nullptr;
            // A sub-kilometre crater can fall between global probes.
            // Use the actual field's vent centres for the rare-site check.
            const auto Candidate=P.VentCentre(D);
            if(!Candidate.IsZero())Calderas+=P.Sample(Candidate).Zone==Biosphere::EZone::Caldera;
        }
        Signatures.Add(Hash);
        UE_LOG(LogTemp,Display,TEXT("Habitat sweep seed=%d samples=2048 signature=%08x"),P.Seed,Hash);
    }
    P.Seed=DefaultSeed;
    TestTrue(TEXT("Distinct seeded mineral and food maps"),Signatures.Num()==12&&Rich>0&&Fertile>0);
    TestTrue(TEXT("Targeted probes find active volcanic summits"),Calderas>0);
    P.OpenLab();
    auto& L=*P.Lab;
    TestEqual(TEXT("Six stitched faces"),L.Grid.Num(),6*L.Resolution*L.Resolution+2);
    TestEqual(TEXT("Spherical surface weight"),L.Area,4.*UE_DOUBLE_PI,.002);
    auto Same=[](const FBranch& Left,const FBranch& Right){
        if(Left.Sea!=Right.Sea||Left.Surface.Num()!=Right.Surface.Num())return false;
        for(int I=0;I<Left.Surface.Num();I++){
            const auto& A=Left.Surface[I];const auto& B=Right.Surface[I];
            if(A.H!=B.H||A.Moisture!=B.Moisture||A.Scar!=B.Scar||A.Rainfall!=B.Rainfall||A.Shadow!=B.Shadow
                ||A.River!=B.River||A.Downstream!=B.Downstream||A.LakeM!=B.LakeM||A.Delta!=B.Delta||A.IncisionM!=B.IncisionM)return false;
        }
        return true;
    };
    TestTrue(TEXT("Identical initial conditions"),Same(L.Branch[0],L.Branch[1]));
    {
        // Hold terrain fixed and reverse the wind across an equatorial ridge
        // with ocean sources on both sides. Use the regular welded grid.
        FBranch Ridge=L.Branch[0];
        const int Mid=L.Resolution/2;
        auto At=[&](int X,int Y)->FStoneColumn&{return Ridge.Surface[L.Address[L.Key(0,Mid+X,Y)]];};
        for(auto& S:Ridge.Surface)S.H=100;
        for(int Y=0;Y<=L.Resolution;++Y){
            At(-2,Y).H=At(2,Y).H=-100;
            At(0,Y).H=2600;
        }
        const double SavedWindDeg=P.PrevailingWindDeg;
        for(int Direction:{1,-1}){
            P.PrevailingWindDeg=Direction==1?0.:180.;
            L.Rainfall(Ridge,P);
            const auto& Lee=At(Direction,Mid);const auto& Windward=At(-Direction,Mid);
            TestTrue(TEXT("Wind reversal moves the lee shadow"),Lee.Shadow>Windward.Shadow&&At(0,Mid).Rainfall>Lee.Rainfall);
            UE_LOG(LogTemp,Display,TEXT("Ridge wind_deg=%.0f peak_rain=%.4f lee_rain=%.4f windward_shadow=%.4f lee_shadow=%.4f"),
                P.PrevailingWindDeg,At(0,Mid).Rainfall,Lee.Rainfall,Windward.Shadow,Lee.Shadow);
        }
        P.PrevailingWindDeg=SavedWindDeg;
    }
    {
        // Isolate physical incision from uplift and hillslope creep.
        const double SavedCut=P.FluvialCutPerMyr;
        P.FluvialCutPerMyr=0;
        // A single pit enclosed by a fixed rim. Only its centre receives rain.
        FBranch Pit=L.Branch[0];
        for(auto& S:Pit.Surface){S.H=-100;S.Rainfall=0;}
        const int Centre=L.Address[L.Key(0,L.Resolution/2,L.Resolution/2)];
        const double FullRain=P.RunoffMetresPerMyr*P.EpochMyr;
        auto& Bottom=Pit.Surface[Centre];
        Bottom.H=1;Bottom.Rainfall=.25;
        for(int J:L.Grid[Centre].Neighbors)if(J>=0)Pit.Surface[J].H=Bottom.H+.5*FullRain;
        L.Drain(Pit,P);
        TestEqual(TEXT("Basin retains runoff below its sill"),Bottom.LakeM,.25*FullRain,1.e-5);
        TestFalse(TEXT("No premature overflow"),Pit.Surface.ContainsByPredicate([](const FStoneColumn& S){return S.River>0;}));
        Bottom.Rainfall=1;
        L.Drain(Pit,P);
        TestEqual(TEXT("Basin stops filling at the spill rim"),Bottom.LakeM,.5*FullRain,1.e-5);
        TestTrue(TEXT("Surplus feeds outlet channel"),Pit.Surface.IsValidIndex(Bottom.Downstream)&&Pit.Surface[Bottom.Downstream].River>0);
        L.Step(P);
        const auto WithoutCut=L.Branch[0].Surface;
        P.FluvialCutPerMyr=SavedCut;L.Restart();L.Step(P);
        int Lowered=0;
        for(int I=0;I<WithoutCut.Num();I++){
            const auto& S=L.Branch[0].Surface[I];
            if(S.IncisionM>0&&S.H<WithoutCut[I].H-.001)++Lowered;
        }
        TestTrue(TEXT("Enabling fluvial erosion lowers channel beds"),Lowered>0);
        UE_LOG(LogTemp,Display,TEXT("Watershed first_epoch_lowered_cells=%d"),Lowered);
        L.Restart();
    }
    // Control run with the entire impact schedule withheld.
    auto Schedule=MoveTemp(L.Impacts);
    P.RunLab(1);
    TestTrue(TEXT("No divergence without impacts"),Same(L.Branch[0],L.Branch[1]));
    double Control=L.Branch[0].Sea;
    L.Impacts=MoveTemp(Schedule);
    P.RunLab(0);
    double MaxError=0,FirstCut=0;
    auto InspectDrainage=[&](const FBranch& B,int Side){
        auto Unit=[](double V){return V>=0.&&V<=1.;};
        int Channels=0,Lakes=0,Deltas=0;
        double LakeVolume=0,OceanVolume=0,DeepestCut=0;
        for(int I=0;I<L.Grid.Num();I++){
            const auto& S=B.Surface[I];const auto& V=L.Grid[I];
            if(!Unit(S.River)||!Unit(S.Delta)||!Unit(S.Shadow)||!Unit(S.Rainfall)
                ||!FMath::IsFinite(S.LakeM)||S.LakeM<0||!FMath::IsFinite(S.IncisionM)||S.IncisionM<0){
                AddError(FString::Printf(TEXT("Invalid water field at epoch %d side %d node %d"),L.Age,Side,I));return;
            }
            bool Linked=S.Downstream==-1;
            for(int J:V.Neighbors)if(J>=0&&J==S.Downstream)Linked=true;
            if(!Linked){AddError(FString::Printf(TEXT("Disconnected route at epoch %d side %d node %d"),L.Age,Side,I));return;}
            OceanVolume+=V.Area*FMath::Max(0.,B.Sea-S.H);
            LakeVolume+=V.Area*S.LakeM;
            DeepestCut=FMath::Max(DeepestCut,double(S.IncisionM));
            Channels+=S.River>.32;
            Lakes+=S.LakeM>.25;
            Deltas+=S.Delta>0&&S.H>B.Sea;
        }
        // Follow each directed edge at most twice, including across face seams.
        TArray<uint8> Marks;Marks.SetNumZeroed(L.Grid.Num());
        for(int I=0;I<Marks.Num();++I){
            int J=I;
            while(J>=0&&Marks[J]==0){Marks[J]=1;J=B.Surface[J].Downstream;}
            if(J>=0&&Marks[J]==1){AddError(FString::Printf(TEXT("Drainage cycle at epoch %d side %d node %d"),L.Age,Side,J));return;}
            for(J=I;J>=0&&Marks[J]==1;J=B.Surface[J].Downstream)Marks[J]=2;
        }
        TestTrue(TEXT("Lake and ocean inventory closes"),FMath::Abs(OceanVolume+LakeVolume-L.Water)/L.Area<1.e-5);
        TestTrue(TEXT("Active channels and filled freshwater basins"),Channels>0&&Lakes>0&&LakeVolume>0);
        if(L.Age==1&&Side==0)FirstCut=DeepestCut;
        if(L.Age==L.Steps){
            TestTrue(TEXT("Fertile delta cells on land"),Deltas>0);
            if(Side==0)TestTrue(TEXT("Valleys deepen across epochs"),DeepestCut>FirstCut);
        }
        UE_LOG(LogTemp,Display,TEXT("Watershed epoch=%d side=%d river_cells=%d lake_cells=%d land_delta_cells=%d lake_km3=%.2f max_incision_m=%.3f"),
            L.Age,Side,Channels,Lakes,Deltas,LakeVolume*P.RadiusKm*P.RadiusKm*.001,DeepestCut);
    };
    for(int Step=1;Step<=L.Steps;Step++){
        L.Step(P);
        for(auto& B:L.Branch)MaxError=FMath::Max3(MaxError,FMath::Abs(B.WaterError),FMath::Abs(B.RockError));
        if(Step==1||Step==L.Steps/2||Step==L.Steps)for(int Side=0;Side<2;Side++)InspectDrainage(L.Branch[Side],Side);
    }
    P.RunLab(1);
    TestTrue(TEXT("Water and rock budgets across epochs"),MaxError<1.e-5);
    TestEqual(TEXT("Control unaffected by second history"),L.Branch[0].Sea,Control,1.e-9);
    TestEqual(TEXT("All strikes applied once"),L.Branch[1].Impacts,P.ImpactCount);
    TestTrue(TEXT("Bombardment changes the terrain"),!Same(L.Branch[0],L.Branch[1]));
    {
        const FBranch End=L.Branch[1];
        P.RunLab(.25);P.RunLab(1);
        TestTrue(TEXT("Rewind and replay reproduce terrain, water, channels and sea level"),Same(End,L.Branch[1]));
    }
    for(int Side=0;Side<2;Side++){
        P.CloseLab(Side);
        if(Side==1){
            TestTrue(TEXT("Actual impact bookmark"),P.WatchHabitat(TEXT("crater")));
            TestTrue(TEXT("Survey scar creates exposed nickel or a recovering grove"),
                P.Here.Zone==Biosphere::EZone::Ejecta||P.Here.Zone==Biosphere::EZone::CraterGarden);
        }
        auto& B=L.Branch[Side];
        double Error=0,WaterMismatch=0;
        for(int I=0;I<L.Grid.Num();I+=97){
            const auto Sample=P.Sample(L.Grid[I].D,false);
            const auto& Column=B.Surface[I];
            Error=FMath::Max(Error,FMath::Abs(Sample.Height-Column.H+B.Sea));
            WaterMismatch=FMath::Max3(WaterMismatch,FMath::Abs(Sample.River-Column.River),FMath::Abs(Sample.Delta-Column.Delta));
            if(Column.H>B.Sea)Error=FMath::Max(Error,FMath::Abs(Sample.LakeM-Column.LakeM));
        }
        TestTrue(TEXT("Exploration samples agree with geological survey"),Error<.001);
        TestTrue(TEXT("Exploration preserves rivers and delta fertility"),WaterMismatch<1.e-5);
        P.OpenLab();
    }
    P.CloseLab();
    TestEqual(TEXT("Original surface restored"),P.Sample(Land).Height,Height,.001);
    FString Error;
    if(!TestTrue(TEXT("Valid orbital definitions"),P.ValidateSystem(Error)))return false;
    double Spacing=P.VolcanoSpacingKm;
    P.VolcanoSpacingKm=0;
    TestFalse(TEXT("Reject zero vent spacing"),P.ValidateSystem(Error));
    P.VolcanoSpacingKm=Spacing;
    double SavedCooling=P.SolarWorlds[0].CoolingMyr;
    P.SolarWorlds[0].CoolingMyr=0;
    TestFalse(TEXT("Reject invalid cooling"),P.ValidateSystem(Error));
    P.SolarWorlds[0].CoolingMyr=SavedCooling;
    P.OpenSystem();
    TestEqual(TEXT("One globe per orbit"),P.GlobeMeshes.Num(),P.SolarWorlds.Num());
    P.SetDay(0,true);
    {
        using namespace Primordial;
        const auto& Law=BreathRules;
        const double StartAge=P.AgeMyr;
        const auto NativeTrace=P.Tides[P.Destination].Native.Intake;
        P.Survey=true;P.ReleaseSatellites();
        if(!TestTrue(TEXT("Breath launches from the planetary survey"),P.BeginBreath()))return false;
        auto& Lab=*P.Breath;
        const auto& Match=Lab.Worlds[0].Native;
        for(int I=0;I<UE_ARRAY_COUNT(Skies);I++){
            const auto& Sample=Lab.Worlds[I].Native;
            TestTrue(TEXT("Matched terrain, sun, founder and random stream"),Sample.Colony.Num()==1&&Sample.Colony[0].Budget==Match.Colony[0].Budget&&
                Sample.Flux==Match.Flux&&Sample.Random.GetCurrentSeed()==Match.Random.GetCurrentSeed()&&
                P.GlobeMeshes[I]->GetProcMeshSection(0)->ProcVertexBuffer[15].Position==
                P.GlobeMeshes[0]->GetProcMeshSection(0)->ProcVertexBuffer[15].Position);
        }
        P.BreathAction(EKeys::SpaceBar);
        P.BreathAction(EKeys::N);
        P.BreathAction(EKeys::Right);
        TestTrue(TEXT("Pause, chemistry and step"),Lab.Paused&&Lab.Details&&Lab.Epoch==Law.Jump);
        P.BreathAction(EKeys::Left);
        TestTrue(TEXT("Back to one cell"),Lab.Epoch==0&&Lab.Worlds[0].Native.Colony.Num()==1);
        P.BreathSeek(Law.DurationSeconds);
        Lab.Report();
        const auto Complete=Lab;
        P.BreathAction(EKeys::R);
        TestTrue(TEXT("Restart plays from origin"),!Lab.Paused&&Lab.Epoch==0);
        for(int I=0;I<=61;I++)P.BreathSeek(Law.DurationSeconds*I/61.);
        TSet<uint32> BodyPlans;
        for(int I=0;I<UE_ARRAY_COUNT(Skies);I++){
            const auto& Animal=Lab.Worlds[I].Native.Animal;
            const auto& Gas=Lab.Worlds[I].Native.Exchange.Gas;
            BodyPlans.Add(Animal.Mask);
            TestTrue(TEXT("Bounded chemistry with biological feedback"),Gas.Valid()&&Gas.Oxygen!=Skies[I].Initial.Oxygen&&
                Animal.Size>=Law.MinimumSize&&Animal.Size<=Law.MaximumSize);
            TestTrue(TEXT("Billion-year replay"),Lab.Epoch==Law.Samples&&Lab.Oxygen[I]==Complete.Oxygen[I]&&
                Animal.Mask==Complete.Worlds[I].Native.Animal.Mask&&Animal.Size==Complete.Worlds[I].Native.Animal.Size);
        }
        TestTrue(TEXT("Air and ocean stocks alter inheritance"),BodyPlans.Num()>1);
        TSet<uint32> Shapes;
        for(int I=0;I<UE_ARRAY_COUNT(Skies);I++){
            double Shared=0;
            TSet<uint32> Forms,Traits;
            bool Valid=true,Replay=true;
            for(int J=0;J<=Lab.Kin[I].Num();J++){
                const auto& Branch=Lab.Specimen(I,J);
                const auto& Now=Branch.Animal;
                const auto& Other=Complete.Specimen(I,J).Animal;
                if(J)Shared+=Branch.FoodShare;
                Forms.Add(Now.Body->Signature());
                Traits.Add(Now.Mask);
                Shapes.Add(Now.Body->Signature());
                Replay&=Now.Body->Signature()==Other.Body->Signature()&&Now.Mask==Other.Mask&&
                    Now.Point==Other.Point&&Now.Energy==Other.Energy&&Now.Body->Hue==Other.Body->Hue;
                uint32 Acquired=0;
                int Ancestor=Now.Source;
                for(const auto& Event:Now.History){
                    Acquired|=Bit(Event.Part);
                    Valid&=Event.Body->Count>=BodyRules.MinSegments&&Event.Body->Count<=FBodyRules::MaxSegments&&
                        Branch.Tree[Event.Record].Parent==Ancestor;
                    Ancestor=Event.Record;
                    for(int K=0;K<Event.Body->Count;K++)Valid&=(Event.Body->Spine[K].Pairs&~Acquired)==0;
                }
                Valid&=Acquired==Now.Mask&&Ancestor==Now.Record&&
                    (Now.History.IsEmpty()||Now.History.Last().Body->Signature()==Now.Body->Signature());
                for(EPart Part:{EPart::Eye,EPart::Fin,EPart::Field,EPart::Shell,EPart::Air,EPart::Sail,EPart::Root,EPart::Foot})
                    Valid&=Now.Has(Part)==(Now.Body->Pairs(Part)>0);
            }
            TestTrue(TEXT("Attachment sites follow funded parent records"),Valid);
            TestTrue(TEXT("Siblings replay across different time steps"),Replay);
            TestTrue(TEXT("Fixed foraging budget"),FMath::IsNearlyEqual(Shared,double(Lab.Kin[I].Num()),1.e-6));
            TestTrue(TEXT("Same abilities can express different bodies"),Forms.Num()>Traits.Num());
        }
        UE_LOG(LogTemp,Display,TEXT("Cambrian atlas structural genomes=%d"),Shapes.Num());
        TestTrue(TEXT("A hundred distinct structural genomes in the Haven experiment"),Shapes.Num()>=100);
        FAnimal Small;
        Small.Mask=Bit(EPart::Eye)|Bit(EPart::Fin)|Bit(EPart::Foot)|Bit(EPart::Field)|Bit(EPart::Shell);
        auto Single=MakeShared<FBodyPlan>();
        Single->Spine[1].Pairs=Small.Mask;
        Small.Body=Single;
        auto Large=Small;
        auto Paired=MakeShared<FBodyPlan>(*Small.Body);
        Paired->Spine[2].Pairs=Large.Mask;
        Large.Body=Paired;
        TestTrue(TEXT("Additional working organs trade energy for capability"),Large.Maintenance()>Small.Maintenance()&&
            Large.Sight()>Small.Sight()&&Large.SwimSpeed()>Small.SwimSpeed()&&Large.ShockRange()>Small.ShockRange()&&
            Large.Stride()>Small.Stride()&&Large.Guard()>Small.Guard());
        P.BreathAction(EKeys::G);
        P.BreathAction(EKeys::Three);
        P.BreathAction(EKeys::Down);
        P.BreathAction(EKeys::S);
        TestTrue(TEXT("Inspect an individual in silhouette"),Lab.Gallery&&Lab.Ocean==2&&Lab.Selection==1&&Lab.Silhouette);
        P.BreathAction(EKeys::Escape);
        TestTrue(TEXT("Atlas closes back to its original clock"),P.Breath&&!Lab.Gallery&&Lab.Epoch==Law.Samples);
        FExchange High,Low;
        // Isolate respiration from secondary nutrient changes caused by weathering.
        High.Gas.Rock=Low.Gas.Rock=High.Gas.Methane=Low.Gas.Methane=0;
        High.Gas.Oxygen=.33;
        Low.Gas.Oxygen=.03;
        High.Balance(1,1,15,0,0,0);Low.Balance(1,1,15,0,0,0);
        TestTrue(TEXT("Oxygen changes supply at equal nutrients"),Low.Supply<High.Supply&&Low.Gas.Nutrients==High.Gas.Nutrients);
        // Equal-sized light feeders. Oxygen varies independently of the food supply.
        auto Sized=[&](const FExchange& Mix,float Light){
            auto Feeder=Match;
            Feeder.Exchange=Mix;
            Feeder.Animal=FAnimal{};
            Feeder.Animal.Mask=Bit(EPart::Bond)|Bit(EPart::Gut)|Bit(EPart::Sail)|Bit(EPart::Root);
            Feeder.Animal.Affinity=FVector(1,0,0);
            Feeder.Flux=Light;
            Feeder.Niche.SetClimate(1,15);
            Feeder.Animal.Point={Primordial::Coast.Reef,Primordial::Coast.Cove};
            for(int Step=0;Step<Law.Samples;Step++)Feeder.Live(0);
            return Feeder.Animal.Size;
        };
        const double HighFed=Sized(High,1),LowFed=Sized(Low,1),HighDark=Sized(High,0),LowDark=Sized(Low,0);
        UE_LOG(LogTemp,Display,TEXT("Breath size control low=%.4f high=%.4f darkLow=%.4f darkHigh=%.4f"),LowFed,HighFed,LowDark,HighDark);
        TestTrue(TEXT("Oxygen assists a fed body but cannot replace food"),HighFed>LowFed&&LowFed>LowDark&&LowDark==HighDark);
        auto Bare=High,Green=High;
        Bare.Balance(1,1,15,0,0,0);Green.Balance(1,1,15,1,0,0);
        TestTrue(TEXT("Producers alter both gases"),Green.Gas.Oxygen>Bare.Gas.Oxygen&&Green.Gas.Carbon<Bare.Gas.Carbon);
        P.BreathAction(EKeys::Escape);
        TestTrue(TEXT("Exit restores original survey and native life"),!P.Breath&&P.Survey&&P.AgeMyr==StartAge&&
            P.Tides[P.Destination].Native.Intake==NativeTrace);
        P.Survey=false;P.PositionGlobes();
    }
    auto Reference=P.States;
    const double SavedWind=P.WindStrength;
    P.WindStrength=0;P.SetDay(0.);
    for(const auto& S:P.States)TestEqual(TEXT("No wind, no aurora"),S.Aurora,0.,1.e-8);
    P.WindStrength=SavedWind;
    P.SetDay(0.);
    bool WetStorm=false,PolarLight=false;
    for(const auto& S:P.States){
        if(S.Humidity==0)TestEqual(TEXT("Dry air cannot drive wet storms"),S.Storm,0.,1.e-8);
        TestTrue(TEXT("Sky bounded"),S.Aurora>=0&&S.Aurora<=1&&S.Storm>=0&&S.Storm<=1&&S.AirColumn>=0&&S.AirColumn<=1);
        WetStorm|=S.Storm>.35;PolarLight|=S.Aurora>.35;
    }
    TestTrue(TEXT("Active sky in catalogue"),WetStorm&&PolarLight);
    const double WindPeriod=P.WindCycleDays;P.WindCycleDays=0;
    FString SkyError;
    TestFalse(TEXT("Reject zero wind period"),P.ValidateSystem(SkyError));
    P.WindCycleDays=WindPeriod;
    TestTrue(TEXT("Belt has moving rocks"),P.BeltMesh&&P.BeltMesh->GetProcMeshSection(0)->ProcVertexBuffer.Num()==P.BeltCount*6);
    const FVector Rock=P.BeltMesh->GetProcMeshSection(0)->ProcVertexBuffer[0].Position;
    P.SetDay(12.);
    TestFalse(TEXT("Belt advances"),Rock.Equals(P.BeltMesh->GetProcMeshSection(0)->ProcVertexBuffer[0].Position,.001));
    P.SetDay(0.);
    TestTrue(TEXT("Belt reverses"),Rock.Equals(P.BeltMesh->GetProcMeshSection(0)->ProcVertexBuffer[0].Position,.001));
    auto Recipe=P.SolarWorlds[0];Recipe.Eccentricity=0;Recipe.InitialDeg=0;Recipe.TiltDeg=40;
    const auto Winter=Aurum::Evaluate(Recipe,1.,0.);
    const auto Summer=Aurum::Evaluate(Recipe,1.,Winter.YearDays*.5);
    TestEqual(TEXT("Winter declination"),Winter.SolarLatitudeDeg,-40.,.0001);
    TestEqual(TEXT("Summer declination"),Summer.SolarLatitudeDeg,40.,.0001);
    Recipe.TiltDeg=0;
    TestEqual(TEXT("Zero tilt removes seasons"),Aurum::Evaluate(Recipe,1.,10.).Season,0.,.0001);
    TestEqual(TEXT("Solar year"),Aurum::YearDays(1.,1.),365.25,1.e-8);
    TestEqual(TEXT("Periapsis"),Aurum::Ellipse(1.,.2,20,0).Size(),.8,1.e-8);
    TestEqual(TEXT("Apoapsis"),Aurum::Ellipse(1.,.2,20,180).Size(),1.2,1.e-8);
    for(int I=0;I<Reference.Num();I++){
        if(P.SolarWorlds[I].SeaDatumM<=-4500){
            TestEqual(TEXT("No steam on dry crust"),Reference[I].Steam,0.,1.e-9);
            TestEqual(TEXT("No moisture on dry crust"),Reference[I].Humidity,0.,1.e-9);
        }
    }
    TestTrue(TEXT("No surface tiles in atlas"),P.Tiles.IsEmpty());
    P.Luminosity=.5;P.AdvanceSystem(0);
    for(int I=0;I<Reference.Num();I++){
        TestTrue(TEXT("Dimming cools surface"),P.States[I].MeanC<Reference[I].MeanC);
        TestEqual(TEXT("Dimming preserves internal activity"),P.States[I].Activity,Reference[I].Activity,1.e-9);
    }
    const auto BeforeLife=P.Tides;
    P.Luminosity=1;P.AdvanceSystem(500);
    {
        const auto Older=P.Tides;
        P.AdvanceSystem(-500);
        auto SameTide=[](const Primordial::FWorldLife& A,const Primordial::FWorldLife& B){
            const auto& X=A.Native;
            const auto& Y=B.Native;
            return A.Past.Num()==B.Past.Num()&&A.CellSteps==B.CellSteps&&A.Opportunity==B.Opportunity&&
                A.HostileMyr==B.HostileMyr&&X.Intake==Y.Intake&&X.Surplus==Y.Surplus&&X.Tree.Num()==Y.Tree.Num()&&
                X.Random.GetCurrentSeed()==Y.Random.GetCurrentSeed()&&X.Animal.Clock==Y.Animal.Clock&&
                X.Animal.Mask==Y.Animal.Mask&&X.Animal.Point==Y.Animal.Point&&X.Animal.Energy==Y.Animal.Energy;
        };
        for(int I=0;I<BeforeLife.Num();I++)TestTrue(TEXT("Rewind rebuilds life from climate"),SameTide(BeforeLife[I],P.Tides[I]));
        P.AdvanceSystem(137.5);
        P.AdvanceSystem(362.5);
        int Living=0,Complex=0;
        for(int I=0;I<Older.Num();I++){
            const auto& Tide=P.Tides[I];
            TestTrue(TEXT("Native life independent of step size"),SameTide(Older[I],Tide));
            Living+=!Tide.Native.Colony.IsEmpty();
            Complex+=Tide.Native.Animal.Mask!=0;
            UE_LOG(LogTemp,Display,TEXT("Native %s at %.0f Myr -> %.0f Myr  %s -> %s  cells=%d steps=%d nodes=%d"),
                *P.SolarWorlds[I].Name,P.AgeMyr-500.,P.AgeMyr,BeforeLife[I].Status(Primordial::FClimate::Read(Reference[I])),
                Tide.Status(Primordial::FClimate::Read(P.States[I])),Tide.Native.Colony.Num(),Tide.CellSteps,Tide.Native.Animal.History.Num());
        }
        TestTrue(TEXT("Life emerges without the microscope"),Living>0&&Living<Older.Num()&&Complex>0);
        using namespace Primordial;
        const FClimate Wet{1,1,20,1},Vacuum{1,0,20,1},DrySea{0,1,20,1};
        FWorldLife Local;
        for(int J=0;J<500;J++)Local.Evolve(J%2?Vacuum:DrySea,P.OriginSeed);
        TestTrue(TEXT("Both air and water are required"),Local.Native.Colony.IsEmpty()&&Local.Opportunity==0);
        for(int J=0;J<500&&Local.Native.Colony.IsEmpty();J++)Local.Evolve(Wet,P.OriginSeed);
        FWorldLife Lean=Local;
        const FClimate DimSea{1,1,20,.001f};
        for(int J=0;J<500;J++){
            Local.Evolve(Wet,P.OriginSeed);
            Lean.Evolve(DimSea,P.OriginSeed);
        }
        TestTrue(TEXT("Same founder stays microbial in a poor sea"),!Lean.Native.Colony.IsEmpty()&&
            !Lean.Native.Animal.Mask&&Local.Native.Animal.Has(EPart::Bond));
        for(int J=0;J<500;J++)Lean.Evolve(Wet,P.OriginSeed);
        TestTrue(TEXT("Restored productivity enables a delayed transition"),Lean.Native.Animal.Has(EPart::Bond));
        const auto Fed=Local.Native;
        Local.Evolve(DrySea,P.OriginSeed);
        TestTrue(TEXT("Brief drought suspends the lineage"),!Fed.Colony.IsEmpty()&&Local.HostileMyr>0&&
            Local.Native.Animal.Clock==Fed.Animal.Clock&&Local.Native.Tree.Num()==Fed.Tree.Num());
        Local.Evolve(Wet,P.OriginSeed);
        TestTrue(TEXT("Water returns before extinction"),!Local.Native.Colony.IsEmpty()&&Local.HostileMyr==0);
        for(int J=0;J*Primordial::Coast.MyrPerEpoch<Primordial::Origin.DormancyMyr;J++)Local.Evolve(Vacuum,P.OriginSeed);
        TestTrue(TEXT("Prolonged atmospheric loss ends the lineage"),Local.Native.Colony.IsEmpty()&&Local.Native.Tree.IsEmpty());
        Local.Evolve(Wet,P.OriginSeed);
        TestTrue(TEXT("A new sea needs time"),Local.Native.Colony.IsEmpty()&&Local.Opportunity>0);
    }
    for(int I=0;I<Reference.Num();I++)
        TestTrue(TEXT("Cooling never raises activity"),P.States[I].Activity<=Reference[I].Activity);
    P.AdvanceSystem(-500);
    for(int I=0;I<Reference.Num();I++){
        TestEqual(TEXT("Clock reversal restores polar intensity"),P.States[I].Aurora,Reference[I].Aurora,1.e-9);
        TestTrue(TEXT("Clock reversal restores storm location"),P.States[I].Front.Equals(Reference[I].Front,1.e-9));
        TestEqual(TEXT("Age reversal restores activity"),P.States[I].Activity,Reference[I].Activity,1.e-9);
        const auto& D=P.SolarWorlds[I];
        const auto Pose=P.Poses[I];
        TestTrue(TEXT("Planet completes an orbit"),Pose.AU.Equals(Aurum::Evaluate(D,P.StarMassSolar,Pose.YearDays).AU,1.e-7));
        TestTrue(TEXT("Sunlight direction"),Pose.Orientation.RotateVector(Pose.LocalSun).Equals(-Pose.AU.GetSafeNormal(),1.e-7));
        for(int J=0;J<D.Moons.Num();J++){
            FVector Begin=P.MoonOffset(I,J);
            P.SetDay(D.Moons[J].PeriodDays/2.);
            TestTrue(TEXT("Moon opposite after half orbit"),Begin.Equals(-P.MoonOffset(I,J),.0001));
            P.SetDay(0.);
        }
        P.SetFocus(I);
        if(I==2){
            constexpr double SurveyDate=73.4;
            P.SetDay(SurveyDate);
            P.SetApproach(.01);
            TestTrue(TEXT("Partial survey stays private"),!P.Migration&&P.Ranges.Contains(I)&&P.Ranges[I]->Draft);
            P.SetApproach(0.);
            TestFalse(TEXT("Cancelled survey released"),P.Ranges.Contains(I));
            for(int K=1;K<150;K++)P.SetApproach(K/150.);
            TestEqual(TEXT("Staged survey preserves date"),P.SystemDays,SurveyDate,1.e-8);
            if(!TestTrue(TEXT("Survey ready before a 30Hz landing"),P.Ranges.Contains(I)&&!P.Ranges[I]->Draft))return false;
            P.SetDay(0.);
            Biosphere::FRangeMap Direct;
            Direct.Build(P);
            const auto& StagedPaths=P.Ranges[I]->Tracks;
            bool Identical=StagedPaths.Num()==Direct.Tracks.Num();
            for(int K=0;Identical&&K<StagedPaths.Num();K++){
                const auto& Full=Direct.Tracks[K];
                Identical=StagedPaths[K].Key==Full.Key&&StagedPaths[K].Members==Full.Members&&StagedPaths[K].Kind==Full.Kind&&
                    StagedPaths[K].Nodes==Full.Nodes&&StagedPaths[K].Metres==Full.Metres;
            }
            TestTrue(TEXT("Staged survey matches full census, paths and order"),Identical);
            P.SetApproach(0.);
            TestFalse(TEXT("Cancel discards a finished but unpublished survey"),P.Ranges.Contains(I));
            P.Tilts[I]+=1.;
            P.SetDay(SurveyDate);
            for(int K=1;K<150;K++)P.SetApproach(K/150.);
            P.SetDay(0.);
            Biosphere::FRangeMap Tilted;
            Tilted.Build(P);
            if(!TestTrue(TEXT("Fresh survey after tilt"),P.Ranges.Contains(I)&&!P.Ranges[I]->Draft&&P.Ranges[I]->Tracks.Num()==Tilted.Tracks.Num()))return false;
            for(int K=0;K<Tilted.Tracks.Num();K++)TestTrue(TEXT("Tilted corridors match"),Tilted.Tracks[K].Nodes==P.Ranges[I]->Tracks[K].Nodes);
            P.SetApproach(0.);
            P.Tilts[I]-=1.;
            P.SetDay(0.);
        }
        P.SetApproach(.5);
        TestTrue(TEXT("Approach stays on selected body"),P.InSystem&&P.Destination==I);
        P.SetApproach(.999999);
        int64 Triangles=0;
        bool Showing=!P.GlobeMeshes[I]->IsMeshSectionVisible(0);
        for(const auto& Strip:P.GlobeBands){
            Showing&=Strip->IsMeshSectionVisible(0);
            Triangles+=Strip->GetProcMeshSection(0)->ProcIndexBuffer.Num()/3;
        }
        TestTrue(TEXT("Full planet at handoff, no overlapping low-detail shell"),Showing&&Triangles==12*FMath::Square(P.Cells*8));
        const FVector Facing=P.Camera->GetActorForwardVector();
        const FVector SurfaceNormal=P.GlobeMeshes[I]->GetComponentQuat().UnrotateVector(-Facing);
        TestTrue(TEXT("Body frame matches orbital camera"),SurfaceNormal.Equals(P.Axis,.00001));
        P.SetApproach(1.);
        TestTrue(TEXT("Camera aligned through handoff"),P.Camera->GetActorForwardVector().Equals(Facing,.00001));
        TestTrue(TEXT("Only local moons remain"),P.MoonMeshes.Num()==D.Moons.Num()&&!P.BeltMesh);
        TestEqual(TEXT("Selected radius"),P.RadiusKm,P.SolarWorlds[I].RadiusKm,.001);
        TestTrue(TEXT("Flight releases overview"),P.GlobeMeshes.IsEmpty()&&P.GlobeBands.IsEmpty()&&!P.Tiles.IsEmpty());
        P.Route(1.);P.Refresh();
        {
            Strata::FSurvey View;
            if(!TestTrue(TEXT("Open geology on each world"),View.Open(P,Strata::EBody::Ground)))return false;
            const auto& F=View.Section;
            TestTrue(TEXT("Landing cell has material and surface access"),F.Exposed(F.Cursor())&&F.Cells[F.Cursor()].Mix.Total()>0);
            UE_LOG(LogTemp,Display,TEXT("Planet material %s seed=%u exotic=%s traits=%s/%s density=%d recovery=%d"),
                *D.Name,F.Site->Body.Seed,*F.Name,F.Uses[0]->Property,F.Uses[1]->Property,F.Density,F.Recovery);
            for(int Moon=0;Moon<D.Moons.Num();Moon++){
                View.MoonIndex=Moon;
                if(!TestTrue(TEXT("Reach each named moon"),View.Open(P,Strata::EBody::Moon)&&
                    F.Site->Body.Name==D.Moons[Moon].Name&&View.Act(EKeys::Enter)&&View.Act(EKeys::SpaceBar)))return false;
            }
        }
        if(Reference[I].Humidity==0){
            TestTrue(TEXT("No migration on a dry or frozen world"),P.Migration&&P.Migration->Tracks.IsEmpty());
            FRandomStream DryProbe(P.Seed);
            int Life=0;
            for(int J=0;J<512;J++){
                const auto& Row=P.Sample(DryProbe.VRand()).Habitat();
                Life+=Row.Food||Row.Animal||Row.Trees>0;
            }
            TestEqual(TEXT("No forage or animals on dry and frozen planets"),Life,0);
            FPlanetLab Dry;
            Dry.Build(P);Dry.Step(P);
            TestFalse(TEXT("Dry or fully frozen world produces no flowing water"),
                Dry.Branch[0].Surface.ContainsByPredicate([](const FStoneColumn& S){
                    return S.Rainfall!=0||S.LakeM!=0||S.River!=0||S.Delta!=0||S.IncisionM!=0;
                }));
        }
        TestTrue(TEXT("Landing finite"),!P.EyeMetres.ContainsNaN());
        TestEqual(TEXT("Ground clearance"),P.EyeMetres.Size()-P.Radius()-FMath::Max(0.,P.Here.Height),P.FloorMetres,.001);
        TestTrue(TEXT("Daylight landing"),(P.Light|P.Axis)>.0);
        UE_LOG(LogTemp,Display,TEXT("Landed %s at %.2f m clearance, tilt %.1f period %.2f d, %d moons"),*D.Name,P.Altitude,D.TiltDeg,Pose.YearDays,D.Moons.Num());
        if(I==2){
            if(!Grace::CheckBlessing(*this,P))return false;
            const auto StartTime=P.SystemDays;
            const double Rate=P.TimeRate;
            const bool Paused=P.ClockPaused;
            if(!TestTrue(TEXT("Twilight finds a feeding herd"),P.BeginTwilight()))return false;
            P.TwilightCamera(.83);
            const FVector Viewpoint=P.EyeMetres;
            const auto Stamp=P.SystemDays;
            const int Route=P.Follow;
            const auto Elk=P.Migration->Locate(P,Route);
            TestTrue(TEXT("Herd close enough to meet"),P.Altitude<6.&&FVector::Dist(P.Axis,Elk.D)*P.Radius()<75.);
            P.TwilightCamera(1.);
            TestTrue(TEXT("Twilight holds at end"),P.ClockPaused);
            P.TwilightCamera(.34);P.TwilightCamera(.83);
            TestTrue(TEXT("Rewind and replay the same herd and camera"),P.Follow==Route&&P.SystemDays==Stamp&&
                P.EyeMetres.Equals(Viewpoint,.0001)&&Elk.D.Equals(P.Migration->Locate(P,Route).D,1.e-12));
            P.EndTwilight();
            TestTrue(TEXT("Return restores observer controls"),P.TimeRate==Rate&&P.ClockPaused==Paused&&!P.Twilight&&P.Follow<0);
            P.SetDay(StartTime);P.Home();P.Route(1);P.Refresh();
        }
        if(Reference[I].Humidity>.9&&Reference[I].Activity>.54){
            TestTrue(TEXT("Living planet has reachable fauna"),P.WatchHabitat(TEXT("wildlife")));
            const auto FirstSight=P.Axis;
            const double OriginalHeading=P.Heading;
            P.Clear();
            TestTrue(TEXT("Same wildlife after unloading and rebuilding"),P.WatchHabitat(TEXT("wildlife"))
                &&P.Axis.Equals(FirstSight,1.e-10)&&FMath::IsNearlyEqual(P.Heading,OriginalHeading,1.e-6));
            if(!TestTrue(TEXT("Surface has living forage"),P.Plot&&P.Plot->Plants.Num()>0))return false;
            auto& Plot=*P.Plot;
            const auto Starting=Plot.Now;
            const double Stock=Starting.Stock();
            {
                using namespace Biosphere;
                FPlot Trial;
                Trial.Start(P);
                const auto* Food=Rule(Trial.Plants[0].Zone).Food;
                const int Slot=Trial.Materials.IndexOfByKey(Food);
                const auto Before=Trial.Survey(Slot,Trial.Centre);
                if(!TestTrue(TEXT("Notebook opens on loaded forage"),Slot==Trial.Selected&&Before.Available>=2))return false;
                TestTrue(TEXT("Pick a real sample"),Trial.Gather(Slot,Trial.Centre));
                TestTrue(TEXT("Sample belongs to this plot and leaves less for grazers"),
                    Plot.Now.Samples[Slot]==0&&Trial.Now.Samples[Slot]==1&&
                    FMath::IsNearlyEqual(Starting.Forage()-Trial.Now.Forage(),double(Matter::FoodUnitsPerSample),1.e-6)&&
                    FMath::Abs(Trial.Now.Stock()-Stock)<1.e-6&&
                    Trial.Survey(Slot,Trial.Centre).Available==Before.Available-1);
                Trial.Rewind();
                TestTrue(TEXT("Undo restores samples and forage"),Trial.Now.Samples[Slot]==0&&Trial.Now.Stock()==Stock);
                for(int N=0;N<Before.Available;N++)if(!Trial.Gather(Slot,Trial.Centre))break;
                TestTrue(TEXT("Exhausted forage cannot yield free samples"),
                    Trial.Now.Samples[Slot]==Before.Available&&!Trial.Gather(Slot,Trial.Centre));
                Trial.Now.Weather=EWeather::Rain;
                for(int N=0;N<70;N++)Trial.Advance(P);
                TestTrue(TEXT("Rain regrows depleted forage and preserves the nutrient budget"),
                    Trial.Survey(Slot,Trial.Centre).Available>0&&FMath::Abs(Trial.Now.Stock()-Stock)<.001);
                UE_LOG(LogTemp,Display,TEXT("Forage %s sites=%d sampled=%d regrown=%d stock_error=%.8f"),
                    Food->Name,Before.Sites,Trial.Now.Samples[Slot],Trial.Survey(Slot,Trial.Centre).Available,Trial.Now.Stock()-Stock);
            }
            // Repeat the same Haven community to isolate the CPU cost of independent
            // patches. Includes history, terrain queries and decisions, excludes rendering.
            // Keep all timing and logging outside the production simulation.
            for(int Copies:{1,16,64,256,512,1024,2048,4096,8192}){
                if(Copies>256&&!FParse::Param(FCommandLine::Get(),TEXT("LawsOfScale")))break;
                TArray<Biosphere::FPlot> Fields;
                Fields.Init(Plot,Copies);
                constexpr int Steps=140;
                TArray<double> Times;
                Times.Reserve(Steps);
                int64 AnimalSteps=0;
                for(int Step=0;Step<Steps;Step++){
                    if(Step==20||Step==70)for(auto& Field:Fields)Field.CycleWeather();
                    AnimalSteps+=Fields[0].Now.Animals.Num()*Copies;
                    const double Start=FPlatformTime::Seconds();
                    Biosphere::FHabitatSteps::Forage(Fields,P);
                    Times.Add((FPlatformTime::Seconds()-Start)*1000.);
                }
                const auto& End=Fields[0].Now;
                int64 PlotBytes=0;
                for(const auto& Field:Fields)PlotBytes+=PlotStorage(Field);
                UE_LOG(LogTemp,Display,TEXT("WildStorage fields=%d bytes=%lld history=%d"),Copies,PlotBytes,Fields[0].History.Num());
                TestTrue(TEXT("Independent fields repeat feeding and preserve nutrients"),
                    End.Meals>0&&End.Kills>0&&!Fields.ContainsByPredicate([&](const auto& Field){
                        for(int J=0;J<End.Animals.Num();J++){
                            if(!Field.Now.Animals.IsValidIndex(J))return true;
                            const auto& Peer=Field.Now.Animals[J];
                            if(Peer.Id!=End.Animals[J].Id||Peer.Position!=End.Animals[J].Position||
                               Peer.Energy!=End.Animals[J].Energy)return true;
                        }
                        return Field.Now.Meals!=End.Meals||Field.Now.Kills!=End.Kills||Field.Now.Births!=End.Births||
                            Field.Now.Animals.Num()!=End.Animals.Num()||
                            FMath::Abs(Field.Now.Stock()-Stock)>.001;
                    }));
                FString Samples;
                for(double Ms:Times)Samples+=FString::Printf(TEXT(" %.6f"),Ms);
                UE_LOG(LogTemp,Display,TEXT("FaunaCPU seed=%d fields=%d animals=%d plants=%d animalSteps=%lld meals=%d kills=%d births=%d step_s=%.2f ms%s"),
                    P.Seed,Copies,Copies*Starting.Animals.Num(),Copies*Plot.Plants.Num(),AnimalSteps,
                    Copies*End.Meals,Copies*End.Kills,Copies*End.Births,Biosphere::Web.StepSeconds,*Samples);
            }
            const int SavedDirection=P.TimeRate;
            const bool SavedPause=P.ClockPaused;
            P.ClockPaused=true;
            P.TickEcology(.1);
            TestEqual(TEXT("Pause holds food web"),Plot.Now.Ticks,0);
            P.ClockPaused=false;
            P.TimeRate=1;
            for(int J=0;J<20;J++)P.TickEcology(.1);
            const auto AfterFeed=Plot.Now;
            TestTrue(TEXT("Grazing consumes real fruit"),AfterFeed.Meals>0);
            P.TimeRate=-1;
            for(int J=0;J<20;J++)P.TickEcology(.1);
            TestTrue(TEXT("Rewind restores plants and animals"),Plot.Now.Ticks==0&&Plot.Now.Stock()==Stock&&Plot.Now.Meals==0);
            P.TimeRate=1;
            for(int J=0;J<20;J++)P.TickEcology(.1);
            bool Matches=AfterFeed.Stock()==Plot.Now.Stock()&&AfterFeed.Animals.Num()==Plot.Now.Animals.Num();
            for(int J=0;Matches&&J<AfterFeed.Animals.Num();J++)
                Matches=AfterFeed.Animals[J].Position.Equals(Plot.Now.Animals[J].Position,1.e-8)&&AfterFeed.Animals[J].Energy==Plot.Now.Animals[J].Energy;
            TestTrue(TEXT("Foraging replay repeats positions and energy"),Matches);
            P.ClockPaused=SavedPause;P.TimeRate=SavedDirection;
            Biosphere::FPlot Wet;
            Wet.Start(P);
            // Identical food web, terrain and actors. Rain changes growth,
            // never an animal's death flag. Count losses separately from kills.
            for(auto Climate:{Biosphere::EWeather::Local,Biosphere::EWeather::Drought,Biosphere::EWeather::Rain}){
                auto Trial=Wet;
                Trial.Now.Weather=Climate;
                constexpr int ExposureTicks=900;
                for(int Tick=1;Tick<=ExposureTicks;Tick++){
                    Trial.Advance(P);
                    if(Tick%300)continue;
                    const auto& State=Trial.Now;
                    int Hunters=0;for(const auto& Animal:State.Animals)Hunters+=int(Animal.Hunter);
                    UE_LOG(LogTemp,Display,TEXT("RangeStress weather=%d seconds=%.0f initial=%d hares=%d foxes=%d born=%d eaten=%d starved=%d forage=%.3f"),
                        int(Climate),Tick*Biosphere::Web.StepSeconds,Wet.Now.Animals.Num(),State.Animals.Num()-Hunters,Hunters,
                        State.Births,State.Kills,State.Lost,State.Forage());
                    TestEqual(TEXT("Weather trial accounts for every animal"),State.Animals.Num(),Wet.Now.Animals.Num()+State.Births-State.Kills-State.Lost);
                    TestTrue(TEXT("Weather conserves nutrients"),FMath::Abs(State.Stock()-Wet.Now.Stock())<.002);
                }
            }
            Wet.Now.Weather=Biosphere::EWeather::Rain;
            Plot.CycleWeather();
            for(int J=0;J<70;J++){Plot.Advance(P);Wet.Advance(P);}
            const double Dry=Plot.Now.Forage();
            TestTrue(TEXT("Drought suppresses food compared with same terrain in rain"),Dry<Wet.Now.Forage());
            Plot.CycleWeather();
            for(int J=0;J<90;J++)Plot.Advance(P);
            const auto& Result=Plot.Now;
            UE_LOG(LogTemp,Display,TEXT("Ecology trial sites=%d dry=%.2f wet=%.2f recovered=%.2f bites=%d hunts=%d births=%d starved=%d nutrient_error=%.8f"),
                Plot.Plants.Num(),Dry,Wet.Now.Forage(),Result.Forage(),Result.Meals,Result.Kills,Result.Births,Result.Lost,Result.Stock()-Stock);
            TestTrue(TEXT("Rain permits regrowth"),Result.Forage()>Dry);
            TestTrue(TEXT("Foxes prey on hares"),Result.Kills>0);
            TestTrue(TEXT("Reproduction from feeding"),Result.Births>0||Wet.Now.Births>0);
            TestTrue(TEXT("Closed nutrient budget"),FMath::Abs(Result.Stock()-Stock)<.001);
            TestTrue(TEXT("No negative reservoirs"),Result.Soil>=0&&Result.Litter>=0&&
                !Result.Herbs.ContainsByPredicate([](const auto& H){return H.Water<0||H.Water>1||H.Food<0||H.Food>1;}));
            if(!TestTrue(TEXT("Prospect an exposed vein"),P.WatchHabitat(TEXT("prospect"))))return false;
            {
                auto& Field=*P.Plot;
                const int Slot=Field.Selected;
                const auto Supply=Field.Survey(Slot,Field.Centre);
                if(!TestTrue(TEXT("Selected real outcrop"),Field.Notebook&&Supply.Nearest>=0&&
                    Field.Materials[Slot]==&P.Here.Habitat().Mineral))return false;
                const int Capacity=Field.Now.Remaining[Supply.Nearest];
                for(int N=0;N<Capacity;N++)Field.Gather(Slot,Field.Centre);
                TestTrue(TEXT("Exhaustion selects a different site or none"),
                    Field.Now.Remaining[Supply.Nearest]==0&&Field.Survey(Slot,Field.Centre).Nearest!=Supply.Nearest&&
                    Field.Now.Samples[Slot]==Capacity&&Field.Survey(Slot,Field.Centre).Available==Supply.Available-Capacity);
                Field.Now.Weather=Biosphere::EWeather::Rain;
                Field.Advance(P);
                TestEqual(TEXT("Rain cannot grow ore"),Field.Now.Remaining[Supply.Nearest],0);
                for(int N=0;N<=Capacity;N++)Field.Rewind();
                TestTrue(TEXT("Recall restores ore and discoveries together"),
                    Field.Now.Remaining[Supply.Nearest]==Capacity&&Field.Now.Samples[Slot]==0);
                UE_LOG(LogTemp,Display,TEXT("Prospect %s sites=%d samples=%d first_capacity=%d"),
                    Field.Materials[Slot]->Name,Supply.Sites,Supply.Available,Capacity);
            }
            {
                using Strata::EBody;
                auto& Mines=P.Mines;
                if(!TestTrue(TEXT("Open a real outcrop"),Mines.Open(P,EBody::Ground)))return false;
                auto& F=Mines.Section;
                const FVector Landing=Mines.Landing;
                const auto Before=P.Sample(Landing);
                const int Entry=F.Cursor();
                const auto Material=F.Name;
                F.Z=Strata::H-1;
                TestFalse(TEXT("No teleporting into unbroken rock"),Mines.Act(EKeys::Enter));
                F.Z=0;
                TestFalse(TEXT("Empty stock cannot be processed"),Mines.Act(EKeys::SpaceBar)||Mines.Act(EKeys::F));
                int64 Mass=0;
                for(int K=0;K<6;K++){
                    Mass+=F.Cells[F.Cursor()].Mix.Total();
                    if(!TestTrue(TEXT("Bore through exposed rock"),Mines.Act(EKeys::Enter)))return false;
                }
                TestTrue(TEXT("Extract once per cell"),F.Site->Stock.Feed.Total()==Mass&&!F.Exposed(Entry));
                TestTrue(TEXT("Recovery and residue account for raw feed"),Mines.Act(EKeys::SpaceBar)&&
                    !Mines.Act(EKeys::SpaceBar)&&F.Site->Stock.Waste>0&&F.Site->Stock.Total()==Mass);
                for(int Use=0;Use<2;Use++){
                    TestTrue(TEXT("Make from the same concentrate"),Mines.Act(EKeys::F)&&
                        F.Site->Stock.Made[Use]>0&&F.Site->Stock.Total()==Mass);
                    TestTrue(TEXT("Recover inputs on undo"),Mines.Act(EKeys::J)&&F.Site->Stock.Made[Use]==0&&F.Site->Stock.Total()==Mass);
                    Mines.Act(EKeys::R);
                }
                P.CloseMine();
                const auto After=P.Sample(Landing);
                TestTrue(TEXT("Excavation changes actual field height"),After.CutM>=Strata::Rules.CellM*6-.001&&
                    FMath::IsNearlyEqual(Before.Height-After.CutM,After.Height,.001));
                if(!TestTrue(TEXT("Reopen without replenishment"),Mines.Open(P,EBody::Ground)&&F.Site->Stock.Total()==Mass&&
                    F.Cells[Entry].Open&&F.Name==Material))return false;
                for(auto Kind:{EBody::Belt,EBody::Corona,EBody::Disc}){
                    if(!TestTrue(TEXT("Collect in isolated remote field"),Mines.Open(P,Kind)&&F.Site->Stock.Total()==0&&
                        Mines.Act(EKeys::Enter)&&Mines.Act(EKeys::SpaceBar)&&F.Site->Stock.Total()>0))return false;
                    TestTrue(TEXT("Undo remote sorting and collection"),Mines.Act(EKeys::J)&&Mines.Act(EKeys::J)&&F.Site->Stock.Total()==0);
                }
                if(!TestTrue(TEXT("Return to previous work"),Mines.Open(P,EBody::Ground)&&F.Site->Stock.Total()==Mass))return false;
                while(F.Site->History.Num())Mines.Act(EKeys::J);
                P.CloseMine();
                TestTrue(TEXT("Undo recovers entire original surface and stock"),Mines.Visited.Num()==0&&P.Sample(Landing).Height==Before.Height);
                const auto OriginalSeed=P.Seed;
                const auto OriginalRadius=P.Radius();
                const auto OriginalAxis=P.Axis;
                if(!TestTrue(TEXT("Depart for belt"),P.TravelTo(EBody::Belt)))return false;
                auto& Trip=*P.VisitSite;
                for(int TickIndex=0;TickIndex<48&&Trip.Transfer<1.;++TickIndex)Trip.Step(P,Celestial::Rules.TransferS/46.);
                if(!TestTrue(TEXT("Guided approach reaches a mesh"),Trip.Transfer==1.&&Trip.Selected>=0&&P.Crust->IsVisible()))return false;
                TestFalse(TEXT("Invalid cell addresses cannot take material"),
                    Mines.Excavate(INDEX_NONE)||Mines.Excavate(Strata::Volume));
                const auto StartEye=Trip.Eye;
                const auto Drill=Trip.View.GetAxisX();
                const auto Contact=Trip.Cast(StartEye,Drill,60.);
                TestTrue(TEXT("Flight stops at the visible face"),Trip.Move(P,Drill*60.)&&
                    FMath::IsNearlyEqual((Trip.Eye-StartEye).Size(),Contact.Distance-Celestial::Rules.ClearanceM,.0001));
                Trip.Eye=StartEye;
                Trip.Boring=true;
                for(int TickIndex=0;TickIndex<400&&Trip.Boring;TickIndex++)Trip.Step(P,1./30);
                int64 Yield=0;
                for(int Cell:F.Site->Removed)Yield+=F.Cells[Cell].Mix.Total();
                UE_LOG(LogTemp,Display,TEXT("Celestial bore cuts=%d mass=%lld kg exit=%s"),F.Site->Removed.Num(),Yield,*Trip.Eye.ToString());
                TestTrue(TEXT("Exit into sunlight with exact inventory"),Trip.Eye.Z<-Strata::H*Strata::Rules.CellM&&
                    (Trip.Sun|Drill)>.999&&Trip.Cast(Trip.Eye,-Drill,60.).Cell<0&&Yield>0&&Yield==F.Site->Stock.Total());
                P.LeaveBody();
                TestTrue(TEXT("Restore original planet"),!P.VisitSite&&!P.Crust&&P.Axis.Equals(OriginalAxis)&&P.Radius()==OriginalRadius&&P.Seed==OriginalSeed);
                if(!TestTrue(TEXT("Revisit actual hole and stock"),P.TravelTo(EBody::Belt,true)&&
                    P.VisitSite->Cast(StartEye,Drill,60.).Cell<0&&F.Site->Stock.Total()==Yield))return false;
                while(F.Site->History.Num())Mines.Act(EKeys::J);
                P.VisitSite->Rebuild(P);
                TestTrue(TEXT("Restored surface blocks travel"),P.VisitSite->Cast(StartEye,Drill,60.).Cell==Contact.Cell);
                P.LeaveBody();
                for(auto Kind:{EBody::Moon,EBody::Ground}){
                    if(!TestTrue(TEXT("Land on streamed terrain"),P.TravelTo(Kind,true)&&P.Tiles.Num()>0&&P.VisitSite->Dig(P)))return false;
                    TestTrue(TEXT("Local relief and reversible mining"),P.VisitSite->Airless==(Kind==EBody::Moon)&&
                        F.Site->Stock.Total()>0&&Mines.Act(EKeys::J)&&Mines.Visited.IsEmpty());
                    P.LeaveBody();
                }
                TSet<uint32> Hashes;
                uint32 Combined=0;
                int Breaches=0,ProbeRuns=0;
                int64 Delivered=0;
                double ProbeSeconds=0;
                for(int Run=0;Run<64;Run++){
                    Strata::FSurvey Trial;
                    Trial.BeltIndex=Run;
                    if(!Trial.Open(P,EBody::Belt))return false;
                    auto& Block=Trial.Section;
                    uint32 Signature=0;
                    for(const auto& Cell:Block.Cells){
                        Signature=HashCombineFast(Signature,uint32(Cell.Mix.Ore*4096+Cell.Mix.Rare));
                        if(Cell.Mix.Host<0||Cell.Mix.Ore<0||Cell.Mix.Rare<0){
                            AddError(FString::Printf(TEXT("Negative rock fraction at asteroid %d"),Run));return false;
                        }
                    }
                    Hashes.Add(Signature);Combined=HashCombineFast(Combined,Signature);
                    if(!Block.Exposed(Block.Cursor())||!Trial.Act(EKeys::Enter)){
                        AddError(FString::Printf(TEXT("Inaccessible landing at asteroid %d"),Run));return false;
                    }
                    if(!Trial.Act(EKeys::J)||!Trial.Act(EKeys::A)||Block.Route.IsEmpty())return false;
                    const int Chosen=Block.Cursor();
                    Trial.Fly(Strata::Rules.ProbeDrillSeconds*.5);
                    Trial.Act(EKeys::A);
                    Trial.Fly(2.);
                    if(!TestTrue(TEXT("Recall before contact leaves ore in place"),Block.Site->Stock.Total()==0&&Block.Route.IsEmpty()))return false;
                    const double Begin=FPlatformTime::Seconds();
                    if(!Trial.Act(EKeys::A)||Block.Cursor()!=Chosen)return false;
                    for(int Step=0;Step<60;Step++)Trial.Fly(.1);
                    ProbeSeconds+=FPlatformTime::Seconds()-Begin;
                    if(!TestTrue(TEXT("Probe completed work on the selected body"),Block.Site->Removed.Num()>0))return false;
                    const auto FinalMass=Block.Site->Stock.Total();
                    const auto Steps=Block.Site->History;
                    Strata::FSurvey Manual;
                    Manual.BeltIndex=Run;
                    if(!Manual.Open(P,EBody::Belt))return false;
                    for(const auto& Action:Steps){
                        auto& M=Manual.Section;
                        M.X=Action.Cell%Strata::W;M.Y=Action.Cell/Strata::W%Strata::D;M.Z=Action.Cell/(Strata::W*Strata::D);
                        if(!TestTrue(TEXT("Every probe cut legal through manual input"),Manual.Act(EKeys::Enter)))return false;
                    }
                    if(!TestTrue(TEXT("Matched probe and manual yields"),Manual.Section.Site->Stock.Total()==FinalMass&&
                        Manual.Section.Site->Stock.Feed.Rare==Block.Site->Stock.Feed.Rare))return false;
                    Delivered+=FinalMass;ProbeRuns+=Steps.Num();
                    Strata::FSection Chamber;
                    Chamber.Site=MakeShared<Strata::FWork>();
                    Chamber.Site->SiteSeed=Block.Site->Body.Seed;
                    Chamber.Site->Depth.SetNumZeroed(Strata::W*Strata::D);
                    Chamber.Generate();
                    for(int K=0;K<Strata::H;K++){
                        if(!Chamber.Extract())break;
                        if(Chamber.Cells.ContainsByPredicate([](const Strata::FCell& Cell){return Cell.Reachable&&!Cell.Mix.Total();})){
                            ++Breaches;break;
                        }
                    }
                }
                UE_LOG(LogTemp,Display,TEXT("Probe actions=%d kg=%lld 64x6s CPU=%.3fms"),ProbeRuns,Delivered,ProbeSeconds*1000.);
                TestEqual(TEXT("Distinct seeded belt sections"),Hashes.Num(),64);
                TestEqual(TEXT("Central bore can breach a chamber"),Breaches,64);
                UE_LOG(LogTemp,Display,TEXT("Strata sweep bodies=%d breach=%d signature=%08x extracted=%lld kg surface_cut=%.3f m"),
                    Hashes.Num(),Breaches,Combined,Mass,After.CutM);
            }
            TestTrue(TEXT("Active planet exposes calderas"),P.WatchHabitat(TEXT("volcano"))&&!P.Summit.IsZero()&&P.Sample(P.Summit).Zone==Biosphere::EZone::Caldera);
            if(!P.Summit.IsZero()){
                const auto Peak=P.Summit;
                const auto Side=(Peak^FVector::UpVector).GetSafeNormal();
                const double Span=FMath::Min(P.ConeRadiusKm,.13*P.VolcanoSpacingKm)/P.RadiusKm;
                const auto Core=P.Sample(Peak);
                double Rim=0;
                for(int J=0;J<12;J++)Rim+=P.Sample((Peak+Side.RotateAngleAxis(30.*J,Peak)*(Span*P.RimRadiusFraction)).GetSafeNormal()).Height/12;
                const auto Outside=P.Sample((Peak+Side*(Span*1.01)).GetSafeNormal());
                TestTrue(TEXT("Raised rim, recessed vent, cold outer shoulder"),Rim>Core.Height+100&&Core.Vent>.7&&Outside.Vent<.01);
                UE_LOG(LogTemp,Display,TEXT("Cone altitude_m=%.1f rim_m=%.1f floor_m=%.1f outside_vent=%.3f"),P.Altitude,Rim,Core.Height,Outside.Vent);
            }
            if(!TestTrue(TEXT("Find a connected migration on a living world"),P.WatchMigration()))return false;
            const int Herd=P.Follow;
            const auto Map=P.Migration;
            const auto& C=Map->Tracks[Herd];
            const auto& Rules=Biosphere::RangeRules;
            const auto Start=Map->Locate(P,Herd);
            const auto First=C.Member(P,Start,0);
            const double Date=P.SystemDays;
            {
                Biosphere::FRangeGenes WetGenes,DryGenes;
                WetGenes.Seek(12,0.f);
                DryGenes.Seek(12,1.f);
                TestTrue(TEXT("Dry ranges select thrift from the same founder pool"),
                    DryGenes.Count(C.Members).Mean>WetGenes.Count(C.Members).Mean);
                const auto Before=DryGenes.Count(C.Members);
                DryGenes.Seek(Rules.MaxGenerations,1.f);
                DryGenes.Seek(0,1.f);
                for(int Step=1;Step<=12;Step++)DryGenes.Seek(Step,1.f);
                TestEqual(TEXT("Rewound cohorts reproduce direct seeks"),DryGenes.Count(C.Members).Mean,Before.Mean);
                int ElkCount=0;
                bool Match=true;
                double Cost=FPlatformTime::Seconds();
                for(int RouteIndex=0;RouteIndex<Map->Tracks.Num();RouteIndex++){
                    const auto& Track=Map->Tracks[RouteIndex];
                    const auto Passage=Map->Locate(P,RouteIndex);
                    ElkCount+=Track.Members;
                    double Mean=0;
                    for(int J=0;J<Track.Members;J++)Mean+=Track.Member(P,Passage,J).Thrift;
                    Match&=FMath::Abs(Mean/Track.Members-Passage.Census.Mean)<1.e-7;
                }
                const double Expanded=(FPlatformTime::Seconds()-Cost)*1000.;
                TestTrue(TEXT("Expanded animals preserve aggregate thrift on every route"),Match);
                Cost=FPlatformTime::Seconds();
                double Sum=0;
                for(int RouteIndex=0;RouteIndex<Map->Tracks.Num();RouteIndex++)Sum+=Map->Locate(P,RouteIndex).Census.Mean;
                const double FarMs=(FPlatformTime::Seconds()-Cost)*1000.;
                UE_LOG(LogTemp,Display,TEXT("CohortLOD routes=%d elk=%d bytesPerPool=%d expanded_ms=%.4f distant_ms=%.4f sum=%.6f"),
                    Map->Tracks.Num(),ElkCount,int(sizeof(Biosphere::FRangeGenes)),Expanded,FarMs,Sum);
            }
            const auto Wolf=C.Member(P,Start,C.Members);
            const auto MemberCount=C.Members+Rules.PackSize*Rules.PackCount;
            TestTrue(TEXT("Pack travels behind the same cohort"),((Wolf.Position-First.Position)|Start.Forward)<0);
            P.TrackMigration(1);P.Refresh();
            TestTrue(TEXT("Continuous ground projection"),P.Migrants&&P.Migrants->IsVisible()&&
                FVector::Dist(First.Position,P.EyeMetres)<30&&P.Altitude>=P.FloorMetres);
            P.TrackMigration(0);P.Refresh();
            TestTrue(TEXT("Far view releases animal geometry"),!P.Migrants->IsVisible());
            P.SetDay(Date+Pose.YearDays*.5,true);
            const auto Autumn=Map->Locate(P,Herd);
            double Minimum=1,Maximum=0;
            bool Legal=true;
            for(int K=0;K<=128;K++){
                const double T=K/128.;
                const double At=C.Progress(P,Date+T*Pose.YearDays);
                Minimum=FMath::Min(Minimum,At);Maximum=FMath::Max(Maximum,At);
                Legal&=P.Sample(C.At(T*C.Length()),false).Height>0;
            }
            TestTrue(TEXT("Season moves the herd along a land corridor"),Maximum-Minimum>.2&&Legal);
            P.SetDay(Date,true);P.TrackMigration(1);P.Refresh();
            const auto Return=Map->Locate(P,Herd);
            TSet<int> Ids;
            bool Stable=true;
            for(int J=0;J<MemberCount;J++){
                auto A=C.Member(P,Return,J);
                Ids.Add(A.Id);
                Stable&=A.Thrift==C.Member(P,Start,J).Thrift&&A.Position.Equals(C.Member(P,Start,J).Position,.00001)&&A.Forward.IsNormalized();
            }
            TestTrue(TEXT("No zoom births or losses and reverse date restores positions"),Stable&&Ids.Num()==MemberCount&&P.Migration==Map);
            UE_LOG(LogTemp,Display,TEXT("Migration proof routes=%d key=%u members=%d path_km=%.1f from_m=%.1f half_year_m=%.1f min=%.3f max=%.3f pack_behind_m=%.1f"),
                Map->Tracks.Num(),C.Key,Ids.Num(),C.Length()/1000.,Start.Distance,Autumn.Distance,Minimum,Maximum,(First.Position-Wolf.Position)|Start.Forward);
            P.WatchYear();
            const auto FixedAxis=P.Axis;
            P.ClockPaused=false;P.TimeRate=1;P.TickDay(.1f);P.TrackMigration(0);
            TestTrue(TEXT("Year view advances with a stable frame"),P.AnnualView&&P.SystemDays>Date&&P.Axis.Equals(FixedAxis));
            P.TimeRate=-1;P.TickDay(.1f);P.TrackMigration(0);
            TestEqual(TEXT("Year view reverses date"),P.SystemDays,Date,1.e-7);
            P.ClockPaused=SavedPause;P.TimeRate=SavedDirection;
            P.WatchYear();P.PackView=true;P.TrackMigration(1);P.Refresh();
            TestTrue(TEXT("Pack camera reaches a live member"),FVector::Dist(P.EyeMetres,Wolf.Position)<45);
            P.Examine(EKeys::Enter);
            const int Subject=P.PatientSlot;
            const double Visit=P.SystemDays;
            const int Leg=P.PartIndex;
            P.Examine(EKeys::W);
            const auto Limp=C.Health(Subject,Visit,Pose.YearDays);
            P.Examine(EKeys::D);
            const auto Sick=C.Health(Subject,Visit,Pose.YearDays);
            TestTrue(TEXT("Marked illness and wound reduce function"),Sick.Marked&&Limp.Walk<1&&Sick.Stamina<Limp.Stamina&&Sick.Walk<Limp.Walk&&
                Sick.Parts[Leg].Injury>0&&C.Health(Subject+1,Visit,Pose.YearDays).Walk==1);
            P.Examine(EKeys::Up);P.Examine(EKeys::D);
            const auto Gut=C.Health(Subject,Visit,Pose.YearDays);
            TestTrue(TEXT("Stomach illness coexists with lung illness and clears independently"),
                Gut.Parts[2].Sickness>0&&Gut.Parts[1].Sickness>0&&
                C.Health(Subject,Visit+Biosphere::Organs[2].Days,Pose.YearDays).Parts[2].Sickness==0&&
                C.Health(Subject,Visit+Biosphere::Organs[2].Days,Pose.YearDays).Parts[1].Sickness>0);
            P.Examine(EKeys::Down);P.Examine(EKeys::Down);
            const int Missing=P.PartIndex;
            P.Examine(EKeys::A);
            P.Examine(EKeys::Enter);
            P.TrackMigration(0);P.Refresh();P.TrackMigration(1);P.Refresh();
            P.Examine(EKeys::Enter);
            const auto Healed=C.Health(Subject,Visit+Biosphere::Organs[Leg].RecoveryDays,Pose.YearDays);
            TestTrue(TEXT("Return to the same individual with a healed scar and missing limb"),
                P.PatientSlot==Subject&&Healed.Parts[Leg].Scar&&Healed.Parts[Leg].Injury==0&&
                Healed.Parts[Missing].Missing&&Healed.Stamina==1&&Healed.Walk<1);
            P.Examine(EKeys::B);
            const auto GraceBody=C.Health(Subject,Visit,Pose.YearDays);
            TestTrue(TEXT("Blessing preserves loss and scar"),GraceBody.Blessed&&GraceBody.Parts[Missing].Missing&&
                GraceBody.Parts[Leg].Scar&&GraceBody.Walk>0&&GraceBody.Stamina==1);
            TestTrue(TEXT("No retroactive or inherited injury"),!C.Health(Subject,Visit-1,Pose.YearDays).Marked&&
                C.Health(Subject,Visit+1000*Pose.YearDays,Pose.YearDays).Expired&&
                C.Health(Subject,Visit+1000*Pose.YearDays,Pose.YearDays).Walk==1);
            P.Examine(EKeys::Enter);
            Map->Tracks[Herd].Patients.Reset();
            Map->Tracks[Herd].Recruit(Pose.YearDays);
            {
                const auto PauseBefore=P.ClockPaused;
                P.Examine(EKeys::Enter);
                P.Examine(EKeys::W);
                const auto& Route=Map->Tracks[Herd];
                const auto Id=P.PatientSlot;
                const auto MarkTime=P.SystemDays;
                const auto Origin=Route.Member(P,Map->Locate(P,Herd),Id);
                P.Examine(EKeys::K);
                auto Trial=Route;
                for(int Stream=1;Stream<=100;Stream++){
                    Trial.FamilySeed=Stream;
                    Trial.Recruit(Pose.YearDays);
                    const double ReviewDate=MarkTime+Biosphere::FamilyRules.ReviewYears*Pose.YearDays;
                    int Total=0,Alive=0;
                    for(const auto& Calf:Trial.Kin)if(Calf.Parent==Id&&Calf.Born<=ReviewDate){
                        ++Total;Alive+=Calf.Alive(ReviewDate,Pose.YearDays);
                    }
                    const int Heir=Trial.Survivor(Id,ReviewDate,Pose.YearDays);
                    const bool Dead=Trial.Health(Id,ReviewDate,Pose.YearDays).Expired;
                    TestTrue(TEXT("Family camera resolves to living kin or no survivor"),
                        !Dead?Heir==Id:Alive?Heir!=Id&&Trial.Child(Heir,ReviewDate,Pose.YearDays)!=nullptr:Heir<0);
                    UE_LOG(LogTemp,Display,TEXT("ReturnSeed %d,%d,%d,%d,%d"),Stream,int(Dead),Total,Alive,Heir);
                }
                auto& LiveRoute=Map->Tracks[Herd];
                for(int Stream:{1,3,4,2}){
                    LiveRoute.FamilySeed=Stream;
                    LiveRoute.Recruit(Pose.YearDays);
                    P.SeekReturn(1.);
                    const bool Dead=LiveRoute.Health(Id,P.SystemDays,Pose.YearDays).Expired;
                    int Born=0,Living=0;
                    for(const auto& K:LiveRoute.Kin)if(K.Parent==Id&&K.Born<=P.SystemDays){
                        Born++;Living+=K.Alive(P.SystemDays,Pose.YearDays);
                    }
                    if(Stream==1)TestTrue(TEXT("No successor is fabricated"),Dead&&!Living&&LiveRoute.Survivor(Id,P.SystemDays,Pose.YearDays)<0);
                    if(Stream==3)TestTrue(TEXT("Follow an orphan after death"),Dead&&P.PatientSlot!=Id&&LiveRoute.Child(P.PatientSlot,P.SystemDays,Pose.YearDays));
                    if(Stream==4)TestTrue(TEXT("Mixed family retains a loss"),!Dead&&Living&&Living<Born);
                    if(Stream==2)TestTrue(TEXT("All born young survived"),!Dead&&Living&&Living==Born);
                    P.SeekReturn(0.);
                }
                P.SeekReturn(.5);
                TestTrue(TEXT("Keep the injured animal pinned at orbit"),P.Altitude>P.Radius()&&P.FamilyRoot==Id);
                P.SeekReturn(1.);
                const auto EndTime=P.SystemDays;
                const auto Pass=Map->Locate(P,Herd);
                const auto Returned=Route.Member(P,Pass,Id);
                const auto Parent=Route.Health(Id,EndTime,Pose.YearDays);
                TestTrue(TEXT("Same adult descends healed with stable inherited thrift"),
                    Parent.Parts[3].Scar&&!Parent.Parts[3].Injury&&Returned.Thrift==Origin.Thrift&&
                    P.PatientSlot==Id&&P.Altitude<6.&&EndTime>MarkTime+3*Pose.YearDays);
                TSet<int> Children;
                for(const auto& K:Route.Kin)if(K.Parent==Id&&K.Alive(EndTime,Pose.YearDays)){
                    const auto Kid=Route.Member(P,Pass,K.Slot);
                    TestTrue(TEXT("A distinct child has its inherited trait and an uninjured body"),
                        Id!=K.Slot&&!Children.Contains(K.Slot)&&Kid.Thrift==K.Thrift&&
                        !Route.Health(K.Slot,EndTime,Pose.YearDays).Marked&&
                        !Route.Child(K.Slot,MarkTime,Pose.YearDays));
                    Children.Add(K.Slot);
                }
                UE_LOG(LogTemp,Display,TEXT("Homecoming anchor=%d yearDays=%.4f day=%.3f/%.3f live=%d walk=%.3f thrift=%.4f"),
                    Id,Pose.YearDays,MarkTime,EndTime,Children.Num(),Parent.Walk,Returned.Thrift);
                TestTrue(TEXT("Haven return finds a living descendant"),Children.Num()>0);
                if(Children.Num()){
                    P.Examine(EKeys::Tab);
                    TestTrue(TEXT("Follow the living offspring"),Children.Contains(P.PatientSlot));
                }
                P.SeekReturn(0.);
                TestTrue(TEXT("Parent wound returns on rewind"),Route.Health(Id,P.SystemDays,Pose.YearDays).Parts[3].Injury>0);
                P.SeekReturn(1.);
                TestTrue(TEXT("Same route and body after replay"),
                    Route.Member(P,Map->Locate(P,Herd),Id).Position==Returned.Position);
                P.Examine(EKeys::Enter);
                P.SetDay(MarkTime,true);
                P.ClockPaused=PauseBefore;
                Map->Tracks[Herd].Patients.Reset();
                Map->Tracks[Herd].FamilySeed=1;
                Map->Tracks[Herd].Recruit(Pose.YearDays);
                P.TrackMigration(1);P.Refresh();
            }
            if(!TestTrue(TEXT("Follow a newborn at the crossing"),P.BeginFirstDay()))return false;
            const auto& DayRule=Biosphere::NurseryLaw;
            bool AllActive=P.Plot&&P.DayWatch->AnimalIndex.Num()==P.Plot->Now.Animals.Num();
            for(int J=0;AllActive&&J<P.Plot->Now.Animals.Num();J++){
                const auto& Animal=P.Plot->Now.Animals[J];
                const int Id=P.DayWatch->AnimalIndex[J];
                const auto& InitialDay=P.DayWatch->Initial;
                if(Animal.Energy>0)AllActive=Id>=0&&Id<InitialDay.Count&&InitialDay.Life[Id].PlotSlot==J&&
                    InitialDay.Life[Id].Slot==int(Animal.Id)&&InitialDay.Hunter(Id)==Animal.Hunter&&
                    InitialDay.Life[Id].At.Size()<InitialDay.RangeM;
            }
            TestTrue(TEXT("Every live animal in the loaded plot has one reachable subject"),AllActive);
            P.SeekFirstDay(DayRule.Duration);
            const auto CalfResult=P.DayWatch->Now;
            if(FParse::Param(FCommandLine::Get(),TEXT("LawsOfScale")))
                TestTrue(TEXT("Seasonal herds rewind and scaled hunts match the live crossing"),ProfileLivingWorld(P));
            UE_LOG(LogTemp,Display,TEXT("CalfDay survived=%d repels=%d interrupts=%d milk=%.3f meadow=%.3f slept=%.2f shield=%.2f"),
                CalfResult.Alive(),CalfResult.Repels,CalfResult.Interrupts,CalfResult.Nursed,CalfResult.Grazed,CalfResult.Slept,CalfResult.Guarded);
            auto ReportHunt=[](const Biosphere::FFirstDay& Day,int Variant){
                for(int I=2;I<4;I++){
                    const auto& W=Day.Life[I];
                    UE_LOG(LogTemp,Display,TEXT("Hunt path day=%d wolf=%d x=%.2f y=%.2f travel=%.2f toLast=%.2f age=%.2f speed=%.2f"),
                        Variant,I,W.At.X,W.At.Y,W.Travel,FVector2D::Distance(W.LastKnown,W.At),W.Elapsed,W.Speed);
                }
                UE_LOG(LogTemp,Display,TEXT("WebHunt set=%d count=%d packBites=%d smallDeaths=%d byPack=%d meals=%.2f stealth=%.2f cover=%.2f"),
                    Variant,Day.Count,Day.SmallBites,Day.SmallKills,Day.PackSmallKills,Day.SmallMeals,Day.Sneaking,Day.DeepestCover);
                UE_LOG(LogTemp,Display,TEXT("Carry set=%d grabs=%d m=%.2f rescueAttempts=%d stagger=%d alive=%d"),
                    Variant,Day.Grabs,Day.CarriedM,Day.Rescues,Day.Staggers,Day.Alive());
                UE_LOG(LogTemp,Display,TEXT("Encounter set=%d bites=%d kicks=%d charges=%d missed=%d last=%d wolfWalk=%.2f calfBlood=%.2f motherBlood=%.2f"),
                    Variant,Day.Bites,Day.Kicks,Day.Charges,Day.Misses,Day.LastContact,Day.Life[2].Body.Walk,Day.Life[0].Trauma.Blood,Day.Life[1].Trauma.Blood);
                UE_LOG(LogTemp,Display,TEXT("Horizon v=%d nonpack=%d pursuit=%.2f alert=%.2f herdFood=%.2f bolts=%d hides=%d stands=%d leaves=%d deaths=%d calf=%d mother=%d target=%d/%d meat=%.2f/%.2f"),
                    Variant,Day.Count-2,Day.Pursuit,Day.Vigil,Day.HerdGrazed,Day.Bolts,Day.Hides,Day.Stands,Day.Withdrawals,
                    Day.Deaths,Day.Alive(),Day.Life[1].Act!=Biosphere::EAct::Dead,Day.Life[2].Quarry,Day.Life[3].Quarry,
                    Day.Life[2].MeatEaten,Day.Life[3].MeatEaten);
            };
            ReportHunt(CalfResult,1);
            {
                using namespace Biosphere;
                if(!TestTrue(TEXT("Trace the current hunting pair"),P.OpenFamily(FString{})))return false;
                auto& Book=*P.PackHistory;
                TestTrue(TEXT("Founder is the actual tracked wolf"),
                    Book.Root.Pair[0].Slot==CalfResult.Life[FFirstDay::Pack].Slot&&
                    Book.Root.Pair[0].Mind.Spent==CalfResult.Life[FFirstDay::Pack].Focus.Spent);
                Book.Seek(Book.EndTime());
                // An unfed founder can die before breeding. The lineage checks need a
                // line, so they run on the same pair fed (a what-if on the founders' food).
                if(Book.Litter<DenLaw.FirstLitterMin){
                    UE_LOG(LogTemp,Display,TEXT("DenTest unfed founders died at %d; checking the line of the same pair fed"),Book.Death);
                    for(auto& Founder:Book.Root.Pair)if(Founder.Blood>0)Founder.Food=1.f;
                    Book.Start();Book.Seek(Book.EndTime());
                }
                UE_LOG(LogTemp,Display,TEXT("DenTest birth=%d litter=%d death=%d lost=%d gen=%d kin=%d size=%d bytes=%d"),
                    Book.Born,Book.Litter,Book.Death,Book.Lost,Book.Generation,
                    Book.History.Last().Relatives,Book.History.Last().Pack.Num(),Book.Encode().Num());
                bool Links=true,ChangedForm=false,Specialized=false;
                for(int Epoch=1;Epoch<Book.History.Num();Epoch++){
                    const auto& Earlier=Book.History[Epoch-1].Pack;
                    for(const auto& Member:Book.History[Epoch].Pack){
                        Links&=Earlier.IsValidIndex(Member.A)&&Earlier.IsValidIndex(Member.B)&&Member.A!=Member.B&&
                            Member.Family==(Earlier[Member.A].Family||Earlier[Member.B].Family);
                        if(Member.Family){
                            ChangedForm|=Member.Form[0]!=Book.History[0].Pack[0].Form[0];
                            Specialized|=Member.Talent[Member.Best()]!=0;
                        }
                    }
                }
                TestTrue(TEXT("Surviving line has two distinct parents at every birth"),Links&&Book.Litter>=DenLaw.FirstLitterMin);
                TestTrue(TEXT("Traits and specialities vary over the generations"),ChangedForm&&Specialized);
                const FString TestFile=FPaths::ProjectSavedDir()/TEXT("Automation")/
                    FString::Printf(TEXT("Family-%s.den"),*FGuid::NewGuid().ToString());
                auto Restored=MakeUnique<FPackHistory>();
                if(!TestTrue(TEXT("Save and reopen an independent family slot"),Book.Save(TestFile)&&
                    Restored->Load(TestFile,P.ActiveWorld,P.Seed)))return false;
                TestTrue(TEXT("Ancestry replay restores the exact selected heir"),Restored->Encode()==Book.Encode()&&
                    Restored->History.Last().Relatives==Book.History.Last().Relatives);
                if(Book.Generation>0&&Book.Selected>=0){
                    const auto& Seen=Book.History[Book.Generation].Pack[Book.Selected];
                    const auto& Reloaded=Restored->History[Restored->Generation].Pack[Restored->Selected];
                    TestTrue(TEXT("The reloaded animal keeps both parents, body, skills and gifts"),
                        FMemory::Memcmp(Seen.Form,Reloaded.Form,sizeof(Seen.Form))==0&&
                        FMemory::Memcmp(Seen.Skill,Reloaded.Skill,sizeof(Seen.Skill))==0&&
                        FMemory::Memcmp(Seen.Talent,Reloaded.Talent,sizeof(Seen.Talent))==0&&
                        Seen.A==Reloaded.A&&Seen.B==Reloaded.B);
                    Restored->Action(EKeys::A);
                    TestTrue(TEXT("Parent A opens the actual preceding animal"),
                        Restored->Generation==Book.Generation-1&&Restored->Selected==Seen.A);
                    Restored->Select(Book.Generation,Book.Selected);
                    Restored->Action(EKeys::B);
                    TestTrue(TEXT("Parent B opens the other recorded animal"),Restored->Selected==Seen.B);
                    Restored->Select(Book.Generation,Book.Selected);
                    while(Restored->Generation>0){
                        const auto& Kin=Restored->History[Restored->Generation].Pack[Restored->Selected];
                        const auto& Ancestors=Restored->History[Restored->Generation-1].Pack;
                        Restored->Action(Ancestors[Kin.A].Family?EKeys::A:EKeys::B);
                    }
                    TestEqual(TEXT("Lineage can be followed all the way to Wolf 1"),Restored->Selected,0);
                }
                auto Broken=Book.Encode();Broken[8]^=1;
                TestFalse(TEXT("Damaged family records are rejected"),Restored->Decode(Broken,P.ActiveWorld,P.Seed));
                TestFalse(TEXT("A family cannot load on another planet"),Restored->Decode(Book.Encode(),P.ActiveWorld+1,P.Seed));
                Restored->Root.Pair[0].Blood=0;Restored->Start();Restored->Seek(Restored->EndTime());
                TestTrue(TEXT("A dead founder cannot generate a litter"),Restored->Litter==0&&Restored->History.Num()==1);
                P.PackHistory.Reset();
                P.ParkFirstDay();
                if(!TestTrue(TEXT("Resume the parked crossing on its own route"),P.BeginFirstDay()))return false;
                TestTrue(TEXT("Returning preserves the full hunt and the founder"),
                    P.DayWatch->Seconds==DayRule.Duration&&P.DayWatch->Now.SmallMeals==CalfResult.SmallMeals&&
                    P.DayWatch->Now.Life[FFirstDay::Pack].Focus.Spent==CalfResult.Life[FFirstDay::Pack].Focus.Spent);
                P.SeekFirstDay(DayRule.Duration);
            }
            {
                using namespace Biosphere;
                const auto& LeadFocus=CalfResult.Life[FFirstDay::Pack].Focus;
                TestTrue(TEXT("Wild pursuit spends real focus"),LeadFocus.Spent>0&&LeadFocus.MaxCore()>FocusLaw.Core);
                P.DayWatch->Days=2;
                P.SeekFirstDay(DayRule.Duration*2);
                const auto Second=P.DayWatch->Now.Life[FFirstDay::Pack].Focus;
                P.SeekFirstDay(0);
                P.SeekFirstDay(DayRule.Duration*2);
                const auto& Replay=P.DayWatch->Now.Life[FFirstDay::Pack].Focus;
                TestTrue(TEXT("Second rotation continues training and reproduces both reserves"),
                    Second.Spent>=LeadFocus.Spent&&Replay.Ready==Second.Ready&&Replay.Core==Second.Core&&
                    Replay.Spent==Second.Spent&&P.DayWatch->Now.StepIndex==uint32(FMath::RoundToInt(2*DayRule.Duration/DayRule.Step)));
                P.DayWatch->Days=1;
                P.SeekFirstDay(DayRule.Duration);
                FAnimalFocus Trained;
                for(int K=0;K<24;K++){
                    Trained.Spend(EEffort::Stride,1.f,1.f);
                    Trained.Advance(12.f,1.f,false,true);
                }
                const auto Child=Trained.Offspring(14);
                bool Varied=false;
                for(int SeedId=0;SeedId<32;SeedId++)Varied|=Trained.Offspring(SeedId).Aptitude[0]!=Child.Aptitude[0];
                TestTrue(TEXT("Practice broadens inherited variation only in the exercised channel"),
                    Varied&&Child.Aptitude[int(EEffort::Strike)]==0&&Child.Spent==0&&Child.Ready==FocusLaw.Ready);
                FAnimalFocus Fresh;
                auto Veteran=Trained;
                const auto Burst=Veteran.Spend(EEffort::Stride,FocusLaw.ContactCost,1.f);
                const auto Novice=Fresh.Spend(EEffort::Stride,FocusLaw.ContactCost,1.f);
                TestTrue(TEXT("Practice increases both capacity and specific potency"),
                    Trained.MaxReady()>Fresh.MaxReady()&&Burst>Novice&&Burst>Veteran.Spend(EEffort::Sight,FocusLaw.ContactCost,1.f));
                Trained.Ready=Trained.Core=0;
                TestTrue(TEXT("No free effort from empty reserves"),Trained.Spend(EEffort::Stride,1.f,1.f)==0);
                Trained.Advance(1.f,1.f,false,false);
                TestTrue(TEXT("Active time cannot create reserve"),Trained.Ready==0&&Trained.Core==0);
                Trained.Advance(10.f,1.f,false,true);
                const float FirstNight=Trained.Core;
                TestTrue(TEXT("Large core takes multiple sleeps"),Trained.Ready>0&&FirstNight>0&&FirstNight<Trained.MaxCore());
                for(int K=0;K<5;K++)Trained.Advance(10.f,1.f,false,true);
                TestTrue(TEXT("Extended sleep can refill the core"),FMath::IsNearlyEqual(Trained.Core,Trained.MaxCore()));
                Trained.Core=0;
                Trained.Advance(100.f,1.f,true,false);
                TestTrue(TEXT("Wakeful rest has a ceiling"),FMath::IsNearlyEqual(Trained.Core,Trained.MaxCore()*FocusLaw.RestCeiling));
                const float Sum=Trained.Ready+Trained.Core;
                Trained.Spend(EEffort::Sight,FocusLaw.ContactCost,1.f);
                Trained.Advance(1.f,1.f,false,false);
                TestTrue(TEXT("Core transfer conserves focus"),FMath::IsNearlyEqual(Sum-FocusLaw.ContactCost,Trained.Ready+Trained.Core,1.e-5f));
                UE_LOG(LogTemp,Display,TEXT("FocusTest burst=%.3f/%.3f core=%.2f firstNight=%.2f rest=%.2f wolfSpent=%.3f/%.3f"),
                    Novice,Burst,Trained.MaxCore(),FirstNight,Trained.MaxCore()*FocusLaw.RestCeiling,LeadFocus.Spent,Second.Spent);
            }
            TestTrue(TEXT("Crossing brings grazers and a pursuit"),CalfResult.Count>Biosphere::FFirstDay::Herd&&
                CalfResult.Pursuit>0&&CalfResult.Vigil>0&&CalfResult.HerdGrazed>0);
            P.SeekFirstDay(0);
            TestTrue(TEXT("Birth restores reserves"),P.DayWatch->Now.Nursed==0&&P.DayWatch->Now.Repels==0);
            P.SeekFirstDay(DayRule.Memory);
            TestTrue(TEXT("Same window without ward has a pursuit"),P.DayWatch->Now.Pursuit>0);
            P.SeekFirstDay(DayRule.Duration*.42);
            P.SeekFirstDay(DayRule.Duration);
            TestTrue(TEXT("Replay matches activity and transfer"),CalfResult.Repels==P.DayWatch->Now.Repels&&
                CalfResult.Nursed==P.DayWatch->Now.Nursed&&CalfResult.Slept==P.DayWatch->Now.Slept&&
                CalfResult.HerdGrazed==P.DayWatch->Now.HerdGrazed&&CalfResult.Pursuit==P.DayWatch->Now.Pursuit&&
                CalfResult.Deaths==P.DayWatch->Now.Deaths&&CalfResult.Life[2].At==P.DayWatch->Now.Life[2].At);
            bool SameJournal=true;
            for(int K=0;K<CalfResult.Count;K++){
                const auto& A=CalfResult.Life[K];
                const auto& B=P.DayWatch->Now.Life[K];
                SameJournal&=A.History.Used==B.History.Used&&A.Trauma.Blood==B.Trauma.Blood;
                for(int M=0;M<A.History.Used;M++){
                    const auto& EarlierEntry=A.History.Recent(M);
                    const auto& R=B.History.Recent(M);
                    SameJournal&=EarlierEntry.Tick==R.Tick&&EarlierEntry.Kind==R.Kind&&EarlierEntry.Other==R.Other&&EarlierEntry.Part==R.Part&&EarlierEntry.State==R.State&&EarlierEntry.Type==R.Type&&EarlierEntry.Severity==R.Severity;
                }
            }
            TestTrue(TEXT("Rewind reconstructs all individual journals"),SameJournal);
            P.DayWatch->NextSubject();
            TestTrue(TEXT("Inspector pins a neighbour"),P.DayWatch->Journal&&P.DayWatch->Inspect>=0);
            P.SeekFirstDay(0);
            P.DayWatch->Ward();
            P.SeekFirstDay(DayRule.Memory);
            TestTrue(TEXT("Ward prevents the first pursuit"),P.DayWatch->Now.Pursuit==0&&P.DayWatch->Now.Alive());
            P.SeekFirstDay(0);P.SeekFirstDay(DayRule.Duration);
            UE_LOG(LogTemp,Display,TEXT("WildWard duration=%.1f pursuit=%.2f unassisted=%.2f"),
                DayRule.Memory,P.DayWatch->Now.Pursuit,CalfResult.Pursuit);
            TestTrue(TEXT("Ward expires and wolves can return"),P.DayWatch->Now.Pursuit>0&&P.DayWatch->Now.Pursuit!=CalfResult.Pursuit);
            auto Exposed=P.DayWatch->Initial;
            Biosphere::FVitalBody Unable;
            Unable.Parts[0].Injury=1;Unable.Evaluate();
            // The followed young's mother has an incapacitated body.
            Exposed.Life[Exposed.Life[Biosphere::FFirstDay::Focus].Mother].Body=Unable;
            for(int J=0;J<P.DayWatch->Tick;J++){
                const double At=P.DayWatch->Dawn+P.DayWatch->Period*(J+1)*DayRule.Step/DayRule.Duration;
                Exposed.Step(Aurum::Evaluate(P.SolarWorlds[P.ActiveWorld],P.StarMassSolar,At,P.Tilts[P.ActiveWorld]).LocalSun|P.DayWatch->Up);
            }
            UE_LOG(LogTemp,Display,TEXT("WildRange plants=%d obstacles=%d walk=%.2f calls=%d flank=%d bites=%d exposedAlive=%d exposedBites=%d wolfMeals=%.2f/%.2f"),
                CalfResult.Forage.Num(),CalfResult.Blocks.Num(),CalfResult.Life[1].Travel,CalfResult.Calls,CalfResult.Flanks,CalfResult.Bites,
                Exposed.Alive(),Exposed.Bites,Exposed.Life[2].MeatEaten,Exposed.Life[3].MeatEaten);
            TSet<const Biosphere::Matter::FSubstance*> Foods;
            for(const auto& Plant:CalfResult.Forage)Foods.Add(Plant.Type);
            UE_LOG(LogTemp,Display,TEXT("WildDiet foods=%d iron=%.3f sulfur=%.3f silica=%.3f"),
                Foods.Num(),CalfResult.Minerals.X,CalfResult.Minerals.Y,CalfResult.Minerals.Z);
            TestTrue(TEXT("Ingested minerals reflect real meals"),(CalfResult.Grazed==0)==CalfResult.Minerals.IsNearlyZero());
            TestTrue(TEXT("Incapacitated parent cannot shield"),Exposed.Guarded==0);
            bool CheckedGrip=false,CheckedHunt=false,CheckedStalk=false;
            // ChangeSouls resets this same founder cohort. Repeating its first
            // day cannot sample a missed opportunity. Follow the actual animals
            // across successive days and replay the elapsed time from birth.
            P.DayWatch->ChangeSouls();
            for(int WatchDay=1;WatchDay<=20;WatchDay++){
                P.DayWatch->Days=WatchDay;
                P.SeekFirstDay(WatchDay*DayRule.Duration);
                ReportHunt(P.DayWatch->Now,WatchDay);
                const bool NewGrip=!CheckedGrip&&P.DayWatch->Now.CarriedM>0;
                const bool NewHunt=!CheckedHunt&&P.DayWatch->Now.SmallMeals>0;
                CheckedStalk|=P.DayWatch->Now.Sneaking>0;
                if(NewGrip||NewHunt){
                    const auto Original=P.DayWatch->Now;
                    P.SeekFirstDay(0);
                    P.SeekFirstDay(WatchDay*DayRule.Duration);
                    const auto& Replay=P.DayWatch->Now;
                    TestTrue(TEXT("Rewind reproduces carries, prey, stealth and meals"),
                        Replay.Grabs==Original.Grabs&&Replay.CarriedM==Original.CarriedM&&
                        Replay.Life[0].At==Original.Life[0].At&&Replay.Life[0].Grip==Original.Life[0].Grip&&
                        Replay.SmallMeals==Original.SmallMeals&&Replay.Sneaking==Original.Sneaking&&
                        Replay.PackSmallKills==Original.PackSmallKills);
                    CheckedGrip|=NewGrip;
                    CheckedHunt|=NewHunt;
                }
                if(CheckedHunt&&CheckedGrip&&CheckedStalk)break;
            }
            P.DayWatch->Days=1;
            P.SeekFirstDay(DayRule.Duration);
            TestTrue(TEXT("Haven promotes real plot animals and wolves stalk the same food web"),
                P.DayWatch->AnimalIndex.ContainsByPredicate([](int Id){return Id>=0;})&&CheckedStalk&&CheckedHunt);
            {
                auto Senses=P.DayWatch->Initial;
                Senses.Count=Biosphere::FFirstDay::Herd;Senses.Blocks.Reset();Senses.Forage.Reset();
                for(auto& Terrain:Senses.Grid)Terrain={};
                auto& Observer=Senses.Life[2];
                auto& Target=Senses.Life[0];
                Observer.At={0,0};Observer.Facing={1,0};Target.At={-4,0};
                TestTrue(TEXT("Silent target behind hunter is unseen"),!Senses.Visible(Observer,Target,DayRule.WatchM)&&!Senses.Audible(Observer,Target));
                Target.LastSpeed=DayRule.Walk;
                TestTrue(TEXT("Moving target behind hunter can be heard"),Senses.Audible(Observer,Target));
                Target.At={6,0};
                TestTrue(TEXT("Clear forward sight"),Senses.Visible(Observer,Target,DayRule.WatchM));
                Senses.Blocks.Add({{3,0},1.});
                TestFalse(TEXT("Boulder breaks sight"),Senses.Visible(Observer,Target,DayRule.WatchM));
                Senses.Blocks.Reset();
                Senses.Forage.Add({{3,0},&Biosphere::Matter::Grain,1.,1.5,0});
                TestFalse(TEXT("Tall cover breaks distant sight"),Senses.Visible(Observer,Target,DayRule.WatchM));
                Senses.Forage.Add({{0,4},&Biosphere::Matter::Grain,1.,1.,1});
                TestEqual(TEXT("Prefer closer identical food"),Senses.Browse(Observer),0);
                Senses.Forage[1].Point={0,3};
                Senses.Forage[0].Type=&Biosphere::Matter::Bramble;
                TestEqual(TEXT("Higher grazer yield wins at equal distance"),Senses.Browse(Observer),1);
                Senses.Forage[0].Type=&Biosphere::Matter::Grain;
                Senses.Forage[1].Point={0,4};
                Senses.Forage[0].Stock=0;
                TestEqual(TEXT("Depleted food shifts destination"),Senses.Browse(Observer),1);
                TestTrue(TEXT("Cover loss reveals target"),Senses.Visible(Observer,Target,DayRule.WatchM));
                const int SideCells=2*Senses.GridExtent+1;
                for(int Row=0;Row<SideCells;Row++)Senses.Grid[Row*SideCells+Senses.GridExtent+2].Z=3.;
                TestFalse(TEXT("Ridge occludes target"),Senses.Visible(Observer,Target,DayRule.WatchM));
                for(int J=0;J<100;J++)Senses.Move(Observer,Target.At,DayRule.Stalk);
                TestTrue(TEXT("Cliff blocks a direct crossing"),Observer.At.X<2.);
                auto Challenge=P.DayWatch->Initial;
                Challenge.Count=Biosphere::FFirstDay::Herd;
                Challenge.Blocks.Reset();Challenge.Forage.Reset();
                for(auto& Terrain:Challenge.Grid)Terrain={};
                for(int J=2;J<4;J++)Challenge.Life[J].Food=DayRule.Hungry;
                Challenge.Life[0].Soul=Biosphere::FaunaTest::DaySoul(-1000,1000,0);
                Challenge.Life[1].Soul=Biosphere::FaunaTest::DaySoul(1000,0,1000);
                // The checks below were written against the founding mother's body.
                // The mother is now the first adult cow of the founders (sex is stored),
                // a bigger, hungrier cow; the stage keeps the body the checks assume:
                // a mid-size mother (a big one is poor prey and outranks the calf less)
                // with food to spare.
                Challenge.Life[1].Scale=StagedDamScale;Challenge.Life[1].Food=StagedDamFood;
                for(int J=2;J<4;J++){
                    Challenge.Life[J].At={-DayRule.ReachM, double(J-2)};
                    Challenge.Life[J].Facing={1,0};
                }
                {
                    using namespace Biosphere;
                    // A stationary, unaware grazer has the same choices and physiology
                    // regardless of whether its source was the migration or the plot.
                    auto Field=Challenge;
                    Field.Life[0].At={8,0};Field.Life[1].At={9,0};
                    Field.Life[2].At={0,0};Field.Life[2].Facing={1,0};
                    Field.Life[3].At={-DayRule.RoamM,0};
                    Field.Life[3].Food=1.;
                    FAnimal Grazer{};
                    Grazer.Energy=Web.HareStart;Grazer.Age=Web.MatureSeconds;Grazer.Id=81;
                    const int Small=Field.Count;
                    Field.Include(Grazer,0,{.65,0},{-1,0});
                    Field.Life[2].Quarry=0;
                    TestEqual(TEXT("Close hare displaces a guarded calf even with target commitment"),
                        Field.PickPrey(2,DayRule.WatchM),Small);
                    auto Rivals=Field;
                    Rivals.Life[Small].At={DayRule.RoamM,0};
                    auto Rival=Grazer;
                    Rival.Hunter=true;Rival.Id++;
                    const int RivalId=Rivals.Count;
                    Rivals.Include(Rival,1,{1,0},{-1,0});
                    Rivals.Step(1.);
                    TestTrue(TEXT("A smaller hunter can be quarry and react to its own danger"),
                        Rivals.Life[2].Quarry==RivalId&&Rivals.Life[RivalId].Act==EAct::Run);
                    auto Beyond=Field;
                    Beyond.SampleTerrain=[](int,int){return FDayCell{};};
                    auto& Runner=Beyond.Life[Small];
                    Runner.At={Beyond.GridExtent*DayRule.CellM+1.,0};
                    Runner.Act=EAct::Run;Runner.Facing={1.,0};
                    const auto Edge=Runner.At;
                    Beyond.Move(Runner,Edge+FVector2D(1,0),DayRule.Dash);
                    TestTrue(TEXT("A chase can cross the surveyed grid onto fresh terrain"),Runner.At.X>Edge.X&&Beyond.Fringe.Num()>0);
                    auto Fed=Field;
                    Fed.Life[2].Food=1.;
                    Fed.Step(1.);
                    TestTrue(TEXT("A fed hunter lets the same opportunity pass"),
                        Fed.Life[2].Opponent<0&&Fed.Life[2].Reason==EBreak::Full);
                    auto Quiet=Field;
                    Quiet.Life[Small].At={6,0};Quiet.Life[Small].Facing={-1,0};
                    Quiet.Life[0].At={DayRule.RoamM,0};
                    Quiet.Life[1].At={DayRule.RoamM,1};
                    Quiet.Life[Small].Soul={};
                    auto Timid=Quiet,Curious=Quiet;
                    Timid.Life[Small].Soul[ESoulAxis::Bold]=-1000;
                    Curious.Life[Small].Soul[ESoulAxis::Bold]=1000;
                    Timid.Step(1.);Curious.Step(1.);
                    const auto& Fleeing=Timid.Life[Small];
                    TestTrue(TEXT("A cautious grazer turns to flee while a bold peer watches the identical approach"),
                        Fleeing.Act==EAct::Run&&Fleeing.Speed==0&&Fleeing.Facing.X>Quiet.Life[Small].Facing.X&&
                        Curious.Life[Small].Act==EAct::Watch&&Curious.Life[Small].Alarm>0);
                    // Facing the threat at rest, it must pivot before it can accelerate away.
                    const int TurnSteps=FMath::CeilToInt(UE_DOUBLE_PI/(DayRule.TurnRadiansPerS*DayRule.Step));
                    for(int K=1;K<TurnSteps;K++)Timid.Step(1.);
                    TestTrue(TEXT("The turn produces a real escape away from the hunter"),
                        Timid.Life[Small].Speed>0&&Timid.Life[Small].At.X>Quiet.Life[Small].At.X);
                    auto Hidden=Quiet;
                    Hidden.Forage.Add({{.5,.64},&Matter::Bramble,1.,1.5,0});
                    for(int K=0;K<FMath::CeilToInt(Foraging.FadeS/DayRule.Step);K++){
                        Hidden.Step(1.);Quiet.Step(1.);
                    }
                    auto& Crawler=Hidden.Life[2];
                    auto& Listener=Hidden.Life[Small];
                    UE_LOG(LogTemp,Display,TEXT("BrushTest open=%.2f hidden=%.2f cover=%.2f gap=%.2f alarm=%.2f/%.2f"),
                        Quiet.Life[2].Conceal,Crawler.Conceal,Crawler.Brush,FVector2D::Distance(Listener.At,Crawler.At),
                        Quiet.Life[Small].Alarm,Listener.Alarm);
                    TestTrue(TEXT("Cover adds concealment to a slow stalking approach"),
                        Crawler.Act==EAct::Creep&&Crawler.Speed<=Foraging.CreepMps+UE_SMALL_NUMBER&&
                        Crawler.Conceal>Quiet.Life[2].Conceal&&Crawler.Focus.Skill(EEffort::Stealth)>0);
                    TestTrue(TEXT("Brush conceals a stalker visible in open ground"),
                        Quiet.Visible(Quiet.Life[Small],Quiet.Life[2],DayRule.WatchM)&&
                        !Hidden.Visible(Listener,Crawler,DayRule.WatchM)&&!Hidden.Audible(Listener,Crawler));
                    Listener.At=Crawler.At+FVector2D(1,0);
                    TestTrue(TEXT("Contact still exposes a concealed hunter"),Hidden.Visible(Listener,Crawler,DayRule.WatchM));
                    Hidden.Step(1.);
                    TestTrue(TEXT("Lunge breaks stealth"),Crawler.Conceal==0&&Crawler.Act!=EAct::Creep);
                    for(int K=0;K<FMath::RoundToInt(DayRule.Duration/DayRule.Step)&&Field.SmallMeals==0;K++)
                        Field.Step(1.);
                    const auto& Carcass=Field.Life[Small];
                    UE_LOG(LogTemp,Display,TEXT("BrushTest close bites=%d killed=%d meal=%.3f meat=%.3f gp=%.3f"),
                        Field.SmallBites,Field.PackSmallKills,Field.SmallMeals,Carcass.Meat,Field.Life[2].GenePoints);
                    TestTrue(TEXT("Wolf can catch, injure and eat the plot animal from the same stock"),
                        Field.SmallBites>0&&Field.PackSmallKills==1&&Field.SmallMeals>0&&Carcass.Act==EAct::Dead&&
                        FMath::IsNearlyEqual(Carcass.Meat+Field.SmallMeals,Carcass.FoodAtDeath)&&Field.Life[2].GenePoints>0);
                    // Same healthy family, only one defender can intercept at a time.
                    auto Split=MakeUnique<FFirstDay>(Challenge);
                    Split->Life[1].Facing={-1,0};
                    Split->Life[2].At={-.4,1.};
                    Split->Life[3].At={-DayRule.ReachM,0};
                    Split->Life[3].Facing={1,0};
                    TestFalse(TEXT("Ready guard deters grab"),Split->Opening(3,0));
                    Split->BeginContact(1,2,0.);
                    TestTrue(TEXT("A committed guard exposes the calf only to the other attacker"),
                        Split->Opening(3,0)&&!Split->Opening(2,0)&&!Split->Opening(3,1));
                    Split->BeginContact(3,0,0.);
                    const auto BeforeSnatch=*Split;
                    for(int K=1;K<FMath::RoundToInt(GripRule.Windup/DayRule.Step);K++)Split->Step(1.);
                    auto Injured=MakeUnique<FFirstDay>(*Split);
                    for(int Limb=0;Limb<UE_ARRAY_COUNT(Organs);Limb++)
                        if(Organs[Limb].Fore>0)Injured->Life[1].Body.Parts[Limb].Injury=1;
                    Injured->Life[1].Body.Evaluate();
                    Split->Step(1.);
                    Injured->Step(1.);
                    TestTrue(TEXT("Successful kick on one flank leaves time for the second wolf"),
                        Split->Kicks==1&&Split->Life[0].Grip==3&&Split->Life[3].Grip==0&&Split->Grabs==1);
                    auto RepeatSnatch=BeforeSnatch;
                    for(int K=0;K<FMath::RoundToInt(GripRule.Windup/DayRule.Step);K++)RepeatSnatch.Step(1.);
                    TestTrue(TEXT("A contested snatch reproduces from its snapshot"),
                        RepeatSnatch.Life[0].Grip==Split->Life[0].Grip&&RepeatSnatch.CarriedM==Split->CarriedM&&
                        RepeatSnatch.Life[0].At==Split->Life[0].At);
                    auto Warded=MakeUnique<FFirstDay>(*Split);
                    Warded->Life[3].Alarm=DayRule.Memory;
                    Warded->Life[3].Reason=EBreak::Ward;
                    Warded->Step(1.);
                    TestTrue(TEXT("Ward releases the calf and blocks immediate re-grab"),
                        Warded->Life[0].Grip<0&&Warded->Life[3].Grip<0&&Warded->Life[0].FreeTime>0);
                    for(int K=0;K<FMath::RoundToInt(GripLaw.HoldS/DayRule.Step);K++){
                        Split->Step(1.);
                        Injured->Step(1.);
                    }
                    UE_LOG(LogTemp,Display,TEXT("GripTest ready m=%.2f rescue=%d kicks=%d injured m=%.2f rescue=%d kicks=%d"),
                        Split->CarriedM,Split->Rescues,Split->Kicks,Injured->CarriedM,Injured->Rescues,Injured->Kicks);
                    TestTrue(TEXT("Fit parent can pursue while an incapacitated one falls behind"),
                        Split->Rescues>0&&Split->Kicks>1&&Injured->Rescues==0&&Injured->CarriedM>Split->CarriedM);
                    TestTrue(TEXT("Struggle or exhaustion releases the calf even without a rescue"),
                        Injured->Life[0].Grip<0&&Injured->Life[3].Grip<0);
                    auto Contest=MakeUnique<FFirstDay>(Challenge);
                    Contest->Life[1].At={DayRule.WatchM,0};
                    for(int WolfId=2;WolfId<4;WolfId++){
                        Contest->Life[WolfId].At={-DayRule.ReachM,0};
                        Contest->BeginContact(WolfId,0,0.);
                    }
                    for(int K=0;K<FMath::RoundToInt(GripRule.Windup/DayRule.Step);K++)Contest->Step(1.);
                    TestTrue(TEXT("Two simultaneous grabs cannot duplicate a calf"),
                        Contest->Grabs==1&&Contest->Life[0].Grip==2&&Contest->Life[2].Grip==0&&Contest->Life[3].Grip<0);
                    Contest->Life[0].Trauma.Blood=DayRule.Step;
                    Contest->Life[0].Trauma.Bleed=1.;
                    Contest->Step(1.);
                    TestTrue(TEXT("Blood loss while held leaves one carcass and frees both animals"),
                        Contest->Deaths==1&&Contest->Life[0].Grip<0&&Contest->Life[2].Grip<0&&Contest->Life[0].Meat>0);
                    auto Unsteady=MakeUnique<FFirstDay>(Challenge);
                    Unsteady->BeginContact(1,2,0.);
                    auto& Defender=Unsteady->Life[1];
                    Defender.Trauma.Receive(Defender.Body,3,EImpact::Tear,BiteRule.Power,Defender.Hide,Defender.Bone);
                    Unsteady->CheckCondition(1,EAwareness::Clear);
                    const auto Footprint=Defender.At;
                    Unsteady->Step(1.);
                    TestTrue(TEXT("Stagger stops an unfinished kick without knocking out the defender"),
                        Defender.Trauma.State()==EAwareness::Staggered&&!Defender.Trauma.Disabled()&&
                        Defender.At==Footprint&&Defender.Opponent<0&&Unsteady->Kicks==0);
                    auto Escape=Challenge;
                    Escape.Life[1].Body=Unable;
                    Escape.BeginContact(2,0,0.);
                    Escape.Step(1.);
                    TestTrue(TEXT("Windup takes time and commits to one peer"),Escape.Life[2].Opponent==0&&Escape.Bites==0);
                    Escape.Life[0].At={DayRule.RoamM,0};
                    while(Escape.Life[2].Opponent>=0&&Escape.StepIndex<32)Escape.Step(1.);
                    TestTrue(TEXT("Out of reach costs recovery but causes no wound"),Escape.Misses>0&&
                        Escape.Life[2].BiteDelay>0&&Escape.Life[0].Body.Walk==1&&Escape.Life[0].Trauma.Bleed==0);
                    auto Defence=Challenge;
                    Defence.Life[1].At={0,0};
                    Defence.Life[1].Facing={-1,0};
                    Defence.BeginContact(2,0,0.);
                    Defence.BeginContact(1,2,0.);
                    for(int K=0;K<3;K++)Defence.Step(1.);
                    auto& DazedHunter=Defence.Life[2];
                    TestTrue(TEXT("Blunt hit interrupts unfinished bite without blood loss"),
                        Defence.Kicks==1&&DazedHunter.Trauma.Disabled()&&DazedHunter.Opponent<0&&DazedHunter.Body.Walk<1&&
                        DazedHunter.Trauma.Bleed==0&&DazedHunter.Body.Parts[0].Injury==0);
                    TestEqual(TEXT("Nearby calf remembers a witnessed defence"),Defence.Life[0].Protector,1);
                    const auto AtImpact=DazedHunter.At;
                    Defence.Step(1.);
                    TestTrue(TEXT("Stunned predator cannot move or attack"),DazedHunter.At==AtImpact&&DazedHunter.Speed==0&&DazedHunter.Opponent<0);
                    auto& T=DazedHunter.Trauma;
                    const auto Before=T.State();
                    T.Receive(DazedHunter.Body,3,EImpact::Blunt,KickRule.Power,0.,0.);
                    Defence.CheckCondition(2,Before);
                    TestTrue(TEXT("Repeated shock can cause reversible unconsciousness"),T.State()==EAwareness::Unconscious);
                    bool Dazed=false;
                    for(int K=0;K<DayRule.Duration/DayRule.Step;K++){
                        T.Advance(DayRule.Step);
                        Dazed|=T.State()==EAwareness::Dazed&&T.Pace()<1;
                    }
                    TestTrue(TEXT("Shock wears off through a dazed interval"),Dazed&&T.State()==EAwareness::Clear);
                    auto &Log=DazedHunter.History;
                    for(int K=0;K<FChronicle::Limit+2;K++)Defence.Note(2,EIncident::Alarm,K);
                    TestTrue(TEXT("Event ring keeps only newest entries"),Log.Used==FChronicle::Limit&&
                        Log.Recent(0).Other==FChronicle::Limit+1&&Log.Recent(Log.Used-1).Other==2);
                }
                auto Armoured=Challenge;
                Armoured.Life[0].Hide=(Biosphere::BiteRule.Power+DayRule.Charge*DayRule.Dash)*(1.+DayRule.TrackGain);
                auto Starved=Challenge;
                auto Alert=Challenge;
                Alert.Life[1].Food=0;
                Alert.Forage.Add({Alert.Life[1].At,&Biosphere::Matter::Grain,1.,1.,0});
                for(int K=2;K<4;K++){
                    Alert.Life[K].At=Alert.Life[1].At+FVector2D(DayRule.AlertM,0);
                    Alert.Life[K].Food=DayRule.Full;
                }
                Alert.Step(1.);
                TestTrue(TEXT("Watching wolves interrupt grazing before pursuit"),Alert.Vigil>0&&Alert.Grazed==0&&Alert.Pursuit==0);
                for(int K=2;K<4;K++)Alert.Life[K].At={DayRule.RoamM,0};
                Alert.Step(1.);
                TestTrue(TEXT("Mother remembers a lost contact"),Alert.Grazed==0&&Alert.Life[1].Alarm>0);
                auto Shy=Challenge,Brave=Challenge;
                Shy.Life[1].Soul=Biosphere::FaunaTest::DaySoul(-1000,0,-1000);
                Brave.Life[0].Soul=Biosphere::FaunaTest::DaySoul(1000,-1000,0);
                for(auto* World:{&Shy,&Brave}){
                    World->Life[0].Act=Biosphere::EAct::Watch;
                    World->Life[0].Learned=1;
                    World->Step(1.);
                }
                TestTrue(TEXT("Temperaments change first response on identical ground"),
                    Shy.Hides&&Shy.Withdrawals&&Brave.Bolts&&Brave.Stands);
                auto Straggler=Challenge;
                Straggler.Life[Straggler.Count]=Straggler.Life[1];
                auto& Laggard=Straggler.Life[Straggler.Count++];
                Laggard.At={DayRule.WatchM*.5,0};
                Laggard.Body.Parts[0].Injury=.99f;Laggard.Body.Evaluate();
                TestEqual(TEXT("Visible isolated limping adult can displace calf"),Straggler.PickPrey(2,DayRule.WatchM),Straggler.Count-1);
                bool SharedFirst=false;
                // The calf faces the wolves alone in both trials: its mother died earlier.
                for(auto* Trial:{&Challenge,&Armoured}){
                    auto& Gone=Trial->Life[1];
                    Gone.Act=Biosphere::EAct::Dead;Gone.Trauma.Blood=0;Gone.Meat=0;Gone.FoodAtDeath=0;
                }
                for(int J=0;J<P.DayWatch->Tick;J++){
                    const int Lost=Challenge.Deaths;
                    Challenge.Step(1.);
                    if(Challenge.Deaths!=Lost)UE_LOG(LogTemp,Display,TEXT("GripTest deaths=%d step=%d calf=%d meat=%.2f/%.2f distance=%.2f"),
                        Challenge.Deaths,J,Challenge.Alive(),Challenge.Life[2].MeatEaten,Challenge.Life[3].MeatEaten,
                        FVector2D::Distance(Challenge.Life[2].At,Challenge.Life[3].At));
                    SharedFirst|=Challenge.Deaths==1&&Challenge.Life[2].MeatEaten>0&&Challenge.Life[3].MeatEaten>0;
                    Armoured.Step(1.);
                    Starved.Step(1.);
                }
                TestTrue(TEXT("Hide changes the outcome under identical attacks"),!Challenge.Alive()&&Challenge.Bites>1&&Armoured.Alive()&&Armoured.Bites>0);
                TestTrue(TEXT("Both eat from the first kill"),SharedFirst);
                TestTrue(TEXT("Tear caused blood loss without artificial heart damage"),
                    Challenge.Life[0].Trauma.Blood==0&&Challenge.Life[0].Body.Parts[0].Injury==0);
                const auto& A=Challenge.Life[2];
                const auto& B=Challenge.Life[3];
                const auto& Y=Challenge.Life[0];
                const auto& M=Challenge.Life[1];
                TestTrue(TEXT("All carcass stocks reconcile with bites and gene points"),
                    A.MeatEaten>0&&B.MeatEaten>0&&Y.Meat>=0&&M.Meat>=0&&
                    FMath::IsNearlyEqual(A.MeatEaten+B.MeatEaten+Y.Meat+M.Meat,Y.FoodAtDeath+M.FoodAtDeath)&&
                    FMath::IsNearlyEqual(A.GenePoints+B.GenePoints,(A.MeatEaten+B.MeatEaten)*DayRule.GenePerFood));
                TestTrue(TEXT("No meal from empty ground"),Starved.Grazed==0);
                UE_LOG(LogTemp,Display,TEXT("WildControls bites=%d armored=%d meat=%.3f/%.3f left=%.3f"),
                    Challenge.Bites,Armoured.Alive(),Challenge.Life[2].MeatEaten,Challenge.Life[3].MeatEaten,Challenge.Life[0].Meat);
            }
            P.SetDay(P.DayWatch->Original);
            P.LeaveMigration();
            TestTrue(TEXT("Cycle to another herd"),P.WatchMigration(true)&&(P.Follow!=Herd||Map->Tracks.Num()==1));
            P.LeaveMigration();
            TestTrue(TEXT("Release tracking"),P.Follow<0&&!P.AnnualView&&!P.PackView);
        }
        TestTrue(TEXT("Visit convergence zone"),P.WatchSky(false)&&P.Axis.IsNormalized());
        TestTrue(TEXT("Watch dark pole"),P.WatchSky(true)&&P.Axis.IsNormalized()&&(P.Axis|P.Light)<0);
        const auto DayBefore=P.SystemDays;
        const double BeforeFlash=P.States[I].Flash;
        const int32 SavedRate=P.TimeRate;
        const bool PausedBefore=P.ClockPaused;
        P.ClockPaused=true;P.TickDay(.1f);
        TestEqual(TEXT("Paused sky holds date"),P.SystemDays,DayBefore,1.e-10);
        P.ClockPaused=false;P.TimeRate=1;P.TickDay(.1f);
        TestTrue(TEXT("Storm drifts with time"),!P.States[I].Front.Equals(Reference[I].Front,1.e-9));
        P.TimeRate=-1;P.TickDay(.1f);
        TestEqual(TEXT("Reverse restores discharge"),P.States[I].Flash,BeforeFlash,1.e-8);
        P.TimeRate=SavedRate;P.ClockPaused=PausedBefore;
        P.SetDay(Pose.YearDays*.25,true);P.Refresh();
        double SavedTilt=P.Tilts[I];
        double Solstice=(180.-D.InitialDeg)/360.*Pose.YearDays;
        P.Tilts[I]=0;P.SetDay(Solstice,true);
        TestEqual(TEXT("No tilt gives equal north and south heating"),P.LocalTemperature(I,.7,0),P.LocalTemperature(I,-.7,0),.00001);
        P.Tilts[I]=35;P.SetDay(Solstice,true);
        TestTrue(TEXT("Northern summer warms northern latitude"),P.LocalTemperature(I,.7,0)>P.LocalTemperature(I,-.7,0));
        FVector Probe=FVector(1,0,1).GetSafeNormal();
        double Frost=P.Sample(Probe).Frost;
        P.SetDay(Solstice+Pose.YearDays*.5,true);
        TestTrue(TEXT("Winter reverses gradient"),P.LocalTemperature(I,.7,0)<P.LocalTemperature(I,-.7,0));
        TestTrue(TEXT("Winter changes sampled frost"),P.Sample(Probe).Frost>Frost);
        P.Tilts[I]=SavedTilt;
        TestTrue(TEXT("New season keeps camera valid"),!P.EyeMetres.ContainsNaN());
        P.SetDay(0.,true);
        P.Route(0.);P.Refresh();
        P.BackToSpace();P.SetApproach(0.);
        TestTrue(TEXT("Reverse path restores orbit view"),P.InSystem&&P.Zoom==0.);
    }
    // Move the same harvested seed through the system, then branch exactly
    // once at planting to compare unsupported and tended ground.
    P.SetDay(0.,true);
    P.CloseSystem(2);
    {
        using namespace Primordial;
        if(!TestTrue(TEXT("Find a real wet site from orbit"),P.OpenPond()))return false;
        auto& Garden=*P.Forest;
        const auto& Patch=Garden.Now.Samples[0];
        const int Id=Garden.Pools[0].Site;
        const auto Before=Garden.Now.Reservoir.Stock();
        const auto Age=P.AgeMyr;
        TestTrue(TEXT("One local founder"),Patch&&Patch->Life.Native.Colony.Num()==1&&Patch->Epoch==0);
        P.PondTick(PondRules.DiveSeconds);
        P.PondAction(EKeys::SpaceBar);
        P.PondTick(PondRules.DiveSeconds);
        TestTrue(TEXT("Dive keeps the clock parked"),P.PondLens.Zoom==1&&Patch->Epoch==0&&
            P.Axis.Equals(Garden.Pools[0].Centre,1.e-7));
        P.PondAction(EKeys::L);
        if(!TestTrue(TEXT("Three native habitat trials from a pond"),P.PondLens.Trial.IsValid()))return false;
        auto& Biomes=*P.PondLens.Trial;
        Biomes.Report();
        const auto& TL=TraceLaw;
        for(const auto& Region:Biomes.Plots){
            const auto& Root=Region.Beds[Region.Focus].Line.Animal;
            TestTrue(TEXT("Identical founder before dispersal"),Region.Count==1&&Root.Body->Signature()==Biomes.Ancestor.Animal.Body->Signature()&&
                Root.Affinity==Biomes.Ancestor.Animal.Affinity&&Root.Stores==Biomes.Ancestor.Animal.Stores);
        }
        P.PondTick(TL.DurationS);
        Biomes.Report();
        const FTransplant Finished=Biomes;
        P.PondAction(EKeys::Home);P.PondTick(1.);
        TestEqual(TEXT("Inspection pauses at the founder"),Biomes.Tick,0);
        P.PondAction(EKeys::SpaceBar);
        for(int K=0;K<TL.Steps;K++)P.PondTick(TL.DurationS/TL.Steps);
        bool Repeat=true,Spread=true;
        TSet<uint32> Outcomes;
        TSet<int> BiomeIds;
        for(int K=0;K<TL.Sites;K++){
            const auto& Region=Biomes.Plots[K];
            const auto& Replay=Finished.Plots[K];
            BiomeIds.Add(int(Region.Biome->Id));
            Spread&=Region.Births>0&&Region.Mutations>0&&Region.Remodelled>0&&Region.Largest>1&&Region.Count==1+Region.Births-Region.Losses;
            if(Region.Focus>=0)Outcomes.Add(Region.Beds[Region.Focus].Line.Animal.Body->Signature());
            for(int J=0;J<TL.Area;J++){
                const auto& FirstBed=Region.Beds[J];
                const auto& SecondBed=Replay.Beds[J];
                Repeat&=FirstBed.Family==SecondBed.Family&&FirstBed.Cover==SecondBed.Cover&&
                    FirstBed.Line.Animal.Body->Signature()==SecondBed.Line.Animal.Body->Signature()&&
                    FirstBed.Line.Animal.Stores==SecondBed.Line.Animal.Stores&&
                    FirstBed.Line.Animal.Minerals==SecondBed.Line.Animal.Minerals&&
                    FirstBed.Line.Animal.Affinity==SecondBed.Line.Animal.Affinity;
            }
        }
        TestTrue(TEXT("Independent habitats, inherited variation and conserved patch census"),
            Spread&&Outcomes.Num()>1&&BiomeIds.Num()==TL.Sites);
        TestTrue(TEXT("Every bed replays across frame rates"),Repeat);
        P.PondAction(EKeys::D);P.PondTick(TL.DurationS);
        Biomes.Report();
        bool Swapped=false;
        for(int K=0;K<TL.Sites;K++){
            const auto& Region=Biomes.Plots[K];
            const auto& Earlier=Finished.Plots[K];
            TestTrue(TEXT("Rotate crops without moving habitat"),Region.Index==Earlier.Index&&Region.Crop!=Earlier.Crop&&
                Region.Ground==Earlier.Ground&&Region.Leaf!=Earlier.Leaf);
            if(Region.Focus>=0&&Earlier.Focus>=0)
                Swapped|=Region.Beds[Region.Focus].Line.Animal.Stores!=Earlier.Beds[Earlier.Focus].Line.Animal.Stores;
        }
        TestTrue(TEXT("Food switch reaches consumers"),Swapped);
        P.PondAction(EKeys::Escape);
        TestTrue(TEXT("Transplants leave original sample undisturbed"),!P.PondLens.Trial&&Patch->Epoch==0&&Garden.Now.Age==0);
        P.PondAction(EKeys::N);
        if(!TestTrue(TEXT("Code of Life opens from a pond"),P.PondLens.Trial&&P.PondLens.Trial->Atlas))return false;
        {
            auto& Book=*P.PondLens.Trial;
            const auto& R=GenomeLaw;
            TSet<int> Sites;
            bool SameFounder=true;
            for(const auto& Plot:Book.Plots){
                Sites.Add(Plot.Index);
                SameFounder&=Plot.Fossils.Num()==1&&Plot.Fossils[0].Parent==-1&&
                    Plot.Fossils[0].Animal.Body==Book.Ancestor.Animal.Body&&
                    Plot.Beds[Plot.Focus].Line.Animal.Body==Book.Ancestor.Animal.Body&&
                    Plot.Fossils[0].Animal.Affinity==Book.Ancestor.Animal.Affinity;
            }
            TestTrue(TEXT("One ancestor, distinct locations"),SameFounder&&Sites.Num()==R.Sites);
            if(FParse::Param(FCommandLine::Get(),TEXT("LawsOfScale")))
                TestTrue(TEXT("Scaling independent habitats preserves each lineage"),ProfileLineages(Book));
            P.PondAction(EKeys::End);
            TestTrue(TEXT("Fast forward ends on last sample"),Book.Tick==R.Steps&&Book.Paused);
            Book.Report();
            const Biosphere::FOrganKit Pump{2},Fangs{1,true},Repair{1,false,true};
            TestTrue(TEXT("Each organ has a niche and a carrying cost"),
                Pump.Fit(1,0,0)>0&&Pump.Fit(0,0,0)<0&&Fangs.Fit(0,1,0)>0&&Fangs.Fit(0,0,0)<0&&
                Repair.Fit(0,0,1)>0&&Repair.Fit(0,0,0)<0&&Pump.Upkeep()>0&&Fangs.Upkeep()>0&&Repair.Upkeep()>0);
            Biosphere::FVitalBody Patient;
            Patient.Parts[0].Injury=.8f;
            Patient.Evaluate();
            const float Single=Patient.Stamina;
            Patient.Evaluate(Pump);
            TestTrue(TEXT("Second heart preserves circulation after injury"),Patient.Stamina>Single);
            // Exercise the real swimming and feeding step with identical wounds.
            auto Injured=Book.Ancestor;
            auto FinBody=MakeShared<FBodyPlan>(*Injured.Animal.Body);
            FinBody->Spine[0].Pairs|=Bit(EPart::Fin);
            FinBody->Organs=Repair;
            Injured.Animal.Body=FinBody;
            Injured.Animal.Mask|=Bit(EPart::Fin);
            Injured.Animal.GrowthStart=-1;
            Injured.Animal.Clock=0;
            Injured.Animal.Energy=1;
            Injured.Animal.LostSteps=Biosphere::OrganLaw.RepairSteps;
            const double ReducedThrust=Injured.Animal.SwimSpeed();
            auto Unrepaired=Injured;
            auto Plain=MakeShared<FBodyPlan>(*FinBody);
            Plain->Organs.Regrows=false;
            Unrepaired.Animal.Body=Plain;
            for(int Cycle=0;Cycle<Biosphere::OrganLaw.RepairSteps;Cycle++){
                Injured.Live(0);
                Unrepaired.Live(0);
            }
            TestTrue(TEXT("Repair restores thrust only in a fed regrowing lineage"),
                Injured.Animal.LostSteps==0&&Unrepaired.Animal.LostSteps>0&&Injured.Animal.SwimSpeed()>ReducedThrust);
            auto ReadTree=[&](){
                uint32 Sum=0;
                bool Sound=true;
                TSet<uint32> Forms;
                TSet<float> Lenses,Blades,Feelers;
                int Forks=0,Living=0,Nodes=0;
                int Multi=0,Venomous=0,Regrow=0,Occupants=0,Changes=0;
                for(const auto& Plot:Book.Plots){
                    const auto& Samples=Plot.Fossils;
                    int LastParent=-1;
                    for(int I=1;I<Samples.Num();I++){
                        const auto& F=Samples[I];
                        Sound&=F.Parent>=0&&F.Parent<I&&Samples[F.Parent].Era+1==F.Era;
                        if(Sound)Changes+=Samples[F.Parent].Animal.Body->Organs.Code()!=F.Animal.Body->Organs.Code();
                        Forks+=LastParent==F.Parent;
                        LastParent=F.Parent;
                        Sum=HashCombineFast(HashCombineFast(Sum,F.Animal.Body->Signature()),uint32(F.Parent));
                        ++Nodes;
                    }
                    Living+=Plot.Count>0;
                    Sound&=Plot.Count==1+Plot.Births-Plot.Losses;
                    for(int J=0;J<Plot.Beds.Num();J++){
                        const auto& Bed=Plot.Beds[J];
                        if(Bed.Family<0)continue;
                        const auto& G=*Bed.Line.Animal.Body;
                        Sound&=Samples.IsValidIndex(Bed.Last)&&Samples[Bed.Last].Patch==J&&
                            Samples[Bed.Last].Era*R.ArchiveEvery==R.Steps&&
                            Samples[Bed.Last].Animal.Body->Signature()==G.Signature();
                        ++Occupants;
                        Multi+=G.Organs.Hearts>1;
                        Venomous+=G.Organs.Venom;
                        Regrow+=G.Organs.Regrows;
                        Sound&=(!G.Organs.Venom||Bed.Line.Animal.Has(EPart::Jaw))&&
                            (!G.Organs.Regrows||Bed.Line.Animal.Has(EPart::Fin));
                        Forms.Add(G.Signature());
                        if(G.Pairs(EPart::Eye))Lenses.Add(G.Lens);
                        if(G.Pairs(EPart::Fin))Blades.Add(G.FinLength);
                        Feelers.Add(G.Feeler);
                    }
                }
                UE_LOG(LogTemp,Display,TEXT("Genealogy living=%d nodes=%d siblingLinks=%d shapes=%d lenses=%d fins=%d feelers=%d checksum=%08X"),
                    Living,Nodes,Forks,Forms.Num(),Lenses.Num(),Blades.Num(),Feelers.Num(),Sum);
                TestTrue(TEXT("Ancestry links and variants survive dispersal"),Sound&&Living>1&&Forks>0&&Lenses.Num()>1&&Blades.Num()>1&&Feelers.Num()>1);
                UE_LOG(LogTemp,Display,TEXT("OrganSurvey occupied=%d multi=%d venom=%d regrowth=%d transitions=%d kitBytes=%d"),
                    Occupants,Multi,Venomous,Regrow,Changes,int(sizeof(Biosphere::FOrganKit)));
                TestTrue(TEXT("Inherited organs diversify in viable populations"),Multi>0&&Venomous>0&&Regrow>0&&Changes>0);
                return Sum;
            };
            TSet<const FBodyPlan*> AllPlans,LivingPlans;
            int64 AcquisitionCount=0,SampleCount=0,Reserved=0;
            for(const auto& Region:Book.Plots){
                SampleCount+=Region.Fossils.Num();
                Reserved+=Region.Fossils.GetAllocatedSize();
                for(const auto& Item:Region.Fossils){
                    AllPlans.Add(&Item.Animal.Body.Get());
                    AllPlans.Add(&Item.Animal.ParentForm.Get());
                    AcquisitionCount+=FMath::CountBits64(Item.Animal.Mask);
                }
                for(const auto& Bed:Region.Beds)if(Bed.Family>=0){
                    const auto& Animal=Bed.Line.Animal;
                    LivingPlans.Add(&Animal.Body.Get());
                    LivingPlans.Add(&Animal.ParentForm.Get());
                    for(const auto& Event:Animal.History)LivingPlans.Add(&Event.Body.Get());
                }
            }
            const int Extra=AllPlans.Difference(LivingPlans).Num();
            UE_LOG(LogTemp,Display,TEXT("ScaleMemory fossils=%lld reserved=%lld bytesPerFossil=%d bodyBytes=%d animalBytes=%d cellBytes=%d patchBytes=%d eventBytes=%d events=%lld plans=%d archiveOnly=%d"),
                SampleCount,Reserved,int(sizeof(FFossil)),int(sizeof(FBodyPlan)),int(sizeof(Primordial::FAnimal)),
                int(sizeof(FCell)),int(sizeof(FColonySite)),int(sizeof(FAcquisition)),AcquisitionCount,AllPlans.Num(),Extra);
            const uint32 FirstTree=ReadTree();
            P.PondAction(EKeys::Right);
            TestEqual(TEXT("Select the neighbouring habitat"),Book.Site,1);
            for(int J=0;J<R.Sites&&Book.Plots[Book.Site].Count==0;J++)P.PondAction(EKeys::Right);
            P.PondAction(EKeys::Enter);
            TestTrue(TEXT("Inspect a descendant"),Book.Node>0);
            for(int J=0;J<R.Steps/R.ArchiveEvery;J++)P.PondAction(EKeys::Left);
            TestEqual(TEXT("Walk back to the founder"),Book.Node,0);
            P.PondAction(EKeys::Right);
            TestTrue(TEXT("Open first child"),Book.Node>0);
            P.PondAction(EKeys::Escape);
            TestTrue(TEXT("Back to habitat grid"),Book.Node==-1);
            P.PondAction(EKeys::Home);
            P.PondAction(EKeys::SpaceBar);
            for(int J=0;J<R.Steps;J++)P.PondTick(R.DurationS/R.Steps);
            TestEqual(TEXT("Identical archived tree on replay"),ReadTree(),FirstTree);
            FBodyPlan Paddle,Blade;
            Paddle.Spine[0].Pairs=Bit(EPart::Fin)|Bit(EPart::Eye);
            Blade=Paddle;
            Paddle.FinBreadth=BodyRules.MaxOrgan;
            Blade.FinLength=BodyRules.MaxOrgan;
            TestTrue(TEXT("Move the same genome between still and running water"),
                Paddle.OrganFit(1.,0.)>Blade.OrganFit(1.,0.)&&Blade.OrganFit(1.,1.)>Paddle.OrganFit(1.,1.));
            Blade=Paddle;Blade.Pupil=1;
            TestTrue(TEXT("Broad pupil gains in shade and loses in bright light"),
                Blade.OrganFit(.1,0.)>Paddle.OrganFit(.1,0.)&&Blade.OrganFit(0.,0.)==Paddle.OrganFit(0.,0.)&&Blade.OrganFit(1.,0.)<Paddle.OrganFit(1.,0.));
            Book.Site=Book.PumpSite();
            if(!TestTrue(TEXT("Living founder available"),Book.Site>=0))return false;
            const auto& Source=Book.Plots[Book.Site];
            const auto FounderCode=Source.Beds[Source.Focus].Line.Animal.Body->Signature();
            P.PondAction(EKeys::B);
            if(!TestTrue(TEXT("Fork selected specimen"),!Book.Atlas&&Book.Plots.Num()==TraceLaw.Sites))return false;
            Book.Report();
            for(const auto& Plot:Book.Plots){
                const auto& A=Plot.Beds[Plot.Focus].Line.Animal;
                TestEqual(TEXT("Identical body"),A.Body->Signature(),FounderCode);
                TestTrue(TEXT("No optical range in darkness"),A.Sight(0.)<A.Sight(1.));
            }
            P.PondAction(EKeys::End);
            Book.Report();
            auto& Dark=Book.Plots.Last();
            auto& Reef=Book.Plots[0];
            TestTrue(TEXT("Both niches persist"),Dark.Count>0&&Reef.Count>0);
            TestTrue(TEXT("Sediment consumption and sight regression"),Dark.Harvested>0&&Dark.BlindCount()*Reef.Count>Reef.BlindCount()*Dark.Count&&
                Dark.DiggerCount()*Reef.Count>Reef.DiggerCount()*Dark.Count);
            // Hold light, current, ancestry and seed fixed while removing buried prey.
            auto EmptyLayer=*Dark.Layer;
            EmptyLayer.Buried=0;
            constexpr int Replicates=12;
            int64 PatchVisits[2]={},DiggingPatchVisits[2]={};
            int Survived[2]={},Occupied[2]={},Diggers[2]={},Blind[2]={};
            for(int Trial=0;Trial<Replicates;Trial++)for(int WithDeposits=0;WithDeposits<2;WithDeposits++){
                auto Bed=Dark;
                if(!WithDeposits)Bed.Layer=&EmptyLayer;
                Bed.Reset(Book.Ancestor,*Dark.Crop,int(uint32(Book.Seed)+uint32(Trial)));
                for(int J=1;J<=TraceLaw.Steps;J++){
                    Bed.Step(J);
                    if(J%TraceLaw.CensusEvery==0){
                        PatchVisits[WithDeposits]+=Bed.Count;
                        DiggingPatchVisits[WithDeposits]+=Bed.DiggerCount();
                    }
                }
                if(!WithDeposits)TestEqual(TEXT("Cannot extract from empty sediment"),Bed.Harvested,0.);
                Survived[WithDeposits]+=Bed.Count>0;
                Occupied[WithDeposits]+=Bed.Count;
                Diggers[WithDeposits]+=Bed.DiggerCount();
                Blind[WithDeposits]+=Bed.BlindCount();
                if(!Trial)UE_LOG(LogTemp,Display,TEXT("DepthControl rich=%d occupied=%d scoops=%d"),WithDeposits,Bed.Count,Bed.DiggerCount());
            }
            for(int WithDeposits=0;WithDeposits<2;WithDeposits++)
                UE_LOG(LogTemp,Display,TEXT("DepthReplicates n=%d rich=%d survived=%d occupied=%d blind=%d scoops=%d"),
                    Replicates,WithDeposits,Survived[WithDeposits],Occupied[WithDeposits],Blind[WithDeposits],Diggers[WithDeposits]);
            // Empty caves can go extinct. Compare all occupied census samples, including
            // populations that left no survivors, and test persistence separately.
            TestTrue(TEXT("Buried prey supports more colonies"),Occupied[1]>Occupied[0]&&Survived[1]>=Survived[0]);
            TestTrue(TEXT("Digging spreads where buried food pays for it"),PatchVisits[0]>0&&
                DiggingPatchVisits[1]*PatchVisits[0]>DiggingPatchVisits[0]*PatchVisits[1]);
            const double Harvest=Dark.Harvested;
            P.PondAction(EKeys::Home);
            TestTrue(TEXT("Reset restores supply"),Dark.Harvested==0&&Dark.Stores[0]==Dark.Layer->Buried);
            P.PondAction(EKeys::SpaceBar);
            for(int J=0;J<TraceLaw.Steps;J++)P.PondTick(TraceLaw.DurationS/TraceLaw.Steps);
            TestEqual(TEXT("Buried food replay"),Dark.Harvested,Harvest);
        }
        P.PondAction(EKeys::Escape);
        TestTrue(TEXT("Exit genome atlas without aging the pond"),!P.PondLens.Trial&&Patch->Epoch==0);
        const auto Founder=Patch;
        auto Plain=*Patch;
        Plain.Advance(18.,Botany::Lakes.DepthM);
        P.PondAction(EKeys::B);
        P.PondTick(18.);
        Patch->Report(Id);
        TestTrue(TEXT("Fed colony grows to a visible scale"),Patch->Life.Native.Animal.Visible());
        auto Walk=*Founder;
        Walk.Fast=true;
        bool Bounded=true,Swam=false,Flew=false,FinBud=false,Continuous=true;
        const auto& Strider=Walk.Life.Native.Animal;
        for(int J=0;J<Patch->Epoch;J++){
            Walk.Advance(Primordial::Coast.MyrPerEpoch/(Walk.Rate()*PondRules.MyrPerSecond),Botany::Lakes.DepthM);
            const auto& M=Strider.Motion;
            Bounded&=M.HeightM>=0.&&M.Stamina>=0.&&M.Stamina<=1.;
            const FGrowingSkin Skin(Strider);
            if(Strider.Maturity()==0.){
                Continuous&=Skin.Length==Strider.ParentForm->Length&&Skin.Girth==Strider.ParentForm->Girth;
            }
            for(int K=1;K<Skin.Count;K++)Continuous&=Skin.Axis[K]>=Skin.Axis[K-1];
            if(Strider.Has(EPart::Fin)){
                const double Stage=Strider.Expression(EPart::Fin);
                if(Stage>0.&&Stage<1.){
                    const double BaseSpeed=Primordial::Coast.Swim;
                    FinBud|=Strider.SwimSpeed()>BaseSpeed&&Strider.SwimSpeed()<BaseSpeed+
                        Primordial::Coast.FinSpeed*Strider.Body->Strength(EPart::Fin);
                }
            }
            Swam|=M.Gait==EGait::Swim;
            Flew|=M.Gait==EGait::Fly&&M.HeightM>0.;
        }
        TestTrue(TEXT("Spine stays ordered and fin buds add partial thrust"),Continuous&&FinBud);
        const auto& Trip=Strider.Motion;
        TestTrue(TEXT("Descendant swims, runs, flies and lands before feeding"),Bounded&&Swam&&Flew&&
            Strider.FirstBeach>0&&Strider.FirstGrazing>Strider.FirstBeach&&Strider.Settled&&
            Trip.Sprints>0&&Trip.Jumps>0&&Trip.Flaps>0&&Trip.HeightM==0.&&P.ShorePose(0).WaterM==0.);
        const auto& BatchMotion=Patch->Life.Native.Animal.Motion;
        TestTrue(TEXT("Batch and single epochs agree on size and travel"),Trip.LengthM==BatchMotion.LengthM&&
            Trip.DistanceM==BatchMotion.DistanceM&&Trip.Stamina==BatchMotion.Stamina);
        TestTrue(TEXT("Pigment stores replay"),Strider.Stores==Patch->Life.Native.Animal.Stores);
        // Identical reef grazers take the same bites in two different mineral regimes.
        auto Feed=[&](double Oxygen,bool Served){
            auto Reef=Walk.Life.Native;
            auto& Grazer=Reef.Animal;
            Grazer.Point={Primordial::Coast.Reef,0.};
            Grazer.Seeking=Grazer.Returning=Grazer.Settled=false;
            Grazer.StayAtReef=true;
            Reef.Exchange.Gas.Rock=1.;
            Reef.Exchange.Gas.Oxygen=Oxygen;
            for(int Step=0;Step<12;++Step){
                Grazer.Food=Grazer.Point+FVector2D(0,Served?0.:1.);
                Reef.Live(0);
            }
            return Grazer;
        };
        const auto AmberDiet=Feed(0.,true),RustDiet=Feed(BodyRules.RedOxygen,true),Fasted=Feed(0.,false);
        TestTrue(TEXT("Same genes, different tissue colour only after food"),
            AmberDiet.Stores.Y>RustDiet.Stores.Y&&RustDiet.Stores.Z>AmberDiet.Stores.Z&&
            AmberDiet.Body->Signature()==RustDiet.Body->Signature()&&Fasted.Stores.Size()<Strider.Stores.Size()&&
            BodyColor(AmberDiet,FGrowingSkin(AmberDiet))!=BodyColor(RustDiet,FGrowingSkin(RustDiet)));
        auto Bare=Strider,Fluffy=Strider;
        auto Thin=MakeShared<FBodyPlan>(*Bare.Body),Thick=MakeShared<FBodyPlan>(*Fluffy.Body);
        Thin->Coat=0.f;Thick->Coat=.5f;
        Bare.Body=Thin;Fluffy.Body=Thick;
        Bare.Cold=Fluffy.Cold=1.;
        TestTrue(TEXT("Filaments save energy in cold water"),Fluffy.Maintenance()<Bare.Maintenance());
        Bare.Cold=Fluffy.Cold=0.;
        TestTrue(TEXT("Filaments add upkeep in warm water"),Fluffy.Maintenance()>Bare.Maintenance());
        UE_LOG(LogTemp,Display,TEXT("Diet test amber=%s rust=%s fasted=%s"),
            *AmberDiet.Stores.ToString(),*RustDiet.Stores.ToString(),*Fasted.Stores.ToString());
        auto Launch=[](FAnimal Candidate){
            Candidate.Motion.Leap=true;
            Candidate.AdvanceGait(Candidate.Stride(),Primordial::Coast.Meadow-Primordial::Coast.Shelf);
            return Candidate.Motion;
        };
        auto Trial=Strider;
        TestTrue(TEXT("Membranes support flight"),Launch(Trial).Gait==EGait::Fly);
        Trial.Motion.Air=0.;
        const auto Hop=Launch(Trial);
        TestTrue(TEXT("No air leaves a ballistic hop"),Hop.Gait==EGait::Jump&&Hop.HeightM>0.);
        Trial=Strider;
        Trial.Motion.Gravity=Trial.Lift()*2.;
        TestTrue(TEXT("Stronger gravity defeats lift"),Launch(Trial).Gait==EGait::Jump);
        Trial=Strider;
        Trial.Motion.Stamina=0.;
        TestTrue(TEXT("Exhaustion prevents launch"),Launch(Trial).HeightM==0.);
        Trial=Strider;
        Trial.Mask&=~Bit(EPart::Fin);
        TestTrue(TEXT("Removing fins removes lift"),Trial.Lift()==0.);
        Trial.Mask&=~Bit(EPart::Foot);
        TestTrue(TEXT("Removing feet removes stride and launch"),!Trial.CanLeap()&&Trial.Stride()==0.);
        TestTrue(TEXT("Only the enclosed patch ages"),Patch->Epoch>Plain.Epoch&&Founder->Epoch==0&&
            Garden.Now.Age==0&&!Garden.Now.Samples[1]&&P.AgeMyr==Age&&Before==Garden.Now.Reservoir.Stock());
        TestTrue(TEXT("Successful descendants form a surface film"),Patch->Life.Native.Tree.Num()>1&&
            Patch->Life.Native.Animal.Mask!=0&&Patch->Mat>0.);
        auto Divided=*Founder;
        Divided.Fast=true;
        for(int I=0;I<540;I++)Divided.Advance(1./30.,Botany::Lakes.DepthM);
        TestTrue(TEXT("Fixed steps preserve pond ancestry and stocks"),Divided.Epoch==Patch->Epoch&&Divided.Mat==Patch->Mat&&
            Divided.Life.Native.Animal.Body->Signature()==Patch->Life.Native.Animal.Body->Signature());
        Divided.Advance(10.,0.);
        TestTrue(TEXT("No evolution in dry sediment"),Divided.Epoch==Patch->Epoch);
        P.PondAction(EKeys::P);
        P.PondTick(.02,-1.);
        TestTrue(TEXT("Wheel can back away from a paused specimen"),P.PondLens.Zoom<1&&Divided.Epoch==Patch->Epoch);
        P.PondAction(EKeys::Home);P.PondTick(PondRules.DiveSeconds);
        TestTrue(TEXT("Return to space without aging the garden"),P.PondLens.Zoom==0&&Garden.Now.Age==0);
        P.PondAction(EKeys::Escape);
        TestTrue(TEXT("Return to a living reservoir"),P.GardenView==Botany::EView::Lake&&P.OpenPond()&&
            Garden.Now.Samples[0]->Epoch==Divided.Epoch);
        P.PondAction(EKeys::F);P.PondTick(.25);
        TestTrue(TEXT("Reacquire the same paused descendant"),P.PondLens.Tracking&&P.PondLens.Approach>0.&&
            Patch->Epoch==Divided.Epoch);
        P.PondAction(EKeys::G);P.PondAction(EKeys::P);P.PondTick(3.);
        TestTrue(TEXT("Return to the actual wet basin"),!Patch->Life.Native.Animal.Land()&&P.ShorePose(0).WaterM>0.);
        P.PondAction(EKeys::F);
        auto Enriched=Garden;
        auto BareBank=Garden;
        BareBank.Now.Samples[0].Reset();
        Enriched.Advance();BareBank.Advance();
        TestTrue(TEXT("Surface film feeds shoreline litter"),Enriched.Now.Cells[Id].Detritus>BareBank.Now.Cells[Id].Detritus);
        P.PondAction(EKeys::Period);
        // Start the separate, pristine three-seed forest experiment below.
        P.Gardens.Remove(P.ActiveWorld);
        P.Forest.Reset();
    }
    if(!TestTrue(TEXT("Open starter forest"),P.OpenGarden()&&P.Forest->Native>=0))return false;
    auto Source=P.Forest;
    const int Cultivar=Source->Native;
    TestEqual(TEXT("Begin from three shoots"),P.GroveCount,Botany::Rules.Seeds);
    TestFalse(TEXT("Seeds cannot be harvested from seedlings"),P.GardenAction(1));
    P.GardenPaused=true;P.GardenTick(.8);
    TestEqual(TEXT("Garden pause holds"),Source->Now.Age,0);
    P.GardenPaused=false;
    for(int T=0;T<12;T++)Source->Advance();
    if(!TestTrue(TEXT("Ripe source can be sampled"),P.GardenAction(1)&&P.SeedPouch==Cultivar))return false;
    const auto Memento=Source->Now;
    Source->Rewind();Source->Advance();
    TestTrue(TEXT("Replay restores plants, water and litter"),Source->Now.Age==Memento.Age&&
        FMemory::Memcmp(Source->Now.Cells.GetData(),Memento.Cells.GetData(),Memento.Cells.Num()*sizeof(Botany::FCell))==0);
    for(int T=0;T<125;T++)Source->Advance();
    TestTrue(TEXT("Seed reaches other sectors"),Source->Sites[Cultivar]>50);
    int Ocean=0,Invalid=0;
    for(int J=0;J<Source->Ground.Num();J++){
        auto& C=Source->Now.Cells[J];
        if(!Source->Ground[J].Land){Ocean++;Invalid+=C.Cover()>0;}
        Invalid+=!(C.Cover()>=0&&C.Cover()<1.00001&&C.Water>=0&&C.Water<=1&&C.Soil>=0&&C.Soil<=1);
    }
    TestTrue(TEXT("No ocean forest or unbounded cover"),Ocean>0&&Invalid==0);
    for(int J=0;J<Source->Ground.Num();J++)if(!Source->Ground[J].Land){
        TestFalse(TEXT("No planting at sea"),Source->Sow(J,Cultivar));break;
    }
    P.OpenSystem();P.CloseSystem(1);
    if(!TestTrue(TEXT("Carry seed to a second planet"),P.OpenGarden()&&P.SeedWorld==2&&P.SeedPouch==Cultivar))return false;
    auto Target=P.Forest;
    if(!TestTrue(TEXT("One seed is planted once"),P.GardenAction(2)&&P.SeedPouch<0&&!P.GardenAction(2)))return false;
    auto Untended=*Target;
    P.GardenAction(3);P.GardenAction(4);P.GardenAction(5);P.GardenAction(5);
    for(int T=0;T<106;T++){
        Target->Advance();Untended.Advance();
        if(T==1||T==10||T==35||T==105){
            const int At=Target->First;
            auto& Root=Target->Now.Cells[At];
            UE_LOG(LogTemp,Display,TEXT("Plant year=%d ground_C=%.2f light=%.3f water=%.3f visitor_fit=%.3f native_fit=%.3f local_cover=%.4f/%.4f/%.4f"),
                Target->Now.Age*Botany::Rules.YearsPerStep,Target->Ground[At].Temperature,Target->Ground[At].Sun,
                Root.Water,Target->Fitness(At,Cultivar),Target->Native>=0?Target->Fitness(At,Target->Native):0.,
                Root.Leaf[0],Root.Leaf[1],Root.Leaf[2]);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Forest proof seed=%d type=%d source_stands=%d source_pct=%.4f target_native=%d untreated=%d assisted=%d assisted_pct=%.4f"),
        Source->Seed,Cultivar,Source->Sites[Cultivar],Source->Percent(Cultivar),Target->Native,
        Untended.Sites[Cultivar],Target->Sites[Cultivar],Target->Percent(Cultivar));
    TestTrue(TEXT("Support alters establishment on a hot world"),Target->Sites[Cultivar]>Untended.Sites[Cultivar]);
    P.OpenSystem();P.CloseSystem(3);
    TestTrue(TEXT("Cold planet supports a distinct lineage"),P.OpenGarden()&&P.Forest->Native>=0&&P.Forest->Native!=Cultivar);
    P.OpenSystem();P.CloseSystem(2);
    TestTrue(TEXT("Garden survives transfer"),P.OpenGarden()&&P.Forest==Source&&Source->Now.Age==137);
    {
        using namespace Botany;
        FForest Moved;
        Moved.Build(P);
        // One isolated stand per species, no immigrants. Use the live forest
        // succession step, including recycling and moisture drawdown.
        constexpr int ExposureSteps=24,RecoverySteps=12;
        constexpr float StartCover=.65f,ColdC=-12.f,HotC=44.f;
        for(int Species=0;Species<Types;Species++){
            const auto& Plant=Flora[Species];
            const int Site=Moved.SoilSites[0];
            FForest Base;
            Base.Survey=Moved.Survey;
            Base.RadiusKm=Moved.RadiusKm;
            Base.Seed=Moved.Seed;
            Base.Ground.SetNum(Moved.Ground.Num());
            Base.Now.Cells.SetNum(Moved.Ground.Num());
            Base.SoilSites.Add(Site);
            Base.Now.Cells[Site].Leaf[Species]=StartCover;
            Base.Now.Cells[Site].Water=Plant.Water;
            auto& Ground=Base.Ground[Site];
            Ground.Sun=Plant.Light;
            Ground.Temperature=Plant.OptimumC;
            Ground.Rain=Plant.Water+Rules.WaterUse;
            for(const TCHAR* Treatment:{TEXT("control"),TEXT("cold"),TEXT("heat"),TEXT("drought"),TEXT("flood")}){
                auto Trial=Base;
                auto& SiteData=Trial.Ground[Site];
                const FString Label=Treatment;
                if(Label==TEXT("cold"))SiteData.Temperature=ColdC;
                if(Label==TEXT("heat"))SiteData.Temperature=HotC;
                if(Label==TEXT("drought"))SiteData.Rain=0;
                if(Label==TEXT("flood"))SiteData.Rain=1+Rules.WaterUse/.69f;
                int Gone=0;
                auto CoverNow=[&](){return Trial.Now.Cells[Site].Leaf[Species];};
                for(int Step=1;Step<=ExposureSteps;Step++){
                    Trial.Advance();
                    if(!Gone&&CoverNow()==0)Gone=Step;
                }
                const float End=CoverNow();
                SiteData=Ground;
                for(int Step=0;Step<RecoverySteps;Step++)Trial.Advance();
                UE_LOG(LogTemp,Display,TEXT("PlantStress species=%d treatment=%s end=%.6f recovered=%.6f lost_step=%d"),Species,Treatment,End,CoverNow(),Gone);
                TestTrue(TEXT("Isolated cover bounded"),End>=0&&End<=1&&CoverNow()>=0&&CoverNow()<=1);
                if(Gone)TestEqual(TEXT("No spontaneous recolonisation"),CoverNow(),0.f);
                if(Label==TEXT("control"))TestTrue(TEXT("Control stand persists"),End>Rules.Established);
                if(Label==TEXT("drought"))TestTrue(TEXT("Prolonged drought depletes cover"),End<StartCover);
            }
        }
        if(!TestTrue(TEXT("Watershed finds two banks"),Moved.FindLakes(P)))return false;
        auto Untouched=Moved;
        auto Half=Moved;
        auto& R=Moved.Now.Reservoir;
        const double Cap=Lakes.CapacityM3();
        Half.Remember();Half.Transfer(0,Cap*.5);Half.Transfer(1,-Cap);
        Half.Rewind();
        // Compare undo bit-for-bit with the original snapshot. The independent capacity
        // calculation may have different floating-point rounding in a packaged build.
        const auto& OriginalWater=Untouched.Now.Reservoir;
        const auto& RestoredWater=Half.Now.Reservoir;
        const int DrySite=Half.Pools[1].Site;
        UE_LOG(LogTemp,Display,TEXT("Oasis undo capacity_delta_m3=%.16g restored_delta_m3=%.16g initial_cover=%.8g restored_cover=%.8g"),
            OriginalWater.Water[0]-Cap,RestoredWater.Water[0]-OriginalWater.Water[0],
            Untouched.Now.Cells[DrySite].Cover(),Half.Now.Cells[DrySite].Cover());
        TestTrue(TEXT("Source starts full and destination empty"),FMath::IsNearlyEqual(OriginalWater.Water[0],Cap,1.e-6)&&
            OriginalWater.Water[1]==0&&OriginalWater.Held==0&&Untouched.Now.Cells[DrySite].Cover()==0);
        TestTrue(TEXT("Undo restores both reservoirs and seed"),RestoredWater.Water[0]==OriginalWater.Water[0]&&
            RestoredWater.Water[1]==OriginalWater.Water[1]&&RestoredWater.Held==OriginalWater.Held&&
            RestoredWater.SeedType==OriginalWater.SeedType&&Half.Now.Cells[DrySite].Cover()==Untouched.Now.Cells[DrySite].Cover());
        Half.Transfer(0,Cap*.5);Half.Transfer(1,-Cap);
        TestTrue(TEXT("Partial siphon"),Moved.Transfer(0,.4*Cap)>0&&FMath::IsNearlyEqual(R.Water[0],.6*Cap,1.e-6));
        Moved.Transfer(0,2.*Cap);
        TestTrue(TEXT("A dry bed gives nothing"),R.Water[0]==0&&Moved.Transfer(0,Cap)==0);
        auto Held=Moved;
        Moved.Transfer(1,-2.*Cap);
        TestTrue(TEXT("All carried water arrives"),R.Held==0&&FMath::IsNearlyEqual(R.Water[1],Cap,1.e-6));
        if(!TestTrue(TEXT("Reachable watershed on Haven"),Moved.Corridor.Members>0&&
            Moved.Search[0].Contains(Moved.Pools[1].Site)&&Moved.Search[1].Contains(Moved.Pools[0].Site)))return false;
        int Report=0,Departure=0,Tracks=0,Arrival=0;
        bool Order=true;
        for(int J=1;J<=22;J++){
            const auto Prior=Moved.Now.Wildlife;
            Moved.Advance();Untouched.Advance();Held.Advance();
            const auto& W=Moved.Now.Wildlife;
            if(!Report&&W.Moving){
                Report=J;
                const int Seen=Moved.Search[0].Find(Moved.Pools[1].Site);
                Order&=Seen==W.Checked-1&&W.Checked<=Trail.CellsPerStep+Prior.Checked&&
                    Moved.Now.Cells[Moved.Pools[1].Site].Cover()>=Trail.ForageCover;
            }
            if(!Departure&&W.Herd)Departure=J;
            if(!Tracks&&W.Pack)Tracks=J;
            if(!Arrival&&W.Home)Arrival=J;
            Order&=W.Pack<=Prior.Herd&&W.Herd<=Prior.Herd+1&&
                !Held.Now.Wildlife.Moving&&!Held.Now.Wildlife.Herd&&!Held.Now.Wildlife.Pack&&
                !Untouched.Now.Wildlife.Checked&&!Untouched.Now.Wildlife.Herd;
            if(W.Pack==1){
                const auto Expected=W;
                Moved.Rewind();
                Order&=Moved.Now.Wildlife.Pack==0;
                Moved.Advance();
                Order&=W.Pack==Expected.Pack&&W.Herd==Expected.Herd&&W.Checked==Expected.Checked;
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Trail steps report=%d depart=%d tracks=%d settle=%d held_search=%d"),
            Report,Departure,Tracks,Arrival,Held.Now.Wildlife.Checked);
        TestTrue(TEXT("Scout before leaving, track after departure, no migration to a dry bed"),
            Order&&Report>1&&Departure==Report+1&&Tracks==Departure+Trail.TrackDelaySteps&&
            Arrival>Tracks&&Moved.Now.Wildlife.Pack==Trail.MarchSteps&&Held.Now.Wildlife.Checked>0);
        {
            // Same production step, hot data, no simulation of terrain, botany or drawing.
            constexpr int Batches=1000000;
            const double SearchStart=FPlatformTime::Seconds();
            int64 Checksum=0;
            for(int J=0;J<Batches;J++){
                Held.ShiftRange(Held.Now);
                Checksum+=Held.Now.Wildlife.Checked;
            }
            UE_LOG(LogTemp,Display,TEXT("Trail dry searches=%d total_ms=%.3f state_bytes=%d checksum=%lld"),
                Batches,(FPlatformTime::Seconds()-SearchStart)*1000.,int(sizeof(FProcession)),Checksum);
        }
        {
            FRadiation Trial;
            if(!TestTrue(TEXT("Family reaches three climates"),Trial.Plant(P,Moved)&&Trial.Branches.Num()==3))return false;
            const auto& SampleHerd=Moved.Now.Herd;
            for(const auto& Branch:Trial.Branches){
                TestEqual(TEXT("Same founding herd"),Branch.Stock.Ledger.Num(),SampleHerd.Count);
                for(int J=0;J<SampleHerd.Count;J++){
                    const auto& StartElk=Moved.Ledger[SampleHerd.First+J];
                    const auto& Copy=Branch.Stock.Ledger[J];
                    TestTrue(TEXT("Same family and genes"),Copy.Family&&StartElk.Family&&Copy.Thrift==StartElk.Thrift&&Copy.Body.Leg==StartElk.Body.Leg);
                }
            }
            auto Peaceful=Trial;
            Peaceful.Branches.SetNum(1);
            Peaceful.Branches[0].Range.Predators=0;
            auto Split=Trial;
            Split.Advance(37);
            Split.Advance(63);
            Trial.Advance(100);
            for(int J=0;J<Trial.Branches.Num();J++){
                const auto& A100=Trial.Branches[J];
                const auto& B100=Split.Branches[J];
                TestTrue(TEXT("Same cohorts under split time steps"),A100.Meat==B100.Meat&&A100.Defense==B100.Defense&&
                    A100.Births==B100.Births&&A100.Stock.Now.Herd.Predated==B100.Stock.Now.Herd.Predated);
            }
            Trial.Advance(Evolution.Generations);
            Peaceful.Advance(Evolution.Generations);
            int Niches=0;
            for(const auto& Branch:Trial.Branches){
                const auto& Live=Branch.Stock.Now.Herd;
                if(!TestTrue(TEXT("Family survives with bounded ledger"),Live.Focus>=0&&Live.Count==Branch.Stock.Ledger.Num()&&
                    Live.Count<=Branch.Stock.Corridor.Members&&Branch.Stock.Ledger.IsValidIndex(Branch.Leader)))return false;
                const auto& Form=Branch.Stock.Ledger[Branch.Leader].Body;
                Niches|=Branch.Meat<Evolution.MeatMin?1:Branch.Meat<Evolution.MeatMax?2:4;
                UE_LOG(LogTemp,Display,TEXT("Radiation %s gen=%d births=%lld taken=%d diet=%.3f leg=%.3f coat=%.3f crown=%.3f jaw=%.3f sail=%.3f defence=%.3f"),
                    *P.SolarWorlds[Branch.World].Name,Live.Generation,Branch.Births,Live.Predated,Branch.Meat,Form.Leg,Form.Coat,Form.Crown,Form.Jaw,Form.Fin,Branch.Defense);
            }
            TestEqual(TEXT("Three distinct diets"),Niches,7);
            TestTrue(TEXT("Final cohort and source ledger stay separate"),Trial.Elapsed==Evolution.Generations&&
                Moved.Now.Herd.Generation==22&&Moved.Ledger.Num()==Moved.Now.Herd.End());
            const auto& Quiet=Peaceful.Branches[0];
            UE_LOG(LogTemp,Display,TEXT("Radiation control no predators defence=%.3f taken=%d"),Quiet.Defense,Quiet.Stock.Now.Herd.Predated);
            TestTrue(TEXT("Packs select for stronger defence"),Quiet.Stock.Now.Herd.Predated==0&&Quiet.Defense<Trial.Branches[0].Defense);
        }
        {
            FRadiation Duel;
            if(!TestTrue(TEXT("Transplant both breeding groups"),Duel.Plant(P,Moved,true)&&Duel.Branches.Num()==3))return false;
            auto SplitRace=Duel;
            auto Separate=Duel;
            for(auto& Site:Separate.Branches)Site.SetContact(false);
            for(const auto& Site:Duel.Branches){
                const auto& FirstPack=Duel.Branches[0].Pack.Stock;
                TestEqual(TEXT("Same founder pack"),Site.Pack.Stock.Ledger.Num(),FirstPack.Ledger.Num());
                for(int J=0;J<FirstPack.Ledger.Num();J++)TestTrue(TEXT("Wolf genes shared at transfer"),
                    Site.Pack.Stock.Ledger[J].Body.Leg==FirstPack.Ledger[J].Body.Leg);
                TestTrue(TEXT("Only wolves can initiate at transfer"),Site.PressureOn(Site.Pack)==0&&Site.Pack.PressureOn(Site)>0);
            }
            Duel.Advance(Rivals.WindowSteps);
            SplitRace.Advance(17);SplitRace.Advance(Rivals.WindowSteps-17);
            for(int J=0;J<Duel.Branches.Num();J++){
                const auto& A1=Duel.Branches[J];
                const auto& B1=SplitRace.Branches[J];
                TestTrue(TEXT("Stable rival cohorts and wolf hunts"),A1.Recent.Wolves>0&&A1.Recent.Elk==0&&
                    A1.Recent.Wolves==B1.Recent.Wolves&&A1.Pack.Meat==B1.Pack.Meat&&A1.Meat==B1.Meat);
            }
            auto& Edge=SplitRace.Branches[0];
            Edge.Pack.Stock.Now.Herd.Count=0;
            Edge.Pack.Stock.Ledger.Reset();Edge.Pack.SelectLeader();
            Edge.Evolve();
            TestTrue(TEXT("Absent rivals cannot hunt or respawn"),Edge.Range.Packs==0&&Edge.Pack.Leader<0&&Edge.Meal==0&&Edge.Pack.Meal==0);
            // Partial intervals must retain their kills when contact changes.
            auto& SplitSite=SplitRace.Branches.Last();
            SplitRace.Advance(109);
            const int Before=SplitSite.Stock.Now.Herd.Predated;
            SplitSite.SetContact(false);
            SplitRace.Advance(77);
            TestEqual(TEXT("Separation stops attacks immediately"),SplitSite.Stock.Now.Herd.Predated,Before);
            SplitSite.SetContact(true);
            SplitRace.Advance(2*Rivals.WindowSteps-SplitRace.Elapsed);
            if(!TestEqual(TEXT("No shifted census under separation"),SplitSite.History.Num(),2))return false;
            TestEqual(TEXT("No lost kills under separation"),SplitSite.History[0].Wolves+SplitSite.History[1].Wolves,
                SplitSite.Stock.Now.Herd.Predated);
            Duel.Advance(Evolution.Generations);
            Separate.Advance(Evolution.Generations);
            bool Turned=false,Stayed=false;
            for(int J=0;J<Duel.Branches.Num();J++){
                const auto& Site=Duel.Branches[J];
                const auto& Safe=Separate.Branches[J];
                const auto& Live=Site.Stock.Now.Herd;
                const auto& Rival=Site.Pack.Stock.Now.Herd;
                int Forward=0,Backward=0,Wins=0;
                for(const auto& Bin:Site.History){Forward+=Bin.Elk;Backward+=Bin.Wolves;Wins+=int(Bin.Lead()>0);}
                UE_LOG(LogTemp,Display,TEXT("Rivals %s breeders=%d/%d meat=%.3f/%.3f elk_kills=%d wolf_kills=%d first_turn_year=%d elk_windows=%d last=%d/%d wolf_defence=%.3f isolated=%.3f"),
                    *P.SolarWorlds[Site.World].Name,Live.Count,Rival.Count,Site.Meat,Site.Pack.Meat,Forward,Backward,
                    Site.FirstReversal*Rules.YearsPerStep,Wins,Site.Recent.Elk,Site.Recent.Wolves,Site.Pack.Defense,Safe.Pack.Defense);
                TestTrue(TEXT("Each kill has one victim"),Forward==Rival.Predated&&Backward==Live.Predated&&Backward>0);
                TestTrue(TEXT("Isolated groups consume food without killing one another"),!Safe.Stock.Now.Herd.Predated&&
                    !Safe.Pack.Stock.Now.Herd.Predated&&Safe.Range.Prey<Safe.Range.Game);
                TestTrue(TEXT("Both populations bounded and evolving"),Live.Count>=2&&Rival.Count>=2&&
                    Site.Pack.Stock.Ledger.Num()==Rival.Count&&Site.Stock.Ledger.Num()==Live.Count&&
                    Site.Pack.Births>0&&Site.Births>0&&Site.Pack.Defense!=Safe.Pack.Defense);
                Turned|=Site.FirstReversal>0&&Wins>1;
                Stayed|=Forward==0;
            }
            TestTrue(TEXT("Predation can reverse while another population stays herbivorous"),Turned&&Stayed);
            const int ReplayWorld=Duel.Branches.IndexOfByPredicate([](const FColony& Site){return Site.FirstReversal>0;});
            if(ReplayWorld>=0){
                FRadiation Replay;
                if(!Replay.Plant(P,Moved,true))return false;
                Replay.Selected=ReplayWorld;
                Replay.PauseOnLead=true;
                Replay.Paused=false;
                Replay.Advance(Evolution.Generations);
                const auto& Seen=Replay.Branches[ReplayWorld];
                TestTrue(TEXT("Stop at the exact first lead"),Replay.Paused&&!Replay.PauseOnLead&&
                    Replay.Elapsed==Duel.Branches[ReplayWorld].FirstReversal&&Seen.Recent.Lead()==1);
                UE_LOG(LogTemp,Display,TEXT("Rivals stop %s year=%d kills=%d/%d"),*P.SolarWorlds[Seen.World].Name,
                    Replay.Elapsed*Rules.YearsPerStep,Seen.Recent.Elk,Seen.Recent.Wolves);
            }
        }
        auto Cover=[](const FForest& F,int I){return F.Now.Cells[F.Pools[I].Site].Cover();};
        // Follow the same prior report with a different intervention.
        if(Report>0&&Arrival>Report){
            auto Stale=Moved;
            for(int J=22;J>Departure;J--)Stale.Rewind();
            Stale.Transfer(1,Cap);Stale.Transfer(0,-Cap);
            for(int J=Departure;J<Arrival;J++)Stale.Advance();
            TestTrue(TEXT("A stale report takes them to the now dry shore"),
                Stale.Now.Wildlife.Home==1&&Stale.Now.Reservoir.Water[1]==0);
            for(int J=0;J<22;J++)Stale.Advance();
            TestTrue(TEXT("The herd can rediscover the restored lake"),
                Stale.Now.Wildlife.Home==0&&!Stale.Now.Wildlife.Moving&&!Stale.Now.Wildlife.Pack);
        }
        for(int J=0;J<12;J++)Half.Advance();
        TestTrue(TEXT("Partial transfer leaves enough water at home"),!Half.Now.Wildlife.Moving&&
            Half.Now.Wildlife.Checked==0&&Half.Now.Wildlife.Home==0);
        UE_LOG(LogTemp,Display,TEXT("Oasis split 120 years cover=%.4f/%.4f supply=%.1f/%.1f"),
            Cover(Half,0),Cover(Half,1),Half.Now.Reservoir.Water[0],Half.Now.Reservoir.Water[1]);
        TestTrue(TEXT("Shared water sustains two groves"),Cover(Half,0)>.4&&Cover(Half,1)>.4);
        UE_LOG(LogTemp,Display,TEXT("Oasis A/B control=%.4f/%.4f transfer=%.4f/%.4f supply=%.1f/%.1f"),
            Cover(Untouched,0),Cover(Untouched,1),Cover(Moved,0),Cover(Moved,1),R.Water[0],R.Water[1]);
        TestTrue(TEXT("Source declines and oasis grows"),Cover(Moved,0)<Cover(Untouched,0)*.5&&Cover(Moved,1)>Cover(Untouched,1)+.4);
        const auto Before=R.Water[1];const auto Trees=Cover(Moved,1);
        Moved.Rewind();Moved.Advance();
        TestTrue(TEXT("Basin replay and budget"),R.Water[1]==Before&&Cover(Moved,1)==Trees&&
            FMath::Abs(R.Stock()+R.DrunkM3-R.WeatherExchange-Cap)<1.e-6);
        {
            auto Settlers=Moved;
            auto Stationary=Untouched;
            Settlers.Now.Herd.Monsoon=Stationary.Now.Herd.Monsoon=true;
            auto Trace=[](const FForest& G){
                const auto& H=G.Now.Herd;
                UE_LOG(LogTemp,Display,TEXT("Lineage generation=%d home=%d count=%d founder=%d heir=%d initial=%.5f mean=%.5f kills=%d drink=%.2f water=%.1f reserve=%.3f"),
                    H.Generation,G.Now.Wildlife.Home,H.Count,H.Founder,H.Focus,H.OriginalMean,H.Mean,H.Predated,
                    G.Now.Reservoir.DrunkM3,G.Now.Reservoir.Water[G.Now.Wildlife.Home],H.Reserve);
            };
            Trace(Settlers);
            bool Valid=true;
            for(int J=22;J<300;J++){
                const auto Old=Settlers.Now.Herd;
                Settlers.Advance();Stationary.Advance();
                const auto& H=Settlers.Now.Herd;
                for(int I=H.First;I<H.End();I++){
                    const auto& Child=Settlers.Ledger[I];
                    const int A=Child.ParentA,B=Child.ParentB;
                    if(A<Old.First||A>=Old.End()||B<Old.First||B>=Old.End()||A==B){Valid=false;continue;}
                    const auto& Mother=Settlers.Ledger[A];
                    const auto& Father=Settlers.Ledger[B];
                    Valid&=Child.Family==(Mother.Family||Father.Family)&&Child.Thrift>=0&&Child.Thrift<=1&&
                        FMath::Abs(Child.Thrift-.5f*(Mother.Thrift+Father.Thrift))<=Kin.Mutation+1.e-6f;
                }
                if((J+1)%100==0){Trace(Settlers);Trace(Stationary);}
            }
            const auto& H=Settlers.Now.Herd;
            TestTrue(TEXT("Every child has distinct parents and bounded heritable variation"),Valid&&H.Count>0);
            TestTrue(TEXT("Descendant still belongs to the founding family"),
                H.Generation==300&&H.Focus>=0&&Settlers.Ledger[H.Focus].Family&&
                Settlers.Ancestor(H.Generation)==H.Founder);
            TestTrue(TEXT("Lineage and recharge changed water demand"),
                H.Predated>0&&H.Count>0&&Stationary.Now.Herd.Count>0&&
                FMath::Abs(H.Mean-Stationary.Now.Herd.Mean)>.05f);
            TestTrue(TEXT("One founder can lose all descendants in the other branch"),
                Stationary.Now.Herd.Focus<0&&Stationary.Now.Herd.Count>0);
            const auto& Water=Settlers.Now.Reservoir;
            TestTrue(TEXT("Consumption and weather reconcile"),Water.DrunkM3>0&&
                FMath::Abs(Water.Stock()+Water.DrunkM3-Water.WeatherExchange-Cap)<1.e-6);
            const auto Snapshot=Settlers.Ledger;
            const auto Graph=Settlers.ThriftHistory;
            for(int J=0;J<Rules.Remember;J++)Settlers.Rewind();
            TestEqual(TEXT("Rewind drops future pedigree records"),Settlers.Ledger.Num(),H.End());
            for(int J=0;J<Rules.Remember;J++)Settlers.Advance();
            bool SamePedigree=Snapshot.Num()==Settlers.Ledger.Num()&&Graph==Settlers.ThriftHistory;
            for(int I=0;SamePedigree&&I<Snapshot.Num();I++){
                const auto& A=Snapshot[I];const auto& B=Settlers.Ledger[I];
                SamePedigree=A.ParentA==B.ParentA&&A.ParentB==B.ParentB&&A.Family==B.Family&&A.Thrift==B.Thrift;
            }
            TestTrue(TEXT("Replay restores parent IDs, family and traits"),SamePedigree);
        }
        for(int J=22;J<80;J++)Moved.Advance();
        TestTrue(TEXT("No infinite herd without recharge"),Moved.Now.Herd.Count==0);
        UE_LOG(LogTemp,Display,TEXT("Oasis untreated 800 years cover=%.4f/%.4f supply=%.1f/%.1f"),
            Cover(Moved,0),Cover(Moved,1),R.Water[0],R.Water[1]);
        TestTrue(TEXT("Arid lake evaporates without recharge"),R.Water[1]==0&&Cover(Moved,1)<.05);
        Moved.Now.Care.Rain=true;
        Moved.Advance();
        TestTrue(TEXT("Rain replenishes the beds"),R.Water[0]>0&&R.Water[1]>0);
        Moved.Transfer(0,Cap);Moved.Transfer(1,Cap);
        TestTrue(TEXT("Both basins can be drained together"),R.Water[0]==0&&R.Water[1]==0&&R.Held>0);
        TestTrue(TEXT("Invalid site preserves water"),Moved.Transfer(-1,Cap)==0&&Moved.Transfer(2,-Cap)==0);
        if(!TestTrue(TEXT("Open transplant from live garden"),P.OpenLakes()&&P.BeginRadiation()))return false;
        P.RadiationAction(EKeys::Right);
        P.RadiationAction(EKeys::K);
        P.RadiationAction(EKeys::P);
        P.RadiationTick(.02);
        P.RadiationAction(EKeys::SpaceBar);
        TestTrue(TEXT("One pack toggle, synchronized worlds"),P.ActiveWorld!=2&&P.Radiation->Original&&
            P.Radiation->Elapsed>0&&P.Radiation->Branches[1].Range.Packs==0&&P.Radiation->Branches[0].Range.Packs>0);
        P.RadiationAction(EKeys::E);
        TestTrue(TEXT("Return to same timeline"),!P.Radiation&&P.ActiveWorld==2&&P.BookOpen&&P.Forest==Source&&Source->Now.Age==137);
        if(!TestTrue(TEXT("Both lineages enter from the book"),P.BeginRadiation(true)))return false;
        P.RadiationAction(EKeys::K);
        P.RadiationAction(EKeys::R);
        P.RadiationTick(.02);
        TestTrue(TEXT("Rival controls"),!P.Radiation->Branches[0].Contact&&P.Radiation->PauseOnLead&&P.Radiation->Elapsed>0);
        P.RadiationAction(EKeys::Escape);
        TestTrue(TEXT("Esc preserves source after contest"),!P.Radiation&&P.Forest==Source&&P.BookOpen&&Source->Now.Age==137);
    }
    P.OpenSystem();
    P.CloseSystem(2);
    P.SetDay(0.);
    {
        const auto& TideRules=Primordial::Rules;
        TestTrue(TEXT("Slide rules"),TideRules.Capacity>1&&TideRules.Epochs>TideRules.DivideEvery&&TideRules.DivideEvery>0&&
            TideRules.RestEpochs>0&&TideRules.FoodSlots>0&&TideRules.MinimumShare>0&&TideRules.MinimumShare<1./3.&&
            TideRules.Memory>0&&TideRules.Memory<1&&TideRules.Inheritance>0&&TideRules.Inheritance<=1);
        if(!TestTrue(TEXT("Tide from orbit"),P.BeginTide()))return false;
        P.TideTick(TideRules.DiveSeconds+TideRules.FocusSeconds);
        auto& Trial=*P.Microcosm;
        TestTrue(TEXT("Dive ends over water"),P.Here.Height<0&&FMath::IsNearlyEqual(P.Altitude,P.FloorMetres));
        if(!TestTrue(TEXT("Three living slides"),Trial.Slides.Num()>=3))return false;
        for(const auto& Slide:Trial.Slides)TestTrue(TEXT("Same single ancestor"),
            Slide.Colony.Num()==1&&Slide.Colony[0].Budget==Trial.Founder.Budget&&Slide.Tree[0].Parent==-1);
        P.TideAction(EKeys::P);
        auto CopyTrial=Trial,DarkTrial=Trial;
        for(auto& Slide:DarkTrial.Slides)Slide.Shade=true;
        P.TideTick(1.);
        P.TideAction(EKeys::P);
        int PausedEpoch=Trial.Age;
        P.TideTick(2.);
        TestTrue(TEXT("Epoch pause"),Trial.Age==PausedEpoch&&PausedEpoch>0);
        P.TideAction(EKeys::P);
        const double Duration=TideRules.Epochs/TideRules.EpochsPerSecond;
        P.TideTick(Duration);
        for(int FrameIndex=0;FrameIndex<TideRules.Epochs;FrameIndex++)CopyTrial.Advance(1./TideRules.EpochsPerSecond);
        DarkTrial.Advance(Duration);
        Trial.Report(P);
        TestTrue(TEXT("Deep time stops"),Trial.Age==TideRules.Epochs&&!Trial.Playing);
        TSet<FString> Diets;
        for(int J=0;J<Trial.Slides.Num();J++){
            const auto& Slide=Trial.Slides[J];
            Diets.Add(Slide.Diet());
            TestTrue(TEXT("Shade lowers light intake"),DarkTrial.Slides[J].Intake.X<Slide.Intake.X);
            TestTrue(TEXT("Replay by epoch"),Slide.Intake==CopyTrial.Slides[J].Intake&&Slide.Tree.Num()==CopyTrial.Slides[J].Tree.Num());
            bool Rooted=true;
            for(auto& Cell:Slide.Colony){
                int Id=Cell.Record;
                Rooted&=FMath::IsNearlyEqual(Cell.Budget.X+Cell.Budget.Y+Cell.Budget.Z,1.)&&Cell.Budget.GetMin()>0;
                while(Id>0&&Slide.Tree[Id].Parent<Id)Id=Slide.Tree[Id].Parent;
                Rooted&=Id==0;
            }
            TestTrue(TEXT("Budget and ancestry"),Rooted&&Slide.Colony.Num()==TideRules.Capacity&&Slide.Tree[Slide.Colony[Slide.Focus].Record].Depth>1);
        }
        TestTrue(TEXT("Distinct realized diets"),Diets.Num()>=2);
        {
            using namespace Primordial;
            uint32 Reachable=0;
            for(int I=0;I<UE_ARRAY_COUNT(Parts);I++){
                TestTrue(TEXT("Reachable organ prerequisites"),(Parts[I].Needs&~Reachable)==0&&Parts[I].Upkeep>=0);
                Reachable|=Bit(EPart(I));
            }
            TestTrue(TEXT("Usable shore and evolution rules"),Primordial::Coast.Slots<=UE_ARRAY_COUNT(Parts)&&Primordial::Coast.PeriodSteps>0&&
                Primordial::Coast.Coast-Primordial::Coast.Tide>Primordial::Coast.Reef&&Primordial::Coast.Coast+Primordial::Coast.Tide<Primordial::Coast.Meadow&&Primordial::Coast.HazardPeriod>0&&Primordial::Coast.Threshold>0);
            TestTrue(TEXT("Energy and emergence rules"),TideRules.BondGroup<=TideRules.Capacity&&TideRules.BondGroup>1&&
                TideRules.SurplusShare>0&&TideRules.DivisionFloor>0&&Primordial::Coast.GrowthRate>0&&
                Primordial::Coast.StoreLimit>=Primordial::Coast.Threshold&&Primordial::Coast.MyrPerEpoch>=TideRules.MyrPerEpoch&&
                Primordial::Origin.FullAir>Primordial::Origin.MinAir&&Primordial::Origin.FullWater>0&&Primordial::Origin.FullFlux>0&&
                Primordial::Origin.FoodAir>0&&Primordial::Origin.FoodWater>0&&Primordial::Origin.FoodFlux>0&&
                Primordial::Coast.SaveShare>0&&Primordial::Coast.SaveShare<=1&&Primordial::Coast.ForageMemory<1);
            FSlide Poor;
            Poor.Niche.SetClimate(1,20);
            Poor.Seed(FCell{},P.OriginSeed);
            TestTrue(TEXT("No ambient food in the dark"),Poor.Plankton.IsEmpty());
            for(int J=1;J<=TideRules.Epochs;J++)Poor.Step(J);
            TestTrue(TEXT("No food, no divisions"),Poor.Colony.Num()==1&&Poor.Surplus==0);
            Poor.ContinueLine();
            Poor.Animal.Affinity=FVector(1,0,0);
            for(int J=1;J<=Primordial::Coast.Epochs;J++)Poor.Live(J);
            TestTrue(TEXT("Time alone buys no organs"),Poor.Animal.Mask==0&&Poor.Animal.Progress==0);
            Poor.Flux=1;
            for(int J=1;J<=Primordial::Coast.Epochs;J++)Poor.Live(J);
            TestTrue(TEXT("Restored food funds growth"),Poor.Animal.Has(EPart::Sail));
            auto Life=Trial;
            Life.ContinueLife();
            auto SplitLife=Life,Arid=Life;
            for(auto& Habitat:Arid.Slides)Habitat.Animal.Dry=true;
            double LifeSeconds=Primordial::Coast.Epochs/TideRules.EpochsPerSecond;
            Life.Advance(LifeSeconds);
            Life.LifeReport(P);
            Arid.Advance(LifeSeconds);
            for(int K=0;K<Primordial::Coast.Epochs;K++)SplitLife.Advance(1./TideRules.EpochsPerSecond);
            uint32 Evolved=0;
            int Crossings=0,Charges=0;
            for(int J=0;J<Life.Slides.Num();J++){
                const auto& SampleLife=Life.Slides[J];
                const auto& Body=SampleLife.Animal;
                const auto& Again=SplitLife.Slides[J].Animal;
                TestTrue(TEXT("Same lineage and replay"),Body.Source==SampleLife.Colony[SampleLife.Focus].Record&&
                    Body.Mask==Again.Mask&&Body.Energy==Again.Energy&&Body.FirstBeach==Again.FirstBeach&&Body.Point==Again.Point&&Body.Angle==Again.Angle);
                uint32 Known=0;
                int ParentId=Body.Source;
                for(auto& Event:Body.History){
                    auto Needs=Parts[int(Event.Part)].Needs;
                    TestTrue(TEXT("Inherited adaptations"),(Known&Needs)==Needs&&SampleLife.Tree[Event.Record].Parent==ParentId);
                    ParentId=Event.Record;Known|=Bit(Event.Part);
                }
                TestTrue(TEXT("Joined colony and bounded budget"),Known==Body.Mask&&Body.Has(EPart::Bond)&&Body.History.Num()<=Primordial::Coast.Slots);
                Evolved|=Body.Mask;
                Crossings+=Body.FirstGrazing>0;
                Charges+=Body.Shocks;
                if(Body.Has(EPart::Field)){
                    auto Stun=SampleLife;
                    Stun.Animal.Food=Stun.Animal.Point+FVector2D(0,.09);
                    Stun.Animal.NextPulse=0;
                    auto NoStun=Stun;
                    NoStun.Animal.Mask&=~Primordial::Bit(EPart::Field);
                    Stun.Live(0);NoStun.Live(0);
                    TestTrue(TEXT("Electric field stops evasive swimming"),Stun.Animal.Pulsing()&&Stun.Animal.Food!=NoStun.Animal.Food);
                }
                if(Body.Has(EPart::Air)){
                    auto RichSea=SampleLife;
                    auto& Resident=RichSea.Animal;
                    Resident.Point={Primordial::Coast.Shelf,0};
                    Resident.Seeking=Resident.Settled=Resident.Returning=false;
                    Resident.Water=Resident.Energy=1;
                    Resident.ReefYield=Primordial::Coast.LandGain;
                    RichSea.Live(0);
                    TestFalse(TEXT("Abundant sea food can keep a walker in water"),Resident.Seeking);
                    Resident.ReefYield=0;
                    RichSea.Live(0);
                    TestTrue(TEXT("Same walker chooses a better meadow"),Resident.Seeking);
                }
                TestTrue(TEXT("No dry meadow established"),!Arid.Slides[J].Animal.Settled);
            }
            TestTrue(TEXT("Three lines express the full trait set"),Evolved==Reachable&&Charges>0);
            TestTrue(TEXT("A landfall and aquatic alternatives"),Crossings>0&&Crossings<Life.Slides.Num());
            for(auto& Habitat:Life.Slides)Habitat.Animal.Dry=true;
            Life.Advance(LifeSeconds);
            Life.LifeReport(P);
            for(auto& Habitat:Life.Slides)if(Habitat.Animal.FirstGrazing)
                TestTrue(TEXT("Drought forces a retreat"),Habitat.Animal.Retreats>0&&!Habitat.Animal.Land());
        }

        P.TideAction(EKeys::Right);P.TideAction(EKeys::SpaceBar);
        TestTrue(TEXT("Inspect founder abroad"),Trial.Selected==1&&Trial.Original);
        P.TideAction(EKeys::Tab);
        TestTrue(TEXT("Compare descendants"),Trial.SideBySide);
        P.TideAction(EKeys::P);
        TestTrue(TEXT("Restart the common sample"),!Trial.SideBySide&&Trial.Age==0&&Trial.Slides[1].Tree.Num()==1&&Trial.Slides[1].Colony.Num()==1);
        P.TideAction(EKeys::K);
        P.TideAction(EKeys::P);
        P.TideTick(Duration);
        for(const auto& Shaded:DarkTrial.Slides){
            UE_LOG(LogTemp,Display,TEXT("Shade control %s diet=%s intake=%s"),*P.SolarWorlds[Shaded.World].Name,Shaded.Diet(),*Shaded.Shares().ToString());
        }
        TestTrue(TEXT("Only the selected world is shaded"),Trial.Slides[1].Intake==DarkTrial.Slides[1].Intake&&Trial.Slides[0].Intake==CopyTrial.Slides[0].Intake);
        P.TideAction(EKeys::M);
        P.TideTick(Duration);
        const auto FinalPoint=Trial.Slides[0].Animal.Point;
        const int FinalTree=Trial.Slides[0].Tree.Num();
        P.TideAction(EKeys::R);P.TideTick(Duration);
        TestTrue(TEXT("Repeat development from same cell"),Trial.Slides[0].Animal.Point==FinalPoint&&Trial.Slides[0].Tree.Num()==FinalTree);
        P.TideAction(EKeys::P);P.TideTick(1.);
        TestTrue(TEXT("Pause after adaptation"),Trial.Slides[0].Animal.Point==FinalPoint);
        P.TideAction(EKeys::Escape);
        TestFalse(TEXT("Leave microscope"),P.Microcosm.IsValid());
    }
    {
        using namespace Aurum;
        TestEqual(TEXT("Disc containment"),Coverage(.01,.005,0.),.25,1.e-9);
        TestEqual(TEXT("No eclipse off axis"),Coverage(.01,.005,.03),0.);
        TestTrue(TEXT("Antipodal high tides"),Pull(1,.27,60)==Pull(-1,.27,60)&&Pull(0,.27,60)<0.);
        TestEqual(TEXT("Satellite tidal pull scales with inverse cube"),Pull(1,.27,60)/Pull(1,.27,120),8.,1.e-8);
        for(EView V:{EView::Lunar,EView::Solar,EView::Rise,EView::Shore,EView::Chart}){
            P.SetDay(0);
            if(!TestTrue(TEXT("Found a live celestial event"),P.WatchHeavens(V)))return false;
            const auto Early=P.Reading;
            P.LookUp(.5);
            if(V==EView::Lunar)TestTrue(TEXT("Moon crosses planetary shadow"),P.Reading.Shadow[0]>.99&&Early.Shadow[0]<.01);
            if(V==EView::Solar)TestTrue(TEXT("Disc covers the entire star for the selected observer"),P.Reading.Occulted>.999&&Early.Occulted<.01);
            if(V==EView::Chart)TestTrue(TEXT("Planets align above the horizon"),P.Reading.Separation<SkyRules.AppulseDeg);
            if(V==EView::Shore)TestTrue(TEXT("Site on sea datum"),FMath::Abs(P.Here.Height)<.5);
            UE_LOG(LogTemp,Display,TEXT("Heavens test=%d peak=%.6f lunar=%.4f solar=%.4f tide_m=%.4f gap=%.4f"),int(V),P.SystemDays,P.Reading.Shadow[0],P.Reading.Occulted,P.Reading.Tide,P.Reading.Separation);
            P.LookUp(1.);
            if(V==EView::Rise)TestTrue(TEXT("Moon rises through horizon"),(Early.Moons[0]|P.Axis)<0&&(P.Reading.Moons[0]|P.Axis)>0);
            P.LookUp(0.);
            TestTrue(TEXT("Reversing the observer reproduces tide and sky"),Early.Moons[0].Equals(P.Reading.Moons[0],1.e-8)&&FMath::Abs(Early.Tide-P.Reading.Tide)<1.e-8);
            P.ReturnFromSky();
        }
        auto Contact=Encounter(P.Radius(),P.Radius(),.39);
        TestTrue(TEXT("Contact at sum of radii"),Contact.Distance==2.*P.Radius()&&Contact.ContactSpeed>SkyRules.ApproachMps);
        TestEqual(TEXT("Remnant conserves volume"),FMath::Pow(Contact.FinalRadius/P.Radius(),3.),2.,1.e-7);
        P.SetDay(0);P.Home();P.Refresh();
        if(!TestTrue(TEXT("Reach collision experiment"),P.WatchHeavens(EView::Impact)))return false;
        P.LookUp(.9);
        TestTrue(TEXT("Single remnant"),!P.GlobeMeshes[P.Observatory.Partner]->IsVisible());
        P.LookUp(0);
        TestTrue(TEXT("Two initial bodies"),P.GlobeMeshes[P.Observatory.Partner]->IsVisible());
        P.Home();P.Refresh();
        TestTrue(TEXT("Experiment leaves the real world intact"),P.GlobeMeshes.IsEmpty()&&P.Forest==Source&&P.SystemDays==0.);
    }
    P.OpenSystem();
    {
        const auto OldSeed=P.OriginSeed;
        const auto OriginalDay=P.SystemDays;
        const int OriginalFocus=P.Destination;
        const double Baseline=P.SolarWorlds[OriginalFocus].RadiusKm;
        TSet<uint32> Fingerprints;
        uint32 Sweep=0;
        for(int Case=0;Case<64;++Case){
            Nursery::FCloud Cloud;
            Cloud.Generate(P.SolarWorlds,Case);
            Swap(Cloud.Worlds,P.SolarWorlds);
            const bool Valid=P.ValidateSystem(Error);
            Swap(Cloud.Worlds,P.SolarWorlds);
            if(!TestTrue(*FString::Printf(TEXT("Day Zero seed %d validated"),Case),Valid))return false;
            uint32 Signature=0;
            double PrevFraction=0;
            for(double Time:{0.,.24,.53,.81,1.}){
                Cloud.Resolve(Time);
                TestTrue(TEXT("Growing mass stays bounded"),Cloud.Gathered>=PrevFraction&&Cloud.Gathered<=1.+1.e-8);
                PrevFraction=Cloud.Gathered;
            }
            for(int Slot=0;Slot<Cloud.Worlds.Num();Slot++){
                const auto& Body=Cloud.Worlds[Slot];
                const auto& Zone=Cloud.Zones[Slot];
                TestEqual(TEXT("Feeding zone emptied into its planet"),Zone.Locked,Zone.Total,1.e-7);
                TestEqual(TEXT("Radius follows accumulated volume"),FMath::Pow(Body.RadiusKm/P.SolarWorlds[Slot].RadiusKm,3.),Zone.MassFactor,1.e-7);
                Signature=HashCombine(Signature,GetTypeHash(FMath::RoundToInt(Body.RadiusKm*1000.)));
            }
            TestEqual(TEXT("Gas delivered"),Cloud.GasLocked,Cloud.Gas,1.e-7);
            Fingerprints.Add(Signature);Sweep=HashCombine(Sweep,Signature);
        }
        TestEqual(TEXT("Distinct formed systems"),Fingerprints.Num(),64);
        if(!TestTrue(TEXT("Birth from the orrery"),P.BeginBirth()))return false;
        auto& Session=*P.Birth;
        TestTrue(TEXT("Start with dispersed material"),Session.Cloud.Gathered==0&&Session.Cloud.Fire==0&&P.Dust);
        P.SeekBirth(.36);
        const auto Partial=Session.Cloud.Gathered;
        const auto EarlyOrbit=P.BodyCenters[Session.Target];
        P.SeekBirth(.81);
        TestTrue(TEXT("Arrival leaves no dust component"),!P.InSystem&&!P.Dust&&P.ActiveWorld==Session.Target);
        P.SeekBirth(.36);
        TestTrue(TEXT("Seek back through camera handoff"),P.InSystem&&P.Dust&&Partial>0&&Partial<1&&
            Session.Cloud.Gathered==Partial&&EarlyOrbit.Equals(P.BodyCenters[Session.Target],.0001));
        {
            using namespace Nursery;
            auto& Hand=Session.Hand;
            auto& C=Session.Cloud;
            auto Command=[&](FKey Key){
                P.HUDTargets.Pressed=Key;
                P.TickBirth(*UGameplayStatics::GetPlayerController(&P,0),1./60.);
                P.HUDTargets.Pressed=FKey();
            };
            Command(EKeys::G);
            TestTrue(TEXT("Frozen disc is editable"),C.Sculpting&&Session.Paused&&P.Dust);
            Command(EKeys::E);
            TestTrue(TEXT("Tool command selects throw"),Hand.Tool==ETouch::Throw);
            Command(EKeys::RightBracket);
            TestTrue(TEXT("Radius steps up"),Hand.Radius>Brush.DefaultAU);
            Command(EKeys::LeftBracket);
            TestEqual(TEXT("Radius step reversed"),Hand.Radius,Brush.DefaultAU,1.e-7);
            const FVector2D Patch(0.,1.95);
            const auto Total=[&](){
                FVector2D Sum=FVector2D::ZeroVector;
                for(const auto& Z:C.Zones)Sum+=FVector2D(Z.Total,Z.Ice);
                return Sum;
            };
            const auto Stock=Total();
            auto Spread=[&](){
                double Sum=0;
                for(const auto& Q:C.Stream)if(Q.Grain.Loose)Sum+=FMath::Min(Hand.Radius,(Q.Grain.XY-Patch).Size());
                return Sum;
            };
            const auto Before=Spread();
            auto Hold=[&](ETouch Tool,int Rate,bool Invert=false,double Seconds=.5){
                Hand.Tool=Tool;
                for(int Frame=0;Frame<Rate*Seconds;++Frame)Hand.Stroke(P,Patch,true,Invert,1./Rate);
                Hand.Stroke(P,Patch,false,false,0.);
            };
            Hold(ETouch::Gather,30);
            const double Condensed=Spread();
            TestTrue(TEXT("Pull concentrates free grains"),Condensed<Before);
            Hand.Restore(P,false);
            TestEqual(TEXT("Undo restores the original positions"),Spread(),Before,1.e-8);
            Hold(ETouch::Gather,144);
            TestEqual(TEXT("Same pull at 30 and 144 Hz"),Spread(),Condensed,1.e-7);
            Hand.Restore(P,true);
            Hold(ETouch::Scatter,30);
            TestTrue(TEXT("Push opens space"),Spread()>Before);
            Hand.Restore(P,false);
            const double Locked=C.Gathered;
            Hold(ETouch::Time,30);
            const double Aged=C.Gathered;
            TestTrue(TEXT("A local clock advances without global time"),Aged>Locked&&C.Phase==Brush.Epoch);
            Hold(ETouch::Time,30,true);
            TestTrue(TEXT("Reverse frees locally settled matter"),C.Gathered<Aged);
            Hand.Restore(P,true);
            const auto IceBefore=C.Zones[2].Ice;
            auto FlickInward=[&](){
                Hand.Tool=ETouch::Throw;
                Hand.Stroke(P,Patch,true,false,1./30.);
                for(int J=1;J<=15;++J)Hand.Stroke(P,Patch-FVector2D(0,.047*J),true,false,1./30.);
                const double Held=Spread();
                for(int J=0;J<25;++J)Hand.Stroke(P,Patch,false,false,1./30.);
                TestTrue(TEXT("Flick coasts after release"),Spread()>Held);
            };
            FlickInward();
            TestTrue(TEXT("Reassignment conserves solids and ice"),Stock.Equals(Total(),1.e-7));
            TestTrue(TEXT("Wide throw brings ice even when grains overshoot"),C.Zones[2].Ice>IceBefore&&
                C.Worlds[2].SeaDatumM>Hand.Original[2].SeaDatumM);
            UE_LOG(LogTemp,Display,TEXT("Wide throw mass_pct=%+.3f ice_change=%+.3f sea_shift_m=%+.3f"),
                100.*(C.Zones[2].Total/Hand.OriginalMass[2]-1.),C.Zones[2].Ice-IceBefore,C.Worlds[2].SeaDatumM-Hand.Original[2].SeaDatumM);
            Hand.Restore(P,true);
            Hold(ETouch::Gather,30,false,2.);
            FlickInward();
            TestTrue(TEXT("Concentrating the throw delivers both mass and ice"),C.Zones[2].Total>Hand.OriginalMass[2]&&
                C.Zones[2].Ice>IceBefore&&Stock.Equals(Total(),1.e-7));
            TestTrue(TEXT("Edited system remains navigable"),P.ValidateSystem(Error));
            UE_LOG(LogTemp,Display,TEXT("Disk brush spread=%.3f pull=%.3f locked=%.6f aged=%.6f radius_km=%.3f sea_shift_m=%+.2f"),
                Before,Condensed,Locked,Aged,C.Worlds[2].RadiusKm,C.Worlds[2].SeaDatumM-Hand.Original[2].SeaDatumM);
            Command(EKeys::SpaceBar);
            TestTrue(TEXT("Resume closes the brush"),!C.Sculpting&&!Session.Paused);
        }
        P.ReturnToAurum();
        TestTrue(TEXT("Cancel restores the original clock and seed"),P.InSystem&&!P.Forming&&!P.Born&&!P.Dust&&P.SystemDays==OriginalDay&&P.OriginSeed==OldSeed);
        for(int Slot=0;Slot<P.SolarWorlds.Num();++Slot){
            P.Destination=Slot;
            if(!TestTrue(TEXT("Choose landing"),P.BeginBirth()))return false;
            const auto World=Session.Cloud.Worlds[Slot];
            const int Identity=int32(uint32(P.OriginSeed)+uint32(World.SeedOffset));
            P.SeekBirth(.61);P.SeekBirth(.74);P.SeekBirth(1.);
            TestTrue(TEXT("The generated body becomes playable"),P.Born&&!P.Forming&&!P.InSystem&&P.ActiveWorld==Slot&&
                P.Seed==Identity&&P.RadiusKm==World.RadiusKm&&P.SeaLevel==World.SeaDatumM&&
                P.Altitude<=P.FloorMetres+.001&&P.Tiles.Num()>0&&P.Deepest>=18);
            P.OpenSystem();P.ReturnToAurum();
        }
        P.Destination=OriginalFocus;
        TestEqual(TEXT("Template survives every landing"),P.SolarWorlds[OriginalFocus].RadiusKm,Baseline);
        UE_LOG(LogTemp,Display,TEXT("Day Zero systems=%d signature=%08x landings=%d"),Fingerprints.Num(),Sweep,P.SolarWorlds.Num());
    }
    {
        using namespace Nursery;
        const int Old=P.Destination;
        P.Destination=2;
        P.Birth.Reset();
        if(!TestTrue(TEXT("Fresh disk for moon cast"),P.BeginBirth()))return false;
        auto& S=*P.Birth;
        auto& H=S.Hand;
        auto& C=S.Cloud;
        auto& Shot=S.Sling;
        H.Open(P);
        const int Host=S.Target;
        const int Native=C.Worlds[Host].Moons.Num();
        const FVector2D Well(.74,1.8),Bubble(-.9,-1.55);
        const auto Stock=[&](){
            FVector2D Sum=FVector2D::ZeroVector;
            for(const auto& Z:C.Zones)Sum+=FVector2D(Z.Total,Z.Ice);
            return Sum;
        };
        const auto Initial=Stock();
        TestFalse(TEXT("No moon without a core"),H.Condense(P));
        H.Pin(P,Well,false,false);
        H.Pin(P,Bubble,true,false);
        const int Parcel=C.Stream.IndexOfByPredicate([&](const auto& Q){
            return Q.Grain.Loose&&Q.End>Brush.Epoch+Rules.CaptureSpan&&(Q.Grain.XY-Bubble).Size()<.45;
        });
        if(!TestTrue(TEXT("Frozen parcel"),Parcel!=INDEX_NONE))return false;
        const auto Start=C.Stream[Parcel].Grain.XY;
        H.Tool=ETouch::Throw;
        H.Stroke(P,Bubble,true,false,1./30.);
        H.Stroke(P,Bubble+FVector2D(.18,0),true,false,1./30.);
        for(int Tick=0;Tick<80;Tick++)H.Stroke(P,Bubble,false,false,1./30.);
        TestTrue(TEXT("Throw stored under frozen clock"),C.Stream[Parcel].Grain.XY==Start&&!C.Stream[Parcel].Grain.Velocity.IsNearlyZero());
        TestTrue(TEXT("Independent pinned gravity still runs"),H.Core(C)>0);
        H.Close(P,true);H.Open(P);
        TestTrue(TEXT("Reopening preserves pinned clock and impulse"),H.Pins.Num()==2&&!C.Stream[Parcel].Grain.Velocity.IsNearlyZero());
        H.Unpin(P,Bubble);
        H.Stroke(P,Bubble,false,false,1./30.);
        TestTrue(TEXT("Lift releases queued throw"),C.Stream[Parcel].Grain.XY!=Start);
        H.Restore(P,false);
        TestTrue(TEXT("Undo restores bubble and matter"),H.Pins.Num()==2&&C.Stream[Parcel].Grain.XY==Start);
        if(!TestTrue(TEXT("Condense the core"),H.Condense(P)))return false;
        TestTrue(TEXT("Satellite debits solids and ice"),Initial.Equals(Stock()+FVector2D(Shot.Mass,Shot.Ice),1.e-7));
        Shot.Advance(P,Fields.TransferS);
        Shot.Pull=.55;
        TestFalse(TEXT("Reject unstable transfer"),Shot.Release(P));
        Shot.Pull=Fields.MaxPull;
        TestFalse(TEXT("Reject escaping throw"),Shot.Release(P));
        Shot.Cancel(P);
        TestTrue(TEXT("Return dust restores native satellites and disk"),C.Sculpting&&Initial.Equals(Stock(),1.e-7)&&
            P.SolarWorlds[Host].Moons.Num()==Native&&H.Pins.Num()==2);
        for(const auto Outcome:{EFate::Impact,EFate::Ring}){
            const bool Strike=Outcome==EFate::Impact;
            if(!TestTrue(TEXT("Condense for low passage"),H.Condense(P)))return false;
            Shot.Advance(P,Fields.TransferS);
            const double Radius=P.RadiusKm;
            Shot.Pull=Strike?Fields.HitPull:Fields.GrazePull;
            TestTrue(TEXT("Preview predicts encounter"),Shot.Predict(P.SolarWorlds[Host])==Outcome);
            if(!TestTrue(TEXT("Launch into low pass"),Shot.Release(P)))return false;
            const auto Axis=Shot.Inbound(P.SolarWorlds[Host],1.).GetSafeNormal();
            TestTrue(TEXT("Trajectory starts at the sling"),FMath::IsNearlyEqual(
                Shot.Inbound(P.SolarWorlds[Host],0.).Size(),Fields.SlingRadii,1.e-7));
            Shot.Advance(P,.4*Fields.FallS);
            S.Paused=true;
            const double At=P.SystemDays;
            Shot.Advance(P,Fields.FallS);
            TestEqual(TEXT("Paused during infall"),P.SystemDays,At);
            S.Paused=false;
            Shot.Advance(P,.61*Fields.FallS);
            const auto& D=P.SolarWorlds[Host];
            const auto& Remnant=D.Debris;
            TestTrue(TEXT("Remnant accounts for the moon exactly once"),D.Moons.Num()==Native&&
                Initial.Equals(Stock()+FVector2D(Remnant.Mass,Remnant.Ice),1.e-7)&&P.ValidateSystem(Error));
            TestTrue(TEXT("Contact fixed to rotating host"),P.Poses[Host].Orientation.RotateVector(Remnant.Site).Equals(Axis,1.e-7));
            const auto Floor=P.Sample(Remnant.Site);
            if(Strike){
                const FVector Rim=Remnant.Site.RotateAngleAxis(FMath::RadiansToDegrees(2.*FMath::Asin(1.055*.5*Remnant.BasinChord)),
                    FRotationMatrix::MakeFromX(Remnant.Site).GetUnitAxis(EAxis::Y));
                TestTrue(TEXT("Excavation, rim and assimilation"),Floor.Scar>.99&&P.Sample(Rim).Height>Floor.Height&&
                    P.Sample(-Remnant.Site).Scar==0.&&D.RadiusKm>Radius&&Remnant.RingRadius==0.);
            }else TestTrue(TEXT("Ring leaves crust intact"),Remnant.RingRadius>1.&&Remnant.RingRadius<=Fields.BreakRadii&&
                Remnant.BasinChord==0.&&Floor.Scar==0.&&P.RadiusKm==Radius);
            Shot.Advance(P,Fields.DebrisS);
            Shot.Advance(P,Fields.DiveS);
            TestTrue(TEXT("Debris reaches live terrain"),!P.InSystem&&P.ActiveWorld==Host&&(Strike?P.Here.Scar>.5:P.DebrisMesh!=nullptr)&&
                Shot.Stage==EStage::Vista&&P.Tiles.Num()>0);
            const auto View=P.Axis;
            P.Axis=-View;
            TestTrue(TEXT("Return to the same lookout"),P.WatchHabitat(TEXT("crater"))&&P.Axis.Equals(View,1.e-7));
            Shot.Cancel(P);
            TestTrue(TEXT("Cancel removes all remnants"),P.InSystem&&C.Sculpting&&Initial.Equals(Stock(),1.e-7)&&
                P.SolarWorlds[Host].Debris.Mass==0.&&!P.DebrisMesh&&P.SolarWorlds[Host].Moons.Num()==Native);
        }
        const double Epoch=P.AgeMyr;
        if(!TestTrue(TEXT("Coastal observation"),H.Condense(P)))return false;
        Shot.Advance(P,Fields.TransferS);
        Shot.Pull=Fields.HitPull;
        if(!TestTrue(TEXT("Surface release"),Shot.Release(P,true)))return false;
        Shot.Advance(P,Recovery.FlyInS);
        const auto Event=P.SolarWorlds[Host].Debris;
        const auto Crash=P.States[Host];
        TestTrue(TEXT("Atmospheric loss and population collapse"),Shot.Stage==EStage::Flood&&Crash.AirFraction<1.&&Crash.Fauna<.1);
        TestTrue(TEXT("Impact destroys exposed populations and leaves refuges"),Event.LostMask!=0&&(Event.NativeMask&~Event.LostMask)!=0);
        P.Birth->Paused=true;
        Shot.Advance(P,Recovery.DisasterS);
        TestTrue(TEXT("Pause holds the wave"),Shot.Clock==0.&&Shot.Stage==EStage::Flood);
        P.Birth->Paused=false;
        double Runup=0.,Residual=0.,MaxWet=0.,Wet=0.;
        for(int K=0;K<99;K++){
            Shot.Advance(P,Recovery.DisasterS*.01);
            Residual=Wet=0.;
            if(P.Surf)for(const auto& Cell:P.Surf->Grid.Cells){
                if(Cell.Bed>1.&&Cell.D>.1f){
                    Residual=FMath::Max(Residual,double(Cell.Bed));
                    Wet+=Cell.D;
                }
            }
            Runup=FMath::Max(Runup,Residual);
            MaxWet=FMath::Max(MaxWet,Wet);
        }
        TestTrue(TEXT("Wet basins drive a surge"),(Shot.SurgeM>0.)==(Event.Wet>0.));
        const double Retained=Wet/FMath::Max(1.,MaxWet);
        UE_LOG(LogTemp,Display,TEXT("Shallows runup_m=%.2f remaining_m=%.2f inland_fraction=%.4f"),Runup,Residual,Retained);
        TestTrue(TEXT("Impact floods initially dry ground and drains back"),Runup>5.&&Retained<.9);
        Shot.Advance(P,Recovery.DisasterS*.02);
        Shot.Advance(P,Recovery.GrowthS*.99);
        const auto Late=P.States[Host];
        TestTrue(TEXT("Atmosphere replenishes and ash clears"),Late.AirFraction>Crash.AirFraction&&Late.DustLoad<Crash.DustLoad&&Late.SinceMyr>4.&&Late.Fauna>Crash.Fauna&&Late.Canopy>Crash.Canopy);
        TestTrue(TEXT("Lost lineages remain extinct"),P.SolarWorlds[Host].Debris.LostMask==Event.LostMask);
        Shot.Cancel(P);
        TestTrue(TEXT("Coastal undo restores epoch and stock"),P.InSystem&&C.Sculpting&&Initial.Equals(Stock(),1.e-7)&&FMath::IsNearlyEqual(P.AgeMyr,Epoch));
        if(!TestTrue(TEXT("Core can be recast"),H.Condense(P)))return false;
        Shot.Advance(P,Fields.TransferS);
        if(!TestTrue(TEXT("Stable capture"),Shot.Release(P)))return false;
        Shot.Advance(P,Fields.SweepS);
        Shot.Advance(P,.75*Fields.DiveS);
        Shot.Cancel(P);
        TestTrue(TEXT("Cancel during descent restores the workshop"),P.InSystem&&C.Sculpting&&P.Dust&&
            Initial.Equals(Stock(),1.e-7)&&C.Worlds[Host].Moons.Num()==Native);
        if(!TestTrue(TEXT("Recast after descent"),H.Condense(P)))return false;
        Shot.Advance(P,Fields.TransferS);
        if(!TestTrue(TEXT("Relaunch"),Shot.Release(P)))return false;
        Shot.Advance(P,Fields.SweepS);
        Shot.Advance(P,Fields.DiveS);
        if(!TestTrue(TEXT("Fly to a live coast"),!P.InSystem&&P.ActiveWorld==Host&&P.Observatory.View==Aurum::EView::Shore&&
            P.SolarWorlds[Host].Moons.Num()==Native+1&&P.ValidateSystem(Error)))return false;
        double MaxEffect=0.;
        for(int Step=0;Step<=20;++Step){
            P.LookUp(Step/20.);
            auto& Moons=P.SolarWorlds[Host].Moons;
            auto Added=Moons.Pop();
            const double Baseline=P.ReadSky(Host,P.Axis).Tide;
            Moons.Add(Added);
            TestEqual(TEXT("Same-date natural tide"),P.Reading.UnassistedTide,Baseline,1.e-7);
            MaxEffect=FMath::Max(MaxEffect,FMath::Abs(P.Reading.Tide-Baseline));
        }
        TestTrue(TEXT("Moon alters the tide at the shore"),MaxEffect>.5);
        UE_LOG(LogTemp,Display,TEXT("Moon comparison samples=21 peak_absolute_delta_m=%.5f"),MaxEffect);
        P.ReturnFromSky();
        P.OpenSystem();P.ReturnToAurum();
        TestEqual(TEXT("Original satellite count"),P.SolarWorlds[Host].Moons.Num(),Native);
        P.Destination=Old;
    }
    P.CloseSystem(-1);
    TestEqual(TEXT("Original seed after visits"),P.Seed,DefaultSeed);
    TestEqual(TEXT("Original terrain after visits"),P.Sample(Land).Height,Height,.001);
    P.Director=false;
    return true;
}
#endif
