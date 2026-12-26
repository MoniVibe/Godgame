#include "Migration.h"
#include "FirstDay.h"
#include "Mouth.h"
#include "WolfLens.h"
#include "TrailTrees.h"
#include "HerdSpace.h"
#include "SightLine.h"
#include "FloraArt.h"
#include "Folk.h"
#include "Winter.h"
#include "DayZero.h"
#include "PlanetLab.h"
#include "ProceduralMeshComponent.h"
#include "Hearth.h"
#include "Illumination.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"

namespace Biosphere
{
// A draft belongs to one destination. The game thread advances it in the
// original sample order, so pausing between legs never consumes a random draw.
struct FRangeDraft
{
    FPlanetLab Survey;
    FRandomStream Random;
    FCrossing Route;
    int Attempt=0,Cell=0,Finish=-1;
    int Source=0,Target=1; // next pair of finished corridors to test
    TArray<TArray<TPair<double,int>>> Gaps;
    explicit FRangeDraft(uint32 Seed):Random(Seed^0x98254421u){}
};
float FRangeCensus::Resolve(int Rank) const
{
    for(int I=0;I<FRangeRules::Classes;I++)if(Rank<Through[I])return Trait(I);
    checkNoEntry();
    return 0;
}

// Expected offspring of two independent draws from the breeding pool.
// Interpolate between neighbouring classes so rounding never consumes a
// minority before it has a chance to breed. Round only the visible census.
void FRangeGenes::Seek(int Target,float Pressure)
{
    constexpr int N=FRangeRules::Classes;
    static_assert(N>=2&&RangeRules.YearsPerGeneration>0&&RangeRules.MaxGenerations>0&&
        RangeRules.FrequencyTolerance>0&&Botany::Kin.InitialHigh>Botany::Kin.InitialLow&&
        Botany::Kin.InitialLow>=0&&Botany::Kin.InitialHigh<=1);
    const auto& K=Botany::Kin;
    Target=FMath::Clamp(Target,0,RangeRules.MaxGenerations);
    if(Generation<0||Generation>Target){
        for(int I=0;I<N;I++){
            const double Low=FMath::Max(double(K.InitialLow),(I-.5)/(N-1));
            const double High=FMath::Min(double(K.InitialHigh),(I+.5)/(N-1));
            Frequency[I]=FMath::Max(0.,High-Low)/(double(K.InitialHigh)-K.InitialLow);
        }
        Generation=0;
        Settled=false;
    }
    if(Generation==Target||Settled)return;
    double Fitness[N];
    for(int I=0;I<N;I++)Fitness[I]=FMath::Exp(Botany::ThriftScore(FRangeCensus::Trait(I),Pressure));
    while(Generation<Target&&!Settled){
        double Parents[N],Next[N]{},Total=0;
        for(int I=0;I<N;I++){
            Parents[I]=Frequency[I]*Fitness[I];
            Total+=Parents[I];
        }
        for(double& Weight:Parents)Weight/=Total;
        // Two symmetric samples match the variance of uniform mutation.
        const double Drift=K.Mutation*(N-1)/FMath::Sqrt(3.);
        for(int I=0;I<N;I++)for(int J=0;J<=I;J++){
            const double Share=Parents[I]*Parents[J]*(I==J?.5:1.);
            for(double Offset:{-Drift,Drift}){
                const double X=FMath::Clamp((I+J)*.5+Offset,0.,double(N-1));
                const int A=FMath::Min(N-2,FMath::FloorToInt(X));
                Next[A]+=Share*(1.-(X-A));
                Next[A+1]+=Share*(X-A);
            }
        }
        double Change=0;
        for(int I=0;I<N;I++){
            Change+=FMath::Abs(Next[I]-Frequency[I]);
            Frequency[I]=Next[I];
        }
        Settled=Change<RangeRules.FrequencyTolerance;
        ++Generation;
    }
}
FRangeCensus FRangeGenes::Count(int Members) const
{
    FRangeCensus Result;
    double Sum=0;
    int Previous=0;
    for(int I=0;I<FRangeRules::Classes;I++){
        Sum+=Frequency[I];
        const int End=FMath::RoundToInt(Sum*Members);
        Result.Through[I]=End;
        Result.Occupied+=int(End>Previous);
        Result.Mean+=(End-Previous)*double(FRangeCensus::Trait(I))/Members;
        Previous=End;
    }
    check(Previous==Members);
    return Result;
}
bool FRangeMap::Passable(const FSurfaceSample& S)
{
    const auto& R=RangeRules;
    return S.Height>R.MinElevM&&S.Height<R.PassM&&S.Vent<.42&&!S.Freshwater();
}
bool FRangeMap::ClearLeg(const AGenesis& P,FVector A,FVector B,double Km,int& Probes)
{
    const int Count=FMath::CeilToInt(Km/RangeRules.CheckSpacingKm);
    for(int I=1;I<Count;I++){
        ++Probes;
        if(!Passable(P.Sample(FMath::Lerp(A,B,double(I)/Count).GetSafeNormal(),false)))return false;
    }
    return true;
}
void FRangeMap::Build(const AGenesis& P,bool Incremental)
{
    const auto& R=RangeRules;
    static_assert(RangeRules.SurveyRowsPerFrame>0&&RangeRules.ProbesPerFrame>0);
    if(!Draft){
        Seed=P.Seed;Age=P.AgeMyr;Star=P.Luminosity;
        if(P.States[P.ActiveWorld].Humidity<=0||P.States[P.ActiveWorld].Molten>.5)return;
        Draft=MakeShared<FRangeDraft>(uint32(Seed));
    }
    if(!Draft->Survey.BuildGrid(P,Incremental?R.SurveyRowsPerFrame:MAX_int32))return;
    const auto& Grid=Draft->Survey.Grid;
    auto& Random=Draft->Random;
    auto& Route=Draft->Route;
    int& N=Draft->Cell;
    int& Finish=Draft->Finish;
    int Probes=0;
    while(Draft->Attempt<R.Attempts&&Tracks.Num()<R.DesiredRoutes){
        if(Incremental&&Probes>=R.ProbesPerFrame)return;
        const int Kind=Draft->Attempt%UE_ARRAY_COUNT(Grazers);
        const auto& Pref=Grazers[Kind];
        if(Route.Nodes.IsEmpty()){
            N=Random.RandHelper(Grid.Num());
            const auto& Origin=Grid[N];
            ++Probes;
            if(!Passable(Origin.Start)||!Origin.Start.Habitat().Food||
                !FMath::IsWithinInclusive(FMath::Abs(Origin.D.Z),Pref.StartMin,Pref.StartMax)||
                Tracks.ContainsByPredicate([&](const FCrossing& C){
                    return FVector::Dist(Origin.D,C.Nodes[0])*P.RadiusKm<R.MinSeparationKm;
                })){
                ++Draft->Attempt;
                continue;
            }
            Route.Kind=Kind;Route.Key=uint32(Seed)^uint32(N*13007);
            Route.Dryness=1.f-FMath::Clamp(float(Origin.Start.Rain),0.f,1.f);
            Route.Nodes.Add(Origin.D);Route.Metres.Add(0);
            Finish=-1;
        }
        const double Pole=FMath::Sign(Route.Nodes[0].Z);
        for(int Leg=Route.Nodes.Num()-1;Leg<R.MaxLegs;Leg++){
            if(Incremental&&Probes>=R.ProbesPerFrame)return;
            const auto& A=Grid[N];
            int Choice=-1;
            double Best=-DBL_MAX,Length=0;
            for(int M:A.Neighbors){
                if(M<0)break;
                const auto& B=Grid[M];
                const auto& S=B.Start;
                const double Gain=(B.D.Z-A.D.Z)*Pole;
                if(Gain<.0001||B.D.Z*Pole>Pref.EndMax||!Passable(S))continue;
                const double Score=Gain*100.+S.Habitat().ForageRate*5.-FMath::Abs(S.Rain-Pref.BestRain)
                    -FMath::Abs(S.Height-Pref.ReliefM)/R.PassM-.45*S.Habitat().Trees;
                if(Score<=Best)continue;
                const double Km=FMath::Acos(A.D|B.D)*P.RadiusKm;
                if(ClearLeg(P,A.D,B.D,Km,Probes)){Best=Score;Choice=M;Length=Km*1000.;}
            }
            if(Choice<0)break;
            N=Choice;
            Route.Nodes.Add(Grid[N].D);Route.Metres.Add(Route.Length()+Length);
            if(Grid[N].Start.Habitat().Food&&Route.Length()>=R.MinLengthKm*1000.)Finish=Leg+2;
        }
        if(Finish>R.MinLegs){
            Route.Nodes.SetNum(Finish);Route.Metres.SetNum(Finish);
            Route.Members=Random.RandRange(R.MinMembers,R.MaxMembers);
            if(P.ActiveWorld>=0)Route.Members=FMath::RoundToInt(Route.Members*P.States[P.ActiveWorld].Fauna);
            if(Route.Members>0){
                // A coprime stride scatters siblings across lanes without an ID table.
                Route.RankStride=FMath::Max(1,Route.Members/R.Columns);
                while(FMath::GreatestCommonDivisor(Route.RankStride,Route.Members)!=1)++Route.RankStride;
                const int World=P.ActiveWorld;
                for(int Month=0;Month<Pasture.StepsPerYear;++Month){
                    const double Day=P.Poses[World].YearDays*Month/Pasture.StepsPerYear;
                    Route.SunCycle[Month]=Aurum::Evaluate(P.SolarWorlds[World],P.StarMassSolar,
                        Day-Pref.GreenupDays,P.Tilts[World]).Season*Route.Nodes.Last().Z;
                }
                Tracks.Add(MoveTemp(Route));
            }
        }
        Route=FCrossing{};
        ++Draft->Attempt;
    }
    // Wolves can leave a surveyed trail by the shortest gap between sampled
    // nodes only if the same ground checks that admitted the herd let them cross.
    Draft->Gaps.SetNum(Tracks.Num());
    for(int& I=Draft->Source;I<Tracks.Num();I++){
        for(int& J=Draft->Target;J<Tracks.Num();J++){
            if(Incremental&&Probes>=R.ProbesPerFrame)return;
            double Best=-DBL_MAX;
            FVector From{},To{};
            for(const auto& U:Tracks[I].Nodes)for(const auto& V:Tracks[J].Nodes){
                const double Dot=U|V;
                if(Dot>Best){Best=Dot;From=U;To=V;}
            }
            const double Km=FMath::Acos(Best)*P.RadiusKm;
            if(Km>R.DispersalKm||!ClearLeg(P,From,To,Km,Probes))continue;
            Draft->Gaps[I].Emplace(Km,J);
            Draft->Gaps[J].Emplace(Km,I);
        }
        Draft->Target=I+2;
    }
    Junctions.SetNum(Tracks.Num());
    for(int I=0;I<Tracks.Num();I++){
        auto& Legs=Draft->Gaps[I];
        Legs.StableSort([](const auto& A,const auto& B){return A.Key<B.Key;});
        auto& Neighbours=Junctions[I];
        Neighbours.Reset();
        Neighbours.Add(I); // prefer the home range, then the shorter walk on a tie
        auto& Gaps=Tracks[I].GapKm;
        Gaps.Reset();Gaps.Add(0.);
        for(const auto& Leg:Legs){Neighbours.Add(Leg.Value);Gaps.Add(Leg.Key);}
    }
    UE_LOG(LogTemp,Display,TEXT("Ranges seed=%d sectors=%d corridors=%d"),Seed,Grid.Num(),Tracks.Num());
    Draft.Reset();
}
FVector FCrossing::At(double Distance) const
{
    int J=1;
    while(J+1<Nodes.Num()&&Metres[J]<Distance)J++;
    const double T=FMath::Clamp((Distance-Metres[J-1])/(Metres[J]-Metres[J-1]),0.,1.);
    return FMath::Lerp(Nodes[J-1],Nodes[J],T).GetSafeNormal();
}
// A reversible seasonal migration. Summer range opens as the sun moves
// poleward. Each grazer has its own delay after the growing season turns.
double FCrossing::Progress(const AGenesis& P,double Day) const
{
    const auto& Pref=Grazers[Kind];
    const int W=P.ActiveWorld;
    const auto Pose=Aurum::Evaluate(P.SolarWorlds[W],P.StarMassSolar,Day-Pref.GreenupDays,P.Tilts[W]);
    const double Warmth=P.SeasonalRangeC*Pose.Season*Nodes.Last().Z;
    const double Mean=P.WorldTemperature(W,P.Luminosity/Pose.AU.SizeSquared());
    return FMath::SmoothStep(-RangeRules.SummerRangeC,RangeRules.SummerRangeC,Warmth+RangeRules.TemperatureWeight*(Mean-Pref.IdealC));
}
double FCrossing::SpeedMPerDay(const AGenesis& P,double Day) const
{
    return (Progress(P,Day+.001)-Progress(P,Day-.001))*Length()/.002;
}
FPassage FRangeMap::Locate(const AGenesis& P,int Index) const
{
    const auto& C=Tracks[Index];
    const double X=Winter?FMath::Clamp(Winter->At(Index).Distance,RangeRules.TrailWidthM,C.Length()-RangeRules.TrailWidthM)+Winter->WalkM:
        C.Progress(P,P.SystemDays)*C.Length();
    const double Speed=C.SpeedMPerDay(P,P.SystemDays);
    const int Sign=Winter?1:Speed<0?-1:1;
    const FVector D=C.At(X);
    const auto Tangent=FVector::VectorPlaneProject(C.At(X+20)-C.At(X-20),D).GetSafeNormal(1.e-22);
    const double Behind=C.Progress(P,P.SystemDays-RangeRules.PackLagDays)*C.Length();
    const double Gap=FMath::Min(RangeRules.PackDistanceM,FMath::Abs(X-Behind));
    const double Years=P.SystemDays/P.Poses[P.ActiveWorld].YearDays;
    C.Genes.Seek(FMath::FloorToInt(FMath::Clamp(Years/RangeRules.YearsPerGeneration,
        0.,double(RangeRules.MaxGenerations))),C.Dryness);
    return {D,Tangent*Sign,X,FMath::Abs(Speed),Sign,Gap,false,C.Genes.Count(C.Members)};
}
FTraveller FCrossing::Member(const AGenesis& P,const FPassage& H,int Id) const
{
    if(!Life.Active()||H.Shore||(P.Migration&&P.Migration->Winter)||!Present(Id))return March(P,H,Id);
    if(H.Travellers.IsEmpty())SpaceHerd(P,H);
    return H.Travellers[Id];
}

// The local hunt uses ground coordinates. The last elk can dodge, fall
// behind, or die without translating every feeding site. Keep the opening
// patch through rest and the return to carrion, then rejoin at walking pace.
static double TrailRear(const FCrossing& C,const AGenesis& P,double X,int Sign,double Day,double Seconds)
{
    const auto& R=RangeRules;
    const double Rest=RecoveryS+TrailEndS;
    const double Start=Day-Seconds/TrailLaw.SecondsPerDay;
    const double Base=C.Progress(P,Start)*C.Length();
    const double Gap=FMath::Min(R.PackDistanceM,FMath::Abs(Base-C.Progress(P,Start-R.PackLagDays)*C.Length()));
    const double Behind=(X-Base)*Sign;
    const double Return=FMath::Max(0.,Seconds-Rest)*NurseryLaw.Walk;
    return -Gap*R.TrailFraction-(Behind-FMath::Clamp(Behind,-Return,Return));
}
// Reconstruct this instant from the live roster. Positions are shared with
// village reach, encounters and the observer, regardless of camera or frame rate.
void FCrossing::SpaceHerd(const AGenesis& P,const FPassage& H) const
{
    const auto& R=RangeRules;
    const auto& N=NurseryLaw;
    const FVector Side=H.D^H.Forward;
    auto& Group=H.Travellers;
    const Planet::FTreeSites Sites(P);
    Group.SetNum(Members+Life.Wolves.Num());
    TArray<FVector2D> Local;
    Local.SetNumZeroed(Members);
    const double WidthShare=1.-HerdSpace.ForestNarrowing*P.Sample(H.D,false).Habitat().Trees;
    for(int I=0;I<Members;I++)if(Present(I)){
        Group[I]=March(P,H,I);
        Local[I]={Group[I].Position|H.Forward,(Group[I].Position|Side)*WidthShare};
    }
    GatherHerd(Life,Local,Group);
    auto Place=[&](FTraveller& A,FVector At,FVector Facing){
        const auto D=At.GetSafeNormal();
        A.Position=D*(P.Radius()+P.Sample(D,false).Height);
        A.Forward=FVector::VectorPlaneProject(Facing,D).GetSafeNormal();
    };
    bool HasHerd=false;
    for(int I=0;I<Members;I++)if(Present(I)){
        auto& A=Group[I];
        const FVector Shift=H.Forward*(Local[I].X-(A.Position|H.Forward))+Side*(Local[I].Y-(A.Position|Side));
        if(!Shift.IsNearlyZero())Place(A,A.Position+Shift,A.Forward);
        Sites.Pass(A.Position,A.Forward,A.Scale);
        HasHerd=true;
    }
    H.RearM=TrailRear(*this,P,H.Distance,H.Sign,P.SystemDays,Life.Trail.Seconds);
    if(Life.Trail.Moves.IsEmpty()){
        auto Preview=Life.Trail;
        Preview.Begin(Life,Key);
        H.Opening=MoveTemp(Preview.Moves);
    }
    const auto& Paths=Life.Trail.Moves.IsEmpty()?H.Opening:Life.Trail.Moves;
    TArray<int,TInlineAllocator<16>> Pack;
    for(int J=0;J<Life.Wolves.Num();J++)if(Life.Wolves[J].Alive()){
        Pack.Add(J);
        auto& W=Group[Members+J];
        W=March(P,H,Members+J);
        const auto& Path=Paths[Life.Trail.Small.Num()+J];
        const auto At=Path.At(Life.Trail.Seconds);
        const bool Eating=Mouth.Holding(Path,Life.Trail)||(!Path.Fed&&Path.Meal&&Life.Trail.Small.IsValidIndex(Path.Target)&&Life.Trail.Small[Path.Target].Food>0);
        auto Move=Path.Pace(Life.Trail.Seconds);
        const auto& Memory=Life.Wolves[J].Contact;
        if(Move.IsNearlyZero()&&Memory.Active(Life.Trail.Seconds))Move=FVector2D(Memory.Point)-At;
        if(Eating||(Path.Meal&&Move.IsNearlyZero()&&Life.Trail.Small.IsValidIndex(Path.Target)&&
            Life.Trail.Seconds<=Path.Until+Web.FeedDelayS+BiteRule.Recovery))
            Move=Paths[Path.Target].At(Life.Trail.Seconds)-At;
        const auto Facing=Move.IsNearlyZero()?H.Forward:H.Forward*Move.X+Side*Move.Y;
        Place(W,H.D*P.Radius()+H.Forward*(H.RearM+At.X)+Side*At.Y,Facing);
        const double Travel=TrailDistance(Path,Life.Trail.Seconds);
        W.Stride+=(Travel+H.RearM)*2.*UE_DOUBLE_PI/(WolfStrideM*W.Scale);
        // The clearance field is in route coordinates. Turning the head
        // towards a sound or meal must not move the body's point of support.
        auto Axis=H.Forward;
        Sites.Pass(W.Position,Axis,W.Scale);
    }
    if(Pack.IsEmpty()||!HasHerd)return;
    // The watch radius follows actual daylight, never the atlas display light.
    const double Watch=(P.Poses[P.ActiveWorld].LocalSun|H.D)<N.Dark?SightLaw.NightM:SightLaw.OpenM;
    const double MarchSpeed=Life.Trail.Seconds<=RecoveryS+TrailEndS?0.:H.Speed/TrailLaw.SecondsPerDay;
    // Cache terrain on the tangent plane for this passage only. Interpolate
    // the ground, but test each actual trunk against the ray independently.
    TMap<FIntPoint,double> Heights;
    auto Ground=[&](int X,int Y){
        const FIntPoint Cell(X,Y);
        if(const double* Z=Heights.Find(Cell))return *Z;
        const FVector D=(H.D*P.Radius()+(H.Forward*X+Side*Y)*HerdSpace.GridM).GetSafeNormal();
        const double Z=(D|H.D)*(P.Radius()+P.Sample(D,false).SurfaceHeight());
        Heights.Add(Cell,Z);
        return Z;
    };
    auto Screen=[&](FVector At){
        const double X=(At|H.Forward)/HerdSpace.GridM,Y=(At|Side)/HerdSpace.GridM;
        const int I=FMath::FloorToInt(X),J=FMath::FloorToInt(Y);
        const double Z=FMath::Lerp(FMath::Lerp(Ground(I,J),Ground(I+1,J),X-I),
            FMath::Lerp(Ground(I,J+1),Ground(I+1,J+1),X-I),Y-J);
        const FVector Normal=At.GetSafeNormal();
        int Face;double U,V;
        Planet::CubeCell(Normal,Sites.Resolution,Face,U,V);
        FVector D;double Height;
        const int A=FMath::FloorToInt(U),B=FMath::FloorToInt(V);
        if(Sites.Tree(Face,A,B,D,Height)&&
            FVector::Dist(D,Normal)*P.Radius()<Height*Planet::FloraArt::Wood.TrunkRadiusFraction&&
            FVector::Dist(D,P.HomeAxis)*P.Radius()>=P.LandingClearingM){
            const auto S=P.Sample(D);
            if(!S.Freshwater()&&S.CutM<=0&&Sites.CanGrow(S,A,B))return Z+Height;
        }
        return Z;
    };
    TArray<int,TInlineAllocator<16>> Callers;
    for(int I=0;I<Members;I++)if(Present(I)){
        auto& A=Group[I];
        double Best=DBL_MAX;
        for(int J:Pack){
            const auto Ray=Group[Members+J].Position-A.Position;
            const double Gap=Ray.Size();
            if(Gap>=Best||Gap>Watch)continue;
            const auto& W=Group[Members+J];
            const bool Seen=SightLaw.InCone(Ray,A.Forward,N.ElkArc)&&
                SightLaw.Clear((A.Position|H.D)+N.EyeM*A.Scale,(W.Position|H.D)+N.HunterEyeM*W.Scale,
                    Gap,[&](double T){return Screen(A.Position+Ray*T);});
            if(!Seen){
                const auto& Path=Paths[Life.Trail.Small.Num()+J];
                const auto Pace=Path.Pace(Life.Trail.Seconds);
                const double Speed=Pace.IsNearlyZero()?MarchSpeed:Pace.Size();
                if(Gap>=HearingDistance(Speed))continue;
            }
            Best=Gap;A.Warning=Seen?EWarning::Seen:EWarning::Heard;A.Source=J;
        }
        if(A.Source<0)continue;
        const auto& W=Group[Members+A.Source];
        const auto Motion=Paths[Life.Trail.Small.Num()+A.Source].Pace(Life.Trail.Seconds);
        const double Closing=FMath::Max(0.,(H.Forward*Motion.X+Side*Motion.Y)|(A.Position-W.Position).GetSafeNormal());
        const double Danger=FlightDistance(Life.Elk[I].Soul,false,Closing>N.Walk)+Closing*SightLaw.AssessmentS;
        if(Best<Danger){
            A.Fleeing=true;Callers.Add(I);
        }
    }
    // A single hop from a directly pressed neighbour. A listener moves away
    // from the caller, without acquiring a lock on a wolf behind its back.
    for(int I=0;I<Members;I++)if(Present(I)&&Group[I].Warning==EWarning::None){
        auto& A=Group[I];
        double Loudest=0.;
        for(int J:Callers){
            const double Power=RelayAlarm(1.,FVector::Dist(A.Position,Group[J].Position),N.WarningM);
            if(Power>Loudest){Loudest=Power;A.Warning=EWarning::Relay;A.Source=J;}
        }
    }
    // Resolve relays before moving any caller. An alarm changes both heading
    // and the space an animal keeps. Weak legs limit the available clearance.
    auto Avoid=[&](FTraveller& A,const FVector& Source,double Clearance){
        const auto Away=FVector::VectorPlaneProject(A.Position-Source,H.D);
        if(Away.SizeSquared()>=Clearance*Clearance)return;
        const auto Turn=Away.GetSafeNormal();
        const double Strength=FMath::Clamp(1.-Away.Size()/Clearance,0.,1.);
        const double Travel=(1.-Life.Elk[A.Id].Damage)*Strength*FMath::Min(Clearance,R.SpacingM);
        const auto Heading=H.Forward+Turn*(R.AlarmTurn*Strength);
        Place(A,A.Position+Turn*Travel,Heading);
    };
    for(int I=0;I<Members;I++)if(Present(I)){
        auto& A=Group[I];
        if(A.Warning==EWarning::Relay)Avoid(A,Group[A.Source].Position,N.WarningM);
        const auto& Memory=Life.Elk[I].Contact;
        if(A.Warning==EWarning::None&&Memory.Danger&&Memory.Active(Life.Trail.Seconds)){
            const auto Past=H.D*P.Radius()+H.Forward*(H.RearM+Memory.Point.X)+Side*Memory.Point.Y;
            Avoid(A,Past,N.AlertM+R.BufferM);
        }
    }
    for(int I=0;I<Members;I++)if(Present(I)){
        auto& A=Group[I];
        if(A.Warning==EWarning::Seen||A.Warning==EWarning::Heard)
            Avoid(A,Group[Members+A.Source].Position,FlightDistance(Life.Elk[I].Soul,false,A.Fleeing)+R.BufferM);
    }
}

bool FCrossing::TrailMember(const AGenesis& P,const FPassage& H,int Slot,FAnimal& Out)const
{
    const auto& T=Life.Trail;
    if(!T.Small.IsValidIndex(Slot)||(!T.Small[Slot].Alive()&&T.Small[Slot].Food<=0))return false;
    if(H.Travellers.IsEmpty())SpaceHerd(P,H);
    const auto& Path=(T.Moves.IsEmpty()?H.Opening:T.Moves)[Slot];
    const auto& A=T.Small[Slot];
    const auto At=Path.At(T.Seconds);
    const FVector Side=H.D^H.Forward;
    auto D=(H.D*P.Radius()+H.Forward*(H.RearM+At.X)+Side*At.Y).GetSafeNormal();
    if(!A.Alive()&&T.Seconds>RecoveryS+TrailEndS){
        // A dropped carcass never rejoins the migration. Its stopped leg
        // records the time of impact, including kills later in the interval.
        const double Day=P.SystemDays-(T.Seconds-Path.DepartS)/TrailLaw.SecondsPerDay;
        const double X=Progress(P,Day)*Length();
        const auto Base=FCrossing::At(X);
        const int Sign=SpeedMPerDay(P,Day)<0?-1:1;
        const auto F=FVector::VectorPlaneProject(FCrossing::At(X+20)-FCrossing::At(X-20),Base).GetSafeNormal(1.e-22)*Sign;
        D=(Base*P.Radius()+F*(TrailRear(*this,P,X,Sign,Day,Path.DepartS)+At.X)+(Base^F)*At.Y).GetSafeNormal();
    }
    // Sample the coat once per family pattern from the terrestrial morphs.
    // Crossing a habitat boundary must not change colour or body length.
    const auto Site=P.Sample(D);
    auto Coat=Site.Zone;
    FRandomStream Dice(Key^uint32(A.Marks>>2)*0x9e3779b9u);
    float Total=0;
    for(const auto& Habitat:Table)if(Habitat.Animal){
        Total+=Habitat.HareRate;
        if(Dice.FRand()*Total<Habitat.HareRate)Coat=Habitat.Id;
    }
    const auto Move=Path.Pace(T.Seconds);
    const auto Facing=Mouth.Holding(Path,T)?
        H.Forward*(T.Moves[Path.Target].Start.X-At.X)+Side*(T.Moves[Path.Target].Start.Y-At.Y):
        Move.IsNearlyZero()?H.Forward:H.Forward*Move.X+Side*Move.Y;
    Out={D*(P.Radius()+Site.SurfaceHeight()),FVector::VectorPlaneProject(Facing,D).GetSafeNormal(),Coat,A.Hunter,
        A.Food,0,Web.MatureSeconds*FMath::Clamp(float(Life.Step-A.Born)/TrailLaw.MatureSteps,0.f,1.f),
        float(FMath::Fmod(H.Distance*H.Sign+H.RearM+TrailDistance(Path,T.Seconds),2.*UE_DOUBLE_PI)),uint32(Path.Id)};
    Out.Soul=A.Soul;Out.Trait=A.Trait;Out.Marks=A.Marks;
    Out.Activity=!A.Alive()?EActivity::Rest:Move.IsNearlyZero()?(T.Seconds<=RecoveryS+TrailEndS?EActivity::Watch:EActivity::Explore):
        Path.Fleeing&&(T.Seconds<Path.Until||Path.Until==0)?EActivity::Flee:
        Path.StartS==RecoveryS?EActivity::Scavenge:
        Path.Target>=0&&Path.StartS>=TrailEndS&&T.Seconds<Path.Until?EActivity::Hunt:
        T.Seconds>TrailEndS?EActivity::Forage:Path.StartS==HuntEndS?EActivity::Scavenge:
        Path.Returning?EActivity::Home:Path.Target<0?EActivity::Forage:EActivity::Hunt;
    if(A.Alive()&&Path.DepartS>0&&Path.TravelMps==0&&T.Seconds<Path.DepartS+Mouth.PressureS()){
        for(int I=0;I<T.Moves.Num();I++){
            const auto& Grip=T.Moves[I];
            if(Grip.Target!=Slot||!Mouth.Holding(Grip,T))continue;
            const auto Ray=At-Grip.At(T.Seconds);
            const auto Forward=(H.Forward*Ray.X+Side*Ray.Y).GetSafeNormal();
            Out.Heading=(D^Forward).GetSafeNormal();
            Out.Activity=EActivity::Struggle;
            if(I<T.Small.Num()){
                const double Scale=SmallScale(T.Small[I].Hunter)*RelativeBuild(T.Small[I].Trait);
                Out.Position+=Forward*(Mouth.ReachM*Scale-Ray.Size())+D*(Mouth.GripHeightM*Scale);
            }
            return true;
        }
    }
    auto Axis=H.Forward;
    Planet::FTreeSites(P).Pass(Out.Position,Axis,EncounterScale(Out));
    return true;
}

FTraveller FCrossing::March(const AGenesis& P,const FPassage& H,int Id) const
{
    const auto& C=*this;
    const auto& R=RangeRules;
    const bool Wolf=Id>=C.Members;
    const int Slot=Wolf?Id-C.Members:Id;
    const uint64 Native=Wolf&&!H.Shore&&(!P.Migration||!P.Migration->Winter)?WolfKey(Slot):0;
    const bool Resident=!Wolf&&Life.Active()&&Present(Id)&&!H.Shore&&(!P.Migration||!P.Migration->Winter);
    const int Identity=Resident?Life.Elk[Id].Id:Id;
    FRandomStream Rand(Native?(uint32(Native>>32)^uint32(Native)*0x9E3779B9u):C.Key^uint32(Identity)*0x9E3779B9u);
    const double Phase=Rand.FRand()*6.2831853;
    Botany::FPedigree Elk;
    const bool Regional=!Wolf&&!H.Shore&&(!P.Migration||!P.Migration->Winter);
    const double Year=Regional?P.Poses[P.ActiveWorld].YearDays:1.;
    const auto* Young=Regional?Child(Id,P.SystemDays,Year):nullptr;
    if(Regional)Elk.Thrift=Thrift(Id,H.Census,P.SystemDays,Year);
    else if(!Wolf&&!H.Shore)Elk.Thrift=H.Census.Resolve(int((int64(Id)*RankStride+Key)%Members));
    const double Growth=Young?FMath::SmoothStep(0.,FamilyRules.MatureYears,(P.SystemDays-Young->Born)/Year):1.;
    double Size=Regional&&Life.Active()&&Life.Elk.IsValidIndex(Id)?FMath::Lerp(FamilyRules.CalfScale,double(Elk.Scale()),FMath::Clamp(double(Life.Step-Life.Elk[Id].Born)/Pasture.AdultSteps,0.,1.)):Young?FMath::Lerp(FamilyRules.CalfScale,double(Elk.Scale()),Growth):(Wolf?.82+.16*Rand.FRand():Id%7==3?.64:.88+.22*Rand.FRand())*
        (Regional?Elk.Scale():1.);
    if(Native)Size*=FMath::Lerp(double(FamilyRules.CalfScale),1.,FMath::Clamp(double(Life.Step-Life.Wolves[Slot].Born)/Pasture.AdultSteps,0.,1.));
    const double Pace=Wolf?WolfStrideM:GrazerStrideM;
    // Integrate a repeating slow-down and catch-up over a gait cycle.
    // Reconstruct from travelled metres so no per-frame hydration log is needed.
    double LagM=0;
    if(Regional){
        const double Travel=H.Sign>0?H.Distance:Length()-H.Distance;
        const double CycleM=R.SpacingM*2.*UE_DOUBLE_PI;
        const double Effort=Dryness*Elk.Demand();
        LagM=Effort*Pace*Size*.5*(1.-FMath::Cos(Travel/CycleM+Phase));
    }
    if(Regional&&!Patients.IsEmpty()){
        const auto HealthNow=Health(Id,P.SystemDays,P.Poses[P.ActiveWorld].YearDays);
        LagM+=VitalLaw.StraggleM*(1.-HealthNow.Walk);
    }
    const double Stride=(H.Distance*H.Sign-LagM)*2.*UE_DOUBLE_PI/(Pace*Size)+Phase;
    const auto Side=H.D^H.Forward;
    double Along,Across;
    if(H.Shore){
        // Close ranks along the narrow treeless strip at the waterline.
        if(Wolf){
            Along=-Botany::Trail.PackBackM-(Slot%R.PackSize)*Botany::Trail.WolfSpacingM;
            Across=Botany::Trail.FlankM*((Slot/R.PackSize)%2?1:-1)+Rand.FRand();
        }else{
            Along=((Slot%R.Columns)-(R.Columns-1)*.5)*Botany::Trail.ElkSpacingM+Rand.FRand();
            Across=Botany::Trail.LaneM*(Slot/R.Columns-.5)+Rand.FRandRange(-1.f,1.f);
        }
    }else if(Wolf){
        // Packs read the herd's past position. Close the gap on resting herds.
        const double Lag=H.PackLagM;
        const int K=Slot%R.PackSize;
        Along=-4.-Lag*.32-3.2*K+Rand.FRand();
        Across=((Slot/R.PackSize)&1?1:-1)*(5.+K*1.18+Rand.FRand()*4.);
    }else if(Resident){
        // Independent home offsets in an elongated grazing patch. The
        // carrying area comes from population and desired personal space.
        const double Span=R.SpacingM*R.SpacingM*Members/R.TrailWidthM;
        const double LengthShare=Rand.FRand();
        Along=LengthShare*Span-LagM;
        Across=(Rand.FRand()-.5)*R.TrailWidthM*FMath::Sqrt(4.*LengthShare*(1.-LengthShare));
    }else{
        // Historical census and winter passages have no individual roster.
        const double Row=Slot/R.Columns;
        const int Lane=((Slot%R.Columns)+R.Columns/2)%R.Columns-R.Columns/2;
        Along=Row*R.SpacingM-LagM+(Rand.FRand()-.5)*1.9+FMath::Abs(Lane)*1.3+
            3.8*FMath::Sin(Lane*1.5)+1.4*FMath::Sin(Row*.67+Lane);
        Across=(Lane+(Rand.FRand()-.5)*.53)*R.TrailWidthM/R.Columns+
            4.2*FMath::Sin(Row*.41)+FMath::Sin(Lane*2.5);
    }
    // Young travel with the parent, then disperse into the normal formation.
    if(!Resident&&Young&&Growth<1.&&!Health(Young->Parent,P.SystemDays,Year).Expired){
        const auto Parent=March(P,H,Young->Parent);
        const FVector Foot=Parent.Position-H.D*P.Radius();
        const double Gap=FamilyRules.SpacingM;
        const double Independence=Growth*Growth;
        Along=FMath::Lerp((Foot|H.Forward)-Gap,Along,Independence);
        Across=FMath::Lerp((Foot|Side)+(Young->Season%2?Gap:-Gap),Across,Independence);
    }
    Across+=(Resident?R.WanderM:.71)*FMath::Sin(Stride*R.SwayPerStride+Phase);
    const FVector D=(H.D+(H.Forward*Along+Side*Across)/P.Radius()).GetSafeNormal();
    const auto S=P.Sample(D,false);
    // Antlers come from the stored animal; a herd without range records draws
    // its sex from a stream keyed by route and place, and only adults carry them.
    bool Crowned=false;
    if(Life.Active()){
        const auto& Group=Wolf?Life.Wolves:Life.Elk;
        if(Group.IsValidIndex(Slot))Crowned=FRangeRules::Antlered(Wolf,Group[Slot].Male,Life.Step-Group[Slot].Born,Pasture.AdultSteps);
    }else if(!Wolf&&!Young){
        FRandomStream Sex(C.Key^uint32(Id)*0x85EBCA6Bu^0x53455821u);
        Crowned=Sex.FRand()<Pasture.MaleShare;
    }
    return {D*(P.Radius()+S.Height),FVector::VectorPlaneProject(H.Forward,D).GetSafeNormal(),Size,Stride,Id,Wolf,Elk.Thrift,Crowned};
}
}


void AGenesis::PrepareRanges()
{
    if(ActiveWorld<0||Inspect>=0||Comparing||(InSystem&&ActiveWorld!=Destination))return;
    if(Forming&&Birth->Sling.Ground)return; // Survey once the time lapse settles.
    auto& Map=Ranges.FindOrAdd(ActiveWorld);
    const bool NewMap=!Map||Map->Seed!=Seed||Map->Age!=AgeMyr||Map->Star!=Luminosity;
    if(NewMap||Map->Draft){
        // Establish corridors at the same orbital epoch on every visit, even
        // when a world is first inspected in winter. Restore the live sky.
        if(NewMap){if(Map&&Map->Year>0)SaveRanges();Map=MakeShared<Biosphere::FRangeMap>();}
        const double Date=SystemDays;
        SystemDays=0;AdvanceSystem(0);
        Map->Build(*this,InSystem);
        SystemDays=Date;AdvanceSystem(0);
    }
    // Direct visits and abbreviated flights finish the same draft on landing.
    if(!InSystem){Map->Published=true;Migration=Map;SettleRanges();}
}
void AGenesis::LeaveMigration()
{
    // Home runs both when retargeting in the orrery and when landing. Only
    // the latter can consume an unfinished survey of the selected world.
    for(auto It=Ranges.CreateIterator();It;++It)
        if(!It.Value()->Published&&(InSystem||It.Key()!=ActiveWorld))It.RemoveCurrent();
    if(Migration&&Migration->Winter)Biosphere::FWinter::Stop(*this);
    if(AnnualView&&Poses.IsValidIndex(ActiveWorld))Light=Poses[ActiveWorld].LocalSun;
    if(DayWatch&&Camera)Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias=0;
    if(DayWatch&&Plot)Plot->Dirty=true;
    ParkFirstDay();
    PatientSlot=FamilyRoot=-1;ReturnPhase=-1;
    WolfLens.Reset();
    Follow=-1;Descending=AnnualView=PackView=false;Atlas=Biosphere::EAtlas::Off;
}
bool AGenesis::WatchMigration(bool Next)
{
    using namespace Biosphere;
    LeaveMigration();PrepareRanges();
    if(!Migration||Migration->Tracks.IsEmpty()){
        LeaveMigration();Atlas=EAtlas::Routes;return false;
    }
    double Best=-DBL_MAX;
    int Selected=0;
    for(int I=0;I<Migration->Tracks.Num();I++){
        const auto H=Migration->Locate(*this,I);
        auto S=Sample(H.D);
        const double Score=(Light|H.D)*3.+(S.Zone==EZone::Steppe?1.3:0.)+
            FMath::Min(1.,H.Speed/19000.)-S.Cloud-S.Rock-S.Habitat().Trees*.42+(S.Habitat().Food?1.:0.);
        if(Score>Best){Selected=I;Best=Score;}
    }
    Follow=Picked=Next?(Picked+1)%Migration->Tracks.Num():Selected;
    Atlas=EAtlas::Routes;MarchTime=0;Descending=true;
    Flying=Ascending=false;FilmTime=0;Summit=FVector::ZeroVector;
    TrackMigration(0);Refresh();
    const auto& C=Migration->Tracks[Picked];
    UE_LOG(LogTemp,Display,TEXT("Tracking %s route=%d grazers=%d wolves=%d km=%.1f"),Grazers[C.Kind].Name,Picked,
        C.GrazersAlive(),C.WolvesAlive(),C.Length()/1000.);
    return true;
}
void AGenesis::TrackMigration(double Fraction)
{
    using namespace Biosphere;
    if(WolfLens)ResolveWolf();
    if(Follow<0||!Migration||!Migration->Tracks.IsValidIndex(Follow))return;
    const bool Observing=WolfLens&&WolfLens->Scope.Track==Follow;
    if(WolfLens&&!AnnualView&&!Observing&&FollowedWolfSlot()<0)return;
    const auto& R=RangeRules;
    if(Fraction>=0){
        const double T=FMath::Clamp((Fraction-.075)/.68,0.,1.);
        const double Z=.36*T+.64*T*T*(3.-2.*T);
        Requested=Altitude=FMath::Exp(FMath::Lerp(FMath::Loge(Radius()*2.56),FMath::Loge(FMath::Max(FloorMetres,R.ViewHeightM)),Z));
    }
    const auto H=Migration->Locate(*this,Follow);
    if(AnnualView){
        const auto& Route=Migration->Tracks[Follow];
        Axis=Route.At(Route.Length()*.5);
        Altitude=Requested=FMath::Min(Route.Length()*1.42,OrbitHeight()*.95);
        PitchOffset=Heading=0;
        // Orthographic-style survey lighting. Keep local noon at the centre
        // while the planet's true solar declination changes with the calendar.
        const double Declination=Poses[ActiveWorld].Season;
        const auto Meridian=FVector(Axis.X,Axis.Y,0.).GetSafeNormal();
        Light=Meridian*FMath::Sqrt(FMath::Max(0.,1.-Declination*Declination))+FVector::UpVector*Declination;
        return;
    }
    const double High=FMath::SmoothStep(50.,Radius()*.36,Altitude);
    const double Low=1.-FMath::SmoothStep(3.,8.,FMath::Loge(Altitude));
    const double Close=1.-FMath::SmoothStep(4.,48.,Altitude);
    const double Back=WolfLens?VitalLaw.CameraM*.35:Low*FMath::Lerp(38.,R.ViewDistanceM*(FamilyRoot>=0?.22:.42),Close);
    const double Offset=(PatientSlot>=0||WolfLens)?VitalLaw.CameraM:Low*FMath::Lerp(40.,R.ViewDistanceM,Close);
    const FVector Side=H.D^H.Forward;
    const double Sign=Migration->Winter?-1.:(Side|Light)>0?1.:-1.;
    FVector Target=H.D;
    if(WolfLens){
        const auto& Route=Migration->Tracks[Follow];
        if(Observing){
            const auto& Scope=WolfLens->Scope;
            const int Slot=Scope.Slot(Route.Life.Trail);
            FAnimal Subject{};
            if(Slot==INDEX_NONE||!Route.TrailMember(*this,H,Slot,Subject))return;
            Target=Subject.Position.GetSafeNormal();
        }else Target=Route.Member(*this,H,Route.Members+FollowedWolfSlot()).Position.GetSafeNormal();
    }
    else if(PatientSlot>=0)Target=Migration->Tracks[Follow].Member(*this,H,PatientSlot).Position.GetSafeNormal();
    else if(PackView&&Migration->Tracks[Follow].WolvesAlive()){
        const auto& Route=Migration->Tracks[Follow];
        int Lead=Route.Members+(Sign>0?R.PackSize:0);
        if(!Route.Present(Lead))Lead=Route.Members+Route.Life.Wolves.IndexOfByPredicate([](const auto& A){return A.Alive();});
        Target=Migration->Tracks[Follow].Member(*this,H,Lead).Position.GetSafeNormal();
    }
    auto Boom=Side*Sign*Offset-H.Forward*Back;
    if(WolfLens)Boom=WolfLens->ClearBoom(*this,Target,Boom.RotateAngleAxis(WolfLens->OrbitDeg,H.D));
    Axis=(Target+Boom/Radius()).GetSafeNormal();
    const auto N=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
    auto Aim=(H.Forward*FMath::Lerp(.92,.36,Close)-Side*Sign).GetSafeNormal();
    if(PatientSlot>=0||WolfLens){
        const auto Sight=(-Boom).GetSafeNormal();
        Aim=(Sight-(Axis^Sight)*VitalLaw.PanelOffset).GetSafeNormal();
    }
    Heading=FMath::RadiansToDegrees(FMath::Atan2(Aim|(Axis^N),Aim|N))*(1.-High);
    const auto Centre=Sample(Target,false);
    const double Lift=Sample(Axis,false).Height-Centre.Height;
    PitchOffset=FMath::RadiansToDegrees(FMath::Atan2(FMath::Sqrt(Back*Back+Offset*Offset),
        FMath::Max(1.,Altitude+Lift-(PatientSlot>=0?VitalLaw.AimM:1.0))))-BasePitch();
}


void AGenesis::DrawAtlas(AHearthHUD& Hud,int W,int H)
{
    using namespace Biosphere;
    using namespace Illumination;
    if(W<1||H<1||!Migration)return;
    if(WolfLens){DrawWolf(Hud,W,H);return;}
    if(PackHistory){DrawFamily(Hud,W,H);return;}
    if(DayWatch){DrawFirstDay(Hud,W,H);return;}
    if(PatientSlot>=0&&Migration->Tracks.IsValidIndex(Follow)){DrawBodyBook(Hud,W,H);return;}
    FSheet UI(Hud,*this,W,H);
    const float U=UI.U;
    const auto Box=[&](float X,float Y,float A,float B,FLinearColor C){UI.Rect(X/U,Y/U,A,B,C);};
    auto Line=[&](FVector2D A,FVector2D B,FLinearColor Tint,float Weight){
        Hud.DrawLine(A.X,A.Y,B.X,B.Y,Tint,Weight*U);
    };
    auto Jewel=[&](FVector2D Pt,float R,FLinearColor C){
        FVector2D V(R*U,0),Q(0,R*U);
        for(int K:{-1,1})for(int J:{-1,1})Line(Pt+V*K,Pt+Q*J,C,2.);
    };
    const auto Cam=Camera->GetActorQuat();
    const double F=.5*W/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
    auto Pixel=[&](FVector D,FVector2D& Pt){
        if((EyeMetres|D)<Radius())return false;
        const auto V=Cam.UnrotateVector(D*Radius()-EyeMetres);
        if(V.X<=0)return false;
        Pt={.5*W+F*V.Y/V.X,.5*H-F*V.Z/V.X};
        return Pt.X>-10&&Pt.Y>-10&&Pt.X<W+10&&Pt.Y<H+10;
    };
    const auto& Routes=Migration->Tracks;
    const auto& R=RangeRules;
    const bool Counts=Atlas==EAtlas::Population,Ore=Atlas==EAtlas::Minerals;
    const bool Surveying=Ore||Atlas==EAtlas::Biomes;
    const bool Near=Altitude<275;
    const int Selected=Routes.IsValidIndex(Picked)?Picked:0;
    if(Surveying&&!Near){
        // Sample the surface under the camera rays. Only front-facing cells get a glyph.
        TArray<FVector2D> Labels;
        for(double Y=10*U;Y<H;Y+=19*U)for(double X=10*U;X<W;X+=19*U){
            const FVector D=Cam.RotateVector(FVector(F,X-W*.5,H*.5-Y).GetSafeNormal());
            const double B=-(EyeMetres|D),Disc=B*B-EyeMetres.SizeSquared()+FMath::Square(Radius());
            if(B<=0||Disc<0)continue;
            const auto S=Sample((EyeMetres+D*(B-FMath::Sqrt(Disc))).GetSafeNormal());
            if(S.Height<0||(Ore&&S.Vein<.38))continue;
            const auto& Bio=S.Habitat();
            const FLinearColor C=FLinearColor::FromSRGBColor(Ore?Bio.Ore:Bio.Food?Bio.Leaves:S.Color);
            if(Ore)Jewel({X,Y},3+4*S.Vein,C*1.7f);
            else Box(X-5*U,Y-5*U,10,10,FLinearColor(C.R,C.G,C.B,.64f));
            if((Ore?S.Vein>.77:true)&&Y>160*U&&Y<H-200*U&&X>100*U&&X<W-100*U&&
                !Labels.ContainsByPredicate([&](FVector2D P){return FMath::Abs(P.X-X)<204*U&&FMath::Abs(P.Y-Y)<116*U;})){
                Labels.Add({X,Y});Box(X-75*U,Y-14*U,150,28,Ink);
                UI.Text(Ore?Bio.Mineral.Name:Bio.Name,X/U,Y/U,18,Ore?Gold:Ivory,.5f,134);
            }
        }
    }else if(!Near&&(Counts||Atlas==EAtlas::Routes)){
        TArray<FVector2D> Marked;
        for(int Pass=0;Pass<Routes.Num();Pass++){
            const int I=(Selected+Pass)%Routes.Num();
            const auto& Route=Routes[I];const auto A=Migration->Locate(*this,I);
            const bool Chosen=I==Selected;
            FVector2D Point;
            if(!Counts){
                const double From=FMath::Max(0.,A.Distance-Altitude*1.7);
                const double To=FMath::Min(Route.Length(),A.Distance+Altitude*1.7);
                const int Samples=FMath::Clamp(int((To-From)/(Altitude*.012)),30,350);
                FVector2D Prev=FVector2D::ZeroVector;
                bool Valid=false;
                for(int J=0;J<=Samples;J++){
                    FVector2D Now=FVector2D::ZeroVector;
                    const double D=FMath::Lerp(From,To,double(J)/Samples);
                    const bool Ok=Pixel(Route.At(D),Now);
                    if(Ok&&Valid){
                        const bool Past=(D-A.Distance)*A.Sign<=0;
                        if(Past||J%5<3){
                            Line(Prev,Now,Ink,Chosen?7:4);
                            Line(Prev,Now,Chosen?(Past?Gold:Ivory):Aqua,Chosen?3.6:1.7);
                        }
                    }
                    Valid=Ok;Prev=Now;
                }
            }
            if((Migration->Winter&&!Migration->Winter->At(I).Elk)||!Pixel(A.D,Point))continue;
            if(Counts){
                if(Point.X<64*U||Point.X>W-64*U||Point.Y<157*U||Point.Y>H-202*U)continue;
                if(Marked.ContainsByPredicate([&](FVector2D M){return FMath::Abs(M.X-Point.X)<93*U&&FMath::Abs(M.Y-Point.Y)<44*U;}))continue;
                Marked.Add(Point);
                Box(Point.X-39*U,Point.Y-16*U,78,32,Ink);
                UI.Text(FString::FromInt(Route.GrazersAlive()),Point.X/U,Point.Y/U,21,Chosen?Gold:Aqua,.5f,68);
            }else{
                const auto Arrow=Cam.UnrotateVector(A.Forward);
                const auto D=FVector2D(Arrow.Y,-Arrow.Z).GetSafeNormal();
                const auto Side=FVector2D(-D.Y,D.X);
                const double L=(Chosen?13:7)*U;
                for(int J:{-1,1}){
                    const auto Tip=Point+D*L,Tail=Point-D*L*.7+Side*L*.72*J;
                    Line(Tail,Tip,Ink,8);Line(Tail,Tip,Chosen?Gold:Aqua,4);
                }
                if(Chosen){
                    const auto Label=FVector2D(FMath::Clamp(Point.X+70*U,28.*U,W-240.*U),FMath::Clamp(Point.Y-68*U,165.*U,H-215.*U));
                    Line(Point+FVector2D(13,-13)*U,Label,Ivory,1.6f);
                    Box(Label.X,Label.Y-18*U,204,36,Ink);
                    UI.Icon(EGlyph::Paw,Label.X/U+19,Label.Y/U,17,Gold);
                    UI.Text(FString::Printf(TEXT("%s    %d"),Grazers[Route.Kind].Name,Migration->Winter?Migration->Winter->At(I).Elk:Route.GrazersAlive()),Label.X/U+38,Label.Y/U,19,Ivory,0,154);
                }
            }
        }
        // Villages and their head-counts; each count is kept by the folk step when a local day lands.
        if(Counts&&Folk)for(const auto& V:Folk->Villages){
            FVector2D Point;
            if(!V.Living||!Pixel(V.Direction,Point))continue;
            if(Point.X<64*U||Point.X>W-64*U||Point.Y<157*U||Point.Y>H-202*U)continue;
            if(Marked.ContainsByPredicate([&](FVector2D M){return FMath::Abs(M.X-Point.X)<93*U&&FMath::Abs(M.Y-Point.Y)<44*U;}))continue;
            Marked.Add(Point);
            Box(Point.X-46*U,Point.Y-16*U,92,32,Ink);
            Jewel(Point-FVector2D(29*U,0),5,Rose);
            UI.Text(FString::FromInt(V.Living),Point.X/U+9,Point.Y/U,21,Ivory,.5f,58);
        }
    }
    if(Atlas==EAtlas::Routes&&Follow>=0&&Altitude>32&&Altitude<275&&!(Migration->Winter&&Migration->Winter->River)){
        const auto Herd=Migration->Locate(*this,Follow);
        const auto& Route=Routes[Follow];
        const int Live=Migration->Winter?Migration->Winter->At(Follow).Wolves:
            Route.Life.Active()?Route.Life.Wolves.Num():R.PackSize*R.PackCount;
        for(int Pack=0;Pack*R.PackSize<Live;Pack++){
            int First=INDEX_NONE,Present=0;
            for(int K=Pack*R.PackSize;K<(Pack+1)*R.PackSize&&K<Live;K++){
                if(!Migration->Winter&&!Route.Present(Route.Members+K))continue;
                if(!Present++)First=K;
            }
            if(!Present)continue;
            const auto Lead=Route.Member(*this,Herd,Route.Members+First);
            const auto V=Cam.UnrotateVector(Lead.Position-EyeMetres);
            if(V.X<=0)continue;
            const FVector2D Point(.5*W+F*V.Y/V.X,.5*H-F*V.Z/V.X);
            const double X=Point.X+(Pack?1:-1)*108*U;
            if(X<80*U||X>W-80*U||Point.Y<147*U||Point.Y>H-225*U)continue;
            Line(Point,FVector2D(X,Point.Y+23*U),Ivory,1.5f);
            Box(X-63*U,Point.Y+10*U,126,28,Ink);
            UI.Text(FString::Printf(TEXT("Pack %02d   /   %d"),Pack+1,Present),X/U,Point.Y/U+24,17,Aqua,.5f,113);
        }
    }
    const TCHAR* Titles[]={TEXT("Field observation"),TEXT("Great migrations"),TEXT("Herd populations"),TEXT("Biomes"),TEXT("Mineral exposure")};
    const EGlyph Symbol=Ore?EGlyph::Crystal:Surveying?EGlyph::Leaf:EGlyph::Paw;
    const float Left=Theme.Margin,Right=UI.W-Theme.Margin;
    const float Top=Theme.Margin-10.f*(1.f-UI.Enter);
    const float Base=UI.H-95.f+8.f*(1.f-UI.Enter);
    const auto Height=Altitude>=1000?FString::Printf(TEXT("%.1f km"),Altitude/1000.):FString::Printf(TEXT("%.1f m"),Altitude);

    if(const auto* Era=Migration->Winter.Get()){
        if(const auto* Field=Era->River.Get()){
            const auto& B=*Field;
            const auto& K=Banks;
            auto Place=[&](FVector2D Pos,double Lift){
                const auto D=(B.Centre+(B.Across*Pos.X+B.Along*Pos.Y)/Radius()).GetSafeNormal();
                const auto V=Cam.UnrotateVector(D*(Radius()+Sample(D,false).Height+Lift)-EyeMetres);
                if(V.X<=0)return FVector2D(-500,-500);
                return FVector2D(.5*W+F*V.Y/V.X,.5*H-F*V.Z/V.X);
            };
            if(!B.Close&&B.Lens<.65){
                for(const auto& Mark:B.Prints){
                    if(Mark.Tick%(K.PrintEvery*2))continue;
                    const auto At=Place(Mark.Pos,.1);
                    auto Tint=Ink;
                    Tint.A=.22f*(1.f-float((B.Tick-Mark.Tick)/(K.Hz*K.TrackLife)));
                    Line(At,At+FVector2D(1,1),Tint,1.5);
                }
                for(int I=0;I<B.Group.Num();I++){
                    const auto& A=B.Group[I];
                    if(I>=B.AdultsAndYoung){
                        if(A.Tracking)Jewel(Place(A.Pos,2.),4,Gold);
                    }else if(A.FirstNew>=0||A.Failed>=0){
                        const auto At=Place(A.Pos,2.6);
                        Jewel(At,5,Ink);Jewel(At,3,A.FirstNew>=0?Aqua:Gold);
                        if(B.Social&&A.LastDrink>=0&&B.Tick-A.LastDrink<K.SipS*K.Hz){
                            const double Wave=(B.Tick-A.LastDrink)/(K.SipS*K.Hz);
                            auto Ring=Aqua;Ring.A=float(1.-Wave);
                            FVector2D Prev=FVector2D::ZeroVector;
                            for(int J=0;J<=24;J++){
                                const double Angle=J*UE_DOUBLE_PI/24.;
                                const auto Pt=At+FVector2D(FMath::Cos(Angle),FMath::Sin(Angle))*(6.+30.*Wave)*U;
                                if(J)Line(Prev,Pt,Ring,1.8f);
                                Prev=Pt;
                            }
                        }
                    }
                }
            }
            UI.Card(Left,Top,366,112,Aqua);
            UI.Text(TEXT("AFTER THE THAW    /    RANGE ")+FString::FromInt(B.Route+1),Left+20,Top+23,Theme.Caption,Aqua,0,322);
            UI.Text(B.Flow()?TEXT("The river moved"):TEXT("The old crossing"),Left+20,Top+55,Theme.Head,Ivory,0,328);
            UI.Text(FString::Printf(TEXT("%d elk    %d wolves    /    %.1f s"),B.AdultsAndYoung,B.PackSize,double(B.Tick)/K.Hz),Left+20,Top+86,18,Slate,0,326);
            UI.Card(Right-360,Top,360,112,Gold);
            UI.Text(B.Social?TEXT("SHARED KNOWLEDGE"):TEXT("INDIVIDUAL SEARCH"),Right-340,Top+23,Theme.Caption,Gold,0,320);
            UI.Text(FString::Printf(TEXT("%d / %d found new water"),B.Found,B.AdultsAndYoung),Right-340,Top+55,22,Ivory,0,320);
            UI.Text(FString::Printf(TEXT("%d by call    /    %d by parent"),B.ByCall,B.ByParent),Right-340,Top+86,18,Slate,0,322);
            UI.Card(Left,Base-99,484,98,Gold);
            const FString State=B.First>=0?FString::Printf(TEXT("Elk %02d drank first at %.1f s"),B.First+1,double(B.Group[B.First].FirstNew)/K.Hz):
                B.Wrong?FString(TEXT("Searching the dry channel")):B.Flow()?FString(TEXT("Returning to familiar ground")):FString(TEXT("Learning the water source"));
            UI.Text(State,Left+20,Base-75,21,Gold,0,446);
            int Tracking=0;
            for(const auto& V:B.Group)Tracking+=V.Tracking;
            UI.Text(FString::Printf(TEXT("%d tried the old bank    /    %d wolves tracking"),B.Wrong,Tracking),Left+20,Base-46,18,Ivory,0,446);
            UI.Bar(Left+20,Base-18,438,float(Era->Phase),Aqua);
            UI.Dock({{TEXT("R"),TEXT("Divert")},{TEXT("L"),TEXT("Sharing")},{TEXT("C"),TEXT("View")},{TEXT("P"),Era->Paused?TEXT("Resume"):TEXT("Pause")},{TEXT("J"),TEXT("Reverse")},{TEXT("Home"),TEXT("Reset")},{TEXT("Esc"),TEXT("Leave")}});
            return;
        }
        const auto& Local=Era->At(Selected);
        const auto& Total=Era->Totals[Era->Generation];
        UI.Card(Left,Top,382,112,Aqua);
        UI.Icon(EGlyph::Paw,Left+38,Top+44,34,Aqua);
        UI.Text(SolarWorlds[ActiveWorld].Name.ToUpper()+TEXT("   /   ICE AGE"),Left+70,Top+25,Theme.Caption,Aqua,0,282);
        UI.Text(FString::Printf(TEXT("Generation %d"),Era->Generation),Left+70,Top+55,Theme.Head,Ivory,0,285);
        UI.Text(FString::Printf(TEXT("Climate %+.1f C     |     Range %+.1f C"),Era->OffsetC,Local.Temperature),Left+22,Top+87,18,Slate,0,340);
        UI.Card(Right-334,Top,334,112,Gold);
        UI.Text(TEXT("ALL MIGRATION ROUTES"),Right-312,Top+25,Theme.Caption,Gold,0,288);
        UI.Text(FString::Printf(TEXT("%d elk     %d wolves"),Total.Elk,Total.Wolves),Right-312,Top+55,23,Ivory,0,290);
        UI.Text(FString::Printf(TEXT("Insulation    %.0f%%   /   %.0f%%"),100.*Total.Fur,100.*Total.Ruff),Right-312,Top+86,18,Slate,0,284);
        UI.Card(Left,Base-101,476,100,Gold);
        UI.Text(FString::Printf(TEXT("%s   /   Range %02d    %s"),Grazers[Routes[Selected].Kind].Name,Selected+1,Local.Elk?TEXT(""):TEXT("LOCALLY EXTINCT")),Left+20,Base-77,19,Gold,0,434);
        UI.Text(FString::Printf(TEXT("%d elk    %d wolves    |    %.0f km travelled"),Local.Elk,Local.Wolves,Local.TravelKm),Left+20,Base-48,19,Ivory,0,436);
        UI.Bar(Left+20,Base-20,430,float(Era->Phase),Aqua);
        UI.Dock({{TEXT("P"),Era->Paused?TEXT("Resume"):TEXT("Pause")},{TEXT("J"),TEXT("Reverse")},{TEXT("X"),TEXT("Next range")},{TEXT("C"),TEXT("Pack")},{TEXT("Home"),TEXT("Replay")},{TEXT("F6"),TEXT("Leave")}});
        return;
    }
    UI.Card(Left,Top,345,107,Gold);
    UI.Icon(Symbol,Left+38,Top+45,36,Gold);
    UI.Text(SolarWorlds[ActiveWorld].Name.ToUpper()+TEXT("    /    ATLAS"),Left+72,Top+25,Theme.Caption,Gold,0,251);
    UI.Text(AnnualView?TEXT("Seasons at noon"):PackView?TEXT("On the trail"):Titles[int(Atlas)],Left+72,Top+54,Theme.Head,Ivory,0,251);
    UI.Text(AnnualView&&Migration->Year>0?FString::Printf(TEXT("Year %.1f    /    Shift F2 removes wolves"),(Migration->Through-Migration->Epoch)/Migration->Year):Height+TEXT("    /    ")+Here.Habitat().Name,Left+21,Top+85,Theme.Small,Slate,0,300);

    UI.Card(Right-271,Top,271,107,Aqua);
    UI.Icon(EGlyph::Sun,Right-239,Top+28,23,Aqua);
    UI.Text(Poses[ActiveWorld].NorthSeason()+TEXT(" in the north"),Right-218,Top+28,Theme.Body,Ivory,0,197);
    UI.Text(FString::Printf(TEXT("Day %.2f"),SystemDays),Right-250,Top+61,22,Ivory,0,148);
    UI.Text(FString::Printf(TEXT("%+.0f °C"),LocalTemperature(ActiveWorld,Axis.Z,Here.Height)),Right-20,Top+61,22,Aqua,1,78);
    UI.Text(ClockPaused?TEXT("Paused"):TimeRate<0?TEXT("Rewinding"):AnnualView?TEXT("Year in motion"):TEXT("Local time"),
        Right-250,Top+87,Theme.Small,Slate,0,229);

    FString Summary,Detail;
    double Progress=-1.;
    if(Surveying){
        Summary=FString::Printf(TEXT("%s    /    %s"),Here.Habitat().Name,Here.Habitat().Mineral.Name);
        Detail=Ore?TEXT("Larger diamonds are richer.    Q    Visit an outcrop"):TEXT("Land cover reflects temperature and rainfall.");
    }else if(Routes.IsEmpty()){
        Summary=TEXT("No connected grazing grounds");
        Detail=TEXT("Choose another world to follow a herd.");
    }else if(Counts){
        int Total=0,Packs=0;for(const auto& C:Routes){Total+=C.GrazersAlive();Packs+=C.WolvesAlive();}
        Summary=FString::Printf(TEXT("%d herds      %d elk      %d wolves"),Routes.Num(),Total,Packs);
        const auto Census=Migration->Locate(*this,Selected).Census;
        Detail=FString::Printf(TEXT("Herd %02d    /    %d trait groups    /    %.0f%% water thrift"),
            Selected+1,Census.Occupied,100.*Census.Mean);
        if(Folk&&!Folk->Villages.IsEmpty())
            Detail=FString::Printf(TEXT("%s folk in %d villages    /    "),*FString::FormatAsNumber(FolkLiving),Folk->Villages.Num())+Detail;
    }else{
        const auto& C=Routes[Selected];
        const auto A=Migration->Locate(*this,Selected);
        const double Travelled=A.Sign>0?A.Distance:C.Length()-A.Distance;
        Progress=Travelled/FMath::Max(1.,C.Length());
        Summary=FString::Printf(TEXT("%s   %02d      %d elk      %d wolves"),Grazers[C.Kind].Name,Selected+1,C.GrazersAlive(),C.WolvesAlive());
        Detail=FString::Printf(TEXT("%s    /    %.0f of %.0f km    /    %.1f km per day"),
            A.Speed<10?TEXT("Grazing"):A.Sign>0?TEXT("Summer range"):TEXT("Winter range"),
            Travelled*.001,C.Length()*.001,A.Speed*.001);
    }
    if(!Counts&&!Surveying&&Routes.IsValidIndex(Selected)&&Routes[Selected].Life.Active()){
        const auto& C=Routes[Selected];const auto& L=C.Life;
        Summary=FString::Printf(TEXT("Range %02d    %d elk    %d wolves    %.0f%% grass"),Selected+1,C.GrazersAlive(),C.WolvesAlive(),100.*L.Cover());
        Detail=Migration->WriteFailed?TEXT("Save incompatible    /    original preserved"):
            FString::Printf(TEXT("+%d calves    %d hunted    %d starved    %d other deaths"),L.Calves,L.Hunted,L.Starved,L.Lost);
    }
    const float Y=Base-(Progress>=0?97:82);
    UI.Card(Left,Y,493,Base-Y,Gold);
    UI.Text(Summary,Left+21,Y+26,21,Gold,0,451);
    UI.Text(Detail,Left+21,Y+54,17,Ivory,0,451);
    if(Progress>=0)UI.Bar(Left+21,Y+75,451,float(Progress),Aqua);
    UI.Dock({{TEXT("O"),TEXT("Layers")},{TEXT("Y"),TEXT("Follow")},{TEXT("X"),TEXT("Next herd")},{TEXT("Up"),TEXT("Villages")},
        {TEXT("C"),PackView?TEXT("Herd"):TEXT("Wolves")},{Follow>=0&&LiveRanges?TEXT("L"):TEXT("F7"),Follow>=0&&LiveRanges?TEXT("Wolf family"):TEXT("Thaw")},{TEXT("U"),TEXT("Year")},{TEXT("F6"),TEXT("Ice age")},{TEXT("Enter"),TEXT("Body")},
        {TEXT("F"),TEXT("Release")},{TEXT("P"),ClockPaused?TEXT("Resume"):TEXT("Pause")},
        {TEXT("J"),TimeRate<0?TEXT("Forward"):TEXT("Rewind")},{TEXT("R"),TEXT("First day")}});
}

void AGenesis::WatchYear()
{
    if(Follow<0&&!WatchMigration())return;
    AnnualView=!AnnualView;
    Atlas=Biosphere::EAtlas::Routes;PackView=false;
    Descending=!AnnualView;MarchTime=0;
    Light=Poses[ActiveWorld].LocalSun;
    TrackMigration(0);Refresh();
}
