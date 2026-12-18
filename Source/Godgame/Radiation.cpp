#include "Genesis.h"
#include "Winter.h"
#include "GameFramework/PlayerController.h"

namespace Botany
{
bool FNiche::Set(const AGenesis& P,int World)
{
    const auto& Climate=P.States[World];
    Water=Climate.Humidity;
    if(Water<Evolution.MinimumMoisture||Climate.Steam>=1||Climate.Molten>=1)return false;
    SetClimate(Water,Climate.MeanC);
    return true;
}
void FNiche::SetClimate(float Moisture,float MeanC)
{
    Water=Moisture;
    HeatC=MeanC;
    Warm=FMath::Clamp((HeatC-Evolution.ComfortC)/(Evolution.HotC-Evolution.ComfortC),0.f,1.f);
    Cold=FMath::Clamp((Evolution.ComfortC-HeatC)/(Evolution.ComfortC-Evolution.ColdC),0.f,1.f);
    // Two renewing regional food stocks, normalized to a full breeding herd.
    Plant=Capacity=Water*(1.f-Evolution.WinterLoss*Cold);
    Prey=Game=Evolution.PreyBase+Evolution.DryGame*Warm+Evolution.WinterGame*Cold;
    Adapt();
}

void FNiche::Cycle(float Meat,float Density)
{
    Plant+=Evolution.PlantGain*(Capacity-Plant)-Evolution.Browse*Density*(1.f-Meat)*Plant;
    Prey+=Evolution.PreyGain*(Game-Prey)-Evolution.Hunt*Density*Meat*Prey;
    Adapt();
}

void FNiche::Adapt()
{
    Packs=Predators*FMath::Min(1.f,Evolution.PackBase+Evolution.PackFood*(Plant+Prey));
    // Carrying a large rack costs energy in open country and deep snow.
    Optimum={Evolution.Stance+Evolution.Reach*Warm-Evolution.Crouch*Cold,Cold,
        Packs*(1.f-Warm-Cold),Prey/(Plant+Prey),Warm};
}

float FNiche::Protection(const FAnatomy& Form) const
{
    const float Guard=Form.Crown*(1.f-Warm-Cold)+Warm*Form.Leg+Cold*Form.Jaw;
    const float Shield=Lineage?FMath::Max(Guard,Form.Crown*Lineage->Armour):Guard;
    return Evolution.Deflect*(Shield*Evolution.GuardShare+Form.Leg*(1.f-Evolution.GuardShare));
}

float FNiche::Fitness(const FAnatomy& Form) const
{
    const auto& R=Evolution;
    const float Thermal=Biosphere::ThermalCost(Form.Coat,Cold,Warm);
    const float Carry=R.RackFood*(1.f-FMath::Max(Plant,Prey))*Form.Crown+
        R.RackWeight*FMath::Square(Form.Crown)*(1.f+Form.Leg);
    // A rack only earns extra breeding weight through its marginal defence.
    auto Bare=Form;
    Bare.Crown=0;
    const float Contest=R.ContestReturn*Packs*(Protection(Form)-Protection(Bare));
    return Contest-Carry-Thermal-R.Selection*(FMath::Square(Form.Leg-Optimum.Leg)
        +FMath::Square(Form.Jaw-Optimum.Jaw)+FMath::Square(Form.Fin-Optimum.Fin));
}

void FPopulation::SelectLeader()
{
    Meat=Defense=0;
    Leader=INDEX_NONE;
    float Best=-FLT_MAX;
    for(int I=0;I<Stock.Ledger.Num();I++){
        const auto& Form=Stock.Ledger[I].Body;
        Meat+=Form.Jaw/Stock.Ledger.Num();
        const float Score=Range.Fitness(Form)+Range.Packs*Range.Protection(Form);
        if(Score>Best){Best=Score;Leader=I;Defense=Range.Protection(Form);}
    }
    // Coordinated evasion, counterattack or guarding stops a share of strikes
    // that would get past another animal's individual defences.
    Range.GroupCover=Defense*Evolution.LeaderCover;
}

int FPopulation::Breed(TConstArrayView<float> Success,TArray<FIntPoint>* Parents,int PairBirths)
{
    auto& H=Stock.Now.Herd;
    if(Parents)Parents->Reset();
    if(!H.Count)return 0;
    const auto Old=H;
    H.Food=FMath::Min(1.f,FMath::Lerp(Range.Plant,Range.Prey,Meat)+Meal);
    H.Reserve=FMath::Min(1.f,Evolution.Refuges+Evolution.Intake*H.Food);
    H.Generation++;
    H.First=Old.End();H.Count=0;H.Mean=0;H.Focus=-1;
    Stock.Recruit(H,Old,1.f-Range.Water,true,&Range,Success,PairBirths);
    if(Parents)for(int I=H.First;I<H.End();I++)
        Parents->Add({Stock.Ledger[I].ParentA-Old.First,Stock.Ledger[I].ParentB-Old.First});
    Births+=H.Count;
    // Parent indices belong to the outgoing cohort. Retain descent, not stale IDs.
    Stock.Ledger.RemoveAt(0,Old.Count,EAllowShrinking::No);
    for(auto& Elk:Stock.Ledger)Elk.ParentA=Elk.ParentB=-1;
    H.First=0;
    if(H.Focus>=0)H.Focus-=Old.Count;
    SelectLeader();
    return H.Predated-Old.Predated;
}

float FPopulation::PressureOn(const FPopulation& Other) const
{
    if(Leader<0||Other.Leader<0)return 0;
    const float Drive=FMath::SmoothStep(Evolution.MeatMin,Evolution.MeatMax,Meat);
    const auto& Body=Stock.Ledger[Leader].Body;
    const float Pursuit=FMath::Lerp(Body.Jaw,Body.Leg,Rivals.PackCoordination);
    // A hunt needs both a sufficiently carnivorous population and enough
    // hunters to risk tackling the rival. No species has exclusive prey status.
    const float Force=Range.Lineage->Mass*Stock.Now.Herd.Count;
    const float Target=Other.Range.Lineage->Mass*Other.Stock.Now.Herd.Count;
    // Risk is rolled once per target. Divide a finite hunting effort across
    // those targets so adding prey cannot multiply a fixed pack's attacks.
    const float Numbers=Force/Target;
    return FMath::Min(Rivals.AttackCap,Drive*Numbers*(Pursuit+Range.Lineage->Pursuit));
}

void FPopulation::Respond(const FPopulation& Other,float Threat,bool Contact)
{
    auto& N=Range;
    const auto& Line=*N.Lineage;
    N.Packs=Threat;
    const float Alert=FMath::Min(1.f,Threat*Rivals.ThreatScale);
    const float RivalSpeed=Other.Leader<0?0.f:Other.Stock.Ledger[Other.Leader].Body.Leg;
    const float Chase=Contact&&Other.Leader>=0?Meat*RivalSpeed:0.f;
    N.Optimum.Leg=FMath::Lerp(N.Optimum.Leg,1.f,FMath::Min(1.f,Rivals.Evasion*Alert+Line.Pursuit*Chase));
    const float Edible=Contact?Other.Stock.Now.Herd.Count*Other.Range.Lineage->Mass/Other.Stock.Corridor.Members:0.f;
    const float Animal=N.Prey+Rivals.Contest*Edible*Meat*(1.f-Other.Defense);
    N.Optimum.Jaw=FMath::Lerp(Animal/(N.Plant+Animal),1.f,Line.MeatBias);
}

void FColony::SetContact(bool Enabled)
{
    if(Contact==Enabled)return;
    Contact=Enabled;
    // Keep the census on the same clock as every other world. Any kills
    // before a border closes still belong to the current interval.
    Recent={};
}

void FColony::Evolve()
{
    const float Grazers=float(Stock.Now.Herd.Count)/Stock.Corridor.Members;
    if(!Range.Lineage){
        Range.Cycle(Meat,Grazers);
        Breed();
        return;
    }
    const float Hunters=float(Pack.Stock.Now.Herd.Count)/Pack.Stock.Corridor.Members;
    const float Loads=Hunters+Grazers;
    const float Diet=Loads>0?(Meat*Grazers+Pack.Meat*Hunters)/Loads:0.f;
    Range.Cycle(Diet,Loads*Rivals.DensityScale);
    Pack.Range.Plant=Range.Plant;
    Pack.Range.Prey=Range.Prey;
    Pack.Range.Adapt();
    // Lock both directions against the same adult cohorts before recruitment.
    // Simultaneous encounters can cost both sides breeders. Food arrives next turn.
    const float Attack=Contact?PressureOn(Pack):0.f;
    const float Counter=Contact?Pack.PressureOn(*this):0.f;
    Respond(Pack,Counter,Contact);
    Pack.Respond(*this,Attack,Contact);
    const int Lost=Breed(),Fallen=Pack.Breed();
    Meal=Fallen*Pack.Range.Lineage->Mass*Rivals.MealYield/Stock.Corridor.Members;
    Pack.Meal=Lost*Range.Lineage->Mass*Rivals.MealYield/Pack.Stock.Corridor.Members;
    Counting.Elk+=Fallen;
    Counting.Wolves+=Lost;
    if(++SampleSteps==Rivals.WindowSteps){
        Recent=Counting;
        History.Add(Recent);
        if(!FirstReversal&&Recent.Lead()>0&&History.ContainsByPredicate([](const FHunts& H){return H.Lead()<0;}))
            FirstReversal=History.Num()*Rivals.WindowSteps;
        SampleSteps=0;
        Counting={};
    }
}

void FForest::FoundPack(uint32 RouteKey)
{
    Corridor.Members=Biosphere::RangeRules.PackCount*Biosphere::RangeRules.PackSize;
    Corridor.Key=RouteKey^0xA324BC75u;
    FoundHerd();
    FRandomStream Genes(Corridor.Key^0x18AC2169u);
    for(auto& Wolf:Ledger){
        Wolf.Body=Rivals.Hunters.Start;
        Wolf.Family=true;
        for(auto Gene:{&FAnatomy::Leg,&FAnatomy::Coat,&FAnatomy::Crown,&FAnatomy::Jaw,&FAnatomy::Fin})
            Wolf.Body.*Gene=FMath::Clamp(Wolf.Body.*Gene+float(Genes.FRandRange(-Rivals.BirthSpread,Rivals.BirthSpread)),0.f,1.f);
    }
}

bool FRadiation::Plant(const AGenesis& P,const FForest& G,bool WithWolves)
{
    const auto& H=G.Now.Herd;
    if(H.Count<2||H.Focus<0||!P.States.IsValidIndex(P.ActiveWorld))return false;
    Source=P.ActiveWorld;SourceGen=H.Generation;Founder=H.Founder;
    Ancestor=G.Ledger[H.Focus];
    Paired=WithWolves;
    // Migration tracks two packs as moving groups. Materialise this finite
    // breeding pool once, then transplant the exact same wolves to each site.
    FForest Donor;
    if(Paired){
        Donor.FoundPack(G.Corridor.Key);
        WolfAncestor=Donor.Ledger[Donor.Now.Herd.Focus];
    }
    for(int Offset=0;Offset<P.States.Num();Offset++){
        const int I=(Source+Offset)%P.States.Num();
        FNiche Site;
        if(!Site.Set(P,I))continue;
        auto& C=Branches.AddDefaulted_GetRef();
        C.World=I;C.Range=Site;
        auto& F=C.Stock;
        F.Corridor.Key=G.Corridor.Key;
        F.Corridor.Members=G.Corridor.Members;
        F.Now.Herd=H;
        F.Now.Herd.First=F.Now.Herd.Predated=0;
        F.Now.Herd.Focus-=H.First;
        F.Ledger.Reserve(2*F.Corridor.Members);
        for(int J=H.First;J<H.End();J++){
            auto Elk=G.Ledger[J];
            Elk.ParentA=Elk.ParentB=-1;
            F.Ledger.Add(Elk);
        }
        if(Paired){
            C.Range.Lineage=&Rivals.Grazers;
            C.Pack.Stock=Donor;
            C.Pack.Range=Site;
            C.Pack.Range.Lineage=&Rivals.Hunters;
            C.Pack.SelectLeader();
            C.History.Reserve(Evolution.Generations/Rivals.WindowSteps);
        }
        C.SelectLeader();
    }
    return !Branches.IsEmpty();
}

void FRadiation::Advance(int Steps)
{
    const int Count=FMath::Min(Steps,Evolution.Generations-Elapsed);
    for(int I=0;I<Count;I++){
        for(auto& C:Branches)C.Evolve();
        Elapsed++;
        if(PauseOnLead&&Elapsed%Rivals.WindowSteps==0&&Branches[Selected].Recent.Lead()>0){
            PauseOnLead=false;
            Paused=true;
            Time=0;
            break;
        }
    }
    if(Elapsed>=Evolution.Generations){Paused=true;PauseOnLead=false;}
}
}

bool AGenesis::BeginRadiation(bool WithWolves)
{
    auto Trial=MakeShared<Botany::FRadiation>();
    if(!Forest||!Trial->Plant(*this,*Forest,WithWolves))return false;
    Radiation=Trial;
    SelectColony(0);
    return true;
}

void AGenesis::SelectColony(int Index)
{
    using namespace Botany;
    const int Count=Radiation->Branches.Num();
    Radiation->Selected=(Index+Count)%Count;
    ReleaseSatellites();
    ApplyWorld(Radiation->Branches[Radiation->Selected].World);
    Home();
    const auto& Colony=Radiation->Branches[Radiation->Selected];
    Radiation->Portrait=Colony.Leader<0?Radiation->Ancestor:Colony.Stock.Ledger[Colony.Leader];
    Radiation->DisplayLead=Colony.Recent.Lead();
    if(Radiation->Paired)Radiation->WolfPortrait=Colony.Pack.Leader<0?Radiation->WolfAncestor:Colony.Pack.Stock.Ledger[Colony.Pack.Leader];
    // Frame the expected silhouette once per habitat. A fixed scale makes
    // the before/after comparison meaningful within the same landscape.
    const double Rack=1.-Colony.Range.Warm-Colony.Range.Cold;
    double Back=Radiation->Paired?Rivals.BackM:Evolution.CameraBackM+Rack*Evolution.CrownRoomM;
    if(Radiation->Paired){
        int Width=0,Height=0;
        if(auto* Controller=GetWorld()->GetFirstPlayerController())Controller->GetViewportSize(Width,Height);
        if(Height>0)Back*=FMath::Max(1.,double(Width)*Illumination::Theme.DesignHeight/(Height*Illumination::Theme.DesignWidth));
    }
    const double Aim=Radiation->Paired?Rivals.AimM:Evolution.AimM+Rack*Evolution.CrownAimM-Colony.Range.Cold*Evolution.LowAimM;
    const FVector Ahead=FVector::VectorPlaneProject(FVector::UpVector,HomeAxis).GetSafeNormal();
    Axis=(HomeAxis-Ahead*Back/Radius()).GetSafeNormal();
    const double Rise=Sample(HomeAxis).Height-Sample(Axis).SurfaceHeight();
    Altitude=Requested=FMath::Max(FloorMetres,Evolution.EyeM+Rise);
    Heading=0;
    PitchOffset=FMath::RadiansToDegrees(FMath::Atan2(Back,Altitude-Rise-Aim))-BasePitch();
    Light=(HomeAxis*.8-Ahead+(HomeAxis^Ahead)*.4).GetSafeNormal();
    Refresh();
}

void AGenesis::RadiationAction(FKey Key)
{
    auto& R=*Radiation;
    if(Key==EKeys::E||Key==EKeys::Escape){
        const int Return=R.Source;
        Radiation.Reset();
        ReleaseSatellites();ApplyWorld(Return);Home();
        if(OpenGarden()&&OpenLakes())LakeAction(EKeys::B);
        Refresh();return;
    }
    if(Key==EKeys::Left||Key==EKeys::Right)SelectColony(R.Selected+(Key==EKeys::Right?1:-1));
    if(Key==EKeys::SpaceBar)R.Original=!R.Original;
    if(Key==EKeys::P&&R.Elapsed<Botany::Evolution.Generations)R.Paused=!R.Paused;
    if(Key==EKeys::R&&R.Paired&&R.Elapsed<Botany::Evolution.Generations){
        R.PauseOnLead=!R.PauseOnLead;
        if(R.PauseOnLead)R.Paused=false;
    }
    if(Key==EKeys::K&&R.Elapsed<Botany::Evolution.Generations){
        auto& C=R.Branches[R.Selected];
        if(R.Paired){C.SetContact(!C.Contact);R.DisplayLead=0;return;}
        C.Range.Predators=1.f-C.Range.Predators;
        C.Range.Adapt();
        C.SelectLeader();
    }
}

void AGenesis::RadiationTick(double Seconds)
{
    using namespace Botany;
    auto& R=*Radiation;
    if(!ReducedMotion)R.Time+=Seconds;
    if(!R.Paused){
        R.Fraction+=Seconds*Evolution.YearsPerSecond/Rules.YearsPerStep;
        const int Steps=FMath::Min(Evolution.StepsPerFrame,FMath::FloorToInt(R.Fraction));
        R.Fraction-=Steps;
        R.Advance(Steps);
    }
    // The display spans hundreds of cohorts per frame. Smooth only the mesh,
    // never the breeding pool, and show the exact specimen on pause.
    const auto& C=R.Branches[R.Selected];
    auto Pose=[&](const FPopulation& Group,FPedigree& Portrait){
        if(Group.Leader<0)return;
        const auto& Target=Group.Stock.Ledger[Group.Leader];
        if(R.Paused||ReducedMotion)Portrait=Target;
        else{
            const float Mix=1.f-FMath::Exp(-Seconds/Evolution.BlendSeconds);
            auto& A=Portrait.Body;
            const auto& B=Target.Body;
            for(auto Member:{&FAnatomy::Leg,&FAnatomy::Coat,&FAnatomy::Crown,&FAnatomy::Jaw,&FAnatomy::Fin})
                A.*Member=FMath::Lerp(A.*Member,B.*Member,Mix);
            Portrait.Thrift=FMath::Lerp(Portrait.Thrift,Target.Thrift,Mix);
        }
    };
    Pose(C,R.Portrait);
    if(R.Paired){
        Pose(C.Pack,R.WolfPortrait);
        // Finish a leap before switching direction, even at six censuses per second.
        const double Beat=FMath::Fmod(R.Time/Rivals.PeriodSeconds,1.);
        if(Beat<.15||Beat>.81||R.Paused)R.DisplayLead=C.Recent.Lead();
    }
    Refresh();
}

namespace Botany
{
static const TCHAR* ElkName(const FAnatomy& Form)
{
    return Form.Coat>Evolution.FleeceAt?Evolution.Hunter:Form.Fin>Evolution.FrillAt?Evolution.Runner:
        Form.Crown>Evolution.CrestAt?Evolution.Grazer:TEXT("Wild elk");
}

static void DrawContest(Illumination::FSheet& UI,const FRadiation& R,const FString& World)
{
    using namespace Illumination;
    const auto& C=R.Branches[R.Selected];
    const bool Then=R.Original||!R.Elapsed,Done=R.Elapsed>=Evolution.Generations;
    const float M=Theme.Margin,Mid=UI.W*.5f;
    auto Lineage=[&](const FPopulation& Group,bool Wolf,float X,FLinearColor Accent){
        const auto& Founder=Wolf?R.WolfAncestor:R.Ancestor;
        const bool Lost=Group.Leader<0;
        const auto& Form=Then||Lost?Founder.Body:Group.Stock.Ledger[Group.Leader].Body;
        const TCHAR* Name=Then?(Wolf?TEXT("Trail wolf"):TEXT("Lake elk")):Lost?TEXT("Extinct"):!Wolf?ElkName(Form):
            Form.Coat>Evolution.FleeceAt?Rivals.Boreal:Form.Fin>Evolution.FrillAt?Rivals.Desert:Rivals.Lowland;
        UI.Card(X,M,352,110,Accent);
        UI.Icon(EGlyph::Paw,X+29,M+23,20,Accent);
        UI.Text(Wolf?FString(TEXT("WOLF LINE")):FString::Printf(TEXT("ELK FAMILY  #%d"),R.Founder+1),X+49,M+23,Theme.Caption,Accent);
        UI.Text(Then?FString(TEXT("Ancestor")):FString::Printf(TEXT("%d breeders"),Group.Stock.Now.Herd.Count),X+332,M+23,Theme.Small,Slate,1);
        UI.Text(Name,X+20,M+55,Theme.Head,Ivory);
        if(Then||!Lost){
            const float Diet=Then?Form.Jaw:Group.Meat;
            UI.Text(FString::Printf(TEXT("%.0f%% meat"),100.f*Diet),X+20,M+87,Theme.Body,Accent);
            UI.Text(FString::Printf(TEXT("%.0f%% defence"),100.f*Group.Range.Protection(Form)),X+332,M+87,Theme.Body,Ivory,1);
        }
    };
    Lineage(C,false,M,Aqua);
    Lineage(C.Pack,true,UI.W-352-M,Rose);
    UI.Card(Mid-175,M,350,92,Gold);
    UI.Text(FString::Printf(TEXT("%s   /   %+.1f C    /    %s"),*World.ToUpper(),C.Range.HeatC,
        Done?TEXT("COMPLETE"):R.Paused?TEXT("PAUSED"):TEXT("EVOLVING")),Mid,M+22,Theme.Caption,Gold,.5f,316);
    UI.Text(FString::Printf(TEXT("%.3f million years"),R.Elapsed*Rules.YearsPerStep/1.e6),Mid,M+51,26,Ivory,.5f);
    UI.Bar(Mid-150,M+76,300,float(R.Elapsed)/Evolution.Generations,Gold);

    const float Y=UI.H-187,X=Mid-409;
    const bool Recorded=C.Recent.Total()>0;
    const int Lead=C.Recent.Lead();
    const FLinearColor Accent=Lead>0?Aqua:Lead<0?Rose:Gold;
    UI.Card(X,Y,818,96,Accent);
    const TCHAR* Outcome=!C.Contact?TEXT("Hunting suspended"):C.Leader<0||C.Pack.Leader<0?TEXT("One lineage lost"):
        !Recorded?TEXT("No hunts recorded"):Lead>0?TEXT("Elk hunt the wolves"):Lead<0?TEXT("Wolves hunt the elk"):TEXT("Evenly matched");
    UI.Text(Outcome,X+20,Y+30,27,Accent,0,282);
    if(C.Contact){
        UI.Text(FString::Printf(TEXT("Kills per %s years"),*FText::AsNumber(Rivals.WindowSteps*Rules.YearsPerStep).ToString()),X+20,Y+66,Theme.Small,Slate);
    }else UI.Text(TEXT("Food is still shared"),X+20,Y+66,Theme.Small,Slate);
    // Every tick on the strip is one complete census, including quiet decades.
    const float Plot=X+315,Span=480;
    UI.Text(FString::Printf(TEXT("Elk   %d"),C.Recent.Elk),Plot,Y+23,Theme.Body,Aqua);
    UI.Text(FString::Printf(TEXT("%d   Wolves"),C.Recent.Wolves),Plot+Span,Y+23,Theme.Body,Rose,1);
    if(C.FirstReversal)UI.Text(FString::Printf(TEXT("First elk lead   %.2f Myr"),C.FirstReversal*Rules.YearsPerStep/1.e6),
        Plot+Span*.5f,Y+23,Theme.Small,Gold,.5f);
    const float Step=Span*Rivals.WindowSteps/Evolution.Generations;
    UI.Rect(Plot,Y+43,Span,36,Slate.CopyWithNewOpacity(.10f));
    for(int I=0;I<C.History.Num();I++){
        const auto& Bin=C.History[I];
        const float At=Plot+I*Step;
        const float Rise=36*Bin.Share();
        if(Bin.Total()){
            UI.Rect(At,Y+43,Step,Rise,Aqua);
            UI.Rect(At,Y+43+Rise,Step,36-Rise,Rose);
        }
    }
    UI.Rect(Plot,Y+60,Span,2,Ink);
    if(!Done)UI.Rect(Plot+Span*R.Elapsed/Evolution.Generations,Y+40,2,42,Gold);
    if(Done){
        UI.Dock({{TEXT("Left"),TEXT("Previous")},{TEXT("Right"),TEXT("Next world")},
            {TEXT("Space"),R.Original?TEXT("Leaders"):TEXT("Ancestors")},{TEXT("E"),TEXT("Book")}});
    }else UI.Dock({{TEXT("P"),R.Paused?TEXT("Evolve"):TEXT("Pause")},{TEXT("Left"),TEXT("Previous")},
        {TEXT("Right"),TEXT("Next world")},{TEXT("Space"),R.Original?TEXT("Leaders"):TEXT("Ancestors")},
        {TEXT("K"),C.Contact?TEXT("Separate"):TEXT("Reunite")},
        {TEXT("R"),R.PauseOnLead?TEXT("Cancel stop"):TEXT("Stop on elk lead")},{TEXT("E"),TEXT("Book")}});
}
}

void AGenesis::DrawRadiation(Illumination::FSheet& UI)
{
    using namespace Illumination;
    using namespace Botany;
    const auto& R=*Radiation;
    const auto& C=R.Branches[R.Selected];
    if(R.Paired){DrawContest(UI,R,SolarWorlds[C.World].Name);return;}
    const auto& H=C.Stock.Now.Herd;
    const bool Then=R.Original||!R.Elapsed;
    const bool Done=R.Elapsed>=Evolution.Generations;
    const auto& Specimen=Then||!H.Count?R.Ancestor:C.Stock.Ledger[C.Leader];
    const auto& Form=Specimen.Body;
    const auto Hue=Then?Gold:Form.Fin>Evolution.FrillAt?Rose:Form.Coat>Evolution.FleeceAt?Aqua:Gold;
    const float M=Theme.Margin,X=UI.W-M-304;
    UI.Card(M,M,329,121,Hue);
    UI.Icon(EGlyph::Paw,M+32,M+26,21,Hue);
    UI.Text(FString::Printf(TEXT("BOOK OF LIFE    /    FAMILY #%d"),R.Founder+1),M+56,M+27,Theme.Caption,Hue);
    UI.Text(SolarWorlds[C.World].Name,M+23,M+62,Theme.Head,Ivory);
    UI.Text(FString::Printf(TEXT("%+.1f C"),C.Range.HeatC),M+302,M+62,Theme.Body,Slate,1);
    UI.Text(FString::Printf(TEXT("%d breeders    /    %s"),H.Count,C.Range.Predators?TEXT("Packs hunting"):TEXT("Packs removed")),M+23,M+96,Theme.Small,Slate);
    UI.Card(X,M,304,121,Aqua);
    UI.Text(Done?TEXT("TRIAL COMPLETE"):R.Paused?TEXT("TIME PAUSED"):TEXT("GENERATIONS PASSING"),X+22,M+26,Theme.Caption,Aqua);
    UI.Text(FString::Printf(TEXT("%.3f million years"),R.Elapsed*Rules.YearsPerStep/1.e6),X+22,M+61,28,Ivory,0,261);
    UI.Bar(X+22,M+95,260,float(R.Elapsed)/Evolution.Generations,Aqua);
    const float Y=UI.H-258;
    UI.Card(M,Y,313,150,Hue);
    const TCHAR* Title=Then?TEXT("Lake elk"):!H.Count?TEXT("Extinct"):ElkName(Form);
    const TCHAR* Diet=Form.Jaw<Evolution.MeatMin?TEXT("Herbivore"):Form.Jaw<Evolution.MeatMax?TEXT("Omnivore"):TEXT("Carnivore");
    const TCHAR* Ability=Form.Coat>Evolution.FleeceAt?TEXT("Counterbite"):Form.Fin>Evolution.FrillAt?TEXT("Outrun"):
        Form.Crown>Evolution.CrestAt?TEXT("Antler wall"):TEXT("Watch");
    UI.Text(Then?FString(TEXT("TRANSPLANTED ANCESTOR")):H.Focus<0?FString(TEXT("FAMILY LOST   /   HERD")):
        FString::Printf(TEXT("LEADER    /    %s"),Ability),M+22,Y+25,Theme.Caption,Hue);
    UI.Text(Title,M+22,Y+58,Theme.Head,Ivory);
    if(Then||H.Count){
        UI.Text(FString::Printf(TEXT("%s    /    %.0f%% meat"),Diet,100.f*Form.Jaw),M+22,Y+94,Theme.Body,Ivory);
        UI.Text(FString::Printf(TEXT("Generation %d"),Then?R.SourceGen:H.Generation),M+22,Y+124,Theme.Small,Slate);
    }
    if(Then||H.Count){
        UI.Card(X,Y,304,150,Hue);
        auto Stat=[&](int Row,const TCHAR* Label,float Value){
            const float Base=Y+27+Row*32;
            UI.Text(Label,X+21,Base,Theme.Small,Ivory);
            UI.Bar(X+122,Base,114,Value,Hue);
            UI.Text(FString::Printf(TEXT("%.0f%%"),100.f*Value),X+284,Base,Theme.Small,Hue,1);
        };
        Stat(0,TEXT("Reach"),Form.Leg);
        if(Form.Fin>Evolution.FrillAt)Stat(1,TEXT("Heat sail"),Form.Fin);
        else Stat(1,TEXT("Insulation"),Form.Coat);
        Stat(2,TEXT("Antlers"),Form.Crown);
        Stat(3,TEXT("Herd cover"),Then?C.Range.Protection(Form)*Evolution.LeaderCover:C.Range.GroupCover);
    }
    if(Done){
        UI.Dock({{TEXT("Left"),TEXT("Previous")},{TEXT("Right"),TEXT("Next world")},
            {TEXT("Space"),R.Original?TEXT("Descendant"):TEXT("Ancestor")},{TEXT("E"),TEXT("Book")}});
        return;
    }
    UI.Dock({{TEXT("P"),R.Paused?TEXT("Evolve"):TEXT("Pause")},
        {TEXT("Left"),TEXT("Previous")},{TEXT("Right"),TEXT("Next world")},
        {TEXT("Space"),R.Original?TEXT("Descendant"):TEXT("Ancestor")},
        {TEXT("K"),C.Range.Predators?TEXT("Remove packs"):TEXT("Restore packs")},{TEXT("E"),TEXT("Book")}});
}
