#include "WolfLens.h"
#include "Mouth.h"
#include "TrailHabitat.h"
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

    const bool CloseClock=!AnnualView&&!Lens.Finding;
    const float Extra=CloseClock?42.f:0.f;
    const int64 Elapsed=FMath::RoundToInt64((Migration->Through-Migration->Epoch)*TrailLaw.SecondsPerDay);
    const int InDay=int(Elapsed%int64(TrailLaw.SecondsPerDay));
    const FString Time=FString::Printf(TEXT("%lldd  %02d:%02d:%02d"),Elapsed/int64(TrailLaw.SecondsPerDay),
        InDay/3600,InDay/60%60,InDay%60);
    auto RateRow=[&](float Y){
        const float X=Right+Inset;
        Button(EKeys::Hyphen,X,Y,38,TEXT("-"),TEXT(""));
        Button(EKeys::Equals,X+TextW-30,Y,38,TEXT("="),TEXT(""));
        const double Rate=Law.SecondsPerRealSecond[Lens.RateIndex];
        const auto Label=Rate>=3600?FString::Printf(TEXT("%.0f hour / s"),Rate/3600):
            Rate>=60?FString::Printf(TEXT("%.0f min / s"),Rate/60):FString::Printf(TEXT("%.0f sec / s"),Rate);
        UI.Text(Label,X+TextW*.5f,Y,Theme.Body,Aqua,.5f,TextW-80);
    };
    const auto& Scope=Lens.Scope;
    if(Migration->Tracks.IsValidIndex(Scope.Track)){
        const auto& Ground=Migration->Tracks[Scope.Track];
        const auto& Life=Ground.Life;
        const auto& Trail=Life.Trail;
        const int Slot=Scope.Slot(Trail);
        const auto& Initial=Scope.Opening[Scope.Hunter];
        FTrailCensus Now;
        Now.CountLiving(Trail,Scope.Hunter);
        const float X=Right+Inset;
        UI.Card(Pad,Pad,Width,430,Aqua);
        UI.Icon(EGlyph::Eye,Left+14,Pad+28,24,Aqua);
        UI.Text(FString::Printf(TEXT("TRAIL   /   RANGE %02d"),Scope.Track+1),Left+36,Pad+28,Theme.Caption,Aqua);
        UI.Text(ClockPaused?TEXT("PAUSED"):TEXT("LIVE"),Left+TextW,Pad+28,Theme.Caption,Gold,1);
        const FString Kind=Scope.Hunter?TEXT("Fox"):TEXT("Hare");
        UI.Text(Scope.Id?Kind+TEXT(" ")+WolfNumber(Scope.Id):Kind,Left,Pad+71,Theme.Head,Ivory);
        if(Slot>=0){
            const auto& A=Trail.Small[Slot];
            UI.Text(FString::Printf(TEXT("%.2f yr"),double(Life.Step-A.Born)/Pasture.StepsPerYear),Left+TextW,Pad+71,Theme.Body,Slate,1);
            UI.Text(FString::Printf(TEXT("Build %.0f%%   /   Food %.2f   /   Alarm %d"),100.*RelativeBuild(A.Trait),A.Food,int(A.Alarm)),Left,Pad+113,Theme.Body,Ivory,0,TextW);
            const double Limb=TrailLaw.Limb(A.Stride);
            UI.Text(FString::Printf(TEXT("Stride   /   speed %+.1f%%   upkeep %+.1f%%"),100.*Limb*TrailLaw.PaceSpread,
                100.*Limb*TrailLaw.CostSpread),Left,Pad+144,Theme.Small,Aqua,0,TextW);
            UI.Text(A.Contact.Active(Life.Trail.Seconds)?FString::Printf(TEXT("%s remembered    %.1f s"),A.Contact.Danger?TEXT("Danger"):TEXT("Quarry"),A.Contact.ExpiresS-Life.Trail.Seconds):
                A.FedStep<0?FString(TEXT("No feeding site remembered")):
                A.FedStep==Life.Step?FString(TEXT("Fed here this interval")):
                A.FedStep==Life.Step-1?FString(TEXT("Fed last interval")):
                FString::Printf(TEXT("Last fed %d intervals ago"),Life.Step-A.FedStep),Left,Pad+174,Theme.Small,Slate,0,TextW);
            bool Parent=false;
            int Young=0;
            for(const auto& Other:Trail.Small)if(Other.Alive()){
                Parent|=Other.Id==A.Parent;
                Young+=Other.Parent==A.Id;
            }
            UI.Line(Left,Pad+198,Left+TextW,Pad+198,Slate.CopyWithNewOpacity(.4f));
            Button(EKeys::One,Left,Pad+226,TextW,TEXT("1"),A.Parent?TEXT("Parent ")+WolfNumber(A.Parent)+(Parent?TEXT(""):TEXT("  /  away or lost")):A.BirthParent?TEXT("Birth parent ")+WolfNumber(A.BirthParent):FString(TEXT("Founder")),Parent);
            Button(EKeys::Two,Left,Pad+267,TextW,TEXT("2"),FString::Printf(TEXT("Local young  %d"),Young),Young>0);
            UI.Text(A.Mentor?TEXT("Last caregiver ")+WolfNumber(A.Mentor):FString(TEXT("No recorded caregiver")),Left,Pad+311,Theme.Small,Slate,0,TextW);
            const int Patch=TrailHabitat.Patch(A.Home);
            const double Exposure=TrailHabitat.Exposure(Patch);
            const TCHAR* Site=Exposure<0?TEXT("Sheltered edge"):Exposure>0?TEXT("Open track"):TEXT("Transition");
            UI.Line(Left,Pad+332,Left+TextW,Pad+332,Slate.CopyWithNewOpacity(.4f));
            UI.Text(FString::Printf(TEXT("%s   /   fit %+.0f%%"),Site,100.*(TrailHabitat.Fit(A,Patch)-1.)),
                Left,Pad+358,Theme.Body,Aqua,0,TextW);
            const int Origin=Migration->Tracks.IndexOfByPredicate([&](const auto& C){return C.Key==A.BirthRoute;});
            UI.Text(A.BirthId?FString::Printf(TEXT("From range %02d   /   born #%d"),Origin+1,A.BirthId):
                FString::Printf(TEXT("Home patch %d   /   seasonal browse %+.0f%%"),Patch+1,
                100.*(TrailHabitat.Yield(Patch,Trail.Season)/TrailHabitat.BrowseShare-1.)),
                Left,Pad+397,Theme.Small,Slate,0,TextW);
            const auto& Gut=A.Gut;
            const float DietY=Pad+430+Law.Gap;
            UI.Card(Pad,DietY,Width,154,Gold);
            UI.Text(TEXT("RESERVES"),Left,DietY+15,Theme.Caption,Gold);
            UI.Text(FString::Printf(TEXT("Plasticity  %.0f%%"),100.*Gut.Plastic/255.),Left+TextW,DietY+15,Theme.Small,Slate,1,TextW*.55f);
            UI.Text(FString::Printf(TEXT("Protein  %.0f%%"),100.*Gut.Protein),Left,DietY+36,Theme.Small,Ivory,0,TextW*.49f);
            UI.Text(FString::Printf(TEXT("Water  %.0f%%"),100.*Gut.Water),Left+TextW,DietY+36,Theme.Small,Ivory,1,TextW*.49f);
            UI.Text(FString::Printf(TEXT("Minerals  %.0f%%"),100.*Gut.Minerals),Left,DietY+56,Theme.Small,Ivory,0,TextW*.49f);
            UI.Text(FString::Printf(TEXT("Trace  %.0f%%"),100.*Gut.Trace),Left+TextW,DietY+56,Theme.Small,Ivory,1,TextW*.49f);
            UI.Line(Left,DietY+68,Left+TextW,DietY+68,Slate.CopyWithNewOpacity(.4f));
            auto DietRow=[&](float Offset,const TCHAR* Label,const FString& Plants,const FString& Meat,FLinearColor Tint){
                UI.Text(Label,Left,DietY+Offset,Theme.Small,Tint,0,TextW*.42f);
                UI.Text(Plants,Left+TextW*.70f,DietY+Offset,Theme.Small,Tint,1,TextW*.26f);
                UI.Text(Meat,Left+TextW,DietY+Offset,Theme.Small,Tint,1,TextW*.28f);
            };
            DietRow(81,TEXT("Diet"),TEXT("Plants"),TEXT("Meat"),Gold);
            DietRow(101,TEXT("Inherited"),FString::Printf(TEXT("%.0f%%"),100.*Gut.Plant/255.),FString::Printf(TEXT("%.0f%%"),100.*Gut.Meat/255.),Ivory);
            DietRow(121,TEXT("Acclimation"),FString::Printf(TEXT("%.0f%%"),100.*Gut.PlantPractice),FString::Printf(TEXT("%.0f%%"),100.*Gut.MeatPractice),Aqua);
            DietRow(141,TEXT("Lifetime intake"),FString::Printf(TEXT("%.2f"),Gut.Browse),FString::Printf(TEXT("%.2f"),Gut.Eaten),Ivory);
            if(Scope.Track==Follow&&!AnnualView){
                const auto Hike=Migration->Locate(*this,Follow);
                FAnimal Subject{};
                if(Ground.TrailMember(*this,Hike,Slot,Subject)&&Subject.Id==uint32(A.Id)){
                    const auto V=Camera->GetActorQuat().UnrotateVector(Subject.Position-EyeMetres);
                    if(V.X>0&&V.SizeSquared()<=FMath::Square(RangeRules.DetailM)){
                        const double Scale=.5*UI.W/(V.X*FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5)));
                        const float CX=float(.5*UI.W+Scale*V.Y),CY=float(.5*UI.H-Scale*V.Z);
                        if(CX>Pad+Width+40&&CX<Right-40&&CY>68&&CY<UI.H-140){
                            UI.Arc(CX,CY,22,20,160,Ink,6);UI.Arc(CX,CY,22,20,160,Aqua,3);
                            UI.Plate(CX-38,CY+30,76,28,10,Ink,Ink);
                            UI.Text(WolfNumber(A.Id),CX,CY+44,Theme.Body,Aqua,.5f,70);
                        }
                    }
                }
            }
        }else{
            UI.Text(Scope.Id?TEXT("No longer alive"):TEXT("No survivors"),Left,Pad+124,Theme.Body,Rose);
            UI.Text(TEXT("Use arrows or Tab to browse"),Left,Pad+165,Theme.Body,Slate);
        }
        UI.Card(Right,Pad,Width,386,Gold);
        UI.Text(TEXT("EVOLUTION   /   ")+Kind.ToUpper(),X,Pad+28,Theme.Caption,Gold);
        UI.Text(FString::Printf(TEXT("Y %.2f    /    %d alive now"),double(Life.Step)/Pasture.StepsPerYear,Now.Count),X,Pad+62,Theme.Body,Aqua,0,TextW);
        UI.Text(FString::Printf(TEXT("Y %.2f    /    %d at opening"),double(Scope.StartStep)/Pasture.StepsPerYear,Initial.Count),X,Pad+90,Theme.Small,Gold,0,TextW);
        auto Chart=[&](float Y,const TCHAR* Label,const int* Original,const int* Current,int Selected){
            constexpr int N=FTrailCensus::Bands;
            const float Pitch=TextW/N;
            int Peak=1;
            for(int I=0;I<N;++I)Peak=FMath::Max3(Peak,Original[I],Current[I]);
            UI.Text(Label,X,Y,Theme.Small,Ivory,0,TextW*.72f);
            UI.Text(FString::Printf(TEXT("peak %d"),Peak),X+TextW,Y,Theme.Small,Slate,1);
            const float Base=Y+84;
            for(int I=0;I<N;++I){
                const float At=X+I*Pitch;
                if(I==Selected)UI.Rect(At,Y+16,Pitch,68,Ivory.CopyWithNewOpacity(.16f));
                const float Height=60.f*Current[I]/Peak;
                if(Current[I])UI.Rect(At+5,Base-Height,Pitch-10,Height,Aqua);
                const float TickY=Base-60.f*Original[I]/Peak;
                if(Original[I])UI.Line(At+2,TickY,At+Pitch-2,TickY,Gold,3);
            }
            UI.Line(X,Base,X+TextW,Base,Slate);
        };
        Chart(Pad+129,TEXT("Build    /    light to heavy"),Initial.Build,Now.Build,Slot<0?-1:FTrailCensus::Band(Trail.Small[Slot].Trait));
        Chart(Pad+248,TEXT("Stride    /    short to long"),Initial.Stride,Now.Stride,Slot<0?-1:FTrailCensus::Band(Trail.Small[Slot].Stride));
        UI.Text(TEXT("Bars now   /   ticks at opening"),X,Pad+359,Theme.Small,Slate,0,TextW);
        const float Y=Pad+386+Law.Gap;
        UI.Card(Right,Y,Width,CloseClock?276:198,Aqua);
        if(CloseClock){
            UI.Text(Time,X,Y+209,Theme.Body,Gold,0,TextW);
            RateRow(Y+247);
        }
        UI.Text(FString::Printf(TEXT("RANGE TOTALS   /   Sun %+.2f"),Trail.Season),X,Y+25,Theme.Caption,Aqua,0,TextW);
        UI.Text(FString::Printf(TEXT("%d arrivals    /    %d departures"),Trail.Arrivals,Trail.Departures),X,Y+147,Theme.Small,Aqua,0,TextW);
        if(Scope.Hunter){
            const auto& F=Trail.HunterFood;
            UI.Text(FString::Printf(TEXT("Fox kills   %d   /   Scavenges   %d"),F.Kills,F.Scavenges),X,Y+56,Theme.Body,Ivory,0,TextW);
            UI.Text(FString::Printf(TEXT("Gifts   %d   /   Kit shortfalls   %d"),F.Gifts,F.Short),X,Y+87,Theme.Body,Ivory,0,TextW);
        }else{
            UI.Text(FString::Printf(TEXT("%d gifts    /    %d returns"),Trail.Gifts,Trail.Returns),X,Y+56,Theme.Body,Ivory,0,TextW);
            UI.Text(FString::Printf(TEXT("%d scavenges    /    %.2f food"),Trail.Scavenges,Trail.Scavenged),X,Y+87,Theme.Body,Ivory,0,TextW);
        }
        UI.Text(FString::Printf(TEXT("Kills    /    pack %d    others %d"),Trail.PackKills,Trail.OtherKills),X,Y+118,Theme.Small,Slate,0,TextW);
        UI.Text(FString::Printf(TEXT("Recycled   /   %.2f grass units"),Trail.Recycled),X,Y+175,Theme.Small,Aqua,0,TextW);
        UI.Dock({{TEXT("Left"),TEXT("Prev")},{TEXT("Right"),TEXT("Next")},{TEXT("Tab"),Scope.Hunter?TEXT("Hares"):TEXT("Foxes")},
            {TEXT("F"),TEXT("Interval")},{TEXT("Space"),TEXT("Year")},{TEXT("P"),ClockPaused?TEXT("Resume"):TEXT("Pause")},{TEXT("Esc"),TEXT("Wolf")}});
        return;
    }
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
            if(Animal->Contact.Active(Trail.Seconds)&&!Move.Meal)
                HuntStatus=FString::Printf(TEXT("Last contact  %.1fs"),Animal->Contact.ExpiresS-Trail.Seconds);
            else if(Move.TravelMps>0&&Trail.Seconds<Move.DepartS)HuntStatus=Move.Until>0?TEXT("Resting"):TEXT("With herd");
            else if(Move.TravelMps>0&&!Move.Pace(Trail.Seconds).IsNearlyZero())HuntStatus=TEXT("Repositioning");
            else if(Move.Fed&&Move.Meal>0&&!Move.TravelMps)HuntStatus=FString::Printf(TEXT("Ate prey #%d"),Move.Meal);
            if(Trail.Small.IsValidIndex(Move.Target)){
                const auto& Prey=Trail.Small[Move.Target];
                const bool Held=Mouth.Holding(Move,Trail);
                const bool Feeding=!Prey.Alive()&&!Move.Fed&&Move.Meal&&Moves[Move.Target].Id==Move.Meal&&Prey.Food>0;
                const bool Pursuit=Trail.Seconds<Move.Until&&Prey.Alive()&&Moves[Move.Target].Id==Prey.Id;
                FAnimal A{};
                if((Held||Feeding||Pursuit)&&Route.TrailMember(*this,Hike,Move.Target,A)){
                    const auto& Path=Moves[Move.Target];
                    Quarry=FString::Printf(TEXT("%s #%u"),Prey.Hunter?TEXT("Fox"):TEXT("Hare"),A.Id);
                    Response=Held?TEXT("Struggling"):Feeding?TEXT("Caught"):A.Activity==EActivity::Flee?TEXT("Fleeing"):
                        Path.Target>=0&&Trail.Seconds<Path.Until?TEXT("Hunting"):TEXT("No flight");
                    Lineage=Prey.Parent?FString::Printf(TEXT("Parent #%d"),Prey.Parent):Prey.BirthParent?TEXT("Birth parent ")+WolfNumber(Prey.BirthParent):FString(TEXT("Founder"));
                    Build=FString::Printf(TEXT("Adult build  %.0f%%"),100.*A.BuildScale());
                    HuntStatus=FString::Printf(TEXT("%s %s #%u"),Held?TEXT("Biting"):Feeding?TEXT("Eating"):TEXT("Chasing"),Prey.Hunter?TEXT("fox"):TEXT("hare"),A.Id);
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
            const float Y=Pad+((!Lens.Message.IsEmpty()||Lens.LastNumber)?178:114)+Extra;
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
            UI.Text(FString::Printf(TEXT("Hunger  %.1f%%"),Hunger*100.f),Left+TextW,Top+259,Theme.Small,Ivory,1,TextW*.44f);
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
    UI.Card(Right,Top,Width,100+Extra,Gold);
    const FString Stamp=CloseClock?Time:FString::Printf(TEXT("YEAR  %.1f"),double(L.Step)/Pasture.StepsPerYear);
    UI.Text(Stamp+(ClockPaused||Lens.Finding?TEXT("   /   PAUSED"):TimeRate<0?TEXT("   /   REVERSE"):TEXT("   /   LIVE")),Right+Inset,Top+25,Theme.Caption,Gold,0,TextW);
    if(CloseClock)RateRow(Top+108);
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
            UI.Card(Right,Top+114+Extra,Width,50,Aqua);
            UI.Text(Notice,Right+Inset,Top+139+Extra,Theme.Body,Ivory,0,TextW);UI.Action(Right,Top+114+Extra,Width,50,EKeys::N);
        }
        UI.Card(Right,UI.H-194,Width,56,Aqua);
        Button(EKeys::E,Right+Inset,UI.H-166,TextW,TEXT("E"),TEXT("Evolution   /   trail life"));
        if(Animal&&!AnnualView){
            UI.Plate(Right+Width-256,UI.H-122,256,32,12,Ink,Ink);
            UI.Text(TEXT("A / D   Orbit      Wheel   Zoom"),Right+Width-128,UI.H-106,Theme.Small,Ivory,.5f,240);
        }
        UI.Dock({{TEXT("Left"),TEXT("Prev")},{TEXT("Right"),TEXT("Wolf")},{TEXT("X"),TEXT("Range")},{TEXT("M"),TEXT("Migrant")},{TEXT("G"),TEXT("Find")},
            {TEXT("Tab"),Lens.Descendants?TEXT("Offspring"):TEXT("Living kin")},{TEXT("Up"),TEXT("")},{TEXT("Down"),TEXT("Select")},{TEXT("Enter"),TEXT("Follow")},
            {TEXT("B"),TEXT("Back")},{TEXT("P"),ClockPaused?TEXT("Resume"):TEXT("Pause")},{TEXT("Esc"),TEXT("Exit")}});
    }
}
