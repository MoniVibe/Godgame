#pragma once
#include "Ecology.h"

namespace Biosphere
{
// Dimensions in the same authoring units as the shared coastal skin.
// Nose, trunk and taper form a chain of overlapping discs at the waterline.
struct FWaterBody
{
    double Unit,Nose,Width;
    FWaterBody(const FAnimal& A,const FAxialRig& Rig)
    {
        Unit=SkinUnit(A)*A.BuildScale()*A.Maturity();
        Width=Unit*Rig.Beam*(A.Mode==ELocomotion::Swimmer?21.:27.);
        Unit*=Rig.Length;
        Nose=Unit*(A.Mode==ELocomotion::Swimmer?SwimLaw.Pivot:51.);
    }
    double End(int K)const{return K==0?Nose-Width:K==1?0.:-Unit*32*(K-1);}
    double Radius(int K)const{return K<2?Width:Width*(K==2?.81:.55);}
};

struct FSurfStep
{
    const FPlot& Plot;
    FCommunity& S;
    FVector Up;
    FScentGrid Smell;
    TArray<FSignal> Incoming;
    FSurfStep(FPlot& Field,FVector Normal):Plot(Field),S(Field.Now),Up(Normal),Smell(S.Blood),Incoming(MoveTemp(S.Sounds))
    {
        for(auto& R:S.Scraps)if(++R.Age>=Surf.TraceTicks)S.Litter+=R.Food;
        S.Scraps.RemoveAll([](const FRemains& R){return R.Age>=Surf.TraceTicks;});
        for(const auto& A:S.Animals)if(A.Aquatic()){
            const auto& M=S.Motion.FindOrAdd(A.Id);
            Chains.Add(A.Id,Shape(A,A.Position,A.Heading,M.Path,0));
        }
    }
    FVector Flat(FVector V)const{return FVector::VectorPlaneProject(V,Up);}
    void Emit(FVector At,double Range,double Force,ESignal Kind){
        S.Sounds.Add({At,At,Range,Force,Kind});
    }
    struct FChain
    {
        FVector Point[7];
        double Radius[7];
    };
    TMap<uint32,FChain> Chains;
    FChain Shape(const FAnimal& A,FVector Point,FVector Dir,const FSwimPath& Path,double Stride)const
    {
        const auto& Rig=Plot.Rig(A);
        const FWaterBody Body(A,Rig);
        FChain C;
        FSwimCurve Curve;
        const bool Swim=A.Mode==ELocomotion::Swimmer;
        if(Swim)Curve.Build(Path,Rig,StrokePhase(A,S.Ticks*Web.StepSeconds)+Stride*AxialLaw.WaveRadPerM);
        const FVector Side=Up^Dir;
        for(int I=0;I<7;I++){
            if(Swim){
                const auto XY=Curve.At(13.+22.*I);
                C.Point[I]=Point+(Dir*XY.X+Side*XY.Y)*(Body.Unit/Rig.Length);
                C.Radius[I]=Body.Width*(I<4?1.:1.-(I-3)*.18);
            }else{
                C.Point[I]=Point+Dir*Body.End(FMath::Min(I,3));
                C.Radius[I]=Body.Radius(FMath::Min(I,3));
            }
        }
        return C;
    }
    FVector Avoid(const FAnimal& A,FVector Desired,double Speed)const
    {
        const double Width=FWaterBody(A,Plot.Rig(A)).Width+SwimLaw.MarginM;
        const FVector Side=Up^Desired;
        double Best=SwimLaw.AvoidM+Speed*Web.StepSeconds;
        double Steer=0.;
        for(const auto& Rock:Plot.Reefs){
            const auto D=Rock.Center-A.Position;
            const double Ahead=D|Desired,Across=D|Side;
            if(Ahead<=0||Ahead>Best||FMath::Abs(Across)>Rock.W+Width)continue;
            Best=Ahead;
            Steer=(Across>0?-1.:1.)*(Rock.W+Width-FMath::Abs(Across))/FMath::Max(.22,Ahead-Rock.W);
        }
        return (Desired+Side*Steer).GetSafeNormal();
    }
    bool Clear(const FAnimal& A,const FChain& Next)const
    {
        const auto& Old=Chains.FindChecked(A.Id);
        auto Overlap=[&](int I,FVector Other,double Radius){
            const double R=Next.Radius[I]+Radius;
            const auto Before=Flat(Old.Point[I]-Other);
            const auto Travel=Flat(Next.Point[I]-Old.Point[I]);
            const double T=FMath::Clamp(-(Before|Travel)/FMath::Max(1.e-9,Travel.SizeSquared()),0.,1.);
            return (Before+Travel*T).SizeSquared()+1.e-7<FMath::Min(R*R,Before.SizeSquared());
        };
        for(const auto& Rock:Plot.Reefs)
            for(int I=0;I<7;I++)if(Overlap(I,Rock.Center,Rock.W))return false;
        for(const auto& B:S.Animals){
            if(B.Id==A.Id||!B.Aquatic()||B.Energy<=0||FVector::DistSquared(A.Position,B.Position)>100)continue;
            const auto* Other=Chains.Find(B.Id);
            if(!Other)continue;
            for(int I=0;I<7;I++)for(int J=0;J<7;J++)
                if(Overlap(I,Other->Point[J],Other->Radius[J]))return false;
        }
        return true;
    }
    void Sense(FAnimal& A,FSurfMotion& M,const FAnimal* Threat,bool Covered,FVector& Move)
    {
        float Peak=0;
        FVector Source=M.Danger;
        auto Hear=[&](double Force,FVector Origin){
            if(Force>Peak){Peak=Force;Source=Origin;}
        };
        const auto Trail=Smell.Sense(Plot.LocalPoint(A.Position),A.Id);
        if(Trail.Strength>0)Hear(Surf.Turn+.09,Plot.WorldPoint(Trail.At));
        if(Threat){
            const bool Quiet=Threat->Rest>0||Threat->Energy>=Web.Sated;
            Hear(Quiet?Surf.Look*1.3:Surf.Panic+.22,Threat->Position);
        }
        for(const auto& E:Incoming){
            const auto Ray=E.At-A.Position;
            const double Gap=Ray.Size();
            if(Gap>=E.Range)continue;
            const bool See=(A.Heading|Ray)>-.25*Gap;
            // Peripheral water pressure carries behind a fish, with weaker
            // sensitivity on land where only the sound reaches it.
            double Power=E.Force*(See?1.:A.DepthM>0?.88:.58);
            Power=E.Kind==ESignal::Warning?RelayAlarm(Power,Gap,E.Range):Power*(1.-Gap/E.Range);
            Hear(Power,E.Source);
        }
        const float Old=M.Fear;
        M.Fear=FMath::Max(0.f,Old-float(Web.StepSeconds)*Surf.DecayPerS*(.62f+A.Bold()));
        if(Peak>=Surf.Look&&Peak>M.Fear){
            M.Danger=Source;
            M.Fear=Peak;
            if(Old<Surf.Look|| (Old<Surf.Panic&&Peak>=Surf.Panic))
                M.Delay=1+int((A.Id*17+uint32(A.Soul[ESoulAxis::Bold]+1000)+S.Ticks)%Surf.NoticeTicks);
        }
        if(M.Fear<Surf.Look){M.Delay=0;A.Alarm=0;return;}
        A.Alarm=uint8(FMath::CeilToInt(M.Fear*Habit.AlertTicks));
        const auto Away=Flat(A.Position-M.Danger).GetSafeNormal(UE_SMALL_NUMBER,A.Heading);
        if(M.Delay>0){
            --M.Delay;A.Activity=EActivity::Notice;
            return;
        }
        if(Covered){A.Activity=EActivity::Hide;Move=-Away;return;}
        if(M.Fear<Surf.Turn){
            A.Activity=EActivity::Watch;Move=-Away;return;
        }
        const auto Side=Up^Away;
        if(M.Fear>=Surf.Panic){
            A.Activity=EActivity::Flee;
            Move=(Away+Side*((A.Id&1)?.53:-.53))*Habit.ScoutM;
            S.Sounds.Add({A.Position,M.Danger,Surf.WarningM,M.Fear,ESignal::Warning});
        }else{
            A.Activity=EActivity::Cluster;
            Move=Away*Habit.ScoutM;
            double Best=FMath::Square(Habit.SocialRangeM);
            for(const auto& B:S.Animals)if(!B.Hunter&&A.Id!=B.Id&&B.Aquatic()&&B.Energy>0){
                const auto D=Flat(B.Position-A.Position);
                if(D.SizeSquared()<Best){
                    Best=D.SizeSquared();
                    Move=Away*Habit.ScoutM+D.GetSafeNormal()*(D.Size()-Habit.PersonalSpaceM);
                }
            }
        }
    }
    void Hunt(FAnimal& A,FSurfMotion& M,FAnimal* Prey,FVector& Move,int& Hares)
    {
        if(M.Grip){
            auto* B=S.Animals.FindByPredicate([&](const FAnimal& X){return X.Id==M.Victim&&X.Energy>0;});
            if(B){
                A.Activity=EActivity::Hold;
                B->Activity=EActivity::Struggle;
                Move=B->Position-A.Position;
                const float Portion=B->Energy/M.Grip;
                const float Food=Portion*(1-Surf.ScrapShare);
                B->Energy-=Portion;A.Energy+=Food*Web.FoxEfficiency;
                S.Litter+=Food*(1-Web.FoxEfficiency);
                if(S.Scraps.IsEmpty()||M.Grip==Surf.HoldTicks)S.Scraps.Add({B->Position,0,0});
                auto* Near=&S.Scraps.Last();
                for(auto& R:S.Scraps)if((R.At-B->Position).SizeSquared()<(Near->At-B->Position).SizeSquared())Near=&R;
                Near->Food+=Portion-Food;
                if(--M.Grip==0){
                    Emit(B->Position,Surf.KillM,1.,ESignal::Kill);
                    S.Kills++;S.WaterKills+=B->DepthM>0;Hares--;
                    A.Rest=Web.HuntDelayS;M.Victim=MAX_uint32;A.Activity=EActivity::Feed;
                }
                return;
            }
            M.Grip=0;M.Victim=MAX_uint32;
        }
        const bool Hungry=A.Energy<Web.Sated&&A.Rest<=0;
        for(const auto& B:S.Animals)if(B.Aquatic()&&B.Hunter&&B.Id!=A.Id&&B.Energy>0){
            const auto D=A.Position-B.Position;
            if(D.SizeSquared()>FMath::Square(Habit.PersonalSpaceM*2))continue;
            const double Score=A.BuildScale()-B.BuildScale()+B.Energy-A.Energy;
            if(Score<0||(Score==0&&A.Id>B.Id)||!Hungry){
                A.Activity=EActivity::Yield;Move=D.GetSafeNormal()*Habit.ScoutM;return;
            }
            if(S.Motion.FindRef(B.Id).Grip){A.Activity=EActivity::Contest;Move=-D;return;}
        }
        if(!Hungry)return;
        FRemains* Meal=nullptr;
        double Best=FMath::Square(Surf.TraceM);
        for(auto& R:S.Scraps)if(R.Food>0&&R.Age>Surf.HoldTicks&&(R.At-A.Position).SizeSquared()<Best){
            Meal=&R;Best=(R.At-A.Position).SizeSquared();
        }
        if(Meal&&(!Prey||Best<(Prey->Position-A.Position).SizeSquared())){
            A.Activity=EActivity::Scavenge;Move=Meal->At-A.Position;
            if(Best<FMath::Square(FWaterBody(A,Plot.Rig(A)).Nose+Surf.SlackM)){
                A.Energy+=Meal->Food*Web.FoxEfficiency;S.Litter+=Meal->Food*(1-Web.FoxEfficiency);
                Meal->Food=0;A.Rest=Web.FeedDelayS;S.Meals++;
            }
            return;
        }
        if(!Prey||(Prey->Position-A.Position).Size()>Surf.BurstM){
            const auto Trail=Smell.Sense(Plot.LocalPoint(A.Position),A.Id);
            if(Trail.Strength>0){
                const auto To=Plot.WorldPoint(Trail.At)-A.Position;
                if(Flat(To).Size()>Surf.SlackM){Move=To;A.Activity=EActivity::Track;S.ScentSteps++;return;}
            }
        }
        if(!Prey)return;
        Move=Flat(Prey->Position-A.Position);
        const double Gap=Move.Size();
        const double Reach=FWaterBody(A,Plot.Rig(A)).Nose+FWaterBody(*Prey,Plot.Rig(*Prey)).Width+Surf.SlackM;
        const bool Facing=(Move|A.Heading)>=Surf.StrikeDot*Gap;
        if(M.Miss){M.Miss--;A.Activity=EActivity::Stalk;return;}
        if(Gap<=Reach&&Facing){
            Emit(Prey->Position,Surf.StrikeM,1.18,ESignal::Strike);
            A.Activity=EActivity::Strike;
            auto& Hurt=S.Motion.FindChecked(Prey->Id);
            const bool Slip=Prey->Activity==EActivity::Flee&&Hurt.Speed>Surf.WalkMps&&Gap>Reach-Surf.SlackM*.5;
            const auto& ShapeHit=Chains.FindChecked(Prey->Id);
            const FVector Jaw=A.Position+A.Heading*FWaterBody(A,Plot.Rig(A)).Nose;
            int K=0;
            for(int J=1;J<7;J++)if((Jaw-ShapeHit.Point[J]).SizeSquared()<(Jaw-ShapeHit.Point[K]).SizeSquared())K=J;
            auto& Hit=S.Injuries.FindOrAdd(Prey->Id);
            const double Side=((Prey->Heading^Move)|Up)>0?-1.:1.;
            Hit.Pigment=Prey->Mode==ELocomotion::Amphibian?2:1;
            const int Part=(K<3?3:5)+(Side>0?1:0);
            Hit.Trauma.Receive(Hit.Body,Part,EImpact::Tear,Slip?Fluid.SlipForce:Fluid.BiteForce,
                Fluid.SwimHide,Fluid.SwimBone,Plot.LocalPoint(Plot.Centre+Move.GetSafeNormal()),(13.+22.*K)/160.,Side);
            Hurt.Danger=A.Position;Hurt.Fear=1;Hurt.Delay=0;
            if(Slip){
                Hurt.Drift+=Move.GetSafeNormal()*Fluid.KnockMps;
                M.Miss=Surf.MissTicks;A.Rest=Fluid.SlipDelayS;S.Escapes++;return;
            }
            M.Grip=Surf.HoldTicks;M.Victim=Prey->Id;
            Prey->Activity=EActivity::Struggle;S.Motion.FindChecked(Prey->Id).Owner=A.Id;
        }else if(Gap<Surf.BurstM&&Facing){
            A.Activity=EActivity::Burst;
            Emit(A.Position,Surf.ChaseM,.57,ESignal::Rush);
        }else A.Activity=EActivity::Stalk;
    }
};
}
