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
    int Run=0,Outcome=-1,Deaths=0,Kept=0,Twisted=0,Broken=0,False=0,Redirected=0,Raids=0;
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
        Matches=S.Matches();Outcome=S.Trace(Chain);False=S.FalseBeliefs;Redirected=S.Redirected;Raids=S.Raids;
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
        for(auto& E:H.Beats){Connected+=E.Mattered;Visible+=E.Mattered&&E.Open;Acted+=E.False;}
        Raids+=H.Raids;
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
// The menu is the union of legal options. Probe complete answer menus and the
// subsets that arise from different prerequisites, holdings and opportunities.
bool Survey(FAutomationTestBase& Test,FFolkStory& S)
{
    auto& B=S.Book;
    const int Trials=B.Law(TEXT("choiceTrials")),Scale=B.Policy.Scale;
    FRandomStream Dice(S.Map.Villages[0].Key);
    int A=0;
    auto Old=S.Folk(A).Soul;
    bool Ok=true;
    for(auto& Menu:B.Policy.Situations){
        if(!Menu.Id.StartsWith(TEXT("story-")))continue;
        TMap<FString,int> Hits;
        for(auto& O:Menu.Options)Hits.Add(B.Policy.Options[O.Option].Id.RightChop(6),0);
        for(int Trial=0;Trial<Trials;Trial++){
            for(auto& Q:S.Folk(A).Soul.Q)Q=int16(Dice.RandRange(-Scale,Scale));
            const int Regard=Dice.RandRange(-B.Law(TEXT("regardWorthQ")),B.Law(TEXT("regardWorthQ")));
            const bool Paid=Dice.RandRange(0,1)!=0,Held=Dice.RandRange(0,1)!=0;
            int One=Dice.RandRange(0,Menu.Options.Num()-2);
            TArray<TPair<FString,int>> Options;
            for(int I=0;I<Menu.Options.Num();I++){
                FString K=B.Policy.Options[Menu.Options[I].Option].Id.RightChop(6);
                if(Menu.Id==TEXT("story-practical")&&I!=One&&K!=TEXT("wait"))continue;
                if(Menu.Id==TEXT("story-desire")&&I!=One&&K!=TEXT("content"))continue;
                if((K==TEXT("abduct")&&Held)||(K==TEXT("expose")&&!Held)||(K==TEXT("pay")&&!Paid)||(K==TEXT("price")&&Paid))continue;
                int Q=0;
                if(K==TEXT("accept")||K==TEXT("obey")||K==TEXT("ask")||K==TEXT("tell")||K==TEXT("finish")||K==TEXT("aid-raid"))Q=Regard;
                if(K==TEXT("refuse")||K==TEXT("lie")||K==TEXT("withhold")||K==TEXT("threaten")||K==TEXT("abduct")||K==TEXT("keep")||K==TEXT("bind")||K==TEXT("infuse")||K==TEXT("spoil"))Q=-Regard;
                if(K==TEXT("agree"))Q=B.Law(TEXT("needWorthQ"))-B.Law(TEXT("priceWorthQ"))*B.Law(TEXT("priceCoins"))/Dice.RandRange(B.Law(TEXT("priceCoins")),B.Law(TEXT("richCoins")));
                if((K==TEXT("accept")||K==TEXT("obey"))&&Paid)Q+=B.Law(TEXT("payWorthQ"));
                if(K==TEXT("accept")&&Held)Q+=B.Law(TEXT("holdWorthQ"));
                Options.Add({K,Q});
            }
            int Sway=Menu.Id==TEXT("story-answer")||Menu.Id==TEXT("story-offer")||Menu.Id==TEXT("story-assent")?S.Sway(A):0;
            auto Verdict=S.Pick(A,Options,TEXT("need"),Sway);
            if(!Verdict.HasPick)return false;
            Hits[S.Verb(Verdict)]++;
        }
        for(auto& P:Hits){
            double Rate=double(P.Value)/Trials;
            UE_LOG(LogTemp,Display,TEXT("Story option %s %s %.6f"),*Menu.Id,*P.Key,Rate);
            Ok&=Test.TestTrue(Menu.Id+TEXT(" ")+P.Key+TEXT(" can win and lose"),Rate*1.e6>B.Law(TEXT("floorPerMillion"))&&Rate*1.e6<B.Law(TEXT("ceilingPerMillion")));
        }
    }
    S.Folk(A).Soul=Old;return Ok;
}
// A household on an island, no ailment, artisan, artifact or seat.
bool Household(FAutomationTestBase& Test,const AGenesis& World,const FFolkRules& Rules)
{
    const FString Source=TEXT(R"JSON({"id":"island","label":"The orchard","days":12,"runs":1,
        "villages":[{"id":"cove","granary":90}],"cast":[
        {"id":"guest","label":"Guest","village":"cove","adult":true,"purse":0,"soulQ":{"spirit":-1000,"bold":950}},
        {"id":"host","label":"Host","village":"cove","adult":true,"purse":35,"regard":{"guest":500}}],
        "knows":[{"who":["guest"],"fact":"rich:host"}],"things":[],"seats":[],"places":[],
        "outcomes":[{"id":"work","label":"Work","all":["did:host:hired:guest"]},{"id":"quiet","label":"Quiet","all":[]}],"variants":[]})JSON");
    FStoryBook B;
    if(!B.Load(Rules,TEXT("island.json"),Source)){Test.AddError(B.Error);return false;}
    FFolkMap M;
    if(!M.Found(World,1,B.Law(TEXT("members")),B.Law(TEXT("salt"))))return false;
    bool Worked=false;
    for(int I=0;I<B.Law(TEXT("members"));I++){
        FHistory H;H.Live(M,B,I);
        if(!H.Valid)return false;
        if(!H.Outcome&&!H.Chain.IsEmpty()){Worked=true;break;}
    }
    return Test.TestTrue(TEXT("An unrelated household can earn coin through an agreed job"),Worked);
}
void Regressions(FAutomationTestBase& Test,const FFolkMap& Fresh,const FStoryBook& B)
{
    FString Error;
    FFolkMap M=Fresh;FFolkStory S(M,B);
    if(!S.Cast(Error)){Test.AddError(Error);return;}
    for(int I=0;I<B.Cast.Num();I++){
        FString Kin;
        if(B.Cast[I]->TryGetStringField(TEXT("twin"),Kin)){
            int J=S.Role(Kin);auto& F=S.Folk(I);auto& G=S.Folk(J);
            Test.TestTrue(TEXT("Twin kin, birth and adulthood"),I!=J&&F.Father&&F.Father==G.Father&&F.Life.Parent&&F.Life.Parent==G.Life.Parent&&
                F.Life.Born==G.Life.Born&&M.Adult(F)&&M.Adult(G)&&S.Village(I).Known(F.Father)&&S.Village(I).Known(F.Life.Parent));
            Test.TestTrue(TEXT("Sibling regard with a live hint"),M.BaseRegard(S.Village(I),F,G.Life.Id,S.People[J].Slot)==M.Catalogue().Ties.Base[int(ETieKin::Sibling)]);
            Test.TestTrue(TEXT("Opening affection reaches the rescue threshold"),S.Regard(I,J)>=B.Law(TEXT("trustQ")));
        }
        if(S.People[I].Wear.Num()){
            FString K=S.People[I].Wear.CreateConstIterator()->Key;
            int Slot=S.People[I].Slot;
            auto& V=S.Village(I);
            uint8 Part=V.MarksOf(S.People[I].Id)[0].Part;
            auto Natural=[&](){M.Hurt(V,Slot,{0,0,Part,EMark::Wear,64},EDeath::Wear);};
            Natural();S.Tag(I,K,I,false,-1);
            Test.TestTrue(TEXT("Removing early story wear leaves natural wear"),V.MarksOf(S.People[I].Id)[0].Severity==64&&M.Valid());
            S.Tag(I,K,I,true,-1);S.Tag(I,K,I,false,-1);
            Test.TestTrue(TEXT("Removing late story wear leaves natural wear"),V.MarksOf(S.People[I].Id)[0].Severity==64&&M.Valid());
            S.Tag(I,K,I,true,-1);
        }
    }
    for(auto& T:B.Tags)if(T.Value->HasField(TEXT("master"))||T.Value->HasField(TEXT("pushQ"))){
        if(S.People.Num()<2||S.People[0].Tags.Contains(T.Key))continue;
        const FSoul Before=S.Folk(0).Soul,Born=S.Folk(0).Born;
        S.Tag(0,T.Key,1,true,-1);auto During=S.Mind(0);S.Tag(0,T.Key,1,false,-1);auto After=S.Mind(0);
        Test.TestTrue(TEXT("Temporary control leaves both stored souls alone"),FMemory::Memcmp(&During,&Before,sizeof(FSoul))&&
            !FMemory::Memcmp(&After,&Before,sizeof(FSoul))&&!FMemory::Memcmp(&S.Folk(0).Born,&Born,sizeof(FSoul)));
    }
    // A refusal leaves both real stores alone. No holder can compel assent.
    if(B.Seats.Num()&&B.Cast.Num()>1){
        bool Refused=false;
        for(int I=0;I<B.Law(TEXT("members"))&&!Refused;I++){
            FFolkMap Trial=Fresh;FFolkStory R(Trial,B);
            for(auto& V:Trial.Villages)V.Key+=uint32(I)*0x85ebca6bu;
            if(!R.Cast(Error)){Test.AddError(Error);return;}
            TArray<double> Grain;
            for(auto& V:Trial.Villages)Grain.Add(V.Granary);
            for(int J=0;J<R.People.Num();J++){
                R.Folk(J).Soul[ESoulAxis::Law]=-1000;
                R.Folk(J).Soul[ESoulAxis::Auth]=-1000;
            }
            Trial.Day=1;R.Rule();
            if(!R.Beats.IsEmpty()&&R.Beats.Last().Verb==TEXT("object")){
                Refused=true;
                for(int J=0;J<Grain.Num();J++)Test.TestEqual(TEXT("Refusal transfers no grain"),Trial.Villages[J].Granary,Grain[J]);
            }
        }
        Test.TestTrue(TEXT("A subject can refuse a ruling"),Refused);
    }
    if(S.People.Num()>=2){
        // A competent worker does not vanish from the planning graph when a death goes unseen.
        for(int A=0;A<S.People.Num();A++)for(auto& Way:B.Ways){
            TArray<FString> Needs;Way.Value->TryGetStringArrayField(TEXT("needs"),Needs);
            if(!Needs.Num()||!Needs[0].StartsWith(TEXT("craft:")))continue;
            FStoryWant Want{Way.Key,TEXT("serve"),A};auto Need=S.Need(A,Want);
            if(Need.Kind!=TEXT("hire"))continue;
            int Worker=Need.Other;auto Slot=S.People[Worker].Slot;
            S.People[Worker].Slot=-1;
            Test.TestEqual(TEXT("Unseen loss does not erase a lead"),S.Need(A,Want).Other,Worker);
            S.Learn(A,TEXT("dead:")+S.Id(Worker));
            Test.TestNotEqual(TEXT("News changes the plan"),S.Need(A,Want).Other,Worker);
            S.People[Worker].Slot=Slot;S.People[A].Beliefs.Remove(TEXT("dead:")+S.Id(Worker));
        }
        auto Start=S.Streams;
        auto V=S.Pick(0,{{TEXT("accept"),0},{TEXT("refuse"),0}},TEXT("regard"),0);
        S.Streams=Start;
        auto W=S.Pick(0,{{TEXT("accept"),0},{TEXT("refuse"),0}},TEXT("regard"),B.Law(TEXT("pressureQ")));
        auto Worth=[&](const FSoulVerdict& Pick,const FString& K){return B.Policy.Options[Pick.Pick.Option].Id==TEXT("story-")+K?Pick.Pick.Worth:Pick.RunnerUp.Worth;};
        Test.TestTrue(TEXT("Persuasion changes only the eligible answer"),Worth(W,TEXT("accept"))>Worth(V,TEXT("accept"))&&Worth(W,TEXT("refuse"))==Worth(V,TEXT("refuse")));
    }
    // Exercise the authored predicates with contradictory evidence, independent of the role names.
    for(int I=0;I<B.Outcomes.Num();I++){
        TArray<FString> All;B.Outcomes[I]->TryGetStringArrayField(TEXT("all"),All);
        for(auto F:All){
            TArray<FString> X;F.ParseIntoArray(X,TEXT(":"));
            if(X.Num()!=4||X[0]!=TEXT("did"))continue;
            FFolkMap Trial=Fresh;FFolkStory Case(Trial,B);
            if(!Case.Cast(Error)){Test.AddError(Error);return;}
            int A=Case.Role(X[1]),Other=Case.Role(X[3]);
            if(X[2]==TEXT("raid")||X[2]==TEXT("withhold")){
                if(X[2]==TEXT("raid"))for(auto& Item:Case.Items)Case.Give(A,Item.Key,-1);
                for(auto& K:All)if(K.StartsWith(TEXT("dead:"))){
                    int L=Case.Role(K.RightChop(5));
                    Case.Folk(L).Life.Lean=FolkLaw.StarveDays-1;
                    Case.Folk(L).Food=0;Case.Village(L).Granary=0;
                    bool Grieved=false;
                    Trial.Threads=1;
                    Trial.Happened=[&](const FSettlement&,ETieEvent E,int,int,int Detail){
                        if(E==ETieEvent::Bereaved&&Detail==int(EMindKin::Sibling))Grieved=true;
                    };
                    Trial.Advance(1);Case.Locate();Case.Death(L,false);
                    Test.TestTrue(TEXT("Hunger is a ledger interruption"),Case.True(K)&&Case.Interrupted>=0&&
                        Case.Village(L).Buried(Case.People[L].Id)->Cause==uint8(EDeath::Starved)&&Trial.Valid());
                    for(auto& R:B.Cast){
                        FString OtherKin;
                        if(R->TryGetStringField(TEXT("twin"),OtherKin)&&OtherKin==Case.Id(L))Test.TestTrue(TEXT("Siblings grieve"),Grieved);
                    }
                    if(X[2]==TEXT("raid"))Test.TestFalse(TEXT("Possession is not a retrieval"),Case.Matches().Contains(I));
                    else{
                        Case.Beat(A,X[2],Other,{},-1);
                        Test.TestTrue(TEXT("The withheld information is still missing"),Case.Matches().Contains(I));
                        for(auto F2:All)if(F2.RemoveFromStart(TEXT("!knows:")+X[3]+TEXT(":")))Case.Learn(Other,F2,true,A);
                        Test.TestFalse(TEXT("Later disclosure ends secrecy"),Case.Matches().Contains(I));
                    }
                }
            }
            if(X[2]==TEXT("oust")){
                for(auto& Chair:B.Seats)if(Case.True(TEXT("shared:")+Chair.Key)){
                    FString K;
                    for(auto& T:Case.People[Other].Tags)if(Case.People[Other].Wear.Contains(T.Key)){K=T.Key;break;}
                    if(K.IsEmpty())continue;
                    Case.Tag(Other,K,Other,false,-1);Case.Beat(Other,TEXT("cure"),Other,K,-1);
                    auto Before=Case.Matches();Case.Beat(A,TEXT("oust"),Other,Chair.Key,-1);
                    auto After=Case.Matches();
                    Test.TestTrue(TEXT("Expulsion ranks before recovery and both match"),After[0]==I&&Before[0]!=I&&After.Contains(Before[0]));
                }
            }
        }
    }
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
            if(H.Outcome<Book.Outcomes.Num()-1&&(H.Chain.IsEmpty()||!Book.Wants.ContainsByPredicate([&](auto& W){return Get(W,TEXT("id"))==H.Beats[H.Chain[0]].Verb;})))NoRoot++;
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
        if(Book.Outcomes.Num()>1)Test.TestEqual(Key+TEXT(" all story endings trace back to a want"),NoRoot,0);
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
    if(!World->InSystem)World->OpenSystem();
    // Landing publishes a range. A later approach test must see its own fresh survey.
    auto SavedRanges=MoveTemp(World->Ranges);
    ON_SCOPE_EXIT{
        World->OpenSystem();World->Ranges=MoveTemp(SavedRanges);
        World->LiveRanges=Was;World->Director=Directed;
    };
    World->LiveRanges=false;
    World->SetDay(0,true);World->CloseSystem(2);
    const auto& R=FFolkRules::Shared();
    if(!TestTrue(R.Error,R.Valid))return false;
    if(!Household(*this,*World,R))return false;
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
        int Span=int(B.Sheet->GetNumberField(TEXT("days")));
        for(int Day=0;Day<Span;Day++)Single.Advance();
        Many.Advance(Span);
        TestTrue(TEXT("No story, same bytes"),StoryBytes(One)==StoryBytes(Many));
        One=Fresh;Many=Fresh;One.Threads=1;
        if(!Single.Cast(Error)||!All.Cast(Error)){AddError(TEXT("Casting failed ")+Error);return false;}
        for(int A=0;A<Single.People.Num();A++)for(auto& W:Single.Wants(A))
            TestFalse(TEXT("A want leads to a need"),Single.Need(A,W).Kind.IsEmpty());
        for(int D=0;D<Span;D++){Single.Advance();All.Advance();}
        TestTrue(TEXT("Same history on one and all workers"),Single.Beats==All.Beats&&One.Valid()&&Many.Valid()&&StoryBytes(One)==StoryBytes(Many));
        // Same founding, seed and elapsed days on one worker and the normal worker pool.
        for(int Threads:{1,0}){
            double Ordinary=0,Story=0;
            int Days=int(B.Sheet->GetNumberField(TEXT("days")));
            const int Repeats=B.Law(TEXT("timingRuns"));
            for(int I=0;I<Repeats;I++){
                FFolkMap Plain=Fresh,Lived=Fresh;Plain.Threads=Lived.Threads=Threads;
                FFolkStory Run(Lived,B);if(!Run.Cast(Error))return false;
                double T=FPlatformTime::Seconds();
                for(int Day=0;Day<Days;Day++)Plain.Advance(Plain.Day+1);
                Ordinary+=FPlatformTime::Seconds()-T;T=FPlatformTime::Seconds();
                for(int Day=0;Day<Days;Day++)Run.Advance();
                Story+=FPlatformTime::Seconds()-T;
                TestTrue(TEXT("Timed run conserved residents"),Plain.Valid()&&Lived.Valid());
            }
            const double Unit=1000./(Repeats*Days);
            UE_LOG(LogTemp,Display,TEXT("Story timings workers=%s residents=%d fixed=%d cast=%d sidecar=%d plain_ms=%.5f lived_ms=%.5f delta_us_per_cast=%.4f"),
                Threads?TEXT("one"):TEXT("pool"),Fresh.Living(),int(sizeof(FFolk)),B.Cast.Num(),int(sizeof(FStoryPerson)),Ordinary*Unit,Story*Unit,
                (Story-Ordinary)*Unit*1000./B.Cast.Num());
        }
        Regressions(*this,Fresh,B);
        if(Loaded==1){
            FFolkMap Probe=Fresh;FFolkStory Options(Probe,B);
            if(!Options.Cast(Error))return false;
            Survey(*this,Options);
        }
        if(!Study(*this,B,Fresh,File,Text))return false;
        for(auto V:B.Variants){
            FStoryBook Variant;
            if(!Variant.Load(R,File,Text,V->GetStringField(TEXT("id")))){AddError(Variant.Error);return false;}
            FFolkMap Copy=Fresh;FFolkStory Run(Copy,Variant);
            if(!Run.Cast(Error)){AddError(Error);return false;}
            for(auto& X:Run.Items)if(X.Value.Owner>=0){
                int Owner=X.Value.Owner;
                for(auto& P:Variant.Places)TestFalse(TEXT("An item in hand overrides old news"),Run.Believes(Owner,TEXT("at:")+X.Key+TEXT(":")+P.Key));
            }
        }
    }
    return TestTrue(TEXT("At least one sheet"),Loaded>0);
}
#endif
