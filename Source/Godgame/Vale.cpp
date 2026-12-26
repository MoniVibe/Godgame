#include "Vale.h"
#include "ValeArt.h"
#include "FolkNames.h"
#include "UObject/UObjectGlobals.h"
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
    X+=Here.X;Y+=Here.Y;
    const FVector2D O(double(Key%977)*3.1,double(Key/977%977)*2.7);
    auto N=[&](double S,double A){return double(FMath::PerlinNoise2D(FVector2D(X,Y)/S+O*A));};
    // Two towns share one shelf: the shape is told from the nearest point of the line between their hearts.
    double Px=X,Py=Y,Way=0;
    if(!Span.IsZero()){Way=FMath::Clamp((X*Span.X+Y*Span.Y)/Span.SizeSquared(),0.,1.);Px-=Span.X*Way;Py-=Span.Y*Way;}
    const double R=FMath::Sqrt(Px*Px+Py*Py);
    // A bowl open to the south: hills round the north, a bay below, the village on the shelf between.
    const double A=FMath::Atan2(Py,Px);
    const double Wild=N(74,.13)*13+N(31,.37)*5+N(12,.71)*1.3;
    const double Hills=Rise<double>(62.,150.,R+N(48,.29)*22)*(Rise<double>(-.55,.35,FMath::Sin(A)));
    double H=5.2+Wild*Rise<double>(34.,96.,R)+Hills*(24+20*FMath::Abs(N(58,.53)))+N(18,.9)*.45;
    if(Way>0&&Way<1)H+=Swell*FMath::Square(FMath::Sin(Way*PI))*(.75+N(40,.21));
    // The bay, with a shore that wanders.
    const double Coast=-62+N(52,.17)*30+13*FMath::Cos(X*.021+double(Key%7));
    H=FMath::Lerp(H,FMath::Max(-14.,(Py-Coast)*.16+.4),Rise<double>(-22.,22.,Coast+18-Py));
    // The land ends in sea on every side but the hills.
    const double Edge=FMath::Max(FMath::Abs(Px),-Py);
    H=FMath::Lerp(H,-12.,Rise<double>(Extent-34.,Extent-6.,Edge));
    return H;
}
void FGround::Lay(uint32 InKey,EZone InZone,double InExtent,FVector2D InSpan,FVector2D InHere,double InSwell)
{
    Span=InSpan;Here=InHere;Swell=InSwell;
    Key=InKey;Zone=InZone;Extent=InExtent;Cell=2*Extent/Cells;
    Heights.SetNumUninitialized((Cells+1)*(Cells+1));
    for(int J=0;J<=Cells;J++)for(int I=0;I<=Cells;I++)Heights[J*(Cells+1)+I]=float(Shape(I*Cell-Extent,J*Cell-Extent));
}
double FGround::Height(double X,double Y) const
{
    if(!Span.IsZero()&&(FMath::Abs(X)>Extent||FMath::Abs(Y)>Extent))return Shape(X,Y); // the other town's far side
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
bool FVale::Open(FFolkMap& InMap,int InVillage,FVale* InFirst)
{
    const auto& R=FRules::Shared();
    if(!R.Valid||!InMap.Catalogue().Valid||!InMap.Villages.IsValidIndex(InVillage))return false;
    Map=&InMap;Village=InVillage;First=InFirst;
    if(Over)Hand=FHand{};
    Next.Reset();Over=false;
    auto& S=V();
    // The lower of a pair stands at the shared land's own middle; whole cells apart, so the two grids meet point for point.
    const int Pair=Map->Villages.IsValidIndex(S.Neighbour)?S.Neighbour:INDEX_NONE;
    const auto& Base=Pair>=0&&Pair<Village?Map->Villages[Pair]:S;
    const double Cell=2*R.ExtentM/FGround::Cells;
    const FVector2D Span=Pair>=0?FVector2D(FMath::RoundToDouble(Folk().Gods.ApartM/Cell),FMath::RoundToDouble(Folk().Gods.ApartNorthM/Cell))*Cell:FVector2D::ZeroVector;
    const FVector2D Here=&Base==&S?FVector2D::ZeroVector:Span;
    Other=&Base==&S?Span:-Span;
    Dice=FRandomStream(int32(S.Key^0x56414c45u));
    Ground.Lay(Base.Key,Base.Zone,R.ExtentM,Span,Here,R.SwellM);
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
    SeenDay=Map->Day;SeenGod=S.God;SeenDeed=Map->Deeds.IsEmpty()?INDEX_NONE:Map->Deeds[0].Day;
    Hand.P=Ground.At(0,0,8);Hand.Point=Ground.At(0,0);
    if(Pair>=0&&!First){
        Next=MakeUnique<FVale>();
        if(!Next->Open(InMap,Pair,this))return false;
        WalksStale=Next->WalksStale=true; // each walks round the other's houses
        Next->PaintRoads();
        Next->Listen();
    }
    if(!First)Listen();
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
        if(!Mine(P,5)||!Ground.Dry(P.X,P.Y)||Ground.Normal(P.X,P.Y).Z<.93||FVector2D::Distance(P,Store())<12)continue;
        bool Ok=true;
        for(const auto& H:Huts)Ok&=FVector2D::Distance(H.At,P)>6.6;
        if(Ok)Huts.Add({P,float(FMath::RadiansToDegrees(A)+180+D.FRandRange(-14,14)),0,false});
    }
    for(int K=0;K<9000&&Rocks.Num()<70;K++){
        const FVector2D P(D.FRandRange(-E,E),D.FRandRange(-E,E));
        const double Q=P.Size();
        if(Q<46||!Mine(P,2)||!Ground.Dry(P.X,P.Y)||!Free(P,3.2)||FMath::PerlinNoise2D(P/26+FVector2D(V().Key%91,3))<.05)continue;
        Rocks.Add({P,float(D.FRandRange(.75f,1.7f)),float(D.FRandRange(0.f,360.f)),0,0,false});
    }
    // Woods: clumps by noise, a few lone trees in the village.
    for(int K=0;K<60000&&Trees.Num()<420;K++){
        const FVector2D P(D.FRandRange(-E,E),D.FRandRange(-E,E));
        const double Q=P.Size();
        if(Q>R.WoodsWithinM)continue;
        const double Clump=FMath::PerlinNoise2D(P/34+FVector2D(7,V().Key%83));
        if(Q<24||!Mine(P,2)||!Ground.Dry(P.X,P.Y)||Ground.Height(P.X,P.Y)<1.7||Ground.Normal(P.X,P.Y).Z<.72)continue;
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
    Dab(At,Radius,Channel,Amount,Most);
    // The two towns' paints meet at the line between them: a stroke near it, or past it, goes on both.
    if(FVale* O=Across();O&&O->Paint.Num()&&!Mine(At,Radius+FRules::Shared().SeamM))O->Dab(At-Other,Radius,Channel,Amount,Most);
}
void FVale::Dab(FVector2D At,double Radius,int Channel,double Amount,double Most)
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
        const double Full=FMath::Min(B+Amount*F*255,Amount>0?Most*255:255.);
        B=uint8(FMath::Clamp(FMath::RoundToInt(Full),0,255));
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
    const FVale* O=Across();
    auto Paved=[&](const FVale& L,FVector2D P){for(const auto& Q:L.V().Roads)if(Q.Off(P.X,P.Y)<C*.62)return true;return false;};
    auto Built=[&](const FVale& L,FVector2D P){const int W=L.WorkAt(P,-1.2);return W>=0&&Folk().Works.Rows[L.V().Works[W].Kind].Effect!=EWorkEffect::Field;};
    for(int J=0;J<WalkCells;J++)for(int I=0;I<WalkCells;I++){
        const FVector2D P((I+.5)*C-Ground.Extent,(J+.5)*C-Ground.Extent);
        uint8 K=20;
        if(!Ground.Dry(P.X,P.Y))K=0;
        else{
            K=uint8(FMath::Clamp(20+60*(1-Ground.Normal(P.X,P.Y).Z)*3,20.,120.));
            if(Paved(*this,P)||(O&&Paved(*O,P-Other)))K=uint8(20/R.RoadGain*.7);
            if(Built(*this,P)||(O&&Built(*O,P-Other)))K=0;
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
    const int32 God=TieTarget(ETieTarget::God,Us);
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
    Act.Village=Village;Act.Act=uint8(Row);Act.Amount=Amount;Act.Who=Who;Act.What=What;Act.God=Blame;
    Act.X=float(A.X);Act.Y=float(A.Y);Act.X2=float(B.X);Act.Y2=float(B.Y);
    return Map->Give(Act);
}
void FVale::Step(double Dt,const FHandInput& In)
{
    if(!Map)return;
    const auto& R=FRules::Shared();
    Dt=FMath::Clamp(Dt,0.,.1);
    NoticeFor=FMath::Max(0.f,NoticeFor-float(Dt));
    // The village's day is the far simulation's: at each dawn it lives one, and the land shows the day it chose.
    Part+=Dt*Speed/R.DaySeconds;
    while(Part>=1){Part-=1;Map->Advance(Map->Day+1);}
    const bool Dawned=SeenDay!=Map->Day;
    if(Next){
        Next->Part=Part;Next->Speed=Speed;
        if(Dawned)Walkers();
        if(WalksStale||Next->WalksStale)WalksStale=Next->WalksStale=true;
    }
    const double T=Dt*FMath::Min(Speed,4.);
    FVale* Towns[]={this,Next.Get()};
    for(FVale* L:Towns)if(L)L->Wake(Dt,T);
    if(Dawned&&Map->Deeds.Num()&&Map->Deeds[0].Day!=SeenDeed){
        SeenDeed=Map->Deeds[0].Day;
        if(Map->Day-SeenDeed<=1)for(const auto& D:TArray<FGodAct>(Map->Deeds))for(FVale* L:Towns)if(L&&L->Village==D.Village)L->Herald(D);
    }
    FHandInput There=In;
    if(Over)There.Origin-=FVector(Other,0);
    Grasp().MoveHand(Dt,There);
    for(FVale* L:Towns)if(L)L->Pass(Dt,T);
    if(Next){PassHand();PassBodies();}
}
void FVale::Wake(double Dt,double T)
{
    Seconds+=Dt;
    if(SeenDay!=Map->Day){
        SeenDay=Map->Day;Reconcile(false);Listen();
        if(SeenGod!=V().God){
            // The village has turned.
            SeenGod=V().God;
            const auto* G=Folk().Gods.Find(SeenGod);
            Flash(EFlash::Gold,Ground.At(0,0),26,G?G->Colour:FLinearColor::White);
            Say(Ours()?FString(TEXT("The village next door turns to you")):TEXT("Your village turns to ")+FolkGod(Folk(),SeenGod));
        }
        for(auto& P:People)if(P.Pose==EPose::Walk||P.Pose==EPose::Work)P.Seeks=true;
    }
    if(WalksStale)Walks();
    MovePeople(T);
}
void FVale::Pass(double Dt,double T)
{
    const auto& R=FRules::Shared();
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
            if(Ours())Say(Folk().Works.Rows[W.Kind].Label+TEXT(" finished"));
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
// ---- Two towns ----
FHand FVale::Palm() const
{
    FHand H=Grasp().Hand;
    if(Over){const FVector By(Other,0);H.P+=By;H.Point+=By;H.RoadFrom+=Other;}
    return H;
}
double FVale::Prayer() const
{
    double N=0;
    for(const FVale* L:{this,(const FVale*)Across()})if(L&&L->Ours())N+=L->V().Prayer;
    return N;
}
double FVale::PrayerCap() const
{
    double N=0;
    for(const FVale* L:{this,(const FVale*)Across()})if(L&&L->Ours())N+=Map->PrayerCap(L->V());
    return N;
}
bool FVale::Spend(double N)
{
    if(Prayer()+1.e-4<N)return false;
    FVale* Pays[]={this,Across()};
    for(FVale* L:Pays)if(L&&L->Ours()&&N>1.e-6){
        const double Q=FMath::Min(N,L->V().Prayer);
        if(Q>0&&L->Do(EFolkGift::Spend,Q))N-=Q;
    }
    return N<1.e-3;
}
bool FVale::Sign(const TCHAR* Id,int32 Who)
{
    FGodAct A;
    const int Row=Folk().Gift(Id);
    if(Row<0)return false;
    A.Village=Village;A.Act=uint8(Row);A.Amount=Folk().Acts[Row].Amount;A.Who=Who;A.God=Blame;
    return Map->Give(A);
}
bool FVale::Theirs()
{
    if(Ours())return false;
    Say(TEXT("They pray to ")+FolkGod(Folk(),V().God));
    return true;
}
void FVale::Listen()
{
    const auto& S=V();
    const auto& G=Folk().Gods;
    const FVale* O=Across();
    const int32 Them=O?O->V().God:S.God;
    Voice.Init(0,S.Folk.Num());Leaning=Grown=0;Saved.Reset();
    for(int I=0;I<S.Folk.Num();I++){
        const auto& F=S.Folk[I];
        if(!F.Alive()||!Map->Adult(F))continue;
        Grown++;
        if(Them!=S.God)Leaning+=Map->Lean(S,F,Them)>Map->Lean(S,F,S.God);
        if(G.Told>=0&&(F.Flags&FFolk::MemoryFlag))for(const auto& M:S.MemoriesOf(F.Life.Id))
            if(M.Row==G.Told&&M.About==Us&&M.Count+1>=FRules::Shared().VoiceTold&&Map->Day-Map->Lived(M)<Map->Lasts(F,M.Row))
                Voice[I]=Map->StoredToward(S,F,TieTarget(ETieTarget::God,Us))>=0?1:-1;
    }
}
void FVale::Walkers()
{
    // Who stands where, before either town looks at its new list.
    struct FAt {FPerson P;const FVale* From;};
    TMap<int32,FAt> Was;
    FVale* Towns[]={this,Next.Get()};
    for(FVale* L:Towns)for(const auto& P:L->People)if(P.Id)Was.Add(P.Id,{P,L});
    int Came=0,Went=0;
    for(FVale* L:Towns){
        const auto& Folk_=L->V().Folk;
        if(L->People.Num()<Folk_.Num())L->People.SetNum(Folk_.Num());
        for(int I=0;I<L->People.Num();I++){
            const int32 Id=Folk_.IsValidIndex(I)&&Folk_[I].Alive()?Folk_[I].Life.Id:0;
            const FAt* A=Id?Was.Find(Id):nullptr;
            if(A&&A->From!=L){
                auto& P=L->People[I];
                P=A->P;
                const FVector2D At=XY(P.P)+L->Other;
                P.P=L->Ground.At(At.X,At.Y);P.V=FVector::ZeroVector;P.Way.Reset();
                P.Pose=EPose::Walk;P.Seeks=true;P.Moving=true;P.Dwell=P.Fear=0;P.Leg=1;P.Load=4;
                (L->Ours()?Came:Went)++;
            }else if(const int32 Old=L->People[I].Id;Old&&Old!=Id){
                // Gone from this place: not dead, if the other town has them.
                const FVale* O=L->Across();
                if(O->SlotOf(Old)>=0||L->SlotOf(Old)>=0)L->People[I]=FPerson{};
            }
        }
    }
    if(V().God==Next->V().God)return;
    if(Came)Say(FString::Printf(TEXT("%d %s over to live with you"),Came,Came==1?TEXT("comes"):TEXT("come")));
    else if(Went)Say(FString::Printf(TEXT("%d %s you for %s"),Went,Went==1?TEXT("leaves"):TEXT("leave"),*FolkGod(Folk(),(Ours()?Next->V():V()).God)));
}
void FVale::PassHand()
{
    FVale &A=Grasp(),&B=*A.Across();
    auto& H=A.Hand;
    // Someone held stays of their own town; a road or a press is finished where it was begun.
    if(A.Mine(XY(H.Point),-1)||H.Holds==EThing::Person||H.Drawing||(H.Held&&H.Tool!=ETool::Miracle))return;
    if(H.Holds!=EThing::None){
        if(!A.Do(EFolkGift::Carry,H.Amount,0,H.What))return;
        const double N=H.Amount/(H.What==FGodAct::Food?FRules::Shared().ScoopFood:FRules::Shared().ScoopSamples);
        B.Given+=N;A.Given=FMath::Max(0.,A.Given-N);
    }
    const FVector By(A.Other,0);
    B.Hand=H;
    B.Hand.P-=By;B.Hand.Point-=By;B.Hand.Hovers=EThing::None;B.Hand.HoverIndex=B.Hand.Site=-1;
    H=FHand{};
    Over=!Over;
}
void FVale::PassBodies()
{
    for(FVale* A:{this,Next.Get()})for(int K=A->Bodies.Num()-1;K>=0;K--){
        FBody B=A->Bodies[K];
        if(B.Kind==EThing::Person||A->Mine(XY(B.P),-1))continue;
        FVale& To=*A->Across();
        if(B.Kind==EThing::Tree||B.Kind==EThing::Rock||B.Kind==EThing::Pile){
            if(B.Amount>0&&!A->Do(EFolkGift::Carry,B.Amount,0,B.What))continue;
            const double N=B.Amount/(B.What==FGodAct::Food?FRules::Shared().ScoopFood:FRules::Shared().ScoopSamples);
            To.Given+=N;A->Given=FMath::Max(0.,A->Given-N);
        }
        A->Bodies.RemoveAt(K);
        B.P-=FVector(A->Other,0);
        To.Bodies.Add(B);
    }
}
void FVale::Herald(const FGodAct& D)
{
    // The other god's deeds are the village's already; this is how they look.
    const auto& R=FRules::Shared();
    const auto& Row=Folk().Acts[D.Act];
    const auto* G=Folk().Gods.Find(D.God);
    const FLinearColor Tint=G?G->Colour:FLinearColor::White;
    auto Near=[&](double From,double To){
        for(int K=0;K<24;K++){
            const double A=Dice.FRand()*2*PI,Q=Dice.FRandRange(From,To);
            const FVector2D P(FMath::Cos(A)*Q,FMath::Sin(A)*Q);
            if(Ground.Dry(P.X,P.Y)&&WorkAt(P,1)<0&&Mine(P))return P;
        }
        return FVector2D(5,4);
    };
    switch(Row.Effect){
    case EFolkGift::Granary:{
        const FVector2D At=Near(9,18);
        Piles.Add({At,FGodAct::Food,D.Amount});
        Flash(EFlash::Gold,Ground.At(At.X,At.Y),8,Tint);
        break;
    }
    case EFolkGift::Rain: for(int K=0;K<3;K++)Rains.Add({Near(14,60),9});break;
    case EFolkGift::Mend: case EFolkGift::Ease: Flash(EFlash::Heal,Ground.At(0,0),16,Tint);break;
    case EFolkGift::Sign:{
        // The first strike looks for a house. What burns is that god's doing, and is held against it.
        const TGuardValue<int32> Whose(Blame,D.God);
        for(int K=0;K<int(R.OmenStrikes);K++){
            FVector2D At=Near(16,48);
            TArray<int> Homes;
            for(int I=0;I<V().Works.Num();I++)if(V().Works[I].Done&&V().Works[I].Stands()&&V().Works[I].Wood>0)Homes.Add(I);
            if(!K&&Homes.Num()){const auto& W=V().Works[Homes[Dice.RandRange(0,Homes.Num()-1)]];At={W.X,W.Y};}
            Flash(EFlash::Bolt,Ground.At(At.X,At.Y),float(R.OmenFireM),Tint);
            if(Shielded(At)){Flash(EFlash::Spark,Ground.At(At.X,At.Y,6),3,Tint);continue;}
            Ignite(At,R.OmenFireM);Frighten(At,18);
        }
        break;
    }
    default: break;
    }
    if(Ours()&&D.God!=Us)Say(FolkGod(Folk(),D.God)+TEXT(": ")+Row.Label);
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
    if(P.Moving){P.Load=4;Outward=false;return Ring(Home,1.2);} // their new door first, whatever the hour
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
    case EFolkAct::Make: case EFolkAct::Move: return Ring(Home,2.2); // at the bench, or packing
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
        FVector2D Step=At+Vel*Dt;
        if(!Ground.Dry(Step.X,Step.Y)&&Ground.Dry(At.X,At.Y)){Step=At;P.Seeks=true;}
        P.P=Ground.At(Step.X,Step.Y);
        // Feet wear a path: where many walk, a way appears.
        if(Trod<.62f&&Dice.FRand()<Dt*2.2)Brush(Step,.8,0,R.PathWear,.7);
        if(Left<1.4&&P.Way.Num()<=1){
            P.Way.Reset();P.V=FVector::ZeroVector;
            const auto Act=F->Days&&F->Option!=255?Folk().Act[F->Option]:EFolkAct::None;
            const bool Asleep=Dark&&Act!=EFolkAct::Worship;
            P.Pose=EPose::Work;
            P.Dwell=float(Asleep?20:R.DwellSeconds*(Act==EFolkAct::Worship?6:Dice.FRandRange(.6f,1.7f)));
            if(P.Moving&&P.Fear<=0){P.Moving=false;P.Load=0;P.Glow=1.6f;}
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
