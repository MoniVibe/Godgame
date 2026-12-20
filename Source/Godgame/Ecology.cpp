#include "Ecology.h"
#include "AirVision.h"
#include "SurfStep.h"
#include "HabitatSteps.h"
#include "Genesis.h"
#include "Hearth.h"
#include "Illumination.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Engine.h"

namespace Biosphere
{
int FCommunity::Hunters() const
{
    int N=0;
    for(const auto& A:Animals)N+=A.Hunter;
    return N;
}
double FCommunity::Forage() const
{
    double Total=0;
    for(const auto& H:Herbs)Total+=H.Food;
    return Total;
}
double FCommunity::Stock() const
{
    double Total=Soil+Litter+Forage()+PickedFood;
    for(const auto& R:Scraps)Total+=R.Food;
    for(const auto& Bed:Gardens)Total+=Bed.Reserve;
    for(const auto& A:Animals)Total+=A.Energy;
    return Total;
}
void FPlot::Start(const AGenesis& P)
{
    Centre=P.Axis*(P.Radius()+P.Here.SurfaceHeight());
    // Tile creation order can vary after a return flight. Sort by geographic
    // address before assigning IDs and resolving competing bites.
    TArray<uint64> Keys;
    P.Tiles.GetKeys(Keys);
    Keys.Sort();
    for(uint64 K:Keys){
        if(!(K&(1ull<<60)))continue;
        const auto& Tile=P.Tiles[K];
        const bool Woodland=!Tile.Deposits.IsEmpty()&&Tile.Deposits[0].Item->Source==Matter::ESource::Tree;
        for(const auto& B:Tile.Blocks){
            if(FVector::DistSquared(B.Center,Centre)>=FMath::Square(RadiusM+2.))continue;
            const int Block=Blocks.Add(B);
            if(Woodland)TreeBlocks.Add(Block);
        }
        for(const auto& Deposit:Tile.Deposits){
            if(FVector::DistSquared(Deposit.Base,Centre)>FMath::Square(RadiusM))continue;
            Deposits.Add(Deposit);
            Now.Remaining.Add(Deposit.Capacity);
        }
        for(const auto& Plant:Tile.Plants){
            if(FVector::DistSquared(Plant.Base,Centre)>FMath::Square(RadiusM))continue;
            Plants.Add(Plant);
            Now.Herbs.Add({Web.InitialFood*float(.6+.4*Plant.Rain),Plant.Rain});
        }
        if(OnTrail||Now.Animals.Num()>=Web.MaxHares)continue;
        for(const auto& D:Tile.Sightings){
            const auto S=P.Sample(D);
            const FVector Point=D*(P.Radius()+S.Height);
            if(FVector::DistSquared(Point,Centre)>FMath::Square(RadiusM)||!S.Habitat().Animal)continue;
            const auto Forward=(D^FVector(.35,.8,.21)).GetSafeNormal().RotateAngleAxis(Now.NextId*137.508,D);
            Now.Animals.Add({Point,Forward,S.Zone,false,Web.HareStart,0,Web.MatureSeconds,0,Now.NextId++});
            if(Now.Animals.Num()>=Web.MaxHares)break;
        }
    }
    // Predators occupy a subset of the same validated clearings, with
    // numbers constrained by prey density. Never manufacture food or hares.
    const int Foxes=FMath::Min(Web.MaxFoxes,Now.Animals.Num()/Web.PreyPerFox);
    for(int I=0;I<Foxes;I++){
        auto& A=Now.Animals[(2*I+1)*Now.Animals.Num()/(2*Foxes)];
        A.Hunter=true;A.Energy=Web.FoxStart;
    }
    // Only sunlit continental shelves can support this community. Collect
    // sites before assigning consumers so isolated dry banks stay empty.
    if(P.ActiveWorld>=0&&FMath::Abs(P.Here.Height)<Web.NurseryDepthM&&
       P.States[P.ActiveWorld].Humidity>0&&FMath::IsWithinInclusive(P.LocalTemperature(P.ActiveWorld,P.Axis.Z,0.),MinGrowingC,MaxGrowingC)){
        FRandomStream Stream(P.Seed);
        FVector X,Y;
        P.Axis.FindBestAxisVectors(X,Y);
        TArray<FSeedling> Wet,Bank;
        for(int I=0;I<Web.ShoalAttempts;++I){
            const FVector Forward=X.RotateAngleAxis(360.*Stream.FRand(),P.Axis);
            const auto D=(Centre+Forward*(RadiusM*Stream.FRand())).GetSafeNormal();
            const auto Site=P.Sample(D);
            if(FMath::Abs(Site.Height)>Web.NurseryDepthM)continue;
            const bool Water=Site.Zone==EZone::Ocean&&Site.Height<0;
            if(!Water&&!Site.Habitat().Animal)continue;
            const float Depth=Water?FMath::Min(Web.SwimDepthM,float(-Site.Height*.5)):0;
            const auto Point=D*(P.Radius()+Site.SurfaceHeight()-Depth);
            if(FVector::DistSquared(Point,Centre)>FMath::Square(RadiusM))continue;
            (Water?Wet:Bank).Add({Point,Forward,EZone::Coast,1.f,.4f,Depth});
        }
        auto Spawn=[&](const FSeedling& Site,ELocomotion Mode,int Index){
            const bool Hunt=Index%(Web.PreyPerFox+1)==0;
            FAnimal Animal{Site.Base,Site.Forward,Site.Zone,Hunt,Hunt?Web.FoxStart:Web.HareStart,
                0,Web.MatureSeconds,0,Now.NextId++,{},Mode};
            Animal.DepthM=Site.DepthM;
            Now.Animals.Add(Animal);
        };
        if(Wet.Num()>=Web.PreyPerFox+1){
            const int Fish=FMath::Min(Web.ShoalSize,Wet.Num()/2);
            for(int I=0;I<Fish;I++)Spawn(Wet[I],ELocomotion::Swimmer,I);
            for(int I=Fish;I<Wet.Num();I++){
                Plants.Add(Wet[I]);
                Now.Herbs.Add({Web.InitialFood,1.f});
            }
            for(int I=0;I<FMath::Min(Web.Newts,Bank.Num());I++)
                Spawn(Bank[I],ELocomotion::Amphibian,I);
        }
    }
    // Look for a viable lip above open space. Keep the site on the plot,
    // and only a byte-sized address on each occupant.
    if(P.ActiveWorld>=0&&P.Here.Habitat().Animal&&Plants.Num()>0){
        FVector East,North;
        P.Axis.FindBestAxisVectors(East,North);
        for(int I=0;I<FlightLaw.ProbeCount&&Ledges.Num()<FlightLaw.MaxPairs;I++){
            const auto Offset=East.RotateAngleAxis(I*137.508,P.Axis);
            const auto D=(Centre+Offset*(RadiusM*.7*FMath::Sqrt(double(I)/FlightLaw.ProbeCount))).GetSafeNormal();
            const auto Site=P.Sample(D);
            if(!Site.Habitat().Animal)continue;
            const auto Base=D*(P.Radius()+Site.SurfaceHeight());
            if(FVector::DistSquared(Base,Centre)>FMath::Square(RadiusM-FlightLaw.ProbeM)||
               Ledges.ContainsByPredicate([&](const FLedge& L){return FVector::DistSquared(Base,L.Base-L.Base.GetSafeNormal()*FlightLaw.OutcropM)<FMath::Square(FlightLaw.SpacingM);})||
               Plants.ContainsByPredicate([&](const FSeedling& Plant){return FVector::DistSquared(Base,Plant.Base)<FMath::Square(2.5);})||
               Now.Animals.ContainsByPredicate([&](const FAnimal& Other){return FVector::DistSquared(Base,Other.Position)<FMath::Square(1.6);})||
               Blocks.ContainsByPredicate([&](const FSphere& B){return FVector::DistSquared(Base,B.Center)<FMath::Square(1.+B.W);}))continue;
            for(const FVector& Out:{East,-East,North,-North}){
                const double Drop=Site.SurfaceHeight()-P.Sample((Base+Out*FlightLaw.ProbeM).GetSafeNormal()).SurfaceHeight();
                if(Drop<FlightLaw.MinDropM)continue;
                const auto Lip=Base+D*FlightLaw.OutcropM;
                const uint8 Slot=uint8(Ledges.Add({Lip,Out,Drop}));
                Blocks.Add(FSphere(Base,1.32));
                const bool Hunt=Slot==FlightLaw.MaxPairs-1;
                Now.Animals.Add({Lip+D*FlightLaw.LandingM,Out,Site.Zone,Hunt,Hunt?Web.FoxStart:Web.HareStart,
                    0,Web.MatureSeconds,0,Now.NextId++,{},ELocomotion::Flyer,Slot});
                break;
            }
        }
    }
    for(const auto& Plant:Plants)Materials.AddUnique(Rule(Plant.Zone).Food);
    for(const auto& Deposit:Deposits)Materials.AddUnique(Deposit.Item);
    Now.Samples.SetNumZeroed(Materials.Num());
    if(Plants.ContainsByPredicate([](const FSeedling& Plant){return Plant.DepthM>0;}))
        SeaFruit=Materials.IndexOfByKey(&Matter::SeaBerries);
    Now.Soil=Plants.Num()*Web.InitialSoil;
    Now.Litter=Plants.Num()*Web.InitialLitter;
}

// A nursery grows on a real submerged plant. Keep only the host index
// in snapshots. The existing field notebook owns all harvested material.
int FPlot::ReefSite(const FVector& From) const
{
    int Slot=INDEX_NONE;
    double Best=FMath::Square(Reef.RangeM);
    for(int I=0;I<Plants.Num();I++){
        if(Plants[I].DepthM<=0)continue;
        const double D=FVector::DistSquared(Plants[I].Base,From);
        if(D>=Best)continue;
        if(Now.Gardens.ContainsByPredicate([&](const FGarden& Bed){
            return FVector::DistSquared(Plants[I].Base,Plants[Bed.Anchor].Base)<FMath::Square(Reef.SpacingM);
        }))continue;
        Best=D;Slot=I;
    }
    return Slot;
}

bool FPlot::Tend(EReefAction Action,const FVector& From)
{
    if(SeaFruit==INDEX_NONE)return false;
    if(Action==EReefAction::Gather)return Gather(SeaFruit,From);
    auto& S=Now;
    if(Action==EReefAction::Plant){
        if(S.Samples[SeaFruit]<Reef.Samples||S.Gardens.Num()>=Reef.MaxGardens)return false;
        const int Anchor=ReefSite(From);
        if(Anchor==INDEX_NONE)return false;
        Remember();
        const float Seed=Reef.Samples*Matter::FoodUnitsPerSample;
        S.Samples[SeaFruit]-=Reef.Samples;
        S.PickedFood-=Seed;
        S.Gardens.Add({Anchor,Seed});
        return true;
    }
    int Choice=INDEX_NONE;
    double Best=DBL_MAX;
    for(int I=0;I<S.Gardens.Num();I++){
        if(S.Gardens[I].Reserve<Reef.Capacity)continue;
        const double D=FVector::DistSquared(From,Plants[S.Gardens[I].Anchor].Base);
        if(D<Best){Best=D;Choice=I;}
    }
    if(Choice==INDEX_NONE)return false;
    auto& Bed=S.Gardens[Choice];
    const auto Origin=Plants[Bed.Anchor].Base;
    auto Missing=[&](int I){
        return Plants[I].DepthM>0&&FVector::DistSquared(Origin,Plants[I].Base)<FMath::Square(Reef.PulseM)?
            FMath::Max(0.f,1.f-S.Herbs[I].Food):0.f;
    };
    double Want=0;
    for(int I=0;I<Plants.Num();I++)Want+=Missing(I);
    if(Want<=0)return false;
    Remember();
    const double Fraction=FMath::Min(1.,Reef.Release/Want);
    for(int I=0;I<Plants.Num();I++){
        const float Feed=float(Missing(I)*Fraction);
        S.Herbs[I].Food+=Feed;
        Bed.Reserve-=Feed;
    }
    Bed.Flash=Reef.FlashS;
    return true;
}

void FPlot::CycleWeather()
{
    Now.Weather=Now.Weather==EWeather::Local?EWeather::Drought:
        Now.Weather==EWeather::Drought?EWeather::Rain:EWeather::Local;
}
void FPlot::Rewind()
{
    if(Count==0)return;
    Head=(Head+HistoryLimit-1)%HistoryLimit;
    Now=History[Head];Count--;Dirty=true;
}

FReading FPlot::Survey(int Material,const FVector& From) const
{
    FReading Result;
    if(!Materials.IsValidIndex(Material))return Result;
    const auto* Item=Materials[Material];
    auto Include=[&](int Index,int Count,const FVector& Base){
        ++Result.Sites;
        Result.Available+=Count;
        const double Distance=FVector::Dist(From,Base);
        if(Count>0&&Distance<Result.DistanceM){
            Result.DistanceM=Distance;
            Result.Nearest=Index;
        }
    };
    if(Item->Source==Matter::ESource::Plant){
        for(int I=0;I<Plants.Num();++I)
            if(Rule(Plants[I].Zone).Food==Item)
                Include(I,FMath::FloorToInt(Now.Herbs[I].Food/Matter::FoodUnitsPerSample),Plants[I].Base);
    }else{
        for(int I=0;I<Deposits.Num();++I)
            if(Deposits[I].Item==Item)Include(I,Now.Remaining[I],Deposits[I].Base);
    }
    return Result;
}

bool FPlot::Gather(int Material,const FVector& From)
{
    const int Source=Survey(Material,From).Nearest;
    if(Source==INDEX_NONE)return false;
    Remember();
    if(Materials[Material]->Source==Matter::ESource::Plant){
        Now.Herbs[Source].Food-=Matter::FoodUnitsPerSample;
        Now.PickedFood+=Matter::FoodUnitsPerSample;
    }else --Now.Remaining[Source];
    ++Now.Samples[Material];
    return true;
}

bool FPlot::Push(uint32 Id,FVector Impulse)
{
    const auto* A=Now.Animals.FindByPredicate([&](const auto& X){return X.Id==Id&&X.Aquatic();});
    if(!A||Impulse.ContainsNaN())return false;
    if(!Impulse.IsNearlyZero())Now.Injuries.FindOrAdd(Id).Trauma.Startle(LocalPoint(Centre+Impulse),Impulse.Size()/SwimLaw.MaxDriftMps);
    auto& M=Now.Motion.FindOrAdd(Id);
    const double Mass=FMath::Max(.35,Rig(*A).Length*FMath::Square(Rig(*A).Beam*A->BuildScale()));
    M.Drift=(M.Drift+FVector::VectorPlaneProject(Impulse,Centre.GetSafeNormal())/Mass).GetClampedToMaxSize(SwimLaw.MaxDriftMps);
    return true;
}

void FPlot::CycleCourse(int Seed)
{
    Remember();
    Now.CourseIndex=(Now.CourseIndex+2)%(int(UE_ARRAY_COUNT(Courses))+1)-1;
    Now.Lineage=Now.CourseIndex==INDEX_NONE?FAxialRig{}:Descend(Courses[Now.CourseIndex],Seed,false).Last();
}

void FPlot::Remember()
{
    if(!HistoryLimit){
        // Fix the ring length for its lifetime. Allow for births in small plots.
        const int64 CoastBytes=SeaFruit==INDEX_NONE?0:
            (Web.MaxHares+Web.MaxFoxes)*(sizeof(FSurfMotion)+sizeof(FSignal)*2+sizeof(FRemains)+sizeof(FInjury)+Fluid.MaxWounds*sizeof(FLesion)+96)+Fluid.MaxTraces*sizeof(FStain);
        const int64 Bytes=sizeof(FCommunity)+CoastBytes+sizeof(FAnimal)*FMath::Max(Now.Animals.Num(),Web.MaxHares+Web.MaxFoxes)
            +sizeof(FHerb)*Now.Herbs.Num()+sizeof(int)*(Now.Remaining.Num()+Now.Samples.Num());
        HistoryLimit=FMath::Clamp(int(Web.RewindBytes/Bytes),1,Web.HistorySteps);
    }
    if(History.Num()<=Head)History.Add(Now);
    else History[Head]=Now;
    Head=(Head+1)%HistoryLimit;
    Count=FMath::Min(HistoryLimit,Count+1);
    Dirty=true;
}

// A temporary broad phase for the current tick only. Cell distance is a
// lower bound on 3D distance. Exact contact, eligibility and ties still use
// live positions and original slot order, including changes earlier this tick.
struct FPlotIndex
{
    struct FHeads { int Animals=-1,Plants=-1; };
    TArray<FHeads,TInlineAllocator<196>> Heads;
    TArray<int,TInlineAllocator<256>> Next,Food;
    FVector Origin,X,Y;
    int Side;
    explicit FPlotIndex(const FPlot& Field):Origin(Field.Centre)
    {
        Origin.GetSafeNormal().FindBestAxisVectors(X,Y);
        Side=FMath::Max(1,FMath::CeilToInt(2.*Field.RadiusM/Web.CellM));
        Heads.SetNum(Side*Side);
        Next.Reserve(Field.Now.Animals.Num()*2);
        for(const auto& A:Field.Now.Animals)Add(A.Position);
        Food.Reserve(Field.Plants.Num());
        for(const auto& Plant:Field.Plants){
            int& Start=Heads[Cell(Plant.Base)].Plants;
            Start=Food.Add(Start);
        }
    }
    int Cell(FVector P)const
    {
        auto Axis=[&](FVector V){return FMath::Clamp(FMath::FloorToInt(((P-Origin)|V)/Web.CellM+Side*.5),0,Side-1);};
        return Axis(X)+Side*Axis(Y);
    }
    void Add(FVector P){
        int& Start=Heads[Cell(P)].Animals;
        Start=Next.Add(Start);
    }
    void Shift(int I,FVector Old,FVector New){
        const int From=Cell(Old),To=Cell(New);
        if(From==To)return;
        int* Link=&Heads[From].Animals;
        while(*Link!=I)Link=&Next[*Link];
        *Link=Next[I];
        Next[I]=Heads[To].Animals;
        Heads[To].Animals=I;
    }
    template<bool Plants,class Test>
    int Nearest(FVector P,double& Best,Test Candidate)const{
        const int Start=Cell(P),CX=Start%Side,CY=Start/Side;
        int Result=-1;
        auto Visit=[&](int U,int V){
            if(U<0||U>=Side||V<0||V>=Side)return;
            const auto& H=Heads[U+Side*V];
            for(int J=Plants?H.Plants:H.Animals;J>=0;J=Plants?Food[J]:Next[J]){
                const FVector* At=Candidate(J);
                if(!At)continue;
                const double D=FVector::DistSquared(P,*At);
                if(D<Best||(D==Best&&J<Result)){Best=D;Result=J;}
            }
        };
        Visit(CX,CY);
        for(int R=1;R<Side&&Best>=FMath::Square((R-1)*Web.CellM);R++){
            for(int U=CX-R;U<=CX+R;U++){Visit(U,CY-R);Visit(U,CY+R);}
            for(int V=CY-R+1;V<CY+R;V++){Visit(CX-R,V);Visit(CX+R,V);}
        }
        return Result;
    }
};

void FPlot::Advance(const AGenesis& P)
{
    Remember();
    auto& S=Now;
    S.Ticks++;
    const float Dt=Web.StepSeconds;
    const auto Up=Centre.GetSafeNormal();
    const float Sun=FMath::Clamp(float((P.Light|Up)*1.6),.08f,1.f);
    float Storm=0;
    if(P.States.IsValidIndex(P.ActiveWorld)){
        const auto& Air=P.States[P.ActiveWorld];
        Storm=Air.Storm*(1.-FMath::SmoothStep(.2,1.,FVector::Dist(Air.Front,Up)*P.RadiusKm/P.FrontRadiusKm));
    }
    const double Released=S.Litter*Web.Rot*Dt;
    S.Litter-=Released;S.Soil+=Released;
    // Use the same nutrient availability for all plants within this patch.
    const float Fertility=FMath::Min(1.,S.Soil/FMath::Max(1,Plants.Num())*2.);
    for(int I=0;I<Plants.Num();I++){
        auto& H=S.Herbs[I];
        const float Supply=S.Weather==EWeather::Rain?1.f:S.Weather==EWeather::Drought?0.f:
            FMath::Clamp(Plants[I].Rain+Storm*.42f,0.f,1.f);
        H.Water=FMath::Clamp(H.Water+Dt*(Web.Recharge*Supply*(1-H.Water)-Web.WaterLoss*Sun),0.f,1.f);
        if(Plants[I].DepthM>0)H.Water=1.f;
        const float Dry=1.f-FMath::SmoothStep(.03f,.28f,H.Water);
        const float Death=Dt*Dry*Web.Wither*H.Food;
        const float Grow=FMath::Min3(float(S.Soil),H.Water/Web.WaterPerUnit,
            Dt*Web.Growth*Fertility*Sun*(1-H.Food)*(H.Food+Web.Germination)*(1-Dry));
        H.Food+=Grow-Death;H.Water-=Grow*Web.WaterPerUnit;
        S.Soil-=Grow;S.Litter+=Death;
    }

    for(auto& Bed:S.Gardens){
        Bed.Flash=FMath::Max(0.f,Bed.Flash-Dt);
        const float Gain=FMath::Min3(float(S.Soil),Reef.Capacity-Bed.Reserve,Reef.GrowthPerS*Sun*Dt);
        Bed.Reserve+=Gain;
        S.Soil-=Gain;
    }
    auto Sheltered=[&](const FAnimal& Prey){
        if(Prey.DepthM<=0||Prey.Hunter)return false;
        for(const auto& Bed:S.Gardens){
            const double Radius=Reef.ShelterM*Bed.Growth();
            if(FVector::DistSquared(Prey.Position,Plants[Bed.Anchor].Base)<Radius*Radius)return true;
        }
        return false;
    };

    auto& Animals=S.Animals;
    const int Adults=Animals.Num();
    int Hunters=S.Hunters(),Hares=Adults-Hunters;
    Animals.Reserve(Adults*2);
    FPlotIndex Grid(*this);
    S.Blood.Age(Dt,S.Weather==EWeather::Rain||(S.Weather==EWeather::Local&&Storm>.25f));
    FSurfStep Water(*this,Up);
    if(!S.Injuries.IsEmpty())for(auto& A:Animals)if(auto* Hit=S.Injuries.Find(A.Id)){
        auto& T=Hit->Trauma;
        const double Before=T.Blood;
        T.Advance(Dt);
        if(Before>T.Blood&&!T.Wounds.IsEmpty()){
            const auto& W=T.Wounds.Last();
            const auto& Chain=Water.Chains.FindChecked(A.Id);
            const int K=FMath::Clamp(FMath::RoundToInt((W.Site*160.-13.)/22.),0,6);
            const auto At=Chain.Point[K]+(Up^A.Heading)*(W.Side*Chain.Radius[K]);
            S.Blood.Shed(A.Id,LocalPoint(At),LocalPoint(Centre-A.Heading*(S.Motion.FindChecked(A.Id).Speed*Fluid.WakeFraction)),
                Before-T.Blood,true,Hit->Pigment);
        }
        if(T.State()==EAwareness::Dead&&A.Energy>0){
            S.Scraps.Add({A.Position,0,A.Energy});A.Energy=0;S.Lost++;
        }
    }
    for(int I=0;I<Adults;I++){
        auto& A=Animals[I];
        if(A.Energy<=0)continue;
        auto* Motion=A.Aquatic()?&S.Motion.FindChecked(A.Id):nullptr;
        if(Motion&&Motion->Owner!=MAX_uint32){
            if(Animals.ContainsByPredicate([&](const FAnimal& X){return X.Id==Motion->Owner&&X.Energy>0;}))continue;
            Motion->Owner=MAX_uint32;
        }
        A.Age+=Dt;
        const float FlightCost=A.Mode==ELocomotion::Flyer&&A.Rest<=0?FlightLaw.LongSpanM/FlightLaw.Span(A):1.f;
        const float Burn=FMath::Min(A.Energy,(A.Hunter?Web.FoxBurn:Web.HareBurn)*Dt*FlightCost*float(Motion?Rig(A).Cost:1.));
        S.Litter+=Burn;A.Energy-=Burn;
        if(A.Energy<=0){S.Lost++;continue;}
        A.Rest=FMath::Max(0.f,A.Rest-Dt);
        // Each tick resolves contact before the next consumer can take it.
        const bool Airborne=A.Mode==ELocomotion::Flyer;
        const float Reach=FlightLaw.Reach(A);
        auto CanReach=[](const FAnimal& Actor,float Depth){
            if(Actor.Mode==ELocomotion::Flyer)return Depth+FlightLaw.LandingM<Web.BiteRangeM+FlightLaw.Reach(Actor);
            return Actor.Mode==ELocomotion::Amphibian||(Actor.Mode==ELocomotion::Swimmer)==(Depth>0);
        };
        const float DangerM=Web.FleeRangeM+Habit.NervousM*(1.f-2*A.Bold());
        double Best=A.Hunter?DBL_MAX:double(FMath::Square(DangerM));
        const bool Scanning=Airborne&&A.Hunter;
        const double Range2=FMath::Square(FMath::Lerp(SightLaw.NightM,SightLaw.OpenM,double(Sun)));
        if(Scanning)Best=A.Rest<=0&&!A.Returning&&A.Energy<Web.Sated?Range2:0.;
        int Rays=0;
        int Nearest=Grid.Nearest<false>(A.Position,Best,[&](int J)->const FVector*{
            const auto& Other=Animals[J];
            if(J>=Adults||Other.Hunter==A.Hunter||Other.Energy<=0||
               !(A.Hunter?CanReach(A,Other.DepthM):CanReach(Other,A.DepthM)))return nullptr;
            if(A.Hunter&&Other.Aquatic()&&S.Motion.FindRef(Other.Id).Owner!=MAX_uint32)return nullptr;
            if(A.Hunter&&!S.Gardens.IsEmpty()&&Sheltered(Other))return nullptr;
            if(Other.Mode==ELocomotion::Flyer&&A.Hunter&&!Airborne&&
               Other.Position.Size()-A.Position.Size()>Web.CatchRangeM+Reach)return nullptr;
            if(Scanning&&(Best<=0.||FVector::DistSquared(A.Position,Other.Position)>Best||
                !AirVision.Sees(*this,A,Other,Up,Rays,[&](FVector D){return P.Radius()+P.Sample(D).Height;})))return nullptr;
            return &Other.Position;
        });
        const bool Covered=Sheltered(A);
        bool Flee=!A.Hunter&&Nearest>=0&&Best<FMath::Square(DangerM)&&!Covered;
        const bool Eating=!Airborne&&A.Rest>(A.Hunter?Web.HuntDelayS:Web.FeedDelayS)-Habit.FeedingS;
        A.Activity=Airborne?EActivity::Perch:Eating?EActivity::Feed:EActivity::Rest;
        FVector Move=FVector::ZeroVector;
        if(Motion){
            auto* Target=Nearest>=0?&Animals[Nearest]:nullptr;
            const auto* Hurt=S.Injuries.Find(A.Id);
            if(Hurt&&Hurt->Trauma.Pace()==0){Move=FVector::ZeroVector;A.Activity=EActivity::Recoil;}
            else if(!A.Hunter)Water.Sense(A,*Motion,Target,Covered,Move);
            else if(!Target||Target->Aquatic()||Motion->Grip)Water.Hunt(A,*Motion,Target,Move,Hares);
            Flee=A.Activity==EActivity::Flee;
        }
        if(Flee){
            if(!Motion)Move=A.Position-Animals[Nearest].Position;
            A.Activity=EActivity::Flee;
            A.Alarm=uint8(FMath::RoundToInt(Habit.AlertTicks*(1.45f-A.Bold())));
            // Prefer reachable cover if the escape does not run toward danger.
            double Distance=FMath::Square(Habit.SeekCoverM*(1.-.6*A.Bold()));
            if(A.DepthM>0)for(const auto& Bed:S.Gardens){
                if(Bed.Growth()<.4f)continue;
                const auto Delta=Plants[Bed.Anchor].Base-A.Position;
                if(Delta.SizeSquared()<Distance&&(Delta|Move)>0){
                    Distance=Delta.SizeSquared();Move=Delta;
                }
            }
            if(Airborne)A.Returning=true;
        }
        else if(Motion&&(A.Alarm||A.Activity!=EActivity::Rest||(A.Hunter&&
            (Nearest<0||Animals[Nearest].Aquatic())))){
            // The coastal action owns steering until it releases the body.
        }
        else if(Airborne&&A.Returning){
            A.Activity=EActivity::Home;
            const auto& L=Ledges[A.Roost];
            Move=L.Base+L.Base.GetSafeNormal()*FlightLaw.LandingM-A.Position;
            if(Move.Size()<FlightLaw.LandingM){
                Move=FVector::ZeroVector;
                A.Returning=false;A.Rest=FlightLaw.RestS;S.Landings++;A.Activity=EActivity::Perch;
                A.Alarm=0;
            }
        }
        else if(A.Alarm>0||(Covered&&Nearest>=0)){
            if(A.Alarm>0)--A.Alarm;
            A.Activity=Covered?EActivity::Hide:EActivity::Watch;
            if(!Covered&&A.Alarm>Habit.AlertTicks/2){
                Move=A.Heading*Habit.ScoutM;
                A.Activity=EActivity::Flee;
            }
        }
        else if(A.Rest<=0&&A.Energy<Web.Sated){
            if(A.Hunter&&Nearest>=0){
                auto& Prey=Animals[Nearest];
                if(Best<FMath::Square(Web.CatchRangeM+Reach)){
                    A.Activity=EActivity::Feed;
                    A.Heading=FVector::VectorPlaneProject(Prey.Position-A.Position,Up).GetSafeNormal(UE_SMALL_NUMBER,A.Heading);
                    A.Energy+=Prey.Energy*Web.FoxEfficiency;
                    S.Litter+=Prey.Energy*(1-Web.FoxEfficiency);
                    S.WaterKills+=Prey.DepthM>0;
                    if(Airborne){A.Returning=true;S.AirMeals++;}
                    Prey.Energy=0;S.Kills++;Hares--;A.Rest=Web.HuntDelayS;
                }else{Move=Prey.Position-A.Position;A.Activity=EActivity::Hunt;}
            }else if(Scanning){
                A.Heading=A.Heading.RotateAngleAxis(AirVision.SearchDegreesPerS*Dt,Up);
                A.Activity=EActivity::Watch;
            }else if(!A.Hunter){
                Best=DBL_MAX;
                Nearest=Grid.Nearest<true>(A.Position,Best,[&](int J)->const FVector*{
                    return S.Herbs[J].Food<Web.Bite*.54f||!CanReach(A,Plants[J].DepthM)?nullptr:&Plants[J].Base;
                });
                if(Nearest>=0){
                    if(Best<FMath::Square(Web.BiteRangeM+Reach)){
                        A.Activity=EActivity::Feed;
                        if(Motion)Move=Plants[Nearest].Base-A.Position;
                        else A.Heading=FVector::VectorPlaneProject(Plants[Nearest].Base-A.Position,Up).GetSafeNormal(UE_SMALL_NUMBER,A.Heading);
                        const float Bite=FMath::Min(Web.Bite,S.Herbs[Nearest].Food);
                        S.Herbs[Nearest].Food-=Bite;
                        A.Energy+=Web.Assimilation*Bite;S.Litter+=(1-Web.Assimilation)*Bite;
                        S.WaterMeals+=Plants[Nearest].DepthM>0;
                        if(Airborne){A.Returning=true;S.AirMeals++;}
                        S.Meals++;A.Rest=Web.FeedDelayS;
                    }else{Move=Plants[Nearest].Base-A.Position;A.Activity=EActivity::Forage;}
                }
            }
        }
        // Full animals have a quiet interval, then seek company or patrol.
        // Nearby animals come from the same live index used for feeding.
        if(A.Activity==EActivity::Rest&&A.Energy>Web.YoungEnergy){
            const int Cycle=(S.Ticks+int(A.Id%Habit.PatrolTicks)*13)%Habit.PatrolTicks;
            if(Cycle<Habit.PatrolTicks*(.28+.58*A.Bold())){
                const auto Side=Up^A.Heading;
                const double Arc=FMath::Sin(.15*S.Ticks+A.Id*1.71);
                Move=(A.Heading+Side*(.38*Arc))*Habit.ScoutM;
                if((A.Position-Centre).Size()>RadiusM-Habit.ScoutM)Move=Centre-A.Position;
                A.Activity=EActivity::Explore;
                if(!A.Hunter&&A.Social()>.36f){
                    double Range=FMath::Square(Habit.SocialRangeM);
                    const int Peer=Grid.Nearest<false>(A.Position,Range,[&](int J)->const FVector*{
                        const auto& B=Animals[J];
                        return J!=I&&J<Adults&&!B.Hunter&&B.Mode==A.Mode&&B.Energy>0?&B.Position:nullptr;
                    });
                    if(Peer>=0){
                        const auto& Friend=Animals[Peer];
                        const auto Join=(Friend.Position-A.Position).GetSafeNormal();
                        const double Gap=FMath::Sqrt(Range)-Habit.PersonalSpaceM;
                        const auto Align=Friend.Heading*.68+Join*FMath::Clamp(Gap,-1.,1.);
                        Move=(A.Heading*.5+Align*A.Social()+Side*(.12*Arc))*Habit.ScoutM;
                        A.Activity=EActivity::School;
                    }
                }
            }else if(A.Bold()<.45f)A.Activity=EActivity::Watch;
        }
        const double Body=(A.Hunter?.39:.30)*A.BuildScale();
        float NewDepth=0;
        auto TryPlace=[&](FVector Trial,FVector& Ground,bool BodyChecked=false){
            if((Trial-Centre).SizeSquared()>FMath::Square(RadiusM))return false;
            for(const auto& B:Blocks)
                if(!Airborne&&FVector::DistSquared(Trial,B.Center)<FMath::Square(Body+B.W))return false;
            // For moving aquatic animals Clear already checked every body section.
            double Clearance=.39;
            if(Grid.Nearest<false>(Trial,Clearance,[&](int J)->const FVector*{
                const auto& Other=Animals[J];
                if(BodyChecked&&Other.Aquatic())return nullptr;
                return Other.Id!=A.Id&&Other.Energy>0?&Other.Position:nullptr;
            })>=0)return false;
            const auto D=Trial.GetSafeNormal();
            const auto Surface=P.Sample(D);
            NewDepth=0;
            if(Airborne){
                const double Distance=FVector::VectorPlaneProject(Move,Up).Size();
                const double Glide=Flee?1.:FMath::SmoothStep(1.,6.,Distance);
                const double Above=FMath::Lerp(FlightLaw.LandingM,FlightLaw.CruiseM,Glide);
                double Floor=P.Radius()+Surface.SurfaceHeight();
                for(const auto& L:Ledges){
                    const double Range=FVector::VectorPlaneProject(Trial-L.Base,Up).Size();
                    if(Range<2.5)Floor=FMath::Max(Floor,L.Base.Size()-FMath::Max(0.,Range-1.3));
                }
                Ground=D*FMath::Max(Floor+FlightLaw.LandingM,A.Position.Size()+FMath::Clamp(Floor+Above-A.Position.Size(),-.45,.45));
                return true;
            }
            if(A.Mode!=ELocomotion::Land&&Surface.Zone==EZone::Ocean&&Surface.Height<0){
                NewDepth=FMath::Min(Web.SwimDepthM,float(-Surface.Height*.5));
                Ground=D*(P.Radius()+Surface.SurfaceHeight()-NewDepth);
            }else{
                if(A.Mode==ELocomotion::Swimmer||!Surface.Habitat().Animal||
                   (A.Mode==ELocomotion::Land&&Surface.Height<1))return false;
                Ground=D*(P.Radius()+Surface.Height);
            }
            return true;
        };
        // When pursuit closes the gap inside one tick, stop at contact
        // instead of stepping through the target and failing the clearance test.
        const bool Quiet=Move.IsNearlyZero()&&!Flee;
        A.Focus.Advance(Dt,A.Energy,Quiet,Quiet&&Sun<FocusLaw.SleepLight);
        if(Motion){
            auto& M=*Motion;
            const auto Desired=Water.Avoid(A,Water.Flat(Move).GetSafeNormal(UE_SMALL_NUMBER,A.Heading),M.Speed);
            const bool Fixed=A.Activity==EActivity::Recoil||A.Activity==EActivity::Notice||A.Activity==EActivity::Hide||
                A.Activity==EActivity::Watch||A.Activity==EActivity::Feed||A.Activity==EActivity::Strike||A.Activity==EActivity::Hold;
            const float TargetSpeed=Fixed||Move.IsNearlyZero()?0.f:
                A.Activity==EActivity::Burst?Surf.BurstMps:Flee?Surf.DartMps:
                A.Activity==EActivity::Explore?Habit.DriftMps:A.Activity==EActivity::School?Habit.SchoolMps:Surf.WalkMps;
            const auto& BodyRig=Rig(A);
            const double Mass=SkinUnit(A)*A.BuildScale()*A.Maturity()/Surf.FishM;
            const double Limit=Surf.YawDegS*Dt*BodyRig.Steer/Mass;
            const double Angle=FMath::RadiansToDegrees(FMath::Atan2((A.Heading^Desired)|Up,A.Heading|Desired));
            const auto* Hit=S.Injuries.Find(A.Id);
            const double Bias=Hit&&!Hit->Trauma.Wounds.IsEmpty()?Hit->Trauma.Wounds.Last().Side*Hit->Trauma.Pain*Limit:0.;
            const double Yaw=A.Activity==EActivity::Recoil?0.:FMath::Clamp(Angle+Bias,-Limit,Limit);
            const float Delta=Surf.AccelerationMps2*Dt*BodyRig.Steer/Mass;
            M.Speed+=FMath::Clamp(TargetSpeed*float(BodyRig.Drive*(Hit?Hit->Trauma.Pace():1.))-M.Speed,-Delta,Delta);
            if(A.Activity==EActivity::Strike||A.Activity==EActivity::Hold||A.Activity==EActivity::Hide)M.Speed=0;
            A.Bend=int8(A.Bend*.55);
            const auto Drift=Water.Flat(M.Drift)*Dt;
            M.Drift*=FMath::Exp(-SwimLaw.DragPerS*Dt);
            if(M.Drift.SizeSquared()<1.e-5)M.Drift=FVector::ZeroVector;
            const auto TailM=(SwimLaw.End-SwimLaw.Pivot)*FWaterBody(A,BodyRig).Unit;
            const auto Drive=[&](double Turn,double Travel,FVector Slide){
                const auto Dir=A.Heading.RotateAngleAxis(Turn,Up);
                const auto At=A.Position+Dir*Travel+Slide;
                FVector Next;
                if(!TryPlace(At,Next,true))return false;
                auto Path=M.Path.Follow(FMath::DegreesToRadians(Turn),Travel,TailM,BodyRig.Flex);
                const double Effort=FMath::Clamp(Travel/(Dt*Surf.DartMps),0.,1.);
                Path.Stroke=FMath::Lerp(Path.Stroke,float(.22+.94*Effort),.38f);
                const auto Chain=Water.Shape(A,Next,Dir,Path,Travel);
                if(!Water.Clear(A,Chain))return false;
                S.Crossings+=(NewDepth>0)!=(A.DepthM>0);
                A.DepthM=NewDepth;
                Grid.Shift(I,A.Position,Next);
                A.Position=Next;A.Heading=Dir;A.Stride+=Travel;
                A.Bend=int8(A.Bend+45*Turn/Limit);
                M.Path=Path;
                Water.Chains.FindChecked(A.Id)=Chain;
                return true;
            };
            bool Placed=false;
            for(double Turn:{Yaw,Angle<0?-Limit:Limit,Angle<0?Limit:-Limit,0.}){
                if(Drive(Turn,M.Speed*Dt,Drift)){Placed=true;break;}
                // A blocked shove must not command the swimmer to turn.
                if(!Drift.IsNearlyZero()&&Drive(Turn,M.Speed*Dt,FVector::ZeroVector)){
                    M.Drift=FVector::ZeroVector;Placed=true;break;
                }
            }
            if(!Placed){
                M.Speed=0;
                if(!Drive(Yaw,0.,Drift)){
                    M.Drift=FVector::ZeroVector;
                    Drive(Yaw,0.,FVector::ZeroVector);
                }
            }
            if(M.Grip||A.Alarm)continue;
        }
        else if(!Move.IsNearlyZero()){
            const auto Towards=FVector::VectorPlaneProject(Move,Up).GetSafeNormal();
            const float Effort=Flee||A.Hunter?A.Focus.Spend(EEffort::Stride,Dt*FocusLaw.TravelPerS,A.Energy):0.f;
            const float Pace=A.DepthM<=0?1.f:A.Mode==ELocomotion::Swimmer?
                Web.SwimSpeedFactor*(1+FlightLaw.SwimGain*A.Variation()):Web.WadeSpeedFactor;
            const float Speed=A.Activity==EActivity::Explore?Habit.DriftMps*(.8f+A.Bold()):
                A.Activity==EActivity::School?Habit.SchoolMps:Airborne?FlightLaw.CruiseMps*FlightLaw.Span(A)/FlightLaw.LongSpanM:(Flee?Web.EscapeMps:A.Hunter?Web.FoxSpeedMps:Web.HareSpeedMps)*(1+Effort*FocusLaw.SpeedGain)*Pace;
            const float Step=Airborne?FMath::Min(Dt*Speed,float(FVector::VectorPlaneProject(Move,Up).Size())):Flee?Dt*Speed:FMath::Min(Dt*Speed,FMath::Max(0.f,float(Move.Size())-.65f));
            for(double Angle:{0.,38.,-38.,78.,-78.,121.,-121.}){
                const FVector Dir=Towards.RotateAngleAxis((A.Id&1)?Angle:-Angle,Up);
                FVector Next;
                if(!TryPlace(A.Position+Dir*Step,Next))continue;
                S.Crossings+=(NewDepth>0)!=(A.DepthM>0);
                A.DepthM=NewDepth;
                Grid.Shift(I,A.Position,Next);
                A.Position=Next;if(!Dir.IsNearlyZero())A.Heading=Dir;A.Stride+=Step;
                break;
            }
        }
        if((!Airborne||(!A.Returning&&FVector::Dist(A.Position,Ledges[A.Roost].Base)<1.))&&A.Energy>=Web.Reproduce&&A.Age>=Web.MatureSeconds&&!Flee&&
            (A.Hunter?Hunters<Web.MaxFoxes&&Hares>Hunters*Web.PreyPerFox:Hares<Web.MaxHares)){
            FVector Nest;
            if(TryPlace(A.Position+(Up^A.Heading)*.94,Nest)){
                A.Energy-=Web.YoungEnergy;
                const uint32 Id=S.NextId++;
                FAnimal Child{Nest,A.Heading,A.Zone,A.Hunter,Web.YoungEnergy,0,0,0,Id,A.Focus.Offspring(Id),A.Mode,A.Roost};
                Child.DepthM=NewDepth;
                InheritBody(A.Trait,A.Marks,Id,Child.Trait,Child.Marks);
                {
                    // One parent in a plot: the young inherits its soul with the kind's mutation.
                    FRandomStream Dice(int32(Id*0x9e3779b9u^0x51ed270bu));
                    Child.Soul=FFaunaSouls::Shared().Child(A.Hunter?EFaunaKind::SmallHunter:EFaunaKind::SmallPrey,A.Soul,A.Soul,Dice);
                }
                if(A.Hunter)Hunters++;else Hares++;
                Animals.Add(Child);Grid.Add(Nest);
                S.Births++;
            }
        }
    }
    for(auto It=S.Motion.CreateIterator();It;++It)
        if(!Animals.ContainsByPredicate([&](const FAnimal& A){return A.Id==It.Key()&&A.Energy>0;}))It.RemoveCurrent();
    for(const auto& A:Animals)if(A.Energy<=0)S.Injuries.Remove(A.Id);
    Animals.RemoveAll([](const FAnimal& A){return A.Energy<=0;});
    if(P.Divine)Grace::Irrigate(*this,P.Blessing);
}
}


void AGenesis::UpdateEcology()
{
    using namespace Biosphere;
    if(Altitude>Web.ActiveHeightM||InSystem||Comparing){
        if(Wildlife)Wildlife->SetVisibility(false);
        return;
    }
    const FVector Foot=Axis*(Radius()+Here.SurfaceHeight());
    bool OnTrail=false;
    if(Migration&&Migration->Year>0&&!Migration->Winter)for(int I=0;I<Migration->Tracks.Num();I++){
        const auto& C=Migration->Tracks[I];
        const double Reach=RangeRules.DetailM+TrailLaw.RearM+NurseryLaw.WindS*Web.FoxSpeedMps+
            RangeRules.SpacingM*(C.Members/RangeRules.Columns+1);
        if((C.At(C.Progress(*this,SystemDays)*C.Length())-Axis).SizeSquared()<FMath::Square(Reach/Radius())){
            OnTrail=true;break;
        }
    }
    if(!Plot||(!(DayWatch&&DayWatch->Surveyed)&&(OnTrail!=Plot->OnTrail||
        (Plot->Tracked==INDEX_NONE&&FVector::DistSquared(Foot,Plot->Centre)>FMath::Square(Web.RefocusM))))){
        Plot=MakeShared<FPlot>();
        Plot->OnTrail=OnTrail;
        Plot->Start(*this);
    }
    if(!Plot->Now.Herbs.Num()&&!Plot->Now.Animals.Num()){
        if(Wildlife)Wildlife->SetVisibility(false);
        return;
    }
    if(!Wildlife)Wildlife=Acquire();
    Wildlife->SetVisibility(true);
    Wildlife->SetWorldTransform(FTransform(FQuat::Identity,(Plot->Centre-EyeMetres)*DrawScale,FVector(DrawScale)));
    if(Plot->Dirty||(Plot->SeaFruit!=INDEX_NONE&&(ClockPaused||ReducedMotion))){
        RenderLife();
        Plot->Dirty=false;ShadowAnchor=FVector::ZeroVector;
    }
}
void AGenesis::TickEcology(double Dt)
{
    if(!Plot||ClockPaused||Flying||Altitude>Biosphere::Web.ActiveHeightM)return;
    Plot->Accum+=FMath::Min(Dt,.25);
    while(Plot->Accum+1.e-8>=Biosphere::Web.StepSeconds){
        Plot->Accum-=Biosphere::Web.StepSeconds;
        if(TimeRate<0)Plot->Rewind();
        else Biosphere::FHabitatSteps::Forage(MakeArrayView(Plot.Get(),1),*this);
    }
    const int Frame=FMath::FloorToInt((Plot->Accum+1.e-7)*Biosphere::Habit.PoseHz);
    if(!ReducedMotion&&Plot->PoseFrame!=Frame&&!DayWatch&&!Plot->Now.Animals.IsEmpty()){
        Plot->PoseFrame=Frame;Plot->Dirty=true;
    }
    if(Plot->Tracked!=INDEX_NONE){
        const auto* Animal=Plot->Now.Animals.FindByPredicate([&](const auto& A){return int(A.Id)==Plot->Tracked;});
        if(!Animal)Plot->Tracked=INDEX_NONE;
        else{
            auto Point=Animal->Position;
            if(!ReducedMotion&&TimeRate>0)if(const auto* Previous=Plot->Previous()){
                const auto* Old=Previous->Animals.FindByPredicate([&](const auto& A){return A.Id==Animal->Id;});
                if(Old)Point=FMath::Lerp(Old->Position,Point,Plot->PoseAlpha());
            }
            Axis=(Point+Plot->CameraOffset).GetSafeNormal();
        }
    }
}
void AGenesis::DrawEcology(AHearthHUD& Hud,float U,int W,int H)
{
    using namespace Biosphere;
    using namespace Illumination;
    if(W<=0||H<=0||!Plot||Altitude>Web.ActiveHeightM)return;
    const auto& S=Plot->Now;
    FSheet UI(Hud,*this,W,H);
    const bool Life=!S.Herbs.IsEmpty()||!S.Animals.IsEmpty();
    if(!Plot->Notebook&&!Divine&&!Flying&&Follow<0&&Atlas==EAtlas::Off&&!S.Animals.IsEmpty()&&UI.W>940){
        const auto* Animal=S.Animals.FindByPredicate([&](const auto& A){return int(A.Id)==Plot->Tracked;});
        const float X=UI.W-Theme.Margin-292,Y=UI.H-95;
        if(!Animal){
            UI.Card(X+84,Y-46,208,46,Aqua);
            UI.Action(X+84,Y-46,208,46,EKeys::Right);
            UI.Key(TEXT("Right"),X+96,Y-23,57);
            UI.Text(TEXT("Follow life"),X+165,Y-23,18,Ivory);
        }else{
            const auto& A=*Animal;
            static const TCHAR* Actions[]={TEXT("Resting"),TEXT("Keeping watch"),TEXT("Exploring"),TEXT("Swimming together"),
                TEXT("Seeking food"),TEXT("Eating"),TEXT("Hunting"),TEXT("Fleeing"),TEXT("Under cover"),TEXT("Returning to nest"),TEXT("Perching"),
                TEXT("Startled"),TEXT("Regrouping"),TEXT("Stalking"),TEXT("Bursting"),TEXT("Striking"),TEXT("Feeding"),
                TEXT("Struggling"),TEXT("Giving way"),TEXT("Contesting"),TEXT("Scavenging"),TEXT("Following scent"),TEXT("Recoiling")};
            const auto Name=A.Mode==ELocomotion::Flyer?TEXT("Skywing"):A.Mode==ELocomotion::Amphibian?TEXT("Reef strider"):
                A.Mode==ELocomotion::Swimmer?A.Hunter?TEXT("Reef shark"):TEXT("Dartfin"):A.Hunter?TEXT("Fox"):TEXT("Hare");
            const auto Nature=A.Bold()<.35f?TEXT("Wary"):A.Bold()>.65f?TEXT("Bold"):TEXT("Steady");
            const auto Colour=A.Alarm||A.Activity==EActivity::Hunt?Gold:Aqua;
            UI.Card(X,Y-148,292,148,Colour);
            const bool Subject=A.Hunter&&A.Mode==ELocomotion::Swimmer;
            const auto Label=Subject&&S.CourseIndex!=INDEX_NONE?Courses[S.CourseIndex].Route:Name;
            if(Subject){
                UI.Card(X,Y-188,292,36,Aqua);
                UI.Text(FString::Printf(TEXT("Ctrl + F8    %d spine segments"),S.Lineage.Rings),X+17,Y-170,16,Ivory);
            }
            UI.Text(FString::Printf(TEXT("%s  %03u"),Label,A.Id+1),X+17,Y-121,22,Ivory,0,190);
            for(int K=0;K<2;K++){
                const float Left=X+204+K*39;
                UI.Action(Left,Y-142,38,42,K?EKeys::Right:EKeys::Left);
                UI.Key(K?TEXT(">"):TEXT("<"),Left+2,Y-121,32);
            }
            const auto Act=A.Activity==EActivity::School&&A.DepthM<=0?TEXT("Keeping company"):Actions[int(A.Activity)];
            UI.Text(Act,X+17,Y-84,20,Colour);
            UI.Text(FString::Printf(TEXT("%s   /   %s   /   %.0f%% size"),Nature,A.Hunter?TEXT("Hunter"):A.Social()>.36?TEXT("Social"):TEXT("Solitary"),A.BuildScale()*100),
                X+17,Y-55,16,Slate,0,258);
            UI.Text(TEXT("Energy"),X+17,Y-25,16,Ivory);
            UI.Bar(X+89,Y-26,185,A.Energy/Web.Reproduce,Colour);
        }
    }
    if(!Plot->Materials.IsEmpty()){
        const float Left=Theme.Margin,Bottom=UI.H-95;
        auto Button=[&](float X,float Y,float Width,FKey Command,const TCHAR* Key,const FString& Label){
            const float Hover=UI.Action(X,Y-20,Width,40,Command);
            const float KeyW=FMath::Max(29.f,UI.Measure(Key,Theme.Small)+16);
            UI.Key(Key,X+5,Y,KeyW);
            UI.Text(Label,X+KeyW+15,Y,Theme.Body,FMath::Lerp(Ivory,Aqua,Hover),0,Width-KeyW-20);
        };
        if(!Plot->Notebook&&Plot->SeaFruit!=INDEX_NONE&&!Divine&&Follow<0&&Atlas==EAtlas::Off){
            const float Top=Bottom-182;
            const int Held=S.Samples[Plot->SeaFruit];
            const auto From=Axis*(Radius()+Here.SurfaceHeight());
            const auto LeftToPick=Plot->Survey(Plot->SeaFruit,From).Available;
            const bool Site=S.Gardens.Num()<Reef.MaxGardens&&Plot->ReefSite(From)!=INDEX_NONE;
            float Charge=0,Flash=0;
            for(const auto& Bed:S.Gardens){
                Charge=FMath::Max(Charge,Bed.Growth());
                Flash=FMath::Max(Flash,Bed.Flash);
            }
            const bool Ready=Charge>=1;
            const auto Pearl=FLinearColor(.83f,.49f,1.f);
            const auto Glow=FMath::Lerp(Aqua,Pearl,Flash/Reef.FlashS);
            UI.Card(Left,Top,476,182,Glow);
            UI.Icon(EGlyph::Wave,Left+31,Top+27,25,Glow);
            UI.Text(TEXT("Pearl garden"),Left+54,Top+27,24,Ivory);
            Button(Left+322,Top+27,146,EKeys::Q,TEXT("Q"),TEXT("Materials"));
            UI.Text(FString::Printf(TEXT("Berries  %d      Beds  %d / %d      Grazers  %d      Hunters  %d"),
                Held,S.Gardens.Num(),Reef.MaxGardens,S.Animals.Num()-S.Hunters(),S.Hunters()),Left+20,Top+59,16,Slate,0,434);
            const FString Prompt=Flash>0?TEXT("Bloom released   /   Forage restored"):
                Ready?TEXT("Shelter full   /   Bloom trades cover for food"):
                !S.Gardens.IsEmpty()?FString::Printf(TEXT("Shelter growing    %d%%     /     %d born    %d caught"),
                    FMath::FloorToInt(100*Charge),S.Births,S.Kills):
                !Site?TEXT("Move closer to a submerged plant"):
                Held>=Reef.Samples?TEXT("Plant a shelter at the marked bed"):
                FString::Printf(TEXT("Gather %d more to plant a nursery"),Reef.Samples-Held);
            UI.Text(Prompt,Left+20,Top+89,18,Flash>0?Pearl:Glow,0,436);
            UI.Bar(Left+20,Top+108,436,S.Gardens.IsEmpty()?float(Held)/Reef.Samples:Charge,Glow);
            auto Choice=[&](int I,FKey Command,const TCHAR* Key,const TCHAR* Name,bool Enabled){
                const float X=Left+17+I*149,Y=Top+145;
                Enabled&=TimeRate>0&&!Flying;
                const float Hot=Enabled?UI.Action(X,Y-21,142,42,Command):0.f;
                const auto Tint=I==2?Pearl:I==0?Gold:Aqua;
                UI.Plate(X,Y-20,142,40,9,Tint.CopyWithNewOpacity(Enabled?.18f+.24f*Hot:.035f),
                    Tint.CopyWithNewOpacity(Enabled?.08f+.14f*Hot:.015f));
                UI.Key(Key,X+6,Y,34);
                UI.Text(Name,X+49,Y,18,Enabled?Ivory:Slate,0,88);
            };
            Choice(0,EKeys::F3,TEXT("F3"),TEXT("Gather"),LeftToPick>0);
            Choice(1,EKeys::F4,TEXT("F4"),TEXT("Plant"),Held>=Reef.Samples&&Site);
            Choice(2,EKeys::F5,TEXT("F5"),TEXT("Bloom"),Ready);
            return;
        }
        if(!Plot->Notebook){
            const float Y=Bottom-(Life?148:22);
            UI.Card(Left,Y-22,178,44,Gold);
            Button(Left+7,Y,163,EKeys::Q,TEXT("Q"),TEXT("Materials"));
        }else{
            const int Index=Plot->Selected;
            const auto& Item=*Plot->Materials[Index];
            const int Held=S.Samples[Index];
            const auto Supply=Plot->Survey(Index,Axis*(Radius()+Here.SurfaceHeight()));
            const bool Plant=Item.Source==Matter::ESource::Plant;
            const float Top=Bottom-246;
            UI.Card(Left,Top,538,246,Gold);
            UI.Icon(Item.Source==Matter::ESource::Mineral?EGlyph::Crystal:EGlyph::Leaf,Left+40,Top+42,35,Gold);
            UI.Text(FString::Printf(TEXT("FIELD NOTES    %d / %d"),Index+1,Plot->Materials.Num()),
                Left+73,Top+24,Theme.Caption,Gold);
            UI.Text(Item.Name,Left+72,Top+53,Theme.Head,Ivory,0,285);
            UI.Text(FString::Printf(TEXT("%d g collected"),Held*Item.GramsPerSample),Left+516,Top+27,Theme.Body,Aqua,1,185);
            UI.Text(FString::Printf(TEXT("%d samples left"),Supply.Available),Left+516,Top+54,Theme.Small,Slate,1,155);
            const FString Source=Supply.Available?FString::Printf(TEXT("Nearest   %.1f m"),Supply.DistanceM):
                Plant?TEXT("Waiting for growth"):TEXT("Exhausted");
            UI.Text(Source,Left+21,Top+88,Theme.Small,Supply.Available?Aqua:Rose,0,178);
            UI.Text(FString::Printf(TEXT("%d sites    /    %d g per sample"),Supply.Sites,Item.GramsPerSample),
                Left+516,Top+88,Theme.Small,Slate,1,293);
            UI.Line(Left+22,Top+108,Left+516,Top+108,Slate.CopyWithNewOpacity(.32f));
            auto Study=[&](int Need,float Y){
                const auto* Use=Item.Study(Held,Need);
                UI.Icon(Use?EGlyph::Spark:EGlyph::Eye,Left+31,Y,18,Use?Gold:Slate);
                if(!Use){
                    UI.Text(Need==1?TEXT("First sample reveals a property"):TEXT("Second sample reveals another use"),
                        Left+54,Y,Theme.Body,Slate);
                    return;
                }
                UI.Text(Use->Property,Left+54,Y,Theme.Body,Gold,0,156);
                UI.Text(Use->Trade,Left+220,Y,Theme.Body,Ivory,0,126);
                UI.Text(Use->Product,Left+516,Y,Theme.Body,Aqua,1,161);
            };
            Study(1,Top+135);
            Study(2,Top+168);
            UI.Line(Left+22,Top+194,Left+516,Top+194,Slate.CopyWithNewOpacity(.32f));
            Button(Left+13,Top+219,111,EKeys::Q,TEXT("Q"),TEXT("Close"));
            Button(Left+123,Top+219,117,EKeys::Right,TEXT("Right"),TEXT("Next"));
            if(ActiveWorld>=0&&Inspect<0)Button(Left+248,Top+219,103,EKeys::M,TEXT("M"),TEXT("Mine"));
            if(TimeRate>0&&Supply.Available)
                Button(Left+361,Top+219,163,EKeys::Enter,TEXT("Enter"),TEXT("Sample"));
            else UI.Text(TimeRate<0?TEXT("Rewinding"):TEXT("No sample ready"),Left+516,Top+219,Theme.Body,Slate,1,154);
            return;
        }
    }
    if(!Life)return;
    double Water=0;
    for(const auto& Plant:S.Herbs)Water+=Plant.Water;
    const int N=FMath::Max(1,S.Herbs.Num());
    const int Foxes=S.Hunters();
    const TCHAR* Weather=S.Weather==EWeather::Local?TEXT("Local rain"):S.Weather==EWeather::Rain?TEXT("Rainfall"):TEXT("Drought");

    const float Y=UI.H-211;
    UI.Card(28,Y,538,116,Aqua);
    UI.Icon(EGlyph::Paw,58,Y+29,25,Aqua);
    UI.Text(FString::Printf(TEXT("Field life    %.1f s"),S.Ticks*Web.StepSeconds),82,Y+29,21,Ivory,0,172);
    if(ActiveWorld<0||Inspect>=0){
        UI.Text(FString::Printf(TEXT("P  %s     J  %s"),ClockPaused?TEXT("Resume"):TEXT("Pause"),TimeRate<0?TEXT("Forward"):TEXT("Rewind")),
            268,Y+29,Theme.Small,Slate,0,161);
    }
    UI.Text(FString::Printf(TEXT("Z   %s"),Weather),544,Y+29,17,S.Weather==EWeather::Drought?Gold:Aqua,1);
    UI.Text(FString::Printf(TEXT("%d grazers   %d hunters"),S.Animals.Num()-Foxes,Foxes),48,Y+64,19,Ivory,0,198);
    UI.Text(FString::Printf(TEXT("%d grazed    %d caught    %d born"),S.Meals,S.Kills,S.Births),48,Y+91,16,Slate,0,206);
    auto Gauge=[&](float X,const TCHAR* Name,double Fraction,EGlyph Glyph,FLinearColor Hue){
        UI.Icon(Glyph,X+9,Y+65,18,Hue);
        UI.Text(Name,X+25,Y+65,16,Ivory);
        UI.Text(FString::Printf(TEXT("%.0f%%"),100.*Fraction),X+123,Y+65,16,Hue,1);
        UI.Bar(X,Y+88,123,float(Fraction),Hue);
    };
    Gauge(274,TEXT("Water"),Water/N,EGlyph::Wave,Aqua);
    Gauge(421,TEXT("Forage"),S.Forage()/N,EGlyph::Leaf,Gold);
}
