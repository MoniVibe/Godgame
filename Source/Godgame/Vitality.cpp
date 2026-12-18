#include "Vitality.h"
#include "Genesis.h"
#include "Hearth.h"
#include "Illumination.h"

namespace Biosphere
{
void FVitalBody::Evaluate(const FOrganKit& Kit)
{
    // A weak heart limits circulation even after the lungs recover.
    Stamina=FMath::Min3(Kit.Circulation(Parts[0].Capacity()),Parts[1].Capacity(),Parts[2].Capacity());
    float Support=1;
    for(int I=0;I<UE_ARRAY_COUNT(Organs);I++)if(Organs[I].Fore)
        Support-=VitalLaw.MissingCost*(1-Parts[I].Capacity());
    Walk=FMath::Clamp(Support,0.f,1.f)*FMath::Sqrt(Stamina);
}
EAwareness FTrauma::State() const
{
    if(Blood<=0)return EAwareness::Dead;
    if(Blood<=TraumaLaw.CollapseBlood||Shock>=TraumaLaw.BlackoutAt)return EAwareness::Unconscious;
    if(Stun>0)return EAwareness::Stunned;
    if(Stagger>0)return EAwareness::Staggered;
    return Shock>=TraumaLaw.DazeAt?EAwareness::Dazed:EAwareness::Clear;
}
double FTrauma::Pace() const
{
    if(Disabled()||Stagger>0)return 0;
    return (State()==EAwareness::Dazed?TraumaLaw.DazePace:1.)*
        (1.-TraumaLaw.PainDrag*Pain)*(1.-TraumaLaw.LostBloodDrag*(1.-Blood));
}
void FTrauma::Advance(double Dt)
{
    for(auto& W:Wounds)W.Age+=float(Dt);
    Recoil=FMath::Max(0.,Recoil-Dt);
    Blood=FMath::Max(0.,Blood-Bleed*Dt);
    Bleed=FMath::Max(0.,Bleed-TraumaLaw.ClotPerS*Dt);
    Pain=FMath::Max(0.,Pain-TraumaLaw.PainFadePerS*Dt);
    Shock=FMath::Max(0.,Shock-TraumaLaw.ShockFadePerS*Dt);
    Stagger=FMath::Max(0.,Stagger-Dt);
    Footing=FMath::Max(0.,Footing-Dt);
    Stun=FMath::Max(0.,Stun-Dt);
}
void FTrauma::Startle(FVector2D Direction,double Strength)
{
    if(State()>=EAwareness::Unconscious)return;
    Recoil=Fluid.FlinchS;
    Kick=Direction.GetSafeNormal()*FMath::Clamp(Strength,.08,1.);
}
double FTrauma::Receive(FVitalBody& Body,int Part,EImpact Type,double Force,double Hide,double Bone,FVector2D Direction,double Site,double Side)
{
    const auto& Law=TraumaRules[int(Type)];
    auto& Limb=Body.Parts[Part];
    const double Severity=FMath::Clamp((Force-Hide*Law.HideFactor)/(1.+Bone*Law.BoneFactor),0.,1.);
    if(Force>0)Startle(Direction,Severity);
    if(!Severity||Limb.Missing)return 0;
    if(Wounds.Num()==Fluid.MaxWounds)Wounds.RemoveAt(0,1,EAllowShrinking::No);
    Wounds.Add({Direction.GetSafeNormal(),float(Site),float(Side),float(Severity),float(.055+.16*Severity),0,Part,Type});
    Limb.Scar|=Severity>=TraumaLaw.StaggerAt;
    Limb.Injury=FMath::Min(1.f,Limb.Injury+float(Severity));
    Body.Marked=true;
    Body.Evaluate();
    Pain=FMath::Min(1.,Pain+Severity*Law.Pain);
    Bleed+=Severity*Law.BleedPerS;
    Shock+=Severity*Law.Shock;
    if(Shock>=TraumaLaw.StunAt)Stun=FMath::Max(Stun,Law.StunS);
    if(Disabled())Stagger=0;
    else if(Severity>=TraumaLaw.StaggerAt&&Footing<=0){
        Stagger=TraumaLaw.StaggerS+Severity*TraumaLaw.StaggerPerSeverityS;
        Footing=Stagger+TraumaLaw.FootingS;
    }
    return Severity;
}
const TCHAR* FVitalBody::Condition(int Index) const
{
    const auto& Part=Parts[Index];
    if(Part.Missing)return TEXT("Missing");
    if(Part.Injury>0)return TEXT("Wounded");
    if(Part.Sickness>0)return Organs[Index].Illness;
    return Part.Scar?TEXT("Scarred"):TEXT("Healthy");
}
FVitalBody FPatient::At(double Day,double YearDays) const
{
    FVitalBody Body;
    if(Events.IsEmpty()||Day<Events[0].Day)return Body;
    if(Day>=DeathDay||Day>=Events[0].Day+VitalLaw.AdultYears*YearDays){
        Body.Expired=true;
        return Body;
    }
    Body.Marked=true;
    for(const auto& Event:Events){
        if(Event.Day>Day)break;
        ++Body.Records;
        const double Age=Day-Event.Day;
        auto& Part=Body.Parts[Event.Organ];
        switch(Event.Kind){
        case ECase::Fever:
            Part.Sickness=Organs[Event.Organ].Severity*float(FMath::Max(0.,1.-Age/Organs[Event.Organ].Days));
            break;
        case ECase::Wound:
            Part.Scar=true;
            Part.Injury=VitalLaw.Injury*float(FMath::Max(0.,1.-Age/Organs[Event.Organ].RecoveryDays));
            break;
        case ECase::Loss:
            Part.Missing=true;
            Part.Injury=0;
            break;
        case ECase::Grace:
            Body.Blessed=true;
            for(auto& Site:Body.Parts)Site.Injury=Site.Sickness=0;
            break;
        }
    }
    Body.Evaluate();
    return Body;
}
bool FPatient::Record(FBodyEvent Event,double YearDays)
{
    if(Event.Organ<0||Event.Organ>=UE_ARRAY_COUNT(Organs)||YearDays<=0)return false;
    const auto Body=At(Event.Day,YearDays);
    if(Body.Expired||Body.Records>=VitalLaw.MaxCases)return false;
    const auto& Site=Body.Parts[Event.Organ];
    if(Event.Kind==ECase::Fever&&!Organs[Event.Organ].Illness)return false;
    if(Event.Kind==ECase::Loss&&(!Organs[Event.Organ].Fore||Site.Missing))return false;
    if(Event.Kind==ECase::Wound&&Site.Missing)return false;
    // Editing the past branches only this animal's history.
    Events.SetNum(Body.Records,EAllowShrinking::No);
    Events.Add(Event);
    return true;
}
FVitalBody FCrossing::Health(int Slot,double Day,double YearDays) const
{
    for(const auto& Patient:Patients)if(Patient.Slot==Slot)return Patient.At(Day,YearDays);
    return {};
}
}

void AGenesis::Examine(FKey Key)
{
    using namespace Biosphere;
    if(!Migration||!Migration->Tracks.IsValidIndex(Follow))return;
    auto& Route=Migration->Tracks[Follow];
    if(Key==EKeys::Enter||Key==EKeys::Escape){
        if(PatientSlot>=0||Key==EKeys::Escape){PatientSlot=FamilyRoot=-1;ReturnPhase=-1;return;}
        if(AnnualView)Light=Poses[ActiveWorld].LocalSun;
        Descending=AnnualView=PackView=false;
        PatientSlot=Route.Patients.IsEmpty()?0:Route.Patients.Last().Slot;
        if(!Route.Present(PatientSlot))PatientSlot=Route.Life.Elk.IndexOfByPredicate([](const auto& A){return A.Alive();});
        if(PatientSlot<0)return;
        PartIndex=3;
        Altitude=Requested=Biosphere::RangeRules.ViewHeightM;
        Atlas=EAtlas::Routes;
        return;
    }
    if(PatientSlot<0)return;
    if(Key==EKeys::N&&Route.Patients.IsEmpty()){
        Route.FamilySeed=Route.FamilySeed%100+1;
        return;
    }
    if(Key==EKeys::K){
        if(FamilyRoot>=0)PatientSlot=FamilyRoot;
        const auto* Founder=Route.Patients.FindByPredicate([&](const FPatient& A){return A.Slot==PatientSlot;});
        if(!Founder||Founder->Events.IsEmpty())return;
        FamilyRoot=PatientSlot;ReturnStart=SystemDays;ReturnPhase=0;ClockPaused=true;
        return;
    }
    if(FamilyRoot>=0&&Key==EKeys::Tab){
        const int First=Route.Survivor(FamilyRoot,SystemDays,Poses[ActiveWorld].YearDays);
        int Next=First>=0?First:FamilyRoot;
        bool Pick=PatientSlot==FamilyRoot;
        for(const auto& K:Route.Kin)if(K.Parent==FamilyRoot&&K.Alive(SystemDays,Poses[ActiveWorld].YearDays)){
            if(Pick){Next=K.Slot;break;}
            Pick=PatientSlot==K.Slot;
        }
        PatientSlot=Next;return;
    }
    const int Parts=UE_ARRAY_COUNT(Organs);
    if(Key==EKeys::Up||Key==EKeys::Down){
        PartIndex=(PartIndex+Parts+(Key==EKeys::Up?-1:1))%Parts;
        return;
    }
    if(Key==EKeys::Left||Key==EKeys::Right){
        FamilyRoot=-1;
        for(int I=0;I<Route.Members;I++){
            PatientSlot=(PatientSlot+Route.Members+(Key==EKeys::Left?-1:1))%Route.Members;
            if(Route.Present(PatientSlot))break;
        }
        return;
    }
    if(Key==EKeys::RightBracket||Key==EKeys::LeftBracket){
        if(FamilyRoot>=0)PatientSlot=FamilyRoot;
        SetDay(SystemDays+(Key==EKeys::RightBracket?1:-1)*(FamilyRoot>=0?Poses[ActiveWorld].YearDays:VitalLaw.ReviewDays),true);
        if(FamilyRoot>=0){
            const int Heir=Route.Survivor(FamilyRoot,SystemDays,Poses[ActiveWorld].YearDays);
            if(Heir>=0)PatientSlot=Heir;
        }
        ClockPaused=true;
        return;
    }
    ECase Kind;
    if(Key==EKeys::W)Kind=ECase::Wound;
    else if(Key==EKeys::D)Kind=ECase::Fever;
    else if(Key==EKeys::A)Kind=ECase::Loss;
    else if(Key==EKeys::B)Kind=ECase::Grace;
    else return;
    const FBodyEvent Event{SystemDays,Kind==ECase::Fever&&!Organs[PartIndex].Illness?1:PartIndex,Kind};
    const double Year=Poses[ActiveWorld].YearDays;
    for(auto& Patient:Route.Patients)if(Patient.Slot==PatientSlot){
        if(Patient.Record(Event,Year))Route.Recruit(Year);
        return;
    }
    if(Route.Patients.Num()>=VitalLaw.MaxMarked)return;
    FPatient Patient;
    Patient.Slot=PatientSlot;
    Patient.Thrift=Route.Thrift(PatientSlot,Migration->Locate(*this,Follow).Census,SystemDays,Year);
    if(Patient.Record(Event,Year)){
        Route.Patients.Add(MoveTemp(Patient));
        Route.Recruit(Year);
    }
}

void AGenesis::DrawBodyBook(AHearthHUD& Hud,int W,int H)
{
    using namespace Biosphere;
    using namespace Illumination;
    FSheet UI(Hud,*this,W,H);
    const auto& Route=Migration->Tracks[Follow];
    const auto Body=Route.Health(PatientSlot,SystemDays,Poses[ActiveWorld].YearDays);
    const float X=Theme.Margin,Y=Theme.Margin;
    if(FamilyRoot>=0){
        const auto& R=FamilyRules;
        const double Year=Poses[ActiveWorld].YearDays;
        const auto Parent=Route.Health(FamilyRoot,SystemDays,Year);
        const auto* Mark=Route.Patients.FindByPredicate([&](const FPatient& A){return A.Slot==FamilyRoot;});
        if(!Mark||Mark->Events.IsEmpty())return;
        const double Since=(SystemDays-Mark->Events[0].Day)/Year;
        const auto* Focus=Route.Child(PatientSlot,SystemDays,Year);
        int BirthCount=0,Alive=0;
        for(const auto& K:Route.Kin)if(K.Parent==FamilyRoot&&K.Born<=SystemDays){
            ++BirthCount;
            Alive+=K.Alive(SystemDays,Year);
        }
        const bool High=Altitude>RangeRules.WatchRadiusM;
        if(Altitude<RangeRules.DetailM){
            const auto Passage=Migration->Locate(*this,Follow);
            TArray<FVector2D,TInlineAllocator<16>> Placed;
            auto Tag=[&](int Slot){
                const auto Elk=Route.Member(*this,Passage,Slot);
                if(FVector::Distance(Elk.Position,EyeMetres)>RangeRules.DetailM)return;
                const auto Tip=Elk.Position+Elk.Position.GetSafeNormal()*Elk.Scale*2.76;
                const FVector Pixel=Hud.Project((Tip-EyeMetres)*DrawScale);
                const float CX=Pixel.X/UI.U,CY=Pixel.Y/UI.U-12;
                if(Pixel.Z<=0||CX<36||CX>UI.W-36||CY<24||CY>UI.H-110||
                   (CX<X+370&&CY<Y+472))return;
                for(auto P:Placed)if(FMath::Abs(P.X-CX)<65&&FMath::Abs(P.Y-CY)<40)return;
                Placed.Add(FVector2D(CX,CY));
                const auto Tint=Slot==PatientSlot?Gold:Aqua;
                const FLinearColor TagBackground(.007f,.025f,.05f,.92f);
                UI.Plate(CX-27,CY-14,54,28,12,TagBackground,TagBackground);
                UI.Text(FString::Printf(TEXT("%03d"),Slot+1),CX,CY,17,Tint,.5f,46);
                UI.Rect(CX-1,CY+14,2,10,Tint);
            };
            if(!Body.Expired)Tag(PatientSlot);
            if(PatientSlot!=FamilyRoot&&Parent.Marked)Tag(FamilyRoot);
            for(const auto& K:Route.Kin)if(K.Parent==FamilyRoot&&K.Slot!=PatientSlot&&K.Alive(SystemDays,Year))Tag(K.Slot);
        }
        struct FEntry {double When;FString Text;bool Loss;};
        TArray<FEntry,TInlineAllocator<32>> Story;
        const bool Dead=SystemDays>=Mark->DeathDay;
        if(!High){
            for(const auto& Event:Mark->Events)if(Event.Day<=SystemDays){
                const auto& Part=Organs[Event.Organ];
                const TCHAR* What=Event.Kind==ECase::Wound?TEXT("wounded"):Event.Kind==ECase::Loss?TEXT("lost"):
                    Event.Kind==ECase::Fever?TEXT("ill"):TEXT("blessed");
                Story.Add({Event.Day,FString::Printf(TEXT("%s %s"),Part.Name,What),false});
            }
            for(const auto& K:Route.Kin)if(K.Parent==FamilyRoot&&K.Born<=SystemDays){
                Story.Add({K.Born,FString::Printf(TEXT("Calf %03d was born"),K.Slot+1),false});
                if(K.Lost>0&&K.Lost<=SystemDays)
                    Story.Add({K.Lost,FString::Printf(TEXT("%s took calf %03d"),K.Cause==ELoss::None?TEXT("Death"):K.Cause==ELoss::Drought?TEXT("Drought"):TEXT("Predators"),K.Slot+1),true});
            }
            if(Dead)Story.Add({Mark->DeathDay,FString::Printf(TEXT("%s took elk %03d"),Mark->Cause==ELoss::None?TEXT("Death"):Mark->Cause==ELoss::Drought?TEXT("Drought"):TEXT("Predators"),FamilyRoot+1),true});
            Story.StableSort([](const FEntry& A,const FEntry& B){return A.When<B.When;});
            while(Story.Num()>3){
                int Drop=Story.IndexOfByPredicate([](const FEntry& E){return !E.Loss;});
                Story.RemoveAt(FMath::Max(0,Drop));
            }
        }
        const int Rows=FMath::Min(BirthCount,5);
        const int Height=High?157:230+Rows*32+Story.Num()*34;
        UI.Card(X,Y,334,Height,Gold);
        auto Row=[&](float Line,const FString& Name,const FString& Value,FLinearColor Color){
            UI.Text(Name,X+20,Y+Line,18,Ivory,0,155);
            UI.Text(Value,X+314,Y+Line,18,Color,1,133);
        };
        UI.Text(FString::Printf(TEXT("HOMECOMING    /    SEED %02d"),Route.FamilySeed),X+20,Y+24,Theme.Caption,Gold);
        UI.Text(FString::Printf(TEXT("%s  %03d"),Grazers[Route.Kind].Name,PatientSlot+1),X+20,Y+59,Theme.Head,Ivory,0,288);
        UI.Text(Since<0?TEXT("Before the first sighting"):Since<.01?TEXT("First sighting"):FString::Printf(TEXT("%.1f years since marking"),Since),X+20,Y+91,18,Aqua,0,284);
        const FString Count=BirthCount?FString::Printf(TEXT("%d of %d living"),Alive,BirthCount):TEXT("None yet");
        if(High){
            Row(128,TEXT("Offspring"),Count,Gold);
        }else{
            const int Site=Mark->Events[0].Organ;
            if(Focus&&PatientSlot!=FamilyRoot)
                Row(131,FString::Printf(TEXT("Parent  %03d"),FamilyRoot+1),Dead?TEXT("Died"):TEXT("Living"),Dead?Gold:Aqua);
            else Row(131,Organs[Site].Name,Dead?TEXT("Died"):Parent.Expired?TEXT("Record closed"):Parent.Condition(Site),Gold);
            if(!Body.Expired)Row(161,TEXT("Mobility"),FString::Printf(TEXT("%.0f%%"),Body.Walk*100),Ivory);
            UI.Rect(X+20,Y+180,294,1,FLinearColor(.35f,.45f,.51f,.5f));
            int LineY=205;
            for(const auto& E:Story){
                const double Age=(E.When-Mark->Events[0].Day)/Year;
                UI.Text(FString::Printf(TEXT("Y %.1f"),Age),X+20,Y+LineY,17,Slate,0,54);
                UI.Text(E.Text,X+78,Y+LineY,17,E.Loss?Gold:Ivory,0,237);
                LineY+=34;
            }
            Row(LineY,FString::Printf(TEXT("Elk %03d's young"),FamilyRoot+1),Count,Gold);
            int Index=0;
            for(const auto& K:Route.Kin){
                if(K.Parent!=FamilyRoot||K.Born>SystemDays||++Index<=BirthCount-Rows)continue;
                const bool Living=K.Alive(SystemDays,Year);
                const float Line=LineY+32*(Index-BirthCount+Rows);
                if(K.Slot==PatientSlot&&Living)UI.Rect(X+11,Y+Line-16,312,32,FLinearColor(.1f,.64f,.57f,.24f));
                Row(Line,FString::Printf(TEXT("Elk  %03d"),K.Slot+1),Living?
                    FString::Printf(TEXT("%.1f years"),(SystemDays-K.Born)/Year):FString(TEXT("Lost")),Living?Aqua:Slate);
            }
        }
        if(ReturnPhase<0)UI.Dock({{TEXT("Tab"),TEXT("Follow kin")},{TEXT("[ ]"),TEXT("Year")},{TEXT("K"),TEXT("Fly again")},{TEXT("Enter"),TEXT("Close")}});
        else{
            const TCHAR* Title=ReturnPhase<R.Leave?TEXT("The injured traveller"):ReturnPhase<R.Orbit?TEXT("Leaving the herd"):
                ReturnPhase<R.Return?TEXT("Years passing"):ReturnPhase<R.Arrive?TEXT("Finding the herd"):Dead?(Alive?TEXT("Following a survivor"):TEXT("The family is gone")):TEXT("The next generation");
            const float Mid=UI.W*.5f,Base=UI.H-62;
            UI.Card(Mid-162,Base-29,324,61,Gold);
            UI.Text(Title,Mid,Base-4,21,Ivory,.5f,302);
            UI.Bar(Mid-132,Base+15,264,ReturnPhase,Gold);
        }
        return;
    }
    UI.Card(X,Y,343,446,Gold);
    UI.Text(TEXT("FIELD NOTES    /    ANATOMY"),X+20,Y+23,Theme.Caption,Gold);
    UI.Text(FString::Printf(TEXT("%s   %03d    /    %02d"),Grazers[Route.Kind].Name,PatientSlot+1,Route.FamilySeed),X+20,Y+53,Theme.Head,Ivory,0,305);
    const bool Full=Body.Records>=VitalLaw.MaxCases||(!Body.Marked&&Route.Patients.Num()>=VitalLaw.MaxMarked);
    const TCHAR* Status=Body.Expired?TEXT("Successor   /   record closed"):Full?TEXT("Record limit reached"):
        Body.Blessed?TEXT("Blessed"):Body.Marked?TEXT("Marked"):TEXT("Unmarked");
    UI.Text(FString::Printf(TEXT("%s    /    Day %.1f"),Status,SystemDays),X+20,Y+85,Theme.Small,Aqua,0,304);
    for(int I=0;I<UE_ARRAY_COUNT(Organs);I++){
        const float Row=Y+122+I*32;
        const auto Tone=I==PartIndex?Gold:Ivory;
        if(I==PartIndex)UI.Rect(X+9,Row-15,325,30,FLinearColor(.8f,.45f,.12f,.19f));
        UI.Text(Organs[I].Name,X+20,Row,18,Tone,0,132);
        UI.Text(Body.Condition(I),X+162,Row,17,Tone,0,100);
        const float Function=Body.Parts[I].Capacity();
        UI.Text(FString::Printf(TEXT("%.0f%%"),Function*100),X+322,Row,17,Tone,1,54);
    }
    UI.Text(TEXT("Stamina"),X+20,Y+354,18,Aqua);
    UI.Bar(X+114,Y+350,206,Body.Stamina,Aqua);
    UI.Text(TEXT("Mobility"),X+20,Y+385,18,Gold);
    UI.Bar(X+114,Y+381,206,Body.Walk,Gold);
    UI.Text(Route.Patients.IsEmpty()?TEXT("N   Change family seed before marking"):Body.Parts[2].Sickness>0?TEXT("Ash bloat   /   reduced digestion"):
        Body.Parts[1].Sickness>0?TEXT("Mist fever   /   reduced breathing"):
        TEXT("Blessing heals wounds, scars remain"),X+20,Y+421,Theme.Small,Slate,0,305);
    UI.Dock({{TEXT("Left/right"),TEXT("Elk")},{TEXT("Up/down"),TEXT("Organ")},{TEXT("W"),TEXT("Wound")},
        {TEXT("D"),TEXT("Illness")},{TEXT("A"),TEXT("Lose limb")},{TEXT("B"),TEXT("Bless")},
        {TEXT("[ ]"),TEXT("3 days")},{TEXT("K"),Body.Marked?TEXT("Homecoming"):TEXT("Mark first")},{TEXT("Enter"),TEXT("Close")}});
}
