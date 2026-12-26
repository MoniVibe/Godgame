#include "Folk.h"
#include "Genesis.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Algo/BinarySearch.h"
#include "Async/ParallelFor.h"
#include "Async/TaskGraphInterfaces.h"
#include <atomic>

namespace Biosphere
{
namespace
{
// KinHungry: a dependant went unfed yesterday; KinHungryNow: today, so far.
constexpr uint8 EventFlag=FFolk::WakeFlag,SurplusFlag=2,KinHungryFlag=4,KinHungryNowFlag=8,NoOption=255;
const TCHAR* ActNames[]={TEXT("none"),TEXT("forage"),TEXT("gather"),TEXT("study"),TEXT("make"),TEXT("build"),TEXT("teach"),
    TEXT("learn"),TEXT("rest"),TEXT("court"),TEXT("raise"),TEXT("explore"),TEXT("share"),TEXT("keep"),
    TEXT("ask"),TEXT("give"),TEXT("refuse"),TEXT("take"),TEXT("leave"),TEXT("seize"),TEXT("visit"),TEXT("decline"),
    TEXT("watch"),TEXT("confront"),TEXT("forgive"),TEXT("drive"),TEXT("force"),TEXT("amends"),TEXT("stand"),TEXT("works"),TEXT("worship"),TEXT("move")};
static_assert(UE_ARRAY_COUNT(ActNames)==int(EFolkAct::Move)+1);
static_assert(int(EFolkAct::Move)<32); // per-act tables hold 32
constexpr int MeterFull=FMindCaps::Full; // a meter at its top (ticks x 256)
const TCHAR* EffectNames[]={TEXT("tools"),TEXT("baskets"),TEXT("keep"),TEXT("shelter")};
const TCHAR* GiftNames[]={TEXT("ground"),TEXT("granary"),TEXT("mend"),TEXT("take"),TEXT("put"),TEXT("pour"),TEXT("place"),TEXT("raze"),TEXT("road"),
    TEXT("call"),TEXT("harm"),TEXT("ease"),TEXT("rain"),TEXT("burn"),TEXT("break"),TEXT("spend"),TEXT("sign"),TEXT("carry")};
static_assert(UE_ARRAY_COUNT(GiftNames)==int(EFolkGift::Carry)+1);
const TCHAR* FeltNames[]={TEXT("none"),TEXT("one"),TEXT("all")};
// The trait rule beside each body-fed rule (Count: no trait feeds it).
constexpr EFolkScale TraitOf[]={EFolkScale::Yield,EFolkScale::Yield,EFolkScale::Yield,EFolkScale::Making,EFolkScale::Finding,
    EFolkScale::Tiredness,EFolkScale::Rations,EFolkScale::Learning,EFolkScale::Learning,EFolkScale::Count,EFolkScale::Count,
    EFolkScale::Count,EFolkScale::Fertility};
static_assert(UE_ARRAY_COUNT(TraitOf)==int(EBodyRule::Count));
uint8 ToByte(double V){return uint8(FMath::Clamp(FMath::RoundToInt(V*255),0,255));}
template<int N> int Named(const TCHAR* (&Names)[N],const FString& Name)
{
    for(int I=0;I<N;I++)if(Name==Names[I])return I;
    return INDEX_NONE;
}
int Band(const FSoul& S,int Axis){return S.Q[Axis]<-333?0:S.Q[Axis]>333?2:1;}
int TradeOfSubstance(int S){return Matter::StudyTable.Trade[Matter::StudyTable.First[S]];}
// FSubstance::Study decides whether a stage is revealed; the table names its index.
int StudyOf(int S,int Stage){return Stage==1?Matter::StudyTable.First[S]:Matter::StudyTable.Second[S];}
// A data file from Content/Seed/<Folder>, or from Souls when the folder does not hold it.
bool ReadSeed(const FString& Folder,const TCHAR* Name,FString& Text,FString& Error)
{
    const FString Root=FPaths::ProjectContentDir()/TEXT("Seed");
    // A named what-if folder that does not exist is a typo, never a quiet run on the defaults.
    if(!IFileManager::Get().DirectoryExists(*(Root/Folder))){Error=FString::Printf(TEXT("folder: Content/Seed/%s: missing"),*Folder);return false;}
    if(FFileHelper::LoadFileToString(Text,*(Root/Folder/Name))||FFileHelper::LoadFileToString(Text,*(Root/TEXT("Souls")/Name)))return true;
    Error=FString::Printf(TEXT("%s: file: missing in %s and Souls"),Name,*Folder);return false;
}
}
static bool LoadRules(FFolkRules& R,const FString& Folder,FString& Error)
{
    auto& X=R;
    for(int& I:X.OptionOf)I=INDEX_NONE;
    for(int& I:X.Base)I=INDEX_NONE;
    for(double& B:X.Bonus)B=0;
    for(int& P:R.ProductOf)P=INDEX_NONE;
    R.Policy=FSoulPolicy::Shared();
    FString Text;
    if(R.Policy.Scale!=1000||!ReadSeed(Folder,TEXT("folk-situations.json"),Text,Error)||!R.Policy.AddCatalog(Text,Error))return false;
    R.Day=R.Policy.Situation(TEXT("day"));R.Surplus=R.Policy.Situation(TEXT("surplus"));
    R.Asked=R.Policy.Situation(TEXT("asked"));R.Orphan=R.Policy.Situation(TEXT("orphan"));R.Courted=R.Policy.Situation(TEXT("courted"));
    R.Confronted=R.Policy.Situation(TEXT("confronted"));
    if(R.Day<0||R.Surplus<0||R.Asked<0||R.Orphan<0||R.Policy.Options.Num()>=NoOption){Error=TEXT("folk situations");return false;}
    // Needs are rows: options name them, so they load first.
    if(!ReadSeed(Folder,TEXT("folk-needs.json"),Text,Error)||!R.Mind.ParseNeeds(Text,[](const FString& Name){return Named(ActNames,Name);},Error))return false;
    FString Ids=R.Mind.Ids;
    for(const auto& O:R.Policy.Options){
        int Act=0,Need=INDEX_NONE;
        double Days=0,Tired=0;
        bool Work=false,Prompted=false;
        if(const auto* Data=O.Data.Get()){
            // prompted: on the table only while something the person still feels tilts it (folk-mind.json tilts): no cause, no option.
            if(Data->HasField(TEXT("prompted"))&&!Data->TryGetBoolField(TEXT("prompted"),Prompted))
            {Error=FString::Printf(TEXT("folk-situations.json: %s: prompted: needs true or false"),*O.Id);return false;}
            FString Name;
            if(Data->TryGetStringField(TEXT("act"),Name)&&(Act=Named(ActNames,Name))<0){Error=O.Id+TEXT(" act");return false;}
            if(Data->TryGetStringField(TEXT("need"),Name)&&Name!=TEXT("none")&&(Need=R.Mind.Need(Name))<0)
            {Error=FString::Printf(TEXT("folk-situations.json: %s: need: unknown need %s (folk-needs.json)"),*O.Id,*Name);return false;}
            Data->TryGetNumberField(TEXT("days"),Days);Data->TryGetNumberField(TEXT("tiredQ"),Tired);Data->TryGetBoolField(TEXT("work"),Work);
        }
        int Lead=0;
        for(int A=1;A<SoulAxes;A++)if(FMath::Abs(O.Tags.Q[A])>FMath::Abs(O.Tags.Q[Lead]))Lead=A;
        const int Index=R.Act.Num();
        if(Act&&X.OptionOf[Act]<0)X.OptionOf[Act]=Index;
        R.Act.Add(EFolkAct(Act));R.Need.Add(int8(Need));R.Days.Add(FMath::RoundToInt(Days));R.Tired.Add(FMath::RoundToInt(Tired));
        R.Lead.Add(uint8(Lead));
        uint8 Required=uint8((Work?R.NeedsWork:0)|(Prompted?R.NeedsPrompt:0));
        switch(EFolkAct(Act)){
        case EFolkAct::Confront: case EFolkAct::Forgive: case EFolkAct::Drive: Required|=R.NeedsWrong;break;
        case EFolkAct::Teach: case EFolkAct::Learn: case EFolkAct::Court: case EFolkAct::Visit: Required|=R.NeedsSearch;break;
        case EFolkAct::Ask: case EFolkAct::Seize: case EFolkAct::Force: Required|=R.NeedsHunger;break;
        default: break;
        }
        R.Requirements.Add(Required);
        Ids+=O.Id+(Prompted?TEXT(":prompted|"):TEXT("|"));
    }
    for(int S:{R.Day,R.Surplus,R.Asked,R.Orphan})for(const auto& C:R.Policy.Situations[S].Options)X.Base[C.Option]=C.Worth;
    // An answer names what the neighbour does; the code runs only these acts there.
    auto Answers=[&](int S,EFolkAct Yes,EFolkAct No){
        bool HasYes=false;
        for(const auto& C:R.Policy.Situations[S].Options){
            if(R.Act[C.Option]!=Yes&&R.Act[C.Option]!=No)return false;
            HasYes|=R.Act[C.Option]==Yes;
        }
        return HasYes&&R.Policy.Situations[S].Options.Num()<=4;
    };
    if(!Answers(R.Asked,EFolkAct::Give,EFolkAct::Refuse)||!Answers(R.Orphan,EFolkAct::Take,EFolkAct::Leave)||X.OptionOf[int(EFolkAct::Ask)]<0)
    {Error=TEXT("asked and orphan situations");return false;}
    if(R.Courted>=0&&!Answers(R.Courted,EFolkAct::Court,EFolkAct::Decline))
    {Error=TEXT("folk-situations.json: courted: options: needs court (yes) and decline (no) only, at most 4");return false;}
    // Homes: who holds beds, and how loose wood grows back (folk-land.json).
    {
        TSharedPtr<FJsonObject> Homes;
        if(!ReadSeed(Folder,TEXT("folk-land.json"),Text,Error))return false;
        if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Homes)||!Homes){Error=TEXT("folk-land.json: file: not JSON");return false;}
        FString Beds;
        if(!Homes->TryGetStringField(TEXT("beds"),Beds)||(Beds!=TEXT("household")&&Beds!=TEXT("village")))
        {Error=TEXT("folk-land.json: file: beds: needs household or village");return false;}
        R.HouseholdBeds=Beds==TEXT("household");
        const TSharedPtr<FJsonObject>* Wood=nullptr;
        if(!Homes->TryGetObjectField(TEXT("wood"),Wood)||!(*Wood)->TryGetNumberField(TEXT("regrowthPerYear"),R.WoodRegrowth)||
           !FMath::IsFinite(R.WoodRegrowth)||R.WoodRegrowth<0||R.WoodRegrowth>1)
        {Error=TEXT("folk-land.json: wood: regrowthPerYear: needs a share of the standing wood per local year, 0 to 1");return false;}
        const auto Share=[](const TSharedPtr<FJsonObject>& From,const TCHAR* Field,double& Out,double Low,double High){return !From->HasField(Field)||(From->TryGetNumberField(Field,Out)&&FMath::IsFinite(Out)&&Out>=Low&&Out<=High);};
        const TSharedPtr<FJsonObject>* Rock=nullptr;
        if(!Share(*Wood,TEXT("stand"),R.WoodStand,.1,20)||!Share(*Wood,TEXT("leave"),R.WoodLeave,0,1)||(Homes->TryGetObjectField(TEXT("stone"),Rock)&&(!Share(*Rock,TEXT("stand"),R.StoneStand,.1,20)||!Share(*Rock,TEXT("leave"),R.StoneLeave,0,1))))
        {Error=TEXT("folk-land.json: wood or stone: stand needs a multiplier 0.1 to 20, leave a share 0 to 1");return false;}
        const TSharedPtr<FJsonObject>* Forage=nullptr;
        if(!Homes->TryGetObjectField(TEXT("forage"),Forage)||!(*Forage)->TryGetNumberField(TEXT("scale"),R.ForageScale)||!FMath::IsFinite(R.ForageScale)||R.ForageScale<=0||R.ForageScale>10)
        {Error=TEXT("folk-land.json: forage: scale: needs a multiplier of a site's standing forage, above 0 and at most 10");return false;}
        Ids+=FString::Printf(TEXT("land:%d:%g:%g:%g:%g:%g:%g|"),R.HouseholdBeds,R.WoodRegrowth,R.ForageScale,R.WoodStand,R.WoodLeave,R.StoneStand,R.StoneLeave);
    }
    if(!ReadSeed(Folder,TEXT("folk-products.json"),Text,Error))return false;
    TSharedPtr<FJsonObject> Root;
    const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root||!Root->TryGetArrayField(TEXT("products"),Rows)||
       Rows->Num()>FFolkLaw::MaxProducts){Error=TEXT("folk-products.json");return false;}
    for(const auto& Value:*Rows){
        const auto Row=Value->AsObject();
        FString Name,Effect;
        FFolkProduct P;
        double Days=0;
        if(!Row||!Row->TryGetStringField(TEXT("product"),Name)||!Row->TryGetStringField(TEXT("effect"),Effect)||
           !Row->TryGetNumberField(TEXT("amount"),P.Amount)||!Row->TryGetNumberField(TEXT("samples"),P.Samples)||
           !Row->TryGetNumberField(TEXT("days"),Days)){Error=TEXT("product row");return false;}
        for(int S=0;S<Matter::StudyCount;S++)if(Name==Matter::Studies[S]->Product)P.Study=S;
        const int Kind=Named(EffectNames,Effect);
        P.Days=FMath::Max(1,FMath::RoundToInt(Days));
        if(P.Study<0||Kind<0||R.ProductOf[P.Study]>=0||P.Amount<=0||P.Samples<=0){Error=Name;return false;}
        P.Effect=EFolkEffect(Kind);
        for(int S=0;S<Matter::SubstanceCount;S++){
            const auto& M=*Matter::Substances[S];
            if(&M.First==Matter::Studies[P.Study]||&M.Second==Matter::Studies[P.Study])P.Materials|=1u<<S;
        }
        if(!P.Materials){Error=Name+TEXT(" has no material");return false;}
        X.Bonus[Kind]=FMath::Max(X.Bonus[Kind],P.Amount);
        R.ProductOf[P.Study]=R.Products.Add(P);
    }
    // God acts. Each row changes one stock; the table, not the code, names the substance and amount.
    if(!ReadSeed(Folder,TEXT("folk-acts.json"),Text,Error))return false;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root)||!Root||!Root->TryGetArrayField(TEXT("acts"),Rows)||
       Rows->IsEmpty()||Rows->Num()>FFolkLaw::MaxActs){Error=TEXT("folk-acts.json");return false;}
    for(const auto& Value:*Rows){
        const auto Row=Value->AsObject();
        FFolkActRow A;
        FString Effect,Substance;
        if(!Row||!Row->TryGetStringField(TEXT("id"),A.Id)||!Row->TryGetStringField(TEXT("label"),A.Label)||
           !Row->TryGetStringField(TEXT("effect"),Effect)||!Row->TryGetNumberField(TEXT("amount"),A.Amount)||
           !Row->TryGetStringField(TEXT("unit"),A.Unit)||!FMath::IsFinite(A.Amount)||A.Amount<=0){Error=TEXT("act row");return false;}
        const int Kind=Named(GiftNames,Effect);
        if(Kind<0){Error=A.Id+TEXT(" effect");return false;}
        A.Effect=EFolkGift(Kind);
        if(A.Effect==EFolkGift::Ground){
            Row->TryGetStringField(TEXT("substance"),Substance);
            for(int S=0;S<Matter::SubstanceCount;S++)if(Substance==Matter::Substances[S]->Name)A.Substance=S;
            if(A.Substance<0){Error=A.Id+TEXT(" substance");return false;}
        }
        Row->TryGetBoolField(TEXT("hand"),A.Hand);Row->TryGetBoolField(TEXT("told"),A.Told);
        if(A.Hand!=(A.Effect>EFolkGift::Mend)){Error=A.Id+TEXT(" hand: a hand row needs a hand effect, and only they do");return false;}
        if(FString Felt;Row->TryGetStringField(TEXT("felt"),Felt)){
            const int W=Named(FeltNames,Felt);
            if(W<0){Error=A.Id+TEXT(" felt: needs none, one or all");return false;}
            A.Felt=EFolkFelt(W);
        }
        Ids+=FString::Printf(TEXT("%s:%d:%d|"),*A.Id,Kind,A.Substance);
        R.Acts.Add(A);
    }
    if(!ReadSeed(Folder,TEXT("folk-works.json"),Text,Error)||!R.Works.Parse(Text,[&R](const FString& Name){return R.Policy.Find(Name);},Error))return false;
    Ids+=R.Works.Ids;
    // Heredity: genes and traits, then kinds.
    FString Kinds;
    if(!ReadSeed(Folder,TEXT("folk-genes.json"),Text,Error)||!ReadSeed(Folder,TEXT("folk-kinds.json"),Kinds,Error)||
       !R.Heredity.Parse(Text,Kinds,Error))return false;
    Ids+=R.Heredity.Ids;
    // Bodies: capacities, plans, injuries, wear and illness; each kind names its plan.
    if(!ReadSeed(Folder,TEXT("folk-bodies.json"),Text,Error)||!R.Body.Parse(Text,[](const FString& Name){return Named(ActNames,Name);},Error))return false;
    for(int K=0;K<R.Heredity.Kinds.Num();K++){
        const int Plan=R.Body.Plan(R.Heredity.Kinds[K].Plan);
        if(Plan<0){Error=FString::Printf(TEXT("folk-kinds.json: %s: plan: unknown plan %s"),*R.Heredity.Kinds[K].Id,*R.Heredity.Kinds[K].Plan);return false;}
        R.Plan[K]=uint8(Plan);
    }
    Ids+=R.Body.Ids;
    // Ties: event rows name what happens, weight rows name options, seek rows name acts, act rows name god acts.
    if(!ReadSeed(Folder,TEXT("folk-ties.json"),Text,Error)||!R.Ties.Parse(Text,[&R](const FString& Name){return R.Policy.Find(Name);},
        [](const FString& Name){return Named(ActNames,Name);},
        [&R](const FString& Name){return R.Acts.IndexOfByPredicate([&](const FFolkActRow& A){return A.Id==Name;});},Error))return false;
    Ids+=R.Ties.Ids;
    // Mind: mood rows name options and rules, memory rows name events.
    if(!ReadSeed(Folder,TEXT("folk-mind.json"),Text,Error)||!R.Mind.ParseMind(Text,[&R](const FString& Name){return R.Policy.Find(Name);},
        [&R](const FString& Name){return R.Acts.IndexOfByPredicate([&](const FFolkActRow& A){return A.Id==Name;});},Error))return false;
    Ids+=R.Mind.Ids;
    if(!ReadSeed(Folder,TEXT("folk-gods.json"),Text,Error)||!R.Gods.Parse(Text,R,Error))return false;
    Ids+=R.Gods.Ids;
    for(int E=0;E<int(ETieEvent::Count);E++)
        if(!R.Ties.On[E].IsEmpty()||!R.Mind.MemoryOn[E].IsEmpty()||!R.Mind.EaseOn[E].IsEmpty())R.Hangs|=1u<<E;
    // Names: read by the view only; each kind names its table (a kind without one takes the table of its id, else the first).
    if(!ReadSeed(Folder,TEXT("folk-names.json"),Text,Error)||!R.Names.Parse(Text,Error))return false;
    {
        TSharedPtr<FJsonObject> KindRoot;
        const TArray<TSharedPtr<FJsonValue>>* KindRows=nullptr;
        if(FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Kinds),KindRoot)&&KindRoot&&KindRoot->TryGetArrayField(TEXT("kinds"),KindRows))
            for(int K=0;K<R.Heredity.Kinds.Num()&&K<KindRows->Num();K++){
                const auto Row=(*KindRows)[K]->AsObject();
                FString Tongue;
                int T=INDEX_NONE;
                if(Row&&Row->TryGetStringField(TEXT("names"),Tongue)){
                    if((T=R.Names.Table(Tongue))<0){Error=FString::Printf(TEXT("folk-kinds.json: %s: names: unknown name table %s (folk-names.json)"),*R.Heredity.Kinds[K].Id,*Tongue);return false;}
                }else T=FMath::Max(0,R.Names.Table(R.Heredity.Kinds[K].Id));
                R.NameTable[K]=uint8(T);
            }
    }
    // The stat sheet reads traits and capacities by id; like names it is words for the view, kept out of the catalogue.
    if(!ReadSeed(Folder,TEXT("folk-stats.json"),Text,Error)||!R.Sheet.Parse(Text,
        [&R](const FString& Name){return R.Heredity.Traits.IndexOfByPredicate([&](const FFolkTrait& T){return T.Id==Name;});},
        [&R](const FString& Name){return R.Body.Capacity(Name);},Error))return false;
    // Intent and attempt: check rows read stats from the sheet, acts, options and injury rows. Optional: a folder without
    // folk-checks.json rows keeps the step before.
    if(!ReadSeed(Folder,TEXT("folk-checks.json"),Text,Error)||!R.Checks.Parse(Text,
        [&R](const FString& Name){return R.Sheet.Stats.IndexOfByPredicate([&](const FStatRow& S){return S.Id==Name;});},
        [](const FString& Name){return Named(ActNames,Name);},[&R](const FString& Name){return R.Policy.Find(Name);},
        [&R](const FString& Name){return R.Body.Injuries.IndexOfByPredicate([&](const FInjuryRow& J){return J.Id==Name;});},Error))return false;
    if(R.Checks.Active){
        // A hold check's strongest push must keep within SoulSketcher R97 (|deltaQ| <= 15 per mutation): no clamp hides it.
        if(const auto* H=R.Checks.Find(ECheckUse::Hold)){
            double Most=0;
            for(const auto& D:H->Degree)Most=FMath::Max(Most,FMath::Abs(D.Drift));
            for(const auto& M:R.Mind.Memories)for(const auto& D:M.Drift)if(FMath::RoundToInt(FMath::Abs(D.Amount)*Most)>FMindCaps::DriftMost)
            {Error=FString::Printf(TEXT("folk-checks.json: %s: degrees: drift x%g turns %s's push of %d past %d (SoulSketcher R97)"),*H->Id,Most,*M.Id,D.Amount,FMindCaps::DriftMost);return false;}
        }
        // The trouble options and their answers need their situation and rows.
        if(R.Confronted>=0&&!Answers(R.Confronted,EFolkAct::Amends,EFolkAct::Stand))
        {Error=TEXT("folk-situations.json: confronted: options: needs amends (yes) and stand (no) only, at most 4");return false;}
        if(X.OptionOf[int(EFolkAct::Confront)]>=0&&(R.Confronted<0||!R.Checks.Find(ECheckUse::Fight)))
        {Error=TEXT("folk-situations.json: confront: act: needs the confronted situation and a fight check (folk-checks.json)");return false;}
        if(X.OptionOf[int(EFolkAct::Force)]>=0&&!R.Checks.Find(ECheckUse::Force)){Error=TEXT("folk-situations.json: force: act: needs a force check (folk-checks.json)");return false;}
        if(X.OptionOf[int(EFolkAct::Drive)]>=0&&!R.Checks.Find(ECheckUse::Drive)){Error=TEXT("folk-situations.json: drive: act: needs a drive check (folk-checks.json)");return false;}
        // Stats now enter rules, so the sheet enters the catalogue.
        Ids+=R.Checks.Ids;
        for(const auto& S:R.Sheet.Stats){
            Ids+=S.Id+FString::Printf(TEXT(":%g:%g:%d:%d|"),S.Points,S.PerUnit,S.Low,S.High);
            for(const auto& T:S.Traits)Ids+=FString::Printf(TEXT("t%d:%g|"),T.Key,T.Value);
            for(const auto& C:S.Capacities)Ids+=FString::Printf(TEXT("c%d:%g|"),C.Key,C.Value);
        }
    }else for(int O=0;O<R.Act.Num();O++)if(R.Act[O]>=EFolkAct::Watch&&R.Act[O]<EFolkAct::Amends)
    {Error=FString::Printf(TEXT("folk-situations.json: %s: act: %s needs check rows (folk-checks.json)"),*R.Policy.Options[O].Id,ActNames[int(R.Act[O])]);return false;}
    // Names are not rules: their syllables stay out of the catalogue, so renaming a people never refuses a save.
    R.Catalog=FCrc::StrCrc32(*Ids);
    return true;
}
bool FFolkRules::Load(const FString& Folder,FFolkRules& Out)
{
    Out.Folder=Folder;
    Out.Valid=LoadRules(Out,Folder,Out.Error);
    if(!Out.Valid)UE_LOG(LogTemp,Error,TEXT("Folk rules unavailable from %s: %s"),*Folder,*Out.Error);
    return Out.Valid;
}
int FFolkRules::ActIndex(const FString& Name){return Named(ActNames,Name);}
const FFolkRules& FFolkRules::Shared()
{
    static const FFolkRules& Rules=From(TEXT("Souls"));
    return Rules;
}
const FFolkRules& FFolkRules::From(const FString& Folder)
{
    // Kept for the session, so maps may hold the pointer. Game thread only, as the rest of folk.
    static TMap<FString,TUniquePtr<FFolkRules>> Loaded;
    if(const auto* Found=Loaded.Find(Folder))return **Found;
    auto Rules=MakeUnique<FFolkRules>();
    Load(Folder,*Rules);
    return *Loaded.Add(Folder,MoveTemp(Rules));
}
FArchive& operator<<(FArchive& Ar,FFolk& F)
{
    Ar<<F.Life<<F.Father<<F.Food<<F.Beds<<F.Soul<<F.Born<<F.Known<<F.Keeper<<F.Partner<<F.Target<<F.Mother<<F.Sire<<F.Child<<F.Kept<<F.Margin;
    for(auto& V:F.Skill)Ar<<V;
    for(auto& V:F.Handled)Ar<<V;
    Ar<<F.Sex<<F.Option<<F.Days<<F.Subject<<F.Tired<<F.Cold<<F.Tools<<F.Baskets<<F.Care<<F.Flags<<F.Wait<<F.Pick<<F.Runner<<F.Reason
        <<F.Mouths<<F.Feeding<<F.House<<F.Kind<<F.Calling<<F.Standing<<F.Mood<<F.Raised;
    for(auto& M:F.Meter)Ar<<M;
    // Trait bytes are derived from the genes and rebuilt on restore.
    for(auto& G:F.Genes)Ar<<G[0]<<G[1];
    return Ar;
}
void FSettlement::Note(int Day,EFolkEvent Kind,int Who,int Detail,int Whom,float Amount)
{
    Events[EventNext]={Day,Who,Whom,Kind,uint8(Detail),Amount};
    EventNext=uint8((EventNext+1)%FFolkLaw::Events);
    EventCount=uint8(FMath::Min<int>(EventCount+1,FFolkLaw::Events));
    if(Day!=DayEventsDay){DayEvents.Reset();DayEventsDay=Day;}
    DayEvents.Add({Day,Who,Whom,Kind,uint8(Detail),Amount});
}
FArchive& operator<<(FArchive& Ar,FSettlement& S)
{
    uint8 Zone=uint8(S.Zone);
    Ar<<S.Key<<S.Direction<<Zone<<S.Rain<<S.Vein<<S.HeightM<<S.Plant<<S.Found;
    S.Zone=EZone(FMath::Min<uint8>(Zone,uint8(EZone::Count)-1));
    for(auto& V:S.Climate)Ar<<V;
    for(int I=0;I<FFolkLaw::NearbySources;I++)Ar<<S.Sources[I]<<S.SourceSamples[I];
    Ar<<S.ForageCap<<S.Forage<<S.Granary<<S.Beds<<S.Keep;
    for(auto& V:S.Ground)Ar<<V;
    for(auto& V:S.Kept)Ar<<V;
    for(auto& V:S.Goods)Ar<<V;
    for(auto& V:S.Hand)Ar<<V;
    Ar<<S.HandFood<<S.Prayer<<S.Touched<<S.God<<S.Neighbour<<S.Swayed<<S.Arrivals<<S.Departures;
    int Works=S.Works.Num(),Roads=S.Roads.Num();
    Ar<<Works<<Roads;
    if(Works<0||Works>FFolkWork::Most||Roads<0||Roads>1<<16){Ar.SetError();return Ar;}
    if(Ar.IsLoading()){S.Works.SetNum(Works);S.Roads.SetNum(Roads);}
    for(auto& W:S.Works)Ar<<W;
    for(auto& R:S.Roads)Ar<<R;
    Ar<<S.Founders<<S.Living<<S.Births;
    for(auto& V:S.Deaths)Ar<<V;
    Ar<<S.Hungry<<S.Stored;
    for(auto& V:S.Made)Ar<<V;
    for(auto& E:S.Events){uint8 Kind=uint8(E.Kind);Ar<<E.Day<<E.Who<<E.Whom<<Kind<<E.Detail<<E.Amount;E.Kind=EFolkEvent(Kind);}
    Ar<<S.EventNext<<S.EventCount;
    if(S.EventNext>=FFolkLaw::Events||S.EventCount>FFolkLaw::Events){Ar.SetError();return Ar;}
    int N=S.Folk.Num(),Free=S.Vacant.Num();
    Ar<<N<<Free;
    if(N<0||N>MAX_int16||Free<0||Free>N){Ar.SetError();return Ar;}
    if(Ar.IsLoading()){S.Folk.SetNum(N);S.Vacant.SetNum(Free);}
    for(auto& F:S.Folk)Ar<<F;
    for(auto& V:S.Vacant)Ar<<V;
    int Dead=S.Dead.Num();
    Ar<<Dead;
    if(Dead<0||Dead>1<<24){Ar.SetError();return Ar;}
    if(Ar.IsLoading())S.Dead.SetNum(Dead);
    for(auto& D:S.Dead)Ar<<D;
    int Abroad=S.Abroad.Num();
    Ar<<Abroad;
    if(Abroad<0||Abroad>1<<24){Ar.SetError();return Ar;}
    if(Ar.IsLoading())S.Abroad.SetNum(Abroad);
    for(auto& D:S.Abroad)Ar<<D;
    int Marks=S.Marks.Num();
    Ar<<Marks;
    if(Marks<0||Marks>1<<22){Ar.SetError();return Ar;}
    if(Ar.IsLoading())S.Marks.SetNum(Marks);
    for(auto& M:S.Marks){Ar<<M;if(uint8(M.Kind)>=uint8(EMark::Count)){Ar.SetError();return Ar;}}
    int Ties=S.Ties.Num();
    Ar<<Ties<<S.StandingDay<<S.TiesMoved;
    if(Ties<0||Ties>1<<22){Ar.SetError();return Ar;}
    if(Ar.IsLoading())S.Ties.SetNum(Ties);
    for(auto& T:S.Ties){Ar<<T;if(TieKind(T.Target)>=ETieTarget::Count){Ar.SetError();return Ar;}}
    int Memories=S.Memories.Num();
    Ar<<Memories;
    if(Memories<0||Memories>1<<22){Ar.SetError();return Ar;}
    if(Ar.IsLoading())S.Memories.SetNum(Memories);
    for(auto& M:S.Memories)Ar<<M;
    // Leaders and the mean standing as of the last refresh: deriving them again on restore read a different living set
    // (births and deaths since the refresh), so a restored map drifted from one that never stopped.
    int Leaders=S.Leaders.Num();
    Ar<<S.MeanStanding<<Leaders;
    if(Leaders<0||Leaders>256){Ar.SetError();return Ar;}
    if(Ar.IsLoading())S.Leaders.SetNum(Leaders);
    for(auto& L:S.Leaders){Ar<<L;if(L<0||L>=S.Folk.Num()){Ar.SetError();return Ar;}}
    return Ar;
}
int FSettlement::MemoryRange(int32 Id,int& Last) const
{
    const int First=Algo::LowerBoundBy(Memories,Id,&FFolkMemory::Who);
    Last=First;
    while(Last<Memories.Num()&&Memories[Last].Who==Id)++Last;
    return First;
}
TArrayView<const FFolkMemory> FSettlement::MemoriesOf(int32 Id) const
{
    int Last=0;
    const int First=MemoryRange(Id,Last);
    return TArrayView<const FFolkMemory>(Memories.GetData()+First,Last-First);
}
int FSettlement::TieRange(int32 Id,int& Last) const
{
    const int First=Algo::LowerBoundBy(Ties,Id,&FFolkTie::Who);
    Last=First;
    while(Last<Ties.Num()&&Ties[Last].Who==Id)++Last;
    return First;
}
TArrayView<const FFolkTie> FSettlement::TiesOf(int32 Id) const
{
    int Last=0;
    const int First=TieRange(Id,Last);
    return TArrayView<const FFolkTie>(Ties.GetData()+First,Last-First);
}
const FFolkDeath* FSettlement::Buried(int32 Id) const
{
    const int I=Algo::LowerBoundBy(Dead,Id,&FFolkDeath::Id);
    return Dead.IsValidIndex(I)&&Dead[I].Id==Id?&Dead[I]:nullptr;
}
TArrayView<const FFolkMark> FSettlement::MarksOf(int32 Id) const
{
    const int First=Algo::LowerBoundBy(Marks,Id,&FFolkMark::Who);
    int Last=First;
    while(Last<Marks.Num()&&Marks[Last].Who==Id)++Last;
    return TArrayView<const FFolkMark>(Marks.GetData()+First,Last-First);
}
bool FSettlement::Has(int Substance) const{return Supply(Substance)>=1.;}
double FSettlement::Supply(int Substance) const
{
    return Substance==Plant?Forage/Matter::FoodUnitsPerSample:FMath::Max(0.f,Ground[Substance]-Kept[Substance]);
}
FArchive& operator<<(FArchive& Ar,FFolkMap& M)
{
    const uint32 Expected=M.Catalogue().Catalog;
    uint32 Catalog=Expected;
    Ar<<M.Seed<<M.World<<M.DaysPerYear<<M.Day<<M.Next<<M.Epoch<<M.LocalDay<<M.Radius<<M.Myr<<M.Star<<Catalog;
    if(Ar.IsLoading()&&Catalog!=Expected){Ar.SetError();return Ar;}
    int Logged=M.Acts.Num();Ar<<Logged<<M.Applied;
    if(Logged<0||Logged>1<<20||M.Applied<0||M.Applied>Logged){Ar.SetError();return Ar;}
    if(Ar.IsLoading())M.Acts.SetNum(Logged);
    for(auto& A:M.Acts)Ar<<A;
    int N=M.Villages.Num();Ar<<N;
    if(N<0||N>65536){Ar.SetError();return Ar;}
    if(Ar.IsLoading())M.Villages.SetNum(N);
    for(auto& V:M.Villages){Ar<<V;if(Ar.IsError())break;}
    return Ar;
}
int FFolkMap::Found(const AGenesis& P,int Count,int Members,int Salt,const FFolkRules* With,int PerLand)
{
    const auto& L=FolkLaw;
    Rules=With?With:&FFolkRules::Shared();
    const auto& Heredity=Rules->Heredity;
    Villages.Reset();Day=0;Next=1;Stats=FFolkStats{};Acts.Reset();Applied=0;DayParts.Reset();Deeds.Reset();PerLand=FMath::Clamp(PerLand,1,2);
    Stats.Chosen.SetNumZeroed(Rules->Policy.Options.Num()*3);
    if(!Rules->Valid||P.ActiveWorld<0||Count<=0||Members<=0||Members>=MAX_int16)return 0;
    World=P.ActiveWorld;Seed=P.Seed;Radius=P.Radius();
    const auto& Planet=P.SolarWorlds[World];
    LocalDay=FMath::Abs(Planet.SpinHours)/24.;
    const double Year=P.Poses[World].YearDays;
    DaysPerYear=FMath::Max(1,FMath::RoundToInt(Year/LocalDay));
    Epoch=P.SystemDays;
    double Season[FFolkLaw::ClimateSamples];
    for(int K=0;K<FFolkLaw::ClimateSamples;K++)
        Season[K]=Aurum::Evaluate(Planet,P.StarMassSolar,Epoch+(K+.5)*Year/FFolkLaw::ClimateSamples,P.Tilts[World]).Season;
    const double Now=P.Poses[World].Season;
    FRandomStream Look(int32(uint32(P.Seed)^0x464f4c4bu^uint32(Salt)*0x9e3779b9u));
    TArray<FSettlement> Sites;
    const double MinDot=FMath::Cos(L.SpacingKm*1000./Radius);
    auto Richness=[](float Vein){return FMath::Clamp(.35+double(Vein),.35,1.5);};
    for(int A=0;A<L.SiteAttempts&&Sites.Num()<Count;A++){
        const FVector D=Look.VRand();
        const auto S=P.Sample(D);
        const auto& H=S.Habitat();
        if(!H.Food||S.Height<L.MinHeightM||S.Freshwater())continue;
        const double Annual=P.LocalTemperature(World,D.Z,S.Height)-P.SeasonalRangeC*D.Z*Now;
        if(!FMath::IsWithinInclusive(Annual,MinGrowingC,MaxGrowingC))continue;
        if(Sites.ContainsByPredicate([&](const FSettlement& V){return (V.Direction|D)>MinDot;}))continue;
        auto& V=Sites.AddDefaulted_GetRef();
        V.Direction=D;V.Zone=S.Zone;V.Rain=S.Rain;V.Vein=S.Vein;V.HeightM=S.Height;
        for(int K=0;K<FFolkLaw::ClimateSamples;K++)V.Climate[K]=float(Annual+P.SeasonalRangeC*D.Z*Season[K]);
        V.Plant=uint8(Matter::SubstanceIndex(H.Food));
        V.Ground[Matter::SubstanceIndex(&H.Mineral)]+=float(H.Mineral.SamplesPerSite*L.StockPerSample*Richness(S.Vein));
        V.Ground[Matter::SubstanceIndex(&H.Loose)]+=float(H.Loose.SamplesPerSite*L.StockPerSample*Rules->StoneStand);
        V.Kept[Matter::SubstanceIndex(&H.Loose)]=float(H.Loose.SamplesPerSite*L.StockPerSample*Rules->StoneStand*Rules->StoneLeave);
        if(H.Trees>0)V.Ground[Matter::SubstanceIndex(&Matter::Wood)]+=float(Matter::Wood.SamplesPerSite*L.StockPerSample*H.Trees*Rules->WoodStand);
        V.Kept[Matter::SubstanceIndex(&Matter::Wood)]=float(V.Ground[Matter::SubstanceIndex(&Matter::Wood)]*Rules->WoodLeave);
        V.ForageCap=L.ForageUnits*FMath::Clamp(H.ForageRate/L.ReferenceForageRate,L.MinForageScale,L.MaxForageScale)*
            FMath::Clamp(S.Rain/L.RainReference,.5,1.5)*Rules->ForageScale;
        V.Forage=V.ForageCap;V.Prayer=Rules->Works.PrayerStart;
        // Deposits within walking range that an explorer can find. Real samples of the planet.
        for(int J=0;J<FFolkLaw::NearbySources;J++){
            V.Sources[J]=NoOption;
            const FVector T=FVector::CrossProduct(D,Look.VRand()).GetSafeNormal();
            const auto Far=P.Sample((D+T*(Look.FRandRange(.3f,1.f)*L.ExploreRadiusKm*1000./Radius)).GetSafeNormal());
            if(Far.Height<L.MinHeightM)continue;
            const auto& FH=Far.Habitat();
            for(const auto* M:{&FH.Mineral,&FH.Loose}){
                const int I=Matter::SubstanceIndex(M);
                bool Known=V.Ground[I]>0;
                for(int K=0;K<J;K++)Known|=V.Sources[K]==I;
                if(Known)continue;
                V.Sources[J]=uint8(I);V.SourceSamples[J]=float(M->SamplesPerSite*L.StockPerSample*Richness(Far.Vein));
                break;
            }
        }
    }
    const int Distinct=Sites.Num();
    if(!Distinct)return 0;
    const int AdultDays=Years(L.AdultYears);
    for(int Index=0;Index<Count;Index++){
        auto& V=Villages.Add_GetRef(Sites[Index/PerLand%Distinct]);
        if(PerLand>1){
            // A pair shares the land: the first keeps the first god, the other the second.
            V.God=Rules->Gods.Rows[FMath::Min(Index%PerLand,Rules->Gods.Rows.Num()-1)].Id;
            if((Index^1)<Count)V.Neighbour=Index^1;
            if(Index&1){
                const FVector East=(FVector::UpVector^V.Direction).GetSafeNormal(),North=V.Direction^East;
                V.Direction=(V.Direction+(East*Rules->Gods.ApartM+North*Rules->Gods.ApartNorthM)/Radius).GetSafeNormal();
            }
        }
        V.Key=uint32(Seed)*0x9e3779b9u^uint32(Index+1)*0x85ebca6bu^uint32(Salt)*0xc2b2ae35u;
        FRandomStream R(int32(V.Key));
        FSoul Culture;
        for(auto& Q:Culture.Q)Q=int16(R.RandRange(-L.VillageSoulSpread,L.VillageSoulSpread));
        // Genes and kinds draw from their own stream, so the founding draws above and below are unchanged.
        // The village pool: one offset direction per gene, scaled by each kind's poolSpread.
        FRandomStream Line(int32(FolkMix(V.Key^0x47454e45u)));
        int Toward[FFolkCaps::Genes];
        for(int& D:Toward)D=Line.RandRange(-1000,1000);
        int8 Pool[FFolkCaps::Kinds][FFolkCaps::Genes]{};
        for(int K=0;K<Heredity.Kinds.Num();K++)for(int G=0;G<FFolkCaps::Genes;G++)Pool[K][G]=int8(Toward[G]*Heredity.Kinds[K].Pool/1000);
        V.Folk.SetNum(Members);
        TArray<int> Women,Men,Young;
        for(int I=0;I<Members;I++){
            auto& F=V.Folk[I];
            F.Life.Id=Next++;
            const bool Child=R.FRand()<L.FounderChildShare;
            const double AgeYears=Child?R.FRand()*L.AdultYears:L.AdultYears+R.FRand()*(L.FounderMaxYears-L.AdultYears);
            F.Life.Born=-FMath::RoundToInt(AgeYears*DaysPerYear);
            F.Sex=uint8(R.RandRange(0,1));
            for(int A=0;A<SoulAxes;A++)F.Soul.Q[A]=int16(FMath::Clamp(Culture.Q[A]+R.RandRange(-L.FounderSoulSpread,L.FounderSoulSpread),-1000,1000));
            F.Born=F.Soul; // founders start with nothing added by life
            const int Kind=Heredity.Draw(Line);
            Heredity.Seed(F,Kind,Pool[Kind],Line);
            F.House=F.Life.Id; // a founder with no household founds their own line
            if(-F.Life.Born<AdultDays){Young.Add(I);continue;}
            F.Food=float(L.FounderPantryDays*L.RationUnits);
            for(int S=0;S<Matter::SubstanceCount;S++){
                if(!V.Has(S))continue;
                F.Handled[S]=uint8(R.RandRange(0,L.FounderHandling));
                const int Level=F.Handled[S]/L.HandlingPerLevel;
                for(int Stage=1;Stage<=2;Stage++)if(Matter::Substances[S]->Study(Level,Stage))F.Known|=1u<<StudyOf(S,Stage);
                auto& Skill=F.Skill[TradeOfSubstance(S)];
                Skill=uint8(FMath::Max<int>(Skill,R.RandRange(0,L.FounderSkill)));
            }
            (F.Sex?Women:Men).Add(I);
        }
        // A founding couple is one household and one house: the partner named by the woman's kind's houseFrom
        // founds it. Their young are their children by the one birth path, so families share genes from day one.
        TArray<TPair<int,int>> Couples;
        for(int K=0;K<FMath::Min(Women.Num(),Men.Num());K++)if(R.FRand()<L.FounderPairShare){
            auto& W=V.Folk[Women[K]];auto& M=V.Folk[Men[K]];
            W.Partner=int16(Men[K]);M.Partner=int16(Women[K]);
            W.House=M.House=Heredity.Kinds[W.Kind].House==EFolkLine::Father?M.Life.Id:W.Life.Id;
            if(Heredity.Chance[W.Kind][M.Kind]>0)Couples.Add({Women[K],Men[K]});
        }
        for(int I:Young){
            if(Couples.IsEmpty())break;
            const auto C=Couples[R.RandRange(0,Couples.Num()-1)];
            auto& F=V.Folk[I];
            F.Mother=int16(C.Key);F.Sire=int16(C.Value);
            F.Life.Parent=V.Folk[C.Key].Life.Id;F.Father=V.Folk[C.Value].Life.Id;
            Conceive(V.Folk[C.Key],V.Folk[C.Value],V.Folk[C.Key].House,V.Folk[C.Value].House,F,Line);
            for(int Parent:{C.Key,C.Value}){
                auto& Slot=V.Folk[Parent].Child;
                if(Slot<0||V.Folk[Slot].Life.Born<F.Life.Born)Slot=int16(I);
            }
        }
        V.Founders=V.Living=Members;
        V.Beds=Members*L.FounderBedsPerHead;
        if(Rules->HouseholdBeds){
            // The founders' beds stand in their households: each founder brings their share to the roof they sleep under.
            TArray<int16,TInlineAllocator<512>> Under;
            for(int I=0;I<V.Folk.Num();I++)Under.Add(int16(HouseholdOf(V,I)));
            for(const int16 H:Under)V.Folk[H].Beds+=float(L.FounderBedsPerHead);
            Homes(V);
        }
        // Founders' meters: spread up to each row's start by a hash of id and row, so no founding draw moves.
        for(auto& F:V.Folk)for(int M=0;M<Rules->Mind.Meters;M++){
            const int Start=Rules->Mind.Needs[Rules->Mind.MeterRow[M]].Start;
            const int Level=int(FolkMix(uint32(F.Life.Id)*0x9e3779b9u^uint32(M+1)*0x4d455452u)%1001u)*Start/1000;
            F.Meter[M]=uint16(Level*MeterFull/1000);
        }
    }
    return Distinct;
}
int FFolkMap::Living() const
{
    int N=0;
    for(const auto& V:Villages)N+=V.Living;
    return N;
}
bool FFolkMap::Busy(const FFolk& F) const
{
    if(!F.Days||F.Option==NoOption)return false;
    const auto A=Rules->Act[F.Option];
    return A==EFolkAct::Make||A==EFolkAct::Teach||A==EFolkAct::Learn||A==EFolkAct::Court;
}
bool FFolkMap::Learn(FFolk& F,int Study)
{
    const uint32 Bit=1u<<Study;
    const bool New=!(F.Known&Bit);
    F.Known|=Bit;
    return New;
}
bool FFolkMap::CanMake(const FSettlement& V,int Product) const
{
    const auto& Rows=Catalogue().Products;
    if(!Rows.IsValidIndex(Product))return false;
    const auto& P=Rows[Product];
    bool Material=false;
    for(int S=0;S<Matter::SubstanceCount;S++)
        if(P.Materials>>S&1)Material|=V.Goods[S]>=P.Samples||V.Supply(S)>=P.Samples;
    if(!Material)return false;
    for(const auto& F:V.Folk)if(F.Alive()&&Adult(F)&&(F.Known>>P.Study&1))return true;
    return false;
}
void FFolkMap::Remove(FSettlement& V,int Slot,EDeath Cause,int Failed,int Part)
{
    auto& F=V.Folk[Slot];
    if(!F.Alive())return;
    if(Dying)Dying(V,Slot,Cause);
    // Close kin hear it while the dying are still among the living (their regard is read before it fades).
    if(Hangs(ETieEvent::Bereaved)||Hangs(ETieEvent::Orphaned))Grieve(V,Slot);
    auto Notify=[&](int16 Other){if(V.Folk.IsValidIndex(Other)&&V.Folk[Other].Alive())V.Folk[Other].Flags|=EventFlag;};
    if(V.Folk.IsValidIndex(F.Partner)&&V.Folk[F.Partner].Partner==Slot){V.Folk[F.Partner].Partner=-1;Notify(F.Partner);}
    if(V.Folk.IsValidIndex(F.Target)&&V.Folk[F.Target].Target==Slot&&V.Folk[F.Target].Alive()){
        auto& Other=V.Folk[F.Target];
        Other.Target=-1;Other.Days=0;Notify(F.Target);
    }
    if(V.Folk.IsValidIndex(F.Child)&&(V.Folk[F.Child].Life.Parent==F.Life.Id||V.Folk[F.Child].Father==F.Life.Id))Notify(F.Child);
    Note(V,EFolkEvent::Death,F.Life.Id,int(Cause));
    // Belongings pass by the inheritance rows (without rows: food to the granary, as before ties).
    Inherit(V,Slot);
    F.Food=0;F.Tools=F.Baskets=0;
    // The ties they held go with them; ties others hold toward them stay and fade.
    if(F.Flags&FFolk::TieFlag){
        int Last=0;
        const int First=V.TieRange(F.Life.Id,Last);
        V.Ties.RemoveAt(First,Last-First,EAllowShrinking::No);
        F.Flags&=~FFolk::TieFlag;
        V.TiesMoved=1;
    }
    // The ledger keeps the line: sorted by id, so tracing a parent is a binary search.
    const FFolkDeath Entry{F.Life.Id,F.Life.Parent,F.Father,F.House,F.Life.Born,Day,F.Kind,uint8(Cause),
        uint8(Failed>=0?Failed:255),uint8(Part>=0?Part:255),F.Sex};
    V.Dead.Insert(Entry,Algo::LowerBoundBy(V.Dead,Entry.Id,&FFolkDeath::Id));
    // Their memories go with them.
    if(F.Flags&FFolk::MemoryFlag){
        int Last=0;
        const int First=V.MemoryRange(F.Life.Id,Last);
        V.Memories.RemoveAt(First,Last-First,EAllowShrinking::No);
        F.Flags&=~FFolk::MemoryFlag;
    }
    // The body goes with them: their marks leave the village list.
    if(F.Flags&FFolk::BodyFlag){
        const int First=Algo::LowerBoundBy(V.Marks,F.Life.Id,&FFolkMark::Who);
        int Last=First;
        while(Last<V.Marks.Num()&&V.Marks[Last].Who==F.Life.Id)++Last;
        V.Marks.RemoveAt(First,Last-First,EAllowShrinking::No);
        V.Bodies.Remove(F.Life.Id);
        F.Flags&=~FFolk::BodyFlag;
    }
    F.Life.Id=0;F.Partner=F.Target=-1;F.Days=0;
    V.Living--;V.Deaths[int(Cause)]++;
    V.Vacant.Add(int16(Slot));Rehouse(V);
}
double FFolkMap::Output(const FFolk& F,int Trade,EBodyRule Rule) const
{
    const auto& L=FolkLaw;
    return (1.+F.Skill[Trade]/255.*L.SkillBonus)*(1.+(F.Tools?Rules->Bonus[int(EFolkEffect::Tools)]:0.))*(1.-F.Tired/255.*L.TiredDrag)*
        Scale(F,Rule);
}
double FFolkMap::Scale(const FFolk& F,EBodyRule Rule) const
{
    const EFolkScale T=TraitOf[int(Rule)];
    double M=T==EFolkScale::Count?1.:Scale(F,T);
    if(const auto* B=BodyOf(F))M*=B->Factor[int(Rule)];
    // Mood moves a rule only where a folk-mind.json row names it: toward its low factor when low, its high when high.
    const auto& Mind=Catalogue().Mind;
    if(Mind.MoodRuleBits>>int(Rule)&1&&F.Mood){
        const bool High=F.Mood>0;
        M*=1.+((High?Mind.RuleHigh:Mind.RuleLow)[int(Rule)]-1.)*MoodShare(F,High);
    }
    return M;
}
// ---- Bodies. Marks are the elk's body events at folk scale; FolkEvaluate turns them into capacities. ----
bool FFolkMap::AddMark(FSettlement& V,const FFolkMark& M)
{
    auto& L=V.Marks;
    if(!M.Severity||uint8(M.Kind)>=uint8(EMark::Count))return false;
    const int First=Algo::LowerBoundBy(L,M.Who,&FFolkMark::Who);
    int Last=First;
    while(Last<L.Num()&&L[Last].Who==M.Who)++Last;
    // A lost part takes nothing more; a loss clears what was on that part.
    for(int I=First;I<Last;I++)if(L[I].Part==M.Part&&L[I].Kind==EMark::Loss&&M.Kind!=EMark::Immune)return false;
    if(M.Kind==EMark::Loss){
        for(int I=Last-1;I>=First;I--)if(L[I].Part==M.Part&&L[I].Kind!=EMark::Immune){L.RemoveAt(I,1,EAllowShrinking::No);--Last;}
        L.Insert(M,Last);
        return true;
    }
    for(int I=First;I<Last;I++){
        auto& O=L[I];
        if(O.Kind!=M.Kind)continue;
        switch(M.Kind){
        case EMark::Sick: case EMark::Immune:
            if(O.Row!=M.Row||O.Part!=M.Part)continue;
            if(M.Severity<=O.Severity)return false;
            O.Severity=M.Severity;O.Day=M.Day;return true;
        default:
            if(O.Part!=M.Part)continue;
            O.Severity=uint8(FMath::Min(255,O.Severity+M.Severity));O.Day=M.Day;O.Row=M.Row;return true;
        }
    }
    L.Insert(M,Last);
    return true;
}
void FFolkMap::Refresh(FSettlement& V,int Slot)
{
    auto& F=V.Folk[Slot];
    const auto Marks=V.MarksOf(F.Life.Id);
    if(Marks.IsEmpty()){V.Bodies.Remove(F.Life.Id);F.Flags&=~FFolk::BodyFlag;return;}
    auto& B=V.Bodies.FindOrAdd(F.Life.Id);
    B.Slot=int16(Slot);
    FolkEvaluate(Rules->Body,Plan(F),F.Sex,Marks.GetData(),Marks.Num(),B);
    F.Flags|=FFolk::BodyFlag;
}
bool FFolkMap::Settle(FSettlement& V,int Slot,EDeath Cause)
{
    Refresh(V,Slot);
    const auto* B=BodyOf(V.Folk[Slot]);
    if(!B||B->Failed<0)return false;
    Remove(V,Slot,Cause,B->Failed,B->FailedPart);
    return true;
}
bool FFolkMap::Hurt(FSettlement& V,int Slot,const FFolkMark& Mark,EDeath Cause,int32 From)
{
    if(!V.Folk.IsValidIndex(Slot)||!V.Folk[Slot].Alive())return false;
    FFolkMark M=Mark;
    M.Who=V.Folk[Slot].Life.Id;M.Day=Day;
    if(!AddMark(V,M))return false;
    if(Marked)Marked(V,M,From);
    return Settle(V,Slot,Cause);
}
bool FFolkMap::Resting(const FFolk& F) const
{
    return Unable(F)||!F.Days||F.Option==NoOption||Rules->Act[F.Option]==EFolkAct::Rest;
}
int FFolkMap::HealDays(const FFolk& F,const FFolkMark& M) const
{
    const auto& A=Catalogue().Body;
    const auto& P=A.Plans[Plan(F)];
    const double Heal=Scale(F,EFolkScale::Risk)*(Resting(F)?A.HealRest:1.)*(F.Life.Lean?A.HealUnfed:1.);
    double PerDay=0; // severity units healed a day
    switch(M.Kind){
    case EMark::Wound: case EMark::Bleed: PerDay=255./P.Parts[M.Part].RecoveryDays*Heal;break;
    case EMark::Sick: PerDay=255.*A.Illnesses[M.Row].Severity/A.Illnesses[M.Row].Days*Heal;break;
    case EMark::Immune: return M.Severity;
    default: return -1;
    }
    const int Step=FMath::Max(1,FMath::RoundToInt(PerDay));
    int Rising=0,Severity=M.Severity;
    if(M.Kind==EMark::Sick&&Day-M.Day<A.Illnesses[M.Row].RiseDays){
        // Still worsening: the days left to its peak, then the peak to heal.
        Rising=A.Illnesses[M.Row].RiseDays-(Day-M.Day);
        Severity=FMath::Max(Severity,int(ToByte(A.Illnesses[M.Row].Severity/Scale(F,EFolkScale::Risk))));
    }
    return Rising+(Severity+Step-1)/Step;
}
double FFolkMap::InjuryChance(const FFolk& F,bool Grown) const
{
    const auto& A=Rules->Body;
    int Row=A.AnyRow;
    if(!Grown)Row=A.ChildRow;
    else if(F.Days&&F.Option!=NoOption&&A.InjuryOfAct[int(Rules->Act[F.Option])]>=0)Row=A.InjuryOfAct[int(Rules->Act[F.Option])];
    const auto& L=FolkLaw;
    return A.Injuries[Row].PerYear/DaysPerYear*(F.Tired>=255?L.ExhaustedRisk:1.)*(!Grown&&F.Care?L.CaredChildRisk:1.);
}
double FFolkMap::InjuryChance(const FFolk& F,bool Grown,int Act,double Exposure) const
{
    // A mishap is the critical failure of the deed in hand: a checked deed's own row is at risk only by its degree's harm.
    const auto& A=Rules->Body;
    const int Row=Grown&&Act>=0&&Act<32?A.InjuryOfAct[Act]:-1;
    if(Row<0)return InjuryChance(F,Grown);
    return A.Injuries[Row].PerYear/DaysPerYear*Exposure*(F.Tired>=255?FolkLaw.ExhaustedRisk:1.);
}
double FFolkMap::WearAt(int Lived,int Row) const
{
    const auto& W=Rules->Body.Wear[Row];
    return W.PerYear*FMath::Exp((double(Lived)/DaysPerYear-W.OnsetYears)/W.ScaleYears)/DaysPerYear;
}
bool FFolkMap::Injure(FSettlement& V,int Slot,bool Grown,FRandomStream& Dice,int ByRow,int ByDoing)
{
    const auto& A=Rules->Body;
    auto& F=V.Folk[Slot];
    int Row=A.AnyRow;
    if(ByRow>=0)Row=ByRow;
    else if(!Grown)Row=A.ChildRow;
    else if(F.Days&&F.Option!=NoOption&&A.InjuryOfAct[int(Rules->Act[F.Option])]>=0)Row=A.InjuryOfAct[int(Rules->Act[F.Option])];
    const auto& J=A.Injuries[Row];
    const int PlanIndex=Plan(F);
    const auto& P=A.Plans[PlanIndex];
    // Where it lands: the row's parts by their exposure; how bad: skewed toward the mild.
    double Pick=Dice.FRand()*J.Total[PlanIndex];
    int Part=0;
    for(int K=0;K<P.Parts.Num();K++){
        if(J.Weight[PlanIndex][K]<=0)continue;
        Part=K;
        if((Pick-=J.Weight[PlanIndex][K])<0)break;
    }
    const double S=J.SevLow+(J.SevHigh-J.SevLow)*FMath::Pow(double(Dice.FRand()),double(A.Skew));
    const int32 Id=F.Life.Id;
    Tally().Injuries++;
    Note(V,EFolkEvent::Injured,Id,Part,ToByte(S));
    auto Land=[&](EMark Kind,int On,double Severity,int RowByte){
        const FFolkMark M{Id,Day,uint8(On),Kind,ToByte(Severity),uint8(RowByte)};
        if(M.Severity&&AddMark(V,M)&&Marked)Marked(V,M,0);
    };
    if(S>=A.DestroyAt){Land(EMark::Loss,Part,1.,Row);Tally().Losses++;}
    else if(S>=A.ScarFrom){Land(EMark::Wound,Part,S*(1.-A.ScarShare),Row);Land(EMark::Scar,Part,S*A.ScarShare,Row);}
    else Land(EMark::Wound,Part,S,Row);
    // Severe damage bleeds into the pool part; the bleed remembers the part that bled.
    if(S>=A.BleedAt&&P.Pool>=0){Land(EMark::Bleed,P.Pool,(S-A.BleedAt)/(1.-A.BleedAt)*A.BleedMax,Part);Tally().Bleeds++;}
    const int Doing=ByDoing>-2?ByDoing:F.Days&&F.Option!=NoOption?F.Option:INDEX_NONE; // what they were doing when it happened
    if(Settle(V,Slot,EDeath::Injury))return true;
    if(Hangs(ETieEvent::Injured))Happen(V,ETieEvent::Injured,INDEX_NONE,Slot,0,0,-1,Doing);
    return false;
}
bool FFolkMap::WearDown(FSettlement& V,int Slot,int Lived,FRandomStream& Dice)
{
    const auto& A=Rules->Body;
    if(A.Wear.IsEmpty())return false;
    auto& F=V.Folk[Slot];
    const int PlanIndex=Plan(F);
    double Total=0;
    for(int R=0;R<A.Wear.Num();R++)Total+=WearAt(Lived,R);
    double Pick=Dice.FRand()*Total;
    int Row=A.Wear.Num()-1;
    for(int R=0;R<A.Wear.Num();R++)if((Pick-=WearAt(Lived,R))<0){Row=R;break;}
    const uint32 Parts=A.Wear[Row].Parts[PlanIndex];
    int Which=Dice.RandRange(0,FMath::CountBits(Parts)-1);
    uint32 B=Parts;
    while(Which-->0)B&=B-1;
    const int Part=FMath::CountTrailingZeros(B);
    Tally().Wears++;
    return Hurt(V,Slot,{F.Life.Id,Day,uint8(Part),EMark::Wear,A.Wear[Row].Step,uint8(Row)},EDeath::Wear);
}
bool FFolkMap::Catch(FSettlement& V,int Slot,int Row,int32 From,FRandomStream* Dice)
{
    const auto& A=Rules->Body;
    auto& F=V.Folk[Slot];
    if(!F.Alive())return false;
    const auto& S=A.Illnesses[Row];
    for(const auto& M:V.MarksOf(F.Life.Id))if((M.Kind==EMark::Sick||M.Kind==EMark::Immune)&&M.Row==Row)return false;
    // Hardiness lowers both the chance (the caller's roll) and how hard it strikes. It starts at its first
    // day's share of the peak and worsens over its rise days.
    const int Peak=ToByte(S.Severity/Scale(F,EFolkScale::Risk));
    const uint8 Severity=uint8(S.RiseDays>0?FMath::Max(1,(Peak+S.RiseDays-1)/S.RiseDays):Peak);
    const int32 Id=F.Life.Id;
    for(uint32 B=S.Parts[Plan(F)];B;B&=B-1){
        const FFolkMark M{Id,Day,uint8(FMath::CountTrailingZeros(B)),EMark::Sick,Severity,uint8(Row)};
        if(AddMark(V,M)&&Marked)Marked(V,M,From);
    }
    Tally().Caught++;Tally().Passed+=From!=0;
    Note(V,EFolkEvent::Caught,Id,Row,From);
    if(Settle(V,Slot,EDeath::Sickness))return true;
    if(Hangs(ETieEvent::FellIll))Happen(V,ETieEvent::FellIll,INDEX_NONE,Slot,0,0,-1,Row);
    return false;
}
void FFolkMap::Heal(FSettlement& V,FRandomStream& Dice)
{
    if(V.Marks.IsEmpty())return;
    const auto& A=Rules->Body;
    struct FCatch {int16 Slot;uint8 Row;int32 From;};
    TArray<FCatch,TInlineAllocator<16>> Catches;
    TArray<int16,TInlineAllocator<64>> Dirty;
    TArray<FFolkMark,TInlineAllocator<16>> Immune;
    auto& L=V.Marks;
    int Out=0;
    int32 Who=0;
    int16 Slot=-1;
    double Heal=1,Hardy=1,Fester=1;
    int PlanIndex=0;
    // Mending a body (folk-checks.json mend row): a check per person on the first day's wound, bleed or sickness that
    // heals; its yield is the day's healing pace and its harm the chance an open wound festers (the hardiness trait
    // stops scaling those two; it still sets how hard a sickness bites and how easily one is caught).
    const auto* Mends=Rules->Checks.Find(ECheckUse::Mend);
    bool Mended=false;
    uint32 Spread=0; // illness rows this person already passed on today
    for(int I=0;I<L.Num();I++){
        FFolkMark M=L[I];
        if(M.Who!=Who){
            Who=M.Who;Spread=0;
            const auto* B=V.Bodies.Find(Who);
            Slot=B?B->Slot:int16(-1);
            if(Slot<0||!V.Folk.IsValidIndex(Slot)||V.Folk[Slot].Life.Id!=Who){L[Out++]=M;continue;} // kept as is; Valid() reports it
            const auto& F=V.Folk[Slot];
            Hardy=Scale(F,EFolkScale::Risk);
            Heal=(Mends?1.:Hardy)*(Resting(F)?A.HealRest:1.)*(F.Life.Lean?A.HealUnfed:1.);
            Fester=1;Mended=false;
            PlanIndex=Plan(F);
        }
        if(Slot<0){L[Out++]=M;continue;}
        if(Mends&&!Mended&&(M.Kind==EMark::Wound||M.Kind==EMark::Bleed||M.Kind==EMark::Sick)){
            const auto& D=Mends->Of(Check(V,V.Folk[Slot],*Mends,-1,Mends->Dc,Dice).Degree);
            Heal*=D.Yield;Fester=D.Harm;Mended=true;
        }
        const auto& P=A.Plans[PlanIndex];
        double PerDay=0;
        int Rise=-1; // a sickness still worsening: severity added today
        switch(M.Kind){
        case EMark::Wound:
            // An open wound can fester: a wound-caused illness.
            for(int R=0;R<A.Illnesses.Num();R++){
                const auto& S=A.Illnesses[R];
                if(S.Cause==ECatch::Wound&&M.Severity>=S.WoundFrom*255&&Dice.FRand()<(Mends?S.Catch*Fester:S.Catch/Hardy))Catches.Add({Slot,uint8(R),0});
            }
            PerDay=255./P.Parts[M.Part].RecoveryDays;break;
        case EMark::Bleed: PerDay=255./P.Parts[M.Part].RecoveryDays;break;
        case EMark::Sick:{
            const auto& S=A.Illnesses[M.Row];
            PerDay=255.*S.Severity/S.Days;
            // Worsening: a step toward the peak each day of the rise (a mending lowers where it ends).
            if(Day-M.Day<S.RiseDays){
                const int Peak=ToByte(S.Severity/Hardy);
                Rise=FMath::Max(1,(Peak+S.RiseDays-1)/S.RiseDays);
                Rise=FMath::Min(Rise,FMath::Max(0,Peak-M.Severity));
            }
            // A sick person passes it to their household and a few sampled neighbours: a bounded search.
            if(S.Passes>0&&!(Spread>>M.Row&1)){
                Spread|=1u<<M.Row;
                const auto& F=V.Folk[Slot];
                const int16 Home[]={F.Partner,F.Mother,F.Sire,F.Child,F.Kept};
                auto Meet=[&](int C){
                    if(C!=Slot&&V.Folk.IsValidIndex(C)&&V.Folk[C].Alive()&&Dice.FRand()<S.Passes/Scale(V.Folk[C],EFolkScale::Risk))
                        Catches.Add({int16(C),M.Row,Who});
                };
                for(int16 H:Home)Meet(H);
                for(int K=0;K<S.Contacts;K++)Meet(Dice.RandRange(0,V.Folk.Num()-1));
            }
            break;
        }
        case EMark::Immune: PerDay=1./FMath::Max(Heal,1e-6);break; // a day a day
        default: L[Out++]=M;continue; // scars, losses and wear stay
        }
        if(Rise>=0){
            if(Rise>0){M.Severity=uint8(M.Severity+Rise);if(Dirty.IsEmpty()||Dirty.Last()!=Slot)Dirty.Add(Slot);}
            L[Out++]=M;continue;
        }
        const int Step=FMath::Max(1,FMath::RoundToInt(PerDay*Heal));
        if(M.Kind!=EMark::Immune&&(Dirty.IsEmpty()||Dirty.Last()!=Slot))Dirty.Add(Slot); // only healing changes a body
        if(M.Severity>Step){M.Severity=uint8(M.Severity-Step);L[Out++]=M;continue;}
        if(M.Kind==EMark::Immune&&(Dirty.IsEmpty()||Dirty.Last()!=Slot))Dirty.Add(Slot); // the last mark may go
        // Healed.
        if(M.Kind==EMark::Sick){
            const auto& S=A.Illnesses[M.Row];
            bool Last=true; // the last part of this illness to clear
            for(int J=I+1;J<L.Num()&&L[J].Who==Who;J++)Last&=!(L[J].Kind==EMark::Sick&&L[J].Row==M.Row);
            for(int J=0;J<Out;J++)Last&=!(L[J].Who==Who&&L[J].Kind==EMark::Sick&&L[J].Row==M.Row);
            if(Last){
                if(S.ImmuneDays>0)Immune.Add({Who,Day,0,EMark::Immune,uint8(S.ImmuneDays),M.Row});
                Tally().Recovered++;Note(V,EFolkEvent::Recovered,Who,M.Row,1);
                if(Hangs(ETieEvent::Recovered))Happen(V,ETieEvent::Recovered,INDEX_NONE,Slot,0,0,-1,M.Row);
            }
        }else if(M.Kind==EMark::Wound){Tally().Recovered++;Note(V,EFolkEvent::Recovered,Who,M.Part,0);}
    }
    L.SetNum(Out,EAllowShrinking::No);
    for(const auto& M:Immune)AddMark(V,M);
    // Healing never kills; a sickness at its worst can.
    for(int16 S:Dirty)if(V.Folk[S].Alive())Settle(V,S,EDeath::Sickness);
    for(const auto& C:Catches)if(V.Folk[C.Slot].Alive())Catch(V,C.Slot,C.Row,C.From);
}
void FFolkMap::Mend(FSettlement& V,double Share,TArray<int16>& Eased,int32 Only)
{
    const auto& A=Rules->Body;
    TArray<int16,TInlineAllocator<64>> Dirty;
    TArray<FFolkMark,TInlineAllocator<16>> Immune;
    auto& L=V.Marks;
    int Out=0;
    for(int I=0;I<L.Num();I++){
        FFolkMark M=L[I];
        if((!Only||M.Who==Only)&&(M.Kind==EMark::Wound||M.Kind==EMark::Bleed||M.Kind==EMark::Sick)){
            if(const auto* B=V.Bodies.Find(M.Who);B&&(Dirty.IsEmpty()||Dirty.Last()!=B->Slot))Dirty.Add(B->Slot);
            M.Severity=uint8(FMath::RoundToInt(M.Severity*(1.-Share)));
            Tally().Mended++;
            if(!M.Severity){
                if(M.Kind==EMark::Sick&&A.Illnesses[M.Row].ImmuneDays>0)Immune.Add({M.Who,Day,0,EMark::Immune,uint8(A.Illnesses[M.Row].ImmuneDays),M.Row});
                continue;
            }
        }
        L[Out++]=M;
    }
    L.SetNum(Out,EAllowShrinking::No);
    for(const auto& M:Immune)AddMark(V,M);
    for(int16 S:Dirty)if(V.Folk.IsValidIndex(S)&&V.Folk[S].Alive()){Refresh(V,S);Eased.AddUnique(S);}
}
void FFolkMap::Rebuild()
{
    for(auto& V:Villages){
        V.Bodies.Reset();
        TMap<int32,int16> SlotOf;
        for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive()){V.Folk[I].Flags&=~FFolk::BodyFlag;SlotOf.Add(V.Folk[I].Life.Id,int16(I));}
        int32 Last=0;
        for(const auto& M:V.Marks)if(M.Who!=Last){
            Last=M.Who;
            if(const int16* S=SlotOf.Find(M.Who))Refresh(V,*S);
        }
    }
}
// ---- Ties. Regard as a running sum of remembered events that fades (RimWorld opinions, Crusader Kings opinion
// modifiers); the base comes from kinship and is derived on every read. ----
void FFolkMap::Note(FSettlement& V,EFolkEvent Kind,int Who,int Detail,int Whom,float Amount)
{
    V.Note(Day,Kind,Who,Detail,Whom,Amount);
    if(Told)Told(V,V.Events[(V.EventNext+FFolkLaw::Events-1)%FFolkLaw::Events]);
}
int FFolkMap::BaseRegard(const FSettlement& V,const FFolk& H,int32 Target,int Hint) const
{
    const auto& B=Catalogue().Ties.Base;
    const int32 Id=TieId(Target);
    switch(TieKind(Target)){
    case ETieTarget::House: return Id==H.House?B[int(ETieKin::House)]:0;
    case ETieTarget::Village: return B[int(ETieKin::Village)];
    case ETieTarget::God: return 0;
    default: break;
    }
    if(Id==H.Life.Id)return 0;
    int Best=B[int(ETieKin::Village)];
    auto Take=[&](ETieKin K){Best=FMath::Max(Best,B[int(K)]);};
    if(Linked(V,H.Partner,Id))Take(ETieKin::Partner);
    if(Id==H.Life.Parent||Id==H.Father)Take(ETieKin::Parent);
    // The target's parents and house: the living record when the hint holds them, else the ledger.
    int32 Mother=0,Father=0,House=0;
    if(Linked(V,int16(Hint),Id)){const auto& T=V.Folk[Hint];Mother=T.Life.Parent;Father=T.Father;House=T.House;}
    else if(const auto* D=V.Known(Id)){Mother=D->Mother;Father=D->Father;House=D->House;}
    if(Mother==H.Life.Id||Father==H.Life.Id)Take(ETieKin::Child);
    if((Mother&&Mother==H.Life.Parent)||(Father&&Father==H.Father))Take(ETieKin::Sibling);
    if(House&&House==H.House)Take(ETieKin::House);
    return Best;
}
int FFolkMap::Stored(const FFolk& H,const FFolkTie& T) const
{
    const auto& X=Catalogue().Ties;
    const int S=T.Strength;
    if(!S||Day<=T.Day)return S;
    const auto& F=X.Fade[int(TieKind(T.Target))];
    double Rate=S>0?F.Up:F.Down;
    if(F.Axis>=0)Rate*=FMath::Max(X.MinFade,1.+(S>0?F.UpScale:F.DownScale)*H.Soul.Q[F.Axis]/1000.);
    const int Lost=FMath::FloorToInt(Rate*(Day-T.Day));
    return S>0?FMath::Max(0,S-Lost):FMath::Min(0,S+Lost);
}
int FFolkMap::StoredToward(const FSettlement& V,const FFolk& H,int32 Target) const
{
    if(!(H.Flags&FFolk::TieFlag))return 0;
    for(const auto& T:V.TiesOf(H.Life.Id))if(T.Target==Target)return Stored(H,T);
    return 0;
}
int FFolkMap::Regard(const FSettlement& V,const FFolk& H,int32 Target,int Hint) const
{
    const int Max=Catalogue().Ties.Max;
    return FMath::Clamp(BaseRegard(V,H,Target,Hint)+StoredToward(V,H,Target),-Max,Max);
}
void FFolkMap::Word(FSettlement& V,const FFolk& H,int32 Target,int Before,int After)
{
    const auto& X=Catalogue().Ties;
    if(Before>X.Resent&&After<=X.Resent){Tally().Grudges++;Note(V,EFolkEvent::Grudge,H.Life.Id,int(TieKind(Target)),Target,float(After));}
    else if(Before<X.Close&&After>=X.Close){Tally().Bonds++;Note(V,EFolkEvent::Bond,H.Life.Id,int(TieKind(Target)),Target,float(After));}
}
void FFolkMap::Tie(FSettlement& V,int Holder,int32 Target,double Delta,int Hint,double Esteem)
{
    const auto& X=Catalogue().Ties;
    if(X.Cap<=0||!V.Folk.IsValidIndex(Holder)||!V.Folk[Holder].Alive()||!FMath::IsFinite(Delta))return;
    auto& H=V.Folk[Holder];
    const bool Person=TieKind(Target)==ETieTarget::Person;
    if(Person&&(Target==H.Life.Id||Target<=0))return;
    int Last=0;
    const int First=V.TieRange(H.Life.Id,Last);
    int Found=INDEX_NONE;
    for(int I=First;I<Last;I++)if(V.Ties[I].Target==Target){Found=I;break;}
    const int Before=Found>=0?Stored(H,V.Ties[Found]):0;
    const int After=FMath::Clamp(FMath::RoundToInt(Before+Delta),-X.Max,X.Max);
    if(Found<0&&!After)return;
    // Esteem: what was held plus what this move adds, never more than the positive stored part; kept as its share.
    const int Held=Found>=0?TieEsteem(Before,V.Ties[Found].Share):0;
    const double Now=FMath::Clamp(Held+(FMath::IsFinite(Esteem)?Esteem:0.),0.,double(FMath::Max(0,After)));
    const uint8 Share=After>0?uint8(FMath::Clamp(FMath::RoundToInt(Now*255./After),0,255)):0;
    Tally().TieMoves++;V.TiesMoved=1;
    if(Found>=0){
        if(!After){V.Ties.RemoveAt(Found,1,EAllowShrinking::No);if(Last-First==1)H.Flags&=~FFolk::TieFlag;}
        else{auto& T=V.Ties[Found];T.Strength=int16(After);T.Day=Day;T.Share=Share;if(Person&&Hint>=0)T.Slot=int16(Hint);}
    }else{
        const FFolkTie New(H.Life.Id,Target,Day,int16(After),int16(Person?Hint:-1),Share);
        if(Last-First>=X.Cap){
            // Full: the weakest leaves, and only for something stronger. The new tie takes its place and is
            // moved within the holder's few ties to keep the order (no shift of the village list).
            int Weak=First,Least=MAX_int32;
            for(int I=First;I<Last;I++){const int A=FMath::Abs(Stored(H,V.Ties[I]));if(A<Least){Least=A;Weak=I;}}
            if(FMath::Abs(After)<=Least)return;
            Tally().TieEvictions++;
            V.Ties[Weak]=New;
            while(Weak>First&&V.Ties[Weak-1].Target>Target){Swap(V.Ties[Weak-1],V.Ties[Weak]);--Weak;}
            while(Weak+1<Last&&V.Ties[Weak+1].Target<Target){Swap(V.Ties[Weak+1],V.Ties[Weak]);++Weak;}
        }else{
            int At=First;
            while(At<Last&&V.Ties[At].Target<Target)++At;
            V.Ties.Insert(New,At);Tally().TieInserts++;
        }
        H.Flags|=FFolk::TieFlag;
    }
    // Feed words: only when the move can cross a word for some base (bounds first, the base only then).
    if((Person||TieKind(Target)==ETieTarget::House)&&
       ((After<Before&&Before+X.BaseHigh>X.Resent&&After+X.BaseLow<=X.Resent)||(After>Before&&Before+X.BaseLow<X.Close&&After+X.BaseHigh>=X.Close))){
        const int Base=BaseRegard(V,H,Target,Hint);
        Word(V,H,Target,FMath::Clamp(Base+Before,-X.Max,X.Max),FMath::Clamp(Base+After,-X.Max,X.Max));
    }
}
void FFolkMap::Happen(FSettlement& V,ETieEvent Event,int Doer,int Done,int32 God,double Eased,int Act,int Detail)
{
    const auto& X=Catalogue().Ties;
    Tally().Happened[int(Event)]++;
    if(Happened)Happened(V,Event,Doer,Done,Detail);
    // Memories first: a byRegard feeling reads the regard the holder had before this event moved it.
    const auto& Mind=Catalogue().Mind;
    for(const uint8 R:Mind.MemoryOn[int(Event)]){
        const auto& Row=Mind.Memories[R];
        if(Row.Kin>=0&&Row.Kin!=Detail)continue;
        if(Event==ETieEvent::Act&&Row.Act>=0&&Row.Act!=Act)continue;
        if(Event==ETieEvent::Told&&Row.Holder==ETieRole::Done&&R!=Detail)continue; // the hearer takes the row this story names
        const int Holder=Row.Holder==ETieRole::Doer?Doer:Done,Other=Row.Holder==ETieRole::Doer?Done:Doer;
        if(!V.Folk.IsValidIndex(Holder)||!V.Folk[Holder].Alive())continue;
        const auto& H=V.Folk[Holder];
        double A=Row.Feeling;
        if(Row.Axis>=0)A*=FMath::Max(0.,1.+Row.Scale*H.Soul.Q[Row.Axis]/1000.);
        int32 About=0;
        switch(Row.About){
        case EMemoryAbout::Other:
            if(!V.Folk.IsValidIndex(Other)||!V.Folk[Other].Alive()||Other==Holder)continue;
            About=V.Folk[Other].Life.Id;
            if(Row.ByRegard)A*=Regard(V,H,About,Other)/Mind.RegardUnit;
            break;
        case EMemoryAbout::Detail: if(Detail<0)continue;About=Detail;break;
        case EMemoryAbout::God: About=God;break;
        default: break;
        }
        if(Event==ETieEvent::Act){
            if(Row.Need==ETieNeed::Eased&&Eased<=0)continue;
            const double N=Row.Need==ETieNeed::Food?Hunger(V,H)/1000.:Row.Need==ETieNeed::Eased?Eased:1.;
            A*=Row.Low+(1.-Row.Low)*FMath::Clamp(N,0.,1.);
        }
        const int Feeling=FMath::RoundToInt(A);
        if(Feeling||Row.Feeling==0)Remember(V,Holder,R,About,Feeling); // a feeling scaled to nothing forms no memory
    }
    // Need meters the event eases.
    for(const auto& E:Mind.EaseOn[int(Event)]){
        const auto Role=Mind.Needs[E.Key].Eases[E.Value].Role;
        if(Role!=EEaseRole::Done&&V.Folk.IsValidIndex(Doer)&&V.Folk[Doer].Alive())Ease(V.Folk[Doer],E.Key,E.Value);
        if(Role!=EEaseRole::Doer&&V.Folk.IsValidIndex(Done)&&V.Folk[Done].Alive()&&Done!=Doer)Ease(V.Folk[Done],E.Key,E.Value);
    }
    for(const uint8 R:X.On[int(Event)]){
        const auto& Row=X.Events[R];
        if(Event==ETieEvent::Act&&Row.Act!=Act)continue;
        const int Holder=Row.Holder==ETieRole::Doer?Doer:Done,Other=Row.Holder==ETieRole::Doer?Done:Doer;
        if(!V.Folk.IsValidIndex(Holder)||!V.Folk[Holder].Alive())continue;
        const auto& H=V.Folk[Holder];
        double A=Row.Amount;
        if(Row.Axis>=0)A*=FMath::Max(0.,1.+Row.Scale*H.Soul.Q[Row.Axis]/1000.);
        if(Event==ETieEvent::Act){
            // The need an act row reads: the person's food need now, whether the act eased their body (Eased), or none.
            if(Row.Need==ETieNeed::Eased&&Eased<=0)continue;
            const double N=Row.Need==ETieNeed::Food?Hunger(V,H)/1000.:Row.Need==ETieNeed::Eased?Eased:1.;
            A*=Row.Low+(1.-Row.Low)*FMath::Clamp(N,0.,1.);
        }
        switch(Row.Toward){
        case ETieToward::Village: Tie(V,Holder,TieTarget(ETieTarget::Village,0),A);break;
        case ETieToward::God: Tie(V,Holder,TieTarget(ETieTarget::God,God),A);break;
        default:{
            if(!V.Folk.IsValidIndex(Other)||!V.Folk[Other].Alive()||Other==Holder)break;
            const auto& O=V.Folk[Other];
            const int32 House=TieTarget(ETieTarget::House,O.House);
            if(Row.Toward==ETieToward::House){Tie(V,Holder,House,A);break;}
            // Regard stays inside the house by the holder's soul: warmth toward housemates and outsiders differ.
            double P=A;
            if(P>0&&X.InsideAxis>=0){
                const double K=X.InsideScale*H.Soul.Q[X.InsideAxis]/1000.;
                P*=FMath::Max(0.,O.House==H.House?1.+K:1.-K);
            }
            // The esteem in it: the row's share, times the presence of the one whose deed earned it.
            double Earned=0;
            if(P>0&&Row.Esteem>0){const double K=Scale(O,EFolkScale::Esteem);Earned=P*Row.Esteem*K;Ran(O,EFolkScale::Esteem,K);}
            Tie(V,Holder,O.Life.Id,P,Other,Earned);
            if(Row.House>0)Tie(V,Holder,House,P*Row.House);
            if(Row.Village>0)Tie(V,Holder,TieTarget(ETieTarget::Village,0),A*Row.Village);
        }
        }
    }
}
double FFolkMap::StandingWeight(const FFolk& H) const
{
    const auto& X=Catalogue().Ties;
    return X.StandingAxis>=0?FMath::Max(0.,1.+X.StandingScale*H.Soul.Q[X.StandingAxis]/1000.):1.;
}
int FFolkMap::ShiftBy(const FSettlement& V,const FFolk& H,int W,int Target) const
{
    const auto& X=Catalogue().Ties;
    const auto& R=X.Weights[W];
    // Regard is read against a fellow villager's: a stranger next door moves nothing, kin and history do.
    const int Neutral=X.Base[int(ETieKin::Village)],Max=X.Max;
    const bool Aimed=V.Folk.IsValidIndex(Target)&&V.Folk[Target].Alive();
    if(!R.Village&&!Aimed)return 0; // a row about a person, weighed with nobody in mind
    // The holder's ties are found once; each regard below is its base plus the stored part found among them.
    const TArrayView<const FFolkTie> Held=(H.Flags&FFolk::TieFlag)?V.TiesOf(H.Life.Id):TArrayView<const FFolkTie>();
    auto Toward=[&](int32 Aim,int Hint){
        int Part=0;
        for(const auto& T:Held)if(T.Target==Aim){Part=Stored(H,T);break;}
        return FMath::Clamp(BaseRegard(V,H,Aim,Hint)+Part,-Max,Max);
    };
    double S=0;
    if(R.Village)S+=R.Village*(Toward(TieTarget(ETieTarget::Village,0),INDEX_NONE)-Neutral)/1000.;
    if(Aimed){
        const auto& T=V.Folk[Target];
        if(R.Regard)S+=R.Regard*(Toward(T.Life.Id,Target)-Neutral)/1000.;
        if(R.House)S+=R.House*Toward(TieTarget(ETieTarget::House,T.House),INDEX_NONE)/1000.;
        if(R.Standing)S+=R.Standing*(T.Standing-V.MeanStanding)/X.StandingUnit*StandingWeight(H); // above the village's mean helps, below hurts
        if(R.Parents){
            // The orphan's parents: regard for them stays in the store after they die.
            int Best=INDEX_NONE;bool Any=false;
            const int32 Ids[]={T.Life.Parent,T.Father};const int16 Slots[]={T.Mother,T.Sire};
            for(int K=0;K<2;K++)if(Ids[K]){const int Q=Toward(Ids[K],Slots[K]);Best=Any?FMath::Max(Best,Q):Q;Any=true;}
            if(Any)S+=R.Parents*(Best-Neutral)/1000.;
        }
    }
    return FMath::RoundToInt(S);
}
int FFolkMap::Seek(FSettlement& V,int Slot,EFolkAct Act,TFunctionRef<bool(const FFolk&)> Fits)
{
    const auto& X=Catalogue().Ties;
    const int K=X.SeekOf[int(Act)];
    if(K<0)return INDEX_NONE;
    const auto& S=X.Seeks[K];
    const auto& F=V.Folk[Slot];
    const double Prestige=S.Standing*StandingWeight(F)*1000./X.StandingUnit;
    int Best=INDEX_NONE,Score=0;
    // The holder's tied people (their stored part read once), then the leaders (stored part found among the same ties).
    int16 Seen[FTieCaps::Cap];int Part[FTieCaps::Cap];int Count=0;
    const int Max=X.Max;
    auto Try=[&](int O,int Held){
        const auto& T=V.Folk[O];
        const int Q=FMath::RoundToInt(S.Regard*FMath::Clamp(BaseRegard(V,F,T.Life.Id,O)+Held,-Max,Max)+Prestige*T.Standing);
        if(Q<S.Least||(Best>=0&&Q<=Score)||!Fits(T))return; // the score first: the fit is asked only of a better one
        Best=O;Score=Q;
    };
    if(F.Flags&FFolk::TieFlag)for(const auto& T:V.TiesOf(F.Life.Id)){
        if(TieKind(T.Target)!=ETieTarget::Person||!Linked(V,T.Slot,T.Target)||Count==FTieCaps::Cap)continue;
        Seen[Count]=T.Slot;Part[Count]=Stored(F,T);
        Try(T.Slot,Part[Count++]);
    }
    if(S.Leaders)for(const int16 L:V.Leaders){
        if(L==Slot||!V.Folk.IsValidIndex(L)||!V.Folk[L].Alive())continue;
        bool Done=false;
        for(int I=0;I<Count&&!Done;I++)Done=Seen[I]==L;
        if(!Done)Try(L,0);
    }
    return Best;
}
void FFolkMap::RefreshStanding(FSettlement& V)
{
    TArray<int32,TInlineAllocator<512>> Sum;
    Sum.SetNumZeroed(V.Folk.Num());
    bool Faded=false;
    const bool Esteeming=Catalogue().Ties.StandingEsteem; // standing is others' esteem, or (the old sum) their stored regard
    for(int I=0;I<V.Folk.Num();I++){
        const auto& H=V.Folk[I];
        if(!H.Alive()||!(H.Flags&FFolk::TieFlag))continue;
        int Last=0;
        for(int K=V.TieRange(H.Life.Id,Last);K<Last;K++){
            auto& T=V.Ties[K];
            const int S=Stored(H,T);
            if(!S){T.Strength=0;Faded=true;continue;} // faded to the base: it leaves the store
            if(TieKind(T.Target)==ETieTarget::Person&&Linked(V,T.Slot,T.Target))Sum[T.Slot]+=Esteeming?TieEsteem(S,T.Share):S;
        }
    }
    if(Faded){
        V.Ties.RemoveAll([](const FFolkTie& T){return !T.Strength;});
        for(auto& H:V.Folk)if(H.Alive()&&(H.Flags&FFolk::TieFlag)&&V.TiesOf(H.Life.Id).IsEmpty())H.Flags&=~FFolk::TieFlag;
    }
    for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive())V.Folk[I].Standing=int16(FMath::Clamp(Sum[I],-MAX_int16,int(MAX_int16)));
    V.StandingDay=Day;V.TiesMoved=0;Tally().Refreshes++;
    Lead(V);
}
void FFolkMap::Lead(FSettlement& V) const
{
    const int N=Catalogue().Ties.Leaders;
    V.Leaders.Reset();
    int64 Sum=0;int Count=0;
    for(const auto& F:V.Folk)if(F.Alive()){Sum+=F.Standing;Count++;}
    V.MeanStanding=Count?int(Sum/Count):0;
    for(int I=0;I<V.Folk.Num()&&N>0;I++){
        const auto& F=V.Folk[I];
        if(!F.Alive()||F.Standing<=0)continue;
        int At=V.Leaders.Num();
        while(At>0&&V.Folk[V.Leaders[At-1]].Standing<F.Standing)--At;
        if(At>=N)continue;
        V.Leaders.Insert(int16(I),At);
        if(V.Leaders.Num()>N)V.Leaders.Pop(EAllowShrinking::No);
    }
}
int64 FFolkMap::HouseStanding(const FSettlement& V,int32 House) const
{
    int64 S=0;
    for(const auto& F:V.Folk)if(F.Alive()&&F.House==House)S+=F.Standing;
    return S;
}
void FFolkMap::Heirs(const FSettlement& V,int Slot,TArray<int16,TInlineAllocator<16>>& Out) const
{
    // Person heirs in the order of the rows; the granary ends the list and takes food only.
    Out.Reset();
    const auto& F=V.Folk[Slot];
    const auto& X=Catalogue().Ties;
    auto Add=[&](int O,bool Grown){
        if(O!=Slot&&V.Folk.IsValidIndex(O)&&V.Folk[O].Alive()&&(!Grown||Adult(V.Folk[O]))&&!Out.Contains(int16(O)))Out.Add(int16(O));
    };
    for(int R=0;R<X.Heirs.Num();R++){
        const bool Grown=X.HeirAdult[R];
        switch(X.Heirs[R]){
        case ETieHeir::Partner: if(V.Folk.IsValidIndex(F.Partner)&&V.Folk[F.Partner].Alive()&&V.Folk[F.Partner].Partner==Slot)Add(F.Partner,Grown);break;
        case ETieHeir::Child:{
            TArray<int16,TInlineAllocator<16>> Kids; // eldest first
            for(int I=0;I<V.Folk.Num();I++){
                const auto& C=V.Folk[I];
                if(C.Alive()&&I!=Slot&&(C.Life.Parent==F.Life.Id||C.Father==F.Life.Id))Kids.Add(int16(I));
            }
            Kids.Sort([&](int16 A,int16 B){const auto& P=V.Folk[A];const auto& Q=V.Folk[B];return P.Life.Born!=Q.Life.Born?P.Life.Born<Q.Life.Born:P.Life.Id<Q.Life.Id;});
            for(int16 K:Kids)Add(K,Grown);
            break;
        }
        case ETieHeir::House:{
            int Eldest=INDEX_NONE; // the eldest living member of the house line keeps it
            for(int I=0;I<V.Folk.Num();I++){
                const auto& C=V.Folk[I];
                if(!C.Alive()||I==Slot||C.House!=F.House||(Grown&&!Adult(C)))continue;
                if(Eldest<0||C.Life.Born<V.Folk[Eldest].Life.Born||(C.Life.Born==V.Folk[Eldest].Life.Born&&C.Life.Id<V.Folk[Eldest].Life.Id))Eldest=I;
            }
            if(Eldest>=0)Add(Eldest,Grown);
            break;
        }
        case ETieHeir::Granary: break;
        }
    }
}
void FFolkMap::Inherit(FSettlement& V,int Slot)
{
    auto& F=V.Folk[Slot];
    const auto& X=Catalogue().Ties;
    if(X.Heirs.IsEmpty()){V.Granary+=F.Food;return;} // no rows: as before ties
    TArray<int16,TInlineAllocator<16>> List;
    Heirs(V,Slot,List);
    const double Food=F.Food;
    int Tools=F.Tools,Baskets=F.Baskets;
    if(!List.IsEmpty()){V.Folk[List[0]].Beds+=F.Beds;F.Beds=0;} // the household's beds pass to the first heir
    // Food to the first heir; tools and baskets fill heirs in order up to what a person keeps; the rest is left unused.
    for(int K=0;K<List.Num();K++){
        auto& H=V.Folk[List[K]];
        const int T=FMath::Clamp(FolkLaw.ToolHold-H.Tools,0,Tools),B=FMath::Clamp(FolkLaw.ToolHold-H.Baskets,0,Baskets);
        const double Got=K?0.:Food;
        if(!Got&&!T&&!B&&(K||(Food<=0&&!F.Tools&&!F.Baskets)))continue; // the first heir of any belongings is named, even if none fit
        H.Food+=float(Got);H.Tools=uint8(H.Tools+T);H.Baskets=uint8(H.Baskets+B);Tools-=T;Baskets-=B;
        Tally().Inherited++;
        Note(V,EFolkEvent::Inherited,H.Life.Id,T+16*B,F.Life.Id,float(Got));
        if(Hangs(ETieEvent::Inherited))Happen(V,ETieEvent::Inherited,Slot,List[K]);
    }
    if(List.IsEmpty()){
        V.Granary+=Food;Tally().ToGranary++;
        if(Food>0||Tools||Baskets)Note(V,EFolkEvent::Inherited,0,0,F.Life.Id,float(Food)); // tools no one can hold are lost with them
        return;
    }
    // A share of the regard others held for the dead passes to the first heir: standing can run in a house.
    if(X.RegardShare<=0)return;
    const int Heir=List[0];
    const int32 Dead=F.Life.Id;
    for(int I=0;I<V.Folk.Num();I++){
        const auto& H=V.Folk[I];
        if(I==Slot||I==Heir||!H.Alive()||!(H.Flags&FFolk::TieFlag))continue;
        int S=0,E=0;
        for(const auto& T:V.TiesOf(H.Life.Id))if(T.Target==Dead){S=Stored(H,T);E=TieEsteem(S,T.Share);break;}
        // The esteem in the passed regard: the heir is respected for a share of what the dead was respected for.
        if(S)Tie(V,I,V.Folk[Heir].Life.Id,S*X.RegardShare,Heir,E*X.RegardShare*X.HeirEsteem);
    }
}
void FFolkMap::Raised(FSettlement& V,int Slot)
{
    const auto& X=Catalogue().Ties;
    if(X.Upbringing<=0)return;
    const auto& C=V.Folk[Slot];
    const int16 Parents[]={C.Mother,C.Sire};const int32 Ids[]={C.Life.Parent,C.Father};
    TArray<TPair<int32,int>,TInlineAllocator<16>> Sum; // group and god targets
    for(int P=0;P<2;P++){
        if(!Ids[P]||!Linked(V,Parents[P],Ids[P]))continue;
        const auto& Q=V.Folk[Parents[P]];
        if(!(Q.Flags&FFolk::TieFlag))continue;
        for(const auto& T:V.TiesOf(Q.Life.Id)){
            if(TieKind(T.Target)==ETieTarget::Person)continue;
            const int S=Stored(Q,T);
            auto* E=Sum.FindByPredicate([&](const TPair<int32,int>& Entry){return Entry.Key==T.Target;});
            if(E)E->Value+=S;else Sum.Add({T.Target,S});
        }
    }
    for(const auto& E:Sum)if(E.Value)Tie(V,Slot,E.Key,E.Value*X.Upbringing*.5);
}
void FFolkMap::Practice(FFolk& F,int Trade,double Gain) const
{
    auto& S=F.Skill[Trade];
    S=uint8(FMath::Min(255,S+FMath::CeilToInt(FolkLaw.PracticePerDay*Gain*(255-S)/255.)));
}
void FFolkMap::Conceive(const FFolk& Mother,const FFolk& Father,int MotherHouse,int FatherHouse,FFolk& Child,FRandomStream& Genes) const
{
    const auto& H=Rules->Heredity;
    H.Inherit(Mother,Father,Child,Genes);
    Child.House=H.Kinds[Child.Kind].House==EFolkLine::Father?FatherHouse:MotherHouse;
}
void FFolkMap::Lineage(const FSettlement& V,const FFolk& F,int32 (&Out)[FFolkCaps::Lineage]) const
{
    Out[0]=F.Life.Id;Out[1]=F.Life.Parent;Out[2]=F.Father;
    for(int K=3;K<FFolkCaps::Lineage;K++)Out[K]=0;
    // Each parent's parents: from the living record when the slot still holds that parent, else the ledger.
    const int16 Slots[2]={F.Mother,F.Sire};
    for(int P=0;P<2;P++){
        const int32 Id=Out[1+P];
        if(!Id)continue;
        if(Linked(V,Slots[P],Id)){const auto& Q=V.Folk[Slots[P]];Out[3+P*2]=Q.Life.Parent;Out[4+P*2]=Q.Father;}
        else if(const auto* D=V.Known(Id)){Out[3+P*2]=D->Mother;Out[4+P*2]=D->Father;}
    }
}
bool FFolkMap::Kin(const FSettlement& V,const FFolk& A,const FFolk& B) const
{
    // Barred when the two share an ancestor within the bar (self counts): 1 covers parent, child and
    // (half-)siblings; 2 adds grandparents, aunts, uncles and first cousins. At most 7 x 7 id compares.
    const auto& K=Rules->Heredity.Kinds;
    const int Bar=FMath::Max(K[A.Kind].KinBar,K[B.Kind].KinBar);
    if(!Bar)return false;
    const int Span=Bar>=2?FFolkCaps::Lineage:3;
    int32 X[FFolkCaps::Lineage],Y[FFolkCaps::Lineage];
    Lineage(V,A,X);Lineage(V,B,Y);
    for(int I=0;I<Span;I++)if(X[I])for(int J=0;J<Span;J++)if(X[I]==Y[J])return true;
    return false;
}
void FFolkMap::Reveal(FSettlement& V,FFolk& F,int Substance)
{
    const int Level=F.Handled[Substance]/FolkLaw.HandlingPerLevel;
    for(int Stage=1;Stage<=2;Stage++)if(Matter::Substances[Substance]->Study(Level,Stage)&&Learn(F,StudyOf(Substance,Stage))){
        Tally().Discoveries++;
        Note(V,EFolkEvent::Discovery,F.Life.Id,StudyOf(Substance,Stage));
        if(Hangs(ETieEvent::Discovered))Happen(V,ETieEvent::Discovered,INDEX_NONE,int(&F-V.Folk.GetData()),0,0,-1,StudyOf(Substance,Stage));
    }
}
void FFolkMap::Decided(const FSettlement& V,FFolk& F,const FSoulVerdict& Verdict,TConstArrayView<FSoulChoice> Choices,int Standing,int Situation) const
{
    F.Pick=Verdict.HasPick?uint8(Verdict.Pick.Option):NoOption;
    F.Runner=Verdict.HasRunnerUp?uint8(Verdict.RunnerUp.Option):NoOption;
    F.Margin=int16(FMath::Clamp(Verdict.Margin,-MAX_int16,int(MAX_int16)));
    F.Reason=uint8(Verdict.Reason);
    if(Audit)Audit(V,F,Choices,Standing,Situation);
}
int FFolkMap::EffectNeed(const FSettlement& V,const FFolk& F,EFolkEffect Effect) const
{
    switch(Effect){
    case EFolkEffect::Tools: return F.Tools?F.Tools<FolkLaw.ToolHold?300:0:1000;
    case EFolkEffect::Baskets: return F.Baskets?F.Baskets<FolkLaw.ToolHold?300:0:1000;
    case EFolkEffect::Keep: return V.Stored>0?FMath::RoundToInt(1000.*(1.-FMath::Min(1.,V.Keep/V.Stored))):0;
    case EFolkEffect::Shelter:
        if(Rules->HouseholdBeds)return 1000-F.Cover*1000/255; // one's own household: its beds against its members
        return V.Living?FMath::RoundToInt(1000.*(1.-FMath::Min(1.,V.Beds/V.Living))):0;
    }
    return 0;
}
// ---- Mind. Needs are rows (decaying motive meters, The Sims and RimWorld needs); mood is RimWorld's sum of need
// states and remembered thoughts; memories form on the one event dispatch (Happen). ----
int FFolkMap::Hunger(const FSettlement& V,const FFolk& F) const
{
    // A provider's food need counts the dependants who drew on their pantry; a hungry dependant makes it full.
    // A child fed by a household feels hunger only once unfed.
    if(F.Life.Lean||(F.Flags&(KinHungryFlag|KinHungryNowFlag)))return 1000;
    const bool Looked=&F==Here.PeekFor;
    if(Looked&&Here.Peek.Hunger>=0&&(Here.Peek.HungerMood==F.Mood||!(Catalogue().Mind.MoodRuleBits>>int(EBodyRule::Rations)&1)))return Here.Peek.Hunger; // mood reaches hunger only through a rations mood row
    const int Level=!Adult(F)&&Provided(V,F)?0:FMath::Clamp(1000-FMath::RoundToInt(F.Food*1000./(FolkLaw.ComfortPantryDays*Daily(F))),0,1000);
    if(Looked){Here.Peek.Hunger=Level;Here.Peek.HungerMood=F.Mood;}
    return Level;
}
int FFolkMap::Need(const FSettlement& V,const FFolk& F,int Row) const
{
    const auto& Mind=Catalogue().Mind;
    if(!Mind.Needs.IsValidIndex(Row))return 1000; // an option with no need: full urgency
    const auto& N=Mind.Needs[Row];
    switch(N.Source){
    case ENeedSource::Food: return Hunger(V,F);
    case ENeedSource::Rest: return F.Tired*1000/255;
    case ENeedSource::Warmth:{
        if(&F!=Here.PeekFor)return FMath::Max(F.Cold*1000/255,EffectNeed(V,F,EFolkEffect::Shelter));
        if(Here.Peek.Shelter<0)Here.Peek.Shelter=EffectNeed(V,F,EFolkEffect::Shelter);
        return FMath::Max(F.Cold*1000/255,Here.Peek.Shelter);
    }
    case ENeedSource::Neighbours: return FMath::RoundToInt(1000.*FMath::Clamp(V.Hungry*FolkLaw.NeighbourGain,0.,1.));
    case ENeedSource::Constant: return N.Level;
    case ENeedSource::Meter: return F.Meter[N.Meter]*1000/MeterFull;
    case ENeedSource::Grudge:{
        int Felt=0;
        return Wronged(V,F,&Felt)>=0?FMath::Clamp(FMath::RoundToInt(-Felt*1000./N.Full),0,1000):0;
    }
    case ENeedSource::Store: return FMath::Clamp(FMath::RoundToInt(F.Food/(N.Full*Daily(F))*1000.),0,1000);
    case ENeedSource::Care:{
        if(!V.Folk.IsValidIndex(F.Child))return N.Floor;
        // Tending warms a child; it does not feed one, so a hungry child raises the food need instead. The younger
        // one's own child, the more it needs tending.
        const auto& C=V.Folk[F.Child];
        int Level=FMath::Max(N.Floor,C.Cold*1000/255);
        if(N.Young&&C.Alive()&&(C.Life.Parent==F.Life.Id||C.Father==F.Life.Id)){
            const int Care=Years(FolkLaw.CareYears);
            Level=FMath::Max(Level,N.Young*FMath::Max(0,Care-BodyAge(C))/FMath::Max(1,Care));
        }
        return Level;
    }
    default: return 1000; // craft and asker are read where their option runs (gathering, answering)
    }
}
double FFolkMap::MemoryFactor(const FFolk& Holder) const
{
    return Catalogue().Heredity.Rules[int(EFolkScale::Memory)]?Scale(Holder,EFolkScale::Memory):1.;
}
int FFolkMap::Lasts(const FFolk& Holder,int Row) const
{
    return LastsAt(MemoryFactor(Holder),Catalogue().Mind.Memories[Row].Lasts);
}
int FFolkMap::Felt(const FFolk& Holder,const FFolkMemory& M) const
{
    const auto& Rows=Catalogue().Mind.Memories;
    if(!Rows.IsValidIndex(M.Row)||!M.Feeling)return 0;
    const int L=Lasts(Holder,M.Row),Age=Day-Lived(M);
    if(Age>=L)return 0;
    return M.Feeling*(L-Age)/L; // fades linearly to nothing at lasts (rounded toward zero)
}
int FFolkMap::Felt(const FFolkMemory& M) const
{
    const auto& Rows=Catalogue().Mind.Memories;
    if(!Rows.IsValidIndex(M.Row)||!M.Feeling)return 0;
    double K=1;
    if(Catalogue().Heredity.Rules[int(EFolkScale::Memory)]){
        // The holder's memory trait: the village holding this memory (by address), then the holder by id.
        const FSettlement* In=Here.V;
        if(!In||!(In->Memories.Num()&&&M>=In->Memories.GetData()&&&M<In->Memories.GetData()+In->Memories.Num()))
            for(const auto& V:Villages)if(V.Memories.Num()&&&M>=V.Memories.GetData()&&&M<V.Memories.GetData()+V.Memories.Num()){In=&V;break;}
        if(In)for(const auto& F:In->Folk)if(F.Alive()&&F.Life.Id==M.Who){K=MemoryFactor(F);break;}
    }
    const int L=LastsAt(K,Rows[M.Row].Lasts),Age=Day-Lived(M);
    if(Age>=L)return 0;
    return M.Feeling*(L-Age)/L;
}
int FFolkMap::Feel(const FSettlement& V,const FFolk& F,FFolkTilts* Out) const
{
    // Mood is the base, less each unmet need by its row's weight, plus what the person's memories still make them feel.
    // The same pass over the memories gathers the tilts they put on options (for a decision).
    const auto& Mind=Catalogue().Mind;
    int Mood=FMath::RoundToInt(Mind.MoodBase);
    for(const uint8 R:Mind.MoodRows){
        const auto& N=Mind.Needs[R];
        // Meters and rest are read in place (the same levels Need gives); the other sources through Need.
        const int Level=N.Source==ENeedSource::Meter?F.Meter[N.Meter]*1000/MeterFull:N.Source==ENeedSource::Rest?F.Tired*1000/255:Need(V,F,R);
        if(Level>N.MoodFrom)Mood-=FMath::RoundToInt(N.Mood*(Level-N.MoodFrom)/double(1000-N.MoodFrom)); // whole points per term, so changes close against their receipts
    }
    if(!(F.Flags&FFolk::MemoryFlag)||Day>=F.FeltUntil)return Mood; // nothing of theirs is felt any more
    const auto* Rows=Mind.Memories.GetData();
    const double K=MemoryFactor(F); // how long feelings last for this holder
    for(const auto& M:V.MemoriesOf(F.Life.Id)){
        const auto& Row=Rows[M.Row];
        const int Age=Day-Lived(M),L=LastsAt(K,Row.Lasts);
        if(Age>=L)continue;
        if(M.Feeling)Mood+=M.Feeling*(L-Age)/L; // as Felt: fades linearly to nothing at lasts
        if(!Out||Row.Tilts.IsEmpty())continue;
        const double Fresh=double(L-Age)/L; // a tilt fades with the feeling
        for(const auto& X:Row.Tilts){
            const int Option=X.Same?M.About:X.Option;
            if(Option<0||Option>=256||Out->N==FFolkTilts::Most)continue;
            Out->Affected[Option>>6]|=uint64(1)<<(Option&63);
            Out->Option[Out->N]=uint8(Option);
            Out->Amount[Out->N++]=X.Amount*Fresh*(X.Axis>=0?FMath::Max(0.,1.+X.Scale*F.Soul.Q[X.Axis]/1000.):1.);
        }
    }
    return Mood;
}
int FFolkMap::MoodOf(const FSettlement& V,const FFolk& F) const
{
    return Feel(V,F,nullptr);
}
void FFolkMap::TakeStock(const FSettlement& V,FFolk& F,FFolkTilts& Out) const
{
    // Taking stock at a decision: the mood as it stands (the derived sum, the only truth), kept for the rows that read
    // it until the next decision, and the tilts felt memories put on options now.
    Out=FFolkTilts();
    const auto& Mind=Catalogue().Mind;
    if(!Mind.Active)return;
    F.Mood=int16(FMath::Clamp(Feel(V,F,Mind.Tilted?&Out:nullptr),-MAX_int16,int(MAX_int16)));
    if(Mind.Tilted){Out.Low=MoodShare(F,false);Out.High=MoodShare(F,true);}
}
double FFolkMap::MoodShare(const FFolk& F,bool High) const
{
    const double M=F.Mood/Catalogue().Mind.MoodScale; // full effect at the scale; beyond it holds the end value
    return FMath::Min(1.,FMath::Max(0.,High?M:-M));
}
int FFolkMap::Tilt(const FFolk& F,int Option,const FFolkTilts& Mem) const
{
    const auto& Mind=Catalogue().Mind;
    if(!Mind.Tilted||Option<0||Option>=256)return 0;
    const bool HasMemoryTilt=(Mem.Affected[Option>>6]&(uint64(1)<<(Option&63)))!=0;
    if(!HasMemoryTilt&&!(Mind.TiltOn[Option]&1))return 0;
    double T=0;
    if(const int K=Mind.MoodTiltOf[Option];K>=0){
        const auto& Row=Mind.MoodTilts[K];
        T+=Row.Low*Mem.Low+Row.High*Mem.High;
    }
    if(HasMemoryTilt)for(int I=0;I<Mem.N;I++)if(Mem.Option[I]==Option)T+=Mem.Amount[I];
    return FMath::RoundToInt(T);
}
int FFolkMap::Tilt(const FSettlement& V,const FFolk& F,int Option) const
{
    // As at a decision, with the mood as last taken (F.Mood): the memory tilts from the same pass that feels them.
    FFolkTilts Mem;
    const auto& Mind=Catalogue().Mind;
    if(!Mind.Active||!Mind.Tilted)return 0;
    Feel(V,F,&Mem);
    Mem.Low=MoodShare(F,false);Mem.High=MoodShare(F,true);
    return Tilt(F,Option,Mem);
}
void FFolkMap::Remember(FSettlement& V,int Slot,int Row,int32 About,int Feeling)
{
    const auto& Mind=Catalogue().Mind;
    if(Mind.Cap<=0||!V.Folk.IsValidIndex(Slot)||!V.Folk[Slot].Alive()||!Mind.Memories.IsValidIndex(Row))return;
    auto& F=V.Folk[Slot];
    FFolkMemory New(F.Life.Id,About,uint16(Day),Row,Feeling);
    const int L=Lasts(F,Row);
    if(Catalogue().Heredity.Rules[int(EFolkScale::Memory)])Ran(F,EFolkScale::Memory,L);
    F.ExtendFeelings(Mind.Memories[Row],Day+L);
    int Last=0;
    const int First=V.MemoryRange(F.Life.Id,Last);
    // A wrong made good, paid back or let go ends the feeling of the wrong it answers (the memory stays in the story).
    for(const int Ended:Mind.Memories[Row].Ends)for(int I=First;I<Last;I++)if(V.Memories[I].Row==Ended&&V.Memories[I].About==About)V.Memories[I].Feeling=0;
    auto ToEnd=[&](int I){for(;I+1<Last;I++)Swap(V.Memories[I],V.Memories[I+1]);}; // newest last within the holder
    // A repeat of the same row about the same one refreshes it.
    for(int I=First;I<Last;I++)if(V.Memories[I].Row==Row&&V.Memories[I].About==About){
        New.Count=uint16(FMath::Min<int>(FFolkMemory::MaxCount,V.Memories[I].Count+1)); // counted, saturating
        V.Memories[I]=New;ToEnd(I);Tally().Refreshed++;
        if(Remembered)Remembered(V,New,true);
        Drift(V,Slot,Row,About);
        return;
    }
    if(Last-First>=Mind.Cap){
        // Full: the one that holds on least leaves (the oldest of those), and only for one that holds on at least as well.
        int Weak=First;
        for(int I=First+1;I<Last;I++)if(Mind.Memories[V.Memories[I].Row].Keep<Mind.Memories[V.Memories[Weak].Row].Keep)Weak=I;
        if(Mind.Memories[Row].Keep<Mind.Memories[V.Memories[Weak].Row].Keep){Tally().Dropped++;return;}
        V.Memories[Weak]=New;ToEnd(Weak);Tally().Forgotten++;
    }else{
        V.Memories.Insert(New,Last);
        F.Flags|=FFolk::MemoryFlag;
    }
    Tally().Remembered++;
    if(Remembered)Remembered(V,New,false);
    Drift(V,Slot,Row,About);
}
void FFolkMap::Drift(FSettlement& V,int Slot,int Row,int32 About)
{
    // SoulSketcher R97: axis drift is a long-term mutation, a repetition-gated nudge of at most 15 per mutation, never
    // a rewrite, each with its receipt. The gate counts how often this row has formed for the holder: the times kept on
    // each of their memories of the row (a memory counts its repeats about one person; different people add up).
    const auto& R=Catalogue().Mind.Memories[Row];
    if(R.Drift.IsEmpty())return;
    auto& F=V.Folk[Slot];
    int Times=0;
    for(const auto& M:V.MemoriesOf(F.Life.Id))if(M.Row==Row)Times+=M.Count+1;
    const auto* Hold=Rules->Checks.Find(ECheckUse::Hold);
    for(const auto& D:R.Drift){
        if(Times<D.From)continue;
        int Amount=D.Amount;
        if(Hold){
            // Holding or yielding: a check on the person (the soul's lean against the push helps them hold); a critical
            // success hardens them the other way. Inside a day the village's dice; outside it (a god's act) a stream keyed by
            // village, day, person and row, so the same history follows at any worker count.
            FRandomStream Keyed(int32(FolkMix(V.Key^uint32(Day)*0x9e3779b9u^uint32(F.Life.Id)*0x85ebca6bu^uint32(Row*16+D.Axis)*0xc2b2ae35u)));
            FRandomStream& Dice=DiceHere()?*DiceHere():Keyed;
            const int Lean=-FMath::Sign(D.Amount)*F.Soul.Q[D.Axis];
            const int M=Mod(V,F,*Hold)+(Hold->LeanPer&&Lean>0?Lean/Hold->LeanPer:0);
            const auto Got=Rules->Checks.Roll(M,Hold->Dc,Dice);
            Tally().Checks[int(ECheckUse::Hold)][int(Got.Degree)]++;
            if(Checked)Checked(V,F,ECheckUse::Hold,Got.Degree,Got.Margin);
            Amount=FMath::RoundToInt(D.Amount*Hold->Of(Got.Degree).Drift);
            Tally().Roll[int(Amount==0||FMath::Sign(Amount)==FMath::Sign(D.Amount)&&FMath::Abs(Amount)<FMath::Abs(D.Amount)?EFolkRoll::Held:
                FMath::Sign(Amount)!=FMath::Sign(D.Amount)?EFolkRoll::Hardened:EFolkRoll::Yielded)]++;
        }
        const int Before=F.Soul.Q[D.Axis];
        F.Soul.Q[D.Axis]=int16(FMath::Clamp(Before+Amount,-1000,1000));
        const int Delta=F.Soul.Q[D.Axis]-Before;
        if(!Delta)continue;
        Tally().Drifts++;
        if(Drifted)Drifted(V,F,Row,About,D.Axis,Delta,Times);
    }
}
int FFolkMap::HouseholdOf(const FSettlement& V,int Slot) const
{
    // A household is who sleeps under one roof: a couple shares their beds (held under the lower slot of the two). One
    // without beds of their own or a partner's sleeps under the roof of their provider (mother, father, keeper), and an
    // adult whose providers have no roof lodges with a grown child or a sibling who has one: kin take kin in. A search
    // climbs at most FolkLaw.RoofSteps providers.
    return RoofOf(V,Slot,0);
}
static int RoofPartner(const FSettlement& V,int X_)
{
    const auto& X=V.Folk[X_];
    return V.Folk.IsValidIndex(X.Partner)&&V.Folk[X.Partner].Alive()&&V.Folk[X.Partner].Partner==X_?int(X.Partner):-1;
}
static bool RoofBedded(const FSettlement& V,int X){const int P=RoofPartner(V,X);return V.Folk[X].Beds+(P>=0?V.Folk[P].Beds:0.f)>0;}
void FRoofKin::Build(const FFolkMap& M,const FSettlement& V)
{
    // The lowest slot of a living, bedded adult per mother id and per father id: the kin search's answers in one pass.
    ByMother.Reset();ByFather.Reset();Built=true;
    for(int K=0;K<V.Folk.Num();K++){
        const auto& C=V.Folk[K];
        if(!C.Alive()||!M.Adult(C)||!RoofBedded(V,K))continue;
        if(C.Life.Parent&&!ByMother.Contains(C.Life.Parent))ByMother.Add(C.Life.Parent,int16(K));
        if(C.Father&&!ByFather.Contains(C.Father))ByFather.Add(C.Father,int16(K));
    }
}
int FFolkMap::RoofOf(const FSettlement& V,int S,int Step,FRoofKin* Kin) const
{
    auto Couple=[&](int X){const int P=RoofPartner(V,X);return P>=0?FMath::Min(X,P):X;};
    auto Bedded=[&](int X){return RoofBedded(V,X);};
    {
        const auto& F=V.Folk[S];
        if(Adult(F)&&Bedded(S))return Couple(S);
        const TPair<int16,int32> Ups[]={{F.Mother,F.Life.Parent},{F.Sire,F.Father},{F.Kept,F.Keeper}};
        if(Step<FolkLaw.RoofSteps)for(const auto& Up:Ups)if(Up.Value&&Linked(V,Up.Key,Up.Value)&&Adult(V.Folk[Up.Key])){
            const int R=RoofOf(V,Up.Key,Step+1,Kin);
            if(Bedded(R))return R;
        }
        if(Adult(F)){
            // A grown child first, then a sibling (a shared mother or father), the lowest slot of each.
            int Child=-1,Sibling=-1;
            if(Kin){
                if(!Kin->Built)Kin->Build(*this,V); // built the first time a roofless adult needs it, once a day
                auto Low=[](const TMap<int32,int16>& Map,int32 Key,int Was){const int16* K=Key?Map.Find(Key):nullptr;return K&&(Was<0||*K<Was)?int(*K):Was;};
                Child=Low(Kin->ByFather,F.Life.Id,Low(Kin->ByMother,F.Life.Id,-1));
                Sibling=Low(Kin->ByFather,F.Father,Low(Kin->ByMother,F.Life.Parent,-1));
            }
            else for(int K=0;K<V.Folk.Num();K++){
                const auto& C=V.Folk[K];
                if(K==S||!C.Alive()||!Adult(C)||!Bedded(K))continue;
                if(Child<0&&(C.Life.Parent==F.Life.Id||C.Father==F.Life.Id))Child=K;
                if(Sibling<0&&((F.Life.Parent&&C.Life.Parent==F.Life.Parent)||(F.Father&&C.Father==F.Father)))Sibling=K;
            }
            if(Child>=0)return Couple(Child);
            if(Sibling>=0)return Couple(Sibling);
        }
        for(const auto& Up:Ups)if(Up.Value&&Linked(V,Up.Key,Up.Value)&&Adult(V.Folk[Up.Key]))return Couple(Up.Key);
        return Couple(S);
    }
}
int32 FFolkMap::GrowsUp(const FFolk& F,int Grown) const
{
    // The map day of the first lived day a with floor(a * pace) >= Grown, exactly as BodyAge reads it.
    const double Pace=Scale(F,EFolkScale::Ageing);
    int A=Pace>0?FMath::CeilToInt(Grown/Pace):MAX_int32/2;
    while(A>0&&FMath::FloorToInt((A-1)*Pace)>=Grown)A--;
    while(FMath::FloorToInt(A*Pace)<Grown)A++;
    return F.Life.Born+A;
}
void FFolkMap::Housed(FSettlement& V,int Slot) const
{
    // A newborn changes no one else's roof (a child holds no beds and is nobody's provider yet): settle theirs alone.
    if(!Rules->HouseholdBeds||V.RoofStale||Slot>V.Roof.Num()){V.RoofStale=true;return;}
    if(Slot==V.Roof.Num())V.Roof.Add(-1);
    if(V.Roof.Num()!=V.Folk.Num()){V.RoofStale=true;return;}
    V.Roof[Slot]=int16(RoofOf(V,Slot,0));
    if(!Adult(V.Folk[Slot]))V.RoofGrows=FMath::Min(V.RoofGrows,GrowsUp(V.Folk[Slot],Years(FolkLaw.AdultYears)));
}
void FFolkMap::Bed(FSettlement& V,int Holder,double Beds)
{
    // A household's first bed changes who sleeps where (the roofless move in); more beds under a roof change only its cover.
    if(!RoofBedded(V,Holder))Rehouse(V);
    V.Folk[Holder].Beds+=float(Beds);
}
void FFolkMap::Homes(FSettlement& V) const
{
    // Each person's cover: their household's beds against the people sleeping under them (Kin: household).
    const int N=V.Folk.Num();
    // Coming of age is the one change no event marks: the search notes the day the next child here grows up (a body's
    // pace of ageing is inborn, so that day is known) and searches again when it comes.
    if(V.RoofStale||V.Roof.Num()!=N||Day>=V.RoofGrows){
        V.Roof.SetNumUninitialized(N);
        V.RoofGrows=MAX_int32;
        const int Grown=Years(FolkLaw.AdultYears);
        FRoofKin Kin;
        for(int I=0;I<N;I++){
            const auto& F=V.Folk[I];
            if(!F.Alive()){V.Roof[I]=-1;continue;}
            V.Roof[I]=int16(RoofOf(V,I,0,&Kin));
            if(!Adult(F))V.RoofGrows=FMath::Min(V.RoofGrows,GrowsUp(F,Grown));
        }
        V.RoofStale=false;
    }
    const auto& Head=V.Roof;
    TArray<uint16,TInlineAllocator<512>> Members;Members.SetNumZeroed(N);
    for(int I=0;I<N;I++)if(Head[I]>=0)Members[Head[I]]++;
    for(int I=0;I<N;I++){
        auto& F=V.Folk[I];
        if(Head[I]<0)continue;
        const auto& H=V.Folk[Head[I]];
        double Beds=H.Beds;
        if(V.Folk.IsValidIndex(H.Partner)&&V.Folk[H.Partner].Alive()&&V.Folk[H.Partner].Partner==Head[I])Beds+=V.Folk[H.Partner].Beds;
        F.Cover=uint8(FMath::RoundToInt(255.*FMath::Min(1.,Beds/FMath::Max<int>(1,Members[Head[I]]))));
    }
}
void FFolkMap::Upbring(FSettlement& V,int Raiser,int Child)
{
    // Nurture: a day of raising nudges the child toward the raiser's current soul (what life made of them), a share of
    // the gap per axis, at most UpMost (within R97's 15). The child's inborn soul stays as it was.
    const auto& Mind=Catalogue().Mind;
    if(Mind.UpShare<=0||!V.Folk.IsValidIndex(Child)||!V.Folk[Child].Alive())return;
    const auto& P=V.Folk[Raiser];
    auto& C=V.Folk[Child];
    bool Moved=false;
    for(int A=0;A<SoulAxes;A++){
        const int Gap=P.Soul.Q[A]-C.Soul.Q[A];
        const int Step=FMath::Clamp(int(FMath::RoundToZero(Gap*Mind.UpShare)),-Mind.UpMost,Mind.UpMost);
        if(!Step)continue;
        C.Soul.Q[A]=int16(FMath::Clamp(C.Soul.Q[A]+Step,-1000,1000));
        C.Raised|=uint16(1u<<A);
        Moved=true;
        if(Drifted)Drifted(V,C,-1,P.Life.Id,A,Step,0);
    }
    Tally().Upbringings+=Moved;
}
void FFolkMap::Ease(FFolk& F,int Row,int Ease)
{
    const auto& N=Catalogue().Mind.Needs[Row];
    auto& M=F.Meter[N.Meter];
    M=uint16(FMath::Max(0,int(M)-N.Eases[Ease].Amount));
}
void FFolkMap::Meters(FSettlement& V,int Slot,bool& Event)
{
    const auto& Mind=Catalogue().Mind;
    auto& F=V.Folk[Slot];
    // Only the conditions some row reads are worked out (their bits are read by nothing otherwise).
    const uint8 Use=Mind.WhileUsed;
    constexpr uint8 HomeBits=1<<int(EMindWhile::Household)|1<<int(EMindWhile::Alone);
    const bool Partnered=Use&&V.Folk.IsValidIndex(F.Partner)&&V.Folk[F.Partner].Alive();
    bool Childed=false;
    if((Use&(HomeBits|1<<int(EMindWhile::Childless)))&&V.Folk.IsValidIndex(F.Child)){const auto& C=V.Folk[F.Child];Childed=C.Alive()&&(C.Life.Parent==F.Life.Id||C.Father==F.Life.Id);}
    const bool Home=(Use&HomeBits)&&(Partnered||Childed||Provided(V,F));
    const uint8 Holds=uint8((Partnered?0:1<<int(EMindWhile::Unpartnered))|(Childed?0:1<<int(EMindWhile::Childless))|
        (Home?1<<int(EMindWhile::Household):1<<int(EMindWhile::Alone)));
    double Old=-1; // body age in local years, read once
    for(int K=0;K<Mind.Meters;K++){
        const int R=Mind.MeterRow[K];
        const auto& N=Mind.Needs[R];
        const int Before=F.Meter[K];
        int Now=Before;
        if(N.Rise256&&(!N.RisesWhile||(N.RisesWhile&Holds))){
            double Rise=N.Rise256;
            if(N.Axis>=0)Rise*=FMath::Max(0.,1.+N.AxisScale*F.Soul.Q[N.Axis]/1000.);
            if(N.Trait>=0){
                const double T=Scale(F,EFolkScale(N.Trait));
                Rise*=N.TraitPower==1?T:N.TraitPower==2?T*T:FMath::Pow(T,N.TraitPower);
            }
            if(N.Bands){
                if(Old<0)Old=double(BodyAge(F))/DaysPerYear;
                double B=0;
                for(int I=0;I<N.Bands&&N.BandFrom[I]<=Old;I++)B=N.BandFactor[I];
                Rise*=B;
            }
            Now=FMath::Min(MeterFull,Now+FMath::RoundToInt(Rise));
        }
        for(const auto& E:Mind.EaseWhile[K])if(Holds>>N.Eases[E.Value].While&1)Now=FMath::Max(0,Now-N.Eases[E.Value].Amount);
        F.Meter[K]=uint16(Now);
        if(Before<N.Wake256&&Now>=N.Wake256){Event=true;Tally().Woken++;} // the need crossed its threshold: decide again
    }
}
void FFolkMap::Grieve(FSettlement& V,int Slot)
{
    // The dying's partner, parents, children and siblings (one bounded scan of the village). A child losing a
    // parent is orphaned of them; everyone else is bereaved. Detail: what the dead was to them (EMindKin).
    const auto& F=V.Folk[Slot];
    const int32 Id=F.Life.Id;
    TArray<TPair<int16,uint8>,TInlineAllocator<16>> Close;
    if(V.Folk.IsValidIndex(F.Partner)&&V.Folk[F.Partner].Alive()&&V.Folk[F.Partner].Partner==Slot)Close.Add({F.Partner,uint8(EMindKin::Partner)});
    for(int I=0;I<V.Folk.Num();I++){
        if(I==Slot||I==F.Partner)continue;
        const auto& O=V.Folk[I];
        if(!O.Alive())continue;
        if(O.Life.Parent==Id||O.Father==Id)Close.Add({int16(I),uint8(EMindKin::Parent)}); // the dead was their parent
        else if(F.Life.Parent==O.Life.Id||F.Father==O.Life.Id)Close.Add({int16(I),uint8(EMindKin::Child)}); // the dead was their child
        else if((F.Life.Parent&&O.Life.Parent==F.Life.Parent)||(F.Father&&O.Father==F.Father))Close.Add({int16(I),uint8(EMindKin::Sibling)});
    }
    for(const auto& K:Close){
        const bool Orphan=K.Value==uint8(EMindKin::Parent)&&!Adult(V.Folk[K.Key]);
        Happen(V,Orphan?ETieEvent::Orphaned:ETieEvent::Bereaved,Slot,K.Key,0,0,-1,K.Value);
    }
}
static bool Stocked(const FSettlement& V,const FFolkProduct& P)
{
    for(uint32 M=P.Materials;M;M&=M-1)if(V.Goods[FMath::CountTrailingZeros(M)]>=P.Samples)return true;
    return false;
}
int FFolkMap::ChooseGather(const FSettlement& V,const FFolk& F,int& Urge) const
{
    int Best=INDEX_NONE;
    Urge=0;
    for(const auto& P:Rules->Products){
        if(!(F.Known>>P.Study&1)||Stocked(V,P))continue;
        const int U=EffectNeed(V,F,P.Effect);
        for(uint32 M=P.Materials;M;M&=M-1){
            const int S=int(FMath::CountTrailingZeros(M));
            if(V.Has(S)&&U>Urge){Urge=U;Best=S;}
        }
    }
    // Otherwise handle a local material whose uses this person has not found yet, as urgently as the craft row's
    // explore need (curiosity) presses.
    const int Explore=Rules->Mind.CraftExplore>=0?Need(V,F,Rules->Mind.CraftExplore):0;
    if(Urge>=Explore)return Best;
    for(int K=0;K<Matter::SubstanceCount;K++){
        const int S=(K+F.Life.Id)%Matter::SubstanceCount;
        if(!V.Has(S)||(F.Known>>StudyOf(S,1)&1&&F.Known>>StudyOf(S,2)&1))continue;
        Urge=Explore;
        return S;
    }
    return Best;
}
int FFolkMap::ChooseStudy(const FSettlement& V,const FFolk& F) const
{
    int Best=INDEX_NONE;
    for(int S=0;S<Matter::SubstanceCount;S++){
        if(!F.Handled[S]||(V.Goods[S]<1&&!V.Has(S)))continue;
        if(F.Known>>StudyOf(S,1)&1&&F.Known>>StudyOf(S,2)&1)continue;
        if(Best<0||F.Handled[S]>F.Handled[Best])Best=S;
    }
    return Best;
}
int FFolkMap::ChooseMake(const FSettlement& V,const FFolk& F,int& Urge) const
{
    int Best=INDEX_NONE;
    Urge=0;
    for(int I=0;I<Rules->Products.Num();I++){
        const auto& P=Rules->Products[I];
        if(!(F.Known>>P.Study&1))continue;
        const int U=Stocked(V,P)?EffectNeed(V,F,P.Effect):0;
        if(U>Urge){Urge=U;Best=I;}
    }
    return Best;
}
// A failed search delays the next social search. Asking for food and taking it
// share the hunger threshold, even when someone is still waiting.
static uint8 SearchAndFoodBlocks(const FFolk& F,int HungerQ)
{
    return uint8((F.Wait?FFolkRules::NeedsSearch:0)|(HungerQ<FolkLaw.AskNeedQ?FFolkRules::NeedsHunger:0));
}
int FFolkMap::Urgency(const FSettlement& V,const FFolk& F,int Option,int& Subject,int HungerQ) const
{
    const auto& L=FolkLaw;
    int Urge=0;
    switch(Rules->Act[Option]){
    // Foraging is worth what is standing within reach (the same reach Work gathers by), and only while the
    // household's larder is below comfort: nobody strips the commons to fill a full pantry.
    case EFolkAct::Forage:{
        // One called to the land works it past their own larder (the surplus is theirs to share or keep).
        const int Press=F.Calling&&Rules->Works.Disciplines[F.Calling-1].Tilt(Option)>0?FMath::Max(HungerQ,Rules->Works.UrgeQ):HungerQ;
        return V.Forage>=L.RationUnits&&Press>0?FMath::RoundToInt(Press*FMath::Clamp(V.Forage/(V.ForageCap*L.DepletionCover),0.,1.)):INDEX_NONE;
    }
    case EFolkAct::Gather:
        if(F.Calling)if(const int S=CalledGather(V,F);S>=0){Subject=S;return Rules->Works.UrgeQ;}
        return (Subject=ChooseGather(V,F,Urge))>=0?Urge:INDEX_NONE;
    case EFolkAct::Works: return (Subject=OpenWork(V,F))>=0?Rules->Works.WorksUrgeQ:INDEX_NONE;
    case EFolkAct::Worship: // drawn by the regard they hold the god in
        return V.Altars&&V.Prayer<PrayerCap(V)?FMath::Clamp(Rules->Works.WorshipUrgeQ+StoredToward(V,F,TieTarget(ETieTarget::God,V.God)),0,1000):INDEX_NONE;
    case EFolkAct::Move:{
        // Home is weighed now and then, each on their own day (staggered decisions, Calvo 1983).
        if(!V.Beyond.Living||(uint32(Day)+FolkMix(uint32(F.Life.Id)))%uint32(Rules->Gods.ReviewDays))return INDEX_NONE;
        const int P=Pull(V,F);
        return P>=Rules->Gods.MoveFrom?FMath::Min(P,1000):INDEX_NONE;
    }
    case EFolkAct::Study: return (Subject=ChooseStudy(V,F))>=0?Need(V,F,Rules->Need[Option]):INDEX_NONE;
    case EFolkAct::Make: return (Subject=ChooseMake(V,F,Urge))>=0?Urge:INDEX_NONE;
    case EFolkAct::Build:{
        const int Loose=Matter::SubstanceIndex(&Rule(V.Zone).Loose),Wood=Matter::SubstanceIndex(&Matter::Wood);
        return V.Supply(Loose)>=L.HutSamples||V.Supply(Wood)>=L.HutSamples?Need(V,F,Rules->Need[Option]):INDEX_NONE;
    }
    case EFolkAct::Teach: return F.Known?Need(V,F,Rules->Need[Option]):INDEX_NONE;
    case EFolkAct::Learn: case EFolkAct::Visit: case EFolkAct::Rest: return Need(V,F,Rules->Need[Option]);
    case EFolkAct::Court: return BodyAge(F)>=Years(L.CourtYears)&&F.Partner<0?Need(V,F,Rules->Need[Option]):INDEX_NONE;
    case EFolkAct::Raise:{
        if(!V.Folk.IsValidIndex(F.Child))return INDEX_NONE;
        const auto& C=V.Folk[F.Child];
        const bool Mine=C.Alive()&&(C.Life.Parent==F.Life.Id||C.Father==F.Life.Id)&&BodyAge(C)<Years(L.CareYears);
        // Tending is no stand-in for feeding: not while the child or the household went unfed.
        const bool Unfed=C.Life.Lean||F.Life.Lean||(F.Flags&(KinHungryFlag|KinHungryNowFlag));
        return Mine&&!Unfed?Need(V,F,Rules->Need[Option]):INDEX_NONE;
    }
    case EFolkAct::Explore: return V.Found<FFolkLaw::NearbySources?Need(V,F,Rules->Need[Option]):INDEX_NONE;
    case EFolkAct::Share: case EFolkAct::Keep: return Need(V,F,Rules->Need[Option]);
    case EFolkAct::Ask: return HungerQ;
    case EFolkAct::Seize: case EFolkAct::Force:{
        Subject=Victim(V,int(&F-V.Folk.GetData()),Rules->Act[Option]);
        return Subject>=0?HungerQ:INDEX_NONE;
    }
    // Trouble anyone may intend. Watching one's store: while there is food to watch. Confronting, letting go and driving
    // off: the strongest wrong still felt, against the one who did it. Taking by force: hunger and a victim, as taking.
    case EFolkAct::Watch: return F.Food>0?Need(V,F,Rules->Need[Option]):INDEX_NONE;
    default:
        if(!(Rules->Requirements[Option]&FFolkRules::NeedsWrong))return INDEX_NONE;
        Subject=Wronged(V,F);
        return Subject>=0?Need(V,F,Rules->Need[Option]):INDEX_NONE;
    }
}
int FFolkMap::Urgency(const FSettlement& V,const FFolk& F,int Option) const
{
    int Subject=INDEX_NONE;
    const uint8 Required=Rules->Requirements[Option];
    const int Food=(Required&FFolkRules::NeedsHunger)||Rules->Act[Option]==EFolkAct::Forage?Hunger(V,F):0;
    if(Required&SearchAndFoodBlocks(F,Food))return INDEX_NONE;
    return Urgency(V,F,Option,Subject,Food);
}
static int Scaled(int Base,int Urge)
{
    const int Floor=FolkLaw.UrgencyFloorQ;
    return FMath::Clamp(Base*(Floor+(1000-Floor)*Urge/1000)/1000,0,1000);
}
bool FFolkMap::Offer(FSettlement& V,int Slot,int Option,int From,int Press)
{
    auto& F=V.Folk[Slot];
    FSoulChoice Choices[2];
    int Count=1;
    {
        const FLookScope Looking(*this,F);
        const int Urge=Press>=0?Press:Urgency(V,F,Option);
        if(Urge<0)return false;
        FFolkTilts Mem;TakeStock(V,F,Mem); // mood and felt memories, one pass
        // The tie toward the one who offers tilts the offer's worth (ties file weight rows).
        Choices[0]={Option,FMath::Clamp(Scaled(Rules->Base[Option],Urge)+Shift(V,F,Option,From)+Tilt(F,Option,Mem),0,1000)};
        if(F.Option!=NoOption&&F.Option!=Option&&Rules->Base[F.Option]>=0){
            const int Held=Urgency(V,F,F.Option);
            if(Held>=0)Choices[Count++]={F.Option,FMath::Clamp(Scaled(Rules->Base[F.Option],Held)+Tilt(F,F.Option,Mem),0,1000)};
        }
    }
    const int Standing=F.Option==NoOption?INDEX_NONE:F.Option;
    const auto Verdict=Rules->Policy.Evaluate(F.Soul,TConstArrayView<FSoulChoice>(Choices,Count),Standing);
    Decided(V,F,Verdict,TConstArrayView<FSoulChoice>(Choices,Count),Standing,INDEX_NONE);
    Tally().Offers++;Tally().Decisions++;
    return Verdict.HasPick&&Verdict.Pick.Option==Option;
}
int FFolkMap::Victim(const FSettlement& V,int Slot,EFolkAct Act) const
{
    // Whom a hungry person would take from: among the people they hold a stored tie toward, the lowest scoring by the
    // act's seek row (the seize row if it has none: regard and standing), at most its least; never the household; the
    // victim holds enough to spare; nobody one keeps away from.
    const auto& X=Catalogue().Ties;
    const int Row=X.SeekOf[int(Act)]>=0?X.SeekOf[int(Act)]:X.SeekOf[int(EFolkAct::Seize)];
    const auto& F=V.Folk[Slot];
    if(Row<0||!(F.Flags&FFolk::TieFlag))return INDEX_NONE;
    // Read once per seek row while a decision is weighed (taking and taking by force may share one).
    const bool Peek=Here.PeekFor==&F;
    int* Cached=Peek?(Row==Here.Peek.VictimRow[0]?&Here.Peek.Victim[0]:Row==Here.Peek.VictimRow[1]?&Here.Peek.Victim[1]:nullptr):nullptr;
    if(Cached)return *Cached;
    const auto& S=X.Seeks[Row];
    const double Prestige=S.Standing*StandingWeight(F)*1000./X.StandingUnit;
    int Best=INDEX_NONE,Score=0;
    const bool Shy=Shuns(V,F,0);
    for(const auto& T:V.TiesOf(F.Life.Id)){
        const int O=T.Slot;
        if(TieKind(T.Target)!=ETieTarget::Person||T.Strength>=0||!Linked(V,int16(O),T.Target))continue;
        const auto& G=V.Folk[O];
        if(!Adult(G)||G.Food<X.TakeFromDays*Daily(G)||O==F.Partner||O==F.Mother||O==F.Sire||O==F.Kept||
           G.Life.Parent==F.Life.Id||G.Father==F.Life.Id||G.Keeper==F.Life.Id)continue;
        const int Q=FMath::RoundToInt(S.Regard*Regard(V,F,G.Life.Id,O)+Prestige*G.Standing);
        if(Q>S.Least||(Best>=0&&Q>=Score)||(Shy&&Shuns(V,F,G.Life.Id)))continue;
        Best=O;Score=Q;
    }
    if(Peek)for(int K=0;K<2;K++)if(Here.Peek.VictimRow[K]<0){Here.Peek.VictimRow[K]=Row;Here.Peek.Victim[K]=Best;break;}
    return Best;
}
// ---- Intent and attempt (folk-checks.json): one check, read through these few helpers. ----
int FFolkMap::Mod(const FSettlement& V,const FFolk& F,const FCheckRow& C,int Trade) const
{
    const auto& K=Rules->Checks;
    double Sum=0;
    for(const auto& S:C.Stats)Sum+=S.Value*FolkStatPoints(*this,F,S.Key);
    int M=FMath::FloorToInt((Sum/C.Weight-K.StatMean)/K.StatPerMod);
    if(C.Skill&&Trade>=0)M+=F.Skill[Trade]*K.SkillMost/256;
    if(F.Days&&F.Option!=NoOption)for(const auto& W:C.While)if(int(Rules->Act[F.Option])==W.Key)M+=W.Value;
    return M;
}
FCheckResult FFolkMap::Check(const FSettlement& V,const FFolk& F,const FCheckRow& C,int Trade,int Dc,FRandomStream& Dice)
{
    const auto R=Rules->Checks.Roll(Mod(V,F,C,Trade),Dc,Dice);
    Tally().Checks[int(C.Use)][int(R.Degree)]++;
    if(Checked)Checked(V,F,C.Use,R.Degree,R.Margin);
    return R;
}
FCheckResult FFolkMap::Contest(const FSettlement& V,const FFolk& F,const FFolk& Other,const FCheckRow& C,int Trade,FRandomStream& Dice)
{
    const auto& A=Rules->Checks.Rows[C.Against];
    const auto R=Rules->Checks.Opposed(Mod(V,F,C,Trade),Mod(V,Other,A,Trade),Dice);
    Tally().Checks[int(C.Use)][int(R.Degree)]++;
    if(Checked)Checked(V,F,C.Use,R.Degree,R.Margin);
    return R;
}
FRandomStream* FFolkMap::DiceHere(){return Here.Part?&Here.Part->Dice:nullptr;}
double FFolkMap::Moved(const FFolk& F,EBodyRule Rule) const
{
    const auto& Mind=Catalogue().Mind;
    if(!(Mind.MoodRuleBits>>int(Rule)&1)||!F.Mood)return 1.;
    const bool High=F.Mood>0;
    return 1.+((High?Mind.RuleHigh:Mind.RuleLow)[int(Rule)]-1.)*MoodShare(F,High);
}
int FFolkMap::SlotOf(const FSettlement& V,const FFolk& F,int32 Id) const
{
    if(!(F.Flags&FFolk::TieFlag))return INDEX_NONE;
    for(const auto& T:V.TiesOf(F.Life.Id))if(T.Target==Id)return Linked(V,T.Slot,Id)?int(T.Slot):int(INDEX_NONE);
    return INDEX_NONE;
}
int FFolkMap::Wronged(const FSettlement& V,const FFolk& F,int* Felt) const
{
    // The strongest wrong still felt against a living person one holds a tie toward (a memory row marked wrong).
    const auto& Mind=Catalogue().Mind;
    if(!F.MayFeelWrongOrShun(Day))return INDEX_NONE;
    // Read once while a decision is weighed (the look scope): confronting, letting go, driving off and the grudge need ask alike.
    const bool Peek=Here.PeekFor==&F;
    if(Peek&&Here.Peek.Wronged!=-2){if(Felt)*Felt=Here.Peek.WrongFelt;return Here.Peek.Wronged;}
    int Best=INDEX_NONE,Most=0;
    for(const auto& M:V.MemoriesOf(F.Life.Id)){
        if(!Mind.Memories[M.Row].Wrong)continue;
        const int Now=this->Felt(F,M);
        if(Now>=Most)continue;
        const int S=SlotOf(V,F,M.About);
        if(S<0)continue;
        Best=S;Most=Now;
    }
    if(Peek){Here.Peek.Wronged=Best;Here.Peek.WrongFelt=Most;}
    if(Felt)*Felt=Most;
    return Best;
}
bool FFolkMap::Shuns(const FSettlement& V,const FFolk& F,int32 Id) const
{
    const auto& Mind=Catalogue().Mind;
    if(!F.MayFeelWrongOrShun(Day)||!Mind.Shuns)return false;
    // Id 0: whether they keep away from anyone at all.
    for(const auto& M:V.MemoriesOf(F.Life.Id))if((!Id||M.About==Id)&&Mind.Memories[M.Row].Shun&&Felt(F,M))return true;
    return false;
}
bool FFolkMap::Lesson(FSettlement& V,int Teacher,int Learner,FRandomStream& Dice)
{
    // Learning from a lesson: the learner's check, against a difficulty the teacher's own check row lowers (no draw of theirs).
    const auto& K=Rules->Checks;
    const auto* C=K.Find(ECheckUse::Learn);
    if(!C)return true;
    const auto& L=V.Folk[Learner];
    const int Trade=Matter::StudyTable.Trade[L.Subject];
    const auto* T=K.Find(ECheckUse::Teach);
    const int Dc=C->Dc-(T&&V.Folk.IsValidIndex(Teacher)?Mod(V,V.Folk[Teacher],*T,Trade):0);
    const auto& D=C->Of(Check(V,L,*C,Trade,Dc,Dice).Degree);
    Practice(V.Folk[Learner],Trade,D.Skill);
    return D.Yield>=.5;
}
void FFolkMap::Watching(FSettlement& V,int Watcher,int Maker,int Study,FRandomStream& Dice)
{
    // Picking up a technique by watching someone work: notice how it is done (Senses), then make sense of it (Wits).
    const auto& K=Rules->Checks;
    auto& W=V.Folk[Watcher];
    if(Study<0||Study>=Matter::StudyCount||(W.Known>>Study&1))return;
    const auto* N=K.Find(ECheckUse::WatchNotice);
    const auto* C=K.Find(ECheckUse::WatchLearn);
    const int Trade=Matter::StudyTable.Trade[Study];
    if(C->Of(Check(V,W,*N,Trade,N->Dc,Dice).Degree).Yield<.5)return;
    if(C->Of(Check(V,W,*C,Trade,C->Dc,Dice).Degree).Yield<.5)return;
    if(!Learn(W,Study))return;
    Tally().Roll[int(EFolkRoll::WatchLearned)]++;
    Happen(V,ETieEvent::Watched,Maker,Watcher,0,0,-1,Study);
}
void FFolkMap::Kin(FSettlement& V,int Harmed,int Doer,ETieEvent Event)
{
    if(!Hangs(ETieEvent::KinWronged))return;
    const auto& H=V.Folk[Harmed];
    const int16 Close[]={H.Partner,H.Mother,H.Sire,H.Child,H.Kept};
    for(int16 K:Close)if(V.Folk.IsValidIndex(K)&&K!=Doer&&K!=Harmed&&V.Folk[K].Alive())Happen(V,ETieEvent::KinWronged,Doer,K,0,0,-1,int(Event));
}
void FFolkMap::Trouble(FSettlement& V,int Slot,int Other,EFolkAct Act,FRandomStream& Dice)
{
    const auto& K=Rules->Checks;
    const auto& L=FolkLaw;
    auto& F=V.Folk[Slot];
    auto& O=V.Folk[Other];
    switch(Act){
    case EFolkAct::Forgive:
        // Letting a wrong go: nothing is rolled; it ends the grudge (the forgave row's ends) and turns the person (its drift).
        Tally().Roll[int(EFolkRoll::Forgives)]++;
        Happen(V,ETieEvent::Forgave,Slot,Other);
        break;
    case EFolkAct::Confront:{
        // Facing the one who wronged you: they answer through SoulSketcher (make it good, or stand their ground), swayed by the
        // confronter's persuasion. Standing their ground comes to blows: an opposed fight whose losing degrees are injuries.
        Tally().Roll[int(EFolkRoll::Confronts)]++;V.Today.Confronts++;
        const int Pick=Rules->Confronted>=0?Answer(V,Other,Rules->Confronted,Slot,&Dice):INDEX_NONE;
        if(Pick>=0&&Rules->Act[Pick]==EFolkAct::Amends){
            const double Back=FMath::Max(0.,FMath::Min<double>(O.Food-Rules->Ties.TakeLeaveDays*Daily(O),Rules->Ties.TakeDays*Daily(F)));
            O.Food-=float(Back);F.Food+=float(Back);
            Tally().Roll[int(EFolkRoll::Amends)]++;
            Happen(V,ETieEvent::MadeGood,Other,Slot);
            break;
        }
        const auto* C=K.Find(ECheckUse::Fight);
        const auto Got=Contest(V,F,O,*C,-1,Dice);V.Today.Fights++;
        const auto& D=C->Of(Got.Degree);
        const bool Won=Got.Degree>=EDegree::Success;
        if(Won){
            const double Back=FMath::Max(0.,FMath::Min<double>(O.Food-Rules->Ties.TakeLeaveDays*Daily(O),Rules->Ties.TakeDays*Daily(F)*D.Yield));
            O.Food-=float(Back);F.Food+=float(Back);
            Tally().Roll[int(EFolkRoll::Paybacks)]++;
            Happen(V,ETieEvent::PaidBack,Slot,Other);
            Kin(V,Other,Slot,ETieEvent::PaidBack);
        }else{
            Tally().Roll[int(EFolkRoll::Rebuffs)]++;
            Happen(V,ETieEvent::Rebuffed,Slot,Other);
            Kin(V,Slot,Other,ETieEvent::Rebuffed);
        }
        // Blows land last: an injury can kill, and the events above read both alive.
        const int Option=Rules->OptionOf[int(EFolkAct::Confront)];
        if(D.Hurt>=1&&V.Folk[Other].Alive()){Tally().Roll[int(EFolkRoll::FightHurts)]++;Injure(V,Other,Adult(O),Dice,C->Injury,Rules->OptionOf[int(EFolkAct::Stand)]);}
        if(D.Harm>=1&&V.Folk[Slot].Alive()){Tally().Roll[int(EFolkRoll::FightHurts)]++;Injure(V,Slot,Adult(F),Dice,C->Injury,Option);}
        break;
    }
    case EFolkAct::Drive:{
        // Driving someone off: an opposed check; driven off, they keep away (the driven-off row shuns).
        Tally().Roll[int(EFolkRoll::Drives)]++;
        const auto* C=K.Find(ECheckUse::Drive);
        const auto Got=Contest(V,F,O,*C,-1,Dice);V.Today.Fights++;
        const auto& D=C->Of(Got.Degree);
        if(Got.Degree>=EDegree::Success){
            Tally().Roll[int(EFolkRoll::DrivenOff)]++;
            Happen(V,ETieEvent::DrivenOff,Slot,Other);
            Kin(V,Other,Slot,ETieEvent::DrivenOff);
        } // stood firm: nothing changes but what the blows below may do
        const int Option=Rules->OptionOf[int(EFolkAct::Drive)];
        if(C->Injury>=0&&D.Hurt>=1&&V.Folk[Other].Alive()){Tally().Roll[int(EFolkRoll::FightHurts)]++;Injure(V,Other,Adult(O),Dice,C->Injury,-1);}
        if(C->Injury>=0&&D.Harm>=1&&V.Folk[Slot].Alive()){Tally().Roll[int(EFolkRoll::FightHurts)]++;Injure(V,Slot,Adult(F),Dice,C->Injury,Option);}
        break;
    }
    default: break;
    }
    (void)L;
}
bool FFolkMap::Start(FSettlement& V,int Slot,int Option,int Subject,FRandomStream& Dice){
    const auto& L=FolkLaw;
    auto& F=V.Folk[Slot];
    int Days=Rules->Days[Option];
    // A lesson lasts as long as the learner and teacher need (the learner's pace, the teacher's speech and
    // thought); a courtship as long as the courter's speech needs. Both sides take those days.
    auto Pair=[&](int Other,int OtherOption,int Topic,double Pace=0){
        auto& O=V.Folk[Other];
        F.Target=int16(Other);O.Target=int16(Slot);
        int Took=Rules->Days[OtherOption];
        if(Pace>0)Took=Days=FMath::Clamp(FMath::RoundToInt(Days/Pace),1,255);
        O.Option=uint8(OtherOption);O.Days=uint8(FMath::Clamp(Took,1,255));O.Subject=uint8(Topic);
        F.Subject=uint8(Topic);
        O.Flags&=~EventFlag;
    };
    // Bounded search: household first, then a few sampled neighbours.
    auto Search=[&](TFunctionRef<bool(const FFolk&)> Fits,TArrayView<const int16> Household){
        for(int16 H:Household)if(V.Folk.IsValidIndex(H)&&H!=Slot&&V.Folk[H].Alive()&&Fits(V.Folk[H]))return int(H);
        for(int K=0;K<L.Candidates;K++){
            const int C=Dice.RandRange(0,V.Folk.Num()-1);
            if(C!=Slot&&V.Folk[C].Alive()&&Fits(V.Folk[C]))return C;
        }
        return int(INDEX_NONE);
    };
    auto Lesson=[&](uint32 Bits){
        for(int S=0;S<Matter::StudyCount;S++)if((Bits>>S&1)&&Rules->ProductOf[S]>=0)return S;
        return int(FMath::CountTrailingZeros(Bits));
    };
    switch(Rules->Act[Option]){
    case EFolkAct::Gather: case EFolkAct::Study: F.Subject=uint8(Subject);break;
    case EFolkAct::Works: if(!V.Works.IsValidIndex(Subject))return false;F.Subject=uint8(Subject);break;
    case EFolkAct::Make:{
        const int Row=Subject;
        if(Row<0)return false;
        const auto& P=Rules->Products[Row];
        for(int S=0;S<Matter::SubstanceCount;S++)if((P.Materials>>S&1)&&V.Goods[S]>=P.Samples){V.Goods[S]-=float(P.Samples);break;}
        F.Subject=uint8(Row);
        // A checked product's maker enters through the check: its length keeps skill and mood, not the trait and body scale.
        const double Pace=Rules->Checks.Find(ECheckUse::Make)?Moved(F,EBodyRule::Making):Scale(F,EBodyRule::Making);
        Days=FMath::Clamp(FMath::RoundToInt(P.Days*(1.-F.Skill[Matter::StudyTable.Trade[P.Study]]/255.*L.SkillSpeed)/Pace),1,255);
        Ran(F,EFolkScale::Making,Days);
        break;
    }
    case EFolkAct::Build:{
        const int Loose=Matter::SubstanceIndex(&Rule(V.Zone).Loose),Wood=Matter::SubstanceIndex(&Matter::Wood);
        const int S=V.Supply(Loose)>=V.Supply(Wood)?Loose:Wood;
        if(V.Supply(S)<L.HutSamples)return false;
        V.Ground[S]-=float(L.HutSamples);F.Subject=uint8(S);
        break;
    }
    case EFolkAct::Teach:{
        const int LearnOption=Rules->OptionOf[int(EFolkAct::Learn)];
        const int16 Home[]={F.Child,F.Partner};
        // Whom a teacher takes on: those they hold dear first (ties file seek rows), then the household, then neighbours.
        auto Fits=[&](const FFolk& C){return (F.Known&~C.Known)&&!Busy(C);};
        int Other=Seek(V,Slot,EFolkAct::Teach,Fits);
        if(Other<0)Other=Search(Fits,Home);
        if(Other<0||!Offer(V,Other,LearnOption,Slot))return false;
        // A checked lesson: the learner's and teacher's stats enter through the lesson's check, not its length.
        Pair(Other,LearnOption,Lesson(F.Known&~V.Folk[Other].Known),Rules->Checks.Find(ECheckUse::Learn)?0.:Scale(V.Folk[Other],EBodyRule::Learning)*Scale(F,EBodyRule::Teaching));
        break;
    }
    case EFolkAct::Learn:{
        const int TeachOption=Rules->OptionOf[int(EFolkAct::Teach)];
        const int16 Home[]={F.Mother,F.Sire,F.Partner};
        // Whom a learner seeks out: the well-regarded first (prestige-biased learning), then the household, then neighbours.
        auto Fits=[&](const FFolk& C){return (C.Known&~F.Known)&&!Busy(C)&&Adult(C);};
        int Other=Seek(V,Slot,EFolkAct::Learn,Fits);
        if(Other<0)Other=Search(Fits,Home);
        if(Other<0||!Offer(V,Other,TeachOption,Slot))return false;
        Pair(Other,TeachOption,Lesson(V.Folk[Other].Known&~F.Known),Rules->Checks.Find(ECheckUse::Learn)?0.:Scale(F,EBodyRule::Learning)*Scale(V.Folk[Other],EBodyRule::Teaching));
        break;
    }
    case EFolkAct::Court:{
        const int Least=Years(L.CourtYears);
        const bool Shy=Shuns(V,F,0); // keeps away from anyone at all (one pass; each candidate is checked only then)
        auto Fits=[&](const FFolk& C){return C.Sex!=F.Sex&&C.Partner<0&&BodyAge(C)>=Least&&!Busy(C)&&!Kin(V,F,C)&&!(Shy&&Shuns(V,F,C.Life.Id));};
        int Other=Seek(V,Slot,EFolkAct::Court,Fits);
        if(Other<0)Other=Search(Fits,TArrayView<const int16>());
        if(Other<0)return false;
        if(Rules->Courted>=0){
            // A say in courtship: the one courted answers through SoulSketcher, as a neighbour answers a request for food
            // (their own longing, mood, memories and their tie toward the suitor weigh it). A no is an event both can remember.
            const int Pick=Answer(V,Other,Rules->Courted,Slot,&Dice);
            if(Pick<0||Rules->Act[Pick]!=EFolkAct::Court){
                Tally().Declines++;
                Happen(V,ETieEvent::Declined,Other,Slot);
                return false;
            }
        }else if(!Offer(V,Other,Option,Slot))return false;
        const double Pace=Scale(F,EBodyRule::Courting);
        Pair(Other,Option,0,Pace<1?Pace:0.);
        break;
    }
    case EFolkAct::Raise: F.Target=F.Child;break;
    case EFolkAct::Move:
        // A couple goes together or not at all: the partner weighs it for themselves, and for the one who asks.
        if(const int P=F.Partner;V.Folk.IsValidIndex(P)&&V.Folk[P].Alive()){
            const auto& O=V.Folk[P];
            if(Busy(O))return false;
            const int Press=Pull(V,O)+FMath::RoundToInt(Rules->Gods.Follow*Regard(V,O,F.Life.Id,Slot));
            if(Press<=0||!Offer(V,P,Option,Slot,FMath::Min(Press,1000)))return false;
            Pair(P,Option,0);
        }
        break;
    case EFolkAct::Ask:{
        // Household first, then a few sampled neighbours with food to spare. An orphan's neighbour
        // first decides whether to take the child in; otherwise, or after leaving it, whether to give.
        // Door to door: each neighbour asked answers for themselves; the walk stops at the first who helps.
        Tally().Asks++;V.Today.Asks++;
        const bool Orphan=!Adult(F)&&!Provided(V,F);
        const int16 Home[]={F.Partner,F.Mother,F.Sire,F.Kept};
        bool Helped=false;
        const auto& X=Rules->Ties;
        int16 Asked[16];int AskedCount=0; // with ties, nobody is asked twice in one walk
        const bool Shy=Shuns(V,F,0);
        auto Spare=[&](const FFolk& G){return Adult(G)&&G.Food>=L.AskSpareDays*Daily(G);};
        auto Ask=[&](int Other){
            auto& G=V.Folk[Other];
            if(Other==Slot||!G.Alive()||!Spare(G))return false;
            if(X.Active){
                for(int K=0;K<AskedCount;K++)if(Asked[K]==Other)return false;
                if(Regard(V,F,G.Life.Id,Other)<X.AskFloor||(Shy&&Shuns(V,F,G.Life.Id)))return false; // nobody asks someone they resent or keep away from
                if(AskedCount<int(UE_ARRAY_COUNT(Asked)))Asked[AskedCount++]=int16(Other);
            }
            if(Orphan){
                const int Pick=Answer(V,Other,Rules->Orphan,Slot);
                if(Pick>=0&&Rules->Act[Pick]==EFolkAct::Take){
                    F.Keeper=G.Life.Id;F.Kept=int16(Other);Tally().TakenIn++;Rehouse(V);
                    Note(V,EFolkEvent::TakenIn,G.Life.Id,0,F.Life.Id);
                    Happen(V,ETieEvent::TakenIn,Other,Slot);
                    return true;
                }
            }
            const int Pick=Answer(V,Other,Rules->Asked,Slot,&Dice);
            if(Pick<0||Rules->Act[Pick]!=EFolkAct::Give){
                Tally().Refusals++;Note(V,EFolkEvent::Refused,G.Life.Id,0,F.Life.Id,float(FMath::Max(0.,FMath::Min(G.Food-L.AskKeepDays*Daily(G),L.AskGiftDays*Daily(F)))));
                Happen(V,ETieEvent::Refused,Other,Slot);
                return false;
            }
            const double Gift=FMath::Min(G.Food-L.AskKeepDays*Daily(G),L.AskGiftDays*Daily(F));
            G.Food-=float(Gift);F.Food+=float(Gift);Tally().Gifts++;
            Note(V,EFolkEvent::Given,G.Life.Id,0,F.Life.Id,float(Gift));
            Happen(V,ETieEvent::Given,Other,Slot);
            return true;
        };
        // Whom a hungry person asks first: the one they hold dearest or regard most (ties file seek row).
        if(const int First=Seek(V,Slot,EFolkAct::Ask,Spare);First>=0)Helped=Ask(First);
        for(int16 H:Home)if(!Helped&&V.Folk.IsValidIndex(H))Helped=Ask(H);
        // The asker's body (speech, in folk-bodies.json) sets how many neighbours they reach.
        const int Reach=FMath::RoundToInt(L.Candidates*Scale(F,EBodyRule::Asking));
        for(int K=0;K<Reach&&!Helped;K++)Helped=Ask(Dice.RandRange(0,V.Folk.Num()-1));
        if(!Helped)return false;
        break;
    }
    case EFolkAct::Seize:{
        // Taking from a pantry without asking: the victim Urgency found (Victim), never the household.
        const auto& X=Rules->Ties;
        const int Best=Subject;
        if(Best<0)return false;
        auto& G=V.Folk[Best];
        double Got=FMath::Min(G.Food-X.TakeLeaveDays*Daily(G),X.TakeDays*Daily(F));
        if(Got<=0)return false;
        if(const auto* C=Rules->Checks.Find(ECheckUse::Take)){
            // The taker's check against the keeper's (a keeper on watch is harder to take from). Foiled: nothing taken and
            // the keeper knows who tried.
            const auto R=Contest(V,F,G,*C,-1,Dice);
            const auto& D=C->Of(R.Degree);
            const bool Watching=G.Days&&G.Option!=NoOption&&Rules->Act[G.Option]==EFolkAct::Watch;
            if(D.Yield<=0){
                Tally().Roll[int(EFolkRoll::Foiled)]++;V.Today.Foiled++;
                if(Watching)Tally().Roll[int(EFolkRoll::FoiledWatching)]++;
                G.Flags|=EventFlag;
                Happen(V,ETieEvent::Foiled,Slot,Best);
                F.Option=uint8(Option);F.Days=uint8(FMath::Clamp(Days,1,255));
                return true; // the attempt took the day
            }
            Got=FMath::Min(G.Food-X.TakeLeaveDays*Daily(G),X.TakeDays*Daily(F)*D.Yield);
            if(Got<=0)return false;
        }
        G.Food-=float(Got);F.Food+=float(Got);Tally().Takes++;V.Today.Takes++;
        G.Flags|=EventFlag; // the one taken from knows who did it
        Note(V,EFolkEvent::Taken,F.Life.Id,0,G.Life.Id,float(Got));
        Happen(V,ETieEvent::Taken,Slot,Best);
        break;
    }
    case EFolkAct::Force:{
        // Taking openly by force: the taker's check against the victim's resistance; the losing degrees are injuries.
        const auto& X=Rules->Ties;
        const int Best=Subject;
        if(Best<0)return false;
        auto& G=V.Folk[Best];
        const auto* C=Rules->Checks.Find(ECheckUse::Force);
        const auto R=Contest(V,F,G,*C,-1,Dice);
        const auto& D=C->Of(R.Degree);
        const double Got=FMath::Max(0.,FMath::Min(G.Food-X.TakeLeaveDays*Daily(G),X.TakeDays*Daily(F)*D.Yield));
        G.Flags|=EventFlag;
        if(Got>0){
            G.Food-=float(Got);F.Food+=float(Got);Tally().Roll[int(EFolkRoll::Forced)]++;V.Today.Takes++;
            Note(V,EFolkEvent::Taken,F.Life.Id,1,G.Life.Id,float(Got));
            Happen(V,ETieEvent::Forced,Slot,Best);
            Kin(V,Best,Slot,ETieEvent::Forced);
        }else{Tally().Roll[int(EFolkRoll::ForceFoiled)]++;V.Today.Foiled++;Happen(V,ETieEvent::Foiled,Slot,Best);}
        F.Option=uint8(Option);F.Days=uint8(FMath::Clamp(Days,1,255));
        if(C->Injury>=0&&D.Hurt>=1&&G.Alive()){Tally().Roll[int(EFolkRoll::FightHurts)]++;Injure(V,Best,Adult(G),Dice,C->Injury,-1);}
        if(C->Injury>=0&&D.Harm>=1&&F.Alive()){Tally().Roll[int(EFolkRoll::FightHurts)]++;Injure(V,Slot,true,Dice,C->Injury,Option);}
        return true;
    }
    case EFolkAct::Watch: Tally().Roll[int(EFolkRoll::Watches)]++;V.Today.Watches++;break;
    case EFolkAct::Confront: case EFolkAct::Forgive: case EFolkAct::Drive:
        // The deed is done when the day is: the one in mind is who Urgency found.
        if(Subject<0||!V.Folk.IsValidIndex(Subject))return false;
        F.Target=int16(Subject);
        break;
    case EFolkAct::Visit:{
        // Whom to keep company with: the ties file's visit row first (those held dear), then a few sampled neighbours
        // outside the household whom the visitor does not resent. The host is not taken from their own day.
        const int16 Home[]={F.Partner,F.Mother,F.Sire,F.Child,F.Kept};
        const bool Shy=Shuns(V,F,0);
        auto Fits=[&](const FFolk& C){
            const int O=int(&C-V.Folk.GetData());
            for(int16 H:Home)if(H==O)return false;
            return O!=Slot&&C.Alive()&&!Busy(C)&&!(Shy&&Shuns(V,F,C.Life.Id));
        };
        int Other=Seek(V,Slot,EFolkAct::Visit,Fits);
        if(Other<0)Other=Search([&](const FFolk& C){return Fits(C)&&Regard(V,F,C.Life.Id,int(&C-V.Folk.GetData()))>=0;},TArrayView<const int16>());
        if(Other<0)return false;
        F.Target=int16(Other);Tally().Visits++;
        Note(V,EFolkEvent::Visited,F.Life.Id,0,V.Folk[Other].Life.Id);
        break;
    }
    default: break;
    }
    F.Option=uint8(Option);F.Days=uint8(FMath::Clamp(Days,1,255));
    return true;
}
void FFolkMap::Decide(FSettlement& V,int Slot,FRandomStream& Dice)
{
    auto& F=V.Folk[Slot];
    TArray<FSoulChoice,TInlineAllocator<16>> Choices;
    int Subjects[256];
    {
        const FLookScope Looking(*this,F);
        FFolkTilts Mem;TakeStock(V,F,Mem); // mood and felt memories, one pass
        const bool Grown=Adult(F)&&!Unable(F); // children and those whose bodies cannot work are offered no work
        const int Food=Hunger(V,F);
        const uint8 Missing=uint8(SearchAndFoodBlocks(F,Food)|(Grown?0:FFolkRules::NeedsWork)|
            (F.MayFeelWrongOrShun(Day)?0:FFolkRules::NeedsWrong));
        // Notice and judge (folk-checks.json): an option reaches SoulSketcher only if the person notices it (a Senses check
        // against how plain it is, need lowering the bar), at the worth they judge it (a Wits check sets the error). One
        // notice roll a decision (one draw: how alert the person is as they weigh the day), read against each option's own
        // difficulty; each judged option its own roll (one draw each), so misjudgements of different options are independent.
        const auto& K=Rules->Checks;
        const auto* Notice=K.Find(ECheckUse::Notice);
        const auto* Judge=K.Find(ECheckUse::Judge);
        int Sees=MAX_int32,Weighs=MAX_int32,SeeDie=0;
        for(const auto& C:Rules->Policy.Situations[Rules->Day].Options){
            const uint8 Required=Rules->Requirements[C.Option];
            if(Required&Missing)continue;
            // Only prompted options need their tilt before testing feasibility. Skip all other tilts on unavailable deeds.
            const bool Prompted=(Required&FFolkRules::NeedsPrompt)!=0;
            int Tilted=0;
            if(Prompted){
                Tilted=Tilt(F,C.Option,Mem);
                if(!Tilted)continue;
            }
            Subjects[C.Option]=INDEX_NONE;
            int Urge=Urgency(V,F,C.Option,Subjects[C.Option],Food);
            if(Urge<0)continue;
            // A god's calling: worth added to what they already weigh, always noticed, pressing at least so much. Never a pick.
            const int Call=F.Calling?Rules->Works.Disciplines[F.Calling-1].Tilt(C.Option):0;
            if(Call)Urge=FMath::Max(Urge,Rules->Works.UrgeQ);
            // Group ties tilt it; so do the mood and what the person still feels about their past (folk-mind.json).
            // Unnoticed options cost nothing more: noticing comes before the worth is weighed.
            if(Notice&&!Call&&K.NoticeDc[C.Option]>=0){
                if(Sees==MAX_int32){Sees=Mod(V,F,*Notice);SeeDie=Dice.RandRange(1,K.Die);}
                const auto R=K.Read(SeeDie,Sees,K.NoticeDc[C.Option]-K.NeedEase*Urge/1000);
                Tally().Checks[int(ECheckUse::Notice)][int(R.Degree)]++;
                if(Checked)Checked(V,F,ECheckUse::Notice,R.Degree,R.Margin);
                if(R.Degree<EDegree::Success){Tally().Roll[int(EFolkRoll::Unnoticed)]++;continue;}
                Tally().Roll[int(EFolkRoll::Noticed)]++;
            }
            if(!Prompted)Tilted=Tilt(F,C.Option,Mem);
            Tilted+=Call;
            if(V.Learning&&(Rules->Act[C.Option]==EFolkAct::Teach||Rules->Act[C.Option]==EFolkAct::Learn))Tilted+=V.Learning; // a school stands
            int Worth=FMath::Clamp(Scaled(C.Worth,Urge)+Shift(V,F,C.Option,INDEX_NONE)+Tilted,0,1000);
            if(Judge&&K.Judged[C.Option]){
                if(Weighs==MAX_int32)Weighs=Mod(V,F,*Judge);
                const auto R=K.Roll(Weighs,Judge->Dc,Dice);
                Tally().Checks[int(ECheckUse::Judge)][int(R.Degree)]++;
                if(Checked)Checked(V,F,ECheckUse::Judge,R.Degree,R.Margin);
                const int Error=Judge->Of(R.Degree).Error;
                // Which way a judgement errs: the die's own parity; a critical failure reads a danger as a chance.
                const int Sign=R.Degree==EDegree::CritFail?(K.Danger[C.Option]?1:-1):(R.Die&1?1:-1);
                if(Error){Tally().Roll[int(EFolkRoll::Judged)]++;if(R.Degree==EDegree::CritFail&&K.Danger[C.Option])Tally().Roll[int(EFolkRoll::Overrated)]++;}
                Worth=FMath::Clamp(Worth+Sign*Error,0,1000);
            }
            Choices.Add({C.Option,Worth});
        }
    }
    const int Standing=F.Option==NoOption?INDEX_NONE:F.Option;
    for(int Try=0;Try<3&&!Choices.IsEmpty();Try++){
        const auto Verdict=Rules->Policy.Evaluate(F.Soul,Choices,Standing);
        Decided(V,F,Verdict,Choices,Standing,Rules->Day);
        Tally().Decisions++;
        if(!Verdict.HasPick)return;
        const int Pick=Verdict.Pick.Option;
        if(Start(V,Slot,Pick,Subjects[Pick],Dice)){
            Tally().Chosen[Pick*3+Band(F.Soul,Rules->Lead[Pick])]++;
            return;
        }
        if(Rules->Requirements[Pick]&FFolkRules::NeedsSearch)F.Wait=uint8(FolkLaw.SearchWaitDays);
        Choices.RemoveAll([Pick](const FSoulChoice& C){return C.Option==Pick;});
    }
}
void FFolkMap::Surplus(FSettlement& V,int Slot)
{
    auto& F=V.Folk[Slot];
    FSoulChoice Choices[2];
    int Count=0;
    {
        const FLookScope Looking(*this,F);
        FFolkTilts Mem;TakeStock(V,F,Mem); // mood and felt memories, one pass
        for(const auto& C:Rules->Policy.Situations[Rules->Surplus].Options){
            const int Urge=Urgency(V,F,C.Option);
            // A tie to the village is the reason to fill its granary (ties file weight rows); a remembered hunger to keep it.
            if(Urge>=0&&Count<2)Choices[Count++]={C.Option,FMath::Clamp(Scaled(C.Worth,Urge)+Shift(V,F,C.Option,INDEX_NONE)+Tilt(F,C.Option,Mem),0,1000)};
        }
    }
    const auto Verdict=Rules->Policy.Evaluate(F.Soul,TConstArrayView<FSoulChoice>(Choices,Count));
    Decided(V,F,Verdict,TConstArrayView<FSoulChoice>(Choices,Count),INDEX_NONE,Rules->Surplus);
    Tally().Decisions++;
    if(!Verdict.HasPick)return;
    const int Pick=Verdict.Pick.Option;
    Tally().Chosen[Pick*3+Band(F.Soul,Rules->Lead[Pick])]++;
    if(Rules->Act[Pick]!=EFolkAct::Share){Tally().Keeps++;return;}
    const double Give=F.Food-FolkLaw.KeepPantryDays*FolkLaw.RationUnits;
    if(Give<=0)return;
    F.Food-=float(Give);V.Granary+=Give;Tally().Shares++;
    Happen(V,ETieEvent::Shared,Slot,INDEX_NONE);
}
int FFolkMap::Answer(FSettlement& V,int Slot,int Situation,int Asker,FRandomStream* Dice)
{
    auto& F=V.Folk[Slot];
    FSoulChoice Choices[4];
    int Count=0;
    // Persuading: the asker's check enters the answerer's judged worth of the yes options its row names (one draw).
    int Sway=0;
    if(const auto* P=Dice?Rules->Checks.Find(ECheckUse::Persuade):nullptr){
        Sway=P->Of(Check(V,V.Folk[Asker],*P,-1,P->Dc,*Dice).Degree).Sway;
        if(Sway>0)Tally().Roll[int(EFolkRoll::Persuaded)]++;
    }
    {
        const FLookScope Looking(*this,F);
        FFolkTilts Mem;TakeStock(V,F,Mem); // mood and felt memories, one pass
        for(const auto& C:Rules->Policy.Situations[Situation].Options){
            const int Row=Rules->Need[C.Option];
            const bool ForAsker=Rules->Mind.Needs.IsValidIndex(Row)&&Rules->Mind.Needs[Row].Source==ENeedSource::Asker;
            const int Urge=ForAsker?Hunger(V,V.Folk[Asker]):Need(V,F,Row);
            // The tie toward the one at the door (and an orphan's dead parents) tilts giving and taking in; so do mood and memory.
            if(Count<4)Choices[Count++]={C.Option,FMath::Clamp(Scaled(C.Worth,Urge)+Shift(V,F,C.Option,Asker)+Tilt(F,C.Option,Mem)+(Rules->Checks.Sways[C.Option]?Sway:0),0,1000)};
        }
    }
    const auto Verdict=Rules->Policy.Evaluate(F.Soul,TConstArrayView<FSoulChoice>(Choices,Count));
    Decided(V,F,Verdict,TConstArrayView<FSoulChoice>(Choices,Count),INDEX_NONE,Situation);
    Tally().Decisions++;
    return Verdict.HasPick?Verdict.Pick.Option:INDEX_NONE;
}
bool FFolkMap::Provided(const FSettlement& V,const FFolk& F) const
{
    return (F.Life.Parent&&Linked(V,F.Mother,F.Life.Parent))||(F.Father&&Linked(V,F.Sire,F.Father))||(F.Keeper&&Linked(V,F.Kept,F.Keeper));
}
double FFolkMap::Daily(const FFolk& F) const
{
    return ((Adult(F)?1.:FolkLaw.ChildRation)*Scale(F,EBodyRule::Rations)+F.Mouths*.1)*FolkLaw.RationUnits;
}
double FFolkMap::Work(FSettlement& V,int Slot,FRandomStream& Dice)
{
    const auto& L=FolkLaw;
    const auto& K=Rules->Checks;
    auto& F=V.Folk[Slot];
    auto Wear=[&](uint8& Held){if(Held&&Dice.FRand()<1./L.ToolLifeDays)--Held;};
    auto Handle=[&](int S,double Count){
        F.Handled[S]=uint8(FMath::Min(255,F.Handled[S]+FMath::RoundToInt(Count)));
        Reveal(V,F,S);
    };
    const double Carry=(1.+(F.Baskets?Rules->Bonus[int(EFolkEffect::Baskets)]:0.))*V.Haul; // roads shorten every trip
    // A checked deed: the stats and skill its row names enter through the check, so its yield keeps only tools,
    // tiredness and the mood (the trait, body and skill factors of Output go). Its degree is what the day brings.
    auto Tooled=[&](EBodyRule Rule){return (1.+(F.Tools?Rules->Bonus[int(EFolkEffect::Tools)]:0.))*(1.-F.Tired/255.*L.TiredDrag)*Moved(F,Rule);};
    double Exposure=-1;
    switch(Rules->Act[F.Option]){
    case EFolkAct::Forage:{
        const int Trade=TradeOfSubstance(V.Plant);
        const double Reach=FMath::Clamp(V.Forage/(V.ForageCap*L.DepletionCover),0.,1.);
        double Yield,Gain=1;
        if(const auto* C=K.Find(ECheckUse::Forage)){
            const auto& D=C->Of(Check(V,F,*C,Trade,C->Dc,Dice).Degree);
            Yield=D.Yield*Tooled(EBodyRule::Foraging);Gain=D.Skill;Exposure=D.Harm;
        }else Yield=Output(F,Trade,EBodyRule::Foraging);
        const double Got=FMath::Min(V.Forage,L.ForagePerDay*Yield*Carry*Reach);
        V.Forage-=Got;F.Food+=float(Got);Ran(F,EFolkScale::Yield,Yield);
        if(Worked)Worked(V,F,EFolkAct::Forage,Got);
        Handle(V.Plant,1);Practice(F,Trade,Gain);Wear(F.Tools);Wear(F.Baskets);
        break;
    }
    case EFolkAct::Gather:{
        const int S=F.Subject,Trade=TradeOfSubstance(S);
        double Yield,Gain=1;
        if(const auto* C=K.Find(ECheckUse::Gather)){
            const auto& D=C->Of(Check(V,F,*C,Trade,C->Dc,Dice).Degree);
            Yield=D.Yield*Tooled(EBodyRule::Gathering);Gain=D.Skill;Exposure=D.Harm;
        }else Yield=Output(F,Trade,EBodyRule::Gathering);
        const double Got=FMath::Min(V.Supply(S),L.GatherPerDay*Yield*Carry);
        Ran(F,EFolkScale::Yield,Yield);
        if(S==V.Plant)V.Forage-=Got*Matter::FoodUnitsPerSample;else V.Ground[S]-=float(Got);
        V.Goods[S]+=float(Got);
        if(Worked)Worked(V,F,EFolkAct::Gather,Got);
        Handle(S,1);Practice(F,Trade,Gain);Wear(F.Tools);Wear(F.Baskets);
        break;
    }
    case EFolkAct::Study:{
        // Working something out alone: the check sets how much handling the day's study gives.
        const int Trade=TradeOfSubstance(F.Subject);
        int Handling;double Gain=1;
        if(const auto* C=K.Find(ECheckUse::Study)){
            const auto& D=C->Of(Check(V,F,*C,Trade,C->Dc,Dice).Degree);
            Handling=FMath::RoundToInt(L.StudyHandling*D.Yield*Moved(F,EBodyRule::Studying));Gain=D.Skill;Exposure=D.Harm;
        }else Handling=FMath::RoundToInt(L.StudyHandling*Scale(F,EBodyRule::Studying));
        Handle(F.Subject,Handling);Practice(F,Trade,Gain);Ran(F,EFolkScale::Learning,Handling);
        if(Worked)Worked(V,F,EFolkAct::Study,Handling);
        break;
    }
    case EFolkAct::Make:{
        const int Trade=Matter::StudyTable.Trade[Rules->Products[F.Subject].Study];
        // A checked product is attempted when it is finished; the days of work are practice without the trait scale.
        if(K.Find(ECheckUse::Make)){Practice(F,Trade);Exposure=0;}
        else Practice(F,Trade,Scale(F,EBodyRule::Making));
        Wear(F.Tools);
        break;
    }
    case EFolkAct::Build: Handle(F.Subject,1);Practice(F,TradeOfSubstance(F.Subject));Wear(F.Tools);if(K.Find(ECheckUse::Build))Exposure=0;break;
    case EFolkAct::Works:{
        const int Trade=TradeOfSubstance(Matter::SubstanceIndex(&Matter::Wood));
        double Yield,Gain=1;
        if(const auto* C=K.Find(ECheckUse::Build)){
            const auto& D=C->Of(Check(V,F,*C,Trade,C->Dc,Dice).Degree);
            Yield=D.Yield*Tooled(EBodyRule::Building);Gain=D.Skill;
        }else Yield=Output(F,Trade,EBodyRule::Building);
        WorkOn(V,F,Yield,Carry);
        Practice(F,Trade,Gain);Wear(F.Tools);
        break;
    }
    case EFolkAct::Worship:
        if(V.Altars)V.Prayer+=Rules->Works.PrayerWorship*(1.+FMath::Max(0,StoredToward(V,F,TieTarget(ETieTarget::God,V.God)))/1000.);
        break;
    case EFolkAct::Raise:
        if(V.Folk.IsValidIndex(F.Target)){
            auto& C=V.Folk[F.Target];
            if(C.Alive()&&(C.Life.Parent==F.Life.Id||C.Father==F.Life.Id)){C.Care=uint8(L.CareDays);Upbring(V,Slot,F.Target);}
        }
        break;
    default: break;
    }
    return Exposure;
}double FFolkMap::Finish(FSettlement& V,int Slot,FRandomStream& Dice)
{
    const auto& L=FolkLaw;
    const auto& K=Rules->Checks;
    auto& F=V.Folk[Slot];
    const auto Act=Rules->Act[F.Option];
    double Exposure=-1;
    auto Partnered=[&](EFolkAct With){
        if(!V.Folk.IsValidIndex(F.Target))return (FFolk*)nullptr;
        auto& O=V.Folk[F.Target];
        return O.Alive()&&O.Target==Slot&&O.Option!=NoOption&&Rules->Act[O.Option]==With?&O:nullptr;
    };
    // Need meters eased by finishing this act (folk-needs.json).
    for(const auto& E:Rules->Mind.EaseOfAct[int(Act)])Ease(F,E.Key,E.Value);
    switch(Act){
    case EFolkAct::Make:{
        const auto& P=Rules->Products[F.Subject];
        // The attempt: the degree's yield is how many come out whole (a count product) or the share of its amount; under a
        // half the materials are spoiled and nothing is made.
        double Yield=1;
        if(const auto* C=K.Find(ECheckUse::Make)){
            const int Trade=Matter::StudyTable.Trade[P.Study];
            const auto& D=C->Of(Check(V,F,*C,Trade,C->Dc,Dice).Degree);
            Yield=D.Yield;Practice(F,Trade,D.Skill);Exposure=D.Harm*P.Days;
        }
        if(Yield<.5)break;
        const int Count=FMath::Max(1,FMath::RoundToInt(Yield));
        switch(P.Effect){
        case EFolkEffect::Tools: F.Tools=uint8(FMath::Min<int>(L.ToolHold,F.Tools+Count));break;
        case EFolkEffect::Baskets: F.Baskets=uint8(FMath::Min<int>(L.ToolHold,F.Baskets+Count));break;
        case EFolkEffect::Keep: V.Keep+=P.Amount*Yield;break;
        case EFolkEffect::Shelter: V.Beds+=P.Amount*Yield;if(Rules->HouseholdBeds)Bed(V,HouseholdOf(V,Slot),P.Amount*Yield);break;
        }
        Tally().Made[F.Subject]++;V.Made[F.Subject]++;
        Note(V,EFolkEvent::Made,F.Life.Id,F.Subject);
        // Those at home may pick the technique up by watching (knowledge spreading without a lesson).
        if(K.Find(ECheckUse::WatchLearn)){
            const int16 Home[]={F.Partner,F.Child,F.Mother,F.Sire,F.Kept};
            for(int16 H:Home)if(V.Folk.IsValidIndex(H)&&H!=Slot&&V.Folk[H].Alive())Watching(V,H,Slot,P.Study,Dice);
        }
        break;
    }
    case EFolkAct::Build:{
        double Yield;
        if(const auto* C=K.Find(ECheckUse::Build)){
            const int Trade=TradeOfSubstance(F.Subject);
            const auto& D=C->Of(Check(V,F,*C,Trade,C->Dc,Dice).Degree);
            Yield=D.Yield*(1.+(F.Tools?Rules->Bonus[int(EFolkEffect::Tools)]:0.))*(1.-F.Tired/255.*L.TiredDrag)*Moved(F,EBodyRule::Building);
            Practice(F,Trade,D.Skill);Exposure=D.Harm*Rules->Days[F.Option];
        }else Yield=Output(F,TradeOfSubstance(F.Subject),EBodyRule::Building);
        V.Beds+=L.HutBeds*Yield;Ran(F,EFolkScale::Yield,Yield);
        if(Rules->HouseholdBeds)Bed(V,HouseholdOf(V,Slot),L.HutBeds*Yield); // the builder's household sleeps in what they build
        break;
    }
    case EFolkAct::Teach:
        if(auto* O=Partnered(EFolkAct::Learn);O&&Lesson(V,Slot,F.Target,Dice)&&Learn(*O,F.Subject)){
            Tally().Lessons++;Note(V,EFolkEvent::Lesson,O->Life.Id,F.Subject,F.Life.Id);Happen(V,ETieEvent::Lesson,Slot,F.Target);
        }
        break;
    case EFolkAct::Learn:
        if(auto* O=Partnered(EFolkAct::Teach);O&&Lesson(V,F.Target,Slot,Dice)&&Learn(F,F.Subject)){
            Tally().Lessons++;Note(V,EFolkEvent::Lesson,F.Life.Id,F.Subject,O->Life.Id);Happen(V,ETieEvent::Lesson,F.Target,Slot);
        }
        break;
    case EFolkAct::Court:
        if(auto* O=Partnered(EFolkAct::Court);O&&F.Partner<0&&O->Partner<0){
            F.Partner=F.Target;O->Partner=int16(Slot);Tally().Courtships++;Rehouse(V);
            Note(V,EFolkEvent::Paired,F.Life.Id,0,O->Life.Id);
            Happen(V,ETieEvent::Partnered,Slot,F.Target);
        }
        break;
    case EFolkAct::Explore:{
        const double Find=L.ExploreFind*Scale(F,EBodyRule::Finding);
        Ran(F,EFolkScale::Finding,Find);
        if(V.Found<FFolkLaw::NearbySources&&Dice.FRand()<Find){
            const int J=V.Found++;
            if(V.Sources[J]!=NoOption){V.Ground[V.Sources[J]]+=V.SourceSamples[J];Tally().Finds++;}
        }
        break;
    }
    case EFolkAct::Visit:
        // The host still lives in that slot (not a newborn placed there since the visit began).
        if(V.Folk.IsValidIndex(F.Target)&&F.Target!=Slot&&V.Folk[F.Target].Alive()&&V.Folk[F.Target].Life.Born<Day-Rules->Days[F.Option]){
            Happen(V,ETieEvent::Visited,Slot,F.Target);
            // Company is talk, and what a god did to them is what people talk of.
            Tell(V,Slot,F.Target);Tell(V,F.Target,Slot);
            // A visitor beside someone at work may pick up what they are making.
            const auto& H=V.Folk[F.Target];
            if(K.Find(ECheckUse::WatchLearn)&&H.Days&&H.Option!=NoOption&&Rules->Act[H.Option]==EFolkAct::Make)
                Watching(V,Slot,F.Target,Rules->Products[H.Subject].Study,Dice);
        }
        break;
    case EFolkAct::Move: if(Here.Part&&V.Neighbour>=0)Here.Part->Leaving.Add(F.Life.Id);break;
    // A watch ends with the day; confronting, letting go and driving off are deeds against the one in mind.
    case EFolkAct::Confront: case EFolkAct::Forgive: case EFolkAct::Drive:
        if(V.Folk.IsValidIndex(F.Target)&&F.Target!=Slot&&V.Folk[F.Target].Alive())Trouble(V,Slot,F.Target,Act,Dice);
        break;
    default: break;
    }
    F.Target=-1;
    return Exposure;
}
void FFolkMap::Live(FSettlement& V,FFolkDayPart& Part)
{
    const auto& L=FolkLaw;
    Part.Dice=FRandomStream(int32(V.Key+uint32(Day)*0x9e3779b9u));
    FRandomStream& Dice=Part.Dice;
    V.Today={};
    const int YearDay=Day%DaysPerYear;
    const double C=V.Climate[YearDay*FFolkLaw::ClimateSamples/DaysPerYear];
    // Standing forage regrows with the logistic shape of range grass while it is warm enough to grow.
    if(V.ForageCap>0&&FMath::IsWithinInclusive(C,MinGrowingC,MaxGrowingC)){
        const double Cover=V.Forage/V.ForageCap;
        V.Forage=FMath::Min(V.ForageCap,V.Forage+V.ForageCap*L.ForageRegrowth*(Cover+L.SeedBank)*(1.-Cover));
    }
    V.Beds*=1.-L.ShelterDecayPerYear/DaysPerYear;
    if(Rules->HouseholdBeds){
        // Beds belong to households: each holder's beds wear the same way; the village count is their sum.
        double Sum=0;
        for(auto& F:V.Folk)if(F.Alive()&&F.Beds>0){F.Beds*=float(1.-L.ShelterDecayPerYear/DaysPerYear);Sum+=F.Beds;}
        V.Beds=Sum;
        Homes(V);
    }
    // Loose wood grows back toward the habitat's standing wood (its canopy, Habitats.h Trees) while it is warm enough to grow.
    if(Rules->WoodRegrowth>0&&FMath::IsWithinInclusive(C,MinGrowingC,MaxGrowingC)){
        const double Stand=Matter::Wood.SamplesPerSite*L.StockPerSample*Rule(V.Zone).Trees*Rules->WoodStand;
        float& Wood=V.Ground[Matter::SubstanceIndex(&Matter::Wood)];
        if(Wood<Stand)Wood=float(FMath::Min(Stand,Wood+(Stand-Wood)*Rules->WoodRegrowth/DaysPerYear));
    }
    const double Cover=V.Living?FMath::Min(1.,V.Beds/V.Living):1.;
    const double Spoil=L.SpoilPerDay*(1.-(V.Stored>0?FMath::Min(1.,V.Keep/V.Stored):1.));
    V.Granary*=1.-Spoil;
    const double Chill=FMath::Max(0.,L.ComfortC-C)*L.ColdPerDegree;
    const int AdultDays=Years(L.AdultYears),Fertile=Years(L.FertileYears),Barren=Years(L.FertileEndYears),Spacing=Years(L.BirthSpacingYears);
    const double Birth=L.BirthsPerYear/DaysPerYear;
    auto& Conceived=Part.Conceived;
    Conceived.Reset();
    // Standing: what others hold toward each person, refreshed at most every few days and only when ties moved.
    const auto& Ties=Rules->Ties;
    if(Ties.Active&&V.TiesMoved&&Day-V.StandingDay>=Ties.StandingDays)RefreshStanding(V);
    // Bodies first: wounds, bleeds and sickness heal by yesterday's rest and food; wounds fester; sickness passes on.
    Heal(V,Dice);
    const auto& Anatomy=Rules->Body;
    int Hungry=0;
    double Stored=V.Granary;
    const int Count=V.Folk.Num();
    for(int I=0;I<Count;I++){
        auto& F=V.Folk[I];
        if(!F.Alive())continue;
        bool Event=(F.Flags&EventFlag)!=0;
        F.Flags&=~EventFlag;
        const int Body=BodyAge(F);
        const bool Grown=Body>=AdultDays;
        const bool Carried=Grown&&Unable(F);
        // Eat: own pantry, then a dependant's providers (each keeps their own ration), then the village granary.
        // A child's providers are its parents or keeper; an adult who cannot work is carried by their partner too.
        // A provider counts the dependant's ration among the mouths they feed and hears when it goes unfed.
        const double Need=(Grown?1.:L.ChildRation)*L.RationUnits*Scale(F,EBodyRule::Rations);
        Ran(F,EFolkScale::Rations,Need);
        double Ate=FMath::Min<double>(F.Food,Need);
        F.Food-=float(Ate);
        const int16 Givers[]={F.Mother,F.Sire,F.Kept,F.Partner};
        const int32 GiverIds[]={F.Life.Parent,F.Father,F.Keeper};
        bool Fed[4]{};
        if(!Grown||Carried)for(int K=0;K<4;K++){
            const bool Provides=K<3?!Grown&&GiverIds[K]&&Linked(V,Givers[K],GiverIds[K]):
                Carried&&V.Folk.IsValidIndex(F.Partner)&&V.Folk[F.Partner].Alive()&&V.Folk[F.Partner].Partner==I;
            if(!Provides)continue;
            auto& P=V.Folk[Givers[K]];
            Fed[K]=true;
            P.Feeding=uint8(FMath::Min(255,P.Feeding+FMath::RoundToInt(Need/L.RationUnits*10)));
            const double Share=FMath::Clamp<double>(P.Food-L.KeepOwnRations*L.RationUnits,0.,Need-Ate);
            P.Food-=float(Share);Ate+=Share;
        }
        bool FromGranary=false;
        if(Ate<Need){const double Share=FMath::Min(V.Granary,Need-Ate);V.Granary-=Share;Ate+=Share;FromGranary=Share>0;}
        if(FromGranary&&Ties.Active)Happen(V,ETieEvent::Granary,INDEX_NONE,I);
        if(Ate>=Need*.999)F.Life.Lean=FMath::Max(0,F.Life.Lean-1);
        else{
            Event|=!F.Life.Lean;F.Life.Lean++;Hungry++;
            for(int K=0;K<4;K++)if(Fed[K])V.Folk[Givers[K]].Flags|=KinHungryNowFlag|EventFlag;
            if(Hangs(ETieEvent::Unfed))Happen(V,ETieEvent::Unfed,INDEX_NONE,I);
        }
        F.Food*=float(1.-Spoil);
        // Exposure from the day's temperature against shelter; a raised child is kept warm.
        const double Own=Rules->HouseholdBeds?F.Cover/255.:Cover; // one's own household's beds, or the village share
        const double Shield=Own*L.Insulation+(!Grown&&F.Care?(1.-Own*L.Insulation)*L.CareWarmth:0.);
        const double Hardy=Scale(F,EFolkScale::Risk);
        const int Cold=FMath::Clamp(F.Cold+FMath::RoundToInt(Chill*(1.-Shield)/Hardy-L.WarmRecovery),0,255);
        Event|=F.Cold<L.ColdAt&&Cold>=L.ColdAt;
        F.Cold=uint8(Cold);
        if(F.Care)F.Care--;
        if(F.Wait)F.Wait--;
        if(Rules->Mind.Meters)Meters(V,I,Event);
        // Illness from a cause: the cold need over its threshold, or a meal from a granary that spoils.
        bool Sickened=false;
        for(int R=0;R<Anatomy.Illnesses.Num()&&!Sickened;R++){
            const auto& S=Anatomy.Illnesses[R];
            const double Chance=S.Cause==ECatch::Cold&&F.Cold>=L.ColdAt?S.Catch:
                S.Cause==ECatch::Spoil&&FromGranary&&Spoil>0?S.Catch*Spoil/L.SpoilPerDay:0.;
            if(Chance>0&&Dice.FRand()<Chance/Hardy)Sickened=Catch(V,I,R,0);
        }
        if(Sickened)continue;
        const int Tired=F.Tired;
        int Effort=0;
        // A checked deed's days of exposure to its injury row today (its degree's harm); -1: the daily chance as before.
        double Exposure=-1;
        if(F.Days>0&&F.Option!=NoOption){
            Effort=Rules->Tired[F.Option];
            if(Effort>0){Effort=FMath::RoundToInt(Effort/Scale(F,EBodyRule::Tiredness));Ran(F,EFolkScale::Tiredness,Effort);}
            Exposure=Work(V,I,Dice);
            if(--F.Days==0){
                const double More=Finish(V,I,Dice);
                if(More>=0)Exposure=FMath::Max(Exposure,0.)+More;
                Event=true;
            }
        }
        F.Tired=uint8(FMath::Clamp(Tired+Effort-FMath::RoundToInt(L.TiredRecovery),0,255));
        Event|=Tired<L.TiredAt&&F.Tired>=L.TiredAt;
        // One draw for the body's daily chances, in a fixed order: wear of age (body age, hardiness), then an
        // injury from what the person is doing. Neither kills by itself: death comes when a fatal capacity fails.
        const double Worn=(Body<WearRisk.Num()?WearRisk[Body]:WearRisk.Last())/Hardy;
        const int Doing=Exposure>=0&&F.Option!=NoOption?int(F.Option):-1; // the checked deed (its option), whose row the harm lands with
        const double Injury=(Doing>=0?InjuryChance(F,Grown,int(Rules->Act[Doing]),Exposure):InjuryChance(F,Grown))/Hardy;
        Ran(F,EFolkScale::Ageing,Worn);Ran(F,EFolkScale::Risk,Injury);
        const float Roll=Dice.FRand();
        if(F.Life.Lean>=L.StarveDays){Remove(V,I,EDeath::Starved);continue;}
        if(F.Cold>=L.ColdLimit){Remove(V,I,EDeath::Exposure);continue;}
        if(Roll<Worn+Injury){
            const bool Able=!Unable(F);
            const int Row=Doing>=0&&Grown?Anatomy.InjuryOfAct[int(Rules->Act[Doing])]:-1;
            if(Roll<Worn?WearDown(V,I,Body,Dice):Row>=0?Injure(V,I,Grown,Dice,Row,Doing):Injure(V,I,Grown,Dice))continue;
            // Someone who can no longer work drops a task they hold alone and decides again.
            if(Able&&Unable(F)){
                if(F.Days&&F.Option!=NoOption&&(Rules->Requirements[F.Option]&FFolkRules::NeedsWork)&&F.Target<0)F.Days=0;
                Event=true;
            }
        }
        if(F.Sex&&F.Partner>=0&&Body>=Fertile&&Body<Barren&&!F.Life.Lean){
            const auto& Mate=V.Folk[F.Partner];
            const bool Spaced=!V.Folk.IsValidIndex(F.Child)||V.Folk[F.Child].Life.Parent!=F.Life.Id||Age(V.Folk[F.Child])>=Spacing;
            if(Mate.Alive()&&!Mate.Life.Lean&&Spaced){
                // Both bodies and the pair of kinds set the chance; an unlisted pair of kinds cannot conceive.
                const double Chance=Birth*Scale(F,EBodyRule::Conceiving)*Scale(Mate,EBodyRule::Conceiving)*Rules->Heredity.Chance[F.Kind][Mate.Kind];
                Ran(F,EFolkScale::Fertility,Chance);
                if(Dice.FRand()<Chance){
                    auto& Conception=Conceived.AddDefaulted_GetRef();
                    Conception.Mother=int16(I);Conception.Father=F.Partner;Conception.FatherId=Mate.Life.Id;
                    for(int A=0;A<SoulAxes;A++)Conception.Soul.Q[A]=int16((F.Born.Q[A]+Mate.Born.Q[A])/2); // nature: the parents' inborn souls, not what life added to them
                    // Genes draw from their own stream keyed by village, day and mother, so they never shift the day's dice.
                    FRandomStream Genes(int32(FolkMix((V.Key+uint32(Day)*0x9e3779b9u)^uint32(F.Life.Id)*0x85ebca6bu^0x47454e45u)));
                    Conceive(F,Mate,F.House,Mate.House,Conception.Child,Genes);
                }
            }
        }
        const double Plenty=L.SurplusPantryDays*L.RationUnits;
        if(Grown&&F.Food>=Plenty&&!(F.Flags&SurplusFlag)){F.Flags|=SurplusFlag;Surplus(V,I);}
        else if(F.Food<Plenty)F.Flags&=~SurplusFlag;
        if(Event||!F.Days)Decide(V,I,Dice);
        Stored+=F.Food;
    }
    Part.Hungry=Hungry;Part.Stored=Stored;
}
// The births of the day and its tail. Each newborn takes the next id of the range the ordered part gave this
// village (ranges go out in village order, so ids are those a one-village-at-a-time day gives).
void FFolkMap::Bear(FSettlement& V,FFolkDayPart& Part)
{
    const auto& L=FolkLaw;
    const auto& Ties=Rules->Ties;
    FRandomStream& Dice=Part.Dice;
    for(const auto& Pending:Part.Conceived){
        FFolk Child=Pending.Child;
        Child.Life={Part.FirstId++,V.Folk[Pending.Mother].Life.Id,Day};
        Child.Father=Pending.FatherId;
        Child.Sex=uint8(Dice.RandRange(0,1));
        for(int A=0;A<SoulAxes;A++)
            Child.Soul.Q[A]=int16(FMath::Clamp(Pending.Soul.Q[A]+Dice.RandRange(-L.MutationQ,L.MutationQ),-1000,1000));
        Child.Born=Child.Soul;
        Child.Mother=Pending.Mother;
        Child.Sire=Linked(V,Pending.Father,Pending.FatherId)?Pending.Father:int16(-1);
        const int Slot=V.Vacant.IsEmpty()?V.Folk.Num():V.Vacant.Pop(EAllowShrinking::No);
        if(Slot==V.Folk.Num())V.Folk.Add(Child);else V.Folk[Slot]=Child;
        Housed(V,Slot);
        for(int16 Parent:{Child.Mother,Child.Sire})if(Parent>=0){
            V.Folk[Parent].Child=int16(Slot);V.Folk[Parent].Flags|=EventFlag;
        }
        V.Births++;V.Living++;
        Note(V,EFolkEvent::Birth,Child.Life.Id,Child.Sex,Child.Life.Parent);
        if(Born)Born(V,Slot);
        if(Ties.Active){
            Happen(V,ETieEvent::Born,Child.Mother,Child.Sire);
            Raised(V,Slot); // upbringing: a share of the parents' group and god ties
        }
        // Each parent became a parent of this child; the newborn's meters start where the rows say.
        if(Hangs(ETieEvent::Parent))for(int16 Parent:{Child.Mother,Child.Sire})if(Parent>=0&&V.Folk[Parent].Alive())Happen(V,ETieEvent::Parent,Slot,Parent);
        for(int M=0;M<Rules->Mind.Meters;M++)V.Folk[Slot].Meter[M]=uint16(Rules->Mind.Needs[Rules->Mind.MeterRow[M]].Born*MeterFull/1000);
    }
    // Today's household draws become what providers know tomorrow.
    for(auto& F:V.Folk){
        F.Mouths=F.Feeding;F.Feeding=0;
        F.Flags=uint8((F.Flags&~(KinHungryFlag|KinHungryNowFlag))|(F.Flags&KinHungryNowFlag?KinHungryFlag:0));
    }
    if(V.Touched)Pray(V);
    V.Hungry=float(Part.Hungry)/FMath::Max(1,V.Living);
    V.Stored=float(Part.Stored);
}
void FFolkStats::Add(const FFolkStats& O)
{
    Decisions+=O.Decisions;Offers+=O.Offers;Lessons+=O.Lessons;Discoveries+=O.Discoveries;Shares+=O.Shares;Keeps+=O.Keeps;
    Courtships+=O.Courtships;Finds+=O.Finds;Days+=O.Days;Asks+=O.Asks;Gifts+=O.Gifts;Refusals+=O.Refusals;TakenIn+=O.TakenIn;
    for(int K=0;K<FFolkLaw::MaxProducts;K++)Made[K]+=O.Made[K];
    Injuries+=O.Injuries;Bleeds+=O.Bleeds;Losses+=O.Losses;Wears+=O.Wears;Caught+=O.Caught;Passed+=O.Passed;Recovered+=O.Recovered;Mended+=O.Mended;
    Takes+=O.Takes;TieMoves+=O.TieMoves;TieInserts+=O.TieInserts;TieEvictions+=O.TieEvictions;Bonds+=O.Bonds;Grudges+=O.Grudges;
    Inherited+=O.Inherited;ToGranary+=O.ToGranary;Refreshes+=O.Refreshes;
    for(int E=0;E<int(ETieEvent::Count);E++)Happened[E]+=O.Happened[E];
    Drifts+=O.Drifts;Upbringings+=O.Upbringings;Declines+=O.Declines;Remembered+=O.Remembered;Refreshed+=O.Refreshed;Forgotten+=O.Forgotten;Dropped+=O.Dropped;Visits+=O.Visits;Woken+=O.Woken;
    for(int U=0;U<int(ECheckUse::Count);U++)for(int D=0;D<int(EDegree::Count);D++)Checks[U][D]+=O.Checks[U][D];
    for(int K=0;K<int(EFolkRoll::Count);K++)Roll[K]+=O.Roll[K];
    if(Chosen.Num()<O.Chosen.Num())Chosen.SetNumZeroed(O.Chosen.Num());
    for(int K=0;K<O.Chosen.Num();K++)Chosen[K]+=O.Chosen[K];
    for(int R=0;R<int(EFolkScale::Count);R++)for(int K=0;K<FFolkCaps::Kinds;K++){Rule[R][K]+=O.Rule[R][K];Ran[R][K]+=O.Ran[R][K];}
}
thread_local FFolkMap::FFolkHere FFolkMap::Here;
void FFolkMap::Later(const FSettlement& V,TFunction<void()>&& Then) const
{
    if(Here.Part&&Here.V==&V)Here.Part->Later.Add(MoveTemp(Then));
    else Then();
}
int FFolkMap::BodyCount() const
{
    int N=0;
    for(const auto& V:Villages)N+=V.Bodies.Num();
    return N;
}
const FFolkBody* FFolkMap::FindBody(const FFolk& F) const
{
    // The village whose folk array holds F; a copy of a person is found by id (ids are unique across the map).
    for(const auto& V:Villages)if(V.Folk.Num()&&UPTRINT(&F)>=UPTRINT(V.Folk.GetData())&&UPTRINT(&F)<UPTRINT(V.Folk.GetData()+V.Folk.Num()))return V.Bodies.Find(F.Life.Id);
    for(const auto& V:Villages)if(const auto* B=V.Bodies.Find(F.Life.Id))return B;
    return nullptr;
}
// Runs one step of the day over every village on the workers. A worker takes the next village not yet taken, so a
// village is never split; one worker runs them all on the calling thread, in order. Here names the village for
// whatever the step reads per thread (its share of the day, the deciding person's look).
void FFolkMap::Each(void (FFolkMap::*Step)(FSettlement&,FFolkDayPart&))
{
    const int N=Villages.Num();
    static const int FromLine=[]{int T=0;FParse::Value(FCommandLine::Get(),TEXT("FolkThreads="),T);return T;}();
    const int Want=Threads>0?Threads:FromLine>0?FromLine:FTaskGraphInterface::Get().GetNumWorkerThreads()+1;
    const int Workers=FMath::Clamp(Want,1,FMath::Max(1,N));
    std::atomic<int> Taken{0};
    ParallelFor(Workers,[&](int){
        for(int I=Taken.fetch_add(1);I<N;I=Taken.fetch_add(1)){
            const FHereScope Scope(Villages[I],&DayParts[I]);
            (this->*Step)(Villages[I],DayParts[I]);
        }
    },Workers==1?EParallelForFlags::ForceSingleThread:EParallelForFlags::Unbalanced);
}
void FFolkMap::Advance(int Goal)
{
    if(!Rules)Rules=&FFolkRules::Shared();
    if(!Rules->Valid||DaysPerYear<=0)return;
    // The daily chance of a wear step for each body age in days, summed over the wear rows (at most one in two).
    if(WearRisk.Num()!=Years(FolkLaw.AgeTableYears)){
        WearRisk.SetNumUninitialized(Years(FolkLaw.AgeTableYears));
        for(int D=0;D<WearRisk.Num();D++){
            double Sum=0;
            for(int R=0;R<Rules->Body.Wear.Num();R++)Sum+=WearAt(D,R);
            WearRisk[D]=FMath::Min(.5,Sum);
        }
    }
    const int Options=Rules->Policy.Options.Num()*3;
    if(Stats.Chosen.Num()!=Options)Stats.Chosen.SetNumZeroed(Options);
    if(DayParts.Num()!=Villages.Num())DayParts.SetNum(Villages.Num());
    for(auto& P:DayParts)if(P.Stats.Chosen.Num()!=Options)P.Stats.Chosen.SetNumZeroed(Options);
    // A day in two parts ("compute in parallel over independent partitions, commit shared effects in one fixed order",
    // as job systems replay a command buffer by sort key). The village part lives every village at once: whatever
    // reads and writes one village only. The ordered part runs on one thread, village after village: god acts before,
    // then birth ids, the counts and sums, and listeners' writes. Anything that later crosses villages (travel, trade
    // between villages, a god's act on several villages) belongs in the ordered part.
    bool Paired=false;
    for(const auto& V:Villages)Paired|=V.Neighbour>=0;
    while(Day<Goal){
        Land();
        ++Day;
        if(Paired)Survey();
        Each(&FFolkMap::Live);
        // Ordered: each village's births take the next ids, villages in order.
        int32 Id=Next;
        for(auto& P:DayParts){P.FirstId=Id;Id+=P.Conceived.Num();}
        Next=Id;
        Each(&FFolkMap::Bear);
        // Ordered: each village's counts and rule sums, then its listeners' writes, villages in order.
        for(auto& P:DayParts){
            Stats.Add(P.Stats); // a rule sum adds the village's sum for the day: the same at any worker count
            for(auto& Then:P.Later)Then();
            TArray<int64> Chosen=MoveTemp(P.Stats.Chosen);
            P.Stats=FFolkStats{};
            FMemory::Memzero(Chosen.GetData(),Chosen.Num()*sizeof(int64));
            P.Stats.Chosen=MoveTemp(Chosen);
            P.Later.Reset();
        }
        if(Paired)Between();
        Stats.Days++;
    }
}
bool FFolkMap::Give(int Village,int Act,int32 God)
{
    const auto& R=Catalogue();
    if(!R.Acts.IsValidIndex(Act))return false;
    FGodAct A;
    A.Village=Village;A.Act=uint8(Act);A.Amount=R.Acts[Act].Amount;A.God=God;
    return Give(A);
}
bool FFolkMap::Give(FGodAct A)
{
    A.Day=Day;
    if(!Can(A))return false;
    Acts.Add(A);
    Land();
    return true;
}
void FFolkMap::Land()
{
    if(!Rules)Rules=&FFolkRules::Shared();
    const auto& R=Catalogue();
    while(Applied<Acts.Num()&&Acts[Applied].Day<=Day){
        const int Log=Applied++;
        if(Villages.IsValidIndex(Acts[Log].Village)&&R.Acts.IsValidIndex(Acts[Log].Act))LandAct(Acts[Log],Log);
    }
}
void FFolkMap::LandAct(const FGodAct& A,int Log)
{
    const auto& R=Catalogue();
    {
        auto& V=Villages[A.Village];
        const FHereScope Scope(V,nullptr); // ordered: an act lands on its own, counted on the map
        const auto& Row=R.Acts[A.Act];
        TArray<int16> Eased;
        switch(Row.Effect){
        case EFolkGift::Ground: V.Ground[Row.Substance]+=float(A.Amount);break;
        case EFolkGift::Granary: V.Granary+=A.Amount;break;
        case EFolkGift::Mend: Mend(V,FMath::Clamp(A.Amount/100.,0.,1.),Eased);break; // bodies only: wounds, bleeds and sickness eased
        default: LandHand(V,A,Row,Eased);break;
        }
        if(Row.Told)Note(V,EFolkEvent::Act,Log,A.Act,A.God);
        // Belief earned by the act (Black and White): every person it touches, by their need as it lands.
        if(!R.Ties.On[int(ETieEvent::Act)].IsEmpty())
            for(int I=0;I<V.Folk.Num()&&Row.Felt!=EFolkFelt::None;I++)if(V.Folk[I].Alive()&&(Row.Felt==EFolkFelt::All||V.Folk[I].Life.Id==A.Who))Happen(V,ETieEvent::Act,INDEX_NONE,I,A.God,Eased.Contains(int16(I))?1.:0.,A.Act);
    }
}
// Which rule a map broke: said once per check, so a bad file or a bad step names itself.
static bool Bad(int Line){UE_LOG(LogTemp,Display,TEXT("Folk map invalid at Folk.cpp:%d"),Line);return false;}
bool FFolkMap::Valid() const
{
    const auto& R=Catalogue();
    const auto& H=R.Heredity;
    if(DaysPerYear<=0||Day<0||Next<1||Applied<0||Applied>Acts.Num())return Bad(__LINE__);
    for(int I=0;I<Acts.Num();I++){
        const auto& A=Acts[I];
        if(!Villages.IsValidIndex(A.Village)||!R.Acts.IsValidIndex(A.Act)||!FMath::IsFinite(A.Amount)||A.Amount<0||A.God<1||A.God>=1<<28||
           (I&&A.Day<Acts[I-1].Day)||(I<Applied&&A.Day>Day)||!FMath::IsFinite(A.X)||!FMath::IsFinite(A.Y)||!FMath::IsFinite(A.X2)||!FMath::IsFinite(A.Y2))return Bad(__LINE__);
    }
    TBitArray<> Seen(false,Next);
    int People=0; // with marks, against the derived bodies
    for(const auto& V:Villages){
        int Covered=0;
        if(!FMath::IsFinite(V.Forage)||V.Forage<0||V.Forage>V.ForageCap*1.000001||!FMath::IsFinite(V.Granary)||V.Granary<0||
           !FMath::IsFinite(V.Beds)||V.Beds<0||!FMath::IsFinite(V.Keep)||V.Keep<0||V.Births<0||V.Founders<0)return Bad(__LINE__);
        for(int S=0;S<Matter::SubstanceCount;S++)
            if(!FMath::IsFinite(V.Ground[S])||V.Ground[S]<-1.e-3f||!FMath::IsFinite(V.Goods[S])||V.Goods[S]<-1.e-3f||!FMath::IsFinite(V.Hand[S])||V.Hand[S]<-1.e-3f)return Bad(__LINE__);
        if(!FMath::IsFinite(V.HandFood)||V.HandFood<0||!FMath::IsFinite(V.Prayer)||V.Prayer<0||V.Works.Num()>FFolkWork::Most)return Bad(__LINE__);
        for(const auto& W:V.Works){
            if(!W.Stands())continue;
            if(!R.Works.Rows.IsValidIndex(W.Kind)||!FMath::IsFinite(W.X)||!FMath::IsFinite(W.Y)||!FMath::IsFinite(W.Turn))return Bad(__LINE__);
            const auto& Row=R.Works.Rows[W.Kind];
            if(!(W.Wood>=0&&W.Wood<=Row.Wood+1.e-3)||!(W.Stone>=0&&W.Stone<=Row.Stone+1.e-3)||!(W.Labour>=0&&W.Labour<=Row.Labour+1.e-3))return Bad(__LINE__);
        }
        int64 Dead=0;
        for(int D:V.Deaths){if(D<0)return Bad(__LINE__);Dead+=D;}
        int Alive=0;
        for(int I=0;I<V.Folk.Num();I++){
            const auto& F=V.Folk[I];
            if(!F.Alive())continue;
            ++Alive;
            if(F.Life.Id<0||F.Life.Id>=Next||Seen[F.Life.Id]||F.Life.Born>Day||F.Life.Lean<0||!FMath::IsFinite(F.Food)||F.Food<0||!FMath::IsFinite(F.Beds)||F.Beds<0)return Bad(__LINE__);
            Seen[F.Life.Id]=true;
            if(F.Calling>R.Works.Disciplines.Num())return Bad(__LINE__);
            if(F.Partner>=0&&(F.Partner==I||!V.Folk.IsValidIndex(F.Partner)||!V.Folk[F.Partner].Alive()||V.Folk[F.Partner].Partner!=I))return Bad(__LINE__);
            if((F.Option!=NoOption&&F.Option>=R.Act.Num())||(F.Days&&F.Option==NoOption)||(F.Known>>Matter::StudyCount))return Bad(__LINE__);
            if(F.Partner<-1||F.Target<-1||F.Target>=V.Folk.Num())return Bad(__LINE__);
            if(F.Keeper<0||F.Keeper>=Next||(F.Keeper&&!V.Folk.IsValidIndex(F.Kept)))return Bad(__LINE__);
            if((F.Pick!=NoOption&&F.Pick>=R.Act.Num())||(F.Runner!=NoOption&&F.Runner>=R.Act.Num())||F.Reason>uint8(ESoulReason::Invalid))return Bad(__LINE__);
            if(F.Kind>=H.Kinds.Num()||F.House<=0||F.House>=Next||!H.Expresses(F))return Bad(__LINE__);
            // A body: marked exactly when it has marks; its derived state matches; no fatal capacity at zero.
            const auto Marks=V.MarksOf(F.Life.Id);
            const auto* B=V.Bodies.Find(F.Life.Id);
            if(((F.Flags&FFolk::BodyFlag)!=0)!=!Marks.IsEmpty()||(B!=nullptr)!=!Marks.IsEmpty())return Bad(__LINE__);
            if(B){
                FFolkBody Fresh;
                FolkEvaluate(R.Body,R.Plan[F.Kind],F.Sex,Marks.GetData(),Marks.Num(),Fresh);
                if(B->Slot!=I||Fresh.Failed>=0||FMemory::Memcmp(Fresh.Cap,B->Cap,sizeof(Fresh.Cap))||Fresh.Unable!=B->Unable)return Bad(__LINE__);
                for(const auto& M:Marks)if(M.Part>=R.Body.Plans[R.Plan[F.Kind]].Parts.Num())return Bad(__LINE__);
                People++;Covered+=Marks.Num();
            }
        }
        if(Covered!=V.Marks.Num())return Bad(__LINE__);
        // Ties: sorted by holder then target, every holder living and flagged, at most the cap each, within range.
        {
            const auto& X=R.Ties;
            int Held=0;
            for(int K=0;K<V.Ties.Num();K++){
                const auto& T=V.Ties[K];
                if(K&&(T.Who<V.Ties[K-1].Who||(T.Who==V.Ties[K-1].Who&&T.Target<=V.Ties[K-1].Target)))return Bad(__LINE__);
                if(!T.Strength||FMath::Abs(T.Strength)>X.Max||T.Day>Day||T.Day<0||TieKind(T.Target)>=ETieTarget::Count)return Bad(__LINE__);
                const int32 Id=TieId(T.Target);
                switch(TieKind(T.Target)){
                case ETieTarget::Person: if(Id<=0||Id>=Next||Id==T.Who||T.Slot<-1||T.Slot>=V.Folk.Num())return Bad(__LINE__);break;
                case ETieTarget::House: if(Id<=0||Id>=Next||T.Slot!=-1)return Bad(__LINE__);break;
                case ETieTarget::Village: if(Id!=0||T.Slot!=-1)return Bad(__LINE__);break;
                default: if(Id<1||T.Slot!=-1)return Bad(__LINE__);break;
                }
            }
            for(int I=0;I<V.Folk.Num();I++){
                const auto& F=V.Folk[I];
                if(!F.Alive())continue;
                const int N=V.TiesOf(F.Life.Id).Num();
                if(((F.Flags&FFolk::TieFlag)!=0)!=(N>0)||N>X.Cap)return Bad(__LINE__);
                Held+=N;
            }
            if(Held!=V.Ties.Num()||V.StandingDay>Day||V.StandingDay<0)return Bad(__LINE__);
        }
        // Memories: sorted by holder, every holder living and flagged, at most the cap each, known rows; meters in range.
        {
            const auto& Mind=R.Mind;
            int Held=0;
            for(int K=0;K<V.Memories.Num();K++){
                const auto& M=V.Memories[K];
                if((K&&M.Who<V.Memories[K-1].Who)||!Mind.Memories.IsValidIndex(M.Row))return Bad(__LINE__);
            }
            for(const auto& F:V.Folk){
                if(!F.Alive())continue;
                const int N=V.MemoriesOf(F.Life.Id).Num();
                if(((F.Flags&FFolk::MemoryFlag)!=0)!=(N>0)||N>Mind.Cap)return Bad(__LINE__);
                Held+=N;
                for(int M=0;M<FMindCaps::Meters;M++)if(F.Meter[M]>MeterFull||(M>=Mind.Meters&&F.Meter[M]))return Bad(__LINE__);
            }
            if(Held!=V.Memories.Num())return Bad(__LINE__);
        }
        // Marks: sorted by person, every one on a living person, a part of their plan, a known row.
        for(int K=0;K<V.Marks.Num();K++){
            const auto& M=V.Marks[K];
            if(K&&M.Who<V.Marks[K-1].Who)return Bad(__LINE__);
            if(uint8(M.Kind)>=uint8(EMark::Count)||(M.Kind!=EMark::Immune&&!M.Severity))return Bad(__LINE__);
            if((M.Kind==EMark::Sick||M.Kind==EMark::Immune)&&M.Row>=R.Body.Illnesses.Num())return Bad(__LINE__);
        }
        for(int16 Free:V.Vacant)if(!V.Folk.IsValidIndex(Free)||V.Folk[Free].Alive())return Bad(__LINE__);
        if(Alive!=V.Living||int64(V.Founders)+V.Births+V.Arrivals-V.Departures-Dead!=Alive||V.Dead.Num()!=Dead)return Bad(__LINE__);
        // The ledger: one entry per death, sorted by id, never a living id.
        for(int I=0;I<V.Dead.Num();I++){
            const auto& D=V.Dead[I];
            if(D.Id<=0||D.Id>=Next||Seen[D.Id]||(I&&D.Id<=V.Dead[I-1].Id)||D.Kind>=H.Kinds.Num()||D.Cause>=uint8(EDeath::Count)||D.Died<D.Born||D.Died>Day)return Bad(__LINE__);
            if((D.Failed!=255&&D.Failed>=R.Body.Capacities.Num())||(D.Failed!=255)!=(D.Part!=255))return Bad(__LINE__);
            Seen[D.Id]=true;
        }
        if(V.God<1||V.Neighbour<-1||V.Neighbour>=Villages.Num()||(V.Neighbour>=0&&(Villages[V.Neighbour].Neighbour!=&V-Villages.GetData()||V.Neighbour==&V-Villages.GetData())))return Bad(__LINE__);
        for(int I=0;I<V.Abroad.Num();I++){
            const auto& D=V.Abroad[I];
            if(D.Id<=0||D.Id>=Next||(I&&D.Id<=V.Abroad[I-1].Id)||D.Kind>=H.Kinds.Num()||D.Died>Day)return Bad(__LINE__);
        }
    }
    return People==BodyCount();
}
void FFolkMap::Write(FArchive& Ar){Ar<<*this;}
// "FOLD": two villages on a land, whose god each keeps, who moved and who lives elsewhere (FOLC: what a god's hand holds, works, roads, prayer, callings and an act's particulars (FOLB: each person keeps which soul axes upbringing moved (FOLA: each person keeps the soul they were born with beside their current soul (FOL9: each tie keeps its esteem share and a 24-bit day (FOL8: need meters, mood and memories per person, the sex of
// the dead; FOL7: ties per village, standing, the god of each act; FOL6: body marks, what failed in the ledger)).
static constexpr uint32 FolkFormat=0x464f4c44;
bool FFolkMap::Save()
{
    if(File.IsEmpty()||Protected||!Valid())return false;
    TArray<uint8> Bytes;
    FMemoryWriter Out(Bytes);
    uint32 Tag=FolkFormat;
    Out<<Tag<<*this;
    uint32 Sum=FCrc::MemCrc32(Bytes.GetData(),Bytes.Num());Out<<Sum;
    auto& Files=IFileManager::Get();
    const auto Tmp=File+TEXT(".tmp");
    return !Out.IsError()&&Files.MakeDirectory(*FPaths::GetPath(File),true)&&
        FFileHelper::SaveArrayToFile(Bytes,*Tmp)&&Files.Move(*File,*Tmp,true,false,false,true);
}
FString FFolkMap::SetAside(const FString& File)
{
    uint32 Tag=0;
    if(const TUniquePtr<FArchive> In(IFileManager::Get().CreateFileReader(*File));In&&In->TotalSize()>=16)*In<<Tag;
    if((Tag>>8)!=(FolkFormat>>8)||Tag==FolkFormat)return {};
    const FString To=FPaths::GetBaseFilename(File,false)+TEXT(".FOL")+FString::Chr(TCHAR(Tag&0xff))+TEXT(".bin");
    return !IFileManager::Get().FileExists(*To)&&IFileManager::Get().Move(*To,*File,false)?To:FString();
}
bool FFolkMap::Restore()
{
    TArray<uint8> Bytes;
    const auto Size=IFileManager::Get().FileSize(*File);
    if(Size<16||Size>512*1024*1024||!FFileHelper::LoadFileToArray(Bytes,*File)||Bytes.Num()!=Size)return false;
    FMemoryReader In(Bytes);
    uint32 Tag=0,Sum=0;
    FFolkMap Loaded;
    Loaded.Rules=&Catalogue(); // a map restores under the rules it was made with (Shared unless set)
    In<<Tag;
    if(Tag!=FolkFormat)return false;
    In<<Loaded;
    In<<Sum;
    if(In.IsError()||!In.AtEnd()||Sum!=FCrc::MemCrc32(Bytes.GetData(),Bytes.Num()-4))return false;
    // Trait bytes are derived, not saved: express them again, then check the whole map.
    for(auto& V:Loaded.Villages)for(auto& F:V.Folk)if(F.Alive()){if(F.Kind>=Loaded.Rules->Heredity.Kinds.Num())return false;Loaded.Rules->Heredity.Express(F);}
    // Bodies are derived too: rebuilt from the marks (a mark naming a part the plan lacks fails the check below).
    for(const auto& V:Loaded.Villages){
        TSet<int32> Living;
        for(const auto& F:V.Folk)if(F.Alive())Living.Add(F.Life.Id);
        for(const auto& M:V.Marks)if(!Living.Contains(M.Who))return false;
    }
    for(auto& V:Loaded.Villages)for(auto& F:V.Folk)if(F.Alive())for(const auto& M:V.MarksOf(F.Life.Id))
        if(M.Part>=Loaded.Rules->Body.Plans[Loaded.Rules->Plan[F.Kind]].Parts.Num())return false;
    Loaded.Rebuild();
    for(auto& V:Loaded.Villages)Loaded.Reckon(V);
    if(Loaded.Rules->HouseholdBeds)for(auto& V:Loaded.Villages)Loaded.Homes(V); // cover is derived: rebuilt from the saved beds
    // Until when each holder's memories are felt: derived from the memories themselves.
    for(auto& V:Loaded.Villages){
        TMap<int32,int16> Slots;
        for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive())Slots.Add(V.Folk[I].Life.Id,int16(I));
        for(const auto& M:V.Memories)if(const int16* S=Slots.Find(M.Who);S&&Loaded.Rules->Mind.Memories.IsValidIndex(M.Row))
            V.Folk[*S].ExtendFeelings(Loaded.Rules->Mind.Memories[M.Row],Loaded.Lived(M)+Loaded.Lasts(V.Folk[*S],M.Row));
    }
    // Leaders and the mean standing are saved as of the last refresh (FSettlement serializer), not derived here.
    if(!Loaded.Valid())return false;
    Loaded.File=File;
    Loaded.Stats.Chosen.SetNumZeroed(Loaded.Rules->Policy.Options.Num()*3);
    Loaded.Threads=Threads; // a property of the run, not of the file
    *this=MoveTemp(Loaded);
    return true;
}
}
