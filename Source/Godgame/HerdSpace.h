#pragma once
#include "FirstDay.h"

namespace Biosphere
{
struct FHerdSpaceLaw
{
    double ForestNarrowing=.28; // fraction of trail width lost in full woodland
    double Draw=.18,WatchDraw=.13; // share of the distance to nearby company per passage
    double PersonalM=2.6; // preferred centre distance at adult scale
    int Relaxations=4; // simultaneous separation passes
    double GridM=4.; // spacing of cached ground samples for distant sight
};
inline constexpr FHerdSpaceLaw HerdSpace{};

// Local coordinates in metres. Sort along the route to skip distant pairs.
// Reconstruct every passage without advancing the simulation's random stream.
inline void GatherHerd(const FRangeLife& Life,TArray<FVector2D>& At,const TArray<FTraveller>& Bodies)
{
    TArray<int> Order;
    Order.Reserve(At.Num());
    for(int I=0;I<At.Num();I++)if(Life.Elk.IsValidIndex(I)&&Life.Elk[I].Alive()){
        Order.Add(I);
        const auto& Calf=Life.Elk[I];
        if(!Calf.Parent||Life.Step-Calf.Born>=Pasture.AdultSteps)continue;
        const int Parent=Life.Index(false,Calf.Parent);
        if(!At.IsValidIndex(Parent))continue;
        const double Age=FMath::Clamp(double(Life.Step-Calf.Born)/Pasture.AdultSteps,0.,1.);
        const auto Offset=(At[I]-At[Parent]).GetSafeNormal()*FamilyRules.SpacingM;
        At[I]=FMath::Lerp(At[Parent]+Offset,At[I],Age*Age);
    }
    TArray<FVector2D> Push;
    TArray<int> Count;
    Count.SetNumZeroed(At.Num());
    Push.SetNumUninitialized(At.Num());
    for(int Pass=0;Pass<=HerdSpace.Relaxations;Pass++){
        const double Reach=Pass?HerdSpace.PersonalM*2.:NurseryLaw.RallyM;
        for(int I:Order)Push[I]=FVector2D::ZeroVector;
        Order.Sort([&](int A,int B){
            return At[A].X==At[B].X?Life.Elk[A].Id<Life.Elk[B].Id:At[A].X<At[B].X;
        });
        for(int A=0;A<Order.Num();A++){
            const int I=Order[A];
            for(int B=A+1;B<Order.Num();B++){
                const int J=Order[B];
                const auto Delta=At[J]-At[I];
                if(Delta.X>Reach)break;
                if(FMath::Abs(Delta.Y)>Reach)continue;
                const double Gap=Delta.Size();
                if(Gap>=Reach)continue;
                if(!Pass){
                    const auto Pull=Delta*(1.-Gap/Reach);
                    Push[I]+=Pull;Push[J]-=Pull;
                    ++Count[I];++Count[J];
                }else{
                    const double Space=HerdSpace.PersonalM*(Bodies[I].Scale+Bodies[J].Scale)*.5;
                    if(Gap>=Space)continue;
                    const auto Yield=(Gap>0.?Delta/Gap:FVector2D(1.,0.))*((Space-Gap)*.5);
                    Push[I]-=Yield;Push[J]+=Yield;
                }
            }
        }
        for(int I:Order){
            if(!Pass)Push[I]*=(HerdSpace.Draw+HerdSpace.WatchDraw*Caution(Life.Elk[I].Soul))/FMath::Max(1,Count[I]);
            At[I]+=Push[I];
        }
    }
}
}
