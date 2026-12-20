#include "Fauna.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

namespace Biosphere
{
static const TCHAR* const FaunaFile=TEXT("fauna-souls.json");
static const TCHAR* KindIds[int(EFaunaKind::Count)]={TEXT("elk"),TEXT("wolf"),TEXT("small-prey"),TEXT("small-hunter")};
static const TCHAR* ActIds[FaunaActs]={TEXT("flee"),TEXT("leave"),TEXT("guard"),TEXT("charge"),TEXT("hide"),TEXT("bolt"),
    TEXT("hunt"),TEXT("rest"),TEXT("press"),TEXT("withdraw"),TEXT("stay"),TEXT("disperse")};
static const TCHAR* AxisNames[SoulAxes]={TEXT("war"),TEXT("auth"),TEXT("spirit"),TEXT("xeno"),TEXT("law"),
    TEXT("good"),TEXT("pure"),TEXT("bold"),TEXT("might"),TEXT("veng")};
static int Named(const TCHAR* const* Names,int N,const FString& Id)
{
    for(int I=0;I<N;I++)if(Id==Names[I])return I;
    return INDEX_NONE;
}
static bool Fail(FString& Error,const FString& Row,const TCHAR* Field,const FString& Why)
{
    Error=FString::Printf(TEXT("%s: %s: %s: %s"),FaunaFile,*Row,Field,*Why);
    return false;
}
// A whole number in [Min,Max], or a refusal naming the row and field.
static bool Quantity(const FJsonObject& O,const FString& Row,const TCHAR* Field,int Min,int Max,int& Out,FString& Error)
{
    double V=0;
    if(!O.TryGetNumberField(Field,V))return Fail(Error,Row,Field,TEXT("missing number"));
    if(V!=FMath::FloorToDouble(V)||V<Min||V>Max)return Fail(Error,Row,Field,FString::Printf(TEXT("needs a whole number in %d..%d, got %g"),Min,Max,V));
    Out=int(V);return true;
}
static bool SoulField(const FJsonObject& O,const FString& Row,const TCHAR* Field,FSoul& Out,FString& Error)
{
    const TSharedPtr<FJsonObject>* Tags=nullptr;
    if(!O.TryGetObjectField(Field,Tags))return Fail(Error,Row,Field,TEXT("missing object of axes"));
    for(const auto& Pair:(*Tags)->Values){
        const FString Axis(Pair.Key);
        const int A=Named(AxisNames,UE_ARRAY_COUNT(AxisNames),Axis);
        const FString Name=FString::Printf(TEXT("%s.%s"),Field,*Axis);
        double V=0;
        if(A<0)return Fail(Error,Row,*Name,TEXT("unknown axis (axes.json)"));
        if(!Pair.Value->TryGetNumber(V)||V!=FMath::FloorToDouble(V)||FMath::Abs(V)>1000)
            return Fail(Error,Row,*Name,TEXT("needs a whole number in -1000..1000"));
        Out.Q[A]=int16(V);
    }
    return true;
}
bool FFaunaSouls::Parse(const FString& Text,FString& Error)
{
    Ready=false;
    for(int& I:Option)I=INDEX_NONE;
    for(int& B:Base)B=INDEX_NONE;
    TSharedPtr<FJsonObject> Root;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root)return Fail(Error,TEXT("file"),TEXT("json"),TEXT("does not parse"));
    FString Kind;
    if(!Root->TryGetStringField(TEXT("schemaKind"),Kind)||Kind!=TEXT("GodgameFaunaSoulsV1"))
        return Fail(Error,TEXT("file"),TEXT("schemaKind"),TEXT("needs GodgameFaunaSoulsV1"));
    const TArray<TSharedPtr<FJsonValue>>*Rows=nullptr,*Options=nullptr,*Cases=nullptr;
    if(!Root->TryGetArrayField(TEXT("kinds"),Rows))return Fail(Error,TEXT("file"),TEXT("kinds"),TEXT("missing array"));
    if(!Root->TryGetArrayField(TEXT("options"),Options))return Fail(Error,TEXT("file"),TEXT("options"),TEXT("missing array"));
    if(!Root->TryGetArrayField(TEXT("situations"),Cases))return Fail(Error,TEXT("file"),TEXT("situations"),TEXT("missing array"));
    bool Seen[int(EFaunaKind::Count)]{};
    for(int I=0;I<Rows->Num();I++){
        const auto Item=(*Rows)[I]->AsObject();
        FString Row=FString::Printf(TEXT("kinds[%d]"),I),Id;
        if(!Item||!Item->TryGetStringField(TEXT("id"),Id))return Fail(Error,Row,TEXT("id"),TEXT("missing"));
        Row+=TEXT(" (")+Id+TEXT(")");
        const int K=Named(KindIds,UE_ARRAY_COUNT(KindIds),Id);
        if(K<0)return Fail(Error,Row,TEXT("id"),TEXT("unknown kind (elk, wolf, small-prey, small-hunter)"));
        if(Seen[K])return Fail(Error,Row,TEXT("id"),TEXT("duplicate kind"));
        Seen[K]=true;
        FFaunaKind& Out=Kinds[K];
        Out=FFaunaKind{};
        if(!SoulField(*Item,Row,TEXT("soulQ"),Out.Centre,Error)||
           !Quantity(*Item,Row,TEXT("founderSpreadQ"),0,1000,Out.FounderSpreadQ,Error)||
           !Quantity(*Item,Row,TEXT("inheritSpreadQ"),0,1000,Out.InheritSpreadQ,Error))return false;
    }
    for(int K=0;K<int(EFaunaKind::Count);K++)
        if(!Seen[K])return Fail(Error,TEXT("kinds"),TEXT("id"),FString::Printf(TEXT("missing kind %s"),KindIds[K]));
    // Acts first, so a bad row is named before the contract reader sees it.
    TMap<FString,int> ActOf;
    for(int I=0;I<Options->Num();I++){
        const auto Item=(*Options)[I]->AsObject();
        FString Row=FString::Printf(TEXT("options[%d]"),I),Id,Act;
        if(!Item||!Item->TryGetStringField(TEXT("id"),Id))return Fail(Error,Row,TEXT("id"),TEXT("missing"));
        Row+=TEXT(" (")+Id+TEXT(")");
        bool Obeys=false;
        if(!Item->TryGetBoolField(TEXT("obeysOrder"),Obeys))return Fail(Error,Row,TEXT("obeysOrder"),TEXT("missing boolean"));
        FSoul Tags;
        if(!SoulField(*Item,Row,TEXT("tagsQ"),Tags,Error))return false;
        if(!Item->TryGetStringField(TEXT("act"),Act))return Fail(Error,Row,TEXT("act"),TEXT("missing"));
        const int A=Named(ActIds,UE_ARRAY_COUNT(ActIds),Act);
        if(A<0)return Fail(Error,Row,TEXT("act"),FString::Printf(TEXT("unknown act %s"),*Act));
        for(const auto& Pair:ActOf)if(Pair.Value==A)return Fail(Error,Row,TEXT("act"),FString::Printf(TEXT("act %s already on %s"),*Act,*Pair.Key));
        if(ActOf.Contains(Id)||Policy.Find(Id)>=0)return Fail(Error,Row,TEXT("id"),TEXT("duplicate option id"));
        ActOf.Add(Id,A);
    }
    for(int A=0;A<FaunaActs;A++)if(!ActOf.FindKey(A))return Fail(Error,TEXT("options"),TEXT("act"),FString::Printf(TEXT("no option runs %s"),ActIds[A]));
    for(int I=0;I<Cases->Num();I++){
        const auto Item=(*Cases)[I]->AsObject();
        FString Row=FString::Printf(TEXT("situations[%d]"),I),Id;
        const TArray<TSharedPtr<FJsonValue>>* Choices=nullptr;
        if(!Item||!Item->TryGetStringField(TEXT("id"),Id))return Fail(Error,Row,TEXT("id"),TEXT("missing"));
        Row+=TEXT(" (")+Id+TEXT(")");
        if(!Item->TryGetArrayField(TEXT("options"),Choices))return Fail(Error,Row,TEXT("options"),TEXT("missing array"));
        for(int J=0;J<Choices->Num();J++){
            const auto Choice=(*Choices)[J]->AsObject();
            const FString Field=FString::Printf(TEXT("options[%d]"),J);
            FString OptionId;
            if(!Choice||!Choice->TryGetStringField(TEXT("id"),OptionId))return Fail(Error,Row,*Field,TEXT("missing id"));
            const int* A=ActOf.Find(OptionId);
            if(!A)return Fail(Error,Row,*Field,FString::Printf(TEXT("unknown option %s"),*OptionId));
            int Worth=0;
            if(!Quantity(*Choice,Row+TEXT(" ")+Field,TEXT("worthQ"),0,1000,Worth,Error))return false;
            if(Base[*A]>=0)return Fail(Error,Row,*Field,FString::Printf(TEXT("option %s already has a worth in another row"),*OptionId));
            Base[*A]=Worth;
        }
    }
    for(int A=0;A<FaunaActs;A++)if(Base[A]<0)return Fail(Error,TEXT("situations"),TEXT("options"),FString::Printf(TEXT("act %s has no worth"),ActIds[A]));
    FString Inner;
    if(!Policy.AddCatalog(Text,Inner))return Fail(Error,TEXT("file"),TEXT("options/situations"),Inner);
    for(const auto& Pair:ActOf)Option[Pair.Value]=Policy.Find(Pair.Key);
    Ready=true;
    return true;
}
bool FFaunaSouls::Load(const FString& Folder,FString& Error)
{
    const FString Root=FPaths::ProjectContentDir()/TEXT("Seed");
    FString Contract,Axes,Text;
    if(!FSoulPolicy::ReadText(TEXT("soul-policy-v1.json"),Contract,Error)||!FSoulPolicy::ReadText(TEXT("axes.json"),Axes,Error)||
       !Policy.Load(Contract,Axes,Error))return false;
    if(!IFileManager::Get().DirectoryExists(*(Root/Folder))){Error=FString::Printf(TEXT("folder: Content/Seed/%s: missing"),*Folder);return false;}
    if(!FFileHelper::LoadFileToString(Text,*(Root/Folder/FaunaFile))&&!FFileHelper::LoadFileToString(Text,*(Root/TEXT("Souls")/FaunaFile)))
    {Error=FString::Printf(TEXT("%s: file: missing in %s and Souls"),FaunaFile,*Folder);return false;}
    return Parse(Text,Error);
}
const FFaunaSouls& FFaunaSouls::Shared()
{
    static const FFaunaSouls Rules=[]{
        FFaunaSouls R;
        FString Error;
        if(!R.Load(TEXT("Souls"),Error))UE_LOG(LogTemp,Error,TEXT("Animal souls unavailable: %s"),*Error);
        return R;
    }();
    return Rules;
}
FSoul FFaunaSouls::Founder(EFaunaKind Kind,FRandomStream& Dice) const
{
    const auto& K=Kinds[int(Kind)];
    FSoul S;
    for(int A=0;A<SoulAxes;A++)
        S.Q[A]=int16(FMath::Clamp(K.Centre.Q[A]+Dice.RandRange(-K.FounderSpreadQ,K.FounderSpreadQ),-1000,1000));
    return S;
}
FSoul FFaunaSouls::Settled(bool Hunter,uint32 Id)
{
    FRandomStream Dice(int32(Id*0x9e3779b9u^0x2c1b3c6du));
    return Shared().Founder(Hunter?EFaunaKind::SmallHunter:EFaunaKind::SmallPrey,Dice);
}
FSoul FFaunaSouls::Child(EFaunaKind Kind,const FSoul& Mother,const FSoul& Father,FRandomStream& Dice) const
{
    const int Spread=Kinds[int(Kind)].InheritSpreadQ;
    FSoul S;
    for(int A=0;A<SoulAxes;A++)
        S.Q[A]=int16(FMath::Clamp((Mother.Q[A]+Father.Q[A])/2+Dice.RandRange(-Spread,Spread),-1000,1000));
    return S;
}
EFaunaAct FFaunaSouls::Choose(const FSoul& Soul,TConstArrayView<FFaunaOffer> Offers,EFaunaAct Held) const
{
    if(Offers.IsEmpty())return EFaunaAct::Count;
    if(Offers.Num()==1||!Ready)return Offers[0].Act;
    // The same pick as FSoulPolicy::Evaluate (score, rank tie-break, holding
    // within the commitment margin) without building a verdict, for the
    // common case: order-obeying options, a valid soul, no repeated option.
    // Anything else goes through Evaluate itself.
    bool Plain=Offers.Num()<=8;
    for(int A=0;Plain&&A<SoulAxes;A++)Plain=FMath::Abs(int(Soul.Q[A]))<=Policy.Scale;
    for(int I=0;Plain&&I<Offers.Num();I++){
        Plain=Policy.Options[Option[int(Offers[I].Act)]].ObeysOrder;
        for(int J=0;Plain&&J<I;J++)Plain=Offers[J].Act!=Offers[I].Act;
    }
    if(Plain){
        int Best=-1,BestScore=0,BestRank=0,HeldScore=0;
        bool HasHeld=false;
        for(int I=0;I<Offers.Num();I++){
            const auto& O=Policy.Options[Option[int(Offers[I].Act)]];
            int Match=0;
            for(int K=0;K<O.TagCount;K++){
                const int A=O.Tagged[K];
                Match+=Soul.Q[A]*O.Tags.Q[A]*Policy.Weights[A]/(Policy.Scale*Policy.Scale);
            }
            const int Score=FMath::Clamp(Offers[I].Worth,0,Policy.Scale)*(Policy.Scale+Match)/Policy.Scale;
            if(Best<0||Score>BestScore||(Score==BestScore&&O.Rank<BestRank)){Best=I;BestScore=Score;BestRank=O.Rank;}
            if(Offers[I].Act==Held){HasHeld=true;HeldScore=Score;}
        }
        if(HasHeld&&Offers[Best].Act!=Held&&BestScore-HeldScore<=Policy.CommitmentMargin)return Held;
        return Offers[Best].Act;
    }
    TArray<FSoulChoice,TInlineAllocator<8>> Choices;
    for(const auto& O:Offers)Choices.Add({Option[int(O.Act)],FMath::Clamp(O.Worth,0,Policy.Scale)});
    const auto Verdict=Policy.Evaluate(Soul,Choices,Held==EFaunaAct::Count?INDEX_NONE:Option[int(Held)]);
    if(!Verdict.HasPick)return Offers[0].Act;
    for(const auto& O:Offers)if(Option[int(O.Act)]==Verdict.Pick.Option)return O.Act;
    return Offers[0].Act;
}
}
