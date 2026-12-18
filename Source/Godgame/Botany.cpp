#include "Botany.h"
#include "PlanetLab.h"
#include "Hearth.h"
#include "Illumination.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"

namespace Botany
{
bool Validate(FString& Error)
{
    for(const auto& Row:Flora){
        if(!Row.Name||Row.SpanC<=0||Row.HeightM<=0||Row.LightSpan<=0||Row.Water<=0||Row.WaterLimit<Row.Water||Row.WaterLimit>1||
            Row.Vigour<=0||!FMath::IsFinite(Row.OptimumC)||Row.Light<0){
            Error=TEXT("Invalid forest species preferences");return false;
        }
    }
    if(Rules.Seeds<1||Rules.Remember<1||Rules.WindInterval<=0||Rules.StepsPerSecond<=0||
        Rules.Minimum>=Rules.Founder||Rules.Fruit<=Rules.Established||Rules.Fruit>=1){
        Error=TEXT("Check forest timing, seed and maturity rules");return false;
    }
    for(const auto& Line:{Rivals.Grazers,Rivals.Hunters}){
        for(float Gene:{Line.Start.Leg,Line.Start.Coat,Line.Start.Crown,Line.Start.Jaw,Line.Start.Fin,Line.MeatBias,Line.Pursuit,Line.Armour})
            if(!FMath::IsFinite(Gene)||Gene<0||Gene>1){Error=TEXT("Check founding anatomy and preferences");return false;}
        if(!FMath::IsFinite(Line.Mass)||Line.Mass<=0){Error=TEXT("Invalid lineage mass");return false;}
    }
    for(float Cost:{Evolution.Exposure,Evolution.HeatLoad,Evolution.InsulationUpkeep,
        Evolution.RackFood,Evolution.RackWeight,Evolution.ContestReturn})
        if(!FMath::IsFinite(Cost)||Cost<0){Error=TEXT("Invalid cost or contest benefit");return false;}
    for(float Trait:{Evolution.FamilyVariation,Rivals.BirthSpread,Rivals.PackCoordination,Rivals.Evasion,Rivals.Quills,Rivals.Contest,
        Rivals.MealYield,Rivals.ThreatScale,Rivals.DensityScale})
        if(!FMath::IsFinite(Trait)||Trait<0||Trait>1){Error=TEXT("Invalid rival trait or diet factor");return false;}
    if(Rivals.WolfScale<=0||Rivals.GapM<=0||Rivals.DodgeM<0||Rivals.ChargeM<0||
        Rivals.WindowSteps<=0||Rivals.WindowSteps>Evolution.Generations||Rivals.LeadShare<=.5f||Rivals.LeadShare>=1||
        Rivals.AttackCap<=0||Evolution.Strike*Rivals.AttackCap>=1||Rivals.Refill<1||Rivals.MealYield<0||
        Rivals.DensityScale<=0||2*Rivals.DensityScale*Evolution.Hunt+Evolution.PreyGain>1||
        2*Rivals.DensityScale*Evolution.Browse+Evolution.PlantGain>1||Rivals.PeriodSeconds<=0||Rivals.BackM<=0||
        Biosphere::RangeRules.PackSize*Biosphere::RangeRules.PackCount<2){
        Error=TEXT("Check rival pack, encounter and history rules");return false;
    }
    if(Evolution.LeaderCover<0||Evolution.LeaderCover>1||Evolution.BlendSeconds<=0||
        Evolution.GuardShare<0||Evolution.GuardShare>1||Evolution.Browse<0||Evolution.Hunt<0||
        Evolution.CameraBackM<=0||Evolution.Refuges<0||Evolution.Intake<0||
        Rules.YearsPerStep<=0||Evolution.DisplaySeconds<=0||Evolution.MinimumMoisture<=0||
        Evolution.MinimumMoisture>1||Evolution.PlantGain<=0||Evolution.PreyGain<=0||
        Evolution.PlantGain+Evolution.Browse>1||Evolution.PreyGain+Evolution.Hunt>1||
        Evolution.WinterLoss<0||Evolution.WinterLoss>=1||Evolution.PreyBase<=0||
        Evolution.Generations<=0||Evolution.YearsPerSecond<=0||Evolution.StepsPerFrame<=0||
        Evolution.ColdC>=Evolution.ComfortC||Evolution.HotC<=Evolution.ComfortC||
        Evolution.Mutation<=0||Evolution.Mutation>=1||Evolution.Selection<=0||
        Evolution.MeatMin>=Evolution.MeatMax||Evolution.MeatMin<=0||Evolution.MeatMax>=1||
        Evolution.Deflect<0||Evolution.Deflect>1||Evolution.Strike<0||Evolution.Strike>=1){
        Error=TEXT("Check anatomy, diet and transplant timing");return false;
    }
    if(Kin.InitialLow<0||Kin.InitialLow>=Kin.InitialHigh||Kin.InitialHigh>1||Kin.Mutation<0||
        Kin.CycleSteps<=0||Kin.WetSteps<0||Kin.WetSteps>Kin.CycleSteps||Kin.YearsPerSecond<=0||
        Kin.DrinkM3<=0||Kin.BrowseCover<=0||Kin.Saving<0||Kin.Saving>=1||Kin.AccessibleShare<=0||
        Kin.RefugeLoss<=0||Kin.Recovery<=0||Kin.LargeScale<=Kin.BodyReduction||Kin.Recruitment<=0){
        Error=TEXT("Check inheritance, range reserves and rainfall cycle");return false;
    }
    if(Trail.Elk<=0||Trail.SurveyLimit<2||Trail.CellsPerStep<1||Trail.MarchSteps<=Trail.TrackDelaySteps||
        Trail.TrackDelaySteps<=0||Trail.DrinkDepthM<=Trail.LeaveDepthM||Trail.DrinkDepthM>Lakes.DepthM||
        Trail.LeaveDepthM<=0||Trail.ForageCover<=0||Trail.ForageCover>=1||Trail.WatchStepsPerSecond<=0||
        Trail.BankFraction<=0||Trail.BankFraction>.5||Trail.WatchBackM<=Trail.ShoreM){
        Error=TEXT("Check herd search, water thresholds and trail timing");return false;
    }
    return true;
}
int FCell::Dominant() const
{
    int Choice=-1;
    for(int I=0;I<Types;I++)if(Leaf[I]>0&&(Choice<0||Leaf[I]>Leaf[Choice]))Choice=I;
    return Choice;
}
int FForest::Nearest(FVector D) const
{
    int Face;double X,Y;Survey->Coordinates(D,Face,X,Y);
    return Survey->Address[Survey->Key(Face,FMath::RoundToInt(X),FMath::RoundToInt(Y))];
}
FVector FForest::Direction(int At) const{return Survey->Grid[At].D;}
float FForest::Fitness(int At,int Type) const
{
    const auto& B=Flora[Type];const auto& G=Ground[At];const auto& Cell=Now.Cells[At];
    const float Heat=G.Temperature+Now.Care.Heat*Rules.TemperatureC;
    auto Window=[](float V){return FMath::Max(0.f,1.f-V*V);};
    const float Climate=Window((Heat-B.OptimumC)/B.SpanC)*Window((G.Sun-B.Light)/B.LightSpan);
    const float Saturation=FMath::SmoothStep(B.WaterLimit,B.WaterLimit+.28f,Cell.Water);
    const float Water=FMath::Min(1.f,Cell.Water/B.Water)*(1-Saturation);
    const float Soil=FMath::Min(1.f,(Cell.Soil+(Now.Care.Compost?Rules.Compost:0.f))/.54f);
    return Climate*FMath::Min(Water,Soil);
}
void FForest::Build(const AGenesis& P)
{
    RadiusKm=P.RadiusKm;Seed=P.Seed;Star=P.Luminosity;Era=P.AgeMyr;
    Survey=MakeShared<FPlanetLab>();Survey->Build(P);
    auto& B=Survey->Branch[0];Survey->Rainfall(B,P);
    const auto& Weather=P.States[P.ActiveWorld];
    const auto& Grid=Survey->Grid;
    double Potential[Types]={},Best[Types]={};
    int Origin[Types]={};
    Ground.SetNum(Grid.Num());Now.Cells.SetNum(Grid.Num());
    for(int I=0;I<Grid.Num();I++){
        const auto& Node=Grid[I];const auto& S=Node.Start;
        if(S.Height<4||S.Freshwater()||S.Vent>.46f||Weather.Molten>.45||Weather.Steam>.82)continue;
        auto& G=Ground[I];auto& Cell=Now.Cells[I];
        G.Land=true;SoilSites.Add(I);LandArea+=Node.Area;
        G.Temperature=P.LocalTemperature(P.ActiveWorld,Node.D.Z,S.Height);
        G.Sun=Weather.Flux*(1.-.43*FMath::Square(Node.D.Z))*(1.-.15*S.Cloud);
        G.Rain=FMath::Clamp(.76f*S.Rain+.24f*float(B.Surface[I].Rainfall),0.f,1.f);
        G.Rock=S.Rock;
        Cell.Water=G.Rain;Cell.Soil=FMath::Clamp(.52f+.24f*S.Rain+.23f*S.Vent-.37f*S.Rock,.08f,1.f);
        const double Noon=P.Light|Node.D;
        for(int K=0;K<Types;K++){
            const float Score=Fitness(I,K);
            if(Score<.23f)continue;
            Potential[K]+=Score*Score*Node.Area;
            const double Rank=Score*(1.-.35*S.Rock)*(.68+.32*FMath::Max(0.,Noon))-.04*S.Cloud;
            if(Rank>Best[K]){Best[K]=Rank;Origin[K]=I;}
        }
    }
    Land=SoilSites.Num();
    for(int K=0;K<Types;K++)if(Potential[K]>0&&(Native<0||Potential[K]>Potential[Native]))Native=K;
    First=Native>=0?Origin[Native]:Land?SoilSites[0]:-1;
    if(Native>=0)Sow(First,Native);
    else Now.Nursery=First;
    UE_LOG(LogTemp,Display,TEXT("DayThree world=%d seed=%d land=%d native=%d soilSite=%d suitability=%.4f/%.4f/%.4f"),
        P.ActiveWorld,Seed,Land,Native,First,Potential[0],Potential[1],Potential[2]);
}
bool FForest::Sow(int At,int Type,bool Focus)
{
    if(!Ground.IsValidIndex(At)||!Ground[At].Land||Type<0||Type>=Types)return false;
    auto& Cell=Now.Cells[At];
    // Open a small gap at a planting site, returning the cut canopy to litter.
    for(int K=0;K<Types;K++)if(K!=Type){
        Cell.Detritus+=Cell.Leaf[K]*Rules.Founder;
        Cell.Leaf[K]*=1-Rules.Founder;
    }
    Cell.Leaf[Type]+=FMath::Min(Rules.Founder,FMath::Max(0.f,1-Cell.Cover()));
    if(Focus)Now.Nursery=At;
    Count();return true;
}
void FForest::Count()
{
    for(int K=0;K<Types;K++){Sites[K]=0;Area[K]=0;}
    for(int I:SoilSites)for(int K=0;K<Types;K++){
        const float Mass=Now.Cells[I].Leaf[K];
        Sites[K]+=Mass>=Rules.Established;
        Area[K]+=Mass*Survey->Grid[I].Area;
    }
}
void FForest::Rewind()
{
    if(!Available)return;
    Head=(Head+Rules.Remember-1)%Rules.Remember;
    Swap(Now,History[Head]);Available--;
    if(Corridor.Members)ThriftHistory.SetNum(Now.Herd.Generation+1,EAllowShrinking::No);
    Ledger.SetNum(Now.Herd.End(),EAllowShrinking::No);
    Count();
}
float FForest::VisualCover(int Id,double Phase,bool Reverse) const
{
    const float Present=Now.Cells[Id].Cover();
    if(!Available||Reverse)return Present;
    const float Previous=History[(Head+Rules.Remember-1)%Rules.Remember].Cells[Id].Cover();
    return FMath::Lerp(Previous,Present,float(FMath::SmoothStep(0.,1.,Phase)));
}
void FForest::Remember()
{
    if(History.Num()<=Head)History.Add(Now);
    else History[Head]=Now;
    Head=(Head+1)%Rules.Remember;Available=FMath::Min(Rules.Remember,Available+1);
}
void FForest::Advance()
{
    // Read from one immutable generation while writing its successor.
    Remember();
    auto& Next=History[(Head+Rules.Remember-1)%Rules.Remember];
    Next.Age++;
    if(Pools[0].Site>=0)ExchangeWater(Next);
    for(int I:SoilSites){
        const auto& G=Ground[I];const auto& Cell=Now.Cells[I];
        auto& Out=Next.Cells[I];const float Used=FMath::Clamp(Cell.Cover(),0.f,1.f);
        float Rain=G.Rain+(Now.Raining()?Rules.Irrigation:0);
        if(Pools[0].Site>=0)for(int J=0;J<2;J++)if(Pools[J].Site==I)
            Rain+=Lakes.RootMoisture*FMath::Min(1.,Next.Reservoir.Depth(J)/Lakes.FullRootDepthM);
        Out.Water=FMath::Clamp(Cell.Water+.69f*(Rain-Cell.Water)-Rules.WaterUse*Used,0.f,1.f);
        const float Decay=Cell.Detritus*Rules.Recycle;
        Out.Detritus-=Decay;
        Out.Soil=FMath::Clamp(Cell.Soil+Decay+.046f*(1-G.Rock-Cell.Soil),0.f,1.f);
        float Total=0;
        for(int K=0;K<Types;K++){
            const float Old=Cell.Leaf[K];
            float SeedRain=0;
            for(int J:Survey->Grid[I].Neighbors){
                if(J<0)break;
                SeedRain+=FMath::Max(0.f,Now.Cells[J].Leaf[K]-Rules.Fruit);
            }
            if(Old==0&&SeedRain==0)continue;
            const float Fit=Fitness(I,K);
            const float Loss=Old*(.013f+.44f*FMath::Square(1.f-Fit)+Rules.Shade*(Used-Old)*(1.f-.7f*Fit));
            const float Gain=(Old*Flora[K].Vigour+SeedRain*Rules.Spread)*Fit*(1-Used);
            const float New=Old+Gain-Loss;
            Out.Leaf[K]=New<Rules.Minimum?0:New;
            Total+=Out.Leaf[K];Out.Detritus+=Loss;Out.Soil=FMath::Max(0.f,Out.Soil-.19f*Gain);
        }
        if(Total>1)for(float& Leaf:Out.Leaf)Leaf/=Total;
    }
    // Occasional wind dispersal crosses straits. A resting spore has no
    // effect without a fertile parent, soil at landfall and viable climate.
    FRandomStream Wind(uint32(Seed)^uint32(Now.Age)*0x91315653u);
    for(int I:SoilSites){
        if((I+Now.Age)%Rules.WindInterval)continue;
        const int K=Now.Cells[I].Dominant();
        if(K<0||Now.Cells[I].Leaf[K]<Rules.Fruit)continue;
        const auto D=Direction(I);
        const auto East=(FVector::UpVector^D).GetSafeNormal();
        for(int Try=0;Try<Rules.WindAttempts;Try++){
            const auto Flight=East.RotateAngleAxis(Wind.FRandRange(-78,78),D);
            const int J=Nearest((D+Flight*(Wind.FRandRange(.1f,1.f)*Rules.WindKm/RadiusKm)).GetSafeNormal());
            auto& Target=Next.Cells[J];
            if(!Ground[J].Land||Target.Cover()>.8f||Fitness(J,K)<.36f)continue;
            Target.Leaf[K]+=Rules.Founder;break;
        }
    }
    if(Now.Herd.Count){
        ShiftRange(Next);
        Breed(Next);
    }else if(Corridor.Members)Next.Herd.Generation++;
    if(Corridor.Members)ThriftHistory.Add(Next.Herd.Mean);
    Swap(Now,Next);
    Count();
}
FColor FForest::Tint(int At,FColor Base) const
{
    if(At<0||!Ground[At].Land)return Base;
    const auto& S=Now.Cells[At];
    const float Cover=FMath::Min(1.f,S.Cover());
    const float Shade=.49f+.72f*Base.G/255.f;
    FLinearColor Soil(.45f,.245f,.098f);
    const auto Bed=FMath::Lerp(Soil,Base.ReinterpretAsLinear(),Ground[At].Rock*.7f);
    FLinearColor C=Bed*(1-Cover);
    for(int K=0;K<Types;K++)C+=Flora[K].Map.ReinterpretAsLinear()*S.Leaf[K];
    C=FMath::Lerp(C,Base.ReinterpretAsLinear(),.12f);C*=Shade;C.A=1;
    return C.ToFColor(false);
}
}

bool AGenesis::OpenGarden()
{
    using namespace Botany;
    if(ActiveWorld<0||InSystem||Comparing||Inspect>=0)return false;
    Flying=Ascending=Help=false;LeaveMigration();Summit=FVector::ZeroVector;
    auto& Slot=Gardens.FindOrAdd(ActiveWorld);
    if(!Slot||Slot->Seed!=Seed||Slot->Star!=Luminosity||Slot->Era!=AgeMyr){
        Slot=MakeShared<FForest>();Slot->Build(*this);
    }
    Forest=Slot;Gardening=true;GardenPaused=ReverseGarden=false;
    GardenSeconds=GardenFraction=0;
    PlantFocus=Forest->Now.Nursery;
    GardenNotice=Forest->Native>=0?TEXT("Three seeds planted"):TEXT("No native forest   /   bring a seed");
    if(Forest->Now.Age)GardenNotice=TEXT("Returning to a living forest");
    if(SeedPouch>=0){
        GardenNotice=TEXT("2   Sow your seed, then press P to resume");
        GardenPaused=true;
    }
    GardenView=PlantFocus<0?EView::Globe:Forest->Now.Age?EView::Grove:EView::Rise;
    Clear();GardenCamera();Refresh();return true;
}
bool AGenesis::GardenAction(int Key)
{
    using namespace Botany;
    if(!Forest||!Gardening)return false;
    auto& G=*Forest;
    const int Site=GardenView==EView::Free?G.Nearest(Axis):PlantFocus;
    if(Key==1||Key==2){
        if(Site<0||!G.Ground[Site].Land){
            GardenNotice=TEXT("Choose exposed soil");return false;
        }
        if(Key==1){
            const auto& C=G.Now.Cells[Site];
            const int K=C.Dominant();
            if(K<0||C.Leaf[K]<Rules.Fruit){
                GardenNotice=TEXT("Wait for a mature canopy");return false;
            }
            SeedPouch=K;SeedWorld=ActiveWorld;
            GardenNotice=TEXT("Seed collected   /   TAB to travel");return true;
        }
        if(SeedPouch<0){GardenNotice=TEXT("Collect a ripe seed first");return false;}
        if(!G.Sow(Site,SeedPouch))return false;
        GardenNotice=FString::Printf(TEXT("Planted %s"),Flora[SeedPouch].Name);
        SeedPouch=SeedWorld=-1;
        PlantFocus=Site;GardenView=EView::Grove;PaintAge=-1;
    }
    auto& Care=G.Now.Care;
    if(Key==3)Care.Rain=!Care.Rain;
    if(Key==4)Care.Compost=!Care.Compost;
    if(Key==5)Care.Heat=Care.Heat==0?1:Care.Heat==1?-1:0;
    if(Key>=3&&Key<=5)GardenNotice=TEXT("Growing conditions changed");
    if(Key==6||Key==7||Key==9){
        PlantFocus=G.Now.Nursery;
        GardenView=Key==6?EView::Grove:Key==7?EView::Globe:EView::Rise;
        if(PlantFocus<0)GardenView=EView::Globe;
        GardenSeconds=0;
    }
    if(Key==8){
        if(!G.Land)return false;
        const int From=FMath::Max(0,Site);
        for(int J=1;J<=G.Ground.Num();J++){
            const int To=(From+J*7919)%G.Ground.Num();
            if(!G.Ground[To].Land||G.Now.Cells[To].Dominant()<0)continue;
            PlantFocus=To;GardenView=EView::Grove;
            GardenNotice=TEXT("Visiting another colony");return true;
        }
        GardenNotice=TEXT("No other colony yet");return false;
    }
    return true;
}
void AGenesis::GardenCamera()
{
    using namespace Botany;
    if(!Forest||!Gardening||GardenView==EView::Free)return;
    if(GardenView==EView::Lake){LakeCamera();return;}
    const auto D=PlantFocus<0?HomeAxis:Forest->Direction(PlantFocus);
    const bool Orbit=GardenView==EView::Globe;
    const double Flight=Orbit?1.:GardenView==EView::Grove?0.:
        FMath::SmoothStep(Rules.GroundSeconds,Rules.GroundSeconds+Rules.FlightSeconds,GardenSeconds);
    const double T=Orbit?1.:FMath::SmoothStep(0.,Rules.GroundSeconds,GardenSeconds);
    const double Cover=Forest->Now.Cells.IsValidIndex(PlantFocus)?
        Forest->VisualCover(PlantFocus,GardenFraction,ReverseGarden):0.;
    const double Aim=.75+5.8*FMath::SmoothStep(0.,.45,Cover);
    const double Back=FMath::Lerp(13.,40.,T)*(1.-Flight);
    const FVector Along=FVector::VectorPlaneProject(FVector::UpVector,D).GetSafeNormal(1.e-12,FVector::ForwardVector);
    Axis=(D-Along*Back/Radius()).GetSafeNormal();
    const double Height=FMath::Max(Rules.GroundHeightM+T*26.,FloorMetres);
    Requested=Altitude=FMath::Exp(FMath::Lerp(FMath::Loge(Height),FMath::Loge(2.63*Radius()),Flight));
    const double Rise=Sample(Axis,false).Height-Sample(D,false).Height;
    PitchOffset=FMath::RadiansToDegrees(FMath::Atan2(Back,FMath::Max(1.,Altitude+Rise-Aim)))-BasePitch();
    Heading=0;
    // Keep the observation site in daylight while generations pass.
    Light=(D+Along*.5+(Along^D)*.85).GetSafeNormal();
}
void AGenesis::GardenTick(double Seconds)
{
    using namespace Botany;
    if(!Gardening||!Forest)return;
    if(!GardenPaused){
        GardenSeconds+=Seconds;
        const bool Close=GardenView==EView::Grove||(GardenView==EView::Rise&&
            GardenSeconds<Rules.GroundSeconds+Rules.FlightSeconds*.78);
        const double LakeRate=FastYears?Kin.YearsPerSecond/Rules.YearsPerStep:
            WatchTrail?Trail.WatchStepsPerSecond:Lakes.StepsPerSecond;
        GardenFraction+=Seconds*(GardenView==EView::Lake?LakeRate:Close?Rules.GroundRate:Rules.StepsPerSecond);
        while(GardenFraction>=1.){
            GardenFraction-=1.;
            if(ReverseGarden){
                if(!Forest->Available){GardenPaused=true;GardenNotice=TEXT("Oldest stored generation");break;}
                Forest->Rewind();
                if(GardenView!=EView::Free)PlantFocus=Forest->Now.Nursery;
            }else Forest->Advance();
        }
    }
    if(GardenSeconds>=Rules.GroundSeconds&&GardenNotice==TEXT("Three seeds planted"))
        GardenNotice=TEXT("Wind dispersal   /   natural succession");
    GardenCamera();
}
void AGenesis::DrawGarden(AHearthHUD& Hud,int W,int H)
{
    using namespace Botany;
    using namespace Illumination;
    if(W<=0||H<=0||!Forest)return;
    FSheet UI(Hud,*this,W,H);
    if(GardenView==EView::Pond){DrawPond(UI);return;}
    if(GardenView==EView::Lake){DrawLakes(UI);return;}
    const auto& G=*Forest;
    const auto& S=G.Now;
    const auto& Care=S.Care;
    const float Margin=Theme.Margin;
    const float Top=Margin-10.f*(1.f-UI.Enter);
    const float Base=UI.H-95.f+8.f*(1.f-UI.Enter);
    const int Id=GardenView==EView::Free?G.Nearest(Axis):PlantFocus;
    const bool OnLand=G.Ground.IsValidIndex(Id)&&G.Ground[Id].Land;
    const int Resident=OnLand?S.Cells[Id].Dominant():-1;
    const int Focus=SeedPouch>=0?SeedPouch:Resident;

    UI.Card(Margin,Top,297,110,Aqua);
    UI.Icon(EGlyph::Leaf,Margin+38,Top+42,38,Aqua);
    UI.Text(SolarWorlds[ActiveWorld].Name.ToUpper()+TEXT("    /    GARDEN"),Margin+74,Top+26,Theme.Caption,Aqua,0,205);
    UI.Text(FString::Printf(TEXT("Year %d"),S.Age*Rules.YearsPerStep),Margin+74,Top+56,Theme.Head,Ivory,0,202);
    const TCHAR* View=GardenView==EView::Grove?TEXT("Grove"):GardenView==EView::Globe?TEXT("Orbit"):
        GardenView==EView::Free?TEXT("Survey"):TEXT("Seed to forest");
    const TCHAR* Rate=GardenPaused?TEXT("Paused"):ReverseGarden?TEXT("Rewinding"):TEXT("Succession");
    UI.Text(FString::Printf(TEXT("%s    /    %s"),View,Rate),Margin+22,Top+87,Theme.Small,Gold,0,251);

    // Percentages refer to eligible land, so bars remain comparable when species come and go.
    const float X=UI.W-Margin-305;
    UI.Card(X,Top,305,85+Types*33,Aqua);
    UI.Text(TEXT("CANOPY ON LAND"),X+20,Top+24,Theme.Caption,Aqua);
    int Colonies=0;
    for(int K=0;K<Types;K++){
        const auto& Row=Flora[K];
        const float Y=Top+57+K*33;
        const auto Hue=FLinearColor::FromSRGBColor(Row.Tip);
        const double Cover=G.Percent(K);
        UI.Icon(EGlyph::Leaf,X+31,Y,20,Hue);
        UI.Text(Row.Name,X+51,Y,Theme.Small,Focus==K?Gold:Ivory,0,91);
        UI.Bar(X+146,Y,71,float(Cover*.01),Hue);
        UI.Text(Cover>0&&Cover<.01?FString(TEXT("<0.01%")):FString::Printf(TEXT("%.2f%%"),Cover),
            X+286,Y,Theme.Small,Ivory,1,62);
        Colonies+=G.Sites[K];
    }
    UI.Text(FString::Printf(TEXT("%d established stands"),Colonies),X+20,Top+59+Types*33,Theme.Small,Slate,0,264);

    const float Height=Focus>=0?118.f:86.f;
    UI.Card(Margin,Base-Height,459,Height,Gold);
    FString Readout=TEXT("Choose a patch of exposed soil");
    if(OnLand){
        const auto& Site=S.Cells[Id];
        Readout=FString::Printf(TEXT("%s    %+.0f °C     Water %.0f%%     Soil %.0f%%"),
            Resident<0?TEXT("Bare soil"):Flora[Resident].Name,G.Ground[Id].Temperature+Care.Heat*Rules.TemperatureC,100.*Site.Water,100.*Site.Soil);
    }
    UI.Text(Readout,Margin+20,Base-Height+27,Theme.Body,Ivory,0,419);
    if(Focus>=0){
        const auto& Species=Flora[Focus];
        UI.Text(FString::Printf(TEXT("%s prefers %+.0f °C    Water %.0f%%    Light %.2fx"),
            Species.Name,Species.OptimumC,100.*Species.Water,Species.Light),Margin+20,Base-60,Theme.Small,Aqua,0,419);
    }
    UI.Icon(EGlyph::Spark,Margin+28,Base-26,15,Gold);
    UI.Text(GardenNotice,Margin+47,Base-26,Theme.Small,Gold,0,393);

    const float Left=UI.W-Margin-417;
    UI.Card(Left,Base-118,417,118,Gold);
    UI.Icon(EGlyph::Hand,Left+31,Base-89,22,Gold);
    UI.Text(SeedPouch<0?FString(TEXT("Seed pouch empty")):
        FString::Printf(TEXT("%s seed from %s"),Flora[SeedPouch].Name,*SolarWorlds[SeedWorld].Name),Left+54,Base-89,Theme.Body,Ivory,0,345);
    const bool Ripe=Resident>=0&&S.Cells[Id].Leaf[Resident]>=Rules.Fruit;
    UI.Text(!OnLand?TEXT("No planting site"):Ripe?TEXT("Seed ready to collect"):
        Resident<0?TEXT("Open ground"):TEXT("Waiting for a mature canopy"),Left+20,Base-60,Theme.Small,Ripe?Aqua:Slate,0,376);
    auto Control=[&](float At,const TCHAR* Key,const FString& Read,bool Enabled){
        const float Hover=UI.Action(At-3,Base-48,118,40,Illumination::CommandFor(Key));
        UI.Key(Key,At,Base-28,24,23);
        UI.Text(Read,At+32,Base-28,Theme.Small,FMath::Lerp(Enabled?Gold:Slate,Aqua,Hover),0,94);
    };
    Control(Left+20,TEXT("3"),Care.Rain?TEXT("Rain on"):TEXT("Rain off"),Care.Rain);
    Control(Left+138,TEXT("4"),Care.Compost?TEXT("Soil on"):TEXT("Soil off"),Care.Compost);
    Control(Left+258,TEXT("5"),FString::Printf(TEXT("Heat %+.0f °C"),Care.Heat*Rules.TemperatureC),Care.Heat!=0);
    UI.Dock({{TEXT("1"),TEXT("Collect")},{TEXT("2"),TEXT("Sow")},{TEXT("6"),TEXT("Grove")},
        {TEXT("7"),TEXT("Orbit")},{TEXT("F"),TEXT("Lakes")},{TEXT("8"),TEXT("Colony")},{TEXT("9"),TEXT("Rise")},
        {TEXT("P"),GardenPaused?TEXT("Resume"):TEXT("Pause")},{TEXT("J"),ReverseGarden?TEXT("Forward"):TEXT("Rewind")},
        {TEXT("Tab"),TEXT("Travel")},{TEXT("0"),TEXT("Exit")}});
    if(GardenView==EView::Free){
        const float CX=UI.W*.5f,CY=UI.H*.5f;
        UI.Arc(CX,CY,10,0,360,Ink,4);
        UI.Arc(CX,CY,10,0,360,OnLand?Gold:Slate,1.5f);
        UI.Icon(EGlyph::Spark,CX,CY,9,OnLand?Gold:Slate);
    }
}
