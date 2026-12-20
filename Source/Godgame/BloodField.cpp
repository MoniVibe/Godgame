#include "Genesis.h"
#include "FirstDay.h"
#include "Hearth.h"
#include "SheetBrush.h"
#include "Camera/CameraActor.h"
#include "GameFramework/PlayerController.h"

namespace Biosphere
{
FColor FLesion::Tint(uint8 Pigment)const
{
    if(Age>=Fluid.ScarS)return {195,154,128};
    if(Type==EImpact::Blunt)return {63,38,67};
    if(Age>=Fluid.ScabS)return {78,40,26};
    if(Age>1.5)return (FLinearColor::FromSRGBColor(Pigments[Pigment].Colour)*.58f).ToFColorSRGB();
    return Pigments[Pigment].Colour;
}
void FBloodField::Shed(uint32 Source,FVector2D At,FVector2D Velocity,double Loss,bool Wet,uint8 Pigment)
{
    if(Loss<=0)return;
    if(Loss<Fluid.MinLoss){Dispersed+=Loss;return;}
    // Merge at rest to form a pool. Never duplicate the deposited volume.
    for(int I=Drops.Num()-1;I>=0;I--){
        auto& D=Drops[I];
        if(D.Source!=Source)continue;
        if(D.Wet==Wet&&(D.At-At).SizeSquared()<.018&&D.Age<.42){D.Volume+=float(Loss);return;}
        break;
    }
    if(Drops.Num()==Fluid.MaxTraces){
        Dispersed+=Drops[0].Volume;
        Drops.RemoveAt(0,1,EAllowShrinking::No);
    }
    Drops.Add({At,Velocity,Source,float(Loss),0,Pigment,Wet});
}
void FBloodField::Track(uint32 Source,FVector2D From,FVector2D To,double Scale,double Jaw)
{
    if(From==To)return;
    // Sample the ground actually crossed. Small steps accumulate until a stride.
    for(int I=Tracks.Num()-1;I>=0;--I){
        const auto& Last=Tracks[I];
        if(Last.Source!=Source)continue;
        if((Last.At-To).SizeSquared()<FMath::Square(Fluid.TrackStrideM))return;
        break;
    }
    if(Tracks.Num()==Fluid.MaxTracks)Tracks.RemoveAt(0,1,EAllowShrinking::No);
    Tracks.Add({To,Source,float(Scale),float(Jaw),0});
}
void FBloodField::Age(double Dt,bool Rain)
{
    const float Weather=float(Dt*(Rain?Fluid.WashRate:1.));
    for(auto& Mark:Tracks)Mark.Age+=Weather;
    Tracks.RemoveAll([](const FGroundMark& Mark){return Mark.Age>=Fluid.TrackLifeS;});
    for(auto& D:Drops){
        D.Age+=float(Dt*(!D.Wet&&Rain?Fluid.WashRate:1.));
        D.At+=(D.Velocity+(D.Wet?Fluid.Current:FVector2D::ZeroVector))*Dt;
        D.Velocity*=FMath::Exp(-Dt*(D.Wet?2.:9.));
        if(D.Age>=(D.Wet?Fluid.WaterLifeS:Fluid.GroundLifeS)){Dispersed+=D.Volume;D.Volume=0;}
    }
    Drops.RemoveAll([](const FStain& D){return D.Volume<=0;});
}
static FIntPoint CellKey(FVector2D Point){
    return {FMath::FloorToInt32(Point.X/Fluid.CellM),FMath::FloorToInt32(Point.Y/Fluid.CellM)};
}
FScentGrid::FScentGrid(const FBloodField& Field,bool ReadGround):Wind(Field.Breeze.GetSafeNormal())
{
    // Keep the freshest print per animal in each cell, including at crossings.
    if(ReadGround)for(int I=Field.Tracks.Num()-1;I>=0;--I){
        const auto& Mark=Field.Tracks[I];
        auto& Bucket=Ground.FindOrAdd(CellKey(Mark.At));
        if(Bucket.Num()<FFluidLaw::SourcesPerCell&&
           !Bucket.ContainsByPredicate([&](const FGroundMark& M){return M.Source==Mark.Source;}))
            Bucket.Add(Mark);
    }
    for(const auto& D:Field.Drops){
        const auto At=D.Wet?D.At:D.At+Field.Breeze*D.Age;
        const double Strength=D.Volume/(1.+D.Age*D.Age);
        auto& C=Cells.FindOrAdd(CellKey(At));
        if(C.Strength<Strength)C={At,Strength,D.Source};
    }
}
FScentGrid::FReading FScentGrid::ReadTracks(FVector2D At,uint32 Ignore,double Scale,double Jaw)const
{
    FReading Reading;
    if(Ground.IsEmpty())return Reading;
    const auto Key=CellKey(At);
    const int Radius=FMath::CeilToInt(Fluid.TrackReachM/Fluid.CellM);
    for(int X=-Radius;X<=Radius;X++)for(int Y=-Radius;Y<=Radius;Y++){
        const auto* Bucket=Ground.Find(Key+FIntPoint(X,Y));
        if(!Bucket)continue;
        for(const auto& Mark:*Bucket){
            if(Mark.Source==Ignore)continue;
            const auto Offset=At-Mark.At;
            const double Gap=Offset.Size();
            if(Gap>=Fluid.TrackReachM)continue;
            // Wind carries odour toward the nose, never moves the print itself.
            const double Against=Gap>0?FMath::Max(0.,-(Offset|Wind)/Gap):0.;
            const double Reach=Fluid.TrackReachM*FMath::Lerp(1.,Fluid.UpwindFraction,Against);
            if(Gap>=Reach)continue;
            const bool Danger=Mark.Jaw>0&&CanTake(Mark.Scale,Scale,Jaw);
            if(!Danger&&!(Jaw>0&&CanTake(Scale,Mark.Scale,Mark.Jaw)))continue;
            // Within a cell's width prefer the fresher end, even when standing on a print.
            const double Fade=Gap<=Fluid.CellM?0.:(Gap-Fluid.CellM)/(Reach-Fluid.CellM);
            const double Score=(1.-Mark.Age/Fluid.TrackLifeS)*(1.-Fade);
            auto& Best=Danger?Reading.Danger:Reading.Quarry;
            if(Score>Best.Strength)Best={Mark.At,Score,Mark.Source};
        }
    }
    return Reading;
}
FScentGrid::FCell FScentGrid::Sense(FVector2D At,uint32 Ignore)const
{
    FCell Best;
    if(Cells.IsEmpty())return Best;
    const auto Key=CellKey(At);
    const int Radius=FMath::CeilToInt(Fluid.SmellM/Fluid.CellM);
    for(int X=-Radius;X<=Radius;X++)for(int Y=-Radius;Y<=Radius;Y++){
        const auto* C=Cells.Find(Key+FIntPoint(X,Y));
        if(!C||C->Source==Ignore)continue;
        const double Score=C->Strength*(1.-(At-C->At).Size()/Fluid.SmellM);
        if(Score>FMath::Max(Fluid.MinLoss,Best.Strength))Best={C->At,Score,C->Source};
    }
    return Best;
}
}

void AGenesis::DrawBlood(AHearthHUD& Hud)
{
    using namespace Biosphere;
    if(!Camera||BloodView==EBloodView::Off)return;
    const auto* Field=DayWatch?&DayWatch->Now.BloodField:Plot&&Altitude<=Web.ActiveHeightM?&Plot->Now.Blood:nullptr;
    if(!Field||Field->Drops.IsEmpty())return;
    auto* PC=GetWorld()->GetFirstPlayerController();
    Illumination::FBrush Brush(1,Field->Drops.Num()*72);
    const double Density=BloodView==EBloodView::Full?1.:.35;
    auto Puff=[&](FVector2D At,FVector2D X,FVector2D Y,FLinearColor Hue){
        const auto Clear=Hue.CopyWithNewOpacity(0);
        auto Last=At+X;
        for(int J=1;J<=12;J++){
            const double T=J*UE_DOUBLE_PI/6.;
            const auto Next=At+X*FMath::Cos(T)+Y*FMath::Sin(T);
            Brush.Tri(At,Last,Next,Hue,Clear,Clear);Last=Next;
        }
    };
    struct FLast {FVector2D At;float Age;};
    TMap<uint32,FLast> LastWet;
    for(const auto& D:Field->Drops){
        FVector Point;
        if(DayWatch){
            const auto& Day=*DayWatch;
            const auto Dir=(Day.Up*Radius()+Day.Along*D.At.X+(Day.Up^Day.Along)*D.At.Y).GetSafeNormal();
            Point=Dir*(Radius()+Sample(Dir,false).Height+.035);
        }else{
            Point=Plot->WorldPoint(D.At);
            Point=Point.GetSafeNormal()*(Radius()+Reading.Tide+.08);
        }
        FVector2D At,Edge;
        if(!PC->ProjectWorldLocationToScreen((Point-EyeMetres)*DrawScale,At)||
           !PC->ProjectWorldLocationToScreen((Point-EyeMetres+Camera->GetActorRightVector())*DrawScale,Edge))continue;
        const double Scale=FMath::Min(600.,(At-Edge).Size());
        const double T=D.Age/(D.Wet?Fluid.WaterLifeS:Fluid.GroundLifeS);
        const double Dose=FMath::Min(1.,FMath::Sqrt(D.Volume/.004));
        auto Hue=FLinearColor::FromSRGBColor(Pigments[D.Pigment].Colour);
        Hue*=1.+Pigments[D.Pigment].Glow;
        Hue.A=Density*Dose*(1.-T);
        if(D.Wet){
            const double Curl=D.Source+2.8*D.Age;
            const double Spread=Scale*(.13+.65*T+.10*Dose);
            auto Mist=FMath::Lerp(Hue,FLinearColor(.85f,.18f,.26f,0),T);
            Mist.A=Hue.A*.35;
            Puff(At,{Spread*1.5,0},{0,Spread},Mist);
            if(const auto* Last=LastWet.Find(D.Source);Last&&Last->Age-D.Age<.35f&&(At-Last->At).Size()<Scale){
                const auto Dir=(At-Last->At).GetSafeNormal();
                const FVector2D Normal(-Dir.Y,Dir.X);
                auto Prev=Last->At;
                for(int J=1;J<=5;J++){
                    const double U=J*.2;
                    const auto Next=FMath::Lerp(Last->At,At,U)+Normal*(FMath::Sin(UE_DOUBLE_PI*U)*FMath::Cos(Curl)*Spread*.16);
                    const auto Ink=Hue.CopyWithNewOpacity(Hue.A*.46f);
                    for(int Sign:{-1,1}){
                        const auto Feather=Normal*(Sign*Spread*.46);
                        Brush.Ribbon(Prev,Next,Next+Feather,Prev+Feather,Ink,Ink.CopyWithNewOpacity(0));
                    }
                    Prev=Next;
                }
            }
            LastWet.Add(D.Source,{At,D.Age});
            for(int K:{-1,1}){
                auto Prev=At;
                for(int J=1;J<=6;J++){
                    const double U=J/6.,Angle=Curl+K*U*2.;
                    const auto Next=At+FVector2D(FMath::Cos(Angle),FMath::Sin(Angle))*Spread*U;
                    const auto Delta=(Next-Prev).GetSafeNormal();
                    const auto Side=FVector2D(-Delta.Y,Delta.X)*Spread*(.35-.26*U);
                    const auto Ink=Hue.CopyWithNewOpacity(Hue.A*(.54-.43*U));
                    for(int Sign:{-1,1})Brush.Ribbon(Prev,Next,Next+Side*Sign,Prev+Side*Sign,Ink,Ink.CopyWithNewOpacity(0));
                    Prev=Next;
                }
            }
        }else{
            // Keep the scatter stationary in world space as the camera moves.
            if(DayWatch&&DayWatch->Now.Blocks.ContainsByPredicate([&](const FDayObstacle& B){
                return (B.Point-D.At).SizeSquared()<FMath::Square(B.Radius);
            }))continue;
            const double ScatterPhase=D.At.X*47.+D.At.Y*83.;
            const double PoolSize=FMath::Min(1.,D.Volume/.012);
            const double R=Scale*(.022+.13*PoolSize)*(.91+.24*FMath::Sin(ScatterPhase));
            Hue*=1.-.72*T;Hue.A=Density*(1.-T)*Dose*.89;
            Puff(At,{R,0},{0,R*.67},Hue);
            for(int K=0;K<1+int(PoolSize*3);K++){
                const double Angle=ScatterPhase+K*2.4;
                const auto Drop=At+FVector2D(FMath::Cos(Angle),FMath::Sin(Angle))*R*(1.+.38*K);
                Puff(Drop,{R*.29,0},{0,R*.21},Hue);
            }
        }
    }
    Brush.Submit(Hud);
}
