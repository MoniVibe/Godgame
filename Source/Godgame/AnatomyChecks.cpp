#include "FirstDay.h"
#include "FaunaTestKit.h"
#include "FirstTide.h"
#include "AnimalFamilies.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAnatomyActions,"Godgame.Genesis.AnatomyActions",
    EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)

bool FAnatomyActions::RunTest(const FString& Parameters)
{
    {
        using namespace Biosphere;
        FTrauma Hit;
        FVitalBody Host;
        Hit.Receive(Host,3,EImpact::Blunt,.12,.1,.2);
        TestTrue(TEXT("Conscious nudge recoils without bleeding"),Hit.Recoil>0&&Hit.Bleed==0);
        Hit.Receive(Host,4,EImpact::Claw,.41,.1,.2);
        Hit.Receive(Host,6,EImpact::Tear,.62,.12,.2);
        Hit.Advance(.1);
        FBloodField Trail;
        Trail.Shed(1,{2,1},{0,0},1-Hit.Blood,true,1);
        const FScentGrid Nose(Trail);
        TestTrue(TEXT("Multiple wounds, local scent only, ignore self"),Hit.Wounds.Num()==3&&
            Nose.Sense({0,0},2).Source==1&&Nose.Sense({0,0},1).Strength==0&&Nose.Sense({20,20},2).Strength==0);
        Trail.Age(Fluid.WaterLifeS+1,false);
        TestTrue(TEXT("Dispersal accounts for shed blood"),Trail.Drops.IsEmpty()&&FMath::IsNearlyEqual(Trail.Dispersed,1-Hit.Blood,1.e-6));
        Trail.Shed(2,{0,0},{0,0},.01,false,0);
        auto Dry=Trail;
        Trail.Age(Fluid.GroundLifeS/2,true);Dry.Age(Fluid.GroundLifeS/2,false);
        TestTrue(TEXT("Rain clears stains sooner"),Trail.Drops.IsEmpty()&&Dry.Drops.Num()==1);
    }
    const auto Specimens=AnimalSkin::Specimens();
    {
        using namespace Primordial;
        // Same target and metabolic reserves. Only the inherited organ changes.
        auto CoastTrial=[](const FBodyPlan& Plan,uint32 PartsMask){
            FSlide S;
            S.Flux=1;
            S.Niche.SetClimate(1,14);
            S.Animal.Body=MakeShared<FBodyPlan>(Plan);
            S.Animal.Mask=PartsMask;
            S.Animal.Affinity=FVector(0,.3,.7);
            S.Animal.Point={.2,0};
            S.Animal.Food={.236,0};
            S.Animal.StayAtReef=true;
            return S;
        };
        const auto Grab=Bit(EPart::Bond)|Bit(EPart::Muscle)|Bit(EPart::Jaw)|Bit(EPart::Gut);
        auto Plan=Specimens[4].Anatomy;
        Plan.Feeler=BodyRules.MaxOrgan;
        auto Long=CoastTrial(Plan,Grab);
        Plan.Feeler=BodyRules.MinOrgan;
        auto Short=CoastTrial(Plan,Grab);
        auto Repeat=Long;
        Long.Live(0,0.);
        Short.Live(0,0.);
        auto& A=Long.Animal;
        TestTrue(TEXT("Antennae locate moving prey in darkness beyond the mouth"),
            A.Touching&&!Short.Animal.Touching&&A.PinchSteps==1&&!Short.Animal.PinchSteps&&Short.Animal.Motion.DistanceM>0);
        TestTrue(TEXT("Closing holds position, costs energy and pays no meal in advance"),
            A.Motion.DistanceM==0&&A.Energy<Coast.InitialEnergy&&!A.Meals);
        auto Broken=Long;
        Broken.Animal.Mask&=~Bit(EPart::Jaw);
        Broken.Live(0,0.);
        TestTrue(TEXT("Lost appendage releases prey without a feeding reward"),
            Broken.Animal.Escapes==1&&!Broken.Animal.PinchSteps&&!Broken.Animal.Meals);
        auto Slip=Long;
        Slip.Animal.Food.X=Coast.Shelf;
        Slip.Live(0,0.);
        Slip.Animal.Food.X=Slip.Animal.Point.X+.036;
        Slip.Live(0,0.);
        TestTrue(TEXT("Lost range aborts the hold and locks out immediate reacquisition"),
            Slip.Animal.Escapes==1&&!Slip.Animal.PinchSteps&&!Slip.Animal.Meals&&Slip.Animal.NextPinch>Slip.Animal.Clock);
        for(int I=1;I<A.CloseTime();I++)Long.Live(0,0.);
        for(int I=0;I<A.CloseTime();I++)Repeat.Live(0,0.);
        TestTrue(TEXT("Exactly one completed grasp feeds through the ordinary meal path"),
            A.Meals==1&&A.Pinches==1&&!A.PinchSteps&&A.Energy>Coast.InitialEnergy&&A.NextPinch>A.Clock);
        TestTrue(TEXT("No reroll on replay"),A.Energy==Repeat.Animal.Energy&&A.Food==Repeat.Animal.Food&&A.Meals==Repeat.Animal.Meals);
        Plan.Feeler=BodyRules.MaxOrgan;
        auto Weak=CoastTrial(Plan,Grab);
        Weak.Animal.Energy=0;
        Weak.Live(0,1.);
        TestFalse(TEXT("Exhausted animal cannot commit to closing"),Weak.Animal.PinchSteps!=0);
        // Same moving food. In darkness pressure and scent guide a search,
        // but only direct sensing permits a precise grasp.
        auto SensePlan=Plan;
        SensePlan.Feeler=1;
        SensePlan.Fringe=1;
        SensePlan.Regressed=false;
        auto Ripple=CoastTrial(SensePlan,Grab);
        Ripple.Animal.Food={.28,0};
        auto Trail=Ripple;
        Trail.Animal.Food={.34,0};
        auto Lamp=CoastTrial(SensePlan,Grab|Bit(EPart::Eye));
        Lamp.Animal.Food=Ripple.Animal.Food;
        auto Daylight=Lamp;
        auto Empty=Lamp;
        Empty.Animal.Energy=Coast.RecoveryFloor;
        for(auto* S:{&Ripple,&Trail,&Lamp,&Empty})S->Live(0,0.);
        Daylight.Live(0,1.);
        TestTrue(TEXT("Ripples and chemical cues have distinct ranges"),
            Ripple.Animal.Heard&&!Ripple.Animal.Scented&&Trail.Animal.Scented&&!Trail.Animal.Heard);
        TestTrue(TEXT("A luminous fringe costs energy and needs usable eyes, darkness and reserves"),
            Lamp.Animal.Glowing&&!Empty.Animal.Glowing&&!Ripple.Animal.Glowing&&!Daylight.Animal.Glowing&&
            !Lamp.Animal.Heard&&Lamp.Animal.Energy<Daylight.Animal.Energy);
        SensePlan.Claw=.75;
        SensePlan.Organs.Venom=true;
        auto Bite=CoastTrial(SensePlan,Grab|Bit(EPart::Eye));
        Bite.Animal.Food={.228,0};
        SensePlan.Organs.Venom=false;
        auto Plain=CoastTrial(SensePlan,Grab|Bit(EPart::Eye));
        Plain.Animal.Food=Bite.Animal.Food;
        const auto BeforeBite=Plain.Animal.Food;
        auto Far=Bite;
        Far.Animal.Food={.29,0};
        auto Shock=Far;
        Shock.Animal.Mask|=Bit(EPart::Field);
        auto Dry=Shock;
        Dry.Animal.Energy=0;
        for(auto* S:{&Bite,&Plain,&Far,&Shock,&Dry})S->Live(0,1.);
        TestTrue(TEXT("Venom needs fang contact, electricity costs energy at range"),
            Bite.Animal.FangHits==1&&Bite.Animal.Envenomed()&&!Far.Animal.Envenomed()&&
            Shock.Animal.Pulsing()&&!Dry.Animal.Pulsing()&&Shock.Animal.Energy<Far.Animal.Energy);
        TestTrue(TEXT("Plain teeth arrest one escape stroke"),Plain.Animal.FangHits==1&&
            !Plain.Animal.Envenomed()&&Plain.Animal.Food==BeforeBite);
        Bite.Live(0);Plain.Live(0);
        TestTrue(TEXT("Only bitten prey carry the lingering slow"),Bite.Animal.Food.X<Plain.Animal.Food.X);
        auto Meal=CoastTrial(Plan,Grab);
        Meal.Animal.Food={.21,0};
        Meal.FoodShare=.5;
        auto Unmatched=Meal;
        Unmatched.Animal.Affinity=FVector(0,1,0);
        auto Starved=Meal;
        Starved.FoodShare=0;
        for(auto* S:{&Meal,&Unmatched,&Starved})S->Live(0);
        TestTrue(TEXT("Better digestion redirects a real meal into growth without duplicating energy"),
            Meal.Animal.MealGenes>Unmatched.Animal.MealGenes&&Unmatched.Animal.MealGenes>0&&
            Starved.Animal.MealGenes==0&&FMath::IsNearlyEqual(Meal.Animal.Stored+Meal.Animal.Energy,
                Unmatched.Animal.Stored+Unmatched.Animal.Energy));
        UE_LOG(LogTemp,Display,TEXT("Affordance senses=%d/%d lamp=%d fang=%d shocks=%d mealGP=%.5f/%.5f/%.5f"),
            Ripple.Animal.Heard,Trail.Animal.Scented,Lamp.Animal.Glowing,Bite.Animal.FangHits,Shock.Animal.Shocks,
            Meal.Animal.MealGenes,Unmatched.Animal.MealGenes,Starved.Animal.MealGenes);
        const uint32 Swim=Bit(EPart::Muscle)|Bit(EPart::Fin);
        auto Blade=Specimens[3].Anatomy;
        auto Whole=CoastTrial(Blade,Swim);
        auto Injured=Whole;
        Injured.Animal.LostSteps=Biosphere::OrganLaw.RepairSteps;
        auto Bare=CoastTrial(Blade,Bit(EPart::Muscle));
        for(auto* Sample:{&Whole,&Injured,&Bare})Sample->Live(0);
        TestTrue(TEXT("Real distance travelled responds to fin loss"),
            Whole.Animal.Point.X>Injured.Animal.Point.X&&Injured.Animal.Point.X>Bare.Animal.Point.X);
        const uint32 Dash=Swim|Bit(EPart::Bond)|Bit(EPart::Gut)|Bit(EPart::Eye)|Bit(EPart::Burst);
        auto Sprint=CoastTrial(Blade,Dash);
        auto Hurt=Sprint;
        Hurt.Animal.LostSteps=Biosphere::OrganLaw.RepairSteps;
        auto Lost=CoastTrial(Blade,Dash&~Bit(EPart::Fin));
        for(auto* Sample:{&Sprint,&Hurt,&Lost})Sample->Live(0);
        TestTrue(TEXT("Burst still needs working fins and respects injury"),
            Sprint.Animal.Dashes==1&&Hurt.Animal.Dashes==1&&Lost.Animal.Dashes==0&&
            Sprint.Animal.Motion.DistanceM>Hurt.Animal.Motion.DistanceM&&
            Hurt.Animal.Motion.DistanceM>Whole.Animal.Motion.DistanceM);
        UE_LOG(LogTemp,Display,TEXT("Affordance touch=%.4f/%.4f held=%d meals=%d escapes=%d swimM=%.5f/%.5f/%.5f"),
            A.TouchReach(),Short.Animal.TouchReach(),A.CloseTime(),A.Meals,Slip.Animal.Escapes,
            Whole.Animal.Motion.DistanceM,Injured.Animal.Motion.DistanceM,Bare.Animal.Motion.DistanceM);
    }
    {
        using namespace Biosphere;
        FFirstDay Day;
        Day.Start();
        Day.Grid.SetNum(FMath::Square(Day.GridExtent*2+1));
        constexpr int Defender=FFirstDay::Herd,Threat=FFirstDay::Pack;
        Day.Count=Defender+1;
        Day.Life[0].At={-18,-16};
        Day.Life[1].At={-18,-15};
        Day.Life[3].At={19,14};
        auto& W=Day.Life[Threat];
        W.At={4.9,0};W.Facing={-1,0};W.Food=.24;
        auto& D=Day.Life[Defender];
        D=Day.Life[1];D.Slot=RangeRules.CrownInterval;D.At={0,0};D.Facing={1,0};
        D.Crown=RangeRules.AdultCrown(D.Slot,D.Scale);
        // Let both sides keep moving and making decisions during windup.
        // Vary the initial approach and all souls (as other herds would carry), keeping the ground fixed.
        constexpr int Samples=96;
        int Landed=0,Fled=0;
        for(int I=0;I<Samples;I++){
            auto Field=Day;
            FaunaTest::Reseed(Field,I);
            auto& Adult=Field.Life[Defender];
            Adult.Facing=Adult.Facing.GetRotated(I*360./Samples);
            for(int Step=0;Step<40;Step++)Field.Step(1.);
            Landed+=Field.Charges>0;
            Fled+=Adult.Act==EAct::Run;
        }
        UE_LOG(LogTemp,Display,TEXT("Affordance trials=%d landed=%d runningAt2s=%d"),Samples,Landed,Fled);
        TestTrue(TEXT("Live pursuits can resolve as either flight or a charge"),Landed>0&&Landed<Samples&&Fled>0);
        D.Soul[ESoulAxis::Bold]=900;
        auto Bare=Day;
        Bare.Life[Defender].Crown=0;
        auto Replay=Day;
        auto Approach=[](FFirstDay& Trial){
            for(int I=0;I<40&&Trial.Life[Defender].Opponent<0;I++)Trial.Step(1.);
        };
        Approach(Day);Approach(Bare);Approach(Replay);
        UE_LOG(LogTemp,Display,TEXT("Affordance crossing tick=%u crown=%.2f action=%s speed=%.3f gap=%.2f bareTravel=%.3f"),
            Day.StepIndex,D.Crown,D.Attack().Verb,D.Closing,FVector2D::Distance(W.At,D.At),Bare.Life[Defender].At.X);
        if(!TestTrue(TEXT("Visible pursuer prompts an aligned run and timed charge"),
            D.Act==EAct::Charge&&D.Opponent==Threat&&D.Windup>0&&D.Closing>=ChargeLaw.MinMps&&Day.Charges==0))return false;
        TestTrue(TEXT("Same seed without antlers cannot charge"),!Bare.Charges&&Bare.Life[Defender].Act!=EAct::Charge);
        auto Miss=Day;
        Miss.Life[Threat].At={9,9};
        auto Lost=Day;
        Lost.Life[Defender].Crown=0;
        auto Stop=Day;
        Stop.Life[Defender].Trauma.Stagger=TraumaLaw.StaggerS;
        Stop.CheckCondition(Defender,EAwareness::Clear);
        for(auto* Trial:{&Day,&Miss,&Lost,&Stop,&Replay})
            for(int J=0;J<5;J++)Trial->ResolveContacts();
        TestTrue(TEXT("A landed charge has recovery and a deterministic impact"),
            Day.Charges==1&&D.BiteDelay>0&&W.Trauma.Pain>0&&Replay.Life[Threat].Trauma.Pain==W.Trauma.Pain);
        TestTrue(TEXT("Miss, injury and interruption each cancel unearned damage"),
            Miss.Misses&&Lost.Misses&&!Miss.Charges&&!Lost.Charges&&!Stop.Charges&&Stop.Life[Defender].Opponent<0);
        auto Impact=[&](double Speed){
            FFirstDay Run=Day;
            auto& Target=Run.Life[Threat];
            Target.Trauma={};Target.Body={};Target.At={1.5,0};Target.Bone=1;Target.Hide=.6;
            auto& Runner=Run.Life[Defender];
            Runner.At={0,0};Runner.Facing={1,0};Runner.Act=EAct::Charge;Runner.Target=Threat;
            Runner.Wind=1;Runner.Food=.6;Runner.BiteDelay=0;Runner.Speed=Speed;Runner.RunUp=2;
            Run.BeginContact(Defender,Threat,0.);
            for(int J=0;J<5;J++)Run.ResolveContacts();
            return Target.Trauma.Pain;
        };
        const double Low=Impact(ChargeLaw.MinMps),High=Impact(ChargeLaw.MaxMps);
        TestTrue(TEXT("Approach speed increases impact up to the cap"),High>Low&&High==Impact(1000.));
        UE_LOG(LogTemp,Display,TEXT("Affordance charge pain=%.4f/%.4f actual=%.4f"),Low,High,W.Trauma.Pain);
    }
    return !HasAnyErrors();
}
#endif
