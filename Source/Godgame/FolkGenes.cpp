#include "FolkGenes.h"
#include "Folk.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace Biosphere
{
namespace
{
const TCHAR* ScaleNames[]={TEXT("yield"),TEXT("tiredness"),TEXT("rations"),TEXT("risk"),TEXT("ageing"),TEXT("fertility"),TEXT("learning"),TEXT("making"),TEXT("finding"),TEXT("esteem"),TEXT("memory")};
static_assert(UE_ARRAY_COUNT(ScaleNames)==int(EFolkScale::Count));
const TCHAR* DominanceNames[]={TEXT("blend"),TEXT("high"),TEXT("low")};
const TCHAR* LineNames[]={TEXT("father"),TEXT("mother")};
template<int N> int Named(const TCHAR* (&Names)[N],const FString& Name)
{
    for(int I=0;I<N;I++)if(Name==Names[I])return I;
    return INDEX_NONE;
}
// One failing field: "<file>: <row>: <field>: <problem>".
struct FFail
{
    FString& Error;
    bool operator()(const TCHAR* File,const FString& Row,const FString& Field,const FString& Problem) const
    {
        Error=FString::Printf(TEXT("%s: %s: %s: %s"),File,*Row,*Field,*Problem);
        return false;
    }
};
bool Rows(const FString& Text,const TCHAR* Field,const TArray<TSharedPtr<FJsonValue>>*& Out,TSharedPtr<FJsonObject>& Root)
{
    return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)&&Root&&Root->TryGetArrayField(Field,Out);
}
bool Byte(const FJsonObject& O,const TCHAR* Field,int Max,int& Out,bool& Present)
{
    double V=0;
    Present=O.TryGetNumberField(Field,V);
    if(!Present)return true;
    if(!FMath::IsFinite(V)||V!=FMath::FloorToDouble(V)||V<0||V>Max)return false;
    Out=int(V);return true;
}
}
int FFolkHeredity::Kind(const FString& Id) const{return Kinds.IndexOfByPredicate([&](const FFolkKind& K){return K.Id==Id;});}
int FFolkHeredity::Gene(const FString& Id) const{return Genes.IndexOfByPredicate([&](const FFolkGene& G){return G.Id==Id;});}
bool FFolkHeredity::Parse(const FString& GenesText,const FString& KindsText,FString& Error,const TCHAR* GF,const TCHAR* KF)
{
    const FFail Fail{Error};
    *this=FFolkHeredity{};
    TSharedPtr<FJsonObject> Root;
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    // Traits.
    if(!Rows(GenesText,TEXT("traits"),List,Root))return Fail(GF,TEXT("file"),TEXT("traits"),TEXT("missing or not JSON"));
    if(List->IsEmpty()||List->Num()>FFolkCaps::Traits)return Fail(GF,TEXT("file"),TEXT("traits"),FString::Printf(TEXT("needs 1 to %d rows"),FFolkCaps::Traits));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FFolkTrait T;
        const FString Name=FString::Printf(TEXT("trait %d"),I);
        if(!Row||!Row->TryGetStringField(TEXT("id"),T.Id)||T.Id.IsEmpty())return Fail(GF,Name,TEXT("id"),TEXT("missing"));
        const TPair<const TCHAR*,FString*> Words[]={{TEXT("label"),&T.Label},{TEXT("high"),&T.High},{TEXT("low"),&T.Low}};
        for(const auto& W:Words)if(!Row->TryGetStringField(W.Key,*W.Value)||W.Value->IsEmpty())return Fail(GF,T.Id,W.Key,TEXT("missing"));
        if(Traits.ContainsByPredicate([&](const FFolkTrait& O){return O.Id==T.Id;}))return Fail(GF,T.Id,TEXT("id"),TEXT("duplicate"));
        FString Scales;
        if(!Row->TryGetStringField(TEXT("scales"),Scales))return Fail(GF,T.Id,TEXT("scales"),TEXT("missing"));
        const int Rule=Named(ScaleNames,Scales);
        if(Rule<0)return Fail(GF,T.Id,TEXT("scales"),FString::Printf(TEXT("unknown rule %s"),*Scales));
        T.Rule=EFolkScale(Rule);
        if(!Row->TryGetNumberField(TEXT("min"),T.Min)||!Row->TryGetNumberField(TEXT("max"),T.Max))return Fail(GF,T.Id,TEXT("min/max"),TEXT("missing"));
        if(!FMath::IsFinite(T.Min)||!FMath::IsFinite(T.Max)||T.Min<=0||T.Min>=T.Max||T.Min>1||T.Max<1)
            return Fail(GF,T.Id,TEXT("min/max"),FString::Printf(TEXT("%g..%g is not a range: needs 0 < min < max with min <= 1 <= max"),T.Min,T.Max));
        // Byte 128 is the centre (1.0); 1 and 255 are the ends.
        for(int B=0;B<256;B++){
            const double R=FMath::Clamp((B-128)/127.,-1.,1.);
            T.Factor[B]=R<0?1.+R*(1.-T.Min):1.+R*(T.Max-1.);
        }
        Rules[Rule]|=1u<<I;
        Ids+=FString::Printf(TEXT("t:%s:%d|"),*T.Id,Rule);
        Traits.Add(MoveTemp(T));
    }
    // Genes.
    if(!Root->TryGetArrayField(TEXT("genes"),List))return Fail(GF,TEXT("file"),TEXT("genes"),TEXT("missing"));
    if(List->IsEmpty()||List->Num()>FFolkCaps::Genes)return Fail(GF,TEXT("file"),TEXT("genes"),FString::Printf(TEXT("needs 1 to %d rows"),FFolkCaps::Genes));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FFolkGene G;
        const FString Name=FString::Printf(TEXT("gene %d"),I);
        if(!Row||!Row->TryGetStringField(TEXT("id"),G.Id)||G.Id.IsEmpty())return Fail(GF,Name,TEXT("id"),TEXT("missing"));
        if(Gene(G.Id)>=0)return Fail(GF,G.Id,TEXT("id"),TEXT("duplicate"));
        if(!Row->TryGetStringField(TEXT("label"),G.Label)||G.Label.IsEmpty())return Fail(GF,G.Id,TEXT("label"),TEXT("missing"));
        FString Dom;
        if(!Row->TryGetStringField(TEXT("dominance"),Dom)||Named(DominanceNames,Dom)<0)return Fail(GF,G.Id,TEXT("dominance"),TEXT("needs blend, high or low"));
        G.Dominance=EGeneDominance(Named(DominanceNames,Dom));
        double Mutation=0,Step=0;
        if(!Row->TryGetNumberField(TEXT("mutation"),Mutation)||!FMath::IsFinite(Mutation)||Mutation<0||Mutation>1)return Fail(GF,G.Id,TEXT("mutation"),TEXT("needs a chance 0..1"));
        if(!Row->TryGetNumberField(TEXT("step"),Step)||Step!=FMath::FloorToDouble(Step)||Step<0||Step>64)return Fail(GF,G.Id,TEXT("step"),TEXT("needs a whole number 0..64"));
        G.ChanceQ=FMath::RoundToInt(Mutation*65536);G.Step=int(Step);
        if(Row->HasField(TEXT("shared"))&&!Row->TryGetBoolField(TEXT("shared"),G.Shared))return Fail(GF,G.Id,TEXT("shared"),TEXT("needs true or false"));
        G.Key=FolkMix(FCrc::StrCrc32(*G.Id)^0x9e3779b9u);
        const TSharedPtr<FJsonObject>* Weights=nullptr;
        if(!Row->TryGetObjectField(TEXT("weights"),Weights)||(*Weights)->Values.IsEmpty())return Fail(GF,G.Id,TEXT("weights"),TEXT("missing"));
        for(const auto& Pair:(*Weights)->Values){
            const FString Key(Pair.Key);
            const int T=Traits.IndexOfByPredicate([&](const FFolkTrait& X){return X.Id==Key;});
            if(T<0)return Fail(GF,G.Id,TEXT("weights.")+Key,TEXT("unknown trait"));
            double W=0;
            if(!Pair.Value->TryGetNumber(W)||!FMath::IsFinite(W)||W==0||FMath::Abs(W)>1)return Fail(GF,G.Id,TEXT("weights.")+Key,TEXT("needs a nonzero weight -1..1"));
            G.Weight[T]=FMath::RoundToInt(W*1000);
            Traits[T].Weight+=FMath::Abs(G.Weight[T]);
            Ids+=FString::Printf(TEXT("w:%s:%s:%d|"),*G.Id,*Key,G.Weight[T]);
        }
        Ids+=FString::Printf(TEXT("g:%s:%d:%d|"),*G.Id,int(G.Dominance),G.Shared);
        Genes.Add(MoveTemp(G));
    }
    for(const auto& T:Traits)if(!T.Weight)return Fail(GF,T.Id,TEXT("genes"),TEXT("no gene feeds this trait"));
    for(int R=0;R<int(EFolkScale::Count);R++)Only[R]=int8(FMath::CountBits(Rules[R])==1?FMath::CountTrailingZeros(Rules[R]):-1);
    // Kinds.
    if(!Rows(KindsText,TEXT("kinds"),List,Root))return Fail(KF,TEXT("file"),TEXT("kinds"),TEXT("missing or not JSON"));
    if(List->IsEmpty()||List->Num()>FFolkCaps::Kinds)return Fail(KF,TEXT("file"),TEXT("kinds"),FString::Printf(TEXT("needs 1 to %d rows"),FFolkCaps::Kinds));
    double Shares=0;
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FFolkKind K;
        const FString Name=FString::Printf(TEXT("kind %d"),I);
        if(!Row||!Row->TryGetStringField(TEXT("id"),K.Id)||K.Id.IsEmpty())return Fail(KF,Name,TEXT("id"),TEXT("missing"));
        if(Kind(K.Id)>=0)return Fail(KF,K.Id,TEXT("id"),TEXT("duplicate"));
        if(!Row->TryGetStringField(TEXT("label"),K.Label)||K.Label.IsEmpty())return Fail(KF,K.Id,TEXT("label"),TEXT("missing"));
        FString Line;
        if(!Row->TryGetStringField(TEXT("houseFrom"),Line)||Named(LineNames,Line)<0)return Fail(KF,K.Id,TEXT("houseFrom"),TEXT("needs father or mother"));
        K.House=EFolkLine(Named(LineNames,Line));
        double Bar=0;
        if(!Row->TryGetNumberField(TEXT("kinBar"),Bar)||Bar!=FMath::FloorToDouble(Bar)||Bar<0||Bar>FFolkCaps::KinBar)
            return Fail(KF,K.Id,TEXT("kinBar"),FString::Printf(TEXT("needs a whole number 0..%d"),FFolkCaps::KinBar));
        K.KinBar=int(Bar);
        if(!Row->TryGetStringField(TEXT("plan"),K.Plan)||K.Plan.IsEmpty())return Fail(KF,K.Id,TEXT("plan"),TEXT("missing: a body plan from folk-bodies.json"));
        if(!Row->TryGetNumberField(TEXT("founders"),K.Founders)||!FMath::IsFinite(K.Founders)||K.Founders<0)return Fail(KF,K.Id,TEXT("founders"),TEXT("needs a share >= 0"));
        Shares+=K.Founders;
        bool Has=false;
        if(!Byte(*Row,TEXT("poolSpread"),127,K.Pool,Has)||!Has)return Fail(KF,K.Id,TEXT("poolSpread"),TEXT("needs a whole number 0..127"));
        const TSharedPtr<FJsonObject>* Default=nullptr;
        if(!Row->TryGetObjectField(TEXT("default"),Default))return Fail(KF,K.Id,TEXT("default"),TEXT("missing"));
        int Mean=128,Spread=0;
        bool HasMean=false,HasSpread=false;
        if(!Byte(**Default,TEXT("mean"),255,Mean,HasMean)||!HasMean)return Fail(KF,K.Id,TEXT("default.mean"),TEXT("needs a whole number 0..255"));
        if(!Byte(**Default,TEXT("spread"),127,Spread,HasSpread)||!HasSpread)return Fail(KF,K.Id,TEXT("default.spread"),TEXT("needs a whole number 0..127"));
        for(int G=0;G<Genes.Num();G++){K.Mean[G]=uint8(Mean);K.Spread[G]=uint8(Spread);}
        const TSharedPtr<FJsonObject>* Listed=nullptr;
        if(Row->TryGetObjectField(TEXT("genes"),Listed))for(const auto& Pair:(*Listed)->Values){
            const FString Key(Pair.Key);
            const int G=Gene(Key);
            if(G<0)return Fail(KF,K.Id,TEXT("genes.")+Key,TEXT("unknown gene"));
            const TSharedPtr<FJsonObject>* Entry=nullptr;
            if(!Pair.Value->TryGetObject(Entry))return Fail(KF,K.Id,TEXT("genes.")+Key,TEXT("needs { mean, spread }"));
            int M=K.Mean[G],S=K.Spread[G];
            bool HM=false,HS=false;
            if(!Byte(**Entry,TEXT("mean"),255,M,HM))return Fail(KF,K.Id,TEXT("genes.")+Key+TEXT(".mean"),TEXT("needs a whole number 0..255"));
            if(!Byte(**Entry,TEXT("spread"),127,S,HS))return Fail(KF,K.Id,TEXT("genes.")+Key+TEXT(".spread"),TEXT("needs a whole number 0..127"));
            if(!HM&&!HS)return Fail(KF,K.Id,TEXT("genes.")+Key,TEXT("needs mean or spread"));
            K.Mean[G]=uint8(M);K.Spread[G]=uint8(S);
        }
        Ids+=FString::Printf(TEXT("k:%s:%s|"),*K.Id,*K.Plan);
        Kinds.Add(MoveTemp(K));
    }
    if(Shares<=0)return Fail(KF,TEXT("file"),TEXT("founders"),TEXT("no kind has a founders share"));
    for(int A=0;A<Kinds.Num();A++){Chance[A][A]=1;ChildKind[A][A]=uint8(A);}
    // Pairs of two different kinds; an unlisted pair cannot conceive.
    if(Root->TryGetArrayField(TEXT("pairs"),List))for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        const FString Name=FString::Printf(TEXT("pair %d"),I);
        if(!Row)return Fail(KF,Name,TEXT("row"),TEXT("not an object"));
        FString IdA,IdB,IdChild;
        if(!Row->TryGetStringField(TEXT("a"),IdA))return Fail(KF,Name,TEXT("a"),TEXT("missing"));
        if(!Row->TryGetStringField(TEXT("b"),IdB))return Fail(KF,Name,TEXT("b"),TEXT("missing"));
        const FString Pair=IdA+TEXT("+")+IdB;
        const int A=Kind(IdA),B=Kind(IdB);
        if(A<0)return Fail(KF,Pair,TEXT("a"),FString::Printf(TEXT("unknown kind %s"),*IdA));
        if(B<0)return Fail(KF,Pair,TEXT("b"),FString::Printf(TEXT("unknown kind %s"),*IdB));
        if(A==B)return Fail(KF,Pair,TEXT("b"),TEXT("a pair names two different kinds"));
        if(Ids.Contains(FString::Printf(TEXT("p:%d:%d:"),FMath::Min(A,B),FMath::Max(A,B))))return Fail(KF,Pair,TEXT("a/b"),TEXT("duplicate pair"));
        double C=0;
        if(!Row->TryGetNumberField(TEXT("chance"),C)||!FMath::IsFinite(C)||C<0||C>1)return Fail(KF,Pair,TEXT("chance"),TEXT("needs a chance 0..1"));
        int Kid=0;
        if(C>0){
            if(!Row->TryGetStringField(TEXT("child"),IdChild))return Fail(KF,Pair,TEXT("child"),TEXT("missing"));
            Kid=Kind(IdChild);
            if(Kid<0)return Fail(KF,Pair,TEXT("child"),FString::Printf(TEXT("unknown kind %s"),*IdChild));
        }
        Chance[A][B]=Chance[B][A]=C;ChildKind[A][B]=ChildKind[B][A]=uint8(Kid);
        Ids+=FString::Printf(TEXT("p:%d:%d:%d|"),FMath::Min(A,B),FMath::Max(A,B),Kid);
    }
    return true;
}
int FFolkHeredity::Expressed(const FFolk& F,int G) const
{
    const int A=F.Genes[G][0],B=F.Genes[G][1];
    switch(Genes[G].Dominance){
    case EGeneDominance::High: return FMath::Max(A,B);
    case EGeneDominance::Low: return FMath::Min(A,B);
    default: return (A+B)>>1;
    }
}
// Integer throughout, so the same genes give the same trait bytes on every build.
static uint8 TraitByte(const FFolkHeredity& H,const FFolk& F,int T)
{
    int64 N=0;
    for(int G=0;G<H.Genes.Num();G++)if(const int W=H.Genes[G].Weight[T])N+=int64(W)*(H.Expressed(F,G)-128);
    const int64 W=H.Traits[T].Weight;
    const int64 Q=N>=0?(N+W/2)/W:-((-N+W/2)/W);
    return uint8(FMath::Clamp<int64>(128+Q,0,255));
}
void FFolkHeredity::Express(FFolk& F) const
{
    for(int T=0;T<FFolkCaps::Traits;T++)F.Trait[T]=T<Traits.Num()?TraitByte(*this,F,T):128;
}
bool FFolkHeredity::Expresses(const FFolk& F) const
{
    for(int T=0;T<FFolkCaps::Traits;T++)if(F.Trait[T]!=(T<Traits.Num()?TraitByte(*this,F,T):128))return false;
    return true;
}
void FFolkHeredity::Seed(FFolk& F,int K,const int8 (&Pool)[FFolkCaps::Genes],FRandomStream& D) const
{
    const auto& Row=Kinds[K];
    F.Kind=uint8(K);
    // Shared genes draw from the village stream in row order; a keyed gene from its own stream, seeded by where the
    // village stream stands (never advancing it), so adding a keyed row moves no other roll.
    const uint32 Here=uint32(D.GetCurrentSeed());
    for(int G=0;G<FFolkCaps::Genes;G++){
        if(G>=Genes.Num()){F.Genes[G][0]=F.Genes[G][1]=128;continue;}
        FRandomStream Own(int32(FolkMix(Here^Genes[G].Key)));
        FRandomStream& S=Genes[G].Shared?D:Own;
        for(int C=0;C<2;C++)F.Genes[G][C]=uint8(FMath::Clamp(Row.Mean[G]+Pool[G]+S.RandRange(-Row.Spread[G],Row.Spread[G]),0,255));
    }
    Express(F);
}
void FFolkHeredity::Inherit(const FFolk& Mother,const FFolk& Father,FFolk& Child,FRandomStream& D) const
{
    // One 32-bit draw picks a copy of every pair from each parent; each copy then mutates by an integer step.
    static_assert(FFolkCaps::Genes*2<=32);
    const uint32 Pick=FolkMix(D.GetUnsignedInt());
    const uint32 Here=uint32(D.GetCurrentSeed()); // keyed genes mutate on their own streams from here
    for(int G=0;G<FFolkCaps::Genes;G++){
        const FFolk* Parent[2]={&Mother,&Father};
        const bool Keyed=G<Genes.Num()&&!Genes[G].Shared;
        FRandomStream Own(int32(FolkMix(Here^(Keyed?Genes[G].Key:0u))));
        FRandomStream& S=Keyed?Own:D;
        for(int C=0;C<2;C++){
            int V=Parent[C]->Genes[G][Pick>>(G*2+C)&1];
            if(G<Genes.Num()&&Genes[G].ChanceQ&&S.RandRange(0,65535)<Genes[G].ChanceQ)
                V=FMath::Clamp(V+S.RandRange(-Genes[G].Step,Genes[G].Step),0,255);
            Child.Genes[G][C]=uint8(V);
        }
    }
    Child.Kind=ChildKind[Mother.Kind][Father.Kind];
    Express(Child);
}
int FFolkHeredity::Draw(FRandomStream& D) const
{
    double Total=0;
    for(const auto& K:Kinds)Total+=K.Founders;
    double Roll=D.FRand()*Total;
    for(int K=0;K<Kinds.Num();K++){
        if(Kinds[K].Founders<=0)continue;
        if((Roll-=Kinds[K].Founders)<0)return K;
    }
    for(int K=Kinds.Num()-1;K>=0;K--)if(Kinds[K].Founders>0)return K;
    return 0;
}
}
