#include "Illumination.h"
#include "ValeView.h"
#include "Genesis.h"
#include "Hearth.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "SheetBrush.h"

namespace Illumination
{
namespace
{

// Canvas scales its old string raster after rendering. Pick the actual
// point size before measuring so the glyphs stay sharp on a large monitor.
struct FInscription final : FCanvasTextStringViewItem
{
    FInscription(const FString& S,float Height,float Unit,FLinearColor Tint)
        :FCanvasTextStringViewItem(FVector2D::ZeroVector,FStringView(S),
            FSlateFontInfo(GEngine->GetLargeFont(),FMath::Max(6.f,FMath::RoundToFloat(Unit*Height*.64f)),
                Height>=25.f?FName(TEXT("Bold")):FName(TEXT("Regular"))),Tint){}
    FVector2D Bounds() const{return GetTextSize(1.f);}
};
}

FKey CommandFor(const FString& Hint)
{
    // A range or a gesture describes an input, not a single command.
    if(Hint==TEXT("Space"))return EKeys::SpaceBar;
    if(Hint==TEXT("Esc"))return EKeys::Escape;
    if(Hint.Len()==1&&Hint[0]>='0'&&Hint[0]<='9'){
        static const FKey Digits[]={EKeys::Zero,EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,
            EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
        return Digits[Hint[0]-'0'];
    }
    if((Hint.Len()==1&&Hint[0]>='A'&&Hint[0]<='Z')||Hint==TEXT("Tab")||Hint==TEXT("Home")||
        Hint==TEXT("F1")||Hint==TEXT("F9")||Hint==TEXT("Left")||Hint==TEXT("Right")||
        Hint==TEXT("Enter")||Hint==TEXT("Up")||Hint==TEXT("Down"))return FKey(FName(*Hint));
    return FKey();
}
void FTargets::Add(FBox2D Bounds,FKey Key,int Orbit)
{
    Areas.Add(FArea{Bounds,Key,Orbit});
}
const FTargets::FArea* FTargets::Find(FVector2D Pixel) const
{
    for(int I=Areas.Num()-1;I>=0;--I){
        const FBox2D& B=Areas[I].Bounds;
        if(Pixel.X>=B.Min.X&&Pixel.Y>=B.Min.Y&&Pixel.X<B.Max.X&&Pixel.Y<B.Max.Y)return &Areas[I];
    }
    return nullptr;
}
FKey FTargets::Hit(FVector2D Pixel) const
{
    const FArea* A=Find(Pixel);
    return A?A->Key:FKey();
}
void FTargets::Step(FVector2D Pixel,bool Click,bool Held,float Dt)
{
    const FArea* A=Find(Pixel);
    Inside=A!=nullptr;
    Captured=Held&&(Captured||Inside);
    HoverOrbit=A?A->Orbit:INDEX_NONE;
    const FKey Next=A?A->Key:FKey();
    Pressed=Click?Next:FKey();
    if(Next!=Hover){
        Previous=Hover;Trail=Light;
        Hover=Next;Light=0;
    }
    const float StepSize=FMath::Clamp(Dt/Theme.HoverSeconds,0.f,1.f);
    Light=Click?1.f:FMath::Min(1.f,Light+StepSize);
    Trail=FMath::Max(0.f,Trail-StepSize);
}
float FTargets::Highlight(FKey Key) const
{
    if(!Key.IsValid())return 0;
    return Key==Hover?Light:Key==Previous?Trail:0.f;
}

FSheet::FSheet(AHearthHUD& In,const AGenesis& Scene,int WidthPx,int HeightPx):Hud(In),Targets(Scene.HUDTargets)
{
    Targets.Viewport=FIntPoint(WidthPx,HeightPx);
    U=FMath::Max(.001f,FMath::Min(WidthPx/Theme.DesignWidth,HeightPx/Theme.DesignHeight));
    W=WidthPx/U;H=HeightPx/U;
    const float T=FMath::Clamp(float(Scene.UIAge)/Theme.EnterSeconds,0.f,1.f);
    Enter=Scene.ReducedMotion?1.f:1.f-(1.f-T)*(1.f-T)*(1.f-T);
    Time=Scene.ReducedMotion?0.f:float(Scene.UITime);
}
FLinearColor FSheet::Fade(FLinearColor Tint) const
{
    Tint.A*=.85f+.15f*Enter;
    return Tint;
}
float FSheet::Measure(const FString& S,float Height) const
{
    return S.IsEmpty()?0.f:float(FInscription(S,Height,U,Ivory).Bounds().X/U);
}
void FSheet::Text(const FString& S,float X,float Y,float Height,FLinearColor Tint,float Pivot,float MaxWidth) const
{
    if(S.IsEmpty()||Tint.A<=0||Height<=0)return;
    FInscription Item(S,Height,U,Fade(Tint));
    const FVector2D Bounds=Item.Bounds();
    const float Fit=MaxWidth>0&&Bounds.X>MaxWidth*U?MaxWidth*U/Bounds.X:1.f;
    Item.Scale=FVector2D(Fit,Fit);
    Item.Position=FVector2D(FMath::RoundToDouble(X*U-Bounds.X*Pivot*Fit),FMath::RoundToDouble(Y*U-Bounds.Y*.5*Fit));
    Hud.SheetCanvas()->DrawItem(Item);
}
void FSheet::Line(float X,float Y,float X2,float Y2,FLinearColor Tint,float Thickness) const
{
    FBrush B(U,6);B.Stroke({X,Y},{X2,Y2},Fade(Tint),Thickness);B.Submit(Hud);
}
void FSheet::Rect(float X,float Y,float Width,float Height,FLinearColor Tint) const
{
    if(Width>0&&Height>0)Hud.DrawRect(Fade(Tint),X*U,Y*U,Width*U,Height*U);
}
void FSheet::Arc(float X,float Y,float Radius,float Begin,float End,FLinearColor Tint,float Thickness) const
{
    FBrush B(U,160);B.Ring({X,Y},Radius,Begin,End,Fade(Tint),Thickness);B.Submit(Hud);
}
void FSheet::Plate(float X,float Y,float Width,float Height,float Radius,FLinearColor Top,FLinearColor Bottom) const
{
    if(Height<=0||Width<=0)return;
    const float R=FMath::Min3(.5f*Width,.5f*Height,Radius);
    const FVector2D C(X+Width*.5f,Y+Height*.5f);
    const FVector2D Corners[]={{X+Width-R,Y+R},{X+Width-R,Y+Height-R},{X+R,Y+Height-R},{X+R,Y+R}};
    FBrush B(U,96);
    Top=Fade(Top);Bottom=Fade(Bottom);
    const auto Middle=FMath::Lerp(Top,Bottom,.5f);
    FVector2D Prev(X+R,Y),EdgePrev(X+R,Y-1/U);
    FLinearColor Last=Top;
    for(int K=0;K<4;K++)for(int J=0;J<=6;J++){
        const float Theta=(K-1+J/6.f)*UE_PI*.5f;
        const FVector2D Dir(FMath::Cos(Theta),FMath::Sin(Theta));
        const FVector2D Next=Corners[K]+Dir*R;
        const FVector2D EdgeNext=Next+Dir/U;
        const auto Color=FMath::Lerp(Top,Bottom,float(Next.Y-Y)/Height);
        B.Tri(C,Prev,Next,Middle,Last,Color);
        B.Ribbon(Prev,Next,EdgeNext,EdgePrev,Color,Color.CopyWithNewOpacity(0));
        Prev=Next;EdgePrev=EdgeNext;Last=Color;
    }
    B.Submit(Hud);
}
void FSheet::Card(float X,float Y,float Width,float Height,FLinearColor Accent) const
{
    Action(X,Y,Width,Height,FKey());
    const float R=FMath::Min(15.f,Height*.26f);
    Plate(X-1,Y+3,Width+2,Height+2,R+1,FLinearColor(0,0,0,.02f),FLinearColor(0,0,0,.23f));
    Plate(X,Y,Width,Height,R,Accent.CopyWithNewOpacity(.48f),Slate.CopyWithNewOpacity(.15f));
    Plate(X+1,Y+1,Width-2,Height-2,R-1,FLinearColor(.013f,.034f,.068f,.958f),Ink);
    const float Span=FMath::Min(Width*.27f,104.f)*(.55f+.45f*Enter);
    Line(X+R,Y+.5f,X+R+Span,Y+.5f,Accent,1.45f);
}
void FSheet::Bar(float X,float Y,float Width,float Progress,FLinearColor Accent) const
{
    const float Fill=Width*FMath::Clamp(Progress,0.f,1.f);
    Rect(X,Y,Width,4,Slate.CopyWithNewOpacity(.19f));
    Rect(X,Y,Fill*(.8f+.2f*Enter),4,Accent);
}
void FSheet::Key(const FString& Label,float X,float Y,float Width,float Height) const
{
    Plate(X,Y-Height*.5f,Width,Height,6,Slate.CopyWithNewOpacity(.48f),Slate.CopyWithNewOpacity(.22f));
    Plate(X+1,Y-Height*.5f+1,Width-2,Height-2,5,FLinearColor(.044f,.094f,.143f),FLinearColor(.023f,.048f,.091f));
    Text(Label,X+Width*.5f,Y,Theme.Small,Ivory,.5f,Width-6);
}
float FSheet::Action(float X,float Y,float Width,float Height,FKey Command,int Orbit) const
{
    Targets.Add(FBox2D(FVector2D(X*U,Y*U),FVector2D((X+Width)*U,(Y+Height)*U)),Command,Orbit);
    return Targets.Highlight(Command);
}
void FSheet::Dock(std::initializer_list<FHint> Hints) const
{
    if(!Hints.size())return;
    struct FExtent {float Key,Action;};
    TArray<FExtent,TInlineAllocator<16>> Spans;
    float Total=0;
    constexpr float Gap=24,Pad=21,Inset=9;
    for(auto& Hint:Hints){
        FExtent P{FMath::Max(27.f,Measure(Hint.Key,Theme.Small)+15),Measure(Hint.Action,Theme.Body)};
        Total+=P.Key+Inset+P.Action+Gap;
        Spans.Add(P);
    }
    Total-=Gap;
    const float Fit=FMath::Min(1.f,(W-2*(Theme.Margin+Pad))/Total);
    const float Width=Total*Fit+2*Pad,Y=H-49+(1-Enter)*11;
    float X=(W-Width)*.5f;
    Action(X,Y-27,Width,54,FKey());
    Plate(X,Y-27,Width,54,18,Slate.CopyWithNewOpacity(.43f),Slate.CopyWithNewOpacity(.18f));
    Plate(X+1,Y-26,Width-2,52,17,FLinearColor(.011f,.027f,.056f,.976f),Ink);
    X+=Pad;
    int J=0;
    for(auto& Hint:Hints){
        const auto& P=Spans[J++];
        const auto Command=CommandFor(Hint.Key);
        float Hover=0;
        if(Command.IsValid()){
            const float Span=(P.Key+Inset+P.Action+Gap)*Fit,Left=X-Gap*.5f*Fit;
            Hover=Action(Left,Y-24,Span,48,Command);
            if(Hover>0){
                const auto Hue=Targets.Pressed==Command?Gold:Aqua;
                Plate(Left+2,Y-20,Span-4,40,11,Hue.CopyWithNewOpacity(.22f*Hover),Hue.CopyWithNewOpacity(.06f*Hover));
                const float Mid=Left+Span*.5f,Half=Span*.35f*Hover;
                Line(Mid-Half,Y+20,Mid+Half,Y+20,Hue.CopyWithNewOpacity(Hover),1.7f);
            }
            Key(Hint.Key,X,Y,P.Key*Fit);
        }else Text(Hint.Key,X+P.Key*.5f*Fit,Y,Theme.Small,Slate,.5f,P.Key*Fit);
        X+=(P.Key+Inset)*Fit;
        Text(Hint.Action,X,Y,Theme.Body,Command.IsValid()?FMath::Lerp(Ivory,Aqua,Hover):Slate,0,P.Action*Fit);
        X+=(P.Action+Gap)*Fit;
    }
}
void FSheet::Icon(EGlyph Glyph,float X,float Y,float Size,FLinearColor Tint) const
{
    FBrush B(U,240);
    const float Unit=Size/24.f;
    const float Stroke=FMath::Max(1.25f/U,Unit*1.55f);
    const FLinearColor Metal=Fade(Tint);
    const FVector2D Centre(X,Y);
    auto P=[&](double A,double D){return Centre+FVector2D(A,D)*Unit;};
    auto Dot=[&](float A,float D,float R){B.Fill(P(A,D),FVector2D(R,R)*Unit,Metal);};
    auto Path=[&](std::initializer_list<FVector2D> Points){
        FVector2D A=Centre;bool Started=false;
        for(auto Q:Points){
            const FVector2D Next=P(Q.X,Q.Y);
            if(Started)B.Stroke(A,Next,Metal,Stroke);
            A=Next;Started=true;
        }
    };
    auto Glint=[&](FVector2D C,float Width,float Height){
        FVector2D Last=C+FVector2D(0,-Height);
        for(int I=1;I<=8;I++){
            const float Theta=(I-2)*UE_PI*.25f;
            FVector2D Next=C+FVector2D(Width*FMath::Cos(Theta),Height*FMath::Sin(Theta))*(I%2?.34:1.);
            B.Tri(C,Last,Next,Metal,Metal,Metal);Last=Next;
        }
    };
    switch(Glyph){
    case EGlyph::Sun:
        Dot(0,0,5.6f);
        for(int I=0;I<12;I++){
            const float A=I*UE_PI/6+Time*.1f;
            auto Ray=FVector2D(FMath::Cos(A),FMath::Sin(A))*Unit;
            B.Stroke(Centre+Ray*7.2,Centre+Ray*(I%2?9.5:11.8),Metal,Stroke);
        }
        break;
    case EGlyph::Moon:
        B.Ring(P(-1,0),9*Unit,15,261,Metal,Stroke);
        B.Ring(P(6,-6),8.6f*Unit,79,202,Metal,Stroke);
        Glint(P(6,-6),4*Unit,5*Unit);
        break;
    case EGlyph::Orbit:{
        B.Ring(Centre,7.6f*Unit,0,360,Metal,Stroke);
        const float Rot=-.46f+.13f*FMath::Sin(Time*.55f);
        auto Tilt=[&](float A){
            return P(12*FMath::Cos(A)*FMath::Cos(Rot)-3*FMath::Sin(A)*FMath::Sin(Rot),
                12*FMath::Cos(A)*FMath::Sin(Rot)+3*FMath::Sin(A)*FMath::Cos(Rot));
        };
        FVector2D A=Tilt(-.78f);
        for(int I=1;I<=32;I++){
            const FVector2D Next=Tilt(-.78f+I*.147f);
            B.Stroke(A,Next,Metal,Stroke*.77f);A=Next;
        }
        Glint(P(-9,-8),2.5f*Unit,3.3f*Unit);
        break;}
    case EGlyph::Leaf:
        Path({{-7,7},{-8,2},{-7,-2},{-4,-6},{1,-8},{10,-10},{9,-2},{7,4},{3,7},{-2,8},{-7,7}});
        Path({{-10,11},{-2,2},{5,-4}});Path({{-3,3},{-3,-2}});Path({{0,1},{5,1}});break;
    case EGlyph::Peak:
        Path({{-11,8},{-2,-9},{7,8},{-11,8}});
        Path({{-5,-3},{-3,0},{-1,-2},{2,-1}});Path({{2,-2},{5,-6},{12,8},{6,8}});break;
    case EGlyph::Paw:
        B.Fill(P(0,5),FVector2D(7,5)*Unit,Metal);Dot(0,2,4);
        Dot(-8,-2,2.5f);Dot(8,-2,2.5f);Dot(-3,-7,2.5f);Dot(3,-7,2.5f);break;
    case EGlyph::Wave:
        for(int I=-6;I<=6;I+=6){
            auto A=P(-11,I);
            for(int J=-10;J<=11;J++){
                const auto Next=P(J,I+1.7*FMath::Sin(J*.56+Time));
                B.Stroke(A,Next,Metal,Stroke);A=Next;
            }
        }break;
    case EGlyph::Crystal:
        Path({{-9,-3},{-3,-10},{5,-9},{10,-2},{0,10},{-9,-3},{10,-2}});
        Path({{-3,-9},{-4,-3},{0,10},{4,-3},{5,-9}});break;
    case EGlyph::Spark:
        Glint(P(-2,2),8*Unit,10*Unit);
        Glint(P(7,-7),4*Unit,5*Unit);
        Glint(P(8,6),2.5f*Unit,3*Unit);break;
    case EGlyph::Hand:
        Path({{-4,10},{-10,2},{-9,-1},{-4,2},{-5,-7},{-3,-9},{-1,-4},{-1,-10},{1,-11},{3,-4},{4,-8},{6,-7},{6,0},{8,-4},{10,-3},{9,5},{6,10},{-4,10}});
        Glint(P(2,3),3*Unit,4*Unit);break;
    case EGlyph::Clock:
        B.Ring(Centre,9*Unit,0,360,Metal,Stroke);
        Path({{0,-6},{0,0},{4,3}});break;
    case EGlyph::Star:
        Glint(Centre,10*Unit,12*Unit);
        Glint(P(0,0),5*Unit,6*Unit);
        break;
    case EGlyph::Eye:
        Path({{-11,0},{-6,-5},{0,-7},{6,-5},{11,0},{6,5},{0,7},{-6,5},{-11,0}});
        Dot(0,0,3.5f);break;
    case EGlyph::Bolt:
        Path({{5,-11},{-8,1},{-1,1},{-5,11},{9,-3},{2,-3},{5,-11}});break;
    }
    B.Submit(Hud);
}
} // namespace Illumination

namespace
{
void FieldGuide(const AGenesis& Scene,const Illumination::FSheet& UI)
{
    using namespace Illumination;
    const float X=(UI.W-882)*.5f,Y=(UI.H-570)*.5f-10*(1-UI.Enter);
    UI.Rect(0,0,UI.W,UI.H,FLinearColor(0,.004f,.02f,.55f));
    UI.Card(X,Y,882,570);
    UI.Icon(EGlyph::Star,X+50,Y+48,39);
    UI.Text(TEXT("Field guide"),X+88,Y+47,36);
    UI.Text(TEXT("G E N E S I S"),X+844,Y+48,Theme.Small,Gold,1);
    UI.Line(X+32,Y+88,X+850,Y+88,Slate.CopyWithNewOpacity(.29f));
    auto Column=[&](float Left,const TCHAR* Title,EGlyph Glyph,std::initializer_list<FHint> Rows){
        UI.Icon(Glyph,Left+11,Y+120,22,Aqua);
        UI.Text(Title,Left+32,Y+120,21,Aqua);
        float T=Y+162;
        for(auto& Row:Rows){
            UI.Key(Row.Key,Left,T,FMath::Max(36.f,UI.Measure(Row.Key,Theme.Small)+16));
            UI.Text(Row.Action,Left+126,T,Theme.Body,Ivory,0,253);
            T+=35;
        }
    };
    Column(X+36,TEXT("Travel"),EGlyph::Orbit,{
        {TEXT("Space"),TEXT("Begin or pause flight")},{TEXT("Wheel"),TEXT("Zoom   /   R and E")},
        {TEXT("W A S D"),TEXT("Travel across the world")},{TEXT("Right drag"),TEXT("Look around")},
        {TEXT("Home"),TEXT("Return to orbit")},{TEXT("Tab"),TEXT("Star system")},
        {TEXT("V"),TEXT("Enter Hearthmere")},{TEXT("T"),TEXT("Twin worlds")},
        {TEXT("F1   F2"),TEXT("Readings / hide HUD")},{TEXT("F9"),Scene.ReducedMotion?TEXT("Restore motion"):TEXT("Reduce motion")}});
    if(Scene.ActiveWorld>=0&&Scene.Inspect<0){
        Column(X+463,TEXT("Discover"),EGlyph::Spark,{
            {TEXT("F"),TEXT("Divine touch")},{TEXT("0"),TEXT("Garden / F for lakes / M for pond")},
            {TEXT("1   2   3"),TEXT("Lunar / solar / moonrise")},{TEXT("4   5   6"),TEXT("Tides / stars / impact")},
            {TEXT("7"),TEXT("Twilight migration")},{TEXT("Y   U   O"),TEXT("Herd / seasons / layers")},
            {TEXT("B   G"),TEXT("Storm / aurora")},{TEXT("L K I Q"),TEXT("Life / vent / crater / ore")},
            {TEXT("P   J"),TEXT("Pause / reverse time")},{TEXT("Down"),TEXT("Open mining survey")}});
    }else{
        Column(X+463,TEXT("Discover"),EGlyph::Spark,{
            {TEXT("N"),TEXT("Visit the next seed")},{TEXT("L"),TEXT("Find wildlife")},
            {TEXT("K"),TEXT("Find a volcano")},{TEXT("I"),TEXT("Find an impact site")},
            {TEXT("P   J"),TEXT("Pause / reverse time")},{TEXT("Q"),TEXT("Prospect / materials")}});
    }
    UI.Line(X+32,Y+505,X+850,Y+505,Slate.CopyWithNewOpacity(.29f));
    const float Glow=UI.Action(X+26,Y+514,191,44,EKeys::Escape);
    UI.Key(TEXT("Esc"),X+36,Y+536,47);UI.Text(TEXT("Close guide"),X+97,Y+536,Theme.Body,FMath::Lerp(Ivory,Aqua,Glow));
    UI.Key(TEXT("Q"),X+764,Y+536,29);UI.Text(TEXT("Quit"),X+807,Y+536,Theme.Body);
}
}

void AGenesis::Draw(AHearthHUD& Hud)
{
    using namespace Illumination;
    HUDTargets.Areas.Reset();
    if(OpenVale){
        int W=0,H=0;
        if(auto* PC=GetWorld()->GetFirstPlayerController())PC->GetViewportSize(W,H);
        if(W>0&&H>0&&!CleanView)OpenVale->Draw(Hud,W,H);
        return;
    }
    if(Forming){DrawBirth(Hud);return;}
    if(!InSystem&&!Comparing)DrawBlood(Hud);
    if(CleanView&&!DayWatch&&!Microcosm&&!(Gardening&&GardenView==Botany::EView::Pond)){
        HUDTargets.Hover=HUDTargets.Previous=HUDTargets.Pressed=FKey();
        HUDTargets.Light=HUDTargets.Trail=0;
        HUDTargets.HoverOrbit=INDEX_NONE;
        HUDTargets.Inside=false;
        if(InSystem)DrawSystem(Hud);
        return;
    }
    if(Comparing){DrawLab(Hud);return;}
    if(InSystem){DrawSystem(Hud);return;}
    if(!Camera)return;
    auto* PC=GetWorld()->GetFirstPlayerController();int W,H;PC->GetViewportSize(W,H);
    if(W<=0||H<=0)return;
    if(Microcosm){FSheet UI(Hud,*this,W,H);DrawTide(UI);return;}
    if(Radiation){FSheet UI(Hud,*this,W,H);DrawRadiation(UI);return;}
    if(VisitSite&&!VisitSite->Chart){DrawBody(Hud,W,H);return;}
    if(Mines.Active()){DrawMine(Hud,W,H);return;}
    if(Twilight){DrawTwilight(Hud,W,H);return;}
    if(Divine&&!Help){DrawGrace(Hud,W,H);return;}
    if(Observatory.View!=Aurum::EView::Free){DrawHeavens(Hud,W,H);return;}
    if(Gardening){DrawGarden(Hud,W,H);return;}
    if(!Help&&FolkVisit>=0&&Folk){DrawVillage(Hud,W,H);return;}
    if(!Help&&Migration&&(Follow>=0||Atlas!=Biosphere::EAtlas::Off)){DrawAtlas(Hud,W,H);return;}
    FSheet UI(Hud,*this,W,H);
    if(Help){FieldGuide(*this,UI);return;}
    const bool InOrbit=ActiveWorld>=0&&Inspect<0;
    const bool High=Altitude>Radius()*.35;
    const auto Focus=Summit.IsZero()||Flying?Here:Sample(Summit);
    const auto& Region=Focus.Habitat();
    const FString WorldName=InOrbit?SolarWorlds[ActiveWorld].Name:Inspect==0?TEXT("Natural evolution"):
        Inspect==1?TEXT("Bombardment"):TEXT("Genesis");
    const FString Height=Altitude>=1000?FString::Printf(TEXT("%.1f km"),Altitude/1000):FString::Printf(TEXT("%.1f m"),Altitude);
    const float X=Theme.Margin-(1-UI.Enter)*12,Y=Theme.Margin;
    UI.Card(X,Y,322,115);
    UI.Icon(High?EGlyph::Orbit:EGlyph::Peak,X+44,Y+43,43,Gold);
    UI.Text(Flying?(Ascending?TEXT("A S C E N T"):TEXT("D E S C E N T")):High?TEXT("O R B I T"):TEXT("S U R F A C E"),X+86,Y+24,Theme.Caption,Gold);
    UI.Text(WorldName,X+85,Y+52,Theme.Head,Ivory,0,221);
    UI.Line(X+20,Y+76,X+302,Y+76,Slate.CopyWithNewOpacity(.25f));
    UI.Text(Height,X+21,Y+94,Theme.Body,Aqua,0,117);
    UI.Text(High?FString::Printf(TEXT("%.0f km radius"),RadiusKm):FString(Region.Name),X+302,Y+94,Theme.Body,Ivory,1,157);
    if(Flying)UI.Bar(X+4,Y+113,314,FilmTime);
    if(Expanded&&!Flying){
        UI.Card(X,Y+127,322,147,Aqua);
        auto Entry=[&](int I,EGlyph Icon,const TCHAR* Caption,const FString& Value){
            float T=Y+151+33*I;
            UI.Icon(Icon,X+28,T,18,Aqua);
            UI.Text(Caption,X+50,T,Theme.Small,Slate);
            UI.Text(Value,X+302,T,Theme.Body,Ivory,1,172);
        };
        Entry(0,EGlyph::Crystal,Focus.Vein>.65f?TEXT("Rich"):Focus.Vein>.04f?TEXT("Scattered"):TEXT("Trace"),Region.Mineral.Name);
        Entry(1,EGlyph::Leaf,TEXT("Forage"),Region.Food?Region.Food->Name:TEXT("None"));
        Entry(2,EGlyph::Paw,TEXT("Wildlife"),Region.Animal?Region.Animal:TEXT("None"));
        Entry(3,EGlyph::Spark,TEXT("Seed"),FString::FromInt(Seed));
    }
    if(InOrbit)DrawAlmanac(Hud);
    if(Plot&&!Flying)DrawEcology(Hud,UI.U,W,H);
    if(Flying){
        UI.Dock({{TEXT("Space"),TEXT("Pause flight")},{TEXT("H"),TEXT("Guide")}});
    }else if(InOrbit){
        if(!CelestialNotice.IsEmpty()){
            UI.Card((UI.W-436)*.5f,Theme.Margin,436,50,Rose);
            UI.Text(CelestialNotice,UI.W*.5f,Theme.Margin+25,Theme.Body,Ivory,.5f,398);
        }
        UI.Dock({{TEXT("F"),TEXT("Touch")},{TEXT("0"),TEXT("Garden")},{TEXT("C"),TEXT("First Tide")},{TEXT("."),TEXT("Pond")},{TEXT("1–6"),TEXT("Heavens")},
            {TEXT("7"),TEXT("Twilight")},{TEXT("8"),TEXT("Moon")},{TEXT("9"),TEXT("Belt")},{TEXT("Y"),TEXT("Herds")},{TEXT("Up"),TEXT("Villages")},{TEXT("P"),ClockPaused?TEXT("Resume"):TEXT("Pause")},
            {TEXT("J"),TEXT("Reverse")},{TEXT("F1"),Expanded?TEXT("Less"):TEXT("Details")},{TEXT("H"),TEXT("Guide")}});
    }else{
        UI.Dock({{TEXT("Tab"),TEXT("Star system")},{TEXT("Space"),TEXT("Flight")},{TEXT("T"),TEXT("Twin worlds")},
            {TEXT("F1"),Expanded?TEXT("Less"):TEXT("Details")},{TEXT("H"),TEXT("Guide")}});
    }
}


void AGenesis::ReadHUD(APlayerController& PC,float Dt)
{
    auto& Targets=HUDTargets;
    FIntPoint Size;
    PC.GetViewportSize(Size.X,Size.Y);
    const bool Hidden=CleanView||Director||Targets.Viewport!=Size||!PC.GetHUD()||!PC.GetHUD()->bShowHUD;
    if(Hidden)Targets.Areas.Reset();
    float X=0,Y=0;
    const bool Visible=!Hidden&&PC.GetMousePosition(X,Y);
    const auto Pixel=Visible?FVector2D(X,Y):FVector2D(-1.,-1.);
    Targets.Step(Pixel,PC.WasInputKeyJustPressed(EKeys::LeftMouseButton),PC.IsInputKeyDown(EKeys::LeftMouseButton),
        Hidden||ReducedMotion?Illumination::Theme.HoverSeconds:Dt);
    Targets.RightCaptured=PC.IsInputKeyDown(EKeys::RightMouseButton)&&(Targets.RightCaptured||Targets.Inside);
    if(Hidden){
        Targets.Hover=Targets.Previous=Targets.Pressed=FKey();
        Targets.Light=Targets.Trail=0;
    }
    if(CleanView)PC.CurrentMouseCursor=EMouseCursor::None;
    else if(Targets.Hover.IsValid())PC.CurrentMouseCursor=EMouseCursor::Hand;
    else PC.CurrentMouseCursor=PC.DefaultMouseCursor;
    if(InSystem&&!Forming&&!Survey&&Zoom==0.&&ZoomGoal==0.&&States.IsValidIndex(Targets.HoverOrbit))
        Destination=Targets.HoverOrbit;
}

bool AGenesis::UIPressed(const APlayerController& PC,FKey Key) const
{
    if((Key==EKeys::LeftMouseButton||Key==EKeys::MouseScrollUp||Key==EKeys::MouseScrollDown)&&OverHUD())return false;
    if(Key==EKeys::RightMouseButton&&(HUDTargets.Inside||HUDTargets.RightCaptured))return false;
    return HUDTargets.Pressed==Key||PC.WasInputKeyJustPressed(Key);
}

bool AGenesis::UIDown(const APlayerController& PC,FKey Key) const
{
    if(Key==EKeys::LeftMouseButton&&OverHUD())return false;
    if(Key==EKeys::RightMouseButton&&(HUDTargets.Inside||HUDTargets.RightCaptured))return false;
    return PC.IsInputKeyDown(Key);
}

void AGenesis::DrawMine(AHearthHUD& Hud,int Width,int Height)
{
    using namespace Illumination;
    using namespace Strata;
    FSheet UI(Hud,*this,Width,Height);
    const auto& F=Mines.Section;
    const auto& Site=*F.Site;
    const auto& B=Site.Body;
    const auto& Store=Site.Stock;
    const bool Gas=B.Gas();
    const bool Known=Store.Sorted.Rare+Store.Made[0]+Store.Made[1]>0;
    const auto Tint=FLinearColor::MakeFromHSV8(uint8(F.Hue*255./360.),174,252);
    const float X=(UI.W-1440)*.5f,Y=(UI.H-810)*.5f;
    const float Left=X+44,Top=Y+137,Step=29;
    UI.Rect(0,0,UI.W,UI.H,FLinearColor(.002f,.006f,.018f,.82f));
    UI.Card(X+24,Y+22,998,703,Aqua);
    UI.Card(X+1038,Y+22,378,703,Tint);
    UI.Icon(Gas?EGlyph::Sun:B.Kind==EBody::Ground?EGlyph::Peak:EGlyph::Moon,X+67,Y+69,42,Gold);
    const TCHAR* Header=B.Kind==EBody::Corona?TEXT("PLASMA SKIMMER"):B.Kind==EBody::Disc?TEXT("ACCRETION DISK   /   REMOTE"):
        B.Kind==EBody::Belt?TEXT("ASTEROID   /   LANDER"):B.Kind==EBody::Moon?TEXT("MOON   /   LANDER"):TEXT("PLANET   /   EXCAVATION");
    UI.Text(Header,X+110,Y+48,Theme.Caption,Aqua);
    UI.Text(B.Name,X+109,Y+81,32,Ivory,0,476);
    UI.Text(FString::Printf(TEXT("Slice  %02d / %02d"),F.Y+1,D),X+996,Y+51,21,Ivory,1);
    UI.Text(Gas?TEXT("Remote collection field"):FString::Printf(TEXT("%.1f m across    /    %.1f m deep"),W*Rules.CellM,H*Rules.CellM),
        X+996,Y+81,Theme.Small,Slate,1);
    UI.Line(Left,Y+112,X+998,Y+112,Slate.CopyWithNewOpacity(.21f));
    // Neighbouring facets share corners. The cut face shows the same occupied
    // cells and six-connected cavities that constrain extraction.
    FBrush Brush(UI.U,W*H*30);
    const auto OreColour=Gas?FLinearColor(1.f,.32f,.08f):Gold;
    const auto Point=[&](int I,int K){
        const double A=FMath::Sin(I*1.15+K*.61f+F.Y*.27f);
        const double V=FMath::Cos(I*.43f+K*1.42+F.Y*.52f);
        return FVector2D(Left+Step*I+(I==0||I==W?0:5.*A),Top+Step*K+(K==0||K==H?0:6.*V+2.*A));
    };
    const FLinearColor Void(.0015f,.003f,.012f);
    for(int K=0;K<H;K++)for(int I=0;I<W;I++){
        const int N=FSection::At(I,F.Y,K);
        const auto& Cell=F.Cells[N];
        const bool Cut=Site.Removed.Contains(N);
        const double Depth=double(K)/H;
        const auto A=Point(I,K),Right=Point(I+1,K),End=Point(I+1,K+1),Bottom=Point(I,K+1);
        const auto Mid=(A+Right+End+Bottom)*.25f;
        const float Glint=float((Cell.Grain>>8)&255)/255.f;
        if(Cell.Open){
            const auto Dark=Cell.Reachable?FLinearColor(.003f,.016f,.038f):Void;
            const bool Floor=K<H-1&&!F.Cells[N+W*D].Open;
            const bool Roof=K>0&&!F.Cells[N-W*D].Open;
            const auto Lit=FMath::Lerp(Dark,Tint,.095f+.06f*Glint);
            Brush.Ribbon(A,Right,End,Bottom,Roof?Void:Dark,Floor?Lit:Dark);
            if(Roof&&!Gas&&!Cut){
                const auto Tip=(A+Right)*.5+FVector2D(1,Glint*19+5);
                Brush.Tri(A,Right,Tip,FLinearColor(.049f,.045f,.08f),Dark,Void);
            }
            if(Cut)Brush.Fill(Mid,FVector2D(1.6,1.6),Aqua*.68f,6);
            else if(Glint>.8f)Brush.Fill(Mid,FVector2D(1,1),Tint*.36f,6);
            continue;
        }
        const float Lode=float(Cell.Mix.Ore)/Cell.Mix.Total();
        const float TraceFraction=float(Cell.Mix.Rare)/Cell.Mix.Total();
        const float Band=float(.5f+.5f*FMath::Sin(K*1.34+FMath::Sin(I*.39f)*1.76+F.Y*.17f));
        FLinearColor Rock=FMath::Lerp(FLinearColor(.19f,.095f,.063f),FLinearColor(.027f,.048f,.098f),float(Depth));
        Rock=FMath::Lerp(Rock,FLinearColor(.034f,.109f,.143f),Band*.58f);
        if(Gas)Rock=FMath::Lerp(FLinearColor(.17f,.008f,.033f),FLinearColor(.77f,.112f,.012f),Band);
        if(B.Kind==EBody::Belt||B.Kind==EBody::Moon)Rock=FMath::Lerp(Rock,FLinearColor(.14f,.132f,.176f),.53f);
        Rock=FMath::Lerp(Rock,Tint,FMath::Max(0.f,TraceFraction-.032f)*5.f);
        Rock=FMath::Lerp(Rock,OreColour,Lode*.59f);
        auto Shade=[&](float Value){return (Rock*(Value*(.73f+Glint*.45f))).CopyWithNewOpacity(1.f);};
        Brush.Tri(A,Right,Mid,Shade(1.26f),Shade(1.03f),Shade(.86f));
        Brush.Tri(Right,End,Mid,Shade(.96f),Shade(.67f),Shade(.83f));
        Brush.Tri(End,Bottom,Mid,Shade(.67f),Shade(.53f),Shade(.79f));
        Brush.Tri(Bottom,A,Mid,Shade(.77f),Shade(1.13f),Shade(.93f));
        if(K==0||F.Cells[N-W*D].Open)
            Brush.Stroke(A,Right,F.Exposed(N)?Aqua:Tint.CopyWithNewOpacity(.46f),2.4f);
        if(Lode>.066f||TraceFraction>.032f){
            const bool Exotic=TraceFraction>.032f&&(Lode<.16f||Glint>.59f);
            const auto Gem=Exotic?Tint:OreColour;
            double R=Exotic?4.+TraceFraction*69.:3.+Lode*14.;
            const FVector2D Apex=Mid+FVector2D((Glint-.5f)*R,-R),Base=Mid+FVector2D(0,R*.96f);
            Brush.Tri(Apex,Mid-FVector2D(R*.72f,0),Base,Ivory,Gem,Gem*.58f);
            Brush.Tri(Apex,Base,Mid+FVector2D(R*.72f,0),Gem,Gem*.38f,Gem*.68f);
            if(Glint>.48f)Brush.Fill(Mid+FVector2D(-7,-6),FVector2D(1.6,2.3),Gem,5);
        }
    }
    Brush.Submit(Hud);
    for(int K=0;K<H;K++)for(int I=0;I<W;I++)
        UI.Action(Left+Step*I,Top+Step*K,Step,Step,EKeys::Enter,FSection::At(I,F.Y,K));
    if(!F.Route.IsEmpty()){
        // Project the probe's route into this section. Dim segments behind the slice.
        auto Centre=[&](int N){return FVector2D(Left+Step*(N%W+.5),Top+Step*(N/(W*D)+.5));};
        const auto ApproachPoint=Centre(F.Route.Last())-FVector2D(0,Step);
        auto At=[&](int K){return K<0?ApproachPoint:Centre(F.Route[F.Route.Num()-1-K]);};
        for(int I=0;I<F.Route.Num();I++){
            const auto A=At(I-1),C=At(I);
            const float Alpha=F.Route[F.Route.Num()-1-I]/W%D==F.Y?.8f:.25f;
            UI.Line(A.X,A.Y,C.X,C.Y,Gold.CopyWithNewOpacity(Alpha),2);
        }
        const double Travel=F.ProbeTime/Rules.ProbeSecondsPerCell;
        const int K=FMath::Min(F.Route.Num()-1,FMath::FloorToInt(Travel));
        const auto Pos=FMath::Lerp(At(K-1),At(K),FMath::Clamp(Travel-K,0.,1.));
        const float Progress=FMath::Clamp((F.ProbeTime-Rules.ProbeSecondsPerCell*F.Route.Num())/Rules.ProbeDrillSeconds,0.,1.);
        UI.Arc(Pos.X,Pos.Y,20,-90,-90+360*Progress,Gold,2.5f);
        UI.Plate(Pos.X-11,Pos.Y-8,22,15,5,Gold,FLinearColor(.81f,.36f,.046f));
        UI.Rect(Pos.X-7,Pos.Y-5,14,7,Ink);
        UI.Rect(Pos.X-3,Pos.Y-4,6,4,Aqua);
        for(int Sign:{-1,1}){
            UI.Line(Pos.X+8*Sign,Pos.Y,Pos.X+14*Sign,Pos.Y+7,Ivory,3);
            UI.Rect(Pos.X+14*Sign-3,Pos.Y+7,6,3,Aqua);
        }
    }
    const auto& Aim=F.Cells[F.Cursor()];
    const bool Ready=F.Exposed(F.Cursor());
    const auto Highlight=Ready?Aqua:Rose;
    const float CX=Left+Step*F.X,CY=Top+Step*F.Z;
    UI.Rect(CX-1,CY-1,Step+2,Step+2,Highlight.CopyWithNewOpacity(.16f));
    for(float S:{0.f,1.f})for(float T:{0.f,1.f}){
        float A=CX+S*Step,V=CY+T*Step;
        UI.Line(A,V,A+(1-2*S)*10,V,Ivory,3);
        UI.Line(A,V,A,V+(1-2*T)*10,Ivory,3);
    }
    UI.Icon(EGlyph::Crystal,Left+10,Y+692,18,OreColour);
    UI.Text(B.Ore->Name,Left+30,Y+692,Theme.Body,OreColour,0,155);
    UI.Icon(EGlyph::Spark,Left+205,Y+692,18,Tint);
    UI.Text(Known?F.Name:TEXT("Unclassified"),Left+224,Y+692,Theme.Body,Tint,0,139);
    UI.Text(F.Notice,X+997,Y+692,Theme.Body,Ivory,1,531);
    const float L=X+1061,R=X+1392;
    auto RuleLine=[&](float V){UI.Line(L,Y+V,R,Y+V,Slate.CopyWithNewOpacity(.29f));};
    auto Row=[&](float V,const FString& Label,const FString& Value,FLinearColor Color){
        UI.Text(Label,L,Y+V,Theme.Body,Slate,0,152);
        UI.Text(Value,R,Y+V,Theme.Body,Color,1,168);
    };
    UI.Text(Gas?TEXT("COLLECTION FIELD"):TEXT("CORE SAMPLE"),L,Y+51,Theme.Caption,Gold);
    UI.Text(FString::Printf(TEXT("%.1f m"),F.Z*Rules.CellM),L,Y+85,32,Ivory);
    UI.Text(Aim.Open?Aim.Reachable?TEXT("Open"):TEXT("Sealed"):Ready?TEXT("Accessible"):TEXT("Blocked"),
        R,Y+85,21,Highlight,1);
    auto Percent=[&](int64 Part){
        return Aim.Open?FString(TEXT("—")):FString::Printf(TEXT("%.1f%%"),Part*100./Aim.Mix.Total());
    };
    Row(127,B.Host->Name,Percent(Aim.Mix.Host),Ivory);
    Row(158,B.Ore->Name,Percent(Aim.Mix.Ore),Gold);
    Row(189,Known?F.Name:TEXT("Trace"),Percent(Aim.Mix.Rare),Tint);
    RuleLine(214);
    UI.Text(TEXT("SORTING   /   MASS"),L,Y+242,Theme.Caption,Aqua);
    auto Mass=[](int64 Kg){return FString::Printf(TEXT("%lld kg"),Kg);};
    Row(277,TEXT("Unsorted"),Mass(Store.Feed.Total()),Ivory);
    Row(308,B.Host->Name,Mass(Store.Sorted.Host),Ivory);
    Row(339,B.Ore->Name,Mass(Store.Sorted.Ore),Gold);
    Row(370,Known?F.Name:TEXT("Trace"),Mass(Store.Sorted.Rare),Tint);
    Row(401,TEXT("Tailings"),Mass(Store.Waste),Slate);
    RuleLine(428);
    UI.Text(TEXT("MATERIAL RESEARCH"),L,Y+455,Theme.Caption,Tint);
    UI.Text(Known?F.Name:TEXT("Unknown trace"),L,Y+489,29,Ivory,0,306);
    if(Known){
        UI.Text(FString::Printf(TEXT("%.1f%% recovery    /    %s"),F.Recovery*.1f,F.Uses[F.Process]->Property),
            L,Y+523,Theme.Small,Tint,0,330);
        for(int I=0;I<2;I++){
            const auto* Use=F.Uses[I];
            const float V=Y+564+I*57;
            const float Glow=UI.Action(L,V-23,332,51,I==F.Process?FKey():EKeys::R);
            if(I==F.Process||Glow>0)UI.Plate(L-6,V-24,343,52,8,FLinearColor(.033f,.107f,.152f),FLinearColor(.018f,.068f,.099f));
            UI.Text(Use->Product,L+8,V-6,Theme.Body,I==F.Process?Aqua:Ivory,0,214);
            UI.Text(Use->Trade,L+8,V+15,Theme.Caption,Slate,0,209);
            UI.Text(Mass(Store.Made[I]),R-7,V+3,Theme.Body,Gold,1,99);
        }
        UI.Text(FString::Printf(TEXT("Batch   %d kg %s  +  %d kg %s"),Rules.OrePerRunKg,B.Ore->Name,Rules.MinRunKg,*F.Name),
            L,Y+685,Theme.Small,Slate,0,332);
    }else{
        UI.Text(TEXT("Collect from an accessible face."),L,Y+535,Theme.Body,Slate);
        UI.Text(TEXT("Sort the batch to isolate traces"),L,Y+568,Theme.Body,Slate);
        UI.Text(TEXT("and reveal two uses."),L,Y+594,Theme.Body,Slate);
        UI.Text(TEXT("Click a cell or use the arrow keys."),L,Y+679,Theme.Small,Aqua);
    }
    UI.Dock({{TEXT("Enter"),Gas?TEXT("Collect"):TEXT("Dig")},{TEXT("Space"),TEXT("Sort")},
        {TEXT("R"),TEXT("Recipe")},{TEXT("F"),TEXT("Make")},{TEXT("Z X"),TEXT("Slice")},
        {TEXT("A"),F.Route.IsEmpty()?TEXT("Probe"):TEXT("Recall")},{TEXT("C"),TEXT("Body")},{TEXT("N"),TEXT("Next moon / rock")},{TEXT("J"),TEXT("Undo")},{TEXT("Esc"),TEXT("Return")}});
}
