#include "Genesis.h"
#include "Mouth.h"
#include "TrailHabitat.h"
#include "Diet.h"

namespace Biosphere
{
static EFaunaKind TrailKind(bool Hunter){return Hunter?EFaunaKind::SmallHunter:EFaunaKind::SmallPrey;}
static double PackBuild(const FRangeLife& L,int J)
{
    return FMath::Lerp(FamilyRules.CalfScale,1.,FMath::Min(1.,double(L.Step-L.Wolves[J].Born)/Pasture.AdultSteps));
}
static double TrailSize(const FTrailAnimal& A,int Step)
{
    // Reuse an empty body for scale. Constructing one per candidate
    // would roll a fresh founder soul that the resident never uses.
    static const FAnimal Empty{};
    auto Body=Empty;
    Body.Hunter=A.Hunter;Body.Trait=A.Trait;
    Body.Age=Web.MatureSeconds*FMath::Clamp(float(Step-A.Born)/TrailLaw.MatureSteps,0.f,1.f);
    return EncounterScale(Body);
}
static double Burst(double Pace,const FRangeAnimal& A)
{
    const double Condition=(1.-A.Damage)/DietLaw.Load(A.Gut);
    return (Pace-OpenGait.AccelerationLoss(Pace))*Condition;
}
static FVector2D Ground(FVector2D Point)
{
    const double Half=RangeRules.TrailWidthM*.5;
    return {FMath::Clamp(Point.X,-TrailLaw.RearM,TrailLaw.FrontM),FMath::Clamp(Point.Y,-Half,Half)};
}
static FVector2D Clearing(FRandomStream& Dice)
{
    return {Dice.FRandRange(-TrailLaw.RearM,TrailLaw.FrontM),
        Dice.FRandRange(-RangeRules.TrailWidthM*.5,RangeRules.TrailWidthM*.5)};
}
void FTrail::Settle(uint32 Key,int Step)
{
    FRandomStream Dice(Key^0x281a75edu);
    FRandomStream Sites(Key^uint32(Step)*0x9e3779b9u^0x755edcd7u);
    for(int I=0;I<TrailLaw.Places;I++){
        auto& A=Small.AddDefaulted_GetRef();
        A.Hunter=I<TrailLaw.Places/Web.PreyPerFox;
        A.Id=Next++;A.Born=Step-TrailLaw.MatureSteps;A.Male=Dice.FRand()<Pasture.MaleShare;
        A.Food=A.Hunter?Web.FoxStart:Web.HareStart;
        A.Gut=DietLaw.Founder(Key^A.Id,A.Hunter);
        A.Trait=FounderBuild(Key^A.Id);A.Marks=FounderMarks(Key^A.Id);
        A.Stride=FounderBuild(Key^A.Id^0xc1279badu);
        A.Home=Clearing(Sites);
        A.Soul=FFaunaSouls::Shared().Founder(TrailKind(A.Hunter),Dice);
    }
}
static void AimBurst(FTrailMove& M,const FTrailMove& B,double Pace,double Body,double Size)
{
    const auto& N=NurseryLaw;
    // The quarry fits through openings along its own escape route.
    // Broader pursuers lose speed following it through sheltered margins.
    const double Screen=FMath::Max(0.,-TrailHabitat.Exposure(TrailHabitat.Patch(B.Start)));
    Pace/=1.+TrailHabitat.BrushDrag*Screen*FMath::Max(0.,Body-Size);
    const double Delay=FMath::Max(0.,B.StartS-M.StartS);
    const FVector2D Lead=B.StartS<=M.StartS?B.Velocity*N.LeadS:FVector2D::ZeroVector;
    M.Velocity=(B.Start+Lead-M.Start).GetSafeNormal()*Pace;
    const auto Ray=B.Start-M.Start-M.Velocity*Delay;
    const auto Closing=M.Velocity-B.Velocity;
    const double Reach=SmallBiteM(Body,Size);
    const double A=Closing.SizeSquared(),Dot=Closing|Ray,C=Ray.SizeSquared()-FMath::Square(Reach);
    const double Disc=Dot*Dot-A*C;
    const double Stop=M.StartS+N.WindS;
    M.Until=Stop;
    if(C<=0)M.Until=B.StartS+BiteRule.Windup;
    else if(Disc>=0&&Dot>0&&A>UE_SMALL_NUMBER)
        M.Until=B.StartS+(Dot-FMath::Sqrt(Disc))/A+BiteRule.Windup;
    M.Until=FMath::Min(Stop,M.Until);
}
static double BreakContactM(double Pace,double Alert,double Gap);
// Sample the next feeding ground once per grazing interval. Positions are
// relative to the moving herd. No observer, clock rate or render detail here.
void FTrail::Begin(const FRangeLife& L,uint32 Key)
{
    const auto& N=NurseryLaw;
    const int Count=Small.Num();
    FRandomStream Dice(Key^uint32(L.Step)*0x9e3779b9u^0x4af891d3u);
    Approaches.Reset();Scanned=false;
    Moves.Reset();Moves.AddDefaulted(Count+L.Wolves.Num());
    TArray<double,TInlineAllocator<96>> Size;Size.SetNumUninitialized(Count);
    struct FShelter{double Sight2,Screen,Alert;};
    TArray<FShelter,TInlineAllocator<96>> Shelter;
    Shelter.SetNumUninitialized(Count);
    for(int I=0;I<Count;I++){
        const auto& A=Small[I];
        if(!A.Alive())continue;
        auto& M=Moves[I];M.Id=A.Id;
        M.Start=A.Placed?FVector2D(A.Foot):A.Home;
        Size[I]=TrailSize(A,L.Step);
        const double Edge=FMath::Max(0.,-TrailHabitat.Exposure(TrailHabitat.Patch(M.Start)));
        const double Screen=TrailHabitat.EdgeScreen*Edge;
        Shelter[I]={FMath::Square(N.WatchM*(1.-Screen)),Screen,SmallAlert(A.Soul,A.Alarm)};
    }
    for(int J=0;J<L.Wolves.Num();J++)if(L.Wolves[J].Alive()){
        auto& M=Moves[Count+J];
        const auto& W=L.Wolves[J];
        M.Id=W.Id;
        // Initial group habitat is independent of current appetite and hunt choice.
        M.Start=W.Placed?FVector2D(W.Foot):FVector2D(-Dice.FRandRange(N.AlertM,TrailLaw.PackReachM),
            Dice.FRandRange(-TrailLaw.PackSpreadM,TrailLaw.PackSpreadM));
    }
    // Resolve alarm first. A small hunter that must evade a larger
    // predator cannot spend the same wind pursuing a grazer.
    auto Flight=[&](int J,FVector2D Ray,double When){
        auto& B=Moves[J];
        const auto& Prey=Small[J];
        B.Velocity=Ray.GetSafeNormal()*Burst(SmallSprint(Size[J],Prey.Hunter,Prey.Stride),Prey);
        B.StartS=When;B.Fleeing=true;B.Target=INDEX_NONE;
    };
    auto Search=[&](int I,double Body,double Food,double Pace){
        auto& M=Moves[I];
        const double Reach=I<Count?N.WatchM:TrailLaw.SearchM;
        const double SightScale=FMath::Square(Reach/N.WatchM);
        // Decline a negative offer just as on a passing encounter.
        double Best=0.;
        for(int J=0;J<Count;J++){
            auto& B=Moves[J];
            if(!B.Id||I==J)continue;
            const auto Ray=B.Start-M.Start;
            const double Distance2=Ray.SizeSquared();
            if(Distance2>Reach*Reach)continue;
            if(I<Count&&Small[J].Parent==M.Id&&L.Step-Small[J].Born<TrailLaw.MatureSteps)continue;
            const double Jaw=Small[J].Hunter?Foraging.FoxJaw:0.;
            if(!CanTake(Body,Size[J],Jaw))continue;
            const double D=FMath::Sqrt(Distance2);
            if(D<Shelter[J].Alert&&
                (D<=HearingDistance(Pace)||InSightArc(D,-Ray.X,Foraging.SmallArc))&&
                (!B.Fleeing||D<B.Until)){
                Flight(J,Ray,0.);B.Until=D;
            }
            // The listener hears the quarry, not the marching herd. A still
            // animal under cover gives away no footsteps until it bolts.
            if((Distance2>Shelter[J].Sight2*SightScale||!InSightArc(D,Ray.X,N.WolfArc))&&
                (!B.Fleeing||D>HearingDistance(B.Velocity.Size(),Shelter[J].Screen)))continue;
            const double Score=MealScore(Food,N.Meat*Size[J]+Small[J].Food,D,Size[J],Jaw,1.-Small[J].Damage);
            if(Score>Best){Best=Score;M.Target=J;}
        }
    };
    for(int J=0;J<L.Wolves.Num();J++)if(L.Wolves[J].Alive()&&L.WillHunt(L.Wolves[J])){
        const auto& W=L.Wolves[J];
        Search(Count+J,PackBuild(L,J),1.-L.Hunger(W),Burst(TrailLaw.TrailBurstMps,W));
    }
    auto Speed=[&](int I){
        return I<Count?Burst(SmallSprint(Size[I],true,Small[I].Stride),Small[I]):Burst(TrailLaw.TrailBurstMps,L.Wolves[I-Count]);
    };
    for(int I=0;I<Count;I++){
        const auto& A=Small[I];
        if(A.Alive()&&A.Hunter&&!Moves[I].Fleeing&&L.Step-A.Born>=TrailLaw.MatureSteps&&
            ChoosesHunt(A.Soul,FMath::Max(0.,1.-A.Food),A.Damage))
            Search(I,Size[I],A.Food,Speed(I));
    }
    // A resting target can notice the closest approach after the opening
    // survey. Find the first crossing of its alarm radius by any pursuer.
    for(int I=0;I<Moves.Num();I++){
        const int J=Moves[I].Target;
        if(J<0||Moves[J].Target>=0||Speed(I)<=0)continue;
        auto& B=Moves[J];
        if(B.Fleeing&&B.StartS==0)continue;
        const auto Ray=B.Start-Moves[I].Start;
        const double D=Ray.Size();
        const double Alert=Shelter[J].Alert;
        const double Radius=InSightArc(D,-Ray.X,Foraging.SmallArc)?Alert:FMath::Min(Alert,HearingDistance(Speed(I)));
        const double When=FMath::Max(0.,(D-Radius)/Speed(I));
        if(When<(B.Fleeing?B.StartS:N.WindS))Flight(J,Ray,When);
    }
    // A straight sprint to the anticipated position. Solve contact from
    // relative motion. Prey can outrun the pursuer or slip past its lead.
    TArray<uint8,TInlineAllocator<96>> Pursued;Pursued.SetNumZeroed(Count);
    for(const auto& M:Moves)if(M.Target>=0)Pursued[M.Target]=true;
    for(int I=0;I<Count;I++){
        auto& M=Moves[I];
        if(!M.Fleeing)continue;
        const double Gap=M.Until,SpeedMps=M.Velocity.Size();
        M.Until=Pursued[I]||SpeedMps<=0?N.WindS:BreakContactM(SpeedMps,Shelter[I].Alert,Gap)/SpeedMps;
    }
    for(int I=0;I<Moves.Num();I++){
        auto& M=Moves[I];
        if(M.Target<0)continue;
        const auto& B=Moves[M.Target];
        AimBurst(M,B,Speed(I),I<Count?Size[I]:PackBuild(L,I-Count),Size[M.Target]);
    }
    // Animals outside the chase walk to a remembered patch or explore
    // towards home. Never change an already solved contact trajectory.
    for(int I=0;I<Count;I++){
        const auto& A=Small[I];
        auto& M=Moves[I];
        if(!A.Alive()||M.Fleeing||M.Target>=0||Pursued[I])continue;
        const bool Recall=A.FedStep>=0&&L.Step-A.FedStep<TrailLaw.MemorySteps&&!A.Alarm;
        auto Goal=Recall?A.Feeding:A.Home;
        if(A.Mentor&&L.Step-A.Born<TrailLaw.MatureSteps){
            const int J=Small.IndexOfByPredicate([&](const auto& B){return B.Id==A.Mentor;});
            if(J>=0&&FVector2D::DistSquared(M.Start,Moves[J].Start)<=FMath::Square(N.WatchM))
                Goal=Moves[J].Start;
        }
        const auto Ray=Goal-M.Start;
        const double Pace=FMath::Min(double(Web.HareSpeedMps),SmallSprint(Size[I],A.Hunter,A.Stride))*(1.-A.Damage);
        if(Pace<=0||Ray.IsNearlyZero())continue;
        M.Velocity=Ray.GetSafeNormal()*Pace;
        M.Until=FMath::Min(N.WindS,Ray.Size()/Pace);
        M.Returning=Recall&&Goal==A.Feeding;
    }
}

// Debit only what fits. The rest stays on the dead individual until decay.
static float EatRemains(FFeedingLedger& Ledger,FTrailAnimal& Eater,FTrailAnimal& Body,FVector2D At,int Step)
{
    const float Efficiency=Web.FoxEfficiency*DietLaw.Efficiency(Eater.Gut,true);
    if(Efficiency<=0)return 0;
    const float Take=FMath::Min(Body.Food,(1.f-Eater.Food)/Efficiency);
    if(Take<=0)return 0;
    Body.Food-=Take;
    const float Gain=DietLaw.Eat(Eater.Gut,true,Take)*Web.FoxEfficiency;
    Eater.Food+=Gain;
    if(Eater.Hunter)Ledger.Meat+=Gain;
    Eater.Feeding=Ground(At);Eater.FedStep=Step;
    return Take;
}

void FTrail::Resolve(FRangeLife& L,double At,int I,bool Feed)
{
    auto& M=Moves[I];
    if(M.Target==INDEX_NONE)return;
    auto& A=Small[M.Target];auto& B=Moves[M.Target];
    const bool Pack=I>=Small.Num();
    if(!M.Id||M.Id!=(Pack?L.Wolves[I-Small.Num()].Id:Small[I].Id)){
        if(Mouth.Holding(M,*this))M.Meal=0;
        return;
    }
    if(Feed){
        if(!Pack&&(M.StartS==HuntEndS||M.StartS==RecoveryS)){
            if(A.Alive()||A.Food<=0||FVector2D::Distance(M.At(At),B.At(At))>UE_KINDA_SMALL_NUMBER)return;
            const float Taken=EatRemains(HunterFood,Small[I],A,B.At(At),L.Step);
            if(Taken>0&&Small[I].Hunter)++HunterFood.Scavenges;
            if(Taken>0){M.Fed=true;Scavenged+=Taken;++Scavenges;HunterFood.LaterMeals+=At>RecoveryS;}
            return;
        }
        if(!M.Meal||M.Meal!=B.Id||A.Alive()||A.Food<=0)return;
        if(Pack){
            // One handling window buys the same intake as the close encounter.
            // Leave the balance on this body for any arriving scavenger.
            const float Taken=FMath::Min(A.Food,float(NurseryLaw.FeedRate*NurseryLaw.Jaw*Web.FeedDelayS));
            A.Food-=Taken;
            const double Share=Taken*Web.FoxEfficiency*TrailLaw.MeatShare;
            PackMeals+=Share;L.LocalFood+=Share;
            M.Fed=true;
        }else M.Fed=EatRemains(HunterFood,Small[I],A,B.Start,L.Step)>0;
        HunterFood.LaterMeals+=M.Fed&&At>RecoveryS;
        return;
    }
    if(!A.Alive()||A.Id!=B.Id)return;
    const double Hit=M.Until;
    // The attacker's windup gives a fleeing animal time to break contact.
    const auto Point=M.At(Hit);
    const double Build=Pack?PackBuild(L,I-Small.Num()):TrailSize(Small[I],L.Step);
    const double Size=TrailSize(A,L.Step);
    if((Point-B.At(Hit)).Size()>SmallBiteM(Build,Size)+UE_KINDA_SMALL_NUMBER)return;
    if(!M.Meal){
        // Claim the living prey, not its calories. If the victim was itself
        // holding something, its own jaw opens and its pending bite lapses.
        for(auto& Rival:Moves)if(&Rival!=&M&&Rival.Target==M.Target&&Rival.Until>=Hit){
            Rival.Until=Hit;Rival.Target=INDEX_NONE;
        }
        M.Meal=A.Id;
        const auto GroundPoint=B.At(Hit);
        B.TravelledM=TrailDistance(B,Hit);
        B.Start=GroundPoint;B.Velocity=FVector2D::ZeroVector;B.TravelMps=0;
        B.StartS=B.Until=Hit>=TrailEndS?Hit:0.;
        B.Target=INDEX_NONE;B.Meal=0;
        B.DepartS=Hit; // time the body stopped on this patch of ground
        return;
    }
    if(M.Meal!=A.Id||At<Hit+Mouth.PressureS())return;
    const auto& Hunter=Pack?L.Wolves[I-Small.Num()]:static_cast<const FRangeAnimal&>(Small[I]);
    const double Load=Mouth.Load(Build,Pack?NurseryLaw.Jaw:Foraging.FoxJaw,1.-Hunter.Damage,Size);
    const double Struggle=GripLaw.StrugglePerS*(At-Hit)*Load*(1.-A.Damage);
    if(Struggle>=1.||Hunter.Damage>=1.){
        M.Meal=0;M.Target=INDEX_NONE;
        return;
    }
    HunterFood.LaterKills+=At>RecoveryS;
    if(Pack)++PackKills;
    else{++OtherKills;++HunterFood.Kills;}
    if(A.Hunter){
        const bool Young=L.Step-A.Born<TrailLaw.MatureSteps;
        HunterFood.YoungKills+=Young;
        if(Pack){++HunterFood.ByPack;HunterFood.YoungByPack+=Young;}
        else if(M.Id==A.Parent){++HunterFood.ByParent;HunterFood.ByCaregiver+=Young;}
        else ++HunterFood.ByRival;
    }
    A.Food+=float(NurseryLaw.Meat*Size);
    A.Id=0;
}

// A feeding leg consists of rest, steady travel, then rest. Only the start
// of a sensory crossing wakes the pair. The prediction is not knowledge.
struct FForageLeg
{
    FVector2D Start,End,Velocity;
    double Depart,Arrival;
    FForageLeg(const FTrailMove& M,double Open)
    {
        Start=M.At(Open);
        End=M.TravelMps>0?M.Destination:Start;
        Depart=M.DepartS;
        const auto Delta=End-Start;
        const double Duration=M.TravelMps>0?Delta.Size()/M.TravelMps:0.;
        Velocity=Duration>0?Delta/Duration:FVector2D::ZeroVector;
        Arrival=Depart+Duration;
    }
    FVector2D At(double S)const{return S<=Depart?Start:S>=Arrival?End:Start+Velocity*(S-Depart);}
    double Entry(const FForageLeg& Other,double Radius,double Open)const
    {
        if(FMath::Min(Start.X,End.X)>FMath::Max(Other.Start.X,Other.End.X)+Radius||
           FMath::Min(Other.Start.X,Other.End.X)>FMath::Max(Start.X,End.X)+Radius||
           FMath::Min(Start.Y,End.Y)>FMath::Max(Other.Start.Y,Other.End.Y)+Radius||
           FMath::Min(Other.Start.Y,Other.End.Y)>FMath::Max(Start.Y,End.Y)+Radius)return 0.;
        double Times[]={Depart,Arrival,Other.Depart,Other.Arrival};
        // Two ordered pairs. Merge their breakpoints before the quadratic.
        if(Times[0]>Times[2])Swap(Times[0],Times[2]);
        if(Times[1]>Times[3])Swap(Times[1],Times[3]);
        if(Times[1]>Times[2])Swap(Times[1],Times[2]);
        const double R2=FMath::Square(Radius);
        double Begin=Open;
        auto Ray=Other.Start-Start;
        for(double S:Times){
            if(S<=Begin)continue;
            const auto Next=Other.At(S)-At(S);
            const auto Delta=Next-Ray;
            const double Dot=-(Ray|Delta);
            if(Dot>0){
                const double C=Ray.SizeSquared()-R2;
                if(C<=0)return Begin;
                const double D=Dot*Dot-Delta.SizeSquared()*C;
                if(D>=0){
                    const double T=C/(Dot+FMath::Sqrt(D));
                    if(T<=1.)return Begin+T*(S-Begin);
                }
            }
            Ray=Next;Begin=S;
        }
        return 0.;
    }
};

static double BreakContactM(double Pace,double Alert,double Gap)
{
    return FMath::Min(Pace*NurseryLaw.WindS,Alert+NurseryLaw.RetreatM-Gap);
}
static void CloseLeg(FTrail& T,int I,FVector2D Point,double Now)
{
    auto& M=T.Moves[I];
    const double Travel=TrailDistance(M,Now);
    if(I<T.Small.Num()){
        auto& A=T.Small[I];
        if(M.Returning&&FVector2D::DistSquared(Point,A.Feeding)<=FMath::Square(Habit.PersonalSpaceM))++T.Returns;
        const double Cost=M.Fleeing&&M.DepartS==SearchEndS&&M.Until==0?
            FVector2D::Distance(M.Start,Point):M.MovingS(Now)*M.Velocity.Size();
        A.Food=FMath::Max(0.f,A.Food-float(Cost*TrailLaw.EffortPerM));
    }
    const int Id=M.Id;
    const bool Fed=M.Fed,Alert=M.Alarmed||M.Fleeing;
    M=FTrailMove{};M.Id=Id;M.Start=Point;
    M.Fed=Fed;M.Alarmed=Alert;M.TravelledM=Travel;
}

// All scavengers see the same unclaimed food. Arrival and handling, not
// iteration order, determine who can take a bite.
static bool SeekRemains(FTrail& T,int I,TConstArrayView<int> Remains,double Open,double End)
{
    auto& M=T.Moves[I];
    const auto& A=T.Small[I];
    if(!A.Alive()||A.Food>=Web.Sated||M.Fleeing||M.Meal||M.Fed)return false;
    const auto Here=M.At(Open);
    int Best=INDEX_NONE;
    double Distance=FMath::Square(TrailLaw.RoamM);
    for(int J:Remains){
        const double D=FVector2D::DistSquared(Here,T.Moves[J].At(Open));
        if(D<Distance){Best=J;Distance=D;}
    }
    if(Best<0||(!A.Hunter&&!DietLaw.TryFood(A,true)))return false;
    const double Pace=Web.HareSpeedMps*(1.-A.Damage);
    if(Pace<=0)return false;
    const double Arrival=Open+FMath::Sqrt(Distance)/Pace;
    if(Arrival+Web.FeedDelayS>End)return false;
    CloseLeg(T,I,Here,Open);
    M.StartS=Open;M.Until=Arrival;M.Target=Best;
    M.Velocity=(T.Moves[Best].At(Open)-Here).GetSafeNormal()*Pace;
    if(A.Hunter)++T.HunterFood.Trips;
    return true;
}

// A bolt interrupts a trip, not the rest of the month. After the hunt,
// households can regroup at remembered ground. Reserves determine when a
// body can afford to wait and how much of the interval remains to search.
void FTrail::ResumeFeeding(FRangeLife& L,uint32 Key)
{
    if(Seconds>=IntervalS)return;
    Scanned=false;Approaches.Reset();
    const int Count=Small.Num();
    TArray<int,TInlineAllocator<16>> Remains;
    int Signs[FTrailHabitat::Patches]{};
    TArray<uint8,TInlineAllocator<96>> Family;Family.SetNumZeroed(Count);
    for(int I=0;I<Count;I++){
        const auto& A=Small[I];
        if(!A.Alive()){
            if(A.Food>0)Remains.Add(I);
            continue;
        }
        if(!A.Hunter&&A.FedStep>=0&&L.Step-A.FedStep<TrailLaw.MemorySteps)
            ++Signs[TrailHabitat.Patch(A.Feeding)];
        if(A.Parent&&L.Step-A.Born<TrailLaw.MatureSteps){
            Family[I]=1;
            const int J=Small.IndexOfByPredicate([&](const auto& B){return B.Id==A.Parent;});
            if(J>=0)Family[J]=1;
        }
    }
    const auto& Law=TrailLaw;
    for(int I=0;I<Moves.Num();I++){
        auto& M=Moves[I];
        const bool Pack=I>=Count;
        auto& A=Pack?L.Wolves[I-Count]:static_cast<FRangeAnimal&>(Small[I]);
        if(!A.Alive()||A.Id!=M.Id)continue;
        if(Seconds>RecoveryS&&(M.TravelMps>0||M.StartS>=RecoveryS))continue;
        const auto Here=M.At(Seconds);
        if(Pack)A.Gut.Water=FMath::Max(0.f,A.Gut.Water-float(M.MovingS(Seconds)*M.Velocity.Size()*Law.EffortPerM));
        CloseLeg(*this,I,Here,Seconds);
        if(!Pack&&Seconds==RecoveryS&&!Remains.IsEmpty()&&SeekRemains(*this,I,Remains,Seconds,IntervalS))continue;
        const double Reserve=FMath::Clamp(Pack?1.-L.Hunger(A):double(Small[I].Food/Web.Sated),0.,1.);
        const bool Hungry=Pack?L.WillHunt(A)&&!M.Fed:Reserve<1.;
        const bool Regroup=!Pack&&Family[I];
        if(!Hungry&&!Regroup&&!M.Alarmed)continue;
        // After an initial search, pursue fresh local evidence. Without a
        // lead, stay with the herd or return to remembered feeding ground.
        const bool Danger=M.Alarmed&&A.Contact.Danger;
        const FVector2D Away=Here-FVector2D(A.Contact.Point);
        auto Safe=[&](FVector2D Site){return !Danger||((Site-Here)|Away)>=0.;};
        if(Pack)M.Destination=Here;
        else{
            const auto& B=Small[I];
            const bool Recall=B.FedStep>=0&&L.Step-B.FedStep<Law.MemorySteps&&!M.Alarmed;
            M.Destination=Ground(Regroup||!Recall?B.Home:B.Feeding);
            if(!Safe(M.Destination))M.Destination=Here;
            M.Returning=Recall&&M.Destination==B.Feeding;
        }
        if(Hungry&&(Pack||Small[I].Hunter)&&!Regroup&&!M.Fed){
            double Best=0.;
            for(int P=0;P<TrailHabitat.Patches;P++){
                if(!Signs[P])continue;
                const auto Site=TrailHabitat.Centre(P);
                const double D2=FVector2D::DistSquared(Here,Site);
                if(D2>=FMath::Square(NurseryLaw.WatchM)||!Safe(Site))continue;
                const double Value=Signs[P]*(1.-D2/FMath::Square(NurseryLaw.WatchM));
                if(Value>Best){Best=Value;M.Destination=Site;M.Returning=false;}
            }
        }
        const double Distance=FVector2D::Distance(Here,M.Destination);
        const double Pace=(Pack?Law.StalkMps:Law.ForageMps)*(1.-A.Damage);
        if(Distance<=UE_KINDA_SMALL_NUMBER||Pace<=0){M.Returning=false;continue;}
        const double Slack=FMath::Max(0.,IntervalS-Seconds-Distance/Pace-HuntEndS);
        M.DepartS=Seconds+Slack*Reserve;
        M.TravelMps=Pace;
    }
}

void FTrail::Crossings(FRangeLife& L,double To)
{
    // The cache contains only consequences of the existing trajectories.
    // A restored save derives exactly the unprocessed suffix from the legs.
    const bool Later=Seconds>=RecoveryS;
    const double Open=Later?RecoveryS:TrailEndS;
    const double End=Later?IntervalS:SearchEndS;
    constexpr int Strike=-3,Pressure=-2,Handle=-1;
    const auto& N=NurseryLaw;
    const int Count=Small.Num();
    auto Earlier=[](const FApproach& A,const FApproach& B){
        if(A.At!=B.At)return A.At<B.At;
        if(A.Hunter!=B.Hunter)return A.Hunter<B.Hunter;
        return A.Prey<B.Prey;
    };
    auto Schedule=[&](int I){
        const auto& M=Moves[I];
        if(M.StartS!=RecoveryS&&M.Until>Seconds)Approaches.HeapPush(FApproach{M.Until,I,Strike},Earlier);
        if(M.StartS!=RecoveryS&&M.Until+Mouth.PressureS()>Seconds&&(M.Until>Seconds||M.Meal))
            Approaches.HeapPush(FApproach{M.Until+Mouth.PressureS(),I,Pressure},Earlier);
        if(M.Until+Web.FeedDelayS>Seconds)
            Approaches.HeapPush(FApproach{M.Until+Web.FeedDelayS,I,Handle},Earlier);
    };
    if(!Scanned){
        Scanned=true;
        TArray<FForageLeg,TInlineAllocator<96>> Legs;
        TArray<double,TInlineAllocator<96>> Sizes,Alerts;
        Sizes.SetNumZeroed(Count);Alerts.SetNumZeroed(Count);
        for(int J=0;J<Moves.Num();J++){
            const auto& M=Moves[J];
            Legs.Emplace(M,Open);
            if(M.StartS>=TrailEndS&&M.Target>=0)Schedule(J);
            if(J<Count&&Small[J].Alive()&&M.StartS<TrailEndS){
                Sizes[J]=TrailSize(Small[J],L.Step);
                Alerts[J]=SmallAlert(Small[J].Soul,Small[J].Alarm);
            }
        }
        for(int I=0;I<Moves.Num();I++){
            if(Moves[I].StartS>=TrailEndS||(!Later&&!Moves[I].TravelMps))continue;
            const bool Pack=I>=Count;
            if(Pack){
                const auto& W=L.Wolves[I-Count];
                if(!W.Alive()||L.Step-W.Born<HuntLaw.FirstHuntSteps)continue;
            }else if(!Small[I].Alive()||!Small[I].Hunter||L.Step-Small[I].Born<TrailLaw.MatureSteps)continue;
            const double Size=Pack?PackBuild(L,I-Count):Sizes[I];
            for(int J=0;J<Count;J++){
                if((!Moves[I].TravelMps&&!Moves[J].TravelMps)||!Sizes[J]||I==J||!CanTake(Size,Sizes[J],Small[J].Hunter?Foraging.FoxJaw:0.))continue;
                if(!Pack&&Small[J].Parent==Small[I].Id&&L.Step-Small[J].Born<TrailLaw.MatureSteps)continue;
                const double At=Legs[I].Entry(Legs[J],Alerts[J],Open);
                if(At>Seconds&&At+HuntEndS<End)
                    Approaches.HeapPush(FApproach{At,I,J},Earlier);
            }
        }
    }
    while(!Approaches.IsEmpty()&&Approaches.HeapTop().At<=To){
        FApproach E;
        Approaches.HeapPop(E,Earlier,EAllowShrinking::No);
        const int I=E.Hunter,J=E.Prey;
        auto& M=Moves[I];
        if(J<0){
            if(J!=Pressure||M.Meal)Resolve(L,E.At,I,J==Handle);
            continue;
        }
        auto& B=Moves[J];
        const bool Pack=I>=Count;
        if(M.StartS>=TrailEndS||B.StartS>=TrailEndS||!Small[J].Alive())continue;
        auto& Hunter=Pack?L.Wolves[I-Count]:static_cast<FRangeAnimal&>(Small[I]);
        if(!Hunter.Alive()||Hunter.Id!=M.Id||Small[J].Id!=B.Id)continue;
        const auto Here=M.At(E.At),There=B.At(E.At),Ray=There-Here;
        const auto HuntPace=M.Pace(E.At),PreyPace=B.Pace(E.At);
        const double Gap=Ray.Size();
        auto Detect=[&](FVector2D Motion,FVector2D Delta,FVector2D Target,FVector2D Noise,double Arc){
            const auto Forward=Motion.IsNearlyZero()?FVector2D(1.,0.):Motion.GetSafeNormal();
            const double Cover=TrailHabitat.EdgeScreen*FMath::Max(0.,-TrailHabitat.Exposure(TrailHabitat.Patch(Target)));
            return (Gap<=N.WatchM*(1.-Cover)&&InSightArc(Gap,Delta|Forward,Arc))||Gap<=HearingDistance(Noise.Size(),Cover);
        };
        const auto& Prey=Small[J];
        const double Size=TrailSize(Prey,L.Step);
        const bool Saw=Detect(HuntPace,Ray,There,PreyPace,N.WolfArc);
        // An incidental contact is an offer, not an order. An armed rival
        // costs more to challenge, especially when a meal is already banked.
        const double Hunger=Pack?L.Hunger(Hunter):FMath::Max(0.,1.-Small[I].Food);
        const double Jaw=Prey.Hunter?Foraging.FoxJaw:0.;
        const double Build=Pack?PackBuild(L,I-Count):TrailSize(Small[I],L.Step);
        const bool Hunt=Saw&&!M.Meal&&!M.Fed&&MealScore(1.-Hunger,N.Meat*Size,Gap,Size,Jaw)>0.&&
            ChoosesHunt(Hunter.Soul,Hunger,Hunter.Damage);
        const double Pace=Burst(Pack?TrailLaw.TrailBurstMps:SmallSprint(Build,true,Small[I].Stride),Hunter);
        if(Saw)Hunter.Contact.Remember(There,E.At+N.TraceS,false);
        const bool Alert=Detect(PreyPace,-Ray,Here,Hunt?Ray.GetSafeNormal()*Pace:HuntPace,Foraging.SmallArc);
        if(!Alert&&!Hunt)continue;
        CloseLeg(*this,J,There,E.At);
        B.Until=B.StartS=E.At;
        if(Alert){
            Small[J].Contact.Remember(Here,E.At+N.SafeS,true);
            B.Fleeing=true;
            B.Velocity=Ray.GetSafeNormal()*Burst(SmallSprint(Size,Prey.Hunter,Prey.Stride),Prey);
            // A passing animal need only clear the danger. Running flat out
            // after a single sighting can spend a whole meal for no pursuit.
            const double Speed=B.Velocity.Size();
            if(Speed>0)B.Until+=Hunt?N.WindS:BreakContactM(Speed,SmallAlert(Prey.Soul,Prey.Alarm),Gap)/Speed;
        }else{
            B.Velocity=PreyPace;
            B.Until+=N.WindS;
        }
        if(!Hunt)continue;
        if(Pack)Hunter.Gut.Water=FMath::Max(0.f,Hunter.Gut.Water-float(M.MovingS(E.At)*M.Velocity.Size()*TrailLaw.EffortPerM));
        CloseLeg(*this,I,Here,E.At);
        M.Target=J;M.StartS=E.At;
        if(!Pack)++HunterFood.Targets;
        HunterFood.LaterHunts+=Later;
        AimBurst(M,B,Pace,Build,Size);
        // Once the escaping gait is evident, break off a losing race.
        // The quarry runs on through the same brief hold as in local flight.
        if(Alert&&Gap>SmallBiteM(Build,Size)&&
           ((M.Velocity-B.Velocity)|Ray)<=0.){
            M.Until=E.At+N.TraceS;
            B.Until=FMath::Min(B.Until,M.Until+N.FlightHoldS);
        }
        Schedule(I);
    }
}

static void WatchSites(FTrail& T,const FRangeLife& L)
{
    struct FThreat{FVector2D At;double Build,Screen,Noise;int Index;};
    TArray<FThreat,TInlineAllocator<24>> Threats;
    const int Count=T.Small.Num();
    for(int I=0;I<T.Moves.Num();I++){
        const auto& M=T.Moves[I];
        if(I<Count){
            const auto& A=T.Small[I];
            if(!A.Alive()||!A.Hunter||L.Step-A.Born<TrailLaw.MatureSteps)continue;
        }else{
            const auto& W=L.Wolves[I-Count];
            if(!W.Alive()||L.Step-W.Born<HuntLaw.FirstHuntSteps)continue;
        }
        const auto At=M.At(SearchEndS);
        const double Cover=TrailHabitat.EdgeScreen*FMath::Max(0.,-TrailHabitat.Exposure(TrailHabitat.Patch(At)));
        const double Build=I<Count?TrailSize(T.Small[I],L.Step):PackBuild(L,I-Count);
        Threats.Add({At,Build,NurseryLaw.WatchM*(1.-Cover),HearingDistance(M.Pace(SearchEndS).Size(),Cover),I});
    }
    if(Threats.IsEmpty())return;
    for(int I=0;I<Count;I++){
        auto& A=T.Small[I];
        if(!A.Alive())continue;
        auto& M=T.Moves[I];
        const auto Here=M.At(SearchEndS);
        const double Radius=SmallAlert(A.Soul,A.Alarm);
        double Best=FMath::Square(Radius);
        const FThreat* Nearest=nullptr;
        double Size=0.;
        for(const auto& B:Threats){
            const auto Ray=B.At-Here;
            const double D2=Ray.SizeSquared();
            if(D2>=Best||I==B.Index)continue;
            if(B.Index<Count&&T.Small[B.Index].Id==A.Parent&&L.Step-A.Born<TrailLaw.MatureSteps)continue;
            if(!Size)Size=TrailSize(A,L.Step);
            if(!CanTake(B.Build,Size,A.Hunter?Foraging.FoxJaw:0.))continue;
            const double D=FMath::Sqrt(D2);
            if(D>B.Noise&&(D>B.Screen||!InSightArc(D,Ray.X,Foraging.SmallArc)))continue;
            Nearest=&B;Best=D2;
        }
        if(!Nearest)continue;
        const double Pace=Burst(SmallSprint(Size,A.Hunter,A.Stride),A);
        if(Pace<=0)continue;
        const auto Away=(Here-Nearest->At).GetSafeNormal();
        const double Distance=BreakContactM(Pace,Radius,FMath::Sqrt(Best));
        // Close the earlier leg before replacing it. A save during retreat
        // retains its cost and cannot earn a second return or meal.
        CloseLeg(T,I,Here,SearchEndS);
        M.Fleeing=true;
        M.DepartS=SearchEndS;M.TravelMps=Pace;
        A.Contact.Remember(Nearest->At,SearchEndS+NurseryLaw.SafeS,true);
        M.Destination=Here+(Away.IsNearlyZero()?FVector2D(1.,0.):Away)*Distance;
    }
}
void FTrail::SeekSites(FRangeLife& L,uint32 Key)
{
    if(Seconds>=SearchEndS)return;
    // Resolve the next foraging leg once. Evaluate it analytically at any
    // clock rate. No second search or redraw when the camera changes.
    FRandomStream Sites(Key^uint32(L.Step)*0xc4afb43du);
    // A feeding mark belongs to a patch. Its author can move or die
    // without revealing its new location to a tracker.
    int Signs[FTrailHabitat::Patches]{};
    for(const auto& A:Small)if(!A.Hunter&&A.FedStep>=0&&L.Step-A.FedStep<TrailLaw.MemorySteps)
        ++Signs[TrailHabitat.Patch(A.Feeding)];
    for(int I=0;I<Moves.Num();I++){
        auto& M=Moves[I];
        const bool Pack=I>=Small.Num();
        const auto& A=Pack?L.Wolves[I-Small.Num()]:static_cast<const FRangeAnimal&>(Small[I]);
        if(!A.Alive()||A.Id!=M.Id)continue;
        // Only participants had their old paths cleared on leaving the
        // detailed encounter. Keep a passing outsider on its existing leg.
        if(Seconds>TrailEndS&&(M.TravelMps>0||M.StartS>=TrailEndS))continue;
        const auto Here=M.At(Seconds);
        const double Reserve=Pack?1.-L.Hunger(A):Small[I].Food;
        // Rest time after effort depends on remaining reserves. An empty
        // animal cannot afford to wait an hour before searching again.
        const double Spent=FMath::Clamp(M.MovingS(Seconds)/NurseryLaw.WindS,0.,1.);
        M.DepartS=FMath::Min(SearchEndS,Seconds+TrailLaw.PassHours*(TrailLaw.SecondsPerDay/24.)*
            FMath::Clamp(Reserve,0.,1.)*Spent);
        if(Pack){
            const auto& W=L.Wolves[I-Small.Num()];
            const bool Seek=L.WillHunt(W);
            const double Spread=TrailLaw.PackSpreadM;
            const FVector2D Rest(-TrailLaw.PackReachM,Sites.FRandRange(-Spread,Spread));
            M.Destination=Rest;
            if(Seek){
                // Compare reachable approaches by signs, cover and travel cost.
                // No live prey position is used, even by a hungry pack.
                double Best=-DBL_MAX;
                for(const auto& Spot:{Clearing(Sites),Clearing(Sites),Ground(Here)}){
                    const int Patch=TrailHabitat.Patch(Spot);
                    const double Cover=FMath::Max(0.,-TrailHabitat.Exposure(Patch));
                    const double Score=Signs[Patch]+Cover*Caution(W.Soul)-
                        FVector2D::Distance(Spot,Here)/TrailLaw.PackReachM;
                    if(Score>Best){Best=Score;M.Destination=Spot;}
                }
            }
            M.TravelMps=TrailLaw.StalkMps*(1.-W.Damage);
        }else{
            const auto& B=Small[I];
            const double Reach=FMath::Lerp(TrailLaw.RoamM,NurseryLaw.WatchM,FMath::Clamp(1.-B.Food,0.,1.));
            const FVector2D Offset(Sites.FRandRange(-Reach,Reach),Sites.FRandRange(-Reach,Reach));
            const auto Centre=M.Fleeing?Ground(Here):B.Home;
            M.Destination=Ground(Centre+Offset.GetClampedToMaxSize(Reach));
            M.TravelMps=TrailLaw.ForageMps*(1.-B.Damage);
        }
    }
}
void FTrail::Pass(FRangeLife& L,uint32 Key,double To)
{
    if(To>TrailEndS){
        if(To<=Seconds)return;
        if(Seconds<TrailEndS)Pass(L,Key,TrailEndS);
        if(Seconds==TrailEndS)SeekSites(L,Key);
        if(Seconds<SearchEndS){
            Crossings(L,FMath::Min(To,SearchEndS));
            if(To>=SearchEndS)WatchSites(*this,L);
        }
        if(To>RecoveryS&&IntervalS>RecoveryS){
            if(Seconds<=RecoveryS){
                Seconds=RecoveryS;
                ResumeFeeding(L,Key);
            }
            Crossings(L,To);
        }
        Seconds=To;
        return;
    }
    const double End=To;
    if(End<=Seconds)return;
    if(End>HuntEndS&&Seconds<HuntEndS)Pass(L,Key,HuntEndS);
    if(Moves.IsEmpty()){
        Begin(L,Key);
        // Begin also supplies read-only previews. Only actual clock progress
        // can commit a sighting to the resident.
        for(int I=0;I<Moves.Num();I++){
            const auto& M=Moves[I];
            if(M.Target<0)continue;
            auto& A=I<Small.Num()?static_cast<FRangeAnimal&>(Small[I]):L.Wolves[I-Small.Num()];
            A.Contact.Remember(Moves[M.Target].Start,NurseryLaw.TraceS,false);
            if(I<Small.Num())++HunterFood.Targets;
        }
    }
    if(Seconds<NurseryLaw.WindS){
        for(const auto& M:Moves)if(M.Target>=0&&M.StartS<HuntEndS){
            const auto& B=Moves[M.Target];
            if(B.Fleeing&&B.StartS<=End&&(B.StartS>Seconds||Seconds==0)&&B.StartS<=M.Until){
                const auto At=M.At(B.StartS);
                if(FVector2D::DistSquared(At,B.Start)<=FMath::Square(SmallAlert(Small[M.Target].Soul,Small[M.Target].Alarm)+UE_KINDA_SMALL_NUMBER))
                    Small[M.Target].Contact.Remember(At,B.StartS+NurseryLaw.SafeS,true);
            }
        }
    }
    // Once all bites and handling have resolved, a hungry neighbour can
    // walk to a leftover carcass. Competing trips start from the same snapshot.
    if(Seconds==HuntEndS){
        TArray<int,TInlineAllocator<TrailLaw.Places>> Remains;
        for(int J=0;J<Small.Num();J++)
            if(!Small[J].Alive()&&Small[J].Food>0)Remains.Add(J);
        if(Remains.IsEmpty()){Seconds=End;return;}
        bool Travelling=false;
        for(int I=0;I<Small.Num();I++)Travelling|=SeekRemains(*this,I,Remains,HuntEndS,TrailEndS);
        if(!Travelling){Seconds=End;return;}
    }
    // Order the strike and the handling of the carcass separately. A
    // hunter removed while feeding never banks the unfinished meal.
    enum class EStage:uint8 { Strike,Pressure,Feed };
    struct FEvent{double At;int Index;EStage Stage;};
    TArray<FEvent,TInlineAllocator<64>> Events;
    for(int I=0;I<Moves.Num();I++){
        const auto& M=Moves[I];
        if(M.Target<0)continue;
        if(M.StartS<HuntEndS){
            if(M.Until>Seconds&&M.Until<=End)Events.Add({M.Until,I,EStage::Strike});
            const double Held=M.Until+Mouth.PressureS();
            if(Held>Seconds&&Held<=End&&(M.Until>Seconds||M.Meal))Events.Add({Held,I,EStage::Pressure});
        }
        const double Fed=M.Until+Web.FeedDelayS;
        if(Fed>Seconds&&Fed<=End)Events.Add({Fed,I,EStage::Feed});
    }
    Events.Sort([](const FEvent& A,const FEvent& B){
        if(A.At!=B.At)return A.At<B.At;
        return A.Index==B.Index?A.Stage<B.Stage:A.Index<B.Index;
    });
    for(const auto& E:Events)if(E.Stage!=EStage::Pressure||Moves[E.Index].Meal)
        Resolve(L,E.At,E.Index,E.Stage==EStage::Feed);
    Seconds=End;
}

// A living parent pays from its own reserves. Vacancies stay empty when
// no fed adult survives. Small grazers and elk debit the same grass.
void FTrail::Forage(FRangeLife& L,uint32 Key,double LocalSeason)
{
    Season=LocalSeason;
    FRandomStream Dice(Key^uint32(L.Step)*0x85ebca6bu);
    const auto& Souls=FFaunaSouls::Shared();
    auto Cost=[](const FTrailAnimal& A){return TrailLaw.Cost(A.Stride)*RelativeBuild(A.Trait)*DietLaw.Load(A.Gut);};
    auto Position=[&](int I){return Moves.IsValidIndex(I)?Moves[I].At(Seconds):Small[I].Home;};
    for(int I=0;I<Moves.Num();I++){
        const auto& Path=Moves[I];
        auto& A=I<Small.Num()?static_cast<FRangeAnimal&>(Small[I]):L.Wolves[I-Small.Num()];
        if(!A.Alive()||A.Id!=Path.Id)continue;
        A.Foot=FVector2f(Position(I));A.Placed=true;
        const double Sprint=Path.Fleeing&&Path.Until==0&&Path.DepartS==SearchEndS?
            FVector2D::Distance(Path.Start,Position(I)):Path.MovingS(Seconds)*Path.Velocity.Size();
        const double Effort=Sprint*TrailLaw.EffortPerM;
        if(I<Small.Num())Small[I].Food=FMath::Max(0.f,Small[I].Food-float(Effort));
        else A.Gut.Water=FMath::Max(0.f,A.Gut.Water-float(Effort));
    }
    // Count arrivals before another meal can overwrite the destination.
    for(int I=0;I<Small.Num();I++)if(Small[I].Alive()&&Moves.IsValidIndex(I)&&Moves[I].Returning&&
        FVector2D::DistSquared(Position(I),Small[I].Feeding)<=FMath::Square(Habit.PersonalSpaceM))++Returns;
    // Grazers sharing a patch divide its browse. Count once before
    // feeding so siblings cannot each eat the whole patch.
    const auto& H=TrailHabitat;
    // The patch grid is constant across ranges. Calculate its centres once.
    struct FGrid{
        FVector2D Centres[FTrailHabitat::Patches];
        FGrid(){for(int P=0;P<TrailHabitat.Patches;++P)Centres[P]=TrailHabitat.Centre(P);}
    };
    static const FGrid Grid;
    int Mouths[FTrailHabitat::Patches]{},Neighbours[FTrailHabitat::Patches]{};
    int Signs=0,Dens=0;
    int Hunting[FTrailHabitat::Patches]{};
    TArray<int,TInlineAllocator<96>> Patch;Patch.SetNumZeroed(Small.Num());
    TArray<uint8,TInlineAllocator<96>> Browsing;Browsing.SetNumZeroed(Small.Num());
    for(int I=0;I<Small.Num();I++){
        const auto& A=Small[I];
        if(!A.Alive())continue;
        Patch[I]=H.Patch(Ground(Position(I)));
        ++Neighbours[Patch[I]];
        if(A.Hunter){
            ++Hunting[Patch[I]];
            if(L.Step-A.Born>=TrailLaw.MatureSteps)++Dens;
            if(!DietLaw.TryFood(A,false))continue;
        }else ++Signs;
        Browsing[I]=1;
        ++Mouths[Patch[I]];
    }
    for(int I=0;I<Small.Num();I++){
        auto& A=Small[I];
        if(!Browsing[I])continue;
        const int Crowd=Mouths[Patch[I]];
        const double Need=TrailLaw.Browse/H.Fit(A,Patch[I]);
        const double Share=H.Yield(Patch[I],Season)/(Crowd*(1.+H.Trampling*(Crowd-1)));
        const double Meal=FMath::Min(L.Grass,FMath::Min(Need,TrailLaw.Browse*Share));
        L.Grass-=Meal;L.Rations+=Meal;
        const float Gain=DietLaw.Eat(A.Gut,false,float(Meal/Need))*Web.HareStart;
        Litter+=FMath::Max(0.,Meal-Gain/Web.HareStart*Need)*DietLaw.Reclaim;
        const auto Upkeep=Cost(A);
        if(Gain>=Upkeep&&A.Food<Web.Reproduce+Upkeep){
            A.FedStep=L.Step;A.Feeding=Ground(Position(I));
        }
        const float Before=A.Food;
        A.Food=FMath::Min(Web.Reproduce+Upkeep,A.Food+Gain);
        if(A.Hunter)HunterFood.Browse+=FMath::Max(0.f,A.Food-Before);
    }
    auto CanRaise=[&](const FTrailAnimal& A){
        return DietLaw.Weakest(A.Gut)>DietLaw.MinimumStore&&
            A.Food>TrailLaw.BirthCost+Web.YoungEnergy+TrailLaw.KeepMeals*Cost(A);
    };
    // Feed dependents before paying upkeep. Keep the parent's own meals
    // in reserve and budget the young's first independent foraging trips.
    for(int I=0;I<Small.Num();I++){
        auto& A=Small[I];
        if(!A.Alive()||!A.Parent||L.Step-A.Born>TrailLaw.MatureSteps)continue;
        const float Short=(TrailLaw.WeanMeals+float(Pasture.PupRation))*Cost(A)-A.Food;
        if(Short<=0)continue;
        if(A.Hunter)++HunterFood.Short;
        const int J=Small.IndexOfByPredicate([&](const auto& B){return B.Id==A.Parent;});
        if(J<0){if(A.Hunter)++HunterFood.Orphans;continue;}
        if(FVector2D::DistSquared(Position(I),Position(J))>FMath::Square(TrailLaw.RoamM)){
            if(A.Hunter)++HunterFood.Distant;
            continue;
        }
        auto* Parent=&Small[J];
        const float Gift=FMath::Min(Short,Parent->Food-TrailLaw.KeepMeals*Cost(*Parent));
        if(Gift<=0){if(A.Hunter)++HunterFood.Unfunded;continue;}
        const FFaunaOffer Care[]={
            {EFaunaAct::Guard,Souls.Worth(EFaunaAct::Guard,FMath::RoundToInt(Short*FaunaLaw.HungerQ))},
            {EFaunaAct::Leave,Souls.Worth(EFaunaAct::Leave,FMath::RoundToInt((1.-Parent->Food)*FaunaLaw.HungerQ))}};
        if(Souls.Choose(Parent->Soul,Care)==EFaunaAct::Guard){
            Parent->Food-=Gift;A.Food+=Gift;A.Mentor=Parent->Id;++Gifts;
            if(A.Hunter){++HunterFood.Gifts;HunterFood.GiftFood+=Gift;}
        }
    }
    TArray<int,TInlineAllocator<96>> Parents,Free;
    for(int I=0;I<Small.Num();I++){
        auto& A=Small[I];
        if(A.Alive()){
            const bool Young=L.Step-A.Born<=TrailLaw.MatureSteps;
            DietLaw.Spend(A.Gut);
            A.Food=FMath::Max(0.f,A.Food-Cost(A)*(Young?float(Pasture.PupRation):1.f));
            if(A.Hunter&&A.Food<=0){++HunterFood.Starved;HunterFood.YoungStarved+=Young;}
            if(A.Food<=0||Dice.FRand()<Pasture.AdultMortality/Pasture.StepsPerYear){
                A.Food+=float(NurseryLaw.Meat*TrailSize(A,L.Step));
                A.Id=0;++Losses;
            }
            if(A.Alive()&&Moves.IsValidIndex(I)){
                const auto& Path=Moves[I];
                if(Path.Fleeing||Path.Alarmed)A.Alarm=uint8(FMath::Min(TrailLaw.AlarmLimit,A.Alarm+1));
                else if(A.Alarm)--A.Alarm;
                if(A.Hunter&&A.FedStep==L.Step-1&&Path.Fed)A.Home=A.Feeding;
                else if(Path.Fleeing||A.Food<Web.Sated){
                    const int Need=FMath::RoundToInt((Web.Sated-A.Food)*FaunaLaw.HungerQ);
                    const FFaunaOffer Move[]={
                        {EFaunaAct::Stay,Souls.Worth(EFaunaAct::Stay,0)},
                        {EFaunaAct::Disperse,Souls.Worth(EFaunaAct::Disperse,Need+(Path.Fleeing?TrailLaw.DangerQ:0))}};
                    if(Souls.Choose(A.Soul,Move)==EFaunaAct::Disperse){
                        // A hungry hunter can follow local grazing signs.
                        // Only recent use of a patch is known, never the next
                        // position or identity of an animal that fed here.
                        auto Goal=Path.Fleeing?Path.At(Seconds):Path.Start;
                        if(!Path.Fleeing&&!Young){
                            const auto Here=Path.At(Seconds);
                            double Best=0;
                            for(int P=0;P<H.Patches;P++){
                                if(A.Hunter&&!Mouths[P])continue;
                                const auto Centre=Grid.Centres[P];
                                const double Distance=FVector2D::DistSquared(Here,Centre);
                                if(Distance>=FMath::Square(NurseryLaw.WatchM))continue;
                                const double Supply=A.Hunter?double(Mouths[P]):H.Yield(P,Season)/(1+Mouths[P]);
                                const double Signal=Supply*H.Fit(A,P)*(1.-Distance/FMath::Square(NurseryLaw.WatchM));
                                if(Signal>Best){Best=Signal;Goal=Centre;}
                            }
                        }
                        A.Home=Ground(A.Home+(Goal-A.Home).GetClampedToMaxSize(TrailLaw.ShiftM));
                    }
                }
            }
        }
        // Unclaimed remains decay here, before the slot can be inherited.
        if(!A.Alive()){
            Litter+=A.Food*TrailLaw.MeatShare*DietLaw.Reclaim;
            A.Food=0;Free.Add(I);
        }
        else if(L.Step-A.Born>=TrailLaw.MatureSteps){
            const bool Ready=CanRaise(A);
            if(Ready)Parents.Add(I);
            if(A.Hunter){
                ++HunterFood.Adults;HunterFood.Reserve+=A.Food;
                if(Ready)++HunterFood.Eligible;
                else if(DietLaw.Weakest(A.Gut)<=DietLaw.MinimumStore)++HunterFood.NutrientLimited;
                else ++HunterFood.EnergyLimited;
            }
        }
    }
    Moves.Reset();Seconds=0;Approaches.Reset();Scanned=false;
    for(auto& A:Small)A.Contact={};
    for(auto& W:L.Wolves)W.Contact={};
    for(auto& A:L.Elk)if(A.Contact.ExpiresS)A.Contact={};
    // Only the adults present before births can reproduce this interval.
    // Each pays from reserves. Neighbours compete for room to rear young.
    for(int I:Parents){
        auto& Parent=Small[I];
        const int Site=H.Patch(Parent.Home);
        // A grazer is potential food for a hunting household. Charging it
        // again as a rival den makes the best feeding patches the worst
        // places to raise young. Dependents occupy space, but do not hunt.
        const int Rivals=Parent.Hunter?Hunting[Site]:Neighbours[Site];
        const double Pressure=1.+H.Crowding*FMath::Max(0,Rivals-int(Site==Patch[I]));
        // A full stomach can follow a single catch in an otherwise depleted
        // range. Local grazing signs also have to support the next generation.
        const double Outlook=Parent.Hunter?H.RearingShare*FMath::Min(1.,FMath::Square(Signs/(H.DenPrey*Dens))):1.;
        if(Dice.FRand()>=H.BirthChance*Outlook*Parent.Food/(Web.Reproduce*Pressure))continue;
        Hunting[Site]+=Parent.Hunter;
        ++Neighbours[Site];
        Parent.Food-=TrailLaw.BirthCost+Web.YoungEnergy;
        FTrailAnimal A{};
        A.Hunter=Parent.Hunter;A.Id=Next++;
        A.Parent=Parent.Id;A.Born=L.Step;A.Food=Web.YoungEnergy;
        A.Gut=DietLaw.Child(Parent.Gut,Parent.Gut,Key^A.Id);
        A.Home=Parent.Home;
        A.Placed=Parent.Placed;A.Foot=Parent.Foot;
        A.Stride=MutateBuild(Parent.Stride,Key^A.Id^0xc1279badu);
        InheritBody(Parent.Trait,Parent.Marks,Key^A.Id,A.Trait,A.Marks);
        A.Male=Dice.FRand()<Pasture.MaleShare;
        A.Soul=FFaunaSouls::Shared().Child(TrailKind(A.Hunter),Parent.Soul,Parent.Soul,Dice);
        // Finish reading Parent before Add can relocate the array.
        if(Free.IsEmpty())Small.Add(A);
        else Small[Free.Pop(EAllowShrinking::No)]=A;
    }
}

bool FTrail::Valid(const FRangeLife& L)const
{
    const auto& F=HunterFood;
    if(F.Targets<0||F.Trips<0||F.Orphans<0||F.Distant<0||F.Short<0||F.Unfunded<0||F.ByParent<0||
       F.ByRival<0||F.ByCaregiver<0||F.ByCaregiver>F.ByParent||F.EnergyLimited<0||F.NutrientLimited<0||
       F.LaterHunts<0||F.LaterKills<0||F.LaterMeals<0||F.LaterKills>F.LaterHunts||
       int64(F.Eligible)+F.EnergyLimited+F.NutrientLimited!=F.Adults)return false;
    if(F.Adults<0||F.Eligible<0||F.Eligible>F.Adults||F.YoungStarved<0||F.YoungStarved>F.Starved||
       F.YoungKills<0||F.YoungByPack<0||F.YoungByPack>F.YoungKills||F.Kills<0||F.Kills>OtherKills||
       F.Gifts<0||F.Gifts>Gifts||F.ByPack<0||F.ByPack>PackKills||F.Scavenges<0||F.Scavenges>Scavenges)return false;
    for(double Value:{F.Reserve,F.GiftFood,F.Meat,F.Browse})if(!FMath::IsFinite(Value)||Value<0)return false;
    if(!FMath::IsFinite(IntervalS)||IntervalS<0||!FMath::IsFinite(Litter)||!FMath::IsFinite(Recycled)||Litter<0||Recycled<0||
        Small.Num()<TrailLaw.Places||Small.Num()>=Next||Arrivals<0||Departures<0||Arrivals>Next-1-TrailLaw.Places||
        (!Moves.IsEmpty()&&Moves.Num()!=Small.Num()+L.Wolves.Num())||
        Scavenges<0||Returns<0||Gifts<0||!FMath::IsFinite(Scavenged)||Scavenged<0||
        Next<=0||Losses<0||PackKills<0||OtherKills<0||!FMath::IsFinite(PackMeals)||PackMeals<0||
        !FMath::IsFinite(Seconds)||Seconds<0)return false;
    TSet<int> Alive;
    for(const auto& A:Small){
        if(!A.Contact.Valid()||A.Foot.ContainsNaN()||!DietLaw.Valid(A.Gut)||A.Id<0||A.Id>=Next||Alive.Contains(A.Id)||A.Born>L.Step||A.Born< -TrailLaw.MatureSteps||
           A.Parent<0||A.Sire<0||(A.Alive()&&(A.Parent>=A.Id||A.Sire>=A.Id))||
           A.Alarm>TrailLaw.AlarmLimit||A.FedStep<INDEX_NONE||A.FedStep>L.Step||
           A.Mentor<0||A.Mentor>=Next||(A.Mentor&&A.Mentor!=A.Parent)||
           A.Feeding.ContainsNaN()||A.Feeding!=Ground(A.Feeding)||
           A.Home.ContainsNaN()||A.Home!=Ground(A.Home)||
           !FMath::IsFinite(A.Food)||A.Food<0||!FMath::IsFinite(A.Damage)||A.Damage<0||A.Damage>1)return false;
        if(A.Alive())Alive.Add(A.Id);
        else if(A.Food>0&&Moves.IsEmpty())return false;
        for(int Q:A.Soul.Q)if(Q< -1000||Q>1000)return false;
    }
    for(int I=0;I<Moves.Num();I++){
        const auto& M=Moves[I];
        const int Owner=I<Small.Num()?Small[I].Id:L.Wolves[I-Small.Num()].Id;
        const bool Trip=M.StartS==HuntEndS;
        const bool Late=M.StartS>=TrailEndS;
        const double End=FMath::Max(SearchEndS,IntervalS);
        if(!FMath::IsFinite(M.TravelledM)||M.TravelledM<0)return false;
        if(Late&&(M.StartS>Seconds||M.StartS>End||M.TravelMps>0))return false;
        if(Trip&&(I>=Small.Num()||M.Target<0||M.Fleeing||M.Meal||Seconds<HuntEndS))return false;
        if(M.Destination.ContainsNaN()||!FMath::IsFinite(M.TravelMps)||M.TravelMps<0||
           !FMath::IsFinite(M.DepartS)||M.DepartS<0||M.DepartS>End||
           M.Start.ContainsNaN()||M.Velocity.ContainsNaN()||M.Target<INDEX_NONE||
           M.Target>=Small.Num()||M.Target==I||!FMath::IsFinite(M.Until)||M.Until<0||M.Until>(M.StartS==RecoveryS?End:Late?M.StartS+NurseryLaw.WindS:Trip?TrailEndS:NurseryLaw.WindS)||
           !FMath::IsFinite(M.StartS)||M.StartS<0||M.StartS>M.Until||(M.StartS>0&&!M.Fleeing&&!Trip&&!Late)||
           M.Id<0||(Owner>0&&M.Id!=Owner)||(M.Target>=0&&!M.Id)||M.Meal<0||M.Meal>=Next)return false;
    }
    return int64(Alive.Num())+Losses+PackKills+OtherKills+Departures==Next-1;
}
// GRA7 drew a body from the resident id and held no family or site memory.
void FTrail::Families(FArchive& Ar,bool Legacy)
{
    for(int I=0;I<Small.Num();I++){
        auto& A=Small[I];
        if(!Legacy){Ar<<A.Trait<<A.Marks<<A.Home;continue;}
        const uint32 Id=Moves.IsValidIndex(I)?Moves[I].Id:A.Id;
        A.Trait=FounderBuild(Id);A.Marks=FounderMarks(Id);
        FRandomStream Site(Id);
        A.Home=Moves.IsValidIndex(I)?Ground(Moves[I].Start):Clearing(Site);
    }
    if(!Legacy)for(auto& M:Moves)Ar<<M.StartS;
}
void FTrail::Experience(FArchive& Ar)
{
    Ar<<Scavenges<<Gifts<<Returns<<Scavenged;
    for(auto& A:Small)Ar<<A.Stride<<A.Alarm<<A.Feeding<<A.FedStep<<A.Mentor;
    for(auto& M:Moves)Ar<<M.Returning;
}
FArchive& operator<<(FArchive& Ar,FTrail& T)
{
    if(Ar.IsLoading()){T.Approaches.Reset();T.Scanned=false;}
    Ar<<T.Next<<T.PackKills<<T.OtherKills<<T.Losses<<T.Seconds<<T.PackMeals;
    auto Rows=[&](auto& Items,int Limit){
        int N=Items.Num();Ar<<N;
        if(N<0||N>Limit){Ar.SetError();return;}
        if(Ar.IsLoading())Items.SetNum(N);
        for(auto& M:Items)Ar<<M;
    };
    Rows(T.Small,TrailHabitat.SaveRows);
    if(!Ar.IsError())Rows(T.Moves,T.Small.Num()+Pasture.MaxSlots);
    return Ar;
}
}
