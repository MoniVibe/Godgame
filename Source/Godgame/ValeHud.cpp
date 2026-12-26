#include "ValeView.h"
#include "FolkNames.h"
#include "FolkWords.h"
#include "Genesis.h"
#include "Hearth.h"
#include "Illumination.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/PlayerController.h"

// The land's words: small, out of the way, and beside the hand where the eye already is.
using namespace Vale;
using namespace Illumination;
namespace
{
const TCHAR* const Digit[]={TEXT("1"),TEXT("2"),TEXT("3"),TEXT("4"),TEXT("5"),TEXT("6"),TEXT("7"),TEXT("8"),TEXT("9")};
const FKey DigitKey[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
float Settle(float T){const float Q=1-T;return 1-Q*Q*Q;}
}
// Building: a tray of pictures. Each card says what it costs from the store and what it gives.
void AVale::DrawTray(FSheet& UI,AHearthHUD& Hud)
{
    const auto& Works=Land.Folk().Works;
    const auto& V=Home().V();
    double Wood=V.Goods[Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::Wood)],Stone=0;
    for(int S=0;S<Biosphere::Matter::SubstanceCount;S++)if(FFolkWorks::Bin(S)==1)Stone+=V.Goods[S];
    const int N=FMath::Min<int>(Works.Rows.Num(),9);
    const float A=Settle(MenuOpen),Card=178,Tall=214,Gap=12,Side=104,Pad=20;
    const float Wide=N*(Card+Gap)+Side+Pad*2,X0=(UI.W-Wide)*.5f,Y0=UI.H-Theme.Margin-112-Tall+(1-A)*150;
    UI.Plate(X0-2,Y0-18,Wide+4,Tall+38,20,FLinearColor(.80f,.58f,.24f,.55f*A),FLinearColor(.40f,.28f,.12f,.45f*A));
    UI.Plate(X0,Y0-16,Wide,Tall+34,19,FLinearColor(.035f,.052f,.095f,.95f*A),FLinearColor(.012f,.018f,.040f,.97f*A));
    float X=X0+Pad;
    for(int K=0;K<N;K++,X+=Card+Gap){
        const auto& Q=Works.Rows[K];
        const float Hot=UI.Action(X,Y0,Card,Tall,DigitKey[K]),Y=Y0-Hot*5;
        UI.Plate(X-1.5f,Y-1.5f,Card+3,Tall+3,13,FMath::Lerp(Slate.CopyWithNewOpacity(.28f),Gold,Hot).CopyWithNewOpacity((.28f+.72f*Hot)*A),FMath::Lerp(Slate.CopyWithNewOpacity(.15f),Gold,Hot).CopyWithNewOpacity((.15f+.6f*Hot)*A));
        UI.Plate(X,Y,Card,Tall,12,FLinearColor(.06f,.085f,.14f,A),FLinearColor(.025f,.036f,.068f,A));
        if(Picture.IsValidIndex(K)&&Picture[K])Hud.DrawTexture(Picture[K].Get(),(X+7)*UI.U,(Y+7)*UI.U,(Card-14)*UI.U,113*UI.U,0,0,1,1,FLinearColor(1,1,1,A),BLEND_Opaque);
        UI.Text(Q.Label,X+12,Y+138,Theme.Body*1.08f,Ivory.CopyWithNewOpacity(A));
        UI.Text(Digit[K],X+Card-13,Y+138,Theme.Small,Gold.CopyWithNewOpacity(.8f*A),1);
        const FString Gives=Q.Effect==EWorkEffect::Beds?FString::Printf(TEXT("Sleeps %.0f"),Q.Amount):Q.Effect==EWorkEffect::Keep?FString::Printf(TEXT("Keeps %.0f food"),Q.Amount):
            Q.Effect==EWorkEffect::Field?FString::Printf(TEXT("Grows %.0f food"),Q.Amount):Q.Effect==EWorkEffect::Altar?FString(TEXT("Gathers prayer")):FString(TEXT("Quicker learning"));
        UI.Text(Gives,X+12,Y+161,Theme.Small,Slate.CopyWithNewOpacity(A));
        // Cost: rose when the store is short; it can still be laid out and filled later.
        float Cx=X+12;
        for(int S=0;S<2;S++){
            const double Need=S?Q.Stone:Q.Wood,Have=S?Stone:Wood;
            if(Need<=0)continue;
            const FString T=FString::Printf(TEXT("%.0f %s"),Need,S?TEXT("stone"):TEXT("wood"));
            const float W=UI.Measure(T,Theme.Small)+18;
            const FLinearColor C=Have>=Need?(S?FLinearColor(.40f,.46f,.56f):FLinearColor(.50f,.30f,.12f)):FLinearColor(.55f,.12f,.12f);
            UI.Plate(Cx,Y+180,W,22,11,C.CopyWithNewOpacity(.75f*A),(C*.7f).CopyWithNewOpacity(.75f*A));
            UI.Text(T,Cx+W*.5f,Y+191,Theme.Small,Ivory.CopyWithNewOpacity(A),.5f);Cx+=W+6;
        }
    }
    // The two tools beside them.
    for(int K=0;K<2;K++){
        const float H0=(Tall-Gap)*.5f,Y1=Y0+K*(H0+Gap),W0=Side,Hot=UI.Action(X,Y1,W0,H0,K?EKeys::Delete:EKeys::R),Cx=X+W0*.5f,Cy=Y1+38;
        const FLinearColor C=(K?Rose:Gold).CopyWithNewOpacity(A);
        UI.Plate(X-1.5f,Y1-1.5f,W0+3,H0+3,13,C.CopyWithNewOpacity((.25f+.7f*Hot)*A),C.CopyWithNewOpacity((.12f+.5f*Hot)*A));
        UI.Plate(X,Y1,W0,H0,12,FLinearColor(.06f,.085f,.14f,A),FLinearColor(.025f,.036f,.068f,A));
        if(K){UI.Line(Cx-13,Cy-13,Cx+13,Cy+13,C,3);UI.Line(Cx+13,Cy-13,Cx-13,Cy+13,C,3);}
        else{UI.Line(Cx-20,Cy+18,Cx-5,Cy-18,C,2.6f);UI.Line(Cx+20,Cy+18,Cx+5,Cy-18,C,2.6f);for(int J=0;J<3;J++)UI.Line(Cx,Cy+17-J*13,Cx,Cy+10-J*12,C,2.2f);}
        UI.Text(K?TEXT("Remove"):TEXT("Road"),Cx,Y1+H0-18,Theme.Small,Ivory.CopyWithNewOpacity(A),.5f);
    }
}
// Miracles: a wheel about the hand. The middle holds the prayer to spend and names what the pointer is on.
void AVale::DrawWheel(FSheet& UI)
{
    const auto& R=FRules::Shared();
    const double Prayer=Land.Prayer();
    const int N=FMath::Min<int>(R.Miracles.Num(),9);
    const float A=Settle(MenuOpen),Ring=148*(.55f+.45f*A),Orb=39,Edge=Ring+Orb+34;
    FVector2D C=MenuAt.X<0?FVector2D(UI.W*.5f,UI.H*.5f):MenuAt/UI.U;
    C.X=FMath::Clamp(C.X,double(Edge),double(UI.W-Edge));C.Y=FMath::Clamp(C.Y,double(Edge),double(UI.H-Edge-Theme.Margin-64));
    const float X0=float(C.X),Y0=float(C.Y);
    // Each miracle's mark, drawn on a 24-unit square.
    auto Mark=[&](const FString& Id,float X,float Y,float Size,FLinearColor Tint){
        const float K=Size/24;
        auto Path=[&](std::initializer_list<FVector2D> P){const FVector2D* L=nullptr;for(const auto& Q:P){if(L)UI.Line(X+L->X*K,Y+L->Y*K,X+Q.X*K,Y+Q.Y*K,Tint,1.7f*K);L=&Q;}};
        if(Id==TEXT("rain")){
            Path({{-8,1},{-10,-1},{-9.5,-4},{-7,-5.5},{-5,-5},{-3.5,-8.5},{0,-10},{4,-9},{6,-6},{9,-5},{10.5,-2},{9,1},{-8,1}});
            Path({{-6,4.5},{-7.5,9}});Path({{0,4.5},{-1.5,9}});Path({{6,4.5},{4.5,9}});
        }else if(Id==TEXT("fire")){
            Path({{0,-11},{2,-7},{6,-3},{7.5,2},{6,7},{2.5,10},{-2.5,10},{-6,7},{-7.5,2},{-6,-2},{-3.5,-4},{-3,-1},{-1,-4},{0,-11}});
            Path({{0,1},{3,5},{2,8},{-2,8},{-3,5},{0,1}});
        }else if(Id==TEXT("shield"))Path({{0,-10},{8.5,-7},{8,1},{5,6.5},{0,10},{-5,6.5},{-8,1},{-8.5,-7},{0,-10}});
        else if(Id==TEXT("meteor")){
            UI.Arc(X-3.5f*K,Y+4*K,5.6f*K,0,360,Tint,1.7f*K);Path({{0,-2},{8,-10}});Path({{3,2},{10,-5}});Path({{-5,-4},{1,-10}});
        }else UI.Icon(Id==TEXT("heal")?EGlyph::Leaf:Id==TEXT("bolt")?EGlyph::Bolt:Id==TEXT("plenty")?EGlyph::Sun:EGlyph::Star,X,Y,Size,Tint);
    };
    UI.Arc(X0,Y0,Ring,0,360,Gold.CopyWithNewOpacity(.28f*A),1.4f);
    int Over=-1;float Most=.05f;
    for(int K=0;K<N;K++){
        const auto& Q=R.Miracles[K];
        const float T=-UE_PI*.5f+K*2*UE_PI/N-(1-A)*.7f,X=X0+Ring*FMath::Cos(T),Y=Y0+Ring*FMath::Sin(T);
        const float Hot=UI.Action(X-Orb,Y-Orb,Orb*2,Orb*2,DigitKey[K]),S=Orb+Hot*6;
        const bool Can=Prayer>=Q.Cost;
        if(Hot>Most){Most=Hot;Over=K;}
        const FLinearColor Tone=Can?Q.Colour:FLinearColor(.25f,.28f,.34f);
        for(int J=4;J>0;J--)UI.Plate(X-S-J*4,Y-S-J*4,(S+J*4)*2,(S+J*4)*2,S+J*4,Tone.CopyWithNewOpacity((Can?.045f+.07f*Hot:.02f)*A),Tone.CopyWithNewOpacity((Can?.045f+.07f*Hot:.02f)*A));
        UI.Plate(X-S,Y-S,S*2,S*2,S,(Tone*.62f).CopyWithNewOpacity(.96f*A),(Tone*.09f+FLinearColor(.012f,.018f,.04f)).CopyWithNewOpacity(.97f*A));
        // A light on the glass.
        UI.Plate(X-S*.52f,Y-S*.88f,S*1.04f,S*.52f,S*.26f,FLinearColor(1,1,1,(Can?.20f:.07f)*A),FLinearColor(1,1,1,0));
        UI.Arc(X,Y,S-1,0,360,FMath::Lerp(Gold,Ivory,Hot).CopyWithNewOpacity((Can?.95f:.35f)*A),2);
        Mark(Q.Id,X,Y,34+Hot*4,Can?Ivory.CopyWithNewOpacity(A):Slate.CopyWithNewOpacity(.5f*A));
        const float Lx=X,Ly=Y+S+2;
        const FString Cost=FString::Printf(TEXT("%.0f"),Q.Cost);
        const float W=UI.Measure(Cost,Theme.Small)+16;
        UI.Plate(Lx-W*.5f,Ly-9,W,19,9.5f,FLinearColor(.02f,.03f,.06f,.96f*A),FLinearColor(.02f,.03f,.06f,.96f*A));
        UI.Text(Cost,Lx,Ly,Theme.Small,(Can?Gold:Rose).CopyWithNewOpacity(A),.5f);
    }
    const float In=70;
    UI.Plate(X0-In,Y0-In,In*2,In*2,In,FLinearColor(.045f,.066f,.12f,.92f*A),FLinearColor(.012f,.02f,.045f,.95f*A));
    const float Full=float(Prayer/FMath::Max(1.,Land.PrayerCap()));
    UI.Arc(X0,Y0,In-4,0,360,Slate.CopyWithNewOpacity(.22f*A),4);
    UI.Arc(X0,Y0,In-4,-90,-90+360*FMath::Clamp(Full,0.f,1.f),Gold.CopyWithNewOpacity(A),4);
    if(Over>=0){
        const auto& Q=R.Miracles[Over];
        UI.Text(Q.Label,X0,Y0-14,Theme.Body*1.1f,Ivory.CopyWithNewOpacity(A),.5f);
        UI.Text(Q.Pour>0?TEXT("Hold to pour"):TEXT("Drop or throw"),X0,Y0+9,Theme.Caption,Slate.CopyWithNewOpacity(A),.5f);
        UI.Text(FString::Printf(TEXT("%.0f m"),Q.RadiusM*2),X0,Y0+27,Theme.Caption,Slate.CopyWithNewOpacity(A),.5f);
    }else{
        UI.Text(FString::FormatAsNumber(FMath::FloorToInt(Prayer)),X0,Y0-8,Theme.Head*.9f,Ivory.CopyWithNewOpacity(A),.5f);
        UI.Text(TEXT("Prayer"),X0,Y0+17,Theme.Small,Gold.CopyWithNewOpacity(A),.5f);
    }
}
void AVale::Draw(AHearthHUD& Hud,int W,int H)
{
    FSheet UI(Hud,*World,W,H);
    auto* PC=GetWorld()->GetFirstPlayerController();
    const auto& R=FRules::Shared();
    const auto& Rules=Land.Folk();
    const auto& Works=Rules.Works;
    const FVale& Own=Home();
    const FVale& Here=Land.Grasp(); // the town the hand is over
    const auto& V=Own.V();
    const auto& Vh=Here.V();
    const FHand Hd=Land.Palm();
    const double Prayer=Land.Prayer();
    const float M=Theme.Margin;
    auto Rgb=[](FLinearColor C){const float T=FMath::Max3(C.R,C.G,C.B);C=C*(1/FMath::Max(.2f,T));C.A=1;return FMath::Lerp(C*C,Ivory,.10f).CopyWithNewOpacity(1);};
    auto Count=[](double N){return FString::FormatAsNumber(FMath::FloorToInt(N+.01));};
    // Top left: the village, its people, its regard.
    {
        const double Hour=Land.Hour(),Grace=Own.Grace();
        UI.Card(M,M,286,104,Grace<-.1?Rose:Gold);
        UI.Text(FString::Printf(TEXT("%d people"),V.Living),M+20,M+27,Theme.Head*.82f,Ivory);
        UI.Icon(Land.Night()?EGlyph::Moon:EGlyph::Sun,M+262,M+26,21,Land.Night()?Slate:Gold);
        UI.Text(FString::Printf(TEXT("Day %d   %02d:%02d"),Land.Map->Day+1,int(Hour),int(FMath::Frac(Hour)*60)),M+246,M+27,Theme.Small,Slate,1);
        UI.Text(Grace>.35?TEXT("Loved"):Grace>.08?TEXT("Liked"):Grace>-.08?TEXT("Unknown to them"):Grace>-.35?TEXT("Feared"):TEXT("Hated"),M+20,M+55,Theme.Small,Grace<-.08?Rose:Gold);
        // The bar runs from feared to loved, its middle unknown.
        UI.Rect(M+20,M+77,246,4,Slate.CopyWithNewOpacity(.25f));
        const float Mid=M+143,Reach=float(Grace)*123;
        UI.Rect(FMath::Min(Mid,Mid+Reach),M+76,FMath::Max(2.f,FMath::Abs(Reach)),6,Grace<0?Rose:Gold);
        // The village next door, and whom each side's grown people look to.
        if(const FVale* O=Own.Across()){
            const auto* God=Rules.Gods.Find(O->V().God);
            const FLinearColor C=O->Ours()?Gold:God?God->Colour:Slate;
            const float X=M+300;
            UI.Card(X,M,236,104,C);
            UI.Plate(X+20,M+21,12,12,6,C,C*.8f);
            UI.Text(O->Ours()?FString(TEXT("Yours too")):FolkGod(Rules,O->V().God),X+42,M+27,Theme.Body*1.1f,Ivory);
            UI.Text(FString::Printf(TEXT("%d people"),O->V().Living),X+216,M+27,Theme.Small,Slate,1);
            if(!O->Ours()&&Own.Ours()){
                UI.Text(FString::Printf(TEXT("%d lean to you"),O->Leaning),X+20,M+55,Theme.Small,Gold);
                UI.Text(FString::Printf(TEXT("%d lean away"),Own.Leaning),X+216,M+55,Theme.Small,C,1);
                // One bar for everyone: ours, ours who lean away, theirs who lean to us, theirs.
                const float All=float(FMath::Max(1,Own.Grown+O->Grown)),Wide=196;
                const TPair<int,FLinearColor> Part[]={{Own.Grown-Own.Leaning,Gold},{Own.Leaning,FMath::Lerp(Gold,C,.55f)*.75f},{O->Leaning,FMath::Lerp(C,Gold,.55f)*.75f},{O->Grown-O->Leaning,C}};
                float Px=X+20;
                for(const auto& Q:Part){const float W0=Wide*Q.Key/All;if(W0>0)UI.Rect(Px,M+76,FMath::Max(1.f,W0-1),6,Q.Value.CopyWithNewOpacity(1));Px+=W0;}
            }
        }
        UI.Text(Paused?TEXT("Paused"):Rate>1?FString::Printf(TEXT("x%d"),Rate):FString(),M+266,M+55,Theme.Small,Aqua,1);
    }
    // Top right: what is in store, and prayer.
    {
        double Stone=0;
        for(int S=0;S<Biosphere::Matter::SubstanceCount;S++)if(FFolkWorks::Bin(S)==1)Stone+=V.Goods[S];
        const double Cap=Land.PrayerCap();
        const float X=UI.W-M-286;
        UI.Card(X,M,286,104,Aqua);
        const TPair<const TCHAR*,double> Store[]={{TEXT("Wood"),V.Goods[Biosphere::Matter::SubstanceIndex(&Biosphere::Matter::Wood)]},{TEXT("Stone"),Stone},{TEXT("Food"),V.Granary}};
        for(int K=0;K<3;K++){UI.Text(Store[K].Key,X+52+K*91,M+20,Theme.Caption,Slate,.5f);UI.Text(Count(Store[K].Value),X+52+K*91,M+42,Theme.Body*1.05f,Ivory,.5f);}
        UI.Text(TEXT("Prayer"),X+20,M+70,Theme.Small,Gold);
        UI.Text(FString::Printf(TEXT("%s / %s"),*Count(Prayer),*Count(Cap)),X+266,M+70,Theme.Small,Ivory,1);
        UI.Bar(X+20,M+88,246,float(Prayer/FMath::Max(1.,Cap)),Gold);
    }
    // At rest only two medallions; each opens its menu.
    {
        const float R0=33,Y=UI.H-M-R0-10,X=UI.W*.5f;
        auto Medal=[&](float Cx,FKey Command,const TCHAR* Cap,const TCHAR* Name,bool On,FLinearColor C,TFunctionRef<void(float,float,FLinearColor)> Mark){
            const float Hot=FMath::Max(UI.Action(Cx-R0,Y-R0,R0*2,R0*2,Command),On?1.f:0.f),Q=R0+Hot*3;
            for(int K=3;K>0;K--)UI.Plate(Cx-Q-K*4,Y-Q-K*4,(Q+K*4)*2,(Q+K*4)*2,Q+K*4,C.CopyWithNewOpacity(.035f+.06f*Hot),C.CopyWithNewOpacity(.02f+.04f*Hot));
            UI.Plate(Cx-Q,Y-Q,Q*2,Q*2,Q,FLinearColor(.055f,.085f,.15f,.94f),FLinearColor(.012f,.02f,.045f,.96f));
            UI.Arc(Cx,Y,Q-1,0,360,FMath::Lerp(Gold,Ivory,Hot*.5f),2.2f);
            UI.Arc(Cx,Y,Q-6,0,360,Gold.CopyWithNewOpacity(.35f),1);
            Mark(Cx,Y,FMath::Lerp(Gold,Ivory,Hot));
            if(Hot>.3f&&Menu==EMenu::None)UI.Text(Name,Cx,Y-Q-18,Theme.Small,Ivory.CopyWithNewOpacity(Hot),.5f);
            UI.Plate(Cx-11,Y+Q-9,22,18,9,FLinearColor(.02f,.03f,.06f,1),FLinearColor(.02f,.03f,.06f,1));
            UI.Text(Cap,Cx,Y+Q,Theme.Caption,Gold,.5f);
        };
        Medal(X-46,EKeys::M,TEXT("M"),TEXT("Miracles"),Menu==EMenu::Miracles||Hd.Tool==ETool::Miracle,FLinearColor(.45f,.75f,1.f),[&](float A,float B,FLinearColor C){UI.Icon(EGlyph::Spark,A,B,30,C);});
        Medal(X+46,EKeys::B,TEXT("B"),TEXT("Build"),Menu==EMenu::Build||Hd.Tool==ETool::Place||Hd.Tool==ETool::Road||Hd.Tool==ETool::Raze,Gold,[&](float A,float B,FLinearColor C){
            const FVector2D P[]={{-13,0},{0,-12},{13,0},{9,-3},{9,11},{-9,11},{-9,-3}};
            for(int K=0;K<2;K++)UI.Line(A+P[K].X,B+P[K].Y,A+P[K+1].X,B+P[K+1].Y,C,2.2f);
            for(int K=3;K<6;K++)UI.Line(A+P[K].X,B+P[K].Y,A+P[K+1].X,B+P[K+1].Y,C,2.2f);
            UI.Line(A-3,B+11,A-3,B+3,C,2);UI.Line(A-3,B+3,A+3,B+3,C,2);UI.Line(A+3,B+3,A+3,B+11,C,2);
        });
    }
    if(Menu==EMenu::Build)DrawTray(UI,Hud);
    if(Menu==EMenu::Miracles)DrawWheel(UI);
    // Callings in use, small, at the left.
    {
        float Y=M+128;
        for(int K=0;K<Works.Disciplines.Num();K++){
            const int N=Own.CountCalled(K+1);
            if(!N)continue;
            UI.Plate(M+4,Y-6,12,12,6,Rgb(Works.Disciplines[K].Colour),Rgb(Works.Disciplines[K].Colour)*.8f);
            UI.Text(FString::Printf(TEXT("%s  %d"),*Works.Disciplines[K].Label,N),M+26,Y,Theme.Small,Ivory);
            Y+=22;
        }
    }
    if(Help){
        const TPair<const TCHAR*,const TCHAR*> Lines[]={{TEXT("Right click"),TEXT("Pick up, set down")},{TEXT("Right flick"),TEXT("Throw")},{TEXT("Right hold"),TEXT("Gather, pour, build")},{TEXT("Left drag"),TEXT("Pull the land")},
            {TEXT("Wheel, middle"),TEXT("Zoom, turn")},{TEXT("M   B"),TEXT("Miracles, build")},{TEXT("- =  Space"),TEXT("Speed, pause")},{TEXT("F1  Esc"),TEXT("Hide this, leave")}};
        const float X=UI.W-M-286;float Y=M+134;
        for(const auto& L:Lines){UI.Text(L.Key,X+112,Y,Theme.Small,Gold.CopyWithNewOpacity(.9f),1);UI.Text(L.Value,X+124,Y,Theme.Small,Ivory);Y+=22;}
    }
    if(Land.NoticeFor>0&&!Land.Notice.IsEmpty()){
        const float A=FMath::Min(1.f,Land.NoticeFor),Wide=UI.Measure(Land.Notice,Theme.Body)+44;
        UI.Plate((UI.W-Wide)*.5f,M+6,Wide,38,18,FLinearColor(.02f,.03f,.06f,.72f*A),FLinearColor(.01f,.015f,.035f,.8f*A));
        UI.Text(Land.Notice,UI.W*.5f,M+25,Theme.Body,Ivory.CopyWithNewOpacity(A),.5f);
    }
    // Beside the hand: what it is over, or what letting go would do.
    if(!PC||Menu!=EMenu::None)return;
    auto Spot=[&](const FVector& P,FVector2D& Out){return PC->ProjectWorldLocationToScreen(FVector(P.X*100,-P.Y*100,P.Z*100),Out);};
    FString Big,Small,Tale;FLinearColor Tint=Ivory;FVector At=Hd.P;
    auto Needs=[&](int I){
        const auto& W=Vh.Works[I];const auto& Q=Works.Rows[W.Kind];
        return FString::Printf(TEXT("Wood %.0f/%.0f   Stone %.0f/%.0f   Work %.0f/%.0f"),W.Wood,Q.Wood,W.Stone,Q.Stone,W.Labour,Q.Labour);
    };
    auto What=[&](uint8 S,double N){return S==FGodAct::Food?Count(N)+TEXT(" food"):FString::Printf(TEXT("%.0f %s"),FMath::Max(1.,N),FFolkWorks::Bin(S)==0?TEXT("wood"):TEXT("stone"));};
    switch(Hd.Holds){
    case EThing::Person:{
        Big=FolkName(Rules,Vh,Hd.Id,false);
        if(Hd.Near!=ENear::None){Small=(Hd.Calls?Works.Disciplines[Hd.Calls-1].Label:FString(TEXT("Free")))+TEXT(", by ")+NearWord(Hd.Near);Tint=Hd.Calls?Rgb(Works.Disciplines[Hd.Calls-1].Colour):Ivory;}
        break;
    }
    case EThing::Tree:case EThing::Rock:case EThing::Pile:
        Big=What(Hd.What,Hd.Amount);
        if(Hd.Site>=0){Small=Needs(Hd.Site);Tint=Gold;}
        break;
    default:
        if(Hd.Tool==ETool::Place){Big=Works.Rows[Hd.Row].Label;Small=Hd.Fits?FString(TEXT("Right click to lay out")):Here.Ours()?FString(TEXT("No room here")):TEXT("They pray to ")+FolkGod(Rules,Vh.God);Tint=Hd.Fits?Aqua:Rose;}
        else if(Hd.Tool==ETool::Road){Big=TEXT("Road");Small=Hd.Drawing?FString():FString(TEXT("Hold right and draw"));}
        else if(Hd.Tool==ETool::Miracle){const auto& Q=R.Miracles[Hd.Row];Big=Q.Label;Small=Prayer<Q.Cost?TEXT("Not enough prayer"):Q.Pour>0?TEXT("Hold right to pour"):TEXT("Right click, or flick to throw");Tint=Prayer<Q.Cost?Rose:Rgb(Q.Colour);}
        else if(Hd.Hovers==EThing::Person&&Vh.Folk.IsValidIndex(Hd.HoverIndex)){
            const auto& F=Vh.Folk[Hd.HoverIndex];
            Big=FolkName(Rules,Vh,F.Life.Id,false);
            Small=F.Calling?Works.Disciplines[F.Calling-1].Label:FString();
            if(F.Days&&F.Option!=255)Small+=(Small.IsEmpty()?TEXT(""):TEXT(", "))+Rules.Policy.Options[F.Option].Label;
            if(F.Calling)Tint=Rgb(Works.Disciplines[F.Calling-1].Colour);
            At=Here.People[Hd.HoverIndex].P+FVector(&Here==&Land?FVector2D::ZeroVector:Land.Other,2);
            if(Here.People[Hd.HoverIndex].Moving){Small=TEXT("Moving here");Tint=Gold;}
            // What they would tell of a god.
            if(const auto* Story=Land.Map->StoryOf(Vh,F))Tale=FolkRemembers(Rules,Vh,*Story);
        }else if(Hd.Site>=0){Big=Works.Rows[Vh.Works[Hd.Site].Kind].Label;Small=Needs(Hd.Site);Tint=Gold;}
        else if(Hd.Hovers==EThing::Pile)Big=Hd.HoverIndex==-1||(Hd.HoverIndex>=0&&FFolkWorks::Bin(Here.Piles[Hd.HoverIndex].What)==0)?TEXT("Wood"):Hd.HoverIndex==-3||(Hd.HoverIndex>=0&&Here.Piles[Hd.HoverIndex].What==FGodAct::Food)?TEXT("Food"):TEXT("Stone");
        break;
    }
    FVector2D P;
    if(!Big.IsEmpty()&&Spot(At+FVector(0,0,1.5),P)){
        const float X=float(P.X)/UI.U+46,Y=float(P.Y)/UI.U-22;
        const float Wide=FMath::Max3(UI.Measure(Big,Theme.Body),UI.Measure(Small,Theme.Small),UI.Measure(Tale,Theme.Small))+28;
        const float Tall=(Small.IsEmpty()?32:52)+(Tale.IsEmpty()?0:20),X0=FMath::Min(X,UI.W-Wide-M);
        UI.Plate(X0,Y,Wide,Tall,8,FLinearColor(.02f,.03f,.06f,.66f),FLinearColor(.01f,.015f,.035f,.76f));
        UI.Text(Big,X0+14,Y+17,Theme.Body,Ivory);
        if(!Small.IsEmpty())UI.Text(Small,X0+14,Y+37,Theme.Small,Tint);
        if(!Tale.IsEmpty())UI.Text(Tale,X0+14,Y+Tall-15,Theme.Small,Slate);
    }
}
