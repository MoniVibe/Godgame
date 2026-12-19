#include "FolkNear.h"
#include "Genesis.h"
#include "Illumination.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "SheetBrush.h"
#include "HAL/PlatformTime.h"
#include "Algo/Unique.h"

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
// A place in a disc, or on a circle, for one person: keyed by village and id, the same every time.
FVector2D Disc(uint32 Key,int32 Id,uint32 Salt,double R)
{
    const uint32 H=Stir(Stir(Key,uint32(Id)),Salt);
    return Polar(R*FMath::Sqrt(Unit(H)),2.*UE_DOUBLE_PI*Unit(Stir(H,1)));
}
FVector2D Ring(uint32 Key,int32 Id,uint32 Salt,double R){return Polar(R,2.*UE_DOUBLE_PI*Unit(Stir(Stir(Key,uint32(Id)),Salt)));}
enum ESalt:uint32 { HomeSalt=1,SpotSalt=2,SeatSalt=3,BesideSalt=4,ForageSalt=5,CourtSalt=6 };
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
    Moved.Reset();Rebuilt=false;++Serial;
    if(!M.Villages.IsValidIndex(InVillage)){const uint32 Keep=Serial;Reset();Serial=Keep;return;}
    const auto& V=M.Villages[InVillage];
    // A new visit (or a map that is not the one seen) starts with everyone already at their spots. So does a jump
    // of more than one day (the map catching up after time was skipped): those days were not watched.
    const bool Start=Map!=&M||Village!=InVillage||M.Day<Day||M.Day>Day+1||Layout.Key!=V.Key;
    if(Start){
        const uint32 Keep=Serial;
        FGround Kept=MoveTemp(Ground);
        Reset();Serial=Keep;Ground=MoveTemp(Kept);
        Map=&M;Village=InVillage;Layout.Found(V);
    }
    if(Start||Day!=M.Day||Night!=InNight||Tint!=InTint||Marks.Num()!=V.Folk.Num()){
        Day=M.Day;Night=InNight;Tint=InTint;
        Plan(M,V,Start);Rebuilt=true;
    }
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
void FFolkNear::Plan(const FFolkMap& M,const FSettlement& V,bool Start)
{
    const auto& L=FolkNearLaw;
    const int N=V.Folk.Num();
    const uint32 Key=V.Key;
    Household.Init(0,N);Provider.Init(-1,N);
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
        if(!F.Alive()||M.Adult(F))continue;
        if(F.Life.Parent&&FFolkMap::Linked(V,F.Mother,F.Life.Parent))Provider[S]=F.Mother;
        else if(F.Father&&FFolkMap::Linked(V,F.Sire,F.Father))Provider[S]=F.Sire;
        else if(F.Keeper&&FFolkMap::Linked(V,F.Kept,F.Keeper))Provider[S]=F.Kept;
    }
    // The one who feeds a child can be a child too (a parent below adult body age): follow the chain
    // to the first person nobody feeds. A provider is always older, so the chain ends; it is bounded anyway.
    auto Head=[&](int S){for(int Step=0;Step<N&&Provider[S]>=0;Step++)S=Provider[S];return S;};
    TArray<int32> Keys;Keys.Reserve(N);
    for(int S=0;S<N;S++)if(V.Folk[S].Alive()){Household[S]=AdultKey(Head(S));Keys.Add(Household[S]);}
    Keys.Sort();
    Keys.SetNum(Algo::Unique(Keys));
    Layout.House(Keys);
    // Places. Each person gets the spot of their place (Seed), or stands beside someone (Beside): a learner beside
    // their teacher, a fed child beside the one who feeds it, the younger of a courting pair beside the elder.
    TArray<FVector2D> Seed;Seed.Init(FVector2D::ZeroVector,N);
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
        if(Night){Seed[S]=Home(S);Beside[S]=Provider[S];continue;} // at night at home, children beside the one who feeds them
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
    TArray<int32> Root;Root.Init(-1,N);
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
    auto RadiusOf=[&](int S){return L.AdultMarkerM*(M.Adult(V.Folk[S])?1.:L.ChildMarkerShare);};
    TArray<int32> Members;Members.Reserve(N);
    TMap<int32,TArray<int32>> Groups;
    for(int S=0;S<N;S++)if(Root[S]>=0&&Root[S]!=S)Groups.FindOrAdd(Root[S]).Add(S);
    TArray<int32> Leaders;
    for(int S=0;S<N;S++)if(Root[S]==S)Leaders.Add(S);
    Leaders.Sort([&](int A,int B){return V.Folk[A].Life.Id<V.Folk[B].Life.Id;});
    // Placed discs, in a grid of cells one adult disc and gap across.
    const double Cell=2.*L.AdultMarkerM+L.PackGapM;
    TMap<uint64,int32> First;TArray<int32> Next;TArray<FVector2D> Spot;TArray<double> Size;
    auto CellOf=[&](FVector2D P){return (uint64(uint32(FMath::FloorToInt(P.X/Cell)))<<32)|uint32(FMath::FloorToInt(P.Y/Cell));};
    auto Free=[&](FVector2D P,double R){
        const int X=FMath::FloorToInt(P.X/Cell),Y=FMath::FloorToInt(P.Y/Cell);
        for(int I=X-1;I<=X+1;I++)for(int J=Y-1;J<=Y+1;J++){
            const int32* H=First.Find((uint64(uint32(I))<<32)|uint32(J));
            for(int32 K=H?*H:-1;K>=0;K=Next[K])if(FVector2D::DistSquared(Spot[K],P)<FMath::Square(Size[K]+R+L.PackGapM)-1e-6)return false;
        }
        return true;
    };
    auto Put=[&](FVector2D P,double R){
        const int32 K=Spot.Add(P);Size.Add(R);
        int32& H=First.FindOrAdd(CellOf(P),-1);Next.Add(H);H=K;
    };
    TArray<FVector2D> Goal;Goal.Init(FVector2D::ZeroVector,N);
    const double Golden=UE_DOUBLE_PI*(3.-FMath::Sqrt(5.));
    TArray<FVector2D> Offset;TArray<double> Radii;
    for(const int Lead:Leaders){
        // The group's own shape: breadth first from the leader, members in id order round whom they stand beside.
        Members.Reset();Members.Add(Lead);
        if(auto* G=Groups.Find(Lead)){
            TArray<int32> Rest=*G;
            Rest.Sort([&](int A,int B){return V.Folk[A].Life.Id<V.Folk[B].Life.Id;});
            for(int Q=0;Q<Members.Num();Q++)for(const int S:Rest)if(Beside[S]==Members[Q])Members.Add(S);
        }
        Offset.Reset();Radii.Reset();
        TMap<int32,int32> Where;
        for(const int S:Members){
            const double R=RadiusOf(S);
            FVector2D At=FVector2D::ZeroVector;
            if(S!=Lead){
                const int P=Where.FindChecked(Beside[S]);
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
            Where.Add(S,Offset.Add(At));Radii.Add(R);
        }
        // The free spot nearest the place, searched on a sunflower spiral out from it.
        const FVector2D Base=Seed[Lead];
        FVector2D At=Base;
        for(int K=0;K<200000;K++){
            const FVector2D Try=Base+Polar(L.PackStepM*FMath::Sqrt(double(K)),K*Golden);
            bool Clear=true;
            for(int I=0;I<Offset.Num()&&Clear;I++)Clear=Free(Try+Offset[I],Radii[I]);
            if(Clear){At=Try;break;}
        }
        for(int I=0;I<Members.Num();I++){Goal[Members[I]]=At+Offset[I];Put(At+Offset[I],Radii[I]);}
    }    // Colour groups.
    Houses.Reset();
    if(Tint==EFolkTint::House){
        TMap<int32,int32> Count;
        for(const auto& F:V.Folk)if(F.Alive())Count.FindOrAdd(F.House)++;
        for(const auto& C:Count)Houses.Add({C.Key,C.Value});
        Houses.Sort([](const TPair<int32,int32>& A,const TPair<int32,int32>& B){return A.Value!=B.Value?A.Value>B.Value:A.Key<B.Key;});
        if(Houses.Num()>FFolkNearLaw::Tints-1)Houses.SetNum(FFolkNearLaw::Tints-1);
    }
    // Marks: one per living person. A person new to the view mid-visit appears beside whom they stand beside.
    Marks.SetNum(N);
    Living=0;
    for(int S=0;S<N;S++){
        auto& K=Marks[S];
        const auto& F=V.Folk[S];
        if(!F.Alive()){K=FMark();continue;}
        ++Living;
        if(K.Id!=F.Life.Id){
            K=FMark();K.Id=F.Life.Id;
            const int16 P=Beside[S];
            K.At=!Start&&P>=0&&Marks[P].Id==V.Folk[P].Life.Id?Marks[P].At+Ring(Key,F.Life.Id,BesideSalt,Marks[P].Radius+RadiusOf(S)+L.PackGapM):Goal[S];
        }
        K.Goal=Goal[S];
        K.Radius=float(RadiusOf(S));
        switch(Tint){
        case EFolkTint::House:{
            const int G=Houses.IndexOfByPredicate([&](const TPair<int32,int32>& H){return H.Key==F.House;});
            K.Tint=uint8(G>=0?G:FFolkNearLaw::Tints-1);break;
        }
        case EFolkTint::Doing: K.Tint=uint8(Doing(Act(M,F)));break;
        case EFolkTint::Hunger: K.Tint=uint8(FMath::Min<int>(F.Life.Lean,FFolkNearLaw::HungerBands-1));break;
        default: K.Tint=0;break;
        }
    }
}
}

namespace
{
const TCHAR* DoingNames[]={TEXT("resting or waiting"),TEXT("food"),TEXT("materials"),TEXT("making, building"),TEXT("lessons"),TEXT("family"),TEXT("exploring"),TEXT("asking, sharing")};
const TCHAR* HungerNames[]={TEXT("fed"),TEXT("1 day unfed"),TEXT("2 days unfed"),TEXT("3+ days unfed")};
const TCHAR* TintNames[]={TEXT("none"),TEXT("house"),TEXT("doing"),TEXT("hunger")};
static_assert(UE_ARRAY_COUNT(DoingNames)==FFolkNearLaw::DoingKinds&&UE_ARRAY_COUNT(HungerNames)==FFolkNearLaw::HungerBands&&UE_ARRAY_COUNT(TintNames)==int(EFolkTint::Count));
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
}

void AGenesis::TickFolkNear(float Dt)
{
    using namespace Biosphere;
    if(!Folk||!Folk->Villages.IsValidIndex(FolkVisit)){if(FolkNear)FolkNear->Reset();return;}
    if(!FolkNear)FolkNear=MakeShared<FFolkNear>();
    const auto& V=Folk->Villages[FolkVisit];
    const bool Night=Poses.IsValidIndex(ActiveWorld)&&(Poses[ActiveWorld].LocalSun|V.Direction)<FolkNearLaw.NightSunSin;
    const double T0=FPlatformTime::Seconds();
    FolkNear->Tick(*Folk,FolkVisit,Night,EFolkTint(FMath::Min<int>(FolkTint,int(EFolkTint::Count)-1)),Dt);
    FolkNearMs=(FPlatformTime::Seconds()-T0)*1000.;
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
Biosphere::FFolkNearFit AGenesis::FitFolkNear() const
{
    // Pinhole projection of the layout's outer ring from the camera PlaceVillageCamera would build, searched
    // for the lowest height whose picture fits the open rectangle, aimed so the picture sits in its middle.
    using namespace Biosphere;
    FFolkNearFit Fit;
    if(!Folk||!Folk->Villages.IsValidIndex(FolkVisit)||!Camera)return Fit;
    const auto& L=FolkNearLaw;
    const auto& V=Folk->Villages[FolkVisit];
    FFolkNearLayout Plan;Plan.Found(V);
    const double Reach=Plan.ExtentM+L.FitMarginM,R=Radius(),Ground=R+FMath::Max(0.f,V.HeightM);
    const FVector Up=V.Direction.GetSafeNormal();
    FVector Nv=(FVector::UpVector-Up*Up.Z).GetSafeNormal();
    if(Nv.IsNearlyZero())Nv=FVector::ForwardVector;
    const FVector Ev=(Up^Nv).GetSafeNormal();
    const double Look=FMath::DegreesToRadians(L.CloseLookDeg);
    const double Aspect=FolkScreen.X>0&&FolkScreen.Y>0?double(FolkScreen.X)/FolkScreen.Y:16./9.;
    const double Focal=.5/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5)); // in screen widths
    // The open rectangle in fractions of the screen (design units are 810 high).
    const double DesignH=Illumination::Theme.DesignHeight,DesignW=DesignH*Aspect;
    const double X0=Illumination::Theme.Margin/DesignW,X1=1.-X0;
    const double Y0=(Illumination::Theme.Margin+L.BandU+L.FitGapU)/DesignH,Y1=(DesignH-L.DockU-L.FitGapU)/DesignH;
    constexpr int Points=64;
    auto Frame=[&](double H,double Aim,FVector2D& Min,FVector2D& Max){
        const FVector Axis=(Up+Nv*((Aim-H*FMath::Tan(Look))/R)).GetSafeNormal();
        FVector N=(FVector::UpVector-Axis*Axis.Z).GetSafeNormal();if(N.IsNearlyZero())N=FVector::ForwardVector;
        const FVector E=(Axis^N).GetSafeNormal();
        const FVector Eye=Axis*(Ground+H),Forward=-Axis*FMath::Cos(Look)+N*FMath::Sin(Look),Top=Forward^E;
        Min=FVector2D(1e9);Max=FVector2D(-1e9);
        for(int K=0;K<Points;K++){
            const double A=2.*UE_DOUBLE_PI*K/Points;
            const FVector P=(Up+(Ev*(Reach*FMath::Cos(A))+Nv*(Reach*FMath::Sin(A)))/R).GetSafeNormal()*Ground-Eye;
            const double Depth=P|Forward;
            if(Depth<=1)return false;
            const FVector2D S(.5+Focal*(P|E)/Depth,.5-Focal*Aspect*(P|Top)/Depth);
            Min=FVector2D::Min(Min,S);Max=FVector2D::Max(Max,S);
        }
        return true;
    };
    // For a height, the aim north of the centre that centres the picture vertically (the picture moves up as the aim moves north).
    auto Centre=[&](double H,FVector2D& Min,FVector2D& Max){
        double Lo=-Reach,Hi=Reach;
        for(int I=0;I<40;I++){
            const double Mid=.5*(Lo+Hi);
            if(!Frame(H,Mid,Min,Max)){Hi=Mid;continue;}
            if(.5*(Min.Y+Max.Y)<.5*(Y0+Y1))Lo=Mid;else Hi=Mid;
        }
        const double Aim=.5*(Lo+Hi);
        const bool Ok=Frame(H,Aim,Min,Max);
        return Ok?Aim:TNumericLimits<double>::Max();
    };
    double Lo=FMath::Loge(L.MinHeightM),Hi=FMath::Loge(20000.);
    for(int I=0;I<40;I++){
        const double Mid=.5*(Lo+Hi);
        FVector2D Min,Max;
        const double Aim=Centre(FMath::Exp(Mid),Min,Max);
        const bool Fits=Aim!=TNumericLimits<double>::Max()&&Max.X-Min.X<=X1-X0&&Max.Y-Min.Y<=Y1-Y0;
        if(Fits)Hi=Mid;else Lo=Mid;
    }
    FVector2D Min,Max;
    Fit.HeightM=FMath::Exp(Hi);Fit.NorthM=Centre(Fit.HeightM,Min,Max);Fit.EastM=0;
    if(Fit.NorthM==TNumericLimits<double>::Max())Fit.NorthM=0;
    UE_LOG(LogTemp,Display,TEXT("Folk circles fit village=%d reach_m=%.0f height_m=%.0f aim_north_m=%.1f screen=(%.3f-%.3f, %.3f-%.3f) open=(%.3f-%.3f, %.3f-%.3f)"),
        FolkVisit,Reach,Fit.HeightM,Fit.NorthM,Min.X,Max.X,Min.Y,Max.Y,X0,X1,Y0,Y1);
    return Fit;
}
void AGenesis::EnterFolkClose(bool Doing)
{
    using namespace Biosphere;
    FolkClose=true;
    if(Doing)FolkTint=uint8(EFolkTint::Doing);
    FolkFitScreen=FolkScreen;
    const auto Fit=FitFolkNear();
    if(Fit.HeightM>0){Requested=Fit.HeightM;FolkAim=FVector2D(Fit.EastM,Fit.NorthM);}
}void AGenesis::DrawFolkNear(Illumination::FSheet& UI,float LegendLeft,float LegendRight)
{
    using namespace Illumination;
    using namespace Biosphere;
    if(!FolkNear||!Folk||!Camera||FolkNear->Map!=Folk.Get()||FolkNear->Village!=FolkVisit||!Folk->Villages.IsValidIndex(FolkVisit))return;
    const auto& Near=*FolkNear;
    const auto& V=Folk->Villages[FolkVisit];
    const auto& L=FolkNearLaw;
    const auto Cam=Camera->GetActorQuat();
    const double Wpx=UI.W*UI.U,Hpx=UI.H*UI.U;
    const double F=.5*Wpx/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
    // Screen position in design units of a ground point, with its depth.
    auto Project=[&](FVector2D At,double& Depth){
        const auto P=Cam.UnrotateVector(Near.Ground.Point(At,0)-EyeMetres);
        Depth=P.X;
        return P.X>0?FVector2D(.5*Wpx+F*P.Y/P.X,.5*Hpx-F*P.Z/P.X)/UI.U:FVector2D::ZeroVector;
    };
    // Flat discs on the ground in the legend's colours: each is the projected ellipse of its circle, with a dark rim,
    // far ones first so near ones lie on top.
    // From the overview a disc is under a pixel; the village label counts the living there instead.
    if(!FolkCirclesOff&&Altitude<=L.LabelAboveM&&Near.Ground.Heights.Num()){
        struct FDisc{FVector2D C,A,B;double Depth;FLinearColor Tint;};
        TArray<FDisc> Discs;Discs.Reserve(Near.Living);
        for(const auto& K:Near.Marks){
            if(!K.Id)continue;
            double D,De,Dn;
            const FVector2D C=Project(K.At,D);
            if(D<=0)continue;
            const FVector2D E=Project(K.At+FVector2D(K.Radius,0),De)-C,N=Project(K.At+FVector2D(0,K.Radius),Dn)-C;
            if(C.X+FMath::Abs(E.X)+FMath::Abs(N.X)<0||C.X-FMath::Abs(E.X)-FMath::Abs(N.X)>UI.W||C.Y+FMath::Abs(E.Y)+FMath::Abs(N.Y)<0||C.Y-FMath::Abs(E.Y)-FMath::Abs(N.Y)>UI.H)continue;
            Discs.Add({C,E,N,D,FLinearColor::FromSRGBColor(TintColour(Near.Tint,K.Tint))});
        }
        Discs.Sort([](const FDisc& A,const FDisc& B){return A.Depth>B.Depth;});
        const int Sides=FMath::Max(6,L.DiscSides);
        FBrush Brush(UI.U,Discs.Num()*Sides*2);
        const FLinearColor Rim=FLinearColor::FromSRGBColor(L.Rim);
        auto Ellipse=[&](const FDisc& D,float Grow,FLinearColor Tint){
            // Grow: design units added to both axes, for the rim.
            const FVector2D A=D.A*(1.f+Grow/FMath::Max(.01f,float(D.A.Size()))),B=D.B*(1.f+Grow/FMath::Max(.01f,float(D.B.Size())));
            FVector2D Last=D.C+A;
            for(int K=1;K<=Sides;K++){
                const double T=2.*UE_DOUBLE_PI*K/Sides;
                const FVector2D Now=D.C+A*FMath::Cos(T)+B*FMath::Sin(T);
                Brush.Tri(D.C,Last,Now,Tint,Tint,Tint);Last=Now;
            }
        };
        for(const auto& D:Discs){Ellipse(D,L.RimU,Rim);Ellipse(D,0,D.Tint);}
        Brush.Submit(UI.Hud);
    }
    // The selected person, ringed on screen where their circle stands (close up only; the overview shows the village label).
    if(Altitude<=L.LabelAboveM&&Near.Marks.IsValidIndex(FolkPerson)&&Near.Marks[FolkPerson].Id&&V.Folk[FolkPerson].Alive()&&Near.Marks[FolkPerson].Id==V.Folk[FolkPerson].Life.Id&&Near.Ground.Heights.Num()){
        const auto& K=Near.Marks[FolkPerson];
        double D,De;
        const FVector2D C=Project(K.At,D);
        if(D>0){
            const float R=FMath::Max(11.f,float((Project(K.At+FVector2D(K.Radius,0),De)-C).Size())*2.f);
            UI.Arc(C.X,C.Y,R,0,360,Ink,5);UI.Arc(C.X,C.Y,R,0,360,Aqua,2.2f);
            const FString Tag=FString::Printf(TEXT("#%d"),K.Id);
            UI.Rect(C.X+R+6,C.Y-12,UI.Measure(Tag,15)+16,24,Ink);
            UI.Text(Tag,C.X+R+14,C.Y,15,Aqua);
        }
    }
    // Legend: what one circle is and what its colour shows, in the space it is given.
    const float Width=FMath::Min(760.f,LegendRight-LegendLeft);
    if(Width<200)return;
    const float X=(LegendLeft+LegendRight-Width)*.5f,Y=Theme.Margin;
    struct FItem{FColor Colour;FString Label;};
    TArray<FItem> Items;
    switch(Near.Tint){
    case EFolkTint::House:
        for(int G=0;G<Near.Houses.Num();G++)Items.Add({L.House[G],FString::Printf(TEXT("#%d  %d"),Near.Houses[G].Key,Near.Houses[G].Value)});
        Items.Add({L.House[FFolkNearLaw::Tints-1],TEXT("other houses")});
        break;
    case EFolkTint::Doing: for(int G=0;G<FFolkNearLaw::DoingKinds;G++)Items.Add({L.Doing[G],DoingNames[G]});break;
    case EFolkTint::Hunger: for(int G=0;G<FFolkNearLaw::HungerBands;G++)Items.Add({L.Hunger[G],HungerNames[G]});break;
    default: Items.Add({L.Plain,TEXT("a person")});break;
    }
    constexpr float Pad=14,Row=22,Size=14,Swatch=14;
    TArray<TArray<int>> Rows;
    float Run=0;
    for(int I=0;I<Items.Num();I++){
        const float Need=Swatch+6+UI.Measure(Items[I].Label,Size)+14;
        if(Rows.IsEmpty()||Run+Need>Width-Pad*2){Rows.AddDefaulted();Run=0;}
        Rows.Last().Add(I);Run+=Need;
    }
    const float Height=Pad*2+Row*2+Rows.Num()*Row;
    UI.Card(X,Y,Width,Height,Aqua);FolkCovers.Add(FBox2D(FVector2D(X,Y)*UI.U,FVector2D(X+Width,Y+Height)*UI.U));
    UI.Text(FString::Printf(TEXT("%d circles, one per living person    /    colour: %s"),Near.Living,TintNames[int(Near.Tint)]),X+Pad,Y+Pad+Row*.5f,Size+1,Ivory,0,Width-Pad*2);
    UI.Text(FString::Printf(TEXT("%s    /    marker %.0f m wide, larger than a body    /    C next colour"),Near.Night?TEXT("night, everyone at home"):TEXT("day"),L.AdultMarkerM*2),
        X+Pad,Y+Pad+Row*1.5f,Size,Slate,0,Width-Pad*2);
    float At=Y+Pad+Row*2.5f;
    const FLinearColor Rim=FLinearColor::FromSRGBColor(L.Rim);
    for(const auto& R:Rows){
        float Cx=X+Pad;
        for(const int I:R){
            // The swatch is drawn as a disc is: the same colour inside the same dark rim.
            FBrush B(UI.U,64);
            B.Fill(FVector2D(Cx+Swatch*.5f,At),FVector2D(Swatch*.5f+L.RimU),Rim,18);
            B.Fill(FVector2D(Cx+Swatch*.5f,At),FVector2D(Swatch*.5f),FLinearColor::FromSRGBColor(Items[I].Colour),18);
            B.Submit(UI.Hud);
            UI.Text(Items[I].Label,Cx+Swatch+6,At,Size,Ivory);
            Cx+=Swatch+6+UI.Measure(Items[I].Label,Size)+14;
        }
        At+=Row;
    }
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