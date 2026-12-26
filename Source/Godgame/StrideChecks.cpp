#include "StrideWork.h"
#include "Mouth.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGenesisStrideCheck,"Godgame.Genesis.Stride",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FGenesisStrideCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    const auto& R=NurseryLaw;
    FFirstDay Day;
    Day.Start();
    Day.Grid.SetNum(FMath::Square(Day.GridExtent*2+1));
    auto Runner=Day.Life[FFirstDay::FirstHunter];
    Runner.At={0,0};Runner.Facing={1,0};Runner.Act=EAct::Run;
    auto Advance=[&](double Pace,double Direction){
        Runner.LastSpeed=Runner.Speed;Runner.Speed=0;
        Day.Move(Runner,Runner.At+FVector2D(Direction*R.RetreatM,0),Pace);
        return Runner.Speed;
    };
    const FStrideWork Free(Runner,nullptr),Laden(Runner,&Day.Life[FFirstDay::Focus]);
    TestTrue(TEXT("The same legs bank less sharply and spend more when laden"),
        Free.Turn(R.Dash,R.TurnRadiansPerS)>Laden.Turn(R.Dash,R.TurnRadiansPerS)&&
        Free.Cost(1.,0.,0.,R.Dash)<Laden.Cost(1.,0.,0.,R.Dash)&&
        Free.Cost(1.,1.,0.,R.Dash)>Free.Cost(1.,0.,R.Dash,R.Dash));
    const double Launch=Advance(R.Dash,1.);
    for(int I=0;I<12;I++)Advance(R.Dash,1.);
    const double Peak=Runner.Speed;
    const double Brake=Advance(R.Walk,1.);
    const double Reverse=Advance(R.Dash,-1.);
    TestTrue(TEXT("Build speed, brake and bank before reversing"),
        Launch>0&&Launch<R.Walk&&Peak>R.Walk&&Brake<Peak&&Brake>R.Walk&&Reverse<Brake&&
        Runner.Facing.X>0&&Runner.Facing.X<1);
    for(int I=0;I<16;I++)Advance(R.Dash,-1.);
    TestTrue(TEXT("Complete reversal"),Runner.Facing.X<0&&Runner.Speed>R.Walk);

    auto Trial=[&](double Food,float Water,double Speed){
        auto Field=Day;
        auto& A=Field.Life[FFirstDay::FocusKin];
        A.Act=EAct::Rest;A.Debt=1.;A.Food=Food;A.Wind=.5;A.Speed=Speed;
        A.Gut.Water=Water;A.Focus.Core=0;A.Focus.Ready=A.Focus.MaxReady();
        Field.Step(1.);
        return A;
    };
    const auto Fed=Trial(1.,1.f,0.);
    const auto Dry=Trial(1.,0.f,0.);
    const auto Lean=Trial(.1,1.f,0.);
    const auto Jog=Trial(1.,1.f,(R.Walk+R.Stalk)*.5);
    const auto Fast=Trial(1.,1.f,R.Stalk);
    TestTrue(TEXT("Calories and water both affect sleep and wind recovery"),
        Fed.Focus.Core>Dry.Focus.Core&&Dry.Focus.Core>Lean.Focus.Core&&Fed.Wind>Dry.Wind&&Dry.Wind>Lean.Wind&&
        Fed.Debt<Dry.Debt&&Dry.Debt<Lean.Debt);
    TestTrue(TEXT("Higher pace spends more wind, energy and nutrients"),
        Fast.Wind<Jog.Wind&&Jog.Wind<Fed.Wind&&Fast.Food<Jog.Food&&Fast.Gut.Water<Jog.Gut.Water);
    // Exercise the same decision and release paths a detailed encounter
    // uses. A threat is outside the den, the dependent is within jaw reach.
    for(bool Offspring:{false,true}){
        FFirstDay Field;
        Field.Count=0;
        Field.Grid.SetNum(FMath::Square(Field.GridExtent*2+1));
        FDayEntrant Adult{};
        Adult.Hunter=true;Adult.Food=R.Hungry+.1;Adult.Scale=1.;Adult.At={0.,0.};Adult.Facing={1.,0.};
        Field.Admit(Adult);
        FAnimal Small{};
        Small.Id=2;Small.Age=0;Small.Hunter=Offspring;Small.Energy=Web.YoungEnergy;
        Field.Include(Small,0,{.45,0.},{1.,0.});
        auto& Parent=Field.Life[0];auto& Load=Field.Life[1];
        Parent.Home={-R.RetreatM,0.};
        if(Offspring){
            Load.Young=true;Load.Mother=0;
            Parent.Panic=R.FlightHoldS;Parent.Escape={R.AlertM,0.};
        }else{
            Load.Trauma.Blood=0;Load.Act=EAct::Dead;Load.Meat=Load.FoodAtDeath=.5;
            Parent.Act=EAct::Feed;Parent.Quarry=1;
        }
        Field.Step(1.);
        const bool Picked=Parent.Grip==1&&Load.Grip==0;
        for(int J=0;J<10;J++)Field.Step(1.);
        const bool Attached=Parent.Grip==1&&Field.CarriedM>0&&
            FMath::IsNearlyEqual(FVector2D::Distance(Parent.At,Load.At),Parent.Scale*Mouth.ReachM,.001);
        Parent.Reason=EBreak::Ward;
        Field.Step(1.);
        const bool Released=Parent.Grip<0&&Load.Grip<0;
        TestTrue(Offspring?TEXT("A parent can evacuate a dependent without biting it"):
            TEXT("Only the carcass moves, no meal or resurrection while carried"),
            Picked&&Attached&&Released&&(Offspring?Load.Trauma.Blood==1.:
                Load.Act==EAct::Dead&&Load.Meat==Load.FoodAtDeath&&Parent.MeatEaten==0.));
    }
    constexpr int Steps=1200;
    const double Start=FPlatformTime::Seconds();
    for(int I=0;I<Steps;I++)Day.Step(1.);
    const double Us=(FPlatformTime::Seconds()-Start)*1.e6/(Steps*Day.Count);
    UE_LOG(LogTemp,Display,TEXT("Stride launch/peak/brake/turn mps %.3f %.3f %.3f %.3f core fed/dry/lean %.6f %.6f %.6f wind rest/jog/run %.6f %.6f %.6f bytes %d us/subject-step %.3f"),
        Launch,Peak,Brake,Reverse,Fed.Focus.Core,Dry.Focus.Core,Lean.Focus.Core,Fed.Wind,Jog.Wind,Fast.Wind,int(sizeof(FSubject)),Us);
    return true;
}
#endif
