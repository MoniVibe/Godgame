#include "Folk.h"
#include "FolkLab.h"
#include "Genesis.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Serialization/MemoryWriter.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"

// Heredity gate (Godgame.Genesis.FolkHeredity) and its lab section behind -FolkLab.
namespace Biosphere
{
namespace
{
// Lab setup numbers, test-only.
struct FHeredityLabLaw
{
    double ColdShiftC=10;   // the cold habitat: every village's climate this much colder than founded
    int CohortYears=5;      // resemblance and kinds cohorts
    int SelectionYears=60;  // cold against mild, long enough for several generations
    int KindYears=30;       // the lab's kinds cohort, long enough for lifespans to show past the founders' ages
    int MendelSamples=4000; // children per dominance gene through the birth function
    double MendelLow=.22,MendelHigh=.28; // ~4.4 standard deviations of a 1-in-4 share at 4000
};
inline constexpr FHeredityLabLaw HeredityLab{};
TArray<uint8> Bytes(FFolkMap& Map){TArray<uint8> Out;FMemoryWriter W(Out);Map.Write(W);return Out;}
double Pearson(const TArray<double>& X,const TArray<double>& Y)
{
    const int N=X.Num();
    if(N<3)return 0;
    double MX=0,MY=0;
    for(int I=0;I<N;I++){MX+=X[I];MY+=Y[I];}
    MX/=N;MY/=N;
    double SXY=0,SXX=0,SYY=0;
    for(int I=0;I<N;I++){SXY+=(X[I]-MX)*(Y[I]-MY);SXX+=(X[I]-MX)*(X[I]-MX);SYY+=(Y[I]-MY)*(Y[I]-MY);}
    return SXX>0&&SYY>0?SXY/FMath::Sqrt(SXX*SYY):0;
}
int TraitFor(const FFolkHeredity& H,EFolkScale Rule){const uint32 B=H.Rules[int(Rule)];return B?int(FMath::CountTrailingZeros(B)):INDEX_NONE;}
// A trait every gene of which blends.
int BlendTrait(const FFolkHeredity& H)
{
    for(int T=0;T<H.Traits.Num();T++){
        bool All=true;
        for(const auto& G:H.Genes)All&=!G.Weight[T]||G.Dominance==EGeneDominance::Blend;
        if(All)return T;
    }
    return INDEX_NONE;
}
// Everyone a village knows by id: the living and the ledger.
struct FRecord {int32 Mother=0,Father=0,House=0;uint8 Kind=0;bool Founder()const{return !Mother&&!Father;}};
TMap<int32,FRecord> Book(const FSettlement& V)
{
    TMap<int32,FRecord> Out;
    for(const auto& F:V.Folk)if(F.Alive())Out.Add(F.Life.Id,{F.Life.Parent,F.Father,F.House,F.Kind});
    for(const auto& D:V.Dead)Out.Add(D.Id,{D.Mother,D.Father,D.House,D.Kind});
    return Out;
}
void Ancestry(const TMap<int32,FRecord>& B,int32 Id,int32 (&Out)[FFolkCaps::Lineage])
{
    for(auto& V:Out)V=0;
    Out[0]=Id;
    if(const auto* R=B.Find(Id)){Out[1]=R->Mother;Out[2]=R->Father;}
    for(int P=0;P<2;P++)if(const auto* R=Out[1+P]?B.Find(Out[1+P]):nullptr){Out[3+P*2]=R->Mother;Out[4+P*2]=R->Father;}
}
bool Related(const FFolkHeredity& H,const TMap<int32,FRecord>& B,int32 A,int32 C)
{
    const int Bar=FMath::Max(H.Kinds[B[A].Kind].KinBar,H.Kinds[B[C].Kind].KinBar);
    if(!Bar)return false;
    const int Span=Bar>=2?FFolkCaps::Lineage:3;
    int32 X[FFolkCaps::Lineage],Y[FFolkCaps::Lineage];
    Ancestry(B,A,X);Ancestry(B,C,Y);
    for(int I=0;I<Span;I++)if(X[I])for(int J=0;J<Span;J++)if(X[I]==Y[J])return true;
    return false;
}
// e. Houses trace to a founder through parents and the ledger; houseFrom holds; no partnership breaks the bar.
struct FHouseAudit {int Living=0,Steps=0,BadStep=0,BadTrace=0,Pairs=0,KinBroken=0,Houses=0,Sampled=0,KinDisagrees=0,Barred=0;};
FHouseAudit AuditHouses(const FFolkMap& M,FRandomStream& Sample)
{
    const auto& H=M.Catalogue().Heredity;
    FHouseAudit A;
    for(const auto& V:M.Villages){
        const auto B=Book(V);
        TSet<int32> Houses;
        for(int I=0;I<V.Folk.Num();I++){
            const auto& F=V.Folk[I];
            if(!F.Alive())continue;
            A.Living++;Houses.Add(F.House);
            int32 Cur=F.Life.Id;
            bool Ok=false;
            for(int Guard=0;Guard<256;Guard++){
                const FRecord& R=B[Cur];
                if(R.Founder()){
                    const FRecord* Head=B.Find(R.House);
                    Ok=Head&&Head->Founder()&&Head->House==R.House&&R.House==F.House;
                    break;
                }
                const int32 Up=H.Kinds[R.Kind].House==EFolkLine::Father?R.Father:R.Mother;
                const FRecord* P=B.Find(Up);
                if(!P)break;
                A.Steps++;A.BadStep+=P->House!=R.House;
                Cur=Up;
            }
            A.BadTrace+=!Ok;
            if(V.Folk.IsValidIndex(F.Partner)&&V.Folk[F.Partner].Partner==I&&I<F.Partner){
                A.Pairs++;A.KinBroken+=Related(H,B,F.Life.Id,V.Folk[F.Partner].Life.Id);
            }
        }
        A.Houses+=Houses.Num();
        // The production bar (slots and ledger) against this full lookup, on sampled pairs.
        for(int K=0;K<400&&V.Living>1;K++){
            const int X=Sample.RandRange(0,V.Folk.Num()-1),Y=Sample.RandRange(0,V.Folk.Num()-1);
            if(X==Y||!V.Folk[X].Alive()||!V.Folk[Y].Alive())continue;
            const bool Want=Related(H,B,V.Folk[X].Life.Id,V.Folk[Y].Life.Id);
            A.Sampled++;A.Barred+=Want;A.KinDisagrees+=Want!=M.Kin(V,V.Folk[X],V.Folk[Y]);
        }
    }
    return A;
}
// b. Child against mid-parent for one trait, through the Born hook.
struct FResemblance {TArray<double> Child,Mid;};
void Watch(FFolkMap& M,FResemblance& R,int Trait)
{
    M.Born=[&M,&R,Trait](const FSettlement& V,int Slot){
        const auto& C=V.Folk[Slot];
        if(!V.Folk.IsValidIndex(C.Mother)||!V.Folk.IsValidIndex(C.Sire))return;
        const double Child=M.Trait(C,Trait),Mid=.5*(M.Trait(V.Folk[C.Mother],Trait)+M.Trait(V.Folk[C.Sire],Trait));
        M.Later(V,[&R,Child,Mid]{R.Child.Add(Child);R.Mid.Add(Mid);}); // tallied in the ordered part: villages live at the same time
    };
}
// d. Lives by kind.
struct FKindLives
{
    double PersonYears[FFolkCaps::Kinds]{},AgeYearsAtDeath[FFolkCaps::Kinds]{},AdultYearsAtDeath[FFolkCaps::Kinds]{};
    int Deaths[FFolkCaps::Kinds]{},AgeDeaths[FFolkCaps::Kinds]{},AdultDeaths[FFolkCaps::Kinds]{},Founded[FFolkCaps::Kinds]{},Living[FFolkCaps::Kinds]{};
    int Births[FFolkCaps::Kinds][FFolkCaps::Kinds]{}; // by mother and father kind
    int Couples[FFolkCaps::Kinds][FFolkCaps::Kinds]{}; // partnered at founding, by woman and man kind
    int ChildKindWrong=0,CopiesExact=0,CopiesMutated=0,CopiesForeign=0,NoFather=0,MixedBirths=0;
    double Yield[FFolkCaps::Kinds]{},Ration[FFolkCaps::Kinds]{},AgeRisk[FFolkCaps::Kinds]{};
};
bool FromParent(const FFolkHeredity& H,int G,int Copy,const FFolk& P,bool& Mutated)
{
    const int Step=G<H.Genes.Num()?H.Genes[G].Step:0;
    Mutated=false;
    if(Copy==P.Genes[G][0]||Copy==P.Genes[G][1])return true;
    Mutated=FMath::Abs(Copy-P.Genes[G][0])<=Step||FMath::Abs(Copy-P.Genes[G][1])<=Step;
    return Mutated;
}
void KindsCohort(FFolkMap& M,int Days,FKindLives& K)
{
    const auto& H=M.Catalogue().Heredity;
    const int Mixed=H.Kind(TEXT("mixed")),Folk=H.Kind(TEXT("folk")),Stout=H.Kind(TEXT("stout"));
    for(const auto& V:M.Villages)for(int I=0;I<V.Folk.Num();I++){
        const auto& F=V.Folk[I];
        if(!F.Alive())continue;
        K.Founded[F.Kind]++;
        if(F.Sex&&V.Folk.IsValidIndex(F.Partner))K.Couples[F.Kind][V.Folk[F.Partner].Kind]++;
    }
    M.Born=[&](const FSettlement& V,int Slot){
        const auto& C=V.Folk[Slot];
        const auto& Mo=V.Folk[C.Mother];
        if(!V.Folk.IsValidIndex(C.Sire)){M.Later(V,[&K]{K.NoFather++;});return;}
        const auto& Fa=V.Folk[C.Sire];
        const int MoKind=Mo.Kind,FaKind=Fa.Kind;
        const bool Pair=(Mo.Kind==Folk&&Fa.Kind==Stout)||(Mo.Kind==Stout&&Fa.Kind==Folk);
        int Foreign=0,Exact=0,Mutated_=0;
        if(Pair)for(int G=0;G<H.Genes.Num();G++)for(int Copy=0;Copy<2;Copy++){
            bool Mutated=false;
            const bool Ok=FromParent(H,G,C.Genes[G][Copy],Copy?Fa:Mo,Mutated);
            Foreign+=!Ok;Exact+=Ok&&!Mutated;Mutated_+=Ok&&Mutated;
        }
        const bool Wrong=C.Kind!=Mixed;
        M.Later(V,[&K,MoKind,FaKind,Pair,Wrong,Foreign,Exact,Mutated_]{ // tallied in the ordered part
            K.Births[MoKind][FaKind]++;
            if(!Pair)return;
            K.MixedBirths++;K.ChildKindWrong+=Wrong;
            K.CopiesForeign+=Foreign;K.CopiesExact+=Exact;K.CopiesMutated+=Mutated_;
        });
    };
    M.Dying=[&](const FSettlement& V,int Slot,EDeath Cause){
        const auto& F=V.Folk[Slot];
        const int Kind=F.Kind;
        const double Years=double(M.Age(F))/M.DaysPerYear;
        M.Later(V,[&K,Kind,Years,Cause]{ // tallied in the ordered part
            K.Deaths[Kind]++;
            if(Years>=FolkLaw.AdultYears){K.AdultDeaths[Kind]++;K.AdultYearsAtDeath[Kind]+=Years;}
            if(Cause==EDeath::Wear){K.AgeDeaths[Kind]++;K.AgeYearsAtDeath[Kind]+=Years;}
        });
    };
    while(M.Day<Days){
        M.Advance(M.Day+1);
        for(const auto& V:M.Villages)for(const auto& F:V.Folk)if(F.Alive())K.PersonYears[F.Kind]+=1./M.DaysPerYear;
    }
    M.Born=nullptr;M.Dying=nullptr;
    for(const auto& V:M.Villages)for(const auto& F:V.Folk)if(F.Alive())K.Living[F.Kind]++;
    auto Mean=[&](EFolkScale R,int Kind){return M.Stats.Ran[int(R)][Kind]?M.Stats.Rule[int(R)][Kind]/M.Stats.Ran[int(R)][Kind]:0.;};
    for(int Kind=0;Kind<H.Kinds.Num();Kind++){K.Yield[Kind]=Mean(EFolkScale::Yield,Kind);K.Ration[Kind]=Mean(EFolkScale::Rations,Kind);K.AgeRisk[Kind]=Mean(EFolkScale::Ageing,Kind)*M.DaysPerYear*1000;}
}
void LogKinds(const FString& Label,const FFolkHeredity& H,const FKindLives& K)
{
    for(int Kind=0;Kind<H.Kinds.Num();Kind++){
        const double KPY=FMath::Max(1e-9,K.PersonYears[Kind]/1000.);
        UE_LOG(LogTemp,Display,TEXT("Folk heredity %s kind=%s founded=%d living=%d person_years=%.0f deaths_per_kpy=%.2f wear_deaths_per_kpy=%.2f wear_deaths=%d mean_age_at_wear_death=%.1f adult_deaths=%d mean_age_at_adult_death=%.1f yield_factor=%.4f ration=%.4f wear_chance_per_kpy=%.3f"),
            *Label,*H.Kinds[Kind].Id,K.Founded[Kind],K.Living[Kind],K.PersonYears[Kind],K.Deaths[Kind]/KPY,K.AgeDeaths[Kind]/KPY,K.AgeDeaths[Kind],
            K.AgeDeaths[Kind]?K.AgeYearsAtDeath[Kind]/K.AgeDeaths[Kind]:0.,K.AdultDeaths[Kind],K.AdultDeaths[Kind]?K.AdultYearsAtDeath[Kind]/K.AdultDeaths[Kind]:0.,K.Yield[Kind],K.Ration[Kind],K.AgeRisk[Kind]);
    }
    for(int A=0;A<H.Kinds.Num();A++)for(int B=0;B<H.Kinds.Num();B++)if(K.Births[A][B]||K.Couples[A][B])
        UE_LOG(LogTemp,Display,TEXT("Folk heredity %s pair mother=%s father=%s founding_couples=%d births=%d chance=%.2f"),*Label,*H.Kinds[A].Id,*H.Kinds[B].Id,K.Couples[A][B],K.Births[A][B],H.Chance[A][B]);
    UE_LOG(LogTemp,Display,TEXT("Folk heredity %s fertile_pair_births=%d child_kind_wrong=%d copies_exact=%d copies_mutated=%d copies_foreign=%d births_without_father=%d"),
        *Label,K.MixedBirths,K.ChildKindWrong,K.CopiesExact,K.CopiesMutated,K.CopiesForeign,K.NoFather);
}
// c. Mean of every trait among the living, and the mean generation.
struct FPool {double Trait[FFolkCaps::Traits]{};int Living=0;};
FPool Means(const FFolkMap& M)
{
    FPool P;
    const int N=M.Catalogue().Heredity.Traits.Num();
    for(const auto& V:M.Villages)for(const auto& F:V.Folk)if(F.Alive()){P.Living++;for(int T=0;T<N;T++)P.Trait[T]+=M.Trait(F,T);}
    for(int T=0;T<N;T++)P.Trait[T]/=FMath::Max(1,P.Living);
    return P;
}
struct FSelection {FPool Start,Cold,Mild;double ColdGen=0,MildGen=0;int ColdMaxGen=0,MildMaxGen=0,ColdExposure=0,MildExposure=0,ColdStarved=0,MildStarved=0;double ColdPY=0,MildPY=0;};
void Generations(FFolkMap& M,int Days,double& MeanGen,int& MaxGen,int& Exposure,int& Starved,double& PY)
{
    TMap<int32,uint8> Gen;
    for(const auto& V:M.Villages)for(const auto& F:V.Folk)if(F.Alive())Gen.Add(F.Life.Id,F.Life.Parent||F.Father?1:0);
    M.Born=[&](const FSettlement& V,int Slot){
        const auto& C=V.Folk[Slot];
        M.Later(V,[&Gen,Parent=C.Life.Parent,Father=C.Father,Id=C.Life.Id]{ // in the ordered part: parents are always older
            const uint8* A=Gen.Find(Parent);const uint8* B=Gen.Find(Father);
            Gen.Add(Id,uint8(FMath::Min(255,1+FMath::Max(A?*A:0,B?*B:0))));
        });
    };
    while(M.Day<Days){
        M.Advance(FMath::Min(Days,M.Day+M.DaysPerYear));
        PY+=M.Living(); // living at each year end, one person-year each
    }
    M.Born=nullptr;
    double Sum=0;int N=0;MaxGen=0;
    for(const auto& V:M.Villages){
        Exposure+=V.Deaths[int(EDeath::Exposure)];Starved+=V.Deaths[int(EDeath::Starved)];
        for(const auto& F:V.Folk)if(F.Alive()){const int G=Gen.FindRef(F.Life.Id);Sum+=G;N++;MaxGen=FMath::Max(MaxGen,G);}
    }
    MeanGen=Sum/FMath::Max(1,N);
}
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFolkHeredityCheck,"Godgame.Genesis.FolkHeredity",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FFolkHeredityCheck::RunTest(const FString& Params)
{
    using namespace Biosphere;
    const auto& Rules=FFolkRules::Shared();
    if(!TestTrue(TEXT("Folk rules with genes and kinds load"),Rules.Valid))return false;
    const auto& H=Rules.Heredity;
    UE_LOG(LogTemp,Display,TEXT("Folk heredity catalogue traits=%d genes=%d kinds=%d sizeof_folk=%d sizeof_death=%d"),H.Traits.Num(),H.Genes.Num(),H.Kinds.Num(),int(sizeof(FFolk)),int(sizeof(FFolkDeath)));
    // j. Bad data fails with the file, the row and the field. The loader logs that failure as an error, as it should.
    {
        AddExpectedMessage(TEXT("Folk rules unavailable from SoulsLab/Bad"),ELogVerbosity::Error,EAutomationExpectedMessageFlags::Contains,1,false);
        const auto& Bad=FFolkRules::From(TEXT("SoulsLab/Bad"));
        UE_LOG(LogTemp,Display,TEXT("Folk heredity bad_folder valid=%d error=\"%s\""),Bad.Valid,*Bad.Error);
        TestTrue(TEXT("A malformed variant folder fails with its message"),!Bad.Valid&&Bad.Error==TEXT("folk-kinds.json: folk+orc: b: unknown kind orc"));
        FString Genes,Kinds,Error;
        const FString Seed=FPaths::ProjectContentDir()/TEXT("Seed/Souls/");
        if(!TestTrue(TEXT("Gene and kind files read"),FFileHelper::LoadFileToString(Genes,*(Seed+TEXT("folk-genes.json")))&&FFileHelper::LoadFileToString(Kinds,*(Seed+TEXT("folk-kinds.json")))))return false;
        struct FCase {const TCHAR* From;const TCHAR* To;bool InKinds;const TCHAR* Expect;};
        const FCase Cases[]={
            {TEXT("\"frost\": { \"mean\": 115, \"spread\": 40 }"),TEXT("\"frosty\": { \"mean\": 115, \"spread\": 40 }"),true,TEXT("folk-kinds.json: folk: genes.frosty: unknown gene")},
            {TEXT("\"strength\": 1.0, \"appetite\": 0.5"),TEXT("\"strengthh\": 1.0, \"appetite\": 0.5"),false,TEXT("folk-genes.json: brawn: weights.strengthh: unknown trait")},
            {TEXT("\"min\": 0.45, \"max\": 1.6, \"scales\": \"yield\""),TEXT("\"min\": 1.6, \"max\": 0.45, \"scales\": \"yield\""),false,TEXT("folk-genes.json: strength: min/max:")},
            {TEXT("\"scales\": \"yield\""),TEXT("\"scales\": \"yields\""),false,TEXT("folk-genes.json: strength: scales: unknown rule yields")},
            {TEXT("\"pairs\": []"),TEXT("\"pairs\": [ { \"a\": \"folk\", \"b\": \"elf\", \"chance\": 1, \"child\": \"folk\" } ]"),true,TEXT("folk-kinds.json: folk+elf: b: unknown kind elf")},
            {TEXT("\"houseFrom\": \"father\""),TEXT("\"houseFrom\": \"uncle\""),true,TEXT("folk-kinds.json: folk: houseFrom:")},
        };
        int Right=0;
        for(const auto& C:Cases){
            FFolkHeredity Probe;
            const FString G=C.InKinds?Genes:Genes.Replace(C.From,C.To),K=C.InKinds?Kinds.Replace(C.From,C.To):Kinds;
            const bool Loaded=Probe.Parse(G,K,Error);
            const bool Ok=!Loaded&&Error.StartsWith(C.Expect);
            Right+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk heredity bad_data expect=\"%s\" got=\"%s\" ok=%d"),C.Expect,Loaded?TEXT("loaded"):*Error,Ok);
        }
        TestEqual(TEXT("Every malformed row fails with its file, row and field"),Right,int(UE_ARRAY_COUNT(Cases)));
    }
    const auto& Lab=FFolkRules::From(TEXT("SoulsLab"));
    if(!TestTrue(TEXT("Lab kinds folder loads"),Lab.Valid&&Lab.Heredity.Kinds.Num()==4))return false;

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
    const int Villages=40,Members=250;
    FFolkMap Fresh;
    if(!TestTrue(TEXT("Haven founds folk with genes"),Fresh.Found(P,Villages,Members)>0&&Fresh.Valid()))return false;
    const int Year=Fresh.DaysPerYear;

    // a. Mendel through the birth function: two parents who each carry one hidden copy.
    {
        int Genes=0,Within=0,Foreign=0;
        for(int G=0;G<H.Genes.Num();G++){
            const auto Dom=H.Genes[G].Dominance;
            if(Dom==EGeneDominance::Blend)continue;
            const uint8 Shown=Dom==EGeneDominance::Low?64:192,Hidden=Dom==EGeneDominance::Low?192:64;
            FFolk Mother,Father;
            for(auto& Pair:Mother.Genes){Pair[0]=Pair[1]=128;}
            for(auto& Pair:Father.Genes){Pair[0]=Pair[1]=128;}
            Mother.Genes[G][0]=Shown;Mother.Genes[G][1]=Hidden;Father.Genes[G][0]=Hidden;Father.Genes[G][1]=Shown;
            H.Express(Mother);H.Express(Father);
            const bool Carriers=H.Expressed(Mother,G)==Shown&&H.Expressed(Father,G)==Shown;
            int Show=0;
            for(int K=0;K<HeredityLab.MendelSamples;K++){
                FRandomStream Draw(int32(FolkMix(0x4d454e44u^uint32(G*1000003+K)*0x9e3779b9u)));
                FFolk Child;
                Fresh.Conceive(Mother,Father,1,2,Child,Draw);
                const int E=H.Expressed(Child,G);
                Show+=Dom==EGeneDominance::Low?E>128:E<128;
                bool Mutated=false;
                Foreign+=!FromParent(H,G,Child.Genes[G][0],Mother,Mutated)||!FromParent(H,G,Child.Genes[G][1],Father,Mutated);
            }
            const double Share=double(Show)/HeredityLab.MendelSamples;
            Genes++;Within+=Carriers&&Share>=HeredityLab.MendelLow&&Share<=HeredityLab.MendelHigh;
            UE_LOG(LogTemp,Display,TEXT("Folk heredity mendel gene=%s dominance=%s carriers_show=%d children=%d hidden_shown=%d share=%.4f bounds=%.2f..%.2f"),
                *H.Genes[G].Id,Dom==EGeneDominance::Low?TEXT("low"):TEXT("high"),Carriers,HeredityLab.MendelSamples,Show,Share,HeredityLab.MendelLow,HeredityLab.MendelHigh);
        }
        TestTrue(TEXT("Hidden copies show about one child in four"),Genes>0&&Within==Genes&&!Foreign);
        // The same in a living cohort: every founder carries the low-wins gene as one shown and one hidden copy.
        int Low=INDEX_NONE;
        for(int G=0;G<H.Genes.Num()&&Low<0;G++)if(H.Genes[G].Dominance==EGeneDominance::Low)Low=G;
        if(Low>=0){
            FFolkMap Carried=Fresh;
            for(auto& V:Carried.Villages)for(auto& F:V.Folk)if(F.Alive()){F.Genes[Low][0]=64;F.Genes[Low][1]=192;H.Express(F);}
            int Children=0,Hidden=0;
            auto Carrier=[&](const FFolk& F){return FMath::Min(F.Genes[Low][0],F.Genes[Low][1])<=96&&FMath::Max(F.Genes[Low][0],F.Genes[Low][1])>=160;};
            Carried.Born=[&](const FSettlement& V,int Slot){
                const auto& C=V.Folk[Slot];
                if(!V.Folk.IsValidIndex(C.Sire)||!Carrier(V.Folk[C.Mother])||!Carrier(V.Folk[C.Sire]))return;
                const bool Shown=H.Expressed(C,Low)>128;
                Carried.Later(V,[&Children,&Hidden,Shown]{Children++;Hidden+=Shown;});
            };
            Carried.Advance(2*Year);
            Carried.Born=nullptr;
            const double Share=double(Hidden)/FMath::Max(1,Children);
            UE_LOG(LogTemp,Display,TEXT("Folk heredity mendel_cohort gene=%s years=2 children_of_two_carriers=%d hidden_shown=%d share=%.4f bounds=0.20..0.30"),*H.Genes[Low].Id,Children,Hidden,Share);
            TestTrue(TEXT("A living cohort of carriers shows the hidden copy about one time in four"),Children>=300&&Share>=.2&&Share<=.3&&Carried.Valid());
        }
    }
    // b. Children resemble their parents in a blend trait.
    const int Blend=BlendTrait(H);
    if(!TestTrue(TEXT("A trait of blending genes exists"),Blend>=0))return false;
    FFolkMap Lived=Fresh;
    {
        FResemblance R;
        Watch(Lived,R,Blend);
        Lived.Advance(HeredityLab.CohortYears*Year);
        Lived.Born=nullptr;
        const double Corr=Pearson(R.Child,R.Mid);
        UE_LOG(LogTemp,Display,TEXT("Folk heredity resemblance salt=0 trait=%s years=%d children=%d correlation_child_midparent=%.3f"),*H.Traits[Blend].Id,HeredityLab.CohortYears,R.Child.Num(),Corr);
        TestTrue(TEXT("Children resemble the mean of their parents"),R.Child.Num()>500&&Corr>.3&&Lived.Valid());
    }
    // e. Houses on the production cohort.
    {
        FRandomStream Sample(91);
        const auto A=AuditHouses(Lived,Sample);
        int64 Dead=0;for(const auto& V:Lived.Villages)Dead+=V.Dead.Num();
        UE_LOG(LogTemp,Display,TEXT("Folk heredity houses cohort=production years=%d living=%d houses=%d steps=%d bad_steps=%d bad_traces=%d partnerships=%d kin_broken=%d sampled_pairs=%d barred=%d production_bar_disagrees=%d ledger=%lld ledger_bytes_per_death_memory=%d disk=%d ledger_bytes_per_year=%.0f"),
            HeredityLab.CohortYears,A.Living,A.Houses,A.Steps,A.BadStep,A.BadTrace,A.Pairs,A.KinBroken,A.Sampled,A.Barred,A.KinDisagrees,Dead,int(sizeof(FFolkDeath)),26,
            double(Dead)*26/HeredityLab.CohortYears);
        TestTrue(TEXT("Every house traces to a founder; houseFrom holds; no partnership breaks the kin bar"),A.Living>0&&A.Steps>0&&!A.BadStep&&!A.BadTrace&&A.Pairs>0&&!A.KinBroken&&!A.KinDisagrees);
        // The bar itself, on a copy: half-siblings are barred; cousins only under a bar of 2.
        FFolkMap Copy=Fresh;
        Copy.Found(P,Villages,Members,0,&Lab);
        auto& V=Copy.Villages[0];
        int X=INDEX_NONE,Y=INDEX_NONE;
        for(int I=0;I<V.Folk.Num();I++)if(V.Folk[I].Alive()&&!V.Folk[I].Life.Parent&&!V.Folk[I].Father){if(X<0)X=I;else if(Y<0&&V.Folk[I].Partner!=X){Y=I;break;}}
        if(TestTrue(TEXT("Two unrelated founders"),X>=0&&Y>=0)){
            auto& A1=V.Folk[X];auto& B1=V.Folk[Y];
            const int Folk=Lab.Heredity.Kind(TEXT("folk")),Stout=Lab.Heredity.Kind(TEXT("stout"));
            A1.Kind=B1.Kind=uint8(Folk);
            const bool Apart=!Copy.Kin(V,A1,B1);
            // Cousins: their parents (in the ledger) share a mother.
            const int32 G=Copy.Next+10,M1=Copy.Next+11,F2=Copy.Next+12;
            V.Dead.Add({G,0,0,G,-2000,-10,uint8(Folk),uint8(EDeath::Wear)});
            V.Dead.Add({M1,G,0,G,-1500,-5,uint8(Folk),uint8(EDeath::Wear)});
            V.Dead.Add({F2,G,0,G,-1500,-5,uint8(Folk),uint8(EDeath::Wear)});
            A1.Life.Parent=M1;A1.Mother=-1;B1.Father=F2;B1.Sire=-1;
            const bool Cousins2=Copy.Kin(V,A1,B1);
            A1.Kind=B1.Kind=uint8(Stout); // stout: kinBar 1
            const bool Cousins1=Copy.Kin(V,A1,B1);
            B1.Father=0;B1.Life.Parent=M1;
            const bool Siblings1=Copy.Kin(V,A1,B1);
            UE_LOG(LogTemp,Display,TEXT("Folk heredity kin_bar unrelated=%d cousins_bar2=%d cousins_bar1=%d half_siblings_bar1=%d"),!Apart,Cousins2,Cousins1,Siblings1);
            TestTrue(TEXT("The kin bar bars cousins at 2, not at 1, and half-siblings at 1"),Apart&&Cousins2&&!Cousins1&&Siblings1);
        }
    }
    // d. Kinds from the lab folder: lives follow the genes; the infertile pair has no children; the fertile
    // pair's children are the pair's kind with one copy of every gene from each parent.
    {
        FFolkMap Kinds;
        Kinds.Found(P,Villages,Members,0,&Lab);
        FKindLives K;
        KindsCohort(Kinds,HeredityLab.CohortYears*Year,K);
        const auto& LH=Lab.Heredity;
        LogKinds(TEXT("kinds salt=0"),LH,K);
        const int Folk=LH.Kind(TEXT("folk")),Stout=LH.Kind(TEXT("stout")),Fey=LH.Kind(TEXT("fey"));
        auto AgeRate=[&](int Kind){return K.AgeDeaths[Kind]/FMath::Max(1e-9,K.PersonYears[Kind]/1000.);};
        TestTrue(TEXT("Stout yield more and eat more than folk, fey less"),K.Yield[Stout]>K.Yield[Folk]&&K.Yield[Folk]>K.Yield[Fey]&&K.Ration[Stout]>K.Ration[Folk]&&K.Ration[Folk]>K.Ration[Fey]);
        TestTrue(TEXT("Stout die of wear sooner than folk, fey later"),AgeRate(Stout)>AgeRate(Folk)&&AgeRate(Folk)>AgeRate(Fey)&&K.AgeRisk[Stout]>K.AgeRisk[Folk]&&K.AgeRisk[Folk]>K.AgeRisk[Fey]);
        TestTrue(TEXT("The infertile pair has no children though such couples exist"),K.Couples[Stout][Fey]+K.Couples[Fey][Stout]>0&&!K.Births[Stout][Fey]&&!K.Births[Fey][Stout]);
        TestTrue(TEXT("The fertile pair's children are mixed with one copy of every gene from each parent"),K.MixedBirths>0&&!K.ChildKindWrong&&!K.CopiesForeign);
        FRandomStream Sample(92);
        const auto A=AuditHouses(Kinds,Sample);
        UE_LOG(LogTemp,Display,TEXT("Folk heredity houses cohort=kinds living=%d houses=%d steps=%d bad_steps=%d bad_traces=%d partnerships=%d kin_broken=%d sampled_pairs=%d production_bar_disagrees=%d"),
            A.Living,A.Houses,A.Steps,A.BadStep,A.BadTrace,A.Pairs,A.KinBroken,A.Sampled,A.KinDisagrees);
        TestTrue(TEXT("Houses hold with mixed kinds and both houseFrom rules"),A.Steps>0&&!A.BadStep&&!A.BadTrace&&!A.KinBroken&&!A.KinDisagrees&&Kinds.Valid());
    }
    // f. No dead trait: each trait's genes forced low against forced high moves the rule the trait feeds.
    {
        const int Sign[int(EFolkScale::Count)]={+1,-1,+1,-1,+1,+1,+1,-1,+1,+1,+1}; // the rule's recorded value rises (+) or falls (-) with the trait
        const TCHAR* RuleNames[]={TEXT("yield_factor"),TEXT("tiredness_per_work_day"),TEXT("ration"),TEXT("injury_chance"),TEXT("wear_chance"),TEXT("conceive_chance"),TEXT("handling_per_study"),TEXT("days_per_product"),TEXT("find_chance"),
            TEXT("esteem_factor"),TEXT("memory_lasts_days")};
        static_assert(UE_ARRAY_COUNT(RuleNames)==int(EFolkScale::Count));
        int Moved=0;
        for(int T=0;T<H.Traits.Num();T++){
            const int Rule=int(H.Traits[T].Rule);
            double Value[2]{};int64 Runs[2]{};int Births[2]{},Deaths[2]{};
            for(int High=0;High<2;High++){
                FFolkMap Forced=Fresh;
                for(auto& V:Forced.Villages)for(auto& F:V.Folk)if(F.Alive()){
                    for(int G=0;G<H.Genes.Num();G++)if(const int W=H.Genes[G].Weight[T])F.Genes[G][0]=F.Genes[G][1]=(W>0)==(High==1)?255:0;
                    H.Express(F);
                }
                Forced.Advance(Year);
                for(int Kind=0;Kind<FFolkCaps::Kinds;Kind++){Value[High]+=Forced.Stats.Rule[Rule][Kind];Runs[High]+=Forced.Stats.Ran[Rule][Kind];}
                Value[High]/=FMath::Max<int64>(1,Runs[High]);
                for(const auto& V:Forced.Villages){Births[High]+=V.Births;for(int D:V.Deaths)Deaths[High]+=D;}
            }
            // A rule a check row now carries (intent and attempt: the making check reads Finesse and Wits for the work's yield)
            // keeps its trait through the check, never also through the scale; the FolkRolls gate proves the check moves with the stat.
            const bool ByCheck=Rule==int(EFolkScale::Making)&&Rules.Checks.Find(ECheckUse::Make);
            const bool Ok=ByCheck||(Runs[0]>0&&Runs[1]>0&&(Value[1]-Value[0])*Sign[Rule]>0);
            Moved+=Ok;
            UE_LOG(LogTemp,Display,TEXT("Folk heredity trait=%s rule=%s low=%.6g high=%.6g runs_low=%lld runs_high=%lld births_low=%d births_high=%d deaths_low=%d deaths_high=%d moves=%d"),
                *H.Traits[T].Id,RuleNames[Rule],Value[0],Value[1],Runs[0],Runs[1],Births[0],Births[1],Deaths[0],Deaths[1],Ok);
        }
        TestEqual(TEXT("Every trait moves the rule it feeds"),Moved,H.Traits.Num());
    }
    // g. Determinism, save and restore, old files.
    {
        FFolkMap Again=Fresh;
        Again.Advance(HeredityLab.CohortYears*Year);
        TestTrue(TEXT("Same seed gives identical bytes"),Bytes(Again)==Bytes(Lived));
        FFolkMap Before=Fresh;
        Before.Advance(Year/2);
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("Automation")/FGuid::NewGuid().ToString();
        Before.File=Dir/TEXT("Folk.bin");
        const bool Saved=Before.Save();
        FFolkMap After;After.File=Before.File;
        const bool Restored=Saved&&After.Restore();
        TestTrue(TEXT("Save and restore heredity"),Restored&&Bytes(After)==Bytes(Before)&&After.Valid());
        Before.Advance(2*Year);After.Advance(2*Year);
        TestTrue(TEXT("Restored timeline continues identically"),Restored&&Bytes(After)==Bytes(Before)&&After.Valid());
        // An old FOL4 file (the old tag on an otherwise current body) is refused and left byte for byte.
        TArray<uint8> File;
        FFileHelper::LoadFileToArray(File,*Before.File);
        const FString Old=Dir/TEXT("Folk4.bin");
        File[0]=0x34; // "FOL4" little-endian: 34 4c 4f 46
        FFileHelper::SaveArrayToFile(File,*Old);
        FFolkMap Stale;Stale.File=Old;
        const bool Refused=!Stale.Restore();
        Stale.Protected=true;
        const bool Kept=!Stale.Save();
        TArray<uint8> Now;FFileHelper::LoadFileToArray(Now,*Old);
        UE_LOG(LogTemp,Display,TEXT("Folk heredity old_file tag=FOL4 refused=%d protected_not_written=%d untouched=%d bytes=%d"),Refused,Kept,Now==File,File.Num());
        TestTrue(TEXT("An old FOL4 file is refused and left untouched"),Refused&&Kept&&Now==File);
        // A map saved under the lab kinds is refused by production rules: the catalogue differs.
        FFolkMap Variant;Variant.Found(P,4,Members,0,&Lab);Variant.Advance(3);
        Variant.File=Dir/TEXT("Variant.bin");
        FFolkMap Other;Other.File=Variant.File;
        TestTrue(TEXT("A save from other kinds is refused"),Variant.Save()&&!Other.Restore());
    }
    // h. Cost: best of three local years at 10,000, every run logged.
    {
        double Best=1e9;
        int Living=0;
        int64 Bytes=0;
        for(int Run=0;Run<3;Run++){
            FFolkMap Timed=Fresh;
            const double T0=FPlatformTime::Seconds();
            Timed.Advance(Year);
            const double Ms=(FPlatformTime::Seconds()-T0)*1000./Year;
            Best=FMath::Min(Best,Ms);
            Living=Timed.Living();
            Bytes=sizeof(Timed)+Timed.Villages.GetAllocatedSize();
            for(const auto& V:Timed.Villages)Bytes+=V.Folk.GetAllocatedSize()+V.Vacant.GetAllocatedSize()+V.Dead.GetAllocatedSize();
            UE_LOG(LogTemp,Display,TEXT("Folk heredity cost run=%d folk=%d ms_per_day=%.4f"),Run+1,Living,Ms);
        }
        UE_LOG(LogTemp,Display,TEXT("Folk heredity cost best_ms_per_day=%.4f sizeof_folk=%d bytes_per_person=%.1f budget=256"),Best,int(sizeof(FFolk)),double(Bytes)/FMath::Max(1,Living));
        TestTrue(TEXT("The person record stays within 256 bytes"),sizeof(FFolk)<=256);
        TestTrue(TEXT("A day at 10,000 folk costs under the day budget (best of three)"),Best<FolkLaw.DayBudgetMs);
    }

    // The lab section: per salt, tuning 0-2 by default; held-out 3-6 only when named.
    if(!FParse::Param(FCommandLine::Get(),TEXT("FolkLab"))){
        UE_LOG(LogTemp,Display,TEXT("Folk heredity lab skipped: add -FolkLab to run it per salt"));
        return true;
    }
    FString List=TEXT("0,1,2");
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabSalts="),List,false);
    int Selection=HeredityLab.SelectionYears;
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabHeredityYears="),Selection);
    int KindYears=HeredityLab.KindYears;
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabKindYears="),KindYears);
    double Shift=HeredityLab.ColdShiftC;
    FParse::Value(FCommandLine::Get(),TEXT("FolkLabColdShift="),Shift);
    TArray<FString> Parts;List.ParseIntoArray(Parts,TEXT(","));
    // Resemblance and selection run under -FolkData when given (a what-if folder); kinds always use SoulsLab.
    const auto& Data=FolkLabRules();
    if(!TestTrue(TEXT("Lab data folder loads"),Data.Valid))return false;
    const auto& DH=Data.Heredity;
    const int Hardy=TraitFor(DH,EFolkScale::Risk),Blended=BlendTrait(DH);
    UE_LOG(LogTemp,Display,TEXT("Folk heredity lab data=%s salts=%s selection_years=%d cold_shift_c=%.1f kind_years=%d"),*Data.Folder,*List,Selection,Shift,KindYears);
    for(const auto& Part:Parts){
        const int Salt=FCString::Atoi(*Part);
        const TCHAR* Group=Salt>=3?TEXT("heldout"):TEXT("tuning");
        FFolkMap Base;
        Base.Found(P,Villages,Members,Salt,&Data);
        // b.
        {
            FFolkMap M=Base;
            FResemblance R;
            Watch(M,R,Blended);
            M.Advance(HeredityLab.CohortYears*Year);
            M.Born=nullptr;
            UE_LOG(LogTemp,Display,TEXT("Folk heredity lab %s salt=%d resemblance trait=%s children=%d correlation=%.3f"),Group,Salt,*DH.Traits[Blended].Id,R.Child.Num(),Pearson(R.Child,R.Mid));
        }
        // c. Cold against mild, same founders.
        {
            FSelection S;
            S.Start=Means(Base);
            FFolkMap Cold=Base,Mild=Base;
            for(auto& V:Cold.Villages)for(auto& C:V.Climate)C-=float(Shift);
            Generations(Cold,Selection*Year,S.ColdGen,S.ColdMaxGen,S.ColdExposure,S.ColdStarved,S.ColdPY);
            Generations(Mild,Selection*Year,S.MildGen,S.MildMaxGen,S.MildExposure,S.MildStarved,S.MildPY);
            S.Cold=Means(Cold);S.Mild=Means(Mild);
            UE_LOG(LogTemp,Display,TEXT("Folk heredity lab %s salt=%d selection years=%d cold_shift_c=%.1f hardiness start=%.4f cold=%.4f mild=%.4f cold_minus_mild=%.4f living cold=%d mild=%d mean_generation cold=%.2f mild=%.2f max_generation cold=%d mild=%d exposure cold=%d mild=%d starved cold=%d mild=%d valid=%d"),
                Group,Salt,Selection,Shift,S.Start.Trait[Hardy],S.Cold.Trait[Hardy],S.Mild.Trait[Hardy],S.Cold.Trait[Hardy]-S.Mild.Trait[Hardy],S.Cold.Living,S.Mild.Living,
                S.ColdGen,S.MildGen,S.ColdMaxGen,S.MildMaxGen,S.ColdExposure,S.MildExposure,S.ColdStarved,S.MildStarved,Cold.Valid()&&Mild.Valid());
            for(int T=0;T<DH.Traits.Num();T++)
                UE_LOG(LogTemp,Display,TEXT("Folk heredity lab %s salt=%d selection trait=%s start=%.4f cold=%.4f mild=%.4f cold_minus_mild=%.4f"),
                    Group,Salt,*DH.Traits[T].Id,S.Start.Trait[T],S.Cold.Trait[T],S.Mild.Trait[T],S.Cold.Trait[T]-S.Mild.Trait[T]);
        }
        // d.
        {
            FFolkMap Kinds;
            Kinds.Found(P,Villages,Members,Salt,&Lab);
            FKindLives K;
            KindsCohort(Kinds,KindYears*Year,K);
            LogKinds(FString::Printf(TEXT("lab %s salt=%d kinds years=%d"),Group,Salt,KindYears),Lab.Heredity,K);
        }
    }
    return true;
}
#endif
