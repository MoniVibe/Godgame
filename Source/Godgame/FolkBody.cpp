#include "FolkBody.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace Biosphere
{
namespace
{
const TCHAR* RuleNames[]={TEXT("foraging"),TEXT("gathering"),TEXT("building"),TEXT("making"),TEXT("finding"),TEXT("tiredness"),TEXT("rations"),
    TEXT("learning"),TEXT("studying"),TEXT("teaching"),TEXT("courting"),TEXT("asking"),TEXT("conceiving")};
static_assert(UE_ARRAY_COUNT(RuleNames)==int(EBodyRule::Count));
const TCHAR* CatchNames[]={TEXT("cold"),TEXT("spoil"),TEXT("wound")};
static_assert(UE_ARRAY_COUNT(CatchNames)==int(ECatch::Count));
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
bool Number(const FJsonObject& O,const TCHAR* Field,double Lo,double Hi,double& Out)
{
    return O.TryGetNumberField(Field,Out)&&FMath::IsFinite(Out)&&Out>=Lo&&Out<=Hi;
}
const TCHAR* Range(double Lo,double Hi){static FString S;S=FString::Printf(TEXT("needs a number %g..%g"),Lo,Hi);return *S;}
// Parts of a plan a target names: a part id, a group or * for every part.
uint32 Match(const FBodyPlan& P,const FString& Name)
{
    uint32 Bits=0;
    for(int I=0;I<P.Parts.Num();I++)if(Name==TEXT("*")||P.Parts[I].Id==Name||P.Parts[I].Group==Name)Bits|=1u<<I;
    return Bits;
}
}
int FFolkAnatomy::Capacity(const FString& Id) const{return Capacities.IndexOfByPredicate([&](const FBodyCapacity& C){return C.Id==Id;});}
int FFolkAnatomy::Plan(const FString& Id) const{return Plans.IndexOfByPredicate([&](const FBodyPlan& P){return P.Id==Id;});}
bool FFolkAnatomy::Parse(const FString& Text,TFunctionRef<int(const FString&)> ActOf,FString& Error,const TCHAR* File)
{
    const FFail Fail{Error,File};
    *this=FFolkAnatomy{};
    for(int& I:InjuryOfAct)I=INDEX_NONE;
    for(float& U:Unable)U=-1;
    TSharedPtr<FJsonObject> Root;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root)return Fail(TEXT("file"),TEXT("file"),TEXT("not JSON"));
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    // Capacities.
    if(!Root->TryGetArrayField(TEXT("capacities"),List)||List->IsEmpty()||List->Num()>FBodyCaps::Capacities)
        return Fail(TEXT("file"),TEXT("capacities"),FString::Printf(TEXT("needs 1 to %d rows"),FBodyCaps::Capacities));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FBodyCapacity C;
        for(float& Z:C.AtZero)Z=1;
        if(!Row||!Row->TryGetStringField(TEXT("id"),C.Id)||C.Id.IsEmpty())return Fail(FString::Printf(TEXT("capacity %d"),I),TEXT("id"),TEXT("missing"));
        if(Capacity(C.Id)>=0)return Fail(C.Id,TEXT("id"),TEXT("duplicate"));
        if(!Row->TryGetStringField(TEXT("label"),C.Label)||C.Label.IsEmpty())return Fail(C.Id,TEXT("label"),TEXT("missing"));
        FString Combine;
        if(!Row->TryGetStringField(TEXT("combine"),Combine)||(Combine!=TEXT("min")&&Combine!=TEXT("mean")))return Fail(C.Id,TEXT("combine"),TEXT("needs min or mean"));
        C.Min=Combine==TEXT("min");
        if(!Row->TryGetBoolField(TEXT("fatal"),C.Fatal))return Fail(C.Id,TEXT("fatal"),TEXT("needs true or false"));
        const TSharedPtr<FJsonObject>* Scales=nullptr;
        if(!Row->TryGetObjectField(TEXT("scales"),Scales)||(*Scales)->Values.IsEmpty())return Fail(C.Id,TEXT("scales"),TEXT("missing: a capacity nothing reads is a defect"));
        for(const auto& Pair:(*Scales)->Values){
            const FString Key(Pair.Key);
            const int R=Named(RuleNames,Key);
            if(R<0)return Fail(C.Id,TEXT("scales.")+Key,TEXT("unknown rule"));
            double Z=0;
            if(!Pair.Value->TryGetNumber(Z)||!FMath::IsFinite(Z)||Z<0||Z>10||Z==1)return Fail(C.Id,TEXT("scales.")+Key,TEXT("needs a factor at zero capacity 0..10, not 1"));
            C.AtZero[R]=float(Z);C.Rules|=uint16(1u<<R);
            Ids+=FString::Printf(TEXT("c:%s:%d:%g|"),*C.Id,R,Z);
        }
        Ids+=FString::Printf(TEXT("c:%s:%d:%d|"),*C.Id,C.Min,C.Fatal);
        Capacities.Add(MoveTemp(C));
    }
    // Rules.
    const TSharedPtr<FJsonObject>* Rules=nullptr;
    if(!Root->TryGetObjectField(TEXT("rules"),Rules))return Fail(TEXT("rules"),TEXT("rules"),TEXT("missing"));
    {
        const auto& R=**Rules;
        struct FNum {const TCHAR* Name;float* Out;double Lo,Hi;};
        const FNum Nums[]={{TEXT("bleedAt"),&BleedAt,0,1},{TEXT("bleedMax"),&BleedMax,0,10},{TEXT("destroyAt"),&DestroyAt,0,1},
            {TEXT("scarFrom"),&ScarFrom,0,1},{TEXT("scarShare"),&ScarShare,0,1},{TEXT("skew"),&Skew,.1,10},
            {TEXT("healRest"),&HealRest,0,10},{TEXT("healUnfed"),&HealUnfed,0,10},{TEXT("floor"),&Floor,.001,1}};
        for(const auto& N:Nums){
            double V=0;
            if(!Number(R,N.Name,N.Lo,N.Hi,V))return Fail(TEXT("rules"),N.Name,Range(N.Lo,N.Hi));
            *N.Out=float(V);
            Ids+=FString::Printf(TEXT("r:%s:%g|"),N.Name,V);
        }
        const TSharedPtr<FJsonObject>* Work=nullptr;
        if(!R.TryGetObjectField(TEXT("unable"),Work)||(*Work)->Values.IsEmpty())return Fail(TEXT("rules"),TEXT("unable"),TEXT("missing"));
        for(const auto& Pair:(*Work)->Values){
            const FString Key(Pair.Key);
            const int C=Capacity(Key);
            double V=0;
            if(C<0)return Fail(TEXT("rules"),TEXT("unable.")+Key,TEXT("unknown capacity"));
            if(!Pair.Value->TryGetNumber(V)||!FMath::IsFinite(V)||V<=0||V>1)return Fail(TEXT("rules"),TEXT("unable.")+Key,TEXT("needs a capacity 0..1"));
            Unable[C]=float(V);
            Ids+=FString::Printf(TEXT("u:%s:%g|"),*Key,V);
        }
    }
    FString Pool;
    if(!(*Rules)->TryGetStringField(TEXT("bleedsInto"),Pool)||Pool.IsEmpty())return Fail(TEXT("rules"),TEXT("bleedsInto"),TEXT("missing"));
    // Plans.
    if(!Root->TryGetArrayField(TEXT("plans"),List)||List->IsEmpty()||List->Num()>FBodyCaps::Plans)
        return Fail(TEXT("file"),TEXT("plans"),FString::Printf(TEXT("needs 1 to %d rows"),FBodyCaps::Plans));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FBodyPlan P;
        if(!Row||!Row->TryGetStringField(TEXT("id"),P.Id)||P.Id.IsEmpty())return Fail(FString::Printf(TEXT("plan %d"),I),TEXT("id"),TEXT("missing"));
        if(Plan(P.Id)>=0)return Fail(P.Id,TEXT("id"),TEXT("duplicate"));
        if(!Row->TryGetStringField(TEXT("label"),P.Label)||P.Label.IsEmpty())return Fail(P.Id,TEXT("label"),TEXT("missing"));
        const TArray<TSharedPtr<FJsonValue>>* Parts=nullptr;
        if(!Row->TryGetArrayField(TEXT("parts"),Parts)||Parts->IsEmpty()||Parts->Num()>FBodyCaps::Parts)
            return Fail(P.Id,TEXT("parts"),FString::Printf(TEXT("needs 1 to %d parts"),FBodyCaps::Parts));
        TArray<FString> Groups;
        for(int K=0;K<Parts->Num();K++){
            const auto PR=(*Parts)[K]->AsObject();
            FBodyPart B;
            if(!PR||!PR->TryGetStringField(TEXT("id"),B.Id)||B.Id.IsEmpty())return Fail(FString::Printf(TEXT("%s.part %d"),*P.Id,K),TEXT("id"),TEXT("missing"));
            const FString Name=P.Id+TEXT(".")+B.Id;
            if(P.Parts.ContainsByPredicate([&](const FBodyPart& O){return O.Id==B.Id;}))return Fail(Name,TEXT("id"),TEXT("duplicate"));
            if(!PR->TryGetStringField(TEXT("label"),B.Label)||B.Label.IsEmpty())return Fail(Name,TEXT("label"),TEXT("missing"));
            if(!PR->TryGetStringField(TEXT("group"),B.Group)||B.Group.IsEmpty())B.Group=B.Id;
            double E=0,Days=0;
            if(!Number(*PR,TEXT("exposure"),0,10,E))return Fail(Name,TEXT("exposure"),Range(0,10));
            if(!Number(*PR,TEXT("recoveryDays"),1,1000,Days))return Fail(Name,TEXT("recoveryDays"),Range(1,1000));
            B.Exposure=float(E);B.RecoveryDays=float(Days);
            FString Sex;
            if(PR->TryGetStringField(TEXT("sex"),Sex)){
                if(Sex==TEXT("male"))B.Sex=0;else if(Sex==TEXT("female"))B.Sex=1;else return Fail(Name,TEXT("sex"),TEXT("needs male or female"));
            }
            const TSharedPtr<FJsonObject>* Supplies=nullptr;
            if(!PR->TryGetObjectField(TEXT("supplies"),Supplies)||(*Supplies)->Values.IsEmpty())return Fail(Name,TEXT("supplies"),TEXT("missing: keep only parts that supply a capacity"));
            for(const auto& Pair:(*Supplies)->Values){
                const FString Key(Pair.Key);
                const int C=Capacity(Key);
                if(C<0)return Fail(Name,TEXT("supplies.")+Key,FString::Printf(TEXT("unknown capacity %s"),*Key));
                double W=0;
                if(!Pair.Value->TryGetNumber(W)||!FMath::IsFinite(W)||W<=0||W>1)return Fail(Name,TEXT("supplies.")+Key,TEXT("needs a weight 0..1, above 0"));
                B.Supply[C]=float(W);
                Ids+=FString::Printf(TEXT("s:%s:%s:%g|"),*Name,*Key,W);
            }
            int G=Groups.IndexOfByKey(B.Group);
            if(G<0)G=Groups.Add(B.Group);
            B.Group_=uint8(G);
            Ids+=FString::Printf(TEXT("p:%s:%s:%g:%g:%d|"),*Name,*B.Group,E,Days,B.Sex);
            P.Parts.Add(MoveTemp(B));
        }
        P.Groups=Groups.Num();
        for(int K=0;K<P.Parts.Num();K++)for(int C=0;C<Capacities.Num();C++)if(P.Parts[K].Supply[C]>0)P.Feeds[C].Add(uint8(K));
        for(int C=0;C<Capacities.Num();C++)if(P.Feeds[C].IsEmpty())return Fail(P.Id,TEXT("parts"),FString::Printf(TEXT("no part supplies %s"),*Capacities[C].Id));
        P.Pool=P.Parts.IndexOfByPredicate([&](const FBodyPart& B){return B.Id==Pool;});
        if(P.Pool<0)return Fail(TEXT("rules"),TEXT("bleedsInto"),FString::Printf(TEXT("plan %s has no part %s"),*P.Id,*Pool));
        Plans.Add(MoveTemp(P));
    }
    // Targets resolve per plan; every row must reach a part in every plan.
    auto Resolve=[&](const FString& Row,const FString& Field,const FString& Name,uint32 (&Out)[FBodyCaps::Plans]){
        for(int P=0;P<Plans.Num();P++){
            Out[P]=Match(Plans[P],Name);
            if(!Out[P])return Fail(Row,Field,FString::Printf(TEXT("%s matches no part in plan %s"),*Name,*Plans[P].Id));
        }
        return true;
    };
    // Injuries: the task decides which parts are at risk.
    if(!Root->TryGetArrayField(TEXT("injuries"),List)||List->IsEmpty()||List->Num()>FBodyCaps::Injuries)
        return Fail(TEXT("file"),TEXT("injuries"),FString::Printf(TEXT("needs 1 to %d rows"),FBodyCaps::Injuries));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FInjuryRow J;
        if(!Row||!Row->TryGetStringField(TEXT("id"),J.Id)||J.Id.IsEmpty())return Fail(FString::Printf(TEXT("injury %d"),I),TEXT("id"),TEXT("missing"));
        if(Injuries.ContainsByPredicate([&](const FInjuryRow& O){return O.Id==J.Id;}))return Fail(J.Id,TEXT("id"),TEXT("duplicate"));
        FString Act;
        if(!Row->TryGetStringField(TEXT("act"),Act))return Fail(J.Id,TEXT("act"),TEXT("missing"));
        if(Act==TEXT("child")){if(ChildRow>=0)return Fail(J.Id,TEXT("act"),TEXT("a second child row"));J.Act=-1;ChildRow=I;}
        else if(Act==TEXT("any")){if(AnyRow>=0)return Fail(J.Id,TEXT("act"),TEXT("a second any row"));J.Act=-2;AnyRow=I;}
        else{
            J.Act=ActOf(Act);
            if(J.Act<=0||J.Act>=32)return Fail(J.Id,TEXT("act"),FString::Printf(TEXT("unknown act %s"),*Act));
            if(InjuryOfAct[J.Act]>=0)return Fail(J.Id,TEXT("act"),FString::Printf(TEXT("a second row for %s"),*Act));
            InjuryOfAct[J.Act]=I;
        }
        double Per=0;
        if(!Number(*Row,TEXT("perYear"),0,100,Per))return Fail(J.Id,TEXT("perYear"),Range(0,100));
        J.PerYear=Per;
        const TArray<TSharedPtr<FJsonValue>>* Sev=nullptr;
        double Lo=0,Hi=0;
        if(!Row->TryGetArrayField(TEXT("severity"),Sev)||Sev->Num()!=2||!(*Sev)[0]->TryGetNumber(Lo)||!(*Sev)[1]->TryGetNumber(Hi)||
           !FMath::IsFinite(Lo)||!FMath::IsFinite(Hi)||Lo<0||Hi>1||Lo>Hi)return Fail(J.Id,TEXT("severity"),TEXT("needs [low, high] within 0..1"));
        J.SevLow=float(Lo);J.SevHigh=float(Hi);
        const TSharedPtr<FJsonObject>* Parts=nullptr;
        if(!Row->TryGetObjectField(TEXT("parts"),Parts)||(*Parts)->Values.IsEmpty())return Fail(J.Id,TEXT("parts"),TEXT("missing"));
        for(const auto& Pair:(*Parts)->Values){
            const FString Key(Pair.Key);
            double W=0;
            if(!Pair.Value->TryGetNumber(W)||!FMath::IsFinite(W)||W<=0||W>100)return Fail(J.Id,TEXT("parts.")+Key,TEXT("needs a weight above 0"));
            uint32 Bits[FBodyCaps::Plans]{};
            if(!Resolve(J.Id,TEXT("parts.")+Key,Key,Bits))return false;
            for(int P=0;P<Plans.Num();P++)for(uint32 B=Bits[P];B;B&=B-1){
                const int K=FMath::CountTrailingZeros(B);
                J.Weight[P][K]+=float(W)*Plans[P].Parts[K].Exposure;
            }
            Ids+=FString::Printf(TEXT("i:%s:%s:%g|"),*J.Id,*Key,W);
        }
        for(int P=0;P<Plans.Num();P++){
            for(int K=0;K<Plans[P].Parts.Num();K++)J.Total[P]+=J.Weight[P][K];
            if(J.Total[P]<=0)return Fail(J.Id,TEXT("parts"),FString::Printf(TEXT("every named part in plan %s has exposure 0"),*Plans[P].Id));
        }
        Ids+=FString::Printf(TEXT("i:%s:%d:%g:%g:%g|"),*J.Id,J.Act,Per,Lo,Hi);
        Injuries.Add(MoveTemp(J));
    }
    if(ChildRow<0||AnyRow<0)return Fail(TEXT("file"),TEXT("injuries"),TEXT("needs a child row and an any row"));
    // Wear of age.
    if(!Root->TryGetArrayField(TEXT("wear"),List)||List->Num()>FBodyCaps::Wear)return Fail(TEXT("file"),TEXT("wear"),FString::Printf(TEXT("needs 0 to %d rows"),FBodyCaps::Wear));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FWearRow W;
        const FString Name=FString::Printf(TEXT("wear %d"),I);
        if(!Row||!Row->TryGetStringField(TEXT("part"),W.Target)||W.Target.IsEmpty())return Fail(Name,TEXT("part"),TEXT("missing"));
        if(!Resolve(Name,TEXT("part"),W.Target,W.Parts))return false;
        double Step=0;
        if(!Number(*Row,TEXT("perYear"),0,100,W.PerYear))return Fail(Name,TEXT("perYear"),Range(0,100));
        if(!Number(*Row,TEXT("onsetYears"),0,500,W.OnsetYears))return Fail(Name,TEXT("onsetYears"),Range(0,500));
        if(!Number(*Row,TEXT("scaleYears"),.1,500,W.ScaleYears))return Fail(Name,TEXT("scaleYears"),Range(.1,500));
        if(!Number(*Row,TEXT("step"),.004,1,Step))return Fail(Name,TEXT("step"),Range(.004,1));
        W.Step=uint8(FMath::Clamp(FMath::RoundToInt(Step*255),1,255));
        Ids+=FString::Printf(TEXT("w:%s:%g:%g:%g:%d|"),*W.Target,W.PerYear,W.OnsetYears,W.ScaleYears,W.Step);
        Wear.Add(MoveTemp(W));
    }
    // Illnesses.
    if(!Root->TryGetArrayField(TEXT("illnesses"),List)||List->Num()>FBodyCaps::Illnesses)return Fail(TEXT("file"),TEXT("illnesses"),FString::Printf(TEXT("needs 0 to %d rows"),FBodyCaps::Illnesses));
    for(int I=0;I<List->Num();I++){
        const auto Row=(*List)[I]->AsObject();
        FIllness S;
        if(!Row||!Row->TryGetStringField(TEXT("id"),S.Id)||S.Id.IsEmpty())return Fail(FString::Printf(TEXT("illness %d"),I),TEXT("id"),TEXT("missing"));
        if(Illnesses.ContainsByPredicate([&](const FIllness& O){return O.Id==S.Id;}))return Fail(S.Id,TEXT("id"),TEXT("duplicate"));
        if(!Row->TryGetStringField(TEXT("label"),S.Label)||S.Label.IsEmpty())return Fail(S.Id,TEXT("label"),TEXT("missing"));
        if(!Row->TryGetStringField(TEXT("part"),S.Target)||S.Target.IsEmpty())return Fail(S.Id,TEXT("part"),TEXT("missing"));
        if(!Resolve(S.Id,TEXT("part"),S.Target,S.Parts))return false;
        FString Cause;
        if(!Row->TryGetStringField(TEXT("cause"),Cause)||Named(CatchNames,Cause)<0)return Fail(S.Id,TEXT("cause"),TEXT("needs cold, spoil or wound"));
        S.Cause=ECatch(Named(CatchNames,Cause));
        double Contacts=0,Sev=0,Immune=0,From=0;
        if(!Number(*Row,TEXT("catch"),0,1,S.Catch))return Fail(S.Id,TEXT("catch"),Range(0,1));
        if(!Number(*Row,TEXT("passes"),0,1,S.Passes))return Fail(S.Id,TEXT("passes"),Range(0,1));
        if(!Number(*Row,TEXT("contacts"),0,32,Contacts)||Contacts!=FMath::FloorToDouble(Contacts))return Fail(S.Id,TEXT("contacts"),TEXT("needs a whole number 0..32"));
        if(!Number(*Row,TEXT("days"),1,255,S.Days))return Fail(S.Id,TEXT("days"),Range(1,255));
        if(!Number(*Row,TEXT("severity"),.004,1,Sev))return Fail(S.Id,TEXT("severity"),Range(.004,1));
        if(!Number(*Row,TEXT("immuneDays"),0,255,Immune)||Immune!=FMath::FloorToDouble(Immune))return Fail(S.Id,TEXT("immuneDays"),TEXT("needs a whole number 0..255"));
        double Rise=0;
        if(!Number(*Row,TEXT("riseDays"),0,255,Rise)||Rise!=FMath::FloorToDouble(Rise))return Fail(S.Id,TEXT("riseDays"),TEXT("needs a whole number 0..255"));
        S.RiseDays=int(Rise);
        if(S.Cause==ECatch::Wound&&!Number(*Row,TEXT("woundFrom"),0,1,From))return Fail(S.Id,TEXT("woundFrom"),Range(0,1));
        S.Contacts=int(Contacts);S.Severity=float(Sev);S.ImmuneDays=int(Immune);S.WoundFrom=float(From);
        Ids+=FString::Printf(TEXT("s:%s:%s:%d:%g:%g:%d:%g:%g:%d:%g:%d|"),*S.Id,*S.Target,int(S.Cause),S.Catch,S.Passes,S.Contacts,S.Days,Sev,S.ImmuneDays,From,S.RiseDays);
        Illnesses.Add(MoveTemp(S));
    }
    Ids+=TEXT("pool:")+Pool;
    return true;
}
float FolkPartState(const FFolkMark* Marks,int Count,int Part)
{
    int Damage=0,Sick=0;
    for(int I=0;I<Count;I++){
        const auto& M=Marks[I];
        if(M.Part!=Part)continue;
        switch(M.Kind){
        case EMark::Loss: return 0;
        case EMark::Wound: case EMark::Scar: case EMark::Wear: case EMark::Bleed: Damage+=M.Severity;break;
        case EMark::Sick: Sick=FMath::Max<int>(Sick,M.Severity);break;
        default: break;
        }
    }
    // Sickness takes its share on top of the damage a part already carries: a worn lung that catches a chill can fail.
    return 1.f-FMath::Min(1.f,(Damage+Sick)/255.f);
}
void FolkEvaluate(const FFolkAnatomy& A,int PlanIndex,uint8 Sex,const FFolkMark* Marks,int Count,FFolkBody& Out)
{
    const auto& P=A.Plans[PlanIndex];
    float Part[FBodyCaps::Parts];
    for(int K=0;K<P.Parts.Num();K++)Part[K]=1;
    uint32 Touched=0;
    for(int I=0;I<Count;I++)if(Marks[I].Part<P.Parts.Num())Touched|=1u<<Marks[I].Part;
    for(uint32 B=Touched;B;B&=B-1){const int K=FMath::CountTrailingZeros(B);Part[K]=FolkPartState(Marks,Count,K);}
    Out.Failed=Out.FailedPart=-1;
    float Values[FBodyCaps::Capacities];
    for(int C=0;C<FBodyCaps::Capacities;C++){Out.Cap[C]=255;Values[C]=1;}
    for(int C=0;C<A.Capacities.Num();C++){
        const auto& Cap=A.Capacities[C];
        float Value=1;
        // Within a group, parts back each other up (a weighted mean); across groups, the weakest or the mean.
        float SumW[FBodyCaps::Parts],SumWC[FBodyCaps::Parts],MaxW[FBodyCaps::Parts];
        uint32 Seen=0;
        for(uint8 K:P.Feeds[C]){
            const auto& B=P.Parts[K];
            if(B.Sex>=0&&B.Sex!=Sex)continue;
            const int G=B.Group_;
            if(!(Seen>>G&1)){Seen|=1u<<G;SumW[G]=SumWC[G]=MaxW[G]=0;}
            SumW[G]+=B.Supply[C];SumWC[G]+=B.Supply[C]*Part[K];MaxW[G]=FMath::Max(MaxW[G],B.Supply[C]);
        }
        if(Seen){
            if(Cap.Min){
                for(uint32 B=Seen;B;B&=B-1){const int G=FMath::CountTrailingZeros(B);Value=FMath::Min(Value,1.f-MaxW[G]*(1.f-SumWC[G]/SumW[G]));}
            }else{
                float N=0,D=0;
                for(uint32 B=Seen;B;B&=B-1){const int G=FMath::CountTrailingZeros(B);N+=MaxW[G]*SumWC[G]/SumW[G];D+=MaxW[G];}
                Value=D>0?N/D:1.f;
            }
        }
        Value=FMath::Clamp(Value,0.f,1.f);
        Values[C]=Value;
        Out.Cap[C]=uint8(FMath::RoundToInt(Value*255));
        if(Cap.Fatal&&Value<=.5f/255&&Out.Failed<0){
            // The part that failed it: the weakest supplying part; a drained pool names the part that bled.
            Out.Failed=int8(C);
            float Worst=2;
            for(uint8 K:P.Feeds[C]){
                const auto& B=P.Parts[K];
                if(B.Sex>=0&&B.Sex!=Sex)continue;
                if(Part[K]<Worst||(Part[K]==Worst&&Out.FailedPart>=0&&B.Supply[C]>P.Parts[Out.FailedPart].Supply[C])){Worst=Part[K];Out.FailedPart=int8(K);}
            }
            if(Out.FailedPart==P.Pool){
                int Most=-1;
                for(int I=0;I<Count;I++)if(Marks[I].Part==P.Pool&&Marks[I].Kind==EMark::Bleed&&Marks[I].Severity>Most){Most=Marks[I].Severity;Out.FailedPart=int8(Marks[I].Row);}
            }
        }
    }
    FolkFactors(A,Values,Out);
}
void FolkFactors(const FFolkAnatomy& A,const float* Value,FFolkBody& Out)
{
    Out.Unable=false;
    for(float& F:Out.Factor)F=1;
    for(int C=0;C<A.Capacities.Num();C++){
        const auto& Cap=A.Capacities[C];
        if(A.Unable[C]>=0&&Value[C]<A.Unable[C])Out.Unable=true;
        for(uint32 R=Cap.Rules;R;R&=R-1){const int I=FMath::CountTrailingZeros(R);Out.Factor[I]*=1.f+(Cap.AtZero[I]-1.f)*(1.f-Value[C]);}
    }
    for(float& F:Out.Factor)F=FMath::Max(F,A.Floor);
}
}
