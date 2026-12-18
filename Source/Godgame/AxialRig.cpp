#include "AxialRig.h"

namespace Biosphere
{
Primordial::FBodyPlan PelagicAncestor()
{
    using namespace Primordial;
    FBodyPlan G;
    G.Length=1;
    for(int I=0;I<4;I++)G.Spine[I].Pairs=Bit(EPart::Fin);
    G.Spine[5].Pairs=Bit(EPart::Eye);
    return G;
}
FAxialRig FAxialRig::Express(const Primordial::FBodyPlan& G)
{
    FAxialRig R;
    double Span=0,Width=0;
    for(int I=0;I<G.Count;I++){
        Span+=G.Spine[I].Span;
        Width+=G.Spine[I].Radius;
    }
    R.Rings=G.Count;
    R.Length=FMath::Clamp(G.Length*FMath::Pow(Span/6.,.78),.65,2.1);
    R.Beam=FMath::Clamp(G.Girth*Width/G.Count,.51,1.48);
    R.Fin=FMath::Clamp(FMath::Sqrt(double(G.FinLength)*G.FinBreadth),.48,1.65);
    R.Flex=FMath::Clamp(.5+.065*(G.Count-6)+.48*(G.Sweep-.5)-.29*(R.Beam-1),.08,.97);
    R.Eye=G.Eyes()?G.Lens:0.;
    // A broad muscle bed pays for thrust. Undulation loses energy on long
    // straight runs. Shorter bodies and large control surfaces turn quickly.
    const double Thrust=FMath::Sqrt(R.Beam)*(1.+.26*(R.Length-1.));
    R.Drive=FMath::Clamp(Thrust/(1.+.34*(R.Flex-.5)+.16*(R.Fin-1.)+.46*FMath::Square(R.Beam-1.)),.68,1.38);
    R.Steer=FMath::Clamp((.54+.46*R.Fin)*(.55+.9*R.Flex)/FMath::Sqrt(R.Length*R.Beam),.6,1.75);
    R.Cost=.48+.28*R.Length*R.Beam*R.Beam+.1*R.Fin*R.Fin+.08*R.Rings/6.+.06*R.Eye*R.Eye;
    return R;
}
FAxialRig FAxialRig::Blend(const FAxialRig& A,const FAxialRig& B,double T)
{
    FAxialRig R=A;
    for(auto Field:{&FAxialRig::Length,&FAxialRig::Beam,&FAxialRig::Flex,&FAxialRig::Fin,
            &FAxialRig::Drive,&FAxialRig::Steer,&FAxialRig::Cost,&FAxialRig::Eye})
        R.*Field=FMath::Lerp(A.*Field,B.*Field,T);
    R.Rings=FMath::RoundToInt(FMath::Lerp(double(A.Rings),double(B.Rings),T));
    return R;
}
static double RouteCost(const FAxialRig& R,const FWatercourse& W)
{
    const double Transit=W.StraightM/R.Drive+W.Turns/R.Steer;
    const double Clearance=R.Beam+.29*R.Fin+.42*R.Length*(1.-R.Flex);
    const double Reach=R.Length*(.45+.55*R.Flex);
    return Transit*(1.+AxialLaw.Metabolic*R.Cost)
        +AxialLaw.Collision*W.Turns*FMath::Square(FMath::Max(0.,Clearance-W.GapWidths))
        +AxialLaw.MissedFood*FMath::Max(0.,W.ReachM-Reach)
        +AxialLaw.Vision*W.Light*W.Turns*FMath::Square(FMath::Max(0.,1.-R.Eye));
}
TArray<FAxialRig> Descend(const FWatercourse& Water,int Seed,bool Report)
{
    auto Parent=PelagicAncestor();
    FRandomStream Stream(Seed);
    TArray<FAxialRig> Path;
    double Best=DBL_MAX;
    for(int Gen=0;Gen<=AxialLaw.Generations;Gen++){
        auto Winner=Parent;
        for(int I=0;Gen&&I<Primordial::BodyRules.Trials;I++){
            auto Child=Parent;
            Child.Vary(Stream);
            const double Cost=RouteCost(FAxialRig::Express(Child),Water);
            if(Cost<Best){Best=Cost;Winner=Child;}
        }
        Parent=Winner;
        const auto R=FAxialRig::Express(Parent);
        Path.Add(R);
        Best=RouteCost(R,Water);
        if(Report&&(Gen%12==0||Gen==AxialLaw.Generations))
            UE_LOG(LogTemp,Display,TEXT("Spine route=%s seed=%d gen=%d genome=%u rings=%d length=%.3f width=%.3f flex=%.3f fins=%.3f speed=%.3f steer=%.3f upkeep=%.3f routeCost=%.3f"),
                Water.Route,Seed,Gen,Parent.Signature(),R.Rings,R.Length,R.Beam,R.Flex,R.Fin,R.Drive,R.Steer,R.Cost,Best);
    }
    return Path;
}
}
