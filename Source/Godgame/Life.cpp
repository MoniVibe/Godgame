#include "Hearth.h"
#include "Engine/World.h"

float AFirstLight::ScaleAt(FVector P) const
{
    return FVector::Dist2D(State.Pocket,P)<PocketRadius?State.Rate:1;
}
FVector AFirstLight::Floor(FVector P,float Lift) const
{
    FHitResult Hit;
    if(GetWorld()->LineTraceSingleByChannel(Hit,{P.X,P.Y,1800},{P.X,P.Y,-500},ECC_Camera))
        return Hit.ImpactPoint+FVector(0,0,Lift);
    return FVector(P.X,P.Y,Lift);
}
bool AFirstLight::Advance(FHearthBody& B,float R,float Dt) const
{
    B.V.Z-=981*PlanetMassEarths/(PlanetRadiusEarths*PlanetRadiusEarths)*Dt;
    FVector Next=B.P+B.V*Dt;
    FHitResult Hit;
    bool Contact=GetWorld()->SweepSingleByChannel(Hit,B.P,Next,FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(R*.93));
    if(Contact){
        Next=Hit.Location+Hit.Normal*(Hit.PenetrationDepth+2);
        B.V=B.V.MirrorByVector(Hit.Normal)*.52;
    }
    if(Next.Size2D()>1160){
        FVector Out=Next.GetSafeNormal2D();
        Next=Out*1159+FVector(0,0,Next.Z);
        if(FVector::DotProduct(B.V,Out)>0)B.V=B.V.MirrorByVector(Out)*.5;
    }
    B.P=Next;
    if((Contact&&B.V.Size()<155)||Next.Z<-15){
        B.P=Floor(Next,R);B.V=FVector::ZeroVector;B.Flying=false;
    }
    return Contact;
}
void AFirstLight::Resolve(int32 Id)
{
    auto& B=State.People[Id];
    B.Flying=false;B.V=FVector::ZeroVector;
    for(FVector H:Homes){
        if(FVector::Dist2D(B.P,H)<174) B.P=H+((B.P-H).Size2D()<1?FVector::ForwardVector:(B.P-H).GetSafeNormal2D())*174;
    }
    B.P=Floor(B.P,Radius(Id));
    if(Human(Id)||Built()||B.Spent||FVector::Dist2D(B.P,Site)>186)return;
    B.Spent=true;++State.Stones;Pulse=Site;Burst=1;
    for(auto& Person:State.People)if(Person.Cargo==Id)Person.Cargo=-1;
}
void AFirstLight::Heal(FVector P,float Amount)
{
    for(int32 I=0;I<Names.Num();I++){
        auto& A=State.People[I];
        if(FVector::Dist2D(P,A.P)>MendRadius)continue;
        float Gain=FMath::Min(100-A.Health,Amount);
        A.Health+=Gain;State.Mercy+=Gain*.005f;
    }
}
void AFirstLight::MoveLife(int32 Id,float Dt)
{
    auto& B=State.People[Id];
    auto Walk=[&](FVector Goal,float Stop,float Speed){
        if(FVector::Dist2D(Goal,B.P)<Stop)return true;
        FVector D=(Goal-B.P).GetSafeNormal2D();
        double Near=FVector::Dist2D(Goal,B.P);
        FVector Heading=D;
        auto Avoid=[&](FVector H,double R){
            FVector To=H-B.P;
            double Along=To|D,Side=(To^D).Z;
            if(Along<=0||Along>=Near||FMath::Abs(Side)>=R||FVector::Dist2D(H,Goal)<R)return;
            Near=Along;
            Heading=To.GetSafeNormal2D().RotateAngleAxis((Side>=0?1:-1)*FMath::RadiansToDegrees(FMath::Asin(FMath::Min(1.,R/To.Size2D()))),FVector::UpVector);
        };
        for(FVector H:Homes)Avoid(H,173);
        if(Built())Avoid(Site,162);
        B.Facing=Heading.Rotation().Yaw-180;B.Walk+=Dt;
        B.P=Floor(B.P+Heading*Speed*Dt,Radius(Id));
        return false;
    };
    if(B.Calling==ECalling::Builder&&!Built()){
        if(B.Cargo<0){
            double Nearest=1.e9;
            for(int32 I=Names.Num();I<State.People.Num();I++){
                auto& Rock=State.People[I];double D=FVector::Dist2D(Rock.P,B.P);
                if(Rock.Flying||Rock.Spent||Rock.Sequence||Grip==I||Recalled.Contains(I)||D>=Nearest)continue;
                if(State.People.ContainsByPredicate([I](const FHearthBody& A){return A.Cargo==I;}))continue;
                B.Cargo=I;Nearest=D;
            }
        }
        if(B.Cargo>=0){
            auto& Rock=State.People[B.Cargo];
            if(Rock.Spent||Rock.Flying||Recalled.Contains(B.Cargo)){B.Cargo=-1;return;}
            if(Walk(Rock.P,53,WalkSpeed)){
                Walk(Site,50,CarrySpeed);
                Rock.P=B.P+FVector(0,0,78);
                if(FVector::Dist2D(Site,Rock.P)<180)Resolve(B.Cargo);
            }
        }
        return;
    }
    if(Built()&&(B.Calling==ECalling::Builder||B.Calling==ECalling::Student||B.Calling==ECalling::Teacher)){
        if(B.Cargo>=0){auto& Cargo=State.People[B.Cargo];Cargo.P=Floor(Cargo.P,Radius(B.Cargo));B.Cargo=-1;}
        if(B.Calling==ECalling::Builder)B.Calling=ECalling::Student;
        FVector Spot=Site+FVector(193,0,0).RotateAngleAxis(137.51*Id,FVector::UpVector);
        if(Walk(Spot,22,WalkSpeed)&&B.Calling==ECalling::Student){
            for(int32 I=0;I<Names.Num();I++){
                const auto& A=State.People[I];
                if(A.Calling!=ECalling::Teacher||I==Grip||A.Flying||A.Sequence||Recalled.Contains(I)||FVector::Dist2D(Site,A.P)>255)continue;
                B.Lesson+=Dt;
                if(B.Lesson>=TeachingSeconds){B.Calling=ECalling::Mage;Pulse=B.P;Burst=1;}
                break;
            }
        }
        return;
    }
    float Angle=Id*2.4+B.Destination*1.86;
    FVector Goal=FVector(FMath::Cos(Angle),FMath::Sin(Angle),0)*(300+100*((Id+B.Destination*3)%6));
    if(Homes.ContainsByPredicate([Goal](FVector P){return FVector::Dist2D(P,Goal)<180;})||
        FVector::Dist2D(Goal,Site)<170||Walk(Goal,20,WalkSpeed))++B.Destination;
    if(B.Calling==ECalling::Mage)Heal(B.P,3*Dt);
}
void AFirstLight::Step()
{
    constexpr float Dt=1.f/60;
    if(Back){
        for(int I=0;I<3&&!Past.IsEmpty();I++)State=Past.Pop(EAllowShrinking::No);
        return;
    }
    Past.Add(State);
    if(Past.Num()>1080){Past.RemoveAt(0,1,EAllowShrinking::No);RecallFrame--;}
    ++State.Frame;
    State.Hour=FMath::Fmod(State.Hour+24*Dt/DaySeconds,24.f);
    State.Mill+=Dt*ScaleAt(Homes[0]+FVector(300,-240,0));
    if(State.Volley&&State.Frame>=State.Volley){
        int32 Next=MAX_int32;
        for(auto& B:State.People)if(B.Sequence)Next=FMath::Min(Next,B.Sequence);
        State.Volley=0;
        for(auto& B:State.People)if(B.Sequence==Next){B.Sequence=0;B.Flying=true;State.Volley=State.Frame+11;break;}
    }
    if(Active&&Tool==2&&!Lob&&State.Mana>=ChannelCost*Dt){
        Heal(Anchor,HealPerSecond*Dt);State.Mana-=ChannelCost*Dt;
    }
    for(int32 I=State.Orbs.Num()-1;I>=0;--I){
        auto& O=State.Orbs[I];
        O.Progress+=Dt*ScaleAt(FMath::Lerp(O.From,O.To,O.Progress))/FMath::Max(.35,FVector::Dist2D(O.To,O.From)/1000);
        if(O.Progress>=1){Heal(O.To,OrbHealing);Pulse=O.To;Burst=1;State.Orbs.RemoveAt(I);}
    }
    RecallFrame=FMath::Max(0,RecallFrame-2);
    for(int32 I=0;I<State.People.Num();I++){
        auto& B=State.People[I];
        if(B.Spent||B.Sequence||I==Grip)continue;
        if(Recalled.Contains(I)&&Past.IsValidIndex(RecallFrame)){
            const auto& Old=Past[RecallFrame].People[I];
            B.P=Old.P;B.V=Old.V;B.Flying=Old.Flying;B.Facing=Old.Facing;B.Walk=Old.Walk;continue;
        }
        float T=Dt*ScaleAt(B.P);B.Age+=T;
        if(Human(I))State.Mana=FMath::Min(100.f,State.Mana+T*(B.Calling==ECalling::Mage?MageFaithPerSecond:FaithPerSecond));
        if(B.Flying){
            int N=FMath::CeilToInt(T/Dt);
            for(int J=0;J<N&&B.Flying;J++)Advance(B,Radius(I),T/N);
            if(!B.Flying)Resolve(I);
        }else if(Human(I))MoveLife(I,T);
    }
}
