#include "FirstTide.h"
#include "Genesis.h"

namespace Primordial
{
void VaryDiet(FVector& Budget,FRandomStream& Random)
{
    int From=Random.RandRange(0,2),To=(From+Random.RandRange(1,2))%3;
    const double Transfer=FMath::Min(FMath::Max(0.,Budget[From]-Rules.MinimumShare),double(Random.FRand()*Rules.Variation));
    Budget[From]-=Transfer;Budget[To]+=Transfer;
}
static FVector2D Wrap(FVector2D P)
{
    return {P.X-FMath::FloorToDouble(P.X+.5),P.Y-FMath::FloorToDouble(P.Y+.5)};
}
void FSlide::Seed(const FCell& Ancestor,int SeedValue)
{
    Animal=FAnimal{};Surplus=0;
    Colony.Reset();Tree.Reset();Plankton.Reset();
    Intake=FVector::ZeroVector;Focus=0;
    Random.Initialize(SeedValue);
    Inheritance.Initialize(SeedValue);
    Colony.Add(Ancestor);
    Tree.AddDefaulted();
    RefreshFood();
}
double FSlide::Productivity() const
{
    return FMath::Min(1.,Air/Origin.FoodAir)*FMath::Min(1.,Niche.Water/Origin.FoodWater)
        *FMath::Min(1.,Flux/Origin.FoodFlux);
}
void FSlide::RefreshFood()
{
    const int Algae=FMath::RoundToInt(Exchange.Algae*Productivity()*Rules.FoodSlots*Rules.AlgaeCover*Niche.Capacity*(1-Rules.WinterShade*Niche.Cold));
    const int Swimmers=FMath::RoundToInt(Exchange.Swimmers*Productivity()*Rules.FoodSlots*(Rules.PreyCover+Rules.ColdBloom*Niche.Cold));
    const int Count=Algae+Swimmers;
    if(Count<Plankton.Num())Plankton.SetNum(Count,EAllowShrinking::No);
    for(int I=0;I<Plankton.Num();I++)Plankton[I].Swimmer=I>=Algae;
    for(int I=Plankton.Num();I<Count;I++){
        double A=Random.FRand()*2.*UE_DOUBLE_PI;
        Plankton.Add(FMorsel{{Random.FRand()-.5,Random.FRand()-.5},
            FVector2D(FMath::Cos(A),FMath::Sin(A))*Rules.Drift,I>=Algae});
    }
}
void FSlide::Step(int Epoch)
{
    for(auto& M:Plankton){
        if(M.Cooldown){
            if(!--M.Cooldown)M.Point={Random.FRand()-.5,Random.FRand()-.5};
        }else if(M.Swimmer)M.Point=Wrap(M.Point+M.Velocity);
    }
    Intake*=Rules.Memory;
    double Harvest=0;
    // Rotate priority for contested meals. A consumed morsel is unavailable to all siblings.
    for(int J=0;J<Colony.Num();J++){
        auto& Cell=Colony[(J+Epoch)%Colony.Num()];
        const FVector B=Cell.Budget;
        FMorsel* Target=nullptr;
        double Best=0;
        FVector2D Delta=FVector2D::ZeroVector;
        for(auto& M:Plankton){
            if(M.Cooldown)continue;
            const FVector2D D=Wrap(M.Point-Cell.Point);
            const double Score=(M.Swimmer?B.Z:B.Y)/(D.SizeSquared()+FMath::Square(Rules.Reach));
            if(Score>Best){Best=Score;Target=&M;Delta=D;}
        }
        const double Speed=Rules.Swim+B.Z*Rules.Pursuit;
        Cell.Velocity=Delta.GetSafeNormal()*FMath::Min(Delta.Size(),Speed);
        Cell.Point=Wrap(Cell.Point+Cell.Velocity);
        FVector Gain(Exchange.Light*Rules.LightYield*Flux*(Shade?Rules.ShadeTransmission:1.)*B.X,0,0);
        if(Cell.Flash>0)--Cell.Flash;
        if(Target&&(Delta-Cell.Velocity).SizeSquared()<FMath::Square(Rules.Reach)){
            if(Target->Swimmer)Gain.Z=Rules.PreyYield*B.Z;
            else Gain.Y=Rules.AlgaeYield*B.Y;
            Target->Cooldown=Cell.Flash=Rules.RestEpochs;
        }
        Intake+=Gain;
        Harvest+=Gain.X+Gain.Y+Gain.Z;
        Cell.Reserve=Cell.Reserve*Rules.Memory+Gain.X+Gain.Y+Gain.Z;
    }
    if(Colony.Num()>=Rules.BondGroup)
        Surplus=FMath::Clamp(Surplus+Rules.SurplusShare*(Harvest/Colony.Num()-Rules.CellUpkeep),0.,Coast.StoreLimit);
    if(Epoch%Rules.DivideEvery)return;
    // Fission samples a successful lineage. At capacity the least fed loses its place.
    int Weak=0;
    Focus=0;
    for(int I=1;I<Colony.Num();I++){
        if(Colony[I].Reserve>Colony[Focus].Reserve)Focus=I;
        if(Colony[I].Reserve<Colony[Weak].Reserve)Weak=I;
    }
    FCell Child=Colony[Focus];
    if(Child.Reserve<Rules.DivisionFloor)return;
    VaryDiet(Child.Budget,Random);
    if(Inheritance.FRand()<BodyRules.DivisionMutation){
        auto Variant=MakeShared<FBodyPlan>(*Child.Blueprint);
        Variant->Vary(Inheritance);
        Child.Blueprint=Variant;
    }
    const double A=Random.FRand()*2.*UE_DOUBLE_PI;
    Child.Point=Wrap(Child.Point+FVector2D(FMath::Cos(A),FMath::Sin(A))*Rules.Reach);
    Child.Reserve*=Rules.Inheritance;
    Colony[Focus].Reserve=Child.Reserve;
    Child.Record=Tree.Add(FDescent{Child.Record,Tree[Child.Record].Depth+1});
    if(Colony.Num()<Rules.Capacity)Colony.Add(Child);
    else Colony[Weak]=Child;
}
const TCHAR* FSlide::Diet() const
{
    auto S=Shares();
    if(Intake.IsNearlyZero())return TEXT("Unfed");
    if(S.X>=Rules.Specialist)return TEXT("Light harvester");
    if(S.X>=Rules.LightMix)return TEXT("Mixotroph");
    if(FMath::Min(S.Y,S.Z)>=Rules.FoodMix)return TEXT("Omnivore");
    return S.Y>S.Z?TEXT("Algae grazer"):TEXT("Cell hunter");
}
void FTrial::Advance(double Dt)
{
    Seconds+=Dt;
    if(!Playing)return;
    Debt+=Dt*Rules.EpochsPerSecond;
    while(Debt>=1.-1.e-8){
        if(Many){
            Debt-=1;
            const int Epoch=Era<Coast.Epochs?++Era:0;
            for(auto& S:Slides)S.Live(Epoch);
            continue;
        }
        if(Age>=Rules.Epochs)break;
        Debt-=1;
        ++Age;
        for(auto& S:Slides)S.Step(Age);
    }
    if(!Many&&Age==Rules.Epochs)Playing=false;
}
void FTrial::Report(const AGenesis& P) const
{
    for(const auto& S:Slides){
        const auto& C=S.Colony[S.Focus];
        UE_LOG(LogTemp,Display,TEXT("First Tide %s age=%.1f Myr flux=%.2f cold=%.2f sample=%d births=%d depth=%d %s intake=%s traits=%s"),
            *P.SolarWorlds[S.World].Name,Age*Rules.MyrPerEpoch,S.Flux,S.Niche.Cold,S.Colony.Num(),S.Tree.Num()-1,
            S.Tree[C.Record].Depth,S.Diet(),*S.Shares().ToString(),*C.Budget.ToString());
    }
}
}

bool AGenesis::BeginTide()
{
    using namespace Primordial;
    if(!States.IsValidIndex(ActiveWorld)||!Poses.IsValidIndex(ActiveWorld)||Microcosm)return false;
    auto Run=MakeShared<FTrial>();
    for(int J=0;J<States.Num();J++){
        FSlide S;
        S.World=(ActiveWorld+J)%States.Num();
        if(States[S.World].AirColumn>=Origin.MinAir&&S.Niche.Set(*this,S.World)){
            S.Flux=States[S.World].Flux;S.Air=States[S.World].AirColumn;
            S.Seed(Run->Founder,Seed);
            Run->Portraits.Add(Run->Founder.Budget);
            Run->Slides.Add(MoveTemp(S));
        }else if(J==0)return false;
    }
    // Keep a real sunlit sea under the microscope. Prefer water close to a coastline.
    FRandomStream Stream(Seed);
    FVector Site=FVector::ZeroVector;
    double Best=-DBL_MAX;
    for(int K=0;K<400;K++){
        FVector Wet=Stream.VRand(),Dry=Stream.VRand();
        if(Sample(Wet).Height>=0)continue;
        const bool Coastline=Sample(Dry).Height>0;
        if(Coastline)for(int J=0;J<16;J++){
            const FVector Mid=(Wet+Dry).GetSafeNormal();
            if(Sample(Mid).Height<0)Wet=Mid;else Dry=Mid;
        }
        const double Score=(Wet|Poses[ActiveWorld].LocalSun)+(Coastline?.3:0.);
        if(Score>Best){Best=Score;Site=Wet;}
    }
    if(Site.IsNearlyZero())return false;
    Home();
    Run->PreviousHome=HomeAxis;
    HomeAxis=Site;
    Microcosm=Run;
    TideTick(0.);
    return true;
}
void AGenesis::TideTick(double Seconds)
{
    auto& R=*Microcosm;
    const bool Diving=R.Seconds<Primordial::Rules.DiveSeconds;
    R.Advance(Seconds);
    for(int I=0;I<R.Slides.Num();I++){
        const auto& Branch=R.Slides[I];
        R.Portraits[I]=FMath::Lerp(R.Portraits[I],Branch.Colony[Branch.Focus].Budget,1.-FMath::Exp(-Seconds*6.));
    }
    if(Diving){
        double Phase=FMath::Min(1.,R.Seconds/Primordial::Rules.DiveSeconds);
        Route(Phase);
        PitchOffset=-BasePitch();
        Refresh();
    }
}
void AGenesis::TideAction(FKey Key)
{
    auto& R=*Microcosm;
    if(Key==EKeys::Escape||Key==EKeys::C){
        HomeAxis=R.PreviousHome;Microcosm.Reset();Route(0.);Refresh();return;
    }
    if(R.Seconds<Primordial::Rules.DiveSeconds+Primordial::Rules.FocusSeconds)return;
    if(Key==EKeys::Tab){R.SideBySide=!R.SideBySide;R.Original=false;R.Wide=false;return;}
    if(Key==EKeys::M&&!R.Many){R.ContinueLife();return;}
    if(R.Many){
        if(Key==EKeys::P){R.Playing=!R.Playing;return;}
        if(Key==EKeys::R){
            for(auto& Branch:R.Slides){
                Branch.Tree.SetNum(Branch.Tree.Num()-Branch.Animal.History.Num());
                Branch.ContinueLine();
            }
            R.Debt=0;R.Era=0;R.Playing=true;R.Wide=R.Original=false;
            return;
        }
        if(R.SideBySide)return;
        if(Key==EKeys::Right||Key==EKeys::Left)R.Selected=(R.Selected+R.Slides.Num()+(Key==EKeys::Right?1:-1))%R.Slides.Num();
        if(Key==EKeys::SpaceBar){R.Original=!R.Original;R.Wide=false;}
        if(Key==EKeys::N){R.Wide=!R.Wide;R.Original=false;}
        auto& Body=R.Slides[R.Selected].Animal;
        if(Key==EKeys::K)Body.Dry=!Body.Dry;
        if(Key==EKeys::G)Body.ChangeCourse();
        return;
    }
    if(R.SideBySide&&Key!=EKeys::P)return;
    if(Key==EKeys::P&&R.Age>=Primordial::Rules.Epochs){
        R.Age=0;R.Debt=0;R.SideBySide=false;R.Wide=false;R.Original=false;
        for(int I=0;I<R.Slides.Num();I++){
            auto& Branch=R.Slides[I];
            Branch.Seed(R.Founder,Seed);
            R.Portraits[I]=R.Founder.Budget;
        }
        return;
    }
    if(Key==EKeys::P){R.Original=false;R.Playing=!R.Playing;}
    if(Key==EKeys::Right||Key==EKeys::Left)R.Selected=(R.Selected+R.Slides.Num()+(Key==EKeys::Right?1:-1))%R.Slides.Num();
    if(Key==EKeys::G){R.Wide=!R.Wide;R.Original=false;}
    if(Key==EKeys::SpaceBar){R.Original=!R.Original;R.Wide=false;}
    auto& S=R.Slides[R.Selected];
    if(Key==EKeys::K)S.Shade=!S.Shade;
}
