#include "FirstDay.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "HAL/PlatformTime.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGroundScentTest,"Godgame.Genesis.Scent",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)

bool FGroundScentTest::RunTest(const FString& Parameters)
{
    using namespace Biosphere;
    FBloodField Field;
    const FVector2D Here(0,0);
    Field.Track(1,Here,Here,.4,0);
    TestTrue(TEXT("Standing leaves no trail"),Field.Tracks.IsEmpty());
    Field.Track(1,{-1,0},Here,.4,0);
    Field.Track(1,Here,{.1,0},.4,0);
    TestTrue(TEXT("Sub-stride steps leave no duplicate or blood"),
        Field.Tracks.Num()==1&&Field.Drops.IsEmpty()&&Field.Dispersed==0);
    const FScentGrid Fresh(Field);
    TestTrue(TEXT("Exclude the observer even if its diet changes"),
        Fresh.ReadTracks(Here,1,1,1).Quarry.Strength==0);
    const auto Wind=Fluid.Breeze.GetSafeNormal()*4.;
    TestTrue(TEXT("Wind carries a print downwind only at this distance"),
        Fresh.ReadTracks(Wind,2,1,1).Quarry.Strength>0&&Fresh.ReadTracks(-Wind,2,1,1).Quarry.Strength==0);
    Field.Age(3,false);
    const auto Faded=FScentGrid(Field).ReadTracks(Here,2,1,1).Quarry.Strength;
    TestTrue(TEXT("Age weakens the trace"),Faded>0&&Faded<Fresh.ReadTracks(Here,2,1,1).Quarry.Strength);
    Field.Track(1,Here,{2,0},.4,0);
    Field.Track(3,Here,{1,0},2,1);
    Field.Track(2,Here,{1,0},1,1);
    const auto Crossing=FScentGrid(Field).ReadTracks(Here,2,1,1);
    TestTrue(TEXT("At a crossing ignore self and distinguish danger from food"),
        Crossing.Danger.Source==3&&Crossing.Quarry.Source==1&&Crossing.Quarry.At==FVector2D(2,0));
    TestTrue(TEXT("A grazer cannot hunt and a large animal is safe here"),
        FScentGrid(Field).ReadTracks(Here,4,4,0).Quarry.Strength==0&&
        FScentGrid(Field).ReadTracks(Here,4,4,0).Danger.Strength==0);
    Field.Age(1,false);
    Field.Track(1,{2,0},{4,0},.4,0);
    Field.Age(1,false);
    Field.Track(1,{4,0},{12,0},.4,0);
    const FScentGrid Trail(Field);
    TestTrue(TEXT("Follow fresher adjacent prints without seeing a distant endpoint"),
        Trail.ReadTracks({2,0},2,1,1).Quarry.At==FVector2D(4,0)&&
        Trail.ReadTracks({24,0},2,1,1).Quarry.Strength==0);
    auto Rain=Field;
    Rain.Age(3,true);
    Field.Age(3,false);
    TestTrue(TEXT("Rain washes out the same trail sooner"),Rain.Tracks.IsEmpty()&&!Field.Tracks.IsEmpty());
    Field.Age(Fluid.TrackLifeS,false);
    TestTrue(TEXT("Dry scent also expires"),Field.Tracks.IsEmpty()&&FScentGrid(Field).Ground.IsEmpty());

    // The source has already passed. No live body can supply the answer.
    FFirstDay Day;
    Day.Start();
    Day.LiveRange=true;
    Day.Grid.SetNum(FMath::Square(2*Day.GridExtent+1));
    Day.Count=1;
    Day.Life[0]=Day.Life[FFirstDay::FirstHunter];
    auto& Nose=Day.Life[0];
    Nose.Food=0;Nose.At={0,0};Nose.Home=Nose.At;Nose.Facing={1,0};
    Day.StepIndex=Fluid.SniffSteps-1;
    auto Blank=Day;
    Day.BloodField.Track(9,{1.,1.},{2.,1.},.25,0.);
    Day.Step(1.);Blank.Step(1.);
    TestTrue(TEXT("A hungry animal follows a historical print without a live quarry"),
        Day.ScentSteps>0&&Nose.LastKnown==FVector2D(2.,1.)&&Nose.ScentS>0&&Nose.Quarry<0&&
        !Nose.Heard&&!Nose.Seen&&Blank.ScentSteps==0);
    for(int I=0;I<FMath::CeilToInt(Fluid.TrackLifeS/NurseryLaw.Step)+Fluid.SniffSteps;I++)Day.Step(1.);
    TestTrue(TEXT("Real distance travelled leaves fresh prints after the old ones fade"),
        Nose.Travel>Fluid.TrackStrideM&&Day.BloodField.Tracks.ContainsByPredicate([](auto& M){return M.Source==0;})&&
        !Day.BloodField.Tracks.ContainsByPredicate([](auto& M){return M.Source==9;}));
    constexpr int Animals=64,Steps=400;
    int Reads=0,PeakMarks=0;
    SIZE_T PeakBytes=0;
    const double Start=FPlatformTime::Seconds();
    for(int Step=1;Step<=Steps;Step++){
        Field.Age(.05,false);
        for(int I=0;I<Animals;I++){
            const FVector2D At(Step*.1+(I%8)*2.,(I/8)*2.);
            Field.Track(I,At-FVector2D(.1,0),At,I%2?1.:.4,I%2?1.:0.);
        }
        const FScentGrid Grid(Field);
        PeakMarks=FMath::Max(PeakMarks,Field.Tracks.Num());
        PeakBytes=FMath::Max(PeakBytes,SIZE_T(Field.Tracks.GetAllocatedSize()+Grid.Ground.GetAllocatedSize()));
        for(int I=0;I<Animals;I++){
            const auto Reading=Grid.ReadTracks({Step*.1+(I%8)*2.,(I/8)*2.},I,I%2?1.:.4,I%2?1.:0.);
            Reads+=Reading.Danger.Strength>0||Reading.Quarry.Strength>0;
        }
    }
    const double Elapsed=FPlatformTime::Seconds()-Start;
    TestTrue(TEXT("Crowded moving field reaches its bound and stays readable"),PeakMarks==Fluid.MaxTracks&&Reads>0);
    AddInfo(FString::Printf(TEXT("Ground scent %d animals x %d steps, %d readings, peak %d marks, %d bytes/mark, %.1f peak heap bytes/animal (marks + grid), %.3f us/animal/step (age + lay + index + read)"),
        Animals,Steps,Reads,PeakMarks,int(sizeof(FGroundMark)),double(PeakBytes)/Animals,Elapsed*1.e6/(Animals*Steps)));
    return true;
}
#endif
