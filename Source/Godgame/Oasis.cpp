#include "PlanetLab.h"

namespace Botany
{
// The mean square radius is one. Integrating the parabolic depth over
// this scalloped ellipse gives CapacityM3, whatever the orientation.
double FBasin::Shape(double A) const
{
    return (1.+.12*FMath::Sin(3*A+Phase)+.085*FMath::Cos(5*A-Phase)+.038*FMath::Cos(8*A))/
        FMath::Sqrt(1.+.5*(.12*.12+.085*.085+.038*.038));
}
double FBasin::Range(FVector Delta) const
{
    const double X=Delta|Across,Y=(Delta|Along)/Lakes.WidthRatio;
    return FMath::Sqrt(X*X+Y*Y)/(Lakes.RadiusM*Shape(FMath::Atan2(Y,X)));
}

// Flood from the resident shore in survey order. All terrain probes happen
// here, before the hand can move any water. The frontier contains no food or water data.
static TArray<int> Explore(const AGenesis& P,const FPlanetLab& Lab,int Root,TArray<int>& Parent)
{
    using namespace Biosphere;
    TArray<int> Order;
    if(!FRangeMap::Passable(Lab.Grid[Root].Start))return Order;
    Parent.Init(-1,Lab.Grid.Num());
    Parent[Root]=Root;
    Order.Add(Root);
    int Probes=0;
    for(int K=0;K<Order.Num()&&Order.Num()<Trail.SurveyLimit;K++){
        const auto& A=Lab.Grid[Order[K]];
        for(int J:A.Neighbors){
            if(J<0||Order.Num()>=Trail.SurveyLimit)break;
            const auto& B=Lab.Grid[J];
            if(Parent[J]>=0||!FRangeMap::Passable(B.Start))continue;
            const double Km=FMath::Acos(A.D|B.D)*P.RadiusKm;
            if(!FRangeMap::ClearLeg(P,A.D,B.D,Km,Probes))continue;
            Parent[J]=Order[K];
            Order.Add(J);
        }
    }
    return Order;
}

void FForest::ShiftRange(FStand& Next) const
{
    auto& W=Next.Wildlife;
    const auto& R=Next.Reservoir;
    const int Other=1-W.Home;
    if(!W.Moving){
        if(R.Depth(W.Home)>=Trail.LeaveDepthM){W.Checked=0;return;}
        const auto& Order=Search[W.Home];
        if(W.Checked>=Order.Num())W.Checked=0;
        const int End=FMath::Min(Order.Num(),W.Checked+Trail.CellsPerStep);
        while(W.Checked<End){
            const int Cell=Order[W.Checked++];
            if(Cell!=Pools[Other].Site)continue;
            if(R.Depth(Other)>=Trail.DrinkDepthM&&Next.Cells[Cell].Cover()>=Trail.ForageCover){
                W.Direction=Other?1:-1;
                W.Moving=true;
                break;
            }
        }
        return;
    }
    // Travel on the last report, even if the far shore dries unseen. The
    // packs respond only to tracks already laid, never to either reservoir.
    const int Sign=Other?1:-1;
    if(FMath::Abs(W.Herd-W.Pack)>=Trail.TrackDelaySteps||W.Herd==Other*Trail.MarchSteps)
        W.Pack+=Sign;
    if(W.Herd!=Other*Trail.MarchSteps)W.Herd+=Sign;
    if(W.Pack==Other*Trail.MarchSteps){
        W.Moving=false;W.Checked=0;W.Home=Other;
    }
}

double FForest::TrailPosition(bool Wolves,double Phase,bool Reverse) const
{
    auto At=[&](const FStand& S){return double(Wolves?S.Wildlife.Pack:S.Wildlife.Herd)/Trail.MarchSteps;};
    if(!Available)return At(Now);
    const auto& Previous=History[(Head+Rules.Remember-1)%Rules.Remember];
    return Reverse?FMath::Lerp(At(Now),At(Previous),Phase):FMath::Lerp(At(Previous),At(Now),Phase);
}

bool FForest::FindLakes(const AGenesis& P)
{
    if(Pools[0].Site>=0)return true;
    if(!Survey||Native<0||P.States[P.ActiveWorld].Freeze>0||P.States[P.ActiveWorld].Steam>0)return false;
    // Use the same priority flood and rainfall as the geological survey.
    // Select a lake-fed catchment and an arid site capable of hosting its seeds.
    auto Bed=Survey->Branch[0];
    Survey->Drain(Bed,P);
    int SitesFound[2]={-1,-1};
    const auto& Species=Flora[Native];
    TArray<int> Parent;
    const double Started=FPlatformTime::Seconds();
    const int Residents=FMath::RoundToInt(Trail.Elk*P.States[P.ActiveWorld].Fauna);
    for(int Side=0;Side<2;Side++){
        double Best=-1.e9;
        if(Side&&Residents>0)Search[0]=Explore(P,*Survey,SitesFound[0],Parent);
        bool Connected=false;
        for(int I:SoilSites){
            const auto& Node=Survey->Grid[I];
            const auto& Soil=Ground[I];
            if(I==First||I==Now.Nursery||Node.Start.Height<40||Node.Start.Vent>.05||Node.Start.Ice>.2||
                Soil.Temperature<4||Soil.Temperature>40||Now.Cells[I].Cover()>Rules.Established)continue;
            if(Side==0&&Bed.Surface[I].LakeM<=.25)continue;
            const bool Reachable=Side&&I!=SitesFound[0]&&Parent.IsValidIndex(I)&&Parent[I]>=0;
            if(Side&&(Soil.Rain>Lakes.MaxDryRain||Bed.Surface[I].LakeM>.25||
                (!Reachable&&FMath::Abs(Node.D|Direction(SitesFound[0]))>.94)))continue;
            const double Fit=1.-FMath::Square((Soil.Temperature-Species.OptimumC)/Species.SpanC)
                -FMath::Square((Soil.Sun-Species.Light)/Species.LightSpan);
            if(Fit<.45)continue;
            const double Score=Fit-Soil.Rock*.4-Soil.Rain*(Side?1.6:1.)+.07*FMath::Min(1.,Bed.Surface[I].LakeM/Lakes.DepthM);
            if((Reachable&&!Connected)||(Reachable==Connected&&Score>Best)){
                Connected=Reachable;Best=Score;SitesFound[Side]=I;
            }
        }
        if(SitesFound[Side]<0)return false;
    }
    for(int I=0;I<2;I++){
        auto& Pond=Pools[I];
        Pond.Site=SitesFound[I];
        Pond.Centre=Direction(Pond.Site);
        Pond.Along=FVector::VectorPlaneProject(FVector::UpVector,Pond.Centre).GetSafeNormal();
        Pond.Across=Pond.Centre^Pond.Along;
        Pond.RimM=Survey->Grid[Pond.Site].Start.Height;
        Pond.Phase=Pond.Site%360*UE_DOUBLE_PI/180.;
    }
    if(Search[0].Contains(Pools[1].Site)){
        for(int I=Pools[1].Site;;I=Parent[I]){
            Corridor.Nodes.Insert(Direction(I),0);
            if(I==Pools[0].Site)break;
        }
        Corridor.Metres.Add(0.);
        for(int I=1;I<Corridor.Nodes.Num();I++){
            const double Angle=FMath::Acos(Corridor.Nodes[I-1]|Corridor.Nodes[I]);
            Corridor.Metres.Add(Corridor.Length()+Angle*P.Radius());
        }
        Corridor.Key=uint32(Seed)^uint32(Pools[0].Site*13007);
        Corridor.Members=Residents;
        FoundHerd();
        Search[1]=Explore(P,*Survey,Pools[1].Site,Parent);
        UE_LOG(LogTemp,Display,TEXT("Trail survey km=%.1f legs=%d elk=%d cells=%d/%d targetIndex=%d/%d selection_ms=%.3f"),
            Corridor.Length()/1000.,Corridor.Nodes.Num()-1,Residents,Search[0].Num(),Search[1].Num(),
            Search[0].Find(Pools[1].Site),Search[1].Find(Pools[0].Site),(FPlatformTime::Seconds()-Started)*1000.);
    }
    FRandomStream Scatter(Seed);
    for(auto& Pond:Pools){
        for(int I=0;I<Lakes.ShoreTrees;I++){
            const double Angle=I*2.399963;
            const double R=Scatter.FRandRange(Lakes.RootsStart,Lakes.RimScale);
            const double Reach=R*Lakes.RadiusM*Pond.Shape(Angle);
            const FVector Offset=(Pond.Across*FMath::Cos(Angle)+Pond.Along*(Lakes.WidthRatio*FMath::Sin(Angle)))*Reach;
            const double H=Pond.RimM+Lakes.DepthM*(R*R-1.);
            Pond.Shoots.Add((Pond.Centre*P.Radius()+Offset).GetSafeNormal()*(P.Radius()+H));
        }
    }
    // The local survey introduces a new initial condition. Pre-survey
    // snapshots have no matching reservoirs and cannot be restored.
    Head=Available=0;History.Reset();
    auto& Grove=Now.Cells[Pools[0].Site];
    Grove.Leaf[Native]=Lakes.InitialCover;
    Grove.Water=Lakes.RootMoisture;
    Now.Reservoir.Water[0]=Lakes.CapacityM3();
    Count();
    UE_LOG(LogTemp,Display,TEXT("Oasis survey sites=%d/%d rain=%.3f/%.3f climate=%.1f/%.1f species=%s volume_m3=%.1f"),
        Pools[0].Site,Pools[1].Site,Ground[Pools[0].Site].Rain,Ground[Pools[1].Site].Rain,
        Ground[Pools[0].Site].Temperature,Ground[Pools[1].Site].Temperature,Species.Name,Now.Reservoir.Stock());
    return true;
}

double FForest::Transfer(int I,double RequestM3)
{
    if(I<0||I>1||Pools[I].Site<0||!FMath::IsFinite(RequestM3))return 0.;
    auto& R=Now.Reservoir;
    const double Amount=FMath::Clamp(RequestM3,-FMath::Min(R.Held,FMath::Max(0.,Lakes.CapacityM3()-R.Water[I])),R.Water[I]);
    if(Amount==0.)return 0.;
    R.Water[I]-=Amount;R.Held+=Amount;
    const int Site=Pools[I].Site;
    const auto& Cell=Now.Cells[Site];
    if(Amount>0&&R.SeedType<0&&Cell.Cover()>=Rules.Fruit)R.SeedType=Cell.Dominant();
    if(Amount<0&&R.SeedType>=0&&R.Depth(I)>=Lakes.FullRootDepthM&&Cell.Cover()<Rules.Founder){
        Sow(Site,R.SeedType,false);
        R.SeedType=-1;
    }
    if(R.Held<=0)R.SeedType=-1;
    return Amount;
}

void FForest::ExchangeWater(FStand& Next) const
{
    for(int I=0;I<2;I++){
        const auto& GroundSite=Ground[Pools[I].Site];
        auto& R=Next.Reservoir;
        const double Before=R.Water[I];
        if(const auto& Patch=Now.Samples[I];Patch&&Before>0){
            auto& Shore=Next.Cells[Pools[I].Site];
            Shore.Detritus+=float(Patch->Mat*Primordial::PondRules.ShoreRecycling*Before/Lakes.CapacityM3());
        }
        const double Rain=GroundSite.Rain+(Next.Raining()?Rules.Irrigation:0.f);
        const double Loss=Lakes.DryLoss*FMath::Clamp((GroundSite.Temperature+10.)/30.,.3,2.);
        R.Water[I]=FMath::Clamp(Before+(Lakes.Runoff*Rain-Loss)*Lakes.CapacityM3(),0.,Lakes.CapacityM3());
        R.WeatherExchange+=R.Water[I]-Before;
    }
}
}

bool AGenesis::OpenLakes()
{
    if(!Gardening||!Forest||!Forest->FindLakes(*this)){
        GardenNotice=TEXT("No suitable lake and desert pair");return false;
    }
    GardenView=Botany::EView::Lake;
    AncestorSteps=0;WatchTrail=BookOpen=FastYears=false;
    Bank=WaterGesture=0;Crossing=LakeTime=GardenFraction=0.;
    GardenPaused=true;ReverseGarden=false;
    Clear();LakeCamera();Refresh();return true;
}

void AGenesis::LakeCamera()
{
    using namespace Botany;
    const auto& Pond=Forest->Pools[Bank];
    const double T=FMath::SmoothStep(0.,1.,Crossing);
    double Orbit=0.;
    if(Crossing>0.){
        Orbit=ReducedMotion?0.:FMath::SmoothStep(0.,.31,FMath::Min(T,1.-T));
        const auto Other=Forest->Pools[1-Bank].Centre;
        const auto Angle=FMath::Acos(FMath::Clamp(Pond.Centre|Other,-1.,1.));
        Axis=Pond.Centre.RotateAngleAxis(FMath::RadiansToDegrees(Angle)*FMath::SmoothStep(.31,.69,T),
            (Pond.Centre^Other).GetSafeNormal());
    }
    const auto& Near=Forest->Pools[T<.5?Bank:1-Bank];
    const auto Up=Near.Centre;
    const double Back=WatchTrail?Trail.WatchBackM:Lakes.CameraBackM;
    const double Height=WatchTrail?Trail.WatchHeightM:Lakes.CameraHeightM;
    if(Orbit<1.)Axis=(Up-Near.Along*(Back*(1.-Orbit)/Radius())).GetSafeNormal();
    const double Above=FMath::Max(FloorMetres,Near.RimM+Height-Sample(Axis,false).Height);
    Requested=Altitude=FMath::Exp(FMath::Lerp(FMath::Loge(Above),FMath::Loge(OrbitHeight()),Orbit));
    Heading=0;
    double Drop=Height+(BookOpen?Lakes.DepthM*2.:1.);
    if(WatchTrail){
        // Each scalloped bank has a different rise above the waterline.
        const auto TrailD=(Up-Near.Along*(Trail.ShoreM/Radius())).GetSafeNormal();
        Drop=Near.RimM+Height-Sample(TrailD,false).Height-Trail.AimHeightM;
    }
    PitchOffset=(1.-Orbit)*FMath::RadiansToDegrees(FMath::Atan2(WatchTrail?Back-Trail.ShoreM:Back,Drop))-BasePitch();
    const auto A=(Forest->Pools[Bank].Along*.78-Forest->Pools[Bank].Across*.55);
    const auto B=(Forest->Pools[1-Bank].Along*.78-Forest->Pools[1-Bank].Across*.55);
    Light=(Axis*.85+FMath::Lerp(A,B,T)).GetSafeNormal();
}

void AGenesis::LakeTick(double Seconds,bool Siphon,bool Pour,bool Travel)
{
    using namespace Botany;
    if(!Gardening||GardenView!=EView::Lake||!Forest)return;
    if(!GardenPaused)AncestorSteps=0;
    LakeTime+=Seconds;
    if(Travel)WatchTrail=false;
    const double Lead=Forest->TrailPosition(false,GardenFraction,ReverseGarden);
    if(Crossing==0.&&(Travel||(WatchTrail&&FMath::Abs(Lead-Bank)>.5)))Crossing=1.e-8;
    const int Gesture=Crossing>0.?0:int(Siphon)-int(Pour);
    if(Crossing>0.){
        Crossing+=Seconds/Lakes.TravelSeconds;
        if(Crossing>=1.||ReducedMotion){Bank=1-Bank;Crossing=0.;}
    }
    auto& R=Forest->Now.Reservoir;
    const bool Flow=Gesture>0?R.Water[Bank]>0.:Gesture<0&&R.Held>0.&&R.Water[Bank]<Lakes.CapacityM3();
    if(Flow){
        GardenPaused=true;ReverseGarden=false;
        if(Gesture!=WaterGesture)Forest->Remember();
        Forest->Transfer(Bank,Gesture*Seconds*Lakes.CapacityM3()/Lakes.SiphonSeconds);
    }
    WaterGesture=Flow?Gesture:0;
    GardenTick(Seconds);
    Refresh();
}

void AGenesis::DrawLakes(Illumination::FSheet& UI)
{
    using namespace Illumination;
    const auto& S=Forest->Now;
    const auto& R=S.Reservoir;
    const auto Cap=Botany::Lakes.CapacityM3();
    const float X=Theme.Margin,Y=Theme.Margin;
    UI.Card(X,Y,298,110,Aqua);
    UI.Icon(EGlyph::Wave,X+32,Y+30,27,Aqua);
    UI.Text(FString::Printf(TEXT("%s    /    YEAR %d"),*SolarWorlds[ActiveWorld].Name.ToUpper(),S.Age*Botany::Rules.YearsPerStep),X+57,Y+30,Theme.Caption,Aqua);
    UI.Text(Crossing>0.?TEXT("In transit"):Bank?TEXT("Desert basin"):TEXT("Lake basin"),X+20,Y+64,Theme.Head);
    UI.Bar(X+20,Y+92,258,R.Water[Bank]/Cap,Aqua);
    const float Right=UI.W-X-301;
    UI.Card(Right,Y,301,125,Gold);
    UI.Icon(EGlyph::Hand,Right+27,Y+25,22,Gold);
    UI.Text(FString::Printf(TEXT("Carrying  %.0f m³"),R.Held),Right+50,Y+25,Theme.Body,Gold);
    for(int I=0;I<2;I++){
        const float Top=Y+61+I*36;
        UI.Text(I?TEXT("Desert"):TEXT("Lake"),Right+19,Top,Theme.Small,I==Bank?Ivory:Slate);
        UI.Text(FString::Printf(TEXT("%.0f m³"),R.Water[I]),Right+167,Top,Theme.Small,Aqua,1);
        UI.Text(FString::Printf(TEXT("%.0f%% canopy"),100*S.Cells[Forest->Pools[I].Site].Cover()),Right+281,Top,Theme.Small,Ivory,1);
    }
    if(Forest->Corridor.Members){
        const auto& W=S.Wildlife;
        const auto Herd=Forest->TrailPosition(false,GardenFraction,ReverseGarden);
        const auto Pack=Forest->TrailPosition(true,GardenFraction,ReverseGarden);
        const float Left=UI.W*.5f-194;
        UI.Card(Left,Y,388,111,Gold);
        UI.Icon(EGlyph::Paw,Left+29,Y+27,22,Gold);
        const bool Thirsty=R.Depth(W.Home)<Botany::Trail.LeaveDepthM;
        FString News;
        if(!S.Herd.Count)News=TEXT("The herd has died out");
        else if(W.Moving){
            if(W.Herd==W.Home*Botany::Trail.MarchSteps)News=TEXT("Scouts found water and forage");
            else if(W.Pack==W.Home*Botany::Trail.MarchSteps)News=TEXT("Elk break away");
            else if(W.Herd==(1-W.Home)*Botany::Trail.MarchSteps)News=TEXT("Wolves closing in");
            else News=TEXT("Packs follow the tracks");
        }else if(Thirsty){
            if(W.Checked)News=FString::Printf(TEXT("Scouting   /   %d areas checked"),W.Checked);
            else News=TEXT("Thirsty herd");
        }else News=W.Home?TEXT("Grazing at the oasis"):TEXT("Grazing by the lake");
        UI.Text(News,Left+51,Y+27,Theme.Body,Ivory,0,322);
        const auto& Range=Biosphere::RangeRules;
        UI.Text(FString::Printf(TEXT("%d elk"),S.Herd.Count),Left+21,Y+60,Theme.Small,Gold);
        UI.Text(FString::Printf(TEXT("%d packs"),S.Herd.Count?Range.PackCount:0),Left+21,Y+85,Theme.Small,Slate);
        auto Track=[&](float Top,double T,FLinearColor Tint){
            UI.Line(Left+104,Top,Left+359,Top,FLinearColor(.17f,.27f,.34f),2);
            UI.Line(Left+104,Top,Left+104+255*T,Top,Tint,2);
            UI.Arc(Left+104+255*T,Top,5,0,360,Tint,5);
        };
        Track(Y+60,Herd,Gold);Track(Y+85,Pack,Slate);
        if(BookOpen){DrawPedigree(UI);return;}
        UI.Dock({{TEXT("Hold LMB"),TEXT("Siphon")},{TEXT("Hold RMB"),TEXT("Pour")},{TEXT("Space"),TEXT("Cross over")},
            {TEXT("M"),TEXT("Pond")},{TEXT("B"),TEXT("Book of Life")},{TEXT("C"),WatchTrail?TEXT("Wide"):TEXT("Follow elk")},{TEXT("P"),GardenPaused?TEXT("Grow"):TEXT("Pause")},
            {TEXT("J"),ReverseGarden?TEXT("Forward"):TEXT("Rewind")},{TEXT("F"),TEXT("Garden")}});
        return;
    }
    UI.Dock({{TEXT("Hold LMB"),TEXT("Siphon")},{TEXT("Hold RMB"),TEXT("Pour")},{TEXT("Space"),TEXT("Cross over")},
        {TEXT("M"),TEXT("Pond")},{TEXT("P"),GardenPaused?TEXT("Grow"):TEXT("Pause")},{TEXT("J"),ReverseGarden?TEXT("Forward"):TEXT("Rewind")},{TEXT("F"),TEXT("Garden")}});
}
