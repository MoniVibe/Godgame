#include "FolkStory.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "Async/ParallelFor.h"
#include "Serialization/JsonSerializer.h"

namespace
{
using namespace Biosphere;
TArray<uint8> StoryBytes(FFolkMap& M){TArray<uint8> Bytes;FMemoryWriter W(Bytes);M.Write(W);return Bytes;}
using FObj=TSharedPtr<FJsonObject>;
using FList=TArray<TSharedPtr<FJsonValue>>;
FObj Row(FList& Rows){auto O=MakeShared<FJsonObject>();Rows.Add(MakeShared<FJsonValueObject>(O));return O;}
void Words(FList& Rows,const FString& S){Rows.Add(MakeShared<FJsonValueString>(S));}
FString Get(const FObj& O,const TCHAR* Field){return O->GetStringField(Field);}
struct FHistory
{
    int Run=0,Outcome=-1,Deaths=0,Kept=0,Twisted=0,Broken=0,False=0,Redirected=0;
    TArray<int> Matches,Chain;
    TArray<FStoryBeat> Beats;
    TArray<FString> Names,Souls,Ends;
    TSet<FString> Choices;
    FString Line,Error;
    bool Valid=false;
    void Live(const FFolkMap& Fresh,const FStoryBook& B,int Index){
        FFolkMap M=Fresh;M.Threads=1;Run=Index;
        for(auto& V:M.Villages)V.Key+=uint32(Index)*0x85ebca6bu;
        FFolkStory S(M,B);
        if(!S.Cast(Error))return;
        int Before=M.Living(),Born=0,Dead=0;
        for(int D=0;D<int(B.Sheet->GetNumberField(TEXT("days")));D++)S.Advance();
        for(auto& V:M.Villages){Born+=V.Births;Dead+=V.Dead.Num();}
        Matches=S.Matches();Outcome=S.Trace(Chain);False=S.FalseBeliefs;Redirected=S.Redirected;
        for(auto& P:S.People){
            Names.Add(P.Name);Souls.Add(P.Soul);
            FString End=P.Alive()?TEXT("Alive"):TEXT("Dead");
            if(!P.Alive())Deaths++;
            else{
                if(P.Captor>=0)End+=TEXT(", captive");
                for(auto& T:P.Tags)End+=TEXT(", ")+B.Label(T.Key);
                for(auto& I:S.Items)if(I.Value.Owner==Ends.Num())End+=TEXT(", holding ")+B.Label(I.Key);
                End+=FString::Printf(TEXT(", %d coins"),P.Coins);
            }
            Ends.Add(End);
        }
        for(auto& D:S.Deals){Kept+=D.End==TEXT("kept");Twisted+=D.End==TEXT("twisted");Broken+=D.End==TEXT("broken");}
        Beats=MoveTemp(S.Beats);
        Valid=M.Valid()&&Before+Born-Dead==M.Living();
        for(int I:Chain){
            auto& E=Beats[I];
            if(!Line.IsEmpty())Line+=TEXT(" ");
            Line+=B.Roles[E.Actor]+TEXT(":")+E.Verb;
        }
        // Lift is incidence per run. Never explain a result by counting the defining act itself.
        const int Stop=Chain.IsEmpty()?Beats.Num():Chain.Last();
        for(int I=0;I<Beats.Num();I++){
            auto& E=Beats[I];
            if(E.Cause>=I||E.Cause< -1)Valid=false;
            for(int Why:E.Also)if(Why<0||Why>=I)Valid=false;
            if(I<Stop&&E.Choice)Choices.Add(B.Roles[E.Actor]+TEXT(":")+E.Verb);
        }
    }
    void Sample(FObj O,const FStoryBook& B,const FString& OutcomeId) const{
        O->SetNumberField(TEXT("run"),Run);O->SetStringField(TEXT("outcome"),OutcomeId);
        FList People,Events;
        for(int A=0;A<Names.Num();A++){
            auto P=Row(People);P->SetStringField(TEXT("role"),B.Roles[A]);
            P->SetStringField(TEXT("name"),Names[A]);P->SetStringField(TEXT("soul"),Souls[A]);P->SetStringField(TEXT("end"),Ends[A]);
        }
        for(int I=0;I<Beats.Num();I++){
            auto& E=Beats[I];auto P=Row(Events);
            P->SetNumberField(TEXT("n"),I);P->SetNumberField(TEXT("day"),E.Day);
            P->SetStringField(TEXT("role"),B.Roles[E.Actor]);P->SetStringField(TEXT("who"),Names[E.Actor]);
            P->SetStringField(TEXT("option"),E.Verb);P->SetStringField(TEXT("text"),E.Text);
            P->SetStringField(TEXT("axis"),E.Axis);P->SetStringField(TEXT("pole"),E.Pole);
            P->SetNumberField(TEXT("margin"),E.Margin);P->SetNumberField(TEXT("cause"),E.Cause);
            FList Also;for(int N:E.Also)Also.Add(MakeShared<FJsonValueNumber>(N));
            P->SetArrayField(TEXT("also"),Also);P->SetBoolField(TEXT("open"),E.Open);
            P->SetBoolField(TEXT("false"),E.False);P->SetBoolField(TEXT("mattered"),E.Mattered);
        }
        O->SetArrayField(TEXT("people"),People);O->SetArrayField(TEXT("beats"),Events);
    }
};
struct FCounts
{
    int Total=0,Connected=0,Visible=0,False=0,Acted=0,Kept=0,Twisted=0,Broken=0,Deaths=0,Raids=0,Redirected=0;
    TSet<FString> Lines;
    TMap<FString,int> All;
    void Add(const FHistory& H){
        Total+=H.Beats.Num();False+=H.False;Kept+=H.Kept;Twisted+=H.Twisted;Broken+=H.Broken;Deaths+=H.Deaths;Redirected+=H.Redirected;
        for(auto& E:H.Beats){Connected+=E.Mattered;Visible+=E.Mattered&&E.Open;Acted+=E.False;Raids+=E.Verb==TEXT("go")||E.Verb==TEXT("send");}
        if(!H.Line.IsEmpty())Lines.Add(H.Line);
        for(auto& K:H.Choices)All.FindOrAdd(K)++;
    }
    FObj Measures() const{
        auto O=MakeShared<FJsonObject>();
        O->SetNumberField(TEXT("beats"),Total);O->SetNumberField(TEXT("connected"),double(Connected)/FMath::Max(1,Total));
        O->SetNumberField(TEXT("falseBeliefs"),False);O->SetNumberField(TEXT("actedOnFalse"),Acted);
        O->SetNumberField(TEXT("dealsKept"),Kept);O->SetNumberField(TEXT("dealsTwisted"),Twisted);O->SetNumberField(TEXT("dealsBroken"),Broken);
        O->SetNumberField(TEXT("deaths"),Deaths);O->SetNumberField(TEXT("raids"),Raids);O->SetNumberField(TEXT("distinctChains"),Lines.Num());
        return O;
    }
};
FString OutcomeName(const FStoryBook& B,int I){return B.Outcomes.IsValidIndex(I)?Get(B.Outcomes[I],TEXT("id")):TEXT("interrupted");}
void Explain(const FStoryBook& B,const TArray<FHistory>& Runs,int Outcome,const FCounts& Counts,FObj O,FList& Samples)
{
    TMap<FString,int> Frequency,Here;
    int Count=0,Best=0,Sample=-1;
    for(auto& H:Runs)if(H.Outcome==Outcome){
        Count++;
        int N=++Frequency.FindOrAdd(H.Line);
        if(N>Best){Best=N;Sample=H.Run;}
        for(auto& K:H.Choices)Here.FindOrAdd(K)++;
    }
    FString Key=OutcomeName(B,Outcome);
    O->SetStringField(TEXT("id"),Key);
    O->SetStringField(TEXT("label"),B.Outcomes.IsValidIndex(Outcome)?Get(B.Outcomes[Outcome],TEXT("label")):TEXT("Interrupted by another death"));
    O->SetNumberField(TEXT("count"),Count);O->SetNumberField(TEXT("chainCount"),Best);O->SetNumberField(TEXT("sampleRun"),Sample);
    FList Why,Chain;
    if(Sample>=0){
        auto& H=Runs[Sample];H.Sample(Row(Samples),B,Key);
        for(int I:H.Chain)Words(Chain,B.Roles[H.Beats[I].Actor]+TEXT(":")+H.Beats[I].Verb);
    }
    if(Count>0&&Count<Runs.Num()){
        struct FDiff {FString K;double In,Out;};
        TArray<FDiff> Diffs;
        for(auto& P:Here){
            double In=double(P.Value)/Count,Out=double(Counts.All[P.Key]-P.Value)/(Runs.Num()-Count);
            if(In>Out)Diffs.Add({P.Key,In,Out});
        }
        Diffs.Sort([](auto& L,auto& R){double D=L.In-L.Out-(R.In-R.Out);return D?D>0:L.K<R.K;});
        for(auto& Diff:Diffs){
            if(Why.Num()>=B.Law(TEXT("whyCount")))break;
            FString Role,Verb;Diff.K.Split(TEXT(":"),&Role,&Verb);
            const FStoryBeat* Example=nullptr;
            for(auto& H:Runs)if(H.Outcome==Outcome&&H.Choices.Contains(Diff.K)){
                for(auto& E:H.Beats)if(E.Choice&&B.Roles[E.Actor]==Role&&E.Verb==Verb){Example=&E;break;}
                if(Example&&!Example->Axis.IsEmpty())break;
            }
            auto W=Row(Why);W->SetStringField(TEXT("role"),Role);W->SetStringField(TEXT("option"),Verb);
            W->SetStringField(TEXT("text"),Example->Text);W->SetStringField(TEXT("axis"),Example->Axis);W->SetStringField(TEXT("pole"),Example->Pole);
            W->SetNumberField(TEXT("here"),Diff.In);W->SetNumberField(TEXT("elsewhere"),Diff.Out);W->SetNumberField(TEXT("lift"),Diff.In-Diff.Out);
        }
    }
    O->SetArrayField(TEXT("why"),Why);O->SetArrayField(TEXT("chain"),Chain);
}
bool Study(FAutomationTestBase& Test,const FStoryBook& B,const FFolkMap& Fresh,const FString& File,const FString& Text)
{
    FString Filter;FParse::Value(FCommandLine::Get(),TEXT("StoryVariant="),Filter);
    int Runs=int(B.Sheet->GetNumberField(TEXT("runs")));
    FParse::Value(FCommandLine::Get(),TEXT("StoryRuns="),Runs);
    if(Runs<=0||Runs>10000)return Test.TestTrue(TEXT("StoryRuns outside 1..10000"),false);
    auto Root=MakeShared<FJsonObject>();
    const FString Id=Get(B.Sheet,TEXT("id"));
    if(Id!=FPaths::GetBaseFilename(File))return Test.TestTrue(File+TEXT(": root: id: must match filename"),false);
    Root->SetStringField(TEXT("schemaKind"),TEXT("GodgameStoryLabV1"));Root->SetStringField(TEXT("sheet"),Id);
    Root->SetStringField(TEXT("label"),Get(B.Sheet,TEXT("label")));Root->SetNumberField(TEXT("days"),B.Sheet->GetNumberField(TEXT("days")));
    Root->SetNumberField(TEXT("runs"),Runs);
    FList Cast,Variants;
    for(auto& P:B.Cast){
        auto O=Row(Cast);O->SetStringField(TEXT("role"),Get(P,TEXT("id")));O->SetStringField(TEXT("label"),Get(P,TEXT("label")));
    }
    Root->SetArrayField(TEXT("cast"),Cast);
    TArray<FHistory> Baseline;
    const double T0=FPlatformTime::Seconds();
    for(int V=-1;V<B.Variants.Num();V++){
        FString Key=V<0?TEXT("as-written"):Get(B.Variants[V],TEXT("id"));
        if(!Filter.IsEmpty()&&Filter!=Key)continue;
        FStoryBook Changed;
        if(V>=0&&!Changed.Load(Fresh.Catalogue(),File,Text,Key)){Test.AddError(Changed.Error);return false;}
        const FStoryBook& Book=V<0?B:Changed;
        auto O=Row(Variants);O->SetStringField(TEXT("id"),Key);
        O->SetStringField(TEXT("label"),V<0?TEXT("As written"):Get(B.Variants[V],TEXT("label")));
        O->SetObjectField(TEXT("set"),V<0?FObj(MakeShared<FJsonObject>()):B.Variants[V]->GetObjectField(TEXT("set")));
        const double Start=FPlatformTime::Seconds();
        TArray<FHistory> Set;Set.SetNum(Runs);
        ParallelFor(Runs,[&](int I){Set[I].Live(Fresh,Book,I);});
        double Seconds=FPlatformTime::Seconds()-Start;
        FCounts Counts;
        int NoRoot=0;
        FString First;
        for(auto& H:Set){
            if(!H.Valid){Test.AddError(FString::Printf(TEXT("%s %d invalid: %s"),*Key,H.Run,*H.Error));return false;}
            Counts.Add(H);
            FString All;
            for(int M:H.Matches)All+=OutcomeName(Book,M)+TEXT(" ");
            UE_LOG(LogTemp,Display,TEXT("Story matches %s %d %s"),*Key,H.Run,*All);
            if(H.Outcome!=Book.Outcomes.Num()&&(H.Chain.IsEmpty()||!Book.Wants.ContainsByPredicate([&](auto& W){return Get(W,TEXT("id"))==H.Beats[H.Chain[0]].Verb;})))NoRoot++;
            if(!Baseline.IsEmpty()&&First.IsEmpty()){
                auto& Old=Baseline[H.Run].Beats;
                for(int I=0;I<FMath::Min(Old.Num(),H.Beats.Num());I++){
                    auto& E=H.Beats[I];
                    if(E.Verb!=Old[I].Verb||E.Actor!=Old[I].Actor||E.Other!=Old[I].Other){
                        First=FString::Printf(TEXT("run %d d%d %s -> %s"),H.Run,E.Day,*Old[I].Text,*E.Text);break;
                    }
                }
            }
        }
        FList Outcomes,Samples;
        FString Summary;
        for(int I=0;I<=Book.Outcomes.Num();I++){
            auto Out=Row(Outcomes);Explain(Book,Set,I,Counts,Out,Samples);
            Summary+=FString::Printf(TEXT(" %s=%d"),*OutcomeName(Book,I),int(Out->GetNumberField(TEXT("count"))));
        }
        O->SetArrayField(TEXT("outcomes"),Outcomes);O->SetArrayField(TEXT("samples"),Samples);O->SetObjectField(TEXT("measures"),Counts.Measures());
        UE_LOG(LogTemp,Display,TEXT("Story lab %s %.3fs %d runs %d beats connected=%d open=%d actedFalse=%d redirected=%d noRoot=%d%s first=%s"),
            *Key,Seconds,Runs,Counts.Total,Counts.Connected,Counts.Visible,Counts.Acted,Counts.Redirected,NoRoot,*Summary,*First);
        if(V<0)Baseline=MoveTemp(Set);
    }
    if(!Variants.Num()){Test.AddError(TEXT("No such variant ")+Filter);return false;}
    Root->SetArrayField(TEXT("variants"),Variants);Root->SetNumberField(TEXT("seconds"),FPlatformTime::Seconds()-T0);
    const FString Folder=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Lab/Story"));
    IFileManager::Get().MakeDirectory(*Folder,true);
    FString Json;
    if(!FJsonSerializer::Serialize(FObj(Root).ToSharedRef(),TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json))||
        !FFileHelper::SaveStringToFile(Json,*(Folder/(Id+TEXT(".json"))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)){
        Test.AddError(TEXT("Cannot write story lab result ")+Id);return false;
    }
    return true;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkStoryCheck,"Godgame.Genesis.StoryLab",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkStoryCheck::RunTest(const FString& Params)
{
    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!World)return false;
    const bool Directed=World->Director,Was=World->LiveRanges;
    World->Director=true;
    ON_SCOPE_EXIT{World->LiveRanges=Was;World->OpenSystem();World->Director=Directed;};
    if(!World->InSystem)World->OpenSystem();
    World->SetDay(0,true);World->CloseSystem(2);
    const auto& R=FFolkRules::Shared();
    if(!TestTrue(R.Error,R.Valid))return false;
    FString Filter;FParse::Value(FCommandLine::Get(),TEXT("StorySheet="),Filter);
    TArray<FString> Files;
    IFileManager::Get().FindFiles(Files,*(FStoryBook::Folder()/TEXT("*.json")),true,false);
    Files.Sort();int Loaded=0;
    for(auto File:Files){
        if(File==TEXT("story-choices.json")||File==TEXT("story-rules.json")||(!Filter.IsEmpty()&&FPaths::GetBaseFilename(File)!=Filter))continue;
        FString Text,Error;
        if(!FFileHelper::LoadFileToString(Text,*(FStoryBook::Folder()/File)))return false;
        FStoryBook B;
        if(!B.Load(R,File,Text)){AddError(B.Error);return false;}
        Loaded++;
        FStoryBook Bad;
        auto Invalid=Text;Invalid.InsertAt(Invalid.Find(TEXT("{"))+1,TEXT("\"laterDay\":9,"));
        TestTrue(TEXT("Reject unknown fields"),!Bad.Load(R,File,Invalid)&&Bad.Error.Contains(TEXT("laterDay")));
        FFolkMap Fresh;
        const int N=B.Villages.Num();
        if(!Fresh.Found(*World,N,B.Law(TEXT("members")),B.Law(TEXT("salt")),nullptr,N)||!Fresh.Valid())return false;
        FFolkMap One=Fresh,Many=Fresh;One.Threads=1;
        FFolkStory Single(One,B),All(Many,B);
        Single.Advance();Many.Advance(1);
        TestTrue(TEXT("No story, same bytes"),StoryBytes(One)==StoryBytes(Many));
        One=Fresh;Many=Fresh;One.Threads=1;
        if(!Single.Cast(Error)||!All.Cast(Error)){AddError(TEXT("Casting failed ")+Error);return false;}
        for(int A=0;A<Single.People.Num();A++)for(auto& W:Single.Wants(A))
            TestFalse(TEXT("A want leads to a need"),Single.Need(A,W).Kind.IsEmpty());
        for(int D=0;D<int(B.Sheet->GetNumberField(TEXT("days")));D++){Single.Advance();All.Advance();}
        TestTrue(TEXT("Same history on one and all workers"),Single.Beats==All.Beats&&One.Valid()&&Many.Valid()&&StoryBytes(One)==StoryBytes(Many));
        if(!Study(*this,B,Fresh,File,Text))return false;
        for(auto V:B.Variants){
            FStoryBook Variant;
            if(!Variant.Load(R,File,Text,V->GetStringField(TEXT("id")))){AddError(Variant.Error);return false;}
            FFolkMap Copy=Fresh;FFolkStory Run(Copy,Variant);
            if(!Run.Cast(Error)){AddError(Error);return false;}
        }
    }
    return TestTrue(TEXT("At least one sheet"),Loaded>0);
}
#endif
