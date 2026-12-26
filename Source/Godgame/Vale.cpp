#include "Vale.h"
#include "ValeArt.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace Vale
{
namespace
{
constexpr int Wood(){return Matter::SubstanceIndex(&Matter::Wood);}
const TCHAR* NearIds[]={TEXT("none"),TEXT("site"),TEXT("shrine"),TEXT("school"),TEXT("field"),TEXT("tree"),TEXT("rock"),TEXT("hearth"),TEXT("home"),TEXT("meadow")};
static_assert(UE_ARRAY_COUNT(NearIds)==int(ENear::Meadow)+1);
double Flat(const FVector& A,FVector2D B){return FVector2D::Distance(FVector2D(A.X,A.Y),B);}
FVector2D XY(const FVector& A){return {A.X,A.Y};}
bool Load(FRules& R)
{
    FString Text;
    TSharedPtr<FJsonObject> Root;
    const TSharedPtr<FJsonObject>* Numbers=nullptr;
    auto Fail=[&](const FString& Why){R.Error=TEXT("land.json: ")+Why;return false;};
    if(!FFileHelper::LoadFileToString(Text,*(FPaths::ProjectContentDir()/TEXT("Seed/Land/land.json")))||
       !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root)return Fail(TEXT("missing or not JSON"));
    if(!Root->TryGetObjectField(TEXT("numbers"),Numbers))return Fail(TEXT("numbers: missing"));
#define X(Name) if(!(*Numbers)->TryGetNumberField(TEXT(#Name),R.Name)||!FMath::IsFinite(R.Name)||R.Name<0)return Fail(TEXT(#Name) TEXT(": needs a number"));
    VALE_NUMBERS(X)
#undef X
    if(R.DaySeconds<5||R.WoodPerTree<=0||R.StonePerRock<=0||R.ExtentM<80||R.DeadlyMps<=R.SafeMps)return Fail(TEXT("numbers: out of range"));
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    const auto& Works=FFolkRules::Shared().Works;
    if(!Root->TryGetArrayField(TEXT("drops"),List))return Fail(TEXT("drops: missing"));
    for(const auto& Value:*List){
        const auto Row=Value->AsObject();
        FDropRow D;FString Near,Call;
        if(!Row||!Row->TryGetStringField(TEXT("near"),Near)||!Row->TryGetStringField(TEXT("call"),Call)||!Row->TryGetNumberField(TEXT("reachM"),D.ReachM))return Fail(TEXT("drops: row"));
        for(int K=1;K<UE_ARRAY_COUNT(NearIds);K++)if(Near==NearIds[K])D.Near=ENear(K);
        D.Call=uint8(Works.Discipline(*Call));
        if(D.Near==ENear::None||(!D.Call&&Call!=TEXT("free")))return Fail(TEXT("drops: ")+Near+TEXT(" ")+Call);
        R.Drops.Add(D);
    }
    if(!Root->TryGetArrayField(TEXT("miracles"),List))return Fail(TEXT("miracles: missing"));
    static const TCHAR* Known[]={TEXT("rain"),TEXT("fire"),TEXT("heal"),TEXT("bolt"),TEXT("shield"),TEXT("plenty"),TEXT("meteor")};
    for(const auto& Value:*List){
        const auto Row=Value->AsObject();
        FMiracleRow M;
        const TArray<TSharedPtr<FJsonValue>>* Rgb=nullptr;
        if(!Row||!Row->TryGetStringField(TEXT("id"),M.Id)||!Row->TryGetStringField(TEXT("label"),M.Label)||!Row->TryGetNumberField(TEXT("cost"),M.Cost)||
           !Row->TryGetNumberField(TEXT("pour"),M.Pour)||!Row->TryGetNumberField(TEXT("radiusM"),M.RadiusM)||!Row->TryGetNumberField(TEXT("amount"),M.Amount)||
           !Row->TryGetArrayField(TEXT("colour"),Rgb)||Rgb->Num()!=3||M.Cost<0||M.Pour<0||M.RadiusM<=0)return Fail(TEXT("miracles: row ")+M.Id);
        bool Ok=false;
        for(const TCHAR* K:Known)Ok|=M.Id==K;
        if(!Ok)return Fail(TEXT("miracles: unknown ")+M.Id);
        M.Colour=FLinearColor((*Rgb)[0]->AsNumber(),(*Rgb)[1]->AsNumber(),(*Rgb)[2]->AsNumber());
        R.Miracles.Add(M);
    }
    return true;
}
}
const TCHAR* NearWord(ENear Near)
{
    static const TCHAR* Words[]={TEXT(""),TEXT("the building site"),TEXT("the shrine"),TEXT("the school"),TEXT("the field"),TEXT("the trees"),TEXT("the rocks"),TEXT("the hearth"),TEXT("a home"),TEXT("the meadow")};
    return Words[int(Near)];
}
const FRules& FRules::Shared()
{
    static const FRules R=[]{FRules N;N.Valid=Load(N);if(!N.Valid)UE_LOG(LogTemp,Error,TEXT("Land rules unavailable: %s"),*N.Error);return N;}();
    return R;
}
// ---- Ground ----
double FGround::Shape(double X,double Y) const
{
    const FVector2D O(double(Key%977)*3.1,double(Key/977%977)*2.7);
    auto N=[&](double S,double A){return double(FMath::PerlinNoise2D(FVector2D(X,Y)/S+O*A));};
    const double R=FMath::Sqrt(X*X+Y*Y);
    // A bowl open to the south: hills round the north, a bay below, the village on the shelf between.
    const double A=FMath::Atan2(Y,X);
    const double Wild=N(74,.13)*13+N(31,.37)*5+N(12,.71)*1.3;
    const double Hills=Rise<double>(62.,150.,R+N(48,.29)*22)*(Rise<double>(-.55,.35,FMath::Sin(A)));
    double H=5.2+Wild*Rise<double>(34.,96.,R)+Hills*(24+20*FMath::Abs(N(58,.53)))+N(18,.9)*.45;
    // The bay, with a shore that wanders.
    const double Coast=-62+N(52,.17)*30+13*FMath::Cos(X*.021+double(Key%7));
    H=FMath::Lerp(H,FMath::Max(-14.,(Y-Coast)*.16+.4),Rise<double>(-22.,22.,Coast+18-Y));
    // The land ends in sea on every side but the hills.
    const double Edge=FMath::Max(FMath::Abs(X),-Y);
    H=FMath::Lerp(H,-12.,Rise<double>(Extent-34.,Extent-6.,Edge));
    return H;
}
void FGround::Lay(uint32 InKey,EZone InZone,double InExtent)
{
    Key=InKey;Zone=InZone;Extent=InExtent;Cell=2*Extent/Cells;
    Heights.SetNumUninitialized((Cells+1)*(Cells+1));
    for(int J=0;J<=Cells;J++)for(int I=0;I<=Cells;I++)Heights[J*(Cells+1)+I]=float(Shape(I*Cell-Extent,J*Cell-Extent));
}
double FGround::Height(double X,double Y) const
{
    const double U=FMath::Clamp((X+Extent)/Cell,0.,Cells-.0001),W=FMath::Clamp((Y+Extent)/Cell,0.,Cells-.0001);
    const int I=int(U),J=int(W);
    const double A=U-I,B=W-J;
    const float* H=&Heights[J*(Cells+1)+I];
    return FMath::Lerp(FMath::Lerp(double(H[0]),double(H[1]),A),FMath::Lerp(double(H[Cells+1]),double(H[Cells+2]),A),B);
}
FVector FGround::Normal(double X,double Y) const
{
    const double D=Cell;
    return FVector(Height(X-D,Y)-Height(X+D,Y),Height(X,Y-D)-Height(X,Y+D),2*D).GetSafeNormal();
}
bool FGround::Hit(const FVector& O,const FVector& D,FVector& Out) const
{
    // March the ray, then halve the last step; the sea stops it at zero.
    double Last=0;
    for(double T=0;T<1400;T+=FMath::Clamp(T*.012,.6,6.)){
        const FVector P=O+D*T;
        if(P.Z<=FMath::Max(0.,Height(P.X,P.Y))){
            double Lo=Last,Hi=T;
            for(int K=0;K<16;K++){
                const double M=(Lo+Hi)*.5;
                const FVector Q=O+D*M;
                if(Q.Z<=FMath::Max(0.,Height(Q.X,Q.Y)))Hi=M;else Lo=M;
            }
            Out=O+D*Hi;Out.Z=FMath::Max(0.,Height(Out.X,Out.Y));
            return true;
        }
        Last=T;
    }
    return false;
}
// ---- The land ----
bool FVale::Open(FFolkMap& InMap,int InVillage)
{
    const auto& R=FRules::Shared();
    if(!R.Valid||!InMap.Catalogue().Valid||!InMap.Villages.IsValidIndex(InVillage))return false;
    Map=&InMap;Village=InVillage;
    auto& S=V();
    Dice=FRandomStream(int32(S.Key^0x56414c45u));
    Ground.Lay(S.Key,S.Zone,R.ExtentM);
    Map->Reckon(S);
    Lay();
    Paint.Init(FColor(0,0,0,0),Splat*Splat);
    Shown.SetNumZeroed(S.Works.Num());
    for(int I=0;I<Shown.Num();I++)Shown[I]=float(WorkShare(I));
    Reconcile(true);
    PaintRoads();
    Walks();
    People.Reset();
    MovePeople(0);
    for(int I=0;I<People.Num();I++){
        auto& P=People[I];
        if(!P.Id)continue;
        const FVector2D H=HomeOf(I)+FVector2D(Dice.FRandRange(-4,4),Dice.FRandRange(-4,4));
        P.P=Ground.At(H.X,H.Y);
    }
    SeenDay=Map->Day;
    Hand.P=Ground.At(0,0,8);Hand.Point=Ground.At(0,0);
    return true;
}
void FVale::Lay()
{
    // Where trees, rocks and huts may stand: drawn once from the village's key. How many stand follows the stocks.
    const auto& R=FRules::Shared();
    FRandomStream D(int32(V().Key*0x9e3779b9u));
    Trees.Reset();Rocks.Reset();Huts.Reset();
    auto Free=[&](FVector2D P,double Gap){
        for(const auto& T:Trees)if(FVector2D::DistSquared(T.At,P)<Gap*Gap)return false;
        for(const auto& K:Rocks)if(FVector2D::DistSquared(K.At,P)<Gap*Gap*2)return false;
        for(const auto& H:Huts)if(FVector2D::DistSquared(H.At,P)<36)return false;
        return true;
    };
    const double E=R.ExtentM-10;
    // Huts in loose rings round the hearth, doors toward it.
    for(int K=0;K<4000&&Huts.Num()<64;K++){
        const double A=D.FRand()*2*PI,Q=17+Huts.Num()*.62+D.FRand()*9;
        const FVector2D P(FMath::Cos(A)*Q,FMath::Sin(A)*Q);
        if(!Ground.Dry(P.X,P.Y)||Ground.Normal(P.X,P.Y).Z<.93||FVector2D::Distance(P,Store())<12)continue;
        bool Ok=true;
        for(const auto& H:Huts)Ok&=FVector2D::Distance(H.At,P)>6.6;
        if(Ok)Huts.Add({P,float(FMath::RadiansToDegrees(A)+180+D.FRandRange(-14,14)),0,false});
    }
    for(int K=0;K<9000&&Rocks.Num()<70;K++){
        const FVector2D P(D.FRandRange(-E,E),D.FRandRange(-E,E));
        const double Q=P.Size();
        if(Q<46||!Ground.Dry(P.X,P.Y)||!Free(P,3.2)||FMath::PerlinNoise2D(P/26+FVector2D(V().Key%91,3))<.05)continue;
        Rocks.Add({P,float(D.FRandRange(.75f,1.7f)),float(D.FRandRange(0.f,360.f)),0,0,false});
    }
    // Woods: clumps by noise, a few lone trees in the village.
    for(int K=0;K<60000&&Trees.Num()<420;K++){
        const FVector2D P(D.FRandRange(-E,E),D.FRandRange(-E,E));
        const double Q=P.Size();
        if(Q>R.WoodsWithinM)continue;
        const double Clump=FMath::PerlinNoise2D(P/34+FVector2D(7,V().Key%83));
        if(Q<24||!Ground.Dry(P.X,P.Y)||Ground.Height(P.X,P.Y)<1.7||Ground.Normal(P.X,P.Y).Z<.72)continue;
        if(D.FRand()>(Clump>.12?1.:Clump>-.05?.18:.02)*Rise<double>(24.,58.,Q)+.004||!Free(P,2.7))continue;
        Trees.Add({P,float(D.FRandRange(.72f,1.35f)),float(D.FRandRange(0.f,360.f)),0,uint8(D.RandRange(0,2)),false});
    }
    // Felling works outward from the village, but unevenly: each tree is worth its walk and its own luck, so groves stay near.
    auto Turn=[](const FTree& T){return T.At.Size()+T.Turn*.22;};
    Trees.Sort([&](const FTree& A,const FTree& B){return Turn(A)<Turn(B);});
    ShoreAt=FVector2D(0,-60);
    for(double Y=-20;Y>-R.ExtentM;Y-=1)if(Ground.Height(0,Y)<.4){ShoreAt=FVector2D(0,Y);break;}
}
double FVale::WorkShare(int I) const
{
    const auto& W=V().Works[I];
    if(!W.Stands())return 0;
    if(W.Done)return 1;
    const auto& Row=Folk().Works.Rows[W.Kind];
    return FMath::Min(.98,.5*(W.Wood+W.Stone)/(Row.Wood+Row.Stone)+.5*W.Labour/Row.Labour);
}
int FVale::WorkAt(FVector2D At,double Slack) const
{
    int Best=-1;double Q=0;
    for(int I=0;I<V().Works.Num();I++){
        const auto& W=V().Works[I];
        if(!W.Stands())continue;
        const double D=FVector2D::Distance(At,FVector2D(W.X,W.Y))-Folk().Works.Rows[W.Kind].RadiusM-Slack;
        if(D<=0&&(Best<0||D<Q)){Best=I;Q=D;}
    }
    return Best;
}
void FVale::Reconcile(bool Now)
{
    const auto& R=FRules::Shared();
    auto& S=V();
    auto Covered=[&](FVector2D P,double Gap){
        if(WorkAt(P,Gap)>=0)return true;
        for(const auto& Q:S.Roads)if(Q.Off(P.X,P.Y)<R.RoadWidthM*.5+Gap)return true;
        return false;
    };
    // Trees: one stands for every WoodPerTree samples of the land's wood.
    {
        const int Want=FMath::Min(Trees.Num(),FMath::CeilToInt(S.Ground[Wood()]/R.WoodPerTree-.01));
        int Stand=0;
        for(auto& T:Trees){if(T.Stands&&Covered(T.At,1)&&WorkAt(T.At,1)>=0){T.Stands=false;}Stand+=T.Stands;}
        for(int K=0;K<Trees.Num()&&Stand>Want;K++)if(Trees[K].Stands){ // the near edge goes first
            Trees[K].Stands=false;Stand--;
            if(!Now)Flash(EFlash::Leaves,Ground.At(Trees[K].At.X,Trees[K].At.Y,2),1);
        }
        for(int K=Trees.Num()-1;K>=0&&Stand<Want;K--)if(!Trees[K].Stands&&!Covered(Trees[K].At,1.5)){Trees[K].Stands=true;Trees[K].Grown=Now?1.f:0.f;Stand++;}
    }
    // Rocks: a boulder for every StonePerRock samples of each mineral.
    {
        int Want[Matter::SubstanceCount]{},Have[Matter::SubstanceCount]{};
        for(int I=0;I<Matter::SubstanceCount;I++)if(FFolkWorks::Bin(I)==1)Want[I]=FMath::CeilToInt(S.Ground[I]/R.StonePerRock-.01);
        for(auto& K:Rocks)if(K.Stands){if(Have[K.Substance]>=Want[K.Substance]||WorkAt(K.At,1)>=0)K.Stands=false;else Have[K.Substance]++;}
        for(int I=0;I<Matter::SubstanceCount;I++)for(int K=0;K<Rocks.Num()&&Have[I]<Want[I];K++){
            auto& Q=Rocks[(K*7+I*5)%Rocks.Num()];
            if(Q.Stands||Covered(Q.At,2))continue;
            Q.Stands=true;Q.Substance=uint8(I);Q.Grown=Now?1.f:0.f;Have[I]++;
        }
    }
    // Huts: the beds people made for themselves, three to a hut; what the great works hold is not theirs.
    {
        double Beds=S.Beds;
        for(const auto& W:S.Works)if(W.Done&&W.Stands()&&Folk().Works.Rows[W.Kind].Effect==EWorkEffect::Beds)Beds-=Folk().Works.Rows[W.Kind].Amount;
        const int Want=FMath::Clamp(FMath::CeilToInt(Beds/FolkLaw.HutBeds),0,Huts.Num());
        int Stand=0;
        for(auto& H:Huts){if(H.Stands&&WorkAt(H.At,2.5)>=0)H.Stands=false;Stand+=H.Stands;}
        for(int K=Huts.Num()-1;K>=0&&Stand>Want;K--)if(Huts[K].Stands){Huts[K].Stands=false;Stand--;}
        for(int K=0;K<Huts.Num()&&Stand<Want;K++)if(!Huts[K].Stands&&!Covered(Huts[K].At,3)){Huts[K].Stands=true;Huts[K].Grown=Now?1.f:0.f;Stand++;}
    }
    // Heaps left about are the first goods used.
    for(int I=Piles.Num()-1;I>=0;I--){
        auto& P=Piles[I];
        double Held=P.What==FGodAct::Food?S.Granary:S.Goods[P.What];
        for(int K=0;K<I;K++)if(Piles[K].What==P.What)Held-=Piles[K].Amount;
        P.Amount=FMath::Min(P.Amount,Held);
        if(P.Amount<.5||WorkAt(P.At)>=0)Piles.RemoveAt(I);
    }
    if(Shown.Num()<S.Works.Num())Shown.SetNumZeroed(S.Works.Num());
    if(SeenWorks!=S.Works.Num()||SeenRoads!=S.Roads.Num()){WalksStale=true;PaintRoads();SeenWorks=S.Works.Num();SeenRoads=S.Roads.Num();}
}
void FVale::Brush(FVector2D At,double Radius,int Channel,double Amount,double Most)
{
    const double Px=2*Ground.Extent/Splat;
    const int I0=FMath::Max(0,int((At.X-Radius+Ground.Extent)/Px)),I1=FMath::Min(Splat-1,int((At.X+Radius+Ground.Extent)/Px)+1);
    const int J0=FMath::Max(0,int((At.Y-Radius+Ground.Extent)/Px)),J1=FMath::Min(Splat-1,int((At.Y+Radius+Ground.Extent)/Px)+1);
    for(int J=J0;J<=J1;J++)for(int I=I0;I<=I1;I++){
        const double D=FVector2D::Distance(At,FVector2D((I+.5)*Px-Ground.Extent,(J+.5)*Px-Ground.Extent));
        const double F=FMath::Clamp(1.4*(1.-D/(Radius+Px*.5)),0.,1.);
        if(F<=0)continue;
        FColor& C=Paint[J*Splat+I];
        uint8& B=Channel==0?C.R:Channel==1?C.G:Channel==2?C.B:C.A;
        // A brush only adds up to its own strength, so holding it still does not burn through; a negative one wipes.
        if(Amount>0&&B>=Most*255)continue;
        const double Next=FMath::Min(B+Amount*F*255,Amount>0?Most*255:255.);
        B=uint8(FMath::Clamp(FMath::RoundToInt(Next),0,255));
    }
    PaintDirty=true;
}
float FVale::PaintAt(FVector2D At,int Channel) const
{
    const double Px=2*Ground.Extent/Splat;
    const int I=FMath::Clamp(int((At.X+Ground.Extent)/Px),0,Splat-1),J=FMath::Clamp(int((At.Y+Ground.Extent)/Px),0,Splat-1);
    const FColor& C=Paint[J*Splat+I];
    return (Channel==0?C.R:Channel==1?C.G:Channel==2?C.B:C.A)/255.f;
}
void FVale::PaintRoads()
{
    const auto& R=FRules::Shared();
    for(const auto& Q:V().Roads){
        const FVector2D A(Q.X,Q.Y),B(Q.X2,Q.Y2);
        const int N=FMath::Max(1,FMath::CeilToInt(FVector2D::Distance(A,B)/1.1));
        for(int K=0;K<=N;K++)Brush(FMath::Lerp(A,B,double(K)/N),R.RoadWidthM*.72,0,1);
    }
    for(auto& C:Paint)C.A=0;
    for(const auto& W:V().Works)if(W.Stands()){
        const auto& Row=Folk().Works.Rows[W.Kind];
        if(Row.Effect==EWorkEffect::Field)Brush({W.X,W.Y},Row.RadiusM,3,1);
        else Brush({W.X,W.Y},Row.RadiusM*.9,0,.55,.7);
    }
    Brush({0,0},9,0,.9,.75);Brush(Store(),6,0,.8,.75);
}
// ---- Walking: a coarse grid, roads cheap, buildings and water closed; A* over it (Hart, Nilsson and Raphael, 1968). ----
void FVale::Walks()
{
    const auto& R=FRules::Shared();
    const double C=2*Ground.Extent/WalkCells;
    Cost.SetNumUninitialized(WalkCells*WalkCells);
    for(int J=0;J<WalkCells;J++)for(int I=0;I<WalkCells;I++){
        const FVector2D P((I+.5)*C-Ground.Extent,(J+.5)*C-Ground.Extent);
        uint8 K=20;
        if(!Ground.Dry(P.X,P.Y))K=0;
        else{
            K=uint8(FMath::Clamp(20+60*(1-Ground.Normal(P.X,P.Y).Z)*3,20.,120.));
            for(const auto& Q:V().Roads)if(Q.Off(P.X,P.Y)<C*.62){K=uint8(20/R.RoadGain*.7);break;}
            const int W=WorkAt(P,-1.2);
            if(W>=0&&Folk().Works.Rows[V().Works[W].Kind].Effect!=EWorkEffect::Field)K=0;
        }
        Cost[J*WalkCells+I]=K;
    }
    WalksStale=false;
}
bool FVale::Path(FVector2D From,FVector2D To,TArray<FVector2D>& Out)
{
    Out.Reset();
    const double C=2*Ground.Extent/WalkCells;
    auto CellOf=[&](FVector2D P){return FIntPoint(FMath::Clamp(int((P.X+Ground.Extent)/C),0,WalkCells-1),FMath::Clamp(int((P.Y+Ground.Extent)/C),0,WalkCells-1));};
    const FIntPoint A=CellOf(From),B=CellOf(To);
    if(A==B){Out.Add(To);return true;}
    static thread_local TArray<float> G;static thread_local TArray<int16> Back;
    G.Init(1.e9f,WalkCells*WalkCells);Back.Init(-1,WalkCells*WalkCells);
    struct FNode{float F;int I;bool operator<(const FNode& O) const{return F<O.F;}};
    TArray<FNode> Heap;
    const int Goal=B.Y*WalkCells+B.X,Start=A.Y*WalkCells+A.X;
    auto Guess=[&](int I){return float(FVector2D::Distance(FVector2D(I%WalkCells,I/WalkCells),FVector2D(B))*7);};
    G[Start]=0;Heap.HeapPush({Guess(Start),Start});
    int Steps=0;
    while(!Heap.IsEmpty()&&Steps++<5000){
        FNode N;Heap.HeapPop(N,EAllowShrinking::No);
        if(N.I==Goal)break;
        if(N.F>G[N.I]+Guess(N.I)+.01f)continue;
        const int X=N.I%WalkCells,Y=N.I/WalkCells;
        for(int Dy=-1;Dy<=1;Dy++)for(int Dx=-1;Dx<=1;Dx++){
            if((!Dx&&!Dy)||X+Dx<0||Y+Dy<0||X+Dx>=WalkCells||Y+Dy>=WalkCells)continue;
            const int M=(Y+Dy)*WalkCells+X+Dx;
            const int K=Cost[M]?Cost[M]:M==Goal||N.I==Start?60:0;
            if(!K)continue;
            const float Q=G[N.I]+K*(Dx&&Dy?1.414f:1.f);
            if(Q<G[M]){G[M]=Q;Back[M]=int16(N.I);Heap.HeapPush({Q+Guess(M),M});}
        }
    }
    if(Back[Goal]<0){Out.Add(To);return false;}
    TArray<int,TInlineAllocator<128>> Cells;
    for(int I=Goal;I>=0&&I!=Start;I=Back[I])Cells.Add(I);
    // Every other corner is enough; the walker rounds them.
    for(int K=Cells.Num()-1;K>0;K-=2)Out.Add({(Cells[K]%WalkCells+.5)*C-Ground.Extent,(Cells[K]/WalkCells+.5)*C-Ground.Extent});
    Out.Add(To);
    return true;
}
// ---- Time ----
bool FVale::Night() const{const auto& R=FRules::Shared();return Part>=R.NightFrom||Part<R.Dawn*.5;}
double FVale::Hour() const
{
    // Day keeps most of the clock: sunrise at 6 falls on Dawn, sunset at 19 just past NightFrom.
    const auto& R=FRules::Shared();
    const double Set=R.NightFrom+.02;
    if(Part<R.Dawn)return 4.5+1.5*Part/R.Dawn;
    if(Part<Set)return 6+13*(Part-R.Dawn)/(Set-R.Dawn);
    return FMath::Fmod(19+9.5*(Part-Set)/(1-Set),24.);
}
double FVale::Grace() const
{
    const int32 God=TieTarget(ETieTarget::God,1);
    double Sum=0;
    for(const auto& T:V().Ties)if(T.Target==God)Sum+=T.Strength;
    return V().Living?FMath::Clamp(Sum/V().Living/350.,-1.,1.):0.;
}
int FVale::SlotOf(int32 Id) const
{
    if(Id)for(int I=0;I<V().Folk.Num();I++)if(V().Folk[I].Alive()&&V().Folk[I].Life.Id==Id)return I;
    return INDEX_NONE;
}
int FVale::CountCalled(int Calling) const{int N=0;for(const auto& F:V().Folk)N+=F.Alive()&&F.Calling==Calling;return N;}
int FVale::CountDoing(EFolkAct Act) const{int N=0;for(const auto& F:V().Folk)N+=F.Alive()&&F.Days&&F.Option!=255&&Folk().Act[F.Option]==Act;return N;}
void FVale::Flash(EFlash Kind,const FVector& P,float Size,FLinearColor Tint)
{
    if(Flashes.Num()>=160)Flashes.RemoveAt(0,EAllowShrinking::No);
    Flashes.Add({Kind,P,0,Size,Tint});
}
bool FVale::Do(EFolkGift Gift,double Amount,int32 Who,uint8 What,FVector2D A,FVector2D B)
{
    FGodAct Act;
    const int Row=Folk().Gift(Gift);
    if(Row<0)return false;
    Act.Village=Village;Act.Act=uint8(Row);Act.Amount=Amount;Act.Who=Who;Act.What=What;
    Act.X=float(A.X);Act.Y=float(A.Y);Act.X2=float(B.X);Act.Y2=float(B.Y);
    return Map->Give(Act);
}
void FVale::Step(double Dt,const FHandInput& In)
{
    if(!Map)return;
    const auto& R=FRules::Shared();
    Dt=FMath::Clamp(Dt,0.,.1);
    Seconds+=Dt;
    NoticeFor=FMath::Max(0.f,NoticeFor-float(Dt));
    // The village's day is the far simulation's: at each dawn it lives one, and the land shows the day it chose.
    Part+=Dt*Speed/R.DaySeconds;
    while(Part>=1){Part-=1;Map->Advance(Map->Day+1);}
    if(SeenDay!=Map->Day){
        SeenDay=Map->Day;Reconcile(false);
        for(auto& P:People)if(P.Pose==EPose::Walk||P.Pose==EPose::Work)P.Seeks=true;
    }
    if(WalksStale)Walks();
    const double T=Dt*FMath::Min(Speed,4.);
    MovePeople(T);
    MoveHand(Dt,In);
    MoveBodies(T);
    Burn(T);
    for(int I=0;I<Shown.Num();I++){
        // The eye sees a day's building go up over the day; what the hand pours goes up as it is poured.
        const double Want=WorkShare(I);
        const double Rate=Hand.Pouring&&Hand.Site==I?1.5:Want>=1&&Shown[I]>.8?.5:R.RevealPerSecond;
        const float Was=Shown[I];
        Shown[I]=float(Want<Was?FMath::Max(Want,Was-Dt*.8):FMath::Min(Want,Was+T*Rate));
        if(Was<1&&Shown[I]>=1&&V().Works[I].Stands()){
            const auto& W=V().Works[I];
            Flash(EFlash::Raised,Ground.At(W.X,W.Y),float(Folk().Works.Rows[W.Kind].RadiusM));
            Say(Folk().Works.Rows[W.Kind].Label+TEXT(" finished"));
        }
    }
    const float Grow=float(Dt/R.GrowSeconds);
    for(auto& A:Trees)A.Grown=FMath::Clamp(A.Grown+(A.Stands?Grow:-Grow*5),0.f,1.f);
    for(auto& A:Rocks)A.Grown=FMath::Clamp(A.Grown+(A.Stands?Grow*3:-Grow*5),0.f,1.f);
    for(auto& A:Huts)A.Grown=FMath::Clamp(A.Grown+(A.Stands?Grow:-Grow*3),0.f,1.f);
    for(int I=Flashes.Num()-1;I>=0;I--){Flashes[I].Age+=float(Dt);if(Flashes[I].Age>(Flashes[I].Kind==EFlash::Bolt?.5f:Flashes[I].Kind==EFlash::Crater?3.f:1.8f))Flashes.RemoveAt(I,EAllowShrinking::No);}
    for(int I=Domes.Num()-1;I>=0;I--)if((Domes[I].Left-=float(Dt))<=0)Domes.RemoveAt(I);
    for(int I=Rains.Num()-1;I>=0;I--)if((Rains[I].Left-=float(Dt))<=0)Rains.RemoveAt(I);
    // Trodden grass comes back, slowly; drawn roads stay.
    WearDebt+=T*R.PathHeal*255;
    if(WearDebt>=4){
        const int Off=int(WearDebt);WearDebt-=Off;
        for(auto& C:Paint){C.R=uint8(FMath::Max(0,C.R-Off));C.G=uint8(FMath::Max(0,C.G-Off/2));}
        PaintRoads();
    }
}
// ---- People ----
FVector2D FVale::HomeOf(int Slot) const
{
    // A finished house takes its share of households first, then the huts.
    const auto& S=V();
    const int Holder=Map->HouseholdOf(S,Slot);
    const uint32 H=FolkMix(uint32(S.Folk.IsValidIndex(Holder)?S.Folk[Holder].Life.Id:Slot));
    TArray<FVector2D,TInlineAllocator<64>> Doors;
    for(int I=0;I<S.Works.Num();I++){
        const auto& W=S.Works[I];
        if(W.Done&&W.Stands()&&Folk().Works.Rows[W.Kind].Effect==EWorkEffect::Beds)for(int K=0;K<3;K++)Doors.Add({W.X+4.6*FMath::Cos(K*2.1+W.Turn),W.Y+4.6*FMath::Sin(K*2.1+W.Turn)});
    }
    for(const auto& Q:Huts)if(Q.Stands)Doors.Add(Q.At-Q.At.GetSafeNormal()*2.6);
    return Doors.IsEmpty()?FVector2D(3,3):Doors[H%Doors.Num()];
}
FVector2D FVale::ErrandGoal(int Slot,bool& Outward)
{
    const auto& S=V();
    const auto& F=S.Folk[Slot];
    auto& P=People[Slot];
    const FVector2D At=XY(P.P),Home=HomeOf(Slot);
    auto Ring=[&](FVector2D C,double Q){const double A=Dice.FRand()*2*PI;return C+FVector2D(FMath::Cos(A),FMath::Sin(A))*Q;};
    Outward=true;
    const auto Act=F.Days&&F.Option!=255?Folk().Act[F.Option]:EFolkAct::None;
    const bool Back=P.Leg&1;
    P.Load=0;
    if(Night()&&Act!=EFolkAct::Worship){Outward=false;return Ring(Home,1.2);}
    auto Nearest=[&](auto& List,auto Fits){
        // One of the nearest few, so a crew spreads along a wood's edge.
        int Best=-1;double Q=1e9;
        for(int I=0;I<List.Num();I++)if(Fits(List[I])){
            const double D=FVector2D::Distance(List[I].At,Home)*(.7+.6*((FolkMix(uint32(I)*31u+uint32(F.Life.Id)))%100)/100.);
            if(D<Q){Q=D;Best=I;}
        }
        return Best;
    };
    switch(Act){
    case EFolkAct::Forage:{
        if(Back){P.Load=3;Outward=false;return Dice.FRand()<.5?Ring(Home,1.5):Ring(Store(),4);}
        TArray<int,TInlineAllocator<16>> Fields;
        for(int I=0;I<S.Works.Num();I++)if(S.Works[I].Done&&S.Works[I].Stands()&&Folk().Works.Rows[S.Works[I].Kind].Effect==EWorkEffect::Field)Fields.Add(I);
        if(!Fields.IsEmpty()&&Dice.FRand()<.75){
            const auto& W=S.Works[Fields[F.Life.Id%Fields.Num()]];
            return FVector2D(W.X,W.Y)+FVector2D(Dice.FRandRange(-8,8),Dice.FRandRange(-8,8));
        }
        for(int K=0;K<8;K++){const FVector2D G=Ring({0,0},Dice.FRandRange(34,78));if(Ground.Dry(G.X,G.Y))return G;}
        return Ring(Home,8);
    }
    case EFolkAct::Gather: case EFolkAct::Build:{
        const bool Timber=Act==EFolkAct::Build?F.Subject==Wood():F.Subject==Wood();
        if(Back){P.Load=Timber?1:FFolkWorks::Bin(F.Subject)==1?2:3;Outward=false;return Act==EFolkAct::Build?Ring(Home,2):Ring(Store(),4.2);}
        const int I=Timber?Nearest(Trees,[](const FTree& T){return T.Stands;}):Nearest(Rocks,[&](const FRock& K){return K.Stands&&K.Substance==F.Subject;});
        if(I>=0)return Ring(Timber?Trees[I].At:Rocks[I].At,1.7);
        return Ring({0,0},50);
    }
    case EFolkAct::Works:
        if(S.Works.IsValidIndex(F.Subject)&&S.Works[F.Subject].Stands()){
            const auto& W=S.Works[F.Subject];
            const double Q=Folk().Works.Rows[W.Kind].RadiusM;
            if(P.Leg%3==2&&!W.Done){Outward=false;return Ring(Store(),4);} // back for another load
            if(P.Leg%3==0)P.Load=FFolkWorks::Bin(Wood())==0&&W.Wood<Folk().Works.Rows[W.Kind].Wood?1:2;
            return Ring({W.X,W.Y},Q*(.85+.2*Dice.FRand()));
        }
        break;
    case EFolkAct::Worship:
        for(const auto& W:S.Works)if(W.Done&&W.Stands()&&Folk().Works.Rows[W.Kind].Effect==EWorkEffect::Altar){
            const double A=(F.Life.Id%24)*2*PI/24+(F.Life.Id/24%2)*.13;
            return FVector2D(W.X,W.Y)+FVector2D(FMath::Cos(A),FMath::Sin(A))*(6.4+1.5*(F.Life.Id/24%3));
        }
        break;
    case EFolkAct::Teach: case EFolkAct::Learn: case EFolkAct::Court: case EFolkAct::Visit: case EFolkAct::Raise:
        for(const auto& W:S.Works)if((Act==EFolkAct::Teach||Act==EFolkAct::Learn)&&W.Done&&W.Stands()&&Folk().Works.Rows[W.Kind].Effect==EWorkEffect::Learn)
            return Ring({W.X,W.Y},Folk().Works.Rows[W.Kind].RadiusM+1);
        if(People.IsValidIndex(F.Target)&&People[F.Target].Id&&Act!=EFolkAct::Raise)return Ring(HomeOf(FMath::Min<int>(Slot,F.Target)),2.4);
        return Ring(Home,2.5+Dice.FRand()*5);
    case EFolkAct::Explore: for(int K=0;K<8;K++){const FVector2D G=Ring({0,0},Dice.FRandRange(80,140));if(Ground.Dry(G.X,G.Y))return G;}break;
    case EFolkAct::Study: return Ring(Store(),5.5);
    case EFolkAct::Make: return Ring(Home,2.2);
    case EFolkAct::Rest: Outward=false;return Dice.FRand()<.6?Ring(Home,2):Ring({0,0},7);
    default: break;
    }
    return Back?Ring({0,0},5+Dice.FRand()*9):Ring(Home,3+Dice.FRand()*5);
}
void FVale::MovePeople(double Dt)
{
    const auto& R=FRules::Shared();
    auto& S=V();
    if(People.Num()<S.Folk.Num())People.SetNum(S.Folk.Num());
    PathsLeft=Dt>0?14:0;
    const bool Dark=Night();
    for(int I=0;I<People.Num();I++){
        auto& P=People[I];
        const auto* F=S.Folk.IsValidIndex(I)&&S.Folk[I].Alive()?&S.Folk[I]:nullptr;
        if(!F){
            if(P.Id&&Dt>0)Flash(EFlash::Heart,P.P+FVector(0,0,1),1,FLinearColor(.8f,.85f,1));
            P=FPerson{};continue;
        }
        if(P.Id!=F->Life.Id){
            // Newly here: a child starts at home.
            P=FPerson{};P.Id=F->Life.Id;
            const FVector2D H=HomeOf(I);P.P=Ground.At(H.X,H.Y);
            P.Bob=float(F->Life.Id%628)*.01f;P.Dwell=Dice.FRand()*4;
        }
        P.Size=float(FMath::Lerp(.52,1.,FMath::Clamp(double(Map->BodyAge(*F))/Map->Years(FolkLaw.AdultYears),0.,1.)));
        P.Glow=FMath::Max(0.f,P.Glow-float(Dt)*.7f);
        P.Bob+=float(Dt);
        if(P.Pose==EPose::Held||P.Pose==EPose::Flying||Dt<=0)continue;
        if(P.Pose==EPose::Down){
            if((P.Dwell-=float(Dt))<=0){P.Pose=EPose::Walk;P.Seeks=true;}
            continue;
        }
        P.Fear=FMath::Max(0.f,P.Fear-float(Dt));
        if(P.Pose==EPose::Work||P.Dwell>0){
            P.Dwell-=float(Dt);
            if(P.Dwell>0&&P.Fear<=0)continue;
            P.Pose=EPose::Walk;P.Leg++;P.Seeks=true;
        }
        if(P.Seeks&&PathsLeft>0){
            bool Out=true;
            if(P.Fear<=0)P.Goal=ErrandGoal(I,Out);
            Path(XY(P.P),P.Goal,P.Way);
            P.Seeks=false;PathsLeft--;
        }
        if(P.Way.IsEmpty())continue;
        const FVector2D At=XY(P.P);
        FVector2D To=P.Way[0]-At;
        double Left=To.Size();
        while(P.Way.Num()>1&&Left<1.6){P.Way.RemoveAt(0);To=P.Way[0]-At;Left=To.Size();}
        const float Trod=PaintAt(At,0);
        const double Mps=(P.Fear>0?R.FleeMps:R.WalkMps*(P.Size<.8f?1.15:1.)*(P.Load?.86:1.)*(Dark?1.25:1.))*(1+(R.RoadGain-1)*FMath::Clamp(Trod*1.4-.3,0.,1.));
        FVector2D Want=Left>.01?To/Left*Mps:FVector2D::ZeroVector;
        const FVector2D Vel=FMath::Lerp(XY(P.V),Want,FMath::Clamp(Dt*6,0.,1.));
        P.V=FVector(Vel.X,Vel.Y,0);
        FVector2D Next=At+Vel*Dt;
        if(!Ground.Dry(Next.X,Next.Y)&&Ground.Dry(At.X,At.Y)){Next=At;P.Seeks=true;}
        P.P=Ground.At(Next.X,Next.Y);
        // Feet wear a path: where many walk, a way appears.
        if(Trod<.62f&&Dice.FRand()<Dt*2.2)Brush(Next,.8,0,R.PathWear,.7);
        if(Left<1.4&&P.Way.Num()<=1){
            P.Way.Reset();P.V=FVector::ZeroVector;
            const auto Act=F->Days&&F->Option!=255?Folk().Act[F->Option]:EFolkAct::None;
            const bool Asleep=Dark&&Act!=EFolkAct::Worship;
            P.Pose=EPose::Work;
            P.Dwell=float(Asleep?20:R.DwellSeconds*(Act==EFolkAct::Worship?6:Dice.FRandRange(.6f,1.7f)));
            if(P.Load&&(P.Leg&1))P.Load=0;
        }
    }
    // Nobody stands inside anybody else: neighbours found by a hashed grid share the push between them.
    constexpr int Buckets=1024;
    constexpr double Cell=1.6;
    int Head[Buckets];FMemory::Memset(Head,0xff,sizeof Head);
    Beside.SetNumUninitialized(People.Num(),EAllowShrinking::No);
    auto Slot=[](int X,int Y){return (uint32(X)*73856093u^uint32(Y)*19349663u)&(Buckets-1);};
    auto Stands=[](const FPerson& P){return P.Id&&(P.Pose==EPose::Walk||P.Pose==EPose::Work);};
    for(int I=0;I<People.Num();I++){
        const auto& P=People[I];
        if(!Stands(P))continue;
        const uint32 At=Slot(FMath::FloorToInt(P.P.X/Cell),FMath::FloorToInt(P.P.Y/Cell));
        Beside[I]=Head[At];Head[At]=I;
    }
    const double Give=FMath::Min(.5,Dt*5);
    for(int I=0;I<People.Num();I++){
        auto& P=People[I];
        if(!Stands(P))continue;
        const int X=FMath::FloorToInt(P.P.X/Cell),Y=FMath::FloorToInt(P.P.Y/Cell);
        FVector2D Push=FVector2D::ZeroVector;
        for(int J=-1;J<=1;J++)for(int K=-1;K<=1;K++)for(int O=Head[Slot(X+K,Y+J)];O>=0;O=Beside[O]){
            if(O==I)continue;
            const auto& B=People[O];
            const FVector2D D=XY(P.P)-XY(B.P);
            const double Room=(P.Size+B.Size)*.68,Q=D.SizeSquared();
            if(Q>=Room*Room)continue;
            const double L=FMath::Sqrt(Q);
            Push+=(L>.02?D/L:FVector2D(FMath::Cos(I*2.4),FMath::Sin(I*2.4)))*(Room-L);
        }
        if(Push.IsNearlyZero())continue;
        const FVector2D To=XY(P.P)+Push.GetClampedToMaxSize(.7)*Give;
        if(Ground.Dry(To.X,To.Y)&&(WorkAt(To,-1)<0||WorkAt(XY(P.P),-1)>=0))P.P=Ground.At(To.X,To.Y);
    }
}
}
