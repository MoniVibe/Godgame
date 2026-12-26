#include "FolkNear.h"
#include "Genesis.h"
#include "Illumination.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "SheetBrush.h"
#include "HAL/PlatformTime.h"
#include "Algo/Unique.h"
#include "Algo/StableSort.h"
#include "FolkNames.h"
#include "FolkView.h"
#include "FolkWords.h"

namespace
{
using namespace Biosphere;
// Integer hash: stable on every build, no random stream.
uint32 Stir(uint32 A,uint32 B)
{
    uint32 H=A*0x9E3779B1u^(B+0x7F4A7C15u+(A<<6)+(A>>2));
    H^=H>>16;H*=0x85EBCA6Bu;H^=H>>13;H*=0xC2B2AE35u;H^=H>>16;
    return H;
}
double Unit(uint32 H){return (H>>8)*(1./16777216.);}
FVector2D Polar(double R,double A){return FVector2D(R*FMath::Cos(A),R*FMath::Sin(A));}
FVector2D Ring(uint32 Key,int32 Id,uint32 Salt,double R){return Polar(R,2.*UE_DOUBLE_PI*Unit(Stir(Stir(Key,uint32(Id)),Salt)));}
enum ESalt:uint32 { HomeSalt=1,SpotSalt=2,SeatSalt=3,BesideSalt=4,ForageSalt=5,CourtSalt=6 };
// A death's cause in the words the village panel uses (FolkView.cpp keeps the same list for its feed).
// A place a group is put down round, with the radius of its leader: the spiral search for it resumes where the last
// search for the same place and radius ended, since a spot taken once stays taken while a plan is laid.
// Solves the 2x2 system [Je Jn] x = V.
bool Solve(FVector2D Je,FVector2D Jn,FVector2D V,FVector2D& X)
{
    const double Det=Je.X*Jn.Y-Je.Y*Jn.X;
    if(FMath::Abs(Det)<1e-12)return false;
    X=FVector2D((V.X*Jn.Y-V.Y*Jn.X)/Det,(Je.X*V.Y-Je.Y*V.X)/Det);
    return true;
}
}

namespace Biosphere
{
void FFolkNearLayout::Found(const FSettlement& V)
{
    const auto& L=FolkNearLaw;
    Key=V.Key;
    Slots=FMath::Max(16,FMath::CeilToInt(V.Founders*L.HomeSlotsPerFounder));
    // Sunflower spiral: one spot per HomeSpacingM squared of ground, the first ones at the commons' edge.
    Spiral=L.HomeSpacingM/FMath::Sqrt(UE_DOUBLE_PI);
    Start=FMath::Square(L.CommonsM/Spiral);
    Turn=2.*UE_DOUBLE_PI*Unit(Stir(Key,1));
    HomesM=Spiral*FMath::Sqrt(Slots-1+Start);
    ForageInM=HomesM+L.ForageGapM;ForageOutM=ForageInM+L.ForageDepthM;
    SourceRingM=ForageOutM+L.SourceM;ExploreRingM=SourceRingM+L.ExploreM;
    ExtentM=ExploreRingM+2.*L.AdultMarkerM;
    const double Place=2.*UE_DOUBLE_PI*Unit(Stir(Key,2));
    Teach=Polar(L.PlaceM,Place);Make=Polar(L.PlaceM,Place+2.*UE_DOUBLE_PI/3.);Build=Polar(L.PlaceM,Place+4.*UE_DOUBLE_PI/3.);
    const double First=2.*UE_DOUBLE_PI*Unit(Stir(Key,3));
    for(int J=0;J<FFolkLaw::NearbySources;J++){
        const double A=First+J*UE_DOUBLE_PI/2.+FMath::DegreesToRadians(L.SourceTurnDeg)*(2.*Unit(Stir(Key,10+J))-1.);
        Sources[J]=Polar(SourceRingM,A);Explore[J]=Polar(ExploreRingM,A);
    }
    for(int S=0;S<Matter::SubstanceCount;S++)Ground[S]=Polar(ForageInM-L.GroundSpotM,2.*UE_DOUBLE_PI*Unit(Stir(Key,40+S)));
    Homes.Reset();
}
void FFolkNearLayout::House(TConstArrayView<int32> Keys)
{
    // Each household hashes to a spot and takes the first free one after it, in key order:
    // the same households always get the same homes.
    Homes.Reset();Homes.Reserve(Keys.Num());
    TBitArray<> Taken(false,Slots);
    for(const int32 K:Keys){
        const int First=int(Stir(Key,uint32(K))%uint32(Slots));
        int Free=INDEX_NONE;
        for(int T=0;T<Slots&&Free<0;T++){const int S=(First+T)%Slots;if(!Taken[S])Free=S;}
        if(Free<0)Free=Taken.Add(true);else Taken[Free]=true;
        Homes.Add(K,Free);
    }
}
FVector2D FFolkNearLayout::Slot(int K) const
{
    const double Golden=UE_DOUBLE_PI*(3.-FMath::Sqrt(5.));
    return Polar(Spiral*FMath::Sqrt(K+Start),Turn+K*Golden);
}
double FFolkNear::FGround::Height(FVector2D At) const
{
    if(Grid<2||Heights.Num()!=Grid*Grid)return 0;
    const double X=FMath::Clamp((At.X+Extent)/Cell,0.,Grid-1.001),Y=FMath::Clamp((At.Y+Extent)/Cell,0.,Grid-1.001);
    const int I=int(X),J=int(Y);
    const double U=X-I,V=Y-J;
    auto H=[&](int A,int B){return double(Heights[A+B*Grid]);};
    return FMath::Lerp(FMath::Lerp(H(I,J),H(I+1,J),U),FMath::Lerp(H(I,J+1),H(I+1,J+1),U),V);
}
FVector FFolkNear::FGround::Point(FVector2D At,double Lift) const
{
    const FVector D=(Up+(East*At.X+North*At.Y)/Radius).GetSafeNormal();
    return D*(Radius+Height(At)+Lift);
}
bool FFolkNearEye::Project(const FVector& P,FVector2D& Px,double& Depth) const
{
    const FVector D=P-Eye;
    Depth=D|Forward;
    if(Depth<=0)return false;
    Px=FVector2D(.5*W+Focal*(D|Right)/Depth,.5*H-Focal*(D|Up)/Depth);
    return true;
}
bool FFolkNearDisc::Holds(FVector2D Px) const
{
    FVector2D UV;
    return Solve(A,B,Px-C,UV)&&UV.SizeSquared()<=1.;
}
EFolkAct FFolkNear::Act(const FFolkMap& M,const FFolk& F)
{
    const auto& R=M.Catalogue();
    return F.Days&&F.Option!=255&&R.Act.IsValidIndex(F.Option)?R.Act[F.Option]:EFolkAct::None;
}
bool FFolkNear::Paired(const FFolkMap& M,const FSettlement& V,int Slot,EFolkAct With)
{
    const int16 T=V.Folk[Slot].Target;
    if(!V.Folk.IsValidIndex(T))return false;
    const auto& O=V.Folk[T];
    return O.Alive()&&O.Target==Slot&&Act(M,O)==With;
}
int FFolkNear::Doing(EFolkAct A)
{
    switch(A){
    case EFolkAct::Forage: return 1;
    case EFolkAct::Gather: case EFolkAct::Study: return 2;
    case EFolkAct::Make: case EFolkAct::Build: return 3;
    case EFolkAct::Teach: case EFolkAct::Learn: return 4;
    case EFolkAct::Court: case EFolkAct::Raise: return 5;
    case EFolkAct::Explore: return 6;
    case EFolkAct::Ask: case EFolkAct::Share: case EFolkAct::Give: return 7;
    default: return 0; // resting, or waiting for a need or an event
    }
}
void FFolkNear::Tick(const FFolkMap& M,int InVillage,bool InNight,EFolkTint InTint,double Seconds)
{
    Moved.Reset();Rebuilt=false;++Serial;Clock+=FMath::Max(0.,Seconds);
    if(!M.Villages.IsValidIndex(InVillage)){const uint32 Keep=Serial;Reset();Serial=Keep;return;}
    const auto& V=M.Villages[InVillage];
    // A new visit (or a map that is not the one seen) starts with everyone already at their spots. So does a jump
    // of more than one day (the map catching up after time was skipped): those days were not watched.
    const bool Start=Map!=&M||Village!=InVillage||M.Day<Day||M.Day>Day+1||Layout.Key!=V.Key;
    if(Start){
        // What is counted per day (history, soul trace) and the villages table keep themselves: each starts again on its own
        // when the map or the village changes, never because days passed quickly.
        const uint32 Keep=Serial;
        FGround Kept=MoveTemp(Ground);
        FFolkHistory KeptHistory=MoveTemp(History);FFolkSoulTrace KeptTrace=MoveTemp(Trace);FFolkVillageTable KeptTable=MoveTemp(Table);
        Reset();Serial=Keep;Ground=MoveTemp(Kept);
        History=MoveTemp(KeptHistory);Trace=MoveTemp(KeptTrace);Table=MoveTemp(KeptTable);
        Map=&M;Village=InVillage;Layout.Found(V);
    }
    // A replan starts when the village, its day, night or the colour key changes. Started fresh, or ticked without time,
    // it finishes at once; while people walk it is spread over frames, PackTriesPerFrame spots at a time, starting on
    // the next frame. Until it finishes everyone keeps walking to their last goal; the goals it ends with are the same.
    bool Fresh=false;
    if(Start||Day!=M.Day||Night!=InNight||Tint!=InTint||Marks.Num()!=V.Folk.Num()){
        Day=M.Day;Night=InNight;Tint=InTint;
        Begin(M,V,Start);Fresh=true;
    }
    const bool AtOnce=Start||Seconds<=0;
    if(Planning&&(AtOnce||!Fresh)&&Pack(V,AtOnce?MAX_int64:FolkNearLaw.PackTriesPerFrame)){Finish();Rebuilt=true;}
    // Walk toward the goal the simulation gave; the view never picks a new one.
    Walking=0;
    const double Step=FolkNearLaw.WalkMps*FMath::Max(0.,Seconds);
    if(Step<=0)return;
    for(int S=0;S<Marks.Num();S++){
        auto& K=Marks[S];
        if(!K.Id)continue;
        const FVector2D D=K.Goal-K.At;
        const double Len=D.Size();
        if(Len<=0)continue;
        if(Len<=Step)K.At=K.Goal;else{K.At+=D*(Step/Len);++Walking;}
        Moved.Add(S);
    }
}
void FFolkNear::Begin(const FFolkMap& M,const FSettlement& V,bool Start)
{
    const auto& L=FolkNearLaw;
    const int N=V.Folk.Num();
    const uint32 Key=V.Key;
    Household.Init(0,N);Provider.Init(-1,N);
    // Life stage and marker radius, read once per person.
    Grown.SetNumUninitialized(N);Marker.SetNumUninitialized(N);
    for(int S=0;S<N;S++){
        const auto& F=V.Folk[S];
        Grown[S]=F.Alive()&&M.Adult(F);
        Marker[S]=L.AdultMarkerM*(Grown[S]?1.:L.ChildMarkerShare);
    }
    // Households: a partnered pair shares one (keyed by the lower id), a single adult has their own,
    // a child lives with the adult who feeds it (mother, then father, then keeper, as Provided reads).
    auto AdultKey=[&](int S){
        const auto& F=V.Folk[S];
        const int16 P=F.Partner;
        if(V.Folk.IsValidIndex(P)&&V.Folk[P].Alive()&&V.Folk[P].Partner==S)return FMath::Min(F.Life.Id,V.Folk[P].Life.Id);
        return F.Life.Id;
    };
    for(int S=0;S<N;S++){
        const auto& F=V.Folk[S];
        if(!F.Alive()||Grown[S])continue;
        if(F.Life.Parent&&FFolkMap::Linked(V,F.Mother,F.Life.Parent))Provider[S]=F.Mother;
        else if(F.Father&&FFolkMap::Linked(V,F.Sire,F.Father))Provider[S]=F.Sire;
        else if(F.Keeper&&FFolkMap::Linked(V,F.Kept,F.Keeper))Provider[S]=F.Kept;
    }
    // The one who feeds a child can be a child too (a parent below adult body age): follow the chain
    // to the first person nobody feeds. A provider is always older, so the chain ends; it is bounded anyway.
    auto Head=[&](int S){for(int Step=0;Step<N&&Provider[S]>=0;Step++)S=Provider[S];return S;};
    Keys.Reset();Keys.Reserve(N);
    for(int S=0;S<N;S++)if(V.Folk[S].Alive()){Household[S]=AdultKey(Head(S));Keys.Add(Household[S]);}
    Keys.Sort();
    Keys.SetNum(Algo::Unique(Keys));
    Layout.House(Keys);
    // Places. Each person gets the spot of their place (Seed), or stands beside someone (Beside): a learner beside
    // their teacher, a fed child beside the one who feeds it, the younger of a courting pair beside the elder.
    Seed.Init(FVector2D::ZeroVector,N);
    Beside.Init(-1,N);
    auto Home=[&](int S){return Layout.Home(Household[S]);};
    auto Forage=[&](int32 Id){
        const uint32 H=Stir(Stir(Key,uint32(Id)),ForageSalt);
        const double R=FMath::Sqrt(FMath::Lerp(FMath::Square(Layout.ForageInM),FMath::Square(Layout.ForageOutM),Unit(H)));
        return Polar(R,2.*UE_DOUBLE_PI*Unit(Stir(H,1)));
    };
    auto Material=[&](int Sub,int S){
        for(int J=0;J<FMath::Min<int>(V.Found,FFolkLaw::NearbySources);J++)if(V.Sources[J]==Sub)return Layout.Sources[J];
        if(Sub==V.Plant)return Forage(V.Folk[S].Life.Id);
        if(Sub>=0&&Sub<Matter::SubstanceCount)return Layout.Ground[Sub];
        return Home(S);
    };
    for(int S=0;S<N;S++){
        const auto& F=V.Folk[S];
        if(!F.Alive())continue;
        if(Night){Seed[S]=Home(S);continue;} // at night at home: the household packs as a unit round its home spot (below)
        const int32 Id=F.Life.Id;
        const EFolkAct A=Act(M,F);
        if(A==EFolkAct::Learn&&Paired(M,V,S,EFolkAct::Teach)){Beside[S]=F.Target;continue;}
        if(Provider[S]>=0&&A!=EFolkAct::Teach){Beside[S]=Provider[S];continue;}
        const bool Courting=A==EFolkAct::Court&&Paired(M,V,S,EFolkAct::Court);
        if(Courting&&Id>V.Folk[F.Target].Life.Id){Beside[S]=F.Target;continue;}
        switch(A){
        case EFolkAct::Forage: Seed[S]=Forage(Id);break;
        case EFolkAct::Gather: case EFolkAct::Study: Seed[S]=Material(F.Subject,S);break;
        case EFolkAct::Make: Seed[S]=Layout.Make;break;
        case EFolkAct::Build: Seed[S]=Layout.Build;break;
        case EFolkAct::Teach: case EFolkAct::Learn: Seed[S]=Layout.Teach;break;
        case EFolkAct::Court: Seed[S]=Courting?(Home(S)+Home(F.Target))*.5:Home(S);break; // a pair meets halfway between their homes
        case EFolkAct::Explore: Seed[S]=Layout.Explore[FMath::Min<int>(V.Found,FFolkLaw::NearbySources-1)];break;
        case EFolkAct::Ask: case EFolkAct::Share: case EFolkAct::Give: Seed[S]=FVector2D::ZeroVector;break;
        default: Seed[S]=Home(S);break; // resting, tending a child at home, or waiting for a need or an event
        }
    }
    // Who leads each group of people standing together. Chains end at someone beside nobody; a loop
    // (which state should not produce) is cut where it closes.
    Root.Init(-1,N);
    for(int S=0;S<N;S++){
        if(!V.Folk[S].Alive())continue;
        int R=S;
        for(int Step=0;Beside[R]>=0;Step++){
            if(Step>N){Beside[R]=-1;break;}
            R=Beside[R];
        }
        Root[S]=R;
    }
    // Each group is laid out round its leader, everyone touching whom they are beside where there is room.
    // Groups are then put down in leader id order, each at the free spot nearest its place, so discs at most touch.
    GroupHead.Init(-1,N);GroupNext.Init(-1,N);
    for(int S=N-1;S>=0;S--)if(Root[S]>=0&&Root[S]!=S){GroupNext[S]=GroupHead[Root[S]];GroupHead[Root[S]]=S;}
    Leaders.Reset();
    for(int S=0;S<N;S++)if(Root[S]==S)Leaders.Add(S);
    // At night nobody stands beside anyone: a household is put down together, its adults first, each person at the free
    // spot nearest its home, so a large household fills the room round its home instead of looking for room for a shape.
    if(Night)Leaders.Sort([&](int A,int B){
        if(Household[A]!=Household[B])return Household[A]<Household[B];
        if(Grown[A]!=Grown[B])return Grown[A]>Grown[B];
        return V.Folk[A].Life.Id<V.Folk[B].Life.Id;
    });
    else Leaders.Sort([&](int A,int B){return V.Folk[A].Life.Id<V.Folk[B].Life.Id;});
    // Placed discs, in a square grid of cells one adult disc and gap across over the layout; a disc past the grid is
    // filed in its edge cell. Two discs can only touch within one cell of each other, so the 3 x 3 cells round a spot
    // hold every disc that can block it.
    Cell=2.*L.AdultMarkerM+L.PackGapM;Half=Layout.ExtentM+Cell;
    Side=FMath::Max(1,FMath::CeilToInt(2.*Half/Cell));
    Cells.Init(-1,Side*Side);Next.Reset();Spot.Reset();Size.Reset();
    Goal.Init(FVector2D::ZeroVector,N);Resume.Reset();Packed=0;Planning=true;Starting=Start;
    // Colour groups.
    Houses.Reset();
    if(Tint==EFolkTint::House){
        // The leading houses by standing get the colours; the rest share the last.
        RankHouses(M,V,Houses);
        if(Houses.Num()>FFolkNearLaw::Tints-1)Houses.SetNum(FFolkNearLaw::Tints-1);
    }
    // Marks: one per living person, from the plan's first frame. A person new to the view mid-visit appears beside whom
    // they stand beside, or else at their place, and stands there until the plan gives them a goal; on a fresh visit
    // everyone is put on their goal when the plan finishes.
    Marks.SetNum(N);
    Living=0;Gone.Reset();
    for(int S=0;S<N;S++){
        auto& K=Marks[S];
        const auto& F=V.Folk[S];
        if(K.Id&&(!F.Alive()||K.Id!=F.Life.Id))Gone.Add(K.Id,K.At); // where the dead last stood, for their event's mark
        if(!F.Alive()){K=FMark();continue;}
        ++Living;
        if(K.Id!=F.Life.Id){
            K=FMark();K.Id=F.Life.Id;
            const int16 P=Beside[S];
            K.At=!Start&&P>=0&&Marks[P].Id==V.Folk[P].Life.Id?Marks[P].At+Ring(Key,F.Life.Id,BesideSalt,Marks[P].Radius+Marker[S]+L.PackGapM):Seed[S];
            K.Goal=K.At;
        }
        K.Radius=float(Marker[S]);
        switch(Tint){
        case EFolkTint::House:{
            const int G=Houses.IndexOfByPredicate([&](const FFolkHouseRow& H){return H.House==F.House;});
            K.Tint=uint8(G>=0?G:FFolkNearLaw::Tints-1);break;
        }
        case EFolkTint::Doing: K.Tint=uint8(Doing(Act(M,F)));break;
        case EFolkTint::Hunger: K.Tint=uint8(FMath::Min<int>(F.Life.Lean,FFolkNearLaw::HungerBands-1));break;
        default: K.Tint=0;break;
        }
    }
}
bool FFolkNear::Pack(const FSettlement& V,int64 Budget)
{
    const auto& L=FolkNearLaw;
    const uint32 Key=V.Key;
    auto Index=[&](double X){return FMath::Clamp(FMath::FloorToInt((X+Half)/Cell),0,Side-1);};
    // Whether a disc of radius R fits at P. When it does not, Reach says how far from From (the spot P was searched round)
    // the first blocking disc still blocks: every spot nearer From than Reach is blocked by it too (triangle inequality).
    auto Free=[&](FVector2D P,double R,FVector2D From,double& Reach){
        const int X=Index(P.X),Y=Index(P.Y);
        for(int J=FMath::Max(0,Y-1);J<=FMath::Min(Side-1,Y+1);J++)for(int I=FMath::Max(0,X-1);I<=FMath::Min(Side-1,X+1);I++)
            for(int32 K=Cells[I+J*Side];K>=0;K=Next[K]){
                const double Need=FMath::Square(Size[K]+R+L.PackGapM)-1e-6;
                if(FVector2D::DistSquared(Spot[K],P)>=Need)continue;
                Reach=FMath::Sqrt(FMath::Max(0.,Need))-FVector2D::Distance(Spot[K],From);
                return false;
            }
        return true;
    };
    // The first spiral spot at least Reach from its centre (spot K lies PackStepM * sqrt(K) out).
    auto Past=[&](double Reach,int K){
        const double R=Reach-1e-7;
        return R<=0?K+1:FMath::Max(K+1,int(FMath::Min(4e5,FMath::CeilToDouble(FMath::Square(R/L.PackStepM)))));
    };
    auto Put=[&](FVector2D P,double R){
        const int32 K=Spot.Add(P);Size.Add(R);
        int32& H=Cells[Index(P.X)+Index(P.Y)*Side];Next.Add(H);H=K;
    };
    const double Golden=UE_DOUBLE_PI*(3.-FMath::Sqrt(5.));
    int64 Tries=0;
    for(;Packed<Leaders.Num()&&Tries<Budget;Packed++){
        const int Lead=Leaders[Packed];
        // The group's own shape: breadth first from the leader, members in id order round whom they stand beside.
        Members.Reset();Members.Add(Lead);
        Rest.Reset();
        for(int32 S=GroupHead[Lead];S>=0;S=GroupNext[S])Rest.Add(S);
        if(Rest.Num()){
            Rest.Sort([&](int A,int B){return V.Folk[A].Life.Id<V.Folk[B].Life.Id;});
            for(int Q=0;Q<Members.Num();Q++)for(const int S:Rest)if(Beside[S]==Members[Q])Members.Add(S);
        }
        Offset.Reset();Radii.Reset();
        for(const int S:Members){
            const double R=Marker[S];
            FVector2D At=FVector2D::ZeroVector;
            if(S!=Lead){
                const int P=Members.IndexOfByKey(Beside[S]); // members are laid out in order, so this is its offset's index
                const double Turn0=2.*UE_DOUBLE_PI*Unit(Stir(Stir(Key,uint32(V.Folk[S].Life.Id)),BesideSalt));
                bool Found=false;
                for(int Ring=0;Ring<12&&!Found;Ring++){
                    const double D=Radii[P]+R+L.PackGapM+Ring*(2.*R+L.PackGapM);
                    for(int K=0;K<24&&!Found;K++){
                        const FVector2D Try=Offset[P]+Polar(D,Turn0+K*UE_DOUBLE_PI/12.);
                        bool Clear=true;
                        for(int O=0;O<Offset.Num()&&Clear;O++)Clear=FVector2D::DistSquared(Offset[O],Try)>=FMath::Square(Radii[O]+R+L.PackGapM)-1e-6;
                        if(Clear){At=Try;Found=true;}
                    }
                }
                if(!Found)At=Offset[P];
            }
            Offset.Add(At);Radii.Add(R);
        }
        // The free spot nearest the place: the first spot of a sunflower spiral out from it where every member fits.
        // Spots provably blocked are passed over without a test (Past), and spots where the leader alone was blocked stay
        // blocked, so a later search for the same place and leader radius starts after them. Same spot as testing each.
        const FVector2D Base=Seed[Lead];
        const FVector Here(Base.X,Base.Y,Radii[0]);
        int32& First=Resume.FindOrAdd(Here,0);
        FVector2D At=Base;
        int LeaderFree=-1;
        for(int K=First;K<200000;){
            const FVector2D Try=Base+Polar(L.PackStepM*FMath::Sqrt(double(K)),K*Golden);
            double Reach=0;++Tries;
            if(!Free(Try,Radii[0],Base,Reach)){K=Past(Reach,K);continue;}
            if(LeaderFree<0)LeaderFree=K;
            int Blocked=-1;
            for(int I=1;I<Offset.Num()&&Blocked<0;I++){++Tries;if(!Free(Try+Offset[I],Radii[I],Base+Offset[I],Reach))Blocked=I;}
            if(Blocked<0){At=Try;break;}
            K=Past(Reach,K);
        }
        if(LeaderFree>=0)First=LeaderFree;
        for(int I=0;I<Members.Num();I++){Goal[Members[I]]=At+Offset[I];Put(At+Offset[I],Radii[I]);}
    }
    if(Packed<Leaders.Num())return false;
    Planning=false;
    return true;
}
void FFolkNear::Finish()
{
    for(int S=0;S<Marks.Num();S++){
        auto& K=Marks[S];
        if(!K.Id)continue;
        K.Goal=Goal[S];
        if(Starting)K.At=Goal[S];
    }
}
void FFolkNear::Screen(const FFolkNearEye& E,TArray<FFolkNearDisc>& Out) const
{
    // Each disc is the projected ellipse of its ground circle (its east and north radius), grown about its centre
    // when it would be narrower than the floor. Discs behind the camera are left out; off-screen ones stay, so a
    // family line can run to them.
    Out.Reset();
    if(Ground.Radius<=1||E.Focal<=0)return;
    const auto& L=FolkNearLaw;
    const double Floor=L.AdultFloorPx*E.H/720.;
    Out.Reserve(Living);
    for(int S=0;S<Marks.Num();S++){
        const auto& K=Marks[S];
        if(!K.Id)continue;
        FFolkNearDisc D;D.Slot=S;
        FVector2D Pe,Pn;double De,Dn;
        if(!E.Project(Ground.Point(K.At,0),D.C,D.Depth)||!E.Project(Ground.Point(K.At+FVector2D(K.Radius,0),0),Pe,De)||
           !E.Project(Ground.Point(K.At+FVector2D(0,K.Radius),0),Pn,Dn))continue;
        D.A=Pe-D.C;D.B=Pn-D.C;
        const double Want=Floor*K.Radius/L.AdultMarkerM,Width=D.WidthPx();
        if(Width<Want){D.Floor=float(Want/FMath::Max(1e-6,Width));D.A*=D.Floor;D.B*=D.Floor;}
        Out.Add(D);
    }
    Out.Sort([](const FFolkNearDisc& A,const FFolkNearDisc& B){return A.Depth>B.Depth;});
}
int FFolkNear::Pick(TConstArrayView<FFolkNearDisc> Discs,FVector2D Px)
{
    // Drawn far first, so the last disc holding the point is the one in front.
    for(int I=Discs.Num()-1;I>=0;I--)if(Discs[I].Holds(Px))return Discs[I].Slot;
    return INDEX_NONE;
}
bool FFolkNear::Stored(const FFolkMap& M,const FSettlement& V,EFolkLink Kind,int A,int B)
{
    if(A==B||!V.Folk.IsValidIndex(A)||!V.Folk.IsValidIndex(B))return false;
    const auto& F=V.Folk[A];
    const auto& O=V.Folk[B];
    if(!F.Alive()||!O.Alive())return false;
    const int32 Me=F.Life.Id,You=O.Life.Id;
    switch(Kind){
    case EFolkLink::Partner: return F.Partner==B&&O.Partner==A;  // both partner slots point at each other
    case EFolkLink::Mother: return F.Life.Parent&&You==F.Life.Parent; // ids stored at birth
    case EFolkLink::Father: return F.Father&&You==F.Father;
    case EFolkLink::Child: return O.Life.Parent==Me||O.Father==Me;
    case EFolkLink::Keeper: return F.Keeper&&You==F.Keeper;      // the adult who took this orphan in
    case EFolkLink::Kept: return O.Keeper==Me;
    case EFolkLink::With:                                         // the target of a paired act both sides hold now
        if(F.Target!=B)return false;
        switch(Act(M,F)){
        case EFolkAct::Teach: return Paired(M,V,A,EFolkAct::Learn);
        case EFolkAct::Learn: return Paired(M,V,A,EFolkAct::Teach);
        case EFolkAct::Court: return Paired(M,V,A,EFolkAct::Court);
        case EFolkAct::Raise: return O.Life.Parent==Me||O.Father==Me;
        default: return false;
        }
    case EFolkLink::Asked:                                        // an answered ask in the village's event ring, today
        for(int K=0;K<V.EventCount;K++){
            const auto& E=V.Events[(V.EventNext-1-K+FFolkLaw::Events*2)%FFolkLaw::Events];
            if(E.Day==M.Day&&(E.Kind==EFolkEvent::Given||E.Kind==EFolkEvent::Refused||E.Kind==EFolkEvent::TakenIn)&&
               ((E.Who==Me&&E.Whom==You)||(E.Who==You&&E.Whom==Me)))return true;
        }
        return false;
    default: return false;
    }
}
void FFolkNear::Family(const FFolkMap& M,int Village,int Slot,FFolkFamily& Out)
{
    Out=FFolkFamily();
    Out.Map=&M;Out.Village=Village;Out.Slot=Slot;Out.Day=M.Day;
    if(!M.Villages.IsValidIndex(Village))return;
    const auto& V=M.Villages[Village];
    if(!V.Folk.IsValidIndex(Slot)||!V.Folk[Slot].Alive())return;
    const auto& F=V.Folk[Slot];
    const int32 Me=F.Life.Id;
    Out.Id=Me;Out.House=F.House;
    auto Add=[&](int To,EFolkLink K){Out.Lines.Add({To,K});};
    const int16 P=F.Partner;
    if(P!=Slot&&V.Folk.IsValidIndex(P)&&V.Folk[P].Alive()&&V.Folk[P].Partner==Slot)Add(P,EFolkLink::Partner);
    // One walk: parents, children, keeper and kept by the ids each record holds, and the living house.
    for(int S=0;S<V.Folk.Num();S++){
        const auto& O=V.Folk[S];
        if(!O.Alive())continue;
        if(O.House==F.House)Out.Members.Add(S);
        if(S==Slot)continue;
        const int32 You=O.Life.Id;
        if(F.Life.Parent&&You==F.Life.Parent)Add(S,EFolkLink::Mother);
        if(F.Father&&You==F.Father)Add(S,EFolkLink::Father);
        if(O.Life.Parent==Me||O.Father==Me)Add(S,EFolkLink::Child);
        if(F.Keeper&&You==F.Keeper)Add(S,EFolkLink::Keeper);
        if(O.Keeper==Me)Add(S,EFolkLink::Kept);
    }
    // Whom they act with now: a lesson or courtship both sides hold, or the child they raise.
    const int16 T=F.Target;
    if(T!=Slot&&V.Folk.IsValidIndex(T)&&V.Folk[T].Alive()){
        const auto& O=V.Folk[T];
        const EFolkAct A=Act(M,F);
        const bool With=A==EFolkAct::Teach?Paired(M,V,Slot,EFolkAct::Learn):A==EFolkAct::Learn?Paired(M,V,Slot,EFolkAct::Teach):
            A==EFolkAct::Court?Paired(M,V,Slot,EFolkAct::Court):A==EFolkAct::Raise&&(O.Life.Parent==Me||O.Father==Me);
        if(With)Add(T,EFolkLink::With);
    }
    // Whom they asked, or who asked them, today: answered asks the event ring still holds.
    for(int K=0;K<V.EventCount;K++){
        const auto& E=V.Events[(V.EventNext-1-K+FFolkLaw::Events*2)%FFolkLaw::Events];
        if(E.Day!=M.Day||(E.Kind!=EFolkEvent::Given&&E.Kind!=EFolkEvent::Refused&&E.Kind!=EFolkEvent::TakenIn))continue;
        const int32 Other=E.Who==Me?E.Whom:E.Whom==Me?E.Who:0;
        if(!Other||Other==Me)continue;
        const int S=V.Folk.IndexOfByPredicate([&](const FFolk& O){return O.Alive()&&O.Life.Id==Other;});
        if(S>=0&&!Out.Lines.ContainsByPredicate([&](const FFolkFamily::FLine& L){return L.To==S&&L.Kind==EFolkLink::Asked;}))Add(S,EFolkLink::Asked);
    }
    Out.Children=Out.Count(EFolkLink::Child);
    Out.Parents=Out.Count(EFolkLink::Mother)+Out.Count(EFolkLink::Father);
    for(const auto& D:V.Dead)Out.LineDead+=D.House==F.House;
}
FString FolkLabel(const FFolkMap& M,const FSettlement& V,int32 Id,bool WithId){return FolkName(M.Catalogue(),V,Id,WithId);}
FString FolkHouseLabel(const FFolkMap& M,const FSettlement& V,int32 Founder){return FolkHouse(M.Catalogue(),V,Founder);}
FString FolkTradeWord(int Trade)
{
    for(int S=0;S<Matter::StudyCount;S++)if(Matter::StudyTable.Trade[S]==Trade)return FString(Matter::Studies[S]->Trade).ToLower();
    return TEXT("worker");
}
bool FolkEsteemMemory(const FFolkRules& R,int MemoryRow)
{
    if(!R.Mind.Memories.IsValidIndex(MemoryRow))return false;
    const auto& Row=R.Mind.Memories[MemoryRow];
    if(Row.About!=EMemoryAbout::Other)return false;
    for(const uint8 E:R.Ties.On[int(Row.On)]){
        const auto& T=R.Ties.Events[E];
        if(T.Holder==Row.Holder&&T.Toward==ETieToward::Other&&T.Esteem>0)return true;
    }
    return false;
}
void FFolkNear::Webs(const FFolkMap& M,int InVillage,int Slot,FFolkWeb& Out)
{
    // One pass over the village's tie list: the ties the person holds toward living people (and their god), and the ties
    // living people hold toward them, each with the regard the simulation reads.
    const double T0=FPlatformTime::Seconds();
    Out=FFolkWeb();
    Out.Map=&M;Out.Village=InVillage;Out.Slot=Slot;Out.Day=M.Day;Out.Applied=M.Applied;
    if(!M.Villages.IsValidIndex(InVillage))return;
    const auto& V=M.Villages[InVillage];
    Out.TieCount=V.Ties.Num();
    if(!V.Folk.IsValidIndex(Slot)||!V.Folk[Slot].Alive())return;
    const auto& F=V.Folk[Slot];
    const auto& X=M.Catalogue().Ties;
    const int32 Me=F.Life.Id,Toward=TieTarget(ETieTarget::Person,Me);
    Out.Id=Me;Out.Standing=F.Standing;Out.Rank=1;
    TMap<int32,int16> SlotOf;SlotOf.Reserve(V.Living);
    for(int S=0;S<V.Folk.Num();S++){
        const auto& O=V.Folk[S];
        if(!O.Alive())continue;
        SlotOf.Add(O.Life.Id,int16(S));++Out.Count;Out.Rank+=O.Standing>F.Standing;
    }
    for(const auto& T:V.Ties){
        if(T.Who==Me){
            const int32 Id=TieId(T.Target);
            if(TieKind(T.Target)==ETieTarget::Person){
                if(const int16* S=SlotOf.Find(Id);S&&*S!=Slot)Out.Lines.Add({*S,int16(M.Regard(V,F,T.Target,*S)),int16(M.Esteem(F,T)),false});
            }else if(TieKind(T.Target)==ETieTarget::God){
                const int R=M.Regard(V,F,T.Target);
                if(R>=X.Believe&&(!Out.God||R>Out.Belief)){Out.God=Id;Out.Belief=R;}
            }
        }else if(T.Target==Toward){
            if(const int16* S=SlotOf.Find(T.Who);S&&*S!=Slot){
                const int R=M.Regard(V,V.Folk[*S],Toward,Slot);
                Out.Lines.Add({*S,int16(R),int16(M.Esteem(V.Folk[*S],T)),true});
                Out.Warm+=R>0;Out.Cold+=R<0;
            }
        }
    }
    // Those who esteem them most, and the deed: the esteemer's strongest felt memory about them from an esteem row.
    {
        const auto& R=M.Catalogue();
        TArray<int> Order;
        for(int I=0;I<Out.Lines.Num();I++)if(Out.Lines[I].Theirs&&Out.Lines[I].Esteem>0)Order.Add(I);
        Order.Sort([&](int A,int B){const auto& La=Out.Lines[A];const auto& Lb=Out.Lines[B];return La.Esteem!=Lb.Esteem?La.Esteem>Lb.Esteem:La.To<Lb.To;});
        for(int K=0;K<Order.Num()&&K<FolkNearLaw.CardEsteemers;K++){
            const auto& Line=Out.Lines[Order[K]];
            FFolkWeb::FEsteemer E;E.Slot=int16(Line.To);E.Esteem=Line.Esteem;
            const auto& By=V.Folk[Line.To];
            int Strongest=0;const FFolkMemory* Deed=nullptr;
            for(const auto& Mem:V.MemoriesOf(By.Life.Id)){
                if(Mem.About!=Me||!FolkEsteemMemory(R,Mem.Row))continue;
                const int Felt=FMath::Abs(M.Felt(By,Mem));
                if(!Deed||Felt>Strongest||(Felt==Strongest&&Mem.Day>Deed->Day)){Deed=&Mem;Strongest=Felt;}
            }
            if(Deed){
                const FString Holder=FString::Printf(TEXT("%s"),*FolkLabel(M,V,By.Life.Id,false)); // words for {holder}
                E.Deed=FolkRememberedBy(R,V,*Deed,*Holder);
            }
            Out.Esteemers.Add(MoveTemp(E));
        }
    }
    Out.Ms=(FPlatformTime::Seconds()-T0)*1000.;
}
int FFolkNear::Edge(int K) const
{
    const int Stops=FFolkNearLaw::ScaleStops;
    if(K<=0)return TNumericLimits<int>::Min();
    if(K>=Stops)return TNumericLimits<int>::Max();
    if(ShadedTint==EFolkTint::Mood)return MoodEdge[K];
    if(ShadedTint==EFolkTint::Stat)return StatMid+FolkNearLaw.StatCuts[K-1]; // a sheet row: around the row's middle (a stat's points at 1, a soul's zero)
    if(ShadedTint==EFolkTint::Soul)return FolkNearLaw.SoulCuts[K-1];
    if(Diverging()){
        const int N=FolkNearLaw.RegardNeutral;
        const int Edges[]={0,ResentAt+1,-N,N+1,CloseAt};
        static_assert(UE_ARRAY_COUNT(Edges)==FFolkNearLaw::ScaleStops);
        return Edges[K];
    }
    const int Span=Top-Bottom+1;
    return Bottom+(K*Span+Stops-1)/Stops;
}
int FFolkNear::Band(int X) const
{
    int K=0;
    while(K+1<FFolkNearLaw::ScaleStops&&X>=Edge(K+1))++K;
    return K;
}
void FFolkNear::Shade(const FFolkMap& M,EFolkTint Mode,int Selected)
{
    // Read once per mode, person, day, god act and tie list; the painter reads Value by slot.
    if(!Valued(Mode)||!M.Villages.IsValidIndex(Village))return;
    const auto& V=M.Villages[Village];
    const bool Someone=V.Folk.IsValidIndex(Selected)&&V.Folk[Selected].Alive();
    // Toward the selected person: their id; toward their house: the house (its founder's id).
    const int32 For=Mode==EFolkTint::Stat?StatPick+1:Mode==EFolkTint::Soul?SoulPick+1:!Someone?0:Mode==EFolkTint::Regard?V.Folk[Selected].Life.Id:Mode==EFolkTint::HouseRegard?V.Folk[Selected].House:0;
    const int Ties=V.Ties.Num()*31+M.Applied*7+V.StandingDay+V.Memories.Num()*131;
    if(ShadedTint==Mode&&ShadedFor==For&&ShadedDay==M.Day&&ShadedTies==Ties&&Value.Num()==Marks.Num()&&Leading==V.Leaders)return;
    ShadedTint=Mode;ShadedFor=For;ShadedDay=M.Day;ShadedTies=Ties;
    const auto& X=M.Catalogue().Ties;
    CloseAt=int16(X.Close);ResentAt=int16(X.Resent);
    {
        const double Scale=M.Catalogue().Mind.MoodScale;
        MoodEdge[0]=TNumericLimits<int16>::Min();
        for(int K=1;K<FFolkNearLaw::ScaleStops;K++)MoodEdge[K]=int16(FMath::CeilToInt(FolkNearLaw.MoodCuts[K-1]*Scale));
    }
    Leading=V.Leaders;
    Value.Init(0,Marks.Num());Holds.Init(0,Marks.Num());
    const auto& Sheet=M.Catalogue().Sheet;
    const bool Stat=Mode==EFolkTint::Stat&&Sheet.Stats.IsValidIndex(StatPick);
    const bool Souled=Mode==EFolkTint::Soul&&SoulPick>=0&&SoulPick<SoulAxes;
    if(Stat)StatMid=int16(FMath::RoundToInt(Sheet.Stats[StatPick].Points));
    TArray<FFolkStat> Stats;
    Top=TNumericLimits<int16>::Min();Bottom=TNumericLimits<int16>::Max();
    const int32 Toward=TieTarget(Mode==EFolkTint::HouseRegard?ETieTarget::House:ETieTarget::Person,For);
    if(Mode==EFolkTint::HouseRegard&&For){
        // Only those who hold a stored tie toward the house have a value; the tie list is sorted by holder, not target.
        TMap<int32,int16> SlotOf;SlotOf.Reserve(V.Living);
        for(int S=0;S<V.Folk.Num()&&S<Marks.Num();S++)if(V.Folk[S].Alive())SlotOf.Add(V.Folk[S].Life.Id,int16(S));
        for(const auto& T:V.Ties)if(T.Target==Toward)if(const int16* S=SlotOf.Find(T.Who)){Holds[*S]=1;Value[*S]=int16(M.Regard(V,V.Folk[*S],Toward));}
    }
    for(int S=0;S<Marks.Num()&&S<V.Folk.Num();S++){
        const auto& F=V.Folk[S];
        if(!F.Alive())continue;
        Top=FMath::Max(Top,F.Standing);Bottom=FMath::Min(Bottom,F.Standing);
        if(Mode==EFolkTint::Standing)Value[S]=F.Standing;
        else if(Mode==EFolkTint::Regard&&For&&S!=Selected){Value[S]=int16(M.Regard(V,F,Toward,Selected));Holds[S]=1;}
        else if(Mode==EFolkTint::Mood){Value[S]=int16(M.MoodOf(V,F));Holds[S]=1;}
        else if(Stat){FolkSheet(M,V,F,Stats);Value[S]=int16(Stats[StatPick].NowPoints);Holds[S]=1;}
        else if(Souled){Value[S]=F.Soul.Q[SoulPick];Holds[S]=1;}
    }
    if(Top<Bottom)Top=Bottom=0;
}
int FFolkNear::Named(const FFolkEvent& E,int32 Ids[2])
{
    // Who the event names, as Note stores them: Who first, then the other person if the kind has one.
    Ids[0]=Ids[1]=0;
    auto Two=[&](int32 A,int32 B){Ids[0]=A;if(B&&B!=A){Ids[1]=B;return 2;}return 1;};
    switch(E.Kind){
    case EFolkEvent::Act: case EFolkEvent::Turned: return 0;                                   // Who is the act's log index; it touches the village
    case EFolkEvent::Bond: case EFolkEvent::Grudge: return Two(E.Who,TieKind(E.Whom)==ETieTarget::Person?TieId(E.Whom):0);
    case EFolkEvent::Inherited: return E.Who?Two(E.Who,E.Whom):Two(E.Whom,0); // heir and the dead; the granary is nobody
    case EFolkEvent::Birth: case EFolkEvent::Caught: case EFolkEvent::Lesson: case EFolkEvent::Given: case EFolkEvent::Refused:
    case EFolkEvent::TakenIn: case EFolkEvent::Taken: case EFolkEvent::Paired: case EFolkEvent::Visited: return Two(E.Who,E.Whom);
    default: return Two(E.Who,0);                                     // death, injury (Whom: severity), recovery (Whom: kind), discovery, making
    }
}
bool FFolkNear::Involves(const FFolkEvent& E,int32 Id)
{
    int32 Ids[2];const int N=Named(E,Ids);
    for(int I=0;I<N;I++)if(Ids[I]==Id)return true;
    return false;
}
FBox2D FFolkNear::Settle(TConstArrayView<FBox2D> Placed,FBox2D Box,float Step)
{
    // Nearest rows first, below then above; past that, down until clear (always ends: the placed boxes are finite).
    auto Free=[&](const FBox2D& B){return !Placed.ContainsByPredicate([&](const FBox2D& O){return O.Intersect(B);});};
    for(int K=0;K<=24;K++)for(const int Sign:{1,-1}){
        const FBox2D B=Box.ShiftBy(FVector2D(0,Sign*K*Step));
        if(Free(B))return B;
    }
    FBox2D B=Box.ShiftBy(FVector2D(0,25*Step));
    while(!Free(B))B=B.ShiftBy(FVector2D(0,Step));
    return B;
}
void FFolkNear::Story(const FFolkMap& M,int InVillage,TConstArrayView<int32> Household,FFolkStories& Out,const FFolkCircles* Circles)
{
    // One walk over the living, the tie list and the memory list gathers every row's values; then each row takes the
    // person who fits it best and is not listed yet (of equals, the lowest slot).
    const double T0=FPlatformTime::Seconds();
    const int Builds=Out.Builds;
    Out=FFolkStories();Out.Builds=Builds+1;
    Out.Map=&M;Out.Village=InVillage;
    if(!M.Villages.IsValidIndex(InVillage))return;
    const auto& V=M.Villages[InVillage];
    const auto& R=M.Catalogue();
    const auto& Mind=R.Mind;
    const auto& L=FolkNearLaw;
    Out.Day=M.Day;Out.Memories=V.Memories.Num();Out.Ties=V.Ties.Num();Out.Applied=M.Applied;Out.Living=V.Living;
    const int N=V.Folk.Num();
    TMap<int32,int16> SlotOf;SlotOf.Reserve(V.Living);
    for(int S=0;S<N;S++)if(V.Folk[S].Alive())SlotOf.Add(V.Folk[S].Life.Id,int16(S));
    TArray<int> Held,Toward,Cold;Held.Init(0,N);Toward.Init(0,N);Cold.Init(0,N);
    for(const auto& T:V.Ties){
        const int16* H=SlotOf.Find(T.Who);
        if(!H)continue;
        ++Held[*H];
        if(TieKind(T.Target)!=ETieTarget::Person)continue;
        if(const int16* To=SlotOf.Find(TieId(T.Target))){++Toward[*To];Cold[*To]+=M.Regard(V,V.Folk[*H],T.Target,*To)<0;}
    }
    // Memories: the strongest felt bereavement (and how many), a child's strongest felt orphaning, the latest pairing of a living pair.
    struct FMem{int Index=-1,Felt=0,Count=0;};
    TArray<FMem> Grief,Orphan,Pair;Grief.SetNum(N);Orphan.SetNum(N);Pair.SetNum(N);
    for(int K=0;K<V.Memories.Num();K++){
        const auto& Mem=V.Memories[K];
        const int16* S=SlotOf.Find(Mem.Who);
        if(!S||!Mind.Memories.IsValidIndex(Mem.Row))continue;
        const auto& F=V.Folk[*S];
        const ETieEvent On=Mind.Memories[Mem.Row].On;
        if(On==ETieEvent::Partnered){
            const bool Living=V.Folk.IsValidIndex(F.Partner)&&V.Folk[F.Partner].Alive()&&V.Folk[F.Partner].Life.Id==Mem.About;
            if(Living&&(Pair[*S].Index<0||Mem.Day>=V.Memories[Pair[*S].Index].Day))Pair[*S].Index=K;
            continue;
        }
        if(On!=ETieEvent::Bereaved&&On!=ETieEvent::Orphaned)continue;
        const int Felt=M.Felt(Mem);
        if(!Felt||(On==ETieEvent::Orphaned&&M.Adult(F)))continue;
        FMem& G=(On==ETieEvent::Bereaved?Grief:Orphan)[*S];
        ++G.Count;
        if(FMath::Abs(Felt)>FMath::Abs(G.Felt)){G.Felt=Felt;G.Index=K;}
    }
    // Households: unfed days summed; the hungriest member of each speaks for it.
    TMap<int32,int> Unfed,Size;
    auto Key=[&](int S){return Household.IsValidIndex(S)&&Household[S]?Household[S]:-1-S;};
    for(int S=0;S<N;S++)if(V.Folk[S].Alive()){Unfed.FindOrAdd(Key(S))+=V.Folk[S].Life.Lean;Size.FindOrAdd(Key(S))++;}
    // The parent of each person's youngest living child (the mother if living, else the father).
    TArray<int> Youngest;Youngest.Init(-1,N);
    for(int S=0;S<N;S++){
        const auto& C=V.Folk[S];
        if(!C.Alive())continue;
        int P=-1;
        for(const int16 Q:{C.Mother,C.Sire})if(P<0&&V.Folk.IsValidIndex(Q)&&V.Folk[Q].Alive()&&(V.Folk[Q].Life.Id==C.Life.Parent||V.Folk[Q].Life.Id==C.Father))P=Q;
        if(P>=0&&(Youngest[P]<0||C.Life.Born>V.Folk[Youngest[P]].Life.Born))Youngest[P]=S;
    }
    TArray<FFolkHouseRow> Ranked;RankHouses(M,V,Ranked);
    int16 Head=-1;
    if(Ranked.Num()){const int16* F=SlotOf.Find(Ranked[0].House);Head=F?*F:Ranked[0].Top;}
    const int Year=FMath::Max(1,M.DaysPerYear);
    // Circles (when given, built for this village): the latest event of each kind and its person, and each person's close
    // ties into a second circle (a bridge: the most ties into a circle other than the one they have most ties into).
    const FFolkCircles* Cs=Circles&&Circles->Village==InVillage&&Circles->Of.Num()==N?Circles:nullptr;
    const FFolkCircleEvent* Latest[int(ECircleEvent::Count)]{};
    int16 EventSlot[int(ECircleEvent::Count)];for(int16& S:EventSlot)S=-1;
    TArray<int> First,FirstCircle,Second,SecondCircle;First.Init(0,N);FirstCircle.Init(-1,N);Second.Init(0,N);SecondCircle.Init(-1,N);
    if(Cs){
        for(const auto& E:Cs->History)if(!Latest[int(E.Kind)]||E.Day>=Latest[int(E.Kind)]->Day)Latest[int(E.Kind)]=&E;
        auto HubOf=[&](int32 Id){const int I=Cs->Find(Id);return I>=0?Cs->List[I].Hub:int16(-1);};
        if(const auto* E=Latest[int(ECircleEvent::Split)]){
            // The hub of the largest part still standing.
            int Most=-1;for(const int32 P:E->Parts){const int I=Cs->Find(P);if(I>=0&&Cs->List[I].Members.Num()>Most){Most=Cs->List[I].Members.Num();EventSlot[0]=Cs->List[I].Hub;}}
        }
        if(const auto* E=Latest[int(ECircleEvent::Merged)])EventSlot[1]=HubOf(E->Circle);
        if(const auto* E=Latest[int(ECircleEvent::New)])EventSlot[2]=HubOf(E->Circle);
        TArray<TMap<int,int>> Into;Into.SetNum(N);
        for(const auto& E:Cs->Edges){if(Cs->Of[E.B]>=0)Into[E.A].FindOrAdd(Cs->Of[E.B])++;if(Cs->Of[E.A]>=0)Into[E.B].FindOrAdd(Cs->Of[E.A])++;}
        for(int S=0;S<N;S++){
            if(Into[S].Num()<2)continue;
            TArray<TPair<int,int>> Counts;for(const auto& I:Into[S])Counts.Add({I.Value,I.Key});
            Counts.Sort([](const TPair<int,int>& A,const TPair<int,int>& B){return A.Key!=B.Key?A.Key>B.Key:A.Value<B.Value;});
            First[S]=Counts[0].Key;FirstCircle[S]=Counts[0].Value;Second[S]=Counts[1].Key;SecondCircle[S]=Counts[1].Value;
        }
    }
    // The stat sheet of every living person, once (display only): points now, inborn, and the worst gap.
    const auto& Sheet=R.Sheet;
    const int Stats=Sheet.Stats.Num();
    TArray<FFolkStat> Sheets;Sheets.SetNum(N*Stats);
    {
        TArray<FFolkStat> One;
        for(int S=0;S<N;S++)if(V.Folk[S].Alive()){FolkSheet(M,V,V.Folk[S],One);for(int K=0;K<Stats&&K<One.Num();K++)Sheets[S*Stats+K]=One[K];}
    }
    auto Gap=[&](int S,int& Row){int Best=0;Row=-1;for(int K=0;K<Stats;K++){const int G=Sheets[S*Stats+K].InbornPoints-Sheets[S*Stats+K].NowPoints;if(G>Best){Best=G;Row=K;}}return Best;};
    auto CircleName=[&](int I){return I>=0&&Cs&&Cs->List.IsValidIndex(I)?FString::Printf(TEXT("the circle around %s"),*FolkLabel(M,V,V.Folk[Cs->List[I].Hub].Life.Id,false)):FString(TEXT("?"));};
    // The village's mean soul (display only), for how unlike it each person is.
    double SoulMean[SoulAxes]{};
    {
        int Lv=0;
        for(int S=0;S<N;S++)if(V.Folk[S].Alive()){++Lv;for(int A=0;A<SoulAxes;A++)SoulMean[A]+=V.Folk[S].Soul.Q[A];}
        for(double& X2:SoulMean)X2/=FMath::Max(1,Lv);
    }
    auto Unlike=[&](int S,int& Far){
        double D2=0,Most=-1;Far=0;
        for(int A=0;A<SoulAxes;A++){const double D=V.Folk[S].Soul.Q[A]-SoulMean[A];D2+=D*D;if(FMath::Abs(D)>Most){Most=FMath::Abs(D);Far=A;}}
        return int64(FMath::RoundToInt64(FMath::Sqrt(D2)));
    };
    TArray<uint8> Used;Used.Init(0,N);
    for(int Row=0;Row<FFolkNearLaw::StoryRows;Row++){
        const FStoryRow& SR=L.Stories[Row];
        int NeedRow=-1,StatRow=-1;
        if(SR.Stat)for(int K=0;K<Stats&&StatRow<0;K++)if(Sheet.Stats[K].Id==SR.Stat)StatRow=K;
        if(SR.Need)for(int K=0;K<Mind.Needs.Num()&&NeedRow<0;K++)if(Mind.Needs[K].Id==SR.Need||Mind.Needs[K].Also.Contains(SR.Need))NeedRow=K;
        // Each living person's value for the row, if they fit it.
        auto Value=[&](int S,int64& X){
            const auto& F=V.Folk[S];
            switch(SR.Read){
            case EStoryRead::Mood: X=M.MoodOf(V,F);return true;
            case EStoryRead::Grief: X=FMath::Abs(Grief[S].Felt);return Grief[S].Index>=0;
            case EStoryRead::Regarded: X=F.Standing;return true;
            case EStoryRead::Resented: X=Cold[S];return Cold[S]>0;
            case EStoryRead::Hungry:{
                const int U=Unfed.FindRef(Key(S));
                if(U<=0)return false;
                for(int O=0;O<N;O++)if(O!=S&&V.Folk[O].Alive()&&Key(O)==Key(S)&&(V.Folk[O].Life.Lean>F.Life.Lean||(V.Folk[O].Life.Lean==F.Life.Lean&&O<S)))return false; // its hungriest speaks
                X=U;return true;
            }
            case EStoryRead::Orphaned: X=FMath::Abs(Orphan[S].Felt);return Orphan[S].Index>=0;
            case EStoryRead::NewParent: if(Youngest[S]<0)return false;X=V.Folk[Youngest[S]].Life.Born;return true;
            case EStoryRead::NewPair: if(Pair[S].Index<0)return false;X=V.Memories[Pair[S].Index].Day;return true;
            case EStoryRead::Ties: X=Held[S]+Toward[S];return X>0;
            case EStoryRead::Lonely: if(!M.Adult(F))return false;X=-int64(Held[S]+Toward[S])*100000+(NeedRow>=0?M.Need(V,F,NeedRow):0);return true;
            case EStoryRead::Oldest: X=M.Age(F);return true;
            case EStoryRead::HouseHead: X=Ranked.Num()?Ranked[0].Standing:0;return S==Head;
            case EStoryRead::CircleSplit: case EStoryRead::CircleMerged: case EStoryRead::CircleNew:{
                const int K=SR.Read==EStoryRead::CircleSplit?0:SR.Read==EStoryRead::CircleMerged?1:2;
                if(EventSlot[K]!=S)return false;
                X=Latest[K]->Day;return true;
            }
            case EStoryRead::Bridge: X=Second[S];return Second[S]>0;
            case EStoryRead::Stat: if(StatRow<0)return false;X=Sheets[S*Stats+StatRow].NowPoints;return true;
            case EStoryRead::Skilled:{
                const int T=FolkCallingTrade(F);
                if(T<0||Sheet.Ranks.IsEmpty()||F.Skill[T]<Sheet.Ranks[0].From)return false;
                X=F.Skill[T];return true;
            }
            case EStoryRead::Worn:{int Worst;X=Gap(S,Worst);return X>0;}
            case EStoryRead::Soul: if(SR.Axis<0||SR.Axis>=SoulAxes)return false;X=F.Soul.Q[SR.Axis];return true;
            case EStoryRead::Unlike:{int Far;X=Unlike(S,Far);return true;}
            }
            return false;
        };
        int Best=-1,Free=-1;int64 BestX=0,FreeX=0;
        for(int S=0;S<N;S++){
            if(!V.Folk[S].Alive())continue;
            int64 X=0;
            if(!Value(S,X))continue;
            auto Better=[&](int64 A,int64 B){return SR.Highest?A>B:A<B;};
            if(Best<0||Better(X,BestX)){Best=S;BestX=X;}
            if(!Used[S]&&(Free<0||Better(X,FreeX))){Free=S;FreeX=X;}
        }
        if(Best<0)continue;
        FFolkStory St;St.Row=Row;St.Again=Free<0;St.Slot=int16(Free>=0?Free:Best);St.Value=Free>=0?FreeX:BestX;
        const int S=St.Slot;const auto& F=V.Folk[S];
        St.Id=F.Life.Id;Used[S]=1;
        // The fact, with its number; the simulation's own memory words where they exist.
        switch(SR.Read){
        case EStoryRead::Mood: St.Line=FString::Printf(TEXT("mood %d"),int(St.Value));break;
        case EStoryRead::Grief:
            St.Line=FolkRemembers(R,V,V.Memories[Grief[S].Index])+(Grief[S].Count>1?FString::Printf(TEXT(", %d losses still felt"),Grief[S].Count):FString())+
                FString::Printf(TEXT(", mood %d"),M.MoodOf(V,F));break;
        case EStoryRead::Regarded: St.Line=FString::Printf(TEXT("standing %d, earned: others' esteem"),F.Standing);break;
        case EStoryRead::Resented: St.Line=FString::Printf(TEXT("%d hold a cold tie toward them"),Cold[S]);break;
        case EStoryRead::Hungry: St.Line=FString::Printf(TEXT("%d unfed days in a household of %d"),int(St.Value),Size.FindRef(Key(S)));break;
        case EStoryRead::Orphaned: St.Line=FolkRemembers(R,V,V.Memories[Orphan[S].Index])+FString::Printf(TEXT(", mood %d"),M.MoodOf(V,F));break;
        case EStoryRead::NewParent: St.Line=FString::Printf(TEXT("became a parent of %s, %d days ago"),*FolkLabel(M,V,V.Folk[Youngest[S]].Life.Id,false),M.Day-int(St.Value));break;
        case EStoryRead::NewPair: St.Line=FolkRemembers(R,V,V.Memories[Pair[S].Index]);break;
        case EStoryRead::Ties: St.Line=FString::Printf(TEXT("%d ties held, %d held toward them"),Held[S],Toward[S]);break;
        case EStoryRead::Lonely: St.Line=FString::Printf(TEXT("%d ties"),Held[S]+Toward[S])+
            (NeedRow>=0?FString::Printf(TEXT(", %s %d%%"),*Mind.Needs[NeedRow].Label.ToLower(),M.Need(V,F,NeedRow)/10):FString());break;
        case EStoryRead::Oldest: St.Line=FString::Printf(TEXT("%d years"),int(St.Value)/Year);break;
        case EStoryRead::HouseHead: St.Line=FString::Printf(TEXT("house %s, standing %lld"),*FolkHouseLabel(M,V,Ranked[0].House),Ranked[0].Standing);break;
        case EStoryRead::CircleSplit:{
            const auto* E=Latest[0];
            St.Line=FString::Printf(TEXT("a circle of %d split in %d on day %d; now in %s"),E->Size,E->Parts.Num(),E->Day,*CircleName(Cs->Of[S]));break;
        }
        case EStoryRead::CircleMerged:{
            const auto* E=Latest[1];
            St.Line=FString::Printf(TEXT("%d circles merged on day %d into %s, %d people"),E->Parts.Num(),E->Day,*CircleName(Cs->Of[S]),E->Size);break;
        }
        case EStoryRead::CircleNew:{
            const auto* E=Latest[2];const int I=Cs->Of[S];
            St.Line=FString::Printf(TEXT("%s formed on day %d: %d people, %d households"),*CircleName(I),E->Day,E->Size,I>=0?Cs->List[I].Households:0);break;
        }
        case EStoryRead::Bridge:{
            St.Line=FString::Printf(TEXT("%d close ties in %s, %d in %s"),First[S],*CircleName(FirstCircle[S]),Second[S],*CircleName(SecondCircle[S]));break;
        }
        case EStoryRead::Stat:{
            const auto& X=Sheets[S*Stats+StatRow];
            St.Line=FString::Printf(TEXT("%s %d"),*Sheet.Stats[StatRow].Label,X.NowPoints)+(X.NowPoints<X.InbornPoints?FString::Printf(TEXT(" of %d inborn"),X.InbornPoints):FString())+
                FString::Printf(TEXT(", %d years"),M.Age(F)/Year);break;
        }
        case EStoryRead::Skilled: St.Line=FString::Printf(TEXT("%s, skill %d of 255"),*FolkCalling(R,F),int(St.Value));break;
        case EStoryRead::Worn:{
            int Worst;Gap(S,Worst);
            const auto& X=Sheets[S*Stats+Worst];
            St.Line=FString::Printf(TEXT("%s %d of %d: %s"),*Sheet.Stats[Worst].Label,X.NowPoints,X.InbornPoints,*FolkStatWhy(M,V,F,X));break;
        }
        case EStoryRead::Soul: St.Line=FString::Printf(TEXT("%s %d of 1000"),*FolkPoleWord(SR.Axis,St.Value>=0),int(FMath::Abs(St.Value)));break;
        case EStoryRead::Unlike:{
            int Far;Unlike(S,Far);
            const double D=F.Soul.Q[Far]-SoulMean[Far];
            St.Line=FString::Printf(TEXT("%d from the village's mean soul; furthest %s %+.0f"),int(St.Value),*FolkPoleWord(Far,D>=0),D);break;
        }
        }
        Out.List.Add(MoveTemp(St));
    }
    Out.Ms=(FPlatformTime::Seconds()-T0)*1000.;
}
void FFolkNear::Circle(const FFolkMap& M,int InVillage,TConstArrayView<int32> Household,FFolkCircles& Out)
{
    const double T0=FPlatformTime::Seconds();
    if(!M.Villages.IsValidIndex(InVillage))return;
    const auto& V=M.Villages[InVillage];
    const auto& L=FolkNearLaw;
    const auto& X=M.Catalogue().Ties;
    // The previous build of this village gives identities; a gap of more than a day gives ids but no events.
    FFolkCircles Was=MoveTemp(Out);
    const bool Same=Was.Village==InVillage&&Was.Day>=0&&Was.Day<=M.Day;
    const bool Eventful=Same&&M.Day-Was.Day<=1;
    Out=FFolkCircles();
    Out.Map=&M;Out.Village=InVillage;Out.Day=M.Day;Out.Ties=V.Ties.Num();Out.Applied=M.Applied;Out.Living=V.Living;
    Out.Builds=Was.Builds+1;Out.NextId=Same?Was.NextId:1;
    if(Same)Out.History=Was.History;
    if(Same&&Was.Day==M.Day)Out.Events=Was.Events; // more builds on the same day add to its events
    const int N=V.Folk.Num();
    TMap<int32,int16> SlotOf;SlotOf.Reserve(V.Living);
    TArray<int16> Order;Order.Reserve(V.Living);
    for(int S=0;S<N;S++)if(V.Folk[S].Alive()){SlotOf.Add(V.Folk[S].Life.Id,int16(S));Order.Add(int16(S));}
    Order.Sort([&](int16 A,int16 B){return V.Folk[A].Life.Id<V.Folk[B].Life.Id;});
    // Pairs that can reach "close": a stored tie toward the other (either way), or a kinship base at or above it (partner,
    // parent and child, siblings, house or village by the data). A base below it plus no stored tie cannot reach it.
    const auto& B=X.Base;
    TArray<uint32> Pairs;
    auto Pair=[&](int A,int C){if(A!=C)Pairs.Add(A<C?uint32(A)<<16|uint32(C):uint32(C)<<16|uint32(A));};
    if(FMath::Max(B[int(ETieKin::House)],B[int(ETieKin::Village)])>=X.Close){
        for(int I=0;I<Order.Num();I++)for(int J=I+1;J<Order.Num();J++)Pair(Order[I],Order[J]);
    }else{
        for(const auto& T:V.Ties){
            if(TieKind(T.Target)!=ETieTarget::Person)continue;
            const int16* H=SlotOf.Find(T.Who);const int16* To=SlotOf.Find(TieId(T.Target));
            if(H&&To)Pair(*H,*To);
        }
        const bool Kin=FMath::Max3(B[int(ETieKin::Partner)],B[int(ETieKin::Parent)],B[int(ETieKin::Child)])>=X.Close;
        const bool Sib=B[int(ETieKin::Sibling)]>=X.Close;
        TMap<int32,TArray<int16>> ByMother,ByFather;
        for(const int16 S:Order){
            const auto& F=V.Folk[S];
            if(Kin){
                if(V.Folk.IsValidIndex(F.Partner)&&V.Folk[F.Partner].Alive())Pair(S,F.Partner);
                for(const int32 P:{F.Life.Parent,F.Father})if(const int16* Q=P?SlotOf.Find(P):nullptr)Pair(S,*Q);
            }
            if(Sib){if(F.Life.Parent)ByMother.FindOrAdd(F.Life.Parent).Add(S);if(F.Father)ByFather.FindOrAdd(F.Father).Add(S);}
        }
        for(const auto* Map:{&ByMother,&ByFather})for(const auto& G:*Map)for(int I=0;I<G.Value.Num();I++)for(int J=I+1;J<G.Value.Num();J++)Pair(G.Value[I],G.Value[J]);
    }
    Pairs.Sort();
    Out.Candidates=0;
    TArray<TArray<TPair<int16,int>>> Adj;Adj.SetNum(N);
    Out.Close.Init(0,N);
    // Directed regard of every candidate pair, kept for the ties between circles.
    struct FDir {int16 From,To;int16 R;};
    TArray<FDir> Dirs;
    for(int K=0;K<Pairs.Num();K++){
        if(K&&Pairs[K]==Pairs[K-1])continue;
        ++Out.Candidates;
        const int16 A=int16(Pairs[K]>>16),C=int16(Pairs[K]&0xffff);
        const auto& FA=V.Folk[A];const auto& FC=V.Folk[C];
        const int AC=M.Regard(V,FA,TieTarget(ETieTarget::Person,FC.Life.Id),C),CA=M.Regard(V,FC,TieTarget(ETieTarget::Person,FA.Life.Id),A);
        Dirs.Add({A,C,int16(AC)});Dirs.Add({C,A,int16(CA)});
        if(AC<X.Close||CA<X.Close)continue;
        Out.Edges.Add({A,C,int16(AC),int16(CA)});
        const int W=FMath::Min(AC,CA);
        Adj[A].Add({C,W});Adj[C].Add({A,W});
        ++Out.Close[A];++Out.Close[C];
    }
    // Weighted label propagation in id order: each takes the label its neighbours weigh most, ties to the lowest label.
    TArray<int32> Label;Label.Init(0,N);
    for(const int16 S:Order)Label[S]=V.Folk[S].Life.Id;
    TMap<int32,int64> Weigh;
    for(Out.Rounds=0;Out.Rounds<L.CircleRounds;){
        ++Out.Rounds;
        bool Moved=false;
        for(const int16 S:Order){
            if(Adj[S].IsEmpty())continue;
            Weigh.Reset();
            for(const auto& E:Adj[S])Weigh.FindOrAdd(Label[E.Key])+=E.Value;
            int32 Best=Label[S];int64 Most=-1;
            for(const auto& W:Weigh)if(W.Value>Most||(W.Value==Most&&W.Key<Best)){Most=W.Value;Best=W.Key;}
            if(Best!=Label[S]){Label[S]=Best;Moved=true;}
        }
        if(!Moved)break;
    }
    // Each label's connected parts, in id order of their first member.
    TArray<int> Part;Part.Init(-1,N);
    TArray<TArray<int16>> Parts;
    for(const int16 S:Order){
        if(Part[S]>=0)continue;
        const int P=Parts.Num();Parts.AddDefaulted();
        TArray<int16> Open{S};Part[S]=P;
        while(Open.Num()){
            const int16 Q=Open.Pop(EAllowShrinking::No);Parts[P].Add(Q);
            for(const auto& E:Adj[Q])if(Part[E.Key]<0&&Label[E.Key]==Label[S]){Part[E.Key]=P;Open.Add(E.Key);}
        }
    }
    auto Key=[&](int S){return Household.IsValidIndex(S)&&Household[S]?Household[S]:-1-S;};
    Out.Of.Init(-1,N);
    for(auto& P:Parts){
        TSet<int32> Homes;for(const int16 S:P)Homes.Add(Key(S));
        if(P.Num()<L.CircleMinPeople||Homes.Num()<L.CircleMinHouseholds)continue;
        P.Sort([&](int16 A,int16 C){return V.Folk[A].Life.Id<V.Folk[C].Life.Id;});
        FFolkCircle C;C.Members=P;C.Households=Homes.Num();
        for(const int16 S:P)C.Ids.Add(V.Folk[S].Life.Id);
        Out.List.Add(MoveTemp(C));
    }
    Out.List.Sort([](const FFolkCircle& A,const FFolkCircle& C){return A.Members.Num()!=C.Members.Num()?A.Members.Num()>C.Members.Num():A.Ids[0]<C.Ids[0];});
    for(int I=0;I<Out.List.Num();I++)for(const int16 S:Out.List[I].Members)Out.Of[S]=int16(I);
    Out.Alone=V.Living;for(const auto& C:Out.List)Out.Alone-=C.Members.Num();
    Out.Blob=Out.List.Num()&&Out.List[0].Members.Num()>L.CircleBlobShare*FMath::Max(1,V.Living);
    // What each circle is: hub, houses, mood, leanings, hungriest household, ties inside.
    double Mean[SoulAxes]{};
    for(const int16 S:Order)for(int A=0;A<SoulAxes;A++)Mean[A]+=V.Folk[S].Soul.Q[A];
    for(double& A:Mean)A/=FMath::Max(1,Order.Num());
    // The stat sheet's points now for every living person, and the village's mean of each (display only).
    const auto& Sheet=M.Catalogue().Sheet;
    const int Stats=Sheet.Stats.Num();
    TArray<int16> Points;Points.Init(0,N*Stats);
    TArray<double> StatMean;StatMean.Init(0,Stats);
    {
        TArray<FFolkStat> One;
        for(const int16 S:Order){FolkSheet(M,V,V.Folk[S],One);for(int K=0;K<Stats&&K<One.Num();K++){Points[S*Stats+K]=int16(One[K].NowPoints);StatMean[K]+=One[K].NowPoints;}}
        for(double& X2:StatMean)X2/=FMath::Max(1,Order.Num());
    }
    TArray<int64> In;In.Init(0,N);
    for(const auto& E:Out.Edges)if(Out.Of[E.A]>=0&&Out.Of[E.A]==Out.Of[E.B]){In[E.B]+=E.AB;In[E.A]+=E.BA;++Out.List[Out.Of[E.A]].Edges;}
    for(auto& C:Out.List){
        TSet<int32> Houses;TMap<int32,int> Unfed;double Soul[SoulAxes]{};
        for(const int16 S:C.Members){
            const auto& F=V.Folk[S];
            Houses.Add(F.House);
            C.Mood+=M.MoodOf(V,F);
            Unfed.FindOrAdd(Key(S))+=F.Life.Lean;
            for(int A=0;A<SoulAxes;A++)Soul[A]+=F.Soul.Q[A];
            if(C.Hub<0||In[S]>C.HubIn){C.Hub=S;C.HubIn=In[S];} // members by id: of equals, the lowest id
        }
        C.Houses=Houses.Num();C.Mood/=C.Members.Num();
        for(int K=0;K<2;K++){
            int Best=-1;double By=0;
            for(int A=0;A<SoulAxes;A++){
                if(A==C.Lean[0])continue;
                const double D=Soul[A]/C.Members.Num()-Mean[A];
                if(Best<0||FMath::Abs(D)>FMath::Abs(By)){Best=A;By=D;}
            }
            C.Lean[K]=Best;C.LeanBy[K]=By;
        }
        int32 Home=0;
        for(const auto& U:Unfed)if(U.Value>C.Unfed||(U.Value==C.Unfed&&C.Unfed>0&&U.Key<Home)){C.Unfed=U.Value;Home=U.Key;}
        if(C.Unfed>0)for(const int16 S:C.Members)if(Key(S)==Home&&(C.Hungry<0||V.Folk[S].Life.Lean>V.Folk[C.Hungry].Life.Lean))C.Hungry=S;
        // The commonest calling among members with one (of equals the lowest trade), and the stat furthest from the village.
        TMap<int,int> Trades;
        for(const int16 S:C.Members){
            const auto& F=V.Folk[S];
            const int T=FolkCallingTrade(F);
            if(T>=0&&Sheet.Ranks.Num()&&F.Skill[T]>=Sheet.Ranks[0].From)++Trades.FindOrAdd(T);
        }
        for(const auto& Tr:Trades)if(Tr.Value>C.CallingCount||(Tr.Value==C.CallingCount&&Tr.Key<C.Calling)){C.Calling=Tr.Key;C.CallingCount=Tr.Value;}
        for(int K=0;K<Stats;K++){
            double Sum=0;for(const int16 S:C.Members)Sum+=Points[S*Stats+K];
            const double Mn=Sum/C.Members.Num(),D=Mn-StatMean[K];
            if(C.Stat<0||FMath::Abs(D)>FMath::Abs(C.StatBy)){C.Stat=K;C.StatMean=Mn;C.StatBy=D;}
        }
    }
    // Warm and cold regard across pairs of circles, from every pair that can reach either word.
    TMap<uint32,int> LinkOf;
    for(const auto& D:Dirs){
        const int A=Out.Of[D.From],C=Out.Of[D.To];
        if(A<0||C<0||A==C)continue;
        const bool Warm=D.R>=X.Close,Cold=D.R<=X.Resent;
        if(!Warm&&!Cold)continue;
        const uint32 K2=uint32(FMath::Min(A,C))<<16|uint32(FMath::Max(A,C));
        int* I=LinkOf.Find(K2);
        if(!I){I=&LinkOf.Add(K2,Out.Links.Num());FFolkCircleLink Lk;Lk.A=FMath::Min(A,C);Lk.B=FMath::Max(A,C);Out.Links.Add(Lk);}
        auto& Lk=Out.Links[*I];
        if(Warm){++Lk.Warm;Lk.WarmSum+=D.R;}else{++Lk.Cold;Lk.ColdSum+=D.R;}
    }
    Out.Links.Sort([](const FFolkCircleLink& A,const FFolkCircleLink& C){return A.Cold!=C.Cold?A.Cold>C.Cold:A.A!=C.A?A.A<C.A:A.B<C.B;});
    // Identity: overlaps with the previous circles, the largest first; a circle keeping more than half of an old one's
    // members keeps its id and colour.
    const int Olds=Same?Was.List.Num():0;
    TMap<int32,int> OldOf;
    for(int O=0;O<Olds;O++)for(const int32 Id:Was.List[O].Ids)OldOf.Add(Id,O);
    TArray<TArray<int>> Overlap;Overlap.SetNum(Out.List.Num());
    for(int I=0;I<Out.List.Num();I++){
        Overlap[I].Init(0,Olds);
        for(const int32 Id:Out.List[I].Ids)if(const int* O=OldOf.Find(Id))++Overlap[I][*O];
    }
    struct FMatch{int New,Old,Shared;};
    TArray<FMatch> Matches;
    for(int I=0;I<Out.List.Num();I++)for(int O=0;O<Olds;O++)if(Overlap[I][O]*2>Was.List[O].Ids.Num())Matches.Add({I,O,Overlap[I][O]});
    Matches.Sort([&](const FMatch& A,const FMatch& C){return A.Shared!=C.Shared?A.Shared>C.Shared:Was.List[A.Old].Id<Was.List[C.Old].Id;});
    TArray<int> Kept;Kept.Init(-1,Out.List.Num());
    TArray<uint8> Taken;Taken.Init(0,Olds);
    for(const auto& Mt:Matches)if(Kept[Mt.New]<0&&!Taken[Mt.Old]){Kept[Mt.New]=Mt.Old;Taken[Mt.Old]=1;}
    for(int I=0;I<Out.List.Num();I++){
        auto& C=Out.List[I];
        if(Kept[I]>=0){const auto& O=Was.List[Kept[I]];C.Id=O.Id;C.Hue=O.Hue;C.Since=O.Since;}
        else{C.Id=Out.NextId++;C.Since=M.Day;C.Hue=FFolkNearLaw::Tints-1;}
    }
    // Colours: the Tints-1 largest circles each get their own, keeping last build's where it is still free; the rest share
    // the "other circles" colour (index Tints-1).
    {
        constexpr int Hued=FFolkNearLaw::Tints-1;
        bool Used[Hued]{};
        for(int I=0;I<FMath::Min(Hued,Out.List.Num());I++){auto& C=Out.List[I];if(C.Hue<Hued&&!Used[C.Hue])Used[C.Hue]=true;else C.Hue=-1;}
        for(int I=0;I<FMath::Min(Hued,Out.List.Num());I++){auto& C=Out.List[I];if(C.Hue>=0)continue;for(int H=0;H<Hued;H++)if(!Used[H]){Used[H]=true;C.Hue=H;break;}}
        for(int I=Hued;I<Out.List.Num();I++)Out.List[I].Hue=Hued;
    }
    if(Eventful){
        auto Enough=[&](int Shared,int Of){return Shared>=FMath::Max(L.CircleEventPeople,FMath::CeilToInt(L.CircleEventShare*Of));};
        auto Add=[&](FFolkCircleEvent&& E){Out.Events.Add(E);Out.History.Add(MoveTemp(E));};
        for(int O=0;O<Olds;O++){
            FFolkCircleEvent E;E.Kind=ECircleEvent::Split;E.Day=M.Day;E.Circle=Was.List[O].Id;E.Size=Was.List[O].Ids.Num();
            for(int I=0;I<Out.List.Num();I++)if(Enough(Overlap[I][O],E.Size))E.Parts.Add(Out.List[I].Id);
            const bool Any=E.Parts.Num()>0,Carried=Taken[O]!=0;
            if(E.Parts.Num()>=2)Add(FFolkCircleEvent(E));
            if(!Carried&&!Any){E.Kind=ECircleEvent::Ended;E.Parts.Reset();Add(MoveTemp(E));}
        }
        for(int I=0;I<Out.List.Num();I++){
            FFolkCircleEvent E;E.Kind=ECircleEvent::Merged;E.Day=M.Day;E.Circle=Out.List[I].Id;E.Size=Out.List[I].Ids.Num();
            bool Seeded=false;
            for(int O=0;O<Olds;O++){if(Enough(Overlap[I][O],Was.List[O].Ids.Num()))E.Parts.Add(Was.List[O].Id);Seeded|=Enough(Overlap[I][O],E.Size);}
            if(E.Parts.Num()>=2)Add(FFolkCircleEvent(E));
            if(Kept[I]<0&&!Seeded){E.Kind=ECircleEvent::New;E.Parts.Reset();Add(MoveTemp(E));}
        }
        if(Out.History.Num()>L.CircleHistory)Out.History.RemoveAt(0,Out.History.Num()-L.CircleHistory);
    }
    Out.Ms=(FPlatformTime::Seconds()-T0)*1000.;
}
void FFolkNear::Souls(const FFolkMap& M,int InVillage,const FFolkCircles* Circles,FFolkSoulVillage& Out)
{
    // One walk over the living's stored souls (display only): sums and each axis's sorted values.
    const double T0=FPlatformTime::Seconds();
    const int Builds=Out.Builds;
    Out=FFolkSoulVillage();Out.Builds=Builds+1;
    Out.Map=&M;Out.Village=InVillage;
    if(!M.Villages.IsValidIndex(InVillage))return;
    const auto& V=M.Villages[InVillage];
    const auto& L=FolkNearLaw;
    Out.Day=M.Day;Out.Living=V.Living;Out.Applied=M.Applied;
    const FFolkCircles* Cs=Circles&&Circles->Map==&M&&Circles->Village==InVillage?Circles:nullptr;
    Out.CircleBuilds=Cs?Cs->Builds:-1;
    TArray<int16> Values[SoulAxes];
    int64 Sum[SoulAxes]{};
    for(const auto& F:V.Folk)if(F.Alive())for(int A=0;A<SoulAxes;A++){Values[A].Add(F.Soul.Q[A]);Sum[A]+=F.Soul.Q[A];}
    const int N=Values[0].Num();
    Out.Count=N;
    if(!N)return;
    double Var=0;
    for(int A=0;A<SoulAxes;A++){
        Out.Mean[A]=double(Sum[A])/N;
        double S2=0;for(const int16 X:Values[A]){const double D=X-Out.Mean[A];S2+=D*D;}
        Out.Spread[A]=FMath::Sqrt(S2/N);Var+=S2/N;
        Values[A].Sort();
        Out.Q1[A]=Values[A][(N-1)/4];Out.Q3[A]=Values[A][3*(N-1)/4];Out.Lo[A]=Values[A][0];Out.Hi[A]=Values[A][N-1];
    }
    Out.Rms=FMath::Sqrt(Var/SoulAxes);
    Out.Alike=FMath::Max(0.,1.-Out.Rms/L.SoulUniformRms);
    auto Furthest=[&](TArray<FFolkSoulVillage::FGroup>& List){
        List.Sort([](const FFolkSoulVillage::FGroup& A,const FFolkSoulVillage::FGroup& B){
            const double Ma=FMath::Abs(A.By),Mb=FMath::Abs(B.By);return Ma!=Mb?Ma>Mb:A.Id<B.Id;});
        if(List.Num()>L.SoulGroups)List.SetNum(L.SoulGroups);
    };
    // Circles: their first leaning as the circles read it (members' mean minus the village's over the same living).
    if(Cs)for(const auto& C:Cs->List)if(C.Lean[0]>=0)Out.Circles.Add({C.Id,C.Members.Num(),C.Lean[0],C.LeanBy[0],C.Hub});
    Furthest(Out.Circles);
    // Houses with SoulHouseMin living or more: the axis whose members' mean differs most from the village's (of equals the lower).
    TMap<int32,TPair<int,TArray<int64>>> Houses;
    for(const auto& F:V.Folk){
        if(!F.Alive())continue;
        auto& H=Houses.FindOrAdd(F.House);
        if(H.Value.IsEmpty())H.Value.Init(0,SoulAxes);
        ++H.Key;for(int A=0;A<SoulAxes;A++)H.Value[A]+=F.Soul.Q[A];
    }
    for(const auto& H:Houses){
        if(H.Value.Key<L.SoulHouseMin)continue;
        int Best=-1;double By=0;
        for(int A=0;A<SoulAxes;A++){const double D=double(H.Value.Value[A])/H.Value.Key-Out.Mean[A];if(Best<0||FMath::Abs(D)>FMath::Abs(By)){Best=A;By=D;}}
        Out.Houses.Add({H.Key,H.Value.Key,Best,By,-1});
    }
    Furthest(Out.Houses);
    Out.Ms=(FPlatformTime::Seconds()-T0)*1000.;
}
bool FFolkNear::TraceSouls(const FFolkMap& M,int InVillage,FFolkSoulTrace& Trace)
{
    if(Trace.Map!=&M||Trace.Village!=InVillage){Trace=FFolkSoulTrace();Trace.Map=&M;Trace.Village=InVillage;Trace.Since=M.Day;}
    if(!M.Villages.IsValidIndex(InVillage))return false;
    if(Trace.Samples.Num()&&Trace.Samples.Last().Day==M.Day)return false;
    FFolkSoulTrace::FSample S;S.Day=M.Day;
    for(const auto& F:M.Villages[InVillage].Folk)if(F.Alive()){++S.Living;for(int A=0;A<SoulAxes;A++)S.Sum[A]+=F.Soul.Q[A];}
    for(int A=0;A<SoulAxes;A++)S.Mean[A]=S.Living?double(S.Sum[A])/S.Living:0.;
    Trace.Samples.Add(S);
    if(Trace.Samples.Num()>FolkNearLaw.SoulTraceDays){Trace.Samples.RemoveAt(0);++Trace.Dropped;}
    return true;
}
void FFolkNear::Kindreds(const FFolkMap& M,int InVillage,int Slot,FFolkKindred& Out)
{
    const double T0=FPlatformTime::Seconds();
    const int Builds=Out.Builds;
    Out=FFolkKindred();Out.Builds=Builds+1;
    Out.Map=&M;Out.Village=InVillage;Out.Slot=Slot;Out.Day=M.Day;
    if(!M.Villages.IsValidIndex(InVillage))return;
    const auto& V=M.Villages[InVillage];
    Out.Living=V.Living;
    if(!V.Folk.IsValidIndex(Slot)||!V.Folk[Slot].Alive())return;
    const auto& Me=V.Folk[Slot];
    Out.Id=Me.Life.Id;
    TArray<TPair<int64,int16>> All;All.Reserve(V.Living);
    for(int S=0;S<V.Folk.Num();S++){
        if(S==Slot||!V.Folk[S].Alive())continue;
        int64 D2=0;for(int A=0;A<SoulAxes;A++){const int64 D=int64(V.Folk[S].Soul.Q[A])-Me.Soul.Q[A];D2+=D*D;}
        All.Add({D2,int16(S)});
    }
    All.Sort([](const TPair<int64,int16>& A,const TPair<int64,int16>& B){return A.Key!=B.Key?A.Key<B.Key:A.Value<B.Value;});
    const int K=FMath::Min(FolkNearLaw.KindredShown,All.Num());
    for(int I=0;I<K;I++)Out.Lines.Add({All[I].Value,int(FMath::RoundToInt(FMath::Sqrt(double(All[I].Key)))),false});
    // The furthest, of equals the lower slot, from those not already nearest.
    TArray<TPair<int64,int16>> Far(All.GetData()+K,All.Num()-K);
    Far.Sort([](const TPair<int64,int16>& A,const TPair<int64,int16>& B){return A.Key!=B.Key?A.Key>B.Key:A.Value<B.Value;});
    for(int I=0;I<FMath::Min(FolkNearLaw.KindredShown,Far.Num());I++)Out.Lines.Add({Far[I].Value,int(FMath::RoundToInt(FMath::Sqrt(double(Far[I].Key)))),true});
    Out.Ms=(FPlatformTime::Seconds()-T0)*1000.;
}
FString FFolkNear::LeanWords(int Axis,double Mean)
{
    const int Of=FMath::RoundToInt(FMath::Abs(Mean));
    if(Of<=FolkNearLaw.SoulNeutral)return FString::Printf(TEXT("leans neither way, %d"),Of);
    return FString::Printf(TEXT("leans %s, %d of 1000"),*FolkPoleWord(Axis,Mean>0),Of);
}
const TCHAR* FFolkNear::AlikeWord(double Alike)
{
    const auto& C=FolkNearLaw.AlikeCuts;
    return Alike>=C[0]?TEXT("very alike"):Alike>=C[1]?TEXT("alike"):Alike>=C[2]?TEXT("mixed"):TEXT("very mixed");
}
void FFolkNear::Headlines(const FFolkMap& M,int InVillage,uint8 Rate,FFolkHeadline& H)
{
    if(!M.Villages.IsValidIndex(InVillage))return;
    const auto& V=M.Villages[InVillage];
    const auto Today=V.LatestDayEvents();
    bool Fresh=false;
    if(H.Map!=&M||H.Village!=InVillage){H=FFolkHeadline();H.Map=&M;H.Village=InVillage;Fresh=true;}
    // The rate raised starts a run; lowered, the run stands until the next day turns.
    if(Rate>0&&!H.Raised){H.RunRate=Rate;H.RunFrom=-1;H.RunDays=0;FMemory::Memzero(H.Run);H.InRun=false;}
    H.Raised=Rate>0;H.RunRate=FMath::Max(H.RunRate,Rate);
    if(Fresh||V.DayEventsDay!=H.Day||Today.Num()<H.Taken){
        FMemory::Memzero(H.Count);H.Deaths.Reset();H.Day=V.DayEventsDay;H.Taken=0;
        if(H.Raised&&!Fresh){if(H.RunFrom<0)H.RunFrom=H.Day;++H.RunDays;H.InRun=true;}
        else{H.InRun=false;if(!H.Raised){H.RunFrom=-1;H.RunDays=0;FMemory::Memzero(H.Run);}}
    }
    for(int K=H.Taken;K<Today.Num();K++){
        const auto& E=Today[K];
        ++H.Count[int(E.Kind)];
        if(E.Kind==EFolkEvent::Death&&H.Deaths.Num()<FolkNearLaw.HeadlineDeaths)H.Deaths.Add(E);
        if(H.InRun)++H.Run[int(E.Kind)];
    }
    H.Taken=Today.Num();
}
FString FFolkNear::HeadlineWords(const FFolkMap& M,const FSettlement& V,const FFolkHeadline& H,bool Running)
{
    const auto& L=FolkNearLaw;
    const int64* C=Running?H.Run:nullptr;
    FString Out;
    for(const EFolkEvent Kind:L.HappeningOrder){
        const int64 X=Running?C[int(Kind)]:H.Count[int(Kind)];
        if(!X)continue;
        Out+=FString::Printf(TEXT("%s%lld %s"),Out.IsEmpty()?TEXT(""):TEXT(",  "),X,L.KindWords[int(Kind)]);
        if(!Running&&Kind==EFolkEvent::Death&&H.Deaths.Num()){
            // Name, age and cause of the first deaths, from the ledger.
            const int Year=FMath::Max(1,M.DaysPerYear);
            TArray<FString> Who;
            for(const auto& E:H.Deaths){
                const auto* D=V.Buried(E.Who);
                Who.Add(FString::Printf(TEXT("%s, %d, %s"),*FolkLabel(M,V,E.Who,false),D?(D->Died-D->Born)/Year:0,FolkDeathWord(E.Detail)));
            }
            Out+=TEXT(" (")+FString::Join(Who,TEXT("; "))+TEXT(")");
        }
    }
    if(Out.IsEmpty())Out=TEXT("nothing noted");
    if(Running)return FString::Printf(TEXT("since day %d at x%d, %d days:  "),H.RunFrom,L.DayRates[FMath::Min<int>(FMath::Max<int>(H.RunRate,1),FFolkNearLaw::Rates-1)],H.RunDays)+Out;
    return FString::Printf(TEXT("today, day %d:  "),H.Day)+Out;
}
void FFolkNear::Logs(const FFolkMap& M,int InVillage,int Slot,FFolkLog& Log)
{
    if(!M.Villages.IsValidIndex(InVillage))return;
    const auto& V=M.Villages[InVillage];
    const int32 Id=V.Folk.IsValidIndex(Slot)&&V.Folk[Slot].Alive()?V.Folk[Slot].Life.Id:0;
    const auto Today=V.LatestDayEvents();
    if(Log.Map!=&M||Log.Village!=InVillage||Log.Id!=Id){
        Log=FFolkLog();Log.Map=&M;Log.Village=InVillage;Log.Id=Id;
        if(!Id)return;
        Log.Since=Log.LastDay=V.DayEventsDay; // the day being watched counts from its start
    }else if(!Id)return;
    else if(V.DayEventsDay!=Log.LastDay||Today.Num()<Log.Taken){
        Log.Missed+=FMath::Max(0,V.DayEventsDay-Log.LastDay-1);
        Log.LastDay=V.DayEventsDay;Log.Taken=0;
    }
    for(int K=Log.Taken;K<Today.Num();K++)if(Involves(Today[K],Id))Log.Events.Insert(Today[K],0); // newest first
    Log.Taken=Today.Num();
}
void FFolkNear::Listen(const FFolkMap& M,int InVillage,TFunctionRef<bool(FVector2D)> Seen)
{
    const auto& L=FolkNearLaw;
    Happenings.RemoveAll([&](const FHappening& H){return Clock-H.Born>=L.HappeningSeconds;});
    LastHeard.Reset();Arrived.Reset();
    if(!M.Villages.IsValidIndex(InVillage))return;
    const auto& V=M.Villages[InVillage];
    const auto Today=V.LatestDayEvents();
    auto Rank=[&](EFolkEvent Kind){for(int K=0;K<FFolkNearLaw::EventKinds;K++)if(L.HappeningOrder[K]==Kind)return K;return int(FFolkNearLaw::EventKinds);};
    // Where each person an event names stands now: their circle, or where the dead last stood.
    auto Place=[&](FHappening& H){
        bool Placed=true;
        if(!H.Count)H.At[0]=FVector2D::ZeroVector; // a god's act lands on the village centre
        for(int I=0;I<H.Count;I++){
            const int32 Id=H.Ids[I];
            const int S=H.Slots[I]>=0&&V.Folk.IsValidIndex(H.Slots[I])&&V.Folk[H.Slots[I]].Alive()&&V.Folk[H.Slots[I]].Life.Id==Id?H.Slots[I]
                :V.Folk.IndexOfByPredicate([&](const FFolk& F){return F.Alive()&&F.Life.Id==Id;});
            if(S>=0&&Marks.IsValidIndex(S)&&Marks[S].Id==Id){H.Slots[I]=int16(S);H.At[I]=Marks[S].At;}
            else if(const FVector2D* G=Gone.Find(Id)){H.Slots[I]=-1;H.At[I]=*G;}
            else if(!H.At[I].IsZero())H.Slots[I]=-1; // placed when it arrived, gone since: where they last stood
            else Placed=false;
        }
        return Placed;
    };
    if(HeardMap!=&M||HeardVillage!=InVillage){
        // A new visit starts with what has already happened today taken as heard: nothing old becomes a mark.
        Queue.Reset();HeardMap=&M;HeardVillage=InVillage;HeardDay=V.DayEventsDay;HeardTaken=Today.Num();NextRelease=Clock;
    }else{
        if(V.DayEventsDay!=HeardDay||Today.Num()<HeardTaken){
            // A new day's events: what still waits from the last is dropped, counted.
            for(const auto& H:Queue){LastHeard.Add({H.E,EHeard::Dropped});++Dropped;}
            Queue.Reset();HeardDay=V.DayEventsDay;HeardTaken=0;
        }
        for(int K=HeardTaken;K<Today.Num();K++){
            const FFolkEvent& E=Today[K];
            Arrived.Add(E);++Taken;
            FHappening H;H.E=E;H.Count=Named(E,H.Ids);
            for(int I=0;I<H.Count;I++)H.At[I]=FVector2D::ZeroVector;
            Place(H); // where they stand as it arrives (the dead before their circle goes)
            const int R=Rank(E.Kind);
            int At=Queue.Num();
            while(At>0&&Rank(Queue[At-1].E.Kind)>R)--At; // after every waiting event of the same or a higher rank
            Queue.Insert(MoveTemp(H),At);
        }
        HeardTaken=Today.Num();
    }
    // Out of the queue, in order: what cannot be placed or is out of view leaves at once, counted; a mark leaves when there
    // is room and the gap since the last has passed.
    while(Queue.Num()&&Happenings.Num()<L.HappeningsShown){
        FHappening& H=Queue[0];
        const bool Placed=Place(H);
        bool Visible=Placed;
        for(int I=0;Visible&&I<FMath::Max(1,H.Count);I++)Visible=Seen(H.At[I]);
        if(Placed&&Visible){
            if(Clock<NextRelease)break;
            H.Born=Clock;H.Text=FolkEventWords(M,V,H.E,false);
            LastHeard.Add({H.E,EHeard::Shown});++Shown;
            Happenings.Add(MoveTemp(H));
            NextRelease=Clock+L.HappeningGapSeconds;
        }else{LastHeard.Add({H.E,Placed?EHeard::Unseen:EHeard::Nobody});++(Placed?Unseen:Nobody);}
        Queue.RemoveAt(0,1,EAllowShrinking::No);
    }
}
void FFolkNear::Recalls(const FFolkMap& M,int InVillage,int Slot,FFolkRecall& Out)
{
    const double T0=FPlatformTime::Seconds();
    Out=FFolkRecall();
    Out.Map=&M;Out.Village=InVillage;Out.Slot=Slot;Out.Day=M.Day;
    if(!M.Villages.IsValidIndex(InVillage))return;
    const auto& V=M.Villages[InVillage];
    Out.Stored=V.Memories.Num();
    if(!V.Folk.IsValidIndex(Slot)||!V.Folk[Slot].Alive())return;
    const auto& F=V.Folk[Slot];
    const auto& Mind=M.Catalogue().Mind;
    Out.Id=F.Life.Id;
    Out.Mood=M.MoodOf(V,F);
    // Every need row, its level now against its wake level; the pressing first, then the fullest.
    for(int R=0;R<Mind.Needs.Num();R++){
        const int Level=M.Need(V,F,R),Wake=Mind.Needs[R].Wake;
        Out.Needs.Add({R,Level,Wake,Level>=Wake,Mind.Needs[R].Felt}); // the needs file says which rows are felt
    }
    Algo::StableSort(Out.Needs,[](const FFolkRecall::FNeed& A,const FFolkRecall::FNeed& B){return A.Pressing!=B.Pressing?A.Pressing:A.Level>B.Level;});
    // The memories still felt, strongest first (the newest first among equals); whom each is about, if a person.
    const auto Mine=V.MemoriesOf(F.Life.Id);
    for(int I=Mine.Num()-1;I>=0;I--){
        const int Felt=M.Felt(Mine[I]);
        if(!Felt)continue;
        FFolkRecall::FItem It;It.Memory=Mine[I];It.Felt=Felt;
        It.Person=Mind.Memories.IsValidIndex(Mine[I].Row)&&Mind.Memories[Mine[I].Row].About==EMemoryAbout::Other&&Mine[I].About>0;
        if(It.Person)It.Slot=int16(V.Folk.IndexOfByPredicate([&](const FFolk& O){return O.Alive()&&O.Life.Id==Mine[I].About;}));
        Out.Felt.Add(It);
    }
    Algo::StableSort(Out.Felt,[](const FFolkRecall::FItem& A,const FFolkRecall::FItem& B){return FMath::Abs(A.Felt)>FMath::Abs(B.Felt);});
    // One line per living person: the strongest felt memory about them. The dead are counted, not drawn.
    TSet<int16> Lined;
    for(int I=0;I<Out.Felt.Num();I++){
        const auto& It=Out.Felt[I];
        if(!It.Person)continue;
        if(It.Slot<0){++Out.AboutDead;continue;}
        if(It.Slot==Slot||Lined.Contains(It.Slot))continue;
        Lined.Add(It.Slot);Out.Lines.Add(I);
    }
    // The stat sheet and calling, as the simulation derives them (display only).
    FolkSheet(M,V,F,Out.Sheet);
    for(const auto& S:Out.Sheet)Out.Why.Add(S.NowPoints<S.InbornPoints?FolkStatWhy(M,V,F,S):FString());
    Out.Calling=FolkCalling(M.Catalogue(),F);
    Out.MoodWord=FolkMoodWord(M.Catalogue(),Out.Mood);
    // The soul as stored (display only): current and inborn per axis, and what life changed in the simulation's own words,
    // one line per axis moved at least its Least, largest first (ties to the lower axis), set on that axis's row.
    for(int A=0;A<SoulAxes;A++){FFolkRecall::FSoulRow Row;Row.Axis=A;Row.Now=F.Soul.Q[A];Row.Inborn=F.Born.Q[A];Row.HasInborn=true;Out.Soul.Add(Row);}
    {
        TArray<FString> Changed;FolkDriftWords(M.Catalogue(),V,F,Changed);
        int Moves[SoulAxes];for(int A=0;A<SoulAxes;A++)Moves[A]=A;
        Algo::StableSort(Moves,[&](int X,int Y){return FMath::Abs(int(F.Soul.Q[X])-int(F.Born.Q[X]))>FMath::Abs(int(F.Soul.Q[Y])-int(F.Born.Q[Y]));});
        for(int K=0;K<Changed.Num()&&K<SoulAxes;K++)Out.Soul[Moves[K]].Moved=MoveTemp(Changed[K]);
    }
    TArray<int> Order;for(int A=0;A<SoulAxes;A++)Order.Add(A);
    Order.Sort([&](int A,int B){const int Ma=FMath::Abs(int(F.Soul.Q[A])),Mb=FMath::Abs(int(F.Soul.Q[B]));return Ma!=Mb?Ma>Mb:A<B;});
    for(int K=0;K<FMath::Min(FolkNearLaw.CardLeanings,SoulAxes);K++)Out.Leanings.Add(Order[K]);
    Out.Ms=(FPlatformTime::Seconds()-T0)*1000.;
}
void FFolkNear::RankHouses(const FFolkMap&,const FSettlement& V,TArray<FFolkHouseRow>& Out)
{
    // One walk over the living: each house's standing (the sum FFolkMap::HouseStanding makes), living and most regarded.
    Out.Reset();
    TMap<int32,int32> At;
    for(int S=0;S<V.Folk.Num();S++){
        const auto& F=V.Folk[S];
        if(!F.Alive())continue;
        int32& I=At.FindOrAdd(F.House,INDEX_NONE);
        if(I<0){I=Out.Num();Out.Add({F.House,0,0,int16(S)});}
        auto& R=Out[I];
        R.Standing+=F.Standing;++R.Living;
        if(F.Standing>V.Folk[R.Top].Standing)R.Top=int16(S);
    }
    Out.Sort([](const FFolkHouseRow& A,const FFolkHouseRow& B){return A.Standing!=B.Standing?A.Standing>B.Standing:A.Living!=B.Living?A.Living>B.Living:A.House<B.House;});
}
void FFolkNear::Trees(const FFolkMap& M,int InVillage,int Slot,FFolkTree& Out)
{
    using FNode=FFolkTree::FNode;
    const double T0=FPlatformTime::Seconds();
    Out=FFolkTree();
    Out.Map=&M;Out.Village=InVillage;Out.Slot=Slot;Out.Day=M.Day;Out.Applied=M.Applied;
    if(!M.Villages.IsValidIndex(InVillage))return;
    const auto& V=M.Villages[InVillage];
    Out.TieCount=V.Ties.Num();Out.StandingDay=V.StandingDay;
    if(!V.Folk.IsValidIndex(Slot)||!V.Folk[Slot].Alive())return;
    const auto& L=FolkNearLaw;
    const auto& X=M.Catalogue().Ties;
    const auto& F=V.Folk[Slot];
    const int32 H=F.House;
    Out.Id=F.Life.Id;Out.House=H;Out.Founder=H;
    // A child takes the house of the parent its kind names (folk-kinds.json `house`); a founding pair share one house.
    const auto& Kinds=M.Catalogue().Heredity.Kinds;
    auto ByFather=[&](uint8 Kind){return !Kinds.IsValidIndex(Kind)||Kinds[Kind].House==EFolkLine::Father;};
    // Every member: the living whose House it is, and the ledger's dead whose House it is.
    TMap<int32,int16> SlotOf;SlotOf.Reserve(V.Living);
    TArray<FNode> All;
    for(int S=0;S<V.Folk.Num();S++){
        const auto& O=V.Folk[S];
        if(!O.Alive())continue;
        SlotOf.Add(O.Life.Id,int16(S));
        if(O.House!=H)continue;
        FNode N;N.Id=O.Life.Id;N.House=H;N.Mother=O.Life.Parent;N.Father=O.Father;N.Slot=int16(S);N.ByFather=ByFather(O.Kind);
        All.Add(N);++Out.Living;
        if(N.Id==H)Out.FounderSlot=int16(S);
    }
    for(int R=0;R<V.Dead.Num();R++){
        const auto& D=V.Dead[R];
        if(D.House!=H)continue;
        FNode N;N.Id=D.Id;N.House=H;N.Mother=D.Mother;N.Father=D.Father;N.Row=R;N.ByFather=ByFather(D.Kind);
        All.Add(N);++Out.Dead;
        if(N.Id==H)Out.FounderRow=R;
    }
    Out.Members=All.Num();
    // Generations down the tree parent: the parent the house came by (the father or the mother, as the kind says), else the other parent if of the house. Ids do not order a line: the
    // founding generation's parents were given ids after their children. A loop of stored parents (none is expected) is cut
    // where it closes, so every walk ends.
    All.Sort([](const FNode& A,const FNode& B){return A.Id<B.Id;});
    TMap<int32,int32> Index;Index.Reserve(All.Num());
    for(int I=0;I<All.Num();I++)Index.Add(All[I].Id,I);
    TArray<int32> Up;Up.Init(INDEX_NONE,All.Num());
    for(int I=0;I<All.Num();I++){
        const auto& N=All[I];
        const int32 First=N.ByFather?N.Father:N.Mother,Second=N.ByFather?N.Mother:N.Father;
        const int32* P=First?Index.Find(First):nullptr;
        if(!P&&Second)P=Index.Find(Second);
        if(P&&*P!=I)Up[I]=*P;
    }
    {
        TArray<int32> Gen,Path;Gen.Init(INDEX_NONE,All.Num());
        for(int I=0;I<All.Num();I++){
            Path.Reset();
            int J=I;
            while(J>=0&&Gen[J]<0&&Path.Num()<=All.Num()){
                if(Path.Contains(J)){Up[Path.Last()]=INDEX_NONE;break;} // a loop: its last step is cut
                Path.Add(J);J=Up[J];
            }
            for(int K=Path.Num()-1;K>=0;K--){const int32 Q=Path[K];Gen[Q]=Up[Q]>=0&&Gen[Up[Q]]>=0?Gen[Up[Q]]+1:0;}
        }
        for(int I=0;I<All.Num();I++){All[I].Gen=Gen[I];Out.Generations=FMath::Max(Out.Generations,Gen[I]+1);}
    }
    // Which members are drawn, at most TreeNodes: the selected person and their line up, the founder, the living, the dead
    // ancestors of the living drawn, then the other dead, latest death first.
    TArray<uint8> Keep;Keep.Init(0,All.Num());
    int Kept=0;
    auto Take=[&](int I){if(I>=0&&!Keep[I]&&Kept<L.TreeNodes){Keep[I]=1;++Kept;}};
    if(const int32* Me=Index.Find(Out.Id))for(int I=*Me;I>=0;I=Up[I])Take(I);
    if(const int32* Fo=Index.Find(H))Take(*Fo);
    for(int I=0;I<All.Num();I++)if(All[I].Slot>=0)Take(I);
    for(int I=0;I<All.Num();I++)if(Keep[I]&&All[I].Slot>=0)for(int J=Up[I];J>=0;J=Up[J])Take(J);
    TArray<int32> Others;
    for(int I=0;I<All.Num();I++)if(!Keep[I])Others.Add(I);
    Others.Sort([&](int32 A,int32 B){
        const int Da=All[A].Row>=0?V.Dead[All[A].Row].Died:MAX_int32,Db=All[B].Row>=0?V.Dead[All[B].Row].Died:MAX_int32;
        return Da!=Db?Da>Db:All[A].Id>All[B].Id;
    });
    for(const int32 I:Others)Take(I);
    Out.Hidden=All.Num()-Kept;
    TArray<int32> NodeOf;NodeOf.Init(INDEX_NONE,All.Num());
    for(int I=0;I<All.Num();I++)if(Keep[I]){NodeOf[I]=Out.Nodes.Num();Out.Nodes.Add(All[I]);}
    for(int I=0;I<All.Num();I++)if(Keep[I]){
        auto& N=Out.Nodes[NodeOf[I]];
        N.Parent=Up[I]>=0?NodeOf[Up[I]]:INDEX_NONE;
        // A line from each parent of the house drawn, the tree parent and the other.
        for(const int32 P:{N.Mother,N.Father})if(P)if(const int32* J=Index.Find(P);J&&NodeOf[*J]>=0)Out.Joins.Add({NodeOf[*J],NodeOf[I],false});
    }
    // Partners, living only (the ledger keeps no partner): a partner of the house drawn joins, one from another house stands beside.
    const int Own=Out.Nodes.Num();
    for(int K=0;K<Own;K++){
        const int16 S=Out.Nodes[K].Slot;
        if(S<0)continue;
        const int16 P=V.Folk[S].Partner;
        if(P==S||!V.Folk.IsValidIndex(P)||!V.Folk[P].Alive()||V.Folk[P].Partner!=S)continue;
        const auto& O=V.Folk[P];
        if(O.House==H){
            const int J=Out.Find(O.Life.Id);
            if(J>=0&&Out.Nodes[K].Id<O.Life.Id)Out.Joins.Add({K,J,true});
            continue;
        }
        FNode N;N.Id=O.Life.Id;N.House=O.House;N.Mother=O.Life.Parent;N.Father=O.Father;N.Slot=P;N.Outside=true;N.Gen=Out.Nodes[K].Gen;N.Beside=K;
        Out.Joins.Add({K,Out.Nodes.Num(),true});
        Out.Nodes.Add(N);
    }
    // The ground's lines: every living parent and living child of the house, drawn or not in the panel.
    for(const auto& N:All){
        if(N.Slot<0)continue;
        for(const int32 P:{N.Mother,N.Father})if(P)if(const int16* S=SlotOf.Find(P);S&&V.Folk[*S].House==H)Out.Descent.Add({*S,N.Slot});
    }
    // Layout: each member's subtree is as wide as its children together, or its own place (two with a partner beside); a
    // member stands over the middle of its children, its outside partner on its right.
    const int N=Out.Nodes.Num();
    TArray<TArray<int32>> Kids;Kids.SetNum(N);
    TArray<int32> Roots,PartnerOf;PartnerOf.Init(INDEX_NONE,N);
    for(int K=0;K<N;K++){
        const auto& Q=Out.Nodes[K];
        if(Q.Outside)PartnerOf[Q.Beside]=K;
        else if(Q.Parent>=0)Kids[Q.Parent].Add(K);
        else Roots.Add(K);
    }
    // A root with no children of its own drawn under it that is the other parent of someone drawn (a founding couple both
    // of the house) stands beside that someone's tree parent, in the same generation, instead of alone at the edge.
    for(int R=Roots.Num()-1;R>=0;R--){
        const int32 K=Roots[R];
        if(!Kids[K].IsEmpty()||PartnerOf[K]>=0)continue;
        const int32 Id=Out.Nodes[K].Id;
        for(int C=0;C<Own;C++){
            const auto& Q=Out.Nodes[C];
            if((Q.Mother!=Id&&Q.Father!=Id)||Q.Parent<0||Q.Parent==K)continue;
            if(PartnerOf[Q.Parent]<0&&Out.Nodes[Q.Parent].Gen==Out.Nodes[K].Gen){PartnerOf[Q.Parent]=K;Roots.RemoveAt(R);}
            break;
        }
    }
    TArray<double> Wide,From;Wide.Init(0,N);From.Init(0,N);
    TArray<int32> Order;for(int K=0;K<Own;K++)Order.Add(K);
    Algo::StableSortBy(Order,[&](int32 K){return Out.Nodes[K].Gen;}); // parents before their children
    for(int O=Own-1;O>=0;O--){
        const int32 K=Order[O];
        double Sum=0;for(const int32 C:Kids[K])Sum+=Wide[C];
        Wide[K]=FMath::Max(Sum,PartnerOf[K]>=0?2.:1.);
    }
    double Left=0;
    for(const int32 R:Roots){From[R]=Left;Left+=Wide[R];}
    TArray<uint8> Beside;Beside.Init(0,N);for(int K=0;K<N;K++)if(PartnerOf[K]>=0)Beside[PartnerOf[K]]=1;
    for(const int32 K:Order){
        if(Beside[K])continue; // placed by the one they stand beside
        const double Mid=From[K]+.5*Wide[K];
        const int32 P=PartnerOf[K];
        Out.Nodes[K].X=P>=0?Mid-.5:Mid;
        if(P>=0)Out.Nodes[P].X=Mid+.5;
        double Sum=0;for(const int32 C:Kids[K])Sum+=Wide[C];
        double At=From[K]+.5*(Wide[K]-Sum);
        for(const int32 C:Kids[K]){From[C]=At;At+=Wide[C];}
    }
    Out.Width=FMath::CeilToInt(Left);
    // The card: standing and rank among the village's houses, regard toward the house, house grudges, the heir.
    Out.Standing=M.HouseStanding(V,H);
    TArray<FFolkHouseRow> Ranked;RankHouses(M,V,Ranked);
    Out.Houses=Ranked.Num();
    Out.Rank=Ranked.IndexOfByPredicate([&](const FFolkHouseRow& R){return R.House==H;})+1;
    TMap<int32,int> Res,By;
    for(const auto& T:V.Ties){
        if(TieKind(T.Target)!=ETieTarget::House)continue;
        const int16* S=SlotOf.Find(T.Who);
        if(!S)continue;
        const auto& Holder=V.Folk[*S];
        const int R=M.Regard(V,Holder,T.Target);
        const int32 Of=TieId(T.Target);
        if(Of==H){Out.Warm+=R>0;Out.Cold+=R<0;}
        if(R>X.Resent)continue; // resent: at or below the ties file's resent word
        if(Holder.House==H&&Of!=H)Res.FindOrAdd(Of)++;
        else if(Of==H&&Holder.House!=H)By.FindOrAdd(Holder.House)++;
    }
    auto List=[](const TMap<int32,int>& Counted,TArray<TPair<int32,int>>& To){
        for(const auto& E:Counted)To.Add({E.Key,E.Value});
        To.Sort([](const TPair<int32,int>& A,const TPair<int32,int>& B){return A.Value!=B.Value?A.Value>B.Value:A.Key<B.Key;});
    };
    List(Res,Out.Resents);List(By,Out.ResentedBy);
    Out.HeirRows=!X.Heirs.IsEmpty();
    if(Out.HeirRows)M.Heirs(V,Slot,Out.Heirs);
    Out.Ms=(FPlatformTime::Seconds()-T0)*1000.;
}
void FFolkNear::PlaceTree(const FFolkTree& Tree,FBox2D Panel,TArray<FVector2D>& At,float& Radius,float Zoom,double Centre,float* OutGap,float* OutLeft)
{
    // Generations top to bottom, neighbours a gap apart (narrower when the tree is wide), centred in the panel. Zoomed,
    // the gap grows Zoom times and the panel shows the part of the tree around Centre (a share of its width).
    const auto& L=FolkNearLaw;
    At.SetNum(Tree.Nodes.Num());
    const FVector2D Span=Panel.GetSize();
    const float Gap=FMath::Min(L.TreeGapU,float(Span.X/FMath::Max(1,Tree.Width)))*FMath::Clamp(Zoom,1.f,L.TreeZoomMost);
    Radius=FMath::Clamp(L.TreeNodeU*Gap/L.TreeGapU,L.TreeNodeMinU,L.TreeNodeU);
    const int Rows=FMath::Max(1,Tree.Generations);
    const float Row=Rows>1?FMath::Max(0.f,float(Span.Y)-2*Radius-4)/(Rows-1):0;
    const float Wide=Gap*Tree.Width;
    float Left=Panel.Min.X+.5f*(float(Span.X)-Wide);
    if(Wide>Span.X){
        const double Half=.5*Span.X/Wide,C=FMath::Clamp(Centre,Half,1.-Half);
        Left=float(Panel.GetCenter().X-C*Wide);
    }
    if(OutGap)*OutGap=Gap;
    if(OutLeft)*OutLeft=Left;
    for(int K=0;K<Tree.Nodes.Num();K++)At[K]=FVector2D(Left+Gap*(Tree.Nodes[K].X+.5),Panel.Min.Y+Radius+2+Row*Tree.Nodes[K].Gen);
}
int FFolkNear::PickTree(TConstArrayView<FVector2D> At,float Radius,FVector2D P)
{
    int Best=INDEX_NONE;double Near=FMath::Square(Radius+2.);
    for(int K=0;K<At.Num();K++){const double D=FVector2D::DistSquared(At[K],P);if(D<=Near){Near=D;Best=K;}}
    return Best;
}
FString FFolkNear::TreeWords(const FFolkMap& M,const FSettlement& V,const FFolkTree& Tree,int Node)
{
    if(!Tree.Nodes.IsValidIndex(Node))return FString();
    const auto& N=Tree.Nodes[Node];
    const int Year=FMath::Max(1,M.DaysPerYear);
    if(N.Row>=0&&V.Dead.IsValidIndex(N.Row)){
        const auto& D=V.Dead[N.Row];
        // The ledger row: name, how they died (the death event's words), then their days.
        FFolkEvent E;E.Day=D.Died;E.Who=D.Id;E.Kind=EFolkEvent::Death;E.Detail=D.Cause;
        return FString::Printf(TEXT("%s    born day %d (year %d),  died day %d (year %d),  aged %d"),*FolkEventWords(M,V,E),D.Born,D.Born/Year,D.Died,D.Died/Year,(D.Died-D.Born)/Year);
    }
    if(!V.Folk.IsValidIndex(N.Slot)||!V.Folk[N.Slot].Alive())return FString();
    const auto& F=V.Folk[N.Slot];
    return FString::Printf(TEXT("%s    %d years    %s"),*FolkLabel(M,V,F.Life.Id),M.Age(F)/Year,
        N.Outside?*FString::Printf(TEXT("partner, of house %s"),*FolkHouseLabel(M,V,F.House)):F.Life.Id==Tree.Founder?TEXT("founder, living    /    click to select"):TEXT("living    /    click to select"));
}
FBox2D FFolkNear::Clear(TConstArrayView<FBox2D> Placed,FBox2D Box,float Step,int Tries)
{
    for(int Try=0;Try<Tries&&Placed.ContainsByPredicate([&](const FBox2D& O){return O.Intersect(Box);});Try++)Box=Box.ShiftBy(FVector2D(0,Step));
    return Box;
}
}

namespace
{
const TCHAR* DoingNames[]={TEXT("resting or waiting"),TEXT("food"),TEXT("materials"),TEXT("making, building"),TEXT("lessons"),TEXT("family"),TEXT("exploring"),TEXT("asking, sharing")};
const TCHAR* HungerNames[]={TEXT("fed"),TEXT("1 day unfed"),TEXT("2 days unfed"),TEXT("3+ days unfed")};
const TCHAR* TintNames[]={TEXT("none"),TEXT("house"),TEXT("doing"),TEXT("hunger"),TEXT("standing"),TEXT("regard toward them"),TEXT("regard toward the house"),TEXT("mood"),TEXT("circle"),TEXT("stat"),TEXT("soul")};
const TCHAR* LinkNames[]={TEXT("partner"),TEXT("mother"),TEXT("father"),TEXT("children"),TEXT("keeper"),TEXT("keeps"),TEXT("with now"),TEXT("asked today")};
static_assert(UE_ARRAY_COUNT(DoingNames)==FFolkNearLaw::DoingKinds&&UE_ARRAY_COUNT(HungerNames)==FFolkNearLaw::HungerBands&&UE_ARRAY_COUNT(TintNames)==int(EFolkTint::Count));
static_assert(UE_ARRAY_COUNT(LinkNames)==FFolkNearLaw::LinkKinds);
FColor TintColour(EFolkTint Mode,int Group)
{
    const auto& L=FolkNearLaw;
    switch(Mode){
    case EFolkTint::House: return L.House[FMath::Clamp(Group,0,FFolkNearLaw::Tints-1)];
    case EFolkTint::Doing: return Group<FFolkNearLaw::DoingKinds?L.Doing[Group]:L.Plain;
    case EFolkTint::Hunger: return Group<FFolkNearLaw::HungerBands?L.Hunger[Group]:L.Plain;
    default: return L.Plain;
    }
}
// What a person is doing, in the words of their stored option.
FString DoingWord(const FFolkMap& M,const FFolk& F)
{
    const auto& R=M.Catalogue();
    if(!F.Days||F.Option==255||!R.Policy.Options.IsValidIndex(F.Option))return TEXT("waiting");
    const auto& O=R.Policy.Options[F.Option];
    return O.Label.IsEmpty()?O.Id:O.Label;
}
}

namespace Biosphere
{
FColor FolkCircleColour(int Hue){return Hue>=0&&Hue<FFolkNearLaw::Tints-1?FolkNearLaw.House[Hue]:FolkNearLaw.Plain;}
FColor FolkDiscColour(const FFolkNear& Near,int Slot)
{
    // The colour group of the mode, or in the standing and regard modes the value's step; in the regard modes, someone with
    // no value (the selected person themself, or no stored tie toward the house) stays plain.
    const auto& L=FolkNearLaw;
    if(!Near.Marks.IsValidIndex(Slot))return L.Plain;
    if(Near.Tint==EFolkTint::Circle){
        const auto& Cs=Near.Circles;
        if(Cs.Village!=Near.Village||!Cs.Of.IsValidIndex(Slot))return L.Plain;
        return Cs.Of[Slot]>=0?FolkCircleColour(Cs.List[Cs.Of[Slot]].Hue):L.Alone;
    }
    const bool Shaded=FFolkNear::Valued(Near.Tint)&&Near.ShadedTint==Near.Tint&&Near.Value.Num()==Near.Marks.Num()&&Near.Holds.Num()==Near.Marks.Num();
    if(!Shaded)return TintColour(Near.Tint,Near.Marks[Slot].Tint);
    if(Near.Tint==EFolkTint::Standing)return L.StandingScale[Near.Band(Near.Value[Slot])];
    if(Near.Tint==EFolkTint::Mood)return L.MoodScale[Near.Band(Near.Value[Slot])];
    if(FFolkNear::Sheeted(Near.Tint))return (Near.Tint==EFolkTint::Stat?L.StatScale:L.SoulScale)[Near.Band(Near.Value[Slot])];
    return Near.ShadedFor&&Near.Holds[Slot]?L.RegardScale[Near.Band(Near.Value[Slot])]:L.Plain;
}
namespace
{
// A flat ring as one strip of triangles, with as many sides as its size on screen needs (the brush's Ring strokes every
// side as a feathered six-triangle ribbon with about twenty sides at any size: most of the tree panel's cost in big houses).
void Hoop(Illumination::FBrush& Brush,FVector2D C,float R,float Thick,FLinearColor Tint)
{
    const float Px=R*Brush.Scale;
    const int Sides=FMath::Clamp(FMath::CeilToInt(Px*FolkNearLaw.DiscSidesPerPx*2.f),8,40);
    const float In=FMath::Max(0.f,R-Thick*.5f),Out=R+Thick*.5f;
    FVector2D A0=C+FVector2D(In,0),A1=C+FVector2D(Out,0);
    for(int I=1;I<=Sides;I++){
        const float T=2*UE_PI*I/Sides;
        const FVector2D D(FMath::Cos(T),FMath::Sin(T)),B0=C+D*In,B1=C+D*Out;
        Brush.Tri(A0,A1,B1,Tint,Tint,Tint);Brush.Tri(A0,B1,B0,Tint,Tint,Tint);
        A0=B0;A1=B1;
    }
}
}
int PaintFolkTree(Illumination::FBrush& Brush,const FFolkNear& Near,const FFolkTree& Tree,TConstArrayView<FVector2D> At,float Radius,int Hover)
{
    // Parent to child as elbows (down from the parent, across, down to the child), partners joined side by side; then the
    // nodes: the living filled in their circle's colour, the dead hollow, a partner from another house in a grey ring.
    const auto& L=FolkNearLaw;
    const FLinearColor Rim=FLinearColor::FromSRGBColor(L.Rim),Line=FLinearColor::FromSRGBColor(L.TreeLine),Pair=FLinearColor::FromSRGBColor(L.Link[int(EFolkLink::Partner)]);
    const float W=FMath::Max(1.f,Radius*.28f);
    // A zoomed tree shows only what falls in its panel: nodes outside are left out, lines are cut at the panel's sides.
    const bool Clip=Near.TreeBox.bIsValid;
    const double Lo=Clip?Near.TreeBox.Min.X:-1e9,Hi=Clip?Near.TreeBox.Max.X:1e9;
    auto In=[&](FVector2D P){return P.X>=Lo-Radius&&P.X<=Hi+Radius;};
    auto Cut=[&](FVector2D P){return FVector2D(FMath::Clamp(P.X,Lo,Hi),P.Y);};
    for(const auto& J:Tree.Joins){
        if(!At.IsValidIndex(J.A)||!At.IsValidIndex(J.B))continue;
        if((At[J.A].X<Lo&&At[J.B].X<Lo)||(At[J.A].X>Hi&&At[J.B].X>Hi))continue;
        const FVector2D A=Cut(At[J.A]),B=Cut(At[J.B]);
        if(J.Partner){Brush.Stroke(A,B,Rim,W+2.f);Brush.Stroke(A,B,Pair,W);continue;}
        const float Mid=float(A.Y+.55*(B.Y-A.Y));
        const FVector2D P1(A.X,Mid),P2(B.X,Mid);
        Brush.Stroke(A+FVector2D(0,Radius),P1,Line,W);Brush.Stroke(P1,P2,Line,W);Brush.Stroke(P2,B-FVector2D(0,Radius),Line,W); // from rim to rim, clear of hollow nodes
    }
    int Painted=0;
    for(int K=0;K<Tree.Nodes.Num()&&K<At.Num();K++){
        const auto& N=Tree.Nodes[K];
        const FVector2D C=At[K];
        if(!In(C))continue;
        if(N.Slot>=0){
            Brush.Fill(C,FVector2D(Radius+1.4f),Rim,14);
            Brush.Fill(C,FVector2D(Radius),FLinearColor::FromSRGBColor(FolkDiscColour(Near,N.Slot)),14);
            if(N.Outside)Hoop(Brush,C,Radius+2.4f,1.6f,FLinearColor::FromSRGBColor(L.Outside));
        }else{
            Hoop(Brush,C,Radius-.4f,3.2f,Rim);
            Hoop(Brush,C,Radius-.4f,1.4f,Line);
        }
        if(N.Id==Tree.Founder&&!N.Outside){
            const float F=FMath::Max(3.f,Radius*.8f);
            const FVector2D D=C+FVector2D(0,-Radius-F-1.f);
            const FLinearColor Gilt=FLinearColor::FromSRGBColor(L.Founder);
            Brush.Tri(D+FVector2D(0,-F),D+FVector2D(F,0),D+FVector2D(0,F),Gilt,Gilt,Gilt);Brush.Tri(D+FVector2D(0,-F),D+FVector2D(0,F),D+FVector2D(-F,0),Gilt,Gilt,Gilt);
        }
        if(N.Slot>=0&&N.Slot==Tree.Slot&&!N.Outside){Hoop(Brush,C,Radius+3.5f,4.f,Rim);Hoop(Brush,C,Radius+3.5f,2.f,Illumination::Aqua);}
        if(K==Hover){Hoop(Brush,C,Radius+5.5f,3.f,Rim);Hoop(Brush,C,Radius+5.5f,1.4f,Illumination::Ivory);}
        ++Painted;
    }
    return Painted;
}
int PaintFolkNear(Illumination::FBrush& Brush,float U,FVector2D Size,const FFolkNear& Near,const FFolkFamily* Family,int Hover,
    EFolkLines Show,const FFolkWeb* Regards,FFolkNearPainted* Out,const FFolkTree* Tree)
{
    const auto& L=FolkNearLaw;
    const auto& Discs=Near.Discs;
    const int Sides=FMath::Max(6,L.DiscSides);
    const FLinearColor Rim=FLinearColor::FromSRGBColor(L.Rim);
    FFolkNearPainted Count;
    TArray<int32> At;At.Init(INDEX_NONE,Near.Marks.Num());
    for(int I=0;I<Discs.Num();I++)if(At.IsValidIndex(Discs[I].Slot))At[Discs[I].Slot]=I;
    // A disc in design units, grown by Grow design units along both half-axes.
    auto Axes=[&](const FFolkNearDisc& D,float Grow,FVector2D& C,FVector2D& A,FVector2D& B){
        C=D.C/U;A=D.A/U;B=D.B/U;
        A*=1.f+Grow/FMath::Max(.01f,float(A.Size()));B*=1.f+Grow/FMath::Max(.01f,float(B.Size()));
    };
    auto Seen=[&](const FFolkNearDisc& D){
        const FVector2D C=D.C/U;
        const double Rx=(FMath::Abs(D.A.X)+FMath::Abs(D.B.X))/U+8,Ry=(FMath::Abs(D.A.Y)+FMath::Abs(D.B.Y))/U+8;
        return C.X+Rx>=0&&C.X-Rx<=Size.X&&C.Y+Ry>=0&&C.Y-Ry<=Size.Y;
    };
    auto Fill=[&](const FFolkNearDisc& D,float Grow,FLinearColor Tint){
        FVector2D C,A,B;Axes(D,Grow,C,A,B);
        FVector2D Last=C+A;
        const int Count=FMath::Clamp(FMath::CeilToInt(float(D.WidthPx())*L.DiscSidesPerPx),8,Sides); // small discs need fewer sides
        for(int K=1;K<=Count;K++){
            const double T=2.*UE_DOUBLE_PI*K/Count;
            const FVector2D Now=C+A*FMath::Cos(T)+B*FMath::Sin(T);
            Brush.Tri(C,Last,Now,Tint,Tint,Tint);Last=Now;
        }
    };
    auto Outline=[&](const FFolkNearDisc& D,float Scale,float Grow,FLinearColor Tint,float Width){
        FVector2D C,A,B;Axes(D,0,C,A,B);
        A*=Scale;B*=Scale;
        A*=1.f+Grow/FMath::Max(.01f,float(A.Size()));B*=1.f+Grow/FMath::Max(.01f,float(B.Size()));
        FVector2D Last=C+A;
        for(int K=1;K<=Sides;K++){
            const double T=2.*UE_DOUBLE_PI*K/Sides;
            const FVector2D Now=C+A*FMath::Cos(T)+B*FMath::Sin(T);
            Brush.Stroke(Last,Now,Tint,Width);Last=Now;
        }
    };
    // Flat discs in the legend's colours, far ones first so near ones lie on top, each inside a dark rim. In the standing
    // and regard modes the colour is the value's step; leaders get a pip above, close and resent regard a dot and a bar.
    const bool Shaded=FFolkNear::Valued(Near.Tint)&&Near.ShadedTint==Near.Tint&&Near.Value.Num()==Near.Marks.Num()&&Near.Holds.Num()==Near.Marks.Num();
    const bool Regard=Shaded&&Near.Diverging(),Moody=Shaded&&Near.Tint==EFolkTint::Mood;
    // A disc whose centre is under a panel is left out; one reaching under a panel is drawn faint, so nothing reads as
    // covered by the panel's text.
    auto Covered=[&](const FFolkNearDisc& D,bool& Faint){
        const double R=D.WidthPx()*.5;Faint=false;
        for(const auto& B:Near.Covers){
            if(B.IsInsideOrOn(D.C))return true;
            if(D.C.X+R>B.Min.X&&D.C.X-R<B.Max.X&&D.C.Y+R>B.Min.Y&&D.C.Y-R<B.Max.Y)Faint=true;
        }
        return false;
    };
    // Circles: the close ties inside each circle as soft lines in its colour, and a soft ring round each member, under the discs.
    const FFolkCircles* Cs=Near.Tint==EFolkTint::Circle&&Near.Circles.Village==Near.Village&&Near.Circles.Of.Num()==Near.Marks.Num()?&Near.Circles:nullptr;
    // A circle shown from the panel: its ties alone, stronger, and everyone outside it faint.
    const int Focus=Cs&&Near.CircleFocus?Cs->Find(Near.CircleFocus):-1;
    if(Cs){
        for(const auto& E:Cs->Edges){
            const int C=Cs->Of[E.A];
            if(C<0||C!=Cs->Of[E.B]||(Focus>=0&&C!=Focus)||!At.IsValidIndex(E.A)||!At.IsValidIndex(E.B)||At[E.A]<0||At[E.B]<0)continue;
            FLinearColor Hue=FLinearColor::FromSRGBColor(FolkCircleColour(Cs->List[C].Hue));Hue.A=Focus>=0?L.FocusEdgeAlpha:L.CircleEdgeAlpha;
            if(Focus>=0)Brush.Stroke(Discs[At[E.A]].C/U,Discs[At[E.B]].C/U,Rim,L.FocusEdgeU+2*L.LinkRimU);
            Brush.Stroke(Discs[At[E.A]].C/U,Discs[At[E.B]].C/U,Hue,Focus>=0?L.FocusEdgeU:L.CircleEdgeU);++Count.CircleEdges;
        }
        for(const auto& D:Discs){
            const int C=Cs->Of[D.Slot];bool Faint;
            if(C<0||(Focus>=0&&C!=Focus)||!Seen(D)||Covered(D,Faint)||Faint)continue;
            FLinearColor Hue=FLinearColor::FromSRGBColor(FolkCircleColour(Cs->List[C].Hue));Hue.A=.45f;
            Fill(D,L.CircleHaloU+L.RimU,Hue);
        }
    }
    for(const auto& D:Discs){
        if(!Seen(D))continue;
        bool Faint=false;
        if(Covered(D,Faint)){++Count.Hidden;continue;}
        if(Focus>=0&&Cs->Of[D.Slot]!=Focus)Faint=true;
        if(Faint){
            FLinearColor Tint=FLinearColor::FromSRGBColor(FolkDiscColour(Near,D.Slot));Tint.A=L.CoveredAlpha;
            Fill(D,0,Tint);++Count.Faded;continue;
        }
        Fill(D,L.RimU,Rim);
        Fill(D,0,FLinearColor::FromSRGBColor(FolkDiscColour(Near,D.Slot)));
        if(Regard&&Near.ShadedFor&&Near.Holds[D.Slot]){
            const int16 X=Near.Value[D.Slot];
            const FVector2D C=D.C/U;
            const float R=FMath::Max(1.6f,float(D.WidthPx()/U)*.16f);
            if(X>=Near.CloseAt){Brush.Fill(C,FVector2D(R),Rim,10);++Count.Extremes;}
            else if(X<=Near.ResentAt){Brush.Stroke(C-FVector2D(R*2.2f,0),C+FVector2D(R*2.2f,0),Rim,R*1.4f);++Count.Extremes;}
        }
        if(Moody&&Near.Band(Near.Value[D.Slot])==0){ // the very low: a light bar in a dark rim across the dark disc, so the end does not rest on hue alone
            const FVector2D C=D.C/U;
            const float R=FMath::Max(1.6f,float(D.WidthPx()/U)*.16f);
            Brush.Stroke(C-FVector2D(R*2.4f,0),C+FVector2D(R*2.4f,0),Rim,R*1.4f+2.f);
            Brush.Stroke(C-FVector2D(R*2.2f,0),C+FVector2D(R*2.2f,0),Illumination::Ivory,R*1.4f);++Count.Extremes;
        }
    }
    const int Selected=Family?Family->Slot:Regards?Regards->Slot:Tree?Tree->Slot:INDEX_NONE;
    if(Shaded&&Near.Tint==EFolkTint::Standing){
        const FLinearColor Pip=FLinearColor::FromSRGBColor(L.HouseRing);
        for(const int16 S:Near.Leading){
            if(!At.IsValidIndex(S)||At[S]<0||!Seen(Discs[At[S]]))continue;
            const auto& D=Discs[At[S]];
            // The selected person's pip stands above their selection ring, where it stays readable.
            const float Reach=S==Selected?L.SelectRingU(float(D.WidthPx()/U))+L.PipU*.8f+4.f:float(FMath::Abs(D.A.Y)+FMath::Abs(D.B.Y))/U+L.PipU*.6f+3.f;
            const FVector2D Top=D.C/U-FVector2D(0,Reach);
            const float P=L.PipU;
            Brush.Tri(Top+FVector2D(0,-P-1.8f),Top+FVector2D(-P-1.8f,P*.8f+1.f),Top+FVector2D(P+1.8f,P*.8f+1.f),Rim,Rim,Rim);
            Brush.Tri(Top+FVector2D(0,-P),Top+FVector2D(-P,P*.8f),Top+FVector2D(P,P*.8f),Pip,Pip,Pip);
            ++Count.Pips;
            if(S==Selected){Count.SelectedLeads=true;Count.SelectedPip=Top;}
        }
    }
    if(At.IsValidIndex(Selected)&&At[Selected]>=0){
        const bool Kin=Family&&(Show==EFolkLines::Family||Show==EFolkLines::Both),Ties=Regards&&(Show==EFolkLines::Regard||Show==EFolkLines::Both);
        const bool Recall=Show==EFolkLines::Memory&&Near.Recall.Map==Near.Map&&Near.Recall.Village==Near.Village&&Near.Recall.Slot==Selected;
        const bool Kinship=Show==EFolkLines::Kindred&&Near.Kindred.Map==Near.Map&&Near.Kindred.Village==Near.Village&&Near.Kindred.Slot==Selected;
        // A ring round every living member of the house (always while the house is shown).
        if(Kin||(Tree&&Tree->Slot==Selected)){
            const FLinearColor Ring=FLinearColor::FromSRGBColor(L.HouseRing);
            auto Ringed=[&](int32 S){
                if(!At.IsValidIndex(S)||At[S]<0||!Seen(Discs[At[S]]))return;
                Outline(Discs[At[S]],L.HouseRingGrow,0,Rim,L.HouseRingU+2*L.LinkRimU);
                Outline(Discs[At[S]],L.HouseRingGrow,0,Ring,L.HouseRingU);
                ++Count.Rings;
            };
            if(Family)for(const int32 S:Family->Members)Ringed(S);
            else for(const auto& N:Tree->Nodes)if(N.Slot>=0&&!N.Outside)Ringed(N.Slot); // members beyond the drawn cap are ringed with Family
        }
        // The house as a tree where people stand: a line from each living parent to each living child, and the founder's mark.
        if(Tree&&Tree->Slot==Selected){
            const FLinearColor Hue=FLinearColor::FromSRGBColor(L.Descent);
            for(int Pass=0;Pass<2;Pass++)for(const auto& P:Tree->Descent){
                if(!At.IsValidIndex(P.Key)||!At.IsValidIndex(P.Value)||At[P.Key]<0||At[P.Value]<0)continue;
                const FVector2D A=Discs[At[P.Key]].C/U,B=Discs[At[P.Value]].C/U;
                if(Pass==0)Brush.Stroke(A,B,Rim,L.DescentU+2*L.LinkRimU);else{Brush.Stroke(A,B,Hue,L.DescentU);++Count.Descent;}
            }
            const int16 Fo=Tree->FounderSlot;
            if(At.IsValidIndex(Fo)&&At[Fo]>=0&&Seen(Discs[At[Fo]])){
                const auto& D=Discs[At[Fo]];
                const float Wd=float(D.WidthPx()/U),F=L.FounderU;
                const FVector2D C=D.C/U+FVector2D(.5f*Wd+F+2.f,-.5f*Wd);
                const FLinearColor Gilt=FLinearColor::FromSRGBColor(L.Founder);
                for(int Pass=0;Pass<2;Pass++){
                    const float R=Pass?F:F+1.8f;const FLinearColor T=Pass?Gilt:Rim;
                    Brush.Tri(C+FVector2D(0,-R),C+FVector2D(R,0),C+FVector2D(0,R),T,T,T);Brush.Tri(C+FVector2D(0,-R),C+FVector2D(0,R),C+FVector2D(-R,0),T,T,T);
                }
                ++Count.Founder;
            }
        }
        // A line to each linked person: family lines in their kind's colour; regard lines orange (warm) or blue (cold),
        // wider and more opaque the stronger, solid when the selected person holds the tie and dashed when the other does.
        // Outlines first so crossing lines stay readable; lines to the same person run side by side.
        struct FSeg{int32 To;FLinearColor Tint;float Width;bool Dashed,Family,Memory=false;float Core=0;int Web=-1;bool Kin=false;}; // Core: the esteem part's width; Web: its regard line's index
        TArray<FSeg,TInlineAllocator<96>> Segs;
        if(Kin)for(const auto& Line:Family->Lines)Segs.Add({Line.To,FLinearColor::FromSRGBColor(L.Link[int(Line.Kind)]),L.LinkU,false,true});
        if(Ties){
            const double Max=FMath::Max(1,Near.Map?Near.Map->Catalogue().Ties.Max:1000);
            for(int WebLine=0;WebLine<Regards->Lines.Num();WebLine++){
                const auto& Line=Regards->Lines[WebLine];
                const float T=float(FMath::Min(1.,FMath::Abs(Line.Regard)/Max));
                FLinearColor Tint=FLinearColor::FromSRGBColor(Line.Regard<0?L.Cold:L.Warm);
                Tint.A=FMath::Lerp(L.WebAlphaMin,1.f,T);
                const float Width=FMath::Lerp(L.WebMinU,L.WebU,T);
                // The esteem part of a warm regard: a pale core as wide as its share of the regard (at least EsteemMinU).
                const float Core=Line.Regard>0&&Line.Esteem>0?FMath::Clamp(Width*float(Line.Esteem)/Line.Regard,L.EsteemMinU,Width):0.f;
                Segs.Add({Line.To,Tint,Width,Line.Theirs,false,false,Core,WebLine});
            }
        }
        if(Recall)for(const int I:Near.Recall.Lines){
            // Fond solid, painful dashed; wider the stronger the feeling still is.
            const auto& It=Near.Recall.Felt[I];
            const float T=float(FMath::Min(1.,FMath::Abs(It.Felt)/double(FFolkMemory::MaxFeeling)));
            Segs.Add({It.Slot,FLinearColor::FromSRGBColor(It.Felt>0?L.Fond:L.Painful),FMath::Lerp(L.RecallMinU,L.RecallU,T),It.Felt<0,false,true});
        }
        // Kindred: the nearest souls solid, the furthest dashed.
        if(Kinship)for(const auto& K:Near.Kindred.Lines)Segs.Add({K.To,FLinearColor::FromSRGBColor(K.Far?L.KinFar:L.KinNear),L.KinU,K.Far,false,false,0.f,-1,true});
        const FVector2D From=Discs[At[Selected]].C/U;
        auto Ends=[&](int I,FVector2D& A,FVector2D& B){
            const int32 To=Segs[I].To;
            if(!At.IsValidIndex(To)||At[To]<0)return false;
            int Before=0,All=0;
            for(int J=0;J<Segs.Num();J++)if(Segs[J].To==To){All++;Before+=J<I;}
            B=Discs[At[To]].C/U;
            const FVector2D Side=FVector2D(-(B-From).Y,(B-From).X).GetSafeNormal()*(L.LinkSpreadU*(Before-.5f*(All-1)));
            A=From+Side;B+=Side;
            return true;
        };
        auto Draw=[&](FVector2D A,FVector2D B,FLinearColor Tint,float Width,bool Dashed){
            if(!Dashed){Brush.Stroke(A,B,Tint,Width);return;}
            const double Len=(B-A).Size();
            const FVector2D D=(B-A)/FMath::Max(Len,1e-6);
            for(double S=0;S<Len;S+=L.DashU+L.GapU)Brush.Stroke(A+D*S,A+D*FMath::Min(Len,S+L.DashU),Tint,Width);
        };
        for(int Pass=0;Pass<2;Pass++)for(int I=0;I<Segs.Num();I++){
            FVector2D A,B;
            if(!Ends(I,A,B))continue;
            const auto& G=Segs[I];
            if(Pass==0){
                const FLinearColor Dark=Rim.CopyWithNewOpacity(G.Tint.A);
                Draw(A,B,Dark,G.Width+2*L.LinkRimU,G.Dashed);Brush.Fill(B,FVector2D(G.Width*1.3f+L.LinkRimU),Dark,10);
            }else{
                Draw(A,B,G.Tint,G.Width,G.Dashed);Brush.Fill(B,FVector2D(G.Width*1.3f),G.Tint,10);
                if(G.Core>0){Draw(A,B,FLinearColor::FromSRGBColor(L.Esteem),G.Core,G.Dashed);Count.Cores.Add({G.Web,G.Core});}
                ++Count.Lines;++(G.Kin?Count.Kindred:G.Memory?Count.Memory:G.Family?Count.Family:Count.Regard);
            }
        }
    }
    if(At.IsValidIndex(Hover)&&At[Hover]>=0){
        Outline(Discs[At[Hover]],1,3.f,Rim,3.2f);
        Outline(Discs[At[Hover]],1,3.f,Illumination::Aqua,1.6f);
    }
    if(Out)*Out=Count;
    return Count.Family;
}
int PaintHappenings(Illumination::FBrush& Brush,float U,const FFolkNear& Near,const FFolkNearEye& Eye,TArray<FFolkNearLabel>* Labels)
{
    const auto& L=FolkNearLaw;
    const FLinearColor Rim=FLinearColor::FromSRGBColor(L.Rim);
    int Painted=0;
    for(const auto& H:Near.Happenings){
        const double Age=Near.Clock-H.Born;
        const float Fade=float(FMath::Clamp((L.HappeningSeconds-Age)/FMath::Max(.01,L.HappeningFadeSeconds),0.,1.));
        const int N=FMath::Max(1,H.Count);
        FVector2D P[2];
        int Got=0;
        for(int I=0;I<N;I++){
            FVector2D G=H.At[I];
            if(Near.Marks.IsValidIndex(H.Slots[I])&&Near.Marks[H.Slots[I]].Id==H.Ids[I])G=Near.Marks[H.Slots[I]].At; // they walk on
            double Depth;
            if(Eye.Project(Near.Ground.Point(G,0),P[Got],Depth)){P[Got]/=U;++Got;}
        }
        if(Got<N)continue;
        const FLinearColor Mark=FLinearColor::FromSRGBColor(L.HappeningInk).CopyWithNewOpacity(Fade),Dark=Rim.CopyWithNewOpacity(Fade*.9f);
        const float R=14.f+8.f*float(FMath::Min(1.,Age/.35));
        if(N==2){Brush.Stroke(P[0],P[1],Dark,5.f);Brush.Stroke(P[0],P[1],Mark,2.f);}
        for(int I=0;I<N;I++){Brush.Ring(P[I],R,0,360,Dark,5.f);Brush.Ring(P[I],R,0,360,Mark,2.f);}
        if(Labels)Labels->Add({P[0]+FVector2D(R+8.f,0),&H.Text,Fade}); // beside the doer (the first person named); words start here
        ++Painted;
    }
    return Painted;
}
}

void AGenesis::TickFolkNear(float Dt)
{
    using namespace Biosphere;
    if(!Folk||!Folk->Villages.IsValidIndex(FolkVisit)){if(FolkNear)FolkNear->Reset();FolkFollow=false;return;}
    if(!FolkNear)FolkNear=MakeShared<FFolkNear>();
    const auto& V=Folk->Villages[FolkVisit];
    const bool Night=Poses.IsValidIndex(ActiveWorld)&&(Poses[ActiveWorld].LocalSun|V.Direction)<FolkNearLaw.NightSunSin;
    // Colour by regard toward the selected person is offered only while someone is selected.
    const bool Someone=V.Folk.IsValidIndex(FolkPerson)&&V.Folk[FolkPerson].Alive();
    if(FolkTint==uint8(EFolkTint::Regard)&&!Someone)FolkTint=uint8(EFolkTint::Standing);
    // Colour by regard toward the shown house is offered only while a house is shown.
    if(FolkTint==uint8(EFolkTint::HouseRegard)&&!(Someone&&FolkHouseShown))FolkTint=uint8(EFolkTint::House);
    const double T0=FPlatformTime::Seconds();
    auto& Near=*FolkNear;
    Near.Tick(*Folk,FolkVisit,Night,EFolkTint(FMath::Min<int>(FolkTint,int(EFolkTint::Count)-1)),Dt);
    Near.StatPick=FMath::Clamp<int>(FolkStat,0,FMath::Max(0,Folk->Catalogue().Sheet.Stats.Num()-1));
    Near.SoulPick=FMath::Clamp<int>(FolkSoulAxis,0,SoulAxes-1);
    Near.Shade(*Folk,Near.Tint,FolkPerson);
    // The latest day's events through the queue, each a mark at the people it names if they all stand on screen, clear of the panels,
    // as the last frame drew them.
    Near.Listen(*Folk,FolkVisit,[&](FVector2D At){
        FVector2D Px;double Depth;
        if(!Near.Eyed||!Near.Eye.Project(Near.Ground.Point(At,0),Px,Depth)||Px.X<0||Px.Y<0||Px.X>Near.Eye.W||Px.Y>Near.Eye.H)return false;
        for(const auto& B:FolkCovers)if(B.IsInsideOrOn(Px))return false;
        return true;
    });
    // Today in the village and the selected person's days: read when the day list changes (cheap otherwise).
    FFolkNear::Headlines(*Folk,FolkVisit,FolkRate,Near.Headline);
    FFolkNear::Logs(*Folk,FolkVisit,Someone?FolkPerson:-1,Near.Log);
    // Circles: read again when the village's day, tie list, god acts or living change (never per frame); the plan's
    // households must stand first.
    {
        auto& Cs=Near.Circles;
        if(Near.Household.Num()==V.Folk.Num()&&(Cs.Village!=FolkVisit||Cs.Day!=Folk->Day||Cs.Ties!=V.Ties.Num()||Cs.Applied!=Folk->Applied||Cs.Living!=V.Living))
            FFolkNear::Circle(*Folk,FolkVisit,Near.Household,Cs);
        for(auto& C:Cs.List){
            // Centres on the ground for fitting the view to a circle.
            FVector2D S=FVector2D::ZeroVector;int K=0;
            for(const int16 Q:C.Members)if(Near.Marks.IsValidIndex(Q)&&Near.Marks[Q].Id){S+=Near.Marks[Q].At;++K;}
            if(K)C.Centre=S/K;
        }
    }
    // The village's souls: read again when the day, the living, a god act or the circles change (never per frame); the
    // mean soul sampled once a day while watching (the view's only).
    {
        auto& So=Near.Soul;
        const auto& Cs=Near.Circles;
        const int Builds=Cs.Map==Folk.Get()&&Cs.Village==FolkVisit?Cs.Builds:-1;
        if(So.Map!=Folk.Get()||So.Village!=FolkVisit||So.Day!=Folk->Day||So.Living!=V.Living||So.Applied!=Folk->Applied||So.CircleBuilds!=Builds)
            FFolkNear::Souls(*Folk,FolkVisit,&Cs,So);
        FFolkNear::TraceSouls(*Folk,FolkVisit,Near.Trace);
    }
    FolkNearMs=(FPlatformTime::Seconds()-T0)*1000.;
    if(!FolkClose){FolkFollow=false;return;}
    // The fit and the follow read the ground under the layout.
    if(FolkRefit||FolkFollow)RenderFolkNear();
    if(FolkRefit&&FolkNear->Living&&FolkNear->Ground.Radius>1){
        // The visit's first planned step: fit the view to where people are, now that they stand somewhere.
        const auto Fit=FitFolkNear();
        if(Fit.HeightM>0){
            FolkFitHeight=Fit.HeightM;FolkNearHeight=Fit.NearM;
            if(!FolkFollow){Requested=Fit.HeightM;FolkAim=FVector2D(Fit.EastM,Fit.NorthM);}
        }
        FolkRefit=false;
    }
    if(FolkFollow){
        const auto& M=FolkNear->Marks;
        if(!M.IsValidIndex(FolkPerson)||!M[FolkPerson].Id||!V.Folk[FolkPerson].Alive()||M[FolkPerson].Id!=V.Folk[FolkPerson].Life.Id){FolkFollow=false;return;}
        // Close the gap to the aim that puts them at the open area's centre; with no time passing, stand there.
        const FVector2D Want=FolkFollowAim();
        FolkAim+=(Want-FolkAim)*(Dt>0?1.-FMath::Exp(-Dt*FolkNearLaw.FollowRate):1.);
    }
}
void AGenesis::RenderFolkNear()
{
    // The circles are drawn with the HUD, in the legend's own colours; here only the ground under the layout
    // is sampled, once per visit, from the planet's own height field, so they stand on the terrain.
    using namespace Biosphere;
    if(!FolkNear||!Folk||FolkVisit<0||InSystem||ActiveWorld<0||FolkNear->Map!=Folk.Get()||FolkNear->Village!=FolkVisit||!Folk->Villages.IsValidIndex(FolkVisit))return;
    auto& Near=*FolkNear;
    auto& Ground=Near.Ground;
    if(Ground.Key==Near.Layout.Key&&Ground.Radius==Radius()&&!Ground.Heights.IsEmpty())return;
    const auto& V=Folk->Villages[FolkVisit];
    const double T0=FPlatformTime::Seconds();
    Ground.Key=Near.Layout.Key;Ground.Radius=Radius();
    Ground.Up=V.Direction.GetSafeNormal();
    Ground.North=(FVector::UpVector-Ground.Up*Ground.Up.Z).GetSafeNormal();
    if(Ground.North.IsNearlyZero())Ground.North=FVector::ForwardVector;
    Ground.East=(Ground.Up^Ground.North).GetSafeNormal();
    Ground.Grid=FMath::Max(2,FolkNearLaw.GroundGrid);Ground.Extent=Near.Layout.ExtentM;Ground.Cell=2.*Ground.Extent/(Ground.Grid-1);
    Ground.Heights.SetNumUninitialized(Ground.Grid*Ground.Grid);
    for(int J=0;J<Ground.Grid;J++)for(int I=0;I<Ground.Grid;I++){
        const FVector2D At(-Ground.Extent+I*Ground.Cell,-Ground.Extent+J*Ground.Cell);
        const FVector D=(Ground.Up+(Ground.East*At.X+Ground.North*At.Y)/Ground.Radius).GetSafeNormal();
        Ground.Heights[I+J*Ground.Grid]=float(FMath::Max(0.,Sample(D).SurfaceHeight()));
    }
    Ground.Origin=Ground.Point(FVector2D::ZeroVector,0.);
    UE_LOG(LogTemp,Display,TEXT("Folk circles ground village=%d samples=%d extent_m=%.0f ms=%.2f"),FolkVisit,Ground.Heights.Num(),Ground.Extent,(FPlatformTime::Seconds()-T0)*1000.);
}
Biosphere::FFolkNearEye AGenesis::FolkEye(double HeightM,FVector2D Aim) const
{
    // The camera PlaceVillageCamera and Refresh build once settled at this height and aim (no heading, the close tilt).
    using namespace Biosphere;
    FFolkNearEye E;
    if(!Folk||!Folk->Villages.IsValidIndex(FolkVisit)||!Camera)return E;
    const FVector Village=Folk->Villages[FolkVisit].Direction;
    const double R=Radius(),Look=FMath::DegreesToRadians(FolkNearLaw.CloseLookDeg);
    FVector Nv=(FVector::UpVector-Village*Village.Z).GetSafeNormal();
    if(Nv.IsNearlyZero())Nv=FVector::ForwardVector;
    const FVector Over=(Village+((Village^Nv).GetSafeNormal()*Aim.X+Nv*(Aim.Y-HeightM*FMath::Tan(Look)))/R).GetSafeNormal();
    E.Eye=Over*(R+Sample(Over).SurfaceHeight()+HeightM);
    FVector N=(FVector::UpVector-Over*Over.Z).GetSafeNormal();
    if(N.IsNearlyZero())N=FVector::ForwardVector;
    const FMatrix Frame=FRotationMatrix::MakeFromXY(-Over*FMath::Cos(Look)+N*FMath::Sin(Look),(Over^N).GetSafeNormal());
    E.Forward=Frame.GetUnitAxis(EAxis::X);E.Right=Frame.GetUnitAxis(EAxis::Y);E.Up=Frame.GetUnitAxis(EAxis::Z);
    E.W=FolkScreen.X>0?FolkScreen.X:1280;E.H=FolkScreen.Y>0?FolkScreen.Y:720;
    E.Focal=.5*E.W/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
    return E;
}
FVector2D AGenesis::FolkOpenCentre() const
{
    // The middle of the open part of the screen: below the top band, above the dock.
    using namespace Biosphere;
    const auto& L=FolkNearLaw;
    const double W=FolkScreen.X>0?FolkScreen.X:1280,H=FolkScreen.Y>0?FolkScreen.Y:720,D=Illumination::Theme.DesignHeight;
    const double DesignW=D*W/H,Left=FolkStoriesRightU>0?FolkStoriesRightU+L.FitGapU:Illumination::Theme.Margin,Right=FolkCardLeftU>0?FolkCardLeftU-L.FitGapU:DesignW-Illumination::Theme.Margin;
    return FVector2D(W*.5*(Left+Right)/DesignW,H*.5*(FolkOpenTop()+FolkOpenBottom())/D);
}
float AGenesis::FolkOpenTop() const
{
    // The open area's upper edge in design units: below the top band, or below the legend as last drawn where it is taller.
    using namespace Biosphere;
    const auto& L=FolkNearLaw;
    return FMath::Max(Illumination::Theme.Margin+L.BandU,FolkLegendBottomU)+L.FitGapU;
}
float AGenesis::FolkOpenBottom() const
{
    // The open area's lower edge in design units: above the dock, and above the house's tree panel while it shows.
    using namespace Biosphere;
    const auto& L=FolkNearLaw;
    return float(Illumination::Theme.DesignHeight)-L.DockU-(FolkHouseShown?L.TreeU+8.f:0.f)-L.FitGapU;
}
FVector2D AGenesis::FolkFollowAim() const
{
    // The aim that puts the selected person's ground point at the open area's centre, by Newton steps on the camera.
    using namespace Biosphere;
    if(!FolkNear||FolkNear->Ground.Radius<=1||!FolkNear->Marks.IsValidIndex(FolkPerson)||!FolkNear->Marks[FolkPerson].Id)return FolkAim;
    const auto& G=FolkNear->Ground;
    const FVector2D At=FolkNear->Marks[FolkPerson].At,Target=FolkOpenCentre();
    FVector2D Aim=FolkAim;
    for(int I=0;I<5;I++){
        const auto E=FolkEye(Altitude,Aim);
        FVector2D S,Se,Sn,Step;double D;
        if(!E.Project(G.Point(At,0),S,D)||!E.Project(G.Point(At+FVector2D(1,0),0),Se,D)||!E.Project(G.Point(At+FVector2D(0,1),0),Sn,D)){Aim=At;continue;}
        if(!Solve(Se-S,Sn-S,S-Target,Step))break;
        Aim+=Step;
        if(FVector2D::DistSquared(S,Target)<.01)break;
    }
    return Aim;
}
void AGenesis::FolkShift(FVector2D Px)
{
    // Slide the close view so the ground under it moves by -Px on screen.
    using namespace Biosphere;
    if(!FolkNear||FolkNear->Ground.Radius<=1)return;
    const auto& G=FolkNear->Ground;
    const auto E=FolkEye(Altitude,FolkAim);
    FVector2D S,Se,Sn,Step;double D;
    if(!E.Project(G.Point(FolkAim,0),S,D)||!E.Project(G.Point(FolkAim+FVector2D(1,0),0),Se,D)||!E.Project(G.Point(FolkAim+FVector2D(0,1),0),Sn,D))return;
    if(!Solve(Se-S,Sn-S,Px,Step))return;
    FolkAim+=Step;
    const double Reach=FolkNear->Layout.ExtentM;
    if(FolkAim.Size()>Reach)FolkAim*=Reach/FolkAim.Size();
    FolkSteer=true;
}
Biosphere::FFolkNearFit AGenesis::FitFolkNear() const
{
    // The lowest height whose picture of everyone (the start and goal of every walk, padded by a marker and a margin)
    // fits the open rectangle, aimed so the picture sits in its middle; before anyone stands anywhere, the layout's
    // outer ring. Then the near view: the height at which the farthest adult in the open area is NearAdultPx wide.
    using namespace Biosphere;
    FFolkNearFit Fit;
    if(!Folk||!Folk->Villages.IsValidIndex(FolkVisit)||!Camera)return Fit;
    const double T0=FPlatformTime::Seconds();
    const auto& L=FolkNearLaw;
    const auto& V=Folk->Villages[FolkVisit];
    const double R=Radius();
    const FVector Up=V.Direction.GetSafeNormal();
    FVector Nv=(FVector::UpVector-Up*Up.Z).GetSafeNormal();
    if(Nv.IsNearlyZero())Nv=FVector::ForwardVector;
    const FVector Ev=(Up^Nv).GetSafeNormal();
    const bool Sampled=FolkNear&&FolkNear->Map==Folk.Get()&&FolkNear->Village==FolkVisit&&FolkNear->Ground.Radius>1;
    auto Ground=[&](FVector2D At){return Sampled?FolkNear->Ground.Point(At,0):(Up+(Ev*At.X+Nv*At.Y)/R).GetSafeNormal()*(R+FMath::Max(0.f,V.HeightM));};
    // The outline to fit: the convex hull of every person's start and goal, each grown into eight points round it.
    TArray<FVector2D> Points;
    const bool People=Sampled&&FolkNear->Living>0;
    if(People){
        const double Pad=L.AdultMarkerM+L.FitMarginM;
        for(const auto& K:FolkNear->Marks)if(K.Id)for(const FVector2D P:{K.At,K.Goal})for(int D=0;D<8;D++)Points.Add(P+Polar(Pad,D*UE_DOUBLE_PI/4.));
        Points.Sort([](const FVector2D& A,const FVector2D& B){return A.X!=B.X?A.X<B.X:A.Y<B.Y;});
        TArray<FVector2D> Hull;
        auto Cross=[](FVector2D O,FVector2D A,FVector2D B){return (A.X-O.X)*(B.Y-O.Y)-(A.Y-O.Y)*(B.X-O.X);};
        for(int Pass=0;Pass<2;Pass++){
            const int Floor=Hull.Num();
            for(int I=0;I<Points.Num();I++){
                const FVector2D P=Points[Pass?Points.Num()-1-I:I];
                while(Hull.Num()>=Floor+2&&Cross(Hull[Hull.Num()-2],Hull.Last(),P)<=0)Hull.Pop();
                Hull.Add(P);
            }
            Hull.Pop();
        }
        Points=MoveTemp(Hull);
    }else{
        FFolkNearLayout Plan;Plan.Found(V);
        for(int K=0;K<64;K++)Points.Add(Polar(Plan.ExtentM+L.FitMarginM,2.*UE_DOUBLE_PI*K/64));
    }
    FVector2D Lo(1e9),Hi(-1e9);
    for(const auto& P:Points){Lo=FVector2D::Min(Lo,P);Hi=FVector2D::Max(Hi,P);}
    TArray<FVector> World;
    for(const auto& P:Points)World.Add(Ground(P));
    // The open rectangle in fractions of the screen (design units are 810 high).
    const double Aspect=FolkScreen.X>0&&FolkScreen.Y>0?double(FolkScreen.X)/FolkScreen.Y:16./9.;
    const double DesignH=Illumination::Theme.DesignHeight,DesignW=DesignH*Aspect;
    const double X0=(FolkStoriesRightU>0?FolkStoriesRightU+FolkNearLaw.FitGapU:Illumination::Theme.Margin)/DesignW; // right of the stories panel while it shows
    const double X1=FolkCardLeftU>0?(FolkCardLeftU-FolkNearLaw.FitGapU)/DesignW:1.-Illumination::Theme.Margin/DesignW; // left of the person's card while it shows
    const double Y0=FolkOpenTop()/DesignH,Y1=FolkOpenBottom()/DesignH;
    double AimE=.5*(Lo.X+Hi.X); // east of the centre: moved so the picture centres in the open area (which the card narrows)
    auto Frame=[&](double H,double AimN,FVector2D& Min,FVector2D& Max){
        const auto E=FolkEye(H,FVector2D(AimE,AimN));
        Min=FVector2D(1e9);Max=FVector2D(-1e9);
        for(const auto& P:World){
            FVector2D S;double Depth;
            if(!E.Project(P,S,Depth)||Depth<=1)return false;
            S=FVector2D(S.X/E.W,S.Y/E.H);
            Min=FVector2D::Min(Min,S);Max=FVector2D::Max(Max,S);
        }
        return true;
    };
    // For a height, the aim north of the centre that centres the picture vertically (the picture moves up as the aim moves north).
    auto Centre=[&](double H,FVector2D& Min,FVector2D& Max){
        double A=Lo.Y-(Hi.Y-Lo.Y),B=Hi.Y;
        for(int I=0;I<30;I++){
            const double Mid=.5*(A+B);
            if(!Frame(H,Mid,Min,Max)){B=Mid;continue;}
            if(.5*(Min.Y+Max.Y)<.5*(Y0+Y1))A=Mid;else B=Mid;
        }
        const double Aim=.5*(A+B);
        return Frame(H,Aim,Min,Max)?Aim:TNumericLimits<double>::Max();
    };
    // Centred both ways: north by bisection, east by a few secant steps (the picture moves left as the aim moves east).
    auto Place=[&](double H,FVector2D& Min,FVector2D& Max){
        AimE=.5*(Lo.X+Hi.X);
        double Aim=Centre(H,Min,Max);
        for(int K=0;K<3&&Aim!=TNumericLimits<double>::Max();K++){
            const double Span=Max.X-Min.X;
            if(Span<=1e-6)break;
            AimE+=(.5*(Min.X+Max.X)-.5*(X0+X1))*(Hi.X-Lo.X)/Span;
            Aim=Centre(H,Min,Max);
        }
        return Aim;
    };
    double A=FMath::Loge(L.NearMinHeightM),B=FMath::Loge(20000.);
    for(int I=0;I<30;I++){
        const double Mid=.5*(A+B);
        FVector2D Min,Max;
        const double Aim=Place(FMath::Exp(Mid),Min,Max);
        const bool Fits=Aim!=TNumericLimits<double>::Max()&&Max.X-Min.X<=X1-X0&&Max.Y-Min.Y<=Y1-Y0;
        if(Fits)B=Mid;else A=Mid;
    }
    FVector2D Min,Max;
    Fit.HeightM=FMath::Exp(B);Fit.NorthM=Place(Fit.HeightM,Min,Max);Fit.EastM=AimE;
    if(Fit.NorthM==TNumericLimits<double>::Max())Fit.NorthM=0;
    // The near view, at the same aim: the narrowest adult disc on the ground seen along the open area's top edge (its
    // farthest ground) is NearAdultPx wide.
    auto Narrowest=[&](double H){
        const auto E=FolkEye(H,FVector2D(Fit.EastM,Fit.NorthM));
        double Least=1e9;
        for(int K=0;K<=8;K++){
            // Where the pixel's ray meets the ground: bisected along the ray on the sampled heights.
            const FVector D=E.Ray(FVector2D(FMath::Lerp(X0,X1,K/8.)*E.W,Y0*E.H));
            auto Above=[&](double T,FVector2D& At){
                const FVector P=E.Eye+D*T,U=P.GetSafeNormal();
                At=FVector2D(R*(U|Ev)/(U|Up),R*(U|Nv)/(U|Up));
                return P.Size()-Ground(At).Size();
            };
            FVector2D At;
            double Lo=0,Hi=50;
            while(Above(Hi,At)>0&&Hi<1e6)Hi*=2;
            if(Above(Hi,At)>0)return 0.;
            for(int I=0;I<48;I++){const double Mid=.5*(Lo+Hi);(Above(Mid,At)>0?Lo:Hi)=Mid;}
            Above(Hi,At);
            FVector2D C,Pe,Pn;double Depth;
            if(!E.Project(Ground(At),C,Depth)||!E.Project(Ground(At+FVector2D(L.AdultMarkerM,0)),Pe,Depth)||!E.Project(Ground(At+FVector2D(0,L.AdultMarkerM)),Pn,Depth))return 0.;
            Least=FMath::Min(Least,2.*FMath::Sqrt(FMath::Square(Pe.X-C.X)+FMath::Square(Pn.X-C.X))*720./E.H);
        }
        return Least;
    };
    double Near0=FMath::Loge(L.NearMinHeightM),Near1=FMath::Loge(Fit.HeightM);
    for(int I=0;I<30;I++){const double Mid=.5*(Near0+Near1);if(Narrowest(FMath::Exp(Mid))>=L.NearAdultPx)Near0=Mid;else Near1=Mid;}
    Fit.NearM=FMath::Exp(Near0);
    UE_LOG(LogTemp,Display,TEXT("Folk circles fit village=%d people=%d outline_points=%d height_m=%.0f aim_m=(%.1f, %.1f) near_m=%.0f screen=(%.3f-%.3f, %.3f-%.3f) open=(%.3f-%.3f, %.3f-%.3f) ms=%.1f"),
        FolkVisit,People,Points.Num(),Fit.HeightM,Fit.EastM,Fit.NorthM,Fit.NearM,Min.X,Max.X,Min.Y,Max.Y,X0,X1,Y0,Y1,(FPlatformTime::Seconds()-T0)*1000.);
    return Fit;
}
void AGenesis::ShowFolkCircle(int Circle)
{
    // The fitted view scaled to the circle: the fit places everyone's bounding box in the open area; the circle's box takes
    // the same place at the share of the height its reach needs (between the near and the fitted height).
    using namespace Biosphere;
    if(!FolkNear||!FolkNear->Circles.List.IsValidIndex(Circle))return;
    const auto& Near=*FolkNear;
    const auto& C=Near.Circles.List[Circle];
    const auto Fit=FitFolkNear();
    if(Fit.HeightM<=0)return;
    FBox2D All(ForceInit),Box(ForceInit);
    for(const auto& K:Near.Marks)if(K.Id)All+=K.At;
    for(const int16 S:C.Members)if(Near.Marks.IsValidIndex(S)&&Near.Marks[S].Id)Box+=Near.Marks[S].At;
    if(!All.bIsValid||!Box.bIsValid)return;
    const double Pad=FolkNearLaw.AdultMarkerM*3;
    const FVector2D AllHalf=All.GetExtent()+FVector2D(Pad),Half=Box.GetExtent()+FVector2D(Pad);
    const double Share=FMath::Clamp(FMath::Max(Half.X/AllHalf.X,Half.Y/AllHalf.Y),0.,1.);
    const double Height=FMath::Clamp(Fit.HeightM*Share,FMath::Min(FolkNearHeight>0?FolkNearHeight:Fit.NearM,Fit.HeightM),Fit.HeightM);
    const FVector2D Offset=FVector2D(Fit.EastM,Fit.NorthM)-All.GetCenter(); // where the fit puts the box's centre relative to the aim
    FolkFollow=false;FolkSteer=true;FolkNear->CircleFocus=C.Id;
    FolkAim=Box.GetCenter()+Offset*(Height/Fit.HeightM);
    Requested=Height;
}
void AGenesis::EnterFolkClose(bool Doing)
{
    using namespace Biosphere;
    FolkClose=true;FolkSteer=false;
    if(Doing)FolkTint=uint8(EFolkTint::Doing);
    FolkFitScreen=FolkScreen;
    const auto Fit=FitFolkNear();
    if(Fit.HeightM>0&&!FolkFollow){Requested=FolkFitHeight=Fit.HeightM;FolkNearHeight=Fit.NearM;FolkAim=FVector2D(Fit.EastM,Fit.NorthM);}
    FolkRefit=true; // fit again to where people stand once the view has planned them
}
void AGenesis::DrawFolkNear(Illumination::FSheet& UI,float LegendLeft,float LegendRight)
{
    using namespace Illumination;
    using namespace Biosphere;
    if(!FolkNear||!Folk||!Camera||FolkNear->Map!=Folk.Get()||FolkNear->Village!=FolkVisit||!Folk->Villages.IsValidIndex(FolkVisit))return;
    const double T0=FPlatformTime::Seconds();
    auto& Near=*FolkNear;
    const auto& M=*Folk;
    const auto& V=M.Villages[FolkVisit];
    const auto& L=FolkNearLaw;
    const auto Cam=Camera->GetActorQuat();
    FFolkNearEye Eye;
    Eye.Eye=EyeMetres;Eye.Forward=Cam.GetForwardVector();Eye.Right=Cam.GetRightVector();Eye.Up=Cam.GetUpVector();
    Eye.W=UI.W*UI.U;Eye.H=UI.H*UI.U;
    Eye.Focal=.5*Eye.W/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
    // From the overview a disc is under a pixel; the village label counts the living there instead.
    const bool Close=Altitude<=L.LabelAboveM&&Near.Ground.Heights.Num();
    const bool Chosen=Near.Marks.IsValidIndex(FolkPerson)&&Near.Marks[FolkPerson].Id&&V.Folk[FolkPerson].Alive()&&Near.Marks[FolkPerson].Id==V.Folk[FolkPerson].Life.Id;
    if(Chosen&&(Near.Kin.Map!=&M||Near.Kin.Village!=FolkVisit||Near.Kin.Slot!=FolkPerson||Near.Kin.Day!=M.Day||Near.Kin.Id!=V.Folk[FolkPerson].Life.Id))
        FFolkNear::Family(M,FolkVisit,FolkPerson,Near.Kin);
    // The regard web is read again only when the person, the day, a god act or the tie list changes.
    auto& Bonds=Near.Web;
    if(Chosen&&(Bonds.Map!=&M||Bonds.Village!=FolkVisit||Bonds.Slot!=FolkPerson||Bonds.Day!=M.Day||Bonds.Id!=V.Folk[FolkPerson].Life.Id||
        Bonds.TieCount!=V.Ties.Num()||Bonds.Applied!=M.Applied))
        FFolkNear::Webs(M,FolkVisit,FolkPerson,Bonds);
    // The shown house, read again when the person, the day, a god act, the tie list or standing changes.
    auto& Tree=Near.Tree;
    const bool Housed=Chosen&&FolkHouseShown;
    if(Housed&&(Tree.Map!=&M||Tree.Village!=FolkVisit||Tree.Slot!=FolkPerson||Tree.Day!=M.Day||Tree.Id!=V.Folk[FolkPerson].Life.Id||
        Tree.TieCount!=V.Ties.Num()||Tree.Applied!=M.Applied||Tree.StandingDay!=V.StandingDay))
        FFolkNear::Trees(M,FolkVisit,FolkPerson,Tree);
    if(!Housed){Near.TreeAt.Reset();Near.TreeBox=FBox2D(ForceInit);}
    // The selected person's mind, read again when the person, the day or the memory list changes.
    auto& Recall=Near.Recall;
    if(Chosen&&(Recall.Map!=&M||Recall.Village!=FolkVisit||Recall.Slot!=FolkPerson||Recall.Day!=M.Day||Recall.Id!=V.Folk[FolkPerson].Life.Id||Recall.Stored!=V.Memories.Num()))
        FFolkNear::Recalls(M,FolkVisit,FolkPerson,Recall);
    const EFolkLines Show=EFolkLines(FMath::Min<int>(FolkLines,int(EFolkLines::Count)-1));
    // Kindred souls, searched again only when the person, the day or the living change (not per frame).
    auto& Kinsouls=Near.Kindred;
    if(Chosen&&Show==EFolkLines::Kindred&&(Kinsouls.Map!=&M||Kinsouls.Village!=FolkVisit||Kinsouls.Slot!=FolkPerson||Kinsouls.Day!=M.Day||Kinsouls.Living!=V.Living||Kinsouls.Id!=V.Folk[FolkPerson].Life.Id))
        FFolkNear::Kindreds(M,FolkVisit,FolkPerson,Kinsouls);
    Near.Discs.Reset();FolkHover=INDEX_NONE;
    Near.Eye=Eye;Near.Eyed=Close&&!FolkCirclesOff;
    Near.DrawParts[0]=(FPlatformTime::Seconds()-T0)*1000.;double Mark=FPlatformTime::Seconds();
    if(Close&&!FolkCirclesOff){
        Near.Screen(Eye,Near.Discs);
        if(FolkPointer.X>=0)FolkHover=FFolkNear::Pick(Near.Discs,FolkPointer);
        FBrush Brush(UI.U,Near.Discs.Num()*FMath::Max(6,L.DiscSides)*2+4096);
        PaintFolkNear(Brush,UI.U,FVector2D(UI.W,UI.H),Near,Chosen?&Near.Kin:nullptr,FolkHover,Show,Chosen?&Bonds:nullptr,nullptr,Housed?&Tree:nullptr);
        Brush.Submit(UI.Hud);
    }
    auto DiscOf=[&](int Slot)->const FFolkNearDisc*{return Near.Discs.FindByPredicate([&](const FFolkNearDisc& D){return D.Slot==Slot;});};
    Near.DrawParts[1]=(FPlatformTime::Seconds()-Mark)*1000.;Mark=FPlatformTime::Seconds();
    // The selected person's ring and label; event words keep clear of both.
    TArray<FBox2D> Placed;
    FVector2D TagAt=FVector2D::ZeroVector;FString Tag;float TagR=0;
    if(Close&&Chosen)if(const auto* D=DiscOf(FolkPerson)){
        TagAt=D->C/UI.U;
        TagR=L.SelectRingU(float(D->WidthPx()/UI.U));
        Tag=FolkLabel(M,V,V.Folk[FolkPerson].Life.Id)+(FolkFollow?TEXT("  following"):TEXT(""));
        Placed.Add(FBox2D(TagAt-FVector2D(TagR+2),TagAt+FVector2D(TagR+2)));
        Placed.Add(FBox2D(FVector2D(TagAt.X+TagR+6,TagAt.Y-12),FVector2D(TagAt.X+TagR+22+UI.Measure(Tag,15),TagAt.Y+12)));
    }
    // Things happening: a ring at each person a new event names, a line between two, and its few words; each fades out.
    if(Close&&!FolkCirclesOff&&Near.Happenings.Num()){
        TArray<FFolkNearLabel> Labels;
        FBrush Brush(UI.U,4096);
        PaintHappenings(Brush,UI.U,Near,Eye,&Labels);
        Brush.Submit(UI.Hud);
        // Words start beside the doer; any that would overlap the selected person's label or words already placed move to the
        // nearest free row above or below.
        for(const auto& B:Labels){
            const float Wd=UI.Measure(*B.Text,L.HappeningU)+16,Hd=22;
            const FBox2D Box=FFolkNear::Settle(Placed,FBox2D(FVector2D(B.At.X,B.At.Y-Hd*.5f),FVector2D(B.At.X+Wd,B.At.Y+Hd*.5f)),Hd+2);
            Placed.Add(Box);
            UI.Rect(Box.Min.X,Box.Min.Y,Wd,Hd,Ink.CopyWithNewOpacity(B.Fade*.9f));
            UI.Text(*B.Text,Box.Min.X+8,Box.Min.Y+Hd*.5f,L.HappeningU,FLinearColor::FromSRGBColor(L.HappeningInk).CopyWithNewOpacity(B.Fade));
        }
    }
    if(!Tag.IsEmpty()){
        UI.Arc(TagAt.X,TagAt.Y,TagR,0,360,Ink,5);UI.Arc(TagAt.X,TagAt.Y,TagR,0,360,Aqua,2.2f);
        UI.Rect(TagAt.X+TagR+6,TagAt.Y-12,UI.Measure(Tag,15)+16,24,Ink);
        UI.Text(Tag,TagAt.X+TagR+14,TagAt.Y,15,Aqua);
    }
    // Memory lines' words at the far end: the memory in the simulation's own words with the name left out ("was robbed by").
    if(Close&&Chosen&&Show==EFolkLines::Memory&&Recall.Slot==FolkPerson){
        const auto& R=M.Catalogue();
        for(const int I:Recall.Lines){
            const auto& It=Recall.Felt[I];
            const auto* D=DiscOf(It.Slot);
            if(!D)continue;
            // From the far end's side, in the memory row's other wording ("fed Alwyn Smith, 2 times"); the holder's words if the row has none.
            const FString Holder=FString::Printf(TEXT("%s"),*FolkLabel(M,V,Recall.Id,false)); // words for {holder}
            FString Far=FolkRememberedBy(R,V,It.Memory,*Holder);
            if(Far.IsEmpty()){Far=FolkRemembers(R,V,It.Memory,TEXT("")).TrimEnd();FString Head,Tail;if(Far.Split(TEXT(" , "),&Head,&Tail))Far=Head+TEXT(" (")+Tail+TEXT(")");}
            const FVector2D C=D->C/UI.U;
            const float Wd=UI.Measure(Far,L.RecallWordsU)+12,Hd=18,Below=float(FMath::Abs(D->A.Y)+FMath::Abs(D->B.Y))/UI.U+4;
            const FBox2D Box=FFolkNear::Settle(Placed,FBox2D(FVector2D(C.X-Wd*.5f,C.Y+Below),FVector2D(C.X+Wd*.5f,C.Y+Below+Hd)),Hd+2);
            Placed.Add(Box);
            UI.Rect(Box.Min.X,Box.Min.Y,Wd,Hd,Ink.CopyWithNewOpacity(.85f));
            UI.Text(Far,Box.Min.X+6,Box.Min.Y+Hd*.5f,L.RecallWordsU,FLinearColor::FromSRGBColor(It.Felt>0?L.Fond:L.Painful));
        }
    }
    // Kindred lines' words at the far end: how far their soul lies from the selected person's.
    if(Close&&Chosen&&Show==EFolkLines::Kindred&&Kinsouls.Slot==FolkPerson&&Kinsouls.Id==V.Folk[FolkPerson].Life.Id){
        for(const auto& K:Kinsouls.Lines){
            const auto* D=DiscOf(K.To);
            if(!D)continue;
            const FString Far=FString::Printf(TEXT("%s %d"),K.Far?TEXT("unlike"):TEXT("like"),K.Dist);
            const FVector2D C=D->C/UI.U;
            const float Wd=UI.Measure(Far,L.RecallWordsU)+12,Hd=18,Below=float(FMath::Abs(D->A.Y)+FMath::Abs(D->B.Y))/UI.U+4;
            const FBox2D Box=FFolkNear::Settle(Placed,FBox2D(FVector2D(C.X-Wd*.5f,C.Y+Below),FVector2D(C.X+Wd*.5f,C.Y+Below+Hd)),Hd+2);
            Placed.Add(Box);
            UI.Rect(Box.Min.X,Box.Min.Y,Wd,Hd,Ink.CopyWithNewOpacity(.85f));
            UI.Text(Far,Box.Min.X+6,Box.Min.Y+Hd*.5f,L.RecallWordsU,FLinearColor::FromSRGBColor(K.Far?L.KinFar:L.KinNear));
        }
    }
    // Stories to watch at the left, below the top band: built again when the village's day, memories, ties or a god act change.
    Near.StoryRows.Reset();Near.StoryBox=FBox2D(ForceInit);
    {
        const float Was=FolkStoriesRightU;
        FolkStoriesRightU=0;
        auto& St=Near.Stories;
        const auto& Cs=Near.Circles;
        const bool Circled=Cs.Village==FolkVisit&&Cs.Day>=0;
        const float SX=Theme.Margin,SY=Theme.Margin+L.BandU+8,Pad=12,RowH=L.StoryRowU,Head=26;
        const float Floor=Housed&&Tree.Id?UI.H-L.DockU-8-L.TreeU-8:UI.H-L.DockU-8;
        const int Fit=FMath::Max(1,int((Floor-SY-Pad*2-Head-18)/RowH));
        if(Close&&FolkStories){
            if(St.Map!=&M||St.Village!=FolkVisit||St.Day!=M.Day||St.Memories!=V.Memories.Num()||St.Ties!=V.Ties.Num()||St.Applied!=M.Applied||St.Living!=V.Living)
                FFolkNear::Story(M,FolkVisit,Near.Household,St,Circled?&Cs:nullptr);
            const float SW=L.StoriesU;
            const int Rows=FMath::Min(St.List.Num(),Fit);
            const float SH=Pad*2+Head+FMath::Max(1,Rows)*RowH+(St.List.Num()>Rows?18:0);
            UI.Card(SX,SY,SW,SH,Gold);FolkCovers.Add(FBox2D(FVector2D(SX,SY)*UI.U,FVector2D(SX+SW,SY+SH)*UI.U));
            FolkStoriesRightU=SX+SW;Near.StoryBox=FBox2D(FVector2D(SX,SY),FVector2D(SX+SW,SY+SH));
            FolkStoryFirst=FMath::Clamp(FolkStoryFirst,0,FMath::Max(0,St.List.Num()-Rows));
            UI.Text(TEXT("stories to watch    /    click to follow"),SX+Pad,SY+Pad+9,L.StoryLineU,Slate,0,SW-Pad*2);
            if(St.List.IsEmpty())UI.Text(TEXT("nobody fits a story today"),SX+Pad,SY+Pad+Head+RowH*.4f,L.StoryHeadU,Ivory);
            for(int K=0;K<Rows;K++){
                const auto& S=St.List[FolkStoryFirst+K];
                const float RY=SY+Pad+Head+K*RowH;
                const bool On=S.Slot==FolkPerson;
                if(On)UI.Rect(SX+4,RY,SW-8,RowH-2,Aqua.CopyWithNewOpacity(.18f));
                UI.Text(FString::Printf(TEXT("%s    %s%s"),L.Stories[S.Row].Head,*FolkLabel(M,V,S.Id,false),S.Again?TEXT("  (again)"):TEXT("")),SX+Pad,RY+11,L.StoryHeadU,On?Aqua:Ivory,0,SW-Pad*2);
                UI.Text(S.Line,SX+Pad,RY+29,L.StoryLineU,Slate.CopyWithNewOpacity(1.f)*1.25f,0,SW-Pad*2);
                Near.StoryRows.Add({FBox2D(FVector2D(SX,RY),FVector2D(SX+SW,RY+RowH)),S.Slot});
            }
            if(St.List.Num()>Rows)UI.Text(FString::Printf(TEXT("stories %d to %d of %d    /    wheel scrolls"),FolkStoryFirst+1,FolkStoryFirst+Rows,St.List.Num()),SX+Pad,SY+SH-Pad-6,L.StoryLineU,Slate);
        }
        // Circles (G), in the same place: one row each, largest first; a click fits the view to the circle, its hub's name follows them.
        Near.CircleRows.Reset();
        if(Close&&FolkCirclesShown&&Circled){
            const float SW=L.CirclesU;
            const float CRow=L.CircleRowU;
            const int Rows=FMath::Min(Cs.List.Num(),FMath::Max(1,int((Floor-SY-Pad*2-Head-18-18)/CRow)));
            const float SH=Pad*2+Head+18+FMath::Max(1,Rows)*CRow+18;
            UI.Card(SX,SY,SW,SH,Gold);FolkCovers.Add(FBox2D(FVector2D(SX,SY)*UI.U,FVector2D(SX+SW,SY+SH)*UI.U));
            FolkStoriesRightU=SX+SW;
            UI.Text(FString::Printf(TEXT("circles: groups read from mutual regard (both at least %d)"),int(M.Catalogue().Ties.Close)),SX+Pad,SY+Pad+9,L.StoryLineU,Slate,0,SW-Pad*2);
            UI.Text(FString::Printf(TEXT("%d circles,  %d of %d on their own    /    click: show it,  name: follow"),Cs.List.Num(),Cs.Alone,V.Living),SX+Pad,SY+Pad+27,L.StoryLineU,Slate,0,SW-Pad*2);
            if(Cs.List.IsEmpty())UI.Text(TEXT("no circle today: nobody holds close regard both ways across households"),SX+Pad,SY+Pad+Head+18+CRow*.4f,L.StoryLineU,Ivory,0,SW-Pad*2);
            const int Year=FMath::Max(1,M.DaysPerYear);(void)Year;
            for(int K=0;K<Rows;K++){
                const auto& C=Cs.List[K];
                const float RY=SY+Pad+Head+18+K*CRow;
                const bool On=Cs.Of.IsValidIndex(FolkPerson)&&Cs.Of[FolkPerson]==K;
                if(On)UI.Rect(SX+4,RY,SW-8,CRow-2,Aqua.CopyWithNewOpacity(.18f));
                const FLinearColor Hue=FLinearColor::FromSRGBColor(FolkCircleColour(C.Hue));
                UI.Rect(SX+Pad,RY+5,10,10,Hue);
                const FString Hub=FString::Printf(TEXT("%s"),*FolkLabel(M,V,V.Folk[C.Hub].Life.Id,false)); // words for the panel
                const float HubX=SX+Pad+16+UI.Measure(TEXT("around "),L.StoryHeadU);
                UI.Text(TEXT("around"),SX+Pad+16,RY+11,L.StoryHeadU,Ivory);
                UI.Text(Hub,HubX,RY+11,L.StoryHeadU,Aqua);
                const float HubW=UI.Measure(Hub,L.StoryHeadU);
                UI.Text(FString::Printf(TEXT("%d people,  %d house%s"),C.Members.Num(),C.Houses,C.Houses==1?TEXT(""):TEXT("s")),HubX+HubW+12,RY+11,L.StoryHeadU,Ivory,0,SX+SW-Pad-(HubX+HubW+12));
                // Leanings: the members' mean minus the village's, in soul points, in the pole word it leans to.
                auto Lean=[&](int I){return C.Lean[I]<0?FString():FString::Printf(TEXT("%s %+.0f"),*FolkPoleWord(C.Lean[I],C.LeanBy[I]>=0),C.LeanBy[I]);};
                const FString Hungry=C.Hungry>=0?FString::Printf(TEXT("hungriest %s %d"),*FolkLabel(M,V,V.Folk[C.Hungry].Life.Id,false),C.Unfed):FString(TEXT("none unfed"));
                const auto& Sheet=M.Catalogue().Sheet;
                const FString Calling=C.Calling>=0?FString::Printf(TEXT("%d %ss"),C.CallingCount,*FolkTradeWord(C.Calling)):FString(TEXT("no callings"));
                const FString Stat=Sheet.Stats.IsValidIndex(C.Stat)?FString::Printf(TEXT("%s %.1f (%+.1f)"),*Sheet.Stats[C.Stat].Label,C.StatMean,C.StatBy):FString();
                UI.Text(FString::Printf(TEXT("mood %.0f   leans %s, %s   %s"),C.Mood,*Lean(0),*Lean(1),*Hungry),SX+Pad+16,RY+27,L.StoryLineU,Slate*1.25f,0,SW-Pad*2-16);
                UI.Text(FString::Printf(TEXT("%s   %s"),*Calling,*Stat),SX+Pad+16,RY+42,L.StoryLineU,Slate*1.25f,0,SW-Pad*2-16);
                FFolkNear::FCircleRow Row;Row.Row=FBox2D(FVector2D(SX,RY),FVector2D(SX+SW,RY+CRow));Row.Hub=FBox2D(FVector2D(HubX-2,RY),FVector2D(HubX+HubW+2,RY+20));Row.Circle=K;
                Near.CircleRows.Add(Row);
            }
            if(Cs.List.Num()>Rows)UI.Text(FString::Printf(TEXT("%d more circles"),Cs.List.Num()-Rows),SX+Pad,SY+SH-Pad-6,L.StoryLineU,Slate);
            else UI.Text(Cs.Blob?TEXT("one circle holds most of the village"):TEXT("colour by circle on C"),SX+Pad,SY+SH-Pad-6,L.StoryLineU,Slate);
        }
        // The village's souls (M), in the same place: per axis where it leans, its middle half and mean, and its mean by day
        // since watching started; the circles and houses leaning furthest from it; how alike it is.
        const auto& So=Near.Soul;
        if(Close&&FolkSoulShown&&So.Map==&M&&So.Village==FolkVisit&&So.Count){
            const auto& Tr=Near.Trace;
            const float SW=L.SoulPanelU,RowU=L.SoulPanelRowU,Top=Head+36;
            const int Groups=So.Circles.Num()+So.Houses.Num();
            const float Foot=Groups?20+Groups*16.f:4;
            const int Rows=FMath::Min(SoulAxes,FMath::Max(1,int((Floor-SY-Pad*2-Top-Foot)/RowU)));
            const float SH=Pad*2+Top+Rows*RowU+Foot;
            UI.Card(SX,SY,SW,SH,Gold);FolkCovers.Add(FBox2D(FVector2D(SX,SY)*UI.U,FVector2D(SX+SW,SY+SH)*UI.U));
            FolkStoriesRightU=SX+SW;
            const int Watched=Tr.Samples.Num()?Tr.Samples.Last().Day-Tr.Since:0;
            UI.Text(FString::Printf(TEXT("the village's souls:  %d living,  alike %.0f%%  (%s)"),So.Count,So.Alike*100,FFolkNear::AlikeWord(So.Alike)),SX+Pad,SY+Pad+9,L.StoryHeadU,Ivory,0,SW-Pad*2);
            UI.Text(FString::Printf(TEXT("alike: 100%% all the same, 0%% spread evenly;  %.0f from the mean per axis"),So.Rms),SX+Pad,SY+Pad+28,L.StoryLineU,Slate*1.25f,0,SW-Pad*2);
            UI.Text(FString::Printf(TEXT("| mean,  shaded: middle half    /    trace: the mean by day since day %d, when watching began (%d days)"),Tr.Since,Watched),SX+Pad,SY+Pad+45,L.StoryLineU,Slate*1.25f,0,SW-Pad*2);
            const float WordW=78,BW=120,TW=L.SoulTraceU;
            for(int A=0;A<Rows;A++){
                const float RY=SY+Pad+Top+A*RowU,BX=SX+Pad+WordW+4,BY=RY+8;
                auto Xof=[&](double X2){return BX+BW*float((FMath::Clamp(X2,-1000.,1000.)+1000.)/2000.);};
                const bool Pos=So.Mean[A]>0;
                UI.Text(FolkPoleWord(A,false),BX-5,BY,12,Pos?Slate*1.25f:Ivory,1);
                UI.Text(FolkPoleWord(A,true),BX+BW+5,BY,12,Pos?Ivory:Slate*1.25f);
                UI.Rect(BX,BY-2,BW,4,Ink);
                UI.Rect(Xof(So.Q1[A]),BY-4,FMath::Max(2.f,Xof(So.Q3[A])-Xof(So.Q1[A])),8,FLinearColor::FromSRGBColor(L.SoulBand));
                UI.Rect(Xof(0)-.5f,BY-5,1,10,Slate);
                UI.Rect(Xof(So.Mean[A])-1.5f,BY-6,3,12,FLinearColor::FromSRGBColor(L.SoulMean));
                UI.Text(FString::Printf(TEXT("%s,  spread %.0f,  range %d to %d"),*FFolkNear::LeanWords(A,So.Mean[A]),So.Spread[A],So.Lo[A],So.Hi[A]),SX+Pad,RY+24,12,Slate*1.25f,0,SW-Pad*2-TW-8);
                // The trace: up is toward the pos pole; it spans at least SoulTraceMinSpan so a still village draws flat.
                const int N=Tr.Samples.Num();
                const float TX=SX+SW-Pad-TW,TY=RY+2,TH=RowU-16;
                UI.Rect(TX,TY,TW,TH,Ink.CopyWithNewOpacity(.6f));
                if(N){
                    double Lo=1e9,Hi=-1e9;for(const auto& S:Tr.Samples){Lo=FMath::Min(Lo,S.Mean[A]);Hi=FMath::Max(Hi,S.Mean[A]);}
                    if(Hi-Lo<L.SoulTraceMinSpan){const double C=(Hi+Lo)*.5;Lo=C-L.SoulTraceMinSpan*.5;Hi=C+L.SoulTraceMinSpan*.5;}
                    auto P=[&](int I){return FVector2D(TX+(N>1?TW*float(I)/(N-1):TW),TY+TH-TH*float((Tr.Samples[I].Mean[A]-Lo)/(Hi-Lo)));};
                    const int Points=FMath::Min(N,int(TW));
                    FVector2D Was2=P(0);
                    for(int J=1;J<Points;J++){const FVector2D Q=P(int(int64(J)*(N-1)/FMath::Max(1,Points-1)));UI.Line(Was2.X,Was2.Y,Q.X,Q.Y,FLinearColor::FromSRGBColor(L.SoulMean),1.4f);Was2=Q;}
                    UI.Text(FString::Printf(TEXT("%+.1f"),Tr.Samples.Last().Mean[A]-Tr.Samples[0].Mean[A]),TX+TW,RY+24,11,Ivory,1);
                }
            }
            if(Groups){
                float GY=SY+Pad+Top+Rows*RowU+10;
                UI.Text(TEXT("leaning furthest from the village (members' mean minus the village's)"),SX+Pad,GY,12,Slate*1.25f,0,SW-Pad*2);GY+=16;
                for(const auto& G:So.Circles){
                    UI.Text(FString::Printf(TEXT("circle around %s (%d):   %s %+.0f"),*FolkLabel(M,V,V.Folk[G.Hub].Life.Id,false),G.Size,*FolkPoleWord(G.Axis,G.By>=0),G.By),SX+Pad,GY,12,Ivory,0,SW-Pad*2);GY+=16;
                }
                for(const auto& G:So.Houses){
                    UI.Text(FString::Printf(TEXT("House %s (%d):   %s %+.0f"),*FolkHouseLabel(M,V,G.Id),G.Size,*FolkPoleWord(G.Axis,G.By>=0),G.By),SX+Pad,GY,12,Ivory,0,SW-Pad*2);GY+=16;
                }
            }
        }
        // The village's history (Z), in the same place.
        if(Close&&FolkHistoryShown){const float Right=DrawFolkHistory(UI,SX,SY,Floor);if(Right>0)FolkStoriesRightU=Right;}
        if(FMath::Abs(FolkStoriesRightU-Was)>L.RefitLegendU&&!FolkSteer&&!FolkFollow&&FMath::IsNearlyEqual(Requested,FolkFitHeight,1.))FolkRefit=true;
    }
    // Feuds: the pairs of circles with the most grudges across, dashed between their centres with the count.
    if(Close&&!FolkCirclesOff&&Near.Tint==EFolkTint::Circle&&Near.Circles.Village==FolkVisit&&Near.Circles.Of.Num()==Near.Marks.Num()){
        const auto& Cs=Near.Circles;
        TArray<FVector2D> Sum;TArray<int> Count;Sum.Init(FVector2D::ZeroVector,Cs.List.Num());Count.Init(0,Cs.List.Num());
        for(const auto& D:Near.Discs)if(Cs.Of.IsValidIndex(D.Slot)&&Cs.Of[D.Slot]>=0){Sum[Cs.Of[D.Slot]]+=D.C/UI.U;++Count[Cs.Of[D.Slot]];}
        FBrush Feud(UI.U,512);
        const FLinearColor Ink2=FLinearColor::FromSRGBColor(L.Feud),Dark=FLinearColor::FromSRGBColor(L.Rim);
        int Drawn=0;
        TArray<TPair<FVector2D,FString>> Words;
        for(const auto& Lk:Cs.Links){
            if(Drawn>=L.FeudLines||Lk.Cold<L.FeudMin)break;
            if(!Count[Lk.A]||!Count[Lk.B])continue;
            const FVector2D A=Sum[Lk.A]/Count[Lk.A],B=Sum[Lk.B]/Count[Lk.B];
            const double Len=FVector2D::Distance(A,B);
            const int Dashes=FMath::Max(1,int(Len/(L.FeudDashU*2)));
            for(int Pass=0;Pass<2;Pass++)for(int K=0;K<Dashes;K++){
                const FVector2D P0=FMath::Lerp(A,B,double(2*K)/(2*Dashes)),P1=FMath::Lerp(A,B,double(2*K+1)/(2*Dashes));
                Feud.Stroke(P0,P1,Pass?Ink2:Dark,Pass?L.FeudU:L.FeudU+2*L.LinkRimU);
            }
            Words.Add({(A+B)*.5,FString::Printf(TEXT("%d grudges"),Lk.Cold)});
            ++Drawn;
        }
        Feud.Submit(UI.Hud);
        for(const auto& W:Words){
            const float Wd=UI.Measure(W.Value,13)+14;
            UI.Rect(float(W.Key.X)-Wd*.5f,float(W.Key.Y)-10,Wd,20,Ink.CopyWithNewOpacity(.85f));
            UI.Text(W.Value,float(W.Key.X),float(W.Key.Y),13,FLinearColor::FromSRGBColor(L.Feud),.5f);
        }
    }
    // The selected person's card at the right, below the top band: name, mood, every need row, what they still feel.
    {
        const float Was=FolkCardLeftU;
        FolkCardLeftU=0;
        if(Close&&Chosen&&Recall.Slot==FolkPerson&&Recall.Id){
            const auto& R=M.Catalogue();
            const float CW=L.CardU,CX=UI.W-Theme.Margin-CW,CY=Theme.Margin+L.BandU+8,Pad=12,Line=17,BarW=96;
            const float Floor=Housed&&Tree.Id?UI.H-L.DockU-8-L.TreeU-8:UI.H-L.DockU-8;
            // The mood in the mind file's words (FolkMoodWord) with the number.
            const FString Mood=FString::Printf(TEXT("%s %d"),*Recall.MoodWord,Recall.Mood);
            // The stats a mark holds below inborn, the costliest first (display only: no rule reads a stat).
            TArray<int> Lowered;
            for(int K=0;K<Recall.Sheet.Num();K++)if(Recall.Sheet[K].NowPoints<Recall.Sheet[K].InbornPoints)Lowered.Add(K);
            Lowered.Sort([&](int A,int B){const int Ga=Recall.Sheet[A].InbornPoints-Recall.Sheet[A].NowPoints,Gb=Recall.Sheet[B].InbornPoints-Recall.Sheet[B].NowPoints;return Ga!=Gb?Ga>Gb:A<B;});
            const bool Esteemed=Bonds.Slot==FolkPerson&&Bonds.Id==Recall.Id;
            // One sheet at a time (Y): the stats, or the soul (ten bars against the village, room for inborn and what moved it).
            const bool SoulSheet=FolkCardSoul&&Recall.Soul.Num()==SoulAxes;
            const bool Drifts=Recall.Soul.ContainsByPredicate([](const FFolkRecall::FSoulRow& S){return S.HasInborn;});
            int Moved=0;for(const auto& S:Recall.Soul)Moved+=!S.Moved.IsEmpty();
            const int SheetRows=(Recall.Sheet.Num()+2)/3;
            const float SheetH=SoulSheet?15+SoulAxes*L.SoulRowU+Moved*14+(Drifts?0:15):SheetRows*Line;
            int Why=SoulSheet?0:FMath::Min(Lowered.Num(),L.CardWhy),Esteemers=Esteemed?FMath::Max(1,Bonds.Esteemers.Num()):0;
            // The memories listed: the strongest first, then any about the dead that did not make the cut (they get no line).
            TArray<int> Listed;
            for(int K=0;K<Recall.Felt.Num();K++)if(K<L.CardMemories||(Recall.Felt[K].Person&&Recall.Felt[K].Slot<0))Listed.Add(K);
            // The need rows the needs file marks felt, pressing first.
            TArray<int> Felt;for(int K=0;K<Recall.Needs.Num();K++)if(Recall.Needs[K].Shown)Felt.Add(K);
            // Their days since selected, while the log is theirs.
            const auto& Days=Near.Log;
            const bool Logged=Days.Id==Recall.Id&&Days.Since>=0;
            int Needs=Felt.Num(),Mems=Listed.Num(),Logs=Logged?FMath::Min(L.CardLog,Days.Events.Num()):0;
            auto Height=[&](){return Pad*2+26+Line+Line+Line+(Esteemed?Line+Esteemers*15:0)+SheetH+Why*15+4+Line+Needs*15+Line+FMath::Max(1,Mems)*Line+
                (Recall.Felt.Num()>Mems?Line:0)+(Logged?Line+4+FMath::Max(1,Logs)*15:0);};
            while(CY+Height()>Floor&&Logs>1)--Logs;
            while(CY+Height()>Floor&&Mems>1)--Mems;
            int Pressing=0;for(const int K:Felt)Pressing+=Recall.Needs[K].Pressing;
            while(CY+Height()>Floor&&Needs>FMath::Max(3,Pressing))--Needs;
            while(CY+Height()>Floor&&Why>1)--Why;
            while(CY+Height()>Floor&&Esteemers>1)--Esteemers;
            const float CH=Height();
            UI.Card(CX,CY,CW,CH,Aqua);FolkCovers.Add(FBox2D(FVector2D(CX,CY)*UI.U,FVector2D(CX+CW,CY+CH)*UI.U));
            FolkCardLeftU=CX;
            float Y=CY+Pad+12;
            UI.Text(FolkLabel(M,V,Recall.Id),CX+Pad,Y,Theme.Head-8,Ivory,0,CW-Pad*2);Y+=26;
            {
                // The calling and the strongest leanings of the soul, in the axes' pole words; the sheet key at the right.
                FString Leans;
                for(const int A:Recall.Leanings)if(Recall.Soul.IsValidIndex(A))Leans+=FString::Printf(TEXT("%s%s"),Leans.IsEmpty()?TEXT(""):TEXT(", "),*FolkPoleWord(A,Recall.Soul[A].Now>=0));
                const FString Who=(Recall.Calling.IsEmpty()?FString(TEXT("no calling yet")):Recall.Calling)+TEXT("    /    ")+Leans;
                const FString KeyWords=SoulSheet?TEXT("Y: stats"):TEXT("Y: soul");
                const float KW=UI.Measure(KeyWords,11);
                UI.Text(Who,CX+Pad,Y,13,Gold,0,CW-Pad*2-KW-8);
                UI.Text(KeyWords,CX+CW-Pad,Y,11,Slate,1);
                Y+=Line;
            }
            UI.Text(FString::Printf(TEXT("mood  %s"),*Mood),CX+Pad,Y,14,Ivory,0,CW-Pad*2);Y+=Line;
            {
                // Their circle, read from mutual regard: which, and how many of their close ties are inside it.
                const auto& Cs=Near.Circles;
                if(Cs.Village==FolkVisit&&Cs.Of.IsValidIndex(FolkPerson)){
                    const int I=Cs.Of[FolkPerson];
                    int Inside=0;
                    for(const auto& E:Cs.Edges)if((E.A==FolkPerson||E.B==FolkPerson)&&I>=0&&Cs.Of[E.A]==I&&Cs.Of[E.B]==I)++Inside;
                    const FString Words=I>=0?FString::Printf(TEXT("circle  around %s (%d):  %d close ties,  %d inside"),*FolkLabel(M,V,V.Folk[Cs.List[I].Hub].Life.Id,false),Cs.List[I].Members.Num(),Cs.Close[FolkPerson],Inside)
                        :FString::Printf(TEXT("circle  none, on their own:  %d close ties"),Cs.Close[FolkPerson]);
                    if(I>=0)UI.Rect(CX+Pad,Y-5,8,8,FLinearColor::FromSRGBColor(FolkCircleColour(Cs.List[I].Hue)));
                    UI.Text(Words,CX+Pad+(I>=0?12:0),Y,13,Ivory,0,CW-Pad*2-12);
                }
                Y+=Line;
            }
            if(Esteemed){
                // Standing is earned: what others' esteem toward them adds up to; those who esteem them most, and the deed.
                UI.Text(FString::Printf(TEXT("standing %d, earned esteem:  %d of %d in the village"),Bonds.Standing,Bonds.Rank,Bonds.Count),CX+Pad,Y,13,Ivory,0,CW-Pad*2);Y+=Line;
                if(Bonds.Esteemers.IsEmpty()){UI.Text(TEXT("nobody holds esteem for them"),CX+Pad,Y,12,Slate,0,CW-Pad*2);Y+=15;}
                for(int K=0;K<Esteemers&&K<Bonds.Esteemers.Num();K++){
                    const auto& E=Bonds.Esteemers[K];
                    const FString Who=FString::Printf(TEXT("%s"),*FolkLabel(M,V,V.Folk[E.Slot].Life.Id,false)); // words for the row
                    UI.Text(FString::Printf(TEXT("+%d"),E.Esteem),CX+Pad,Y,12,FLinearColor::FromSRGBColor(L.Esteem));
                    UI.Text(E.Deed.IsEmpty()?FString::Printf(TEXT("from %s (no memory names the deed)"),*Who):E.Deed,CX+Pad+38,Y,12,Ivory,0,CW-Pad*2-38);
                    Y+=15;
                }
            }
            if(SoulSheet){
                // Each axis: its pole words, a bar with the village's middle half shaded and its mean, where they sit, the number.
                UI.Text(TEXT("soul   (shaded: village's middle half,  | its mean,  grey: born with)"),CX+Pad,Y,12,Slate,0,CW-Pad*2);Y+=15;
                const auto& So=Near.Soul;
                const bool Band=So.Map==&M&&So.Village==FolkVisit&&So.Count>0;
                const float WordW=72,BW=L.SoulBarU,BX=CX+Pad+WordW+4;
                const FLinearColor Dark=FLinearColor::FromSRGBColor(L.Rim);
                auto Xof=[&](double X2){return BX+BW*float((FMath::Clamp(X2,-1000.,1000.)+1000.)/2000.);};
                for(const auto& Row:Recall.Soul){
                    const int A=Row.Axis;
                    UI.Text(FolkPoleWord(A,false),BX-4,Y,11,Row.Now<0?Ivory:Slate,1);
                    UI.Text(FolkPoleWord(A,true),BX+BW+4,Y,11,Row.Now>0?Ivory:Slate);
                    UI.Text(FString::Printf(TEXT("%+d"),int(Row.Now)),CX+CW-Pad,Y,11,Ivory,1);
                    UI.Rect(BX,Y-2,BW,4,Ink);
                    if(Band){
                        UI.Rect(Xof(So.Q1[A]),Y-4,FMath::Max(2.f,Xof(So.Q3[A])-Xof(So.Q1[A])),8,FLinearColor::FromSRGBColor(L.SoulBand));
                        UI.Rect(Xof(So.Mean[A])-1,Y-5,2,10,FLinearColor::FromSRGBColor(L.SoulMean));
                    }
                    if(Row.HasInborn)UI.Rect(Xof(Row.Inborn)-1.5f,Y-5,3,10,Slate*1.4f);
                    UI.Rect(Xof(Row.Now)-2.5f,Y-6,5,12,Dark);UI.Rect(Xof(Row.Now)-1.5f,Y-5,3,10,FLinearColor::FromSRGBColor(L.SoulMark));
                    Y+=L.SoulRowU;
                    if(!Row.Moved.IsEmpty()){UI.Text(Row.Moved,BX,Y,11,Slate*1.25f,0,CX+CW-Pad-BX);Y+=14;}
                }
                if(!Drifts){UI.Text(TEXT("no inborn soul stored"),CX+Pad,Y,11,Slate,0,CW-Pad*2);Y+=15;}
            }
            // The stat sheet: now, and inborn when a mark holds it lower (orange); under it the costliest marks in the sim's words.
            if(!SoulSheet)for(int K=0;K<Recall.Sheet.Num();K++){
                const auto& S=Recall.Sheet[K];
                const float Col=CX+Pad+(K%3)*((CW-Pad*2)/3.f),RowY=Y+(K/3)*Line;
                const bool Low=S.NowPoints<S.InbornPoints;
                UI.Text(R.Sheet.Stats[S.Row].Label,Col,RowY,12,Slate);
                UI.Text(Low?FString::Printf(TEXT("%d/%d"),S.NowPoints,S.InbornPoints):FString::Printf(TEXT("%d"),S.NowPoints),Col+56,RowY,13,Low?FLinearColor::FromSRGBColor(L.NeedPressing):Ivory);
            }
            if(!SoulSheet)Y+=SheetRows*Line;
            for(int K=0;K<Why;K++){
                const int I=Lowered[K];
                UI.Text(FString::Printf(TEXT("%s %d of %d:  %s"),*R.Sheet.Stats[Recall.Sheet[I].Row].Label,Recall.Sheet[I].NowPoints,Recall.Sheet[I].InbornPoints,*Recall.Why[I]),CX+Pad,Y,12,Slate*1.25f,0,CW-Pad*2);
                Y+=15;
            }
            Y+=4;
            UI.Text(TEXT("needs  (level, | wakes a decision)"),CX+Pad,Y,12,Slate,0,CW-Pad*2);Y+=Line;
            for(int K=0;K<Needs;K++){
                const auto& N=Recall.Needs[Felt[K]];
                const auto& Row=R.Mind.Needs[N.Row];
                const FLinearColor Ink2=FLinearColor::FromSRGBColor(N.Pressing?L.NeedPressing:L.NeedBar);
                UI.Text(Row.Label,CX+Pad,Y,12,N.Pressing?Ink2:Ivory,0,100);
                const float BX=CX+Pad+104,BY=Y-4;
                UI.Rect(BX,BY,BarW,8,Ink);
                UI.Rect(BX,BY,BarW*FMath::Clamp(N.Level/1000.f,0.f,1.f),8,Ink2);
                if(N.Wake<=1000)UI.Rect(BX+BarW*N.Wake/1000.f-1,BY-3,2,14,FLinearColor::FromSRGBColor(L.WakeTick));
                UI.Text(FString::Printf(TEXT("%d%%"),N.Level/10),BX+BarW+8,Y,12,Ivory);
                Y+=15;
            }
            Y+=2;
            UI.Text(TEXT("remembers, still felt"),CX+Pad,Y,12,Slate,0,CW-Pad*2);Y+=Line;
            if(Recall.Felt.IsEmpty()){UI.Text(TEXT("nothing still felt"),CX+Pad,Y,13,Ivory);Y+=Line;}
            for(int K=0;K<Mems;K++){
                const auto& It=Recall.Felt[Listed[K]];
                UI.Text(FString::Printf(TEXT("%+d"),It.Felt),CX+Pad,Y,13,FLinearColor::FromSRGBColor(It.Felt>0?L.Fond:L.Painful));
                UI.Text(FolkRemembers(R,V,It.Memory),CX+Pad+34,Y,13,Ivory,0,CW-Pad*2-34);
                Y+=Line;
            }
            if(Recall.Felt.Num()>Mems){UI.Text(FString::Printf(TEXT("%d more still felt"),Recall.Felt.Num()-Mems),CX+Pad,Y,12,Slate);Y+=Line;}
            if(Logged){
                // Honest about its limit: only what happened while watched (the view keeps it; it is not saved).
                Y+=4;
                UI.Text(FString::Printf(TEXT("their days, watched since day %d%s"),Days.Since,Days.Missed?*FString::Printf(TEXT("  (%d days unread)"),Days.Missed):TEXT("")),CX+Pad,Y,12,Slate,0,CW-Pad*2);Y+=Line;
                if(!Logs){UI.Text(TEXT("nothing yet"),CX+Pad,Y,12,Ivory);}
                for(int K=0;K<Logs;K++){
                    const auto& E=Days.Events[K];
                    UI.Text(FString::Printf(TEXT("day %d"),E.Day),CX+Pad,Y,12,Slate);
                    UI.Text(FolkEventWords(M,V,E,false),CX+Pad+52,Y,12,Ivory,0,CW-Pad*2-52);
                    Y+=15;
                }
            }
        }
        if(FMath::Abs(FolkCardLeftU-Was)>L.RefitLegendU&&!FolkSteer&&!FolkFollow&&FMath::IsNearlyEqual(Requested,FolkFitHeight,1.))FolkRefit=true;
    }
    Near.DrawParts[2]=(FPlatformTime::Seconds()-Mark)*1000.;Mark=FPlatformTime::Seconds();
    // The shown house: its card and its family tree in a panel along the bottom, above the dock.
    Near.HouseRows.Reset();Near.TreeUnit=UI.U;
    if(Housed&&Tree.Id){
        const float PX=Theme.Margin,PW=UI.W-2*Theme.Margin,PH=L.TreeU,PY=UI.H-L.DockU-8-PH,Pad=14;
        UI.Card(PX,PY,PW,PH,Gold);FolkCovers.Add(FBox2D(FVector2D(PX,PY)*UI.U,FVector2D(PX+PW,PY+PH)*UI.U));
        // The card.
        auto Ids=[&](const TArray<TPair<int32,int>>& List){
            if(List.IsEmpty())return FString(TEXT("none"));
            FString S;
            for(int K=0;K<FMath::Min(4,List.Num());K++)S+=FString::Printf(TEXT("%s%s (%d)"),K?TEXT(",  "):TEXT(""),*FolkHouseLabel(M,V,List[K].Key),List[K].Value);
            if(List.Num()>4)S+=FString::Printf(TEXT(",  %d more"),List.Num()-4);
            return S;
        };
        FString Founder=Tree.FounderSlot>=0?FString::Printf(TEXT("%s, living"),*FolkLabel(M,V,Tree.Founder))
            :Tree.FounderRow>=0?FString::Printf(TEXT("%s, died year %d"),*FolkLabel(M,V,Tree.Founder),V.Dead[Tree.FounderRow].Died/FMath::Max(1,M.DaysPerYear))
            :FString::Printf(TEXT("#%d, not in this village's ledger"),Tree.Founder);
        FString Heir;
        if(!Tree.HeirRows)Heir=TEXT("the granary (no heir rows)");
        else if(Tree.Heirs.IsEmpty())Heir=TEXT("the granary");
        else{
            Heir=FolkLabel(M,V,V.Folk[Tree.Heirs[0]].Life.Id);
            for(int K=1;K<FMath::Min(3,Tree.Heirs.Num());K++)Heir+=(K==1?TEXT(",  then "):TEXT(", "))+FolkLabel(M,V,V.Folk[Tree.Heirs[K]].Life.Id,false);
        }
        const FString Lines[]={
            FString::Printf(TEXT("founder %s"),*Founder),
            FString::Printf(TEXT("%d living,  %d dead in the ledger,  %d generations"),Tree.Living,Tree.Dead,Tree.Generations),
            FString::Printf(TEXT("standing %lld,  %d of %d houses"),Tree.Standing,Tree.Rank,Tree.Houses),
            FString::Printf(TEXT("toward the house:  %d warm,  %d cold"),Tree.Warm,Tree.Cold),
            FString::Printf(TEXT("resents  %s"),*Ids(Tree.Resents)),
            FString::Printf(TEXT("resented by  %s"),*Ids(Tree.ResentedBy)),
            FString::Printf(TEXT("heir of %s:  %s"),*FolkLabel(M,V,V.Folk[FolkPerson].Life.Id,false),*Heir)};
        UI.Text(FString::Printf(TEXT("House %s"),*FolkHouseLabel(M,V,Tree.House)),PX+Pad,PY+Pad+10,Theme.Head-6,Ivory,0,L.TreeCardU-Pad*2);
        for(int K=0;K<int(UE_ARRAY_COUNT(Lines));K++)UI.Text(Lines[K],PX+Pad,PY+Pad+40+K*24,14,Ivory,0,L.TreeCardU-Pad*2);
        UI.Line(PX+L.TreeCardU,PY+Pad,PX+L.TreeCardU,PY+PH-Pad,Slate.CopyWithNewOpacity(.3f));
        // The tree.
        const float TX=PX+L.TreeCardU+Pad,TW=PX+PW-Pad-TX;
        UI.Text(Tree.Hidden?FString::Printf(TEXT("generations from the founder:  filled living,  hollow dead,  pink partners    /    %d of %d members not shown"),Tree.Hidden,Tree.Members)
            :FString(TEXT("generations from the founder:  filled living,  hollow dead,  pink partners    /    click the living to select, point at the dead")),TX,PY+Pad+8,13,Slate,0,TW*.72f);
        UI.Text(Near.TreeZoom>1.01f?FString::Printf(TEXT("x%.1f    wheel zooms,  drag pans"),Near.TreeZoom):FString(TEXT("wheel zooms,  drag pans")),TX+TW,PY+Pad+8,13,Slate,1);
        const FBox2D Box(FVector2D(TX,PY+L.TreeHeadU+8),FVector2D(TX+TW,PY+PH-Pad)); // a row below the hint line, so a top node never touches it
        if(Near.TreeZoomHouse!=Tree.House){Near.TreeZoom=1;Near.TreeCentre=.5;Near.TreeZoomHouse=Tree.House;} // another house opens unzoomed
        FFolkNear::PlaceTree(Tree,Box,Near.TreeAt,Near.TreeRadius,Near.TreeZoom,Near.TreeCentre,&Near.TreeGap,&Near.TreeLeft);
        Near.TreeBox=Box;Near.TreeUnit=UI.U;
        int Hover=FolkMouse.X>=0?FFolkNear::PickTree(Near.TreeAt,Near.TreeRadius,FolkMouse/UI.U):INDEX_NONE;
        if(Hover>=0&&!Box.ExpandBy(Near.TreeRadius+2).IsInsideOrOn(Near.TreeAt[Hover]))Hover=INDEX_NONE; // zoomed out of the panel
        FBrush Brush(UI.U,Tree.Nodes.Num()*40+Tree.Joins.Num()*8+256);
        PaintFolkTree(Brush,Near,Tree,Near.TreeAt,Near.TreeRadius,Hover);
        Brush.Submit(UI.Hud);
        // Zoomed in far enough, each node's given name under it (the first word of the simulation's name).
        if(Near.TreeGap>=L.TreeNameMinGapU){
            for(int K=0;K<Tree.Nodes.Num()&&K<Near.TreeAt.Num();K++){
                const FVector2D C=Near.TreeAt[K];
                if(C.X<Box.Min.X||C.X>Box.Max.X)continue;
                FString Given=FolkLabel(M,V,Tree.Nodes[K].Id,false);
                int32 Space;if(Given.FindChar(TEXT(' '),Space))Given.LeftInline(Space);
                UI.Text(Given,float(C.X),float(C.Y)+Near.TreeRadius+8,10,Tree.Nodes[K].Slot>=0?Ivory:Slate,.5f,Near.TreeGap-4);
            }
        }
        if(Hover>=0){
            const FString Words=FFolkNear::TreeWords(M,V,Tree,Hover);
            const float Wd=UI.Measure(Words,L.TagU)+20,Hd=26;
            const FVector2D C=Near.TreeAt[Hover];
            const float X=FMath::Clamp(float(C.X)-Wd*.5f,0.f,UI.W-Wd),Y=float(C.Y)-Near.TreeRadius-Hd-8;
            UI.Rect(X,Y,Wd,Hd,Ink);UI.Line(X,Y+Hd,X+Wd,Y+Hd,Gold,1.5f);
            UI.Text(Words,X+10,Y+Hd*.5f,L.TagU,Ivory);
        }
    }
    // The hovered person: label, age and what they are doing, beside the pointer.
    if(Close&&V.Folk.IsValidIndex(FolkHover)&&V.Folk[FolkHover].Alive()){
        const auto& F=V.Folk[FolkHover];
        const FString Hovered=FString::Printf(TEXT("%s    %d years    %s"),*FolkLabel(M,V,F.Life.Id),M.Age(F)/FMath::Max(1,M.DaysPerYear),*DoingWord(M,F));
        const float Wd=UI.Measure(Hovered,L.TagU)+20,Hd=26;
        const float X=FMath::Clamp(float(FolkPointer.X/UI.U)+16,0.f,UI.W-Wd),Y=FMath::Clamp(float(FolkPointer.Y/UI.U)+18,0.f,UI.H-L.DockU-Hd);
        UI.Rect(X,Y,Wd,Hd,Ink);UI.Line(X,Y+Hd,X+Wd,Y+Hd,Aqua,1.5f);
        UI.Text(Hovered,X+10,Y+Hd*.5f,L.TagU,Ivory);
    }
    Near.DrawParts[3]=(FPlatformTime::Seconds()-Mark)*1000.;Mark=FPlatformTime::Seconds();
    // Legend: what one circle is, what its colour shows and, with someone selected, what each line and ring is.
    const float Width=FMath::Min(760.f,LegendRight-LegendLeft);
    if(Width>=200){
        const float X=(LegendLeft+LegendRight-Width)*.5f,Y=Theme.Margin;
        enum class ESwatch:uint8 {Disc,Line,Dashed,Ring,Pip,Dot,Bar,Founder};
        struct FItem{FColor Colour;FString Label;ESwatch Swatch;int32 House=0;}; // House: a leading houses row, clicked to select its most regarded
        TArray<FItem> Items,Links;
        const bool Shaded=Near.ShadedTint==Near.Tint&&FFolkNear::Valued(Near.Tint);
        // A step's range of values, in the numbers the colour was chosen by.
        auto Range=[&](int K,int Lowest,int Highest){
            const int Lo=K?Near.Edge(K):Lowest,Hi=K+1<FFolkNearLaw::ScaleStops?Near.Edge(K+1)-1:Highest;
            return Lo==Hi?FString::Printf(TEXT("%d"),Lo):FString::Printf(TEXT("%d to %d"),Lo,Hi);
        };
        switch(Near.Tint){
        case EFolkTint::House:
            // The leading houses by standing, in rank order: rank, house, standing, living; a click selects its most regarded.
            for(int G=0;G<Near.Houses.Num();G++)Items.Add({L.House[G],FString::Printf(TEXT("%d.  %s   standing %lld,  %d living"),G+1,*FolkHouseLabel(M,V,Near.Houses[G].House),
                Near.Houses[G].Standing,Near.Houses[G].Living),ESwatch::Disc,Near.Houses[G].House});
            Items.Add({L.House[FFolkNearLaw::Tints-1],TEXT("other houses"),ESwatch::Disc});
            break;
        case EFolkTint::Doing: for(int G=0;G<FFolkNearLaw::DoingKinds;G++)Items.Add({L.Doing[G],DoingNames[G],ESwatch::Disc});break;
        case EFolkTint::Hunger: for(int G=0;G<FFolkNearLaw::HungerBands;G++)Items.Add({L.Hunger[G],HungerNames[G],ESwatch::Disc});break;
        case EFolkTint::Standing:
            if(!Shaded)break;
            Items.Add({L.Plain,TEXT("standing is earned: the esteem others hold for them (thanks, lessons, shelter, hosting), not liking"),ESwatch::Disc});
            for(int K=0;K<FFolkNearLaw::ScaleStops;K++)if(K==0||(Near.Edge(K)<=Near.Top&&Near.Edge(K)<Near.Edge(K+1)))Items.Add({L.StandingScale[K],Range(K,Near.Bottom,Near.Top),ESwatch::Disc});
            Items.Add({L.HouseRing,FString::Printf(TEXT("most esteemed %d"),Near.Leading.Num()),ESwatch::Pip});
            break;
        case EFolkTint::Stat: case EFolkTint::Soul:{
            // One row of a sheet. A stat: points now, steps around the row's points at a multiplier of 1. A soul axis: the stored
            // soul, steps around zero named by the pole they lean to. Then the village's range.
            if(!Shaded)break;
            const bool Souled=Near.Tint==EFolkTint::Soul;
            const auto& Sheet=M.Catalogue().Sheet;
            const bool Row=Sheet.Stats.IsValidIndex(Near.StatPick);
            const int Lo=Souled?-1000:Row?Sheet.Stats[Near.StatPick].Low:1,Hi=Souled?1000:Row?Sheet.Stats[Near.StatPick].High:20;
            int Lowest=TNumericLimits<int>::Max(),Highest=TNumericLimits<int>::Min();
            for(int S=0;S<Near.Value.Num();S++)if(Near.Marks[S].Id){Lowest=FMath::Min<int>(Lowest,Near.Value[S]);Highest=FMath::Max<int>(Highest,Near.Value[S]);}
            const int Mid=FFolkNearLaw::ScaleStops/2;
            for(int K=0;K<FFolkNearLaw::ScaleStops;K++)Items.Add({(Souled?L.SoulScale:L.StatScale)[K],
                Souled?FString::Printf(TEXT("%s %s"),K==Mid?TEXT("neither"):*FolkPoleWord(Near.SoulPick,K>Mid),*Range(K,Lo,Hi)):Range(K,Lo,Hi),ESwatch::Disc});
            if(Highest>=Lowest)Items.Add({L.Plain,Souled?FString::Printf(TEXT("village %d to %d,  mean %+.0f"),Lowest,Highest,Near.Soul.Village==FolkVisit?Near.Soul.Mean[Near.SoulPick]:0.)
                :FString::Printf(TEXT("village %d to %d,  %d at a multiplier of 1"),Lowest,Highest,int(Near.StatMid)),ESwatch::Disc});
            break;
        }
        case EFolkTint::Regard: case EFolkTint::HouseRegard:{
            if(!Shaded)break;
            const int Max=M.Catalogue().Ties.Max;
            for(int K=0;K<FFolkNearLaw::ScaleStops;K++)Items.Add({L.RegardScale[K],Range(K,-Max,Max),K==0?ESwatch::Bar:K==FFolkNearLaw::ScaleStops-1?ESwatch::Dot:ESwatch::Disc});
            if(Near.Tint==EFolkTint::HouseRegard){
                int Holders=0;for(int S=0;S<Near.Holds.Num();S++)Holders+=Near.Holds[S]&&Near.Marks[S].Id;
                Items.Add({L.Plain,FString::Printf(TEXT("no tie toward house %s:  %d"),*FolkHouseLabel(M,V,Near.ShadedFor),Near.Living-Holders),ESwatch::Disc});
            }
            break;
        }
        case EFolkTint::Mood:{
            // The mood steps in mood points (the mind file's scale), low to content; the lowest step also has a bar.
            if(!Shaded)break;
            const int Scale=FMath::RoundToInt(M.Catalogue().Mind.MoodScale);
            int Low=0,Lowest=TNumericLimits<int>::Max(),Highest=TNumericLimits<int>::Min();
            for(int S=0;S<Near.Value.Num();S++)if(Near.Marks[S].Id){Low+=Near.Band(Near.Value[S])==0;Lowest=FMath::Min<int>(Lowest,Near.Value[S]);Highest=FMath::Max<int>(Highest,Near.Value[S]);}
            for(int K=0;K<FFolkNearLaw::ScaleStops;K++)Items.Add({L.MoodScale[K],Range(K,FMath::Min(-Scale,Lowest),FMath::Max(Scale,Highest)),K==0?ESwatch::Bar:ESwatch::Disc});
            if(Highest>=Lowest)Items.Add({L.Plain,FString::Printf(TEXT("village %d to %d,  very low %d"),Lowest,Highest,Low),ESwatch::Disc});
            break;
        }
        case EFolkTint::Circle:{
            const auto& Cs=Near.Circles;
            if(Cs.Village!=FolkVisit)break;
            for(int I=0;I<FMath::Min(Cs.List.Num(),FFolkNearLaw::Tints-1);I++)
                Items.Add({FolkCircleColour(Cs.List[I].Hue),FString::Printf(TEXT("around %s  %d"),*FolkLabel(M,V,V.Folk[Cs.List[I].Hub].Life.Id,false),Cs.List[I].Members.Num()),ESwatch::Disc});
            if(Cs.List.Num()>FFolkNearLaw::Tints-1)Items.Add({L.Plain,FString::Printf(TEXT("%d other circles"),Cs.List.Num()-(FFolkNearLaw::Tints-1)),ESwatch::Disc});
            Items.Add({L.Alone,FString::Printf(TEXT("on their own  %d"),Cs.Alone),ESwatch::Disc});
            int Feuds=0;for(const auto& Lk:Cs.Links)Feuds+=Lk.Cold>=L.FeudMin;
            Links.Add({L.Plain,FString::Printf(TEXT("close both ways, inside a circle  %d"),Cs.Edges.Num()),ESwatch::Line});
            Links.Add({L.Feud,FString::Printf(TEXT("grudges between circles (strongest %d of %d)"),FMath::Min(Feuds,L.FeudLines),Feuds),ESwatch::Dashed});
            break;
        }
        default: Items.Add({L.Plain,TEXT("a person"),ESwatch::Disc});break;
        }
        if(Chosen){
            if(Show==EFolkLines::Family||Show==EFolkLines::Both){
                for(int K=0;K<FFolkNearLaw::LinkKinds;K++)Links.Add({L.Link[K],FString::Printf(TEXT("%s %d"),LinkNames[K],Near.Kin.Count(EFolkLink(K))),ESwatch::Line});
                Links.Add({L.HouseRing,FString::Printf(TEXT("house %d"),Near.Kin.Members.Num()),ESwatch::Ring});
            }
            if(Housed&&Tree.Id){
                if(Show==EFolkLines::Regard||Show==EFolkLines::Memory)Links.Add({L.HouseRing,FString::Printf(TEXT("house %d"),Near.Kin.Members.Num()),ESwatch::Ring});
                Links.Add({L.Descent,FString::Printf(TEXT("parent to child in the house %d"),Tree.Descent.Num()),ESwatch::Line});
                if(Tree.FounderSlot>=0)Links.Add({L.Founder,TEXT("founder"),ESwatch::Founder});
            }
            if(Show==EFolkLines::Memory&&Near.Recall.Slot==FolkPerson){
                int Fond=0,Pain=0;for(const int I:Near.Recall.Lines)++(Near.Recall.Felt[I].Felt>0?Fond:Pain);
                Links.Add({L.Fond,FString::Printf(TEXT("fond memory of %d"),Fond),ESwatch::Line});
                Links.Add({L.Painful,FString::Printf(TEXT("painful memory of %d"),Pain),ESwatch::Dashed});
                Links.Add({L.Plain,FString::Printf(TEXT("about the dead %d (no line)"),Near.Recall.AboutDead),ESwatch::Disc});
            }
            if(Show==EFolkLines::Kindred&&Near.Kindred.Slot==FolkPerson){
                int Like=0,Unlike=0;for(const auto& K:Near.Kindred.Lines)++(K.Far?Unlike:Like);
                Links.Add({L.KinNear,FString::Printf(TEXT("nearest souls %d"),Like),ESwatch::Line});
                Links.Add({L.KinFar,FString::Printf(TEXT("furthest souls %d"),Unlike),ESwatch::Dashed});
                Links.Add({L.Plain,TEXT("distance over the ten axes: 0 the same, 6325 opposite"),ESwatch::Disc});
            }
            if(Show==EFolkLines::Regard||Show==EFolkLines::Both){
                int Held[2]{},Toward[2]{};
                for(const auto& W:Bonds.Lines)++(W.Theirs?Toward:Held)[W.Regard<0];
                Links.Add({L.Warm,FString::Printf(TEXT("warm to others %d"),Held[0]),ESwatch::Line});
                Links.Add({L.Cold,FString::Printf(TEXT("cold to others %d"),Held[1]),ESwatch::Line});
                Links.Add({L.Warm,FString::Printf(TEXT("others warm to them %d"),Toward[0]),ESwatch::Dashed});
                Links.Add({L.Cold,FString::Printf(TEXT("others cold to them %d"),Toward[1]),ESwatch::Dashed});
                int Cores=0;for(const auto& W:Bonds.Lines)Cores+=W.Regard>0&&W.Esteem>0;
                Links.Add({L.Esteem,FString::Printf(TEXT("pale core: the esteem part %d"),Cores),ESwatch::Line});
            }
        }
        constexpr float Pad=14,Row=20,Size=13,Swatch=14;
        auto Lay=[&](const TArray<FItem>& List,TArray<TArray<int>>& Rows){
            float Run=0;
            for(int I=0;I<List.Num();I++){
                const float Need=Swatch+6+UI.Measure(List[I].Label,Size)+14;
                if(Rows.IsEmpty()||Run+Need>Width-Pad*2){Rows.AddDefaulted();Run=0;}
                Rows.Last().Add(I);Run+=Need;
            }
        };
        TArray<TArray<int>> ItemRows,LinkRows;
        Lay(Items,ItemRows);Lay(Links,LinkRows);
        // Today in the village: the latest day's events by kind, then the running total while days run fast.
        const auto& News=Near.Headline;
        const bool Today=News.Map==&M&&News.Village==FolkVisit&&News.Day>=0,Running=Today&&News.RunFrom>=0;
        const int Base=Chosen?3:2,Head=Base+Today+Running;
        const float Height=Pad*2+Row*Head+(ItemRows.Num()+LinkRows.Num())*Row;
        UI.Card(X,Y,Width,Height,Aqua);FolkCovers.Add(FBox2D(FVector2D(X,Y)*UI.U,FVector2D(X+Width,Y+Height)*UI.U));{const float Was=FolkLegendBottomU;FolkLegendBottomU=Y+Height; // a legend that grows or shrinks moves the open area: fit again unless steered or zoomed
            if(FMath::Abs(FolkLegendBottomU-Was)>FolkNearLaw.RefitLegendU&&!FolkSteer&&!FolkFollow&&FMath::IsNearlyEqual(Requested,FolkFitHeight,1.))FolkRefit=true;}
        static const TCHAR* ShowNames[]={TEXT("family"),TEXT("regard"),TEXT("both"),TEXT("memories"),TEXT("kindred")};
        static_assert(UE_ARRAY_COUNT(ShowNames)==int(EFolkLines::Count));
        const FString Colour=Near.Tint==EFolkTint::Stat&&M.Catalogue().Sheet.Stats.IsValidIndex(Near.StatPick)?FString::Printf(TEXT("stat: %s (N next)"),*M.Catalogue().Sheet.Stats[Near.StatPick].Label)
            :Near.Tint==EFolkTint::Soul?FString::Printf(TEXT("soul: %s / %s (K next)"),*FolkPoleWord(Near.SoulPick,true),*FolkPoleWord(Near.SoulPick,false)):FString(TintNames[int(Near.Tint)]);
        const int RateAt=FMath::Min<int>(FolkRate,FFolkNearLaw::Rates-1);
        const FString RateWords=RateAt<FFolkNearLaw::SlowRates?FString::Printf(TEXT("days x%d"),L.DayRates[RateAt]):FString::Printf(TEXT("days x%d: %.0f a second"),L.DayRates[RateAt],FolkRateAchieved);
        UI.Text(FString::Printf(TEXT("%d people    /    colour: %s    /    lines: %s    /    %s"),Near.Living,*Colour,
            ShowNames[int(Show)],*RateWords),X+Pad,Y+Pad+Row*.5f,Size+1,Ivory,0,Width-Pad*2);
        const FString Second=Chosen?FString::Printf(TEXT("%s:  %d children living,  %d parents living    /    house %s:  %d living,  %d of its line dead"),
                *FolkLabel(M,V,V.Folk[FolkPerson].Life.Id),Near.Kin.Children,Near.Kin.Parents,*FolkHouseLabel(M,V,Near.Kin.House),Near.Kin.Members.Num(),Near.Kin.LineDead)
            :FString::Printf(TEXT("%s    /    marker %.0f m wide, larger than a body    /    C next colour"),Near.Night?TEXT("night, everyone at home"):TEXT("day"),L.AdultMarkerM*2);
        UI.Text(Second,X+Pad,Y+Pad+Row*1.5f,Size,Chosen?Ivory:Slate,0,Width-Pad*2);
        if(Chosen){
            const FString Third=FString::Printf(TEXT("standing %d, %d of %d in the village    /    toward them: %d warm, %d cold    /    %s"),
                Bonds.Standing,Bonds.Rank,Bonds.Count,Bonds.Warm,Bonds.Cold,Bonds.God?*FString::Printf(TEXT("believes in god %d"),Bonds.God):TEXT("believes in no god"));
            UI.Text(Third,X+Pad,Y+Pad+Row*2.5f,Size,Ivory,0,Width-Pad*2);
        }
        if(Today){
            // The day's circle events (read from ties at the day turn) after the day list's counts.
            FString Words=FFolkNear::HeadlineWords(M,V,News,false);
            const auto& Cs=Near.Circles;
            if(Cs.Village==FolkVisit&&Cs.Day==News.Day){
                static const TCHAR* Kinds[]={TEXT("split"),TEXT("merged"),TEXT("new"),TEXT("ended")};
                static_assert(UE_ARRAY_COUNT(Kinds)==int(ECircleEvent::Count));
                int Count[int(ECircleEvent::Count)]{};for(const auto& E:Cs.Events)++Count[int(E.Kind)];
                FString Circ;
                for(int K=0;K<int(ECircleEvent::Count);K++)if(Count[K])Circ+=FString::Printf(TEXT("%s%d %s"),Circ.IsEmpty()?TEXT(""):TEXT(", "),Count[K],Kinds[K]);
                if(!Circ.IsEmpty())Words+=TEXT("    /    circles: ")+Circ;
            }
            UI.Text(Words,X+Pad,Y+Pad+Row*(Base+.5f),Size,Gold,0,Width-Pad*2);
        }
        if(Running)UI.Text(FFolkNear::HeadlineWords(M,V,News,true),X+Pad,Y+Pad+Row*(Base+1.5f),Size,Gold,0,Width-Pad*2);
        float At=Y+Pad+Row*(Head+.5f);
        const FLinearColor Rim=FLinearColor::FromSRGBColor(L.Rim);
        for(int Group=0;Group<2;Group++)for(const auto& R:Group?LinkRows:ItemRows){
            const auto& List=Group?Links:Items;
            float Cx=X+Pad;
            for(const int I:R){
                // A swatch is drawn as its mark is: a disc (with its dot or bar), a line, a dashed line, a ring, a pip.
                FBrush B(UI.U,128);
                const FLinearColor Tint=FLinearColor::FromSRGBColor(List[I].Colour);
                const FVector2D C(Cx+Swatch*.5f,At),Half(Swatch*.5f,0);
                switch(List[I].Swatch){
                case ESwatch::Line: B.Stroke(C-Half,C+Half,Rim,L.LinkU+2*L.LinkRimU);B.Stroke(C-Half,C+Half,Tint,L.LinkU);break;
                case ESwatch::Dashed:
                    for(float S=-Swatch*.5f;S<Swatch*.5f;S+=Swatch*.4f){
                        const FVector2D A(C.X+S,C.Y),E(C.X+FMath::Min(S+Swatch*.25f,Swatch*.5f),C.Y);
                        B.Stroke(A,E,Rim,L.LinkU+2*L.LinkRimU);B.Stroke(A,E,Tint,L.LinkU);
                    }
                    break;
                case ESwatch::Ring: B.Ring(C,Swatch*.45f,0,360,Rim,L.HouseRingU+2*L.LinkRimU);B.Ring(C,Swatch*.45f,0,360,Tint,L.HouseRingU);break;
                case ESwatch::Founder:{
                    const float F=L.FounderU;
                    B.Tri(C+FVector2D(0,-F),C+FVector2D(F,0),C+FVector2D(0,F),Tint,Tint,Tint);B.Tri(C+FVector2D(0,-F),C+FVector2D(0,F),C+FVector2D(-F,0),Tint,Tint,Tint);
                    break;
                }
                case ESwatch::Pip:{
                    const float P=L.PipU;
                    B.Tri(C+FVector2D(0,-P-1.8f),C+FVector2D(-P-1.8f,P*.8f+1.f),C+FVector2D(P+1.8f,P*.8f+1.f),Rim,Rim,Rim);
                    B.Tri(C+FVector2D(0,-P),C+FVector2D(-P,P*.8f),C+FVector2D(P,P*.8f),Tint,Tint,Tint);
                    break;
                }
                default:
                    B.Fill(C,FVector2D(Swatch*.5f+L.RimU),Rim,18);B.Fill(C,FVector2D(Swatch*.5f),Tint,18);
                    if(List[I].Swatch==ESwatch::Dot)B.Fill(C,FVector2D(2.4f),Rim,10);
                    if(List[I].Swatch==ESwatch::Bar)B.Stroke(C-FVector2D(5,0),C+FVector2D(5,0),Rim,2.4f);
                    break;
                }
                B.Submit(UI.Hud);
                UI.Text(List[I].Label,Cx+Swatch+6,At,Size,Ivory);
                const float Run=Swatch+6+UI.Measure(List[I].Label,Size)+14;
                if(List[I].House)Near.HouseRows.Add({FBox2D(FVector2D(Cx-4,At-Row*.5f),FVector2D(Cx+Run-8,At+Row*.5f)),List[I].House});
                Cx+=Run;
            }
            At+=Row;
        }
    }
    Near.DrawParts[4]=(FPlatformTime::Seconds()-Mark)*1000.;
    // A film's caption: one plain line above the dock (and above the tree panel while it shows).
    if(!FolkCaption.IsEmpty()){
        const float CH=30,CW=FMath::Min(UI.W-2*Theme.Margin,UI.Measure(FolkCaption,L.CaptionU)+40),CY=(Housed&&Tree.Id?UI.H-L.DockU-8-L.TreeU-8:UI.H-L.DockU-8)-CH-6;
        UI.Rect((UI.W-CW)*.5f,CY,CW,CH,Ink.CopyWithNewOpacity(.92f));
        UI.Line((UI.W-CW)*.5f,CY+CH,(UI.W+CW)*.5f,CY+CH,Gold,1.5f);
        UI.Text(FolkCaption,UI.W*.5f,CY+CH*.5f,L.CaptionU,Ivory,.5f,CW-20);
    }
    FolkDrawMs=(FPlatformTime::Seconds()-T0)*1000.;
}
bool AGenesis::FolkTreeWheel(FVector2D Px,int Notches)
{
    // The wheel over the tree panel zooms the tree about the pointer: the part of the tree under it stays under it.
    using namespace Biosphere;
    if(!FolkNear||Px.X<0||!Notches)return false;
    auto& Near=*FolkNear;
    const FVector2D P=Px/FMath::Max(.01f,Near.TreeUnit);
    if(Near.StoryBox.bIsValid&&Near.StoryBox.IsInsideOrOn(P)){FolkStoryFirst=FMath::Max(0,FolkStoryFirst-Notches);return true;} // over the stories: scroll (clamped when drawn)
    if(!FolkHouseShown)return false;
    if(!Near.TreeBox.bIsValid||!Near.TreeBox.IsInsideOrOn(P)||Near.Tree.Width<=0)return false;
    const auto& L=FolkNearLaw;
    const double Wide=Near.TreeGap*Near.Tree.Width,Share=Wide>0?(P.X-Near.TreeLeft)/Wide:.5;
    const float Was=Near.TreeZoom;
    Near.TreeZoom=FMath::Clamp(Near.TreeZoom*FMath::Pow(L.TreeZoomStep,float(Notches)),1.f,L.TreeZoomMost);
    const double Now=Wide*Near.TreeZoom/FMath::Max(.01f,Was);
    if(Now>0)Near.TreeCentre=FMath::Clamp((Near.TreeBox.GetCenter().X-(P.X-Share*Now))/Now,0.,1.);
    return true;
}
void AGenesis::FolkTreePan(FVector2D DeltaPx)
{
    // A drag on the tree panel moves the tree sideways by the pointer's travel.
    using namespace Biosphere;
    if(!FolkNear)return;
    auto& Near=*FolkNear;
    const double Wide=Near.TreeGap*Near.Tree.Width;
    if(Wide>0)Near.TreeCentre=FMath::Clamp(Near.TreeCentre+DeltaPx.X/FMath::Max(.01f,Near.TreeUnit)/Wide,0.,1.);
}
bool AGenesis::FolkPanelClick(FVector2D Px)
{
    // A living node of the tree selects them on the ground (the dead only show their ledger row when pointed at); a row of
    // the leading houses list selects that house's most regarded living member. Both read the panels as last drawn.
    using namespace Biosphere;
    if(!FolkNear||!Folk||!Folk->Villages.IsValidIndex(FolkVisit)||Px.X<0)return false;
    auto& Near=*FolkNear;
    const auto& V=Folk->Villages[FolkVisit];
    const FVector2D P=Px/FMath::Max(.01f,Near.TreeUnit);
    if(FolkHouseShown&&Near.TreeBox.bIsValid&&Near.TreeBox.ExpandBy(Near.TreeRadius+2).IsInsideOrOn(P)){
        const int K=FFolkNear::PickTree(Near.TreeAt,Near.TreeRadius,P);
        if(Near.Tree.Nodes.IsValidIndex(K)&&Near.TreeBox.ExpandBy(Near.TreeRadius+2).IsInsideOrOn(Near.TreeAt[K])){
            const int16 S=Near.Tree.Nodes[K].Slot;
            if(V.Folk.IsValidIndex(S)&&V.Folk[S].Alive()){FolkPerson=S;FolkJournal=true;FolkFollow=false;}
        }else if(K<0)FolkTreePress=Px; // a press on the panel's empty ground drags the tree
        return true;
    }
    for(const auto& Row:Near.CircleRows){
        // A circle row fits the view to the circle; its hub's name selects and follows the hub.
        if(!Row.Row.IsInsideOrOn(P)||!Near.Circles.List.IsValidIndex(Row.Circle))continue;
        const auto& C=Near.Circles.List[Row.Circle];
        if(Row.Hub.IsInsideOrOn(P)&&V.Folk.IsValidIndex(C.Hub)&&V.Folk[C.Hub].Alive()){FolkPerson=C.Hub;FolkJournal=true;FolkFollow=true;if(FolkNearHeight>0)Requested=FolkNearHeight;return true;}
        ShowFolkCircle(Row.Circle);
        return true;
    }
    for(const auto& Row:Near.StoryRows){
        // A story row selects and follows its person.
        if(!Row.Key.IsInsideOrOn(P))continue;
        if(V.Folk.IsValidIndex(Row.Value)&&V.Folk[Row.Value].Alive()){FolkPerson=Row.Value;FolkJournal=true;FolkFollow=true;if(FolkNearHeight>0)Requested=FolkNearHeight;}
        return true;
    }
    for(const auto& Row:Near.HouseRows){
        if(!Row.Key.IsInsideOrOn(P))continue;
        TArray<FFolkHouseRow> Ranked;FFolkNear::RankHouses(*Folk,V,Ranked);
        if(const auto* R=Ranked.FindByPredicate([&](const FFolkHouseRow& H){return H.House==Row.Value;})){FolkPerson=R->Top;FolkJournal=true;FolkFollow=false;}
        return true;
    }
    return false;
}
// How the picture reads: circles on screen, circles whose disc reaches under a panel, and circles that overlap another
// by more than half of the smaller disc's area (on the ground, where overlap is decided).
void AGenesis::MeasureFolkNear(int& Circles,int& Under,int& Crowded) const
{
    using namespace Biosphere;
    Circles=Under=Crowded=0;
    if(!FolkNear||!Camera||FolkScreen.X<=0||!FolkNear->Ground.Heights.Num())return;
    const auto& Near=*FolkNear;
    const auto Cam=Camera->GetActorQuat();
    const double F=.5*FolkScreen.X/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
    TArray<int32> Shown;
    for(int S=0;S<Near.Marks.Num();S++){
        const auto& K=Near.Marks[S];
        if(!K.Id)continue;
        const auto P=Cam.UnrotateVector(Near.Ground.Point(K.At,0)-EyeMetres);
        if(P.X<=0)continue;
        const FVector2D At(.5*FolkScreen.X+F*P.Y/P.X,.5*FolkScreen.Y-F*P.Z/P.X);
        const double R=F*K.Radius/P.X;
        if(At.X<-R||At.Y<-R||At.X>FolkScreen.X+R||At.Y>FolkScreen.Y+R)continue;
        ++Circles;Shown.Add(S);
        for(const auto& B:FolkCovers)if(At.X+R>B.Min.X&&At.X-R<B.Max.X&&At.Y+R>B.Min.Y&&At.Y-R<B.Max.Y){++Under;break;}
    }
    // Lens area of two discs over the smaller disc's area.
    auto Share=[](double A,double B,double D){
        const double Small=FMath::Min(A,B);
        if(D>=A+B)return 0.;
        if(D<=FMath::Abs(A-B))return 1.;
        const double X=FMath::Clamp((D*D+A*A-B*B)/(2*D*A),-1.,1.),Y=FMath::Clamp((D*D+B*B-A*A)/(2*D*B),-1.,1.);
        const double Lens=A*A*FMath::Acos(X)+B*B*FMath::Acos(Y)-.5*FMath::Sqrt(FMath::Max(0.,(-D+A+B)*(D+A-B)*(D-A+B)*(D+A+B)));
        return Lens/(UE_DOUBLE_PI*Small*Small);
    };
    for(const int S:Shown){
        const auto& K=Near.Marks[S];
        for(const int O:Shown)if(O!=S){
            const auto& Q=Near.Marks[O];
            if(Share(K.Radius,Q.Radius,FVector2D::Distance(K.At,Q.At))>.5){++Crowded;break;}
        }
    }
}
