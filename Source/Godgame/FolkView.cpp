#include "FolkView.h"
#include "FolkWords.h"
#include "Folk.h"
#include "FolkNear.h"
#include "Genesis.h"
#include "Hearth.h"
#include "Illumination.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "HAL/PlatformTime.h"
#include "Algo/Sort.h"

// Looking into the tank: visit a village, read its stocks and history, read any person,
// and give the village a god act. Everything shown is stored state; nothing is drawn
// for bodies or huts until their look is decided.
namespace Biosphere
{
// Camera distance in metres, flight approach per second, panel lengths in lines.
struct FFolkViewRules
{
    double ViewHeightM=4200,MinHeightM=400,FlightRate=2.4,LookDeg=40; // LookDeg: camera tilt from straight down
    int FeedLines=8,ChildLines=10,SoulAxesShown=3,SkillsShown=3,TraitsShown=3,HousesShown=3;
};
inline constexpr FFolkViewRules FolkView{};
}

namespace
{
using namespace Biosphere;
struct FPoles {FString Pos[SoulAxes],Neg[SoulAxes];};
// Pole words from the shared SoulSketcher axes, in axis order.
const FPoles& Poles()
{
    static const FPoles Words=[]{
        FPoles P;
        FString Text,Error;
        TSharedPtr<FJsonObject> Root;
        const TArray<TSharedPtr<FJsonValue>>* Axes=nullptr;
        if(FSoulPolicy::ReadText(TEXT("axes.json"),Text,Error)&&FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)&&
           Root&&Root->TryGetArrayField(TEXT("axes"),Axes))
            for(int A=0;A<FMath::Min(Axes->Num(),SoulAxes);A++)if(const auto O=(*Axes)[A]->AsObject()){
                O->TryGetStringField(TEXT("pos"),P.Pos[A]);O->TryGetStringField(TEXT("neg"),P.Neg[A]);
            }
        return P;
    }();
    return Words;
}
}
FString FolkPoleWord(int Axis,bool Positive)
{
    if(Axis<0||Axis>=Biosphere::SoulAxes)return TEXT("?");
    return Positive?Poles().Pos[Axis]:Poles().Neg[Axis];
}
namespace
{
const TCHAR* TradeName(int Trade)
{
    for(int I=0;I<Matter::StudyCount;I++)if(Matter::StudyTable.Trade[I]==Trade)return Matter::Studies[I]->Trade;
    return TEXT("?");
}
const TCHAR* MarkWords[]={TEXT("wounded"),TEXT("scarred"),TEXT("lost"),TEXT("bleeding"),TEXT("worn"),TEXT("sick"),TEXT("immune")};
static_assert(UE_ARRAY_COUNT(MarkWords)==int(EMark::Count));
const TCHAR* ReasonNames[]={TEXT("utility"),TEXT("commitment"),TEXT("tie"),TEXT("only option"),TEXT("no options"),TEXT("invalid")};
FString OptionName(const FFolkRules& R,int Option)
{
    if(Option==255||!R.Policy.Options.IsValidIndex(Option))return TEXT("none");
    const auto& O=R.Policy.Options[Option];
    return O.Label.IsEmpty()?O.Id:O.Label;
}
// What the view calls a regard; words only (the ties file's words), no rule reads them.
const TCHAR* RegardWord(const FFolkTies& X,int Regard,bool God)
{
    if(God)return Regard>=X.Believe?TEXT("believes in"):Regard>0?TEXT("leans to"):TEXT("doubts");
    return Regard>=X.Close?TEXT("close to"):Regard<=X.Resent?TEXT("resents"):Regard>=0?TEXT("warm to"):TEXT("cool to");
}
}

bool AGenesis::VisitVillage(int Index)
{
    SettleFolk();
    if(!Folk||Folk->Villages.IsEmpty()||ActiveWorld<0||InSystem)return false;
    const auto& All=Folk->Villages;
    if(Index<0){
        double Best=-2;
        for(int I=0;I<All.Num();I++)if((All[I].Direction|Axis)>Best){Best=All[I].Direction|Axis;Index=I;}
    }
    if(!All.IsValidIndex(Index))return false;
    if(Divine)EndBlessing();
    const bool First=FolkVisit<0;
    LeaveMigration();
    FolkVisit=Index;FolkPerson=-1;FolkFollow=FolkSteer=false;FolkPress=FVector2D(-1,-1);
    if(FolkNear)FolkNear->Reset(); // a visit starts with everyone already at their spots
    if(First)FolkJournal=false;
    NextPerson(1);
    if(FolkClose)EnterFolkClose(First);else if(First)Requested=Biosphere::FolkView.ViewHeightM;
    Flying=Ascending=false;FilmTime=0;Summit=FVector::ZeroVector;
    UE_LOG(LogTemp,Display,TEXT("Folk visit village=%d living=%d habitat=%s"),Index,All[Index].Living,Biosphere::Rule(All[Index].Zone).Name);
    return true;
}
void AGenesis::NextPerson(int Step)
{
    if(!Folk||!Folk->Villages.IsValidIndex(FolkVisit))return;
    const auto& People=Folk->Villages[FolkVisit].Folk;
    const int N=People.Num();
    for(int K=1;K<=N;K++){
        const int Slot=((FolkPerson<0?(Step>0?-1:0):FolkPerson)+Step*K%N+N*2)%N;
        if(People[Slot].Alive()){FolkPerson=Slot;return;}
    }
    FolkPerson=-1;
}
void AGenesis::PlaceVillageCamera(double Blend)
{
    if(!Folk||!Folk->Villages.IsValidIndex(FolkVisit))return;
    // Stand south of the village and look down at it, so it sits mid-screen between the panels.
    // All villages from orbit look down on the table's first village (the worst or best by the measure), the others round it.
    const auto* Glance=FolkTableShown&&FolkNear&&FolkNear->Table.Map==Folk.Get()&&FolkNear->Table.Order.Num()?&FolkNear->Table:nullptr;
    const FVector Village=Folk->Villages[Glance&&Folk->Villages.IsValidIndex(Glance->Order[0])?Glance->Order[0]:FolkVisit].Direction;
    Altitude=FMath::Exp(FMath::Lerp(FMath::Loge(Altitude),FMath::Loge(Requested),Blend));
    const double LookDeg=FolkClose?Biosphere::FolkNearLaw.CloseLookDeg:FolkTableShown?0.:Biosphere::FolkView.LookDeg,Look=FMath::DegreesToRadians(LookDeg); // all villages: straight down on the planet
    FVector Up=(FVector::UpVector-Village*Village.Z).GetSafeNormal();
    if(Up.IsNearlyZero())Up=FVector::ForwardVector;
    const FVector2D Aim=FolkClose?FolkAim:FVector2D::ZeroVector; // the close view aims where the whole layout fits the open screen
    const FVector Target=(Village+((Village^Up).GetSafeNormal()*Aim.X+Up*(Aim.Y-Altitude*FMath::Tan(Look)))/Radius()).GetSafeNormal();
    // Following or steering by hand, the aim itself is eased (or moved by the hand), so the camera stands on it at once.
    const double Steer=FolkClose&&(FolkFollow||FolkSteer)?1.:Blend;
    const FQuat Turn=FQuat::FindBetweenNormals(Axis,Target);
    Axis=FQuat::Slerp(FQuat::Identity,Turn,Steer).RotateVector(Axis).GetSafeNormal();
    Heading*=1.-Steer;
    PitchOffset=FMath::Lerp(PitchOffset,LookDeg-BasePitch(),Steer);
    if(Poses.IsValidIndex(ActiveWorld))Light=Poses[ActiveWorld].LocalSun;
}
void AGenesis::TickVillage(float Dt)
{
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto Key=[&](FKey K){return UIPressed(*PC,K);};
    auto Down=[&](FKey K){return UIDown(*PC,K);};
    if(InSystem||ActiveWorld<0||!Folk||!Folk->Villages.IsValidIndex(FolkVisit)){FolkVisit=-1;FolkJournal=false;return;}
    if(Key(EKeys::Escape)){
        if(FolkTableShown){FolkTableShown=false;Requested=Biosphere::FolkView.ViewHeightM;}
        else if(FolkFollow)FolkFollow=false;
        else if(FolkJournal)FolkJournal=false;
        else{FolkVisit=-1;Refresh();return;}
    }
    if(Key(EKeys::H)){Help=true;return;}
    if(Key(EKeys::Enter)){OpenLand(FolkVisit);return;}
    if(Key(EKeys::Up)||Key(EKeys::Down)){
        const int N=Folk->Villages.Num();
        VisitVillage((FolkVisit+(Key(EKeys::Up)?1:N-1))%N);
        return;
    }
    const bool Back=Down(EKeys::LeftShift)||Down(EKeys::RightShift);
    if(Key(EKeys::Tab)){if(FolkJournal)NextPerson(Back?-1:1);else{if(FolkPerson<0)NextPerson(1);FolkJournal=FolkPerson>=0;}}
    if(Key(EKeys::Right)||Key(EKeys::Left)){NextPerson(Key(EKeys::Right)?1:-1);FolkJournal=FolkPerson>=0;}
    // The pointer: hover shows a tag, a click picks the frontmost disc (or clears on empty ground), a drag pans.
    // Panels and the dock are not ground. Picking reads the discs of the last drawn frame.
    {
        const auto& Law=Biosphere::FolkNearLaw;
        const float Px=FolkScreen.Y>0?FolkScreen.Y/720.f:1.f;
        float MX=0,MY=0;
        FVector2D Mouse(-1,-1);
        if(PC->GetMousePosition(MX,MY)&&!OverHUD())Mouse=FVector2D(MX,MY);
        bool Panel=Mouse.X<0;
        for(const auto& B:FolkCovers)Panel|=B.IsInsideOrOn(Mouse);
        const bool Ground=FolkClose&&!Panel;
        FolkPointer=Ground?Mouse:FVector2D(-1,-1);
        // All villages: a click on a row or a dot visits that village (the history starts there).
        if(FolkTableShown&&Key(EKeys::LeftMouseButton)&&Mouse.X>=0){
            for(const auto& Hit:FolkTableHits)if(Hit.Key.IsInsideOrOn(Mouse)){FolkTableShown=false;VisitVillage(Hit.Value);Requested=Biosphere::FolkView.ViewHeightM;return;}
        }
        // The tree panel and the leading houses list take their own clicks; the ground takes the rest.
        if(FolkClose&&Key(EKeys::LeftMouseButton)&&FolkPanelClick(Mouse)){}
        if(FolkTreePress.X>=0){
            if(!Down(EKeys::LeftMouseButton))FolkTreePress=FVector2D(-1,-1);
            else if(Mouse.X>=0&&FolkMouse.X>=0&&Mouse!=FolkMouse)FolkTreePan(FolkMouse-Mouse);
        }
        else if(Ground&&Key(EKeys::LeftMouseButton)){FolkPress=Mouse;FolkDragging=false;}
        if(FolkPress.X>=0){
            if(Down(EKeys::LeftMouseButton)&&Mouse.X>=0){
                if(!FolkDragging&&FVector2D::Distance(Mouse,FolkPress)>Law.DragPx*Px)FolkDragging=true;
                if(FolkDragging&&FolkMouse.X>=0){FolkFollow=false;FolkShift(FolkMouse-Mouse);}
            }else{
                if(!FolkDragging&&FolkNear){
                    const int Hit=Biosphere::FFolkNear::Pick(FolkNear->Discs,FolkPress);
                    if(Hit>=0){FolkPerson=Hit;FolkJournal=true;}
                    else{FolkPerson=-1;FolkJournal=false;FolkFollow=false;if(FolkNear)FolkNear->CircleFocus=0;}
                }
                FolkPress=FVector2D(-1,-1);FolkDragging=false;
            }
        }
        if(FolkClose&&Down(EKeys::RightMouseButton)&&Mouse.X>=0&&FolkMouse.X>=0&&Mouse!=FolkMouse){FolkFollow=false;FolkShift(FolkMouse-Mouse);}
        FolkMouse=Mouse;
        // Keyboard pan on the free keys of this mode.
        const FVector2D Pan(int(Down(EKeys::D))-int(Down(EKeys::A)),int(Down(EKeys::S))-int(Down(EKeys::W)));
        if(FolkClose&&!Pan.IsZero()){FolkFollow=false;FolkShift(Pan.GetSafeNormal()*(Law.PanPxPerS*Px*Dt));}
        // Follow the selected person; again, or Esc, lets go.
        if(Key(EKeys::F)){
            if(FolkFollow)FolkFollow=false;
            else if(FolkClose&&FolkPerson>=0&&Folk->Villages[FolkVisit].Folk.IsValidIndex(FolkPerson)&&Folk->Villages[FolkVisit].Folk[FolkPerson].Alive()){
                FolkFollow=true;FolkJournal=true;
                if(FolkNearHeight>0)Requested=FolkNearHeight;
            }
        }
    }
    // Number keys give the rows of folk-acts.json in order.
    const FKey Digits[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
    const int Acts=FMath::Min<int>(UE_ARRAY_COUNT(Digits),Biosphere::FFolkRules::Shared().Keyed());
    for(int K=0;K<Acts;K++)if(Key(Digits[K]))GiveVillage(K);
    // Close view and overview; what the circles' colour shows.
    if(Key(EKeys::V)){if(FolkClose){FolkClose=FolkFollow=FolkSteer=false;Requested=Biosphere::FolkView.ViewHeightM;}else EnterFolkClose(true);}
    if(FolkClose&&FolkScreen.X>0&&FolkScreen!=FolkFitScreen)EnterFolkClose(false); // the screen changed shape: fit again
    if(Key(EKeys::I))FolkPanels=!FolkPanels;
    if(Key(EKeys::C)){
        // Colour by regard toward the selected person is offered only while someone is selected.
        const bool Someone=Folk->Villages[FolkVisit].Folk.IsValidIndex(FolkPerson)&&Folk->Villages[FolkVisit].Folk[FolkPerson].Alive();
        do FolkTint=uint8((FolkTint+1)%int(Biosphere::EFolkTint::Count));
        while((!Someone&&FolkTint==uint8(Biosphere::EFolkTint::Regard))||(!(Someone&&FolkHouseShown)&&FolkTint==uint8(Biosphere::EFolkTint::HouseRegard)));
    }
    if(Key(EKeys::L)){FolkLines=uint8((FolkLines+1)%int(Biosphere::EFolkLines::Count));if(FolkLines==uint8(Biosphere::EFolkLines::Kindred))FolkCardSoul=true;}
    // Colour by a stat: N steps through the sheet's stats (and turns the colour to it).
    if(Key(EKeys::N)){
        const int Stats=Folk?Folk->Catalogue().Sheet.Stats.Num():0;
        if(FolkTint==uint8(Biosphere::EFolkTint::Stat)&&Stats>0)FolkStat=uint8((FolkStat+1)%Stats);
        FolkTint=uint8(Biosphere::EFolkTint::Stat);FolkCardSoul=false;
    }
    // All villages at a glance (T): the overview from orbit, the table, the planet's villages coloured by a measure.
    if(Key(EKeys::T)){
        FolkTableShown=!FolkTableShown;
        if(FolkTableShown){FolkClose=FolkFollow=FolkSteer=false;Requested=OrbitHeight();}else Requested=Biosphere::FolkView.ViewHeightM;
    }
    if(FolkTableShown){
        if(Key(EKeys::Q))FolkMeasure=uint8((FolkMeasure+1)%int(Biosphere::EFolkMeasure::Count));
        if(Key(EKeys::X))FolkMeasureUp=!FolkMeasureUp;
        if(Key(EKeys::K)){if(FolkMeasure==uint8(Biosphere::EFolkMeasure::Soul))FolkSoulAxis=uint8((FolkSoulAxis+1)%Biosphere::SoulAxes);FolkMeasure=uint8(Biosphere::EFolkMeasure::Soul);}
    }
    // The village's history (Z), in the stories' place (one panel at a time); from the overview it goes close.
    if(Key(EKeys::Z)){
        FolkHistoryShown=!FolkHistoryShown;
        if(FolkHistoryShown){FolkStories=FolkCirclesShown=FolkSoulShown=false;if(FolkTableShown){FolkTableShown=false;}if(!FolkClose)EnterFolkClose(true);}
        if(FolkClose)EnterFolkClose(false);
    }
    // Colour by a soul axis: K steps through the ten axes (and turns the colour and the card's sheet to the soul).
    if(Key(EKeys::K)&&!FolkTableShown){
        if(FolkTint==uint8(Biosphere::EFolkTint::Soul))FolkSoulAxis=uint8((FolkSoulAxis+1)%Biosphere::SoulAxes);
        FolkTint=uint8(Biosphere::EFolkTint::Soul);FolkCardSoul=true;
    }
    // The card's sheet: the stats or the soul.
    if(Key(EKeys::Y))FolkCardSoul=!FolkCardSoul;
    // The village's souls, in the stories' place (one panel at a time).
    if(Key(EKeys::M)){FolkSoulShown=!FolkSoulShown;if(FolkSoulShown)FolkStories=FolkCirclesShown=FolkHistoryShown=false;if(FolkClose)EnterFolkClose(false);}
    // Stories to watch: a list of people worth following now, each clickable.
    if(Key(EKeys::O)){FolkStories=!FolkStories;if(FolkStories)FolkCirclesShown=FolkSoulShown=FolkHistoryShown=false;if(FolkClose)EnterFolkClose(false);}
    // Circles read from mutual regard, in the same place as the stories (one at a time).
    if(Key(EKeys::G)){FolkCirclesShown=!FolkCirclesShown;if(FolkCirclesShown)FolkStories=FolkSoulShown=FolkHistoryShown=false;else if(FolkNear)FolkNear->CircleFocus=0;if(FolkClose)EnterFolkClose(false);}
    // The selected person's house: its tree panel along the bottom, its lines on the ground; the view fits above the panel.
    if(Key(EKeys::B)){FolkHouseShown=!FolkHouseShown;if(FolkClose)EnterFolkClose(false);}
    // How fast local days pass here: - slower, = faster, through the law's fixed rates.
    if(Key(EKeys::Hyphen)&&FolkRate>0)--FolkRate;
    if(Key(EKeys::Equals)&&FolkRate+1<Biosphere::FFolkNearLaw::Rates)++FolkRate;
    if(FolkRate<Biosphere::FFolkNearLaw::SlowRates)FolkDayCarry=0;
    ClockControls();
    TickVillageDay(Dt);
    TickFolkNear(Dt);
    // The wheel: in the close view between the fitted view and the near view, in the overview as before.
    // Over the house's tree panel the wheel zooms the tree instead.
    int Wheel=int(Key(EKeys::MouseScrollDown))-int(Key(EKeys::MouseScrollUp));
    if(Wheel&&FolkClose&&FolkTreeWheel(FolkMouse,-Wheel))Wheel=0;
    if(Wheel&&FolkTableShown&&FolkTableBox.bIsValid&&FolkTableBox.IsInsideOrOn(FolkMouse)){FolkTableFirst=FMath::Max(0,FolkTableFirst+Wheel*3);Wheel=0;}
    const double Steps=Wheel+(int(Down(EKeys::E))-int(Down(EKeys::R)))*Dt*5.2;
    if(Steps){
        const bool Fitted=FolkClose&&FolkFitHeight>0&&FolkNearHeight>0;
        Requested=FMath::Clamp(Requested*FMath::Pow(double(WheelFactor),Steps),Fitted?FolkNearHeight:FMath::Min(Biosphere::FolkView.MinHeightM,Biosphere::FolkNearLaw.MinHeightM),
            Fitted?FMath::Max(FolkFitHeight,FolkNearHeight):OrbitHeight());
    }
    PlaceVillageCamera(1.-FMath::Exp(-FMath::Min(Dt,.1f)*Biosphere::FolkView.FlightRate));
    Refresh();
}
void AGenesis::TickVillageDay(float Dt)
{
    // The planet's clock at the village's rate. Every local day is the simulation's own FFolkMap::Advance of one day, and the
    // view counts each (history, soul trace) right after it, so no day passes uncounted at any rate; the rate never changes
    // what happens, only how soon.
    using namespace Biosphere;
    const auto& L=FolkNearLaw;
    const int Step=FMath::Clamp<int>(FolkRate,0,FFolkNearLaw::Rates-1);
    const int Rate=L.DayRates[Step];
    const double Now=FPlatformTime::Seconds();
    if(Folk&&Folk->Villages.IsValidIndex(FolkVisit)&&!FolkNear)FolkNear=MakeShared<FFolkNear>();
    auto Count=[&]{if(Folk&&FolkNear&&Folk->Villages.IsValidIndex(FolkVisit)){FFolkNear::CountDay(*Folk,FolkVisit,FolkNear->History);FFolkNear::TraceSouls(*Folk,FolkVisit,FolkNear->Trace);}};
    Count(); // the day the frame's AdvanceFolk landed, if any
    FolkBudgetBound=false;
    const bool Live=Folk&&Folk->LocalDay>0&&!ClockPaused&&!Flying&&ActiveWorld>=0&&TimeRate>0&&!AnnualView&&Follow<0&&!DayWatch&&!Gardening&&!Forming&&!Twilight;
    const double Spin=ActiveWorld>=0?FMath::Abs(SolarWorlds[ActiveWorld].SpinHours)/(24.*RotationSeconds):0.;
    if(Step<FFolkNearLaw::SlowRates||!Live){
        // The slow rates: the same clock step as everywhere (TickDay, at most a tenth of a second), as many times as the rate
        // asks; the folk map follows by whole days. Days the clock passed beyond the next are lived here, counted one by one;
        // the last is left to the next frame's AdvanceFolk (which saves), and counted then.
        const float Seconds=FMath::Min(Dt,.1f)*Rate;
        const int Steps=FMath::Max(1,FMath::CeilToInt(Seconds/.1f));
        for(int K=0;K<Steps;K++)TickDay(Seconds/Steps);
        if(Live){
            const int Goal=int(FMath::FloorToDouble((SystemDays-Folk->Epoch)/Folk->LocalDay+1.e-9));
            while(Folk->Day<Goal-1&&(FPlatformTime::Seconds()-Now)*1000.<L.DayBudgetMs){Folk->Advance(Folk->Day+1);Count();} // a backlog drains a budget a frame
        }
        FolkDayCarry=0;
    }else{
        // The fast rates: days lived here while DayBudgetMs lasts; the clock then follows the map at the same time of day by the
        // sun. A local day is one turn of the planet (SpinHours), so the sun stands a share LocalDay / YearDays of a turn
        // further round after each; the clock's place in the map's new day moves by that share, staying in that day.
        auto& M=*Folk;
        const double Phase=FMath::Clamp(FMath::Frac((SystemDays-M.Epoch)/M.LocalDay),0.,.999999);
        const double Wanted=FolkDayCarry+TimeRate*FMath::Min(Dt,.1f)*Rate*Spin/M.LocalDay;
        const int Whole=int(FMath::Min(Wanted,1.e6));
        int Lived=0;
        while(Lived<Whole){
            if((FPlatformTime::Seconds()-Now)*1000.>=L.DayBudgetMs){FolkBudgetBound=true;break;}
            M.Advance(M.Day+1);Count();++Lived;
        }
        FolkDayCarry=FolkBudgetBound?0.:Wanted-Whole;
        const double Year=Poses.IsValidIndex(ActiveWorld)?Poses[ActiveWorld].YearDays:0.;
        const double Sun=Year>0?FMath::Frac(Phase+(SolarWorlds[ActiveWorld].SpinHours>=0?1.:-1.)*Lived*M.LocalDay/Year):Phase;
        SetDay(M.Epoch+(M.Day+FMath::Clamp(Sun,0.,.999999))*M.LocalDay);
        if(M.Villages.Num())FolkLiving=M.Living();
    }
    // The rate actually achieved: local days lived over the frames of the last RateWindowSeconds (frame times as the game
    // ticks them; a film's frames are its own).
    const int Day=Folk?Folk->Day:0;
    FolkRateLog.Add({double(FMath::Max(Dt,0.f)),FolkRateDay>=0?FMath::Max(0,Day-FolkRateDay):0});FolkRateDay=Day;
    double Span=0;int Days=0,Keep=0;
    for(int K=FolkRateLog.Num()-1;K>=0&&Span<L.RateWindowSeconds;K--){Span+=FolkRateLog[K].Key;Days+=FolkRateLog[K].Value;++Keep;}
    if(Keep<FolkRateLog.Num())FolkRateLog.RemoveAt(0,FolkRateLog.Num()-Keep);
    FolkRateAchieved=Span>0?Days/Span:0.;
}
const FFolkPanel& AGenesis::BuildVillagePanel()
{
    using namespace Biosphere;
    if(!FolkPanel)FolkPanel=MakeShared<FFolkPanel>();
    auto& Out=*FolkPanel;
    if(!Folk||!Folk->Villages.IsValidIndex(FolkVisit)){Out=FFolkPanel{};return Out;}
    const auto& M=*Folk;
    const int Person=FolkJournal?FolkPerson:-1;
    if(Out.Map==&M&&Out.Day==M.Day&&Out.Village==FolkVisit&&Out.Person==Person&&Out.Acts==M.Applied)return Out;
    const double T0=FPlatformTime::Seconds();
    Out=FFolkPanel{};
    Out.Map=&M;Out.Day=M.Day;Out.Village=FolkVisit;Out.Person=Person;Out.Acts=M.Applied;
    Out.Rows.Reserve(16);Out.Journal.Reserve(24); // rows are filled through references
    const auto& R=M.Catalogue();
    const auto& Her=R.Heredity;
    const auto& V=M.Villages[FolkVisit];
    const int Year=FMath::Max(1,M.DaysPerYear);
    Out.Title=FString::Printf(TEXT("%s    /    VILLAGE %02d OF %d"),SolarWorlds.IsValidIndex(M.World)?*SolarWorlds[M.World].Name.ToUpper():TEXT(""),FolkVisit+1,M.Villages.Num());
    Out.Habitat=FString::Printf(TEXT("%s village"),Rule(V.Zone).Name);
    Out.Clock=FString::Printf(TEXT("Local day %d    /    year %d    /    %.0f m up"),M.Day,M.Day/Year+1,V.HeightM);
    // One walk over this village only.
    double Pantries=0;
    int Known[Matter::StudyCount]{};
    TMap<int32,int> Houses; // living members of each house
    int Hurt=0,Sick=0,Unable=0;
    for(const auto& F:V.Folk)if(F.Alive()){
        Pantries+=F.Food;
        Houses.FindOrAdd(F.House)++;
        if(F.Flags&FFolk::BodyFlag){
            bool H=false,S=false;
            for(const auto& K:V.MarksOf(F.Life.Id)){H|=K.Kind!=EMark::Sick&&K.Kind!=EMark::Immune;S|=K.Kind==EMark::Sick;}
            Hurt+=H;Sick+=S;Unable+=M.Unable(F);
        }
        for(uint32 Bits=F.Known;Bits;Bits&=Bits-1)Known[FMath::CountTrailingZeros(Bits)]++;
    }
    auto Row=[&](const TCHAR* Label)->TArray<FString>&{return Out.Rows.Add_GetRef({Label,{}}).Items;};
    Row(TEXT("Living"))={FolkWhole(V.Living),FString::Printf(TEXT("%d founders"),V.Founders),FString::Printf(TEXT("%d born"),V.Births)};
    auto& Lines=Row(TEXT("Houses"));
    Lines.Add(FString::Printf(TEXT("%d houses"),Houses.Num()));
    Houses.ValueSort([](int A,int B){return A>B;});
    int Shown=0;
    for(const auto& House:Houses){if(Shown++==FolkView.HousesShown)break;Lines.Add(FString::Printf(TEXT("%s %d"),*FolkHouse(R,V,House.Key),House.Value));}
    // Ties: standing of people and houses, grudges held both ways between houses, believers of each god.
    {
        const auto& X=R.Ties;
        TMap<int32,int16> SlotOf;
        TMap<int32,int64> HouseStanding;
        TArray<int16> People;
        for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive()){
            const auto& F=V.Folk[I];
            SlotOf.Add(F.Life.Id,int16(I));HouseStanding.FindOrAdd(F.House)+=F.Standing;
            if(F.Standing>0)People.Add(int16(I));
        }
        People.Sort([&](int16 A,int16 B){return V.Folk[A].Standing!=V.Folk[B].Standing?V.Folk[A].Standing>V.Folk[B].Standing:A<B;});
        auto& Most=Row(TEXT("Regarded"));
        for(int K=0;K<FMath::Min(FolkView.HousesShown,People.Num());K++){
            const auto& F=V.Folk[People[K]];
            Most.Add(FString::Printf(TEXT("%s %d"),*FolkName(R,V,F.Life.Id),F.Standing));
        }
        if(Most.IsEmpty())Most.Add(TEXT("nobody yet"));
        else Most.Add(TEXT("the first leads in name only"));
        HouseStanding.ValueSort([](int64 A,int64 B){return A>B;});
        auto& Top=Row(TEXT("House standing"));
        for(const auto& H:HouseStanding){if(Top.Num()==FolkView.HousesShown||H.Value<=0)break;Top.Add(FString::Printf(TEXT("%s %lld"),*FolkHouse(R,V,H.Key),H.Value));}
        if(Top.IsEmpty())Top.Add(TEXT("none"));
        TMap<TPair<int32,int32>,int64> Between; // a holder house toward another house: stored ties to it and to its people
        TMap<int32,int> Believers;
        for(const auto& T:V.Ties){
            const int16* S=SlotOf.Find(T.Who);
            if(!S)continue;
            const auto& H=V.Folk[*S];
            const int Q=M.Stored(H,T);
            int32 Other=0;
            switch(TieKind(T.Target)){
            case ETieTarget::House: Other=TieId(T.Target);break;
            case ETieTarget::Person: if(FFolkMap::Linked(V,T.Slot,T.Target))Other=V.Folk[T.Slot].House;break;
            case ETieTarget::God: if(M.Regard(V,H,T.Target)>=X.Believe)Believers.FindOrAdd(TieId(T.Target))++;break;
            default: break;
            }
            if(Other&&Other!=H.House)Between.FindOrAdd({H.House,Other})+=Q;
        }
        TArray<TPair<int64,FString>> Feuds;
        for(const auto& P:Between)if(P.Key.Key<P.Key.Value&&P.Value<=X.Resent){
            const int64* Back=Between.Find({P.Key.Value,P.Key.Key});
            if(Back&&*Back<=X.Resent)Feuds.Add({P.Value+*Back,FString::Printf(TEXT("%s and %s"),*FolkHouse(R,V,P.Key.Key),*FolkHouse(R,V,P.Key.Value))});
        }
        Feuds.Sort([](const TPair<int64,FString>& A,const TPair<int64,FString>& B){return A.Key!=B.Key?A.Key<B.Key:A.Value<B.Value;});
        auto& Grudges=Row(TEXT("House grudges"));
        for(int K=0;K<FMath::Min(FolkView.HousesShown,Feuds.Num());K++)Grudges.Add(Feuds[K].Value);
        if(Feuds.Num()>FolkView.HousesShown)Grudges.Add(FString::Printf(TEXT("%d more"),Feuds.Num()-FolkView.HousesShown));
        if(Grudges.IsEmpty())Grudges.Add(TEXT("none both ways"));
        auto& Faith=Row(TEXT("Belief"));
        Believers.KeySort([](int32 A,int32 B){return A<B;});
        for(const auto& B:Believers)Faith.Add(FString::Printf(TEXT("god %d: %d believe"),B.Key,B.Value));
        if(Faith.IsEmpty())Faith.Add(TEXT("nobody believes"));
    }
    auto& Deaths=Row(TEXT("Deaths"));
    for(int D=0;D<int(EDeath::Count);D++)if(V.Deaths[D])Deaths.Add(FString::Printf(TEXT("%s %d"),FolkDeathWord(D),V.Deaths[D]));
    if(Deaths.IsEmpty())Deaths.Add(TEXT("none"));
    Row(TEXT("Health"))={FString::Printf(TEXT("%d hurt"),Hurt),FString::Printf(TEXT("%d sick"),Sick),FString::Printf(TEXT("%d unable to work"),Unable)};
    Row(TEXT("Food"))={FString::Printf(TEXT("granary %s"),*FolkWhole(V.Granary)),FString::Printf(TEXT("pantries %s"),*FolkWhole(Pantries)),
        FString::Printf(TEXT("forage %s of %s"),*FolkWhole(V.Forage),*FolkWhole(V.ForageCap)),TEXT("food units")};
    Row(TEXT("Shelter"))={FString::Printf(TEXT("%s beds for %d"),*FolkWhole(V.Beds),V.Living),FString::Printf(TEXT("store keeps %s food units"),*FolkWhole(V.Keep))};
    auto& Hand=Row(TEXT("On hand"));
    auto& Ground=Row(TEXT("Ground"));
    for(int S=0;S<Matter::SubstanceCount;S++){
        if(V.Goods[S]>=1)Hand.Add(FString::Printf(TEXT("%s %s"),Matter::Substances[S]->Name,*FolkWhole(V.Goods[S])));
        if(V.Ground[S]>=1)Ground.Add(FString::Printf(TEXT("%s %s"),Matter::Substances[S]->Name,*FolkWhole(V.Ground[S])));
    }
    if(Hand.IsEmpty())Hand.Add(TEXT("nothing gathered"));
    if(Ground.IsEmpty())Ground.Add(TEXT("nothing exposed"));
    Ground.Add(TEXT("samples"));
    TArray<int> Studies;
    for(int S=0;S<Matter::StudyCount;S++)if(Known[S])Studies.Add(S);
    Studies.Sort([&](int A,int B){return Known[A]!=Known[B]?Known[A]>Known[B]:A<B;});
    auto& Heads=Row(TEXT("Studies"));
    for(int S:Studies)Heads.Add(FString::Printf(TEXT("%s %d"),Matter::Studies[S]->Property,Known[S]));
    if(Heads.IsEmpty())Heads.Add(TEXT("none known"));
    auto& Made=Row(TEXT("Made"));
    for(int P=0;P<R.Products.Num();P++)if(V.Made[P])Made.Add(FString::Printf(TEXT("%s %d"),Matter::Studies[R.Products[P].Study]->Product,V.Made[P]));
    if(Made.IsEmpty())Made.Add(TEXT("nothing yet"));
    for(int K=0;K<FMath::Min<int>(V.EventCount,FolkView.FeedLines);K++){
        const auto& E=V.Events[(V.EventNext-1-K+FFolkLaw::Events*2)%FFolkLaw::Events];
        Out.Feed.Add(FString::Printf(TEXT("Day %d    %s"),E.Day,*FolkEventWords(M,V,E)));
    }
    if(Person>=0&&V.Folk.IsValidIndex(Person)&&V.Folk[Person].Alive()){
        const auto& F=V.Folk[Person];
        const int Lived=M.Day-F.Life.Born;
        const bool Grown=Lived>=FMath::RoundToInt(FolkLaw.AdultYears*Year);
        Out.Name=FolkName(R,V,F.Life.Id).ToUpper();
        Out.Who=FString::Printf(TEXT("%s, %d years"),F.Sex?(Grown?TEXT("Woman"):TEXT("Girl")):(Grown?TEXT("Man"):TEXT("Boy")),Lived/Year);
        auto Line=[&](const TCHAR* Label)->TArray<FString>&{return Out.Journal.Add_GetRef({Label,{}}).Items;};
        Line(TEXT("Kind")).Add(Her.Kinds.IsValidIndex(F.Kind)?Her.Kinds[F.Kind].Label:FString(TEXT("?")));
        const int* Members=Houses.Find(F.House);
        Line(TEXT("House"))={FolkHouse(R,V,F.House),FString::Printf(TEXT("founded by %s"),*FolkName(R,V,F.House)),FString::Printf(TEXT("%d living"),Members?*Members:0)};
        // The most extreme traits by their words: distance of the stored byte from the centre.
        TArray<int,TInlineAllocator<FFolkCaps::Traits>> Order;
        for(int T=0;T<Her.Traits.Num();T++)Order.Add(T);
        Order.Sort([&](int A,int B){const int X=FMath::Abs(F.Trait[A]-128),Y=FMath::Abs(F.Trait[B]-128);return X!=Y?X>Y:A<B;});
        auto& Traits=Line(TEXT("Traits"));
        for(int K=0;K<FMath::Min(FolkView.TraitsShown,Order.Num());K++){
            const auto& T=Her.Traits[Order[K]];
            Traits.Add(FString::Printf(TEXT("%s %.2f"),F.Trait[Order[K]]>=128?*T.High:*T.Low,M.Trait(F,Order[K])));
        }
        auto& Parents=Line(TEXT("Parents"));
        if(F.Life.Parent||F.Father)Parents={FString::Printf(TEXT("mother %s"),*FolkName(R,V,F.Life.Parent)),FString::Printf(TEXT("father %s"),*FolkName(R,V,F.Father))};
        else Parents.Add(TEXT("founder"));
        const bool Paired=V.Folk.IsValidIndex(F.Partner)&&V.Folk[F.Partner].Alive();
        Line(TEXT("Partner")).Add(Paired?FolkName(R,V,V.Folk[F.Partner].Life.Id):FString(TEXT("none")));
        auto& Kids=Line(TEXT("Children"));
        int Extra=0;
        for(const auto& C:V.Folk)if(C.Alive()&&(C.Life.Parent==F.Life.Id||C.Father==F.Life.Id)){
            if(Kids.Num()<FolkView.ChildLines)Kids.Add(FolkName(R,V,C.Life.Id));else ++Extra;
        }
        if(Extra)Kids.Add(FString::Printf(TEXT("%d more"),Extra));
        if(Kids.IsEmpty())Kids.Add(TEXT("none living"));
        // Ties: the strongest four regards (kin base plus what happened), in words.
        {
            const auto& X=R.Ties;
            TArray<TPair<int,int32>,TInlineAllocator<16>> Held; // regard, target
            auto Add=[&](int32 Target,int Hint){
                for(const auto& H:Held)if(H.Value==Target)return;
                Held.Add({M.Regard(V,F,Target,Hint),Target});
            };
            for(const auto& T:V.TiesOf(F.Life.Id))Add(T.Target,T.Slot);
            if(Paired)Add(V.Folk[F.Partner].Life.Id,F.Partner);
            for(const int16 P:{F.Mother,F.Sire})if(V.Folk.IsValidIndex(P)&&V.Folk[P].Alive()&&(V.Folk[P].Life.Id==F.Life.Parent||V.Folk[P].Life.Id==F.Father))Add(V.Folk[P].Life.Id,P);
            Held.Sort([](const TPair<int,int32>& A,const TPair<int,int32>& B){return FMath::Abs(A.Key)!=FMath::Abs(B.Key)?FMath::Abs(A.Key)>FMath::Abs(B.Key):A.Value<B.Value;});
            auto& Ties=Line(TEXT("Ties"));
            for(int K=0;K<FMath::Min(4,Held.Num());K++){
                const int32 Target=Held[K].Value;
                FString Kin;
                if(TieKind(Target)==ETieTarget::Person){
                    const int32 Id=TieId(Target);
                    Kin=Paired&&V.Folk[F.Partner].Life.Id==Id?TEXT(", partner"):Id==F.Life.Parent?TEXT(", mother"):Id==F.Father?TEXT(", father"):TEXT("");
                    // The reason: the newest memory about that person, if one is kept.
                    const auto Mine=V.MemoriesOf(F.Life.Id);
                    for(int I=Mine.Num()-1;I>=0;I--){
                        const auto& Mem=Mine[I];
                        if(Mem.About!=Id||!R.Mind.Memories.IsValidIndex(Mem.Row)||R.Mind.Memories[Mem.Row].About!=EMemoryAbout::Other)continue;
                        Kin+=FString::Printf(TEXT(", %s (day %d)"),*FolkRemembers(R,V,Mem,TEXT("them")),M.Lived(Mem));
                        break;
                    }
                }
                Ties.Add(FString::Printf(TEXT("%s %s%s"),RegardWord(X,Held[K].Key,TieKind(Target)==ETieTarget::God),*FolkTieName(R,V,Target),*Kin));
            }
            if(Ties.IsEmpty())Ties.Add(TEXT("none yet"));
            int Rank=1,Count=0;
            for(const auto& O:V.Folk)if(O.Alive()){Count++;Rank+=O.Standing>F.Standing;}
            Line(TEXT("Standing"))={FString::Printf(TEXT("%d"),F.Standing),FString::Printf(TEXT("%d of %d"),Rank,Count)};
            TArray<int16,TInlineAllocator<16>> Heirs;
            M.Heirs(V,Person,Heirs);
            Line(TEXT("Heir")).Add(X.Heirs.IsEmpty()||Heirs.IsEmpty()?FString(TEXT("the granary")):FolkName(R,V,V.Folk[Heirs[0]].Life.Id));
        }
        int Axes[SoulAxes];
        for(int A=0;A<SoulAxes;A++)Axes[A]=A;
        Algo::Sort(Axes,[&](int A,int B){return FMath::Abs(F.Soul.Q[A])!=FMath::Abs(F.Soul.Q[B])?FMath::Abs(F.Soul.Q[A])>FMath::Abs(F.Soul.Q[B]):A<B;});
        auto& Soul=Line(TEXT("Soul"));
        for(int K=0;K<FolkView.SoulAxesShown;K++){
            const int A=Axes[K];
            Soul.Add(FString::Printf(TEXT("%s %d"),F.Soul.Q[A]>=0?*Poles().Pos[A]:*Poles().Neg[A],FMath::Abs(F.Soul.Q[A])/10));
        }
        int Trades[Matter::TradeCount];
        for(int T=0;T<Matter::TradeCount;T++)Trades[T]=T;
        Algo::Sort(Trades,[&](int A,int B){return F.Skill[A]!=F.Skill[B]?F.Skill[A]>F.Skill[B]:A<B;});
        auto& Skills=Line(TEXT("Skills"));
        for(int K=0;K<FolkView.SkillsShown&&F.Skill[Trades[K]];K++)Skills.Add(FString::Printf(TEXT("%s %d"),TradeName(Trades[K]),F.Skill[Trades[K]]*100/255));
        if(Skills.IsEmpty())Skills.Add(TEXT("untrained"));
        auto& Knows=Line(TEXT("Knows"));
        for(int S=0;S<Matter::StudyCount;S++)if(F.Known>>S&1)Knows.Add(Matter::Studies[S]->Property);
        if(Knows.IsEmpty())Knows.Add(TEXT("nothing yet"));
        auto& Doing=Line(TEXT("Doing"));
        if(F.Days&&F.Option!=255&&R.Act.IsValidIndex(F.Option)){
            Doing.Add(OptionName(R,F.Option));
            const bool Partnered=V.Folk.IsValidIndex(F.Target)&&V.Folk[F.Target].Alive();
            switch(R.Act[F.Option]){
            case EFolkAct::Gather: case EFolkAct::Study: case EFolkAct::Build:
                if(F.Subject<Matter::SubstanceCount)Doing.Add(Matter::Substances[F.Subject]->Name);break;
            case EFolkAct::Make: if(R.Products.IsValidIndex(F.Subject))Doing.Add(Matter::Studies[R.Products[F.Subject].Study]->Product);break;
            case EFolkAct::Teach: case EFolkAct::Learn:
                if(Partnered)Doing.Add(FString::Printf(TEXT("with %s"),*FolkName(R,V,V.Folk[F.Target].Life.Id)));
                if(F.Subject<Matter::StudyCount)Doing.Add(Matter::Studies[F.Subject]->Property);
                break;
            case EFolkAct::Court: case EFolkAct::Raise: case EFolkAct::Visit: if(Partnered)Doing.Add(FolkName(R,V,V.Folk[F.Target].Life.Id));break;
            default: break;
            }
            Doing.Add(FString::Printf(TEXT("%d %s left"),F.Days,F.Days==1?TEXT("day"):TEXT("days")));
        }else Doing.Add(TEXT("waiting for a need or an event"));
        Line(TEXT("Needs"))={FString::Printf(TEXT("pantry %.1f food units"),F.Food),FString::Printf(TEXT("tired %d%%"),F.Tired*100/255),
            FString::Printf(TEXT("cold %d%%"),F.Cold*100/255),FString::Printf(TEXT("unfed %d days"),F.Life.Lean)};
        // The felt needs: every row the needs file marks felt, by its label and level, so the reader sees what presses.
        {
            auto& Felt=Line(TEXT("Felt"));
            for(int NeedRow=0;NeedRow<R.Mind.Needs.Num();NeedRow++){
                const auto& N=R.Mind.Needs[NeedRow];
                if(!N.Felt)continue;
                const int Level=M.Need(V,F,NeedRow);
                Felt.Add(FString::Printf(TEXT("%s %d%%%s"),*N.Label.ToLower(),Level/10,N.Meter>=0&&Level>=N.Wake?TEXT(" (pressing)"):TEXT("")));
            }
            if(Felt.IsEmpty())Felt.Add(TEXT("no felt needs in this data"));
        }
        // The sheet: each stat now, and inborn with the mark that costs it when the body holds it back (no rule reads it).
        {
            TArray<FFolkStat> Stats;
            FolkSheet(M,V,F,Stats);
            auto& Sheet=Line(TEXT("Sheet"));
            for(const auto& S:Stats){
                const auto& Stat=R.Sheet.Stats[S.Row];
                Sheet.Add(S.NowPoints<S.InbornPoints?FString::Printf(TEXT("%s %d of %d (%s)"),*Stat.Label,S.NowPoints,S.InbornPoints,*FolkStatWhy(M,V,F,S))
                    :FString::Printf(TEXT("%s %d"),*Stat.Label,S.NowPoints));
            }
            const FString Calling=FolkCalling(R,F);
            Line(TEXT("Calling")).Add(Calling.IsEmpty()?FString(TEXT("no calling yet")):Calling);
        }
        // The soul: born with, now, and what life changed with the causes still remembered (no rule reads the words).
        {
            const FString Inborn=FolkSoulWords(F.Born),Now=FolkSoulWords(F.Soul);
            Line(TEXT("Soul"))={FString::Printf(TEXT("born %s"),Inborn.IsEmpty()?TEXT("even-tempered"):*Inborn),
                FString::Printf(TEXT("now %s"),Now.IsEmpty()?TEXT("even-tempered"):*Now)};
            TArray<FString> Changed;
            FolkDriftWords(R,V,F,Changed);
            if(!Changed.IsEmpty())Line(TEXT("Changed"))=MoveTemp(Changed);
        }
        // Mood: derived now from needs and felt memories; the word from the mind file's bands (no rule reads the word).
        if(R.Mind.Active){
            const int Mood=M.MoodOf(V,F);
            Line(TEXT("Mood"))={FString::Printf(TEXT("%s %d"),*FolkMoodWord(R,Mood),Mood)};
            auto& Mem=Line(TEXT("Remembers"));
            const auto Mine=V.MemoriesOf(F.Life.Id);
            for(int I=Mine.Num()-1;I>=0;I--){
                const int Felt=M.Felt(F,Mine[I]);
                Mem.Add(FString::Printf(TEXT("%s, day %d%s"),*FolkRemembers(R,V,Mine[I]),M.Lived(Mine[I]),Felt?*FString::Printf(TEXT(" (%+d)"),Felt):TEXT("")));
            }
            if(Mem.IsEmpty())Mem.Add(TEXT("nothing that stayed"));
        }
        // The body as a list: each mark on a part with its state and days to heal, then each capacity below full.
        auto& Body=Line(TEXT("Body"));
        const int Plan=M.Plan(F);
        for(const auto& K:V.MarksOf(F.Life.Id)){
            const int Days=M.HealDays(F,K);
            const FString Heal=Days>0?FString::Printf(TEXT(", %d %s"),Days,Days==1?TEXT("day"):TEXT("days")):FString();
            switch(K.Kind){
            case EMark::Sick:
                Body.Add(FString::Printf(TEXT("%s %s %d%%%s"),*FolkPartName(R,Plan,K.Part),R.Body.Illnesses.IsValidIndex(K.Row)?*R.Body.Illnesses[K.Row].Label.ToLower():TEXT("sick"),K.Severity*100/255,*Heal));break;
            case EMark::Immune:
                Body.Add(FString::Printf(TEXT("immune to %s%s"),R.Body.Illnesses.IsValidIndex(K.Row)?*R.Body.Illnesses[K.Row].Label.ToLower():TEXT("?"),*Heal));break;
            case EMark::Loss: Body.Add(FString::Printf(TEXT("%s lost"),*FolkPartName(R,Plan,K.Part)));break;
            case EMark::Bleed:
                Body.Add(FString::Printf(TEXT("%s %d%% (from %s)%s"),MarkWords[int(K.Kind)],K.Severity*100/255,*FolkPartName(R,Plan,K.Row).ToLower(),*Heal));break;
            default: Body.Add(FString::Printf(TEXT("%s %s %d%%%s"),*FolkPartName(R,Plan,K.Part),MarkWords[int(K.Kind)],K.Severity*100/255,*Heal));break;
            }
        }
        if(const auto* B=M.BodyOf(F)){
            for(int C=0;C<R.Body.Capacities.Num();C++)if(B->Cap[C]<255)Body.Add(FString::Printf(TEXT("%s %d%%"),*R.Body.Capacities[C].Label,B->Cap[C]*100/255));
            if(B->Unable)Body.Add(TEXT("cannot work"));
        }
        if(Body.IsEmpty())Body.Add(TEXT("Whole"));
        // The SoulSketcher receipt stored when this person last decided.
        Line(TEXT("Choice"))={FString::Printf(TEXT("picked %s"),*OptionName(R,F.Pick)),FString::Printf(TEXT("over %s"),*OptionName(R,F.Runner)),
            FString::Printf(TEXT("margin %d"),F.Margin),F.Reason<UE_ARRAY_COUNT(ReasonNames)?ReasonNames[F.Reason]:TEXT("?")};
    }
    Out.BuildMs=(FPlatformTime::Seconds()-T0)*1000.;
    return Out;
}
void AGenesis::DrawVillage(AHearthHUD& Hud,int W,int H)
{
    using namespace Illumination;
    using namespace Biosphere;
    const auto& Panel=BuildVillagePanel();
    if(Panel.Village<0||!Camera)return;
    FSheet UI(Hud,*this,W,H);
    const auto& V=Folk->Villages[FolkVisit];
    if(FolkNear)FolkNear->Covers=FolkCovers; // the last frame's panels: discs under them fade this frame
    FolkCovers.Reset();FolkScreen=FIntPoint(W,H);
    auto Cover=[&](float X,float Y,float Width,float Height){FolkCovers.Add(FBox2D(FVector2D(X,Y)*UI.U,FVector2D(X+Width,Y+Height)*UI.U));};
    // The village's place on the ground, projected as the atlas does.
    {
        const auto Cam=Camera->GetActorQuat();
        const double F=.5*W/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
        const auto P=Cam.UnrotateVector(V.Direction*(Radius()+FMath::Max(0.f,V.HeightM))-EyeMetres);
        if(P.X>0&&Altitude>FolkNearLaw.LabelAboveM){ // close up, the circles show the village
            const float X=float(.5*W+F*P.Y/P.X)/UI.U,Y=float(.5*H-F*P.Z/P.X)/UI.U;
            UI.Arc(X,Y,13,0,360,Ink,5);UI.Arc(X,Y,13,0,360,Rose,2.2f);
            UI.Rect(X+20,Y-15,132,30,Ink);
            UI.Text(FString::Printf(TEXT("%d living"),V.Living),X+30,Y,17,Ivory,0,116);
        }
    }
    constexpr float Pad=20,LabelW=96,Line=24,Size=17,Small=15;
    // Wraps items into lines that fit Width at Size.
    auto Wrap=[&](const TArray<FString>& Items,float Width){
        TArray<FString> Lines;
        FString Now;
        for(const auto& Item:Items){
            const FString Try=Now.IsEmpty()?Item:Now+TEXT(",  ")+Item;
            if(!Now.IsEmpty()&&UI.Measure(Try,Size)>Width){Lines.Add(Now+TEXT(","));Now=Item;}else Now=Try;
        }
        if(!Now.IsEmpty())Lines.Add(Now);
        return Lines;
    };
    // A card of labelled rows; returns the bottom edge.
    auto Card=[&](float X,float Y,float Width,const FString& Caption,const FString& Head,const FString& Sub,const TArray<FFolkPanel::FRow>& Rows,
        const TArray<FString>* Feed,FLinearColor Accent,float Bottom){
        const float Text=Width-Pad*2-LabelW;
        TArray<TPair<const FString*,TArray<FString>>> Laid;
        float Height=112;
        for(const auto& R:Rows){Laid.Add({&R.Label,Wrap(R.Items,Text)});Height+=Laid.Last().Value.Num()*Line+4;}
        int FeedShown=0;
        if(Feed&&!Feed->IsEmpty()){
            Height+=Line+6;
            for(;FeedShown<Feed->Num()&&Y+Height+Line+14<=Bottom;FeedShown++)Height+=Line-2;
        }
        Height=FMath::Min(Height+12,Bottom-Y);
        UI.Card(X,Y,Width,Height,Accent);Cover(X,Y,Width,Height);
        UI.Text(Caption,X+Pad,Y+24,Theme.Caption,Accent,0,Width-Pad*2);
        UI.Text(Head,X+Pad,Y+55,Theme.Head-3,Ivory,0,Width-Pad*2);
        UI.Text(Sub,X+Pad,Y+85,Theme.Small,Slate,0,Width-Pad*2);
        UI.Line(X+Pad,Y+102,X+Width-Pad,Y+102,Slate.CopyWithNewOpacity(.25f));
        float At=Y+124;
        for(const auto& L:Laid){
            if(At+Line>Y+Height)break;
            UI.Text(*L.Key,X+Pad,At,Small,Slate,0,LabelW-8);
            for(const auto& S:L.Value){UI.Text(S,X+Pad+LabelW,At,Size,Ivory,0,Text);At+=Line;}
            At+=4;
        }
        if(FeedShown){
            At+=4;
            UI.Text(TEXT("Recent"),X+Pad,At,Small,Accent,0,LabelW);
            At+=Line;
            for(int K=0;K<FeedShown;K++){UI.Text((*Feed)[K],X+Pad,At,Small,Ivory,0,Width-Pad*2);At+=Line-2;}
        }
        return Y+Height;
    };
    const float Top=Theme.Margin,Dock=UI.H-82;
    const float Left=Theme.Margin,PanelW=500;
    // In the close view the panels fold to slim strips in a top band, so the whole village stands in the open;
    // I brings the full panels back. The legend takes the band's middle.
    const bool Folded=FolkClose&&!FolkPanels;
    constexpr float StripW=300;
    // The discs and family lines go down first, so every panel and the legend stand over them.
    const bool Journal=FolkJournal&&!Panel.Name.IsEmpty();
    const float LegendLeft=Folded?Left+StripW+16:Left+PanelW+20;
    const float LegendRight=Folded?UI.W-Theme.Margin-(Journal?StripW+16:0):UI.W-Theme.Margin-(FolkJournal?460:0)-20;
    if(!FolkTableShown)DrawFolkNear(UI,LegendLeft,LegendRight); // from orbit no disc shows; the table has its own legend
    if(Folded){
        auto Strip=[&](float X,const FString& Caption,const FString& Head,const FString& Sub,const FString& Foot,FLinearColor Accent){
            const float Height=FolkNearLaw.BandU;
            UI.Card(X,Top,StripW,Height,Accent);Cover(X,Top,StripW,Height);
            UI.Text(Caption,X+Pad,Top+24,Theme.Caption,Accent,0,StripW-Pad*2);
            UI.Text(Head,X+Pad,Top+55,Theme.Head-7,Ivory,0,StripW-Pad*2);
            UI.Text(Sub,X+Pad,Top+88,Theme.Small,Slate,0,StripW-Pad*2);
            if(!Foot.IsEmpty())UI.Text(Foot,X+Pad,Top+120,Theme.Caption,Accent,0,StripW-Pad*2);
        };
        Strip(Left,Panel.Title,Panel.Habitat,Panel.Clock,FString(),Gold);
        // The god acts stay at hand as slim chips along the strip's foot, one per row of folk-acts.json.
        {
            const auto& Acts=FFolkRules::Shared().Acts;
            float X=Left+Pad;
            const float Y=Top+FolkNearLaw.BandU-34,ChipH=24;
            for(int K=0;K<FFolkRules::Shared().Keyed();K++){
                const FString Label=Acts[K].Label;
                const float Width=UI.Measure(Label,Theme.Caption-1)+38;
                if(X+Width>Left+StripW-Pad*.5f)break;
                const FKey Digit=CommandFor(FString::FromInt(K+1));
                const float Glow=UI.Action(X,Y,Width,ChipH,Digit);
                UI.Plate(X,Y,Width,ChipH,9,Ink,Ink);
                UI.Key(FString::FromInt(K+1),X+3,Y+ChipH*.5f,20,20);
                UI.Text(Label,X+28,Y+ChipH*.5f,Theme.Caption-1,FMath::Lerp(Ivory,Gold,Glow),0,Width-32);
                X+=Width+6;
            }
        }
        if(Journal){
            FString Doing;
            for(const auto& R:Panel.Journal)if(R.Label==TEXT("Doing")){Doing=FString::Join(R.Items,TEXT(",  "));break;}
            Strip(UI.W-Theme.Margin-StripW,Panel.Name,Panel.Who,Doing.IsEmpty()?FString(TEXT("Tab next person")):Doing,
                FolkFollow?FString(TEXT("Following    /    F or Esc lets go")):FString(TEXT("F follow    /    I full journal")),Aqua);
        }
    }else if(FolkTableShown){
        DrawFolkTable(UI,Left,Top,Dock-48);
    }else{
    const float Base=Card(Left,Top,PanelW,Panel.Title,Panel.Habitat,Panel.Clock,Panel.Rows,&Panel.Feed,Gold,Dock-62);
    // God acts from the data table, one button per row.
    {
        const auto& Acts=FFolkRules::Shared().Acts;
        float X=Left;
        const float Y=Base+10;
        for(int K=0;K<FFolkRules::Shared().Keyed();K++){
            const auto& A=Acts[K];
            const FString Label=FString::Printf(TEXT("%s  (%s %s)"),*A.Label,*FolkWhole(A.Amount),A.Substance>=0?Matter::Substances[A.Substance]->Name:*A.Unit);
            const float Width=FMath::Min(PanelW,UI.Measure(Label,Theme.Small)+62);
            if(X+Width>Left+PanelW+260)break;
            const FKey Digit=CommandFor(FString::FromInt(K+1));
            const float Glow=UI.Action(X,Y,Width,40,Digit);
            UI.Plate(X,Y,Width,40,12,Ink,Ink);Cover(X,Y,Width,40);
            UI.Key(FString::FromInt(K+1),X+10,Y+20,26);
            UI.Text(Label,X+46,Y+20,Theme.Small,FMath::Lerp(Ivory,Gold,Glow),0,Width-54);
            X+=Width+10;
        }
    }
    if(FolkJournal&&!Panel.Name.IsEmpty())
        Card(UI.W-Theme.Margin-460,Top,460,Panel.Name,Panel.Who,TEXT("Tab next person    /    Shift Tab previous"),Panel.Journal,nullptr,Aqua,Dock-8);
    }
    Cover(0,UI.H-82,UI.W,82); // the dock's band
    const TCHAR* Esc=FolkFollow?TEXT("Let go"):FolkJournal?TEXT("Close journal"):TEXT("Leave");
    const int RateStep=FMath::Clamp<int>(FolkRate,0,FFolkNearLaw::Rates-1);
    // Past the slow rates the dock says the rate achieved: local days lived per real second, and if the budget held it back.
    const FString Rate=RateStep<FFolkNearLaw::SlowRates?FString::Printf(TEXT("Days x%d"),FolkNearLaw.DayRates[RateStep]):
        FString::Printf(TEXT("x%d: %.0f days/s%s"),FolkNearLaw.DayRates[RateStep],FolkRateAchieved,FolkBudgetBound?TEXT(" (all it can)"):TEXT(""));
    if(FolkClose)
        UI.Dock({{TEXT("Up"),TEXT("Village")},{TEXT("Click"),TEXT("Person")},{TEXT("Tab"),TEXT("Next")},{TEXT("F"),FolkFollow?TEXT("Let go"):TEXT("Follow")},
            {TEXT("WASD"),TEXT("Pan")},{TEXT("V"),TEXT("Overview")},{TEXT("C"),TEXT("Colour")},{TEXT("L"),TEXT("Lines")},{TEXT("B"),FolkHouseShown?TEXT("Hide house"):TEXT("House")},{TEXT("O"),TEXT("Stories")},{TEXT("G"),TEXT("Circles")},{TEXT("N  K"),TEXT("Stat, soul")},{TEXT("M"),TEXT("Souls")},{TEXT("Z"),TEXT("History")},{TEXT("T"),TEXT("Villages")},{TEXT("I"),FolkPanels?TEXT("Fold panels"):TEXT("Panels")},
            {TEXT("-  ="),*Rate},{TEXT("P"),ClockPaused?TEXT("Resume"):TEXT("Pause")},{TEXT("Esc"),Esc}});
    else if(FolkTableShown)
        UI.Dock({{TEXT("Click"),TEXT("Visit")},{TEXT("Q"),TEXT("Measure")},{TEXT("X"),FolkMeasureUp?TEXT("Highest first"):TEXT("Lowest first")},{TEXT("K"),TEXT("Soul axis")},
            {TEXT("T"),TEXT("Close table")},{TEXT("-  ="),*Rate},{TEXT("P"),ClockPaused?TEXT("Resume"):TEXT("Pause")},{TEXT("Esc"),TEXT("Close table")}});
    else // the overview has no folded panels and no discs to pick
        UI.Dock({{TEXT("Up"),TEXT("Next village")},{TEXT("Down"),TEXT("Previous")},{TEXT("Tab"),FolkJournal?TEXT("Next person"):TEXT("Journal")},
            {TEXT("Left"),TEXT("Person")},{TEXT("V"),TEXT("Close up")},{TEXT("C"),TEXT("Colour")},{TEXT("T"),TEXT("Villages")},{TEXT("Z"),TEXT("History")},{TEXT("-  ="),*Rate},{TEXT("P"),ClockPaused?TEXT("Resume"):TEXT("Pause")},{TEXT("Esc"),Esc}});
}
