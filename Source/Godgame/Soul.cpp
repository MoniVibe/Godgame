#include "Soul.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace Biosphere
{
static const TCHAR* AxisIds[SoulAxes]={TEXT("war"),TEXT("auth"),TEXT("spirit"),TEXT("xeno"),TEXT("law"),
    TEXT("good"),TEXT("pure"),TEXT("bold"),TEXT("might"),TEXT("veng")};
static int AxisOf(const TCHAR* Id)
{
    for(int A=0;A<SoulAxes;A++)if(!FCString::Strcmp(Id,AxisIds[A]))return A;
    return INDEX_NONE;
}
static TSharedPtr<FJsonObject> Parse(const FString& Text)
{
    TSharedPtr<FJsonObject> Root;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root);
    return Root;
}
static bool Whole(const FJsonObject& O,const TCHAR* Field,int& Out)
{
    double V=0;
    if(!O.TryGetNumberField(Field,V)||V!=FMath::FloorToDouble(V)||FMath::Abs(V)>1.e9)return false;
    Out=int(V);return true;
}
FString FSoulPolicy::Folder(){return FPaths::ProjectContentDir()/TEXT("Seed/Souls");}
bool FSoulPolicy::ReadText(const TCHAR* Name,FString& Text,FString& Error)
{
    if(FFileHelper::LoadFileToString(Text,*(Folder()/Name)))return true;
    Error=FString::Printf(TEXT("Missing %s"),Name);return false;
}
bool FSoulPolicy::Load(const FString& PolicyText,const FString& AxesText,FString& Error)
{
    *this=FSoulPolicy{};
    const auto Axes=Parse(AxesText);
    const TArray<TSharedPtr<FJsonValue>>* List=nullptr;
    if(!Axes||!Axes->TryGetArrayField(TEXT("axes"),List)||List->Num()!=SoulAxes){Error=TEXT("axes.json");return false;}
    for(int A=0;A<SoulAxes;A++){
        const auto Item=(*List)[A]->AsObject();
        // Stored souls index axes by position, so the file order is part of the contract.
        if(!Item||Item->GetStringField(TEXT("id"))!=AxisIds[A]){Error=TEXT("axes.json order");return false;}
    }
    const auto Root=Parse(PolicyText);
    int Version=0;
    const TSharedPtr<FJsonObject>*Weighting=nullptr,*Break=nullptr;
    if(!Root||Root->GetStringField(TEXT("schemaKind"))!=TEXT("SoulPolicyV1")||!Whole(*Root,TEXT("schemaVersion"),Version)||Version!=1||
       !Whole(*Root,TEXT("scaleQ"),Scale)||Scale!=1000||!Whole(*Root,TEXT("commitmentMarginQ"),CommitmentMargin)||
       !Root->TryGetObjectField(TEXT("orderBreak"),Break)||!Whole(**Break,TEXT("minimumCostQ"),OrderMinimumCost)||
       !Whole(**Break,TEXT("resistanceCostQ"),OrderResistanceCost)||!Root->TryGetObjectField(TEXT("axisWeightsQ"),Weighting)){
        Error=TEXT("Unsupported soul policy contract");return false;
    }
    for(const auto& Pair:(*Weighting)->Values){
        const int A=AxisOf(*Pair.Key);
        double W=0;
        if(A<0||!Pair.Value->TryGetNumber(W)||W!=FMath::FloorToDouble(W)){Error=TEXT("axisWeightsQ");return false;}
        Weights[A]=int(W);
    }
    return ReadOptions(*Root,Error);
}
bool FSoulPolicy::AddCatalog(const FString& Text,FString& Error)
{
    const auto Root=Parse(Text);
    if(!Root){Error=TEXT("Catalogue does not parse");return false;}
    return ReadOptions(*Root,Error);
}
bool FSoulPolicy::ReadOptions(const FJsonObject& Root,FString& Error)
{
    const TArray<TSharedPtr<FJsonValue>>*List=nullptr,*Cases=nullptr;
    if(!Root.TryGetArrayField(TEXT("options"),List)||!Root.TryGetArrayField(TEXT("situations"),Cases)){Error=TEXT("options/situations");return false;}
    for(const auto& Value:*List){
        const auto Item=Value->AsObject();
        FSoulOption O;
        const TSharedPtr<FJsonObject>* Tags=nullptr;
        if(!Item||!Item->TryGetStringField(TEXT("id"),O.Id)||!Item->TryGetBoolField(TEXT("obeysOrder"),O.ObeysOrder)||
           !Item->TryGetObjectField(TEXT("tagsQ"),Tags)||Index.Contains(O.Id)){Error=TEXT("Bad or duplicate option");return false;}
        Item->TryGetStringField(TEXT("label"),O.Label);
        for(const auto& Pair:(*Tags)->Values){
            const int A=AxisOf(*Pair.Key);
            double T=0;
            if(A<0||!Pair.Value->TryGetNumber(T)||T!=FMath::FloorToDouble(T)||FMath::Abs(T)>Scale){Error=O.Id+TEXT(" tagsQ");return false;}
            O.Tags.Q[A]=int16(T);
        }
        for(int A=0;A<SoulAxes;A++)if(O.Tags.Q[A])O.Tagged[O.TagCount++]=uint8(A);
        O.Data=Item;
        const FString Id=O.Id;
        Index.Add(Id,Options.Add(MoveTemp(O)));
    }
    for(const auto& Value:*Cases){
        const auto Item=Value->AsObject();
        FSoulSituation S;
        const TArray<TSharedPtr<FJsonValue>>* Choices=nullptr;
        if(!Item||!Item->TryGetStringField(TEXT("id"),S.Id)||!Item->TryGetArrayField(TEXT("options"),Choices)){Error=TEXT("Bad situation");return false;}
        Item->TryGetStringField(TEXT("label"),S.Label);Item->TryGetStringField(TEXT("description"),S.Description);
        for(const auto& C:*Choices){
            const auto Choice=C->AsObject();
            FSoulChoice Entry;
            FString Id;
            if(!Choice||!Choice->TryGetStringField(TEXT("id"),Id)||!Whole(*Choice,TEXT("worthQ"),Entry.Worth)||
               (Entry.Option=Find(Id))<0||Entry.Worth<0||Entry.Worth>Scale){Error=S.Id+TEXT(" option ")+Id;return false;}
            S.Options.Add(Entry);
        }
        Situations.Add(MoveTemp(S));
    }
    Rerank();
    return true;
}
void FSoulPolicy::Rerank()
{
    TArray<int> Order;
    for(int I=0;I<Options.Num();I++)Order.Add(I);
    // JavaScript compares strings by UTF-16 code unit, which is ordinal order here.
    Order.Sort([&](int A,int B){return FCString::Strcmp(*Options[A].Id,*Options[B].Id)<0;});
    for(int R=0;R<Order.Num();R++)Options[Order[R]].Rank=R;
}
int FSoulPolicy::Situation(const FString& Id) const
{
    return Situations.IndexOfByPredicate([&](const FSoulSituation& S){return S.Id==Id;});
}
FSoulVerdict FSoulPolicy::Evaluate(const FSoul& S,TConstArrayView<FSoulChoice> Choices,int Standing) const
{
    FSoulVerdict V;
    for(int A=0;A<SoulAxes;A++)if(S.Q[A]<-Scale||S.Q[A]>Scale){V.Reason=ESoulReason::Invalid;return V;}
    const int Law=S[ESoulAxis::Law];
    // Scores only; the reference sorts by score, then ordinal id. Selecting the
    // first, second and standing entries under that order gives the same result.
    struct FRanked {int Choice,Score,Rank,OrderCost;};
    TArray<FRanked,TInlineAllocator<16>> Ranked;
    uint64 Seen[4]{};
    for(int I=0;I<Choices.Num();I++){
        const auto& C=Choices[I];
        if(!Options.IsValidIndex(C.Option)||C.Option>=256||(Seen[C.Option>>6]>>(C.Option&63)&1)||C.Worth<0||C.Worth>Scale){
            V.Reason=ESoulReason::Invalid;return V;
        }
        Seen[C.Option>>6]|=uint64(1)<<(C.Option&63);
        const auto& O=Options[C.Option];
        if(!O.ObeysOrder&&Law>=0){
            int At=0;
            while(At<V.Blocked.Num()&&Options[V.Blocked[At]].Rank<O.Rank)At++;
            V.Blocked.Insert(C.Option,At);
            continue;
        }
        int Match=0;
        for(int K=0;K<O.TagCount;K++){
            const int A=O.Tagged[K];
            Match+=S.Q[A]*O.Tags.Q[A]*Weights[A]/(Scale*Scale);
        }
        const int OrderCost=O.ObeysOrder?0:OrderMinimumCost+(Scale+Law)*OrderResistanceCost/Scale;
        Ranked.Add({I,C.Worth*(Scale+Match)/Scale-OrderCost,O.Rank,OrderCost});
    }
    if(Ranked.IsEmpty()){V.Reason=ESoulReason::NoOptions;return V;}
    auto Before=[](const FRanked& A,const FRanked& B){return A.Score>B.Score||(A.Score==B.Score&&A.Rank<B.Rank);};
    int Best=0,Second=INDEX_NONE,Held=INDEX_NONE;
    for(int I=1;I<Ranked.Num();I++){
        if(Before(Ranked[I],Ranked[Best])){Second=Best;Best=I;}
        else if(Second<0||Before(Ranked[I],Ranked[Second]))Second=I;
    }
    if(Standing>=0)for(int I=0;I<Ranked.Num();I++)if(Choices[Ranked[I].Choice].Option==Standing)Held=I;
    const bool Retained=Held>=0&&Held!=Best&&Ranked[Best].Score-Ranked[Held].Score<=CommitmentMargin;
    auto Fill=[&](const FRanked& R,FSoulScore& Out){
        const auto& C=Choices[R.Choice];
        const auto& O=Options[C.Option];
        Out.Option=C.Option;Out.Worth=C.Worth;Out.Score=R.Score;Out.OrderCost=R.OrderCost;
        for(int K=0;K<O.TagCount;K++){
            const int A=O.Tagged[K];
            Out.Terms[A]=S.Q[A]*O.Tags.Q[A]*Weights[A]/(Scale*Scale);
        }
    };
    V.HasPick=true;
    Fill(Ranked[Retained?Held:Best],V.Pick);
    const int Runner=Retained?Best:Second;
    V.HasRunnerUp=Runner>=0;
    if(V.HasRunnerUp){
        Fill(Ranked[Runner],V.RunnerUp);
        V.Margin=V.Pick.Score-V.RunnerUp.Score;
    }
    V.Reason=!V.HasRunnerUp?ESoulReason::OnlyOption:Retained?ESoulReason::Commitment:V.Margin==0?ESoulReason::Tie:ESoulReason::Utility;
    return V;
}
const FSoulPolicy& FSoulPolicy::Shared()
{
    static const FSoulPolicy Policy=[]{
        FSoulPolicy P;
        FString Contract,Axes,Error;
        if(!ReadText(TEXT("soul-policy-v1.json"),Contract,Error)||!ReadText(TEXT("axes.json"),Axes,Error)||!P.Load(Contract,Axes,Error))
        {UE_LOG(LogTemp,Error,TEXT("SoulSketcher contract unavailable: %s"),*Error);P.Scale=1000;}
        return P;
    }();
    return Policy;
}
}
