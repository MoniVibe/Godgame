#include "Folk.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Async/TaskGraphInterfaces.h"
#include "HAL/PlatformTime.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/MemoryReader.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

// Two villages on a land and what their people make of their gods (FolkGods.cpp): who moves, who turns, what is told, and
// that nobody is made or lost on the way. Every run starts from the same founding, so a difference is the god's doing.
namespace
{
using namespace Biosphere;
TArray<uint8> GodBytes(FFolkMap& M){TArray<uint8> Out;FMemoryWriter W(Out);M.Write(W);return Out;}
struct FGodRun
{
    int Moved[2]{},Turned=0,Heard=0,Told=0,Lean[2]{},Living[2]{},Deeds=0;
    double Rush=0; // the largest share of a village that left it on one day
    bool Valid=true;
};
FGodRun Live(FFolkMap& M,int Days,TFunctionRef<void(FFolkMap&,int)> Hand)
{
    const auto& R=M.Catalogue();
    FGodRun Out;
    TArray<int32> Gods;for(const auto& V:M.Villages)Gods.Add(V.God);
    int Last=-1;
    for(int D=0;D<Days;D++){
        Hand(M,D);
        TArray<TPair<int,int>> Was;for(const auto& V:M.Villages)Was.Add({V.Living,V.Departures});
        M.Advance(M.Day+1);
        for(int I=0;I<Was.Num();I++)if(Was[I].Key>=60)Out.Rush=FMath::Max(Out.Rush,double(M.Villages[I].Departures-Was[I].Value)/Was[I].Key);
        if(D%10==9)Out.Valid&=M.Valid();
        if(D%30==4)for(int Side=0;Side<2;Side++){
            double Q[8]{};int N=0,Over=0;
            for(int I=Side;I<M.Villages.Num();I+=2){
                const auto& V=M.Villages[I];
                Q[0]+=V.Look.FoodDays;Q[1]+=V.Look.Cover;Q[2]+=V.Look.Beauty;Q[3]+=V.Prayer;
                for(const auto& F:V.Folk)if(F.Alive()&&M.Adult(F)){N++;const int P=M.Pull(V,F);Over+=P>=R.Gods.MoveFrom;Q[4]+=P;
                    Q[5]+=M.StoredToward(V,F,TieTarget(ETieTarget::God,1));Q[6]+=M.StoredToward(V,F,TieTarget(ETieTarget::God,2));Q[7]+=M.Awe(V,F,1)-M.Awe(V,F,2);}
            }
            const double K=M.Villages.Num()/2,A=FMath::Max(1,N);
            UE_LOG(LogTemp,Display,TEXT("Folk gods   day=%d side=%d food_days=%.1f cover=%.2f beauty=%.1f prayer=%.0f pull=%.0f over=%.2f regard=%.0f/%.0f awe_ours_less_theirs=%.0f"),M.Day,Side,Q[0]/K,Q[1]/K,Q[2]/K,Q[3]/K,Q[4]/A,Over/A,Q[5]/A,Q[6]/A,Q[7]/A);
        }
        if(M.Deeds.Num()&&M.Deeds[0].Day!=Last){Last=M.Deeds[0].Day;Out.Deeds+=M.Deeds.Num();}
    }
    const int Good=R.Mind.Memories.IndexOfByPredicate([](const FMemoryRow& X){return X.Id==TEXT("heard-good");}),
        Ill=R.Mind.Memories.IndexOfByPredicate([](const FMemoryRow& X){return X.Id==TEXT("heard-ill");});
    for(int I=0;I<M.Villages.Num();I++){
        const auto& V=M.Villages[I];
        Out.Moved[I&1]+=V.Arrivals;Out.Turned+=V.God!=Gods[I];Out.Living[I&1]+=V.Living;
        for(const auto& X:V.Memories){Out.Heard+=(X.Row==Good||X.Row==Ill)&&X.About==1;Out.Told+=X.Row==R.Gods.Told;}
        for(const auto& F:V.Folk)if(F.Alive()&&M.Adult(F))Out.Lean[I&1]+=M.Lean(V,F,1)>M.Lean(V,F,2);
    }
    Out.Valid&=M.Valid();
    return Out;
}
void Say(const TCHAR* Name,const FGodRun& R)
{
    UE_LOG(LogTemp,Display,TEXT("Folk gods %s to_ours=%d to_theirs=%d turned=%d lean_to_us=%d/%d living=%d/%d heard=%d tellers=%d deeds=%d rush=%.2f valid=%d"),
        Name,R.Moved[0],R.Moved[1],R.Turned,R.Lean[0],R.Lean[1],R.Living[0],R.Living[1],R.Heard,R.Told,R.Deeds,R.Rush,R.Valid);
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkGodsCheck,"Godgame.Genesis.FolkGods",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkGodsCheck::RunTest(const FString& Params)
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
    if(!TestTrue(FString::Printf(TEXT("Folk rules load (%s)"),*R.Error),R.Valid))return false;
    const int Plenty=R.Gift(TEXT("plenty")),Save=R.Gift(TEXT("save")),Meteor=R.Gift(TEXT("meteor-gift")),Kind=R.Gift(TEXT("kindness")),Bereft=R.Gift(TEXT("bereft"));

    constexpr int Pairs=8,Members=100,Span=90;
    FFolkMap Fresh;
    Fresh.Found(*World,Pairs*2,Members,3,nullptr,2);
    // a. Pairs share a site, each under its own god.
    bool Paired=Fresh.Villages.Num()==Pairs*2&&Fresh.Valid();
    for(int I=0;Paired&&I<Fresh.Villages.Num();I++){
        const auto &V=Fresh.Villages[I],&N=Fresh.Villages[I^1];
        Paired=V.Neighbour==(I^1)&&V.God==1+(I&1)&&V.Direction.Equals(N.Direction)&&V.Key!=N.Key;
    }
    if(!TestTrue(TEXT("Villages are founded in pairs on one land, each under its own god"),Paired))return false;
    FFolkMap Single;Single.Found(*World,2,Members,3);
    TestTrue(TEXT("A village alone has no neighbour"),Single.Villages[0].Neighbour==-1&&Single.Villages[1].Neighbour==-1&&Single.Villages[1].God==1);

    // b. What the player's hand changes, from one founding: nothing, love, fear.
    auto Each=[](FFolkMap& M,TFunctionRef<void(int)> Do){for(int I=1;I<M.Villages.Num();I+=2)Do(I);};
    auto One=[](int Village,int Act,int32 Who){FGodAct A;A.Village=Village;A.Act=uint8(Act);A.Amount=1;A.God=1;A.Who=Who;return A;};
    FFolkMap Quiet=Fresh,Loved=Fresh,Feared=Fresh,Told=Fresh,Cruel=Fresh;
    const double T0=FPlatformTime::Seconds();
    const auto None=Live(Quiet,Span,[](FFolkMap&,int){});
    const double Ms=(FPlatformTime::Seconds()-T0)*1000/Span;
    Say(TEXT("quiet"),None);
    // Kindness seen next door, and one in five saved from a fire.
    const auto Love=Live(Loved,Span,[&](FFolkMap& M,int D){
        if(D%6)return;
        Each(M,[&](int I){
            M.Give(I,Kind);
            TArray<int32> Who;const auto& V=M.Villages[I];
            if(!D)for(int S=0;S<V.Folk.Num();S+=5)if(V.Folk[S].Alive()&&M.Adult(V.Folk[S]))Who.Add(V.Folk[S].Life.Id);
            for(const int32 Id:Who)M.Give(One(I,Save,Id));
        });
    });
    Say(TEXT("loved"),Love);
    // The sky falls beside them, and nobody is hurt.
    const auto Fear=Live(Feared,Span,[&](FFolkMap& M,int D){if(D%15==0)Each(M,[&](int I){M.Give(I,Meteor);});});
    Say(TEXT("feared"),Fear);
    // One person saved in each village: does the story reach people who saw nothing?
    const auto Story=Live(Told,Span,[&](FFolkMap& M,int D){
        if(!D)Each(M,[&](int I){for(const auto& F:M.Villages[I].Folk)if(F.Alive()&&M.Adult(F)){M.Give(One(I,Save,F.Life.Id));break;}});
    });
    Say(TEXT("one-saved"),Story);
    // The player kills among their own people: do they leave?
    const auto Hate=Live(Cruel,Span,[&](FFolkMap& M,int D){
        if(!D)for(int I=0;I<M.Villages.Num();I+=2){
            TArray<int32> Who;const auto& V=M.Villages[I];
            for(int S=0;S<V.Folk.Num();S+=4)if(V.Folk[S].Alive())Who.Add(V.Folk[S].Life.Id);
            for(const int32 Id:Who)M.Give(One(I,Bereft,Id));
        }
    });
    Say(TEXT("cruel-at-home"),Hate);
    TestTrue(TEXT("Nobody is made or lost by moving"),None.Valid&&Love.Valid&&Fear.Valid&&Story.Valid&&Hate.Valid);
    TestTrue(TEXT("Left alone, villages much alike keep their people"),None.Moved[0]+None.Moved[1]<Pairs*2*Members/20);
    TestTrue(TEXT("The loved god draws people over"),Love.Moved[0]>=None.Moved[0]+Pairs);
    TestTrue(TEXT("The feared god draws people over"),Fear.Moved[0]>=None.Moved[0]+Pairs);
    TestTrue(TEXT("People leave a household at a time, not all at once"),FMath::Max3(Love.Rush,Fear.Rush,Hate.Rush)<=.15);
    TestTrue(TEXT("A god who kills its own drives some of them off"),Hate.Moved[1]>None.Moved[1]);
    TestTrue(TEXT("The story of one saved person spreads by telling"),Story.Heard>=Pairs&&!None.Heard);
    TestTrue(TEXT("The other god acts for itself"),None.Deeds>0);

    // c. A village most of whose people have turned takes their god.
    {
        FFolkMap M=Fresh;
        for(int S=0;S<M.Villages[1].Folk.Num();S++)if(M.Villages[1].Folk[S].Alive()){const int32 Id=M.Villages[1].Folk[S].Life.Id;M.Give(One(1,Save,Id));}
        int Days=0;while(Days<R.Gods.TurnDays*2&&M.Villages[1].God!=1){M.Advance(M.Day+1);Days++;}
        UE_LOG(LogTemp,Display,TEXT("Folk gods turned village god=%d days=%d"),M.Villages[1].God,Days);
        TestTrue(TEXT("A village won over turns to the god who won it"),M.Villages[1].God==1&&M.Villages[0].God==1&&M.Valid());
    }
    // d. The same history on one worker and on every worker, and after a save in the middle of it.
    {
        FFolkMap A=Fresh,B=Fresh,C;
        A.Threads=1;B.Threads=FTaskGraphInterface::Get().GetNumWorkerThreads()+1;
        auto Hand=[&](FFolkMap& M){Each(M,[&](int I){M.Give(I,Meteor);M.Give(I,Plenty);});};
        Hand(A);Hand(B);A.Advance(40);B.Advance(40);
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString();
        A.File=C.File=Dir/TEXT("Folk.bin");
        const bool Kept=A.Save()&&C.Restore()&&GodBytes(A)==GodBytes(C);
        TestTrue(TEXT("Paired villages save and load to the same bytes"),Kept);
        A.Advance(80);B.Advance(80);
        if(Kept)C.Advance(80);
        int Crossed=0;for(const auto& V:A.Villages)Crossed+=V.Arrivals;
        const bool Same=GodBytes(A)==GodBytes(B),Resumed=Kept&&GodBytes(A)==GodBytes(C);
        UE_LOG(LogTemp,Display,TEXT("Folk gods same_bytes_any_threads=%d same_after_load=%d crossed=%d"),Same,Resumed,Crossed);
        TestTrue(TEXT("Any number of workers lives the same history while people cross"),Same&&Crossed>0);
        TestTrue(TEXT("A loaded history goes on as the unbroken one"),Resumed);
    }
    UE_LOG(LogTemp,Display,TEXT("Folk gods day_ms=%.3f living=%d"),Ms,Quiet.Living());
    return !HasAnyErrors();
}
#endif
