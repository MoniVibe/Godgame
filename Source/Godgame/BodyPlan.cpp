#include "BodyPlan.h"
#include "Allele.h"
#include "CreatureSkin.h"

namespace Primordial
{
// These inherited dimensions also feed the replay signature. Keep the same
// rounding order when the editor and game inline different mutation calls.
#if defined(_MSC_VER)
#pragma float_control(precise, on, push)
#endif
int FBodyPlan::Vary(FRandomStream& Stream)
{
    const auto& R=BodyRules;
    auto Drift=[&](float& Value,float Min,float Max){
        const double Range=double(Max)-double(Min);
        Value=FMath::Clamp(Value+AlleleStep(Stream,R.MaxShift*Range),Min,Max);
    };
    // Independent loci. A shared socket does not tie fin area to pupil size.
    FRandomStream Tissue(Stream.GetCurrentSeed());
    auto Mutate=[&](float& Allele,float Low,float High){
        Allele=FMath::Clamp(Allele+AlleleStep(Tissue,R.OrganStep),Low,High);
    };
    Mutate(Lens,R.MinOrgan,R.MaxOrgan);
    Mutate(Pupil,0,1);
    Mutate(FinLength,R.MinOrgan,R.MaxOrgan);
    Mutate(FinBreadth,R.MinOrgan,R.MaxOrgan);
    Mutate(Feeler,R.MinOrgan,R.MaxOrgan);
    Mutate(Fringe,0,1);
    const int At=Stream.RandRange(0,Count-1);
    auto& Ring=Spine[At];
    Drift(Ring.Radius,R.MinRadius,R.MaxRadius);
    Drift(Ring.Span,R.MinSpan,R.MaxSpan);
    int Junction=0;
    const float Roll=Stream.FRand();
    if(Roll<R.Duplicate&&Count<R.MaxSegments){
        for(int J=Count;J>At;--J)Spine[J]=Spine[J-1];
        ++Count;
        Junction=At+1;
    }else if(Roll>=R.Duplicate&&Roll<R.Duplicate+R.Delete&&Count>R.MinSegments){
        // Preserve the last working attachment when adjacent segments fuse.
        Spine[At?At-1:At+1].Pairs|=Ring.Pairs;
        for(int J=At;J<Count-1;J++)Spine[J]=Spine[J+1];
        --Count;
        Junction=-At-1;
    }
    Drift(Length,R.Short,R.Long);
    Drift(Girth,R.Narrow,R.Broad);
    Drift(Taper,0,1);
    Drift(Sweep,0,1);
    Drift(Claw,R.MinSpan,R.MaxSpan);
    Hue=FMath::Frac(1.f+Hue+AlleleStep(Stream,R.MaxShift));
    if(Stream.FRand()<R.Duplicate)Tail=Stream.RandRange(1,4);
    if(Stream.FRand()<R.Delete)Mark=Stream.RandRange(0,3);
    return Junction; // Signed, one-based duplicated or fused segment.
}
#if defined(_MSC_VER)
#pragma float_control(pop)
#endif
void FBodyPlan::Express(EPart Part,FRandomStream& Stream)
{
    // Partition the usable spine into bands, then select one socket per band.
    int First=0,End=Count;
    switch(Part){
        case EPart::Eye: First=Count/2;break;
        case EPart::Air: First=Count/2;End=Count-1;break;
        case EPart::Foot: First=1;End=Count-1;break;
        case EPart::Fin: End=Count-1;break;
        case EPart::Root:case EPart::Sail:case EPart::Shell:case EPart::Field:break;
        default:return;
    }
    const int Available=End-First;
    const int Number=Stream.RandRange(1,Available);
    for(int J=0;J<Number;J++){
        const int Index=First+Stream.RandRange(J*Available/Number,(J+1)*Available/Number-1);
        Spine[Index].Pairs|=Bit(Part);
    }
}
int FBodyPlan::Pairs(EPart Part) const
{
    int Total=0;
    for(int J=0;J<Count;J++)Total+=Spine[J].Bears(Part);
    return Total;
}
void FBodyPlan::VaryOrgans(uint32 Mask,uint32 Seed)
{
    using namespace Biosphere;
    static_assert(OrganLaw.MaxHearts>=1&&OrganLaw.MaxHearts<=BodyRules.MinSegments);
    static_assert(OrganLaw.RepairSteps>0&&OrganLaw.RepairSteps<=255&&OrganLaw.InjuryEvery>0);
    if((Mask&Bit(EPart::Muscle))&&!Organs.Hearts)Organs.Hearts=1;
    // Independent variation stream. Local food and flow affect survival later.
    FRandomStream Dice(HashCombineFast(Seed,0xAFF13527u));
    if(Dice.FRand()>=OrganLaw.MutationChance)return;
    const bool Loss=Dice.FRand()<OrganLaw.LossChance;
    switch(Dice.RandHelper(3)){
    case 0:
        if(Organs.Hearts)Organs.Hearts=FMath::Clamp(int(Organs.Hearts)+(Loss?-1:1),1,OrganLaw.MaxHearts);
        break;
    case 1:
        if(Mask&Bit(EPart::Jaw))Organs.Venom=!Loss;
        break;
    case 2:
        if(Mask&(Bit(EPart::Fin)|Bit(EPart::Foot)))Organs.Regrows=!Loss;
        break;
    }
}
double FBodyPlan::Strength(EPart Part) const
{
    double Span=0;
    int N=0;
    for(int J=0;J<Count;J++)if(Spine[J].Bears(Part)){Span+=Spine[J].Span;++N;}
    if(!N)return 1.;
    const auto& R=BodyRules;
    double Gain=1.;
    if(Part==EPart::Eye)Gain+=R.LensGain*(Lens-1.);
    if(Part==EPart::Fin)Gain+=R.ThrustGain*(FMath::Sqrt(FinLength*FinBreadth)-1.);
    return Gain*(R.Basal+R.PairGain*FMath::Sqrt(double(N))+(Span/N-R.MinSpan)*R.ReachGain);
}
// Relative benefit over a baseline organ. In low light broad pupils and touch
// pay off. Broad paddles aid slow water manoeuvres but cost drag in current.
double FBodyPlan::OrganFit(double Light,double Flow) const
{
    const double Shade=1.-Light;
    const double Touch=Feeler*(.5+Fringe);
    const double Sight=FMath::Min(1.,Light/BodyRules.DimThreshold)*Lens*(Shade*Pupil+Light*(1.-Pupil));
    const double Stroke=Flow*FinLength+(1.-Flow)*FinBreadth;
    const double Cost=BodyRules.OrganCost;
    double Fit=Shade*(Touch-1.)-Cost*(Touch*Touch-1.);
    if(Pairs(EPart::Eye))Fit+=Regressed?Cost-.5:Sight-.5-Cost*(Lens*Lens-1.);
    if(Pairs(EPart::Fin))Fit+=Stroke-1.-Cost*(FinLength*FinLength+FinBreadth*FinBreadth-2.);
    return Fit;
}
double FBodyPlan::Burden() const
{
    double Load=0;
    for(int J=0;J<Count;J++)Load+=FMath::CountBits64(uint64(Spine[J].Pairs))*Spine[J].Span;
    const double Drag=FMath::Max(0.,Feeler*(.5+Fringe)-1.)+
        Pairs(EPart::Eye)*FMath::Max(0.f,Lens*Lens-1.f)+Pairs(EPart::Fin)*FMath::Max(0.f,FinLength*FinBreadth-1.f);
    return Load*BodyRules.ExtraCost+BodyRules.DragCost*Drag+Organs.Upkeep()
        +Scoops*BodyRules.ScoopDemand-Regressed*Pairs(EPart::Eye)*BodyRules.EyeRelief;
}
double FBodyPlan::Fitness(FVector Diet,double Shore,double Rock) const
{
    const double Streamlined=Length/Girth;
    return Diet.X*(Girth+Strength(EPart::Sail))+Diet.Z*(Streamlined+Claw+Strength(EPart::Fin))
        +Diet.Y*(Girth+Strength(EPart::Eye))+Shore*Strength(EPart::Foot)+Rock*Strength(EPart::Shell)
        -Burden()/Coast.Maintenance;
}
uint32 FBodyPlan::Signature() const
{
    uint32 Key=HashCombineFast(GetTypeHash(Count),GetTypeHash(Tail));
    for(float Value:{Length,Girth,Taper,Sweep,Claw,Hue,Coat,Lens,Pupil,FinLength,FinBreadth,Feeler,Fringe})Key=HashCombineFast(Key,GetTypeHash(Value));
    Key=HashCombineFast(Key,GetTypeHash(Mark));
    if(Regressed||Scoops)Key=HashCombineFast(Key,uint32(Regressed)+2u*uint32(Scoops));
    if(Organs.Hearts||Organs.Venom||Organs.Regrows)Key=HashCombineFast(Key,Organs.Code());
    for(int I=0;I<Count;I++){
        Key=HashCombineFast(Key,Spine[I].Pairs);
        Key=HashCombineFast(Key,GetTypeHash(Spine[I].Radius));
        Key=HashCombineFast(Key,GetTypeHash(Spine[I].Span));
    }
    return Key;
}
FGrowingSkin::FGrowingSkin(const FPhenotype& A):FBodyPlan(*A.Body)
{
    const auto& Into=*A.Body;
    const auto& From=*A.ParentForm;
    const double T=A.Maturity();
    if(T<1.){
        Lens=FMath::Lerp(From.Lens,Into.Lens,T);
        Pupil=FMath::Lerp(From.Pupil,Into.Pupil,T);
        FinLength=FMath::Lerp(From.FinLength,Into.FinLength,T);
        FinBreadth=FMath::Lerp(From.FinBreadth,Into.FinBreadth,T);
        Feeler=FMath::Lerp(From.Feeler,Into.Feeler,T);
        Fringe=FMath::Lerp(From.Fringe,Into.Fringe,T);
        Length=FMath::Lerp(From.Length,Into.Length,T);
        Girth=FMath::Lerp(From.Girth,Into.Girth,T);
        Taper=FMath::Lerp(From.Taper,Into.Taper,T);
        Sweep=FMath::Lerp(From.Sweep,Into.Sweep,T);
        Claw=FMath::Lerp(From.Claw,Into.Claw,T);
        Coat=FMath::Lerp(From.Coat,Into.Coat,T);
        const double Turn=Into.Hue-From.Hue;
        Hue=FMath::Frac(1.+From.Hue+(Turn-FMath::RoundToDouble(Turn))*T);
        Count=FMath::Max(From.Count,Into.Count);
        Tail=FMath::Max(From.Tail,Into.Tail);
    }
    for(int I=0;I<Count;I++){
        Axis[I]=double(I)/(Count-1);
        if(T>=1.)continue;
        const int Cut=FMath::Abs(A.Junction)-1;
        const int Old=I-int(A.Junction>0&&I>Cut);
        const int Next=A.Junction<0?(I==Cut?FMath::Max(0,I-1):I-int(I>Cut)):I;
        Axis[I]=FMath::Lerp(double(Old)/(From.Count-1),double(Next)/(Into.Count-1),T);
        Spine[I]=Into.Spine[Next];
        Spine[I].Radius=FMath::Lerp(From.Spine[Old].Radius,Spine[I].Radius,T);
        Spine[I].Span=FMath::Lerp(From.Spine[Old].Span,Spine[I].Span,T);
        if(A.Junction<0&&I==Cut)Spine[I].Pairs=From.Spine[Old].Pairs;
    }
    for(int I=0;I<Tail;I++){
        TailSpan[I]=FMath::Lerp(double(I<From.Tail),double(I<Into.Tail),T);
        Fan[I]=I-.5*(FMath::Lerp(double(From.Tail),double(Into.Tail),T)-1.);
    }
}
double FPhenotype::Maturity() const
{
    return GrowthStart<0?1.:FMath::SmoothStep(0.,double(BodyRules.BudSteps),double(Clock-GrowthStart));
}
double FPhenotype::Expression(EPart Part) const
{
    if(!Has(Part))return 0.;
    return Bud==Part?Maturity():1.;
}
double FAnimal::TouchReach() const
{
    return Expression(EPart::Gut)*BodyRules.TouchGain*Body->Feeler*(.5+Body->Fringe);
}
double FAnimal::PinchReach() const
{
    if(Body->Claw<Grasp.MinClaw||Expression(EPart::Jaw)<BodyRules.WorkingLimb)return 0.;
    return Contact()*(1.+Grasp.ReachGain*Expression(EPart::Jaw));
}
double FAnimal::Sight(double Illumination) const
{
    const double Touch=TouchReach();
    return FMath::Max(Touch,FMath::Lerp(Coast.Mouth,Coast.Vision*Body->Strength(EPart::Eye),Expression(EPart::Eye)*(Body->Regressed?0.:FMath::Min(1.,Illumination/BodyRules.DimThreshold))));
}
double FAnimal::SwimSpeed() const
{
    return Coast.Swim*(Has(EPart::Muscle)?1.:Affinity.Y+Affinity.Z)
        +Expression(EPart::Fin)*Coast.FinSpeed*Body->Strength(EPart::Fin)*
            (LostSteps?1.-Biosphere::OrganLaw.LostThrust*(1.-FinFraction())/FMath::Max(1,Body->Pairs(EPart::Fin)):1.);
}
double FAnimal::Stride() const{return Expression(EPart::Foot)*Coast.Walk*Body->Strength(EPart::Foot);}
double FAnimal::ShockRange() const{return Has(EPart::Field)?Coast.PulseRadius*Body->Strength(EPart::Field):0.;}
double FAnimal::Contact() const
{
    return Coast.Mouth*FMath::Lerp(1.,double(Body->Claw),FMath::Max(Expression(EPart::Jaw),Expression(EPart::Rasp)));
}
double FAnimal::Guard() const{return Expression(EPart::Shell)*FMath::Min(1.,Coast.Guard*Body->Strength(EPart::Shell));}
double FAnimal::Maintenance() const
{
    const double Coat=FMath::Lerp(ParentForm->Coat,Body->Coat,Maturity());
    const double Exposure=Cold*(1.-Coat)+.5*Coat*Coat;
    return BodyRules.CoatCost*Exposure+Cost+Coast.Maintenance+Body->Burden()+BreathRules.SizeDemand*FMath::Max(0.,Size*Size-1.);
}
}
