#include "FolkNames.h"
#include "Folk.h"
#include "Algo/StableSort.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

FString FolkPoleWord(int Axis,bool Positive); // FolkView.cpp: axes.json pole words
namespace Biosphere
{
namespace
{
FString Pick(const FFolkNamePart& P,uint32 Key)
{
    if(P.Head.IsEmpty()||P.Tail.IsEmpty())return FString();
    uint32 H=FolkMix(Key);
    FString S=P.Head[H%uint32(P.Head.Num())];
    H=FolkMix(H^0x6d696464u);
    if(!P.Middle.IsEmpty()&&int(H%1000u)<P.MiddleQ)S+=P.Middle[(H>>10)%uint32(P.Middle.Num())];
    H=FolkMix(H^0x7461696cu);
    S+=P.Tail[H%uint32(P.Tail.Num())];
    // Where syllables meet, a letter tripled or three vowels in a row are not sayable: drop the extra letter.
    auto Vowel=[](TCHAR C){C=FChar::ToLower(C);return C=='a'||C=='e'||C=='i'||C=='o'||C=='u'||C=='y';};
    FString Out;
    for(const TCHAR C:S){
        const int N=Out.Len();
        if(N>=2&&((FChar::ToLower(C)==FChar::ToLower(Out[N-1])&&FChar::ToLower(C)==FChar::ToLower(Out[N-2]))||(Vowel(C)&&Vowel(Out[N-1])&&Vowel(Out[N-2]))))continue;
        Out.AppendChar(C);
    }
    S=MoveTemp(Out);
    if(!S.IsEmpty())S[0]=FChar::ToUpper(S[0]);
    return S;
}
uint32 Salt(const FFolkNameTable& T){return FCrc::StrCrc32(*T.Id);}
}
FString FolkGivenName(const FFolkNameTable& T,int32 Id,uint8 Sex)
{
    return Pick(T.Given[Sex?1:0],uint32(Id)*0x9e3779b9u^Salt(T)^0x4e414d45u);
}
FString FolkHouseName(const FFolkNameTable& T,int32 Founder)
{
    return Pick(T.House,uint32(Founder)*0x85ebca6bu^Salt(T)^0x484f5553u);
}
int FFolkNames::Table(const FString& Id) const{return Tables.IndexOfByPredicate([&](const FFolkNameTable& T){return T.Id==Id;});}
bool FFolkNames::Parse(const FString& Text,FString& Error,const TCHAR* File)
{
    auto Fail=[&](const FString& Row,const FString& Field,const FString& Problem){Error=FString::Printf(TEXT("%s: %s: %s: %s"),File,*Row,*Field,*Problem);return false;};
    Tables.Reset();Ids.Reset();
    TSharedPtr<FJsonObject> Root;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root)return Fail(TEXT("file"),TEXT("file"),TEXT("not JSON"));
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    if(!Root->TryGetArrayField(TEXT("tables"),List)||List->IsEmpty())return Fail(TEXT("file"),TEXT("tables"),TEXT("needs at least one table"));
    auto Part=[&](const FJsonObject& O,const FString& Row,const FString& Field,FFolkNamePart& Out){
        for(const auto& Pair:O.Values){
            const FString Key(Pair.Key);
            if(Key!=TEXT("head")&&Key!=TEXT("middle")&&Key!=TEXT("tail")&&Key!=TEXT("middleChance"))return Fail(Row,Field+TEXT(".")+Key,TEXT("unknown field"));
        }
        auto Syllables=[&](const TCHAR* Name,TArray<FString>& To,bool Need,bool Empty){
            const TArray<TSharedPtr<FJsonValue>>* L=nullptr;
            if(!O.TryGetArrayField(Name,L)){if(Need)return Fail(Row,Field+TEXT(".")+Name,TEXT("missing"));return true;}
            if(Need&&L->IsEmpty())return Fail(Row,Field+TEXT(".")+Name,TEXT("needs at least one syllable"));
            for(const auto& V:*L){
                FString S;
                if(!V->TryGetString(S)||(S.IsEmpty()&&!Empty))return Fail(Row,Field+TEXT(".")+Name,TEXT("needs syllables as text"));
                To.Add(S);Ids+=S+TEXT(",");
            }
            return true;
        };
        if(!Syllables(TEXT("head"),Out.Head,true,false)||!Syllables(TEXT("middle"),Out.Middle,false,false)||!Syllables(TEXT("tail"),Out.Tail,true,true))return false;
        double Q=0;
        if(O.HasField(TEXT("middleChance"))&&(!O.TryGetNumberField(TEXT("middleChance"),Q)||Q<0||Q>1))return Fail(Row,Field+TEXT(".middleChance"),TEXT("needs a number 0..1"));
        Out.MiddleQ=FMath::RoundToInt(Q*1000);
        Ids+=FString::Printf(TEXT("%d|"),Out.MiddleQ);
        return true;
    };
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FFolkNameTable T;
        if(!Row||!Row->TryGetStringField(TEXT("id"),T.Id)||T.Id.IsEmpty())return Fail(FString::Printf(TEXT("table %d"),I),TEXT("id"),TEXT("missing"));
        if(Table(T.Id)>=0)return Fail(T.Id,TEXT("id"),TEXT("duplicate"));
        for(const auto& Pair:Row->Values){
            const FString Key(Pair.Key);
            if(Key!=TEXT("id")&&Key!=TEXT("given")&&Key!=TEXT("house")&&!Key.StartsWith(TEXT("$")))return Fail(T.Id,Key,TEXT("unknown field"));
        }
        const TSharedPtr<FJsonObject>* Given=nullptr;
        if(!Row->TryGetObjectField(TEXT("given"),Given))return Fail(T.Id,TEXT("given"),TEXT("missing"));
        const TSharedPtr<FJsonObject>* Sexed=nullptr;
        if(!(*Given)->TryGetObjectField(TEXT("male"),Sexed))return Fail(T.Id,TEXT("given.male"),TEXT("missing"));
        if(!Part(**Sexed,T.Id,TEXT("given.male"),T.Given[0]))return false;
        if(!(*Given)->TryGetObjectField(TEXT("female"),Sexed))return Fail(T.Id,TEXT("given.female"),TEXT("missing"));
        if(!Part(**Sexed,T.Id,TEXT("given.female"),T.Given[1]))return false;
        const TSharedPtr<FJsonObject>* House=nullptr;
        if(!Row->TryGetObjectField(TEXT("house"),House))return Fail(T.Id,TEXT("house"),TEXT("missing"));
        if(!Part(**House,T.Id,TEXT("house"),T.House))return false;
        Ids+=T.Id+TEXT("|");
        Tables.Add(MoveTemp(T));
    }
    return true;
}
namespace
{
// A person of the village by id: kind, sex and house from the living, else the ledger.
bool Lookup(const FSettlement& V,int32 Id,uint8& Kind,uint8& Sex,int32& House)
{
    for(const auto& F:V.Folk)if(F.Alive()&&F.Life.Id==Id){Kind=F.Kind;Sex=F.Sex;House=F.House;return true;}
    if(const auto* D=V.Known(Id)){Kind=D->Kind;Sex=D->Sex;House=D->House;return true;}
    return false;
}
const FFolkNameTable* TableOf(const FFolkRules& R,int Kind)
{
    if(R.Names.Tables.IsEmpty())return nullptr;
    const int T=Kind>=0&&Kind<FFolkCaps::Kinds?R.NameTable[Kind]:0;
    return &R.Names.Tables[R.Names.Tables.IsValidIndex(T)?T:0];
}
}
FString FolkHouse(const FFolkRules& R,const FSettlement& V,int32 Founder)
{
    uint8 Kind=0,Sex=0;int32 House=0;
    Lookup(V,Founder,Kind,Sex,House);
    const auto* T=TableOf(R,Kind);
    return T?FolkHouseName(*T,Founder):FString::Printf(TEXT("#%d"),Founder);
}
const TCHAR* FolkDoing(int Act)
{
    static const TCHAR* Words[]={TEXT("idling"),TEXT("foraging"),TEXT("gathering"),TEXT("studying"),TEXT("making things"),TEXT("building"),
        TEXT("teaching"),TEXT("learning"),TEXT("resting"),TEXT("courting"),TEXT("tending a child"),TEXT("exploring"),TEXT("sharing food"),
        TEXT("keeping food"),TEXT("asking for food"),TEXT("giving food"),TEXT("refusing"),TEXT("taking in a child"),TEXT("leaving a child"),
        TEXT("taking food"),TEXT("visiting"),TEXT("declining a suitor")};
    static_assert(UE_ARRAY_COUNT(Words)==int(EFolkAct::Decline)+1);
    return Act>=0&&Act<int(UE_ARRAY_COUNT(Words))?Words[Act]:TEXT("working");
}
FString FolkGod(const FFolkRules& R,int32 God)
{
    const auto* G=R.Gods.Find(God);
    return G?G->Label:FString::Printf(TEXT("god %d"),God);
}
FString FolkRemembers(const FFolkRules& R,const FSettlement& V,const FFolkMemory& M,const TCHAR* Who)
{
    if(!R.Mind.Memories.IsValidIndex(M.Row))return TEXT("?");
    const auto& Row=R.Mind.Memories[M.Row];
    FString Text=Row.Text;
    if(Text.Contains(TEXT("{who}")))Text=Text.Replace(TEXT("{who}"),Row.About==EMemoryAbout::God?*FolkGod(R,M.About):Who?Who:*FolkName(R,V,M.About));
    if(Text.Contains(TEXT("{what}"))){
        FString What=TEXT("?");
        switch(Row.On){
        case ETieEvent::Injured:{
            // The task is named only when its own injury row could have hurt them; otherwise it was the child or any row:
            // a mishap of the day (folk-bodies.json injuries), whatever they were doing.
            const int Act=R.Act.IsValidIndex(M.About)?int(R.Act[M.About]):-1;
            What=Act>=0&&R.Body.InjuryOfAct[Act]>=0?FString(FolkDoing(Act)):FString(TEXT("going about the day"));
            break;
        }
        case ETieEvent::FellIll: case ETieEvent::Recovered: if(R.Body.Illnesses.IsValidIndex(M.About))What=R.Body.Illnesses[M.About].Label.ToLower();break;
        case ETieEvent::Discovered: if(M.About>=0&&M.About<Matter::StudyCount)What=FString(Matter::Studies[M.About]->Property).ToLower();break;
        default: break;
        }
        Text=Text.Replace(TEXT("{what}"),*What);
    }
    if(M.Count)Text+=M.Count>=FFolkMemory::MaxCount?FString::Printf(TEXT(", %d times or more"),M.Count+1):FString::Printf(TEXT(", %d times"),M.Count+1);
    return Text;
}
FString FolkName(const FFolkRules& R,const FSettlement& V,int32 Id,bool WithId)
{
    uint8 Kind=0,Sex=0;int32 House=0;
    if(Id<=0||!Lookup(V,Id,Kind,Sex,House))return FString::Printf(TEXT("#%d"),Id);
    const auto* T=TableOf(R,Kind);
    if(!T)return FString::Printf(TEXT("#%d"),Id);
    const FString Name=FolkGivenName(*T,Id,Sex)+TEXT(" ")+FolkHouse(R,V,House);
    return WithId?FString::Printf(TEXT("%s #%d"),*Name,Id):Name;
}
FString FolkRememberedBy(const FFolkRules& R,const FSettlement& V,const FFolkMemory& M,const TCHAR* Holder)
{
    if(!R.Mind.Memories.IsValidIndex(M.Row)||R.Mind.Memories[M.Row].Other.IsEmpty())return FString();
    FString Text=R.Mind.Memories[M.Row].Other.Replace(TEXT("{holder}"),Holder?Holder:*FolkName(R,V,M.Who));
    if(M.Count)Text+=M.Count>=FFolkMemory::MaxCount?FString::Printf(TEXT(", %d times or more"),M.Count+1):FString::Printf(TEXT(", %d times"),M.Count+1);
    return Text;
}
const FString& FolkMoodWord(const FFolkRules& R,int Mood)
{
    static const FString None(TEXT("?"));
    const auto& W=R.Mind.MoodWords;
    if(W.IsEmpty())return None;
    int K=0;
    while(K+1<W.Num()&&Mood>=W[K+1].Key)++K;
    return W[K].Value;
}
// ---- The stat sheet. ----
bool FFolkSheet::Parse(const FString& Text,TFunctionRef<int(const FString&)> TraitOf,TFunctionRef<int(const FString&)> CapacityOf,FString& Error,const TCHAR* File)
{
    Stats.Reset();Ranks.Reset();
    auto Fail=[&](const FString& Row,const FString& Field,const FString& Problem){Error=FString::Printf(TEXT("%s: %s: %s: %s"),File,*Row,*Field,*Problem);return false;};
    TSharedPtr<FJsonObject> Root;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root)return Fail(TEXT("file"),TEXT("file"),TEXT("not JSON"));
    auto Known=[&](const FJsonObject& O,std::initializer_list<const TCHAR*> Fields,const FString& Row){
        for(const auto& Pair:O.Values){
            const FString Key(Pair.Key);
            if(Key.StartsWith(TEXT("$")))continue;
            bool Ok=false;
            for(const TCHAR* F:Fields)Ok|=Key==F;
            if(!Ok)return Fail(Row,Key,TEXT("unknown field"));
        }
        return true;
    };
    auto Num=[&](const FJsonObject& O,const FString& Row,const TCHAR* Field,double Lo,double Hi,double& Out){
        if(!O.TryGetNumberField(Field,Out)||!FMath::IsFinite(Out)||Out<Lo||Out>Hi)return Fail(Row,Field,FString::Printf(TEXT("needs a number %g..%g"),Lo,Hi));
        return true;
    };
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    if(!Root->TryGetArrayField(TEXT("stats"),List)||List->IsEmpty()||List->Num()>16)return Fail(TEXT("file"),TEXT("stats"),TEXT("needs 1 to 16 rows"));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FStatRow S;
        if(!Row||!Row->TryGetStringField(TEXT("id"),S.Id)||S.Id.IsEmpty())return Fail(FString::Printf(TEXT("stat %d"),I),TEXT("id"),TEXT("missing"));
        if(Stats.ContainsByPredicate([&](const FStatRow& X){return X.Id==S.Id;}))return Fail(S.Id,TEXT("id"),TEXT("duplicate"));
        if(!Known(*Row,{TEXT("id"),TEXT("label"),TEXT("traits"),TEXT("capacities"),TEXT("points"),TEXT("perUnit"),TEXT("range")},S.Id))return false;
        if(!Row->TryGetStringField(TEXT("label"),S.Label)||S.Label.IsEmpty())return Fail(S.Id,TEXT("label"),TEXT("missing"));
        for(const bool Traits:{true,false}){
            const TCHAR* Field=Traits?TEXT("traits"):TEXT("capacities");
            const TSharedPtr<FJsonObject>* Weights=nullptr;
            if(!Row->TryGetObjectField(Field,Weights)||(Traits&&(*Weights)->Values.IsEmpty()))return Fail(S.Id,Field,Traits?TEXT("missing: a stat reads at least one trait"):TEXT("missing (may be empty)"));
            for(const auto& Pair:(*Weights)->Values){
                const FString Key(Pair.Key);
                const int K=Traits?TraitOf(Key):CapacityOf(Key);
                if(K<0)return Fail(S.Id,FString(Field)+TEXT(".")+Key,Traits?TEXT("unknown trait (folk-genes.json)"):TEXT("unknown capacity (folk-bodies.json)"));
                double W=0;
                if(!Pair.Value->TryGetNumber(W)||!FMath::IsFinite(W)||W<=0||W>10)return Fail(S.Id,FString(Field)+TEXT(".")+Key,TEXT("needs a weight above 0, at most 10"));
                (Traits?S.Traits:S.Capacities).Add({K,W});
            }
        }
        if(!Num(*Row,S.Id,TEXT("points"),0,100,S.Points)||!Num(*Row,S.Id,TEXT("perUnit"),0.1,1000,S.PerUnit))return false;
        const TArray<TSharedPtr<FJsonValue>>* Range=nullptr;
        double Lo=0,Hi=0;
        if(!Row->TryGetArrayField(TEXT("range"),Range)||Range->Num()!=2||!(*Range)[0]->TryGetNumber(Lo)||!(*Range)[1]->TryGetNumber(Hi)||
           Lo!=FMath::FloorToDouble(Lo)||Hi!=FMath::FloorToDouble(Hi)||Lo<0||Hi>100||Lo>=Hi||S.Points<Lo||S.Points>Hi)
            return Fail(S.Id,TEXT("range"),TEXT("needs [low, high], whole points 0..100, low < high, holding points"));
        S.Low=int(Lo);S.High=int(Hi);
        Stats.Add(MoveTemp(S));
    }
    const TSharedPtr<FJsonObject>* Calling=nullptr;
    if(!Root->TryGetObjectField(TEXT("calling"),Calling))return Fail(TEXT("calling"),TEXT("calling"),TEXT("missing"));
    if(!Known(**Calling,{TEXT("ranks")},TEXT("calling"))||!(*Calling)->TryGetArrayField(TEXT("ranks"),List)||List->IsEmpty()||List->Num()>8)
        return Fail(TEXT("calling"),TEXT("ranks"),TEXT("needs 1 to 8 rows { from, word }"));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        const FString Id=FString::Printf(TEXT("calling rank %d"),I);
        FCallingRank K;
        double From=0;
        if(!Row||!Row->TryGetStringField(TEXT("word"),K.Word)||K.Word.IsEmpty())return Fail(Id,TEXT("word"),TEXT("missing"));
        if(!Known(*Row,{TEXT("from"),TEXT("word")},Id)||!Num(*Row,Id,TEXT("from"),1,255,From))return false;
        if(From!=FMath::FloorToDouble(From))return Fail(Id,TEXT("from"),TEXT("needs a whole skill 1..255"));
        K.From=int(From);
        if(I&&K.From<=Ranks.Last().From)return Fail(Id,TEXT("from"),TEXT("ranks must start in rising order"));
        Ranks.Add(MoveTemp(K));
    }
    return true;
}
namespace
{
// The weighted mean of a stat's traits (inborn) and of its capacities today (0..1; 1 for a body with no marks).
double Inborn(const FFolkMap& M,const FStatRow& S,const FFolk& F)
{
    double Sum=0,W=0;
    for(const auto& T:S.Traits){Sum+=T.Value*M.Trait(F,T.Key);W+=T.Value;}
    return W>0?Sum/W:1.;
}
double Body(const FStatRow& S,const FFolkBody* B)
{
    if(S.Capacities.IsEmpty()||!B)return 1.;
    double Sum=0,W=0;
    for(const auto& C:S.Capacities){Sum+=C.Value*B->Cap[C.Key]/255.;W+=C.Value;}
    return W>0?Sum/W:1.;
}
}
double FolkStatValue(const FFolkMap& M,const FFolk& F,int Row)
{
    const auto& S=M.Catalogue().Sheet.Stats[Row];
    return Inborn(M,S,F)*Body(S,M.BodyOf(F));
}
int FolkStatPoints(const FFolkMap& M,const FFolk& F,int Row)
{
    const auto& Sheet=M.Catalogue().Sheet;
    const auto& S=Sheet.Stats[Row];
    return Sheet.Points(S,Inborn(M,S,F)*Body(S,M.BodyOf(F)));
}
void FolkSheet(const FFolkMap& M,const FSettlement& V,const FFolk& F,TArray<FFolkStat>& Out)
{
    Out.Reset();
    const auto& R=M.Catalogue();
    const auto& Sheet=R.Sheet;
    const FFolkBody* B=M.BodyOf(F);
    const auto Marks=V.MarksOf(F.Life.Id);
    // What each mark costs: the body evaluated without it, once per mark.
    TArray<FFolkBody,TInlineAllocator<8>> Without;
    if(B&&!Marks.IsEmpty()){
        TArray<FFolkMark,TInlineAllocator<16>> Rest;
        Without.SetNum(Marks.Num());
        for(int K=0;K<Marks.Num();K++){
            Rest.Reset();
            for(int J=0;J<Marks.Num();J++)if(J!=K)Rest.Add(Marks[J]);
            FolkEvaluate(R.Body,R.Plan[F.Kind],F.Sex,Rest.GetData(),Rest.Num(),Without[K]);
        }
    }
    for(int I=0;I<Sheet.Stats.Num();I++){
        const auto& S=Sheet.Stats[I];
        FFolkStat X;X.Row=I;
        X.Inborn=Inborn(M,S,F);
        X.Now=X.Inborn*Body(S,B);
        X.InbornPoints=Sheet.Points(S,X.Inborn);X.NowPoints=Sheet.Points(S,X.Now);
        double Best=0;
        for(int K=0;K<Without.Num();K++){
            const double Gain=X.Inborn*Body(S,&Without[K])-X.Now;
            if(Gain>Best+1e-12){Best=Gain;X.Mark=K;}
        }
        // Marks that only cost together (a capacity held up by either of two parts): no single one restores the stat, so the
        // reason is the mark that alone would cost the most, and the cost what all of them cost together.
        if(X.Mark<0&&X.NowPoints<X.InbornPoints&&Marks.Num()>1){
            FFolkBody Alone,None;
            FolkEvaluate(R.Body,R.Plan[F.Kind],F.Sex,nullptr,0,None);
            double Worst=0;
            for(int K=0;K<Marks.Num();K++){
                FolkEvaluate(R.Body,R.Plan[F.Kind],F.Sex,&Marks[K],1,Alone);
                const double Loss=X.Inborn*(Body(S,&None)-Body(S,&Alone));
                if(Loss>Worst+1e-12){Worst=Loss;X.Mark=K;}
            }
            if(X.Mark>=0)Best=FMath::Max(0.,X.Inborn*Body(S,&None)-X.Now);
        }
        if(X.Mark>=0)X.Costs=Sheet.Points(S,X.Now+Best)-X.NowPoints;
        Out.Add(X);
    }
}
FString FolkMarkWords(const FFolkRules& R,int Plan,const FFolkMark& K)
{
    const FString Part=R.Body.Plans.IsValidIndex(Plan)&&R.Body.Plans[Plan].Parts.IsValidIndex(K.Part)?R.Body.Plans[Plan].Parts[K.Part].Label.ToLower():FString(TEXT("body"));
    switch(K.Kind){
    case EMark::Wound: return FString::Printf(TEXT("a wound to the %s"),*Part);
    case EMark::Scar: return FString::Printf(TEXT("a scar on the %s"),*Part);
    case EMark::Loss: return FString::Printf(TEXT("the loss of the %s"),*Part);
    case EMark::Bleed: return TEXT("blood lost");
    case EMark::Wear: return FString::Printf(TEXT("wear of age in the %s"),*Part);
    case EMark::Sick: return R.Body.Illnesses.IsValidIndex(K.Row)?R.Body.Illnesses[K.Row].Label.ToLower():FString(TEXT("a sickness"));
    default: return FString();
    }
}
FString FolkStatWhy(const FFolkMap& M,const FSettlement& V,const FFolk& F,const FFolkStat& S)
{
    const auto Marks=V.MarksOf(F.Life.Id);
    return Marks.IsValidIndex(S.Mark)?FolkMarkWords(M.Catalogue(),M.Plan(F),Marks[S.Mark]):FString();
}
int FolkCallingTrade(const FFolk& F)
{
    int Best=-1,Most=0;
    for(int T=0;T<Matter::TradeCount;T++)if(F.Skill[T]>Most){Most=F.Skill[T];Best=T;}
    return Best;
}
FString FolkCalling(const FFolkRules& R,const FFolk& F)
{
    const int T=FolkCallingTrade(F);
    if(T<0||R.Sheet.Ranks.IsEmpty()||F.Skill[T]<R.Sheet.Ranks[0].From)return FString();
    int K=0;
    while(K+1<R.Sheet.Ranks.Num()&&F.Skill[T]>=R.Sheet.Ranks[K+1].From)++K;
    const TCHAR* Trade=TEXT("worker");
    for(int S=0;S<Matter::StudyCount;S++)if(Matter::StudyTable.Trade[S]==T){Trade=Matter::Studies[S]->Trade;break;}
    return R.Sheet.Ranks[K].Word+TEXT(" ")+FString(Trade).ToLower();
}FString FolkDegreeWords(EDegree D)
{
    switch(D){
    case EDegree::CritFail: return TEXT("a critical failure");
    case EDegree::Fail: return TEXT("a failure");
    case EDegree::Success: return TEXT("a success");
    default: return TEXT("a critical success");
    }
}
FString FolkAttemptWords(ECheckUse U,EDegree D)
{
    // Rows: one line per use, the four degrees worst first.
    static const TCHAR* Words[][4]={
        {TEXT("came home hurt and empty-handed"),TEXT("found little to eat"),TEXT("foraged well"),TEXT("found a rich patch")},
        {TEXT("was hurt gathering"),TEXT("gathered little"),TEXT("gathered well"),TEXT("gathered a great load")},
        {TEXT("learned nothing from the work"),TEXT("made slow headway"),TEXT("made good headway"),TEXT("saw something new")},
        {TEXT("spoiled the work and was hurt"),TEXT("made poor work"),TEXT("made good work"),TEXT("made fine work")},
        {TEXT("botched the building and was hurt"),TEXT("built slowly"),TEXT("built well"),TEXT("built fast and true")},
        {TEXT("worsened under the wound"),TEXT("healed slowly"),TEXT("healed well"),TEXT("healed fast")},
        {TEXT("understood nothing"),TEXT("did not take it in"),TEXT("took the lesson in"),TEXT("took the lesson to heart")},
    };
    const int Row=int(U)<=int(ECheckUse::Learn)?int(U):-1;
    if(Row<0||Row>=int(UE_ARRAY_COUNT(Words)))return FolkDegreeWords(D);
    return Words[Row][int(D)];
}
FString FolkTroubleWords(ETieEvent E,const FString& Other)
{
    switch(E){
    case ETieEvent::Foiled: return FString::Printf(TEXT("was caught trying to take food from %s"),*Other);
    case ETieEvent::MadeGood: return FString::Printf(TEXT("made good a wrong to %s"),*Other);
    case ETieEvent::PaidBack: return FString::Printf(TEXT("faced %s over a wrong and won"),*Other);
    case ETieEvent::Rebuffed: return FString::Printf(TEXT("faced %s over a wrong and was beaten off"),*Other);
    case ETieEvent::Forgave: return FString::Printf(TEXT("let go of a wrong %s had done"),*Other);
    case ETieEvent::DrivenOff: return FString::Printf(TEXT("drove %s off"),*Other);
    case ETieEvent::Forced: return FString::Printf(TEXT("took food from %s by force"),*Other);
    case ETieEvent::KinWronged: return FString::Printf(TEXT("was wronged through their kin by %s"),*Other);
    case ETieEvent::Watched: return FString::Printf(TEXT("watched %s at work and picked up the craft"),*Other);
    default: return FString();
    }
}
FString FolkTimes(int N)
{
    return N==1?FString(TEXT("once")):N==2?FString(TEXT("twice")):FString::Printf(TEXT("%d times"),N);
}
FString FolkSoulWords(const FSoul& S,int Most,int Least)
{
    int Order[SoulAxes];
    for(int A=0;A<SoulAxes;A++)Order[A]=A;
    Algo::StableSort(Order,[&](int X,int Y){return FMath::Abs(int(S.Q[X]))>FMath::Abs(int(S.Q[Y]));});
    FString Out;
    for(int I=0;I<FMath::Min(Most,SoulAxes);I++){
        const int A=Order[I],Q=S.Q[A];
        if(FMath::Abs(Q)<Least)break;
        if(!Out.IsEmpty())Out+=TEXT(", ");
        Out+=(FMath::Abs(Q)>600?TEXT("very "):TEXT(""))+::FolkPoleWord(A,Q>0);
    }
    return Out;
}
void FolkDriftWords(const FFolkRules& R,const FSettlement& V,const FFolk& F,TArray<FString>& Out,int Least)
{
    int Order[SoulAxes];
    for(int A=0;A<SoulAxes;A++)Order[A]=A;
    auto Moved=[&](int A){return int(F.Soul.Q[A])-int(F.Born.Q[A]);};
    Algo::StableSort(Order,[&](int X,int Y){return FMath::Abs(Moved(X))>FMath::Abs(Moved(Y));});
    const auto Mine=V.MemoriesOf(F.Life.Id);
    for(const int A:Order){
        const int D=Moved(A);
        if(FMath::Abs(D)<Least)break;
        // Causes still remembered: rows that drift this axis the same way, counted over the memories that hold them.
        TArray<int> Rows;TArray<int> Times;
        for(const auto& Mem:Mine){
            const auto& Row=R.Mind.Memories[Mem.Row];
            for(const auto& X:Row.Drift)if(X.Axis==A&&(X.Amount>0)==(D>0)){
                const int I=Rows.Find(Mem.Row);
                if(I==INDEX_NONE){Rows.Add(Mem.Row);Times.Add(Mem.Count+1);}else Times[I]+=Mem.Count+1;
            }
        }
        // Upbringing is known per axis (F.Raised, a bit per axis a raiser moved); the rest is what memory still holds.
        FString Why=F.Raised&(1<<A)?TEXT("upbringing"):TEXT("");
        for(int I=0;I<Rows.Num();I++)Why+=(Why.IsEmpty()?TEXT(""):TEXT(", "))+R.Mind.Memories[Rows[I]].Cause+TEXT(" ")+FolkTimes(Times[I]);
        if(Why.IsEmpty())Why=TEXT("things now forgotten");
        Out.Add(FString::Printf(TEXT("grew more %s (%+d): %s"),*::FolkPoleWord(A,D>0),D,*Why));
    }
}
}
