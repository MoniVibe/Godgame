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
void Axes(FSoul& S,const FRow& Q,int Spread,const FRandomStream& Dice,bool Add=false)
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
            if(Named&&Key!=TEXT("ways")&&(Id.Contains(TEXT(":"))||Id.Contains(TEXT(" "))||Id==TEXT("-")||Id==TEXT("*")))return Fail(Id,TEXT("id"),TEXT("reserved separator"));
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
        if(P.Value->Type==EJson::Array||P.Value->Type==EJson::Object||P.Value->Type==EJson::Null)return Fail(Id,FString(P.Key),TEXT("expected one leaf"));
        FRow Container=R;
        TArray<FString> Path;FString(P.Key).ParseIntoArray(Path,TEXT("."),false);
        if(Path.IsEmpty()||!TArray<FString>{TEXT("villages"),TEXT("cast"),TEXT("knows"),TEXT("places"),TEXT("things"),TEXT("seats")}.Contains(Path[0]))return Fail(Id,FString(P.Key),TEXT("only day zero fields"));
        FValue V=MakeShared<FJsonValueObject>(R);
        for(int I=0;I<Path.Num();I++){
            const FString& K=Path[I];FValue* Next=nullptr;
            if(V->Type==EJson::Object){Container=V->AsObject();Next=Container->Values.Find(FStringView(K));}
            if(V->Type==EJson::Array&&K.IsNumeric()&&FString::FromInt(FCString::Atoi(*K))==K){
                auto& A=V->AsArray();int J=FCString::Atoi(*K);
                if(A.IsValidIndex(J)){
                    if(I+1==Path.Num()){
                        if(A[J]->Type!=P.Value->Type)return Fail(Id,K,TEXT("expected same leaf type"));
                        TArray<FValue> Copy=A;Copy[J]=P.Value;
                        if(I<1||!Container->HasField(Path[I-1]))return Fail(Id,FString(P.Key),TEXT("replace the list"));
                        Container->SetArrayField(Path[I-1],Copy);return true;
                    }
                    V=A[J];continue;
                }
            }
            if(!Next)return Fail(Id,FString(P.Key),TEXT("path not found"));
            if(I+1==Path.Num()){
                if((*Next)->Type!=P.Value->Type)return Fail(Id,K,TEXT("expected same leaf type"));
                *Next=P.Value;
            }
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
        if(Entries.Num()<2)return L.Fail(Str(S,TEXT("id")),TEXT("options"),TEXT("need competing options"));
        for(auto& O:Entries){
            FString Id=Str(O,TEXT("id"));
            if(!Id.RemoveFromStart(TEXT("story-"))||(Worth.Contains(Id)&&Worth[Id]!=Num(O,TEXT("worthQ")))||Num(O,TEXT("worthQ"))>1000)return L.Fail(Id,TEXT("worthQ"),TEXT("bad or duplicate choice"));
            Worth.Add(Id,Num(O,TEXT("worthQ")));
        }
    }
    Policy=R.Policy;
    if(!Policy.AddCatalog(Raw,Problem)||Policy.Options.Num()>256)return L.Fail(TEXT("catalogue"),TEXT("options"),Problem.IsEmpty()?TEXT("too many options"):Problem);
    for(auto& O:Options){
        FString Op=Str(O,TEXT("id"));
        if(!Op.RemoveFromStart(TEXT("story-"))||!Flag(O,TEXT("obeysOrder")))return L.Fail(Op,TEXT("options"),TEXT("bad id or blocked move"));
        if(!Worth.Contains(Op))Worth.Add(Op,0); // occurrence words have no situation or worth
    }
    for(auto U:{ECheckUse::Study,ECheckUse::Judge,ECheckUse::Notice,ECheckUse::Persuade,ECheckUse::Fight,ECheckUse::Take,ECheckUse::Make,ECheckUse::Force})
        if(!R.Checks.Find(U))return L.Fail(TEXT("catalogue"),TEXT("checks"),FFolkChecks::UseName(U));
    for(auto K:{TEXT("accept"),TEXT("refuse"),TEXT("price"),TEXT("agree"),TEXT("decline"),TEXT("ask"),TEXT("pay"),
                TEXT("ask-around"),TEXT("lie"),TEXT("tell"),TEXT("withhold"),TEXT("threaten"),TEXT("expose"),TEXT("abduct"),
                TEXT("go"),TEXT("send"),TEXT("make"),TEXT("use"),TEXT("keep"),TEXT("steal"),TEXT("attack"),
                TEXT("rescue"),TEXT("wait"),TEXT("search"),TEXT("bury"),TEXT("content"),TEXT("serve"),TEXT("govern"),
                TEXT("aid"),TEXT("levy"),TEXT("share"),TEXT("found"),TEXT("failed"),TEXT("raid"),TEXT("wounded"),
                TEXT("deliver"),TEXT("broken"),TEXT("captive"),TEXT("release"),TEXT("discover"),TEXT("cure"),TEXT("died"),
                TEXT("wrong"),TEXT("oust"),TEXT("heard"),TEXT("obey"),TEXT("object"),TEXT("ignorant"),TEXT("absent"),
                TEXT("dispatch"),TEXT("aid-raid"),TEXT("stay"),TEXT("earn"),TEXT("abstain"),TEXT("helped"),TEXT("collected"),
                TEXT("distributed"),TEXT("promised"),TEXT("unwilling"),TEXT("hired"),TEXT("turned-down")})
        if(!Worth.Contains(K))return L.Fail(TEXT("catalogue"),K,TEXT("missing option"));
    L.File=TEXT("story-rules.json");
    FFileHelper::LoadFileToString(Raw,*(Folder()/L.File));Rules=Read(Raw);
    if(!L.Shape(Rules,TEXT("root"),
         TEXT("members:p salt:i thinkDays:p journeyDays:p makeDays:p rulingDays:p noticeDC:p inspectDC:p searchDC:p raidHelp:i ")
         TEXT("priceCoins:p richCoins:p trustQ:i regardWorthQ:i holdWorthQ:i payWorthQ:i retryWorthQ:i rationUnits:p attempts:p ")
         TEXT("timingRuns:p choiceTrials:p floorPerMillion:p ceilingPerMillion:p whyCount:p priceWorthQ:p needWorthQ:p trustStepQ:p noticeMoveDC:p seatFeeCoins:i pressureQ:p ")
         TEXT("persuade:l tags:a crafts:a things:a natures:a ways:a wants:a deeds:o"))
       ||!L.Index(Rules,TEXT("tags"),TEXT("id:s label:s part:s? wear:p? wearPerDay:p? master:b? pushQ:o? secret:b?"),Tags)
       ||!L.Index(Rules,TEXT("crafts"),TEXT("id:s label:s"),Crafts)||!L.Index(Rules,TEXT("things"),TEXT("id:s label:s"),Things)
       ||!L.Index(Rules,TEXT("natures"),TEXT("id:s option:s tags:l"),Natures)||!L.Index(Rules,TEXT("ways"),TEXT("id:s needs:l"),Ways)
       ||!L.Rows(Rules,TEXT("wants"),TEXT("id:s when:s target:s goal:s"),Wants))return false;
    for(auto& S:Strings(Rules,TEXT("persuade"))){
        if(!Worth.Contains(S))return L.Fail(TEXT("root"),TEXT("persuade"),S);
        Persuade.Add(S);
    }
    for(auto& P:Rules->Values)if(FString(P.Key).EndsWith(TEXT("Q"))&&!L.Whole(P.Value,0,Policy.Scale))return L.Fail(TEXT("root"),FString(P.Key),TEXT("expected thousandths"));
    if(Law(TEXT("members"))>MAX_int16||Law(TEXT("attempts"))>100||Law(TEXT("regardWorthQ"))>1000||Law(TEXT("floorPerMillion"))>=Law(TEXT("ceilingPerMillion")))
        return L.Fail(TEXT("root"),TEXT("limits"),TEXT("bad range"));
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
        if(Head(G)==TEXT("without")&&(Needs.Num()!=1||Head(Needs[0])!=TEXT("thing")))return L.Fail(G,TEXT("needs"),TEXT("treatment requires one thing"));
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
        if((G==TEXT("alone")&&K!=TEXT("shared"))||(G==TEXT("hidden")&&K!=TEXT("secret"))||(Head(G)==TEXT("without")&&!Ways.Contains(G)))return L.Fail(Id,TEXT("goal"),TEXT("unresolved goal"));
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
    if(!L.Rows(Sheet,TEXT("villages"),TEXT("id:s granary:i"),Towns)||!L.Rows(Sheet,TEXT("cast"),TEXT("id:s label:s village:s adult:b? sex:i? parent:b? childOf:s? twin:s? sibling:s? stat:s? soulQ:o? spreadQ:i? tags:l? crafts:l? purse:i? regard:o?"),Cast)
        ||!L.Rows(Sheet,TEXT("things"),TEXT("id:s where:s?"),Stock)||!L.Index(Sheet,TEXT("places"),TEXT("id:s dc:p"),Places)
        ||!L.Index(Sheet,TEXT("seats"),TEXT("id:s label:s holders:l name:s"),Seats)||!L.Rows(Sheet,TEXT("knows"),TEXT("who:l fact:s yes:b?"),Knows,false)
        ||!L.Rows(Sheet,TEXT("outcomes"),TEXT("id:s label:s all:l"),Outcomes))return false;
    if(Towns.IsEmpty()||Towns.Num()>2||Cast.IsEmpty()||Outcomes.IsEmpty()||!Strings(Outcomes.Last(),TEXT("all")).IsEmpty())return L.Fail(TEXT("root"),TEXT("rows"),TEXT("need 1-2 villages, cast and a fallback outcome"));
    if(Outcomes.ContainsByPredicate([](auto& O){return Str(O,TEXT("id"))==TEXT("interrupted");}))return L.Fail(TEXT("interrupted"),TEXT("id"),TEXT("reserved ledger outcome"));
    for(auto T:Towns)Villages.Add(Str(T,TEXT("id")));
    for(auto A:Cast){
        auto Id=Str(A,TEXT("id"));
        if(!Villages.Contains(Str(A,TEXT("village")))||Id.Contains(TEXT(":"))||Id==TEXT("*"))return L.Fail(Id,TEXT("village"),TEXT("bad role or village"));
        for(auto K:{TEXT("childOf"),TEXT("twin"),TEXT("sibling")})if(A->HasField(K)&&!Roles.Contains(Str(A,K)))return L.Fail(Id,K,TEXT("expected earlier role"));
        if(int(A->HasField(TEXT("childOf")))+int(A->HasField(TEXT("twin")))+int(A->HasField(TEXT("sibling")))>1)return L.Fail(Id,TEXT("cast"),TEXT("ambiguous kin filter"));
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
        FString At=Str(O,TEXT("where"));
        if(!Things.Contains(K)||(!At.IsEmpty()&&(Places.Contains(At)==Roles.Contains(At))))return L.Fail(K,TEXT("where"),TEXT("unknown thing or ambiguous location"));
    }
    TFunction<bool(FString)> ValidFact=[&](FString F){
        TArray<FString> X;F.ParseIntoArray(X,TEXT(":"),false);
        if(X.Num()<2)return false;
        if(X[0]==TEXT("shared"))return X.Num()==2&&Seats.Contains(X[1]);
        if(X[0]==TEXT("at"))return X.Num()==3&&Things.Contains(X[1])&&Places.Contains(X[2]);
        if(X[0]==TEXT("nature"))return X.Num()==3&&Things.Contains(X[1])&&Natures.Contains(X[2]);
        if(!Roles.Contains(X[1]))return false;
        if(X[0]==TEXT("knows"))return X.Num()>=4&&X[2]!=TEXT("knows")&&ValidFact(Tail(Tail(F)));
        if(X[0]==TEXT("dead")||X[0]==TEXT("rich"))return X.Num()==2;
        if(X[0]==TEXT("did"))return X.Num()==4&&Worth.Contains(X[2])&&Roles.Contains(X[3]);
        return X.Num()==3&&((X[0]==TEXT("tag")&&Tags.Contains(X[2]))||(X[0]==TEXT("craft")&&Crafts.Contains(X[2]))||
            (X[0]==TEXT("has")&&Things.Contains(X[2]))||(X[0]==TEXT("alone")&&Seats.Contains(X[2]))||(X[0]==TEXT("held")&&Roles.Contains(X[2])));
    };
    for(auto O:Knows){
        if(!ValidFact(Str(O,TEXT("fact"))))return L.Fail(TEXT("knows"),TEXT("fact"),Str(O,TEXT("fact")));
        for(auto S:Strings(O,TEXT("who")))if(S!=TEXT("*")&&S!=TEXT("-")&&!Roles.Contains(S))return L.Fail(TEXT("knows"),TEXT("who"),S);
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
    if(K==TEXT("home"))return People[A].Alive()&&Book.Villages[People[A].Village]==X;
    if(K==TEXT("dead"))return !People[A].Alive();
    if(!People[A].Alive())return false;
    if(K==TEXT("knows"))return Believes(A,X);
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
    if(Yes&&Head(F)==TEXT("at")&&Items[Head(Tail(F))].Owner==A)return;
    if(Head(F)==TEXT("has")&&Head(Tail(F))==Id(A)&&Items[Tail(Tail(F))].Owner==A&&!Yes)return;
    if(Yes&&Head(F)==TEXT("home"))for(auto& E:P.Beliefs)
        if(E.Key!=F&&E.Key.StartsWith(TEXT("home:")+Head(Tail(F))+TEXT(":")))E.Value.Yes=false;
    if(Yes!=True(F)&&(!P.Beliefs.Contains(F)||Believes(A,F)!=Yes))FalseBeliefs++;
    if(Yes&&(Head(F)==TEXT("craft")||Head(F)==TEXT("has"))&&!Believes(A,F)){
        if(Head(F)==TEXT("has"))P.Blocked.Remove(Tail(F));
        else for(auto& Way:Book.Ways)if(Strings(Way.Value,TEXT("needs")).Contains(TEXT("craft:")+Tail(Tail(F))))
            P.Blocked.Remove(Head(Tail(F))+TEXT(":")+Tail(Way.Key));
    }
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
        const int Kin=Twin>=0?Twin:Role(Str(Row,TEXT("sibling")));
        int Stat=Map.Catalogue().Sheet.Stats.IndexOfByPredicate([&](auto& X){return X.Id==Str(Row,TEXT("stat"));});
        int Best=-1,Points=-1;
        for(int S=0;S<V.Folk.Num();S++){
            auto& F=V.Folk[S];
            if(!F.Alive()||People.ContainsByPredicate([&](auto& P){return P.Id==F.Life.Id;})||
                (Row->HasField(TEXT("adult"))&&Map.Adult(F)!=Flag(Row,TEXT("adult")))||(Row->HasField(TEXT("sex"))&&F.Sex!=Num(Row,TEXT("sex")))||
                (Flag(Row,TEXT("parent"))&&F.Child<0)||(Parent>=0&&F.Life.Parent!=People[Parent].Id&&F.Father!=People[Parent].Id))continue;
            if(Kin>=0){
                if(People[Kin].Village!=I||F.Partner==People[Kin].Slot||F.Life.Parent||F.Father)continue;
                auto Candidate=F;
                if(Twin>=0)Candidate.Life.Born=Folk(Twin).Life.Born;
                if(Row->HasField(TEXT("adult"))&&Map.Adult(Candidate)!=Flag(Row,TEXT("adult")))continue;
            }
            int Q=Stat<0?0:FolkStatPoints(Map,F,Stat);
            if(Q>Points){Points=Q;Best=S;}
        }
        if(Best<0){Error=Str(Book.Sheet,TEXT("id"))+TEXT(": ")+Id(A)+TEXT(": cast: no suitable resident");return false;}
        auto& P=People.AddDefaulted_GetRef();auto& F=V.Folk[Best];
        P.Id=F.Life.Id;P.Village=I;P.Slot=Best;P.Coins=Num(Row,TEXT("purse"));
        if(Kin>=0){
            auto& T=Folk(Kin);
            auto Abroad=[&](uint8 Sex){
                FFolkDeath D;
                D.Id=Map.Next++;D.House=T.House;D.Sex=Sex;D.Kind=T.Kind;
                D.Born=FMath::Min(T.Life.Born,F.Life.Born)-Map.Years(FolkLaw.AdultYears);
                V.Abroad.Add(D);return D.Id;
            };
            if(!T.Life.Parent)T.Life.Parent=Abroad(1);
            if(!T.Father)T.Father=Abroad(0);
            F.House=T.House;F.Life.Parent=T.Life.Parent;F.Father=T.Father;F.Mother=T.Mother;F.Sire=T.Sire;
            if(Twin>=0)F.Life.Born=T.Life.Born;
            V.RoofStale=true;
        }
        P.Adult=Map.Adult(F);
        Axes(F.Soul,Object(Row,TEXT("soulQ")),Num(Row,TEXT("spreadQ")),Dice(A));F.Born=F.Soul;
        P.Name=FolkName(Map.Catalogue(),V,P.Id,false);P.Soul=FolkSoulWords(F.Soul);
        for(auto T:Strings(Row,TEXT("tags")))Tag(A,T,A,true,-1);
    }
    for(auto& X:Book.Things)Items.Add(X.Key,FStoryItem{});
    for(auto& Value:Book.Sheet->GetArrayField(TEXT("things"))){
        auto O=Value->AsObject();auto& X=Items[Str(O,TEXT("id"))];X.Owner=Role(Str(O,TEXT("where")));if(X.Owner<0)X.Place=Str(O,TEXT("where"));
    }
    for(int A=0;A<People.Num();A++){
        auto Row=Book.Cast[A];auto& P=People[A];
        FFolkMap::FHereScope Scope(Village(A),nullptr);
        if(auto T=Object(Row,TEXT("regard")))for(auto& E:T->Values){
            int B=Role(FString(E.Key));if(A!=B)Map.Tie(Village(A),P.Slot,People[B].Id,E.Value->AsNumber(),P.Village==People[B].Village?People[B].Slot:-1);
        }
        for(int B=0;B<People.Num();B++)Learn(A,Fact(TEXT("home"),Id(B),Book.Villages[People[B].Village]));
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
    for(auto& X:Items)if(X.Value.Owner>=0)Learn(X.Value.Owner,Fact(TEXT("has"),Id(X.Value.Owner),X.Key));
    return Map.Valid();
}

TArray<FStoryWant> FFolkStory::Wants(int A) const
{
    TArray<FStoryWant> Out;
    for(auto W:Book.Wants){
        FString When=Str(W,TEXT("when")),Target=Str(W,TEXT("target")),Goal=Str(W,TEXT("goal")),Verb=Str(W,TEXT("id"));
        for(int B=0;B<People.Num();B++){
            if(Believes(A,TEXT("dead:")+Id(B))||(Target==TEXT("self"))!=(A==B))continue;
            if(Target==TEXT("dear")&&Regard(A,B)<Book.Law(TEXT("trustQ")))continue;
            if(Target==TEXT("enemy")&&Regard(A,B)>-Book.Law(TEXT("trustQ")))continue;
            FString F;
            if(Head(When)==TEXT("tag"))F=Fact(TEXT("tag"),Id(B),Tail(When));
            if(When==TEXT("poor")&&!Believes(A,TEXT("rich:")+Id(A)))F=TEXT("rich:")+Id(A);
            if(When==TEXT("shared"))for(auto& S:Book.Seats)if(Believes(A,TEXT("shared:")+S.Key)){F=TEXT("shared:")+S.Key;Goal=Head(Goal)+TEXT(":")+S.Key;break;}
            if(When==TEXT("held"))for(auto& S:Book.Roles)if(Believes(A,Fact(TEXT("held"),Id(B),S))){F=Fact(TEXT("held"),Id(B),S);break;}
            if(When==TEXT("secret"))for(auto& T:Book.Tags)if(!People[A].Exposed.Contains(T.Key)&&Flag(T.Value,TEXT("secret"))&&Believes(A,Fact(TEXT("tag"),Id(A),T.Key))){F=Fact(TEXT("tag"),Id(A),T.Key);Goal=Head(Goal)+TEXT(":")+T.Key;break;}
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
        if(K==TEXT("thing")){
            if(Believes(A,Fact(TEXT("has"),Id(A),X)))return {TEXT("have"),X,Fact(TEXT("has"),Id(A),X),A};
            int Owner=Seek(A,[&](int B){return Believes(A,Fact(TEXT("has"),Id(B),X));});
            if(Owner>=0)return {TEXT("owner"),X,Fact(TEXT("has"),Id(Owner),X),Owner};
        }
        if(!Book.Ways.Contains(G)){
            if(K!=TEXT("thing"))return {K,X,{},Want.For};
            for(auto& P:Book.Places)if(Believes(A,Fact(TEXT("at"),X,P.Key)))return {TEXT("at"),X,Fact(TEXT("at"),X,P.Key),A};
            return {TEXT("seek"),X};
        }
        FString Next,Use;
        for(auto N:Strings(Book.Ways[G],TEXT("needs"))){
            const FString Item=Tail(N);
            if(Head(N)==TEXT("craft")){
                if(Believes(A,Fact(TEXT("craft"),Id(A),Item)))continue;
                int Worker=Seek(A,[&](int B){return Believes(A,Fact(TEXT("craft"),Id(B),Item));});
                if(Worker>=0)return {TEXT("hire"),X,Fact(TEXT("craft"),Id(Worker),Item),Worker};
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
    for(int A=0;A<People.Num();A++){
        auto& P=People[A];
        if(P.Alive()){
            for(auto& E:P.Tags){
                auto T=Book.Tags[E.Key];
                if(!T->HasField(TEXT("part")))continue;
                Wear(A,E.Key,Num(T,TEXT("wearPerDay")));
                if(!P.Alive())break;
            }
        }
        if(!P.Alive()){
            const auto* Lost=Village(A).Buried(P.Id);
            bool Affected=false;
            if(Lost&&Lost->Cause==uint8(EDeath::Wear)){
                const auto& Parts=Map.Catalogue().Body.Plans[Map.Catalogue().Plan[Lost->Kind]].Parts;
                for(auto& T:P.Wear)if(Parts.IsValidIndex(Lost->Part)&&Parts[Lost->Part].Id==Str(Book.Tags[T.Key],TEXT("part")))Affected=true;
            }
            Death(A,Affected);
        }
    }
    Observe();Rule();
    for(int A=0;A<People.Num();A++)if(People[A].Alive()&&People[A].Captor<0&&Map.Adult(Folk(A))&&!Map.Unable(Folk(A))&&Map.Day>=People[A].Next&&!Busy(A)){
        Think(A);Observe();
    }
    Work();Observe();Tell();
}
FCheckResult FFolkStory::Check(int A,ECheckUse Use,int B,int Dc,int Bonus)
{
    auto& C=Map.Catalogue().Checks;
    auto& Row=*C.Find(Use);
    auto Mod=[&](int W,const FCheckRow& X){
        FFolkMap::FHereScope Scope(Village(W),nullptr);
        return Map.Mod(Village(W),Folk(W),X);
    };
    int M=Mod(A,Row)+Bonus;
    if(B>=0)return C.Opposed(M,Mod(B,C.Rows[Row.Against]),Dice(A));
    return C.Roll(M,Dc<0?Row.Dc:Dc,Dice(A));
}
FSoul FFolkStory::Mind(int A) const
{
    FSoul S=Folk(A).Soul;
    for(auto& T:People[A].Tags){
        if(Flag(Book.Tags[T.Key],TEXT("master"))&&People[T.Value].Alive())return Folk(T.Value).Soul;
        auto& Stream=Streams[People[A].Village];
        Axes(S,Object(Book.Tags[T.Key],TEXT("pushQ")),0,Stream,true);
    }
    return S;
}
int FFolkStory::Sway(int A)
{
    return Map.Catalogue().Checks.Find(ECheckUse::Persuade)->Of(Check(A,ECheckUse::Persuade).Degree).Sway;
}
FStoryPick FFolkStory::Pick(int A,const TArray<TPair<FString,int>>& Options,const FString& Reason,int SwayQ,int Standing)
{
    TArray<FSoulChoice,TInlineAllocator<8>> Choices;
    for(auto& P:Options){
        int Error=0;
        if(Options.Num()>1){
            auto J=Check(A,ECheckUse::Judge);
            Error=Map.Catalogue().Checks.Find(ECheckUse::Judge)->Of(J.Degree).Error*(J.Die&1?1:-1);
        }
        Choices.Add({Book.Policy.Find(TEXT("story-")+P.Key),FMath::Clamp(Book.Worth[P.Key]+P.Value+Error+(Book.Persuade.Contains(P.Key)?SwayQ:0),0,Book.Policy.Scale)});
    }
    FSoul S=Mind(A);
    FStoryPick V;
    static_cast<FSoulVerdict&>(V)=Book.Policy.Evaluate(S,Choices,Standing);
    check(V.HasPick);
    if(Book.Policy.Evaluate(Folk(A).Soul,Choices,Standing).Pick.Option!=V.Pick.Option){
        Redirected++;
        for(auto& T:People[A].Tags)if(auto N=Evidence.Find(Fact(TEXT("tag"),Id(A),T.Key)))V.Cause=FMath::Max(V.Cause,*N);
    }
    V.Pole=V.HasRunnerUp?Reason:TEXT("only choice");
    if(V.Reason==ESoulReason::Commitment){V.Pole=TEXT("habit");return V;}
    int Biggest=0;
    if(V.HasRunnerUp)for(int I=0;I<SoulAxes;I++){
        int D=V.Pick.Terms[I]-V.RunnerUp.Terms[I];
        if(D<=Biggest)continue;
        FSoul Neutral=S;Neutral.Q[I]=0;
        if(Book.Policy.Evaluate(Neutral,Choices,Standing).Pick.Option==V.Pick.Option)continue;
        Biggest=D;V.Axis=Book.Axes[I];V.Pole=(S.Q[I]>0?Book.Positive:Book.Negative)[I];
    }
    return V;
}
FString FFolkStory::Verb(const FSoulVerdict& V) const{return Book.Policy.Options[V.Pick.Option].Id.RightChop(6);}
int FFolkStory::Beat(int A,const FString& V,int B,const FString& Item,int Cause,const FStoryPick* Choice,bool False)
{
    const auto& O=Book.Policy.Options[Book.Policy.Find(TEXT("story-")+V)];
    int N=Beats.Num();
    auto& E=Beats.AddDefaulted_GetRef();
    E.Day=Map.Day;E.Actor=A;E.Other=B;E.Cause=Cause;E.Verb=V;E.Item=Item;E.Open=!Flag(O.Data,TEXT("hidden"));E.False=False;
    E.Text=People[A].Name+TEXT(" ")+O.Label.Replace(TEXT("{item}"),*Book.Label(Item)).Replace(TEXT("{other}"),*People[B].Name)+TEXT(".");
    if(Choice){
        E.Choice=true;E.Margin=Choice->Margin;
        E.Axis=Choice->Axis;E.Pole=Choice->Pole;Also(N,Choice->Cause);
    }
    return N;
}
void FFolkStory::MoveTie(int A,int B,const FString& V)
{
    if(A==B||!People[B].Alive())return;
    FFolkMap::FHereScope Scope(Village(B),nullptr);
    Map.Tie(Village(B),People[B].Slot,People[A].Id,Num(Object(Book.Rules,TEXT("deeds")),V),People[A].Village==People[B].Village?People[A].Slot:-1);
}
void FFolkStory::Tag(int A,const FString& K,int Source,bool On,int Cause)
{
    auto T=Book.Tags[K];auto& P=People[A];
    if(!P.Alive()||On==P.Tags.Contains(K))return;
    if(On)P.Tags.Add(K,Source);
    else P.Tags.Remove(K);
    FString F=Fact(TEXT("tag"),Id(A),K);
    Learn(A,F,On,-1,Cause);
    if(Cause>=0){
        Evidence.Add(F,Cause);
    }
    if(T->HasField(TEXT("part")))Wear(A,K,On?Num(T,TEXT("wear")):0);
}
void FFolkStory::Wear(int A,const FString& K,int Amount)
{
    auto T=Book.Tags[K];auto& P=People[A];auto& V=Village(A);
    FFolkMap::FHereScope Scope(V,nullptr);
    const auto& Plan=Map.Catalogue().Body.Plans[Map.Plan(Folk(A))];
    int Part=Plan.Parts.IndexOfByPredicate([&](auto& X){return X.Id==Str(T,TEXT("part"));});
    if(Amount){
        P.Wear.FindOrAdd(K)+=Amount;
        if(Map.Hurt(V,P.Slot,{0,0,uint8(Part),EMark::Wear,uint8(Amount)},EDeath::Wear)){P.Slot=-1;Death(A,true);}
    }else{
        for(int I=0;I<V.Marks.Num();I++){
            auto& M=V.Marks[I];
            if(M.Who!=P.Id||M.Part!=Part||M.Kind!=EMark::Wear)continue;
            if(M.Severity<=P.Wear.FindRef(K))V.Marks.RemoveAt(I);
            else M.Severity-=P.Wear[K];
            break;
        }
        P.Wear.Remove(K);
        Map.Refresh(V,P.Slot);
    }
}
void FFolkStory::Give(int A,const FString& K,int Cause)
{
    auto& X=Items[K];int Old=X.Owner;
    for(auto& E:People[A].Beliefs)if(E.Key.StartsWith(TEXT("at:")+K+TEXT(":"))||(E.Key.EndsWith(TEXT(":")+K)&&E.Key.StartsWith(TEXT("has:"))))E.Value.Yes=false;
    X.Owner=A;X.Place.Reset();X.Cause=Cause;
    if(Old>=0&&Old!=A)Learn(Old,Fact(TEXT("has"),Id(Old),K),false,-1,Cause);
    FString F=Fact(TEXT("has"),Id(A),K);
    Learn(A,F,true,-1,Cause);Evidence.Add(F,Cause);
}
void FFolkStory::Coins(int A,int Change)
{
    People[A].Coins+=Change;
    Learn(A,TEXT("rich:")+Id(A),People[A].Coins>=Book.Law(TEXT("richCoins")));
}
void FFolkStory::Expose(int A,const FString& F,int N)
{
    People[A].Exposed.Add(Tail(Tail(F)));
    for(int B=0;B<People.Num();B++)if(People[B].Alive()&&(People[B].Village==People[A].Village||B==Beats[N].Other)){
        People[B].Exposed.Add(F);
        Learn(B,F,true,A,N);
    }
}
void FFolkStory::Harm(int A,int Cause)
{
    FFolkMap::FHereScope Scope(Village(A),nullptr);
    Map.Injure(Village(A),People[A].Slot,Map.Adult(Folk(A)),Dice(A),Map.Catalogue().Checks.Find(ECheckUse::Fight)->Injury);
    People[A].HarmCause=Cause;
    Consequences.Add(Cause);
    if(!Folk(A).Alive()){People[A].Slot=-1;Death(A,false);}
}
int FFolkStory::Child(int A) const
{
    for(int B=0;B<People.Num();B++)if(People[B].Alive()&&(Folk(B).Life.Parent==People[A].Id||Folk(B).Father==People[A].Id))return B;
    return -1;
}
FString FFolkStory::Hold(int A,int B) const
{
    int C=Child(B);
    if(C>=0&&Believes(A,Fact(TEXT("held"),Id(C),Id(A))))return Fact(TEXT("held"),Id(C),Id(A));
    for(auto& T:Book.Tags)if(!People[A].Exposed.Contains(Fact(TEXT("tag"),Id(B),T.Key))&&!People[A].Confidences.Contains(Fact(TEXT("tag"),Id(B),T.Key))&&Flag(T.Value,TEXT("secret"))&&Believes(A,Fact(TEXT("tag"),Id(B),T.Key)))return Fact(TEXT("tag"),Id(B),T.Key);
    for(auto& D:Deals)if(D.Worker==B&&D.End.IsEmpty()){
        auto N=Need(B,{TEXT("thing:")+D.Item,TEXT("serve"),D.For});
        if(Items.Contains(N.Item)&&Believes(A,Fact(TEXT("has"),Id(A),N.Item)))return Fact(TEXT("has"),Id(A),N.Item);
    }
    return {};
}
bool FFolkStory::Busy(int A) const
{
    return Jobs.ContainsByPredicate([&](auto& J){return J.Actor==A||(J.Helper==A&&J.Kind==TEXT("raid"));})||
        Deals.ContainsByPredicate([&](auto& D){return D.End.IsEmpty()&&D.Client==A;});
}
void FFolkStory::Observe()
{
    while(Seen<Beats.Num()){
        int I=Seen++;const auto& E=Beats[I];
        const FString F=Fact(TEXT("did"),Id(E.Actor),E.Verb)+TEXT(":")+Id(E.Other);
        Evidence.Add(F,I);
        for(int A=0;A<People.Num();A++){
            if(!People[A].Alive())continue;
            bool Party=A==E.Actor;
            if(E.Verb==TEXT("died")&&People[A].Village==People[E.Actor].Village)Learn(A,TEXT("dead:")+Id(E.Actor),true,-1,I);
            if(E.Verb==TEXT("cure")&&People[A].Village==People[E.Actor].Village)Learn(A,Fact(TEXT("tag"),Id(E.Actor),E.Item),false,-1,I);
            if(!Party&&People[A].Village!=People[E.Actor].Village)continue;
            if(!E.Open&&A!=E.Actor&&Check(A,ECheckUse::Notice,-1,Book.Law(TEXT("noticeDC"))).Degree<EDegree::Success)continue;
            Learn(A,F,true,-1,I);
            if(E.Verb==TEXT("captive")||E.Verb==TEXT("release"))Learn(A,Fact(TEXT("held"),Id(E.Other),Id(E.Actor)),E.Verb==TEXT("captive"),-1,I);
            if(E.Verb==TEXT("raid")||E.Verb==TEXT("deliver"))Learn(A,Fact(TEXT("has"),Id(E.Verb==TEXT("raid")?E.Actor:E.Other),E.Item),true,-1,I);
        }
    }
}

void FFolkStory::Also(int N,int Cause)
{
    if(Cause>=0&&Cause<N&&Beats[N].Cause!=Cause)Beats[N].Also.AddUnique(Cause);
}
void FFolkStory::Progress(int A,const FString& Goal,int N)
{
    People[A].Progress.Add(Goal,N);
    for(auto& D:Deals)if(D.Worker==A&&D.End.IsEmpty()&&Goal==TEXT("thing:")+D.Item)D.Cause=N;
}
void FFolkStory::Death(int A,bool Wear)
{
    FString F=TEXT("dead:")+Id(A);
    if(Evidence.Contains(F))return;
    auto& P=People[A];
    const auto* D=Village(A).Buried(P.Id);
    if(!D)return;
    int C=-1;
    if(Wear){
        for(auto& E:P.Progress)if(Head(E.Key)==TEXT("without"))C=FMath::Max(C,E.Value);
        for(auto& E:Deals)if(E.For==A)C=FMath::Max(C,E.Cause);
        for(auto& E:P.Tags)if(P.Wear.Contains(E.Key)){
            if(auto* Why=Evidence.Find(Fact(TEXT("tag"),Id(A),E.Key)))C=FMath::Max(C,*Why);
        }
    }else if(D->Cause==uint8(EDeath::Injury))C=P.HarmCause;
    int N=Beat(A,TEXT("died"),A,{},C);
    const TCHAR* Causes[]={TEXT("starvation"),TEXT("exposure"),TEXT("age"),TEXT("a mishap"),TEXT("violence"),TEXT("injury"),TEXT("wear"),TEXT("illness")};
    static_assert(UE_ARRAY_COUNT(Causes)==int(EDeath::Count));
    FString Part;
    const auto& Parts=Map.Catalogue().Body.Plans[Map.Catalogue().Plan[D->Kind]].Parts;
    if(Parts.IsValidIndex(D->Part))Part=TEXT(" of the ")+Parts[D->Part].Label.ToLower();
    Beats[N].Text=P.Name+TEXT(" died of ")+Causes[D->Cause]+Part+TEXT(".");
    if(!Wear&&C<0&&Interrupted<0)Interrupted=N;
    Evidence.Add(F,N);Consequences.Add(N);
    for(auto& Other:People)if(Other.Captor==A)Other.Captor=-1;
    for(int I=0;I<People.Num();I++)if(People[I].Alive()){
        TArray<FString> Lift;
        for(auto& K:People[I].Tags)if(K.Value==A&&Flag(Book.Tags[K.Key],TEXT("master")))Lift.Add(K.Key);
        for(auto& K:Lift)Tag(I,K,A,false,N);
    }
    for(auto& E:Items)if(E.Value.Owner==A){E.Value.Owner=-1;E.Value.Place=Book.Villages[P.Village];}
}
int FFolkStory::Seek(int A,TFunctionRef<bool(int)> Fits) const
{
    int Best=-1,Score=MIN_int32;
    for(int B=0;B<People.Num();B++){
        if(A==B||!People[B].Adult||Believes(A,TEXT("dead:")+Id(B)))continue;
        int Q=Regard(A,B);
        if(Q>Score&&Fits(B)){Best=B;Score=Q;}
    }
    return Best;
}
void FFolkStory::Rule()
{
    const int Days=Book.Law(TEXT("rulingDays"));
    if((Map.Day-1)%Days)return;
    for(auto& Seat:Book.Seats){
        auto H=Strings(Seat.Value,TEXT("holders"));
        int A=Role(H[((Map.Day-1)/Days)%H.Num()]);
        if(!People[A].Alive()||People[A].Captor>=0||Busy(A)||Map.Unable(Folk(A))||
           Beats.ContainsByPredicate([&](auto& E){return E.Verb==TEXT("oust")&&E.Other==A&&E.Item==Seat.Key;}))continue;
        int Public=Role(Str(Seat.Value,TEXT("name")));
        auto& V=Village(A);int To=V.Neighbour;
        const int Units=Book.Law(TEXT("rationUnits"));
        int B=Seek(A,[&](int X){return Believes(A,Fact(TEXT("home"),Id(X),Book.Villages[People[A].Village]));});
        if(B<0)continue;
        TArray<TPair<FString,int>> Choices{{TEXT("abstain"),0}};
        if(V.Granary>=Units){
            Choices.Add({TEXT("share"),0});
            if(To>=0)Choices.Add({TEXT("aid"),Map.Villages[To].Granary<Units?Book.Law(TEXT("payWorthQ")):0});
        }
        if(To>=0&&Map.Villages[To].Granary>=Units)Choices.Add({TEXT("levy"),V.Granary<Units?Book.Law(TEXT("payWorthQ")):0});
        if(Choices.Num()==1)continue;
        auto Intent=Pick(A,{{TEXT("govern"),Book.Law(TEXT("needWorthQ"))},{TEXT("content"),0}});
        if(Verb(Intent)==TEXT("content"))continue;
        int C=Beat(A,TEXT("govern"),A,Seat.Key,-1,&Intent);
        auto Decision=Pick(A,Choices);auto K=Verb(Decision);
        int N=Beat(A,K,Public,Seat.Key,C,&Decision);
        if(K==TEXT("abstain"))continue;
        if(!People[B].Alive()||People[B].Village!=People[A].Village||Jobs.ContainsByPredicate([&](auto& J){return J.Actor==B||J.Helper==B;})||People[B].Captor>=0||Map.Unable(Folk(B))){
            Beat(A,TEXT("absent"),B,Seat.Key,N);continue;
        }
        int Fee=FMath::Min(Book.Law(TEXT("seatFeeCoins")),People[A].Coins);
        int Pull=Regard(B,Public)*Book.Law(TEXT("regardWorthQ"))/1000+(Fee?Book.Law(TEXT("payWorthQ")):0);
        auto Answer=Pick(B,{{TEXT("obey"),Pull},{TEXT("object"),0}},Fee?TEXT("price"):TEXT("regard"),Sway(A));
        int E=Beat(B,Verb(Answer),Public,Seat.Key,N,&Answer);
        if(Verb(Answer)!=TEXT("obey"))continue;
        if((K==TEXT("levy")?Map.Villages[To].Granary:V.Granary)<Units)continue;
        Coins(A,-Fee);Coins(B,Fee);
        int Act=Beat(Public,K==TEXT("levy")?TEXT("collected"):K==TEXT("aid")?TEXT("helped"):TEXT("distributed"),B,Seat.Key,E);
        Consequences.Add(Act);
        if(K==TEXT("share")){
            V.Granary-=Units;
            for(auto& F:V.Folk)if(F.Alive())F.Food+=float(Units)/V.Living;
        }else{
            int Delta=K==TEXT("levy")?Units:-Units;
            V.Granary+=Delta;Map.Villages[To].Granary-=Delta;
        }
        auto& T=K==TEXT("share")?V:Map.Villages[To];
        FFolkMap::FHereScope Scope(T,nullptr);
        for(int S=0;S<T.Folk.Num();S++)if(T.Folk[S].Alive()&&T.Folk[S].Life.Id!=People[Public].Id)
            Map.Tie(T,S,People[Public].Id,Num(Object(Book.Rules,TEXT("deeds")),K));
    }
}

void FFolkStory::Think(int A)
{
    auto& P=People[A];
    P.Next=Map.Day+Book.Law(TEXT("thinkDays"));
    const int Price=Book.Law(TEXT("priceCoins")),Trust=Book.Law(TEXT("trustStepQ"));
    auto WantsNow=Wants(A);
    int D=Deals.IndexOfByPredicate([&](auto& E){return E.Worker==A&&E.End.IsEmpty();});
    if(D>=0){
        auto& E=Deals[D];
        if(Believes(A,TEXT("dead:")+Id(E.For))||Believes(A,TEXT("dead:")+Id(E.Client)))return;
        WantsNow.Add({TEXT("thing:")+E.Item,TEXT("serve"),E.For,E.Cause,Book.Worth[TEXT("serve")],D});
    }
    using FOptions=TArray<TPair<FString,int>>;
    FOptions Desires;
    for(auto& W:WantsNow){
        int Q=W.For==A?0:Regard(A,W.For)*Book.Law(TEXT("regardWorthQ"))/1000;
        if(W.Verb==TEXT("serve"))Q+=Book.Law(TEXT("needWorthQ"));
        if(Head(W.Goal)==TEXT("alone")){
            for(auto S:Strings(Book.Seats[Tail(W.Goal)],TEXT("holders")))if(S!=Id(A))Q-=Regard(A,Role(S))*Book.Law(TEXT("regardWorthQ"))/1000;
        }
        Desires.Add({W.Verb,Q});
    }
    if(Desires.IsEmpty())return;
    Desires.Add({TEXT("content"),0});
    auto Intent=Pick(A,Desires,TEXT("regard"),0,P.Standing);FString Desire=Verb(Intent);
    P.Standing=Intent.Pick.Option;
    if(Desire==TEXT("content"))return;
    auto W=*WantsNow.FindByPredicate([&](auto& E){return E.Verb==Desire;});
    auto N=Need(A,W);
    int B=N.Other;
    FString X=N.Item,K=N.Kind;
    if(K==TEXT("have")&&W.Deal>=0){
        if(Items[X].Owner!=A){Learn(A,N.Fact,false);return;}
        Finish({A,A,Map.Day,W.Cause,X,N.Fact,W.Goal,K,W.For,W.Deal},W.Cause);
        return;
    }
    if(K==TEXT("have"))return;
    auto Local=[&](int T){return Believes(A,Fact(TEXT("home"),Id(T),Book.Villages[P.Village]));};
    auto Key=[&](int T,const FString& VerbId){
        FString Terms=Id(T)+TEXT(":")+X+TEXT(":")+Id(W.For);
        if(VerbId==TEXT("make"))Terms+=TEXT(":")+FString::FromInt(P.Attempts.FindRef(K+TEXT(":")+X));
        else if(VerbId==TEXT("expose"))Terms+=TEXT(":")+Hold(A,T);
        else if(VerbId!=TEXT("go")&&VerbId!=TEXT("attack")&&VerbId!=TEXT("use"))Terms+=TEXT(":")+FString::FromInt(Regard(A,T)/Trust);
        return VerbId+TEXT(":")+Terms;
    };
    if(K==TEXT("seek"))B=Seek(A,[&](int T){return !P.Tried.Contains(Key(T,TEXT("ask-around")));});
    if(K==TEXT("alone"))B=Seek(A,[&](int T){return Strings(Book.Seats[X],TEXT("holders")).Contains(Id(T));});
    if(K==TEXT("rich"))B=Seek(A,[&](int T){return Believes(A,TEXT("rich:")+Id(T));});
    if(K==TEXT("hidden"))B=Seek(A,[&](int T){return Believes(A,Fact(TEXT("did"),Id(T),TEXT("expose"))+TEXT(":")+Id(A));});
    if(K==TEXT("at"))B=Seek(A,[&](int T){return Local(T)&&!P.Tried.Contains(Key(T,TEXT("send")));});
    if(K==TEXT("free"))B=W.For;
    if(B<0&&K!=TEXT("seek")&&K!=TEXT("at"))return;
    bool HasOther=B>=0;
    if(B<0)B=A;
    if(K==TEXT("hire")||K==TEXT("owner")||K==TEXT("make")){
        if(auto* Loss=P.Blocked.Find(Id(B)+TEXT(":")+X)){
            if(W.Deal>=0)Close(W.Deal,*Loss,TEXT("broken"));
            return;
        }
        if(Deals.ContainsByPredicate([&](auto& E){return E.End.IsEmpty()&&E.Item==X&&E.Worker!=A;}))return;
        if(Jobs.ContainsByPredicate([&](auto& J){return J.Item==X&&J.Actor!=A;}))return;
        if(Head(W.Goal)==TEXT("without")&&Deals.ContainsByPredicate([&](auto& E){return E.Item==X&&E.For==W.For&&(E.End==TEXT("kept")||E.End==TEXT("twisted"));}))return;
    }
    FString HoldFact=A==B?FString():Hold(A,B);
    int Count=P.Attempts.FindRef(K+TEXT(":")+X);
    FOptions Options;
    auto Offer=[&](const FString& Move,int Q=0){
        if(P.Tried.Contains(Key(Move==TEXT("go")||Move==TEXT("search")?A:B,Move)))return;
        int Dc=Book.Law(TEXT("noticeMoveDC"))-Map.Catalogue().Checks.NeedEase*W.Worth/1000;
        if(Check(A,ECheckUse::Notice,-1,FMath::Max(0,Dc)).Degree>=EDegree::Success)Options.Add({Move,Q});
    };
    if(K==TEXT("hire")||K==TEXT("owner")){
        int Q=Regard(A,B)*Book.Law(TEXT("regardWorthQ"))/1000;
        Offer(TEXT("ask"),Q);
        if(P.Coins>=Price)Offer(TEXT("pay"),Q-Price*Book.Law(TEXT("priceWorthQ"))/P.Coins);
        Offer(TEXT("threaten"),-Q);
        if(!HoldFact.IsEmpty())Offer(TEXT("expose"));
        else if(Child(B)>=0)Offer(TEXT("abduct"),-Q);
        if(K==TEXT("owner"))Offer(TEXT("steal"),-Q);
    }else if(K==TEXT("seek")){
        if(HasOther)Offer(TEXT("ask-around"));
        if(Book.Things.Contains(X))Offer(TEXT("search"));
    }else if(K==TEXT("at")){
        if(Count<Book.Law(TEXT("attempts"))){
            Offer(TEXT("go"));if(HasOther)Offer(TEXT("send"));
        }
    }else if(K==TEXT("make")||K==TEXT("use")){
        if(Count<Book.Law(TEXT("attempts")))Offer(K);
    }else if(K==TEXT("alone")||K==TEXT("harm"))Offer(TEXT("attack"));
    else if(K==TEXT("free"))Offer(TEXT("rescue"));
    else if(K==TEXT("hidden"))Offer(TEXT("bury"));
    else if(K==TEXT("rich"))Offer(TEXT("earn"));
    int* Previous=P.Progress.Find(W.Goal);
    int Cause=Previous?*Previous:W.Cause;
    if(Options.IsEmpty()){
        if(W.Deal>=0&&Count>=Book.Law(TEXT("attempts"))&&(K==TEXT("make")||K==TEXT("at")))Close(W.Deal,Cause,TEXT("broken"));
        return;
    }
    if(!Previous){
        Cause=Beat(A,Desire,W.For,Tail(W.Goal),W.Cause,&Intent);
        Progress(A,W.Goal,Cause);
    }
    Options.Add({TEXT("wait"),-Count*Book.Law(TEXT("retryWorthQ"))});
    auto Decision=Pick(A,Options,K==TEXT("hire")?TEXT("price"):TEXT("need"));
    FString V=Verb(Decision);
    if(V==TEXT("wait"))return;
    if(V==TEXT("go")||V==TEXT("search"))B=A;
    if(V==TEXT("go"))Raids++;
    P.Tried.Add(Key(B,V));
    P.Attempts.FindOrAdd(K+TEXT(":")+X)++;
    FString Premise=V==TEXT("expose")?HoldFact:N.Fact;
    int To=P.Village;
    for(int I=0;I<Book.Villages.Num();I++)if(Believes(A,Fact(TEXT("home"),Id(B),Book.Villages[I])))To=I;
    bool False=(!Premise.IsEmpty()&&!True(Premise))||(B!=A&&(!People[B].Alive()||To!=People[B].Village));
    int M=Beat(A,V,B,X,Cause,&Decision,False);
    if(auto* E=P.Beliefs.Find(Premise))Also(M,E->Cause);
    Progress(A,W.Goal,M);
    FStoryWork J{A,B,Map.Day,M,X,Premise,W.Goal,V,W.For,W.Deal,P.Village,To};
    if(V==TEXT("make")||V==TEXT("search"))J.Due+=Book.Law(TEXT("makeDays"));
    else if(V==TEXT("go"))J.Due+=Book.Law(TEXT("journeyDays"));
    else if(To!=P.Village)J.Due+=Book.Law(TEXT("journeyDays"));
    if(J.Due>Map.Day)Jobs.Add(J);
    else Meet(J);
}

void FFolkStory::Meet(const FStoryWork& J)
{
    int A=J.Actor,B=J.Helper,C=J.Cause;
    auto& P=People[A];auto& T=People[B];
    const FString& V=J.Kind;const FString& X=J.Item;
    auto Done=[&](int N){Progress(A,J.Goal,N);};
    if(!T.Alive()||T.Village!=J.To||(T.Captor>=0&&V!=TEXT("rescue"))||Map.Unable(Folk(B))){
        int N=Beat(A,TEXT("absent"),B,X,C);Done(N);
        if(!T.Alive())Learn(A,TEXT("dead:")+Id(B),true,-1,N);
        else if(T.Village!=J.To){
            Learn(A,Fact(TEXT("home"),Id(B),Book.Villages[J.To]),false,-1,N);
            Learn(A,Fact(TEXT("home"),Id(B),Book.Villages[T.Village]),true,-1,N);
        }
        return;
    }
    if(A!=B)Meetings.Add({A,B});
    const int Pull=Regard(B,A)*Book.Law(TEXT("regardWorthQ"))/1000;
    if(V==TEXT("ask-around")){
        FString Report;
        for(auto& E:T.Beliefs){
            FString F=E.Key;
            if(!E.Value.Yes||T.Confidences.Contains(F))continue;
            if(((Head(F)==TEXT("craft")||Head(F)==TEXT("has"))&&Tail(Tail(F))==X&&!Believes(B,TEXT("dead:")+Head(Tail(F))))||
                (Head(F)==TEXT("at")&&Head(Tail(F))==X)){Report=F;break;}
        }
        if(Report.IsEmpty()){Done(Beat(B,TEXT("ignorant"),A,X,C));return;}
        int Interest=0;
        for(auto& W:Wants(B)){
            if(W.For==J.For&&Head(W.Goal)==TEXT("without"))Interest+=Book.Law(TEXT("needWorthQ"));
            if(Head(W.Goal)==TEXT("alone"))Interest-=Book.Law(TEXT("pressureQ"));
        }
        auto Picked=Pick(B,{{TEXT("tell"),Pull+Interest},{TEXT("withhold"),-Pull},{TEXT("lie"),-Pull}},Interest?TEXT("need"):TEXT("regard"),Sway(A));
        FString Answer=Verb(Picked);
        int N=Beat(B,Answer,A,X,C,&Picked,Answer==TEXT("tell")&&!True(Report));
        Also(N,T.Beliefs[Report].Cause);Done(N);
        if(Answer==TEXT("withhold"))return;
        if(Answer==TEXT("lie")){
            int Wrong=Seek(B,[&](int I){return I!=A&&!Believes(B,Fact(TEXT("craft"),Id(I),X));});
            if(Wrong<0)return;
            Report=Book.Crafts.Contains(X)?Fact(TEXT("craft"),Id(Wrong),X):Fact(TEXT("has"),Id(Wrong),X);
        }
        Learn(A,Report,true,B,N);if(Answer==TEXT("tell"))MoveTie(B,A,TEXT("tell"));return;
    }
    if(V==TEXT("send")){
        if(Busy(B)){Done(Beat(A,TEXT("absent"),B,X,C));return;}
        auto Picked=Pick(B,{{TEXT("aid-raid"),Pull},{TEXT("stay"),0}},TEXT("regard"));
        int N=Beat(B,Verb(Picked),A,X,C,&Picked);Done(N);
        if(Verb(Picked)==TEXT("stay"))return;
        Raids++;auto Trip=J;Trip.Kind=TEXT("raid");Trip.Cause=N;Trip.Due=Map.Day+Book.Law(TEXT("journeyDays"));
        Jobs.Add(Trip);return;
    }
    if(V==TEXT("use")){
        if(!T.Alive()||Items[X].Owner!=A||!T.Tags.Contains(Tail(J.Goal))){Done(Beat(A,TEXT("failed"),B,X,C));return;}
        auto& Tool=Items[X];
        if(Twisted(X)&&
           Check(B,ECheckUse::Notice,-1,Book.Law(TEXT("inspectDC"))).Degree>=EDegree::Success){
            int N=Beat(B,TEXT("discover"),A,X,C);Learn(B,Fact(TEXT("nature"),X,Tool.Nature),true,-1,N);
            MoveTie(Tool.Maker,B,TEXT("lie"));Consequences.Add(N);Done(N);return;
        }
        int N=Beat(B,TEXT("cure"),B,Tail(J.Goal),C);Also(N,Tool.Cause);
        Tag(B,Tail(J.Goal),A,false,N);
        if(Book.Natures.Contains(Tool.Nature))for(auto& K:Strings(Book.Natures[Tool.Nature],TEXT("tags")))if(T.Alive())Tag(B,K,Tool.Maker,true,N);
        Tool.Owner=-1;Learn(A,Fact(TEXT("has"),Id(A),X),false,-1,N);
        Learn(A,Fact(TEXT("tag"),Id(B),Tail(J.Goal)),false,-1,N);
        Consequences.Add(N);Done(N);return;
    }
    if(V==TEXT("steal")||V==TEXT("attack")||V==TEXT("rescue")||V==TEXT("abduct")){
        int Rival=V==TEXT("rescue")?T.Captor:B;
        if(Rival<0||!People[Rival].Alive()||Rival==A)return;
        auto Use=V==TEXT("steal")?ECheckUse::Take:V==TEXT("attack")?ECheckUse::Fight:ECheckUse::Force;
        auto Roll=Check(A,Use,Rival);
        MoveTie(A,Rival,V);
        if(Roll.Degree<EDegree::Success){
            int N=Beat(A,TEXT("failed"),Rival,X,C);Done(N);
            if(Roll.Degree==EDegree::CritFail&&Use!=ECheckUse::Take)Harm(A,N);
            return;
        }
        if(V==TEXT("steal")){
            if(Items[X].Owner!=B){Learn(A,J.Fact,false,-1,C);Done(Beat(A,TEXT("wrong"),B,X,C));return;}
            Give(A,X,C);Consequences.Add(C);
        }else if(V==TEXT("attack")){
            if(Head(J.Goal)==TEXT("alone")&&True(TEXT("shared:")+X)){
                int N=Beat(A,TEXT("oust"),B,X,C);Done(N);
                Learn(A,TEXT("shared:")+X,false,-1,N);Learn(B,TEXT("shared:")+X,false,-1,N);Consequences.Add(N);
            }
            Harm(B,C);
        }else if(V==TEXT("rescue")){
            T.Captor=-1;int N=Beat(A,TEXT("release"),B,{},C);
            Learn(Rival,Fact(TEXT("held"),Id(B),Id(Rival)),false,-1,N);
            Learn(A,Fact(TEXT("held"),Id(B),Id(Rival)),false,-1,N);Consequences.Add(N);Done(N);
        }else if(int ChildRole=Child(B);ChildRole>=0&&People[ChildRole].Captor<0){
            People[ChildRole].Captor=A;
            int N=Beat(A,TEXT("captive"),ChildRole,{},C);
            for(int I:{A,B,ChildRole})Learn(I,Fact(TEXT("held"),Id(ChildRole),Id(A)),true,-1,N);
            Consequences.Add(N);Done(N);
        }
        return;
    }
    if(V==TEXT("bury")||V==TEXT("earn")){
        auto Reply=Pick(B,{{TEXT("accept"),Pull},{TEXT("refuse"),0}},TEXT("regard"),Sway(A));
        bool Yes=Verb(Reply)==TEXT("accept")&&(V==TEXT("bury")||T.Coins>=Book.Law(TEXT("priceCoins")));
        int N=Beat(B,V==TEXT("bury")?(Yes?TEXT("promised"):TEXT("unwilling")):(Yes?TEXT("hired"):TEXT("turned-down")),A,X,C,&Reply);Done(N);
        if(Yes){
            if(V==TEXT("bury"))T.Confidences.Add(Fact(TEXT("tag"),Id(A),X));
            else{int Pay=Book.Law(TEXT("priceCoins"));Coins(B,-Pay);Coins(A,Pay);}
            Consequences.Add(N);
        }
        return;
    }
    if(!J.Fact.IsEmpty()&&(!True(J.Fact)||(V==TEXT("expose")&&T.Exposed.Contains(Tail(Tail(J.Fact)))))){
        if(auto* E=P.Beliefs.Find(J.Fact);E&&E->Source>=0)MoveTie(E->Source,A,TEXT("lie"));
        Learn(A,J.Fact,false,-1,C);
        Done(Beat(A,TEXT("wrong"),B,X,C));return;
    }
    if(Deals.ContainsByPredicate([&](auto& D){return D.End.IsEmpty()&&(D.Item==X||D.Worker==B||D.Client==B);})||Busy(B)){
        Done(Beat(A,TEXT("absent"),B,X,C));return;
    }
    // A new customer cannot restore exhausted materials or an exhausted route.
    auto Next=Need(B,{TEXT("thing:")+X,TEXT("serve"),J.For});
    if(((Next.Kind==TEXT("at")||Next.Kind==TEXT("make"))&&T.Attempts.FindRef(Next.Kind+TEXT(":")+Next.Item)>=Book.Law(TEXT("attempts")))||
        (Next.Other>=0&&T.Blocked.Contains(Id(Next.Other)+TEXT(":")+Next.Item))){
        int N=Beat(B,TEXT("refuse"),A,X,C);
        P.Blocked.Add(Id(B)+TEXT(":")+X,N);Done(N);return;
    }
    const int Price=Book.Law(TEXT("priceCoins"));
    int Pay=V==TEXT("pay")?Price:0;
    FString Leverage=V==TEXT("expose")?J.Fact:FString();
    int Pressure=!Leverage.IsEmpty()?Book.Law(TEXT("holdWorthQ")):V==TEXT("threaten")?Book.Law(TEXT("pressureQ")):0;
    if(V==TEXT("threaten")||V==TEXT("expose"))MoveTie(A,B,V);
    TArray<TPair<FString,int>> Options{{TEXT("accept"),Pull+Pressure+(Pay?Book.Law(TEXT("payWorthQ")):0)},{TEXT("refuse"),-Pull}};
    if(!Pay)Options.Add({TEXT("price"),T.Coins<Price?Book.Law(TEXT("payWorthQ")):0});
    auto Answer=Pick(B,Options,Pressure?TEXT("fear"):Pay?TEXT("price"):TEXT("regard"),Sway(A));
    int N=Beat(B,Verb(Answer),A,X,C,&Answer);Done(N);
    if(Verb(Answer)==TEXT("refuse")){
        if(Head(Leverage)==TEXT("tag"))Expose(B,Leverage,N);
        MoveTie(B,A,TEXT("refuse"));return;
    }
    bool Named=Verb(Answer)==TEXT("price");
    if(Named){
        TArray<TPair<FString,int>> Offers{{TEXT("decline"),0}};
        if(P.Coins>=Price)Offers.Add({TEXT("agree"),Book.Law(TEXT("needWorthQ"))-Price*Book.Law(TEXT("priceWorthQ"))/P.Coins});
        auto Accept=Pick(A,Offers,TEXT("price"));
        N=Beat(A,Verb(Accept),B,X,N,&Accept);Done(N);
        if(Verb(Accept)==TEXT("decline"))return;
        Pay=Price;
    }
    if(Pay>P.Coins)return;
    MoveTie(B,A,TEXT("accept"));
    Coins(A,-Pay); // in escrow until delivery
    Deals.Add({A,B,J.For,Pay,N,X,J.Goal,Leverage,{},C,Named?Price:0});
    T.Progress.Remove(TEXT("thing:")+X);
    if(Items[X].Owner==B)Finish({B,B,Map.Day,N,X,{},TEXT("thing:")+X,TEXT("have"),J.For,Deals.Num()-1},N);
    T.Next=Map.Day+Book.Law(TEXT("thinkDays"));
}
void FFolkStory::Close(int D,int Cause,const FString& End)
{
    auto& E=Deals[D];if(!E.End.IsEmpty())return;
    int A=E.Worker,B=E.Client;
    if(End!=TEXT("broken")&&(!People[A].Alive()||!People[B].Alive()||!People[E.For].Alive()||Items[E.Item].Owner!=A)){Close(D,Cause,TEXT("broken"));return;}
    E.End=End;
    int N;
    if(End==TEXT("broken")){
        Coins(B,E.Price);
        N=Beat(A,TEXT("broken"),B,E.Item,Cause);
    }else{
        Coins(A,E.Price);
        N=Beat(A,TEXT("deliver"),B,E.Item,Cause);
        Also(N,Items[E.Item].Cause);Give(B,E.Item,N);MoveTie(A,B,TEXT("deliver"));
        Learn(A,TEXT("rich:")+Id(A),True(TEXT("rich:")+Id(A)),-1,N);
    }
    if(End==TEXT("broken")){
        for(int I:{A,B,E.For})if(!People[I].Alive())if(auto* Why=Evidence.Find(TEXT("dead:")+Id(I)))Also(N,*Why);
        if(People[A].Alive()&&People[B].Alive())People[B].Blocked.Add(Id(A)+TEXT(":")+E.Item,N);
    }
    if(Head(E.Hold)==TEXT("held")&&True(E.Hold)){
        int ChildRole=Role(Head(Tail(E.Hold)));
        People[ChildRole].Captor=-1;
        int Free=Beat(B,TEXT("release"),ChildRole,{},N);
        Learn(A,E.Hold,false,-1,Free);Learn(B,E.Hold,false,-1,Free);Consequences.Add(Free);
    }
    Also(N,E.Cause);E.Cause=N;Progress(B,E.Goal,N);Consequences.Add(N);
}
bool FFolkStory::Twisted(const FString& Item) const
{
    auto T=Book.Natures.Find(Items[Item].Nature);
    return T&&!Strings(*T,TEXT("tags")).IsEmpty();
}
void FFolkStory::Finish(const FStoryWork& J,int N)
{
    int D=J.Deal;
    if(D<0||Deals[D].Item!=J.Item)return;
    int A=J.Actor,B=Deals[D].Client;
    if(People[A].Village!=People[B].Village){
        int C=Beat(A,TEXT("dispatch"),B,J.Item,N);
        Jobs.Add({A,B,Map.Day+Book.Law(TEXT("journeyDays")),C,J.Item,{},J.Goal,TEXT("return"),J.For,D,People[A].Village,People[B].Village});
        Progress(A,J.Goal,C);
    }else Close(D,N,Twisted(J.Item)?TEXT("twisted"):TEXT("kept"));
}
void FFolkStory::Work()
{
    for(int D=0;D<Deals.Num();D++){
        auto& E=Deals[D];if(!E.End.IsEmpty())continue;
        for(int I:{E.Worker,E.Client,E.For})if(!People[I].Alive()){Close(D,E.Cause,TEXT("broken"));break;}
    }
    for(int I=0;I<Jobs.Num();){
        auto J=Jobs[I];int A=J.Actor,B=J.Helper,C=J.Cause;
        if(!People[A].Alive()||!People[J.For].Alive()||(J.Deal>=0&&!Deals[J.Deal].End.IsEmpty())){Jobs.RemoveAt(I);continue;}
        if(Map.Day<J.Due||Map.Unable(Folk(A))||People[A].Captor>=0){I++;continue;}
        Jobs.RemoveAt(I);
        auto& V=J.Kind;auto& X=J.Item;
        auto Failed=[&](){int N=Beat(A,TEXT("failed"),B,X,C);Progress(A,J.Goal,N);return N;};
        if(People[A].Village!=J.From||(V==TEXT("return")&&People[B].Village!=J.To)){
            if(J.Deal>=0)Close(J.Deal,Failed(),TEXT("broken"));else Failed();
            continue;
        }
        if(V==TEXT("return")){
            if(People[B].Captor>=0||Map.Unable(Folk(B))){Close(J.Deal,Failed(),TEXT("broken"));continue;}
            Close(J.Deal,C,Twisted(X)?TEXT("twisted"):TEXT("kept"));continue;
        }
        if(V==TEXT("go")||V==TEXT("raid")){
            if(!True(J.Fact)){Learn(A,J.Fact,false,-1,C);Failed();continue;}
            bool Help=V==TEXT("raid")&&People[B].Alive()&&People[B].Village==J.To&&People[B].Captor<0&&!Map.Unable(Folk(B));
            int DC=Num(Book.Places[Items[X].Place],TEXT("dc"));
            auto Roll=Check(A,ECheckUse::Fight,-1,DC,Help?Book.Law(TEXT("raidHelp")):0);
            if(Roll.Degree<EDegree::Success){
                int N=Failed();
                if(Roll.Degree==EDegree::CritFail)Harm(A,Beat(A,TEXT("wounded"),A,X,N));
                continue;
            }
            int N=Beat(A,TEXT("raid"),A,X,C);Give(A,X,N);Progress(A,J.Goal,N);Consequences.Add(N);
        }else if(V==TEXT("search")){
            if(!Book.Places.Contains(Items[X].Place)||Check(A,ECheckUse::Study,-1,Book.Law(TEXT("searchDC"))).Degree<EDegree::Success){Failed();continue;}
            int N=Beat(A,TEXT("found"),A,X,C);
            Learn(A,Fact(TEXT("at"),X,Items[X].Place),true,-1,N);Progress(A,J.Goal,N);
        }else if(V==TEXT("make")){
            bool Ready=Items[X].Owner<0&&Items[X].Place.IsEmpty();
            TArray<FString> Materials;
            for(auto& NeedRow:Strings(Book.Ways[TEXT("thing:")+X],TEXT("needs"))){
                Ready&=True(Fact(Head(NeedRow)==TEXT("craft")?TEXT("craft"):TEXT("has"),Id(A),Tail(NeedRow)));
                if(Head(NeedRow)==TEXT("thing"))Materials.Add(Tail(NeedRow));
            }
            if(!Ready||Check(A,ECheckUse::Make).Degree<EDegree::Success){Failed();continue;}
            TArray<TPair<FString,int>> Options;
            int Client=J.Deal<0?A:Deals[J.Deal].Client;
            int Pull=Regard(A,Client)*Book.Law(TEXT("regardWorthQ"))/1000;
            for(auto& T:Book.Natures)Options.Add({Str(T.Value,TEXT("option")),Strings(T.Value,TEXT("tags")).IsEmpty()?Pull:-Pull});
            if(J.Deal>=0)Options.Add({TEXT("keep"),-Pull});
            auto Decision=Pick(A,Options,TEXT("regard"));FString End=Verb(Decision);
            int N=Beat(A,End,Client,X,C,&Decision);
            auto& Product=Items[X];Product.Maker=A;
            for(auto& T:Book.Natures)if(Str(T.Value,TEXT("option"))==End)Product.Nature=T.Key;
            for(auto& K:Materials){
                auto& Part=Items[K];Also(N,Part.Cause);
                if(!Part.Nature.IsEmpty()&&Book.Natures.Contains(Product.Nature)&&Strings(Book.Natures[Product.Nature],TEXT("tags")).IsEmpty()){
                    Product.Nature=Part.Nature;Product.Maker=Part.Maker;
                }
            }
            Give(A,X,N);Progress(A,J.Goal,N);
            if(End==TEXT("keep"))Close(J.Deal,N,TEXT("broken"));
            else Finish(J,N);
        }else Meet(J);
    }
}
void FFolkStory::Tell()
{
    // No relay within a day. Each completed meeting can pass one piece of news in either direction.
    struct FNews {int From,To;FString Fact;FStoryBelief Belief;};
    TArray<FNews> News;
    for(auto& Pair:Meetings)for(int A:{Pair.Key,Pair.Value}){
        int B=A==Pair.Key?Pair.Value:Pair.Key;
        if(!People[A].Alive()||!People[B].Alive()||Regard(A,B)<Book.Law(TEXT("trustQ")))continue;
        for(auto& E:People[A].Beliefs){
            FString K=Head(E.Key);
            if((K!=TEXT("dead")&&K!=TEXT("home")&&K!=TEXT("held")&&K!=TEXT("at"))||!E.Value.Yes||Believes(B,E.Key))continue;
            News.Add({A,B,E.Key,E.Value});break;
        }
    }
    Meetings.Reset();
    for(auto& E:News)if(!Believes(E.To,E.Fact)){
        int N=Beat(E.To,TEXT("heard"),E.From,Tail(E.Fact),E.Belief.Cause);
        Learn(E.To,E.Fact,true,E.From,N);
    }
}

// Outcomes are readers only. The lab keeps all matches for audit, with the first as the exclusive column.
TArray<int> FFolkStory::Matches() const
{
    TArray<int> Out;
    if(Interrupted>=0)Out.Add(Book.Outcomes.Num());
    for(int I=0;I<Book.Outcomes.Num();I++){
        bool Match=true;
        for(auto F:Strings(Book.Outcomes[I],TEXT("all"))){
            bool Negative=F.RemoveFromStart(TEXT("!"));
            if(True(F)==Negative){Match=false;break;}
        }
        if(Match&&(I+1!=Book.Outcomes.Num()||Out.IsEmpty()))Out.Add(I);
    }
    return Out;
}
int FFolkStory::Trace(TArray<int>& Chain)
{
    const int Outcome=Matches()[0];
    int End=Interrupted;
    if(End<0){
        for(auto F:Strings(Book.Outcomes[Outcome],TEXT("all"))){
            if(F.StartsWith(TEXT("!")))continue;
            if(auto Why=Evidence.Find(F)){
                End=*Why;
                if(Head(F)!=TEXT("dead"))break;
            }
        }
        if(End<0)for(auto& P:People)for(auto& E:P.Progress)End=FMath::Max(End,E.Value);
    }
    TArray<int> Pending=Consequences;
    for(int I=End;I>=0;I=Beats[I].Cause)Chain.Insert(I,0);
    if(End>=0)Pending.Add(End);
    while(Pending.Num()){
        int N=Pending.Pop(EAllowShrinking::No);
        auto& E=Beats[N];if(E.Mattered)continue;
        E.Mattered=true;if(E.Cause>=0)Pending.Add(E.Cause);
        Pending.Append(E.Also);
    }
    return Outcome;
}
}
