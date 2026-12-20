#include "Genesis.h"

namespace Biosphere
{
static EFaunaKind TrailKind(bool Hunter){return Hunter?EFaunaKind::SmallHunter:EFaunaKind::SmallPrey;}
static double TrailSize(const FTrailAnimal& A,int Step)
{
    // Reuse an empty body for scale. Constructing one per candidate
    // would roll a fresh founder soul that the resident never uses.
    static const FAnimal Empty{};
    auto Body=Empty;
    Body.Hunter=A.Hunter;
    Body.Age=Web.MatureSeconds*FMath::Clamp(float(Step-A.Born)/TrailLaw.MatureSteps,0.f,1.f);
    return EncounterScale(Body);
}
void FTrail::Settle(uint32 Key,int Step)
{
    FRandomStream Dice(Key^0x281a75edu);
    for(int I=0;I<TrailLaw.Places;I++){
        auto& A=Small.AddDefaulted_GetRef();
        A.Hunter=I<TrailLaw.Places/Web.PreyPerFox;
        A.Id=Next++;A.Born=Step-TrailLaw.MatureSteps;A.Male=Dice.FRand()<Pasture.MaleShare;
        A.Food=A.Hunter?Web.FoxStart:Web.HareStart;
        A.Soul=FFaunaSouls::Shared().Founder(TrailKind(A.Hunter),Dice);
    }
}
// Sample the next feeding ground once per grazing interval. Positions are
// relative to the moving herd. No observer, clock rate or render detail here.
void FTrail::Begin(const FRangeLife& L,uint32 Key)
{
    const auto& R=RangeRules;
    const auto& N=NurseryLaw;
    const int Count=Small.Num();
    FRandomStream Dice(Key^uint32(L.Step)*0x9e3779b9u^0x4af891d3u);
    Moves.Reset();Moves.AddDefaulted(Count+L.Wolves.Num());
    double Size[TrailLaw.Places]{};
    for(int I=0;I<Count;I++){
        const auto& A=Small[I];
        if(!A.Alive())continue;
        auto& M=Moves[I];M.Id=A.Id;
        M.Start={Dice.FRandRange(-TrailLaw.RearM,TrailLaw.FrontM),Dice.FRandRange(-R.TrailWidthM*.5,R.TrailWidthM*.5)};
        Size[I]=TrailSize(A,L.Step);
    }
    TArray<int,TInlineAllocator<16>> Order,Followers;
    for(int J=0;J<L.Wolves.Num();J++)if(L.Wolves[J].Alive())
        (L.WillHunt(L.Wolves[J])?Order:Followers).Add(J);
    const int Hunting=Order.Num();
    Order.Append(Followers);
    double Behind[2]{};
    for(int K=0;K<Order.Num();K++){
        const int J=Order[K],Side=(J/R.PackSize)%2;
        auto& M=Moves[Count+J];M.Id=L.Wolves[J].Id;
        const double Gap=K<Hunting?FMath::Lerp(N.AlertM,R.ApproachM,L.Hunger(L.Wolves[J])):N.WatchM+R.BufferM;
        Behind[Side]=FMath::Max(Behind[Side]+R.RankM,Gap);
        M.Start={-Behind[Side],(Side?1.:-1.)*(R.FlankM+R.FanM*(J%R.PackSize)+Dice.FRandRange(-R.WanderM,R.WanderM))};
    }
    // Resolve alarm first. A small hunter that must evade a larger
    // predator cannot spend the same wind pursuing a grazer.
    auto Search=[&](int I,double Body,double Food,double Pace){
        auto& M=Moves[I];
        double Best=-DBL_MAX;
        for(int J=0;J<Count;J++){
            auto& B=Moves[J];
            if(!B.Id||I==J)continue;
            const double Jaw=Small[J].Hunter?Foraging.FoxJaw:0.;
            if(!CanTake(Body,Size[J],Jaw))continue;
            const auto Ray=B.Start-M.Start;
            if(Ray.SizeSquared()>N.WatchM*N.WatchM)continue;
            const double D=Ray.Size();
            if(D<FlightDistance(Small[J].Soul,true,true)&&
                (D<=HearingDistance(Pace)||InSightArc(D,-Ray.X,Foraging.SmallArc))&&
                (!B.Fleeing||D<B.Until)){
                B.Velocity=Ray.GetSafeNormal()*Foraging.SmallDashMps*(1.-Small[J].Damage);
                B.Until=D;B.Fleeing=true;
            }
            if(!InSightArc(D,Ray.X,N.WolfArc)&&D>HearingDistance(R.WalkMps))continue;
            const double Score=MealScore(Food,N.Meat*Size[J]+Small[J].Food,D,Size[J],Jaw,1.-Small[J].Damage);
            if(Score>Best){Best=Score;M.Target=J;}
        }
    };
    for(int K=0;K<Hunting;K++){
        const int J=Order[K];
        const auto& W=L.Wolves[J];
        Search(Count+J,FMath::Lerp(FamilyRules.CalfScale,1.,FMath::Min(1.,double(L.Step-W.Born)/Pasture.AdultSteps)),
            1.-L.Hunger(W),N.Dash*(1.-W.Damage));
    }
    for(int I=0;I<Count;I++){
        const auto& A=Small[I];
        if(A.Alive()&&A.Hunter&&!Moves[I].Fleeing&&L.Step-A.Born>=TrailLaw.MatureSteps&&
            ChoosesHunt(A.Soul,FMath::Max(0.,1.-A.Food),A.Damage))
            Search(I,Size[I],A.Food,Web.FoxSpeedMps*(1.-A.Damage));
    }
    // A straight sprint to the anticipated position. Solve contact from
    // relative motion. Prey can outrun the pursuer or slip past its lead.
    for(auto& M:Moves)if(M.Fleeing)M.Until=N.WindS;
    for(int I=0;I<Moves.Num();I++){
        auto& M=Moves[I];
        if(M.Target<0)continue;
        const auto& B=Moves[M.Target];
        const auto Ray=B.Start-M.Start;
        const double Speed=I<Count?Web.FoxSpeedMps*(1.-Small[I].Damage):N.Dash*(1.-L.Wolves[I-Count].Damage);
        M.Velocity=(Ray+B.Velocity*N.LeadS).GetSafeNormal()*Speed;
        const auto Closing=M.Velocity-B.Velocity;
        const double A=Closing.SizeSquared(),Dot=Closing|Ray,C=Ray.SizeSquared()-FMath::Square(BiteRule.Reach);
        const double Disc=Dot*Dot-A*C;
        M.Until=N.WindS;
        if(C<=0)M.Until=BiteRule.Windup;
        else if(Disc>=0&&Dot>0&&A>UE_SMALL_NUMBER)M.Until=FMath::Min(M.Until,(Dot-FMath::Sqrt(Disc))/A+BiteRule.Windup);
    }
}

void FTrail::Pass(FRangeLife& L,uint32 Key,double To)
{
    const double End=FMath::Min(To,NurseryLaw.WindS+Web.FeedDelayS);
    if(End<=Seconds)return;
    if(Moves.IsEmpty())Begin(L,Key);
    // Order the strike and the handling of the carcass separately. A
    // hunter removed while feeding never banks the unfinished meal.
    struct FEvent{double At;int Index;bool Feed;};
    TArray<FEvent,TInlineAllocator<32>> Events;
    for(int I=0;I<Moves.Num();I++){
        const auto& M=Moves[I];
        if(M.Target<0)continue;
        if(M.Until>Seconds&&M.Until<=End)Events.Add({M.Until,I,false});
        const double Fed=M.Until+Web.FeedDelayS;
        if(Fed>Seconds&&Fed<=End)Events.Add({Fed,I,true});
    }
    Events.Sort([](const FEvent& A,const FEvent& B){return A.At==B.At?A.Index<B.Index:A.At<B.At;});
    for(const auto& Event:Events){
        const int I=Event.Index;
        auto& M=Moves[I];
        if(M.Target==INDEX_NONE)continue;
        auto& A=Small[M.Target];auto& B=Moves[M.Target];
        const bool Pack=I>=Small.Num();
        if(!M.Id||M.Id!=(Pack?L.Wolves[I-Small.Num()].Id:Small[I].Id))continue;
        if(Event.Feed){
            if(!M.Meal||M.Meal!=B.Id||A.Alive()||A.Food<=0)continue;
            const double Yield=A.Food*Web.FoxEfficiency;
            if(Pack){
                PackMeals+=Yield*TrailLaw.MeatShare;L.LocalFood+=Yield*TrailLaw.MeatShare;
            }else Small[I].Food=FMath::Min(1.f,Small[I].Food+float(Yield));
            A.Food=0;
            continue;
        }
        if(!A.Alive()||A.Id!=B.Id)continue;
        const double Hit=M.Until;
        // The attacker's windup gives a fleeing animal time to break contact.
        const auto Point=M.At(Hit);
        if((Point-B.At(Hit)).Size()>BiteRule.Reach+UE_KINDA_SMALL_NUMBER)continue;
        // Others reaching this quarry later find no second meal.
        for(auto& Rival:Moves)if(Rival.Target==M.Target&&Rival.Until>Hit){
            Rival.Until=Hit;Rival.Target=INDEX_NONE;
        }
        if(Pack)++PackKills;else ++OtherKills;
        B.Start=B.At(Hit);B.Velocity=FVector2D::ZeroVector;B.Until=0;B.Target=INDEX_NONE;
        A.Food+=float(NurseryLaw.Meat*TrailSize(A,L.Step));
        M.Meal=A.Id;A.Id=0;
    }
    Seconds=End;
}

// A living parent pays from its own reserves. Vacancies stay empty when
// no fed adult survives. Small grazers and elk debit the same grass.
void FTrail::Forage(FRangeLife& L,uint32 Key)
{
    Moves.Reset();Seconds=0;
    FRandomStream Dice(Key^uint32(L.Step)*0x85ebca6bu);
    TArray<int,TInlineAllocator<TrailLaw.Places>> Parents[2],Free;
    for(int I=0;I<Small.Num();I++){
        auto& A=Small[I];
        if(A.Alive()){
            if(!A.Hunter){
                const double Meal=FMath::Min(L.Grass,TrailLaw.Browse);
                L.Grass-=Meal;L.Rations+=Meal;
                A.Food=FMath::Min(Web.Reproduce+TrailLaw.Upkeep,A.Food+float(Meal/TrailLaw.Browse)*Web.HareStart);
            }
            const bool Young=L.Step-A.Born<=TrailLaw.MatureSteps;
            A.Food=FMath::Max(0.f,A.Food-TrailLaw.Upkeep*(Young?float(Pasture.PupRation):1.f));
            if(A.Food<=0||Dice.FRand()<Pasture.AdultMortality/Pasture.StepsPerYear){A.Id=0;A.Food=0;++Losses;}
        }
        // Unclaimed remains decay here, before the slot can be inherited.
        if(!A.Alive()){A.Food=0;Free.Add(I);}
        else if(L.Step-A.Born>=TrailLaw.MatureSteps&&A.Food>TrailLaw.BirthCost+Web.YoungEnergy)Parents[A.Hunter].Add(I);
    }
    for(int I:Free){
        const bool Hunter=Small[I].Hunter;
        const auto& Adults=Parents[Hunter];
        if(Adults.IsEmpty())continue;
        auto& Parent=Small[Adults[Dice.RandRange(0,Adults.Num()-1)]];
        if(Parent.Food<=TrailLaw.BirthCost+Web.YoungEnergy)continue;
        // As in the plot, one parent supplies the young's food and soul.
        if(Dice.FRand()>=Parent.Food/Web.Reproduce)continue;
        Parent.Food-=TrailLaw.BirthCost+Web.YoungEnergy;
        auto& A=Small[I];A=FTrailAnimal{};A.Hunter=Hunter;A.Id=Next++;
        A.Parent=Parent.Id;A.Born=L.Step;A.Food=Web.YoungEnergy;
        A.Male=Dice.FRand()<Pasture.MaleShare;
        A.Soul=FFaunaSouls::Shared().Child(TrailKind(Hunter),Parent.Soul,Parent.Soul,Dice);
    }
}

bool FTrail::Valid(const FRangeLife& L)const
{
    if(Small.Num()!=TrailLaw.Places||(!Moves.IsEmpty()&&Moves.Num()!=Small.Num()+L.Wolves.Num())||
        Next<=0||Losses<0||PackKills<0||OtherKills<0||!FMath::IsFinite(PackMeals)||PackMeals<0||
        !FMath::IsFinite(Seconds)||Seconds<0||Seconds>NurseryLaw.WindS+Web.FeedDelayS)return false;
    TSet<int> Alive;
    for(const auto& A:Small){
        if(A.Id<0||A.Id>=Next||Alive.Contains(A.Id)||A.Born>L.Step||A.Born< -TrailLaw.MatureSteps||
           A.Parent<0||A.Sire<0||(A.Alive()&&(A.Parent>=A.Id||A.Sire>=A.Id))||
           !FMath::IsFinite(A.Food)||A.Food<0||!FMath::IsFinite(A.Damage)||A.Damage<0||A.Damage>1)return false;
        if(A.Alive())Alive.Add(A.Id);
        else if(A.Food>0&&Moves.IsEmpty())return false;
        for(int Q:A.Soul.Q)if(Q< -1000||Q>1000)return false;
    }
    for(int I=0;I<Moves.Num();I++){
        const auto& M=Moves[I];
        const int Owner=I<Small.Num()?Small[I].Id:L.Wolves[I-Small.Num()].Id;
        if(M.Start.ContainsNaN()||M.Velocity.ContainsNaN()||M.Target<INDEX_NONE||
           M.Target>=Small.Num()||M.Target==I||!FMath::IsFinite(M.Until)||M.Until<0||M.Until>NurseryLaw.WindS||
           M.Id<0||(Owner>0&&M.Id!=Owner)||(M.Target>=0&&!M.Id)||M.Meal<0||M.Meal>=Next)return false;
    }
    return int64(Alive.Num())+Losses+PackKills+OtherKills==Next-1;
}
FArchive& operator<<(FArchive& Ar,FTrail& T)
{
    Ar<<T.Next<<T.PackKills<<T.OtherKills<<T.Losses<<T.Seconds<<T.PackMeals;
    auto Rows=[&](auto& Items,int Limit){
        int N=Items.Num();Ar<<N;
        if(N<0||N>Limit){Ar.SetError();return;}
        if(Ar.IsLoading())Items.SetNum(N);
        for(auto& M:Items)Ar<<M;
    };
    Rows(T.Small,TrailLaw.Places);
    if(!Ar.IsError())Rows(T.Moves,TrailLaw.Places+RangeRules.PackSize*RangeRules.PackCount);
    return Ar;
}
}
