#include "FolkTies.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace Biosphere
{
namespace
{
// SoulSketcher axes in ESoulAxis order (Soul.h; ids as axes.json).
const TCHAR* AxisNames[]={TEXT("war"),TEXT("auth"),TEXT("spirit"),TEXT("xeno"),TEXT("law"),TEXT("good"),TEXT("pure"),TEXT("bold"),TEXT("might"),TEXT("veng")};
const TCHAR* TargetNames[]={TEXT("person"),TEXT("house"),TEXT("village"),TEXT("god")};
static_assert(UE_ARRAY_COUNT(TargetNames)==int(ETieTarget::Count));
const TCHAR* EventNames[]={TEXT("given"),TEXT("refused"),TEXT("taken"),TEXT("lesson"),TEXT("takenIn"),TEXT("partnered"),TEXT("born"),TEXT("shared"),TEXT("granary"),TEXT("act"),
    TEXT("bereaved"),TEXT("orphaned"),TEXT("injured"),TEXT("fellIll"),TEXT("recovered"),TEXT("unfed"),TEXT("discovered"),TEXT("parent"),TEXT("inherited"),TEXT("visited"),TEXT("declined"),
    TEXT("foiled"),TEXT("madeGood"),TEXT("paidBack"),TEXT("rebuffed"),TEXT("forgave"),TEXT("drivenOff"),TEXT("forced"),TEXT("kinWronged"),TEXT("watched"),TEXT("told"),TEXT("moved")};
static_assert(UE_ARRAY_COUNT(EventNames)==int(ETieEvent::Count));
const TCHAR* RoleNames[]={TEXT("doer"),TEXT("done")};
const TCHAR* TowardNames[]={TEXT("other"),TEXT("house"),TEXT("village"),TEXT("god")};
const TCHAR* KinNames[]={TEXT("partner"),TEXT("parent"),TEXT("child"),TEXT("sibling"),TEXT("house"),TEXT("village")};
static_assert(UE_ARRAY_COUNT(KinNames)==int(ETieKin::Count));
const TCHAR* NeedNames[]={TEXT("none"),TEXT("food"),TEXT("eased")};
const TCHAR* HeirNames[]={TEXT("partner"),TEXT("child"),TEXT("house"),TEXT("granary")};
template<int N> int Named(const TCHAR* (&Names)[N],const FString& Name)
{
    for(int I=0;I<N;I++)if(Name==Names[I])return I;
    return INDEX_NONE;
}
struct FFail
{
    FString& Error;
    const TCHAR* File;
    bool operator()(const FString& Row,const FString& Field,const FString& Problem) const
    {
        Error=FString::Printf(TEXT("%s: %s: %s: %s"),File,*Row,*Field,*Problem);
        return false;
    }
};
FString Range(double Lo,double Hi){return FString::Printf(TEXT("needs a number %g..%g"),Lo,Hi);}
}
int FFolkTies::AxisOf(const FString& Name){return Named(AxisNames,Name);}
int FFolkTies::EventOf(const FString& Name){return Named(EventNames,Name);}
const TCHAR* FFolkTies::EventName(ETieEvent Event){return uint8(Event)<uint8(ETieEvent::Count)?EventNames[int(Event)]:TEXT("?");}
bool FFolkTies::Parse(const FString& Text,TFunctionRef<int(const FString&)> OptionOf,TFunctionRef<int(const FString&)> ActOf,
    TFunctionRef<int(const FString&)> GodActOf,FString& Error,const TCHAR* File)
{
    const FFail Fail{Error,File};
    *this=FFolkTies{};
    for(int& I:WeightOf)I=INDEX_NONE;
    for(int& I:SeekOf)I=INDEX_NONE;
    TSharedPtr<FJsonObject> Root;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root)return Fail(TEXT("file"),TEXT("file"),TEXT("not JSON"));
    // A number in a block, required, in range.
    auto Num=[&](const FJsonObject& O,const FString& Row,const TCHAR* Field,double Lo,double Hi,double& Out){
        if(!O.TryGetNumberField(Field,Out)||!FMath::IsFinite(Out)||Out<Lo||Out>Hi)return Fail(Row,Field,Range(Lo,Hi));
        Ids+=FString::Printf(TEXT("%s.%s:%g|"),*Row,Field,Out);
        return true;
    };
    // An optional soul axis and its scale: both or neither.
    auto Axis=[&](const FJsonObject& O,const FString& Row,const TCHAR* Field,int& Out){
        FString Name;
        Out=INDEX_NONE;
        if(!O.TryGetStringField(Field,Name))return true;
        if((Out=AxisOf(Name))<0)return Fail(Row,Field,TEXT("unknown axis ")+Name);
        Ids+=FString::Printf(TEXT("%s.%s:%d|"),*Row,Field,Out);
        return true;
    };
    auto Block=[&](const TCHAR* Name,const FJsonObject*& Out){
        const TSharedPtr<FJsonObject>* B=nullptr;
        if(!Root->TryGetObjectField(Name,B))return Fail(Name,Name,TEXT("missing"));
        Out=B->Get();
        return true;
    };
    const FJsonObject* B=nullptr;
    double V=0;
    // The store.
    if(!Block(TEXT("store"),B)||!Num(*B,TEXT("store"),TEXT("cap"),0,FTieCaps::Cap,V))return false;
    Cap=int(V);
    if(!Num(*B,TEXT("store"),TEXT("max"),1,30000,V))return false;
    Max=int(V);
    if(!Num(*B,TEXT("store"),TEXT("minFade"),0.001,1,MinFade))return false;
    // Bases by kinship.
    if(!Block(TEXT("bases"),B))return false;
    for(int K=0;K<int(ETieKin::Count);K++){
        if(!Num(*B,TEXT("bases"),KinNames[K],-Max,Max,V))return false;
        Base[K]=int(V);
    }
    for(const auto& Pair:B->Values)if(Named(KinNames,FString(Pair.Key))<0)return Fail(TEXT("bases"),FString(Pair.Key),TEXT("unknown kinship"));
    for(int K:Base){BaseLow=FMath::Min(BaseLow,K);BaseHigh=FMath::Max(BaseHigh,K);}
    // Fading by target kind.
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    if(!Root->TryGetArrayField(TEXT("fade"),List))return Fail(TEXT("fade"),TEXT("fade"),TEXT("missing"));
    bool Faded[int(ETieTarget::Count)]{};
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FString Name;
        if(!Row||!Row->TryGetStringField(TEXT("target"),Name))return Fail(FString::Printf(TEXT("fade %d"),I),TEXT("target"),TEXT("missing"));
        const int T=Named(TargetNames,Name);
        const FString Id=TEXT("fade ")+Name;
        if(T<0)return Fail(Id,TEXT("target"),TEXT("unknown target ")+Name);
        if(Faded[T])return Fail(Id,TEXT("target"),TEXT("duplicate"));
        Faded[T]=true;
        auto& F=Fade[T];
        if(!Num(*Row,Id,TEXT("up"),0,Max,F.Up)||!Num(*Row,Id,TEXT("down"),0,Max,F.Down)||!Axis(*Row,Id,TEXT("axis"),F.Axis))return false;
        if(F.Axis>=0&&(!Num(*Row,Id,TEXT("upScale"),-1,1,F.UpScale)||!Num(*Row,Id,TEXT("downScale"),-1,1,F.DownScale)))return false;
    }
    for(int T=0;T<int(ETieTarget::Count);T++)if(!Faded[T])return Fail(TEXT("fade"),TargetNames[T],TEXT("missing: every target kind fades"));
    // Regard kept inside the house; standing.
    if(!Block(TEXT("inside"),B)||!Axis(*B,TEXT("inside"),TEXT("axis"),InsideAxis)||!Num(*B,TEXT("inside"),TEXT("scale"),-1,1,InsideScale))return false;
    if(!Block(TEXT("standing"),B)||!Axis(*B,TEXT("standing"),TEXT("axis"),StandingAxis)||!Num(*B,TEXT("standing"),TEXT("scale"),-1,1,StandingScale)||
       !Num(*B,TEXT("standing"),TEXT("unit"),1,1e6,StandingUnit))return false;
    if(!Num(*B,TEXT("standing"),TEXT("days"),1,365,V))return false;
    StandingDays=int(V);
    if(!Num(*B,TEXT("standing"),TEXT("leaders"),0,16,V))return false;
    Leaders=int(V);
    {
        // What standing sums: others' esteem (the deeds they owe a person) or their whole stored regard (the old sum).
        FString Counts;
        if(B->TryGetStringField(TEXT("counts"),Counts)){
            if(Counts!=TEXT("esteem")&&Counts!=TEXT("regard"))return Fail(TEXT("standing"),TEXT("counts"),TEXT("needs esteem or regard"));
            StandingEsteem=Counts==TEXT("esteem");
        }
        Ids+=FString::Printf(TEXT("standing.counts:%d|"),StandingEsteem);
    }
    // Event rows.
    if(!Root->TryGetArrayField(TEXT("events"),List)||List->Num()>FTieCaps::Events)
        return Fail(TEXT("file"),TEXT("events"),FString::Printf(TEXT("needs 0 to %d rows"),FTieCaps::Events));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FTieEventRow E;
        if(!Row||!Row->TryGetStringField(TEXT("id"),E.Id)||E.Id.IsEmpty())return Fail(FString::Printf(TEXT("event %d"),I),TEXT("id"),TEXT("missing"));
        if(Events.ContainsByPredicate([&](const FTieEventRow& X){return X.Id==E.Id;}))return Fail(E.Id,TEXT("id"),TEXT("duplicate"));
        FString Name;
        int K=0;
        if(!Row->TryGetStringField(TEXT("on"),Name)||(K=Named(EventNames,Name))<0)return Fail(E.Id,TEXT("on"),TEXT("unknown event ")+Name);
        E.On=ETieEvent(K);
        if(!Row->TryGetStringField(TEXT("holder"),Name)||(K=Named(RoleNames,Name))<0)return Fail(E.Id,TEXT("holder"),TEXT("needs doer or done"));
        E.Holder=ETieRole(K);
        if(!Row->TryGetStringField(TEXT("toward"),Name)||(K=Named(TowardNames,Name))<0)return Fail(E.Id,TEXT("toward"),TEXT("needs other, house, village or god"));
        E.Toward=ETieToward(K);
        if(E.On==ETieEvent::Act){
            if(E.Holder!=ETieRole::Done||E.Toward!=ETieToward::God)return Fail(E.Id,TEXT("toward"),TEXT("an act row moves the done's regard toward the god"));
            if(!Row->TryGetStringField(TEXT("act"),Name)||(E.Act=GodActOf(Name))<0)return Fail(E.Id,TEXT("act"),TEXT("unknown god act ")+Name);
            if(!Row->TryGetStringField(TEXT("need"),Name)||(K=Named(NeedNames,Name))<0)return Fail(E.Id,TEXT("need"),TEXT("needs none, food or eased"));
            E.Need=ETieNeed(K);
            if(!Num(*Row,E.Id,TEXT("low"),0,1,E.Low))return false;
        }else if(E.Toward==ETieToward::God)return Fail(E.Id,TEXT("toward"),TEXT("only an act row moves regard toward a god"));
        // Events with no second person (shared, granary, injured, ...) can only move regard toward the village; events
        // whose doer is leaving the living (bereaved, orphaned, inherited) cannot move regard toward that person.
        if(TieAlone(E.On)&&E.Toward!=ETieToward::Village)return Fail(E.Id,TEXT("toward"),TEXT("needs village for this event"));
        if(TieAlone(E.On)&&E.On!=ETieEvent::Shared&&E.Holder!=ETieRole::Done)return Fail(E.Id,TEXT("holder"),TEXT("needs done: this event has no doer"));
        if(TieDying(E.On)&&(E.Toward==ETieToward::Other||E.Holder!=ETieRole::Done))return Fail(E.Id,TEXT("toward"),TEXT("needs house or village, held by the done: the other is dying"));
        if(!Num(*Row,E.Id,TEXT("amount"),-Max,Max,E.Amount)||!Axis(*Row,E.Id,TEXT("axis"),E.Axis))return false;
        if(E.Amount==0)return Fail(E.Id,TEXT("amount"),TEXT("needs a nonzero regard"));
        if(E.Axis>=0&&!Num(*Row,E.Id,TEXT("scale"),-1,1,E.Scale))return false;
        if(E.Toward==ETieToward::Other&&(!Num(*Row,E.Id,TEXT("house"),0,1,E.House)||!Num(*Row,E.Id,TEXT("village"),0,1,E.Village)))return false;
        // Esteem: the share of a move toward the other person won by a deed the holder benefited from.
        if(Row->HasField(TEXT("esteem"))){
            if(E.Toward!=ETieToward::Other)return Fail(E.Id,TEXT("esteem"),TEXT("only a move toward the other person carries esteem"));
            if(!Num(*Row,E.Id,TEXT("esteem"),0,1,E.Esteem))return false;
            if(E.Amount<0&&E.Esteem>0)return Fail(E.Id,TEXT("esteem"),TEXT("a fall in regard carries no esteem"));
        }
        Ids+=FString::Printf(TEXT("e:%s:%d:%d:%d:%d:%d|"),*E.Id,int(E.On),int(E.Holder),int(E.Toward),E.Act,int(E.Need));
        On[int(E.On)].Add(uint8(Events.Num()));
        Events.Add(MoveTemp(E));
    }
    // Option weights.
    if(!Root->TryGetArrayField(TEXT("weights"),List)||List->Num()>FTieCaps::Weights)
        return Fail(TEXT("file"),TEXT("weights"),FString::Printf(TEXT("needs 0 to %d rows"),FTieCaps::Weights));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FString Name;
        if(!Row||!Row->TryGetStringField(TEXT("option"),Name))return Fail(FString::Printf(TEXT("weight %d"),I),TEXT("option"),TEXT("missing"));
        FTieWeight W;
        const FString Id=TEXT("weight ")+Name;
        if((W.Option=OptionOf(Name))<0||W.Option>=256)return Fail(Id,TEXT("option"),TEXT("unknown option ")+Name);
        if(WeightOf[W.Option]>=0)return Fail(Id,TEXT("option"),TEXT("duplicate"));
        struct FField {const TCHAR* Name;double* Out;};
        const FField Fields[]={{TEXT("regard"),&W.Regard},{TEXT("parents"),&W.Parents},{TEXT("standing"),&W.Standing},{TEXT("village"),&W.Village},{TEXT("house"),&W.House}};
        bool Any=false;
        for(const auto& F:Fields){
            if(!Row->HasField(F.Name))continue;
            if(!Num(*Row,Id,F.Name,-1000,1000,*F.Out))return false;
            Any|=*F.Out!=0;
        }
        for(const auto& Pair:Row->Values){
            const FString Key(Pair.Key);
            bool Known=Key==TEXT("option");
            for(const auto& F:Fields)Known|=Key==F.Name;
            if(!Known)return Fail(Id,Key,TEXT("unknown field"));
        }
        if(!Any)return Fail(Id,TEXT("regard"),TEXT("missing: a weight that moves nothing is a defect"));
        WeightOf[W.Option]=Weights.Add(W);
    }
    // Whom a person seeks first.
    if(!Root->TryGetArrayField(TEXT("seek"),List)||List->Num()>FTieCaps::Seeks)
        return Fail(TEXT("file"),TEXT("seek"),FString::Printf(TEXT("needs 0 to %d rows"),FTieCaps::Seeks));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FString Name;
        if(!Row||!Row->TryGetStringField(TEXT("act"),Name))return Fail(FString::Printf(TEXT("seek %d"),I),TEXT("act"),TEXT("missing"));
        const FString Id=TEXT("seek ")+Name;
        FTieSeek S;
        if((S.Act=ActOf(Name))<0||S.Act>=32)return Fail(Id,TEXT("act"),TEXT("unknown act ")+Name);
        if(SeekOf[S.Act]>=0)return Fail(Id,TEXT("act"),TEXT("duplicate"));
        if(!Num(*Row,Id,TEXT("regard"),-10,10,S.Regard)||!Num(*Row,Id,TEXT("standing"),-10,10,S.Standing)||!Num(*Row,Id,TEXT("least"),-Max,Max,V))return false;
        S.Least=int(V);
        if(!Row->TryGetBoolField(TEXT("leaders"),S.Leaders))return Fail(Id,TEXT("leaders"),TEXT("needs true or false"));
        Ids+=FString::Printf(TEXT("s:%d:%d|"),S.Act,S.Leaders);
        SeekOf[S.Act]=Seeks.Add(S);
    }
    if(!Block(TEXT("ask"),B)||!Num(*B,TEXT("ask"),TEXT("floor"),-Max,Max,V))return false;
    AskFloor=int(V);
    if(!Block(TEXT("take"),B)||!Num(*B,TEXT("take"),TEXT("days"),0,30,TakeDays)||!Num(*B,TEXT("take"),TEXT("leaveDays"),0,30,TakeLeaveDays)||
       !Num(*B,TEXT("take"),TEXT("fromDays"),0,60,TakeFromDays))return false;
    // Inheritance.
    if(!Block(TEXT("heirs"),B))return false;
    {
        const TArray<TSharedPtr<FJsonValue>>* Order=nullptr;
        if(!B->TryGetArrayField(TEXT("order"),Order)||Order->Num()>FTieCaps::Heirs)return Fail(TEXT("heirs"),TEXT("order"),FString::Printf(TEXT("needs 0 to %d rows"),FTieCaps::Heirs));
        for(int I=0;I<Order->Num();I++){
            const auto Row=(*Order)[I]->AsObject();
            FString Name;
            const FString Id=FString::Printf(TEXT("heir %d"),I);
            int K=0;
            if(!Row||!Row->TryGetStringField(TEXT("who"),Name)||(K=Named(HeirNames,Name))<0)return Fail(Id,TEXT("who"),TEXT("needs partner, child, house or granary"));
            if(Heirs.Contains(ETieHeir(K)))return Fail(Id,TEXT("who"),TEXT("duplicate"));
            Row->TryGetBoolField(TEXT("adult"),HeirAdult[I]);
            Heirs.Add(ETieHeir(K));
            Ids+=FString::Printf(TEXT("h:%d:%d|"),K,HeirAdult[I]);
        }
        if(!Heirs.IsEmpty()&&Heirs.Last()!=ETieHeir::Granary)return Fail(TEXT("heirs"),TEXT("order"),TEXT("the last heir must be the granary, so every death names one"));
        if(!Num(*B,TEXT("heirs"),TEXT("regardShare"),0,1,RegardShare))return false;
        if(B->HasField(TEXT("esteemShare"))&&!Num(*B,TEXT("heirs"),TEXT("esteemShare"),0,1,HeirEsteem))return false;
    }
    if(!Num(*Root,TEXT("file"),TEXT("upbringing"),0,1,Upbringing))return false;
    if(!Block(TEXT("words"),B)||!Num(*B,TEXT("words"),TEXT("close"),0,Max,V))return false;
    Close=int(V);
    if(!Num(*B,TEXT("words"),TEXT("resent"),-Max,0,V))return false;
    Resent=int(V);
    if(!Num(*B,TEXT("words"),TEXT("believe"),0,Max,V))return false;
    Believe=int(V);
    if(Cap<=0&&(!Events.IsEmpty()||RegardShare>0||Upbringing>0))return Fail(TEXT("store"),TEXT("cap"),TEXT("needs at least 1 when any row stores a tie"));
    bool Bases=false;
    for(int K:Base)Bases|=K!=0;
    Active=!Events.IsEmpty()||!Weights.IsEmpty()||!Seeks.IsEmpty()||!Heirs.IsEmpty()||Bases;
    return true;
}
}
