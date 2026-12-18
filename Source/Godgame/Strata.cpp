#include "Strata.h"
#include "Genesis.h"

namespace Strata
{
bool Validate(FString& Error)
{
    for(const auto* Item:Ores)if(!Biosphere::Matter::Validate(*Item,ESource::Mineral,Error))return false;
    for(const auto* Item:{&Regolith,&Hydrogen,&Helium,&Dust})
        if(!Biosphere::Matter::Validate(*Item,ESource::Mineral,Error))return false;
    if(Rules.OreBasePermille<0||Rules.OrePeakPermille<0||Rules.TraceBasePermille<0||Rules.TracePeakPermille<0||
       Rules.CloudKg<=0||Rules.ProbeDrillSeconds<=0||Rules.ProbeSecondsPerCell<=0||Rules.TraceValue<=0||Rules.TravelCostPerCell<0||
       Rules.CellM<=0||Rules.SeparationM<FMath::Sqrt(double(W*W+D*D))*Rules.CellM||
       Rules.OreBasePermille+Rules.OrePeakPermille+Rules.TraceBasePermille+Rules.TracePeakPermille>1000||
       Rules.RecoveryMin<=0||Rules.RecoveryMax>1000||Rules.RecoveryMax<Rules.RecoveryMin||
       Rules.OreRecoveryPermille<=0||Rules.OreRecoveryPermille>1000||Rules.OrePerRunKg<=0||Rules.MinRunKg<=0||
       Rules.HistorySteps<1||Rules.RockDensityMin<=0||Rules.RockDensityMax<Rules.RockDensityMin||
       Rules.SeamWidth<=0||Rules.PocketRadius<=0||Rules.CaveRadiusMin<=0||Rules.CaveRadiusMax<Rules.CaveRadiusMin){
        Error=TEXT("Strata.h: check cell spacing, density, grade, chambers, recovery and batch sizes");return false;
    }
    for(const auto* T:Traits)if(!T||!T->Product||!T->Property||!T->Trade){
        Error=TEXT("Strata.h: incomplete exotic study");return false;
    }
    return true;
}

static uint32 Scramble(uint32 V)
{
    V^=V>>16;V*=0x7feb352du;V^=V>>15;V*=0x846ca68bu;
    return V^(V>>16);
}
void FSection::Generate()
{
    const auto& B=Site->Body;
    // Body traits repeat at every landing. A separate stream bends the veins at this site.
    FRandomStream Metal(Scramble(B.Seed^0x61cd258u));
    Name=Roots[Metal.RandRange(0,UE_ARRAY_COUNT(Roots)-1)];
    const FString Ending=Endings[Metal.RandRange(0,UE_ARRAY_COUNT(Endings)-1)];
    if(Name.EndsWith(Ending.Left(1)))Name.LeftChopInline(1);
    Name+=Ending;
    Hue=Metal.FRand()*360;
    Density=Metal.RandRange(Rules.RockDensityMin,Rules.RockDensityMax);
    Recovery=Metal.RandRange(Rules.RecoveryMin,Rules.RecoveryMax);
    const int First=Metal.RandRange(0,UE_ARRAY_COUNT(Traits)-1);
    Uses[0]=B.Kind==EBody::Disc?&Gravity:B.Kind==EBody::Corona?&Flare:Traits[First];
    int Other=Metal.RandRange(0,UE_ARRAY_COUNT(Traits)-1);
    for(int N=0;N<UE_ARRAY_COUNT(Traits)&&
        (Traits[Other]==Uses[0]||!FCString::Strcmp(Traits[Other]->Trade,Uses[0]->Trade));N++)
        Other=(Other+1)%UE_ARRAY_COUNT(Traits);
    Uses[1]=Traits[Other];

    FRandomStream Field(Site->SiteSeed);
    const double SeamPhase=Field.FRand()*2*PI,Curve=Field.FRand()*2*PI;
    const double Roof=Field.FRandRange(Rules.RoofMin,Rules.RoofMax);
    const double Span=Field.FRandRange(Rules.CaveRadiusMin,Rules.CaveRadiusMax);
    const double Right=Field.FRand()>.5?1.:-1.;
    Cells.SetNum(Volume);
    for(int K=0;K<H;K++)for(int J=0;J<D;J++)for(int I=0;I<W;I++){
        const int N=At(I,J,K);
        auto& C=Cells[N];
        C.Grain=Scramble(uint32(N)^Site->SiteSeed);
        const double U=(I-W/2)*Right,V=J-D/2;
        const double Noise=double(C.Grain&255)/255.-.5;
        const double Bend=FMath::Sin(U*.46+Curve)+.6*FMath::Sin(V*.88+SeamPhase);
        const double Wave=FMath::Sin(K*.42+SeamPhase)-FMath::Sin(SeamPhase);
        const double A=FMath::Square((U+6.)/(1.55*Span))+FMath::Square((K-Roof-Bend*.5)/Span)+FMath::Square(V/(Span*1.1));
        const double B2=FMath::Square((U-7.)/(1.23*Span))+FMath::Square((K-Roof-4.-Bend*.5)/Span)+FMath::Square((V-1.)/Span);
        const bool Tunnel=FMath::Abs(U)<7.&&FMath::Abs(V-Bend)<1.65&&FMath::Abs(K-Roof-2.-U*.31-Bend*.5)<1.25;
        const bool Void=!B.Gas()&&K>1&&(FMath::Min(A,B2)<1.+Noise*.25||Tunnel);
        const bool Edge=B.Kind==EBody::Belt&&FMath::Square(U/(W*.49))+FMath::Square(V/(D*.6))
            +FMath::Square((K-H*.46)/(H*.48))>1.+Bend*.075+Noise*.11;
        C.Open=Void||Edge||Site->Removed.Contains(N);
        C.Mix={};
        if(Void||Edge)continue;
        const double Offset=B.Gas()?FMath::Sin(.43*U+.18*V+Curve)*2.-K*.32+4.:
            U-Wave*Rules.SeamSwing*.6+.38*V;
        const double Seam=1.-FMath::SmoothStep(0.,double(Rules.SeamWidth),FMath::Abs(Offset+Noise*.87));
        const double Branch=1.-FMath::SmoothStep(.1,1.7,FMath::Abs(K-11.+.26*U+.4*V+Bend));
        const double Grade=FMath::Max(Seam,Branch*.72)*(.56+.44*B.Richness);
        const double Pocket=FMath::Max(0.,1.-FMath::Abs(K-Roof-2.-Bend)/Rules.PocketRadius);
        const double Trace=FMath::Clamp(.64*Pocket+.31*Grade+.19*Noise+Rules.ThermalBoost*B.Heat,0.,1.);
        const int Kg=B.Gas()?Rules.CloudKg:FMath::RoundToInt(Density*FMath::Cube(Rules.CellM)*(1.+Noise*.12));
        const int Ore=FMath::RoundToInt(Kg*(Rules.OreBasePermille+Rules.OrePeakPermille*Grade)/1000.);
        const int Rare=FMath::RoundToInt(Kg*(Rules.TraceBasePermille+Rules.TracePeakPermille*Trace)/1000.);
        C.Mix={Kg-Ore-Rare,Ore,Rare};
    }
    Connect();
    X=W/2;Y=D/2;Z=0;
    while(Z<H-1&&Cells[Cursor()].Open)++Z;
    Notice=B.Gas()?TEXT("Remote collector ready"):TEXT("Surface access established");
}

// Reachability starts at the open sky. A roof separates an unbreached chamber from the drill.
template<class Fn> static void Neighbours(int N,Fn Visit)
{
    const int X=N%W,Y=N/W%D,Z=N/(W*D);
    if(X>0)Visit(N-1);
    if(X+1<W)Visit(N+1);
    if(Y>0)Visit(N-W);
    if(Y+1<D)Visit(N+W);
    if(Z>0)Visit(N-W*D);
    if(Z+1<H)Visit(N+W*D);
}
bool FSection::Exterior(int N) const
{
    return N<W*D||(Site->Body.Kind==EBody::Belt&&
        (N%W==0||N%W==W-1||N/W%D==0||N/W%D==D-1||N>=Volume-W*D));
}
void FSection::Connect()
{
    TArray<int> Queue;
    auto Touch=[&](int N,int Parent){
        auto& C=Cells[N];
        if(!C.Open||C.Reachable)return;
        C.Reachable=true;C.Parent=Parent;
        C.Distance=Parent==INDEX_NONE?1:Cells[Parent].Distance+1;Queue.Add(N);
    };
    for(auto& C:Cells)C.Reachable=false;
    for(int N=0;N<W*D;N++)Touch(N,INDEX_NONE);
    if(Site->Body.Kind==EBody::Belt){
        for(int N=W*D;N<Volume;N++)
            if(Exterior(N))Touch(N,INDEX_NONE);
    }
    for(int I=0;I<Queue.Num();I++){
        const int Prev=Queue[I];
        Neighbours(Prev,[&](int N){Touch(N,Prev);});
    }
}
bool FSection::Dispatch()
{
    // A probe follows the shortest air route to the best exposed face in this slice.
    // Equal scores keep the first cell in depth, then horizontal order.
    Route.Reset();ProbeTime=0;
    int Goal=INDEX_NONE,Parent=INDEX_NONE;
    int64 Best=MIN_int64;
    for(int K=0;K<H;K++)for(int I=0;I<W;I++){
        const int N=At(I,Y,K);
        if(!Exposed(N))continue;
        int Entry=INDEX_NONE;
        if(!Exterior(N))Neighbours(N,[&](int Next){
            if(Cells[Next].Reachable&&(Entry==INDEX_NONE||Cells[Next].Distance<Cells[Entry].Distance))Entry=Next;
        });
        const auto& Mix=Cells[N].Mix;
        const int Travel=Entry==INDEX_NONE?0:Cells[Entry].Distance;
        const int64 Score=Mix.Ore+Rules.TraceValue*Mix.Rare-Travel*Rules.TravelCostPerCell;
        if(Score>Best){Goal=N;Parent=Entry;Best=Score;}
    }
    if(Goal==INDEX_NONE){Notice=TEXT("No exposed faces in this slice");return false;}
    Route.Add(Goal);
    for(int N=Parent;N!=INDEX_NONE;N=Cells[N].Parent)Route.Add(N);
    X=Goal%W;Z=Goal/(W*D);
    Notice=FString::Printf(TEXT("Probe deployed    /    %d steps to face"),Route.Num());
    return true;
}

bool FSection::Exposed(int N) const
{
    if(!Cells.IsValidIndex(N)||Cells[N].Open)return false;
    bool Access=Exterior(N);
    Neighbours(N,[&](int Other){Access|=Cells[Other].Reachable;});
    return Access;
}
void FSection::UpdateDepth(int Cell)
{
    const int Column=Cell%(W*D);
    int Level=0;
    while(Level<H&&Cells[Column+W*D*Level].Open)++Level;
    Site->Depth[Column]=Level;
}
void FSection::Record(int Cell)
{
    if(Site->History.Num()==Rules.HistorySteps)Site->History.RemoveAt(0);
    Site->History.Add({Cell,Site->Stock});
}
bool FSection::Extract()
{
    const int N=Cursor();
    if(!Exposed(N)){
        Notice=Cells[N].Open?TEXT("Already open"):TEXT("Reach this seam from an open face");return false;
    }
    Record(N);
    auto& Cell=Cells[N];
    Site->Stock.Feed+=Cell.Mix;
    Site->Removed.Add(N);Cell.Open=true;
    UpdateDepth(N);Connect();
    Notice=FString::Printf(TEXT("+%lld kg    /    %s"),Cell.Mix.Total(),Site->Body.Gas()?TEXT("captured"):TEXT("excavated"));
    while(Z<H-1&&Cells[Cursor()].Open)++Z;
    return true;
}
bool FSection::Sort()
{
    auto& S=Site->Stock;
    if(!S.Feed.Total()){Notice=TEXT("Collect a batch before sorting");return false;}
    Record(INDEX_NONE);
    FBlend Product{S.Feed.Host,S.Feed.Ore*Rules.OreRecoveryPermille/1000,S.Feed.Rare*Recovery/1000};
    S.Waste+=S.Feed.Total()-Product.Total();S.Sorted+=Product;S.Feed={};
    Notice=FString::Printf(TEXT("Recovered %lld kg of %s"),Product.Rare,*Name);
    return true;
}
bool FSection::Fabricate()
{
    auto& S=Site->Stock;
    const int Need=Rules.MinRunKg;
    if(S.Sorted.Rare<Need||S.Sorted.Ore<Rules.OrePerRunKg){
        Notice=FString::Printf(TEXT("Needs %d kg ore + %d kg exotic"),Rules.OrePerRunKg,Need);return false;
    }
    Record(INDEX_NONE);
    S.Sorted.Rare-=Need;S.Sorted.Ore-=Rules.OrePerRunKg;
    S.Made[Process]+=Need+Rules.OrePerRunKg;
    Notice=FString::Printf(TEXT("%s    /    +%d kg"),Uses[Process]->Product,Need+Rules.OrePerRunKg);
    return true;
}
bool FSection::Undo()
{
    if(Site->History.IsEmpty()){Notice=TEXT("No earlier action at this site");return false;}
    const auto Step=Site->History.Pop();
    Site->Stock=Step.Previous;
    if(Step.Cell>=0){
        X=Step.Cell%W;Y=Step.Cell/W%D;Z=Step.Cell/(W*D);
        Site->Removed.Remove(Step.Cell);Cells[Step.Cell].Open=false;
        UpdateDepth(Step.Cell);Connect();
    }
    Notice=TEXT("Last action reversed");
    return true;
}
}

namespace Strata
{
double FWork::Cut(FVector Point,double Radius) const
{
    const auto Delta=(Point-Normal)*Radius;
    if(Delta.SizeSquared()>FMath::Square(Rules.SeparationM*.5))return 0;
    const double X=(Delta|Across)/Rules.CellM+W/2,Y=(Delta|Along)/Rules.CellM+D/2;
    if(X<=-1||Y<=-1||X>=W||Y>=D)return 0;
    const int I=FMath::FloorToInt(X),J=FMath::FloorToInt(Y);
    auto At=[&](int U,int V){return U>=0&&U<W&&V>=0&&V<D?double(Depth[V*W+U]):0.;};
    return Rules.CellM*FMath::BiLerp(At(I,J),At(I+1,J),At(I,J+1),At(I+1,J+1),X-I,Y-J);
}
double FSurvey::SurfaceCut(int Seed,FVector Point,double Radius) const
{
    double Max=0.;
    for(const auto& Site:Visited){
        if(Site->Body.Kind==EBody::Ground&&Site->Body.Seed==uint32(Seed)&&!Site->Removed.IsEmpty())
            Max=FMath::Max(Max,Site->Cut(Point,Radius));
    }
    return Max;
}

bool FSurvey::Open(AGenesis& P,EBody Kind)
{
    if(!P.SolarWorlds.IsValidIndex(P.ActiveWorld)||P.InSystem||P.Inspect>=0)return false;
    const auto& Planet=P.SolarWorlds[P.ActiveWorld];
    if(!Active()){
        Landing=P.Axis;
        if(P.Plot&&P.Altitude<=Biosphere::Web.ActiveHeightM){
            auto& Plot=*P.Plot;
            const int Slot=Plot.Selected;
            if(Plot.Materials.IsValidIndex(Slot)&&Plot.Materials[Slot]->Source==ESource::Mineral){
                auto Local=Plot.Survey(Slot,P.Axis*(P.Radius()+P.Here.SurfaceHeight()));
                if(Local.Nearest>=0)Landing=Plot.Deposits[Local.Nearest].Base.GetSafeNormal();
            }
        }
    }
    FBody B;
    B.Kind=Kind;
    switch(Kind){
    case EBody::Ground:{
        const auto Soil=P.Sample(Landing);
        B.Name=Planet.Name;
        B.Seed=uint32(P.Seed);
        B.Heat=P.States[P.ActiveWorld].Activity;
        B.Richness=Soil.Vein;
        B.Ore=&Soil.Habitat().Mineral;
        B.Host=Soil.Ice>Biosphere::MaxIce?&Frost:&Stone;
        break;
    }
    case EBody::Moon:{
        if(!Planet.Moons.Num())return false;
        MoonIndex%=Planet.Moons.Num();
        const auto& Moon=Planet.Moons[MoonIndex];
        B.Index=MoonIndex;B.Name=Moon.Name;
        B.Seed=Aurum::MoonSeed(P.OriginSeed,Planet.SeedOffset,Moon.Name);
        B.Ore=Ores[Scramble(B.Seed)%UE_ARRAY_COUNT(Ores)];
        B.Host=&Regolith;B.Richness=FMath::Min(1.,Moon.RadiusRatio*3.);
        break;
    }
    case EBody::Belt:{
        if(P.BeltCount<=0)return false;
        BeltIndex%=P.BeltCount;
        auto Stream=Aurum::BeltStream(P.OriginSeed);
        for(int I=0;I<BeltIndex;I++)Aurum::FBeltRock(Stream,P.BeltInnerAU,P.BeltOuterAU);
        const Aurum::FBeltRock Rock(Stream,P.BeltInnerAU,P.BeltOuterAU);
        B.Seed=uint32(Stream.GetCurrentSeed());
        B.OrbitAU=Rock.PositionAU(P.SystemDays,P.StarMassSolar);
        B.Index=BeltIndex;B.Name=FString::Printf(TEXT("Belt %04d   /   %.3f AU"),BeltIndex+1,Rock.A);
        B.Ore=Ores[Scramble(B.Seed)%UE_ARRAY_COUNT(Ores)];
        B.Host=&Regolith;B.Richness=Rock.Tone;B.Heat=1.-Rock.Tone;
        break;
    }
    case EBody::Corona:
        B.Seed=Scramble(P.OriginSeed^0x369e5u);B.Name=TEXT("Aurum   /   Corona");
        B.Host=&Hydrogen;B.Ore=&Helium;B.Richness=1;B.Heat=1;
        break;
    case EBody::Disc:
        B.Seed=Scramble(P.OriginSeed^0xc901bu);B.Name=TEXT("Black hole   /   What-if");
        B.Host=&Dust;B.Ore=&NickelIron;B.Richness=1;B.Heat=1;
        break;
    }
    Section=FSection();
    for(const auto& Site:Visited){
        if(Site->Body.Kind!=Kind||Site->Body.Seed!=B.Seed||Site->Body.Index!=B.Index)continue;
        if(Kind==EBody::Ground&&FVector::Dist(Site->Normal,Landing)*P.Radius()>Rules.SeparationM)continue;
        Section.Site=Site;
        Site->Body.OrbitAU=B.OrbitAU;
        break;
    }
    if(!Section.Site){
        Section.Site=MakeShared<FWork>();
        auto& S=*Section.Site;
        S.Body=B;
        S.Normal=Landing;
        S.Across=(S.Normal^FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
        S.Along=S.Normal^S.Across;
        S.Depth.SetNumZeroed(W*D);
        S.SiteSeed=Scramble(B.Seed^(Kind==EBody::Ground?GetTypeHash(FIntVector(Landing*P.Radius())):0u));
    }
    Section.Generate();
    return true;
}

void FSurvey::Fly(double Seconds)
{
    auto& F=Section;
    if(F.Route.IsEmpty())return;
    F.ProbeTime+=Seconds;
    const double Period=Rules.ProbeDrillSeconds+Rules.ProbeSecondsPerCell*F.Route.Num();
    if(F.ProbeTime<Period)return;
    const double Remainder=F.ProbeTime-Period;
    if(F.Route[0]!=F.Cursor()){F.Route.Reset();return;}
    if(Excavate(F.Cursor())&&F.Dispatch())F.ProbeTime=Remainder;
}

bool FSurvey::Excavate(int Cell)
{
    auto& F=Section;
    if(!Active()||!F.Cells.IsValidIndex(Cell))return false;
    F.Route.Reset();
    F.Aim(Cell);
    if(!F.Extract())return false;
    Visited.AddUnique(F.Site);
    Dirty|=F.Site->Body.Kind==EBody::Ground;
    return true;
}
bool FSurvey::Act(FKey Key)
{
    auto& F=Section;
    if(!Active())return false;
    if(Key==EKeys::A){
        if(F.Route.IsEmpty())return F.Dispatch();
        F.Route.Reset();F.Notice=TEXT("Probe recalled");return true;
    }
    if(Key==EKeys::SpaceBar)return F.Sort();
    if(Key==EKeys::F)return F.Fabricate();
    if(Key==EKeys::R){F.Process=1-F.Process;return true;}
    F.Route.Reset();
    if(Key==EKeys::Enter)return Excavate(F.Cursor());
    if(Key==EKeys::J){
        const bool Edit=F.Site->History.Num()&&F.Site->History.Last().Cell>=0;
        if(!F.Undo())return false;
        if(Edit){
            if(F.Site->Removed.IsEmpty())Visited.Remove(F.Site);
            Dirty|=F.Site->Body.Kind==EBody::Ground;
        }
        return true;
    }
    if(Key==EKeys::Left||Key==EKeys::Right)F.X=FMath::Clamp(F.X+(Key==EKeys::Left?-1:1),0,W-1);
    else if(Key==EKeys::Up||Key==EKeys::Down)F.Z=FMath::Clamp(F.Z+(Key==EKeys::Up?-1:1),0,H-1);
    else if(Key==EKeys::Z||Key==EKeys::X)F.Y=(F.Y+D+(Key==EKeys::Z?-1:1))%D;
    else return false;
    return true;
}
}


void AGenesis::CloseMine()
{
    Mines.Section=Strata::FSection();
    if(!Mines.Dirty)return;
    Mines.Dirty=false;
    const auto Previous=Plot;
    Clear();Refresh();
    if(!Previous||!Plot)return;
    // Keep the patch's living residents and depleted sources across the mesh rebuild.
    // History starts anew because some plant and deposit indices no longer exist.
    auto& Field=*Plot;
    auto& Now=Field.Now;
    auto Residents=Previous->Now;
    for(auto& Animal:Residents.Animals){
        const FVector D=Animal.Position.GetSafeNormal();
        Animal.Position=D*(Radius()+Sample(D).SurfaceHeight());
    }
    for(int I=0;I<Previous->Plants.Num();I++){
        const auto& Plant=Previous->Plants[I];
        const int J=Field.Plants.IndexOfByPredicate([&](const auto& Item){return Item.Base==Plant.Base;});
        if(J>=0)Now.Herbs[J]=Residents.Herbs[I];
        else Residents.Litter+=Residents.Herbs[I].Food;
    }
    for(int I=0;I<Previous->Deposits.Num();I++){
        const auto& Source=Previous->Deposits[I];
        if(Residents.Remaining[I]==Source.Capacity)continue;
        const int J=Field.Deposits.IndexOfByPredicate([&](const auto& Item){return Item.Base==Source.Base&&Item.Item==Source.Item;});
        if(J>=0)Now.Remaining[J]=Residents.Remaining[I];
    }
    for(int I=0;I<Previous->Materials.Num();I++){
        const int J=Field.Materials.IndexOfByKey(Previous->Materials[I]);
        if(J>=0)Now.Samples[J]=Residents.Samples[I];
    }
    Residents.Herbs=MoveTemp(Now.Herbs);
    Residents.Remaining=MoveTemp(Now.Remaining);
    Residents.Samples=MoveTemp(Now.Samples);
    Now=MoveTemp(Residents);
    Field.Dirty=true;
    UpdateEcology();
}

void AGenesis::TickMine(APlayerController& PC,float Dt)
{
    using Strata::EBody;
    auto Key=[&](FKey K){return UIPressed(PC,K);};
    if(Key(EKeys::Escape)||Key(EKeys::M)){
        if(VisitSite)VisitSite->Chart=false;
        else CloseMine();
        return;
    }
    if(CleanView)return;
    auto& F=Mines.Section;
    auto Body=F.Site->Body.Kind;
    if(!VisitSite&&Key(EKeys::C)){
        if(Body==EBody::Disc){
            CloseMine();TravelTo(EBody::Ground,true);
        }else Mines.Open(*this,EBody(int(Body)+1));
        return;
    }
    if(!VisitSite&&Key(EKeys::N)&&(Body==EBody::Moon||Body==EBody::Belt)){
        if(Body==EBody::Belt)++Mines.BeltIndex;
        else ++Mines.MoonIndex;
        Mines.Open(*this,Body);return;
    }
    if(HUDTargets.Pressed==EKeys::Enter&&HUDTargets.HoverOrbit>=0&&HUDTargets.HoverOrbit<Strata::Volume){
        const int N=HUDTargets.HoverOrbit;
        F.Aim(N);
    }
    for(auto K:{EKeys::A,EKeys::Enter,EKeys::J,EKeys::SpaceBar,EKeys::R,EKeys::F,EKeys::Z,EKeys::X,
        EKeys::Left,EKeys::Right,EKeys::Up,EKeys::Down}){
        if(Key(K)){Mines.Act(K);return;}
    }
    Mines.Fly(FMath::Min(.2f,Dt));
}
