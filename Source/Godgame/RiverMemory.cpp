#include "RiverMemory.h"
#include "Winter.h"
#include "Genesis.h"
#include "ProceduralMeshComponent.h"

namespace Biosphere
{
double FRiverMemory::Channel(int Side,double Y)
{
    return (Side?1.:-1.)*Banks.BankM+Banks.BendM*FMath::Sin(Y/Banks.WavelengthM);
}
double FRiverMemory::Water(FVector D,double Radius)const
{
    const auto Offset=(D-Centre)*Radius;
    if(Offset.SizeSquared()>Banks.LengthM*Banks.LengthM)return 0;
    const double X=Offset|Across,Y=Offset|Along;
    return (1.-FMath::SmoothStep(.63,1.,FMath::Abs(X-Channel(Flow(),Y))/Banks.WidthM))
        *(1.-FMath::SmoothStep(.7,1.,FMath::Abs(Y)/Banks.LengthM));
}
void FRiverMemory::Reset()
{
    Tick=Found=ByCall=ByParent=Wrong=TrailSteps=0;
    DrySeconds=0;First=-1;
    Group.Reset();Prints.Reset();Checkpoints.Reset();
    FRandomStream R(Seed);
    for(int I=0;I<AdultsAndYoung+PackSize;I++){
        auto& A=Group.AddDefaulted_GetRef();
        const bool Wolf=I>=AdultsAndYoung;
        A.Young=!Wolf&&I%7==3;
        if(A.Young)A.Parent=I-1;
        A.Curiosity=R.FRand();A.Explore=A.Curiosity>.5?1.:-1.;
        A.Lane=(Wolf?(I-AdultsAndYoung+.5)/PackSize:(I+.5)/AdultsAndYoung)*RangeRules.TrailWidthM-RangeRules.TrailWidthM*.5;
        A.Lane+=R.FRandRange(-.36f,.36f);
        A.Pos={Wolf?-Banks.BankM*1.55:Channel(0,A.Lane)+Banks.WidthM+R.FRand()*Banks.SeeM,A.Lane};
        A.Facing={Wolf?1.:-1.,0.};
    }
}
void FRiverMemory::Divert(int When)
{
    Checkpoints.Reset();
    SwitchAt=When;
    if(When>=0&&When<=Tick){
        const int Was=Tick;
        Reset();Advance(Was);
    }
}
void FRiverMemory::Advance(int Target)
{
    constexpr int Span=Banks.Hz*Banks.CheckpointSeconds;
    static_assert(Span>0);
    Target=FMath::Clamp(Target,0,FMath::RoundToInt(Banks.Duration*Banks.Hz));
    if(Target<Tick){
        const int Index=Target/Span-1;
        if(Checkpoints.IsValidIndex(Index))static_cast<FRiverFrame&>(*this)=Checkpoints[Index];
        else Reset();
    }
    while(Tick<Target){
        Step();
        if(Tick==(Checkpoints.Num()+1)*Span)Checkpoints.Add(static_cast<const FRiverFrame&>(*this));
    }
}
void FRiverMemory::Step()
{
    const auto& R=Banks;
    const double Dt=1./R.Hz;
    ++Tick;
    const int Wet=Flow();
    // One tick of observation delay, without a heap allocation on each step.
    const TArray<FBankAnimal,TInlineAllocator<Botany::Trail.Elk+RangeRules.PackSize>> Before(Group);
    Prints.RemoveAll([&](const FPrint& P){return Tick-P.Tick>R.TrackLife*R.Hz;});
    for(int I=0;I<Group.Num();I++){
        auto& A=Group[I];
        const bool Wolf=I>=AdultsAndYoung;
        FVector2D Goal=A.Pos;
        double Speed=R.WalkMps;
        if(Wolf){
            // Only read deposited signs. A stale trail can lead away from the herd.
            double Best=-DBL_MAX;
            A.Tracking=false;
            for(const auto& Mark:Prints){
                const double D=(Mark.Pos-A.Pos).Size();
                if(D>R.SmellM)continue;
                const double Score=(Mark.Tick-Tick)*Dt-D/R.SmellM;
                if(Score>Best){Best=Score;Goal=Mark.Pos;A.Tracking=true;}
            }
            if(A.Tracking){
                ++TrailSteps;
                const auto Dir=(Goal-A.Pos).GetSafeNormal();
                Goal-=Dir*FMath::Min(R.StandoffM,(Goal-A.Pos).Size());
            }else Goal.Y+=FMath::Sin(I+Tick*Dt)*R.SmellM;
            Speed=R.TrailMps;
        }else{
            const double Edge=Channel(Wet,A.Pos.Y)+(Wet?-1.:1.)*R.WidthM;
            const double Gap=FMath::Abs(Edge-A.Pos.X);
            const bool Sated=A.LastDrink>=0&&Tick-A.LastDrink<R.ReturnS*R.Hz;
            if(!Sated){
                DrySeconds+=Dt;
                A.Reserve=FMath::Max(0.,A.Reserve-Dt*R.CostPerS);
            }
            if(A.Known>=0&&Tick-A.LastWet>R.MemoryLife*R.Hz){A.Known=-1;A.Source=EClue::None;}
            if(Gap<R.SeeM){
                if(A.Known!=Wet){A.Source=EClue::Seen;A.Known=Wet;}
                A.LastWet=Tick;
            }else if(Social){
                // Only pass a confirmed drink, never a rumour. Juveniles can also
                // learn a destination by following their own nearby parent.
                for(int J=0;J<AdultsAndYoung;J++){
                    if(I==J)continue;
                    const auto& Other=Before[J];
                    const bool Parent=J==A.Parent;
                    const double D=(Other.Pos-A.Pos).Size();
                    if(Other.Known<0||Other.LastWet<=A.LastWet||Other.LastWet<=A.Failed)continue;
                    const bool Witness=Parent&&D<R.ImitateM;
                    if(!Witness&&!(D<R.CallM&&Other.DrankAt==Other.Known&&Other.LastDrink>A.Failed&&Tick-Other.LastDrink<=R.SipS*R.Hz))continue;
                    if(Other.Known!=A.Known)A.Source=Witness?EClue::Parent:EClue::Call;
                    A.Known=Other.Known;A.LastWet=Other.LastWet;
                    if(Witness)break;
                }
            }
            if(Sated){
                Goal={R.BendM*FMath::Sin(I*2.+Tick*Dt*.33),A.Lane+R.BendM*FMath::Cos(I+Tick*Dt*.38)};
            }else if(Gap<R.DrinkReachM){
                A.Sipping+=Dt;
                if(A.Sipping>=R.SipS){
                    A.Reserve=R.BodyWater;A.LastDrink=Tick;A.DrankAt=Wet;A.Sipping=0;
                    if(Wet&&A.FirstNew<0){
                        A.FirstNew=Tick;A.Learned=A.Source;
                        if(First<0)First=I;
                        ++Found;
                        ByCall+=A.Learned==EClue::Call;
                        ByParent+=A.Learned==EClue::Parent;
                    }
                }
            }else if(A.Known>=0){
                A.Sipping=0;
                Goal={Channel(A.Known,A.Lane)+(A.Known?-1.:1.)*R.WidthM,A.Lane};
                if(Gap>=R.SeeM&&(Goal-A.Pos).Size()<R.DrinkReachM){
                    A.Explore=A.Pos.X<0?1.:-1.;
                    A.Failed=Tick;A.Known=-1;A.Source=EClue::None;
                    A.Reserve=FMath::Max(0.,A.Reserve-R.DryPenalty);
                    if(!A.Misses++)++Wrong;
                }
            }else{
                A.Sipping=0;
                // Search outwards from the failed bank. Curiosity affects how
                // long an animal checks the dry bed before exploring inland.
                const double Wait=A.Failed<0?0.:(R.SearchDelayS+R.PatienceS)*(1.-A.Curiosity);
                const bool Leave=A.Failed<0||Tick-A.Failed>Wait*R.Hz;
                if(FMath::Abs(A.Pos.X)>=R.BankM)A.Explore=-FMath::Sign(A.Pos.X);
                Goal={Leave?A.Explore*R.BankM:A.Pos.X,A.Lane};
                Speed=R.ScoutMps;
            }
            A.Threat=false;
            for(int J=AdultsAndYoung;J<Before.Num();J++){
                const auto Away=A.Pos-Before[J].Pos;
                if(Away.Size()<R.StandoffM*.75){
                    Goal=A.Pos+Away.GetSafeNormal()*R.SeeM;
                    Speed=R.ScoutMps;A.Threat=true;A.Sipping=0;break;
                }
            }
            Speed*=.65+.45*A.Reserve;
        }
        FVector2D Push{};
        for(int J=Wolf?AdultsAndYoung:0;J<(Wolf?Group.Num():AdultsAndYoung);J++){
            if(J==I)continue;
            const auto Away=A.Pos-Before[J].Pos;
            Push+=Away.GetSafeNormal()*FMath::Max(0.,R.SeparationM-Away.Size());
        }
        const auto Delta=Goal+Push-A.Pos;
        const double Walk=FMath::Min(Speed*Dt,Delta.Size());
        if(Walk>.001){A.Facing=Delta.GetSafeNormal();A.Pos+=A.Facing*Walk;A.Travel+=Walk;}
    }
    if(Tick%R.PrintEvery==0)
        for(int I=0;I<AdultsAndYoung;I++)if(Group[I].Travel>Before[I].Travel)Prints.Add({Group[I].Pos,Tick});
}
FTraveller FRiverMemory::Member(const AGenesis& World,FTraveller Body)const
{
    const int Index=Body.Wolf?AdultsAndYoung+Body.Id-World.Migration->Tracks[Route].Members:Body.Id;
    const auto& A=Group[Index];
    const auto D=(Centre+(Across*A.Pos.X+Along*A.Pos.Y)/World.Radius()).GetSafeNormal();
    Body.Position=D*(World.Radius()+World.Sample(D,false).Height);
    Body.Forward=Across*A.Facing.X+Along*A.Facing.Y;
    Body.Stride=A.Travel*2.*UE_DOUBLE_PI/((Body.Wolf?2.3:3.1)*Body.Scale)+Index;
    return Body;
}
void FRiverMemory::View(AGenesis& World,double Seconds)
{
    auto& Era=*World.Migration->Winter;
    Era.Phase=FMath::Clamp(Seconds/Banks.Duration,0.,1.);
    Advance(FMath::RoundToInt(Era.Phase*Banks.Duration*Banks.Hz));
    if(PaintedFlow!=Flow()){
        PaintedFlow=Flow();
        // Invalidate only tiles touching the two river beds. The cube-face
        // projection cannot enlarge an angular half diagonal beyond W/sqrt(2).
        const double Radius=World.Radius();
        for(auto It=World.Tiles.CreateIterator();It;++It){
            auto& Tile=It.Value();
            const int Level=int((It.Key()>>48)&0x7f);
            const double Margin=Radius*UE_SQRT_2/(1<<Level);
            const auto Offset=(Tile.Origin.GetSafeNormal()-Centre)*Radius;
            if(Offset.SizeSquared()>FMath::Square(Banks.LengthM+Margin))continue;
            const double X=FMath::Abs(Offset|Across);
            if(FMath::Abs(X-Banks.BankM)>Banks.WidthM*1.2+Banks.BendM+Margin)continue;
            Tile.Mesh->SetVisibility(false);
            World.Pool.Add(Tile.Mesh);
            It.RemoveCurrent();
        }
        World.LastEye=World.ShadowAnchor=FVector::ZeroVector;
        World.Plot.Reset();
    }
    if((Era.Phase>=1.&&Era.Direction>0)||(Era.Phase<=0&&Era.Direction<0))Era.Paused=true;
    const double Zoom=Close?1.:Lens;
    const auto Target=Group[Group.Num()/3].Pos*Zoom;
    const double Back=FMath::Lerp(Banks.BackM,Banks.CloseM,Zoom);
    World.Axis=(Centre+(Across*Target.X+Along*(Target.Y-Back))/World.Radius()).GetSafeNormal();
    World.Altitude=World.Requested=FMath::Lerp(Banks.HeightM,Banks.CloseM,Zoom);
    World.Heading=0;
    World.PitchOffset=FMath::RadiansToDegrees(FMath::Atan2(Back,World.Altitude))-World.BasePitch();
    World.Light=(Centre*.8+Along*.38-Across*.45).GetSafeNormal();
    World.Refresh();
}
}
