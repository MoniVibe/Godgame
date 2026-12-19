#include "FirstDay.h"
#include "HabitatSteps.h"
#include "Genesis.h"
#include "Hearth.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Illumination.h"

namespace Biosphere
{
using V=FVector2D;
double FDayPlant::Yield() const
{
    const auto& T=Type->Tissue;
    return NurseryLaw.RangeFood+NurseryLaw.LeafValue*T.LeafYield+NurseryLaw.SeedValue*T.GrazerYield;
}
void FFirstDay::Survey(const AGenesis& P,FVector Up,FVector Along)
{
    const auto& R=NurseryLaw;
    const auto Side=Up^Along;
    auto Project=[&](FVector World){return V(World|Along,World|Side);};
    // The migrating family and the camera-centred ecology plot have different
    // origins. Include their union, even when a hunter reaches the far edge.
    RangeM=R.RoamM;
    if(P.Plot)for(const auto& A:P.Plot->Now.Animals)
        RangeM=FMath::Max(RangeM,Project(A.Position).Size()+R.CellM);
    GridExtent=R.GridRadius+FMath::CeilToInt((RangeM-R.RoamM)/R.CellM);
    const int N=GridExtent;
    Grid.Reset();Fringe.Reset();
    // The owning planet outlives the watch. Sample newly visited ground on demand.
    SampleTerrain=[&P,Up,Along,Side](int X,int Y){
        const auto S=P.Sample((Up+(Along*X+Side*Y)*(NurseryLaw.CellM/P.Radius())).GetSafeNormal());
        return FDayCell{S.Height,S.SurfaceHeight()-S.Height};
    };
    for(int Y=-N;Y<=N;Y++)for(int X=-N;X<=N;X++)Grid.Add(SampleTerrain(X,Y));
    Forage.Reset();Blocks.Reset();
    if(!P.Plot)return;
    for(int I=0;I<P.Plot->Plants.Num();I++){
        const auto& Herb=P.Plot->Plants[I];
        if(Herb.DepthM>0)continue;
        const V Point=Project(Herb.Base);
        const auto* Type=Rule(Herb.Zone).Food;
        if(!Type||Cell(Point).Depth>R.WadeM)continue;
        Forage.Add({Point,Type,P.Plot->Now.Herbs[I].Food,Herb.Height,I});
    }
    for(const auto& B:P.Plot->Blocks){
        const V Point=Project(B.Center);
        // A soft forage clump hides movement but does not block a hoof.
        if(Forage.ContainsByPredicate([&](const FDayPlant& F){return F.Point.Equals(Point,.001);}))continue;
        Blocks.Add({Point,B.W});
    }
}
FDayCell FFirstDay::Cell(V At) const
{
    const int N=GridExtent;
    const FIntPoint Key(FMath::RoundToInt(At.X/NurseryLaw.CellM),FMath::RoundToInt(At.Y/NurseryLaw.CellM));
    if(FMath::Abs(Key.X)<=N&&FMath::Abs(Key.Y)<=N)return Grid[(N+Key.Y)*(2*N+1)+N+Key.X];
    if(const auto* Found=Fringe.Find(Key))return *Found;
    return SampleTerrain?Fringe.Add(Key,SampleTerrain(Key.X,Key.Y)):FDayCell{};
}
static double DistanceToRay(V P,V Start,V Ray)
{
    const double T=FMath::Clamp(((P-Start)|Ray)/FMath::Max(UE_SMALL_NUMBER,Ray.SizeSquared()),0.,1.);
    return (P-Start-Ray*T).Size();
}
double FFirstDay::CoverAt(V Point) const
{
    double Score=0;
    for(const auto& Plant:Forage){
        if(Plant.Stock<=0)continue;
        const double Near=1.-V::DistSquared(Point,Plant.Point)/FMath::Square(Foraging.BrushM);
        if(Near>0)Score=FMath::Max(Score,Near*FMath::Min(1.,Plant.Height/Foraging.BrushHeightM));
    }
    return Score;
}
void FFirstDay::Include(const FAnimal& Animal,int Index,V Point,V Forward)
{
    check(Count<Capacity);
    if(Count==Life.Num())Life.AddDefaulted();
    auto& A=Life[Count++];
    A=FSubject{};
    A.PlotSlot=Index;A.Slot=Animal.Id;
    A.At=A.Home=Point;A.Facing=Forward.GetSafeNormal();
    A.Focus=Animal.Focus;A.Food=Animal.Energy;A.Stride=Animal.Stride;
    A.Scale=EncounterScale(Animal);
    A.Arc=Animal.Hunter?NurseryLaw.WolfArc:Foraging.SmallArc;
    A.EyeHeight=Animal.Hunter?Foraging.FoxEyeM:Foraging.SmallEyeM;
    A.Hide=Foraging.SmallHide;A.Bone=Foraging.SmallBone;
    A.Jaw=Animal.Hunter?Foraging.FoxJaw:0.;
}
bool FFirstDay::Visible(const FSubject& A,const FSubject& B,double Range) const
{
    const auto& R=NurseryLaw;
    const V Ray=B.At-A.At;
    const double D=Ray.Size();
    Range*=1.+A.Sight*FocusLaw.RangeGain;
    if(B.Conceal>0)Range=FMath::Max(Range*(1.-B.Conceal),FMath::Min(Range,R.ContactM));
    if(A.Trauma.State()==EAwareness::Dazed)Range*=TraumaLaw.DazeSight;
    if(A.Trauma.Disabled()||D>Range||A.Act==EAct::Rest||A.EyeHeight<=0)return false;
    if(D>R.ContactM&&(Ray|A.Facing)<D*FMath::Cos(FMath::DegreesToRadians(A.Arc*.5)))return false;
    const double Start=Cell(A.At).Z+A.EyeHeight,End=Cell(B.At).Z+B.EyeHeight*(1.-B.Down*.5);
    for(double M=R.CellM;M<D;M+=R.CellM)
        if(Cell(A.At+Ray*(M/D)).Z>FMath::Lerp(Start,End,M/D))return false;
    for(const auto& Rock:Blocks){
        if(DistanceToRay(Rock.Point,A.At,Ray)>Rock.Radius)continue;
        const double T=FMath::Clamp(((Rock.Point-A.At)|Ray)/FMath::Max(UE_SMALL_NUMBER,D*D),0.,1.);
        if(Cell(Rock.Point).Z+Rock.Radius*R.BlockHeight>FMath::Lerp(Start,End,T))return false;
    }
    if(D>R.CoverBreakM)for(const auto& Plant:Forage){
        if(Plant.Stock<=0||DistanceToRay(Plant.Point,A.At,Ray)>=R.Shade)continue;
        // The mother can see over low grain at her feet. The calf may be hidden in it.
        const double T=FMath::Clamp(((Plant.Point-A.At)|Ray)/(D*D),0.,1.);
        if(Cell(Plant.Point).Z+Plant.Height>FMath::Lerp(Start,End,T))return false;
    }
    return true;
}
bool FFirstDay::Audible(const FSubject& A,const FSubject& B) const
{
    return !A.Trauma.Disabled()&&B.LastSpeed>0&&V::Distance(A.At,B.At)<
        (NurseryLaw.HearingM+B.LastSpeed*NurseryLaw.NoisePerMps)*(1.-Foraging.NoiseCut*B.Conceal)*(1.+A.Hearing*FocusLaw.RangeGain);
}
int FFirstDay::Browse(const FSubject& A) const
{
    const auto& R=NurseryLaw;
    double Best=0;
    int Chosen=-1;
    for(int J=0;J<Forage.Num();J++){
        const auto& F=Forage[J];
        const double D=V::Distance(A.At,F.Point);
        if(F.Stock<=0||D>R.NoticeFoodM)continue;
        if(A.Act==EAct::Graze&&A.Target==J)return J;
        const double Score=F.Yield()*FMath::Min(F.Stock,R.BrowseBite)/(R.MealDistance+D);
        if(Score>Best){Best=Score;Chosen=J;}
    }
    return Chosen;
}
static bool ClearStep(const FFirstDay& Day,const FSubject& A,FDayCell Here,V Next)
{
    const auto& R=NurseryLaw;
    if(Day.Cell(Next).Depth>R.WadeM||
       FMath::Abs(Day.Cell(Next).Z-Here.Z)>R.GradeLimit*R.CellM)return false;
    for(const auto& B:Day.Blocks){
        const double Gap=V::Distance(Next,B.Point);
        if(Gap<B.Radius+R.ClearanceM&&Gap<V::Distance(A.At,B.Point))return false;
    }
    return true;
}
void FFirstDay::Move(FSubject& A,V Goal,double Speed)
{
    const auto& R=NurseryLaw;
    const V Delta=Goal-A.At;
    const double D=Delta.Size();
    if(D<=UE_SMALL_NUMBER||Speed<=0)return;
    V Dir=Delta/D;
    const auto Here=Cell(A.At);
    const bool Sprint=A.Act==EAct::Charge||A.Act==EAct::Run||A.Act==EAct::Rescue||A.Act==EAct::Flank||A.Act==EAct::Stalk;
    if(Sprint&&Speed>R.Walk&&A.Wind>=FocusLaw.LowWind)
        Speed*=1.+FocusLaw.SpeedGain*A.Focus.Spend(EEffort::Stride,R.Step*FocusLaw.TravelPerS,A.Food);
    const double Step=FMath::Min(D,Speed*A.Trauma.Pace()*R.Step);
    for(int K:{0,1,-1,2,-2,3,-3}){
        const V Try=Dir.GetRotated(A.SteerSide*K*R.SlideAngle);
        const auto Ahead=Cell(A.At+Try*R.CellM);
        const double Cost=1.+R.SlopeCost*FMath::Max(0.,Ahead.Z-Here.Z)/R.CellM+
            Here.Depth/R.WadeM+R.TurnCost*(1.-(Try|A.Facing));
        const double Travel=Step*(1.-A.Debt*R.FatigueDrag)*A.Body.Walk/Cost;
        const V Next=A.At+Try*Travel;
        if(!ClearStep(*this,A,Here,Next))continue;
        // Keep adults from converging on the same point at a plant.
        if(!A.Local()&&A.Slot>=2&&A.Jaw==0){
            bool Crowded=false;
            for(int J=Dam;J<Count;J++){
                const auto& B=Life[J];
                if(&B==&A||Hunter(J)||B.Local())continue;
                const double Gap=V::DistSquared(Next,B.At);
                if(Gap<R.CoverM*R.CoverM&&Gap<V::DistSquared(A.At,B.At)){Crowded=true;break;}
            }
            if(Crowded)continue;
        }
        A.Facing=Try;A.At=Next;A.Speed=Travel/R.Step;
        A.Stride+=Travel*UE_DOUBLE_PI;A.Travel+=Travel;
        A.Food=FMath::Max(0.,A.Food-R.StrideCost*Travel);
        return;
    }
}
int FDaySoul::Score(int Worth,int Courage,int Cohesion,int Kindness) const
{
    const auto& Policy=FSoulPolicy::Shared();
    FSoul Soul,Tags;
    Soul[ESoulAxis::Bold]=Bold;Soul[ESoulAxis::Law]=Order;Soul[ESoulAxis::Good]=Care;
    Tags[ESoulAxis::Bold]=Courage;Tags[ESoulAxis::Law]=Cohesion;Tags[ESoulAxis::Good]=Kindness;
    return Policy.Score(Soul,Tags,FMath::Clamp(Worth,0,Policy.Scale));
}
void FFirstDay::Souls(uint32 Seed)
{
    for(int I=0;I<Count;I++){
        auto& A=Life[I];
        FRandomStream Stream(Seed^(uint32(A.Slot)*0x9e3779b9u));
        A.Soul={Stream.RandRange(-1000,1000),Stream.RandRange(-1000,1000),Stream.RandRange(-1000,1000)};
    }
}
void FDayWatch::ChangeSouls()
{
    Wards.Reset();
    Initial.Souls(Key+uint32(++Variant));
    Now=Initial;
    Tick=0;Seconds=0;Paused=false;
}
int FFirstDay::Nearby(int Id,double Range) const
{
    int Total=0;
    for(int J=Dam;J<Count;J++)
        if(J!=Id&&!Hunter(J)&&Life[J].Scale>=Foraging.CrowdScale&&Life[J].Trauma.State()<EAwareness::Staggered&&Life[J].Act!=EAct::Dead&&Life[J].Body.Stamina>0&&
            V::DistSquared(Life[J].At,Life[Id].At)<Range*Range)++Total;
    return Total;
}
// Even a hunter can be prey. Packmates stay allied and an armed rival
// requires a larger size advantage than a grazer.
static bool Edible(const FSubject& Hunter,const FSubject& Other)
{
    if(&Hunter==&Other||Other.Grip>=0)return false;
    if(Other.Jaw>0&&Other.Scale>Hunter.Scale*Foraging.RivalScale)return false;
    return Other.Meat>0||(Other.Act!=EAct::Dead&&Other.Scale<=Hunter.Scale*Foraging.SizeLimit);
}
int FFirstDay::PickPrey(int Id,double Range) const
{
    const auto& W=Life[Id];
    const auto& R=NurseryLaw;
    int Best=-1;
    double Highest=-DBL_MAX;
    bool Detected[Capacity]{};
    const auto& Mate=Life[Partner(Id)];
    const bool Escort=PackMember(Id)&&Mate.Grip>=0&&V::Distance(W.At,Mate.At)<R.CallM;
    for(int J=0;J<Count;J++)
        Detected[J]=J!=Partner(Id)&&Edible(W,Life[J])&&(Visible(W,Life[J],Range)||Audible(W,Life[J]));
    for(int J=0;J<Count;J++){
        if(!Detected[J])continue;
        const auto& B=Life[J];
        int Others=0;
        for(int K=Dam;K<Count;K++)
            if(K!=J&&Detected[K]&&Life[K].Scale>=Foraging.CrowdScale&&Life[K].Act!=EAct::Dead&&V::Distance(B.At,Life[K].At)<R.GroupM)++Others;
        const bool Screen=Escort&&B.Act==EAct::Rescue&&V::Distance(B.At,Mate.At)<GripLaw.ScreenM;
        const double Gap=V::Distance(W.At,B.At);
        // A quick meal can outrank a more valuable but distant or guarded one.
        const double Need=FMath::Max(Foraging.MealFloor,R.Full-W.Food);
        const double Yield=B.Meat>0?B.Meat:R.Meat*B.Scale+B.Food;
        const double Meal=FMath::Min(1.,Yield*Web.FoxEfficiency/Need);
        const double Catch=Foraging.InterceptWorth*FMath::Max(0.,1.-Gap/R.CutOffM);
        const double Merit=Catch+Meal*Foraging.MealWorth+(Screen?GripLaw.ScreenWorth:0.)+
            (B.Meat>0?R.Meat:R.SizeBias*(1.-B.Scale)+R.LimpBias*(1.-B.Body.Walk)-Others*R.NumbersCost-B.Jaw*Foraging.RivalRisk)
            -R.DistanceCost*Gap+(W.Quarry==J?R.Fixation:0.);
        if(Merit>Highest){Highest=Merit;Best=J;}
    }
    return Best;
}
void FFirstDay::Start()
{
    *this=FFirstDay{};
    const auto& R=NurseryLaw;
    for(int I=0;I<Count;I++){
        auto& A=Life[I];
        A.Slot=I;
        A.SteerSide=I%2?1:-1;
        A.Jaw=PackMember(I)?R.Jaw:0;
        A.EyeHeight=Hunter(I)?R.HunterEyeM:I==Dam?R.EyeM:R.PupEyeM;
        A.Arc=Hunter(I)?R.WolfArc:R.ElkArc;
        A.Hide=I==Calf?R.Hide:R.AdultHide;A.Bone=R.Bone;
    }
    Life[Calf].Scale=R.CalfScale;
    Life[Calf].Act=EAct::Rise;
    Life[Calf].Down=1;
    Life[Calf].Food=R.CalfFood;
    Life[Dam].At=R.DamStart;
    Life[Dam].Food=R.DamFood;
    for(int I=Pack;I<Herd;I++){
        auto& W=Life[I];
        W.Home=W.At=R.Den+R.PackSpacing*(I-Pack);
        W.Facing=(-W.At).GetSafeNormal();
        W.Food=R.WolfFood+R.WolfGap*(I-Pack);
    }
}
void FFirstDay::Note(int Id,EIncident Kind,int Other,int Part,EImpact Type,double Severity)
{
    auto& A=Life[Id];
    A.History.Record({StepIndex,Kind,int8(Other),int8(Part),Type,A.Trauma.State(),
        uint8(FMath::RoundToInt(100.*FMath::Clamp(Severity,0.,1.)))});
}
void FFirstDay::CheckCondition(int Id,EAwareness Before)
{
    auto& A=Life[Id];
    const auto Now=A.Trauma.State();
    if(Now==Before)return;
    if(Now>=EAwareness::Staggered){
        if(Now==EAwareness::Staggered)++Staggers;
        if(A.Grip>=0&&(Hunter(Id)||Now==EAwareness::Dead))
            Release(Hunter(Id)?Id:A.Grip,EIncident::Dropped);
        A.Opponent=-1;A.Windup=0;A.Speed=0;A.RunUp=0;A.Seen=A.Heard=false;
        if(A.Grip<0){A.Act=EAct::Watch;A.Target=-1;A.Elapsed=0;}
    }
    if(Now==EAwareness::Dead){
        A.Act=EAct::Dead;
        if(A.Local()){
            ++SmallKills;
            if(PackMember(A.LastAttacker))++PackSmallKills;
        }else if(!Hunter(Id))++Deaths;
        if(Id==Calf)Alive=false;
        A.Meat=NurseryLaw.Meat*A.Scale+A.Food;
        A.FoodAtDeath=A.Meat;
        A.Food=0;
    }
    Note(Id,Now==EAwareness::Clear?EIncident::Recovered:EIncident::Status);
}
static double LoadRatio(const FSubject& Carrier,const FSubject& Prey)
{
    // Relative mass at equal density. Injured legs reduce load-bearing capacity.
    const double Ratio=Prey.Scale/Carrier.Scale;
    return Ratio*Ratio*Ratio/FMath::Max(UE_SMALL_NUMBER,Carrier.Jaw*GripRule.Power*Carrier.Body.Walk);
}
bool FFirstDay::Opening(int Id,int Target) const
{
    const auto& W=Life[Id];
    const auto& B=Life[Target];
    if(!Hunter(Id)||Hunter(Target)||B.Scale<Foraging.GripMinScale||B.FreeTime>0||W.Wind<GripLaw.MinWind||LoadRatio(W,B)>1.)return false;
    // Only a guard the attacker can perceive deters the grab.
    const auto& Guard=Life[Dam];
    return Target!=Calf||V::Distance(Guard.At,B.At)>NurseryLaw.GuardM||
        !Visible(W,Guard,NurseryLaw.SupportM)||Guard.Trauma.State()>=EAwareness::Staggered||
        Guard.Body.Walk*Guard.Trauma.Pace()<GripLaw.GuardWalk||Guard.Act==EAct::Run||
        Guard.BiteDelay>0||(Guard.Opponent>=0&&Guard.Opponent!=Id);
}
void FFirstDay::Release(int Id,EIncident Why)
{
    auto& W=Life[Id];
    const int J=W.Grip;
    if(J<0)return;
    auto& B=Life[J];
    check(B.Grip==Id);
    Note(Id,Why,J);
    Note(J,EIncident::Freed,Id);
    W.Grip=B.Grip=-1;
    W.Act=B.Act=EAct::Watch;
    W.Target=B.Target=-1;
    W.Elapsed=B.Elapsed=0;
    B.FreeTime=GripLaw.FreeS;
    B.Alarm=NurseryLaw.SafeS;B.Panic=NurseryLaw.FlightHoldS;B.LastKnown=W.At;
    W.BiteDelay=GripRule.Recovery;
    LastContact=J;
}
void FFirstDay::BeginContact(int Id,int Target,double Closing)
{
    auto& A=Life[Id];
    if(A.Busy()||A.BiteDelay>0||Life[Target].Act==EAct::Dead||(Life[Target].Grip>=0&&!Hunter(Target)))return;
    A.Conceal=0;
    const V Direction=(Life[Target].At-A.At).GetSafeNormal();
    const double Approach=A.Speed*(A.Facing|Direction);
    const bool Charge=A.Act==EAct::Charge&&A.Target==Target&&A.CanBrace()&&(A.Facing|Direction)>=ChargeLaw.Heading&&
        A.RunUp>=ChargeLaw.RunUpM&&Approach>=ChargeLaw.MinMps&&A.Wind>=ChargeLaw.Wind;
    if(Charge)Closing=FMath::Min(Approach,ChargeLaw.MaxMps);
    A.RunUp=0;
    A.Act=Charge?EAct::Charge:Opening(Id,Target)?EAct::Seize:EAct::Watch;
    A.Opponent=Target;A.Windup=A.Attack().Windup;A.Closing=Closing;
    A.Strike=A.Focus.Spend(A.Act==EAct::Seize?EEffort::Grip:EEffort::Strike,FocusLaw.ContactCost,A.Food);
    A.Wind=FMath::Max(0.,A.Wind-A.Attack().Cost);
    if(!Hunter(Id))A.Food=FMath::Max(0.,A.Food-NurseryLaw.GuardDrain);
    A.Target=Target;A.Elapsed=0;
}
void FFirstDay::ResolveContacts()
{
    const auto& R=NurseryLaw;
    // Fixed slot order breaks ties. An earlier stun can cancel a later strike.
    for(int I=0;I<Count;I++){
        auto& A=Life[I];
        const int J=A.Opponent;
        if(J<0)continue;
        if(Hunter(I)&&A.Reason==EBreak::Ward){A.Opponent=-1;A.Windup=0;A.Act=EAct::Watch;continue;}
        const auto& Hit=A.Attack();
        auto& B=Life[J];
        const V Toward=(B.At-A.At).GetSafeNormal();
        if(Hunter(I)&&B.Act!=EAct::Dead&&A.Windup>R.Step+UE_SMALL_NUMBER)Move(A,B.At,R.Stalk*R.ContactPace);
        A.Windup=FMath::Max(0.,A.Windup-R.Step);
        if(A.Windup>UE_SMALL_NUMBER)continue;
        A.Opponent=-1;A.BiteDelay=Hit.Recovery;
        const bool Seize=A.Act==EAct::Seize;
        const bool Charge=A.Act==EAct::Charge;
        const bool LostCharge=Charge&&(!A.CanBrace()||(A.Facing|Toward)<ChargeLaw.Heading);
        A.Act=EAct::Watch;
        const bool Lost=LostCharge||B.Act==EAct::Dead||(!Hunter(J)&&B.Grip>=0)||V::Distance(A.At,B.At)>Hit.Reach||
            (Hunter(I)&&(A.Facing|Toward)<0)||!Visible(A,B,Hit.Reach);
        if(Lost){
            Note(I,EIncident::Miss,J,-1,Hit.Type);
            ++Misses;
            continue;
        }
        FRandomStream Roll(StepIndex*0x9e3779b9u+uint32(I*Capacity+J));
        if(!B.Busy()&&B.Act==EAct::Run&&(B.Alarm>0||B.Panic>0)&&(Visible(B,A,R.WatchM)||Audible(B,A))){
            const float Evade=B.Focus.Spend(EEffort::Dodge,FocusLaw.DodgeCost,B.Food);
            if(Roll.FRand()<FocusLaw.DodgeChance*Evade*B.Wind*B.Body.Walk*FMath::Max(0.f,1.f-A.Strike)){
                Note(I,EIncident::Miss,J);Note(J,EIncident::Dodged,I);++Misses;
                continue;
            }
        }
        const float CriticalRoll=Roll.FRand();
        const bool Critical=CriticalRoll<FMath::Min(FocusLaw.CritChance,FocusLaw.CritChance*A.Strike*A.Strike);
        // A highly practised grip can turn a capture into crushing contact.
        if(Seize&&!Critical){
            B.Trauma.Startle(Toward,.24);
            A.Grip=J;B.Grip=I;
            A.Act=EAct::Carry;B.Act=EAct::Held;
            A.Target=J;B.Target=I;
            A.Elapsed=B.Elapsed=A.Struggle=A.Stuck=0;
            B.Opponent=-1;B.Windup=0;
            A.Seen=A.Heard=false;A.Trace=0;
            ++Grabs;LastContact=J;
            Note(I,EIncident::Grabbed,J);
            Note(J,EIncident::Carried,I);
            continue;
        }
        const V Danger=-Toward;
        const int Side=(B.Facing^Danger)>0?1:-1;
        const int Fore=(B.Facing|Danger)>0?1:-1;
        int Part=INDEX_NONE;
        for(int K=0;K<UE_ARRAY_COUNT(Organs);K++)
            if(Organs[K].Side==Side&&Organs[K].Fore==Fore){Part=K;break;}
        check(Part!=INDEX_NONE);
        const double Strength=Hunter(I)?A.Jaw:A.Scale*A.Body.Walk;
        const double Resistance=FMath::Min(1.,B.Scale/R.CalfScale);
        // Relative volume approximates mass. Contact still requires reach, sight and time.
        const double Mass=FMath::Cube(A.Scale/B.Scale);
        const double Leverage=FMath::Min(double(FocusLaw.MaxLeverage),FMath::Pow(Mass,double(FocusLaw.MassExponent)));
        const double Fuel=FMath::Clamp(A.Food/FocusLaw.FullFuel,0.,1.);
        const double Drive=FocusLaw.MinForce+(1.-FocusLaw.MinForce)*Fuel*A.Wind;
        const double Compression=Seize?Mass:1.;
        const double Momentum=Charge?ChargeLaw.PowerAtCap*A.Crown*FMath::Square(A.Closing/ChargeLaw.MaxMps):R.Charge*A.Closing;
        const double Force=Strength/Resistance*Compression*(Hit.Power+Momentum)*(1.+A.Practice*R.TrackGain)*
            Drive*(1.+FocusLaw.ForceGain*A.Strike*Leverage)*(Critical?FocusLaw.CritForce:1.);
        const auto Before=B.Trauma.State();
        const double Wound=B.Trauma.Receive(B.Body,Part,Hit.Type,Force,B.Hide,B.Bone,Toward,Fore>0?.28:.74,Side);
        if(Charge){++Charges;Note(I,EIncident::Charged,J,Part,Hit.Type,Wound);}
        else if(Hunter(I))++Bites;else ++Kicks;
        LastContact=J;
        Note(I,Wound>0?(Critical?EIncident::Critical:EIncident::Hit):EIncident::Blocked,J,Part,Hit.Type,Wound);
        Note(J,Wound>0?EIncident::Struck:EIncident::Blocked,I,Part,Hit.Type,Wound);
        if(Wound<=0)continue;
        if((Charge||Hit.Type==EImpact::Blunt)&&B.Grip<0){
            const double Push=FMath::Min(R.CellM,Fluid.KnockMps*Fluid.FlinchS*Wound*Leverage);
            const auto Next=B.At+Toward*Push;
            if(ClearStep(*this,B,Cell(B.At),Next))B.At=Next;
        }
        B.LastAttacker=I;
        if(Critical){
            const auto& Tissue=TraumaRules[int(Hit.Type)];
            const double Overload=(Force-B.Hide*Tissue.HideFactor)/(1.+B.Bone*Tissue.BoneFactor)-Foraging.ShockLimit;
            if(Overload>0){
                const double Loss=FMath::Min(B.Trauma.Blood,Overload*Foraging.BloodPerExcess);
                B.Trauma.Blood-=Loss;
                if(Tissue.BleedPerS>0)BloodField.Shed(J,B.At,Toward*Fluid.KnockMps,Loss,false,0);
            }
        }
        if(PackMember(I)&&B.Local())++SmallBites;
        // Equal bleeding is a larger fraction of a small animal's circulation.
        if(Hit.Type==EImpact::Tear&&Resistance<1.)
            B.Trauma.Bleed+=Wound*TraumaRules[int(Hit.Type)].BleedPerS*(1./Resistance-1.);
        A.Practice=FMath::Min(1.,A.Practice+R.Practice);
        if(Hunter(J)){
            if(B.Grip>=0)Release(J,EIncident::Dropped);
            B.Alarm=R.RecoverS;B.Reason=EBreak::Guard;
            B.Escape=B.At+Toward*R.RetreatM;++Repels;
            auto& Dependent=Life[Calf];
            if(I==Dam&&Alive&&V::Distance(Dependent.At,A.At)<=R.GuardM&&
                (Visible(Dependent,A,R.GuardM)||Audible(Dependent,A))){
                Dependent.Protector=I;
                Note(Calf,EIncident::Protected,I);
            }
        }else{
            B.Alarm=R.SafeS;B.Panic=R.FlightHoldS;B.LastKnown=A.At;
        }
        CheckCondition(J,Before);
    }
}
void FFirstDay::Step(double Sun,const FVitalBody& Health)
{
    const auto& R=NurseryLaw;
    const int Margin=FSoulPolicy::Shared().CommitmentMargin;
    const double Dt=R.Step;
    const bool Night=Sun<R.Dark;
    auto& Young=Life[Calf];
    auto& Mother=Life[Dam];
    const double Range=Night?R.NightM:R.WatchM;
    auto Distance=[](const FSubject& A,const FSubject& B){return V::Distance(A.At,B.At);};
    ++StepIndex;
    BloodField.Age(Dt,Raining);
    V Before[Capacity];
    for(int I=0;I<Count;I++){
        auto& A=Life[I];
        Before[I]=A.Facing;
        A.LastSpeed=A.Speed;
        if(A.Act!=EAct::Creep)A.Conceal=0;
        A.Speed=0;
        if(A.Act==EAct::Dead)continue;
        const auto Condition=A.Trauma.State();
        const double Reserve=A.Trauma.Blood;
        A.Trauma.Advance(Dt);
        const double Lost=Reserve-A.Trauma.Blood;
        if(Lost>0){
            const auto& W=A.Trauma.Wounds;
            const int LastCut=W.FindLastByPredicate([](const FLesion& L){return TraumaRules[int(L.Type)].BleedPerS>0;});
            const auto* Cut=LastCut>=0?&W[LastCut]:nullptr;
            const auto Offset=!Cut?FVector2D::ZeroVector:
                A.Facing*(.5-Cut->Site)+FVector2D(-A.Facing.Y,A.Facing.X)*(.19*Cut->Side);
            const auto Velocity=Cut&&Cut->Age<Fluid.FlinchS?Cut->Direction*(Cut->Depth*Fluid.KnockMps):FVector2D::ZeroVector;
            BloodField.Shed(I,A.At+Offset,Velocity,Lost,false,0);
        }
        CheckCondition(I,Condition);
        if(A.Act==EAct::Dead)continue;
        A.FreeTime=FMath::Max(0.,A.FreeTime-Dt);
        A.BiteDelay=FMath::Max(0.,A.BiteDelay-Dt);
        const bool Sprint=A.LastSpeed>R.Walk;
        const bool Quiet=A.Act==EAct::Watch&&A.Alarm<=0&&!A.Busy()&&A.LastSpeed==0;
        A.Focus.Advance(Dt,A.Food,Quiet,A.Act==EAct::Rest);
        A.Hearing=A.Sight=0;
        if(!A.Busy()){
            if(A.Act==EAct::Search||(A.Act==EAct::Watch&&A.Alarm>0))
                A.Sight=A.Focus.Spend(EEffort::Sight,Dt*FocusLaw.ScanPerS,A.Food);
            if(A.Act==EAct::Hide||A.Act==EAct::Search||A.Act==EAct::Run)
                A.Hearing=A.Focus.Spend(EEffort::Hearing,Dt*FocusLaw.ScanPerS,A.Food);
        }
        const double Saving=Sprint&&A.Wind<FocusLaw.LowWind&&!A.Busy()?
            FocusLaw.WindSaving*A.Focus.Spend(EEffort::Endurance,Dt*FocusLaw.TravelPerS,A.Food):0.;
        const double WindRate=Sprint?-(1.-Saving)/R.WindS:A.Act==EAct::Carry?0.:1./R.RestS;
        A.Wind=FMath::Clamp(A.Wind+Dt*WindRate,0.,1.);
        A.Food=FMath::Max(0.,A.Food-Dt*(R.Metabolism+(Sprint?R.ChaseCost:0.)));
        A.Debt=FMath::Clamp(A.Debt+Dt*(A.Act==EAct::Rest?-R.Recovery:R.Fatigue),0.,1.);
        A.Alarm=FMath::Max(0.,A.Alarm-Dt);
        A.Panic=FMath::Max(0.,A.Panic-Dt);
    }
    for(int I=Pack;I<Count;I++)
        if(Hunter(I)&&Life[I].Reason==EBreak::Ward)Release(I,EIncident::Dropped);
    ResolveContacts();
    const FScentGrid Smell(BloodField);
    auto Do=[&](FSubject& A,EAct Next,int Target=-1){
        if(A.Act!=Next||A.Target!=Target){
            if(A.Act==EAct::Nurse||A.Act==EAct::Graze||A.Act==EAct::Rest)
                Interrupts+=Next==EAct::Charge||Next==EAct::Run||Next==EAct::Shield||Next==EAct::Hide||Next==EAct::Regroup;
            A.RunUp=0;
            if(A.Act!=Next){
                const int Id=int(&A-Life.GetData());
                switch(Next){
                case EAct::Creep: Note(Id,EIncident::Stalked,Target);break;
                case EAct::Rescue: Note(Id,EIncident::Rescue,Target);++Rescues;break;
                case EAct::Hide: Note(Id,EIncident::Hid,Dam);break;
                case EAct::Shield: Note(Id,EIncident::Shielded,Target);break;
                case EAct::Run: Note(Id,EIncident::Fled,Target);break;
                case EAct::Feed: Note(Id,EIncident::Fed,Target);break;
                case EAct::Nurse: Note(Id,EIncident::Nursed,Dam);break;
                case EAct::Graze: Note(Id,EIncident::Grazed);break;
                default:break;
                }
            }
            A.Act=Next;A.Elapsed=0;A.Target=Target;
        }
        A.Elapsed+=Dt;
    };
    auto Sleep=[&](const FSubject& A){
        return A.Debt>(A.Act==EAct::Rest?R.WakeAt:Night?R.WakeAt:R.SleepAt);
    };
    auto FacingNow=[&](int I){
        const double Turn=FMath::Atan2(Before[I]^Life[I].Facing,Before[I]|Life[I].Facing);
        return Before[I].GetRotated(FMath::RadiansToDegrees(FMath::Clamp(Turn,-R.TurnRadiansPerS*Dt,R.TurnRadiansPerS*Dt)));
    };
    auto RunSpeed=[&](const FSubject& A,double Pace){
        return FMath::Lerp(R.Walk,Pace,FMath::Min(1.,A.Wind/R.Press));
    };
    // Sample both hunters before either can broadcast or move.
    for(int I=Pack;I<Count;I++){
        if(!Hunter(I))continue;
        auto& W=Life[I];
        if(W.Busy())continue;
        const int Choice=PickPrey(I,Range);
        W.Seen=W.Heard=false;
        if(Choice>=0){
            const auto& B=Life[Choice];
            W.Seen=Visible(W,B,Range);W.Heard=Audible(W,B);
            W.Quarry=Choice;W.LastKnown=B.At;W.Trace=R.TraceS;
            W.Course=W.Seen?B.Facing*B.LastSpeed:V::ZeroVector;
        }else{
            const bool Gone=W.Quarry>=0&&(Life[W.Quarry].Grip>=0||
                (Life[W.Quarry].Act==EAct::Dead&&Life[W.Quarry].Meat<=0));
            W.Trace=Gone?0.:FMath::Max(0.,W.Trace-Dt);
            if(W.Trace<=0)W.Quarry=-1;
        }
    }
    auto BreakAway=[&](FSubject& W,EBreak Why,V From){
        W.Alarm=R.RecoverS;W.Reason=Why;
        W.Escape=W.At+(W.At-From).GetSafeNormal()*R.RetreatM;
        Do(W,EAct::Retreat);
    };
    bool Chasing=false;
    for(int I=Pack;I<Count;I++){
        if(!Hunter(I))continue;
        auto& W=Life[I];
        const auto& Mate=Life[Partner(I)];
        if(W.Grip>=0){
            auto& B=Life[W.Grip];
            const float Brace=W.Focus.Spend(EEffort::Grip,Dt*FocusLaw.CarryPerS,W.Food);
            const double Load=LoadRatio(W,B)/(1.+FocusLaw.GripSaving*Brace);
            W.Elapsed+=Dt;
            W.Wind=FMath::Max(0.,W.Wind-Dt*GripLaw.DrainPerS*Load);
            B.Elapsed=W.Elapsed;
            W.Struggle+=Dt*GripLaw.StrugglePerS*B.Body.Walk*B.Trauma.Pace()*B.Wind;
            if(V::Distance(W.At,W.Home)<=R.ReachM)Release(I,EIncident::SetDown);
            else if(W.Elapsed>=GripLaw.HoldS||W.Struggle>=1.||W.Wind<R.Tired||Load>1.||W.Stuck>=GripLaw.StuckS)
                Release(I,EIncident::Slipped);
            else{
                Chasing=true;
                Move(W,W.Home,RunSpeed(W,R.Stalk)*(GripLaw.CarryPace-GripLaw.LoadDrag*Load));
                W.Stuck=W.Speed>UE_SMALL_NUMBER?0.:W.Stuck+Dt;
                CarriedM+=W.Speed*Dt;
                continue;
            }
        }
        if(W.Busy())continue;
        const bool NearbyMate=PackMember(I)&&!Mate.Trauma.Disabled()&&Distance(W,Mate)<R.CallM;
        if(W.Alarm>0){
            Do(W,EAct::Retreat);
            Move(W,W.Reason==EBreak::Ward?W.Home:W.Escape,R.Walk);
            continue;
        }
        W.Reason=EBreak::None;
        int Danger=INDEX_NONE;
        double Nearest=R.AlertM;
        for(int J=Pack;J<Count;J++){
            const auto& Other=Life[J];
            if(!Hunter(J)||J==Partner(I)||Other.Trauma.Disabled()||!Edible(Other,W))continue;
            const double Gap=Distance(W,Other);
            if(Gap<Nearest&&(Visible(W,Other,Range)||Audible(W,Other)||Gap<R.ContactM)){
                Nearest=Gap;Danger=J;
            }
        }
        if(Danger>=0){
            W.Panic=R.FlightHoldS;W.Escape=Life[Danger].At;
            if(W.Act!=EAct::Run)Note(I,EIncident::Alarm,Danger);
        }
        if(W.Panic>0){
            Do(W,EAct::Run,Danger);
            Move(W,W.At+(W.At-W.Escape).GetSafeNormal()*R.RetreatM,RunSpeed(W,R.Stalk));
            continue;
        }
        // A nearby packmate can call the other back to a meal even when live
        // prey is still in sight. Share the location, never copy the food.
        const bool Dinner=Mate.Act==EAct::Feed&&Mate.Quarry>=0&&Life[Mate.Quarry].Meat>0;
        if(NearbyMate&&Mate.Grip<0&&Mate.Quarry>=0&&Life[Mate.Quarry].Grip<0&&
           ((Dinner&&W.Quarry!=Mate.Quarry)||((Mate.Seen||Mate.Heard)&&W.Trace<=0))){
            W.Seen=W.Heard=false;
            W.Trace=R.TraceS;W.LastKnown=Mate.LastKnown;W.Course=Mate.Course;W.Quarry=Mate.Quarry;++Calls;
        }
        const bool Support=NearbyMate&&Mate.Food<=R.HuntAt&&Mate.Alarm<=0;
        if(W.Food>R.HuntAt+(Support?R.PackCommit:0.)&&W.Act!=EAct::Feed){
            Do(W,Sleep(W)?EAct::Rest:EAct::Watch);W.Reason=EBreak::Full;
            if(W.Trace>0)W.Facing=(W.LastKnown-W.At).GetSafeNormal();
            continue;
        }
        // Stay with the catch unless a perceived pursuer threatens the carrier.
        if(NearbyMate&&Mate.Grip>=0&&(Visible(W,Mate,Range)||Audible(W,Mate))&&
            (W.Quarry<0||(!W.Seen&&!W.Heard)||Life[W.Quarry].Act!=EAct::Rescue)){
            Do(W,EAct::Follow,Partner(I));
            if(Distance(W,Mate)>R.CoverM)
                Move(W,Mate.At,RunSpeed(W,R.Stalk));
            continue;
        }
        if(!W.Seen&&!W.Heard&&!Smell.Cells.IsEmpty()){
            const auto Trail=Smell.Sense(W.At,I);
            if(Trail.Source<uint32(Count)&&!Hunter(int(Trail.Source))&&V::Distance(Trail.At,W.At)>R.ReachM){
                Do(W,EAct::Search);
                Move(W,Trail.At,RunSpeed(W,R.Stalk));
                ++ScentSteps;continue;
            }
        }
        if(W.Quarry<0){
            if(Sleep(W)){Do(W,EAct::Rest);continue;}
            Do(W,EAct::Search);
            Move(W,W.Home+V(R.PatrolM,0).GetRotated(R.FlankAngle*FMath::Sin(W.Elapsed*R.ScanRate+I)),R.Walk);
            continue;
        }
        auto& Prey=Life[W.Quarry];
        if(Distance(W,Prey)<R.ReachM&&Prey.Meat>0){
            Do(W,EAct::Feed,W.Quarry);
            const double Bite=FMath::Max(0.,FMath::Min3(Prey.Meat,R.FeedRate*Dt*W.Jaw,(R.Full-W.Food)/Web.FoxEfficiency));
            if(PackMember(I)&&Prey.Local())SmallMeals+=Bite;
            Prey.Meat-=Bite;W.MeatEaten+=Bite;W.Food+=Bite*Web.FoxEfficiency;
            W.GenePoints+=Bite*R.GenePerFood;
            if(W.Food>=R.Full||Prey.Meat<=0)Do(W,EAct::Watch);
            continue;
        }
        if(Prey.Meat>0){
            Do(W,EAct::Stalk,W.Quarry);
            Move(W,W.LastKnown,R.Walk);
            continue;
        }
        if(W.Wind<R.Tired){BreakAway(W,EBreak::Wind,W.LastKnown);continue;}
        if(PackMember(I))Chasing=true;
        V Aim=W.LastKnown;
        const double Gap=V::Distance(W.At,Aim);
        const bool Cut=Support&&I>Pack&&Mate.Quarry==W.Quarry&&Gap>R.CutOffM;
        if(Cut){
            const V Direction=(Aim-Mate.At).GetSafeNormal();
            const V Side(-Direction.Y,Direction.X);
            Aim+=Side*FMath::Min(R.FlankM,Gap-R.CutOffM)*(((W.At-Aim)|Side)<0?-1.:1.)+W.Course*R.LeadS;
            ++Flanks;
        }
        // Brush can break the hunter's sight too. Stay low to the last known
        // location until contact returns, rather than reading an unseen action.
        const bool Stalkable=W.Seen?
            Prey.Act!=EAct::Run&&Prey.Act!=EAct::Hide&&Prey.Act!=EAct::Rescue&&Prey.Act!=EAct::Shield:
            W.Act==EAct::Creep&&W.Trace>0;
        const bool Slow=Gap>Foraging.SpringM&&Stalkable;
        if(Slow){
            Do(W,EAct::Creep,W.Quarry);
            // Bias the next step toward live cover that still closes the gap.
            const V Direction=(Aim-W.At).GetSafeNormal();
            double BestCover=0.;
            V Waypoint=Aim;
            for(const auto& Patch:Forage){
                const V To=Patch.Point-W.At;
                const double Along=To|Direction;
                if(Patch.Stock<=0||Along<=0||Along>=Gap||To.SizeSquared()>FMath::Square(R.FlankM))continue;
                const double Side=FMath::Abs(To^Direction);
                const double Value=Patch.Height*(Along/To.Size())-Side/Foraging.BrushM;
                if(Value>BestCover){
                    BestCover=Value;
                    Waypoint=Patch.Point+Direction*Foraging.BrushM;
                }
            }
            Move(W,Waypoint,Foraging.CreepMps);
            W.Brush=CoverAt(W.At);
            const float Concealment=W.Focus.Spend(EEffort::Stealth,Dt*FocusLaw.StalkPerS,W.Food);
            const double Mask=Foraging.BaseStealth+W.Brush*Foraging.BrushBonus+Concealment*FocusLaw.MaskGain;
            W.Conceal=FMath::Min(Mask,Foraging.MaxStealth)*FMath::Min(1.,W.Elapsed/Foraging.FadeS);
            if(PackMember(I)){Sneaking+=Dt;DeepestCover=FMath::Max(DeepestCover,W.Brush);}
        }else{
            W.Conceal=0;
            Do(W,Cut?EAct::Flank:EAct::Stalk,W.Quarry);
            Move(W,Aim,RunSpeed(W,(W.Local()?double(Web.FoxSpeedMps):R.Stalk)*(1.+W.Practice*R.TrackGain)));
        }
    }
    if(Chasing)Pursuit+=Dt;
    // Watch even a resting predator. Only an approach or a close contact triggers flight.
    int Threat[Capacity];
    bool Pressed[Capacity]{};
    for(int J=0;J<Count;J++){
        Threat[J]=-1;
        auto& A=Life[J];
        if(Hunter(J)||A.Busy())continue;
        double Closest=DBL_MAX;
        for(int I=Pack;I<Count;I++){
            if(!Hunter(I))continue;
            const auto& W=Life[I];
            if(W.Trauma.Disabled()||!Edible(W,A))continue;
            const double Gap=Distance(W,A);
            const bool HasYoung=J==Dam&&W.Grip==Calf;
            if((Gap>=Closest&&!HasYoung)||!(Visible(A,W,Range)||Audible(A,W)||Gap<R.ContactM))continue;
            Closest=Gap;Threat[J]=I;
            if(HasYoung){Pressed[J]=true;break;}
            if(A.Local()){
                // Caution can turn a distant sighting into a preemptive escape.
                // No temperament overrides the minimum safe distance.
                const double Caution=FMath::Max(0.,-A.Soul.Bold/1000.);
                const double FlightRange=FMath::Lerp(Foraging.SmallDangerM,R.AlertM,Caution);
                Pressed[J]=Gap<FlightRange;
                continue;
            }
            Pressed[J]=Gap<R.ThreatM||((W.Act==EAct::Stalk||W.Act==EAct::Flank)&&Gap<R.AlertM);
        }
        if(Threat[J]>=0){
            if(A.Alarm<=0)Note(J,EIncident::Alarm,Threat[J]);
            if(Pressed[J])A.Panic=R.FlightHoldS;
            A.LastKnown=Life[Threat[J]].At;
            A.Alarm=R.SafeS;
        }else if(A.Alarm<=0&&!Smell.Cells.IsEmpty()){
            const auto Trail=Smell.Sense(A.At,J);
            if(Trail.Strength>0){A.LastKnown=Trail.At;A.Alarm=R.SafeS;}
        }
    }
    // A neighbour can pass an alarm, never a fresh position of an unseen wolf.
    auto Rally=[&](int J){
        auto& A=Life[J];
        V Centre{0,0},Separate{0,0};
        int N=0;
        for(int K=Dam;K<Count;K++)if(K!=J&&!Hunter(K)&&!Life[K].Local()&&Life[K].Act!=EAct::Dead){
            auto& B=Life[K];
            const double Gap=Distance(A,B);
            if(Gap>R.RallyM)continue;
            if(RelayAlarm(Pressed[K]?1.:0.,Gap,R.WarningM)>0&&Threat[K]>=0&&Threat[J]<0){
                A.Alarm=R.SafeS;A.LastKnown=B.LastKnown;
            }
            Centre+=B.At;++N;
            if(Gap<R.CrowdM)Separate+=(A.At-B.At).GetSafeNormal()*(R.CrowdM-Gap);
        }
        return (N?(Centre/N-A.At)*R.Drift:V::ZeroVector)+Separate;
    };
    auto Graze=[&](int J,int Patch){
        auto& A=Life[J];
        auto& F=Forage[Patch];
        Do(A,EAct::Graze,Patch);
        if(V::Distance(A.At,F.Point)>R.ReachFoodM){
            if(J!=Dam||!Alive||Distance(A,Young)<R.KeepUpM)Move(A,F.Point,R.Walk*(J==Dam?Health.Walk:1.));
        }else{
            A.Facing=(F.Point-A.At).GetSafeNormal();
            const double Bite=FMath::Min(F.Stock,R.BiteRate*Dt);
            F.Stock-=Bite;A.Food+=Bite*Web.Assimilation*F.Yield();
            if(J==Dam){Grazed+=Bite;Minerals+=F.Type->Tissue.Minerals()*Bite;}
            else HerdGrazed+=Bite;
            if(F.Stock<=0)++Meals;
        }
    };
    for(int J=Herd;J<Count;J++){
        auto& A=Life[J];
        if(Hunter(J)||A.Busy())continue;
        const V Group=A.Local()?V::ZeroVector:Rally(J);
        if(A.Alarm>0){
            // Only a visible, approaching threat warrants committing to a lane.
            // Holding contact still goes through windup, dodge and recovery.
            if(Pressed[J]&&Threat[J]>=0&&A.CanBrace()&&A.Wind>=ChargeLaw.Wind&&
               A.BiteDelay<=0&&A.Soul.Bold>=ChargeLaw.StandBold){
                const int Target=Threat[J];
                const auto& B=Life[Target];
                const V Line=(B.At-A.At).GetSafeNormal();
                const bool Pursuing=B.Quarry==J||B.Act==EAct::Stalk||B.Act==EAct::Flank;
                if(Pursuing&&Visible(A,B,Range)&&(A.Facing|Line)>=ChargeLaw.Heading){
                    Do(A,EAct::Charge,Target);
                    Move(A,B.At,RunSpeed(A,R.Dash));
                    const double Forward=A.Speed*(A.Facing|Line);
                    if(Forward>=ChargeLaw.MinMps&&(A.Facing|Line)>=ChargeLaw.Heading){
                        A.RunUp+=Dt*Forward;
                        if(Distance(A,B)<=ChargeRule.Reach)BeginContact(J,Target,0.);
                        continue;
                    }
                    A.RunUp=0;
                    if(A.Speed>0)continue;
                }
            }
            // Once flight starts it survives a brief break in line of sight.
            const bool Flee=A.Panic>0||(!A.Local()&&Threat[J]<0);
            Do(A,Flee?EAct::Run:EAct::Watch,Threat[J]);
            if(Flee)Move(A,A.At+(A.At-A.LastKnown).GetSafeNormal()*R.RetreatM+Group,
                RunSpeed(A,A.Local()?Foraging.SmallDashMps:R.Flight));
            else A.Facing=(A.LastKnown-A.At).GetSafeNormal();
            continue;
        }
        const int Plant=Browse(A);
        if(Plant>=0&&A.Food<(A.Act==EAct::Graze?R.Full:R.Hungry))Graze(J,Plant);
        else if(Sleep(A))Do(A,EAct::Rest);
        else{
            Do(A,EAct::March);
            if(A.Local())Move(A,A.Home+V(Foraging.SmallTurnM,0).GetRotated(A.Elapsed*R.ScanRate+A.Slot),Web.HareSpeedMps);
            else Move(A,A.At+V(R.TurnBackM,0)+Group,R.March);
        }
    }
    const V Crowd=Mother.Busy()?V::ZeroVector:Rally(Dam);
    if(Alive&&!Young.Busy()&&!Mother.Busy()&&Distance(Young,Mother)<R.WarningM){
        if(Threat[Dam]<0&&Threat[Calf]>=0){Mother.LastKnown=Young.LastKnown;Mother.Alarm=R.SafeS;}
        if(Threat[Calf]<0&&Threat[Dam]>=0){Young.LastKnown=Mother.LastKnown;Young.Alarm=R.SafeS;}
    }
    const int DangerId=Threat[Dam]>=0?Threat[Dam]:Threat[Calf];
    const bool Close=Mother.Panic>0||(Alive&&Young.Panic>0&&Distance(Young,Mother)<R.WarningM);
    if(!Mother.Busy()&&(Mother.Alarm>0||Close)){
        Vigil+=Dt;
        const V Line=(Mother.LastKnown-Young.At).GetSafeNormal();
        const int Friends=Nearby(Dam,R.GroupM);
        const int Guard=Mother.Soul.Score(R.StandWorth+FMath::Min(2,Friends)*R.CompanyBonus-
            int(R.InjuryCost*(1.-Health.Stamina*Mother.Body.Stamina))-int(R.PackRisk*Mother.Debt),1000,0,1000);
        // A pursuit leaves the herd behind. Care and courage can outweigh that risk.
        const bool Taken=Young.Grip>=0&&Threat[Dam]==Young.Grip;
        const int Leave=Mother.Soul.Score(R.FleeWorth+(Chasing?R.PackRisk:0)+
            (Taken?R.DefenceBonus:0),-1000,0,-1000);
        const int Commitment=Mother.Act==EAct::Shield?Margin:Mother.Act==EAct::Run?-Margin:0;
        const bool Stand=Alive&&Health.Stamina>0&&Guard+Commitment>=Leave;
        if(Stand&&Taken&&
            Mother.Body.Walk*Mother.Trauma.Pace()*Health.Walk>=GripLaw.RescueWalk){
            const auto& Carrier=Life[Young.Grip];
            Do(Mother,EAct::Rescue,Young.Grip);
            Move(Mother,Carrier.At,RunSpeed(Mother,R.Dash)*Health.Walk);
            if(Distance(Mother,Carrier)<=KickRule.Reach)BeginContact(Dam,Young.Grip,0.);
        }else if(Close&&Stand&&Young.Grip<0){
            if(Mother.Act!=EAct::Shield)++Stands;
            Do(Mother,EAct::Shield,DangerId);
            Move(Mother,Young.At+Line*R.ReachM,RunSpeed(Mother,R.Dash)*Health.Walk);
            Mother.Facing=Line;Guarded+=Dt;
        }else if(Close||Threat[Dam]<0){
            if(Close&&Mother.Act!=EAct::Run)++Withdrawals;
            Do(Mother,Close?EAct::Run:EAct::Regroup,DangerId);
            Move(Mother,Mother.At+(Mother.At-Mother.LastKnown).GetSafeNormal()*R.RetreatM+Crowd,
                (Close?RunSpeed(Mother,R.Flight):R.Walk)*Health.Walk);
        }else{
            Do(Mother,EAct::Watch,DangerId);
            Mother.Facing=(Mother.LastKnown-Mother.At).GetSafeNormal();
        }
    }else if(!Mother.Busy()){
        const int Patch=Browse(Mother);
        const bool Milk=Alive&&Young.Food<(Young.Act==EAct::Nurse?R.Full:R.Hungry)&&
            Mother.Food>R.Hungry&&(Mother.Act!=EAct::Graze||Mother.Food>=R.Full||Patch<0);
        if(Milk)Do(Mother,EAct::Watch,Calf);
        else if(Patch>=0&&Mother.Food<(Mother.Act==EAct::Graze?R.Full:R.Hungry))Graze(Dam,Patch);
        else Do(Mother,Sleep(Mother)?EAct::Rest:EAct::Watch,Calf);
    }
    if(Alive&&!Young.Busy()){
        const bool SafeMother=Mother.Act!=EAct::Dead&&!Mother.Trauma.Disabled();
        if(Young.Act==EAct::Rise&&Young.Elapsed+Dt*.5<R.FirstSteps)Do(Young,EAct::Rise);
        else if(Young.Panic>0||(Close&&Young.Alarm>0)){
            const int Cover=Young.Soul.Score(R.CoverWorth+(Mother.Act==EAct::Shield||Young.Protector==Dam?R.DefenceBonus:0),-1000,1000,0);
            const int Bolt=Young.Soul.Score(R.FlightWorth,1000,-1000,0);
            const int Commitment=Young.Act==EAct::Hide?Margin:Young.Act==EAct::Run?-Margin:0;
            const bool Hide=SafeMother&&Cover+Commitment>=Bolt;
            const V Away=(Young.At-Young.LastKnown).GetSafeNormal();
            if(Young.Act!=(Hide?EAct::Hide:EAct::Run)){if(Hide)++Hides;else ++Bolts;}
            Do(Young,Hide?EAct::Hide:EAct::Run,Hide?Dam:Threat[Calf]);
            Move(Young,Hide?Mother.At+Away*R.CoverM:Young.At+Away*R.RetreatM,RunSpeed(Young,R.CalfPace)*Learned);
        }else if(SafeMother&&Distance(Mother,Young)>R.ReachM){
            Do(Young,EAct::Follow,Dam);Move(Young,Mother.At,(Young.Alarm>0?R.CalfPace:R.Walk)*Learned);
        }else if(Young.Alarm>0)Do(Young,EAct::Watch,Dam);
        else if(!Mother.Busy()&&Mother.Act==EAct::Watch&&Mother.Target==Calf&&Mother.Alarm<=0&&Mother.Food>R.Hungry&&
                Young.Food<(Young.Act==EAct::Nurse?R.Full:R.Hungry)){
            Do(Young,EAct::Nurse,Dam);Young.Facing=(Mother.At-Young.At).GetSafeNormal();
            const double Amount=FMath::Min(Mother.Food,R.MilkRate*Dt);
            Mother.Food-=Amount;Young.Food+=Amount*R.MilkYield;Nursed+=Amount;
        }else Do(Young,Sleep(Young)?EAct::Rest:EAct::Watch,Dam);
    }
    // A defender can commit to one nearby hunter while its partner keeps moving.
    for(int I=Pack;I<Count;I++){
        if(!Hunter(I))continue;
        auto& W=Life[I];
        if(W.Busy()||(W.Act!=EAct::Stalk&&W.Act!=EAct::Flank)||W.Quarry<0)continue;
        auto& Prey=Life[W.Quarry];
        if(Prey.Act==EAct::Dead)continue;
        const auto& Mate=Life[Partner(I)];
        const bool Supported=PackMember(I)&&Mate.Quarry==W.Quarry&&Distance(Mate,Prey)<R.SupportM&&
            !Mate.Trauma.Disabled()&&(Mate.Opponent==W.Quarry||Mate.Act==EAct::Stalk||Mate.Act==EAct::Flank);
        const double Nerve=W.Jaw*(1.+(Supported?R.Backup:0.)+W.Soul.Bold/1000.*R.Drift);
        const double Gap=Distance(W,Prey);
        if(W.Quarry==Calf&&Mother.Act==EAct::Shield&&Threat[Dam]==I&&Health.Stamina>0&&
            Distance(Mother,W)<=KickRule.Reach&&Distance(Mother,Young)<R.GuardM)
            BeginContact(Dam,I,0.);
        else if(Prey.Scale>=Foraging.DefendScale&&Gap<=KickRule.Reach&&Threat[W.Quarry]==I&&
            (W.Quarry!=Dam||Health.Stamina>0)&&Prey.Act!=EAct::Run)
            BeginContact(W.Quarry,I,0.);
        if(Gap>R.GuardM)continue;
        if(!Prey.Local()&&Nearby(W.Quarry,R.GroupM)*R.AdultPower>Nerve){
            BreakAway(W,EBreak::Crowd,Prey.At);++Repels;continue;
        }
        if(Gap<=BiteRule.Reach&&(FacingNow(I)|(Prey.At-W.At))>=0&&Visible(W,Prey,Range))
            BeginContact(I,W.Quarry,FMath::Max(0.,W.Speed-Prey.Speed));
    }
    if(Young.Act==EAct::Rest)Slept+=Dt;
    if(Young.Act==EAct::Rise||Young.Speed>0)Learned=FMath::Min(1.,Learned+Dt*R.LearnRate);
    for(int I=0;I<Count;I++){
        auto& A=Life[I];
        if(!Hunter(I)&&A.Grip>=0){
            const auto& W=Life[A.Grip];
            const V Forward=FacingNow(A.Grip);
            A.At=W.At+Forward*GripLaw.MuzzleM;
            A.Facing=V(-Forward.Y,Forward.X);
            A.Head=A.Down=0;
            continue;
        }
        if(A.Act!=EAct::Creep)A.Conceal=0;
        A.Facing=FacingNow(I);
        const bool Low=(A.Act==EAct::Graze&&A.Speed==0&&V::Distance(A.At,Forage[A.Target].Point)<=R.ReachFoodM)||A.Act==EAct::Feed;
        A.Head=FMath::FInterpConstantTo(A.Head,A.Act==EAct::Charge?ChargeLaw.HeadDip:A.Act==EAct::Nurse?R.MilkDip:Low?1.:0.,Dt,R.HeadRate);
        A.Down=FMath::FInterpConstantTo(A.Down,A.Act==EAct::Rest||A.Act==EAct::Dead||A.Trauma.State()==EAwareness::Unconscious?1.:0.,Dt,1./R.FirstSteps);
    }
}
void FDayWatch::Ward()
{
    // Editing the past replaces future interventions. At most one per fixed step.
    Wards.RemoveAll([this](int At){return At>=Tick;});
    Wards.Add(Tick);
}
FTraveller FDayWatch::Pose(const AGenesis& P,int Id) const
{
    const auto& A=Now.Life[Id];
    const FVector Across=Up^Along;
    const auto D=(Up+(Along*A.At.X+Across*A.At.Y)/P.Radius()).GetSafeNormal();
    const auto Facing=FVector::VectorPlaneProject(Along*A.Facing.X+Across*A.Facing.Y,D).GetSafeNormal();
    const bool Held=A.Act==EAct::Held;
    const FVector Ground=Held?Pose(P,A.Grip).Position:D*(P.Radius()+P.Sample(D).Height);
    return {D*(Ground.Size()+(Held?GripLaw.LiftM:0.)),Facing,A.Scale,A.Stride,Id,Now.Hunter(Id),A.Thrift};
}
}

bool AGenesis::BeginFirstDay()
{
    using namespace Biosphere;
    if(DayWatch||ActiveWorld<0||!Migration||!Migration->Tracks.IsValidIndex(Follow)||
        Migration->Tracks[Follow].Members<2||PatientSlot>=0)return false;
    const auto H=Migration->Locate(*this,Follow);
    const auto& R=NurseryLaw;
    const auto& Planet=SolarWorlds[ActiveWorld];
    const auto& Residents=Migration->Tracks[Follow].Life;
    int YoungSlot=0,MotherSlot=1;
    if(Residents.Active()){
        // Only open an encounter around an actual living family.
        YoungSlot=INDEX_NONE;
        for(int I=0;I<Residents.Elk.Num();I++){
            const auto& Child=Residents.Elk[I];
            if(!Child.Alive()||Residents.Step-Child.Born>=Pasture.AdultSteps)continue;
            MotherSlot=Residents.Elk.IndexOfByPredicate([&](const FResident& A){
                return A.Alive()&&A.Id==Child.Parent;
            });
            if(MotherSlot!=INDEX_NONE){YoungSlot=I;break;}
        }
        if(YoungSlot==INDEX_NONE)return false;
    }
    if(ParkedWatch&&ParkedSeed==Seed&&ParkedWorld==ActiveWorld&&ParkedWatch->Key==Migration->Tracks[Follow].Key){
        DayWatch=MoveTemp(ParkedWatch);Plot=MoveTemp(ParkedPlot);
        DayWatch->Original=SystemDays;DayWatch->Paused=true;
        AnnualView=Descending=PackView=false;
        if(Plot)Plot->Dirty=true;
        SeekFirstDay(DayWatch->Seconds);return true;
    }
    DayWatch=MakeShared<FDayWatch>();
    auto& D=*DayWatch;
    D.Original=D.Dawn=SystemDays;
    D.Period=FMath::Abs(Planet.SpinHours)/24.;
    D.Up=H.D;D.Along=H.Forward;
    double Best=-DBL_MAX;
    for(int I=0;!Residents.Active()&&I<R.SolarSamples;I++){
        const double At=SystemDays+D.Period*I/R.SolarSamples;
        const auto Sun=Aurum::Evaluate(Planet,StarMassSolar,At,Tilts[ActiveWorld]).LocalSun;
        const auto Later=Aurum::Evaluate(Planet,StarMassSolar,At+D.Period/R.SolarSamples,Tilts[ActiveWorld]).LocalSun;
        const double Score=-FMath::Abs((Sun|D.Up)-R.Sunrise)+((Later-Sun)|D.Up);
        if(Score>Best){Best=Score;D.Dawn=At;}
    }
    D.Now.Start();
    D.Now.Life[0].Slot=YoungSlot;D.Now.Life[1].Slot=MotherSlot;
    AnnualView=Descending=PackView=false;
    SeekFirstDay(0);
    D.Now.Survey(*this,D.Up,D.Along);
    const auto& Route=Migration->Tracks[Follow];
    D.Key=Route.Key;
    int WolfSlot=0;
    for(int I=FFirstDay::Pack;I<FFirstDay::Herd;I++){
        auto& W=D.Now.Life[I];
        while(Residents.Active()&&WolfSlot<Residents.Wolves.Num()&&!Residents.Wolves[WolfSlot].Alive())++WolfSlot;
        W.Slot=Route.Members+WolfSlot++;
        if(!Route.Present(W.Slot)){W.Slot=INDEX_NONE;W.Act=EAct::Dead;W.Trauma.Blood=0;}
    }
    if(Residents.Active()){
        double Available=Residents.Grass;
        for(auto& F:D.Now.Forage){F.Stock=FMath::Min(double(F.Stock)*Residents.Cover(),Available);Available-=F.Stock;}
    }
    const FVector Across=D.Up^D.Along;
    for(int Slot=0;Slot<Route.Members&&D.Now.Count<FFirstDay::HerdLimit;Slot++){
        if(Slot==YoungSlot||Slot==MotherSlot||!Route.Present(Slot))continue;
        const auto M=Route.Member(*this,H,Slot);
        const FVector2D Point(M.Position|D.Along,M.Position|Across);
        if(Point.Size()>R.RoamM||Point.Size()<R.CrowdM||D.Now.Cell(Point).Depth>R.WadeM)continue;
        auto& A=D.Now.Life[D.Now.Count++];
        A=D.Now.Life[FFirstDay::Dam];A.At=Point;A.Slot=Slot;
        A.Scale=M.Scale;A.Crown=RangeRules.AdultCrown(Slot,M.Scale);A.Thrift=M.Thrift;A.Stride=M.Stride;
        A.Body=Route.Health(Slot,D.Dawn,Poses[ActiveWorld].YearDays);
        A.Food=FMath::Lerp(R.Hungry-R.Drift,R.DamFood,double(M.Thrift));
    }
    if(Plot){
        D.AnimalIndex.Init(-1,Plot->Now.Animals.Num());
        for(int I=0;I<Plot->Now.Animals.Num();I++){
            const auto& A=Plot->Now.Animals[I];
            if(A.Mode!=Biosphere::ELocomotion::Land)continue;
            const FVector2D Point(A.Position|D.Along,A.Position|Across);
            if(A.Energy<=0)continue;
            D.AnimalIndex[I]=D.Now.Count;
            D.Now.Include(A,I,Point,{A.Heading|D.Along,A.Heading|Across});
        }
        Plot->Dirty=true;
    }
    if(Residents.Active())for(int I=0;I<D.Now.Count;I++){
        auto& A=D.Now.Life[I];
        if(A.Local()||A.Slot<0)continue;
        const auto& Animal=D.Now.Hunter(I)?Residents.Wolves[A.Slot-Route.Members]:Residents.Elk[A.Slot];
        A.Trauma.Blood=1.-Animal.Damage;
        if(!D.Now.Hunter(I))A.Body=Route.Health(A.Slot,D.Dawn,Poses[ActiveWorld].YearDays);
        if(Animal.Lean)A.Food=FMath::Min(A.Food,R.Hungry/Animal.Lean);
    }
    D.Now.Souls(D.Key);
    D.Initial=D.Now;
    D.Surveyed=true;
    if(Plot){
        D.PlantIndex.Init(-1,Plot->Plants.Num());
        for(int J=0;J<D.Now.Forage.Num();J++)D.PlantIndex[D.Now.Forage[J].Index]=J;
    }
    SeekFirstDay(0);
    return true;
}
void AGenesis::SeekFirstDay(double Seconds)
{
    using namespace Biosphere;
    if(!DayWatch)return;
    auto& D=*DayWatch;
    const auto& R=NurseryLaw;
    D.Seconds=FMath::Clamp(Seconds,0.,D.Days*R.Duration);
    const int Goal=FMath::FloorToInt(D.Seconds/R.Step+1.e-7);
    const double OldGrazing=D.Now.Grazed+D.Now.HerdGrazed;
    if(Goal<D.Tick){D.Tick=0;D.Now=D.Initial;}
    const auto& SkyState=States[ActiveWorld];
    D.Now.Raining=SkyState.Storm>.25&&(D.Up-SkyState.Front).Size()*Radius()<FrontRadiusKm*1000.;
    while(D.Tick<Goal){
        if(D.Wards.Contains(D.Tick))for(int I=FFirstDay::Pack;I<D.Now.Count;I++){
            if(!D.Now.Hunter(I))continue;
            D.Now.Life[I].Alarm=R.Memory+R.Step;
            D.Now.Life[I].Reason=EBreak::Ward;
        }
        const double At=D.Dawn+D.Period*(++D.Tick)*R.Step/R.Duration;
        const auto Sun=Aurum::Evaluate(SolarWorlds[ActiveWorld],StarMassSolar,At,Tilts[ActiveWorld]).LocalSun;
        FHabitatSteps::Encounter(MakeArrayView(&D.Now,1),Sun|D.Up,Migration->Tracks[Follow].Health(D.Now.Life[FFirstDay::Dam].Slot,At,Poses[ActiveWorld].YearDays));
    }
    if(Plot&&D.Now.Grazed+D.Now.HerdGrazed!=OldGrazing)Plot->Dirty=true;
    SetDay(D.Dawn+D.Period*D.Seconds/R.Duration);
    const auto Side=D.Up^D.Along;
    const auto Centre=D.Now.Life[0].At;
    // Keep the calf in frame when its mother breaks away. Leave room for the chase.
    const auto Family=Centre+(D.Now.Life[1].At-Centre).GetClampedToMaxSize(R.RallyM)*.5;
    const auto PackCentre=(D.Now.Life[FFirstDay::Pack].At+D.Now.Life[FFirstDay::Pack+1].At)*.5;
    const auto Between=D.TrackHunt?D.Now.Life[D.FocusId()].At:Family+(PackCentre-Family).GetClampedToMaxSize(R.AlertM)*R.Drift;
    D.CameraAngleDeg=R.CameraArcDeg*FMath::SmoothStep(R.PanBegin,R.PanEnd,D.Seconds/R.Duration);
    const auto Ahead=Side.RotateAngleAxis(D.CameraAngleDeg,D.Up);
    // Keep the tracked animal left of the journal through the camera orbit.
    const auto Offset=D.TrackHunt?(D.Journal?(D.Up^Ahead)*R.WatchOffsetM:FVector::ZeroVector):D.Along*R.WatchOffsetM*.5;
    const auto Target=(D.Up+(D.Along*Between.X+Side*Between.Y+Offset)/Radius()).GetSafeNormal();
    const double Distance=R.CameraM*(D.Surveyed&&!D.TrackHunt?R.ChaseView:1.);
    Axis=(Target-Ahead*Distance/Radius()).GetSafeNormal();
    const auto N=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
    Heading=FMath::RadiansToDegrees(FMath::Atan2(Ahead|(Axis^N),Ahead|N));
    Altitude=Requested=FMath::Max(FloorMetres,R.ElevationM*(D.Surveyed&&!D.TrackHunt?R.ChaseLift:1.));
    const double Lift=Sample(Axis,false).Height-Sample(Target,false).Height;
    PitchOffset=FMath::RadiansToDegrees(FMath::Atan2(Distance,FMath::Max(1.,Altitude+Lift-R.FocusM)))-BasePitch();
    if(D.Seconds>=D.Days*R.Duration)D.Paused=true;
    // Adapt the observation camera only. The simulation keeps the measured sun.
    if(Camera)Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias=
        2.2f*(1.f-FMath::SmoothStep(-.3f,.01f,float(Light|D.Up)));
    Refresh();
}
namespace Biosphere
{
static const TCHAR* Awareness(EAwareness State)
{
    switch(State){
    case EAwareness::Staggered:return TEXT("Staggered");
    case EAwareness::Dazed:return TEXT("Dazed");
    case EAwareness::Stunned:return TEXT("Stunned");
    case EAwareness::Unconscious:return TEXT("Unconscious");
    case EAwareness::Dead:return TEXT("Dead");
    default:return TEXT("Clear");
    }
}
static FString Identity(const FFirstDay& Day,int Id)
{
    if(Id<0)return TEXT("danger");
    if(Id==FFirstDay::Calf)return TEXT("Calf");
    if(Id==FFirstDay::Dam)return TEXT("Mother");
    if(Day.Life[Id].Local())return FString::Printf(TEXT("%s %d"),Day.Hunter(Id)?TEXT("Fox"):TEXT("Hare"),Day.Life[Id].Slot);
    return Day.Hunter(Id)?FString::Printf(TEXT("Wolf %d"),Id-1):FString::Printf(TEXT("Elk %d"),Day.Life[Id].Slot);
}
static FString Describe(const FFirstDay& Day,const FIncident& E)
{
    const FString Peer=Identity(Day,E.Other);
    switch(E.Kind){
    case EIncident::Charged:return TEXT("Charged into ")+Peer;
    case EIncident::Stalked:return TEXT("Stalking ")+Peer;
    case EIncident::Grabbed:return TEXT("Picked up ")+Peer;
    case EIncident::Carried:return TEXT("Carried away by ")+Peer;
    case EIncident::Rescue:return TEXT("Chasing ")+Peer+TEXT(" for calf");
    case EIncident::Freed:return TEXT("Released by ")+Peer;
    case EIncident::Dropped:return TEXT("Forced to drop ")+Peer;
    case EIncident::Slipped:return TEXT("Lost grip on ")+Peer;
    case EIncident::SetDown:return TEXT("Set down ")+Peer+TEXT(" at den");
    case EIncident::Alarm:return TEXT("Detected ")+Peer;
    case EIncident::Nursed:return TEXT("Nursing with ")+Peer;
    case EIncident::Grazed:return TEXT("Seeking forage");
    case EIncident::Hid:return TEXT("Seeking cover behind ")+Peer;
    case EIncident::Protected:return TEXT("Protected by ")+Peer;
    case EIncident::Shielded:return TEXT("Intercepting ")+Peer;
    case EIncident::Fled:return TEXT("Fleeing from ")+Peer;
    case EIncident::Fed:return TEXT("Feeding on ")+Peer;
    case EIncident::Critical:return TEXT("Critical hit on ")+Peer;
    case EIncident::Dodged:return TEXT("Dodged ")+Peer;
    case EIncident::Miss:return TEXT("Missed ")+Peer;
    case EIncident::Blocked:return TEXT("Glancing contact with ")+Peer;
    case EIncident::Hit:
    case EIncident::Struck:
        return FString::Printf(TEXT("%s %s %s   /   %s"),TraumaRules[int(E.Type)].Wound,
            E.Kind==EIncident::Hit?TEXT("to"):TEXT("from"),*Peer,Organs[E.Part].Name);
    case EIncident::Status:return Awareness(E.State);
    default:return TEXT("Regained focus");
    }
}
static void DrawJournal(const Illumination::FSheet& UI,const FDayWatch& D)
{
    using namespace Illumination;
    const auto& Day=D.Now;
    const int Id=D.Subject();
    const auto& A=Day.Life[Id];
    const auto& Injury=A.Trauma;
    const bool Predator=Day.Hunter(Id);
    const float Width=386,X=UI.W-Theme.Margin-Width,Y=Theme.Margin+81,L=X+19,Right=X+Width-19;
    const auto Status=Injury.State();
    const bool Hurt=Injury.Bleed>0||Status!=EAwareness::Clear;
    UI.Card(X,Y,Width,480,Hurt?Rose:Aqua);
    UI.Text(D.Inspect<0&&!D.TrackHunt?TEXT("FIELD JOURNAL   /   Auto"):TEXT("FIELD JOURNAL   /   Pinned"),L,Y+22,16,Slate);
    UI.Text(TEXT("Tab   Next"),Right,Y+22,16,Gold,1);
    UI.Text(Identity(Day,Id),L,Y+53,26,Ivory);
    const TCHAR* State=Status>=EAwareness::Staggered?Awareness(Status):
        A.Grip>=0?(Predator?TEXT("Carrying"):TEXT("Held")):Status!=EAwareness::Clear?Awareness(Status):
        A.Act==EAct::Charge||A.Opponent>=0?A.Attack().Verb:A.BiteDelay>0?TEXT("Recovering"):A.Alarm>0&&!Predator?TEXT("Alert"):
        A.Act==EAct::Rest?TEXT("Asleep"):TEXT("Awake");
    UI.Text(State,Right,Y+53,21,Hurt?Rose:Aqua,1);
    auto Metric=[&](float X0,float V0,const TCHAR* Name,double Value,FLinearColor Color){
        UI.Text(FString::Printf(TEXT("%s    %.0f%%"),Name,100.*Value),X0,V0,17,Ivory);
        UI.Bar(X0,V0+15,159,Value,Color);
    };
    Metric(L,Y+88,TEXT("Blood"),Injury.Blood,Rose);
    Metric(L+185,Y+88,TEXT("Pain"),Injury.Pain,Gold);
    Metric(L,Y+127,TEXT("Mobility"),A.Body.Walk*Injury.Pace(),Aqua);
    Metric(L+185,Y+127,TEXT("Wind"),A.Wind,Slate);
    int Worst=-1;
    for(int J=0;J<UE_ARRAY_COUNT(Organs);J++)
        if(A.Body.Parts[J].Capacity()<(Worst<0?1.f:A.Body.Parts[Worst].Capacity()))Worst=J;
    const FString Part=Worst<0?TEXT("No injuries"):FString::Printf(TEXT("%s    %.0f%% function"),
        Organs[Worst].Name,100.*A.Body.Parts[Worst].Capacity());
    UI.Text(Part,L,Y+169,17,Ivory,0,231);
    if(Injury.Bleed>0&&A.Act!=EAct::Dead)
        UI.Text(FString::Printf(TEXT("-%.1f%% / s"),100*Injury.Bleed),Right,Y+169,17,Rose,1);
    const TCHAR* Link=A.Local()?(Predator?TEXT("Solo hunter"):A.Soul.Bold<0?TEXT("Cautious forager"):TEXT("Bold forager")):Id==0?(A.Protector>=0?TEXT("Trusts mother"):TEXT("Mother's calf")):Id==1?TEXT("Calf's mother"):Predator?
        (Id==2?TEXT("Wolf 2's packmate"):TEXT("Wolf 1's packmate")):TEXT("Herd member");
    UI.Text(Link,L,Y+195,16,Slate);
    UI.Text(FString::Printf(TEXT("%s   %.0f%%"),Predator?TEXT("Hunt practice"):Id==0?TEXT("First steps"):TEXT("Defence"),
        100.*(Id==0?Day.Learned:A.Practice)),Right,Y+195,16,Aqua,1);
    FString Memory=TEXT("No recent contact");
    if(A.Act==EAct::Dead)Memory=TEXT("Last record");
    else if(A.Grip>=0)Memory=FString::Printf(TEXT("%s %s    /    %.1f s"),Predator?TEXT("Carrying"):TEXT("Held by"),*Identity(Day,A.Grip),A.Elapsed);
    else if(Status==EAwareness::Staggered)Memory=FString::Printf(TEXT("Finding footing    /    %.1f s"),Injury.Stagger);
    else if(A.Act==EAct::Creep)Memory=FString::Printf(TEXT("Stealth %.0f%%    /    Cover %.0f%%    /    Skill %.0f%%"),A.Conceal*100.,A.Brush*100.,A.Focus.Skill(EEffort::Stealth)*100.);
    else if(Predator&&A.Trace>0)Memory=FString::Printf(TEXT("%s   /   %s"),A.Seen?TEXT("Sight"):A.Heard?TEXT("Sound"):TEXT("Last contact"),*Identity(Day,A.Quarry));
    else if(!Predator&&A.Alarm>0)Memory=FString::Printf(TEXT("Danger remembered for %.1f s"),A.Alarm);
    UI.Text(Memory,L,Y+220,16,Slate);
    UI.Rect(L,Y+239,Width-38,1,Slate*.55f);
    UI.Text(TEXT("RECENT EVENTS"),L,Y+259,16,Gold);
    if(!A.History.Used)UI.Text(TEXT("No encounters recorded"),L,Y+291,17,Slate);
    for(int I=0;I<A.History.Used;I++){
        const auto& E=A.History.Recent(I);
        const float Line=Y+286+I*24;
        UI.Text(FString::Printf(TEXT("%.1fs"),E.Tick*NurseryLaw.Step),L,Line,15,Slate);
        UI.Text(Describe(Day,E),L+56,Line,17,E.Severity?Rose:Ivory,0,Width-94);
    }
}
}
void AGenesis::DrawFirstDay(AHearthHUD& Hud,int W,int H)
{
    if(CleanView&&!DayWatch->Journal&&Director)return;
    using namespace Biosphere;
    using namespace Illumination;
    const auto& D=*DayWatch;
    const auto& Day=D.Now;
    FSheet UI(Hud,*this,W,H);
    const float Margin=Theme.Margin;
    const double Turns=D.Seconds/NurseryLaw.Duration;
    const int RotationNo=FMath::Max(1,FMath::CeilToInt(Turns));
    const double Phase=Turns-(RotationNo-1);
    const auto Rotation=Camera->GetActorQuat();
    const double Focal=.5*UI.W/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
    for(int Id=0;Id<Day.Count;Id++){
        const bool Hunter=Day.Hunter(Id);
        const bool Selected=D.Journal&&D.Subject()==Id;
        if(!Selected&&Id>=FFirstDay::Herd&&Day.Life[2].Target!=Id&&Day.Life[3].Target!=Id)continue;
        const auto Animal=D.Pose(*this,Id);
        const auto View=Rotation.UnrotateVector(Animal.Position+Animal.Position.GetSafeNormal()*
            (Hunter?1.8:2.67)*Animal.Scale-EyeMetres);
        if(View.X<=0)continue;
        const double X=.5*UI.W+Focal*View.Y/View.X,Y=.5*UI.H-Focal*View.Z/View.X;
        const auto Color=Hunter?Rose:Id==FFirstDay::Dam?Aqua:Gold;
        if(Selected)UI.Arc(X,Y-7,15,0,360,Ivory,2);
        for(int Side:{-1,1}){
            UI.Line(X,Y,X+Side*6,Y-5,Ink,5);
            UI.Line(X,Y,X+Side*6,Y-5,Color,3);
        }
        if(Day.Life[Id].Local()){
            UI.Text(Identity(Day,Id),X,Y-19,15,Color,.5);
        }else if(Hunter||Id>=FFirstDay::Herd){
            UI.Text(FString::FromInt(Hunter?Id-1:Day.Life[Id].Slot),X,Y-16,16,Color,.5);
        }
    }
    UI.Card(Margin,Margin,UI.W-2*Margin,69,Gold);
    int Elk=0,Hares=0,Foxes=0;
    for(int Id=0;Id<Day.Count;Id++){
        if(Day.Life[Id].Act==EAct::Dead)continue;
        if(Day.Life[Id].Local()){if(Day.Hunter(Id))++Foxes;else ++Hares;}
        else if(!Day.Hunter(Id))++Elk;
    }
    UI.Text(FString::Printf(TEXT("Wild Horizons   /   %d elk   /   %d hares   /   %d foxes   /   Soul set %d"),Elk,Hares,Foxes,D.Variant+1),Margin+20,Margin+30,23,Ivory,0,UI.W*.65);
    UI.Text(FString::Printf(TEXT("%s    /    %.0f%% of rotation %d"),(Light|D.Up)>0?TEXT("Daylight"):TEXT("Night"),
        Phase*100.,RotationNo),UI.W-Margin-20,Margin+30,20,Gold,1);
    UI.Bar(Margin+18,Margin+54,UI.W-2*Margin-36,Phase,Gold);
    double MapRange=Day.RangeM;
    if(Expanded)for(int I=0;I<Day.Count;I++)MapRange=FMath::Max(MapRange,Day.Life[I].At.Size()+NurseryLaw.CellM);
    if(!CelestialNotice.IsEmpty())UI.Text(CelestialNotice,UI.W*.5,Margin+98,18,Rose,.5);
    if(D.Journal)DrawJournal(UI,D);
    else if(Expanded&&D.Surveyed){
        const auto& R=NurseryLaw;
        const float X=UI.W-Margin-270,Y0=Margin+81;
        UI.Card(X,Y0,270,310,Aqua);
        UI.Text(TEXT("Field of view"),X+16,Y0+22,19,Ivory);
        UI.Text(FString::Printf(TEXT("%.0f m"),2*MapRange),X+253,Y0+22,16,Slate,1);
        const auto Project=[&](FVector2D HereM){
            const double Scale=100./MapRange;
            HereM=HereM.GetRotated(-D.CameraAngleDeg);
            return FVector2D(X+135-Scale*HereM.X,Y0+142-Scale*HereM.Y);
        };
        const FVector2D Centre=Project({0,0});
        UI.Arc(Centre.X,Centre.Y,101,0,360,Slate*.5f,1);
        for(const auto& Rock:Day.Blocks){
            const auto P=Project(Rock.Point);
            UI.Arc(P.X,P.Y,FMath::Clamp(Rock.Radius*100/MapRange,1.,8.),0,360,Slate*.65f,2);
        }
        for(const auto& F:Day.Forage)if(F.Stock>0){
            const auto P=Project(F.Point);
            UI.Rect(P.X-2,P.Y-2,4,4,FLinearColor(.35f,.93f,.23f));
        }
        for(int I=0;I<Day.Count;I++){
            const auto& Animal=Day.Life[I];
            const auto Dot=Project(Animal.At);
            const auto Hue=Day.Hunter(I)?Rose:I==FFirstDay::Dam?Aqua:Gold;
            if(I>=FFirstDay::Herd){
                UI.Arc(Dot.X,Dot.Y,2,0,360,Animal.Act==EAct::Dead?Rose:Ivory,2);
                continue;
            }
            if(Animal.Act!=EAct::Rest&&Animal.Act!=EAct::Dead){
                const double Reach=(Light|D.Up)<R.Dark?R.NightM:R.WatchM;
                for(int Ray=0;Ray<=24;Ray++){
                    const auto Beam=Animal.Facing.GetRotated((Ray/24.-.5)*Animal.Arc);
                    auto SampleTarget=Day.Life[FFirstDay::Calf];
                    double Clear=0;
                    for(double M=.5;M<=Reach*(1.+Animal.Sight*FocusLaw.RangeGain);M+=.5){
                        SampleTarget.At=Animal.At+Beam*M;
                        if(SampleTarget.At.Size()>MapRange||!Day.Visible(Animal,SampleTarget,Reach))break;
                        Clear=M;
                    }
                    const auto End=Project(Animal.At+Beam*Clear);
                    UI.Line(Dot.X,Dot.Y,End.X,End.Y,FLinearColor(Hue.R,Hue.G,Hue.B,Ray==0||Ray==24?.67f:.18f),1.5);
                }
            }
            UI.Arc(Dot.X,Dot.Y,3,0,360,Hue,4);
        }
        const auto& Lead=Day.Life[FFirstDay::Pack];
        const TCHAR* Cue=Lead.Seen?TEXT("Sight"):Lead.Heard?TEXT("Sound"):Lead.Trace>0?TEXT("Last contact"):TEXT("Searching");
        UI.Text(FString::Printf(TEXT("Lead wolf    /    %s"),Cue),X+135,Y0+263,17,Rose,.5,241);
        UI.Text(FString::Printf(TEXT("%d bites    /    %.1f m travelled by calf"),Day.Bites,Day.Life[0].Travel),X+135,Y0+288,15,Slate,.5,243);
    }
    const float Span=(UI.W-3*Margin)*.5f,Y=UI.H-(CleanView?154:213);
    if(D.TrackHunt){
        const auto& A=Day.Life[D.FocusId()];
        UI.Card(Margin,Y,Span,129,Aqua);
        UI.Text(Identity(Day,D.FocusId()),Margin+18,Y+24,22,Ivory);
        UI.Text(FString::Printf(TEXT("Stealth   %.0f%%"),A.Conceal*100.),Margin+Span-18,Y+24,20,Aqua,1);
        UI.Bar(Margin+18,Y+49,Span-36,A.Conceal,Aqua);
        UI.Text(FString::Printf(TEXT("Food %.0f%%    /    Cover %.0f%%    /    %.1f m/s"),100*A.Food,
            A.Act==EAct::Creep?100*A.Brush:0.,A.Speed),Margin+18,Y+77,18,Slate);
        const auto Target=A.Quarry>=0?Identity(Day,A.Quarry):FString(TEXT("None"));
        const FString Info=A.Act==EAct::Run?TEXT("Fleeing danger"):Day.Hunter(D.FocusId())?TEXT("Quarry     /     ")+Target:
            A.Alarm>0?TEXT("Danger detected"):TEXT("No recent alarm");
        UI.Text(Info,Margin+18,Y+105,18,Gold);

        const auto& Battery=A.Focus;
        constexpr auto& Names=EffortNames;
        static_assert(UE_ARRAY_COUNT(Names)==FAnimalFocus::Channels+1);
        const float L=2*Margin+Span;
        UI.Card(L,Y,Span,129,Gold);
        const TCHAR* Use=A.Act==EAct::Dead?TEXT("Lost"):A.Act==EAct::Rest?TEXT("Sleeping"):
            A.Opponent>=0&&A.Strike>0?(A.Act==EAct::Seize?TEXT("Grip"):TEXT("Strike")):
            A.Food<=0?TEXT("Needs food"):Names[int(Battery.Active)];
        UI.Text(FString::Printf(TEXT("Focus   /   %s"),Use),L+18,Y+24,21,Ivory);
        int Best=0;
        for(int I=1;I<FAnimalFocus::Channels;I++)if(Battery.Practice[I]>Battery.Practice[Best])Best=I;
        if(Battery.Spent>0)UI.Text(FString::Printf(TEXT("Best   /   %s   %.0f%%"),Names[Best],100.*Battery.Skill(EEffort(Best))),
            L+Span-18,Y+24,18,Gold,1);
        auto Meter=[&](float Offset,const TCHAR* Name,float Value,float Max,FLinearColor Hue){
            UI.Text(Name,L+18,Y+Offset,17,Slate);
            UI.Bar(L+94,Y+Offset,Span-238,Value/Max,Hue);
            UI.Text(FString::Printf(TEXT("%.2f  /  %.2f"),Value,Max),L+Span-18,Y+Offset,17,Ivory,1);
        };
        Meter(65,TEXT("Ready"),Battery.Ready,Battery.MaxReady(),Aqua);
        Meter(102,TEXT("Core"),Battery.Core,Battery.MaxCore(),Gold);
    }else for(int I=0;I<2;I++){
        const auto& A=Day.Life[I];
        const auto Tint=I?Aqua:Gold;
        const float X=Margin+I*(Span+Margin);
        const TCHAR* Act=TEXT("Watching");
        const TCHAR* Intent=I?TEXT("Keeping the calf in sight"):TEXT("Staying close to mother");
        switch(A.Act){
        case EAct::Held: Act=TEXT("Carried");Intent=TEXT("Struggling to break free");break;
        case EAct::Rescue: Act=TEXT("Pursuing");Intent=TEXT("Trying to free my calf");break;
        case EAct::Charge: Act=TEXT("Charging");Intent=TEXT("Driving the threat back with my antlers");break;
        case EAct::Hide: Act=TEXT("Seeking cover");Intent=TEXT("Getting behind mother");break;
        case EAct::Regroup: Act=TEXT("Regrouping");Intent=TEXT("Moving away from the last warning");break;
        case EAct::Rise: Act=TEXT("Standing up");Intent=TEXT("Finding my balance");break;
        case EAct::Follow: Act=TEXT("Walking");Intent=TEXT("Catching up with mother");break;
        case EAct::Nurse: Act=TEXT("Nursing");Intent=TEXT("Taking milk from mother");break;
        case EAct::Graze: Act=A.Speed>0?TEXT("Walking to forage"):
            Day.Forage.IsValidIndex(A.Target)&&FVector2D::Distance(A.At,Day.Forage[A.Target].Point)>NurseryLaw.ReachFoodM?TEXT("Paused en route"):TEXT("Grazing");Intent=TEXT("Replenishing energy for milk");break;
        case EAct::Rest: Act=TEXT("Sleeping");Intent=TEXT("Recovering from fatigue");break;
        case EAct::Run: Act=I?TEXT("Withdrawing"):TEXT("Bolting");Intent=I?TEXT("Too much risk to stand my ground"):TEXT("Running clear of danger");break;
        case EAct::Shield: Act=TEXT("Intercepting");Intent=TEXT("Keeping the wolf away from my calf");break;
        case EAct::Dead: Act=TEXT("Lost");Intent=TEXT("Caught by a wolf");break;
        default:if(I&&!Day.Alive)Intent=TEXT("The calf is gone");
            else if(A.Alarm>0)Intent=TEXT("Listening for another approach");
            else if(I&&Day.Life[0].Act==EAct::Nurse)Intent=TEXT("Letting the calf nurse");
            break;
        }
        if(A.Trauma.Disabled()){
            Act=Awareness(A.Trauma.State());
            Intent=A.Act==EAct::Dead?TEXT("Died from blood loss"):TEXT("Unable to act");
        }else if(A.Trauma.State()==EAwareness::Staggered){
            Act=TEXT("Staggered");Intent=TEXT("Trying to regain my footing");
        }else if(A.Opponent>=0){
            Act=TEXT("Bracing");Intent=TEXT("Preparing a defensive kick");
        }else if(A.Trauma.State()==EAwareness::Dazed)Intent=TEXT("Dazed    /    Reduced sight and movement");
        UI.Card(X,Y,Span,129,Tint);
        const TCHAR* Nature=A.Soul.Bold>=0?TEXT("Bold"):TEXT("Cautious");
        const TCHAR* Bond=I?(A.Soul.Care>=0?TEXT("Protective"):TEXT("Self-preserving")):
            (A.Soul.Order>=0?TEXT("Stays close"):TEXT("Independent"));
        UI.Text(FString::Printf(TEXT("%s   /   %s  /  %s"),I?TEXT("MOTHER"):TEXT("CALF"),Nature,Bond),
            X+20,Y+25,17,Tint,0,Span*.56f);
        UI.Text(Act,X+Span-20,Y+25,23,Ivory,1);
        if(A.Act==EAct::Graze&&Day.Forage.IsValidIndex(A.Target)&&A.Trauma.State()==EAwareness::Clear){
            const auto& F=Day.Forage[A.Target];
            UI.Text(FString::Printf(TEXT("%s    /    %.2f food left"),F.Type->Name,F.Stock),X+20,Y+59,21,Ivory,0,Span-40);
        }else UI.Text(Intent,X+20,Y+59,21,Ivory,0,Span-40);
        UI.Text(TEXT("Energy"),X+20,Y+97,16,Slate);
        UI.Bar(X+91,Y+97,Span*.29,A.Food,Tint);
        UI.Text(TEXT("Fatigue"),X+Span*.53,Y+97,16,Slate);
        UI.Bar(X+Span*.53+76,Y+97,Span*.47-96,A.Debt,Rose);
    }
    UI.Card(Margin,Margin+81,315,103,Rose);
    UI.Text(FString::Printf(TEXT("PACK    /    %.1f s in pursuit"),Day.Pursuit),Margin+17,Margin+101,16,Rose);
    for(int I=FFirstDay::Pack;I<FFirstDay::Herd;I++){
        const auto& Wolf=Day.Life[I];
        FString State;
        if(Wolf.Trauma.State()>=EAwareness::Staggered)State=Awareness(Wolf.Trauma.State());
        else if(Wolf.Grip>=0)State=FString::Printf(TEXT("Carrying %s   /   %.1f s"),*Identity(Day,Wolf.Grip),Wolf.Elapsed);
        else if(Wolf.Act==EAct::Seize)State=FString::Printf(TEXT("Grabbing   /   %s"),*Identity(Day,Wolf.Opponent));
        else if(Wolf.Opponent>=0)State=FString::Printf(TEXT("Lunging   /   %s"),*Identity(Day,Wolf.Opponent));
        else if(Wolf.Act==EAct::Retreat){
            const TCHAR* Cause=Wolf.Reason==EBreak::Guard?TEXT("Intercepted"):
                Wolf.Reason==EBreak::Crowd?TEXT("Outnumbered"):Wolf.Reason==EBreak::Ward?TEXT("Warded"):TEXT("Wind spent");
            State=FString::Printf(TEXT("%s   /   %.1f s"),Cause,Wolf.Alarm);
        }else if(Wolf.Act==EAct::Feed)State=FString::Printf(TEXT("Feeding   /   +%.2f GP"),Wolf.GenePoints);
        else if(Wolf.Act==EAct::Follow)State=TEXT("Following the carrier");
        else if(Wolf.Act==EAct::Search)State=TEXT("Searching for prey");
        else if(Wolf.Act==EAct::Creep)
            State=FString::Printf(TEXT("Stalking %s   /   %.0f%%"),*Identity(Day,Wolf.Quarry),Wolf.Conceal*100.);
        else if(Wolf.Act==EAct::Stalk||Wolf.Act==EAct::Flank){
            const FString Prey=Identity(Day,Wolf.Quarry);
            State=FString::Printf(TEXT("%s   /   %s"),Wolf.Act==EAct::Flank?TEXT("Cutting off"):TEXT("Pursuing"),*Prey);
            if(Expanded&&!D.Journal){
                const auto Spot=Day.Life[Wolf.Quarry].At.GetRotated(-D.CameraAngleDeg)*(100./MapRange);
                UI.Arc(UI.W-Margin-135-Spot.X,Margin+223-Spot.Y,7,0,360,Rose,2);
            }
        }else if(Wolf.Act==EAct::Rest)State=TEXT("Sleeping");
        else if(Wolf.Act==EAct::Run)State=TEXT("Fleeing");
        else State=Wolf.Reason==EBreak::Full?TEXT("Waiting   /   fed"):TEXT("Watching");
        UI.Text(FString::Printf(TEXT("%d    %s"),1+I-FFirstDay::Pack,*State),Margin+17,Margin+132+29*(I-FFirstDay::Pack),18,Ivory,0,281);
    }
    if(!CleanView)UI.Dock({{TEXT("Space"),Turns>=D.Days?TEXT("Replay"):D.Paused?TEXT("Resume"):TEXT("Pause")},
        {TEXT("L"),TEXT("Lineage")},{TEXT("W"),TEXT("Ward")},{TEXT("V"),TEXT("Souls")},{TEXT("P"),D.TrackHunt?TEXT("Family"):TEXT("Hunt")},{TEXT("J"),TEXT("Journal")},{TEXT("Tab"),TEXT("Next")},{TEXT("F1"),TEXT("Senses")},{TEXT("Left"),TEXT("Earlier")},{Turns>=D.Days?TEXT("N"):TEXT("Right"),Turns>=D.Days?TEXT("Next day"):TEXT("Later")},{TEXT("Home"),TEXT("Birth")},{TEXT("Esc"),TEXT("Herd")}});
}
