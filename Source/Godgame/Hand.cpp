#include "Hearth.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/GameplayStatics.h"

FVector AFirstLight::Sling() const
{
    FVector D=Anchor-Pointer; D.Z=0;
    double Power=ThrowSpeed*FMath::Min(1.,D.Size()/400)*(.63+.37*FMath::Min(1.,Charge/1.2));
    return D.GetSafeNormal()*Power+FVector(0,0,200+.49*Power);
}
void AFirstLight::Press()
{
    Anchor=Pointer;Charge=0;Flick=FVector::ZeroVector;Lob=false;
    if(Tool<2){
        if(Hover<0)return;
        Grip=Hover;auto& B=State.People[Grip];SavedGrip[Grip]=B;
        for(auto& A:State.People)if(A.Cargo==Grip)A.Cargo=-1;
        if(B.Cargo>=0){Resolve(B.Cargo);B.Cargo=-1;}
        B.Flying=false;B.P=Floor(B.P,230);
    }else if(Tool==3||Tool==4){
        float Rate=Tool==3?StillRate:HasteRate;
        if(ScaleAt(Pointer)==Rate)State.Rate=1;
        else if(State.Mana>=PocketCost){State.Mana-=PocketCost;State.Rate=Rate;State.Pocket=Pointer;}
        return;
    }else if(Tool==5){
        RecallFrame=Past.Num();
        for(int32 I=0;I<State.People.Num();++I){
            auto& B=State.People[I];
            if(!B.Spent&&!B.Sequence&&FVector::Dist2D(Anchor,B.P)<PocketRadius)Recalled.Add(I);
        }
    }
    Active=true;
}
void AFirstLight::Release(bool Queue)
{
    if(Grip>=0){
        auto& B=State.People[Grip];
        if((Tool==1&&FVector::Dist2D(Anchor,Pointer)>30)||(Tool==0&&Flick.Size2D()>1580)){
            B.V=Tool==1?Sling():Flick.GetClampedToMaxSize2D(ThrowSpeed*2.5)*.4+FVector(0,0,440);
            if(Queue)B.Sequence=++State.Order;else B.Flying=true;
            ++State.Throws;
        }else{
            Resolve(Grip);
            if(Human(Grip)&&B.Calling!=ECalling::Teacher&&B.Calling!=ECalling::Mage){
                if(FVector::Dist2D(B.P,Site)<255)B.Calling=Built()?ECalling::Student:ECalling::Builder;
                else if(!Built())for(int32 I=Names.Num();I<State.People.Num();I++)
                    if(!State.People[I].Spent&&FVector::Dist2D(State.People[I].P,B.P)<160)B.Calling=ECalling::Builder;
            }
        }
        Grip=-1;
    }else if(Tool==2&&Lob&&State.Mana>=OrbCost){
        State.Mana-=OrbCost;State.Orbs.Add(FGrace{Anchor,Pointer,0});
    }
    Cancel();
}
void AFirstLight::Cancel()
{
    if(Grip>=0){
        auto& B=State.People[Grip];B.P=SavedGrip[Grip].P;B.V=SavedGrip[Grip].V;B.Flying=SavedGrip[Grip].Flying;Grip=-1;
    }
    for(int32 I:Recalled){
        auto& B=State.People[I]; if(!B.Flying&&!B.Spent)B.P=Floor(B.P,Radius(I));
    }
    Recalled.Reset();Active=false;Dial=false;Lob=false;
}
void AFirstLight::Controls(float Dt)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto Down=[PC](FKey Key){return PC->IsInputKeyDown(Key);};
    auto Key=[PC](FKey K){return PC->WasInputKeyJustPressed(K);};
    int32 W,H; PC->GetViewportSize(W,H);if(W<=0||H<=0)return;
    double U=FMath::Min(W/1280.,H/720.);
    FVector2D OldMouse=Mouse;
    float MX=0,MY=0;
    if(PC->GetMousePosition(MX,MY))Mouse={MX,MY};
    double X=Mouse.X/U,Y=Mouse.Y/U,C=W/(2*U),Bottom=H/U;
    bool Click=Key(EKeys::LeftMouseButton),Held=Down(EKeys::LeftMouseButton);
    if(Key(EKeys::G)){UGameplayStatics::OpenLevel(this,FName(TEXT("Genesis")));return;}
    if(!Held)RewindButton=false;
    if(Key(EKeys::F1)||Key(EKeys::H)||(Click&&X>C*2-80&&Y>Bottom-83)){Cancel();Book=!Book;return;}
    if(Book){
        if(Key(EKeys::Escape)||Click)Book=false;
        if(Key(EKeys::Q))UKismetSystemLibrary::QuitGame(this,PC,EQuitPreference::Quit,false);
        if(Key(EKeys::N)){
            UGameplayStatics::OpenLevel(this,FName(TEXT("Hearthmere")));
        }
        return;
    }
    if(Key(EKeys::Escape)){if(!Active&&State.Rate==1)Book=true;else if(!Active)State.Rate=1;Cancel();return;}
    if(Key(EKeys::P))Pause=!Pause;
    if(Key(EKeys::S))Slow=!Slow;
    if(Key(EKeys::SpaceBar))State.Volley=State.Frame+1;
    const FKey Spells[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six};
    for(int I=0;I<6;I++)if(Key(Spells[I])||(Click&&Y>=Bottom-104&&X>=C-258+86*I&&X<C-172+86*I)){Cancel();Tool=I;return;}
    if(Click&&Y<98&&X>2*C-350){
        if(X<2*C-215)Dial=true;
        else if(X<2*C-150)RewindButton=true;
        else if(X<2*C-85)Pause=!Pause;
        else Slow=!Slow;
        Click=false;
    }
    if(Dial){State.Hour=FMath::Clamp((X-2*C+329)/107,0.,.9999)*24;if(!Held)Dial=false;return;}
    if(Back&&!Down(EKeys::R)&&!RewindButton){
        for(int I=0;I<State.People.Num();I++){
            auto& B=State.People[I];
            if(!B.Flying&&!B.Spent&&!B.Sequence&&B.P.Z>Floor(B.P,Radius(I)).Z+110){B.Flying=true;B.V=FVector::ZeroVector;}
        }
    }
    Back=Down(EKeys::R)||RewindButton;
    if(Back){Cancel();return;}
    if(Down(EKeys::RightMouseButton)){
        Azimuth+=(Mouse.X-OldMouse.X)*.28;Pitch=FMath::Clamp(Pitch+float(Mouse.Y-OldMouse.Y)*.18f,23.f,78.f);
    }
    if(Key(EKeys::MouseScrollUp))Distance=FMath::Max(1350.f,Distance*.88f);
    if(Key(EKeys::MouseScrollDown))Distance=FMath::Min(7400.f,Distance*1.14f);
    FVector Pan((int)Down(EKeys::Up)-(int)Down(EKeys::Down),(int)Down(EKeys::Right)-(int)Down(EKeys::Left),0);
    Focus=(Focus+Pan.RotateAngleAxis(Azimuth,FVector::UpVector)*Dt*950).GetClampedToMaxSize(1350);
    if(Key(EKeys::Home)){Focus=FVector::ZeroVector;Distance=4850;Pitch=42;Azimuth=-10;}
    FVector Origin,Dir,Last=Pointer;
    if(!PC->DeprojectMousePositionToWorld(Origin,Dir))return;
    FHitResult Hit;
    if(GetWorld()->LineTraceSingleByChannel(Hit,Origin,Origin+Dir*30000,ECC_Camera))Pointer=Hit.ImpactPoint;
    else if(Dir.Z<-.001)Pointer=Origin-Dir*(Origin.Z/Dir.Z);
    Hover=-1;double Best=FMath::Max(20.,H*145./Distance);
    for(int32 I=0;I<State.People.Num();I++){
        auto& B=State.People[I];if(B.Spent||B.Sequence)continue;
        FVector2D Loc;
        if(PC->ProjectWorldLocationToScreen(B.P+FVector(0,0,Human(I)?18:0),Loc)){
            double D=FVector2D::Distance(Loc,Mouse);
            if(D<Best){Hover=I;Best=D;}
        }
    }
    if(Click&&(Hover>=0||Pointer.Size2D()<1300))Press();
    if(!Active)return;
    Charge+=Dt;
    if(Tool==0&&Grip>=0){
        State.People[Grip].P=Floor(Pointer.GetClampedToMaxSize2D(1145),230);
        if(!Click)Flick=FMath::Lerp(Flick,(Pointer-Last).GetSafeNormal2D()*FVector::Dist2D(Pointer,Last)/FMath::Max(.003f,Dt),1.-FMath::Exp(-22*Dt));
    }
    if(Tool==2&&FVector::Dist2D(Anchor,Pointer)>85)Lob=true;
    if(!Held)Release(Down(EKeys::LeftShift)||Down(EKeys::RightShift));
}
void AFirstLight::Tick(float Dt)
{
    Super::Tick(Dt);
    if(!Eye)return;
    Dt=FMath::Min(Dt,.12f);Controls(Dt);
    if(!Book&&(!Pause||Back)){
        Debt+=Dt*(Slow&&!Back?.2f:1.f);
        while(Debt>=1.f/60){Step();Debt-=1.f/60;}
    }
    Display(Dt);
}
