#include "Hearth.h"
#include "Genesis.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"

void AHearthHUD::BeginPlay()
{
    Super::BeginPlay();
    Planet=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(this,AGenesis::StaticClass()));
    if(Planet)return;
    Island=Cast<AFirstLight>(UGameplayStatics::GetActorOfClass(this,AFirstLight::StaticClass()));
    for(int I=0;I<11;I++){
        FString File=I<6?FString::Printf(TEXT("Seal%d.png"),I):I<10?FString::Printf(TEXT("Hand%d.png"),I-6):TEXT("Flare.png");
        TArray<uint8> Data;
        FFileHelper::LoadFileToArray(Data,*(FPaths::ProjectContentDir()/TEXT("Seed")/File));
        UTexture2D* Art=FImageUtils::ImportBufferAsTexture2D(Data);
        if(Art&&I<6){Art->Filter=TF_Nearest;Art->UpdateResource();}
        Icons.Add(Art);
    }
}
void AHearthHUD::DrawHUD()
{
    Super::DrawHUD();
    if(Planet&&Canvas){Planet->Draw(*this);return;}
    if(!Island||!Canvas||Icons.Num()<11||Island->State.People.Num()!=18)return;
    AFirstLight& G=*Island;
    auto& S=G.State;
    float U=FMath::Min(Canvas->SizeX/1280.f,Canvas->SizeY/720.f),W=Canvas->SizeX/U,H=Canvas->SizeY/U,C=W/2;
    const FLinearColor Gold(1,.71f,.29f),Cream(1,.94f,.76f),Mint(.29f,1,.72f),Ink(.009f,.018f,.045f,.94f),Blue(.21f,.76f,1),Pink(.88f,.43f,1);
    auto Rect=[&](float X,float Y,float A,float B,FLinearColor Col){DrawRect(Col,X*U,Y*U,A*U,B*U);};
    auto Panel=[&](float X,float Y,float A,float B,bool Lit=false){
        Rect(X+1,Y+3,A,B,FLinearColor(0,0,0,.38f));
        Rect(X,Y,A,B,Lit?Gold:FLinearColor(.54f,.37f,.155f));
        Rect(X+1,Y+1,A-2,B-2,Lit?FLinearColor(.015f,.12f,.16f):Ink);
        if(Lit)Rect(X+1,Y+1,A-2,3,Gold);
    };
    auto Label=[&](const FString& T,float X,float Y,float Size,FLinearColor Col,bool Center=false){
        auto* Font=GEngine->GetLargeFont();
        float A=0,B=0;GetTextSize(T,A,B,Font,1);
        float Scale=Size*U/FMath::Max(1.f,B);
        DrawText(T,Col,X*U-(Center?A*Scale*.5f:0),Y*U,Font,Scale,false);
    };
    auto Art=[&](int I,float X,float Y,float A,float B,FLinearColor Tint=FLinearColor::White){
        if(Icons[I])DrawTexture(Icons[I],X*U,Y*U,A*U,B*U,0,0,1,1,Tint,BLEND_Translucent);
    };
    auto Screen=[&](FVector P){FVector2D R;PlayerOwner->ProjectWorldLocationToScreen(P,R);return R/U;};
    auto Dot=[&](FVector P,float D,FLinearColor Col){auto A=Screen(P);Art(10,A.X-D/2,A.Y-D/2,D,D,Col);};
    auto Circle=[&](FVector P,float R,FLinearColor Col,int Tilt=0){
        FVector2D Prev{};
        for(int J=0;J<=60;J++){
            FVector D=FVector(R,0,0).RotateAngleAxis(J*6,FVector::UpVector).RotateAngleAxis(Tilt,FVector::RightVector);
            auto A=Screen(P+D);
            if(J)DrawLine(Prev.X*U,Prev.Y*U,A.X*U,A.Y*U,Col,1.6*U);
            Prev=A;
        }
    };
    if(!G.Built())Dot(G.Site+FVector(0,0,115),100,Gold.CopyWithNewOpacity(.6f));
    bool Local=G.Active&&G.Tool==5;
    if(S.Rate!=1||Local){
        auto Col=Local?Pink:S.Rate<1?Blue:Gold;
        FVector P=Local?G.Anchor:S.Pocket;
        Dot(P,380,Col.CopyWithNewOpacity(.28f));
        Circle(P,G.PocketRadius,Col);Circle(P,G.PocketRadius,Col.CopyWithNewOpacity(.48f),72);
        for(int I=0;I<50;I++){
            float T=I*.41f+S.Frame*.019f;
            Dot(P+FVector(FMath::Cos(T),FMath::Sin(T),FMath::Sin(T*3)*.43f)*G.PocketRadius,21,Col);
        }
    }
    if(G.Active&&G.Tool==2&&!G.Lob&&S.Mana>0){
        Circle(G.Anchor,G.MendRadius,Mint);
        for(int I=0;I<20;I++)Dot(G.Anchor+FVector(0,0,I*31),100-I*3,Mint.CopyWithNewOpacity(.67f));
    }
    auto Orb=[](FVector A,FVector B,float T){return FMath::Lerp(A,B,T)+FVector(0,0,55+410*FMath::Sin(PI*T));};
    for(auto& O:S.Orbs)Dot(Orb(O.From,O.To,O.Progress),129,Mint);
    if(G.Burst>0)for(int I=0;I<32;I++)Dot(G.Pulse+FVector(300*(1-G.Burst),0,FMath::Sin(G.Burst*PI)*(60+I%5*60)).RotateAngleAxis(I*137.5,FVector::UpVector),34*G.Burst,Gold);
    if(G.Grip>=0&&G.Tool==1){
        auto B=S.People[G.Grip];B.V=G.Sling();B.Flying=true;
        for(int I=0;I<156;I++){
            if(G.Advance(B,G.Radius(G.Grip),G.ScaleAt(B.P)/60))break;
            if(I%6==0){auto P=Screen(B.P);Rect(P.X-4,P.Y-4,8,8,Ink);Rect(P.X-3,P.Y-3,6,6,Gold);}
        }
    }
    if(G.Lob)for(int I=0;I<24;I++)Dot(Orb(G.Anchor,G.Pointer,I/24.f),20,Mint);
    int Queued=0,Mages=0;
    for(auto& B:S.People){
        if(B.Sequence){Queued++;Dot(B.P,85,Pink);}
        if(B.Calling==ECalling::Mage)Mages++;
        if(B.Flying)Dot(B.P,55,Gold);
    }
    float X=G.Mouse.X/U,Y=G.Mouse.Y/U;
    if(!G.Active&&G.Hover>=0){
        auto& B=S.People[G.Hover];
        static const TCHAR* Roles[]={TEXT("Wanderer"),TEXT("Builder"),TEXT("Teacher"),TEXT("Student"),TEXT("Mage")};
        FString T=G.Human(G.Hover)?FString::Printf(TEXT("%s   /   %s   /   %.0f HP"),*G.Names[G.Hover],Roles[int(B.Calling)],B.Health):TEXT("Sunstone   /   building material");
        float L=FMath::Clamp(X-122.f,0.f,W-244.f),Top=FMath::Max(6.f,Y-56);
        Panel(L,Top,244,36);Label(T,L+122,Top+7,20,Cream,true);
    }
    Panel(21,21,225,119);Label(TEXT("G O D G A M E    /    0 1"),38,31,15,Blue);
    Label(TEXT("Hearthmere"),37,47,33,Gold);
    Rect(38,85,190,5,Ink);Rect(38,85,1.9*S.Mana,5,Blue);
    static const TCHAR* Deeds[]={TEXT("Unbound"),TEXT("Lawful"),TEXT("Kind"),TEXT("Wild")};
    Label(FString::Printf(TEXT("%.0f mana   /   %s"),S.Mana,Deeds[G.Hand]),38,92,18,Cream);
    Label(G.Built()?FString::Printf(TEXT("Guild    %d graduates"),Mages):FString::Printf(TEXT("Guild    %d / %d stones"),S.Stones,G.StonesNeeded),38,112,18,Cream);
    Panel(W-346,21,325,72);
    Label(FString::Printf(TEXT("%02d:%02d"),int(S.Hour),int(S.Hour*60)%60),W-330,30,23,Gold);
    Rect(W-329,67,107,3,Cream);Rect(W-333+107*S.Hour/24,62,10,13,Gold);
    for(int I=0;I<3;I++){
        float L=W-210+65*I;
        Panel(L,34,56,44,I==0?G.Back:I==1?G.Pause:G.Slow);
        Label(I==0?TEXT("<<"):I==1?(G.Pause?TEXT(">"):TEXT("II")):TEXT("1/5"),L+28,44,22,Cream,true);
    }
    static const TCHAR* Tools[]={TEXT("Hand"),TEXT("Sling"),TEXT("Mend"),TEXT("Still"),TEXT("Haste"),TEXT("Recall")};
    static const TCHAR* Hints[]={TEXT("Drag sunstones to the golden circle    /    Flick to throw"),TEXT("Pull back to aim    /    Shift queues    /    Space launches"),TEXT("Hold to heal    /    Drag and release to cast"),TEXT("Slow a region    /    Click inside to dispel"),TEXT("Hasten a region    /    Click inside to dispel"),TEXT("Hold over villagers or stones to retrace their motion")};
    for(int I=0;I<6;I++){
        float L=C-256+86*I;
        Panel(L,H-101,81,82,G.Tool==I);
        Label(FString::FromInt(I+1),L+7,H-95,16,Gold);
        Art(I,L+21,H-92,40,40);Label(Tools[I],L+40,H-49,19,Cream,true);
    }
    FString Hint=G.Tool==0&&G.Built()?TEXT("Bring villagers to the guild to study with Ori"):Hints[G.Tool];
    if(Queued)Hint=FString::Printf(TEXT("%d queued    /    Space to launch"),Queued);
    if(G.Back)Hint=FString::Printf(TEXT("Rewinding    /    %.1f seconds left"),G.Past.Num()/60.f);
    Rect(C-258,H-143,516,34,Ink);Label(Hint,C,H-137,20,Cream,true);
    Panel(W-71,H-70,48,48);Label(TEXT("?"),W-47,H-62,28,Gold,true);
    if(G.Book){
        Rect(0,0,W,H,FLinearColor(0,0,.015f,.54f));Panel(C-339,H/2-220,678,440);
        Label(TEXT("First Light    /    Field guide"),C,H/2-196,34,Gold,true);
        static const TCHAR* Lines[]={
        TEXT("Help Nim build the guild or let the village work on its own."),
        TEXT("Set a villager by a stone to recruit a builder. Bring students"),
        TEXT("to the finished guild. Ori teaches mages who heal and earn mana."),
        TEXT("1-6    Powers          Shift + release    Queue          Space    Launch"),
        TEXT("R    Rewind world          S    Slow motion          P    Pause"),
        TEXT("Recall retraces movement. Spent stones stay in the guild."),
        TEXT("Drag the clock slider to change the light."),
        TEXT("Right drag    Orbit      Wheel    Zoom      Arrows    Pan      Home    Reset view"),
        TEXT("N    New dawn           Q    Quit game           Click anywhere to return")};
        for(int I=0;I<9;I++)Label(Lines[I],C,H/2-139+I*37,20,I==8?Gold:Cream,true);
    }
    if(X>0||Y>0)Art(6+G.Hand,X-9,Y-8,57,68);
}
