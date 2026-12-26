#include "Folk.h"
#include "Genesis.h"
#include "FolkView.h"
#include "FolkLab.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "HAL/PlatformTime.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

namespace
{
using namespace Biosphere;
TArray<uint8> State(FFolkMap& Map)
{
    TArray<uint8> Out;
    FMemoryWriter Writer(Out);
    Map.Write(Writer);
    return Out;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkLiveCheck,"Godgame.Genesis.FolkLive",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkLiveCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!World)return false;
    auto& P=*World;
    // Isolated live state: Director keeps files away, LiveRanges runs the live path.
    const bool Original=P.LiveRanges,Directed=P.Director;
    auto Maps=MoveTemp(P.Ranges);
    auto People=MoveTemp(P.Peoples);
    P.Folk.Reset();
    P.Director=true;P.LiveRanges=true;
    ON_SCOPE_EXIT{P.LiveRanges=Original;P.OpenSystem();P.Ranges=MoveTemp(Maps);P.Peoples=MoveTemp(People);P.Folk.Reset();P.Director=Directed;};
    if(!P.InSystem)P.OpenSystem();
    P.SetDay(0,true);P.CloseSystem(2);

    // a. Founded on Haven by landing; forward time advances it, backward time does not.
    if(!TestTrue(TEXT("Live folk founded on Haven"),P.Folk.IsValid()&&P.Folk->World==2&&P.Folk->Living()==P.FolkVillages*P.FolkMembers&&P.Folk->Valid()))return false;
    auto& Map=*P.Folk;
    const double LocalDay=Map.LocalDay;
    UE_LOG(LogTemp,Display,TEXT("Folk live founded world=%d villages=%d living=%d epoch=%.3f local_day=%.3f days_per_year=%d per_frame=%d"),
        Map.World,Map.Villages.Num(),Map.Living(),Map.Epoch,LocalDay,Map.DaysPerYear,FolkLaw.DaysPerFrame);
    P.SetDay(Map.Epoch+3.5*LocalDay);P.AdvanceFolk(P.SystemDays);
    TestEqual(TEXT("Forward time advances folk"),Map.Day,3);
    const auto Forward=State(Map);
    P.SetDay(Map.Epoch+1.2*LocalDay);P.AdvanceFolk(P.SystemDays);
    TestTrue(TEXT("Backward time does not undo lives"),Map.Day==3&&State(Map)==Forward&&Map.Valid());
    P.SetDay(Map.Epoch+3.9*LocalDay);P.AdvanceFolk(P.SystemDays);
    TestTrue(TEXT("Returning to the lived date repeats nothing"),Map.Day==3&&State(Map)==Forward);

    // b. A long jump is bounded per frame and catches up to the unbounded state.
    {
        FFolkMap Unbounded=Map;
        const int Jump=5*Map.DaysPerYear+3;
        const int Goal=Map.Day+Jump;
        P.SetDay(Map.Epoch+(Goal+.5)*LocalDay);
        int Frames=0,Largest=0;
        while(Map.Day<Goal&&Frames<10000){
            const int Before=Map.Day;
            const double T0=FPlatformTime::Seconds();
            P.AdvanceFolk(P.SystemDays);
            Largest=FMath::Max(Largest,Map.Day-Before);
            if(!Frames)UE_LOG(LogTemp,Display,TEXT("Folk live first_frame days=%d ms=%.3f"),Map.Day-Before,(FPlatformTime::Seconds()-T0)*1000.);
            ++Frames;
        }
        Unbounded.Advance(Goal);
        UE_LOG(LogTemp,Display,TEXT("Folk live jump days=%d frames=%d largest_frame_days=%d living=%d"),Jump,Frames,Largest,Map.Living());
        TestTrue(TEXT("Jump bounded per frame"),Largest<=FolkLaw.DaysPerFrame&&Frames>=Jump/FolkLaw.DaysPerFrame);
        TestTrue(TEXT("Catch-up matches an unbounded advance"),Map.Day==Goal&&State(Map)==State(Unbounded)&&Map.Valid());
    }

    // c. Save, restore, orbit and return; a restored map continues identically.
    {
        const FString File=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString()/TEXT("Folk.bin");
        Map.File=File;
        const bool Saved=Map.Save();
        Map.File.Reset();
        FFolkMap Loaded;Loaded.File=File;
        const bool Restored=Saved&&Loaded.Restore();
        TestTrue(TEXT("Save and restore live folk"),Restored&&State(Loaded)==State(Map)&&Loaded.Myr==P.AgeMyr&&Loaded.Star==P.Luminosity);
        const auto Before=State(Map);
        const auto* Same=P.Folk.Get();
        P.OpenSystem();P.CloseSystem(2);
        TestTrue(TEXT("Orbit and return keeps the live folk"),P.Folk.Get()==Same&&State(*P.Folk)==Before);
        const int Next=Map.Day+Map.DaysPerYear;
        P.SetDay(Map.Epoch+(Next+.5)*LocalDay);
        for(int K=0;K<1000&&Map.Day<Next;K++)P.AdvanceFolk(P.SystemDays);
        Loaded.Advance(Next);
        TestTrue(TEXT("Restored timeline matches the uninterrupted live folk"),Map.Day==Next&&State(Loaded)==State(Map));
        // A damaged file is protected: the live path founds fresh state and never writes over it.
        TArray<uint8> Bytes;
        FFileHelper::LoadFileToArray(Bytes,*File);
        Bytes[Bytes.Num()/2]^=0x5a;
        FFileHelper::SaveArrayToFile(Bytes,*File);
        FFolkMap Damaged;Damaged.File=File;
        TestFalse(TEXT("Damaged file is refused"),Damaged.Restore());
        Damaged.Protected=true;
        TestFalse(TEXT("Protected file is never overwritten"),Damaged.Save());
        TestTrue(TEXT("Damaged file stays where it is"),FFolkMap::SetAside(File).IsEmpty()&&IFileManager::Get().FileExists(*File));
        // A record of an older make steps aside whole, and leaves its place free for the new people.
        const FString Old=FPaths::GetBaseFilename(File,false)+TEXT("_older.bin");
        Bytes[0]='C';
        FFileHelper::SaveArrayToFile(Bytes,*Old);
        const FString Aside=FFolkMap::SetAside(Old);
        TestTrue(TEXT("Older record steps aside"),Aside.EndsWith(TEXT(".FOLC.bin"))&&IFileManager::Get().FileSize(*Aside)==Bytes.Num()&&!IFileManager::Get().FileExists(*Old));
        if(!Aside.IsEmpty())IFileManager::Get().Delete(*Aside);
        UE_LOG(LogTemp,Display,TEXT("Folk live save file=%s bytes=%lld"),*File,IFileManager::Get().FileSize(*File));
    }

    const auto& Rules=FFolkRules::Shared();
    const int Year=Map.DaysPerYear;
    const int Meteor=Rules.Acts.IndexOfByPredicate([](const FFolkActRow& A){return A.Id==TEXT("meteor-gift");});
    const int Plenty=Rules.Acts.IndexOfByPredicate([](const FFolkActRow& A){return A.Id==TEXT("plenty");});
    if(!TestTrue(TEXT("God acts load"),Meteor>=0&&Plenty>=0))return false;
    const int Villages=P.FolkVillages,Members=P.FolkMembers;
    auto Knowers=[](const FSettlement& V,int Study){int N=0;for(const auto& F:V.Folk)N+=F.Alive()&&(F.Known>>Study&1);return N;};

    // d. Meteor gift: a stock of the act's substance on the ground opens a study nobody here could reach.
    {
        const auto& Gift=Rules.Acts[Meteor];
        const int Metal=Gift.Substance;
        const auto& Stuff=*Matter::Substances[Metal];
        const int Target=Matter::StudyTable.Second[Metal]; // reached by handling the gift, not founders' luck
        const int Span=2*Year;
        FFolkMap Fresh;Fresh.Found(P,Villages,Members);
        FFolkMap Control=Fresh;Control.Advance(Span);
        // Villages that cannot reach the study by any local or nearby source.
        TArray<int> Eligible;
        for(int V=0;V<Fresh.Villages.Num();V++){
            const auto& S=Fresh.Villages[V];
            bool Reach=false;
            for(int K=0;K<Matter::SubstanceCount;K++){
                const bool Opens=Matter::StudyTable.First[K]==Target||Matter::StudyTable.Second[K]==Target;
                bool Near=S.Ground[K]>0||S.Plant==K;
                for(int J=0;J<FFolkLaw::NearbySources;J++)Near|=S.Sources[J]==K;
                Reach|=Opens&&Near;
            }
            if(!Reach&&!Knowers(Control.Villages[V],Target))Eligible.Add(V);
        }
        // Villages do not touch each other, so one run can carry a gift to each eligible village.
        FFolkMap All=Fresh;
        for(int V:Eligible)All.Give(V,Meteor);
        All.Advance(Span);
        int Opened=0,Chosen=INDEX_NONE;
        for(int V:Eligible)if(Knowers(All.Villages[V],Target)){++Opened;if(Chosen<0)Chosen=V;}
        UE_LOG(LogTemp,Display,TEXT("Folk meteor act=%s substance=%s amount=%.0f %s study=%s eligible=%d opened=%d years=2"),
            *Gift.Id,Stuff.Name,Gift.Amount,*Gift.Unit,Matter::Studies[Target]->Property,Eligible.Num(),Opened);
        if(!TestTrue(TEXT("A meteor gift opens a study the control village never reached"),Chosen>=0))return false;
        // The logged pair: one gift to one village against the control.
        FFolkMap One=Fresh;
        One.Give(Chosen,Meteor);
        int First=INDEX_NONE;
        for(int D=1;D<=Span;D++){One.Advance(D);if(First<0&&Knowers(One.Villages[Chosen],Target))First=D;}
        const auto& G=One.Villages[Chosen];const auto& C=Control.Villages[Chosen];
        UE_LOG(LogTemp,Display,TEXT("Folk meteor village=%d habitat=%s control_knowers=%d gift_knowers=%d first_day=%d gift_ground_left=%.1f gift_goods=%.1f control_living=%d gift_living=%d"),
            Chosen,Rule(G.Zone).Name,Knowers(C,Target),Knowers(G,Target),First,G.Ground[Metal],G.Goods[Metal],C.Living,G.Living);
        TestTrue(TEXT("Single gift reproduces the opening"),First>0&&Knowers(G,Target)>0&&!Knowers(C,Target)&&One.Valid());
    }
    // e. Plenty in a real famine. After a year, one village's standing forage, granary and every pantry are
    // emptied (a blight the test makes, not balance luck). Without a gift people starve; plenty means fewer.
    {
        const int Village=0,Cause=int(EDeath::Starved);
        FFolkMap Fresh;Fresh.Found(P,Villages,Members);
        Fresh.Advance(Year);
        auto& Blighted=Fresh.Villages[Village];
        Blighted.Forage=0;Blighted.Granary=0;
        for(auto& F:Blighted.Folk)F.Food=0;
        const int Before=Blighted.Deaths[Cause];
        FFolkMap Control=Fresh,Fed=Fresh;
        FFolkCohort Watch;
        FolkLabAttach(Control,Watch);
        FolkLabAdvance(Control,2*Year,Watch);
        FolkLabClose(Control,Watch);
        // The god carries the village through the blight: plenty three times, ten local days apart.
        for(int K=0;K<3;K++){Fed.Give(Village,Plenty);Fed.Advance(Year+10*(K+1));}
        Fed.Advance(2*Year);
        const int Without=Control.Villages[Village].Deaths[Cause]-Before,With=Fed.Villages[Village].Deaths[Cause]-Before;
        const int Famine=Watch.Starve[int(EStarveCase::Famine)];
        UE_LOG(LogTemp,Display,TEXT("Folk plenty act=%s amount=%.0f %s village=%d habitat=%s day=%d control_starved_year=%d famine_cases=%d gift_starved_year=%d control_living=%d gift_living=%d"),
            *Rules.Acts[Plenty].Id,Rules.Acts[Plenty].Amount,*Rules.Acts[Plenty].Unit,Village,Rule(Fed.Villages[Village].Zone).Name,Year,Without,Famine,With,
            Control.Villages[Village].Living,Fed.Villages[Village].Living);
        TestTrue(TEXT("A real famine kills"),Without>0&&Famine>0);
        TestTrue(TEXT("Plenty means fewer starvation deaths than the control"),With<Without&&Fed.Villages[Village].Living>Control.Villages[Village].Living&&
            Fed.Valid()&&Control.Valid());
    }
    // f. The same seed and the same act log give identical bytes; another log does not.
    {
        FFolkMap Lived;Lived.Found(P,Villages,Members);
        FFolkMap Replay=Lived,Other=Lived;
        Lived.Advance(9);Lived.Give(3,Meteor);Lived.Advance(20);Lived.Give(7,Plenty);Lived.Give(3,Plenty);Lived.Advance(Year);
        Replay.Acts=Lived.Acts;Replay.Applied=0;Replay.Advance(Year);
        Other.Acts=Lived.Acts;Other.Acts[0].Village=4;Other.Applied=0;Other.Advance(Year);
        const bool Same=State(Replay)==State(Lived),Differs=State(Other)!=State(Lived);
        UE_LOG(LogTemp,Display,TEXT("Folk replay acts=%d same_log_identical=%d other_log_differs=%d bytes=%d"),Lived.Acts.Num(),Same,Differs,State(Lived).Num());
        TestTrue(TEXT("Same seed and act log give identical bytes"),Same&&Lived.Valid());
        TestTrue(TEXT("A different act log gives different bytes"),Differs);
    }
    // g. The receipt stored on a person is the SoulSketcher verdict of that decision.
    {
        FFolkMap Audited;Audited.Found(P,Villages,Members);
        int Checked=0,Wrong=0,Runners=0;
        Audited.Audit=[&](const FSettlement& At,const FFolk& F,TConstArrayView<FSoulChoice> Choices,int Standing,int){
            const auto V=FFolkRules::Shared().Policy.Evaluate(F.Soul,Choices,Standing);
            const uint8 Pick=V.HasPick?uint8(V.Pick.Option):255,Runner=V.HasRunnerUp?uint8(V.RunnerUp.Option):255;
            const int16 Margin=int16(FMath::Clamp(V.Margin,-MAX_int16,int(MAX_int16)));
            const bool Bad=F.Pick!=Pick||F.Runner!=Runner||F.Margin!=Margin||F.Reason!=uint8(V.Reason);
            Audited.Later(At,[&,Runner,Bad]{Checked++;Runners+=Runner!=255;Wrong+=Bad;});
        };
        Audited.Advance(Year);
        Audited.Audit=nullptr;
        int Events=0,Made=0;
        for(const auto& V:Audited.Villages){Events+=V.EventCount;for(int M:V.Made)Made+=M;}
        UE_LOG(LogTemp,Display,TEXT("Folk receipts checked=%d mismatched=%d with_runner_up=%d events_kept=%d products_made=%d"),Checked,Wrong,Runners,Events,Made);
        TestTrue(TEXT("Stored receipts match a fresh Evaluate"),Checked>1000&&!Wrong&&Runners>0&&Audited.Valid());
        TestTrue(TEXT("Villages keep recent events"),Events>0);
    }
    // h (panel). CPU time to rebuild the visited village's panel and a journal, headless.
    {
        if(TestTrue(TEXT("Visit the first village"),P.VisitVillage(0))){
            P.FolkJournal=true;
            const int Rounds=50;
            double Total=0,Worst=0;
            int Rows=0;
            for(int K=0;K<Rounds;K++){
                P.NextPerson(1);
                P.FolkPanel.Reset();
                const double T0=FPlatformTime::Seconds();
                const auto& Panel=P.BuildVillagePanel();
                const double Ms=(FPlatformTime::Seconds()-T0)*1000.;
                Total+=Ms;Worst=FMath::Max(Worst,Ms);Rows=Panel.Rows.Num()+Panel.Journal.Num();
            }
            const double C0=FPlatformTime::Seconds();
            for(int K=0;K<Rounds;K++)P.BuildVillagePanel();
            const double Cached=(FPlatformTime::Seconds()-C0)*1000./Rounds;
            UE_LOG(LogTemp,Display,TEXT("Folk panel village=%d living=%d rebuild_ms=%.4f worst_ms=%.4f cached_ms=%.5f rows=%d"),
                P.FolkVisit,Map.Villages[P.FolkVisit].Living,Total/Rounds,Worst,Cached,Rows);
            TestTrue(TEXT("Panel and journal built"),Rows>10);
            P.FolkVisit=-1;P.FolkJournal=false;P.FolkPanel.Reset();
        }
    }

    // h. Cost of one local-day tick on the live path at the founded size.
    {
        const int Days=Map.DaysPerYear;
        double Total=0,Worst=0;
        for(int D=0;D<Days;D++){
            P.SetDay(Map.Epoch+(Map.Day+1.5)*LocalDay);
            const double T0=FPlatformTime::Seconds();
            P.AdvanceFolk(P.SystemDays);
            const double Ms=(FPlatformTime::Seconds()-T0)*1000.;
            Total+=Ms;Worst=FMath::Max(Worst,Ms);
        }
        const FString File=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString()/TEXT("Folk.bin");
        Map.File=File;
        const double S0=FPlatformTime::Seconds();
        const bool Saved=Map.Save();
        const double SaveMs=(FPlatformTime::Seconds()-S0)*1000.;
        Map.File.Reset();
        UE_LOG(LogTemp,Display,TEXT("Folk live cost folk=%d days=%d ms_per_day=%.4f worst_ms=%.4f save_ms=%.3f save_bytes=%lld sizeof_folk=%d"),
            Map.Living(),Days,Total/Days,Worst,SaveMs,IFileManager::Get().FileSize(*File),int(sizeof(FFolk)));
        TestTrue(TEXT("Live cost run valid"),Saved&&Map.Valid());
    }
    return true;
}
#endif
