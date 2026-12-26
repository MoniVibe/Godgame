#include "FirstDay.h"
#include "Stride.h"
#include "SightLine.h"
#include "Mouth.h"
#include "StrideWork.h"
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
    if(Count==Life.Num())Life.AddDefaulted();
    auto& A=Life[Count++];
    A=FSubject{};
    A.Gut.Plant=A.Gut.Meat=255; // neutral yield until a persistent resident supplies its gut
    A.PlotSlot=Index;A.Slot=Animal.Id;
    A.At=A.Home=Point;A.Facing=Forward.GetSafeNormal();
    A.Focus=Animal.Focus;A.Food=Animal.Energy;A.Stride=Animal.Stride;
    A.Scale=EncounterScale(Animal);
    A.Arc=Animal.Hunter?NurseryLaw.WolfArc:Foraging.SmallArc;
    A.EyeHeight=(Animal.Hunter?Foraging.FoxEyeM:Foraging.SmallEyeM)*A.Scale/SmallScale(Animal.Hunter);
    A.Hide=Foraging.SmallHide;A.Bone=Foraging.SmallBone;
    A.Jaw=Animal.Hunter?Foraging.FoxJaw:0.;
    A.Soul=Animal.Soul;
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
    if(!InSightArc(D,Ray|A.Facing,A.Arc))return false;
    auto Eye=[](const FSubject& Body){
        const double Crouch=Body.Act==EAct::Creep?SightLaw.CrouchShare:0.;
        return Body.EyeHeight*(1.-Crouch)*(1.-Body.Down*.5);
    };
    const double Start=Cell(A.At).Z+Eye(A),End=Cell(B.At).Z+Eye(B);
    if(!SightLaw.Clear(Start,End,D,[&](double T){return Cell(A.At+Ray*T).Z;},R.CellM))return false;
    const double Len2=FMath::Max(UE_SMALL_NUMBER,Ray.SizeSquared());
    auto Fraction=[&](V Point){return FMath::Clamp(((Point-A.At)|Ray)/Len2,0.,1.);};
    for(const auto& Rock:Blocks){
        const double T=Fraction(Rock.Point);
        if((Rock.Point-A.At-Ray*T).SizeSquared()>FMath::Square(Rock.Radius))continue;
        if(Cell(Rock.Point).Z+Rock.Radius*R.BlockHeight>FMath::Lerp(Start,End,T))return false;
    }
    if(D>(LiveRange?R.ContactM:R.CoverBreakM))for(const auto& Plant:Forage){
        if(Plant.Stock<=0)continue;
        const double T=Fraction(Plant.Point);
        if((Plant.Point-A.At-Ray*T).SizeSquared()>=FMath::Square(R.Shade))continue;
        if(Cell(Plant.Point).Z+Plant.Height>FMath::Lerp(Start,End,T))return false;
    }
    return true;
}
bool FFirstDay::Audible(const FSubject& A,const FSubject& B) const
{
    return !A.Trauma.Disabled()&&V::Distance(A.At,B.At)<HearingDistance(B.LastSpeed,B.Conceal,A.Hearing);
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
static bool ClearStep(const FFirstDay& Day,V From,FDayCell Here,V Next,FDayCell There)
{
    const auto& R=NurseryLaw;
    if(There.Depth>R.WadeM||FMath::Abs(There.Z-Here.Z)>R.GradeLimit*R.CellM)return false;
    const V Step=Next-From;
    const double Len2=FMath::Max(UE_SMALL_NUMBER,Step.SizeSquared());
    for(const auto& B:Day.Blocks){
        const V To=B.Point-From;
        const double T=FMath::Clamp((To|Step)/Len2,0.,1.);
        // Sweep the segment, allowing a body already inside to walk out.
        if(T>0&&(To-Step*T).SizeSquared()<FMath::Square(B.Radius+R.ClearanceM))return false;
    }
    return true;
}
// Compare short traversable runs only when the direct run is cut or costly.
// The existing stride still has to turn, and checks its actual endpoint below.
static V RouteHeading(const FFirstDay& Day,const FSubject& A,FDayCell Here,V Dir,double Distance)
{
    const auto& R=NurseryLaw;
    const double Horizon=FMath::Min(Distance,R.LookCells*R.CellM);
    V Best=Dir;
    double BestScore=-DBL_MAX;
    for(int K:{0,1,-1,2,-2,3,-3}){
        const V Heading=K?Dir.GetRotated(A.SteerSide*K*R.SlideAngle):Dir;
        V From=A.At;
        auto Ground=Here;
        double Run=0,Drag=0;
        for(int I=1;I<=R.LookCells&&Run<Horizon;I++){
            const double Length=FMath::Min(I*R.CellM,Horizon);
            const V Next=A.At+Heading*Length;
            const auto There=Day.Cell(Next);
            if(!ClearStep(Day,From,Ground,Next,There))break;
            Drag+=R.SlopeCost*FMath::Max(0.,There.Z-Ground.Z)/R.CellM+There.Depth/R.WadeM;
            Ground=There;From=Next;Run=Length;
        }
        if(!K&&Run==Horizon&&Drag<=R.RouteDrag)return Dir;
        if(Run<=0)continue;
        const double Cover=(A.Act==EAct::Run||A.Act==EAct::Creep)?Day.CoverAt(From):0.;
        const double Score=Run/R.CellM*(1.+(Heading|Dir))-Drag+
            R.RouteCover*Cover+R.RouteTurn*(Heading|A.Facing);
        if(Score>BestScore){Best=Heading;BestScore=Score;}
    }
    return Best;
}
void FFirstDay::Move(FSubject& A,V Goal,double Speed)
{
    const auto& R=NurseryLaw;
    const V Delta=Goal-A.At;
    const double D=Delta.Size();
    if(D<=UE_SMALL_NUMBER||Speed<=0)return;
    V Dir=Delta/D;
    const auto Here=Cell(A.At);
    const FStrideWork Workload(A,A.Act==EAct::Carry&&A.Grip>=0?&Life[A.Grip]:nullptr);
    const double Turn=Workload.Turn(A.LastSpeed,R.TurnRadiansPerS);
    const bool Sprint=A.Act==EAct::Charge||A.Act==EAct::Run||A.Act==EAct::Rescue||A.Act==EAct::Flank||A.Act==EAct::Stalk;
    if(Sprint||A.Act==EAct::Creep||A.Act==EAct::Search)
        Dir=RouteHeading(*this,A,Here,Dir,D);
    if(Sprint&&Speed>R.Walk&&A.Wind>=FocusLaw.LowWind)
        Speed*=1.+FocusLaw.SpeedGain*A.Focus.Spend(EEffort::Stride,R.Step*FocusLaw.TravelPerS,StrideFuel(A.Food,A.Gut));
    const double Pace=Speed*A.Trauma.Pace()*(1.-A.Debt*R.FatigueDrag)*A.Body.Walk;
    for(int K:{0,1,-1,2,-2,3,-3}){
        const V Try=Dir.GetRotated(A.SteerSide*K*R.SlideAngle);
        const auto Ahead=Cell(A.At+Try*R.CellM);
        const double Cost=1.+R.SlopeCost*FMath::Max(0.,Ahead.Z-Here.Z)/R.CellM+
            Here.Depth/R.WadeM+R.TurnCost*(1.-(Try|A.Facing));
        const double Approach=FMath::Min(Pace/Cost,FMath::Sqrt(2.*StrideLaw.BrakeMps2*D));
        const V Velocity=StrideVelocity(A.Facing,A.LastSpeed,Try,Approach,R.Step,Turn);
        const double Mps=Velocity.Size();
        if(Mps<=UE_SMALL_NUMBER){
            A.Facing=StrideHeading(A.Facing,Try,Turn*R.Step);
            return;
        }
        const double Travel=FMath::Min(D,Mps*R.Step);
        const V Heading=Velocity/Mps;
        const V Next=A.At+Heading*Travel;
        const auto There=Cell(Next);
        if(!ClearStep(*this,A.At,Here,Next,There))continue;
        // Keep adults from converging on the same point at a plant. A young
        // and the mother keeping it stay close instead.
        if(!A.Local()&&A.Jaw==0&&A.Mother<0&&A.Ward<0){
            bool Crowded=false;
            for(int J=0;J<Count;J++){
                const auto& B=Life[J];
                if(&B==&A||Hunter(J)||B.Local()||B.Mother>=0)continue;
                const double Gap=V::DistSquared(Next,B.At);
                if(Gap<R.CoverM*R.CoverM&&Gap<V::DistSquared(A.At,B.At)){Crowded=true;break;}
            }
            if(Crowded)continue;
        }
        A.Facing=Heading;A.At=Next;A.Speed=Travel/R.Step;
        A.Stride+=Travel*UE_DOUBLE_PI;A.Travel+=Travel;
        A.Food=FMath::Max(0.,A.Food-Workload.Cost(Travel,There.Z-Here.Z,A.LastSpeed,A.Speed));
        return;
    }
    // A body stopped by an obstacle can still pivot toward the open flank.
    A.Facing=A.Facing.GetRotated(A.SteerSide*FMath::RadiansToDegrees(Turn*R.Step));
}
int FDaySoul::Score(int Worth,int Courage,int Cohesion,int Kindness) const
{
    const auto& Policy=FSoulPolicy::Shared();
    FSoul Soul,Tags;
    Soul[ESoulAxis::Bold]=Bold;Soul[ESoulAxis::Law]=Order;Soul[ESoulAxis::Good]=Care;
    Tags[ESoulAxis::Bold]=Courage;Tags[ESoulAxis::Law]=Cohesion;Tags[ESoulAxis::Good]=Kindness;
    return Policy.Score(Soul,Tags,FMath::Clamp(Worth,0,Policy.Scale));
}
void FDayWatch::ChangeSouls()
{
    Wards.Reset();
    Now=Initial;
    Tick=0;Seconds=0;Paused=false;
}
int FFirstDay::Partner(int I) const
{
    const auto& A=Life[I];
    if(A.Pack<0)return I;
    int Best=I;
    double Nearest=DBL_MAX;
    for(int J=0;J<Count;J++){
        if(J==I||Life[J].Young||Life[J].Pack!=A.Pack)continue;
        const double Gap=V::DistSquared(A.At,Life[J].At);
        if(Gap<Nearest){Nearest=Gap;Best=J;}
    }
    return Best;
}
int FFirstDay::Admit(const FDayEntrant& E)
{
    const auto& R=NurseryLaw;
    if(Count==Life.Num())Life.AddDefaulted();
    const int Id=Count++;
    auto& A=Life[Id];
    A=FSubject{};
    A.Gut.Plant=A.Gut.Meat=255;
    A.Slot=E.Slot;A.Pack=E.Hunter?E.Pack:-1;A.Soul=E.Soul;
    A.At=A.Home=E.At;A.Facing=E.Facing.GetSafeNormal();
    A.Scale=E.Scale;A.Food=E.Food;A.Stride=E.Stride;A.Crown=E.Crown;A.Thrift=E.Thrift;A.Body=E.Body;
    A.Trauma.Blood=E.Blood;
    A.SteerSide=E.Slot&1?1:-1;
    A.Young=!E.Hunter&&E.AgeSteps<Pasture.AdultSteps;
    A.Jaw=E.Hunter?R.Jaw:0;
    A.EyeHeight=E.Hunter?R.HunterEyeM:A.Young?R.PupEyeM:R.EyeM;
    A.Arc=E.Hunter?R.WolfArc:R.ElkArc;
    A.Hide=A.Young?R.Hide:R.AdultHide;A.Bone=R.Bone;
    // Born this step: still finding its feet.
    if(A.Young&&E.AgeSteps<=0){A.Act=EAct::Rise;A.Down=1;A.Learned=0;}
    return Id;
}
int FFirstDay::Nearby(int Id,double Range) const
{
    int Total=0;
    for(int J=0;J<Count;J++)
        if(J!=Id&&!Hunter(J)&&Life[J].Scale>=Foraging.CrowdScale&&Life[J].Trauma.State()<EAwareness::Staggered&&Life[J].Act!=EAct::Dead&&Life[J].Body.Stamina>0&&
            V::DistSquared(Life[J].At,Life[Id].At)<Range*Range)++Total;
    return Total;
}
// Even a hunter can be prey. Packmates stay allied and an armed rival
// requires a larger size advantage than a grazer.
static bool Edible(int Id,const FSubject& Hunter,const FSubject& Other)
{
    if(&Hunter==&Other||Other.Grip>=0||Other.Mother==Id||
       (Hunter.Pack>=0&&Other.Pack==Hunter.Pack))return false;
    return Other.Meat>0||(Other.Act!=EAct::Dead&&CanTake(Hunter.Scale,Other.Scale,Other.Jaw));
}
int FFirstDay::PickPrey(int Id,double Range) const
{
    const auto& W=Life[Id];
    const auto& R=NurseryLaw;
    int Best=-1;
    double Highest=-DBL_MAX;
    TArray<int,TInlineAllocator<32>> Detected;
    const int Ally=Partner(Id);
    const auto& Mate=Life[Ally];
    const bool Escort=Ally!=Id&&Mate.Grip>=0&&V::Distance(W.At,Mate.At)<R.CallM;
    for(int J=0;J<Count;J++)
        if(J!=Ally&&Edible(Id,W,Life[J])&&
            (!LiveRange||J==W.Quarry||(StepIndex+Id+J)%SightLaw.DistantScanSteps==0||
             V::DistSquared(W.At,Life[J].At)<=FMath::Square(R.WatchM))&&
            (Visible(W,Life[J],Range)||Audible(W,Life[J])))Detected.Add(J);
    for(int J:Detected){
        const auto& B=Life[J];
        int Company=0;
        for(int K:Detected)
            if(K!=J&&Life[K].Scale>=Foraging.CrowdScale&&Life[K].Act!=EAct::Dead&&V::Distance(B.At,Life[K].At)<R.GroupM)++Company;
        const bool Screen=Escort&&B.Act==EAct::Rescue&&V::Distance(B.At,Mate.At)<GripLaw.ScreenM;
        const double Gap=V::Distance(W.At,B.At);
        // A quick meal can outrank a more valuable but distant or guarded one.
        const double Yield=B.Meat>0?B.Meat:R.Meat*B.Scale+B.Food;
        const double Merit=MealScore(W.Food,Yield,Gap,B.Scale,B.Jaw,B.Body.Walk,Company,B.Meat>0)+
            (Screen?GripLaw.ScreenWorth:0.)+(W.Quarry==J?R.Fixation:0.);
        if(Merit>Highest){Highest=Merit;Best=J;}
    }
    return Best;
}
// An empty day, then the plain opening of a nursery: a young born this step,
// its mother, and two hungry wolves of one pack at their den. Every one is an
// ordinary entrant; the day's rules read age, bonds and souls, not places.
void FFirstDay::Start()
{
    *this=FFirstDay{};
    Count=0;
    const auto& R=NurseryLaw;
    FDayEntrant Young;
    Young.Slot=0;Young.Scale=R.CalfScale;Young.Food=R.CalfFood;
    FDayEntrant Mother;
    Mother.Slot=1;Mother.AgeSteps=Pasture.AdultSteps;Mother.At=R.DamStart;Mother.Food=R.DamFood;
    Admit(Young);Admit(Mother);
    Life[Focus].Mother=FocusKin;
    for(int I=0;I<2;I++){
        FDayEntrant W;
        W.Slot=FirstHunter+I;W.Hunter=true;W.Pack=0;W.AgeSteps=Pasture.AdultSteps;
        W.At=R.Den+R.PackSpacing*I;W.Facing=-W.At;W.Food=R.WolfFood;
        Admit(W);
    }
}
void FFirstDay::Note(int Id,EIncident Kind,int Other,int Part,EImpact Type,double Severity)
{
    auto& A=Life[Id];
    A.History.Record({StepIndex,Kind,Other,int8(Part),Type,A.Trauma.State(),
        uint8(FMath::RoundToInt(100.*FMath::Clamp(Severity,0.,1.)))});
}
void FFirstDay::CheckCondition(int Id,EAwareness Before)
{
    auto& A=Life[Id];
    const auto Now=A.Trauma.State();
    if(Now==Before)return;
    if(Now>=EAwareness::Staggered){
        if(Now==EAwareness::Staggered)++Staggers;
        if(A.Grip>=0&&(A.Act==EAct::Carry||Now==EAwareness::Dead))
            Release(A.Act==EAct::Carry?Id:A.Grip,EIncident::Dropped);
        A.Opponent=-1;A.Windup=0;A.Speed=0;A.RunUp=0;A.Seen=A.Heard=false;
        if(A.Grip<0){A.Act=EAct::Watch;A.Target=-1;A.Elapsed=0;}
    }
    if(Now==EAwareness::Dead){
        A.Act=EAct::Dead;
        if(A.Local()){
            ++SmallKills;
            if(PackMember(A.LastAttacker))++PackSmallKills;
        }else if(!Hunter(Id))++Deaths;
        A.Meat=NurseryLaw.Meat*A.Scale+A.Food;
        A.FoodAtDeath=A.Meat;
        A.Food=0;
    }
    Note(Id,Now==EAwareness::Clear?EIncident::Recovered:EIncident::Status);
}
static double LoadRatio(const FSubject& Carrier,const FSubject& Prey)
{
    return Mouth.Load(Carrier.Scale,Carrier.Jaw,Carrier.Body.Walk,Prey.Scale);
}
static void GripBody(FFirstDay& Day,int I,int J,double Elapsed=0.)
{
    auto& A=Day.Life[I];auto& B=Day.Life[J];
    check(A.Grip<0&&B.Grip<0);
    A.Grip=J;B.Grip=I;
    A.Act=EAct::Carry;
    if(B.Act!=EAct::Dead)B.Act=EAct::Held;
    A.Target=J;B.Target=I;
    A.Elapsed=B.Elapsed=Elapsed;
    A.Struggle=A.Stuck=0;
    B.Opponent=-1;B.Windup=0;B.Speed=0;
    A.Seen=A.Heard=false;A.Trace=0;
    ++Day.Grabs;Day.LastContact=J;
    Day.Note(I,EIncident::Grabbed,J);
    Day.Note(J,EIncident::Carried,I);
}
bool FFirstDay::Opening(int Id,int Target) const
{
    const auto& W=Life[Id];
    const auto& B=Life[Target];
    if(!Hunter(Id)||Hunter(Target)||B.Scale<Foraging.GripMinScale||B.FreeTime>0||W.Wind<GripLaw.MinWind||LoadRatio(W,B)>1.)return false;
    // Only a guard the attacker can perceive deters the grab: a young's mother.
    if(B.Mother<0)return true;
    const auto& Guard=Life[B.Mother];
    return V::Distance(Guard.At,B.At)>NurseryLaw.GuardM||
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
    const bool Dead=B.Act==EAct::Dead;
    if(!Dead)Note(J,EIncident::Freed,Id);
    W.Grip=B.Grip=-1;
    W.Act=EAct::Watch;
    if(!Dead)B.Act=EAct::Watch;
    W.Target=B.Target=-1;
    W.Elapsed=B.Elapsed=0;
    B.FreeTime=GripLaw.FreeS;
    if(!Dead&&B.Mother!=Id){
        B.Alarm=NurseryLaw.SafeS;B.Panic=NurseryLaw.FlightHoldS;B.LastKnown=W.At;
    }
    W.BiteDelay=GripRule.Recovery;
    LastContact=J;
}
void FFirstDay::BeginContact(int Id,int Target,double Closing)
{
    auto& A=Life[Id];
    if(A.Busy()||A.BiteDelay>0||Life[Target].Act==EAct::Dead||(Life[Target].Grip>=0&&Life[Target].Act!=EAct::Carry))return;
    A.Conceal=0;
    const V Direction=(Life[Target].At-A.At).GetSafeNormal();
    const double Approach=A.Speed*(A.Facing|Direction);
    const bool Charge=A.Act==EAct::Charge&&A.Target==Target&&A.CanBrace()&&(A.Facing|Direction)>=ChargeLaw.Heading&&
        A.RunUp>=ChargeLaw.RunUpM&&Approach>=ChargeLaw.MinMps&&A.Wind>=ChargeLaw.Wind;
    if(Charge)Closing=FMath::Min(Approach,ChargeLaw.MaxMps);
    A.RunUp=0;
    A.Act=Charge?EAct::Charge:Opening(Id,Target)?EAct::Seize:EAct::Watch;
    A.Opponent=Target;A.Windup=A.Attack().Windup;A.Closing=Closing;
    A.Strike=A.Focus.Spend(A.Act==EAct::Seize?EEffort::Grip:EEffort::Strike,FocusLaw.ContactCost,StrideFuel(A.Food,A.Gut));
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
        if(Hunter(I)&&B.Act!=EAct::Dead&&A.Windup>R.Step+UE_SMALL_NUMBER){
            // A closing attacker commits its momentum during windup. The
            // ordinary swept terrain step and the final reach test still apply.
            const double Entry=FMath::Max(R.Stalk*R.ContactPace,A.Closing);
            Move(A,B.At,Entry);
        }
        A.Windup=FMath::Max(0.,A.Windup-R.Step);
        if(A.Windup>UE_SMALL_NUMBER)continue;
        A.Opponent=-1;A.BiteDelay=Hit.Recovery;
        const bool Seize=A.Act==EAct::Seize;
        const bool Charge=A.Act==EAct::Charge;
        const bool LostCharge=Charge&&(!A.CanBrace()||(A.Facing|Toward)<ChargeLaw.Heading);
        A.Act=EAct::Watch;
        const double Reach=B.Local()&&Hunter(I)&&!Seize&&!Charge?SmallBiteM(A.Scale,B.Scale):Hit.Reach;
        const bool Lost=LostCharge||B.Act==EAct::Dead||(B.Grip>=0&&B.Act!=EAct::Carry)||V::Distance(A.At,B.At)>Reach||
            (Hunter(I)&&(A.Facing|Toward)<0)||!Visible(A,B,Reach);
        if(Lost){
            Note(I,EIncident::Miss,J,-1,Hit.Type);
            ++Misses;
            continue;
        }
        // Keep the original contact streams for existing pairs.
        constexpr uint32 LegacyStride=102;
        const uint32 Pair=uint32(I)<LegacyStride&&uint32(J)<LegacyStride
            ?uint32(I)*LegacyStride+uint32(J):HashCombine(uint32(I),uint32(J));
        FRandomStream Roll(StepIndex*0x9e3779b9u+Pair);
        if(!B.Busy()&&B.Act==EAct::Run&&(B.Alarm>0||B.Panic>0)&&(Visible(B,A,R.WatchM)||Audible(B,A))){
            const float Evade=B.Focus.Spend(EEffort::Dodge,FocusLaw.DodgeCost,StrideFuel(B.Food,B.Gut));
            if(Roll.FRand()<FocusLaw.DodgeChance*Evade*B.Wind*B.Body.Walk*FMath::Max(0.f,1.f-A.Strike)){
                Note(I,EIncident::Miss,J);Note(J,EIncident::Dodged,I);++Misses;
                continue;
            }
        }
        const float CriticalRoll=Roll.FRand();
        const bool Critical=CriticalRoll<FMath::Min(FocusLaw.CritChance,FocusLaw.CritChance*A.Strike*A.Strike);
        // A jaw that can support a small victim must keep its purchase.
        // Bigger opponents remain subject to the ordinary wound rules.
        const bool Pin=Hunter(I)&&B.Local()&&B.Grip<0&&B.FreeTime<=0&&LoadRatio(A,B)<=1.;
        if(Seize||Pin){
            B.Trauma.Startle(Toward,.24);
            GripBody(*this,I,J);
            ++Bites;
            if(B.Local()&&PackMember(I))++SmallBites;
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
        const double Momentum=Charge?ChargeLaw.PowerAtCap*A.Crown*FMath::Square(A.Closing/ChargeLaw.MaxMps):R.Charge*A.Closing;
        const double Force=Strength/Resistance*(Hit.Power+Momentum)*(1.+A.Practice*R.TrackGain)*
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
            if(ClearStep(*this,B.At,Cell(B.At),Next,Cell(Next)))B.At=Next;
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
            if(B.Act==EAct::Carry)Release(J,EIncident::Dropped);
            B.Alarm=R.RecoverS;B.Reason=EBreak::Guard;
            B.Escape=B.At+Toward*R.RetreatM;++Repels;
            // A young that perceives its mother land a blow remembers her as a protector.
            if(A.Ward>=0){
                auto& Dependent=Life[A.Ward];
                if(Dependent.Act!=EAct::Dead&&V::Distance(Dependent.At,A.At)<=R.GuardM&&
                    (Visible(Dependent,A,R.GuardM)||Audible(Dependent,A))){
                    Dependent.Protector=I;
                    Note(A.Ward,EIncident::Protected,I);
                }
            }
        }else{
            B.Alarm=R.SafeS;B.Panic=R.FlightHoldS;B.LastKnown=A.At;
        }
        CheckCondition(J,Before);
    }
}
// Whether a wolf would hunt now: hunger against rest through its own soul,
// the same rows and modifiers the far-away range uses.
bool ChoosesHunt(const FSoul& Soul,double Hunger,double Damage,bool Support)
{
    const auto& S=FFaunaSouls::Shared();
    const auto& L=FaunaLaw;
    const FFaunaOffer Offers[]={
        {EFaunaAct::Hunt,S.Worth(EFaunaAct::Hunt,FMath::RoundToInt(L.HungerQ*Hunger+(Support?L.PackSupportQ:0)-L.WolfWoundQ*Damage))},
        {EFaunaAct::Rest,S.Worth(EFaunaAct::Rest,FMath::RoundToInt(L.HungerQ*(1.-Hunger)))}};
    return S.Choose(Soul,Offers)==EFaunaAct::Hunt;
}
static bool WantsToHunt(const FSubject& W,bool Support)
{
    if(W.Young)return false;
    return ChoosesHunt(W.Soul,FMath::Clamp(1.-W.Food,0.,1.),1.-W.Trauma.Blood,Support);
}
void FFirstDay::Step(double Sun)
{
    const auto& R=NurseryLaw;
    const auto& Souls=FFaunaSouls::Shared();
    const double Dt=R.Step;
    const bool Night=Sun<R.Dark;
    const double Range=LiveRange?(Night?SightLaw.NightM:SightLaw.OpenM):(Night?R.NightM:R.WatchM);
    auto Distance=[](const FSubject& A,const FSubject& B){return V::Distance(A.At,B.At);};
    // Small game uses open-ground speeds even in the nursery. Match the
    // pack's pursuit speed and the wind debit to that scale in both views.
    auto ChasePace=[&](const FSubject& W){
        const bool Open=LiveRange||(W.Quarry>=0&&Life[W.Quarry].Local());
        return Open?SightLaw.PursuitMps:R.Stalk;
    };
    ++StepIndex;
    BloodField.Age(Dt,Raining);
    // Bonds from the records: a mother keeps the nearest of her living young.
    for(int I=0;I<Count;I++)Life[I].Ward=-1;
    for(int I=0;I<Count;I++){
        const auto& A=Life[I];
        if(A.Mother<0||A.Act==EAct::Dead)continue;
        auto& M=Life[A.Mother];
        if(M.Act==EAct::Dead)continue;
        if(M.Ward<0||Distance(M,A)<Distance(M,Life[M.Ward]))M.Ward=I;
    }
    TArray<V,TInlineAllocator<128>> Before;
    Before.SetNumUninitialized(Count);
    for(int I=0;I<Count;I++){
        auto& A=Life[I];
        Before[I]=A.Facing;
        A.LastSpeed=A.Speed;
        A.ScentS=FMath::Max(0.,A.ScentS-Dt);
        // Only a stride actually taken leaves a mark. Sample each footfall
        // once even when the nose and movement clocks differ.
        if(LiveRange&&A.Speed>0&&FMath::FloorToInt(A.Travel/Fluid.TrackStrideM)>
            FMath::FloorToInt((A.Travel-A.Speed*Dt)/Fluid.TrackStrideM))
            BloodField.Track(I,A.At-A.Facing*(A.Speed*Dt),A.At,A.Scale,A.Jaw);
        if(A.Act!=EAct::Creep)A.Conceal=0;
        A.Speed=0;
        A.FreeTime=FMath::Max(0.,A.FreeTime-Dt);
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
        A.BiteDelay=FMath::Max(0.,A.BiteDelay-Dt);
        const bool Sprint=A.LastSpeed>R.Walk;
        const bool Quiet=A.Act==EAct::Watch&&A.Alarm<=0&&!A.Busy()&&A.LastSpeed==0;
        const double Fuel=StrideFuel(A.Food,A.Gut);
        const double Recovery=FMath::Lerp(StrideLaw.EmptyRecovery,1.,Fuel/FocusLaw.FullFuel);
        A.Focus.Advance(Dt,Fuel,Quiet,A.Act==EAct::Rest);
        A.Hearing=A.Sight=0;
        if(!A.Busy()){
            if(A.Act==EAct::Search||(A.Act==EAct::Watch&&A.Alarm>0))
                A.Sight=A.Focus.Spend(EEffort::Sight,Dt*FocusLaw.ScanPerS,Fuel);
            if(A.Act==EAct::Hide||A.Act==EAct::Search||A.Act==EAct::Run)
                A.Hearing=A.Focus.Spend(EEffort::Hearing,Dt*FocusLaw.ScanPerS,Fuel);
        }
        const double Saving=Sprint&&A.Wind<FocusLaw.LowWind&&!A.Busy()?
            FocusLaw.WindSaving*A.Focus.Spend(EEffort::Endurance,Dt*FocusLaw.TravelPerS,Fuel):0.;
        const double Rated=A.Local()?(Hunter(I)?OpenGait.HunterMps:OpenGait.EscapeMps):
            Hunter(I)?ChasePace(A):
            LiveRange?SightLaw.FlightMps:R.Stalk;
        const double Effort=FMath::Max(0.,(A.LastSpeed-R.Walk)/(Rated-R.Walk));
        const double WindRate=Sprint?-(1.-Saving)*Effort/R.WindS:A.Act==EAct::Carry?0.:Recovery/R.RestS;
        A.Wind=FMath::Clamp(A.Wind+Dt*WindRate,0.,1.);
        const double Burn=A.Local()?TrailLaw.Cost(A.LimbLength)/TrailLaw.Upkeep:1.;
        const double Basal=LiveRange?R.Metabolism*R.Duration/TrailLaw.SecondsPerDay:R.Metabolism;
        const double Used=Dt*(Basal+Effort*R.ChaseCost)*Burn;
        A.Food=FMath::Max(0.,A.Food-Used);
        const double Demand=Used*StrideLaw.DemandIntervalsPerFood;
        auto& G=A.Gut;
        G.Protein=FMath::Max(0.,G.Protein-Demand*DietLaw.Demand.Protein);
        G.Water=FMath::Max(0.,G.Water-Demand*DietLaw.Demand.Water);
        G.Minerals=FMath::Max(0.,G.Minerals-Demand*DietLaw.Demand.Minerals);
        G.Trace=FMath::Max(0.,G.Trace-Demand*DietLaw.Demand.Trace);
        A.Debt=FMath::Clamp(A.Debt+Dt*(A.Act==EAct::Rest?-R.Recovery*Recovery:R.Fatigue),0.,1.);
        A.Alarm=FMath::Max(0.,A.Alarm-Dt);
        A.Panic=FMath::Max(0.,A.Panic-Dt);
    }
    for(int I=0;I<Count;I++)
        if(Life[I].Act==EAct::Carry&&Life[I].Reason==EBreak::Ward)Release(I,EIncident::Dropped);
    ResolveContacts();
    const bool Sniff=LiveRange&&StepIndex%Fluid.SniffSteps==0;
    const FScentGrid Smell(BloodField,Sniff);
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
                case EAct::Hide: Note(Id,EIncident::Hid,Target);break;
                case EAct::Shield: Note(Id,EIncident::Shielded,Target);break;
                case EAct::Run: Note(Id,EIncident::Fled,Target);break;
                case EAct::Feed: Note(Id,EIncident::Fed,Target);break;
                case EAct::Nurse: Note(Id,EIncident::Nursed,Target);break;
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
        return StrideHeading(Before[I],Life[I].Facing,R.TurnRadiansPerS*Dt);
    };
    auto RunSpeed=[&](const FSubject& A,double Pace){
        return FMath::Lerp(R.Walk,Pace,FMath::Min(1.,A.Wind/R.Press));
    };
    // Sample every hunter before any can broadcast or move.
    for(int I=0;I<Count;I++){
        if(!Hunter(I))continue;
        auto& W=Life[I];
        if(W.Busy())continue;
        const int Choice=PickPrey(I,Range);
        W.Seen=W.Heard=false;
        if(Choice>=0){
            const auto& B=Life[Choice];
            W.Seen=Visible(W,B,Range);W.Heard=Audible(W,B);
            W.Quarry=Choice;W.LastKnown=B.At;W.Trace=R.TraceS;W.ScentS=0;
            W.Course=W.Seen?B.Facing*B.LastSpeed:V::ZeroVector;
        }else{
            W.Trace=FMath::Max(0.,W.Trace-Dt);
            if(W.Trace<=0)W.Quarry=-1;
        }
    }
    auto BreakAway=[&](FSubject& W,EBreak Why,V From){
        W.Alarm=R.RecoverS;W.Reason=Why;
        W.Escape=W.At+(W.At-From).GetSafeNormal()*R.RetreatM;
        Do(W,EAct::Retreat);
    };
    bool Chasing=false;
    for(int I=0;I<Count;I++){
        if(!Hunter(I))continue;
        auto& W=Life[I];
        const int MateId=Partner(I);
        const auto& Mate=Life[MateId];
        if(W.Act==EAct::Carry){
            const int J=W.Grip;
            auto& B=Life[J];
            const bool Safe=B.Mother==I||B.Act==EAct::Dead;
            const float Brace=W.Focus.Spend(EEffort::Grip,Dt*FocusLaw.CarryPerS,StrideFuel(W.Food,W.Gut));
            const double Load=LoadRatio(W,B)/(1.+FocusLaw.GripSaving*Brace);
            W.Elapsed+=Dt;
            W.Wind=FMath::Max(0.,W.Wind-Dt*GripLaw.DrainPerS*Load);
            B.Elapsed=W.Elapsed;
            if(!Safe)W.Struggle+=Dt*GripLaw.StrugglePerS*B.Body.Walk*B.Trauma.Pace()*B.Wind;
            const bool AtHome=V::Distance(W.At,W.Home)<=R.ReachM;
            if(W.Elapsed>=GripLaw.HoldS||W.Struggle>=1.||W.Wind<R.Tired||Load>1.||W.Stuck>=GripLaw.StuckS)
                Release(I,EIncident::Slipped);
            else if(!Safe&&W.Elapsed>=Mouth.PressureS()+Load*GripLaw.HoldS){
                // Sustained pressure can tear exposed tissue. Thick hide
                // can withstand the same bite and leave time for escape.
                const auto BeforeBite=B.Trauma.State();
                const auto& Tissue=TraumaRules[int(BiteRule.Type)];
                const double Force=W.Jaw*BiteRule.Power*W.Scale/B.Scale;
                const double Excess=FMath::Max(0.,Force-B.Hide*Tissue.HideFactor);
                const double Loss=FMath::Min(B.Trauma.Blood,Excess/(1.+B.Bone*Tissue.BoneFactor));
                ++Bites;
                Note(I,Loss>0?EIncident::Hit:EIncident::Blocked,J);
                if(Loss>0){
                    B.LastAttacker=I;
                    B.Trauma.Blood-=Loss;
                    B.Trauma.Bleed+=Loss*Tissue.BleedPerS;
                    BloodField.Shed(J,B.At,W.Facing*Fluid.KnockMps,Loss,false,0);
                    CheckCondition(J,BeforeBite);
                }
                if(W.Grip>=0)Release(I,EIncident::Slipped);
                W.Quarry=J;W.Seen=true;W.LastKnown=B.At;
            }else if(!Safe&&B.Local()){
                // Pin small prey until the jaw opens. No movement or feeding.
                Chasing=true;
                continue;
            }else if(AtHome)Release(I,EIncident::SetDown);
            else{
                Chasing=true;
                Move(W,W.Home,RunSpeed(W,R.Stalk)*(GripLaw.CarryPace-GripLaw.LoadDrag*Load));
                W.Stuck=W.Speed>UE_SMALL_NUMBER?0.:W.Stuck+Dt;
                CarriedM+=W.Speed*Dt;
                continue;
            }
        }
        if(W.Busy())continue;
        const bool NearbyMate=MateId!=I&&!Mate.Trauma.Disabled()&&Distance(W,Mate)<R.CallM;
        // An alarm supplies an escape direction. Only take the youngster
        // when the parent can reach it and the way home leads away.
        auto Evacuate=[&](V Away){
            if(W.Ward<0||W.Wind<GripLaw.MinWind||((W.Home-W.At)|Away)<=0.)return false;
            const auto& Kid=Life[W.Ward];
            if(!Kid.Young||Kid.Grip>=0||Kid.FreeTime>0||Distance(W,Kid)>R.ReachM||
               V::Distance(W.At,W.Home)<=R.ReachM||LoadRatio(W,Kid)>1.)return false;
            GripBody(*this,I,W.Ward);
            return true;
        };
        if(W.Alarm>0){
            if(W.Reason==EBreak::Guard&&Evacuate(W.Escape-W.At))continue;
            Do(W,EAct::Retreat);
            Move(W,W.Reason==EBreak::Ward?W.Home:W.Escape,R.Walk);
            continue;
        }
        W.Reason=EBreak::None;
        int Danger=INDEX_NONE;
        double Nearest=R.AlertM;
        for(int J=0;J<Count;J++){
            const auto& Other=Life[J];
            if(!Hunter(J)||J==I||J==MateId||Other.Trauma.Disabled()||!Edible(J,Other,W))continue;
            const double Gap=Distance(W,Other);
            if(Gap<Nearest&&(Visible(W,Other,Range)||Audible(W,Other)||Gap<R.ContactM)){
                Nearest=Gap;Danger=J;
            }
        }
        if(Danger<0&&Sniff&&!Smell.Ground.IsEmpty()&&W.Panic<=0&&W.Local()){
            const auto Mark=Smell.ReadTracks(W.At,I,W.Scale,W.Jaw).Danger;
            if(Mark.Strength>1.-Caution(W.Soul)){
                W.Panic=R.FlightHoldS*Mark.Strength;
                W.Escape=Mark.At;
            }
        }
        if(Danger>=0){
            W.Panic=R.FlightHoldS;W.Escape=Life[Danger].At;
            if(W.Act!=EAct::Run)Note(I,EIncident::Alarm,Danger);
        }
        if(W.Panic>0){
            if(Evacuate(W.At-W.Escape))continue;
            Do(W,EAct::Run,Danger);
            Move(W,W.At+(W.At-W.Escape).GetSafeNormal()*R.RetreatM,
                RunSpeed(W,W.Local()?SmallSprint(W.Scale,true,W.LimbLength):R.Stalk));
            continue;
        }
        if(W.Young&&W.Mother>=0&&Life[W.Mother].Act!=EAct::Dead){
            const auto& Parent=Life[W.Mother];
            Do(W,EAct::Follow,W.Mother);
            if(Distance(W,Parent)>R.ReachM)Move(W,Parent.At,R.Walk);
            continue;
        }
        // A nearby packmate can call the other back to a meal even when live
        // prey is still in sight. Share the location, never copy the food.
        const bool Dinner=Mate.Act==EAct::Feed;
        if(NearbyMate&&Mate.Grip<0&&Mate.Quarry>=0&&
           ((Dinner&&W.Quarry!=Mate.Quarry)||((Mate.Seen||Mate.Heard)&&W.Trace<=0))){
            W.Seen=W.Heard=false;
            W.ScentS=0;W.Trace=R.TraceS;W.LastKnown=Mate.LastKnown;W.Course=Mate.Course;W.Quarry=Mate.Quarry;++Calls;
        }
        const bool Support=NearbyMate&&Mate.Alarm<=0&&WantsToHunt(Mate,false);
        if(!WantsToHunt(W,Support)&&W.Act!=EAct::Feed){
            Do(W,Sleep(W)?EAct::Rest:EAct::Watch);W.Reason=EBreak::Full;
            if(W.Trace>0)W.Facing=(W.LastKnown-W.At).GetSafeNormal();
            continue;
        }
        // Stay with the catch unless a perceived pursuer threatens the carrier.
        if(NearbyMate&&Mate.Grip>=0&&(Visible(W,Mate,Range)||Audible(W,Mate))&&
            (W.Quarry<0||(!W.Seen&&!W.Heard)||Life[W.Quarry].Act!=EAct::Rescue)){
            Do(W,EAct::Follow,MateId);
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
            if(Sniff&&!Smell.Ground.IsEmpty()){
                const auto Print=Smell.ReadTracks(W.At,I,W.Scale,W.Jaw).Quarry;
                if(Print.Strength>0&&V::DistSquared(Print.At,W.At)>FMath::Square(R.ClearanceM)){
                    W.LastKnown=Print.At;
                    W.ScentS=R.TraceS*Print.Strength;
                }
            }
            if(W.ScentS>0){
                Do(W,EAct::Search);
                if(V::DistSquared(W.LastKnown,W.At)>FMath::Square(R.ClearanceM))
                    Move(W,W.LastKnown,RunSpeed(W,R.Stalk));
                else W.ScentS=0;
                ++ScentSteps;continue;
            }
            if(Sleep(W)){Do(W,EAct::Rest);continue;}
            Do(W,EAct::Search);
            // Quarter into the wind while within familiar ground. A lost
            // visual track has a direction, but no fresh target coordinates.
            const auto FromHome=W.At-W.Home;
            const auto Wind=BloodField.Breeze.GetSafeNormal();
            const auto Forward=(W.Facing+W.Course.GetSafeNormal()-Wind*Caution(W.Soul)-
                FromHome.GetClampedToMaxSize(R.PatrolM)/R.PatrolM).GetSafeNormal();
            Move(W,W.At+(Forward.IsNearlyZero()?W.Facing:Forward)*R.PatrolM,R.Walk);
            continue;
        }
        auto& Prey=Life[W.Quarry];
        if(Prey.Grip>=0&&Prey.Act!=EAct::Carry){W.Quarry=-1;continue;}
        if((W.Seen||W.Heard)&&Distance(W,Prey)<R.ReachM&&Prey.Meat>0){
            if(Prey.FreeTime<=0&&W.Wind>=GripLaw.MinWind&&LoadRatio(W,Prey)<=1.&&
               V::Distance(W.At,W.Home)>R.ReachM&&W.Food>R.Hungry){
                GripBody(*this,I,W.Quarry);
                continue;
            }
            Do(W,EAct::Feed,W.Quarry);
            const float Efficiency=DietLaw.Efficiency(W.Gut,true);
            if(Efficiency<=0){W.Quarry=INDEX_NONE;continue;}
            const double Bite=FMath::Max(0.,FMath::Min3(Prey.Meat,R.FeedRate*Dt*W.Jaw,(R.Full-W.Food)/(Web.FoxEfficiency*Efficiency)));
            if(PackMember(I)&&Prey.Local())SmallMeals+=Bite;
            Prey.Meat-=Bite;W.MeatEaten+=Bite;
            W.Food+=DietLaw.Eat(W.Gut,true,float(Bite))*Web.FoxEfficiency;
            W.GenePoints+=Bite*R.GenePerFood;
            if(W.Food>=R.Full||Prey.Meat<=0)Do(W,EAct::Watch);
            continue;
        }
        if((W.Seen||W.Heard)&&Prey.Meat>0){
            Do(W,EAct::Stalk,W.Quarry);
            Move(W,W.LastKnown,R.Walk);
            continue;
        }
        // A chase can settle into a weary walk that never dips below the
        // exhaustion threshold. Recover when a full burst has failed to
        // bring the same quarry within striking distance.
        const bool Spent=W.Target==W.Quarry&&W.Elapsed>=R.WindS&&W.LastSpeed<=Foraging.CreepMps&&
            V::DistSquared(W.At,W.LastKnown)>FMath::Square(Foraging.SpringM);
        if(W.Wind<R.Tired||Spent){BreakAway(W,EBreak::Wind,W.LastKnown);continue;}
        if(PackMember(I))Chasing=true;
        V Aim=W.LastKnown;
        const double Gap=V::Distance(W.At,Aim);
        // Of two packmates on one quarry, the one farther behind cuts across.
        const double MateGap=V::Distance(Mate.At,Aim);
        const bool Behind=MateGap<Gap||(MateGap==Gap&&I>MateId);
        const bool Cut=Support&&Behind&&Mate.Quarry==W.Quarry&&Gap>R.CutOffM;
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
                const double Search=LiveRange?SightLaw.ScreenReachM:R.FlankM;
                if(Patch.Stock<=0||Along<=0||Along>=Gap||To.SizeSquared()>FMath::Square(Search))continue;
                const double Side=FMath::Abs(To^Direction);
                const double Value=Patch.Height*(Along/To.Size())-Side/Foraging.BrushM;
                if(Value>BestCover){
                    BestCover=Value;
                    Waypoint=Patch.Point+Direction*Foraging.BrushM;
                }
            }
            Move(W,Waypoint,Foraging.CreepMps);
            W.Brush=CoverAt(W.At);
            const float Concealment=W.Focus.Spend(EEffort::Stealth,Dt*FocusLaw.StalkPerS,StrideFuel(W.Food,W.Gut));
            const double Mask=Foraging.BaseStealth+W.Brush*Foraging.BrushBonus+Concealment*FocusLaw.MaskGain;
            W.Conceal=FMath::Min(Mask,Foraging.MaxStealth)*FMath::Min(1.,W.Elapsed/Foraging.FadeS);
            if(PackMember(I)){Sneaking+=Dt;DeepestCover=FMath::Max(DeepestCover,W.Brush);}
        }else{
            W.Conceal=0;
            Do(W,Cut?EAct::Flank:EAct::Stalk,W.Quarry);
            Move(W,Aim,RunSpeed(W,(W.Local()?SmallSprint(W.Scale,true,W.LimbLength):ChasePace(W))*(1.+W.Practice*R.TrackGain)));
        }
    }
    if(Chasing)Pursuit+=Dt;
    // Watch even a resting predator. Only an approach or a close contact
    // triggers flight; the cautious feel pressed from farther away.
    TArray<int,TInlineAllocator<128>> Threat;
    TArray<bool,TInlineAllocator<128>> Pressed;
    Threat.SetNumUninitialized(Count);
    Pressed.SetNumZeroed(Count);
    for(int J=0;J<Count;J++){
        Threat[J]=-1;
        auto& A=Life[J];
        if(Hunter(J)||A.Busy())continue;
        double Closest=DBL_MAX;
        for(int I=0;I<Count;I++){
            if(!Hunter(I))continue;
            const auto& W=Life[I];
            if(W.Trauma.Disabled()||!Edible(I,W,A))continue;
            const double Gap=Distance(W,A);
            if(LiveRange&&Gap>R.WatchM&&(StepIndex+I+J)%SightLaw.DistantScanSteps!=0)continue;
            const bool HasYoung=A.Ward>=0&&W.Grip==A.Ward;
            if((Gap>=Closest&&!HasYoung)||!(Visible(A,W,Range)||Audible(A,W)||Gap<R.ContactM))continue;
            Closest=Gap;Threat[J]=I;
            if(HasYoung){Pressed[J]=true;break;}
            Pressed[J]=Gap<(A.Local()?SmallAlert(A.Soul,A.TrailAlarm):
                FlightDistance(A.Soul,false,W.Act==EAct::Stalk||W.Act==EAct::Flank)+
                (LiveRange?SightLaw.AssessmentS*FMath::Max(0.,W.LastSpeed*(W.Facing|(A.At-W.At).GetSafeNormal())):0.));
        }
        if(Threat[J]>=0){
            if(A.Alarm<=0)Note(J,EIncident::Alarm,Threat[J]);
            if(Pressed[J])A.Panic=R.FlightHoldS;
            A.LastKnown=Life[Threat[J]].At;A.ScentS=0;
            A.Alarm=R.SafeS;
        }else if(A.Alarm<=0&&!Smell.Cells.IsEmpty()){
            const auto Trail=Smell.Sense(A.At,J);
            if(Trail.Strength>0){A.LastKnown=Trail.At;A.Alarm=R.SafeS;}
        }
        if(Sniff&&A.Alarm<=0&&!Smell.Ground.IsEmpty()){
            const auto Print=Smell.ReadTracks(A.At,J,A.Scale,A.Jaw).Danger;
            if(Print.Strength>0){
                A.LastKnown=Print.At;
                A.ScentS=A.Alarm=R.SafeS*Print.Strength;
                if(Print.Strength>1.-Caution(A.Soul))A.Panic=R.FlightHoldS*Print.Strength;
            }
        }
    }
    // A neighbour can pass an alarm, never a fresh position of an unseen wolf.
    auto Rally=[&](int J){
        auto& A=Life[J];
        V Centre{0,0},Separate{0,0};
        int N=0;
        for(int K=0;K<Count;K++)if(K!=J&&!Hunter(K)&&!Life[K].Local()&&Life[K].Act!=EAct::Dead){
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
            if(A.Ward<0||Distance(A,Life[A.Ward])<R.KeepUpM)Move(A,F.Point,R.Walk);
        }else{
            A.Facing=(F.Point-A.At).GetSafeNormal();
            const double Bite=FMath::Min(F.Stock,R.BiteRate*Dt);
            F.Stock-=Bite;
            A.Food+=DietLaw.Eat(A.Gut,false,float(Bite),&F.Type->Tissue)*Web.Assimilation*F.Yield();
            if(A.Ward>=0){Grazed+=Bite;Minerals+=F.Type->Tissue.Minerals()*Bite;}
            else HerdGrazed+=Bite;
            if(F.Stock<=0)++Meals;
        }
    };
    // A young and its mother share what either has noticed.
    for(int J=0;J<Count;J++){
        auto& M=Life[J];
        if(M.Ward<0||M.Busy())continue;
        auto& Y=Life[M.Ward];
        if(Y.Busy()||Distance(Y,M)>=R.WarningM)continue;
        if(Threat[J]<0&&Threat[M.Ward]>=0){M.LastKnown=Y.LastKnown;M.Alarm=R.SafeS;}
        if(Threat[M.Ward]<0&&Threat[J]>=0){Y.LastKnown=M.LastKnown;Y.Alarm=R.SafeS;}
    }
    // One rule set for every grazer. What an animal can do follows from its
    // state: a young with its mother, an elk keeping a young, any other.
    auto Roam=[&](int J){
        auto& A=Life[J];
        const V Group=A.Local()?V::ZeroVector:Rally(J);
        if(A.Alarm>0){
            // Only a visible, approaching threat warrants committing to a lane.
            // Holding contact still goes through windup, dodge and recovery.
            if(Pressed[J]&&Threat[J]>=0&&A.CanBrace()&&A.Wind>=ChargeLaw.Wind&&A.BiteDelay<=0){
                const int Target=Threat[J];
                const auto& B=Life[Target];
                const V Line=(B.At-A.At).GetSafeNormal();
                const bool Pursuing=B.Quarry==J||B.Act==EAct::Stalk||B.Act==EAct::Flank;
                if(Pursuing&&Visible(A,B,Range)&&(A.Facing|Line)>=ChargeLaw.Heading){
                    const FFaunaOffer Offers[]={{EFaunaAct::Charge,Souls.Worth(EFaunaAct::Charge,0)},{EFaunaAct::Flee,Souls.Worth(EFaunaAct::Flee,0)}};
                    const auto Held=A.Act==EAct::Charge?EFaunaAct::Charge:A.Act==EAct::Run?EFaunaAct::Flee:EFaunaAct::Count;
                    if(Souls.Choose(A.Soul,Offers,Held)==EFaunaAct::Charge){
                        Do(A,EAct::Charge,Target);
                        Move(A,B.At,RunSpeed(A,R.Dash));
                        const double Forward=A.Speed*(A.Facing|Line);
                        if(Forward>=ChargeLaw.MinMps&&(A.Facing|Line)>=ChargeLaw.Heading){
                            A.RunUp+=Dt*Forward;
                            if(Distance(A,B)<=ChargeRule.Reach)BeginContact(J,Target,0.);
                            return;
                        }
                        A.RunUp=0;
                        if(A.Speed>0)return;
                    }
                }
            }
            // Once flight starts it survives a brief break in line of sight.
            const bool Flee=A.Panic>0||(!A.Local()&&Threat[J]<0);
            Do(A,Flee?EAct::Run:EAct::Watch,Threat[J]);
            if(Flee)Move(A,A.At+(A.At-A.LastKnown).GetSafeNormal()*R.RetreatM+Group,
                RunSpeed(A,A.Local()?SmallSprint(A.Scale,A.Jaw>0,A.LimbLength):LiveRange?SightLaw.FlightMps:R.Flight));
            else A.Facing=(A.LastKnown-A.At).GetSafeNormal();
            return;
        }
        const int Plant=Browse(A);
        if(Plant>=0&&A.Food<(A.Act==EAct::Graze?R.Full:R.Hungry))Graze(J,Plant);
        else if(Sleep(A))Do(A,EAct::Rest);
        else{
            Do(A,EAct::March);
            if(A.Local()){
                const auto Offset=A.Home-A.At;
                Move(A,A.At+A.Facing*Foraging.SmallTurnM+Offset,Web.HareSpeedMps);
            }
            else Move(A,A.At+V(R.TurnBackM,0)+Group,R.March);
        }
    };
    auto Keep=[&](int J){
        auto& M=Life[J];
        auto& Y=Life[M.Ward];
        const V Crowd=Rally(J);
        const bool Close=M.Panic>0||(Y.Panic>0&&Distance(Y,M)<R.WarningM);
        if(M.Alarm>0||Close){
            Vigil+=Dt;
            const int DangerId=Threat[J]>=0?Threat[J]:Threat[M.Ward];
            const V Line=(M.LastKnown-Y.At).GetSafeNormal();
            const int Friends=Nearby(J,R.GroupM);
            // A pursuit leaves the herd behind. Care and courage can outweigh that risk.
            const bool Taken=Y.Grip>=0&&Threat[J]==Y.Grip;
            const FFaunaOffer Offers[]={
                {EFaunaAct::Guard,Souls.Worth(EFaunaAct::Guard,FMath::Min(2,Friends)*R.CompanyBonus-
                    int(R.InjuryCost*(1.-M.Body.Stamina))-int(R.PackRisk*M.Debt))},
                {EFaunaAct::Leave,Souls.Worth(EFaunaAct::Leave,(Chasing?R.PackRisk:0)+(Taken?R.DefenceBonus:0))}};
            const auto Held=M.Act==EAct::Shield||M.Act==EAct::Rescue?EFaunaAct::Guard:M.Act==EAct::Run?EFaunaAct::Leave:EFaunaAct::Count;
            const bool Stand=M.Body.Stamina>0&&Souls.Choose(M.Soul,Offers,Held)==EFaunaAct::Guard;
            if(Stand&&Taken&&M.Body.Walk*M.Trauma.Pace()>=GripLaw.RescueWalk){
                const auto& Carrier=Life[Y.Grip];
                Do(M,EAct::Rescue,Y.Grip);
                Move(M,Carrier.At,RunSpeed(M,R.Dash));
                if(Distance(M,Carrier)<=KickRule.Reach)BeginContact(J,Y.Grip,0.);
            }else if(Close&&Stand&&Y.Grip<0){
                if(M.Act!=EAct::Shield)++Stands;
                Do(M,EAct::Shield,DangerId);
                Move(M,Y.At+Line*R.ReachM,RunSpeed(M,R.Dash));
                M.Facing=Line;Guarded+=Dt;
            }else if(Close||Threat[J]<0){
                if(Close&&M.Act!=EAct::Run)++Withdrawals;
                Do(M,Close?EAct::Run:EAct::Regroup,DangerId);
                Move(M,M.At+(M.At-M.LastKnown).GetSafeNormal()*R.RetreatM+Crowd,Close?RunSpeed(M,LiveRange?SightLaw.FlightMps:R.Flight):R.Walk);
            }else{
                Do(M,EAct::Watch,DangerId);
                M.Facing=(M.LastKnown-M.At).GetSafeNormal();
            }
            return;
        }
        const int Patch=Browse(M);
        const bool Milk=Y.Food<(Y.Act==EAct::Nurse?R.Full:R.Hungry)&&
            M.Food>R.Hungry&&(M.Act!=EAct::Graze||M.Food>=R.Full||Patch<0);
        if(Milk)Do(M,EAct::Watch,M.Ward);
        else if(Patch>=0&&M.Food<(M.Act==EAct::Graze?R.Full:R.Hungry))Graze(J,Patch);
        else Do(M,Sleep(M)?EAct::Rest:EAct::Watch,M.Ward);
    };
    auto Follow=[&](int J){
        auto& Y=Life[J];
        auto& M=Life[Y.Mother];
        const bool SafeMother=M.Act!=EAct::Dead&&!M.Trauma.Disabled();
        if(Y.Act==EAct::Rise&&Y.Elapsed+Dt*.5<R.FirstSteps)Do(Y,EAct::Rise);
        else if(Y.Panic>0||(M.Panic>0&&Y.Alarm>0)){
            TArray<FFaunaOffer,TInlineAllocator<2>> Offers{{EFaunaAct::Bolt,Souls.Worth(EFaunaAct::Bolt,0)}};
            if(SafeMother)Offers.Add({EFaunaAct::Hide,Souls.Worth(EFaunaAct::Hide,M.Act==EAct::Shield||Y.Protector==Y.Mother?R.DefenceBonus:0)});
            const auto Held=Y.Act==EAct::Hide?EFaunaAct::Hide:Y.Act==EAct::Run?EFaunaAct::Bolt:EFaunaAct::Count;
            const bool Hide=Souls.Choose(Y.Soul,Offers,Held)==EFaunaAct::Hide;
            const V Away=(Y.At-Y.LastKnown).GetSafeNormal();
            if(Y.Act!=(Hide?EAct::Hide:EAct::Run)){if(Hide)++Hides;else ++Bolts;}
            Do(Y,Hide?EAct::Hide:EAct::Run,Hide?Y.Mother:Threat[J]);
            Move(Y,Hide?M.At+Away*R.CoverM:Y.At+Away*R.RetreatM,RunSpeed(Y,R.CalfPace)*Y.Learned);
        }else if(SafeMother&&Distance(M,Y)>R.ReachM){
            Do(Y,EAct::Follow,Y.Mother);Move(Y,M.At,(Y.Alarm>0?R.CalfPace:R.Walk)*Y.Learned);
        }else if(Y.Alarm>0)Do(Y,EAct::Watch,Y.Mother);
        else if(!M.Busy()&&M.Act==EAct::Watch&&M.Target==J&&M.Alarm<=0&&M.Food>R.Hungry&&
                Y.Food<(Y.Act==EAct::Nurse?R.Full:R.Hungry)){
            Do(Y,EAct::Nurse,Y.Mother);Y.Facing=(M.At-Y.At).GetSafeNormal();
            const double Amount=FMath::Min(M.Food,R.MilkRate*Dt);
            M.Food-=Amount;Y.Food+=Amount*R.MilkYield;Nursed+=Amount;
        }else Do(Y,Sleep(Y)?EAct::Rest:EAct::Watch,Y.Mother);
    };
    // Mothers and the herd decide first, then the young that follow them.
    for(int J=0;J<Count;J++){
        if(Hunter(J)||Life[J].Busy()||Life[J].Mother>=0)continue;
        if(Life[J].Ward>=0)Keep(J);else Roam(J);
    }
    for(int J=0;J<Count;J++){
        if(Hunter(J)||Life[J].Busy()||Life[J].Mother<0)continue;
        Follow(J);
    }
    // A defender can commit to one nearby hunter while its partner keeps moving.
    for(int I=0;I<Count;I++){
        if(!Hunter(I))continue;
        auto& W=Life[I];
        if(W.Busy()||(W.Act!=EAct::Stalk&&W.Act!=EAct::Flank)||W.Quarry<0)continue;
        auto& Prey=Life[W.Quarry];
        if(!Visible(W,Prey,Range)||Prey.Act==EAct::Dead)continue;
        const int MateId=Partner(I);
        const auto& Mate=Life[MateId];
        const bool Supported=MateId!=I&&Mate.Quarry==W.Quarry&&Distance(Mate,Prey)<R.SupportM&&
            !Mate.Trauma.Disabled()&&(Mate.Opponent==W.Quarry||Mate.Act==EAct::Stalk||Mate.Act==EAct::Flank);
        const double Gap=Distance(W,Prey);
        const int Keeper=Prey.Mother;
        if(Keeper>=0&&Life[Keeper].Act==EAct::Shield&&Threat[Keeper]==I&&Life[Keeper].Body.Stamina>0&&
            Distance(Life[Keeper],W)<=KickRule.Reach&&Distance(Life[Keeper],Prey)<R.GuardM)
            BeginContact(Keeper,I,0.);
        else if(Prey.Scale>=Foraging.DefendScale&&Gap<=KickRule.Reach&&Threat[W.Quarry]==I&&
            Prey.Body.Stamina>0&&Prey.Act!=EAct::Run)
            BeginContact(W.Quarry,I,0.);
        if(Gap>R.GuardM)continue;
        // Defenders gathered round the quarry: press on or back off, by the hunter's soul.
        const int Defenders=Prey.Local()?0:Nearby(W.Quarry,R.GroupM);
        if(Defenders>0){
            if(PressOrWithdraw(W.Soul,W.Jaw*(1.+(Supported?R.Backup:0.)),Defenders*R.AdultPower,FMath::Clamp(1.-W.Food,0.,1.))==EFaunaAct::Withdraw){
                BreakAway(W,EBreak::Crowd,Prey.At);++Repels;continue;
            }
        }
        const double Reach=Prey.Local()?SmallBiteM(W.Scale,Prey.Scale):BiteRule.Reach;
        if(Gap<=Reach&&(FacingNow(I)|(Prey.At-W.At))>=0)
            BeginContact(I,W.Quarry,FMath::Max(0.,W.Speed-Prey.Speed));
    }
    for(int I=0;I<Count;I++){
        auto& A=Life[I];
        if(A.Mother>=0&&A.Act==EAct::Rest)Slept+=Dt;
        if(A.Learned<1.&&(A.Act==EAct::Rise||A.Speed>0))A.Learned=FMath::Min(1.,A.Learned+Dt*R.LearnRate);
    }
    for(int I=0;I<Count;I++){
        auto& A=Life[I];
        if(A.Grip>=0&&A.Act!=EAct::Carry){
            const auto& W=Life[A.Grip];
            const V Forward=FacingNow(A.Grip);
            A.At=W.At+Forward*(W.Scale*Mouth.ReachM);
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
    const bool Held=A.Grip>=0&&A.Act!=EAct::Carry;
    const FVector Ground=Held?Pose(P,A.Grip).Position:D*(P.Radius()+P.Sample(D).Height);
    return {D*(Ground.Size()+(Held?Mouth.GripHeightM*Now.Life[A.Grip].Scale-Mouth.ScruffShare*A.Scale:0.)),Facing,A.Scale,A.Stride,Id,Now.Hunter(Id),A.Thrift};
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
    auto& Route=Migration->Tracks[Follow];
    // The day needs the animals' records: start this herd's life if the map
    // has not yet (a fresh map, or ranges kept off), so every animal in view
    // is an individual with a stored soul.
    Route.Life.Start(Route.Members,Route.Key);
    const auto& Residents=Route.Life;
    // Open around a living young and its mother, the youngest first.
    int YoungSlot=INDEX_NONE,MotherSlot=INDEX_NONE;
    for(int I=0;I<Residents.Elk.Num();I++){
        const auto& Child=Residents.Elk[I];
        if(!Child.Alive()||Residents.Step-Child.Born>=Pasture.AdultSteps||!Route.Present(I))continue;
        if(YoungSlot!=INDEX_NONE&&Child.Born<=Residents.Elk[YoungSlot].Born)continue;
        const int Mother=Residents.Index(false,Child.Parent);
        if(Mother!=INDEX_NONE&&Residents.Step-Residents.Elk[Mother].Born>=Pasture.AdultSteps&&Route.Present(Mother)){
            YoungSlot=I;MotherSlot=Mother;
        }
    }
    if(YoungSlot==INDEX_NONE)return false;
    if(Migration->Year<=0&&ParkedWatch&&ParkedSeed==Seed&&ParkedWorld==ActiveWorld&&ParkedWatch->Key==Migration->Tracks[Follow].Key){
        DayWatch=MoveTemp(ParkedWatch);Plot=MoveTemp(ParkedPlot);
        DayWatch->Original=SystemDays;DayWatch->Paused=true;
        AnnualView=Descending=PackView=false;
        if(Plot)Plot->Dirty=true;
        SeekFirstDay(DayWatch->Seconds);return true;
    }
    DayWatch=MakeShared<FDayWatch>();
    auto& D=*DayWatch;
    D.Original=D.Dawn=SystemDays;
    D.Period=Migration->Year>0?R.Duration/TrailLaw.SecondsPerDay:FMath::Abs(Planet.SpinHours)/24.;
    D.Up=H.D;D.Along=H.Forward;
    double Best=-DBL_MAX;
    for(int I=0;Migration->Year<=0&&I<R.SolarSamples;I++){
        const double At=SystemDays+D.Period*I/R.SolarSamples;
        const auto Sun=Aurum::Evaluate(Planet,StarMassSolar,At,Tilts[ActiveWorld]).LocalSun;
        const auto Later=Aurum::Evaluate(Planet,StarMassSolar,At+D.Period/R.SolarSamples,Tilts[ActiveWorld]).LocalSun;
        const double Score=-FMath::Abs((Sun|D.Up)-R.Sunrise)+((Later-Sun)|D.Up);
        if(Score>Best){Best=Score;D.Dawn=At;}
    }
    const bool Live=Migration->Year>0;
    D.Now.LiveRange=Live;
    D.Now.Count=0;
    AnnualView=Descending=PackView=false;
    SeekFirstDay(0);
    D.Now.Survey(*this,D.Up,D.Along);
    D.Key=Route.Key;
    const double YearDays=Poses[ActiveWorld].YearDays;
    const FVector Across=D.Up^D.Along;
    const auto LocalEast=(FVector::UpVector^D.Up).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
    const auto Wind=LocalEast.RotateAngleAxis(PrevailingWindDeg+(Planet.SpinHours<0?180.:0.),D.Up);
    D.Now.BloodField.Breeze=FVector2D(Wind|D.Along,Wind|Across)*Fluid.Breeze.Size();
    // Each entrant comes from its range record: age, bonds, body and soul.
    auto Entrant=[&](int Slot,bool Wolf){
        const auto& Animal=Wolf?Residents.Wolves[Slot]:Residents.Elk[Slot];
        FDayEntrant E;
        E.Slot=Wolf?Route.Members+Slot:Slot;E.Hunter=Wolf;E.Pack=Wolf?Slot/RangeRules.PackSize:-1;
        E.AgeSteps=Residents.Step-Animal.Born;E.Soul=Animal.Soul;E.Blood=1.-Animal.Damage;
        const auto M=Route.Member(*this,H,E.Slot);
        E.Scale=M.Scale;E.Stride=M.Stride;E.Thrift=M.Thrift;
        if(!Wolf){
            E.Body=Route.Health(Slot,D.Dawn,YearDays);
            E.Crown=M.Crowned?1.f:0.f;
            E.Food=E.AgeSteps<Pasture.AdultSteps?R.CalfFood:FMath::Lerp(R.Hungry-R.Drift,R.DamFood,double(M.Thrift));
        }else E.Food=Live?1.-Residents.Hunger(Animal):R.WolfFood;
        if(Animal.Lean)E.Food=FMath::Min(E.Food,R.Hungry/Animal.Lean);
        E.At={M.Position|D.Along,M.Position|Across};
        if(Live)E.Facing={M.Forward|D.Along,M.Forward|Across};
        return E;
    };
    // The followed young at the centre with its mother beside it.
    auto Young=Entrant(YoungSlot,false);
    const FVector2D Shift=Live?FVector2D::ZeroVector:Young.At;
    Young.At-=Shift;
    if(!Live)Young.Scale=FMath::Min(Young.Scale,R.CalfScale+(1.-R.CalfScale)*Young.AgeSteps/Pasture.AdultSteps);
    D.Now.Admit(Young);
    auto Mother=Entrant(MotherSlot,false);
    if(!Live)Mother.At=R.DamStart;
    D.Now.Admit(Mother);
    D.Now.Life[FFirstDay::Focus].Mother=FFirstDay::FocusKin;
    // Live entrants keep their trail positions. The nursery preview has
    // its own initial conditions and cannot write into a live range.
    for(int Slot=0,Placed=0;Slot<Residents.Wolves.Num()&&(Live||Placed<2);Slot++){
        const auto& W=Residents.Wolves[Slot];
        const int M=Residents.Trail.Small.Num()+Slot;
        const bool Holding=Live&&Residents.Trail.Moves.IsValidIndex(M)&&Mouth.Holding(Residents.Trail.Moves[M],Residents.Trail);
        if((!Residents.WillHunt(W)&&!Holding)||!Route.Present(Route.Members+Slot))continue;
        auto E=Entrant(Slot,true);
        if(!Live){E.At=R.Den+R.PackSpacing*Placed++;E.Facing=-E.At;}
        D.Now.Admit(E);
    }
    if(Live){
        // Bring nearby dependents of participants from their own resident
        // slots. They may flee or follow but are too young to join a hunt.
        const int Adults=D.Now.Count;
        for(int Slot=0;Slot<Residents.Wolves.Num();Slot++){
            const auto& Pup=Residents.Wolves[Slot];
            if(!Pup.Parent||Residents.Step-Pup.Born>=HuntLaw.FirstHuntSteps||!Route.Present(Route.Members+Slot))continue;
            for(int J=0;J<Adults;J++){
                const auto& Parent=D.Now.Life[J];
                if(!D.Now.Hunter(J)||Residents.Wolves[Parent.Slot-Route.Members].Id!=Pup.Parent)continue;
                auto E=Entrant(Slot,true);
                if(FVector2D::Distance(E.At,Parent.At)>R.RoamM)break;
                E.Pack=Parent.Pack;
                const int K=D.Now.Admit(E);
                D.Now.Life[K].Young=true;
                D.Now.Life[K].Mother=J;
                break;
            }
        }
    }
    if(Residents.Active()){
        double Available=Residents.Grass;
        for(auto& F:D.Now.Forage){F.Stock=FMath::Min(double(F.Stock)*Residents.Cover(),Available);Available-=F.Stock;}
    }
    TMap<int,int> DayOf;
    DayOf.Add(Residents.Elk[YoungSlot].Id,FFirstDay::Focus);
    DayOf.Add(Residents.Elk[MotherSlot].Id,FFirstDay::FocusKin);
    for(int Slot=0;Slot<Route.Members;Slot++){
        if(Slot==YoungSlot||Slot==MotherSlot||!Route.Present(Slot)||!Residents.Elk[Slot].Alive())continue;
        auto E=Entrant(Slot,false);
        E.At-=Shift;
        if((E.At-Young.At).Size()>R.RoamM||(!Live&&E.At.Size()<R.CrowdM)||D.Now.Cell(E.At).Depth>R.WadeM)continue;
        DayOf.Add(Residents.Elk[Slot].Id,D.Now.Admit(E));
    }
    // Bonds between the elk in view, from their parent ids.
    for(int I=FFirstDay::FocusKin+1;I<D.Now.Count;I++){
        auto& A=D.Now.Life[I];
        if(!A.Young||D.Now.Hunter(I))continue;
        if(const int* M=DayOf.Find(Residents.Elk[A.Slot].Parent))
            if(!D.Now.Life[*M].Young)A.Mother=*M;
    }
    if(Live){
        for(int J=0;J<D.Now.Count;++J){
            auto& Body=D.Now.Life[J];
            Body.Gut=D.Now.Hunter(J)?Residents.Wolves[Body.Slot-Route.Members].Gut:Residents.Elk[Body.Slot].Gut;
        }
        for(int I=0;I<Residents.Trail.Small.Num();I++){
            FAnimal A{};
            if(!Route.TrailMember(*this,H,I,A))continue;
            const FVector2D Point(A.Position|D.Along,A.Position|Across);
            D.Now.Include(A,I,Point,{A.Heading|D.Along,A.Heading|Across});
            auto& Local=D.Now.Life[D.Now.Count-1];
            Local.Trauma.Blood=1.-Residents.Trail.Small[I].Damage;
            Local.LimbLength=Residents.Trail.Small[I].Stride;
            Local.TrailAlarm=Residents.Trail.Small[I].Alarm;
            Local.Gut=Residents.Trail.Small[I].Gut;
            Local.Home=Residents.Trail.Small[I].Home+FVector2D(H.RearM,0.);
            if(A.Hunter)D.Now.Life[D.Now.Count-1].Young=A.Age<Web.MatureSeconds;
            if(!Residents.Trail.Small[I].Alive()){
                auto& Remains=D.Now.Life[D.Now.Count-1];
                Remains.Act=EAct::Dead;Remains.Trauma.Blood=0;
                Remains.Meat=Remains.FoodAtDeath=Remains.Food;Remains.Food=0;
            }
        }
        // Rebind a physical bite by both resident ids, independent of
        // admission order. A remembered scent alone never confers a grip.
        const auto& Trail=Residents.Trail;
        for(int I=0;I<D.Now.Count;I++){
            auto& W=D.Now.Life[I];
            if(!D.Now.Hunter(I)||W.Grip>=0||W.Act==EAct::Dead)continue;
            const int Index=W.Local()?W.PlotSlot:Trail.Small.Num()+W.Slot-Route.Members;
            if(!Trail.Moves.IsValidIndex(Index))continue;
            const auto& M=Trail.Moves[Index];
            if(!Mouth.Holding(M,Trail))continue;
            for(int J=0;J<D.Now.Count;J++){
                const auto& B=D.Now.Life[J];
                if(!B.Local()||B.PlotSlot!=M.Target||B.Slot!=M.Meal||B.Grip>=0)continue;
                GripBody(D.Now,I,J,Trail.Seconds-M.Until);
                break;
            }
        }
        // Restore the perceived point only. Fresh senses must establish identity.
        for(int J=0;J<D.Now.Count;J++){
            auto& A=D.Now.Life[J];
            const auto& Cue=A.Local()?Residents.Trail.Small[A.PlotSlot].Contact:
                D.Now.Hunter(J)?Residents.Wolves[A.Slot-Route.Members].Contact:Residents.Elk[A.Slot].Contact;
            if(!Cue.Active(Residents.Trail.Seconds)||A.Act==EAct::Dead)continue;
            A.LastKnown=FVector2D(Cue.Point)+FVector2D(H.RearM,0.);
            A.ScentS=Cue.ExpiresS-Residents.Trail.Seconds;
            if(Cue.Danger){
                if(D.Now.Hunter(J)){A.Escape=A.LastKnown;A.Panic=FMath::Min(R.FlightHoldS,A.ScentS);A.ScentS=0;}
                else A.Alarm=A.ScentS;
            }
        }
        // A young hunter recognises the same provisioner as on the trail.
        // Bind by resident id after admission because a reused slot may
        // precede its own parent and an absent body has no day index.
        for(int I=0;I<D.Now.Count;I++){
            auto& A=D.Now.Life[I];
            if(!A.Local()||!A.Young||!D.Now.Hunter(I))continue;
            const int Parent=Residents.Trail.Small[A.PlotSlot].Parent;
            for(int J=0;J<D.Now.Count;J++)if(D.Now.Life[J].Local()&&D.Now.Life[J].Slot==Parent){
                A.Mother=J;break;
            }
        }
    }else if(Plot){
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
        FHabitatSteps::Encounter(MakeArrayView(&D.Now,1),Sun|D.Up);
    }
    if(Plot&&D.Now.Grazed+D.Now.HerdGrazed!=OldGrazing)Plot->Dirty=true;
    SetDay(D.Dawn+D.Period*D.Seconds/R.Duration);
    const auto Side=D.Up^D.Along;
    const auto Centre=D.Now.Life[0].At;
    // Keep the calf in frame when its mother breaks away. Leave room for the chase.
    const auto Family=Centre+(D.Now.Life[1].At-Centre).GetClampedToMaxSize(R.RallyM)*.5;
    const auto PackCentre=D.Now.Count>FFirstDay::FirstHunter+1&&D.Now.Hunter(FFirstDay::FirstHunter+1)?
        (D.Now.Life[FFirstDay::FirstHunter].At+D.Now.Life[FFirstDay::FirstHunter+1].At)*.5:
        D.Now.Count>FFirstDay::FirstHunter&&D.Now.Hunter(FFirstDay::FirstHunter)?D.Now.Life[FFirstDay::FirstHunter].At:Centre;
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
    return FString::Printf(TEXT("%s slot %d"),Day.Hunter(Id)?TEXT("Wolf"):TEXT("Elk"),Day.Life[Id].Slot);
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
        A.Grip>=0?(A.Act==EAct::Carry?TEXT("Carrying"):TEXT("Held")):Status!=EAwareness::Clear?Awareness(Status):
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
    const TCHAR* Link=Predator&&A.Mother>=0?TEXT("With parent"):Predator&&A.Ward>=0?TEXT("With dependent"):
        A.Local()?(Predator?TEXT("Solo hunter"):A.Soul[ESoulAxis::Bold]<0?TEXT("Cautious forager"):TEXT("Bold forager")):A.Mother>=0?(A.Protector>=0?TEXT("Trusts mother"):TEXT("Mother's calf")):A.Ward>=0?TEXT("Calf's mother"):Predator?
        (Day.Partner(Id)!=Id?TEXT("Packmate near"):TEXT("Hunting alone")):TEXT("Herd member");
    UI.Text(Link,L,Y+195,16,Slate);
    UI.Text(FString::Printf(TEXT("%s   %.0f%%"),Predator?TEXT("Hunt practice"):A.Mother>=0?TEXT("First steps"):TEXT("Defence"),
        100.*(!Predator&&A.Mother>=0?A.Learned:A.Practice)),Right,Y+195,16,Aqua,1);
    FString Memory=TEXT("No recent contact");
    if(A.Act==EAct::Dead)Memory=TEXT("Last record");
    else if(A.Grip>=0)Memory=FString::Printf(TEXT("%s %s    /    %.1f s"),A.Act==EAct::Carry?TEXT("Carrying"):TEXT("Held by"),*Identity(Day,A.Grip),A.Elapsed);
    else if(Status==EAwareness::Staggered)Memory=FString::Printf(TEXT("Finding footing    /    %.1f s"),Injury.Stagger);
    else if(A.Act==EAct::Creep)Memory=FString::Printf(TEXT("Stealth %.0f%%    /    Cover %.0f%%    /    Skill %.0f%%"),A.Conceal*100.,A.Brush*100.,A.Focus.Skill(EEffort::Stealth)*100.);
    else if(A.ScentS>0)Memory=FString::Printf(TEXT("Trace   /   %.1f s left"),A.ScentS);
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
        bool Hunted=false;
        for(int J=0;J<Day.Count&&!Hunted;J++)Hunted=Day.PackMember(J)&&Day.Life[J].Target==Id;
        if(!Selected&&Id>=FFirstDay::Others&&!Hunter&&!Hunted)continue;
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
            UI.Text(FString::FromInt(Day.Life[Id].Slot),X,Y-16,16,Color,.5);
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
    UI.Text(D.Now.LiveRange?FString::Printf(TEXT("Encounter   /   %.1f s"),D.Seconds):FString::Printf(TEXT("%s    /    %.0f%% of rotation %d"),(Light|D.Up)>0?TEXT("Daylight"):TEXT("Night"),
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
                const bool Night=(Light|D.Up)<R.Dark;
                const double Reach=Day.LiveRange?(Night?SightLaw.NightM:SightLaw.OpenM):(Night?R.NightM:R.WatchM);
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
        const TCHAR* Cue=Lead.Seen?TEXT("Sight"):Lead.Heard?TEXT("Sound"):Lead.Trace>0?TEXT("Last contact"):Lead.ScentS>0?TEXT("Tracking"):TEXT("Searching");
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
        case EAct::Held: Act=TEXT("Carried");Intent=A.Grip==A.Mother?TEXT("With parent"):TEXT("Struggling to break free");break;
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
        default:if(I&&!Day.Alive())Intent=TEXT("The calf is gone");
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
        const TCHAR* Nature=A.Soul[ESoulAxis::Bold]>=0?TEXT("Bold"):TEXT("Cautious");
        const TCHAR* Bond=I?(A.Soul[ESoulAxis::Good]>=0?TEXT("Protective"):TEXT("Self-preserving")):
            (A.Soul[ESoulAxis::Law]>=0?TEXT("Stays close"):TEXT("Independent"));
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
    for(int I=FFirstDay::FirstHunter;I<FFirstDay::Others&&I<Day.Count;I++){
        if(!Day.PackMember(I))continue;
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
    if(!CleanView)UI.Dock({{TEXT("Space"),Turns>=D.Days?(D.Now.LiveRange?TEXT("Continue"):TEXT("Replay")):D.Paused?TEXT("Resume"):TEXT("Pause")},
        {TEXT("L"),TEXT("Lineage")},{TEXT("W"),TEXT("Ward")},{TEXT("V"),TEXT("Souls")},{TEXT("P"),D.TrackHunt?TEXT("Family"):TEXT("Hunt")},{TEXT("J"),TEXT("Journal")},{TEXT("Tab"),TEXT("Next")},{TEXT("F1"),TEXT("Senses")},{TEXT("Left"),TEXT("Earlier")},{Turns>=D.Days?TEXT("N"):TEXT("Right"),Turns>=D.Days?(D.Now.LiveRange?TEXT("Continue"):TEXT("Next day")):TEXT("Later")},{TEXT("Home"),TEXT("Birth")},{TEXT("Esc"),TEXT("Herd")}});
}
