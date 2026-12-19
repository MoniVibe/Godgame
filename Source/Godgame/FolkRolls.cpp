#include "FolkRolls.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace Biosphere
{
namespace
{
const TCHAR* UseNames[]={TEXT("forage"),TEXT("gather"),TEXT("study"),TEXT("make"),TEXT("build"),TEXT("mend"),TEXT("learn"),TEXT("teach"),
    TEXT("take"),TEXT("guard"),TEXT("force"),TEXT("resist"),TEXT("fight"),TEXT("drive"),TEXT("stand"),TEXT("persuade"),TEXT("hold"),
    TEXT("notice"),TEXT("judge"),TEXT("watch-notice"),TEXT("watch-learn")};
static_assert(UE_ARRAY_COUNT(UseNames)==int(ECheckUse::Count));
const TCHAR* DegreeNames[]={TEXT("criticalFailure"),TEXT("failure"),TEXT("success"),TEXT("criticalSuccess")};
static_assert(UE_ARRAY_COUNT(DegreeNames)==int(EDegree::Count));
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
const TCHAR* FFolkChecks::UseName(ECheckUse U){return uint8(U)<uint8(ECheckUse::Count)?UseNames[int(U)]:TEXT("?");}
const TCHAR* FFolkChecks::DegreeName(EDegree D){return uint8(D)<uint8(EDegree::Count)?DegreeNames[int(D)]:TEXT("?");}
EDegree FFolkChecks::DegreeOf(int Rolled,int Margin) const
{
    int D=Margin>=Critical?3:Margin>=0?2:Margin<=-Critical?0:1;
    if(Natural){if(Rolled==Die)D=FMath::Min(3,D+1);else if(Rolled==1)D=FMath::Max(0,D-1);}
    return EDegree(D);
}
EDegree FFolkChecks::OpposedDegree(int Margin) const
{
    return Margin>=Critical?EDegree::CritSuccess:Margin>=1?EDegree::Success:Margin<=-Critical?EDegree::CritFail:EDegree::Fail;
}
FCheckResult FFolkChecks::Roll(int Mod,int Dc,FRandomStream& Dice) const
{
    FCheckResult R;
    R.Die=Dice.RandRange(1,Die);
    R.Margin=R.Die+Mod-Dc;
    R.Degree=DegreeOf(R.Die,R.Margin);
    return R;
}
FCheckResult FFolkChecks::Opposed(int Mod,int OtherMod,FRandomStream& Dice) const
{
    // Both dice from one draw.
    FCheckResult R;
    const int Both=Dice.RandRange(0,Die*Die-1);
    R.Die=Both/Die+1;R.Other=Both%Die+1;
    R.Margin=(R.Die+Mod)-(R.Other+OtherMod);
    R.Degree=OpposedDegree(R.Margin);
    return R;
}
void FFolkChecks::Exact(int Mod,int Dc,double (&Out)[int(EDegree::Count)]) const
{
    for(double& O:Out)O=0;
    for(int D=1;D<=Die;D++)Out[int(DegreeOf(D,D+Mod-Dc))]+=1./Die;
}
void FFolkChecks::ExactOpposed(int Mod,int OtherMod,double (&Out)[int(EDegree::Count)]) const
{
    for(double& O:Out)O=0;
    for(int A=1;A<=Die;A++)for(int B=1;B<=Die;B++)Out[int(OpposedDegree(A+Mod-B-OtherMod))]+=1./(Die*Die);
}
bool FFolkChecks::Parse(const FString& Text,TFunctionRef<int(const FString&)> StatOf,TFunctionRef<int(const FString&)> ActOf,
    TFunctionRef<int(const FString&)> OptionOf,TFunctionRef<int(const FString&)> InjuryOf,FString& Error,const TCHAR* File)
{
    const FFail Fail{Error,File};
    *this=FFolkChecks();
    TSharedPtr<FJsonObject> Root;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root)return Fail(TEXT("file"),TEXT("file"),TEXT("not JSON"));
    FString Unknown;
    if(!Known(*Root,{TEXT("schemaKind"),TEXT("schemaVersion"),TEXT("dice"),TEXT("notice"),TEXT("checks")},Unknown))return Fail(TEXT("file"),Unknown,TEXT("unknown field"));
    auto Whole=[&](const FJsonObject& O,const FString& Row,const TCHAR* Field,int Lo,int Hi,int& Out,bool Required=true){
        double V=0;
        if(!O.TryGetNumberField(Field,V)){if(!Required)return true;return Fail(Row,Field,FString::Printf(TEXT("needs a whole number %d..%d"),Lo,Hi));}
        if(!FMath::IsFinite(V)||V!=FMath::FloorToDouble(V)||V<Lo||V>Hi)return Fail(Row,Field,FString::Printf(TEXT("needs a whole number %d..%d"),Lo,Hi));
        Out=int(V);Ids+=FString::Printf(TEXT("%s.%s:%d|"),*Row,Field,Out);
        return true;
    };
    auto Num=[&](const FJsonObject& O,const FString& Row,const TCHAR* Field,double Lo,double Hi,double& Out){
        double V=0;
        if(!O.TryGetNumberField(Field,V))return true; // optional; the default stands
        if(!FMath::IsFinite(V)||V<Lo||V>Hi)return Fail(Row,Field,Range(Lo,Hi));
        Out=V;Ids+=FString::Printf(TEXT("%s.%s:%g|"),*Row,Field,Out);
        return true;
    };
    const TSharedPtr<FJsonObject>* Block=nullptr;
    // The die and how stats and skill become a modifier.
    if(!Root->TryGetObjectField(TEXT("dice"),Block))return Fail(TEXT("dice"),TEXT("dice"),TEXT("missing"));
    {
        const FJsonObject& D=**Block;
        if(!Known(D,{TEXT("die"),TEXT("critical"),TEXT("natural"),TEXT("statMean"),TEXT("statPerMod"),TEXT("skillMost")},Unknown))return Fail(TEXT("dice"),Unknown,TEXT("unknown field"));
        if(!Whole(D,TEXT("dice"),TEXT("die"),2,100,Die)||!Whole(D,TEXT("dice"),TEXT("critical"),1,100,Critical)||
           !Whole(D,TEXT("dice"),TEXT("statMean"),0,100,StatMean)||!Whole(D,TEXT("dice"),TEXT("statPerMod"),1,100,StatPerMod)||
           !Whole(D,TEXT("dice"),TEXT("skillMost"),0,100,SkillMost))return false;
        if(!D.TryGetBoolField(TEXT("natural"),Natural))return Fail(TEXT("dice"),TEXT("natural"),TEXT("needs true or false"));
        Ids+=FString::Printf(TEXT("natural:%d|"),Natural);
    }
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    if(!Root->TryGetArrayField(TEXT("checks"),List))return Fail(TEXT("checks"),TEXT("checks"),TEXT("missing"));
    TArray<FString> Against;
    for(int I=0;I<List->Num();I++){
        const auto O=(*List)[I]->AsObject();
        FCheckRow Row;
        if(!O||!O->TryGetStringField(TEXT("id"),Row.Id)||Row.Id.IsEmpty())return Fail(FString::Printf(TEXT("check %d"),I),TEXT("id"),TEXT("missing"));
        const FString& Id=Row.Id;
        for(const auto& R:Rows)if(R.Id==Id)return Fail(Id,TEXT("id"),TEXT("used twice"));
        if(!Known(*O,{TEXT("id"),TEXT("use"),TEXT("stats"),TEXT("skill"),TEXT("dc"),TEXT("against"),TEXT("injury"),TEXT("while"),TEXT("leanPer"),
            TEXT("options"),TEXT("danger"),TEXT("degrees")},Unknown))return Fail(Id,Unknown,TEXT("unknown field"));
        FString Name;
        if(!O->TryGetStringField(TEXT("use"),Name))return Fail(Id,TEXT("use"),TEXT("missing"));
        int U=INDEX_NONE;
        for(int K=0;K<int(ECheckUse::Count);K++)if(Name==UseNames[K])U=K;
        if(U<0)return Fail(Id,TEXT("use"),TEXT("unknown use ")+Name);
        if(Of[U]>=0)return Fail(Id,TEXT("use"),TEXT("a second row for use ")+Name);
        Row.Use=ECheckUse(U);
        Ids+=Id+TEXT(":")+Name+TEXT("|");
        const TSharedPtr<FJsonObject>* Stats=nullptr;
        if(!O->TryGetObjectField(TEXT("stats"),Stats)||(*Stats)->Values.IsEmpty())return Fail(Id,TEXT("stats"),TEXT("needs { stat: weight } from folk-stats.json"));
        for(const auto& Pair:(*Stats)->Values){
            const FString Key(Pair.Key);
            const int S=StatOf(Key);
            double W=0;
            if(S<0)return Fail(Id,TEXT("stats"),TEXT("unknown stat ")+Key);
            if(!Pair.Value->TryGetNumber(W)||!FMath::IsFinite(W)||W<=0||W>10)return Fail(Id,TEXT("stats"),FString::Printf(TEXT("%s: needs a weight above 0, at most 10"),*Key));
            Row.Stats.Add({S,W});Row.Weight+=W;
            Ids+=FString::Printf(TEXT("%s:%g|"),*Key,W);
        }
        if(O->HasField(TEXT("skill"))&&!O->TryGetBoolField(TEXT("skill"),Row.Skill))return Fail(Id,TEXT("skill"),TEXT("needs true or false"));
        Ids+=FString::Printf(TEXT("skill:%d|"),Row.Skill);
        FString Other;
        const bool Opposed=O->TryGetStringField(TEXT("against"),Other);
        if(Opposed){if(Other.IsEmpty())return Fail(Id,TEXT("against"),TEXT("needs a check id"));Ids+=TEXT("against:")+Other+TEXT("|");}
        else if(!Whole(*O,Id,TEXT("dc"),-100,200,Row.Dc))return false;
        if(Opposed&&O->HasField(TEXT("dc")))return Fail(Id,TEXT("dc"),TEXT("an opposed check takes its difficulty from the other's roll"));
        Against.Add(Other);
        if(O->TryGetStringField(TEXT("injury"),Name)){
            if((Row.Injury=InjuryOf(Name))<0)return Fail(Id,TEXT("injury"),TEXT("unknown injury row ")+Name+TEXT(" (folk-bodies.json)"));
            Ids+=TEXT("injury:")+Name+TEXT("|");
        }
        const TSharedPtr<FJsonObject>* While=nullptr;
        if(O->TryGetObjectField(TEXT("while"),While))for(const auto& Pair:(*While)->Values){
            const FString Key(Pair.Key);
            const int Act=ActOf(Key);
            double M=0;
            if(Act<=0)return Fail(Id,TEXT("while"),TEXT("unknown act ")+Key);
            if(!Pair.Value->TryGetNumber(M)||M!=FMath::FloorToDouble(M)||M<-50||M>50)return Fail(Id,TEXT("while"),FString::Printf(TEXT("%s: needs a whole modifier -50..50"),*Key));
            Row.While.Add({Act,int(M)});
            Ids+=FString::Printf(TEXT("while:%s:%d|"),*Key,int(M));
        }
        if(!Whole(*O,Id,TEXT("leanPer"),1,1000,Row.LeanPer,false))return false;
        if(Row.LeanPer&&Row.Use!=ECheckUse::Hold)return Fail(Id,TEXT("leanPer"),TEXT("only a hold row reads the soul's lean"));
        auto Options=[&](const TCHAR* Field,TArray<int>& Out){
            const TArray<TSharedPtr<FJsonValue>>* Names=nullptr;
            if(!O->TryGetArrayField(Field,Names))return true;
            for(const auto& N:*Names){
                const FString S=N->AsString();
                const int Option=OptionOf(S);
                if(Option<0||Option>=256)return Fail(Id,Field,TEXT("unknown option ")+S+TEXT(" (folk-situations.json)"));
                Out.Add(Option);Ids+=FString::Printf(TEXT("%s:%s|"),Field,*S);
            }
            return true;
        };
        if(!Options(TEXT("options"),Row.Options)||!Options(TEXT("danger"),Row.Danger))return false;
        if(!Row.Options.IsEmpty()&&Row.Use!=ECheckUse::Persuade&&Row.Use!=ECheckUse::Judge)return Fail(Id,TEXT("options"),TEXT("only a persuade or judge row names options"));
        if(!Row.Danger.IsEmpty()&&Row.Use!=ECheckUse::Judge)return Fail(Id,TEXT("danger"),TEXT("only a judge row names dangers"));
        // Degrees: every one of the four, each field optional (1 = as before; harm 0 with an injury row; hurt, sway, error 0).
        const TSharedPtr<FJsonObject>* Degrees=nullptr;
        if(!O->TryGetObjectField(TEXT("degrees"),Degrees))return Fail(Id,TEXT("degrees"),TEXT("missing"));
        if(!Known(**Degrees,{DegreeNames[0],DegreeNames[1],DegreeNames[2],DegreeNames[3]},Unknown))return Fail(Id,TEXT("degrees"),TEXT("unknown degree ")+Unknown);
        for(int D=0;D<int(EDegree::Count);D++){
            const TSharedPtr<FJsonObject>* Deg=nullptr;
            const FString Where=Id+TEXT(" ")+DegreeNames[D];
            if(!(*Degrees)->TryGetObjectField(DegreeNames[D],Deg))return Fail(Id,TEXT("degrees"),FString::Printf(TEXT("missing %s"),DegreeNames[D]));
            auto& X=Row.Degree[D];
            if(Row.Injury>=0)X.Harm=0;
            if(!Known(**Deg,{TEXT("yield"),TEXT("days"),TEXT("skill"),TEXT("harm"),TEXT("hurt"),TEXT("drift"),TEXT("sway"),TEXT("error")},Unknown))return Fail(Where,Unknown,TEXT("unknown field"));
            double Sway=0,Err=0;
            if(!Num(**Deg,Where,TEXT("yield"),0,10,X.Yield)||!Num(**Deg,Where,TEXT("days"),.1,10,X.Days)||!Num(**Deg,Where,TEXT("skill"),0,10,X.Skill)||
               !Num(**Deg,Where,TEXT("harm"),0,100,X.Harm)||!Num(**Deg,Where,TEXT("hurt"),0,1,X.Hurt)||!Num(**Deg,Where,TEXT("drift"),-1,1.25,X.Drift)||
               !Num(**Deg,Where,TEXT("sway"),-1000,1000,Sway)||!Num(**Deg,Where,TEXT("error"),0,1000,Err))return false;
            if(Sway!=FMath::FloorToDouble(Sway)||Err!=FMath::FloorToDouble(Err))return Fail(Where,Sway!=FMath::FloorToDouble(Sway)?TEXT("sway"):TEXT("error"),TEXT("needs whole worth points"));
            if(X.Hurt>0&&Row.Injury<0)return Fail(Where,TEXT("hurt"),TEXT("needs the row's injury"));
            X.Sway=int(Sway);X.Error=int(Err);
        }
        Of[U]=Rows.Num();
        Rows.Add(MoveTemp(Row));
    }
    for(int I=0;I<Rows.Num();I++){
        if(Against[I].IsEmpty())continue;
        const int A=Rows.IndexOfByPredicate([&](const FCheckRow& R){return R.Id==Against[I];});
        if(A<0)return Fail(Rows[I].Id,TEXT("against"),TEXT("unknown check ")+Against[I]);
        Rows[I].Against=A;
    }
    // Notice: how plain each opportunity is (its difficulty); need lowers the bar.
    if(Root->TryGetObjectField(TEXT("notice"),Block)){
        const FJsonObject& N=**Block;
        if(!Known(N,{TEXT("needEase"),TEXT("options")},Unknown))return Fail(TEXT("notice"),Unknown,TEXT("unknown field"));
        if(!Whole(N,TEXT("notice"),TEXT("needEase"),0,100,NeedEase))return false;
        if(!N.TryGetArrayField(TEXT("options"),List))return Fail(TEXT("notice"),TEXT("options"),TEXT("missing"));
        for(int I=0;I<List->Num();I++){
            const auto O=(*List)[I]->AsObject();
            FString Name;
            const FString Id=FString::Printf(TEXT("notice %d"),I);
            if(!O||!O->TryGetStringField(TEXT("option"),Name))return Fail(Id,TEXT("option"),TEXT("missing"));
            if(!Known(*O,{TEXT("option"),TEXT("dc")},Unknown))return Fail(Id,Unknown,TEXT("unknown field"));
            const int Option=OptionOf(Name);
            if(Option<0||Option>=256)return Fail(Id,TEXT("option"),TEXT("unknown option ")+Name+TEXT(" (folk-situations.json)"));
            if(NoticeDc[Option]>=0)return Fail(TEXT("notice ")+Name,TEXT("option"),TEXT("listed twice"));
            int Dc=0;
            if(!Whole(*O,TEXT("notice ")+Name,TEXT("dc"),0,200,Dc))return false;
            NoticeDc[Option]=Dc;
        }
        if(List->Num()&&Of[int(ECheckUse::Notice)]<0)return Fail(TEXT("notice"),TEXT("options"),TEXT("needs a check row with use notice"));
    }
    if(const auto* J=Find(ECheckUse::Judge)){
        for(int O:J->Options)Judged[O]=1;
        for(int O:J->Danger){if(!Judged[O])return Fail(J->Id,TEXT("danger"),TEXT("a danger must be among the options judged"));Danger[O]=1;}
    }
    if(const auto* P=Find(ECheckUse::Persuade))for(int O:P->Options)Sways[O]=1;
    // Opposed pairs: who rolls against whom is fixed by use.
    auto Pair=[&](ECheckUse A,ECheckUse B){
        const auto* R=Find(A);
        if(!R)return true;
        if(R->Against<0||Rows[R->Against].Use!=B)return Fail(R->Id,TEXT("against"),FString::Printf(TEXT("a %s check rolls against the %s check"),UseNames[int(A)],UseNames[int(B)]));
        return true;
    };
    if(!Pair(ECheckUse::Take,ECheckUse::Guard)||!Pair(ECheckUse::Force,ECheckUse::Resist)||!Pair(ECheckUse::Fight,ECheckUse::Fight)||!Pair(ECheckUse::Drive,ECheckUse::Stand))return false;
    for(const auto& R:Rows){
        const bool Rolled=R.Use==ECheckUse::Take||R.Use==ECheckUse::Force||R.Use==ECheckUse::Fight||R.Use==ECheckUse::Drive;
        if(!Rolled&&R.Against>=0)return Fail(R.Id,TEXT("against"),TEXT("only take, force, fight and drive checks are opposed"));
        if((R.Use==ECheckUse::Guard||R.Use==ECheckUse::Resist||R.Use==ECheckUse::Stand)&&!Find(R.Use==ECheckUse::Guard?ECheckUse::Take:R.Use==ECheckUse::Resist?ECheckUse::Force:ECheckUse::Drive))
            return Fail(R.Id,TEXT("use"),TEXT("an answering check needs the check it answers"));
    }
    if(Find(ECheckUse::WatchLearn)&&!Find(ECheckUse::WatchNotice))return Fail(Rows[Of[int(ECheckUse::WatchLearn)]].Id,TEXT("use"),TEXT("watch-learn needs a watch-notice row"));
    if(Find(ECheckUse::Teach)&&!Find(ECheckUse::Learn))return Fail(Rows[Of[int(ECheckUse::Teach)]].Id,TEXT("use"),TEXT("teach needs a learn row"));
    Active=!Rows.IsEmpty();
    return true;
}
}
