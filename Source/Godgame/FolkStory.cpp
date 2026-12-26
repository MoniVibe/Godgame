#include "FolkStory.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace Biosphere
{
namespace Story
{
using FRow=FStoryRow;
using FValue=TSharedPtr<FJsonValue>;
FString Str(const FRow& R,const FString& Key){FString S;R->TryGetStringField(Key,S);return S;}
bool Flag(const FRow& R,const FString& Key){bool B=false;R->TryGetBoolField(Key,B);return B;}
int Num(const FRow& R,const FString& Key){int N=0;R->TryGetNumberField(Key,N);return N;}
FRow Object(const FRow& R,const FString& Key){const FRow* O=nullptr;return R->TryGetObjectField(Key,O)?*O:nullptr;}
TArray<FString> Strings(const FRow& R,const FString& Key){TArray<FString> S;R->TryGetStringArrayField(Key,S);return S;}
FString Head(const FString& S){int I;return S.FindChar(':',I)?S.Left(I):S;}
FString Tail(const FString& S){int I;return S.FindChar(':',I)?S.Mid(I+1):FString();}
FString Fact(const FString& K,const FString& Who,const FString& X){return K+TEXT(":")+Who+TEXT(":")+X;}
void Axes(FSoul& S,const FRow& Q,int Spread,FRandomStream& Dice,bool Add=false)
{
    if(!Q)return;
    for(auto& P:Q->Values){
        auto& V=S.Q[FFolkTies::AxisOf(FString(P.Key))];
        V=int16(FMath::Clamp(int(P.Value->AsNumber())+(Add?V:0)+(Spread?Dice.RandRange(-Spread,Spread):0),-1000,1000));
    }
}
// Schema letters: string, boolean, integer, object, list of strings, array of records. A trailing ? is optional.
struct FReader
{
    FString& Error;
    FString File;
    bool Fail(const FString& Row,const FString& Key,const FString& Why){
        if(Error.IsEmpty())Error=File+TEXT(": ")+Row+TEXT(": ")+Key+TEXT(": ")+Why;
        return false;
    }
    bool Whole(const FValue& V,int Lo,int Hi){
        if(!V||V->Type!=EJson::Number)return false;
        const double N=V->AsNumber();return N>=Lo&&N<=Hi&&N==int(N);
    }
    bool Shape(const FRow& R,const FString& Row,const FString& Schema){
        if(!R)return Fail(Row,TEXT("record"),TEXT("expected object"));
        TArray<FString> Fields;Schema.ParseIntoArrayWS(Fields);
        for(auto& P:R->Values)if(!Fields.ContainsByPredicate([&](const FString& S){return Head(S)==FString(P.Key);}))
            return Fail(Row,FString(P.Key),TEXT("unknown field"));
        for(auto S:Fields){
            const bool Optional=S.RemoveFromEnd(TEXT("?"));
            const FString Key=Head(S),Type=Tail(S);
            auto V=R->TryGetField(Key);
            if(!V){if(Optional)continue;return Fail(Row,Key,TEXT("missing"));}
            bool Ok=false;
            if(Type==TEXT("s"))Ok=V->Type==EJson::String&&!V->AsString().IsEmpty();
            if(Type==TEXT("b"))Ok=V->Type==EJson::Boolean;
            if(Type==TEXT("i")||Type==TEXT("p"))Ok=Whole(V,Type==TEXT("p")?1:0,1000000);
            if(Type==TEXT("o"))Ok=V->Type==EJson::Object;
            if(Type==TEXT("a")||Type==TEXT("l")){
                Ok=V->Type==EJson::Array;
                if(Ok)for(auto& E:V->AsArray())Ok&=Type==TEXT("a")?E->Type==EJson::Object:E->Type==EJson::String&&!E->AsString().IsEmpty();
            }
            if(!Ok)return Fail(Row,Key,TEXT("bad type or range"));
        }
        return true;
    }
    bool Rows(const FRow& Root,const FString& Key,const FString& Schema,TArray<FRow>& Out,bool Named=true){
        TSet<FString> Seen;
        for(auto& V:Root->GetArrayField(Key)){
            auto R=V->AsObject();const FString Id=Named?Str(R,TEXT("id")):FString::FromInt(Out.Num());
            if(!Shape(R,Key+TEXT(".")+Id,Schema))return false;
            if(Seen.Contains(Id))return Fail(Id,TEXT("id"),TEXT("duplicate"));
            Seen.Add(Id);Out.Add(R);
        }
        return true;
    }
    bool Index(const FRow& Root,const FString& Key,const FString& Schema,TMap<FString,FRow>& Out){
        TArray<FRow> List;if(!Rows(Root,Key,Schema,List))return false;
        for(auto& R:List)Out.Add(Str(R,TEXT("id")),R);
        return true;
    }
    bool Weights(const FRow& R,const FString& Key,const TArray<FString>* Names=nullptr){
        if(auto W=Object(R,Key))for(auto& P:W->Values)
            if(!(Names?Names->Contains(FString(P.Key)):FFolkTies::AxisOf(FString(P.Key))>=0)||!Whole(P.Value,-1000,1000))
                return Fail(Str(R,TEXT("id")),Key,TEXT("bad reference or weight ")+FString(P.Key));
        return true;
    }
    bool Patch(FRow R,const FRow& Set,const FString& Id){
        if(!Set||Set->Values.Num()!=1)return Fail(Id,TEXT("set"),TEXT("expected one path"));
        const auto& P=*Set->Values.CreateConstIterator();
        TArray<FString> Path;FString(P.Key).ParseIntoArray(Path,TEXT("."),false);
        if(Path.IsEmpty()||!TArray<FString>{TEXT("villages"),TEXT("cast"),TEXT("knows"),TEXT("places"),TEXT("things"),TEXT("seats")}.Contains(Path[0]))return Fail(Id,FString(P.Key),TEXT("only day zero fields"));
        FValue V=MakeShared<FJsonValueObject>(R);
        for(int I=0;I<Path.Num();I++){
            const FString& K=Path[I];FValue* Next=nullptr;
            if(V->Type==EJson::Object)Next=V->AsObject()->Values.Find(FStringView(K));
            if(V->Type==EJson::Array&&K.IsNumeric()){
                auto& A=V->AsArray();int J=FCString::Atoi(*K);
                if(A.IsValidIndex(J)){
                    if(I+1==Path.Num()){
                        TArray<FValue> Copy=A;Copy[J]=P.Value;
                        if(I<1||!R->HasField(Path[I-1]))return Fail(Id,FString(P.Key),TEXT("replace the list"));
                        R->SetArrayField(Path[I-1],Copy);return true;
                    }
                    V=A[J];continue;
                }
            }
            if(!Next)return Fail(Id,FString(P.Key),TEXT("path not found"));
            if(I+1==Path.Num())*Next=P.Value;
            else V=*Next;
        }
        return true;
    }
};
}
using namespace Story;
FString FStoryBook::Folder(){return FPaths::ProjectContentDir()/TEXT("Seed/Stories");}
FStoryRow FStoryBook::Read(const FString& Text){
    FRow R;FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),R);return R;
}
FString FStoryBook::Label(const FString& Id) const
{
    for(auto* List:{&Tags,&Crafts,&Things,&Seats})if(auto R=List->Find(Id))return Str(*R,TEXT("label"));
    return Id;
}
bool FStoryBook::Load(const FFolkRules& R,const FString& File,const FString& Text,const FString& Variant)
{
    *this=FStoryBook{};
    FReader L{Error,TEXT("story-choices.json")};
    FString Raw,Problem;
    if(!FSoulPolicy::ReadText(TEXT("axes.json"),Raw,Problem))return L.Fail(TEXT("axes"),TEXT("file"),Problem);
    auto AxisFile=Read(Raw);
    for(auto& V:AxisFile->GetArrayField(TEXT("axes"))){
        auto O=V->AsObject();Axes.Add(Str(O,TEXT("id")));Positive.Add(Str(O,TEXT("pos")));Negative.Add(Str(O,TEXT("neg")));
    }
    FFileHelper::LoadFileToString(Raw,*(Folder()/L.File));
    auto C=Read(Raw);TArray<FRow> Options,Situations;
    if(!L.Shape(C,TEXT("root"),TEXT("options:a situations:a"))||!L.Rows(C,TEXT("options"),TEXT("id:s label:s obeysOrder:b tagsQ:o hidden:b?"),Options)
        ||!L.Rows(C,TEXT("situations"),TEXT("id:s options:a"),Situations))return false;
    for(auto& O:Options)if(!L.Weights(O,TEXT("tagsQ")))return false;
    for(auto& S:Situations){
        TArray<FRow> Entries;if(!L.Rows(S,TEXT("options"),TEXT("id:s worthQ:i"),Entries))return false;
        for(auto& O:Entries){
            FString Id=Str(O,TEXT("id"));
            if(!Id.RemoveFromStart(TEXT("story-"))||Worth.Contains(Id)||Num(O,TEXT("worthQ"))>1000)return L.Fail(Id,TEXT("worthQ"),TEXT("bad or duplicate choice"));
            Worth.Add(Id,Num(O,TEXT("worthQ")));
        }
    }
    Policy=R.Policy;
    if(!Policy.AddCatalog(Raw,Problem)||Policy.Options.Num()>256)return L.Fail(TEXT("catalogue"),TEXT("options"),Problem.IsEmpty()?TEXT("too many options"):Problem);
    for(auto& O:Options)if(!Worth.Contains(Str(O,TEXT("id")).RightChop(6))||!Flag(O,TEXT("obeysOrder")))return L.Fail(Str(O,TEXT("id")),TEXT("options"),TEXT("missing situation or blocked move"));
    for(auto K:{TEXT("accept"),TEXT("refuse"),TEXT("price"),TEXT("agree"),TEXT("decline"),TEXT("ask"),TEXT("pay"),TEXT("ask-around"),TEXT("lie"),TEXT("tell"),TEXT("withhold"),TEXT("threaten"),TEXT("expose"),TEXT("abduct"),TEXT("go"),TEXT("send"),TEXT("make"),TEXT("use"),TEXT("keep"),TEXT("steal"),TEXT("attack"),TEXT("rescue"),TEXT("wait"),TEXT("search"),TEXT("bury"),TEXT("content"),TEXT("serve"),TEXT("govern"),TEXT("aid"),TEXT("levy"),TEXT("share"),TEXT("found"),TEXT("failed"),TEXT("raid"),TEXT("wounded"),TEXT("deliver"),TEXT("broken"),TEXT("captive"),TEXT("release"),TEXT("discover"),TEXT("cure"),TEXT("died"),TEXT("wrong"),TEXT("oust"),TEXT("heard")})
        if(!Worth.Contains(K))return L.Fail(TEXT("catalogue"),K,TEXT("missing option"));
    L.File=TEXT("story-rules.json");
    FFileHelper::LoadFileToString(Raw,*(Folder()/L.File));Rules=Read(Raw);
    if(!L.Shape(Rules,TEXT("root"),TEXT("members:p salt:i thinkDays:p journeyDays:p makeDays:p rulingDays:p noticeDC:p inspectDC:p searchDC:p raidHelp:i priceCoins:p richCoins:p trustQ:i regardWorthQ:i holdWorthQ:i payWorthQ:i retryWorthQ:i rationUnits:p attempts:p tags:a crafts:a things:a natures:a ways:a wants:a deeds:o"))
       ||!L.Index(Rules,TEXT("tags"),TEXT("id:s label:s part:s? wear:p? wearPerDay:p? master:b? pushQ:o? secret:b?"),Tags)
       ||!L.Index(Rules,TEXT("crafts"),TEXT("id:s label:s"),Crafts)||!L.Index(Rules,TEXT("things"),TEXT("id:s label:s"),Things)
       ||!L.Index(Rules,TEXT("natures"),TEXT("id:s option:s tags:l"),Natures)||!L.Index(Rules,TEXT("ways"),TEXT("id:s needs:l"),Ways)
       ||!L.Rows(Rules,TEXT("wants"),TEXT("id:s when:s target:s goal:s"),Wants))return false;
    for(auto& P:Object(Rules,TEXT("deeds"))->Values)if(!Worth.Contains(FString(P.Key))||!L.Whole(P.Value,-1000,1000))return L.Fail(TEXT("deeds"),FString(P.Key),TEXT("bad option or tie delta"));
    for(auto& P:Tags){
        auto T=P.Value;if(!L.Weights(T,TEXT("pushQ")))return false;
        if(T->HasField(TEXT("part"))||T->HasField(TEXT("wear"))||T->HasField(TEXT("wearPerDay"))){
            for(auto& Plan:R.Body.Plans)if(!Plan.Parts.ContainsByPredicate([&](auto& X){return X.Id==Str(T,TEXT("part"));}))return L.Fail(P.Key,TEXT("part"),TEXT("unknown body part"));
            if(!L.Whole(T->TryGetField(TEXT("wear")),1,254)||!L.Whole(T->TryGetField(TEXT("wearPerDay")),1,255))return L.Fail(P.Key,TEXT("wear"),TEXT("expected severity bytes"));
        }
    }
    TSet<FString> Finish;
    for(auto& P:Natures){
        FString O=Str(P.Value,TEXT("option"));
        if(!Worth.Contains(O)||Finish.Contains(O))return L.Fail(P.Key,TEXT("option"),TEXT("unknown or duplicate"));
        Finish.Add(O);
        for(auto& T:Strings(P.Value,TEXT("tags")))if(!Tags.Contains(T))return L.Fail(P.Key,TEXT("tags"),T);
    }
    if(Finish.IsEmpty())return L.Fail(TEXT("root"),TEXT("natures"),TEXT("empty"));
    auto Goal=[&](const FString& G){return Head(G)==TEXT("thing")?Things.Contains(Tail(G)):Head(G)==TEXT("without")&&Tags.Contains(Tail(G));};
    TSet<FString> Visiting,Done;
    TFunction<bool(FString)> Visit=[&](FString G){
        if(Visiting.Contains(G)||!Goal(G))return L.Fail(G,TEXT("needs"),TEXT("unknown or cyclic goal"));
        if(Done.Contains(G)||!Ways.Contains(G))return true;
        Visiting.Add(G);
        auto Needs=Strings(Ways[G],TEXT("needs"));if(Needs.IsEmpty())return L.Fail(G,TEXT("needs"),TEXT("empty"));
        for(auto& N:Needs){
            if(Head(N)==TEXT("craft")){if(!Crafts.Contains(Tail(N)))return L.Fail(G,TEXT("needs"),N);}
            else if(Head(N)!=TEXT("thing")||!Visit(N))return L.Fail(G,TEXT("needs"),N);
        }
        Visiting.Remove(G);Done.Add(G);return true;
    };
    for(auto& P:Ways)if(!Visit(P.Key))return false;
    for(auto W:Wants){
        FString K=Str(W,TEXT("when")),G=Str(W,TEXT("goal")),Id=Str(W,TEXT("id"));
        if(!Worth.Contains(Id)||!TArray<FString>{TEXT("self"),TEXT("dear"),TEXT("enemy")}.Contains(Str(W,TEXT("target"))))return L.Fail(Id,TEXT("target"),TEXT("unknown option or target"));
        if(!TArray<FString>{TEXT("shared"),TEXT("held"),TEXT("poor"),TEXT("wrong"),TEXT("secret")}.Contains(K)&&!(Head(K)==TEXT("tag")&&Tags.Contains(Tail(K))))return L.Fail(Id,TEXT("when"),K);
        if(!Goal(G)&&!TArray<FString>{TEXT("alone"),TEXT("free"),TEXT("harm"),TEXT("hidden"),TEXT("rich")}.Contains(G))return L.Fail(Id,TEXT("goal"),G);
    }
    L.File=File;Sheet=Read(Text);TArray<FRow> Towns,Stock,Knows;
    if(!L.Shape(Sheet,TEXT("root"),TEXT("id:s label:s days:p runs:p villages:a cast:a things:a places:a seats:a knows:a outcomes:a variants:a"))
        ||!L.Rows(Sheet,TEXT("variants"),TEXT("id:s label:s set:o"),Variants))return false;
    for(auto V:Variants){
        auto Key=Str(V,TEXT("id"));
        if(Key==TEXT("as-written")||!L.Patch(Key==Variant?Sheet:Read(Text),Object(V,TEXT("set")),Key))return L.Fail(Key,TEXT("set"),TEXT("reserved variant"));
    }
    if(!Variant.IsEmpty()&&Variant!=TEXT("as-written")&&!Variants.ContainsByPredicate([&](auto V){return Str(V,TEXT("id"))==Variant;}))return L.Fail(Variant,TEXT("id"),TEXT("unknown variant"));
    if(!L.Rows(Sheet,TEXT("villages"),TEXT("id:s granary:i"),Towns)||!L.Rows(Sheet,TEXT("cast"),TEXT("id:s label:s village:s adult:b? sex:i? parent:b? childOf:s? twin:s? stat:s? soulQ:o? spreadQ:i? tags:l? crafts:l? purse:i? regard:o?"),Cast)
        ||!L.Rows(Sheet,TEXT("things"),TEXT("id:s at:s? owner:s?"),Stock)||!L.Index(Sheet,TEXT("places"),TEXT("id:s dc:p"),Places)
        ||!L.Index(Sheet,TEXT("seats"),TEXT("id:s label:s holders:l name:s"),Seats)||!L.Rows(Sheet,TEXT("knows"),TEXT("who:l fact:s yes:b?"),Knows,false)
        ||!L.Rows(Sheet,TEXT("outcomes"),TEXT("id:s label:s all:l"),Outcomes))return false;
    if(Towns.IsEmpty()||Towns.Num()>2||Cast.IsEmpty()||Outcomes.IsEmpty()||!Strings(Outcomes.Last(),TEXT("all")).IsEmpty())return L.Fail(TEXT("root"),TEXT("rows"),TEXT("need 1-2 villages, cast and a fallback outcome"));
    for(auto T:Towns)Villages.Add(Str(T,TEXT("id")));
    for(auto A:Cast){
        auto Id=Str(A,TEXT("id"));
        if(!Villages.Contains(Str(A,TEXT("village")))||Id.Contains(TEXT(":"))||Id==TEXT("*"))return L.Fail(Id,TEXT("village"),TEXT("bad role or village"));
        for(auto K:{TEXT("childOf"),TEXT("twin")})if(A->HasField(K)&&!Roles.Contains(Str(A,K)))return L.Fail(Id,K,TEXT("expected earlier role"));
        if(Num(A,TEXT("sex"))>1||Num(A,TEXT("spreadQ"))>1000||!L.Weights(A,TEXT("soulQ")))return L.Fail(Id,TEXT("sex/spreadQ"),TEXT("out of range"));
        if(A->HasField(TEXT("stat"))&&!R.Sheet.Stats.ContainsByPredicate([&](auto& X){return X.Id==Str(A,TEXT("stat"));}))return L.Fail(Id,TEXT("stat"),TEXT("unknown"));
        for(auto K:Strings(A,TEXT("tags")))if(!Tags.Contains(K))return L.Fail(Id,TEXT("tags"),K);
        for(auto K:Strings(A,TEXT("crafts")))if(!Crafts.Contains(K))return L.Fail(Id,TEXT("crafts"),K);
        Roles.Add(Id);
    }
    for(auto A:Cast)if(!L.Weights(A,TEXT("regard"),&Roles))return false;
    for(auto& P:Seats){
        auto H=Strings(P.Value,TEXT("holders"));if(!H.Contains(Str(P.Value,TEXT("name"))))return L.Fail(P.Key,TEXT("name"),TEXT("expected holder"));
        TSet<FString> Unique;
        for(auto& A:H){if(!Roles.Contains(A)||Unique.Contains(A))return L.Fail(P.Key,TEXT("holders"),A);Unique.Add(A);}
    }
    for(auto O:Stock){
        auto K=Str(O,TEXT("id"));
        if(!Things.Contains(K)||(O->HasField(TEXT("at"))&&(!Places.Contains(Str(O,TEXT("at")))||O->HasField(TEXT("owner"))))||
            (O->HasField(TEXT("owner"))&&!Roles.Contains(Str(O,TEXT("owner")))))return L.Fail(K,TEXT("owner"),TEXT("unknown thing, owner or place"));
    }
    auto ValidFact=[&](FString F){
        TArray<FString> X;F.ParseIntoArray(X,TEXT(":"),false);
        if(X.Num()<2)return false;
        if(X[0]==TEXT("shared"))return X.Num()==2&&Seats.Contains(X[1]);
        if(X[0]==TEXT("at"))return X.Num()==3&&Things.Contains(X[1])&&Places.Contains(X[2]);
        if(X[0]==TEXT("nature"))return X.Num()==3&&Things.Contains(X[1])&&Natures.Contains(X[2]);
        if(!Roles.Contains(X[1]))return false;
        if(X[0]==TEXT("dead")||X[0]==TEXT("rich"))return X.Num()==2;
        if(X[0]==TEXT("did"))return X.Num()==4&&Worth.Contains(X[2])&&Roles.Contains(X[3]);
        return X.Num()==3&&((X[0]==TEXT("tag")&&Tags.Contains(X[2]))||(X[0]==TEXT("craft")&&Crafts.Contains(X[2]))||
            (X[0]==TEXT("has")&&Things.Contains(X[2]))||(X[0]==TEXT("alone")&&Seats.Contains(X[2]))||(X[0]==TEXT("held")&&Roles.Contains(X[2])));
    };
    for(auto O:Knows){
        if(!ValidFact(Str(O,TEXT("fact"))))return L.Fail(TEXT("knows"),TEXT("fact"),Str(O,TEXT("fact")));
        for(auto S:Strings(O,TEXT("who")))if(S!=TEXT("*")&&!Roles.Contains(S))return L.Fail(TEXT("knows"),TEXT("who"),S);
    }
    for(auto O:Outcomes)for(auto F:Strings(O,TEXT("all"))){
        F.RemoveFromStart(TEXT("!"));if(!ValidFact(F))return L.Fail(Str(O,TEXT("id")),TEXT("all"),F);
    }
    return true;
}

void FFolkStory::Locate()
{
    for(auto& P:People){
        P.Slot=-1;
        for(int I=0;I<Map.Villages.Num();I++){
            int S=Map.Villages[I].Folk.IndexOfByPredicate([&](const FFolk& F){return F.Alive()&&F.Life.Id==P.Id;});
            if(S>=0){P.Village=I;P.Slot=S;break;}
        }
    }
}
int FFolkStory::Regard(int A,int B) const
{
    return Map.Regard(Village(A),Folk(A),TieTarget(ETieTarget::Person,People[B].Id),People[A].Village==People[B].Village?People[B].Slot:-1);
}
bool FFolkStory::True(const FString& F) const
{
    const FString K=Head(F),Who=Head(Tail(F)),X=Tail(Tail(F));int A=Role(Who);
    if(K==TEXT("shared")||K==TEXT("alone")){
        const auto Seat=Book.Seats[K==TEXT("shared")?Who:X];int N=0,Last=-1;
        for(auto& S:Strings(Seat,TEXT("holders"))){
            int B=Role(S);
            if(People[B].Alive()&&!Beats.ContainsByPredicate([&](auto& E){return E.Verb==TEXT("oust")&&E.Other==B&&E.Item==(K==TEXT("shared")?Who:X);})){N++;Last=B;}
        }
        return K==TEXT("shared")?N>1:N==1&&Last==A;
    }
    if(K==TEXT("at"))return Items.Contains(Who)&&Items[Who].Place==X;
    if(K==TEXT("nature"))return Items.Contains(Who)&&Items[Who].Nature==X;
    if(K==TEXT("did"))return Beats.ContainsByPredicate([&](auto& E){return E.Actor==A&&E.Verb==Head(X)&&E.Other==Role(Tail(X));});
    if(A<0)return false;
    if(K==TEXT("dead"))return !People[A].Alive();
    if(!People[A].Alive())return false;
    if(K==TEXT("rich"))return People[A].Coins>=Book.Law(TEXT("richCoins"));
    if(K==TEXT("craft"))return Strings(Book.Cast[A],TEXT("crafts")).Contains(X);
    if(K==TEXT("tag"))return People[A].Tags.Contains(X);
    if(K==TEXT("held"))return People[A].Captor==Role(X);
    return K==TEXT("has")&&Items.Contains(X)&&Items[ X ].Owner==A;
}
bool FFolkStory::Believes(int A,const FString& F) const
{
    auto B=People[A].Beliefs.Find(F);return B&&B->Yes;
}
void FFolkStory::Learn(int A,const FString& F,bool Yes,int Source,int Cause)
{
    auto& P=People[A];
    if(Yes!=True(F)&&(!P.Beliefs.Contains(F)||Believes(A,F)!=Yes))FalseBeliefs++;
    P.Beliefs.Add(F,{Yes,Source,Map.Day,Cause});
}
bool FFolkStory::Cast(FString& Error)
{
    if(Map.Villages.Num()!=Book.Villages.Num()||Map.Day!=0)return false;
    for(auto& V:Map.Villages){
        V.Granary=Num(Book.Sheet->GetArrayField(TEXT("villages"))[Streams.Num()]->AsObject(),TEXT("granary"));
        Streams.Emplace(int32(V.Key^0x53544f52u));
    }
    for(auto Row:Book.Cast){
        int A=People.Num(),I=Book.Villages.IndexOfByKey(Str(Row,TEXT("village")));
        auto& V=Map.Villages[I];
        FFolkMap::FHereScope Scope(V,nullptr);
        int Parent=Role(Str(Row,TEXT("childOf"))),Twin=Role(Str(Row,TEXT("twin")));
        int Stat=Map.Catalogue().Sheet.Stats.IndexOfByPredicate([&](auto& X){return X.Id==Str(Row,TEXT("stat"));});
        int Best=-1,Points=-1;
        for(int S=0;S<V.Folk.Num();S++){
            auto& F=V.Folk[S];
            if(!F.Alive()||People.ContainsByPredicate([&](auto& P){return P.Id==F.Life.Id;})||
                (Row->HasField(TEXT("adult"))&&Map.Adult(F)!=Flag(Row,TEXT("adult")))||(Row->HasField(TEXT("sex"))&&F.Sex!=Num(Row,TEXT("sex")))||
                (Flag(Row,TEXT("parent"))&&F.Child<0)||(Parent>=0&&F.Life.Parent!=People[Parent].Id&&F.Father!=People[Parent].Id))continue;
            int Q=Stat<0?0:FolkStatPoints(Map,F,Stat);
            if(Q>Points){Points=Q;Best=S;}
        }
        if(Best<0){Error=Str(Book.Sheet,TEXT("id"))+TEXT(": ")+Id(A)+TEXT(": cast: no suitable resident");return false;}
        auto& P=People.AddDefaulted_GetRef();auto& F=V.Folk[Best];
        P.Id=F.Life.Id;P.Village=I;P.Slot=Best;P.Coins=Num(Row,TEXT("purse"));
        if(Twin>=0){
            auto& T=Folk(Twin);
            F.House=T.House;F.Life.Born=T.Life.Born;F.Life.Parent=T.Life.Parent;F.Father=T.Father;F.Mother=T.Mother;F.Sire=T.Sire;
            V.RoofStale=true;
        }
        Axes(F.Soul,Object(Row,TEXT("soulQ")),Num(Row,TEXT("spreadQ")),Dice(A));F.Born=F.Soul;
        P.Name=FolkName(Map.Catalogue(),V,P.Id,false);P.Soul=FolkSoulWords(F.Soul);
        for(auto T:Strings(Row,TEXT("tags")))P.Tags.Add(T,A);
    }
    for(auto& X:Book.Things)Items.Add(X.Key,FStoryItem{});
    for(auto& Value:Book.Sheet->GetArrayField(TEXT("things"))){
        auto O=Value->AsObject();auto& X=Items[Str(O,TEXT("id"))];X.Owner=Role(Str(O,TEXT("owner")));X.Place=Str(O,TEXT("at"));
    }
    for(int A=0;A<People.Num();A++){
        auto Row=Book.Cast[A];auto& P=People[A];
        FFolkMap::FHereScope Scope(Village(A),nullptr);
        if(auto T=Object(Row,TEXT("regard")))for(auto& E:T->Values){
            int B=Role(FString(E.Key));if(A!=B)Map.Tie(Village(A),P.Slot,People[B].Id,E.Value->AsNumber());
        }
        for(auto& E:P.Tags)Learn(A,Fact(TEXT("tag"),Id(A),E.Key));
        for(auto& K:Strings(Row,TEXT("crafts")))Learn(A,Fact(TEXT("craft"),Id(A),K));
        for(auto& X:Items)if(X.Value.Owner==A)Learn(A,Fact(TEXT("has"),Id(A),X.Key));
        for(auto& S:Book.Seats)if(Strings(S.Value,TEXT("holders")).Contains(Id(A)))Learn(A,TEXT("shared:")+S.Key,True(TEXT("shared:")+S.Key));
        Learn(A,TEXT("rich:")+Id(A),True(TEXT("rich:")+Id(A)));
    }
    for(auto& Value:Book.Sheet->GetArrayField(TEXT("knows"))){
        auto O=Value->AsObject();auto List=Strings(O,TEXT("who"));
        for(int A=0;A<People.Num();A++)if(List.Contains(Id(A))||List.Contains(TEXT("*")))Learn(A,Str(O,TEXT("fact")),!O->HasField(TEXT("yes"))||Flag(O,TEXT("yes")));
    }
    return Map.Valid();
}

TArray<FStoryWant> FFolkStory::Wants(int A) const
{
    TArray<FStoryWant> Out;
    for(auto W:Book.Wants){
        FString When=Str(W,TEXT("when")),Target=Str(W,TEXT("target")),Goal=Str(W,TEXT("goal")),Verb=Str(W,TEXT("id"));
        for(int B=0;B<People.Num();B++){
            if(!People[B].Alive()||(Target==TEXT("self"))!=(A==B))continue;
            if(Target==TEXT("dear")&&Regard(A,B)<Book.Law(TEXT("trustQ")))continue;
            if(Target==TEXT("enemy")&&Regard(A,B)>-Book.Law(TEXT("trustQ")))continue;
            FString F;
            if(Head(When)==TEXT("tag"))F=Fact(TEXT("tag"),Id(B),Tail(When));
            if(When==TEXT("poor")&&!Believes(A,TEXT("rich:")+Id(A)))F=TEXT("rich:")+Id(A);
            if(When==TEXT("shared"))for(auto& S:Book.Seats)if(Believes(A,TEXT("shared:")+S.Key)){F=TEXT("shared:")+S.Key;Goal=Head(Goal)+TEXT(":")+S.Key;break;}
            if(When==TEXT("held"))for(auto& S:Book.Roles)if(Believes(A,Fact(TEXT("held"),Id(B),S))){F=Fact(TEXT("held"),Id(B),S);break;}
            if(When==TEXT("secret"))for(auto& T:Book.Tags)if(Flag(T.Value,TEXT("secret"))&&Believes(A,Fact(TEXT("tag"),Id(A),T.Key))){F=Fact(TEXT("tag"),Id(A),T.Key);Goal=Head(Goal)+TEXT(":")+T.Key;break;}
            if(When==TEXT("wrong"))for(auto& P:People[A].Beliefs)if(P.Value.Yes&&P.Key.StartsWith(TEXT("did:")+Id(B)+TEXT(":"))&&P.Key.EndsWith(TEXT(":")+Id(A))&&Num(Object(Book.Rules,TEXT("deeds")),Head(Tail(Tail(P.Key))))<0){F=P.Key;break;}
            if(F.IsEmpty()||(When!=TEXT("poor")&&!Believes(A,F)))continue;
            Out.Add({Goal,Verb,B,People[A].Beliefs.FindRef(F).Cause,Book.Worth[Verb]});break;
        }
    }
    return Out;
}
// Walk back to the first unsatisfied prerequisite. A craft belongs to the worker,
// not the customer, so the commission names the output of that step.
FStoryNeed FFolkStory::Need(int A,const FStoryWant& Want) const
{
    FString G=Want.Goal;
    for(;;){
        const FString K=Head(G),X=Tail(G);
        if(K==TEXT("thing")&&Believes(A,Fact(TEXT("has"),Id(A),X)))return {TEXT("have"),X,Fact(TEXT("has"),Id(A),X),A};
        if(!Book.Ways.Contains(G)){
            if(K!=TEXT("thing"))return {K,X,{},Want.For};
            for(auto& S:Book.Roles)if(Believes(A,Fact(TEXT("has"),S,X)))return {TEXT("owner"),X,Fact(TEXT("has"),S,X),Role(S)};
            for(auto& P:Book.Places)if(Believes(A,Fact(TEXT("at"),X,P.Key)))return {TEXT("at"),X,Fact(TEXT("at"),X,P.Key),A};
            return {TEXT("seek"),X};
        }
        FString Next,Use;
        for(auto N:Strings(Book.Ways[G],TEXT("needs"))){
            const FString Item=Tail(N);
            if(Head(N)==TEXT("craft")){
                if(Believes(A,Fact(TEXT("craft"),Id(A),Item)))continue;
                for(auto& S:Book.Roles)if(Believes(A,Fact(TEXT("craft"),S,Item))&&People[Role(S)].Alive())
                    return {TEXT("hire"),X,Fact(TEXT("craft"),S,Item),Role(S)};
                return {TEXT("seek"),Item};
            }
            Use=Item;
            if(!Believes(A,Fact(TEXT("has"),Id(A),Item))){Next=N;break;}
        }
        if(Next.IsEmpty())return {K==TEXT("without")?TEXT("use"):TEXT("make"),K==TEXT("without")?Use:X,{},Want.For};
        G=Next;
    }
}
void FFolkStory::Advance()
{
    Map.Advance(Map.Day+1);
    if(People.IsEmpty())return;
    Locate();
    for(int I=0;I<Streams.Num();I++)Streams[I].Initialize(int32((Map.Villages[I].Key+uint32(Map.Day)*0x9e3779b9u)^0x53544f52u));
}
}
