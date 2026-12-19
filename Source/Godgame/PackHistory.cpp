#include "PackHistory.h"
#include "Genesis.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Misc/FileHelper.h"
#include "Misc/Crc.h"

namespace Biosphere
{
using namespace Botany;
FAnatomy FKinPrint::Body() const
{
    return {Form[0]/255.f,Form[1]/255.f,Form[2]/255.f,Form[3]/255.f,Form[4]/255.f};
}
int FKinPrint::Best() const
{
    int Choice=0;
    for(int I=1;I<FAnimalFocus::Channels;I++)
        if(Skill[I]>Skill[Choice]||(Skill[I]==Skill[Choice]&&Talent[I]>Talent[Choice]))Choice=I;
    return Choice;
}
void FPackHistory::Found(const AGenesis& P)
{
    const auto& D=*P.DayWatch;
    Root.Route=D.Key;Root.Variant=D.Variant;Root.Tick=D.Tick;
    Root.World=P.ActiveWorld;Root.Seed=P.Seed;Root.Date=P.SystemDays;
    // The day's first two range wolves found the history.
    int Wolves[2]={INDEX_NONE,INDEX_NONE};
    for(int I=0,N=0;I<D.Now.Count&&N<2;I++)if(D.Now.PackMember(I))Wolves[N++]=I;
    const auto Origin=D.Pose(P,Wolves[0]!=INDEX_NONE?Wolves[0]:FFirstDay::FirstHunter);
    Root.Ground=Origin.Position.GetSafeNormal();
    Root.Forward=D.Along;
    const auto& Climate=P.States[Root.World];
    Root.Heat=Climate.MeanC;
    Root.Rain=Climate.Humidity;
    int Food=0,Alive=0;
    for(int I=0;I<D.Now.Count;I++)if(!D.Now.Hunter(I)){
        ++Food;
        Alive+=D.Now.Life[I].Act!=EAct::Dead;
    }
    Root.Game=Food?float(Alive)/Food:0;
    Root.Cover=FMath::Max(float(D.Now.DeepestCover),float(D.Now.CoverAt(D.Now.Life[Wolves[0]!=INDEX_NONE?Wolves[0]:FFirstDay::FirstHunter].At)));
    for(int I=0;I<2;I++){
        // A missing wolf founds nothing: no blood, no line.
        if(Wolves[I]==INDEX_NONE){Root.Pair[I]=FFounder{};continue;}
        const auto& A=D.Now.Life[Wolves[I]];
        Root.Pair[I]={A.Focus,float(A.Food),float(A.Body.Walk),float(A.Trauma.Blood),float(A.Trauma.Bleed),
            float(A.MeatEaten),A.Soul,A.Slot};
    }
    Start();
}

// A season compresses the encounters between censuses. A speciality is an
// advantage only when the local prey and cover make that action useful.
static float ForageYear(FAnimalFocus& Mind,const FAnatomy& Body,const FFamilySeed& Site,
    const FNiche& Habitat,float Food,float Mobility,float Nerve,FRandomStream& Dice)
{
    const auto& L=DenLaw;
    const float Brush=FMath::Max(Site.Cover,Habitat.Plant);
    const float Open=1.f-Brush;
    const float Diet=FMath::Clamp(Site.Game*L.RegionalPrey+Habitat.Prey,0.f,1.f);
    const float Opportunity[]={Open*Body.Leg,Open*(1.f-Habitat.Water),Brush,Open,Brush,
        Body.Jaw*Diet,Nerve*Habitat.Packs,Body.Jaw*Brush};
    static_assert(UE_ARRAY_COUNT(Opportunity)==FAnimalFocus::Channels);
    float Yield=0;
    for(int K=0;K<L.Encounters;K++){
        float Best=-1;int Choice=0;
        for(int I=0;I<FAnimalFocus::Channels;I++){
            const float Aptitude=Mind.Aptitude[I]*.01f;
            const float Score=(Opportunity[I]+L.Diversity)*Dice.FRand()*
                FMath::Exp(L.Specialism*Aptitude+Mind.Skill(EEffort(I)));
            if(Score>Best){Best=Score;Choice=I;}
        }
        Mind.Advance(L.RestSeconds,Food,true,true);
        const float Power=Mind.Spend(EEffort(Choice),L.PracticeCost,Food);
        Yield+=Mobility*Diet*(1.f+Power*Opportunity[Choice])*Dice.FRandRange(1.f-L.Diversity,1.f+L.Diversity);
    }
    return Yield*L.HuntYield/L.Encounters;
}
void FPackHistory::Start()
{
    const auto& L=DenLaw;
    Years.Reset();History.Reset();Minds.Reset();Range=FPopulation{};
    Born=Death=Lost=-1;Litter=0;
    Time=0;Generation=Selected=Year=0;
    auto& Stock=Range.Stock;
    Stock.FoundPack(Root.Route);
    const int Count=Stock.Ledger.Num();
    check(Count>=2&&Count<255);
    Minds.SetNum(Count);
    for(int I=0;I<Count;I++){
        Stock.Ledger[I].Family=I==0;
        if(I<2){
            Stock.Ledger[I].Body=Rivals.Hunters.Start;
            Minds[I]=Root.Pair[I].Mind;
        }
    }
    Stock.Now.Herd.Focus=Stock.Now.Herd.Founder=0;
    Range.Range.Lineage=&Rivals.Hunters;
    Range.Range.SetClimate(Root.Rain,Root.Heat);
    Range.SelectLeader();
    FRandomStream Dice(Root.Route^uint32(Root.Variant)^0x372cda41u);
    FSeason State{{Root.Pair[0],Root.Pair[1]}};
    Years.Add(State);
    Record({});
    if(!State.Alive(0))Death=0;
    for(int Age=L.StartAge+1;Death<0&&Age<=L.LastAge;Age++){
        for(int I=0;I<2;I++){
            auto& Animal=State.Pair[I];
            if(!State.Alive(I))continue;
            Animal.Blood=FMath::Max(0.f,Animal.Blood-Animal.Bleed*float(NurseryLaw.SafeS));
            Animal.Bleed=0;
            const float Return=ForageYear(Animal.Mind,Stock.Ledger[I].Body,Root,Range.Range,
                Animal.Food,Animal.Walk,(Animal.Soul[ESoulAxis::Bold]+1000)*.0005f,Dice);
            Animal.Food=FMath::Clamp(Animal.Food+Return-L.Upkeep,0.f,1.f);
            const float AgeRisk=L.Senescence*FMath::Square(float(Age-L.StartAge)/(L.LastAge-L.StartAge));
            if(Age==L.LastAge||Animal.Blood<L.VitalFloor||Animal.Food<=0||Dice.FRand()<L.Accident+AgeRisk)
                Animal.Blood=0;
        }
        if(!State.Alive(0))Death=Years.Num();
        if(Born<0&&State.Alive(0)&&State.Alive(1)&&FMath::Min(State.Pair[0].Food,State.Pair[1].Food)>=L.MinimumFood){
            Born=Years.Num();
            Litter=FMath::Min(Count,Dice.RandRange(L.FirstLitterMin,L.FirstLitterMax));
            for(int I=0;I<2;I++){
                Minds[I]=State.Pair[I].Mind;
                State.Pair[I].Food-=L.MinimumFood;
            }
        }
        Years.Add(State);
    }
    if(!Litter){Lost=1;return;}
    Advance(1);
}

void FPackHistory::Record(TConstArrayView<FIntPoint> Parents)
{
    const auto& Stock=Range.Stock;
    auto& Row=History.AddDefaulted_GetRef();
    Row.Pack.Reserve(Stock.Ledger.Num());
    // Prefix counts let each graph bin cover every relative without walking
    // thousands of cohorts again on every frame.
    if(History.Num()>1)FMemory::Memcpy(Row.Specialists,History.Last(1).Specialists,sizeof(Row.Specialists));
    auto Unit=[](float V){return uint8(FMath::RoundToInt(FMath::Clamp(V,0.f,1.f)*255));};
    for(int I=0;I<Stock.Ledger.Num();I++){
        const auto& Animal=Stock.Ledger[I];
        auto& Print=Row.Pack.AddDefaulted_GetRef();
        Print.Family=Animal.Family;
        if(!Parents.IsEmpty()){Print.A=Parents[I].X;Print.B=Parents[I].Y;}
        if(Print.Family){
            ++Row.Relatives;
            if(Row.Featured<0||I==Stock.Now.Herd.Focus)Row.Featured=I;
        }
        const auto& B=Animal.Body;
        const float Traits[]={B.Leg,B.Coat,B.Crown,B.Jaw,B.Fin};
        for(int J=0;J<5;J++)Print.Form[J]=Unit(Traits[J]);
        for(int J=0;J<FAnimalFocus::Channels;J++){
            Print.Talent[J]=Minds[I].Aptitude[J];
            Print.Skill[J]=Unit(Minds[I].Skill(EEffort(J)));
        }
        if(Print.Family&&History.Num()>1)++Row.Specialists[Print.Best()];
    }
    if(!Row.Relatives)Lost=History.Num()-1;
}

void FPackHistory::Advance(int Target)
{
    const auto& L=DenLaw;
    auto& Stock=Range.Stock;
    auto& Habitat=Range.Range;
    while(History.Num()<=FMath::Min(Target,L.Generations)&&Lost<0){
        const int G=History.Num();
        FRandomStream Dice(Stock.Corridor.Key^(uint32(G)*0xc2b2ae35u));
        Habitat.Cycle(Range.Meat,float(Stock.Ledger.Num())/Stock.Corridor.Members);
        Habitat.Optimum.Jaw=FMath::Lerp(Habitat.Optimum.Jaw,1.f,Habitat.Lineage->MeatBias);
        // First pair already survived to the observed litter.
        Habitat.Packs=G==1?0.f:Habitat.Packs*L.Hazard;
        TArray<float,TInlineAllocator<32>> Merit;
        for(int I=0;I<Minds.Num();I++){
            if(G==1&&I<2){Merit.Add(0.f);continue;}
            const float Yield=ForageYear(Minds[I],Stock.Ledger[I].Body,Root,Habitat,Stock.Now.Herd.Reserve,1.f,1.f,Dice);
            Merit.Add(FMath::Exp(L.Selection*(Yield-L.Upkeep)));
        }
        TArray<FIntPoint> Parents;
        Range.Breed(Merit,&Parents,G==1?Litter:0);
        TArray<FAnimalFocus> Young;
        Young.Reserve(Parents.Num());
        for(int I=0;I<Parents.Num();I++){
            const auto Pair=Parents[I];
            auto& Child=Young.Add_GetRef(Minds[Pair.X].Offspring(Dice.GetUnsignedInt(),&Minds[Pair.Y]));
            auto& Form=Stock.Ledger[I].Body;
            auto Develop=[&](float& Trait,EEffort Use){
                Trait=FMath::Clamp(Trait+L.Feedback*Child.Aptitude[int(Use)]*.01f,0.f,1.f);
            };
            Develop(Form.Leg,EEffort::Stride);Develop(Form.Jaw,EEffort::Strike);
            // Stealth and hearing remain functional aptitudes. Neither
            // dictates the direction of coat or skeletal growth.
            ForageYear(Child,Form,Root,Habitat,Stock.Now.Herd.Reserve,1.f,1.f,Dice);
        }
        Minds=MoveTemp(Young);
        Range.SelectLeader();
        Record(Parents);
        if(G==1)Litter=History.Last().Relatives;
    }
}

float FPackHistory::EpochTime(int Epoch) const
{
    const float StartS=Years.Num()*DenLaw.AgeSeconds;
    return StartS+DenLaw.EpochSeconds*FMath::Loge(float(FMath::Max(1,Epoch)))/FMath::Loge(float(DenLaw.Generations));
}
void FPackHistory::Select(int Epoch,int Slot)
{
    Advance(Epoch);
    Generation=FMath::Clamp(Epoch,0,History.Num()-1);
    Year=Generation?Years.Num()-1:0;
    const auto& Row=History[Generation];
    Selected=Row.Pack.IsValidIndex(Slot)?Slot:Row.Featured;
    Time=Generation?EpochTime(Generation):0;
}
void FPackHistory::Seek(float Seconds)
{
    const float S=FMath::Clamp(Seconds,0.f,EndTime());
    if(S<Years.Num()*DenLaw.AgeSeconds||Born<0){
        Generation=0;Selected=0;
        Year=FMath::Min(Years.Num()-1,FMath::FloorToInt(S/DenLaw.AgeSeconds));
        if(Born<0&&Year==Death)Paused=true;
    }else{
        const float Phase=(S-Years.Num()*DenLaw.AgeSeconds)/DenLaw.EpochSeconds;
        const int G=FMath::RoundToInt(FMath::Pow(float(DenLaw.Generations),Phase));
        if(G!=Generation)Select(G);
        if(Generation==Lost||Generation==DenLaw.Generations)Paused=true;
    }
    Time=S;
}
void FPackHistory::Action(FKey Key)
{
    if(Key==EKeys::SpaceBar){
        if(Paused&&(Generation==DenLaw.Generations||Generation==Lost||(Born<0&&Year==Death)))Seek(0);
        Paused=!Paused;return;
    }
    Paused=true;
    if(Key==EKeys::Home)Seek(0);
    if(Key==EKeys::End)Seek(EndTime());
    if(Key==EKeys::Up)Select(Generation+DenLaw.FastStep);
    if(Key==EKeys::Down)Select(FMath::Max(0,Generation-DenLaw.FastStep));
    if(Key==EKeys::Right||Key==EKeys::Left){
        const int Step=Key==EKeys::Right?1:-1;
        if(!Generation)Seek((Year+Step)*DenLaw.AgeSeconds);
        else if(Generation==1&&Step<0)Seek((Years.Num()-1)*DenLaw.AgeSeconds);
        else Select(Generation+Step);
    }
    const auto& Row=History[Generation];
    if(Key==EKeys::Tab&&Generation&&Row.Relatives){
        do{Selected=(Selected+1)%Row.Pack.Num();}while(!Row.Pack[Selected].Family);
    }
    if((Key==EKeys::A||Key==EKeys::B)&&Generation&&Selected>=0){
        const auto& Member=Row.Pack[Selected];
        Select(Generation-1,Key==EKeys::A?Member.A:Member.B);
    }
}
int FPackHistory::Models() const
{
    if(Generation)return Selected>=0?1:0;
    return int(Years[Year].Alive(0))+int(Years[Year].Alive(1))+(Born>=0&&Year>=Born?Litter:0);
}
int FPackHistory::OnStage(int Index) const
{
    if(Generation)return Selected;
    for(int I=0;I<2;I++)if(Years[Year].Alive(I)&&Index--==0)return I;
    for(int I=0;I<History[1].Pack.Num();I++)if(History[1].Pack[I].Family&&Index--==0)return I+2;
    return INDEX_NONE;
}
float FPackHistory::Size(int Index) const
{
    if(Generation||OnStage(Index)<2)return 1.f;
    const float Age=Time/DenLaw.AgeSeconds-Born;
    return FMath::Lerp(DenLaw.Juvenile,1.f,FMath::Clamp(Age/DenLaw.FirstYears,0.f,1.f));
}
FTraveller FPackHistory::Pose(const AGenesis& P,int Index) const
{
    const auto Up=Root.Ground;
    const auto Across=FVector::VectorPlaneProject(Root.Forward,Up).GetSafeNormal();
    const auto Front=Up^Across;
    const int Slot=OnStage(Index);
    const bool Pup=!Generation&&Slot>=2;
    const double Phase=Time*2.+Index;
    const double Lane=Generation?0.:Pup?(Index-Models()+.5*(Litter+1))*DenLaw.PupLane:
        Slot==0?-DenLaw.AdultLane:DenLaw.AdultLane;
    const double Depth=Pup?DenLaw.FrontM:-DenLaw.RearM;
    const auto Axis=(Up+(Across*(Lane*DenLaw.SpacingM)+Front*Depth)/P.Radius()).GetSafeNormal();
    const auto Look=(Across*(Lane>0?-1.:1.)+Front*((Pup?1.46:.52)+.23*FMath::Sin(Phase))).GetSafeNormal();
    return {Axis*(P.Radius()+P.Sample(Axis).Height),Look,Size(Index),Phase,Index,true};
}

// Versioned replay seed. Fixed-width inputs only. Rebuild the rolling population
// using the same census code, never deserialize a live actor or a pointer.
static constexpr uint32 DenVersion=0x44454e02; // 2: the founders carry whole souls
static constexpr int MaxBookBytes=1024;
static void Archive(FArchive& Out,FFamilySeed& Root,float& Cursor,int& Chosen,int& Furthest)
{
    Out<<Root.Route<<Root.World<<Root.Seed<<Root.Variant<<Root.Tick<<Root.Date<<Root.Rain<<Root.Heat
        <<Root.Cover<<Root.Game<<Root.Ground<<Root.Forward;
    for(auto& Wolf:Root.Pair){
        Out<<Wolf.Slot<<Wolf.Soul<<Wolf.Food<<Wolf.Walk<<Wolf.Blood<<Wolf.Bleed<<Wolf.Meals;
        auto& F=Wolf.Mind;
        Out<<F.Ready<<F.Core<<F.Spent;
        for(int I=0;I<FAnimalFocus::Channels;I++)Out<<F.Practice[I]<<F.Aptitude[I];
    }
    Out<<Cursor<<Chosen<<Furthest;
}
TArray<uint8> FPackHistory::Encode() const
{
    auto Copy=Root;
    float Cursor=Time;
    int Choice=Selected,Furthest=History.Num()-1;
    TArray<uint8> Bytes;
    FMemoryWriter Out(Bytes);
    uint32 Version=DenVersion;
    Out<<Version;
    Archive(Out,Copy,Cursor,Choice,Furthest);
    uint32 Check=FCrc::MemCrc32(Bytes.GetData(),Bytes.Num());
    Out<<Check;
    return Bytes;
}
bool FPackHistory::Decode(const TArray<uint8>& Bytes,int World,int Seed)
{
    if(Bytes.Num()<8||Bytes.Num()>MaxBookBytes)return false;
    FMemoryReader In(Bytes);
    uint32 Version=0,Check=0;
    In<<Version;
    if(Version!=DenVersion)return false;
    FFamilySeed Input;
    float Cursor=0;
    int Choice=0,Furthest=0;
    Archive(In,Input,Cursor,Choice,Furthest);
    In<<Check;
    auto Unit=[](float Value){return Value>=0&&Value<=1;};
    if(In.IsError()||!In.AtEnd()||FCrc::MemCrc32(Bytes.GetData(),Bytes.Num()-4)!=Check||
        Input.World!=World||Input.Seed!=Seed||!FMath::IsFinite(Input.Date)||Input.Ground.ContainsNaN()||!Input.Ground.IsNormalized()||
        Input.Forward.ContainsNaN()||!Input.Forward.IsNormalized()||!Unit(Input.Rain)||!Unit(Input.Game)||!Unit(Input.Cover)||
        !FMath::IsFinite(Input.Heat)||!FMath::IsFinite(Cursor)||Cursor<0||Furthest<0||Furthest>DenLaw.Generations)return false;
    for(const auto& Wolf:Input.Pair){
        const auto& F=Wolf.Mind;
        if(!Unit(Wolf.Blood)||!Unit(Wolf.Walk)||!(Wolf.Food>=0&&Wolf.Food<=2)||!FMath::IsFinite(Wolf.Bleed)||
            !FMath::IsFinite(Wolf.Meals)||!(F.Spent>=0)||!FMath::IsFinite(F.Spent)||!(F.Ready>=0&&F.Ready<=F.MaxReady())||
            !(F.Core>=0&&F.Core<=F.MaxCore()))return false;
        for(int Q:Wolf.Soul.Q)if(Q<-1000||Q>1000)return false;
        for(int I=0;I<FAnimalFocus::Channels;I++)if(!(F.Practice[I]>=0&&F.Practice[I]<=F.Spent)||
            FMath::Abs(int(F.Aptitude[I]))>100*FocusLaw.AptitudeLimit)return false;
    }
    FPackHistory Restored;
    Restored.Root=Input;Restored.Start();
    if(Cursor>Restored.EndTime())return false;
    Restored.Advance(Furthest);Restored.Seek(Cursor);
    const auto& Row=Restored.History[Restored.Generation];
    if(!Row.Pack.IsValidIndex(Choice)&&!(Choice==-1&&!Row.Relatives))return false;
    Restored.Selected=Choice;Restored.Paused=true;
    *this=MoveTemp(Restored);
    return true;
}
bool FPackHistory::Save(const FString& File) const
{
    const auto Bytes=Encode();
    const FString Staging=File+TEXT(".tmp");
    auto& Files=IFileManager::Get();
    if(!Files.MakeDirectory(*FPaths::GetPath(File),true)||!FFileHelper::SaveArrayToFile(Bytes,*Staging))return false;
    return Files.Move(*File,*Staging,true,false,false,true);
}
bool FPackHistory::Load(const FString& File,int World,int Seed)
{
    TArray<uint8> Bytes;
    const auto Size=IFileManager::Get().FileSize(*File);
    return Size>0&&Size<=MaxBookBytes&&FFileHelper::LoadFileToArray(Bytes,*File)&&Decode(Bytes,World,Seed);
}
}

void AGenesis::ParkFirstDay()
{
    if(!DayWatch)return;
    SaveFamily();PackHistory.Reset();
    if(Migration&&Migration->Year>0){
        RecordEncounter();DayWatch.Reset();ParkedWatch.Reset();ParkedPlot.Reset();return;
    }
    ParkedWatch=MoveTemp(DayWatch);
    // Park a separate ecology snapshot. The outer plot is free to migrate or tick.
    ParkedPlot.Reset();
    if(Plot)ParkedPlot=MakeShared<Biosphere::FPlot>(*Plot);
    ParkedSeed=Seed;ParkedWorld=ActiveWorld;
}
bool AGenesis::OpenFamily(const FString& File)
{
    using namespace Biosphere;
    if(!DayWatch||!DayWatch->Surveyed||PackHistory)return false;
    auto Book=MakeShared<FPackHistory>();
    CelestialNotice.Reset();
    if(!File.IsEmpty()&&IFileManager::Get().FileExists(*File)){
        if(!Book->Load(File,ActiveWorld,Seed)){
            CelestialNotice=TEXT("Family save unreadable. Original preserved.");
            return false;
        }
    }else Book->Found(*this);
    Book->Path=File;
    Book->Durable=!File.IsEmpty();
    PackHistory=Book;
    DayWatch->Paused=true;
    if(!Book->Paused)SaveFamily();
    SetDay(Book->Root.Date);
    FamilyView();return true;
}
void AGenesis::SaveFamily()
{
    if(PackHistory&&PackHistory->Durable)
        PackHistory->WriteFailed=!PackHistory->Save(PackHistory->Path);
}
void AGenesis::FamilyView()
{
    using namespace Biosphere;
    const auto& Book=*PackHistory;
    const auto& L=DenLaw;
    const auto Up=Book.Root.Ground;
    const auto Across=FVector::VectorPlaneProject(Book.Root.Forward,Up).GetSafeNormal();
    const auto Ahead=Across^Up;
    const double Distance=Book.Generation?L.BackM:L.BackM+L.SpacingM*Book.Litter;
    const auto Target=(Up+Across*L.OffsetM/Radius()).GetSafeNormal();
    Axis=(Target-Ahead*Distance/Radius()).GetSafeNormal();
    const auto N=FVector::VectorPlaneProject(FVector::UpVector,Axis).GetSafeNormal();
    Heading=FMath::RadiansToDegrees(FMath::Atan2(Ahead|(Axis^N),Ahead|N));
    Altitude=Requested=FMath::Max(FloorMetres,L.HighM+(Book.Generation?0.:L.FamilyLiftM));
    const double Rise=Sample(Axis,false).Height-Sample(Target,false).Height;
    PitchOffset=FMath::RadiansToDegrees(FMath::Atan2(Distance,FMath::Max(1.,Altitude+Rise-L.AimM)))-BasePitch();
    Refresh();
}

void AGenesis::DrawFamily(AHearthHUD& Hud,int W,int H)
{
    using namespace Biosphere;
    using namespace Illumination;
    const auto& Book=*PackHistory;
    const int G=Book.Generation;
    const auto& Row=Book.History[G];
    const auto& Season=Book.Years[Book.Year];
    const bool Gone=Book.Selected<0;
    const bool Pups=Book.Born>=0&&Book.Year>=Book.Born;
    FSheet UI(Hud,*this,W,H);
    const float M=Theme.Margin,R=UI.W-M,Bottom=UI.H-(CleanView?M:84.f),Y=Bottom-141;
    const float Panel=370,X=R-Panel;
    UI.Card(M,M,422,148,Gold);
    UI.Text(FString::Printf(TEXT("%s    /    WOLF 1    +    WOLF 2"),*SolarWorlds[ActiveWorld].Name.ToUpper()),M+21,M+25,16,Gold);
    UI.Text(G?FString::Printf(TEXT("Generation  %s"),*FText::AsNumber(G).ToString()):
        FString::Printf(TEXT("Wolf 1    /    Age %d"),DenLaw.StartAge+Book.Year),M+20,M+67,32,Ivory);
    const FString Status=Gone?TEXT("No surviving descendants"):G?
        FString::Printf(TEXT("%d of %d carry this ancestry"),Row.Relatives,Row.Pack.Num()):
        !Season.Alive(0)?(Pups?TEXT("Wolf 1 died. The family continues."):TEXT("Died without a surviving litter")):
        Pups?FString::Printf(TEXT("%d pups    /    Born at age %d"),Book.Litter,Book.Born+DenLaw.StartAge):
        !Season.Alive(1)?TEXT("Mate lost"):TEXT("Foraging together");
    UI.Text(Status,M+21,M+114,20,Gone?Rose:Aqua,0,383);
    if(!Gone){
        const auto& Animal=Row.Pack[Book.Selected];
        const int I=G?0:Book.Selected;
        const auto& Mind=Season.Pair[I].Mind;
        UI.Card(X,M,Panel,477,Aqua);
        UI.Text(G?FString::Printf(TEXT("Wolf  #%d"),Book.Id(G,Book.Selected)):
            FString::Printf(TEXT("Wolf %d    /    Founder"),I+1),X+19,M+32,25,Ivory);
        UI.Text(G?FString::Printf(TEXT("A   #%d      /      B   #%d"),Book.Id(G-1,Animal.A),Book.Id(G-1,Animal.B)):
            FString::Printf(TEXT("Core  %.2f     /     Food  %.0f%%"),Mind.MaxCore(),Season.Pair[I].Food*100.f),
            X+19,M+67,18,Gold);
        UI.Line(X+18,M+92,R-18,M+92,Slate,1);
        UI.Text(TEXT("PRACTICE"),X+19,M+117,15,Slate);
        UI.Text(TEXT("INHERITED"),R-17,M+117,15,Slate,1);
        int Strong=0;
        auto Skill=[&](int J){return G?Animal.Skill[J]/255.f:Mind.Skill(EEffort(J));};
        for(int J=1;J<FAnimalFocus::Channels;J++)if(Skill(J)>Skill(Strong))Strong=J;
        for(int J=0;J<FAnimalFocus::Channels;J++){
            const float V=M+151+J*34;
            const auto Tint=J==Strong?Gold:Aqua;
            UI.Text(EffortNames[J],X+19,V,17,J==Strong?Gold:Ivory);
            UI.Bar(X+126,V,94,Skill(J),Tint);
            UI.Text(FString::Printf(TEXT("%.0f%%"),Skill(J)*100.),X+271,V,16,Tint,1);
            const int Gift=Animal.Talent[J];
            UI.Text(FString::Printf(TEXT("%+d%%"),Gift),R-17,V,16,Gift<0?Rose:Gift>0?Aqua:Slate,1);
        }
        UI.Line(X+18,M+414,R-18,M+414,Slate,1);
        const auto Body=Animal.Body();
        UI.Text(FString::Printf(TEXT("Leg  %.0f    /    Jaw  %.0f    /    Coat  %.0f"),100.*Body.Leg,100.*Body.Jaw,100.*Body.Coat),
            X+Panel*.5,M+445,17,Ivory,.5);
    }
    UI.Card(M,Y,UI.W-2*M,141,Gold);
    const auto Title=G?TEXT("LEADING SKILL    /    Family by generation"):TEXT("LIFETIME    /    Years");
    UI.Text(Title,M+20,Y+25,16,Gold);
    const FString Detail=G?FString::Printf(TEXT("First litter   %d      /      Wolf 1 lived to %d"),Book.Litter,Book.Death+DenLaw.StartAge):
        FString::Printf(TEXT("Hunt    /    %.2f food eaten    /    %.2f focus spent"),Book.Root.Pair[0].Meals,Book.Root.Pair[0].Mind.Spent);
    UI.Text(Detail,UI.W*.5,Y+25,17,Ivory,.5);
    UI.Text(Book.WriteFailed?TEXT("Save failed   /   Esc to retry"):Book.Paused?TEXT("Paused"):TEXT("Following"),R-20,Y+25,17,Book.WriteFailed?Rose:Aqua,1);
    const float Left=M+24,Span=UI.W-2*Left;
    if(!G){
        const float Step=Span/FMath::Max(1,Book.Years.Num()-1);
        UI.Line(Left,Y+78,Left+Span,Y+78,Slate,2);
        for(int J=0;J<Book.Years.Num();J++){
            const float U=Left+Step*J;
            const auto Tint=J>Book.Year?Slate:J==Book.Death?Rose:J==Book.Born?Gold:Aqua;
            UI.Arc(U,Y+78,J==Book.Year?8:4,0,360,Tint,4);
            UI.Text(FString::FromInt(J+DenLaw.StartAge),U,Y+112,16,Tint,.5);
            if(J==Book.Born&&Pups)UI.Text(TEXT("Litter"),U,Y+53,16,Gold,.5);
        }
    }else{
        const FLinearColor Tints[]={Gold,FLinearColor(1.f,.46f,.11f),Aqua,Slate,
            FLinearColor(.28f,.51f,1.f),Rose,Ivory,FLinearColor(.76f,.44f,1.f)};
        static_assert(UE_ARRAY_COUNT(Tints)==FAnimalFocus::Channels);
        const int Last=Book.History.Num()-1;
        const int Columns=FMath::Min(Last,DenLaw.GraphBins);
        for(int J=0;J<Columns;J++){
            const int Start=J*Last/Columns,Finish=(J+1)*Last/Columns;
            const auto& Before=Book.History[Start];
            const auto& After=Book.History[Finish];
            int Total=0;
            for(int K=0;K<FAnimalFocus::Channels;K++)Total+=After.Specialists[K]-Before.Specialists[K];
            float Top=Y+97;
            for(int K=0;K<FAnimalFocus::Channels;K++){
                const int Count=After.Specialists[K]-Before.Specialists[K];
                if(!Count)continue;
                const float Depth=52.f*Count/Total;
                Top-=Depth;
                UI.Rect(Left+Span*Start/Last,Top,Span*(Finish-Start)/Last+.25f,Depth,Tints[K]);
            }
        }
        const float Cursor=Left+Span*G/Last;
        UI.Line(Cursor,Y+40,Cursor,Y+101,Ivory,3);
        UI.Text(TEXT("G 1"),Left,Y+117,15,Slate);
        UI.Text(FString::Printf(TEXT("G %d"),Last),R-24,Y+117,15,Slate,1);
        for(int K=0;K<FAnimalFocus::Channels;K++){
            const float U=Left+Span*(K+1)/(FAnimalFocus::Channels+1);
            UI.Text(EffortNames[K],U,Y+117,16,Tints[K],.5);
        }
    }
    if(!CleanView)UI.Dock({{TEXT("Space"),Book.Paused?TEXT("Play"):TEXT("Pause")},{TEXT("Left"),TEXT("Back")},
        {TEXT("Right"),TEXT("Step")},{TEXT("Up"),TEXT("+250")},{TEXT("Down"),TEXT("-250")},
        {TEXT("Tab"),TEXT("Kin")},{TEXT("A"),TEXT("Parent")},{TEXT("B"),TEXT("Parent")},
        {TEXT("Home"),TEXT("Wolf 1")},{TEXT("End"),TEXT("5,000")},{TEXT("Esc"),TEXT("Hunt")}});
}
