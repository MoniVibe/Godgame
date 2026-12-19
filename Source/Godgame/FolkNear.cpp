#include "FolkNear.h"
#include "Genesis.h"
#include "Illumination.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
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
    ExtentM=ExploreRingM+L.SpotSpreadM;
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
    // Goals. Pass 0 places everyone whose spot depends on nobody else; pass 1 puts learners
    // beside their teacher; pass 2 puts dependent children beside the adult who feeds them.
    TArray<FVector2D> Goal;Goal.Init(FVector2D::ZeroVector,N);
    TArray<uint8> Pass;Pass.Init(0,N);
    auto Home=[&](int S){return Layout.Home(Household[S])+Disc(Key,V.Folk[S].Life.Id,HomeSalt,L.HomeSpreadM);};
    auto Forage=[&](int32 Id){
        const uint32 H=Stir(Stir(Key,uint32(Id)),ForageSalt);
        const double R=FMath::Sqrt(FMath::Lerp(FMath::Square(Layout.ForageInM),FMath::Square(Layout.ForageOutM),Unit(H)));
        return Polar(R,2.*UE_DOUBLE_PI*Unit(Stir(H,1)));
    };
    auto Material=[&](int Sub,int S){
        const int32 Id=V.Folk[S].Life.Id;
        for(int J=0;J<FMath::Min<int>(V.Found,FFolkLaw::NearbySources);J++)if(V.Sources[J]==Sub)return Layout.Sources[J]+Disc(Key,Id,SpotSalt,L.SpotSpreadM);
        if(Sub==V.Plant)return Forage(Id);
        if(Sub>=0&&Sub<Matter::SubstanceCount)return Layout.Ground[Sub]+Disc(Key,Id,SpotSalt,L.SpotSpreadM);
        return Home(S);
    };
    for(int S=0;S<N;S++){
        const auto& F=V.Folk[S];
        if(!F.Alive()){Pass[S]=255;continue;}
        if(Night){Goal[S]=Home(S);continue;}
        const int32 Id=F.Life.Id;
        const EFolkAct A=Act(M,F);
        if(A==EFolkAct::Learn&&Paired(M,V,S,EFolkAct::Teach)){Pass[S]=1;continue;}
        if(Provider[S]>=0&&A!=EFolkAct::Teach){Pass[S]=2;continue;}
        switch(A){
        case EFolkAct::Forage: Goal[S]=Forage(Id);break;
        case EFolkAct::Gather: case EFolkAct::Study: Goal[S]=Material(F.Subject,S);break;
        case EFolkAct::Make: Goal[S]=Layout.Make+Disc(Key,Id,SeatSalt,L.SeatM);break;
        case EFolkAct::Build: Goal[S]=Layout.Build+Disc(Key,Id,SeatSalt,L.SeatM);break;
        case EFolkAct::Teach: case EFolkAct::Learn: Goal[S]=Layout.Teach+Disc(Key,Id,SeatSalt,L.SeatM);break;
        case EFolkAct::Court:
            if(Paired(M,V,S,EFolkAct::Court)){
                // The pair meet halfway between their homes, BesideM apart.
                const int T=F.Target;
                const int32 Low=FMath::Min(Id,V.Folk[T].Life.Id),High=FMath::Max(Id,V.Folk[T].Life.Id);
                const FVector2D Mid=(Layout.Home(Household[S])+Layout.Home(Household[T]))*.5;
                const FVector2D Half=Ring(Key,Low^(High*31),CourtSalt,L.BesideM*.5);
                Goal[S]=Mid+(Id==Low?Half:-Half);
            }else Goal[S]=Home(S);
            break;
        case EFolkAct::Explore: Goal[S]=Layout.Explore[FMath::Min<int>(V.Found,FFolkLaw::NearbySources-1)]+Disc(Key,Id,SpotSalt,L.SpotSpreadM);break;
        case EFolkAct::Ask: case EFolkAct::Share: case EFolkAct::Give: Goal[S]=Disc(Key,Id,SpotSalt,L.SpotSpreadM);break;
        default: Goal[S]=Home(S);break; // resting, tending a child at home, or waiting for a need or an event
        }
    }
    for(int S=0;S<N;S++)if(Pass[S]==1)Goal[S]=Goal[V.Folk[S].Target]+Ring(Key,V.Folk[S].Life.Id,BesideSalt,L.BesideM);
    // Beside the provider, providers first when they are dependents themselves.
    for(int Round=0;Round<N;Round++){ // each round settles the dependents of settled providers
        bool Pending=false;
        for(int S=0;S<N;S++)if(Pass[S]==2){
            if(Pass[Provider[S]]==2){Pending=true;continue;}
            Goal[S]=Goal[Provider[S]]+Ring(Key,V.Folk[S].Life.Id,BesideSalt,L.BesideM);Pass[S]=0;
        }
        if(!Pending)break;
    }
    // Colour groups.
    Houses.Reset();
    if(Tint==EFolkTint::House){
        TMap<int32,int32> Count;
        for(const auto& F:V.Folk)if(F.Alive())Count.FindOrAdd(F.House)++;
        for(const auto& C:Count)Houses.Add({C.Key,C.Value});
        Houses.Sort([](const TPair<int32,int32>& A,const TPair<int32,int32>& B){return A.Value!=B.Value?A.Value>B.Value:A.Key<B.Key;});
        if(Houses.Num()>FFolkNearLaw::Tints-1)Houses.SetNum(FFolkNearLaw::Tints-1);
    }
    // Marks: one per living person. A person new to the view mid-visit appears beside the adult who feeds them.
    Marks.SetNum(N);
    Living=0;
    for(int S=0;S<N;S++){
        auto& K=Marks[S];
        const auto& F=V.Folk[S];
        if(!F.Alive()){K=FMark();continue;}
        ++Living;
        if(K.Id!=F.Life.Id){
            K=FMark();K.Id=F.Life.Id;
            const int16 P=Provider[S];
            K.At=!Start&&P>=0&&Marks[P].Id==V.Folk[P].Life.Id?Marks[P].At+Ring(Key,F.Life.Id,BesideSalt,L.BesideM):Goal[S];
        }
        K.Goal=Goal[S];
        K.Radius=float(L.AdultMarkerM*(M.Adult(F)?1.:L.ChildMarkerShare));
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
    using namespace Biosphere;
    const auto& L=FolkNearLaw;
    auto Hide=[&]{
        for(auto& C:FolkMarks)if(C)C->SetVisibility(false);
        for(auto& C:FolkPins)if(C)C->SetVisibility(false);
        if(FolkLamp)FolkLamp->SetVisibility(false);
        if(FolkNear)FolkNear->Drawn=0;
    };
    if(!FolkNear||!Folk||FolkCirclesOff||FolkVisit<0||InSystem||ActiveWorld<0||!Camera||FolkNear->Map!=Folk.Get()||FolkNear->Village!=FolkVisit||
       !Folk->Villages.IsValidIndex(FolkVisit)||!FApp::CanEverRender()){Hide();return;}
    auto& Near=*FolkNear;
    if(FolkMarks.IsEmpty()){
        auto* Drum=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
        auto* Ball=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
        auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        if(!Drum||!Ball||!Base){
            UE_LOG(LogTemp,Warning,TEXT("Folk circles: engine basic shapes missing; circles are off"));
            FolkCirclesOff=true;return;
        }
        // Lit by their own lamp only (lighting channel 1): the planet's materials are unlit and unaffected.
        auto Prepare=[&](UPrimitiveComponent* C){
            C->SetCastShadow(false);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCanEverAffectNavigation(false);
            C->SetMobility(EComponentMobility::Movable);
            C->LightingChannels.bChannel0=false;C->LightingChannels.bChannel1=true;
            C->RegisterComponent();
        };
        for(int G=0;G<FFolkNearLaw::Tints;G++){
            auto* C=NewObject<UInstancedStaticMeshComponent>(this);
            C->SetStaticMesh(Drum);
            auto* Ink=UMaterialInstanceDynamic::Create(Base,this);
            C->SetMaterial(0,Ink);FolkInks.Add(Ink);
            Prepare(C);FolkMarks.Add(C);
        }
        for(UStaticMesh* Mesh:{Drum,Ball}){
            auto* C=NewObject<UStaticMeshComponent>(this);
            C->SetStaticMesh(Mesh);
            auto* Ink=UMaterialInstanceDynamic::Create(Base,this);
            Ink->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(L.Pin));
            C->SetMaterial(0,Ink);
            Prepare(C);FolkPins.Add(C);
        }
        FolkLamp=NewObject<UDirectionalLightComponent>(this);
        FolkLamp->SetMobility(EComponentMobility::Movable);
        FolkLamp->SetIntensity(L.LampLux);FolkLamp->SetCastShadows(false);
        FolkLamp->LightingChannels.bChannel0=false;FolkLamp->LightingChannels.bChannel1=true;
        FolkLamp->RegisterComponent();
        FolkInkMode=-1;
    }
    if(FolkInkMode!=int(Near.Tint)){
        FolkInkMode=int(Near.Tint);
        for(int G=0;G<FFolkNearLaw::Tints;G++)FolkInks[G]->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(TintColour(Near.Tint,G)));
    }
    const auto& V=Folk->Villages[FolkVisit];
    auto& Ground=Near.Ground;
    bool Full=Near.Rebuilt||Near.Drawn==0||Near.Serial!=Near.Drawn+1;
    if(Ground.Key!=Near.Layout.Key||Ground.Radius!=Radius()||Ground.Heights.IsEmpty()){
        // Heights under the layout, sampled once per visit from the planet's own height field.
        const double T0=FPlatformTime::Seconds();
        Ground.Key=Near.Layout.Key;Ground.Radius=Radius();
        Ground.Up=V.Direction.GetSafeNormal();
        Ground.North=(FVector::UpVector-Ground.Up*Ground.Up.Z).GetSafeNormal();
        if(Ground.North.IsNearlyZero())Ground.North=FVector::ForwardVector;
        Ground.East=(Ground.Up^Ground.North).GetSafeNormal();
        Ground.Grid=FMath::Max(2,L.GroundGrid);Ground.Extent=Near.Layout.ExtentM;Ground.Cell=2.*Ground.Extent/(Ground.Grid-1);
        Ground.Heights.SetNumUninitialized(Ground.Grid*Ground.Grid);
        for(int J=0;J<Ground.Grid;J++)for(int I=0;I<Ground.Grid;I++){
            const FVector2D At(-Ground.Extent+I*Ground.Cell,-Ground.Extent+J*Ground.Cell);
            const FVector D=(Ground.Up+(Ground.East*At.X+Ground.North*At.Y)/Ground.Radius).GetSafeNormal();
            Ground.Heights[I+J*Ground.Grid]=float(FMath::Max(0.,Sample(D).SurfaceHeight()));
        }
        Ground.Origin=Ground.Point(FVector2D::ZeroVector,0.);
        UE_LOG(LogTemp,Display,TEXT("Folk circles ground village=%d samples=%d extent_m=%.0f ms=%.2f"),FolkVisit,Ground.Heights.Num(),Ground.Extent,(FPlatformTime::Seconds()-T0)*1000.);
        Full=true;
    }
    const FQuat Upright=FQuat::FindBetweenNormals(FVector::UpVector,Ground.Up);
    auto Placed=[&](const FFolkNear::FMark& K){
        const double Across=2.*K.Radius/100.; // engine cylinder: 100 units across and tall, pivot at its centre
        return FTransform(Upright,Ground.Point(K.At,L.MarkerLiftM+L.MarkerHeightM*.5)-Ground.Origin,FVector(Across,Across,L.MarkerHeightM/100.));
    };
    if(Full){
        TArray<FTransform> Per[FFolkNearLaw::Tints];
        for(auto& K:Near.Marks)if(K.Id){K.Instance=Per[K.Tint].Add(Placed(K));}
        for(int G=0;G<FFolkNearLaw::Tints;G++){FolkMarks[G]->ClearInstances();if(!Per[G].IsEmpty())FolkMarks[G]->AddInstances(Per[G],false,false,false);}
    }else if(!Near.Moved.IsEmpty()){
        bool Dirty[FFolkNearLaw::Tints]{};
        for(const int S:Near.Moved){
            const auto& K=Near.Marks[S];
            if(K.Id&&K.Instance>=0){FolkMarks[K.Tint]->UpdateInstanceTransform(K.Instance,Placed(K),false,false,true);Dirty[K.Tint]=true;}
        }
        for(int G=0;G<FFolkNearLaw::Tints;G++)if(Dirty[G])FolkMarks[G]->MarkRenderStateDirty();
    }
    Near.Drawn=Near.Serial;
    // Camera-relative placement, as for the terrain tiles: the components carry the village origin.
    const FTransform Frame(FQuat::Identity,(Ground.Origin-EyeMetres)*DrawScale,FVector(DrawScale));
    for(auto& C:FolkMarks){C->SetWorldTransform(Frame);C->SetVisibility(true);}
    const bool Chosen=Near.Marks.IsValidIndex(FolkPerson)&&Near.Marks[FolkPerson].Id&&V.Folk[FolkPerson].Alive()&&Near.Marks[FolkPerson].Id==V.Folk[FolkPerson].Life.Id;
    if(Chosen&&FolkPins.Num()==2){
        const auto& K=Near.Marks[FolkPerson];
        const double Top=L.MarkerLiftM+L.MarkerHeightM;
        const FVector Pole=Ground.Point(K.At,Top+L.PinHeightM*.5),Head=Ground.Point(K.At,Top+L.PinHeightM+L.PinHeadM);
        FolkPins[0]->SetWorldTransform(FTransform(Upright,(Pole-EyeMetres)*DrawScale,FVector(2.*L.PinRadiusM/100.,2.*L.PinRadiusM/100.,L.PinHeightM/100.)*DrawScale));
        FolkPins[1]->SetWorldTransform(FTransform(Upright,(Head-EyeMetres)*DrawScale,FVector(2.*L.PinHeadM/100.)*DrawScale));
    }
    for(auto& C:FolkPins)C->SetVisibility(Chosen);
    FolkLamp->SetWorldRotation(Camera->GetActorForwardVector().Rotation());
    FolkLamp->SetVisibility(true);
}
void AGenesis::DrawFolkNear(Illumination::FSheet& UI)
{
    using namespace Illumination;
    using namespace Biosphere;
    if(!FolkNear||!Folk||!Camera||FolkNear->Map!=Folk.Get()||FolkNear->Village!=FolkVisit||!Folk->Villages.IsValidIndex(FolkVisit))return;
    const auto& Near=*FolkNear;
    const auto& V=Folk->Villages[FolkVisit];
    const auto& L=FolkNearLaw;
    // The selected person, ringed on screen where their circle stands (close up only; the overview shows the village label).
    if(Altitude<=L.LabelAboveM&&Near.Marks.IsValidIndex(FolkPerson)&&Near.Marks[FolkPerson].Id&&V.Folk[FolkPerson].Alive()&&Near.Marks[FolkPerson].Id==V.Folk[FolkPerson].Life.Id&&Near.Ground.Heights.Num()){
        const auto& K=Near.Marks[FolkPerson];
        const auto Cam=Camera->GetActorQuat();
        const double Wpx=UI.W*UI.U,Hpx=UI.H*UI.U;
        const double F=.5*Wpx/FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView*.5));
        const auto P=Cam.UnrotateVector(Near.Ground.Point(K.At,L.MarkerLiftM)-EyeMetres);
        if(P.X>0){
            const float X=float(.5*Wpx+F*P.Y/P.X)/UI.U,Y=float(.5*Hpx-F*P.Z/P.X)/UI.U;
            const float R=FMath::Max(11.f,float(F*K.Radius/P.X/UI.U)*1.9f);
            UI.Arc(X,Y,R,0,360,Ink,5);UI.Arc(X,Y,R,0,360,Aqua,2.2f);
            const FString Tag=FString::Printf(TEXT("#%d"),K.Id);
            UI.Rect(X+R+6,Y-12,UI.Measure(Tag,15)+16,24,Ink);
            UI.Text(Tag,X+R+14,Y,15,Aqua);
        }
    }
    // Legend: what one circle is and what its colour shows, between the panels.
    const float Left=Theme.Margin+500+20,Right=UI.W-Theme.Margin-(FolkJournal?460:0)-20;
    const float Width=FMath::Min(400.f,Right-Left);
    if(Width<200)return;
    const float X=(Left+Right-Width)*.5f,Y=Theme.Margin;
    struct FItem{FColor Colour;FString Label;};
    TArray<FItem> Items;
    switch(Near.Tint){
    case EFolkTint::House:
        for(int G=0;G<Near.Houses.Num();G++)Items.Add({L.House[G],FString::Printf(TEXT("#%d  %d"),Near.Houses[G].Key,Near.Houses[G].Value)});
        Items.Add({L.House[FFolkNearLaw::Tints-1],TEXT("other houses")});
        break;
    case EFolkTint::Doing: for(int G=0;G<FFolkNearLaw::DoingKinds;G++)Items.Add({L.Doing[G],DoingNames[G]});break;
    case EFolkTint::Hunger: for(int G=0;G<FFolkNearLaw::HungerBands;G++)Items.Add({L.Hunger[G],HungerNames[G]});break;
    default: break;
    }
    constexpr float Pad=14,Row=22,Size=14,Swatch=12;
    // Lay the swatches out in rows that fit the card.
    TArray<TArray<int>> Rows;
    float Run=0;
    for(int I=0;I<Items.Num();I++){
        const float Need=Swatch+6+UI.Measure(Items[I].Label,Size)+14;
        if(Rows.IsEmpty()||Run+Need>Width-Pad*2){Rows.AddDefaulted();Run=0;}
        Rows.Last().Add(I);Run+=Need;
    }
    const float Height=Pad*2+Row*2+Rows.Num()*Row;
    UI.Card(X,Y,Width,Height,Aqua);
    UI.Text(FString::Printf(TEXT("%d circles, one per living person"),Near.Living),X+Pad,Y+Pad+Row*.5f,Size+1,Ivory,0,Width-Pad*2);
    UI.Text(FString::Printf(TEXT("Colour: %s    /    %s    /    marker %.0f m wide"),TintNames[int(Near.Tint)],Near.Night?TEXT("night, at home"):TEXT("day"),L.AdultMarkerM*2),
        X+Pad,Y+Pad+Row*1.5f,Size,Slate,0,Width-Pad*2);
    float At=Y+Pad+Row*2.5f;
    for(const auto& R:Rows){
        float Cx=X+Pad;
        for(const int I:R){
            UI.Rect(Cx-1,At-Swatch*.5f-1,Swatch+2,Swatch+2,Ivory); // rim, so the dark plain colour reads on the card
            UI.Rect(Cx,At-Swatch*.5f,Swatch,Swatch,FLinearColor::FromSRGBColor(Items[I].Colour));
            UI.Text(Items[I].Label,Cx+Swatch+6,At,Size,Ivory);
            Cx+=Swatch+6+UI.Measure(Items[I].Label,Size)+14;
        }
        At+=Row;
    }
}
