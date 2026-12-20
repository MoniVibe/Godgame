#include "WolfLens.h"
#include "Genesis.h"
#include "Hearth.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"

namespace
{
using namespace Biosphere;
FString WolfNumber(uint64 Key){return FString::Printf(TEXT("#%u"),uint32(Key));}
FString WolfYear(int Step)
{
    return Step<0?FString(TEXT("Founder")):FString::Printf(TEXT("Year %d"),Step/Pasture.StepsPerYear);
}
FString DeathNote(ELoss Cause)
{
    switch(Cause){
    case ELoss::Wounds:return TEXT("Died of wounds");
    case ELoss::Starved:return TEXT("Starved");
    case ELoss::Natural:return TEXT("Natural death");
    case ELoss::Taken:return TEXT("Taken");
    case ELoss::Removed:return TEXT("Removed");
    case ELoss::Predation:return TEXT("Killed by a predator");
    case ELoss::Drought:return TEXT("Drought");
    default:return TEXT("Record unavailable");
    }
}
}

void AGenesis::DrawWolf(AHearthHUD& Hud,int W,int H)
{
    using namespace Illumination;
    using namespace Biosphere;
    FSheet UI(Hud,*this,W,H);
    const auto& Lens=*WolfLens;
    const auto& S=Lens.Wolf;
    const auto& Law=WolfViewLaw;
    const float Pad=Theme.Margin,Width=Law.CardWidth,Inset=20,Left=Pad+Inset;
    const float Right=UI.W-Pad-Width,TextW=Width-Inset*2;
    const auto& Route=Migration->Tracks[Follow];
    const auto& L=Route.Life;
    const auto* Animal=Lens.Alive()&&Route.WolfKey(S.Slot)==Lens.Focus?&L.Wolves[S.Slot]:nullptr;
    const auto Accent=Animal?Gold:Rose;
    auto Button=[&](FKey K,float X,float Y,float Span,const TCHAR* Hint,const FString& Label,bool Enabled=true){
        const float Active=Enabled?UI.Action(X,Y-17,Span,34,K):0.f;
        const auto Color=Enabled?FMath::Lerp(Ivory,Aqua,Active):Slate;
        const float KeyWidth=FCString::Strlen(Hint)>1?60.f:30.f;
        if(Enabled)UI.Key(Hint,X,Y,KeyWidth);
        const float Offset=Enabled?KeyWidth+8.f:0.f;
        UI.Text(Label,X+Offset,Y,Theme.Body,Color,0,Span-Offset);
    };

    FString HuntStatus;
    if(Animal&&!AnnualView){
        const auto Hike=Migration->Locate(*this,Follow);
        const auto Cam=Camera->GetActorQuat();
        const double Focal=.5*UI.W/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
        auto Mark=[&](int Slot,bool Selected){
            const auto A=Route.Member(*this,Hike,Route.Members+Slot);
            const auto V=Cam.UnrotateVector(A.Position+A.Position.GetSafeNormal()*Law.SubjectHeightM*A.Scale-EyeMetres);
            if(V.X<=0)return;
            const float X=float(.5*UI.W+Focal*V.Y/V.X),Y=float(.5*UI.H-Focal*V.Z/V.X);
            if(X<0||Y<0||X>UI.W||Y>UI.H-80)return;
            const float R=FMath::Clamp(float(Focal*A.Scale/V.X)*.67f,Law.MarkerGap,UI.H*.19f);
            if(Selected){
                // Open arcs leave the posture, head and stride unobscured.
                for(const float Start:{-112.f,68.f}){
                    UI.Arc(X,Y,R,Start,Start+44,Ink,5);
                    UI.Arc(X,Y,R,Start,Start+44,Gold,2);
                }
                if(Y-R>Pad+37){
                    UI.Plate(X-44,Y-R-39,88,29,12,Ink,Ink);
                    UI.Text(WolfNumber(S.Key),X,Y-R-25,Theme.Body,Gold,.5f,78);
                }
            }else{
                UI.Arc(X,Y-R,8,3,177,Ink,5);UI.Arc(X,Y-R,8,3,177,Aqua,2);
            }
        };
        for(int I=0;I<L.Wolves.Num();I++){
            const uint64 Kid=Route.WolfKey(I);
            if(Kid&&Lens.Children.Contains(Kid))Mark(I,false);
        }
        Mark(S.Slot,true);
        const auto Wolf=Route.Member(*this,Hike,Route.Members+S.Slot);
        FString Quarry,Response,Lineage,Build;
        const auto& Trail=L.Trail;
        const auto& Moves=Trail.Moves.IsEmpty()?Hike.Opening:Trail.Moves;
        const int Index=Trail.Small.Num()+S.Slot;
        if(Moves.IsValidIndex(Index)&&Moves[Index].Id==Animal->Id){
            const auto& Move=Moves[Index];
            if(Move.Meal>0)HuntStatus=FString::Printf(TEXT("Ate prey #%d"),Move.Meal);
            if(Trail.Small.IsValidIndex(Move.Target)){
                const auto& Prey=Trail.Small[Move.Target];
                const bool Feeding=Move.Meal&&Moves[Move.Target].Id==Move.Meal&&Prey.Food>0;
                const bool Pursuit=Trail.Seconds<Move.Until&&Prey.Alive()&&Moves[Move.Target].Id==Prey.Id;
                FAnimal A{};
                if((Feeding||Pursuit)&&Route.TrailMember(*this,Hike,Move.Target,A)){
                    const auto& Path=Moves[Move.Target];
                    Quarry=FString::Printf(TEXT("%s #%u"),Prey.Hunter?TEXT("Fox"):TEXT("Hare"),A.Id);
                    Response=Feeding?TEXT("Caught"):A.Activity==EActivity::Flee?TEXT("Fleeing"):
                        Path.Target>=0&&Trail.Seconds<Path.Until?TEXT("Hunting"):TEXT("No flight");
                    Lineage=Prey.Parent?FString::Printf(TEXT("Parent #%d"),Prey.Parent):FString(TEXT("Founder"));
                    Build=FString::Printf(TEXT("Adult build  %.0f%%"),100.*A.BuildScale());
                    HuntStatus=FString::Printf(TEXT("%s %s #%u"),Feeding?TEXT("Eating"):TEXT("Chasing"),Prey.Hunter?TEXT("fox"):TEXT("hare"),A.Id);
                    const auto V=Cam.UnrotateVector(A.Position+A.Position.GetSafeNormal()*EncounterScale(A)-EyeMetres);
                    if(V.X>0){
                        const float X=float(.5*UI.W+Focal*V.Y/V.X),Y=float(.5*UI.H-Focal*V.Z/V.X);
                        const float R=FMath::Clamp(float(Focal*EncounterScale(A)/V.X),12.f,UI.H*.08f);
                        if(X>Pad+Width+R&&X<Right-R&&Y>R+39&&Y<UI.H-90){
                            UI.Arc(X,Y,R,40,140,Ink,5);UI.Arc(X,Y,R,40,140,Aqua,2);
                            UI.Plate(X-29,Y-R-26,58,23,10,Ink,Ink);
                            UI.Text(FString::Printf(TEXT("#%u"),A.Id),X,Y-R-15,Theme.Small,Aqua,.5f,54);
                        }
                    }
                }
            }
        }
        int Seen=0,Heard=0,Relayed=0,Moving=0;
        double Nearest=DBL_MAX;
        for(int I=0;I<Route.Members;I++)if(Route.Present(I)){
            const auto& Elk=Hike.Travellers[I];
            Nearest=FMath::Min(Nearest,FVector::Dist(Elk.Position,Wolf.Position));
            Seen+=Elk.Warning==EWarning::Seen;
            Heard+=Elk.Warning==EWarning::Heard;
            Relayed+=Elk.Warning==EWarning::Relay;
            Moving+=Elk.Fleeing;
        }
        if(!Lens.Finding){
            const float Y=Pad+((!Lens.Message.IsEmpty()||Lens.LastNumber)?178:114);
            UI.Card(Right,Y,Width,205,Aqua);
            UI.Text(TEXT("HERD RESPONSE"),Right+Inset,Y+23,Theme.Caption,Aqua);
            UI.Text(Nearest==DBL_MAX?FString(TEXT("No elk")):FString::Printf(TEXT("Nearest  %.1f m"),Nearest),
                Right+Width-Inset,Y+23,Theme.Small,Ivory,1,TextW*.5f);
            UI.Text(Seen+Heard?FString::Printf(TEXT("%d saw a wolf    /    %d heard one"),Seen,Heard):FString(TEXT("No alarm in the herd")),
                Right+Inset,Y+57,Theme.Body,Ivory,0,TextW);
            UI.Text(FString::Printf(TEXT("%d warned nearby    /    %d fleeing"),Relayed,Moving),Right+Inset,Y+86,Theme.Small,Slate,0,TextW);
            Button(EKeys::T,Right+Inset,Y+130,TextW,TEXT("T"),TEXT("Advance to daylight"));
            Button(EKeys::F,Right+Inset,Y+174,TextW,TEXT("F"),TEXT("Next feeding ground"));
            if(!Quarry.IsEmpty()){
                const float At=Y+205+Law.Gap;
                UI.Card(Right,At,Width,80,Aqua);
                UI.Text(Quarry,Right+Inset,At+24,Theme.Body,Ivory,0,TextW*.5f);
                UI.Text(Response,Right+Width-Inset,At+24,Theme.Body,Aqua,1,TextW*.5f);
                UI.Text(Lineage,Right+Inset,At+55,Theme.Small,Slate,0,TextW*.45f);
                UI.Text(Build,Right+Width-Inset,At+55,Theme.Small,Ivory,1,TextW*.55f);
            }
        }
    }

    const float Top=Pad;
    UI.Card(Pad,Top,Width,305,Accent);
    UI.Icon(EGlyph::Paw,Left+15,Top+30,26,Accent);
    UI.Text(FString::Printf(TEXT("%s   /   WOLF LINE"),*SolarWorlds[ActiveWorld].Name.ToUpper()),Left+40,Top+30,Theme.Caption,Accent,0,TextW-40);
    UI.Text(TEXT("Wolf ")+WolfNumber(Lens.Focus),Left,Top+70,36,Ivory,0,TextW-85);
    if(S.Key){
        UI.Text(S.Male?TEXT("Male"):TEXT("Female"),Left+TextW,Top+70,Theme.Body,Slate,1,80);
        const int Age=(Animal?L.Step:S.Died)-S.Born;
        const FString Years=FString::Printf(TEXT("%.1f yr"),double(Age)/Pasture.StepsPerYear);
        const FString Life=Animal?FString::Printf(TEXT("Range %02d   /   Pack %d"),Follow+1,S.Slot/RangeRules.PackSize+1):DeathNote(S.Cause)+TEXT("   /   ")+WolfYear(S.Died);
        UI.Text(Life,Left,Top+105,Theme.Body,Animal?Aqua:Rose,0,TextW-78);
        UI.Text(Years,Left+TextW,Top+105,Theme.Body,Ivory,1,74);
        UI.Line(Left,Top+130,Left+TextW,Top+130,Slate.CopyWithNewOpacity(.35f));
        UI.Text(WolfYear(S.Born)+FString::Printf(TEXT("   /   Born on range %02d"),S.Home+1),Left,Top+154,Theme.Body,Ivory,0,TextW);
        const FString Journey=S.Home!=S.Track?(S.Moved<0?FString(TEXT("Moved")):WolfYear(S.Moved))+FString::Printf(TEXT("   /   Moved to range %02d"),S.Track+1):
            FString(TEXT("Stayed on the birth range"));
        UI.Text(Journey,Left,Top+181,Theme.Body,Slate,0,TextW);
        UI.Text(FString::Printf(TEXT("Boldness   %+d"),S.Bold),Left,Top+219,Theme.Body,Ivory,0,TextW*.55f);
        const float Middle=Left+TextW-65,Tip=Middle+62*S.Bold/1000.f;
        UI.Line(Middle-62,Top+219,Middle+62,Top+219,Slate.CopyWithNewOpacity(.48f),2);
        UI.Line(Middle,Top+219,Tip,Top+219,Gold,4);UI.Line(Middle,Top+213,Middle,Top+225,Ivory,1);
        if(Animal){
            const float Hunger=float(L.Hunger(*Animal));
            if(Age<HuntLaw.FirstHuntSteps)HuntStatus=TEXT("Pup");
            else if(HuntStatus.IsEmpty()&&L.Trail.Seconds>=NurseryLaw.WindS)HuntStatus=TEXT("Travelling");
            else if(HuntStatus.IsEmpty())HuntStatus=L.WillHunt(*Animal)?TEXT("Inclined to hunt"):TEXT("Inclined to rest");
            UI.Text(HuntStatus,Left,Top+259,Theme.Body,Aqua,0,TextW*.54f);
            UI.Text(FString::Printf(TEXT("Hunger  %.0f%%"),Hunger*100.f),Left+TextW,Top+259,Theme.Small,Ivory,1,TextW*.44f);
            UI.Bar(Left,Top+282,TextW,Hunger,Gold);
        }else UI.Text(TEXT("Last range shown   /   no live marker"),Left,Top+266,Theme.Small,Slate,0,TextW);
    }
    const float FamilyY=Top+305+Law.Gap;
    const auto& Kin=Lens.List();
    const float Rows=FMath::Max(1,Lens.Page.Num())*Law.RowHeight;
    UI.Card(Pad,FamilyY,Width,159+Rows,Aqua);
    UI.Text(TEXT("PARENTS"),Left,FamilyY+23,Theme.Caption,Aqua);
    Button(EKeys::One,Left,FamilyY+53,TextW*.5f,TEXT("1"),S.Mother?TEXT("Dam ")+WolfNumber(S.Mother):FString(TEXT("Dam unknown")),S.Mother!=0);
    Button(EKeys::Two,Left+TextW*.52f,FamilyY+53,TextW*.48f,TEXT("2"),S.Sire?TEXT("Sire ")+WolfNumber(S.Sire):FString(TEXT("Sire unknown")),S.Sire!=0);
    UI.Line(Left,FamilyY+78,Left+TextW,FamilyY+78,Slate.CopyWithNewOpacity(.35f));
    const FString Kind=Lens.Descendants?TEXT("LIVING DESCENDANTS"):TEXT("DIRECT OFFSPRING");
    UI.Text(Kind,Left,FamilyY+101,Theme.Caption,Aqua,0,TextW-80);
    UI.Text(Kin.Num()?FString::Printf(TEXT("%d / %d"),Lens.Cursor+1,Kin.Num()):TEXT("0"),Left+TextW,FamilyY+101,Theme.Small,Ivory,1,75);
    if(!Kin.Num())UI.Text(Lens.Descendants?TEXT("No living descendants found"):TEXT("No offspring recorded"),Left,FamilyY+141,Theme.Body,Slate,0,TextW);
    for(int I=0;I<Lens.Page.Num();I++){
        const auto& K=Lens.Page[I];
        const bool On=Lens.PageStart+I==Lens.Cursor;
        const float Y=FamilyY+140+Law.RowHeight*I;
        UI.Action(Left-6,Y-20,TextW+12,40,On?EKeys::Enter:I==0?EKeys::Three:I==1?EKeys::Four:I==2?EKeys::Five:EKeys::Six);
        if(On){
            UI.Plate(Left-8,Y-20,TextW+16,40,9,Aqua.CopyWithNewOpacity(.19f),Aqua.CopyWithNewOpacity(.10f));
            UI.Line(Left-4,Y-11,Left-4,Y+11,Aqua,3);
        }
        UI.Text(WolfNumber(K.Key),Left+7,Y,21,On?Aqua:Ivory,0,TextW*.33f);
        UI.Text(Lens.Descendants?(K.Male?TEXT("Male"):TEXT("Female")):(K.Male?TEXT("Son"):TEXT("Daughter")),Left+TextW*.37f,Y,Theme.Small,Slate,0,TextW*.28f);
        const auto State=K.Died>=0?TEXT("Died Y")+FString::FromInt(K.Died/Pasture.StepsPerYear):FString::Printf(TEXT("Range %02d"),K.Track+1);
        UI.Text(State,Left+TextW,Y,Theme.Small,K.Died>=0?Rose:Ivory,1,TextW*.34f);
    }
    UI.Text(Lens.Partial?TEXT("Earlier records incomplete"):Lens.Descendants?TEXT("Closest generation first"):TEXT("Oldest first"),Left,FamilyY+Rows+134,Theme.Small,Slate,0,TextW);
    UI.Card(Right,Top,Width,100,Gold);
    UI.Text(FString::Printf(TEXT("YEAR  %.1f    /    %s"),double(L.Step)/Pasture.StepsPerYear,ClockPaused||Lens.Finding?TEXT("PAUSED"):TEXT("LIVE")),Right+Inset,Top+25,Theme.Caption,Gold,0,TextW);
    Button(EKeys::SpaceBar,Right+Inset,Top+64,TextW*.54f,TEXT("Space"),TEXT("Next year"));
    Button(EKeys::U,Right+Inset+TextW*.55f,Top+64,TextW*.45f,TEXT("U"),AnnualView?TEXT("Close"):TEXT("Survey"),Animal!=nullptr);
    if(Lens.Finding){
        UI.Card(Right,Top+115,Width,135,Aqua);
        UI.Text(TEXT("FIND BY BIRTH NUMBER"),Right+Inset,Top+141,Theme.Caption,Aqua);
        UI.Text(TEXT("#")+Lens.Digits+TEXT("_"),Right+Inset,Top+180,Theme.Head,Ivory,0,TextW);
        UI.Action(Right+Width-Inset-47,Top+158,47,43,EKeys::Period);
        UI.Key(TEXT("."),Right+Width-Inset-42,Top+180,42);
        UI.Text(Lens.Message.IsEmpty()?TEXT("Number or birth range.number"):Lens.Message,Right+Inset,Top+221,Theme.Small,Slate,0,TextW);
        UI.Dock({{TEXT("0"),TEXT("")},{TEXT("1"),TEXT("")},{TEXT("2"),TEXT("")},{TEXT("3"),TEXT("")},{TEXT("4"),TEXT("")},{TEXT("5"),TEXT("")},{TEXT("6"),TEXT("")},{TEXT("7"),TEXT("")},{TEXT("8"),TEXT("")},{TEXT("9"),TEXT("")},{TEXT("Enter"),TEXT("Find")},{TEXT("Esc"),TEXT("Cancel")}});
    }else{
        if(!Lens.Message.IsEmpty()||Lens.LastNumber){
            const auto Notice=Lens.Message.IsEmpty()?FString::Printf(TEXT("N   /   Next match for #%u"),Lens.LastNumber):Lens.Message;
            UI.Card(Right,Top+114,Width,50,Aqua);
            UI.Text(Notice,Right+Inset,Top+139,Theme.Body,Ivory,0,TextW);UI.Action(Right,Top+114,Width,50,EKeys::N);
        }
        if(Animal&&!AnnualView){
            UI.Plate(Right+Width-256,UI.H-122,256,32,12,Ink,Ink);
            UI.Text(TEXT("A / D   Orbit      Wheel   Zoom"),Right+Width-128,UI.H-106,Theme.Small,Ivory,.5f,240);
        }
        UI.Dock({{TEXT("Left"),TEXT("Prev")},{TEXT("Right"),TEXT("Wolf")},{TEXT("X"),TEXT("Range")},{TEXT("M"),TEXT("Migrant")},{TEXT("G"),TEXT("Find")},
            {TEXT("Tab"),Lens.Descendants?TEXT("Offspring"):TEXT("Living kin")},{TEXT("Up"),TEXT("")},{TEXT("Down"),TEXT("Select")},{TEXT("Enter"),TEXT("Follow")},
            {TEXT("B"),TEXT("Back")},{TEXT("P"),ClockPaused?TEXT("Resume"):TEXT("Pause")},{TEXT("Esc"),TEXT("Exit")}});
    }
}
