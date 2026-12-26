#include "FolkMind.h"
#include "Soul.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace Biosphere
{
namespace
{
const TCHAR* SourceNames[]={TEXT("food"),TEXT("rest"),TEXT("warmth"),TEXT("craft"),TEXT("neighbours"),TEXT("asker"),TEXT("care"),TEXT("constant"),TEXT("meter"),TEXT("grudge"),TEXT("store")};
static_assert(UE_ARRAY_COUNT(SourceNames)==int(ENeedSource::Count));
const TCHAR* WhileNames[]={TEXT("unpartnered"),TEXT("childless"),TEXT("household"),TEXT("alone")};
static_assert(UE_ARRAY_COUNT(WhileNames)==int(EMindWhile::Count));
const TCHAR* RoleNames[]={TEXT("doer"),TEXT("done"),TEXT("any")};
const TCHAR* HolderNames[]={TEXT("doer"),TEXT("done")};
const TCHAR* AboutNames[]={TEXT("other"),TEXT("detail"),TEXT("god"),TEXT("none")};
const TCHAR* MindKinNames[]={TEXT("partner"),TEXT("child"),TEXT("parent"),TEXT("sibling")};
static_assert(UE_ARRAY_COUNT(MindKinNames)==int(EMindKin::Count));
const TCHAR* ActNeedNames[]={TEXT("none"),TEXT("food"),TEXT("eased")};
const TCHAR* ScaleNames[]={TEXT("yield"),TEXT("tiredness"),TEXT("rations"),TEXT("risk"),TEXT("ageing"),TEXT("fertility"),TEXT("learning"),TEXT("making"),TEXT("finding"),TEXT("esteem"),TEXT("memory")};
static_assert(UE_ARRAY_COUNT(ScaleNames)==int(EFolkScale::Count));
const TCHAR* RuleNames[]={TEXT("foraging"),TEXT("gathering"),TEXT("building"),TEXT("making"),TEXT("finding"),TEXT("tiredness"),TEXT("rations"),
    TEXT("learning"),TEXT("studying"),TEXT("teaching"),TEXT("courting"),TEXT("asking"),TEXT("conceiving")};
static_assert(UE_ARRAY_COUNT(RuleNames)==int(EBodyRule::Count));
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
// Fields a row may carry; anything else is a typo and fails.
bool Known(const FJsonObject& O,std::initializer_list<const TCHAR*> Fields,FString& Unknown)
{
    for(const auto& Pair:O.Values){
        const FString Key(Pair.Key);
        if(Key.StartsWith(TEXT("$"))||Key==TEXT("label"))continue;
        bool Ok=false;
        for(const TCHAR* F:Fields)Ok|=Key==F;
        if(!Ok){Unknown=Key;return false;}
    }
    return true;
}
}
const TCHAR* FFolkMind::KinName(int Kin){return Kin>=0&&Kin<int(EMindKin::Count)?MindKinNames[Kin]:TEXT("?");}
int FFolkMind::Need(const FString& Name) const
{
    for(int I=0;I<Needs.Num();I++)if(Needs[I].Id==Name||Needs[I].Also.Contains(Name))return I;
    return INDEX_NONE;
}
bool FFolkMind::ParseNeeds(const FString& Text,TFunctionRef<int(const FString&)> ActOf,FString& Error,const TCHAR* File)
{
    const FFail Fail{Error,File};
    Needs.Reset();Meters=0;CraftExplore=-1;GrudgeRow=-1;Ids.Reset();
    for(auto& L:EaseOn)L.Reset();
    for(auto& L:EaseOfAct)L.Reset();
    for(auto& L:EaseWhile)L.Reset();
    TSharedPtr<FJsonObject> Root;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root)return Fail(TEXT("file"),TEXT("file"),TEXT("not JSON"));
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    if(!Root->TryGetArrayField(TEXT("needs"),List)||List->IsEmpty()||List->Num()>FMindCaps::Needs)
        return Fail(TEXT("file"),TEXT("needs"),FString::Printf(TEXT("needs 1 to %d rows"),FMindCaps::Needs));
    auto Num=[&](const FJsonObject& O,const FString& Row,const TCHAR* Field,double Lo,double Hi,double& Out){
        if(!O.TryGetNumberField(Field,Out)||!FMath::IsFinite(Out)||Out<Lo||Out>Hi)return Fail(Row,Field,Range(Lo,Hi));
        Ids+=FString::Printf(TEXT("%s.%s:%g|"),*Row,Field,Out);
        return true;
    };
    TArray<FString> Explore; // craft rows' explore names, resolved once every row is known
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FNeedRow N;
        if(!Row||!Row->TryGetStringField(TEXT("id"),N.Id)||N.Id.IsEmpty())return Fail(FString::Printf(TEXT("need %d"),I),TEXT("id"),TEXT("missing"));
        if(Need(N.Id)>=0)return Fail(N.Id,TEXT("id"),TEXT("duplicate"));
        FString Unknown;
        if(!Known(*Row,{TEXT("id"),TEXT("felt"),TEXT("also"),TEXT("source"),TEXT("level"),TEXT("floor"),TEXT("young"),TEXT("explore"),TEXT("rise"),TEXT("axis"),TEXT("scale"),
            TEXT("trait"),TEXT("traitPower"),TEXT("ages"),TEXT("risesWhile"),TEXT("eases"),TEXT("wake"),TEXT("start"),TEXT("born"),TEXT("mood"),TEXT("full")},Unknown))
            return Fail(N.Id,Unknown,TEXT("unknown field"));
        const TArray<TSharedPtr<FJsonValue>>* Also=nullptr;
        if(Row->TryGetArrayField(TEXT("also"),Also))for(const auto& A:*Also){
            const FString Name=A->AsString();
            if(Name.IsEmpty()||Need(Name)>=0||Name==N.Id)return Fail(N.Id,TEXT("also"),TEXT("needs names no other row uses"));
            N.Also.Add(Name);
        }
        if(!Row->TryGetStringField(TEXT("label"),N.Label)||N.Label.IsEmpty())return Fail(N.Id,TEXT("label"),TEXT("missing: the need's words"));
        {const TSharedPtr<FJsonValue> FeltField=Row->TryGetField(TEXT("felt"));if(!FeltField||FeltField->Type!=EJson::Boolean)return Fail(N.Id,TEXT("felt"),TEXT("needs true (a need the person feels) or false (a context row)"));}
        if(!Row->TryGetBoolField(TEXT("felt"),N.Felt))return Fail(N.Id,TEXT("felt"),TEXT("needs true (a need the person feels) or false (a context row)"));
        FString Name;
        int K=0;
        if(!Row->TryGetStringField(TEXT("source"),Name)||(K=Named(SourceNames,Name))<0)
            return Fail(N.Id,TEXT("source"),TEXT("needs food, rest, warmth, craft, neighbours, asker, care, constant, meter, grudge or store"));
        N.Source=ENeedSource(K);
        double V=0;
        switch(N.Source){
        case ENeedSource::Constant: if(!Num(*Row,N.Id,TEXT("level"),0,1000,V))return false;N.Level=int(V);break;
        case ENeedSource::Grudge: if(!Num(*Row,N.Id,TEXT("full"),1,63,N.Full))return false;if(GrudgeRow<0)GrudgeRow=I;break;
        case ENeedSource::Store: if(!Num(*Row,N.Id,TEXT("full"),.5,1000,N.Full))return false;break;
        case ENeedSource::Care:
            if(!Num(*Row,N.Id,TEXT("floor"),0,1000,V))return false;N.Floor=int(V);
            if(!Num(*Row,N.Id,TEXT("young"),0,1000,V))return false;N.Young=int(V);
            break;
        case ENeedSource::Craft:
            if(!Row->TryGetStringField(TEXT("explore"),Name)||Name.IsEmpty())return Fail(N.Id,TEXT("explore"),TEXT("missing: the need row that drives handling an unknown material"));
            Explore.Add(Name);
            break;
        case ENeedSource::Meter:{
            if(Meters>=FMindCaps::Meters)return Fail(N.Id,TEXT("source"),FString::Printf(TEXT("at most %d meters"),FMindCaps::Meters));
            N.Meter=Meters;
            MeterRow[Meters++]=I;
            if(!Num(*Row,N.Id,TEXT("rise"),0,255,N.Rise))return false;
            N.Rise256=FMath::RoundToInt(N.Rise*256);
            if(Row->TryGetStringField(TEXT("axis"),Name)){
                if((N.Axis=FFolkTies::AxisOf(Name))<0)return Fail(N.Id,TEXT("axis"),TEXT("unknown axis ")+Name);
                if(!Num(*Row,N.Id,TEXT("scale"),-1,1,N.AxisScale))return false;
            }
            if(Row->TryGetStringField(TEXT("trait"),Name)){
                if((N.Trait=Named(ScaleNames,Name))<0)return Fail(N.Id,TEXT("trait"),TEXT("unknown trait rule ")+Name);
                N.TraitPower=1;
                if(Row->HasField(TEXT("traitPower"))&&!Num(*Row,N.Id,TEXT("traitPower"),0,4,N.TraitPower))return false;
            }
            const TArray<TSharedPtr<FJsonValue>>* Ages=nullptr;
            if(Row->TryGetArrayField(TEXT("ages"),Ages)){
                if(Ages->IsEmpty()||Ages->Num()>FMindCaps::Bands)return Fail(N.Id,TEXT("ages"),FString::Printf(TEXT("needs 1 to %d bands"),FMindCaps::Bands));
                for(int B=0;B<Ages->Num();B++){
                    const auto Band=(*Ages)[B]->AsObject();
                    const FString Id=FString::Printf(TEXT("%s ages %d"),*N.Id,B);
                    if(!Band)return Fail(Id,TEXT("from"),TEXT("needs { from, factor }"));
                    if(!Num(*Band,Id,TEXT("from"),0,1000,N.BandFrom[B])||!Num(*Band,Id,TEXT("factor"),0,10,N.BandFactor[B]))return false;
                    if(B&&N.BandFrom[B]<=N.BandFrom[B-1])return Fail(Id,TEXT("from"),TEXT("bands must start in rising order"));
                }
                N.Bands=Ages->Num();
            }
            const TArray<TSharedPtr<FJsonValue>>* While=nullptr;
            if(Row->TryGetArrayField(TEXT("risesWhile"),While))for(const auto& W:*While){
                const int C=Named(WhileNames,W->AsString());
                if(C<0)return Fail(N.Id,TEXT("risesWhile"),TEXT("unknown condition ")+W->AsString());
                N.RisesWhile|=uint8(1u<<C);
            }
            const TArray<TSharedPtr<FJsonValue>>* Eases=nullptr;
            if(Row->TryGetArrayField(TEXT("eases"),Eases)){
                if(Eases->Num()>FMindCaps::Eases)return Fail(N.Id,TEXT("eases"),FString::Printf(TEXT("at most %d"),FMindCaps::Eases));
                for(int E=0;E<Eases->Num();E++){
                    const auto Ease=(*Eases)[E]->AsObject();
                    const FString Id=FString::Printf(TEXT("%s eases %d"),*N.Id,E);
                    if(!Ease)return Fail(Id,TEXT("amount"),TEXT("needs an object"));
                    if(!Known(*Ease,{TEXT("on"),TEXT("role"),TEXT("act"),TEXT("while"),TEXT("amount")},Unknown))return Fail(Id,Unknown,TEXT("unknown field"));
                    FNeedEase X;
                    int Kinds=0;
                    if(Ease->TryGetStringField(TEXT("on"),Name)){
                        Kinds++;
                        const int Ev=FFolkTies::EventOf(Name);
                        if(Ev<0)return Fail(Id,TEXT("on"),TEXT("unknown event ")+Name);
                        X.On=ETieEvent(Ev);
                        if(Ease->TryGetStringField(TEXT("role"),Name)){
                            const int R=Named(RoleNames,Name);
                            if(R<0)return Fail(Id,TEXT("role"),TEXT("needs doer, done or any"));
                            X.Role=EEaseRole(R);
                        }
                    }
                    if(Ease->TryGetStringField(TEXT("act"),Name)){
                        Kinds++;
                        if((X.Act=ActOf(Name))<0||X.Act>=32)return Fail(Id,TEXT("act"),TEXT("unknown act ")+Name);
                    }
                    if(Ease->TryGetStringField(TEXT("while"),Name)){
                        Kinds++;
                        if((X.While=Named(WhileNames,Name))<0)return Fail(Id,TEXT("while"),TEXT("unknown condition ")+Name);
                    }
                    if(Kinds!=1)return Fail(Id,TEXT("on"),TEXT("needs exactly one of on, act or while"));
                    if(!Num(*Ease,Id,TEXT("amount"),0,255,V))return false;
                    if(V<=0)return Fail(Id,TEXT("amount"),TEXT("needs a positive number of ticks"));
                    X.Amount=FMath::RoundToInt(V*256);
                    const uint8 Pair[2]={uint8(I),uint8(N.Eases.Num())};
                    if(X.On!=ETieEvent::Count)EaseOn[int(X.On)].Add({Pair[0],Pair[1]});
                    else if(X.Act>=0)EaseOfAct[X.Act].Add({Pair[0],Pair[1]});
                    else EaseWhile[N.Meter].Add({Pair[0],Pair[1]});
                    Ids+=FString::Printf(TEXT("ease:%s:%d:%d:%d:%d|"),*Id,int(X.On),int(X.Role),X.Act,X.While);
                    N.Eases.Add(X);
                }
            }
            if(!Num(*Row,N.Id,TEXT("wake"),0,1000,V))return false;
            N.Wake=int(V);N.Wake256=FMath::RoundToInt(V*255*256/1000.);
            if(Row->HasField(TEXT("start"))){if(!Num(*Row,N.Id,TEXT("start"),0,1000,V))return false;N.Start=int(V);}
            if(Row->HasField(TEXT("born"))){if(!Num(*Row,N.Id,TEXT("born"),0,1000,V))return false;N.Born=int(V);}
            break;
        }
        default: break;
        }
        if(N.Source!=ENeedSource::Meter)
            for(const TCHAR* F:{TEXT("rise"),TEXT("axis"),TEXT("trait"),TEXT("ages"),TEXT("risesWhile"),TEXT("eases"),TEXT("wake"),TEXT("start"),TEXT("born")})
                if(Row->HasField(F))return Fail(N.Id,F,TEXT("only a meter row has this field"));
        const TSharedPtr<FJsonObject>* Mood=nullptr;
        if(Row->TryGetObjectField(TEXT("mood"),Mood)){
            const FString Id=N.Id+TEXT(" mood");
            if(!Num(**Mood,Id,TEXT("weight"),0,200,N.Mood)||!Num(**Mood,Id,TEXT("from"),0,999,V))return false;
            N.MoodFrom=int(V);
        }
        Ids+=FString::Printf(TEXT("n:%s:%d|"),*N.Id,int(N.Source));
        Needs.Add(MoveTemp(N));
    }
    MoodRows.Reset();
    for(int I=0;I<Needs.Num();I++)if(Needs[I].Mood>0)MoodRows.Add(uint8(I));
    WhileUsed=0;
    for(const auto& N:Needs){WhileUsed|=N.RisesWhile;for(const auto& E:N.Eases)if(E.While>=0)WhileUsed|=uint8(1<<E.While);}
    int Craft=0;
    for(auto& N:Needs)if(N.Source==ENeedSource::Craft){
        if((N.Explore=Need(Explore[Craft++]))<0)return Fail(N.Id,TEXT("explore"),TEXT("unknown need ")+Explore[Craft-1]);
        if(CraftExplore<0)CraftExplore=N.Explore;
    }
    return true;
}
bool FFolkMind::ParseMind(const FString& Text,TFunctionRef<int(const FString&)> OptionOf,TFunctionRef<int(const FString&)> GodActOf,FString& Error,const TCHAR* File)
{
    const FFail Fail{Error,File};
    MoodBase=0;MoodScale=100;MoodWords.Reset();MoodTilts.Reset();MoodRules.Reset();MoodRuleBits=0;Memories.Reset();Cap=0;Shuns=false;RegardUnit=500;
    for(int& T:MoodTiltOf)T=INDEX_NONE;
    for(int R=0;R<int(EBodyRule::Count);R++)RuleLow[R]=RuleHigh[R]=1.f;
    for(auto& L:MemoryOn)L.Reset();
    TSharedPtr<FJsonObject> Root;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root)return Fail(TEXT("file"),TEXT("file"),TEXT("not JSON"));
    auto Num=[&](const FJsonObject& O,const FString& Row,const TCHAR* Field,double Lo,double Hi,double& Out){
        if(!O.TryGetNumberField(Field,Out)||!FMath::IsFinite(Out)||Out<Lo||Out>Hi)return Fail(Row,Field,Range(Lo,Hi));
        Ids+=FString::Printf(TEXT("%s.%s:%g|"),*Row,Field,Out);
        return true;
    };
    FString Unknown,Name;
    double V=0;
    // Mood.
    const TSharedPtr<FJsonObject>* Block=nullptr;
    if(!Root->TryGetObjectField(TEXT("mood"),Block))return Fail(TEXT("mood"),TEXT("mood"),TEXT("missing"));
    const FJsonObject& M=**Block;
    if(!Num(M,TEXT("mood"),TEXT("base"),-100,100,MoodBase)||!Num(M,TEXT("mood"),TEXT("scale"),1,1000,MoodScale))return false;
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    // Mood words: bands from a mood upward; the first takes every mood below the second.
    if(!M.TryGetArrayField(TEXT("words"),List)||List->IsEmpty()||List->Num()>FMindCaps::Bands)
        return Fail(TEXT("mood"),TEXT("words"),FString::Printf(TEXT("needs 1 to %d bands { from, word }"),FMindCaps::Bands));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        const FString Id=FString::Printf(TEXT("mood word %d"),I);
        FString Word;
        if(!Row||!Row->TryGetStringField(TEXT("word"),Word)||Word.IsEmpty())return Fail(Id,TEXT("word"),TEXT("missing"));
        if(!Known(*Row,{TEXT("from"),TEXT("word")},Unknown))return Fail(Id,Unknown,TEXT("unknown field"));
        if(!Num(*Row,Id,TEXT("from"),-1000,1000,V))return false;
        if(V!=FMath::FloorToDouble(V))return Fail(Id,TEXT("from"),TEXT("needs whole mood points"));
        if(I&&int(V)<=MoodWords.Last().Key)return Fail(Id,TEXT("from"),TEXT("bands must start in rising order"));
        MoodWords.Add({int(V),Word});
    }
    if(!M.TryGetArrayField(TEXT("tilts"),List)||List->Num()>256)return Fail(TEXT("mood"),TEXT("tilts"),TEXT("missing"));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        if(!Row||!Row->TryGetStringField(TEXT("option"),Name))return Fail(FString::Printf(TEXT("mood tilt %d"),I),TEXT("option"),TEXT("missing"));
        const FString Id=TEXT("mood tilt ")+Name;
        FMoodTilt T;
        if((T.Option=OptionOf(Name))<0||T.Option>=256)return Fail(Id,TEXT("option"),TEXT("unknown option ")+Name);
        if(MoodTiltOf[T.Option]>=0)return Fail(Id,TEXT("option"),TEXT("duplicate"));
        if(!Known(*Row,{TEXT("option"),TEXT("low"),TEXT("high")},Unknown))return Fail(Id,Unknown,TEXT("unknown field"));
        if(!Num(*Row,Id,TEXT("low"),-1000,1000,T.Low)||!Num(*Row,Id,TEXT("high"),-1000,1000,T.High))return false;
        if(T.Low==0&&T.High==0)return Fail(Id,TEXT("low"),TEXT("a tilt that moves nothing is a defect"));
        MoodTiltOf[T.Option]=MoodTilts.Add(T);
    }
    if(!M.TryGetArrayField(TEXT("rules"),List)||List->Num()>int(EBodyRule::Count))return Fail(TEXT("mood"),TEXT("rules"),TEXT("missing"));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        if(!Row||!Row->TryGetStringField(TEXT("rule"),Name))return Fail(FString::Printf(TEXT("mood rule %d"),I),TEXT("rule"),TEXT("missing"));
        const FString Id=TEXT("mood rule ")+Name;
        FMoodRule R;
        if((R.Rule=Named(RuleNames,Name))<0)return Fail(Id,TEXT("rule"),TEXT("unknown rule ")+Name);
        if(MoodRuleBits>>R.Rule&1)return Fail(Id,TEXT("rule"),TEXT("duplicate"));
        if(!Known(*Row,{TEXT("rule"),TEXT("low"),TEXT("high")},Unknown))return Fail(Id,Unknown,TEXT("unknown field"));
        if(!Num(*Row,Id,TEXT("low"),.1,3,R.Low)||!Num(*Row,Id,TEXT("high"),.1,3,R.High))return false;
        if(R.Low==1&&R.High==1)return Fail(Id,TEXT("low"),TEXT("a rule factor that moves nothing is a defect"));
        MoodRuleBits|=1u<<R.Rule;RuleLow[R.Rule]=float(R.Low);RuleHigh[R.Rule]=float(R.High);
        MoodRules.Add(R);
    }
    // Memory.
    if(!Root->TryGetObjectField(TEXT("memory"),Block))return Fail(TEXT("memory"),TEXT("memory"),TEXT("missing"));
    if(!Num(**Block,TEXT("memory"),TEXT("cap"),0,FMindCaps::Cap,V))return false;
    Cap=int(V);
    if(!Num(**Block,TEXT("memory"),TEXT("regardUnit"),1,1000,RegardUnit))return false;
    TArray<TPair<int,FString>> StoryOf; // a memory row and the row its hearer takes, resolved the same way
    TArray<TPair<int,FString>> EndsOf; // a memory row and a row it ends, resolved once all rows are read
    if(!Root->TryGetArrayField(TEXT("memories"),List)||List->Num()>FMindCaps::Memories)
        return Fail(TEXT("file"),TEXT("memories"),FString::Printf(TEXT("needs 0 to %d rows"),FMindCaps::Memories));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FMemoryRow R;
        if(!Row||!Row->TryGetStringField(TEXT("id"),R.Id)||R.Id.IsEmpty())return Fail(FString::Printf(TEXT("memory %d"),I),TEXT("id"),TEXT("missing"));
        if(Memories.ContainsByPredicate([&](const FMemoryRow& X){return X.Id==R.Id;}))return Fail(R.Id,TEXT("id"),TEXT("duplicate"));
        if(!Known(*Row,{TEXT("id"),TEXT("text"),TEXT("on"),TEXT("holder"),TEXT("about"),TEXT("kin"),TEXT("act"),TEXT("need"),TEXT("low"),TEXT("feeling"),TEXT("lasts"),
            TEXT("keep"),TEXT("axis"),TEXT("scale"),TEXT("byRegard"),TEXT("tilts"),TEXT("other"),TEXT("drift"),TEXT("cause"),TEXT("shun"),TEXT("ends"),TEXT("wrong"),TEXT("awe"),TEXT("story")},Unknown))return Fail(R.Id,Unknown,TEXT("unknown field"));
        if(!Row->TryGetStringField(TEXT("text"),R.Text)||R.Text.IsEmpty())return Fail(R.Id,TEXT("text"),TEXT("missing: the words the journal uses"));
        int K=0;
        if(!Row->TryGetStringField(TEXT("on"),Name)||(K=FFolkTies::EventOf(Name))<0)return Fail(R.Id,TEXT("on"),TEXT("unknown event ")+Name);
        R.On=ETieEvent(K);
        if(!Row->TryGetStringField(TEXT("holder"),Name)||(K=Named(HolderNames,Name))<0)return Fail(R.Id,TEXT("holder"),TEXT("needs doer or done"));
        R.Holder=ETieRole(K);
        if(!Row->TryGetStringField(TEXT("about"),Name)||(K=Named(AboutNames,Name))<0)return Fail(R.Id,TEXT("about"),TEXT("needs other, detail, god or none"));
        R.About=EMemoryAbout(K);
        const bool Alone=TieAlone(R.On),Dying=TieDying(R.On);
        if((Alone||Dying)&&R.Holder!=ETieRole::Done)return Fail(R.Id,TEXT("holder"),TEXT("needs done for this event"));
        if(Alone&&R.About==EMemoryAbout::Other)return Fail(R.Id,TEXT("about"),TEXT("this event has no other party"));
        if(R.About==EMemoryAbout::God&&R.On!=ETieEvent::Act&&R.On!=ETieEvent::Told)return Fail(R.Id,TEXT("about"),TEXT("only an act or a story has a god"));
        const bool Detailed=R.On==ETieEvent::Injured||R.On==ETieEvent::FellIll||R.On==ETieEvent::Recovered||R.On==ETieEvent::Discovered;
        if(R.About==EMemoryAbout::Detail&&!Detailed)return Fail(R.Id,TEXT("about"),TEXT("this event has no detail to remember"));
        if(Row->TryGetStringField(TEXT("kin"),Name)){
            if(R.On!=ETieEvent::Bereaved&&R.On!=ETieEvent::Orphaned)return Fail(R.Id,TEXT("kin"),TEXT("only bereaved and orphaned rows name kin"));
            if((R.Kin=Named(MindKinNames,Name))<0)return Fail(R.Id,TEXT("kin"),TEXT("needs partner, child, parent or sibling"));
        }
        if(R.On==ETieEvent::Act){
            if(Row->TryGetStringField(TEXT("act"),Name)&&(R.Act=GodActOf(Name))<0)return Fail(R.Id,TEXT("act"),TEXT("unknown god act ")+Name);
            if(!Row->TryGetStringField(TEXT("need"),Name)||(K=Named(ActNeedNames,Name))<0)return Fail(R.Id,TEXT("need"),TEXT("needs none, food or eased"));
            R.Need=ETieNeed(K);
            if(!Num(*Row,R.Id,TEXT("low"),0,1,R.Low))return false;
        }else if(Row->HasField(TEXT("act"))||Row->HasField(TEXT("need")))return Fail(R.Id,TEXT("act"),TEXT("only an act row names a god act or a need"));
        if(!Num(*Row,R.Id,TEXT("feeling"),-FFolkMemory::MaxFeeling,FFolkMemory::MaxFeeling,R.Feeling))return false;
        if(!Num(*Row,R.Id,TEXT("lasts"),1,10000,V))return false;
        R.Lasts=int(V);
        if(!Num(*Row,R.Id,TEXT("keep"),0,1000,V))return false;
        R.Keep=int(V);
        if(Row->TryGetStringField(TEXT("axis"),Name)){
            if((R.Axis=FFolkTies::AxisOf(Name))<0)return Fail(R.Id,TEXT("axis"),TEXT("unknown axis ")+Name);
            if(!Num(*Row,R.Id,TEXT("scale"),-1,1,R.Scale))return false;
        }
        Row->TryGetBoolField(TEXT("byRegard"),R.ByRegard);
        if(Row->TryGetStringField(TEXT("other"),R.Other)){
            if(R.About!=EMemoryAbout::Other)return Fail(R.Id,TEXT("other"),TEXT("only a memory about another person has their words"));
            if(!R.Other.Contains(TEXT("{holder}")))return Fail(R.Id,TEXT("other"),TEXT("needs {holder}, the one who remembers"));
        }
        if(R.ByRegard&&R.About!=EMemoryAbout::Other)return Fail(R.Id,TEXT("byRegard"),TEXT("needs about other"));
        // The feeling must fit a memory's byte at its largest: no clamp hides an overflow.
        const double Most=FMath::Abs(R.Feeling)*(R.Axis>=0?1.+FMath::Abs(R.Scale):1.)*(R.ByRegard?1000./RegardUnit:1.);
        if(Most>FFolkMemory::MaxFeeling)return Fail(R.Id,TEXT("feeling"),FString::Printf(TEXT("can reach %.0f, beyond a memory's -%d..%d"),Most,FFolkMemory::MaxFeeling,FFolkMemory::MaxFeeling));
        const TArray<TSharedPtr<FJsonValue>>* Tilts=nullptr;
        if(Row->TryGetArrayField(TEXT("tilts"),Tilts)){
            if(Tilts->Num()>FMindCaps::Tilts)return Fail(R.Id,TEXT("tilts"),FString::Printf(TEXT("at most %d"),FMindCaps::Tilts));
            for(int T=0;T<Tilts->Num();T++){
                const auto Tilt=(*Tilts)[T]->AsObject();
                const FString Id=FString::Printf(TEXT("%s tilt %d"),*R.Id,T);
                FMemoryTilt X;
                if(!Tilt||!Tilt->TryGetStringField(TEXT("option"),Name))return Fail(Id,TEXT("option"),TEXT("missing"));
                if(!Known(*Tilt,{TEXT("option"),TEXT("amount"),TEXT("axis"),TEXT("scale")},Unknown))return Fail(Id,Unknown,TEXT("unknown field"));
                if(Name==TEXT("same")){
                    if(R.On!=ETieEvent::Injured||R.About!=EMemoryAbout::Detail)return Fail(Id,TEXT("option"),TEXT("same needs an injured row about the detail (the task)"));
                    X.Same=true;
                }else if((X.Option=OptionOf(Name))<0||X.Option>=256)return Fail(Id,TEXT("option"),TEXT("unknown option ")+Name);
                if(!Num(*Tilt,Id,TEXT("amount"),-1000,1000,X.Amount))return false;
                if(X.Amount==0)return Fail(Id,TEXT("amount"),TEXT("a tilt that moves nothing is a defect"));
                if(Tilt->TryGetStringField(TEXT("axis"),Name)){
                    if((X.Axis=FFolkTies::AxisOf(Name))<0)return Fail(Id,TEXT("axis"),TEXT("unknown axis ")+Name);
                    if(!Num(*Tilt,Id,TEXT("scale"),-1,1,X.Scale))return false;
                }
                Ids+=FString::Printf(TEXT("t:%s:%d:%d|"),*Id,X.Option,X.Same);
                R.Tilts.Add(X);
            }
        }
        // Drift: a long-term nudge to the holder's soul when this memory forms or refreshes at or past its repeat gate
        // (SoulSketcher R97: axis_drift, |deltaQ| <= 15 per mutation, repetition-gated, never a rewrite).
        const TArray<TSharedPtr<FJsonValue>>* Drifts=nullptr;
        if(Row->TryGetArrayField(TEXT("drift"),Drifts)){
            if(Drifts->Num()>Biosphere::SoulAxes)return Fail(R.Id,TEXT("drift"),FString::Printf(TEXT("at most %d"),Biosphere::SoulAxes));
            for(int D=0;D<Drifts->Num();D++){
                const auto Item=(*Drifts)[D]->AsObject();
                const FString Id=FString::Printf(TEXT("%s drift %d"),*R.Id,D);
                FMemoryDrift X;
                if(!Item||!Item->TryGetStringField(TEXT("axis"),Name))return Fail(Id,TEXT("axis"),TEXT("missing"));
                if(!Known(*Item,{TEXT("axis"),TEXT("amount"),TEXT("from")},Unknown))return Fail(Id,Unknown,TEXT("unknown field"));
                if((X.Axis=FFolkTies::AxisOf(Name))<0)return Fail(Id,TEXT("axis"),TEXT("unknown axis ")+Name);
                if(R.Drift.ContainsByPredicate([&](const FMemoryDrift& Y){return Y.Axis==X.Axis;}))return Fail(Id,TEXT("axis"),TEXT("duplicate"));
                if(!Num(*Item,Id,TEXT("amount"),-FMindCaps::DriftMost,FMindCaps::DriftMost,V))return false;
                if(V!=FMath::RoundToDouble(V)||V==0)return Fail(Id,TEXT("amount"),FString::Printf(TEXT("needs a whole number, not 0, at most %d either way (SoulSketcher R97)"),FMindCaps::DriftMost));
                X.Amount=int(V);
                if(!Num(*Item,Id,TEXT("from"),1,FFolkMemory::MaxCount+1,V))return false;
                if(V!=FMath::RoundToDouble(V))return Fail(Id,TEXT("from"),TEXT("needs a whole number of times"));
                X.From=int(V);
                Ids+=FString::Printf(TEXT("d:%s:%d:%d:%d|"),*Id,X.Axis,X.Amount,X.From);
                R.Drift.Add(X);
            }
            if(!Row->TryGetStringField(TEXT("cause"),R.Cause)||R.Cause.IsEmpty())return Fail(R.Id,TEXT("cause"),TEXT("missing: a row that drifts a soul names its cause in words (\"robbed\")"));
        }else if(Row->HasField(TEXT("cause")))return Fail(R.Id,TEXT("cause"),TEXT("only a row with drift names a cause"));
        if(Row->HasField(TEXT("shun"))&&!Row->TryGetBoolField(TEXT("shun"),R.Shun))return Fail(R.Id,TEXT("shun"),TEXT("needs true or false"));
        if(R.Shun&&R.About!=EMemoryAbout::Other)return Fail(R.Id,TEXT("shun"),TEXT("needs about other: whom to keep away from"));
        Shuns|=R.Shun;
        if(Row->HasField(TEXT("wrong"))&&!Row->TryGetBoolField(TEXT("wrong"),R.Wrong))return Fail(R.Id,TEXT("wrong"),TEXT("needs true or false"));
        if(R.Wrong&&(R.About!=EMemoryAbout::Other||R.Feeling>=0))return Fail(R.Id,TEXT("wrong"),TEXT("a wrong is about another person and feels bad"));
        if(Row->HasField(TEXT("awe"))){
            if(!Num(*Row,R.Id,TEXT("awe"),1,100,V))return false;
            if(R.About!=EMemoryAbout::God)return Fail(R.Id,TEXT("awe"),TEXT("needs about god: whom they stand in awe of"));
            R.Awe=int(V);
        }
        if(Row->TryGetStringField(TEXT("story"),Name)){
            if(R.About!=EMemoryAbout::God)return Fail(R.Id,TEXT("story"),TEXT("needs about god: of whom the story tells"));
            StoryOf.Add({Memories.Num(),Name});
        }
        const TArray<TSharedPtr<FJsonValue>>* EndNames=nullptr;
        if(Row->TryGetArrayField(TEXT("ends"),EndNames)){
            if(R.About!=EMemoryAbout::Other)return Fail(R.Id,TEXT("ends"),TEXT("needs about other: whose wrong it ends"));
            for(const auto& E:*EndNames)EndsOf.Add({Memories.Num(),E->AsString()});
        }
        Ids+=FString::Printf(TEXT("m:%s:%d:%d:%d:%d:%d:%d|"),*R.Id,int(R.On),int(R.Holder),int(R.About),R.Kin,R.Act,R.Shun+2*R.Wrong);
        MemoryOn[int(R.On)].Add(uint8(Memories.Num()));
        Memories.Add(MoveTemp(R));
    }
    for(const auto& E:StoryOf){
        const int Heard=Memories.IndexOfByPredicate([&](const FMemoryRow& X){return X.Id==E.Value;});
        if(Heard<0||Memories[Heard].On!=ETieEvent::Told||Memories[Heard].Holder!=ETieRole::Done||Memories[Heard].About!=EMemoryAbout::God)
            return Fail(Memories[E.Key].Id,TEXT("story"),TEXT("needs a row on told, held by the done, about the god: ")+E.Value);
        Memories[E.Key].Story=Heard;
        Ids+=FString::Printf(TEXT("s:%d:%d|"),E.Key,Heard);
    }
    for(const auto& E:EndsOf){
        const int Ended=Memories.IndexOfByPredicate([&](const FMemoryRow& X){return X.Id==E.Value;});
        if(Ended<0)return Fail(Memories[E.Key].Id,TEXT("ends"),TEXT("unknown memory row ")+E.Value);
        if(Memories[Ended].About!=EMemoryAbout::Other)return Fail(Memories[E.Key].Id,TEXT("ends"),E.Value+TEXT(" is not about another person"));
        Memories[E.Key].Ends.Add(Ended);
        Ids+=FString::Printf(TEXT("e:%d:%d|"),E.Key,Ended);
    }
    if(Cap<=0&&!Memories.IsEmpty())return Fail(TEXT("memory"),TEXT("cap"),TEXT("needs at least 1 when any memory row exists"));
    // Upbringing (optional): finishing a day of raising nudges the child toward the raiser's current soul, Share of the
    // gap per axis, at most Most per axis per day (within the same R97 limit).
    UpShare=0;UpMost=0;
    if(Root->TryGetObjectField(TEXT("upbringing"),Block)){
        if(!Known(**Block,{TEXT("share"),TEXT("most")},Unknown))return Fail(TEXT("upbringing"),Unknown,TEXT("unknown field"));
        if(!Num(**Block,TEXT("upbringing"),TEXT("share"),0,1,UpShare))return false;
        if(!Num(**Block,TEXT("upbringing"),TEXT("most"),1,FMindCaps::DriftMost,V))return false;
        if(V!=FMath::RoundToDouble(V))return Fail(TEXT("upbringing"),TEXT("most"),TEXT("needs a whole number"));
        UpMost=int(V);
        if(UpShare<=0)return Fail(TEXT("upbringing"),TEXT("share"),TEXT("an upbringing that moves nothing is a defect"));
        Ids+=FString::Printf(TEXT("u:%g:%d|"),UpShare,UpMost);
    }
    Active=Meters>0||!MoodTilts.IsEmpty()||!MoodRules.IsEmpty()||!Memories.IsEmpty();
    Tilted=!MoodTilts.IsEmpty();
    for(const auto& R:Memories)Tilted|=!R.Tilts.IsEmpty();
    FMemory::Memzero(TiltOn);SameTilt=false;
    for(const auto& T:MoodTilts)TiltOn[T.Option]|=1;
    for(const auto& R:Memories)for(const auto& T:R.Tilts){if(T.Same)SameTilt=true;else TiltOn[T.Option]|=2;}
    Bereaving=false;
    for(const ETieEvent E:{ETieEvent::Bereaved,ETieEvent::Orphaned})Bereaving|=!MemoryOn[int(E)].IsEmpty()||!EaseOn[int(E)].IsEmpty();
    return true;
}
}
