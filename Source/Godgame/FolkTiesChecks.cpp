#include "Folk.h"
#include "FolkLab.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformTime.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

// Ties gate (Godgame.Genesis.FolkTies) and its lab section behind -FolkLab, with the village chronicle
// behind -FolkChronicle=<village index, kindest or hardest; several joined by +>.
FString FolkPoleWord(int Axis,bool Positive); // FolkView.cpp
namespace Biosphere
{
namespace
{
// Test setup numbers, test-only.
struct FTiesLabLaw
{
    int Villages=40,Members=250; // gate and lab maps
    int Small=4;                 // villages in the unit maps (b, c, d, h)
    int Axis=600;                // b: a holder's soul axis set to -this and +this
    int Strong=800;              // c: a strong tie for (+) and against (-) the same target
    int CohortYears=5;           // lab cohort
    int Sample=10;               // f: house pairs with grudges both ways shown with their first wrong
    int Ends=5;                  // g: kindest and hardest villages compared
    double Third=1000./3;        // soul thirds for e
};
inline constexpr FTiesLabLaw TiesLab{};
const TCHAR* CauseNames[]={TEXT("starved"),TEXT("exposure"),TEXT("age"),TEXT("mishap"),TEXT("taken"),TEXT("injury"),TEXT("wear"),TEXT("sickness")};
static_assert(UE_ARRAY_COUNT(CauseNames)==int(EDeath::Count));
const TCHAR* EventWords[]={TEXT("given"),TEXT("refused"),TEXT("taken"),TEXT("lesson"),TEXT("takenIn"),TEXT("partnered"),TEXT("born"),TEXT("shared"),TEXT("granary"),TEXT("act"),
    TEXT("bereaved"),TEXT("orphaned"),TEXT("injured"),TEXT("fellIll"),TEXT("recovered"),TEXT("unfed"),TEXT("discovered"),TEXT("parent"),TEXT("inherited"),TEXT("visited"),TEXT("declined"),
    TEXT("foiled"),TEXT("madeGood"),TEXT("paidBack"),TEXT("rebuffed"),TEXT("forgave"),TEXT("drivenOff"),TEXT("forced"),TEXT("kinWronged"),TEXT("watched"),TEXT("told"),TEXT("moved")};
static_assert(UE_ARRAY_COUNT(EventWords)==int(ETieEvent::Count));
TArray<uint8> Bytes(FFolkMap& Map){TArray<uint8> Out;FMemoryWriter W(Out);Map.Write(W);return Out;}
int SlotOf(const FSettlement& V,int32 Id)
{
    for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Life.Id==Id)return I;
    return INDEX_NONE;
}
int32 HouseOf(const FSettlement& V,int32 Id)
{
    const int S=SlotOf(V,Id);
    if(S>=0)return V.Folk[S].House;
    const auto* D=V.Buried(Id);
    return D?D->House:0;
}
// A person in the chronicle: the derived name with the id ("Mira Velkwick #6602"); names are words only (FolkNames.h).
FString Who(const FFolkMap& M,const FSettlement& V,int32 Id){return FolkName(M.Catalogue(),V,Id);}
// Two living adults of different houses who are not kin: their regard is the village base alone.
bool Strangers(const FFolkMap& M,const FSettlement& V,int& A,int& B)
{
    const int Base=M.Catalogue().Ties.Base[int(ETieKin::Village)];
    for(A=0;A<V.Folk.Num();A++){
        const auto& P=V.Folk[A];
        if(!P.Alive()||!M.Adult(P))continue;
        for(B=A+1;B<V.Folk.Num();B++){
            const auto& Q=V.Folk[B];
            if(Q.Alive()&&M.Adult(Q)&&Q.House!=P.House&&!M.Kin(V,P,Q)&&P.Partner!=B&&Q.Partner!=A&&
               M.BaseRegard(V,P,Q.Life.Id,B)==Base&&M.BaseRegard(V,Q,P.Life.Id,A)==Base)return true;
        }
    }
    return false;
}
// The ties a row of an event names for one firing: holder id and packed target.
void Named(const FFolkMap& M,const FSettlement& V,const FTieEventRow& Row,int Doer,int Done,int32 God,TArray<TPair<int32,int32>>& Out)
{
    const int Holder=Row.Holder==ETieRole::Doer?Doer:Done,Other=Row.Holder==ETieRole::Doer?Done:Doer;
    if(!V.Folk.IsValidIndex(Holder))return;
    const int32 H=V.Folk[Holder].Life.Id;
    switch(Row.Toward){
    case ETieToward::Village: Out.AddUnique({H,TieTarget(ETieTarget::Village,0)});break;
    case ETieToward::God: Out.AddUnique({H,TieTarget(ETieTarget::God,God)});break;
    case ETieToward::House: Out.AddUnique({H,TieTarget(ETieTarget::House,V.Folk[Other].House)});break;
    default:
        Out.AddUnique({H,V.Folk[Other].Life.Id});
        if(Row.House>0)Out.AddUnique({H,TieTarget(ETieTarget::House,V.Folk[Other].House)});
        if(Row.Village>0)Out.AddUnique({H,TieTarget(ETieTarget::Village,0)});
    }
}
// The main tie a row moves.
TPair<int32,int32> Main(const FSettlement& V,const FTieEventRow& Row,int Doer,int Done,int32 God)
{
    const int Holder=Row.Holder==ETieRole::Doer?Doer:Done,Other=Row.Holder==ETieRole::Doer?Done:Doer;
    const int32 H=V.Folk[Holder].Life.Id;
    switch(Row.Toward){
    case ETieToward::Village: return {H,TieTarget(ETieTarget::Village,0)};
    case ETieToward::God: return {H,TieTarget(ETieTarget::God,God)};
    case ETieToward::House: return {H,TieTarget(ETieTarget::House,V.Folk[Other].House)};
    default: return {H,V.Folk[Other].Life.Id};
    }
}
int StoredOf(const FFolkMap& M,const FSettlement& V,int32 Holder,int32 Target)
{
    const int S=SlotOf(V,Holder);
    return S>=0?M.StoredToward(V,V.Folk[S],Target):0;
}
double MeanBelief(const FFolkMap& M,const FSettlement& V,int32 God,bool OnlyHeld=false)
{
    double Sum=0;int N=0;
    for(const auto& F:V.Folk)if(F.Alive()){
        const int R=M.Regard(V,F,TieTarget(ETieTarget::God,God));
        if(OnlyHeld&&!R)continue;
        Sum+=R;N++;
    }
    return N?Sum/N:0.;
}
int Believers(const FFolkMap& M,const FSettlement& V,int32 God)
{
    int N=0;
    for(const auto& F:V.Folk)N+=F.Alive()&&M.Regard(V,F,TieTarget(ETieTarget::God,God))>=M.Catalogue().Ties.Believe;
    return N;
}
// What one house holds toward another: its members' stored ties to that house and to its people.
void HouseRegard(const FFolkMap& M,const FSettlement& V,TMap<TPair<int32,int32>,int64>& Between)
{
    TMap<int32,int16> Slot;
    for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive())Slot.Add(V.Folk[I].Life.Id,int16(I));
    for(const auto& T:V.Ties){
        const int16* S=Slot.Find(T.Who);
        if(!S)continue;
        const auto& H=V.Folk[*S];
        int32 Other=0;
        if(TieKind(T.Target)==ETieTarget::House)Other=TieId(T.Target);
        else if(TieKind(T.Target)==ETieTarget::Person)Other=HouseOf(V,T.Target);
        if(Other&&Other!=H.House)Between.FindOrAdd({H.House,Other})+=M.Stored(H,T);
    }
}
// House pairs whose members hold grudges toward the other house both ways.
TArray<TPair<int32,int32>> Feuds(const FFolkMap& M,const FSettlement& V)
{
    TMap<TPair<int32,int32>,int64> Between;
    HouseRegard(M,V,Between);
    TArray<TPair<int32,int32>> Out;
    const int Resent=M.Catalogue().Ties.Resent;
    for(const auto& P:Between)if(P.Key.Key<P.Key.Value&&P.Value<=Resent){
        const int64* Back=Between.Find({P.Key.Value,P.Key.Key});
        if(Back&&*Back<=Resent)Out.Add(P.Key);
    }
    Out.Sort([](const TPair<int32,int32>& A,const TPair<int32,int32>& B){return A.Key!=B.Key?A.Key<B.Key:A.Value<B.Value;});
    return Out;
}
double Pearson(const TArray<TPair<double,double>>& XY)
{
    if(XY.Num()<3)return 0;
    double MX=0,MY=0;for(const auto& P:XY){MX+=P.Key;MY+=P.Value;}
    MX/=XY.Num();MY/=XY.Num();
    double C=0,VX=0,VY=0;for(const auto& P:XY){C+=(P.Key-MX)*(P.Value-MY);VX+=FMath::Square(P.Key-MX);VY+=FMath::Square(P.Value-MY);}
    return VX>0&&VY>0?C/FMath::Sqrt(VX*VY):0.;
}
// Percentile rank of a standing among the living of a village (0 lowest, 1 highest).
double Rank(const FSettlement& V,int Standing)
{
    int Below=0,N=0;
    for(const auto& F:V.Folk)if(F.Alive()){N++;Below+=F.Standing<Standing;}
    return N>1?double(Below)/(N-1):0.;
}

// ---- The lab: one run per salt, watched through the hooks.
struct FTiesRun
{
    int Salt=0,Days=0,Living=0,Births=0;
    double PersonYears=0,MsPerDay=0;
    int Deaths[int(EDeath::Count)]{};
    // e. Asked: given and refused by the giver's regard toward the asker (regarded, stranger, resented, other).
    int64 Asked[5][2]{};
    int64 Lessons=0,FromTop=0;
    int64 Takes=0,TakerLaw[3]{},TakerGood[3]{},VictimBy[5]{};
    double VictimRank=0,VictimFood=0,TakerFood=0;
    int64 PeopleLaw[3]{},PeopleGood[3]{};
    // f.
    double TiesPerPerson=0,BytesPerPerson=0,Inside=0,TopPerson=0,TopHouse=0,Heritable=0,HeirRank=0;
    int Feuds=0,Pairs=0,Heirs=0;
    TArray<FString> FirstWrongs;
    // i.
    int64 WithBelongings=0,Named=0,FoodOff=0,ToolsHeld=0,ToolsLost=0,ToolsDead=0;
    double FoodDead=0,FoodPassed=0;
    FFolkStats Stats;
    struct FVillage {double Good=0;int64 Takes=0,Grudges=0;int Feuds=0;double TopPerson=0,PersonYears=0;};
    TArray<FVillage> Villages;
};
// The first wrong between two houses, either way: day, kind and the two people.
struct FWrong {int32 Day=0,Doer=0,Done=0;EFolkEvent Kind=EFolkEvent::Refused;};
// Chronicle of one village, built from the hooks.
struct FVillageBook
{
    int Village=INDEX_NONE,Season=-1;
    FString Text;
    int Gifts=0,Lessons=0,Refusals=0;
    TMap<int32,int> Gave,Taught,Refuser,Refused;
    TMap<TPair<int32,int32>,TPair<int,float>> Takings; // taker and robbed -> times and food this season; the first is told on its day
    TArray<FString> Bonds; // the season's new friendships, told together at its end
    int BondCount=0;
    TMap<FString,int> Moved[SoulAxes]; // the year's soul drift in the village per axis and cause (the drift hook's receipts)
    TSet<TPair<int32,int32>> Caught; // intent and attempt: taker and keeper pairs whose first foiled taking was told this season
    int Foiled=0,Watched=0;          // foiled takings and crafts picked up by watching this season
    void Line(const FString& S){Text+=S;Text+=TEXT("\n");}
};
const TCHAR* SeasonNames[]={TEXT("spring"),TEXT("summer"),TEXT("autumn"),TEXT("winter")};
FString Belief(const FFolkMap& M,const FSettlement& V)
{
    TMap<int32,int> Gods;
    for(const auto& F:V.Folk)if(F.Alive()&&(F.Flags&FFolk::TieFlag))
        for(const auto& T:V.TiesOf(F.Life.Id))if(TieKind(T.Target)==ETieTarget::God&&M.Regard(V,F,T.Target)>=M.Catalogue().Ties.Believe)Gods.FindOrAdd(TieId(T.Target))++;
    if(Gods.IsEmpty())return TEXT("nobody believes in any god");
    Gods.KeySort([](int32 A,int32 B){return A<B;});
    FString S;
    for(const auto& G:Gods)S+=FString::Printf(TEXT("%s%d believe in god %d"),S.IsEmpty()?TEXT(""):TEXT(", "),G.Value,G.Key);
    return S;
}
void Flush(FVillageBook& C,const FFolkMap& M,const FSettlement& V)
{
    if(C.Season<0)return;
    auto Most=[](const TMap<int32,int>& Count){int32 Best=0;int N=0;for(const auto& P:Count)if(P.Value>N||(P.Value==N&&P.Key<Best)){Best=P.Key;N=P.Value;}return TPair<int32,int>(Best,N);};
    const auto G=Most(C.Gave),T=Most(C.Taught);
    if(C.BondCount){
        FString L=FString::Printf(TEXT("  New friendships: %d"),C.BondCount);
        for(int K=0;K<C.Bonds.Num();K++)L+=(K?TEXT("; "):TEXT(". "))+C.Bonds[K];
        if(C.BondCount>C.Bonds.Num())L+=FString::Printf(TEXT("; and %d more"),C.BondCount-C.Bonds.Num());
        C.Line(L+TEXT("."));
    }
    // Refusals between plain neighbours are told as a season tally (the personal ones were told on their day).
    if(C.Refusals){
        const auto Rf=Most(C.Refuser),Rd=Most(C.Refused);
        C.Line(FString::Printf(TEXT("  Turned away when they asked for food, by neighbours with no tie to them: %d times (most often by %s, %d; most often turned away: %s, %d)."),
            C.Refusals,*Who(M,V,Rf.Key),Rf.Value,*Who(M,V,Rd.Key),Rd.Value));
    }
    for(const auto& K:C.Takings)if(K.Value.Key>1)
        C.Line(FString::Printf(TEXT("  %s kept taking from %s's pantry: %d times this season, %.0f food in all."),*Who(M,V,K.Key.Key),*Who(M,V,K.Key.Value),K.Value.Key,K.Value.Value));
    C.Line(FString::Printf(TEXT("  Gifts asked for and given: %d%s. Lessons: %d%s."),C.Gifts,
        G.Value?*FString::Printf(TEXT(" (most by %s, %s)"),*Who(M,V,G.Key),*FolkTimes(G.Value)):TEXT(""),C.Lessons,
        T.Value?*FString::Printf(TEXT(" (most sought teacher %s, %d)"),*Who(M,V,T.Key),T.Value):TEXT("")));
    TArray<int16> Top;
    for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive()&&V.Folk[I].Standing>0)Top.Add(int16(I));
    Top.Sort([&](int16 A,int16 B){return V.Folk[A].Standing!=V.Folk[B].Standing?V.Folk[A].Standing>V.Folk[B].Standing:A<B;});
    FString S;
    for(int K=0;K<FMath::Min(3,Top.Num());K++)S+=FString::Printf(TEXT("%s%s (standing %d)"),K?TEXT(", "):TEXT(""),*Who(M,V,V.Folk[Top[K]].Life.Id),V.Folk[Top[K]].Standing);
    FString Faith=Belief(M,V);Faith[0]=FChar::ToUpper(Faith[0]);
    // The village's mood as the season ends (the derived sum, read for the record only).
    int Low=0,Count=0;double Sum=0;
    if(M.Catalogue().Mind.Active)for(const auto& F:V.Folk)if(F.Alive()){const int Md=M.MoodOf(V,F);Sum+=Md;Count++;Low+=Md<=-25;}
    const FString Mood=Count?FString::Printf(TEXT(" Mood: %.0f on average, %d low."),Sum/Count,Low):FString();
    C.Line(FString::Printf(TEXT("  Most regarded: %s. %s. Living: %d.%s"),S.IsEmpty()?TEXT("nobody yet"):*S,*Faith,V.Living,*Mood));
    // At the year's end: the village's mean soul per axis, and what moved it most this year (summed drift receipts / living).
    if(C.Season%4==3){
        double Sum_[SoulAxes]{};int N=0;
        for(const auto& F:V.Folk)if(F.Alive()){N++;for(int A=0;A<SoulAxes;A++)Sum_[A]+=F.Soul.Q[A];}
        FString Means;
        for(int A=0;A<SoulAxes;A++)Means+=FString::Printf(TEXT("%s%s %+.0f"),A?TEXT(", "):TEXT(""),*FolkPoleWord(A,true).ToLower(),N?Sum_[A]/N:0.);
        int Best=-1,BestSum=0;
        for(int A=0;A<SoulAxes;A++){int Sx=0;for(const auto& K:C.Moved[A])Sx+=K.Value;if(FMath::Abs(Sx)>FMath::Abs(BestSum)){BestSum=Sx;Best=A;}}
        FString What;
        if(Best>=0){
            TArray<TPair<FString,int>> Causes;for(const auto& K:C.Moved[Best])Causes.Add({K.Key,K.Value});
            Causes.Sort([](const TPair<FString,int>& X,const TPair<FString,int>& Y){return FMath::Abs(X.Value)>FMath::Abs(Y.Value);});
            // Every figure a head and toward the named pole, so the causes add up to the move (a cause pulling the other way is negative).
            const double Heads=FMath::Max(1,N),Way=BestSum>0?1.:-1.;
            FString Leading;for(int K=0;K<FMath::Min(3,Causes.Num());K++)Leading+=FString::Printf(TEXT("%s%s %+.1f"),K?TEXT(", "):TEXT(""),*Causes[K].Key,Way*Causes[K].Value/Heads);
            What=FString::Printf(TEXT(" Most moved by life this year: toward %s, %.1f a head (%s)."),*FolkPoleWord(Best,BestSum>0),FMath::Abs(BestSum)/Heads,*Leading);
        }
        C.Line(FString::Printf(TEXT("  Souls at the year's end (mean, +1000 at the first pole): %s.%s"),*Means,*What));
        for(auto& Mv:C.Moved)Mv.Reset();
    }
    if(C.Foiled||C.Watched)C.Line(FString::Printf(TEXT("  Takings foiled by the keeper: %d. Crafts picked up by watching someone work: %d."),C.Foiled,C.Watched));
    C.Foiled=C.Watched=0;C.Caught.Reset();
    C.Gifts=C.Lessons=C.BondCount=C.Refusals=0;C.Gave.Reset();C.Taught.Reset();C.Bonds.Reset();C.Refuser.Reset();C.Refused.Reset();C.Takings.Reset();
}
void Tell(FVillageBook& C,const FFolkMap& M,const FSettlement& V,const FFolkEvent& E)
{
    const int Season=M.Day*4/FMath::Max(1,M.DaysPerYear);
    if(Season!=C.Season){
        Flush(C,M,V);
        C.Season=Season;
        C.Line(FString::Printf(TEXT("Year %d, %s"),Season/4+1,SeasonNames[Season%4]));
    }
    const auto& X=M.Catalogue().Ties;
    auto Target=[&](int32 T){
        switch(TieKind(T)){
        case ETieTarget::House: return FString::Printf(TEXT("house %s"),*FolkHouse(M.Catalogue(),V,TieId(T)));
        case ETieTarget::Village: return FString(TEXT("the village"));
        case ETieTarget::God: return FString::Printf(TEXT("god %d"),TieId(T));
        default: return Who(M,V,T);
        }
    };
    switch(E.Kind){
    case EFolkEvent::Birth:{
        const int S=SlotOf(V,E.Who);
        const int32 Father=S>=0?V.Folk[S].Father:0;
        C.Line(FString::Printf(TEXT("  Day %d: %s was born to %s%s."),E.Day,*Who(M,V,E.Who),*Who(M,V,E.Whom),Father?*FString::Printf(TEXT(" and %s"),*Who(M,V,Father)):TEXT("")));
        break;
    }
    case EFolkEvent::Death:{
        const int S=SlotOf(V,E.Who);
        const double Years=S>=0?double(M.Day-V.Folk[S].Life.Born)/M.DaysPerYear:0.;
        C.Line(FString::Printf(TEXT("  Day %d: %s died of %s, aged %.0f."),E.Day,*Who(M,V,E.Who),E.Detail<int(EDeath::Count)?CauseNames[E.Detail]:TEXT("?"),Years));
        break;
    }
    case EFolkEvent::Given: C.Gifts++;C.Gave.FindOrAdd(E.Who)++;break;
    case EFolkEvent::Lesson: C.Lessons++;C.Taught.FindOrAdd(E.Whom)++;break;
    case EFolkEvent::Refused:{
        const int S=SlotOf(V,E.Who),A=SlotOf(V,E.Whom);
        const int R=S>=0?M.Regard(V,V.Folk[S],E.Whom,A):0;
        if(R==X.Base[int(ETieKin::Village)]){C.Refusals++;C.Refuser.FindOrAdd(E.Who)++;C.Refused.FindOrAdd(E.Whom)++;break;}
        C.Line(FString::Printf(TEXT("  Day %d: %s refused %s food (regard %d)."),E.Day,*Who(M,V,E.Who),*Who(M,V,E.Whom),R));
        break;
    }
    case EFolkEvent::Taken:{
        const int S=SlotOf(V,E.Who),A=SlotOf(V,E.Whom);
        const int R=S>=0?M.Regard(V,V.Folk[S],E.Whom,A):0;
        auto& N=C.Takings.FindOrAdd({E.Who,E.Whom});N.Value+=E.Amount;
        if(!N.Key++)C.Line(FString::Printf(TEXT("  Day %d: %s took %.1f food from %s's pantry (regard %d)."),E.Day,*Who(M,V,E.Who),E.Amount,*Who(M,V,E.Whom),R));
        break;
    }
    case EFolkEvent::TakenIn: C.Line(FString::Printf(TEXT("  Day %d: %s took in the orphan %s."),E.Day,*Who(M,V,E.Who),*Who(M,V,E.Whom)));break;
    case EFolkEvent::Paired: C.Line(FString::Printf(TEXT("  Day %d: %s and %s became partners."),E.Day,*Who(M,V,E.Who),*Who(M,V,E.Whom)));break;
    case EFolkEvent::Bond: case EFolkEvent::Grudge:{
        // Why, in the holder's words: the newest memory they keep about that person, if any.
        FString Why;
        if(TieKind(E.Whom)==ETieTarget::Person){
            const auto Mem=V.MemoriesOf(E.Who);
            for(int K=Mem.Num()-1;K>=0;K--)if(Mem[K].About==E.Whom&&M.Catalogue().Mind.Memories[Mem[K].Row].About==EMemoryAbout::Other){
                Why=FString::Printf(TEXT(" (remembers: %s)"),*FolkRemembers(M.Catalogue(),V,Mem[K],TEXT("them")));break;
            }
        }
        if(E.Kind==EFolkEvent::Bond){
            C.BondCount++;
            if(C.Bonds.Num()<4)C.Bonds.Add(FString::Printf(TEXT("%s grew close to %s%s"),*Who(M,V,E.Who),*Target(E.Whom),*Why));
        }else C.Line(FString::Printf(TEXT("  Day %d: %s began to resent %s%s."),E.Day,*Who(M,V,E.Who),*Target(E.Whom),*Why));
        break;
    }
    case EFolkEvent::Inherited:{
        FString What=FString::Printf(TEXT("%.1f food"),E.Amount);
        if(E.Detail&15)What+=FString::Printf(TEXT(", %d tool%s"),E.Detail&15,(E.Detail&15)==1?TEXT(""):TEXT("s"));
        if(E.Detail>>4)What+=FString::Printf(TEXT(", %d basket%s"),E.Detail>>4,(E.Detail>>4)==1?TEXT(""):TEXT("s"));
        if(E.Who)C.Line(FString::Printf(TEXT("  Day %d: %s inherited from %s: %s."),E.Day,*Who(M,V,E.Who),*Who(M,V,E.Whom),*What));
        else C.Line(FString::Printf(TEXT("  Day %d: the granary took what %s left: %.1f food."),E.Day,*Who(M,V,E.Whom),E.Amount));
        break;
    }
    case EFolkEvent::Act: C.Line(FString::Printf(TEXT("  Day %d: god %d acted: %s."),E.Day,E.Whom,M.Catalogue().Acts.IsValidIndex(E.Detail)?*M.Catalogue().Acts[E.Detail].Label:TEXT("?")));break;
    default: break;
    }
    (void)X;
}
void RunLab(FFolkMap& M,int Goal,FTiesRun& R,FVillageBook* Chronicle,bool Watch=true)
{
    const auto& X=M.Catalogue().Ties;
    R.Villages.SetNum(M.Villages.Num());
    for(int I=0;I<M.Villages.Num();I++){
        int N=0;
        for(const auto& F:M.Villages[I].Folk)if(F.Alive()){R.Villages[I].Good+=F.Soul[ESoulAxis::Good];N++;}
        R.Villages[I].Good/=FMath::Max(1,N);
    }
    // What each dying person held, to check it all passes on.
    struct FHeld {double Food=0;int Tools=0,Baskets=0;int Notes=0;double FoodGot=0;int ToolsGot=0;};
    TMap<int64,FHeld> Held; // village << 32 | id
    TMap<TPair<int32,int32>,FWrong> First; // unordered house pair, smaller first
    TSet<int64> Heirs; // village << 32 | id of every person heir
    // Per village (villages live at the same time): the least standing in the top tenth, as of the day it was taken.
    TArray<int> Top,TopDay;Top.Init(INT32_MAX,M.Villages.Num());TopDay.Init(-1,M.Villages.Num());
    auto TopOf=[&](const FSettlement& V,int Index){
        if(TopDay[Index]!=M.Day){TopDay[Index]=M.Day;Top[Index]=INT32_MAX;}
        if(Top[Index]==INT32_MAX){
            TArray<int16> S;for(const auto& F:V.Folk)if(F.Alive())S.Add(F.Standing);
            S.Sort([](int16 A,int16 B){return A>B;});
            Top[Index]=S.IsEmpty()?0:S[FMath::Max(0,S.Num()/10-1)];
        }
        return Top[Index];
    };
    auto Category=[&](const FSettlement& V,const FFolk& H,int32 Target,int Hint){
        const int G=M.Regard(V,H,Target,Hint);
        if(G>=X.Close)return 0;
        if(G<=X.Resent)return 2;
        if(!M.StoredToward(V,H,Target)&&M.BaseRegard(V,H,Target,Hint)==X.Base[int(ETieKin::Village)])return 1;
        return G<0?3:4;
    };
    if(Watch){
        // What an event shows is read now; the lab's own records move in the ordered part (FFolkMap::Later), since
        // villages live at the same time. The chronicle follows one village, so it is written as it happens.
        M.Dying=[&](const FSettlement& V,int Slot,EDeath){
            const auto& F=V.Folk[Slot];
            if(F.Food<=0&&!F.Tools&&!F.Baskets)return;
            M.Later(V,[&,K=int64(&V-M.Villages.GetData())<<32|F.Life.Id,H=FHeld{F.Food,F.Tools,F.Baskets}]{Held.Add(K,H);});
        };
        if(Chronicle)M.Drifted=[&M,Chronicle](const FSettlement& V,const FFolk&,int Row,int32,int Axis,int Delta,int){
            if(int(&V-M.Villages.GetData())!=Chronicle->Village)return; // the chronicle's village only: per-village state
            Chronicle->Moved[Axis].FindOrAdd(Row>=0?M.Catalogue().Mind.Memories[Row].Cause:FString(TEXT("upbringing")))+=Delta;
        };
        // Intent and attempt: trouble and how a wrong ends, told on its day in the chronicle's village.
        if(Chronicle)M.Happened=[&M,Chronicle](const FSettlement& V,ETieEvent E,int Doer,int Done,int){
            if(int(&V-M.Villages.GetData())!=Chronicle->Village||!V.Folk.IsValidIndex(Doer)||!V.Folk.IsValidIndex(Done))return;
            const FString A=Who(M,V,V.Folk[Doer].Life.Id),B=Who(M,V,V.Folk[Done].Life.Id);
            const FString Day=FString::Printf(TEXT("  Day %d: "),M.Day);
            switch(E){
            case ETieEvent::Foiled:
                Chronicle->Foiled++;
                if(!Chronicle->Caught.Contains({V.Folk[Doer].Life.Id,V.Folk[Done].Life.Id})){Chronicle->Caught.Add({V.Folk[Doer].Life.Id,V.Folk[Done].Life.Id});
                    Chronicle->Line(Day+FString::Printf(TEXT("%s caught %s trying to take food from their store."),*B,*A));}
                break;
            case ETieEvent::MadeGood: Chronicle->Line(Day+FString::Printf(TEXT("%s faced %s over a wrong; %s made it good."),*B,*A,*A));break;
            case ETieEvent::PaidBack: Chronicle->Line(Day+FString::Printf(TEXT("%s faced %s over a wrong; they fought, and %s won."),*A,*B,*A));break;
            case ETieEvent::Rebuffed: Chronicle->Line(Day+FString::Printf(TEXT("%s faced %s over a wrong; they fought, and %s beat them off."),*A,*B,*B));break;
            case ETieEvent::Forgave: Chronicle->Line(Day+FString::Printf(TEXT("%s let go of the wrong %s had done them."),*A,*B));break;
            case ETieEvent::DrivenOff: Chronicle->Line(Day+FString::Printf(TEXT("%s drove %s off."),*A,*B));break;
            case ETieEvent::Forced: Chronicle->Line(Day+FString::Printf(TEXT("%s, hungry, took food from %s by force."),*A,*B));break;
            case ETieEvent::Watched: Chronicle->Watched++;break;
            default: break;
            }
        };
        M.Told=[&](const FSettlement& V,const FFolkEvent& E){
            const int Index=int(&V-M.Villages.GetData());
            if(Chronicle&&Chronicle->Village==Index)Tell(*Chronicle,M,V,E);
            auto Wronged=[&](int32 HA,int32 HB){
                if(HA!=HB)M.Later(V,[&,HA,HB,W=FWrong{E.Day,E.Who,E.Whom,E.Kind}]{if(!First.Contains({FMath::Min(HA,HB),FMath::Max(HA,HB)}))First.Add({FMath::Min(HA,HB),FMath::Max(HA,HB)},W);});
            };
            switch(E.Kind){
            case EFolkEvent::Given: case EFolkEvent::Refused:{
                const int S=SlotOf(V,E.Who),A=SlotOf(V,E.Whom);
                if(S>=0)M.Later(V,[&,C=Category(V,V.Folk[S],E.Whom,A),Refused=E.Kind==EFolkEvent::Refused]{R.Asked[C][Refused]++;});
                if(E.Kind==EFolkEvent::Refused)Wronged(HouseOf(V,E.Who),HouseOf(V,E.Whom));
                break;
            }
            case EFolkEvent::Lesson:{
                const int T=SlotOf(V,E.Whom);
                bool Top_=false;
                if(T>=0){const int Least=TopOf(V,Index);Top_=Least>0&&V.Folk[T].Standing>=Least;}
                M.Later(V,[&,Top_]{R.Lessons++;R.FromTop+=Top_;});
                break;
            }
            case EFolkEvent::Taken:{
                const int S=SlotOf(V,E.Who),A=SlotOf(V,E.Whom);
                if(S<0||A<0)break;
                const auto& T=V.Folk[S];
                auto Third=[](int Q){return Q<-TiesLab.Third?0:Q>TiesLab.Third?2:1;};
                M.Later(V,[&,Index,Law=Third(T.Soul[ESoulAxis::Law]),Good=Third(T.Soul[ESoulAxis::Good]),By=Category(V,T,E.Whom,A),
                    VRank=Rank(V,V.Folk[A].Standing),VFood=V.Folk[A].Food,TFood=T.Food]{
                    R.Takes++;R.Villages[Index].Takes++;
                    R.TakerLaw[Law]++;R.TakerGood[Good]++;
                    R.VictimBy[By]++;
                    R.VictimRank+=VRank;R.VictimFood+=VFood;R.TakerFood+=TFood;
                });
                Wronged(T.House,V.Folk[A].House);
                break;
            }
            case EFolkEvent::Grudge: M.Later(V,[&,Index]{R.Villages[Index].Grudges++;});break;
            case EFolkEvent::Inherited:
                M.Later(V,[&,Index,Whom=E.Whom,Who=E.Who,Amount=E.Amount,Detail=E.Detail]{
                    if(auto* H=Held.Find(int64(Index)<<32|Whom)){H->Notes++;H->FoodGot+=Amount;H->ToolsGot+=(Detail&15)+(Detail>>4);}
                    if(Who)Heirs.Add(int64(Index)<<32|Who);
                });
                break;
            default: break;
            }
        };
    }
    const double T0=FPlatformTime::Seconds();
    while(M.Day<Goal){
        M.Advance(M.Day+1);
        for(int I=0;I<M.Villages.Num();I++){
            const double PY=double(M.Villages[I].Living)/M.DaysPerYear;
            R.PersonYears+=PY;R.Villages[I].PersonYears+=PY;
        }
        if(Chronicle&&M.Villages.IsValidIndex(Chronicle->Village)){
            const int Season=M.Day*4/FMath::Max(1,M.DaysPerYear);
            if(Season!=Chronicle->Season){
                Flush(*Chronicle,M,M.Villages[Chronicle->Village]);
                Chronicle->Season=Season;
                Chronicle->Line(FString::Printf(TEXT("Year %d, %s"),Season/4+1,SeasonNames[Season%4]));
            }
        }
    }
    R.MsPerDay=(FPlatformTime::Seconds()-T0)*1000./FMath::Max(1,Goal);
    if(Chronicle&&M.Villages.IsValidIndex(Chronicle->Village))Flush(*Chronicle,M,M.Villages[Chronicle->Village]);
    M.Dying=nullptr;M.Told=nullptr;M.Drifted=nullptr;M.Happened=nullptr;
    R.Days=M.Day;R.Living=M.Living();R.Stats=M.Stats;
    // i.
    for(const auto& P:Held){
        const auto& H=P.Value;
        R.WithBelongings++;R.Named+=H.Notes>0;
        R.FoodDead+=H.Food;R.FoodPassed+=H.FoodGot;R.FoodOff+=FMath::Abs(H.FoodGot-H.Food)>1e-3;
        R.ToolsDead+=H.Tools+H.Baskets;R.ToolsHeld+=H.ToolsGot;R.ToolsLost+=H.Tools+H.Baskets-H.ToolsGot;
    }
    // f and g.
    int64 Ties=0,Living=0;double InsideSum=0,AllSum=0;
    TArray<TPair<double,double>> Kin;
    double TopP=0,TopH=0;int Counted=0;
    for(int I=0;I<M.Villages.Num();I++){
        const auto& V=M.Villages[I];
        R.Births+=V.Births;
        for(int D=0;D<int(EDeath::Count);D++)R.Deaths[D]+=V.Deaths[D];
        Ties+=V.Ties.Num();Living+=V.Living;
        TMap<int32,int16> Slot;
        for(int K=0;K<V.Folk.Num();K++)if(V.Folk[K].Alive())Slot.Add(V.Folk[K].Life.Id,int16(K));
        for(const auto& T:V.Ties){
            if(TieKind(T.Target)!=ETieTarget::Person)continue;
            const int16* S=Slot.Find(T.Who);
            if(!S)continue;
            const int Q=M.Stored(V.Folk[*S],T);
            if(Q<=0)continue;
            AllSum+=Q;
            if(HouseOf(V,T.Target)==V.Folk[*S].House)InsideSum+=Q;
        }
        // Standing concentration.
        int64 Sum=0,Best=0;TMap<int32,int64> Houses;
        for(const auto& F:V.Folk)if(F.Alive()&&F.Standing>0){Sum+=F.Standing;Best=FMath::Max<int64>(Best,F.Standing);Houses.FindOrAdd(F.House)+=F.Standing;}
        int64 BestHouse=0;for(const auto& H:Houses)BestHouse=FMath::Max(BestHouse,H.Value);
        if(Sum>0){TopP+=double(Best)/Sum;TopH+=double(BestHouse)/Sum;Counted++;R.Villages[I].TopPerson=double(Best)/Sum;}
        // Standing in houses: an adult child's standing against a living parent's.
        for(const auto& F:V.Folk){
            if(!F.Alive()||!M.Adult(F))continue;
            for(const int32 Parent:{F.Life.Parent,F.Father}){
                const int16* S=Slot.Find(Parent);
                if(S)Kin.Add({double(V.Folk[*S].Standing),double(F.Standing)});
            }
        }
        const auto Pairs=Feuds(M,V);
        R.Villages[I].Feuds=Pairs.Num();R.Feuds+=Pairs.Num();
        for(const auto& P:Pairs){
            if(R.FirstWrongs.Num()>=TiesLab.Sample)break;
            const FWrong* W=First.Find(P);
            R.FirstWrongs.Add(W?FString::Printf(TEXT("village %d houses #%d and #%d: first wrong day %d, %s %s %s"),I,P.Key,P.Value,W->Day,*Who(M,V,W->Doer),
                W->Kind==EFolkEvent::Taken?TEXT("took food from"):TEXT("refused food to"),*Who(M,V,W->Done)):
                FString::Printf(TEXT("village %d houses #%d and #%d: no wrong between them seen (grudges spread from members' other quarrels)"),I,P.Key,P.Value));
        }
    }
    R.TiesPerPerson=Living?double(Ties)/Living:0.;
    R.BytesPerPerson=R.TiesPerPerson*sizeof(FFolkTie);
    R.Inside=AllSum>0?InsideSum/AllSum:0.;
    R.TopPerson=Counted?TopP/Counted:0.;R.TopHouse=Counted?TopH/Counted:0.;
    R.Heritable=Pearson(Kin);R.Pairs=Kin.Num();
    // Heirs: their standing rank in their village at the end (0.5 is the middle).
    for(const int64 H:Heirs){
        const auto& V=M.Villages[int(H>>32)];
        const int S=SlotOf(V,int32(H&0xffffffff));
        if(S>=0&&V.Folk[S].Alive()){R.HeirRank+=Rank(V,V.Folk[S].Standing);R.Heirs++;}
    }
    R.HeirRank=R.Heirs?R.HeirRank/R.Heirs:0.;
    for(int I=0;I<M.Villages.Num();I++)for(const auto& F:M.Villages[I].Folk)if(F.Alive()){
        auto Third=[](int Q){return Q<-TiesLab.Third?0:Q>TiesLab.Third?2:1;};
        R.PeopleLaw[Third(F.Soul[ESoulAxis::Law])]++;R.PeopleGood[Third(F.Soul[ESoulAxis::Good])]++;
    }
}
void LogRun(const FString& Label,const FTiesRun& R)
{
    const double PY=FMath::Max(1.,R.PersonYears);
    FString Causes;int All=0;
    for(int D=0;D<int(EDeath::Count);D++){Causes+=FString::Printf(TEXT(" %s=%.2f"),CauseNames[D],R.Deaths[D]*1000./PY);All+=R.Deaths[D];}
    UE_LOG(LogTemp,Display,TEXT("Folk ties lab %s days=%d living=%d births=%d person_years=%.0f per_kpy%s all=%.2f ms_per_day=%.3f"),
        *Label,R.Days,R.Living,R.Births,R.PersonYears,*Causes,All*1000./PY,R.MsPerDay);
    const auto& S=R.Stats;
    UE_LOG(LogTemp,Display,TEXT("Folk ties lab %s counts asks=%lld gifts=%lld refusals=%lld takes=%lld shares=%lld keeps=%lld lessons=%lld courtships=%lld taken_in=%lld bonds=%lld grudges=%lld inherited=%lld to_granary=%lld tie_moves=%lld tie_inserts=%lld evictions=%lld"),
        *Label,S.Asks,S.Gifts,S.Refusals,S.Takes,S.Shares,S.Keeps,S.Lessons,S.Courtships,S.TakenIn,S.Bonds,S.Grudges,S.Inherited,S.ToGranary,S.TieMoves,S.TieInserts,S.TieEvictions);
    const TCHAR* Cat[]={TEXT("regarded"),TEXT("stranger"),TEXT("resented"),TEXT("cool"),TEXT("warm_or_kin")};
    for(int C=0;C<5;C++){
        const int64 N=R.Asked[C][0]+R.Asked[C][1];
        UE_LOG(LogTemp,Display,TEXT("Folk ties lab %s e_asked whom=%s asked=%lld given=%lld give_rate=%.3f"),*Label,Cat[C],N,R.Asked[C][0],N?double(R.Asked[C][0])/N:0.);
    }
    UE_LOG(LogTemp,Display,TEXT("Folk ties lab %s e_lessons lessons=%lld from_top_tenth=%lld share=%.3f (a tenth would be 0.100)"),*Label,R.Lessons,R.FromTop,R.Lessons?double(R.FromTop)/R.Lessons:0.);
    const double TP=FMath::Max<int64>(1,R.Takes),Pop=FMath::Max<int64>(1,R.PeopleLaw[0]+R.PeopleLaw[1]+R.PeopleLaw[2]);
    UE_LOG(LogTemp,Display,TEXT("Folk ties lab %s e_takers takes=%lld law_thirds low/mid/high=%.3f/%.3f/%.3f (living %.3f/%.3f/%.3f) good_thirds=%.3f/%.3f/%.3f (living %.3f/%.3f/%.3f)"),
        *Label,R.Takes,R.TakerLaw[0]/TP,R.TakerLaw[1]/TP,R.TakerLaw[2]/TP,R.PeopleLaw[0]/Pop,R.PeopleLaw[1]/Pop,R.PeopleLaw[2]/Pop,
        R.TakerGood[0]/TP,R.TakerGood[1]/TP,R.TakerGood[2]/TP,R.PeopleGood[0]/Pop,R.PeopleGood[1]/Pop,R.PeopleGood[2]/Pop);
    UE_LOG(LogTemp,Display,TEXT("Folk ties lab %s e_victims regarded=%.3f stranger=%.3f resented=%.3f cool=%.3f warm_or_kin=%.3f mean_standing_rank=%.3f victim_food=%.1f taker_food=%.1f"),
        *Label,R.VictimBy[0]/TP,R.VictimBy[1]/TP,R.VictimBy[2]/TP,R.VictimBy[3]/TP,R.VictimBy[4]/TP,R.VictimRank/TP,R.VictimFood/TP,R.TakerFood/TP);
    UE_LOG(LogTemp,Display,TEXT("Folk ties lab %s f_structure ties_per_person=%.2f bytes_per_person=%.1f bytes_per_tie=%d regard_inside_house=%.3f house_pairs_grudging_both_ways=%d top_person_share=%.3f top_house_share=%.3f child_parent_standing_r=%.3f pairs=%d living_heirs=%d heir_standing_rank=%.3f"),
        *Label,R.TiesPerPerson,R.BytesPerPerson,int(sizeof(FFolkTie)),R.Inside,R.Feuds,R.TopPerson,R.TopHouse,R.Heritable,R.Pairs,R.Heirs,R.HeirRank);
    for(const auto& W:R.FirstWrongs)UE_LOG(LogTemp,Display,TEXT("Folk ties lab %s f_first_wrong %s"),*Label,*W);
    UE_LOG(LogTemp,Display,TEXT("Folk ties lab %s i_inheritance deaths_with_belongings=%lld named_heir_or_granary=%lld food_dead=%.1f food_passed=%.1f food_mismatches=%lld items_dead=%lld items_passed=%lld items_no_heir_could_hold=%lld"),
        *Label,R.WithBelongings,R.Named,R.FoodDead,R.FoodPassed,R.FoodOff,R.ToolsDead,R.ToolsHeld,R.ToolsLost);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkTiesCheck,"Godgame.Genesis.FolkTies",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkTiesCheck::RunTest(const FString& Params)
{
    const auto& Rules=FFolkRules::Shared();
    if(!TestTrue(TEXT("Folk rules load"),Rules.Valid))return false;
    const auto& X=Rules.Ties;
    // l. Bad data fails with the file, the row and the field.
    {
        AddExpectedMessage(TEXT("Folk rules unavailable from SoulsLab/BadTies"),ELogVerbosity::Error,EAutomationExpectedMessageFlags::Contains,1,false);
        const auto& Bad=FFolkRules::From(TEXT("SoulsLab/BadTies"));
        UE_LOG(LogTemp,Display,TEXT("Folk ties bad_folder valid=%d error=\"%s\""),Bad.Valid,*Bad.Error);
        TestTrue(TEXT("A ties file naming an unknown event fails with its message"),!Bad.Valid&&Bad.Error==TEXT("folk-ties.json: thanks: on: unknown event gifted"));
        FString Text,Error;
        if(!TestTrue(TEXT("Ties file reads"),FFileHelper::LoadFileToString(Text,*(FPaths::ProjectContentDir()/TEXT("Seed/Souls/folk-ties.json")))))return false;
        auto OptionOf=[&](const FString& N){return Rules.Policy.Find(N);};
        auto ActOf=[](const FString& N){return FFolkRules::ActIndex(N);};
        auto GodActOf=[&](const FString& N){return Rules.Acts.IndexOfByPredicate([&](const FFolkActRow& A){return A.Id==N;});};
        struct FCase {const TCHAR* From;const TCHAR* To;const TCHAR* Expect;};
        const FCase Cases[]={
            {TEXT("{ \"id\": \"thanks\", \"on\": \"given\""),TEXT("{ \"id\": \"thanks\", \"on\": \"gave\""),TEXT("folk-ties.json: thanks: on: unknown event gave")},
            {TEXT("\"amount\": -140, \"axis\": \"veng\""),TEXT("\"amount\": -140, \"axis\": \"vengeance\""),TEXT("folk-ties.json: refused: axis: unknown axis vengeance")},
            {TEXT("\"amount\": -420,"),TEXT("\"amount\": 0,"),TEXT("folk-ties.json: robbed: amount: needs a nonzero regard")},
            {TEXT("\"act\": \"plenty\","),TEXT("\"act\": \"plentty\","),TEXT("folk-ties.json: plenty: act: unknown god act plentty")},
            {TEXT("{ \"option\": \"share-food\", \"village\": 700 }"),TEXT("{ \"option\": \"share-fod\", \"village\": 700 }"),TEXT("folk-ties.json: weight share-fod: option: unknown option share-fod")},
            {TEXT("{ \"option\": \"take-food\", \"village\": -400 }"),TEXT("{ \"option\": \"take-food\", \"vilage\": -400 }"),TEXT("folk-ties.json: weight take-food: vilage: unknown field")},
            {TEXT("{ \"act\": \"seize\""),TEXT("{ \"act\": \"steal\""),TEXT("folk-ties.json: seek steal: act: unknown act steal")},
            {TEXT(", { \"who\": \"granary\" } ]"),TEXT(" ]"),TEXT("folk-ties.json: heirs: order: the last heir must be the granary")},
            {TEXT("{ \"target\": \"god\","),TEXT("{ \"target\": \"gods\","),TEXT("folk-ties.json: fade gods: target: unknown target gods")},
            {TEXT("\"sibling\": 250,"),TEXT("\"sibling\": 250, \"cousin\": 100,"),TEXT("folk-ties.json: bases: cousin: unknown kinship")},
        };
        int Right=0;
        for(const auto& C:Cases){
            FFolkTies Probe;
            const FString Changed=Text.Replace(C.From,C.To);
            const bool Loaded=Probe.Parse(Changed,OptionOf,ActOf,GodActOf,Error);
            const bool Ok=Changed!=Text&&!Loaded&&Error.StartsWith(C.Expect);
            Right+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk ties bad_data expect=\"%s\" got=\"%s\" ok=%d"),C.Expect,Loaded?TEXT("loaded"):*Error,Ok);
        }
        {
            FFolkTies Probe;
            const bool Loaded=Probe.Parse(Text.Left(Text.Len()/2),OptionOf,ActOf,GodActOf,Error);
            const bool Ok=!Loaded&&Error==TEXT("folk-ties.json: file: file: not JSON");
            Right+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk ties bad_data expect=\"not JSON\" got=\"%s\" ok=%d"),Loaded?TEXT("loaded"):*Error,Ok);
        }
        TestEqual(TEXT("Every malformed ties row fails with its file, row and field"),Right,int(UE_ARRAY_COUNT(Cases))+1);
        FFolkTies Good;
        TestTrue(TEXT("The production ties file parses"),Good.Parse(Text,OptionOf,ActOf,GodActOf,Error)&&Good.Active);
    }
    const auto& NoTies=FFolkRules::From(TEXT("SoulsLab/NoTies"));
    if(!TestTrue(TEXT("The NoTies control loads and is inert"),NoTies.Valid&&!NoTies.Ties.Active))return false;

    AGenesis* World=nullptr;
    for(const auto& Context:GEngine->GetWorldContexts())
        if(Context.WorldType==EWorldType::Game&&Context.World())
            World=Cast<AGenesis>(UGameplayStatics::GetActorOfClass(Context.World(),AGenesis::StaticClass()));
    if(!World)return false;
    auto& P=*World;
    P.Director=true;
    if(!P.InSystem)P.OpenSystem();
    auto SavedRanges=MoveTemp(P.Ranges);
    ON_SCOPE_EXIT{P.OpenSystem();P.Ranges=MoveTemp(SavedRanges);};
    P.SetDay(0.,true);P.CloseSystem(2);
    FFolkMap Fresh;
    if(!TestTrue(TEXT("Haven founds folk"),Fresh.Found(P,TiesLab.Villages,TiesLab.Members)>0&&Fresh.Valid()))return false;
    FFolkMap Small;
    if(!TestTrue(TEXT("A small map founds"),Small.Found(P,TiesLab.Small,TiesLab.Members)>0))return false;
    const int Year=Fresh.DaysPerYear;

    // a. No history stores nothing.
    {
        int Stored=0,Flagged=0;
        for(const auto& V:Fresh.Villages){Stored+=V.Ties.Num();for(const auto& F:V.Folk)Flagged+=F.Alive()&&(F.Flags&FFolk::TieFlag);}
        UE_LOG(LogTemp,Display,TEXT("Folk ties founding living=%d stored_ties=%d flagged=%d sizeof_folk=%d (180 before) bytes_per_tie=%d (disk 16) cap=%d flag=Flags bit %d"),
            Fresh.Living(),Stored,Flagged,int(sizeof(FFolk)),int(sizeof(FFolkTie)),X.Cap,FFolk::TieFlag);
        TestTrue(TEXT("Nobody holds a stored tie at founding"),!Stored&&!Flagged);
        TestTrue(TEXT("The person record stays within 256 bytes"),sizeof(FFolk)<=256);
        TestTrue(TEXT("A tie is 16 bytes"),sizeof(FFolkTie)==16);
    }
    // b. One loop over the event rows: each moves exactly the ties its event's rows name, the right way, and its axis scales it the right way.
    {
        int Rows=0,Right=0,Scaled=0,ScaledRight=0;
        for(int Row=0;Row<X.Events.Num();Row++){
            const auto& E=X.Events[Row];
            double Moved[2]{};
            bool Exact=true,Sign=true;
            for(int Side=0;Side<2;Side++){
                FFolkMap M=Small;
                auto& V=M.Villages[0];
                int A=0,B=0;
                if(!Strangers(M,V,A,B)){Exact=false;break;}
                const int Doer=E.On==ETieEvent::Act?INDEX_NONE:A,Done=B;
                const int Holder=E.Holder==ETieRole::Doer?Doer:Done;
                if(E.Axis>=0)V.Folk[Holder].Soul.Q[E.Axis]=int16(Side?TiesLab.Axis:-TiesLab.Axis);
                if(E.On==ETieEvent::Act)V.Folk[Done].Food=0; // hungry: a food row lands near full
                M.Happen(V,E.On,Doer,Done,1,1.,E.Act);
                TArray<TPair<int32,int32>> Names;
                for(const uint8 R:X.On[int(E.On)])if(E.On!=ETieEvent::Act||X.Events[R].Act==E.Act)Named(M,V,X.Events[R],Doer,Done,1,Names);
                for(const auto& T:V.Ties)Exact&=Names.Contains(TPair<int32,int32>(T.Who,T.Target));
                for(const auto& N:Names)Exact&=StoredOf(M,V,N.Key,N.Value)!=0;
                const auto Key=Main(V,E,Doer,Done,1);
                const int S=StoredOf(M,V,Key.Key,Key.Value);
                Sign&=S!=0&&(S>0)==(E.Amount>0);
                Moved[Side]=FMath::Abs(S);
            }
            Rows++;Right+=Exact&&Sign;
            bool AxisOk=true;
            if(E.Axis>=0&&E.Scale!=0){Scaled++;AxisOk=(Moved[1]>Moved[0])==(E.Scale>0);ScaledRight+=AxisOk;}
            UE_LOG(LogTemp,Display,TEXT("Folk ties event row=%s on=%s exact=%d right_way=%d axis=%d scale=%.2f moved_low=%.0f moved_high=%.0f axis_ok=%d"),
                *E.Id,EventWords[int(E.On)],Exact,Sign,E.Axis,E.Scale,Moved[0],Moved[1],AxisOk);
        }
        TestTrue(TEXT("Every event row moves exactly the ties it names, the right way"),Rows==X.Events.Num()&&Right==Rows&&Rows>0);
        TestTrue(TEXT("Every scaled row's axis scales it the right way"),ScaledRight==Scaled&&Scaled>0);
    }
    // c. One loop over the options ties shift: a strong tie for against a strong tie against the same target moves the
    // option's pick rate the right way, through the worth Shift adds and SoulSketcher's Evaluate, as every decision does.
    {
        int Options=0,Right=0;
        for(const auto& W:X.Weights){
            const int Situation=FolkSituationOf(W.Option);
            const double Net=W.Regard+W.House+W.Village+W.Parents;
            if(Situation<0||Net==0){UE_LOG(LogTemp,Display,TEXT("Folk ties option=%s skipped (situation=%d net=%.0f)"),*Rules.Policy.Options[W.Option].Id,Situation,Net);continue;}
            int Picks[2]{},Trials[2]{};
            for(int Side=0;Side<2;Side++){
                FFolkMap M=Small;
                auto& V=M.Villages[0];
                int Target=INDEX_NONE;
                for(int I=0;I<V.Folk.Num()&&Target<0;I++)if(V.Folk[I].Alive()&&V.Folk[I].Life.Parent)Target=I;
                if(Target<0)break;
                const auto& T=V.Folk[Target];
                const double Strong=Side?TiesLab.Strong:-TiesLab.Strong;
                for(int I=0;I<V.Folk.Num();I++){
                    if(I==Target||!V.Folk[I].Alive())continue;
                    M.Tie(V,I,T.Life.Id,Strong,Target);
                    M.Tie(V,I,TieTarget(ETieTarget::House,T.House),Strong);
                    M.Tie(V,I,TieTarget(ETieTarget::Village,0),Strong);
                    if(T.Life.Parent!=V.Folk[I].Life.Id)M.Tie(V,I,T.Life.Parent,Strong,T.Mother);
                    const auto& F=V.Folk[I];
                    // The target is the asker, the orphan, or the one who offers a lesson or a courtship (Offer).
                    const int Aim=Target;
                    TArray<FSoulChoice,TInlineAllocator<16>> Choices;
                    for(const auto& Offer:Rules.Policy.Situations[Situation].Options)
                        if(V.Neighbour>=0||Rules.Act[Offer.Option]!=EFolkAct::Move) // nowhere next door to leave for
                        Choices.Add({Offer.Option,FMath::Clamp(Rules.Base[Offer.Option]+M.Shift(V,F,Offer.Option,Aim),0,1000)});
                    const auto Verdict=Rules.Policy.Evaluate(F.Soul,Choices);
                    Trials[Side]++;Picks[Side]+=Verdict.HasPick&&Verdict.Pick.Option==W.Option;
                }
            }
            const double Against=Trials[0]?double(Picks[0])/Trials[0]:0.,For=Trials[1]?double(Picks[1])/Trials[1]:0.;
            const bool Ok=Trials[0]>0&&(Net>0?For>Against:For<Against);
            Options++;Right+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk ties option=%s situation=%s net_weight=%.0f pick_rate_tie_against=%.3f pick_rate_tie_for=%.3f people=%d ok=%d"),
                *Rules.Policy.Options[W.Option].Id,*Rules.Policy.Situations[Situation].Id,Net,Against,For,Trials[1],Ok);
        }
        TestTrue(TEXT("Every option a tie shifts moves the right way"),Options>0&&Right==Options);
    }
    // d. Cap and fading.
    {
        FFolkMap M=Small;
        auto& V=M.Villages[0];
        int Holder=INDEX_NONE;
        for(int I=0;I<V.Folk.Num()&&Holder<0;I++)if(V.Folk[I].Alive()&&M.Adult(V.Folk[I]))Holder=I;
        TArray<int> Others;
        for(int I=0;I<V.Folk.Num()&&Others.Num()<X.Cap+4;I++)if(I!=Holder&&V.Folk[I].Alive())Others.Add(I);
        for(int K=0;K<X.Cap+3;K++)M.Tie(V,Holder,V.Folk[Others[K]].Life.Id,100+50*K,Others[K]);
        const auto Held=V.TiesOf(V.Folk[Holder].Life.Id);
        int Weakest=MAX_int32;for(const auto& T:Held)Weakest=FMath::Min<int>(Weakest,T.Strength);
        M.Tie(V,Holder,V.Folk[Others[X.Cap+3]].Life.Id,60,Others[X.Cap+3]);
        const bool Kept=!M.StoredToward(V,V.Folk[Holder],V.Folk[Others[X.Cap+3]].Life.Id);
        UE_LOG(LogTemp,Display,TEXT("Folk ties cap cap=%d offered=%d held=%d weakest_kept=%d weaker_refused=%d valid=%d"),X.Cap,X.Cap+3,Held.Num(),Weakest,Kept,M.Valid());
        TestTrue(TEXT("A person holds at most the cap; the weakest left; a weaker tie does not enter"),Held.Num()==X.Cap&&Weakest==100+50*3&&Kept&&M.Valid());
        // Fading: affection back to its base in the stated time; a forgiving soul lets a grudge go sooner than a vengeful one.
        const auto& Fade=X.Fade[int(ETieTarget::Person)];
        auto& H=V.Folk[Holder];
        const int32 To=V.Folk[Others[0]].Life.Id;
        auto DaysToBase=[&](int Strength,int Veng){
            FFolkMap N=Small;
            auto& NV=N.Villages[0];
            NV.Folk[Holder].Soul.Q[int(ESoulAxis::Veng)]=int16(Veng);
            N.Tie(NV,Holder,To,Strength,Others[0]);
            const int Start=N.Day;
            while(N.StoredToward(NV,NV.Folk[Holder],To)!=0&&N.Day-Start<100000)N.Day++;
            return N.Day-Start;
        };
        const double Rate=Fade.Up*FMath::Max(X.MinFade,1.+(Fade.Axis>=0?Fade.UpScale*H.Soul.Q[Fade.Axis]/1000.:0.));
        const int Stated=FMath::CeilToInt(500/Rate);
        const int Took=DaysToBase(500,H.Soul.Q[int(ESoulAxis::Veng)]);
        const int Forgiving=DaysToBase(-500,-800),Vengeful=DaysToBase(-500,800);
        UE_LOG(LogTemp,Display,TEXT("Folk ties fade affection=500 stated_days=%d took_days=%d grudge=-500 forgiving_days=%d vengeful_days=%d"),Stated,Took,Forgiving,Vengeful);
        TestTrue(TEXT("An untouched tie returns to its base in the stated time"),FMath::Abs(Took-Stated)<=1);
        TestTrue(TEXT("A forgiving soul lets a grudge go sooner than a vengeful one"),Forgiving<Vengeful);
    }
    // h. Belief.
    {
        const int Plenty=Rules.Acts.IndexOfByPredicate([](const FFolkActRow& A){return A.Id==TEXT("plenty");});
        const int Mending=Rules.Acts.IndexOfByPredicate([](const FFolkActRow& A){return A.Id==TEXT("mending");});
        if(!TestTrue(TEXT("Plenty and mending acts exist"),Plenty>=0&&Mending>=0))return false;
        FFolkMap Hungry=Small,Full=Small;
        for(auto& F:Hungry.Villages[0].Folk)F.Food=0;
        Hungry.Villages[0].Granary=0;
        for(auto& F:Full.Villages[0].Folk)F.Food=float(F.Food+100);
        Hungry.Give(0,Plenty,1);Full.Give(0,Plenty,1);
        const double HB=MeanBelief(Hungry,Hungry.Villages[0],1),FB=MeanBelief(Full,Full.Villages[0],1);
        FFolkMap Later=Hungry;
        Later.Day+=30;
        const double Faded=MeanBelief(Later,Later.Villages[0],1);
        Later.Day+=100000;
        const double Gone=MeanBelief(Later,Later.Villages[0],1);
        UE_LOG(LogTemp,Display,TEXT("Folk ties belief same_gift hungry_village=%.1f full_village=%.1f after_30_days=%.1f long_after=%.1f believers_hungry=%d believers_full=%d"),
            HB,FB,Faded,Gone,Believers(Hungry,Hungry.Villages[0],1),Believers(Full,Full.Villages[0],1));
        TestTrue(TEXT("The same gift lands harder on a hungry village"),HB>FB&&FB>0);
        TestTrue(TEXT("Belief fades without acts"),Faded<HB&&Gone==0);
        // Children carry some; two gods keep separate believers; the act log replays to identical bytes.
        FFolkMap Two=Small;
        for(auto& F:Two.Villages[0].Folk)F.Food=0;
        for(auto& F:Two.Villages[1].Folk)F.Food=0;
        Two.Give(0,Plenty,1);Two.Give(1,Plenty,2);Two.Give(1,Mending,2);
        const int Day0=Two.Day;
        Two.Advance(Year);
        int Born=0,Carry=0,Cross=0,Own[2]{};
        for(int I=0;I<2;I++){
            const auto& V=Two.Villages[I];
            for(const auto& F:V.Folk){
                if(!F.Alive())continue;
                Own[I]+=Two.StoredToward(V,F,TieTarget(ETieTarget::God,I+1))>0;
                Cross+=Two.StoredToward(V,F,TieTarget(ETieTarget::God,2-I))!=0;
                if(F.Life.Born>Day0){Born++;Carry+=Two.StoredToward(V,F,TieTarget(ETieTarget::God,I+1))>0;}
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk ties belief two_gods village0_god1_holders=%d village1_god2_holders=%d crossed=%d children_born=%d children_carrying=%d"),Own[0],Own[1],Cross,Born,Carry);
        TestTrue(TEXT("Children carry some of their parents' belief"),Born>0&&Carry>0);
        TestTrue(TEXT("Two gods acting on two villages keep separate believers"),Own[0]>0&&Own[1]>0&&!Cross);
        FFolkMap Lived=Small,Replay=Small;
        Lived.Advance(5);Lived.Give(0,Plenty,1);Lived.Advance(12);Lived.Give(1,Plenty,2);Lived.Give(2,Mending,1);Lived.Advance(Year);
        Replay.Acts=Lived.Acts;Replay.Applied=0;Replay.Advance(Year);
        TestTrue(TEXT("The act log with gods replays to identical bytes"),Bytes(Replay)==Bytes(Lived)&&Lived.Acts.Num()==3&&Lived.Acts[1].God==2);
    }
    // i and the gate year: inheritance conserves food and names an heir or the granary; determinism; save and restore.
    FFolkMap Lived=Fresh;
    FTiesRun Year1;
    RunLab(Lived,Year,Year1,nullptr);
    LogRun(TEXT("gate"),Year1);
    TestTrue(TEXT("The gate year stays valid"),Lived.Valid());
    TestTrue(TEXT("Every death with belongings names an heir or the granary"),Year1.WithBelongings>0&&Year1.Named==Year1.WithBelongings);
    TestTrue(TEXT("Food is conserved across deaths"),Year1.FoodOff==0&&FMath::Abs(Year1.FoodDead-Year1.FoodPassed)<1e-2);
    TestTrue(TEXT("Ties moved, standing formed and someone took food in the gate year"),Year1.Stats.TieMoves>0&&Year1.Stats.Refreshes>0&&Year1.Stats.Takes>0);
    // k. Determinism, save and restore, old files, size and cost.
    {
        FFolkMap Again=Fresh;
        Again.Advance(Year);
        TestTrue(TEXT("Same seed gives identical bytes (watched or not)"),Bytes(Again)==Bytes(Lived));
        FFolkMap Before=Fresh;
        Before.Advance(Year/2);
        int Ties=0;for(const auto& V:Before.Villages)Ties+=V.Ties.Num();
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString();
        Before.File=Dir/TEXT("Folk.bin");
        const bool Saved=Before.Save();
        FFolkMap After;After.File=Before.File;
        const bool Restored=Saved&&After.Restore();
        bool Leaders=Restored;
        for(int I=0;Restored&&I<Before.Villages.Num();I++)Leaders&=After.Villages[I].Leaders==Before.Villages[I].Leaders;
        TestTrue(TEXT("Save and restore ties"),Ties>0&&Restored&&Bytes(After)==Bytes(Before)&&After.Valid()&&Leaders);
        Before.Advance(2*Year);After.Advance(2*Year);
        TestTrue(TEXT("Restored timeline continues identically"),Restored&&Bytes(After)==Bytes(Before)&&After.Valid());
        TArray<uint8> File;
        FFileHelper::LoadFileToArray(File,*Before.File);
        const FString Old=Dir/TEXT("Folk6.bin");
        File[0]=0x36; // "FOL6" little-endian: 36 4c 4f 46
        FFileHelper::SaveArrayToFile(File,*Old);
        FFolkMap Stale;Stale.File=Old;
        const bool Refused=!Stale.Restore();
        Stale.Protected=true;
        const bool Kept=!Stale.Save();
        TArray<uint8> Now;FFileHelper::LoadFileToArray(Now,*Old);
        UE_LOG(LogTemp,Display,TEXT("Folk ties save ties=%d bytes=%d restored=%d leaders_rebuilt=%d old_file tag=FOL6 refused=%d protected_not_written=%d untouched=%d"),Ties,File.Num(),Restored,Leaders,Refused,Kept,Now==File);
        TestTrue(TEXT("An old FOL6 file is refused and left untouched"),Refused&&Kept&&Now==File);
        // Cost: best of three at 10,000, with ties and with the inert control for comparison.
        FFolkMap Control;
        Control.Found(P,TiesLab.Villages,TiesLab.Members,0,&NoTies);
        double Best=1e9,BestControl=1e9;
        int Living=0,TiesEnd=0;
        for(int Run=0;Run<3;Run++){
            FFolkMap Timed=Fresh;
            double T0=FPlatformTime::Seconds();
            Timed.Advance(Year);
            const double Ms=(FPlatformTime::Seconds()-T0)*1000./Year;
            Best=FMath::Min(Best,Ms);
            Living=Timed.Living();TiesEnd=0;for(const auto& V:Timed.Villages)TiesEnd+=V.Ties.Num();
            FFolkMap Plain=Control;
            T0=FPlatformTime::Seconds();
            Plain.Advance(Year);
            const double MsControl=(FPlatformTime::Seconds()-T0)*1000./Year;
            BestControl=FMath::Min(BestControl,MsControl);
            UE_LOG(LogTemp,Display,TEXT("Folk ties cost run=%d folk=%d ms_per_day=%.4f no_ties_ms_per_day=%.4f decisions=%lld/%lld lessons=%lld/%lld asks=%lld/%lld tie_moves=%lld tie_inserts=%lld"),Run+1,Living,Ms,MsControl,
                Timed.Stats.Decisions,Plain.Stats.Decisions,Timed.Stats.Lessons,Plain.Stats.Lessons,Timed.Stats.Asks,Plain.Stats.Asks,Timed.Stats.TieMoves,Timed.Stats.TieInserts);
            if(!Run){
                FString Each;
                for(int E=0;E<int(ETieEvent::Count);E++)Each+=FString::Printf(TEXT(" %d"),int(Timed.Stats.Happened[E]));
                UE_LOG(LogTemp,Display,TEXT("Folk ties cost events_per_kind (given refused taken lesson takenIn partnered born shared granary act):%s refreshes=%lld"),*Each,Timed.Stats.Refreshes);
            }
        }
        UE_LOG(LogTemp,Display,TEXT("Folk ties cost best_ms_per_day=%.4f no_ties_best=%.4f folk=%d sizeof_folk=%d budget=256 ties=%d ties_per_person=%.2f bytes_per_tie=%d bytes_per_person=%.1f"),
            Best,BestControl,Living,int(sizeof(FFolk)),TiesEnd,double(TiesEnd)/FMath::Max(1,Living),int(sizeof(FFolkTie)),double(TiesEnd)*sizeof(FFolkTie)/FMath::Max(1,Living));
        // What one tie move and one regard read cost on a lived map (diagnostic).
        {
            FFolkMap Bench=Lived;
            FRandomStream Pick(7);
            const int N=100000;
            double T0=FPlatformTime::Seconds();
            int64 Sink=0;
            for(int K=0;K<N;K++){
                auto& V=Bench.Villages[Pick.RandRange(0,Bench.Villages.Num()-1)];
                const int A=Pick.RandRange(0,V.Folk.Num()-1),B=Pick.RandRange(0,V.Folk.Num()-1);
                if(V.Folk[A].Alive()&&V.Folk[B].Alive())Sink+=Bench.Regard(V,V.Folk[A],V.Folk[B].Life.Id,B);
            }
            const double ReadNs=(FPlatformTime::Seconds()-T0)*1e9/N;
            T0=FPlatformTime::Seconds();
            for(int K=0;K<N;K++){
                auto& V=Bench.Villages[Pick.RandRange(0,Bench.Villages.Num()-1)];
                const int A=Pick.RandRange(0,V.Folk.Num()-1),B=Pick.RandRange(0,V.Folk.Num()-1);
                if(V.Folk[A].Alive()&&V.Folk[B].Alive())Bench.Tie(V,A,V.Folk[B].Life.Id,Pick.RandRange(-60,60),B);
            }
            const double MoveNs=(FPlatformTime::Seconds()-T0)*1e9/N;
            // The same moves again: now mostly updates of ties that exist.
            Pick.Reset();
            for(int K=0;K<N;K++){auto& V=Bench.Villages[Pick.RandRange(0,Bench.Villages.Num()-1)];const int A=Pick.RandRange(0,V.Folk.Num()-1),B=Pick.RandRange(0,V.Folk.Num()-1);if(V.Folk[A].Alive()&&V.Folk[B].Alive())Sink+=Bench.Regard(V,V.Folk[A],V.Folk[B].Life.Id,B);}
            T0=FPlatformTime::Seconds();
            for(int K=0;K<N;K++){
                auto& V=Bench.Villages[Pick.RandRange(0,Bench.Villages.Num()-1)];
                const int A=Pick.RandRange(0,V.Folk.Num()-1),B=Pick.RandRange(0,V.Folk.Num()-1);
                if(V.Folk[A].Alive()&&V.Folk[B].Alive())Bench.Tie(V,A,V.Folk[B].Life.Id,Pick.RandRange(-60,60),B);
            }
            const double UpdateNs=(FPlatformTime::Seconds()-T0)*1e9/N;
            UE_LOG(LogTemp,Display,TEXT("Folk ties cost regard_read_ns=%.0f tie_move_ns=%.0f repeat_move_ns=%.0f (random pairs on the lived map, includes picking) sink=%lld"),ReadNs,MoveNs,UpdateNs,Sink);
        }
        TestTrue(TEXT("The person record stays within 256 bytes"),sizeof(FFolk)<=256);
        TestTrue(TEXT("A day at 10,000 folk costs under the day budget (best of three)"),Best<FolkLaw.DayBudgetMs);
    }

    // The lab section and the chronicle: per salt; tuning 0-2 by default, held-out 3-6 only when named.
    FString Chronicles;
    FParse::Value(FCommandLine::Get(),TEXT("FolkChronicle="),Chronicles,false);
    if(!FParse::Param(FCommandLine::Get(),TEXT("FolkLab"))&&Chronicles.IsEmpty()){
        UE_LOG(LogTemp,Display,TEXT("Folk ties lab skipped: add -FolkLab to run it per salt, -FolkChronicle=<village|kindest|hardest> for a chronicle"));
        return true;
    }
    FString List=TEXT("0,1,2");
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabSalts="),List,false);
    int Years=TiesLab.CohortYears;
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabYears="),Years);
    TArray<FString> Salts;List.ParseIntoArray(Salts,TEXT(","));
    const auto& Data=FolkLabRules();
    const auto& NoInherit=FFolkRules::From(TEXT("SoulsLab/NoInherit"));
    if(!TestTrue(TEXT("Lab data folders load"),Data.Valid&&NoInherit.Valid))return false;
    UE_LOG(LogTemp,Display,TEXT("Folk ties lab data=%s salts=%s years=%d chronicle=%s"),*Data.Folder,*List,Years,*Chronicles);
    TArray<FTiesRun> Runs,Plain;Runs.SetNum(Salts.Num());Plain.SetNum(Salts.Num());
    TArray<FString> Wanted;Chronicles.ParseIntoArray(Wanted,TEXT("+"));
    for(int K=0;K<Salts.Num();K++){
        auto& R=Runs[K];
        R.Salt=FCString::Atoi(*Salts[K]);
        FFolkMap M;
        M.Found(P,TiesLab.Villages,TiesLab.Members,R.Salt,&Data);
        // Chronicles on the first salt only: the named villages, or the kindest and hardest by founders' mean good.
        TArray<FVillageBook> Books;
        if(K==0)for(const auto& Name:Wanted){
            FVillageBook C;
            if(Name==TEXT("kindest")||Name==TEXT("hardest")){
                double Best=0;
                for(int I=0;I<M.Villages.Num();I++){
                    double G=0;int N=0;
                    for(const auto& F:M.Villages[I].Folk)if(F.Alive()){G+=F.Soul[ESoulAxis::Good];N++;}
                    G/=FMath::Max(1,N);
                    if(C.Village<0||(Name==TEXT("kindest")?G>Best:G<Best)){Best=G;C.Village=I;}
                }
            }else C.Village=FCString::Atoi(*Name);
            if(M.Villages.IsValidIndex(C.Village))Books.Add(C);
        }
        // One chronicle per run: the first named; the others get their own runs of the same salt (same seed, same history).
        for(int B=1;B<Books.Num();B++){
            FFolkMap Again;
            Again.Found(P,TiesLab.Villages,TiesLab.Members,R.Salt,&Data);
            FTiesRun Ignored;
            RunLab(Again,Years*Again.DaysPerYear,Ignored,&Books[B]);
        }
        RunLab(M,Years*M.DaysPerYear,R,Books.IsEmpty()?nullptr:&Books[0]);
        for(const auto& C:Books){
            const FString Path=FPaths::ProjectSavedDir()/TEXT("Automation")/FString::Printf(TEXT("chronicle-salt%d-village%d.txt"),R.Salt,C.Village);
            const FString Head=FString::Printf(TEXT("Chronicle of village %d, salt %d, %d years (data %s). People are named, with their id.\n"),C.Village,R.Salt,Years,*Data.Folder);
            FFileHelper::SaveStringToFile(Head+C.Text,*Path);
            UE_LOG(LogTemp,Display,TEXT("Folk ties chronicle village=%d salt=%d lines=%d path=%s"),C.Village,R.Salt,C.Text.Len()?C.Text.Len()-C.Text.Replace(TEXT("\n"),TEXT("")).Len():0,*FPaths::ConvertRelativePathToFull(Path));
        }
        const FString Label=FString::Printf(TEXT("%s salt=%d"),R.Salt>=3?TEXT("heldout"):TEXT("tuning"),R.Salt);
        LogRun(Label,R);
        TestTrue(TEXT("Lab run stays valid"),M.Valid());
        // f: the inheritance share off, same salt.
        auto& Q=Plain[K];
        Q.Salt=R.Salt;
        FFolkMap Off;
        Off.Found(P,TiesLab.Villages,TiesLab.Members,R.Salt,&NoInherit);
        RunLab(Off,Years*Off.DaysPerYear,Q,nullptr);
        UE_LOG(LogTemp,Display,TEXT("Folk ties lab %s f_inheritance_share on: child_parent_standing_r=%.3f top_house_share=%.3f heir_standing_rank=%.3f; off (SoulsLab/NoInherit): child_parent_standing_r=%.3f top_house_share=%.3f heir_standing_rank=%.3f"),
            *Label,R.Heritable,R.TopHouse,R.HeirRank,Q.Heritable,Q.TopHouse,Q.HeirRank);
    }
    // Held-out and tuning totals, and g: the kindest against the hardest villages.
    for(int Group=0;Group<2;Group++){
        FTiesRun Sum;
        TArray<FTiesRun::FVillage> All;
        int N=0;double OffR=0,OnR=0,OffH=0,OnH=0,OnHeir=0,OffHeir=0;
        for(int K=0;K<Runs.Num();K++){
            const auto& R=Runs[K];
            if((R.Salt>=3)!=(Group==1))continue;
            N++;
            Sum.Days=R.Days;Sum.Living+=R.Living;Sum.Births+=R.Births;Sum.PersonYears+=R.PersonYears;Sum.MsPerDay+=R.MsPerDay;
            for(int D=0;D<int(EDeath::Count);D++)Sum.Deaths[D]+=R.Deaths[D];
            for(int C=0;C<5;C++){Sum.Asked[C][0]+=R.Asked[C][0];Sum.Asked[C][1]+=R.Asked[C][1];Sum.VictimBy[C]+=R.VictimBy[C];}
            Sum.HeirRank+=R.HeirRank;Sum.Heirs+=R.Heirs;
            Sum.Lessons+=R.Lessons;Sum.FromTop+=R.FromTop;Sum.Takes+=R.Takes;
            for(int T=0;T<3;T++){Sum.TakerLaw[T]+=R.TakerLaw[T];Sum.TakerGood[T]+=R.TakerGood[T];Sum.PeopleLaw[T]+=R.PeopleLaw[T];Sum.PeopleGood[T]+=R.PeopleGood[T];}
            Sum.VictimRank+=R.VictimRank;Sum.VictimFood+=R.VictimFood;Sum.TakerFood+=R.TakerFood;
            Sum.TiesPerPerson+=R.TiesPerPerson/1;Sum.BytesPerPerson+=R.BytesPerPerson;Sum.Inside+=R.Inside;Sum.TopPerson+=R.TopPerson;Sum.TopHouse+=R.TopHouse;
            Sum.Heritable+=R.Heritable;Sum.Pairs+=R.Pairs;Sum.Feuds+=R.Feuds;
            Sum.WithBelongings+=R.WithBelongings;Sum.Named+=R.Named;Sum.FoodDead+=R.FoodDead;Sum.FoodPassed+=R.FoodPassed;Sum.FoodOff+=R.FoodOff;
            Sum.ToolsDead+=R.ToolsDead;Sum.ToolsHeld+=R.ToolsHeld;Sum.ToolsLost+=R.ToolsLost;
            for(const auto& W:R.FirstWrongs)if(Sum.FirstWrongs.Num()<TiesLab.Sample)Sum.FirstWrongs.Add(FString::Printf(TEXT("salt %d %s"),R.Salt,*W));
            auto& S=Sum.Stats;const auto& O=R.Stats;
            S.Asks+=O.Asks;S.Gifts+=O.Gifts;S.Refusals+=O.Refusals;S.Takes+=O.Takes;S.Shares+=O.Shares;S.Keeps+=O.Keeps;S.Lessons+=O.Lessons;S.Courtships+=O.Courtships;
            S.TakenIn+=O.TakenIn;S.Bonds+=O.Bonds;S.Grudges+=O.Grudges;S.Inherited+=O.Inherited;S.ToGranary+=O.ToGranary;S.TieMoves+=O.TieMoves;S.TieInserts+=O.TieInserts;S.TieEvictions+=O.TieEvictions;
            All.Append(R.Villages);
            OnR+=R.Heritable;OffR+=Plain[K].Heritable;OnH+=R.TopHouse;OffH+=Plain[K].TopHouse;OnHeir+=R.HeirRank;OffHeir+=Plain[K].HeirRank;
        }
        if(!N)continue;
        Sum.HeirRank/=N;Sum.MsPerDay/=N;Sum.TiesPerPerson/=N;Sum.BytesPerPerson/=N;Sum.Inside/=N;Sum.TopPerson/=N;Sum.TopHouse/=N;Sum.Heritable/=N;
        const FString Label=Group?TEXT("heldout"):TEXT("tuning");
        LogRun(Label,Sum);
        UE_LOG(LogTemp,Display,TEXT("Folk ties lab %s f_inheritance_share mean child_parent_standing_r on=%.3f off=%.3f top_house_share on=%.3f off=%.3f heir_standing_rank on=%.3f off=%.3f"),*Label,OnR/N,OffR/N,OnH/N,OffH/N,OnHeir/N,OffHeir/N);
        All.Sort([](const FTiesRun::FVillage& A,const FTiesRun::FVillage& B){return A.Good>B.Good;});
        auto Ends=[&](int From,const TCHAR* Name){
            double G=0,T=0,Gr=0,F=0,Top=0,PY=0;
            for(int I=From;I<From+TiesLab.Ends&&I<All.Num();I++){const auto& V=All[I];G+=V.Good;T+=V.Takes;Gr+=V.Grudges;F+=V.Feuds;Top+=V.TopPerson;PY+=V.PersonYears;}
            UE_LOG(LogTemp,Display,TEXT("Folk ties lab %s g_%s villages=%d mean_good=%.0f takes_per_kpy=%.1f grudges_per_kpy=%.1f house_pairs_grudging_both_ways=%.1f top_person_share=%.3f"),
                *Label,Name,TiesLab.Ends,G/TiesLab.Ends,T*1000./FMath::Max(1.,PY),Gr*1000./FMath::Max(1.,PY),F/TiesLab.Ends,Top/TiesLab.Ends);
        };
        if(All.Num()>=2*TiesLab.Ends){Ends(0,TEXT("kindest"));Ends(All.Num()-TiesLab.Ends,TEXT("hardest"));}
    }
    return true;
}
}
#endif
