#include "FirstTide.h"
#include "Allele.h"
#include "Genesis.h"

namespace Primordial
{
const TCHAR* FPhenotype::Form() const
{
    if(Has(EPart::Air))return TEXT("Reef strider");
    if(Has(EPart::Foot))return TEXT("Mud skipper");
    if(Has(EPart::Field))return TEXT("Storm ribbon");
    if(Has(EPart::Root))return TEXT("Sun garden");
    if(Has(EPart::Sail))return TEXT("Solar veil");
    if(Has(EPart::Jaw))return TEXT("Reef stalker");
    if(Has(EPart::Rasp))return TEXT("Moss comb");
    if(Has(EPart::Gut))return TEXT("Drift larva");
    return Has(EPart::Bond)?TEXT("Cell cluster"):TEXT("Single cell");
}
const TCHAR* FAnimal::State() const
{
    if(Returning)return Land()?TEXT("Retreating to water"):TEXT("Returning to the reef");
    if(Settled)return Dry?TEXT("Drying out"):TEXT("Grazing on land");
    if(Land())return TEXT("Crossing the mud");
    if(Seeking)return TEXT("Seeking the shore");
    if(PinchSteps)return TEXT("Closing pincers");
    if(Envenomed())return TEXT("Following bitten prey");
    if(Touching)return TEXT("Feeling movement");
    if(Pulsing())return TEXT("Stunning prey");
    if(Dashing())return TEXT("Burst pursuit");
    if(Glowing)return TEXT("Lighting the water");
    if(Heard)return TEXT("Listening for ripples");
    if(Scented)return TEXT("Following scent");
    if(Has(EPart::Root))return TEXT("Anchored in the reef");
    if(Has(EPart::Sail))return TEXT("Collecting sunlight");
    return Has(EPart::Jaw)?TEXT("Tracking prey"):TEXT("Foraging");
}
void FSlide::ContinueLine()
{
    const auto& Parent=Colony[Focus];
    if(!Animal.Mask&&Animal.Clock==0)BranchSeed=Random.GetCurrentSeed();
    Random.Initialize(BranchSeed);
    Animal=FAnimal{};
    Animal.Body=Parent.Blueprint;
    Animal.Motion.Gravity=Gravity;
    Animal.Motion.Air=Air;
    Animal.Variation.Initialize(BranchSeed);
    Animal.Stored=Surplus;
    Animal.Source=Animal.Record=Parent.Record;
    Animal.Affinity=FMath::Lerp(Shares(),Parent.Budget,Coast.ParentWeight);
}
double FSlide::Wetness() const
{
    return Animal.Dry?Coast.DroughtMoisture:Niche.Capacity;
}
FVector FExchange::PlantMix() const
{
    // Fictional producer pigments. Reduced rock supports amber mats while
    // oxidation shifts the mineral component toward rust.
    const double Minerals=Gas.Rock*BodyRules.RockUptake;
    const double Green=Gas.Nutrients*Light*BodyRules.PlantUptake;
    const double Red=FMath::Clamp(Gas.Oxygen/BodyRules.RedOxygen,0.,1.);
    const FVector Pigment(Green+Trace.Z,Minerals*(1.-Red)+Trace.Y,Minerals*Red+Trace.X);
    return Pigment/FMath::Max(1.,Pigment.X+Pigment.Y+Pigment.Z);
}
void FSlide::Adapt(int Epoch)
{
    auto& A=Animal;
    if(A.History.Num()>=Coast.Slots)return;
    if(A.Energy<=0.||A.Stored<=0.)return;
    const double Invest=FMath::Min(Coast.GrowthRate,A.Stored);
    A.Progress+=Invest;
    A.Stored-=Invest;
    if(A.Progress<Coast.Threshold)return;
    // Only descendants with the prerequisite tissue compete for a new niche.
    FVector Diet=A.Affinity;
    if(Exchange.Forage!=FVector::OneVector){
        Diet*=Exchange.Forage;
        Diet/=FMath::Max(UE_DOUBLE_SMALL_NUMBER,Diet.X+Diet.Y+Diet.Z);
    }
    double Best=Coast.MinBenefit;
    EPart Won=EPart::Count;
    for(int I=0;I<UE_ARRAY_COUNT(Parts);I++){
        if(!A.Available(EPart(I)))continue;
        const auto& N=Parts[I];
        const auto& R=BreathRules;
        const double Mineral=Exchange.Gas.Rock-Skies[0].Initial.Rock;
        const double Benefit=Diet.X*N.Sun*Exchange.Light+Diet.Y*N.Green+
            Diet.Z*N.Meat*(1.+R.HuntBenefit*Mineral)+Wetness()*N.Shore*Exchange.Supply+
            (EPart(I)==EPart::Shell?Mineral*R.ShellBenefit:0.)+
            Random.FRandRange(-Coast.Variation,Coast.Variation);
        if(Benefit>Best){Best=Benefit;Won=EPart(I);}
    }
    A.Progress-=Coast.Threshold;
    if(Won==EPart::Count)return;
    // Competing children inherit the parent, including its exact attachment sites.
    // Vary inside the funded division. Keep this stream independent of meal placement.
    double Fit=-DBL_MAX;
    FBodyPlan Heir=*A.Body;
    int Seam=0;
    // Separate inherited filament variation from foraging and the body stream.
    FRandomStream Fleece(HashCombineFast(uint32(BranchSeed),uint32(A.Record)));
    for(int I=0;I<BodyRules.Trials;I++){
        auto Child=*A.Body;
        const int Junction=Child.Vary(A.Variation);
        Child.Coat=FMath::Clamp(Child.Coat+AlleleStep(Fleece,BodyRules.CoatDrift),0.f,1.f);
        Child.Express(Won,A.Variation);
        const double Mineral=A.Stores.Y+A.Stores.Z;
        const double Score=Child.Fitness(Diet,Wetness(),Exchange.Gas.Rock+A.Minerals.Z)
            +BodyRules.DietSelection*(Mineral*Child.Strength(EPart::Shell)+A.Stores.X*Child.Claw*(A.Has(EPart::Rasp)?1.:0.))
            -BodyRules.CoatSelection*FMath::Square(Child.Coat-A.Cold)
            +A.Variation.FRandRange(-BodyRules.TraitPressure,BodyRules.TraitPressure);
        if(Score>Fit){Heir=Child;Fit=Score;Seam=Junction;}
    }
    // Sample internal inheritance once per birth. Organ payoffs should not
    // pick the winner of the separate external shape trials.
    Heir.VaryOrgans(A.Mask|Bit(Won),A.Variation.GetCurrentSeed());
    Inherit(Heir,Seam,Won);
    A.Mask|=Bit(Won);
    A.Cost+=Parts[int(Won)].Upkeep;
    A.History.Add(FAcquisition{Won,Epoch,A.Record,A.Body,A.Stores});
}
void FSlide::Inherit(const FBodyPlan& Heir,int Junction,EPart Part)
{
    auto& A=Animal;
    A.ParentForm=A.Body;
    A.GrowthStart=A.Clock;
    A.Junction=Junction;
    A.Bud=Part;
    A.Body=MakeShared<FBodyPlan>(Heir);
    A.Record=Tree.Add(FDescent{A.Record,Tree[A.Record].Depth+1});
}
void FSlide::Live(int Epoch,double Illumination)
{
    auto& A=Animal;
    ++A.Clock;
    A.Cold=Niche.Cold;

    A.Touching=A.Heard=A.Scented=A.Glowing=false;
    const bool Hunting=A.Has(EPart::Jaw);
    const auto& Kit=A.Body->Organs;
    const auto& Law=Biosphere::OrganLaw;
    const double Speed=A.SwimSpeed();
    double Gain=Exchange.Light*A.Affinity.X*Flux*Coast.LightGain*(Shade?Rules.ShadeTransmission:1.)*
        (A.Has(EPart::Sail)?A.Body->Strength(EPart::Sail):A.Affinity.X);
    using V=FVector2D;
    // The same curved waterline drives the drawing, gait and hydration.
    const V Meadow(Coast.Meadow,-Coast.Cove),Reef(Coast.Reef,Coast.Cove);
    bool Stepped=false;
    auto Move=[&](V Goal,double Stride){
        const V Direction=Goal-A.Point;
        if(Direction.IsNearlyZero())return;
        Stepped=true;
        const double Delta=FMath::FindDeltaAngleRadians(A.Angle,FMath::Atan2(Direction.Y,Direction.X));
        A.Angle+=FMath::Clamp(Delta,-Coast.TurnRadians,Coast.TurnRadians);
        const double Travel=FMath::Min(Direction.Size(),A.AdvanceGait(Stride,Direction.Size()))*FMath::Max(0.,FMath::Cos(Delta));
        A.Motion.DistanceM+=Travel*TravelLaw.MapM;
        A.Point+=V(FMath::Cos(A.Angle),FMath::Sin(A.Angle))*Travel;
    };
    // Compare a wet meadow with the recent yield at sea and the water cost of reaching it.
    const double Loss=Coast.DryLoss*(1.-Wetness())*(A.Has(EPart::Air)?(1.-Coast.AirSaving)/A.Body->Strength(EPart::Air):1.);
    const double Grass=Coast.LandGain*Wetness()*(A.Has(EPart::Rasp)?1.:A.Affinity.Y);
    if(!A.StayAtReef&&!A.Returning&&!A.Settled&&!A.Seeking&&A.Expression(EPart::Foot)>=BodyRules.WorkingLimb&&A.Motion.LengthM>=TravelLaw.GroundM&&Wetness()>=Coast.WetLimit){
        const double Exposure=FMath::Max(0.,Meadow.X-A.Line(Meadow.Y))/A.Stride();
        const double Journey=(A.Point-Meadow).Size()/Speed;
        A.Seeking=A.Water-Loss*Exposure>Coast.TurnBack&&Grass>A.ReefYield+Coast.TravelCost+Loss
            &&A.Energy>Journey*(Coast.Maintenance+A.Cost);
    }
    if(A.Has(EPart::Root))Gain+=Exchange.Light*A.Affinity.X*Flux*Coast.LightGain*(Shade?Rules.ShadeTransmission:1.);
    const double Light=Gain;
    auto Release=[&](){
        if(!A.PinchSteps)return;
        A.PinchSteps=0;A.NextPinch=A.Clock+Grasp.RecoverySteps;
    };
    const bool WasClosing=A.PinchSteps>0;
    if(WasClosing&&(A.Land()||A.Returning||A.Settled||A.Seeking||!Hunting)){
        Release();++A.Escapes;
    }
    if(A.Returning){
        Move(Reef,A.Land()?A.Stride():Speed);
        if((A.Point-Reef).Size()<Coast.Mouth){A.Returning=false;A.FangUntil=0;A.Food={Coast.Shelf,-Coast.Cove};}
    }else if(A.Seeking||A.Settled){
        if(A.Has(EPart::Foot))Move(Meadow,A.Land()?A.Stride():Speed);
        if(!A.Has(EPart::Foot)||A.Water<Coast.TurnBack){
            ++A.Retreats;
            A.Seeking=A.Settled=false;A.Returning=true;
        }else if((A.Point-Meadow).Size()<Coast.Mouth&&Wetness()>=Coast.WetLimit&&A.Motion.HeightM<=0.){
            A.Settled=true;A.Seeking=false;
            if(!A.FirstGrazing)A.FirstGrazing=A.Clock;
            Gain+=Grass;
        }
    }else{
        const V Delta=A.Food-A.Point;
        const double Gap=Delta.Size();
        // A dense sensory fringe can light nearby water. Blind eyes stay blind.
        const double Glow=Coast.LampLight*A.Expression(EPart::Gut)*A.Body->Fringe;
        const double Ambient=A.Sight(Illumination);
        const double Lit=A.Sight(Illumination+Glow);
        A.Glowing=A.Body->Fringe>=Coast.LampFringe&&Illumination<BodyRules.DimThreshold&&
            !A.Land()&&A.Energy>Coast.RecoveryFloor+Coast.LampCost&&Lit>Ambient;
        if(A.Glowing)A.Energy-=Coast.LampCost;
        const double Sight=A.Glowing?Lit:Ambient;
        const double Reach=A.PinchReach();
        A.Touching=Gap<A.TouchReach();
        const bool Detected=Gap<Sight;
        // Chemical and pressure cues give a bearing, never a precise strike.
        const double Sense=A.Expression(EPart::Gut);
        A.Heard=!Detected&&Hunting&&!A.Pulsing()&&Gap<Coast.SoundRange*Sense*A.Body->Fringe;
        A.Scented=!Detected&&!A.Heard&&Gap<Coast.ScentRange*Sense*A.Body->Feeler;
        const bool Aligned=(Delta|V(FMath::Cos(A.Angle),FMath::Sin(A.Angle)))>=Gap*Grasp.MinFacing;
        const bool Ready=Hunting&&!A.Land()&&Gap<Reach&&Aligned&&A.Energy>=Grasp.Cost;
        bool Captured=false;
        if(A.PinchSteps&&!Ready){
            Release();++A.Escapes;
        }else if(A.PinchSteps||(Ready&&Detected&&Gap>=A.Contact()&&A.Clock>=A.NextPinch)){
            A.Energy-=Grasp.Cost;
            if(++A.PinchSteps>=A.CloseTime()){
                Captured=true;++A.Pinches;Release();
            }
        }
        const bool Holding=A.PinchSteps||Captured;
        if(!Holding&&Hunting&&(Detected||A.Heard||A.Scented)&&A.Has(EPart::Field)&&A.Clock>=A.NextPulse&&Gap<=A.ShockRange()&&
           A.Energy>=Coast.PulseCost){
            A.Energy-=Coast.PulseCost;
            A.NextPulse=A.Clock+Coast.Recharge;++A.Shocks;
        }
        const bool CanBurst=A.Has(EPart::Burst)&&A.Expression(EPart::Fin)>=BodyRules.WorkingLimb;
        if(!Holding&&CanBurst&&A.Clock>=A.NextBurst&&Detected){
            A.NextBurst=A.Clock+Coast.Recover;++A.Dashes;
        }
        if(!Holding&&Hunting&&!A.Pulsing()){
            const double Phase=A.Clock*Coast.PreyTurn;
            const double Cost=Coast.FangCost+(Kit.Venom?Coast.VenomCost:0.);
            const bool Bitten=Detected&&Aligned&&A.Expression(EPart::Jaw)>=BodyRules.WorkingLimb&&
                Gap<A.Contact()*Coast.FangReach&&A.Clock>=A.NextFang&&A.Energy>=Cost;
            if(Bitten){
                ++A.FangHits;
                A.Energy-=Cost;
                A.NextFang=A.Clock+Coast.FangRecovery;
                if(Kit.Venom)A.FangUntil=A.Clock+Coast.FangSteps;
            }
            // Teeth arrest one escape stroke. Venom slows subsequent strokes.
            const double Slow=Bitten?1.:A.Envenomed()?Law.PreySlow:0.;
            A.Food+=V(FMath::Cos(Phase),FMath::Sin(Phase))*Coast.Drift*(1.-Slow);
            A.Food.X=FMath::Clamp(A.Food.X,Coast.Reef,Coast.Shelf);
            A.Food.Y=FMath::Clamp(A.Food.Y,-Coast.Cove,Coast.Cove);
        }
        if(!Holding&&!A.Has(EPart::Root)){
            // Burst multiplies available propulsion, including damage to a fin.
            const double Boost=CanBurst&&A.Dashing()?Coast.Dash/(Coast.Swim+Coast.FinSpeed):1.;
            const double Step=Speed*Boost*(Detected?1.:A.Affinity.Y+A.Affinity.Z);
            if(Detected)Move(A.Food,Step);
            else if(A.Heard||A.Scented){
                const double Error=FMath::Sin(A.Clock*Coast.PreyTurn)*Coast.TurnRadians;
                Move(A.Point+Delta.GetRotated(FMath::RadiansToDegrees(Error)),Step);
            }else if(Hunting&&(Illumination<BodyRules.DimThreshold||A.Body->Regressed)){
                const double Bearing=A.Angle+Coast.SearchTurn;
                const V Probe=A.Point+V(FMath::Cos(Bearing),FMath::Sin(Bearing))*Step;
                if(Probe.X<Coast.Reef||Probe.X>Coast.Shelf||FMath::Abs(Probe.Y)>Coast.Cove)Move(Reef,Step);
                else Move(Probe,Step);
            }else Move(A.Food,Step);
        }
        if(Captured||(!WasClosing&&!Holding&&(A.Food-A.Point).Size()<A.Contact())){
            const double Harvest=Hunting?A.Affinity.Z:FMath::Max(A.Affinity.Z,A.Affinity.Y);
            Gain+=Productivity()*Coast.Bite*(1.+(Hunting&&A.Envenomed()?Law.CaptureGain*A.Affinity.Z:0.))*(A.Has(EPart::Gut)?1.:Harvest)*(A.Has(EPart::Rasp)||Hunting?1.:Harvest);
            A.Touching=A.Heard=A.Scented=false;
            A.FangUntil=0;
            ++A.Meals;
            A.Food={A.Point.X<(Coast.Reef+Coast.Shelf)*.5?Coast.Shelf:Coast.Reef,
                Coast.Cove*FMath::Sin(A.Meals*Coast.CoveSpacing)};
        }
        A.ReefYield=FMath::Lerp(Gain-Light,A.ReefYield,Coast.ForageMemory);
    }
    if(!Stepped)A.AdvanceGait(0.,0.);
    if(A.Land()){
        if(!A.FirstBeach)A.FirstBeach=A.Clock;
        A.Water=FMath::Max(0.,A.Water-Loss);
    }else A.Water=FMath::Min(1.,A.Water+Coast.Recovery);
    // The sampled food web continues to support the descendant after the cell stage.
    // Mineral-fed prey can support hunters in oxygen-poor seas.
    const auto& R=BreathRules;
    const double Grazing=A.Has(EPart::Rasp)?1.:A.Affinity.Y;
    const double Pursuit=Hunting?1.:A.Affinity.Z;
    const double Stock=(Grazing*Exchange.Algae+Pursuit*Exchange.Swimmers)/FMath::Max(1.e-9,Grazing+Pursuit);
    const double MineralFeed=FMath::Max(0.,Exchange.Gas.Rock-Skies[0].Initial.Rock)*Pursuit;
    Gain=Light*Exchange.Supply+FoodShare*(Gain-Light)*(A.Land()?Exchange.Supply:
        Stock*(Exchange.Supply+MineralFeed));
    // Only assimilated food deposits pigment. The meadow has a smaller
    // mineral share than bottom algae, and prey retain only part of a meal.
    const bool Roots=A.Has(EPart::Root)&&!Exchange.Trace.IsNearlyZero();
    const double Food=FMath::Max(0.,Roots?Gain:Gain-Light*Exchange.Supply);
    A.Minerals*=1.-BodyRules.PigmentFade;
    A.Stores*=1.-BodyRules.PigmentFade;
    if(Food>0.){
        FVector Meal=Exchange.PlantMix();
        if(A.Land())Meal=FMath::Lerp(Meal,FVector::ForwardVector,BodyRules.MeadowWash);
        else if(Hunting)Meal*=BodyRules.PreyRetention;
        const double Dose=BodyRules.PigmentDose*FMath::Min(1.,Food/Coast.Bite);
        A.Stores=FMath::Lerp(A.Stores,Meal,Dose);
        const double Retained=Hunting&&!A.Land()?BodyRules.PreyRetention:1.;
        A.Minerals=FMath::Lerp(A.Minerals,Exchange.Trace*Retained,Dose);
    }
    if(A.Clock%Coast.HazardPeriod==0&&!A.Land()){
        ++A.Scars;
        if(A.Has(EPart::Fin)&&A.Scars%Law.InjuryEvery==0)A.LostSteps=Law.RepairSteps;
        Gain-=Coast.Damage*(1.-A.Guard());
    }
    else if(A.LostSteps&&Kit.Regrows&&A.Energy>=Coast.RecoveryFloor+Law.RebuildCost){
        --A.LostSteps;
        Gain-=Law.RebuildCost;
    }
    const double Net=Gain-A.Maintenance();
    if(A.Has(EPart::Bond)){
        A.Feeding=FMath::Lerp(FMath::Max(0.,Net),A.Feeding,R.MealMemory);
        const double Supported=FMath::Clamp(R.IdleSize+FMath::Min(1.,A.Feeding/R.FullMeal)*Exchange.Supply,
            R.MinimumSize,R.MaximumSize);
        A.Size=FMath::Lerp(A.Size,Supported,R.SizeResponse);
        if(Epoch>0)A.Grow();
    }
    // Restore depleted reserves before diverting energy to inheritance.
    // Digestive specialization diverts part of this meal into the existing
    // adaptation reserve. Pay every growth point out of the same energy.
    const double Match=Hunting?A.Expression(EPart::Jaw)*A.Affinity.Z:A.Expression(EPart::Rasp)*A.Affinity.Y;
    const double AvailableEnergy=FMath::Max(0.,Net);
    const double Digest=FMath::Min(Food,AvailableEnergy)*A.Expression(EPart::Gut)*Match;
    const double Budget=FMath::Min(AvailableEnergy,AvailableEnergy*Coast.SaveShare+Digest*Coast.DigestionBonus);
    const double Save=FMath::Clamp(FMath::Min(Budget,A.Energy+Net-Coast.RecoveryFloor),0.,Coast.StoreLimit-A.Stored);
    if(Gain>0.)A.MealGenes+=Save*FMath::Min(1.,Food/Gain);
    A.Stored+=Save;
    A.Energy=FMath::Clamp(A.Energy+Net-Save,0.,1.);
    if(Epoch>0)Adapt(Epoch);
}
void FTrial::ContinueLife()
{
    if(Many)return;
    // Seeking the next chapter always uses the production microscopic history.
    if(Age<Rules.Epochs){Playing=true;Advance((Rules.Epochs-Age)/Rules.EpochsPerSecond);}
    for(auto& S:Slides)S.ContinueLine();
    Many=Playing=true;SideBySide=Wide=Original=false;Debt=0;
}
void FTrial::LifeReport(const AGenesis& P) const
{
    for(const auto& S:Slides){
        const auto& A=S.Animal;
        FString Path;
        for(const auto& E:A.History)Path+=FString::Printf(TEXT(" %s@%d"),Parts[int(E.Part)].Label,E.Epoch);
        UE_LOG(LogTemp,Display,TEXT("Landfall %s root=%d record=%d mask=%u age=%d form=%s beach=%d forage=%d retreat=%d shocks=%d bursts=%d meals=%d pinches=%d escapes=%d fangs=%d foodGP=%.4f moisture=%.3f energy=%.3f nodes=%s"),
            *P.SolarWorlds[S.World].Name,A.Source,A.Record,A.Mask,Era,A.Form(),A.FirstBeach,A.FirstGrazing,A.Retreats,A.Shocks,A.Dashes,A.Meals,A.Pinches,A.Escapes,A.FangHits,A.MealGenes,A.Water,A.Energy,*Path);
    }
}
}
