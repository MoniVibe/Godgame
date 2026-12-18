#include <bit>
#include "Genesis.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"

namespace Biosphere
{
int FRangeLife::Living(bool Pack)const
{
    int N=0;
    for(const auto& A:Pack?Wolves:Elk)N+=A.Alive();
    return N;
}
void FRangeLife::Start(int Count)
{
    if(Active()||Count<=0)return;
    Founders=Count;Grass=Count*Pasture.StorageSteps;
    for(int I=0;I<Count;I++)Elk.Add({Next++,0,I?-Pasture.AdultSteps:0});
    if(Count>1)Elk[0].Parent=Elk[1].Id;
    for(int I=0;I<RangeRules.PackCount*RangeRules.PackSize;I++)Wolves.Add({Next++,0,-Pasture.AdultSteps});
}
void FRangeLife::RemovePack()
{
    for(auto& Wolf:Wolves)if(Wolf.Alive()){Wolf.Id=0;PackLost++;}
}
void FRangeLife::Advance(int Goal,FCrossing& Route,double Origin,double Year)
{
    const uint32 Key=Route.Key;
    const float Dry=Route.Dryness;
    const auto& R=Pasture;
    while(Step<Goal){
        if(!Living()&&!Living(true)&&Cover()>=1.){Step=Goal;break;}
        FRandomStream Dice(Key+uint32(++Step)*0x9e3779b9u);
        const double Capacity=Founders*R.StorageSteps;
        Grass=FMath::Min(Capacity,Grass+Capacity*R.Regrowth*(Cover()+R.SeedBank)*(1.-Cover())*(1.-R.SeedBank*Dry));
        const double Date=Origin+Step*Year/R.StepsPerYear;
        TArray<int> Herd;
        for(int I=0;I<Elk.Num();I++)if(Elk[I].Alive())Herd.Add(I);
        for(int I=Herd.Num()-1;I>0;--I)Herd.Swap(I,Dice.RandRange(0,I));
        const int Pack=Living(true);
        int Kills=0;
        for(int I=0;I<Pack&&!Herd.IsEmpty();I++){
            if(Dice.FRand()>=R.KillPerWolf*FMath::Min(1.,double(Herd.Num())/Founders))continue;
            Elk[Herd.Pop(EAllowShrinking::No)].Id=0;
            ++Hunted;++Kills;
        }
        auto Feed=[&](FResident& A,bool Fed,bool Hunter){
            A.Lean=Fed?FMath::Max(0,A.Lean-1):A.Lean+1;
            const bool Hungry=A.Lean>=R.LeanSteps;
            const double Risk=Hunter?R.PackMortality:Step-A.Born<R.AdultSteps?R.CalfLoss:R.AdultMortality;
            if(!Hungry&&Dice.FRand()>=Risk/R.StepsPerYear)return;
            if(Hunter)++PackLost;
            else if(Hungry)++Starved;
            else ++Lost;
            A.Id=0;
        };
        for(int I:Herd){
            auto& A=Elk[I];
            const double Need=Step-A.Born<R.AdultSteps?R.CalfRation:1.;
            const double Meal=FMath::Min(Grass,Need);
            Grass-=Meal;Rations+=Meal;
            Feed(A,Meal>=Need,false);
        }
        // A kill is divided across the pack. Fractional leftovers carry to the next hunt.
        LocalFood=FMath::Min(double(Pack),LocalFood+Kills);
        for(int I=0;I<Wolves.Num();I++){
            auto& A=Wolves[(I+Step)%Wolves.Num()];
            if(!A.Alive())continue;
            const double Meal=FMath::Min(LocalFood,R.PackRation);
            LocalFood-=Meal;
            Feed(A,Meal>=R.PackRation,true);
        }
        for(auto& P:Route.Patients)if(P.DeathDay==DBL_MAX){
            auto& A=Elk[P.Slot];
            if(A.Alive()&&P.At(Date,Year).Expired){A.Id=0;++Lost;}
            if(!A.Alive())P.DeathDay=Date;
        }
        for(auto& K:Route.Kin)if(!K.Lost&&!Elk[K.Slot].Alive())K.Lost=Date;
        if(Step%R.StepsPerYear)continue;
        auto Breed=[&](TArray<FResident>& Group,int& Births,double Chance,int Limit){
            TArray<int> Parents,Vacant;
            for(int I=0;I<Group.Num();I++){
                const auto& A=Group[I];
                if(!A.Alive()){
                    if(&Group==&Elk&&Route.Patients.ContainsByPredicate([I](const auto& P){return P.Slot==I;}))continue;
                    Vacant.Add(I);
                }
                else if(!A.Lean&&Step-A.Born>=R.AdultSteps)Parents.Add(A.Id);
            }
            if(Parents.Num()<2)return;
            for(int Parent:Parents)if(Dice.FRand()<Chance){
                if(Vacant.IsEmpty()&&Group.Num()>=Limit)break;
                FResident Child{Next++,Parent,Step};
                const int Slot=Vacant.IsEmpty()?Group.Add(Child):Vacant.Pop(EAllowShrinking::No);
                Group[Slot]=Child;
                if(&Group==&Elk)for(const auto& P:Route.Patients)if(Elk[P.Slot].Id==Parent){
                    FRecruit K;K.Slot=Slot;K.Parent=P.Slot;K.Born=Date;K.Thrift=P.Thrift;
                    Route.Kin.Add(K);
                }
                ++Births;
            }
        };
        Breed(Elk,Calves,R.AnnualCalves,R.MaxSlots);
        Breed(Wolves,Pups,R.AnnualPups,RangeRules.PackSize*RangeRules.PackCount);
    }
}
bool FRangeLife::Valid()const
{
    if(!Active()||Step<0||Step>MAX_int32-RangeRules.MaxGenerations||Next<1||Grass<0||!FMath::IsFinite(Grass)||Cover()>1.000001||
       !FMath::IsFinite(Rations)||!FMath::IsFinite(LocalFood)||Rations<0||LocalFood<0)return false;
    if(Elk.Num()<Founders||Wolves.Num()!=RangeRules.PackCount*RangeRules.PackSize||
       Calves<0||Pups<0||Hunted<0||Starved<0||Lost<0||PackLost<0||
       int64(Founders)+Wolves.Num()+Calves+Pups+1!=Next)return false;
    TSet<int> Seen;
    for(auto* Group:{&Elk,&Wolves})for(const auto& A:*Group){
        if(A.Id<0||A.Id>=Next||A.Born>Step||A.Lean<0||!FMath::IsFinite(A.Damage)||A.Damage<0||A.Damage>1)return false;
        if(A.Alive()){if(Seen.Contains(A.Id))return false;Seen.Add(A.Id);}
    }
    return int64(Founders)+Calves-Hunted-Starved-Lost==Living()&&
        int64(RangeRules.PackCount*RangeRules.PackSize)+Pups-PackLost==Living(true);
}
FArchive& operator<<(FArchive& Ar,FRangeLife& L)
{
    Ar<<L.Founders<<L.Step<<L.Next<<L.Calves<<L.Pups<<L.Hunted<<L.Starved<<L.Lost<<L.PackLost<<L.Grass<<L.Rations<<L.LocalFood;
    for(auto* Group:{&L.Elk,&L.Wolves}){
        int N=Group->Num();Ar<<N;
        if(N<0||N>Pasture.MaxSlots){Ar.SetError();return Ar;}
        if(Ar.IsLoading())Group->SetNum(N);
        for(auto& A:*Group)Ar<<A;
    }
    return Ar;
}
void FRangeMap::Settle(double Day,double YearDays)
{
    if(Year>0||Tracks.IsEmpty()||YearDays<=0)return;
    Epoch=Through=Day;Year=YearDays;
    for(auto& C:Tracks)C.Life.Start(C.Members);
    Dirty=true;
}
void FRangeMap::Graze(double Day)
{
    if(Tracks.IsEmpty()||Year<=0||Day<=Through||Winter||!FMath::IsFinite(Day))return;
    // Geological jumps can span millions of years. Retain the backlog, bound one frame.
    const double Target=(Day-Epoch)*Pasture.StepsPerYear/Year;
    const int Limit=Tracks[0].Life.Step+RangeRules.MaxGenerations;
    const int Goal=FMath::FloorToInt32(FMath::Clamp(Target+1.e-8,0.,double(Limit)));
    Through=Target>Limit?Epoch+Goal*Year/Pasture.StepsPerYear:Day;
    if(Goal<=Tracks[0].Life.Step)return;
    for(auto& C:Tracks){
        C.Life.Advance(Goal,C,Epoch,Year);
        C.Members=C.Life.Elk.Num();
    }
    Dirty=true;
}
static bool FamilyRecord(FArchive& Ar,FCrossing& C)
{
    int N=C.Patients.Num();Ar<<N;
    if(N<0||N>VitalLaw.MaxMarked)return false;
    if(Ar.IsLoading())C.Patients.SetNum(N);
    for(auto& P:C.Patients){
        int Cases=P.Events.Num();
        Ar<<P.Slot<<P.Thrift<<P.DeathDay<<P.Cause<<Cases;
        if(!C.Life.Elk.IsValidIndex(P.Slot)||Cases<1||Cases>VitalLaw.MaxCases||
            !FMath::IsFinite(P.Thrift)||!FMath::IsFinite(P.DeathDay))return false;
        if(Ar.IsLoading())P.Events.SetNum(Cases);
        for(auto& E:P.Events){
            Ar<<E.Day<<E.Organ<<E.Kind;
            if(!FMath::IsFinite(E.Day)||E.Organ<0||E.Organ>=UE_ARRAY_COUNT(Organs)||E.Kind>ECase::Grace||
                (E.Kind==ECase::Fever&&!Organs[E.Organ].Illness))return false;
        }
    }
    int Kids=C.Kin.Num();Ar<<Kids;
    if(Kids<0||Kids>VitalLaw.MaxMarked*(VitalLaw.AdultYears+1))return false;
    if(Ar.IsLoading())C.Kin.SetNum(Kids);
    for(auto& K:C.Kin){
        Ar<<K.Parent<<K.Slot<<K.Born<<K.Lost<<K.Thrift<<K.Cause;
        if(!C.Life.Elk.IsValidIndex(K.Parent)||!C.Life.Elk.IsValidIndex(K.Slot)||K.Parent==K.Slot||
           !FMath::IsFinite(K.Born)||!FMath::IsFinite(K.Lost)||!FMath::IsFinite(K.Thrift))return false;
    }
    return !Ar.IsError();
}
static constexpr uint32 Format=0x47524132;
bool FRangeMap::Save()
{
    if(File.IsEmpty()||Year<=0||Protected)return false;
    TArray<uint8> Bytes;
    FMemoryWriter Out(Bytes);
    uint32 Tag=Format;
    int Count=Tracks.Num();
    Out<<Tag<<Seed<<Age<<Star<<Epoch<<Through<<Year<<Count;
    for(auto& C:Tracks){
        if(!C.Life.Valid())return false;
        Out<<C.Key<<C.Life;
        if(!FamilyRecord(Out,C))return false;
    }
    uint32 Sum=FCrc::MemCrc32(Bytes.GetData(),Bytes.Num());Out<<Sum;
    auto& Files=IFileManager::Get();
    const auto Tmp=File+TEXT(".tmp");
    if(Out.IsError()||!Files.MakeDirectory(*FPaths::GetPath(File),true)||
       !FFileHelper::SaveArrayToFile(Bytes,*Tmp)||!Files.Move(*File,*Tmp,true,false,false,true))return false;
    Dirty=false;return true;
}
bool FRangeMap::Restore()
{
    TArray<uint8> Bytes;
    const auto Size=IFileManager::Get().FileSize(*File);
    if(Size<52||Size>16*1024*1024||!FFileHelper::LoadFileToArray(Bytes,*File)||Bytes.Num()!=Size)return false;
    FMemoryReader In(Bytes);
    uint32 Tag=0,Sum=0;int WorldSeed=0,N=0;
    double Myr=0,Light=0,Start=0,Day=0,Period=0;
    In<<Tag<<WorldSeed<<Myr<<Light<<Start<<Day<<Period<<N;
    if(Tag!=Format||WorldSeed!=Seed||Myr!=Age||Light!=Star||N!=Tracks.Num()||Period!=Year||
        !FMath::IsFinite(Start)||!FMath::IsFinite(Day)||Day<Start)return false;
    TArray<FCrossing> Loaded;
    for(const auto& C:Tracks){
        uint32 Key=0;auto& NewRoute=Loaded.AddDefaulted_GetRef();auto& L=NewRoute.Life;In<<Key<<L;
        if(In.IsError()||Key!=C.Key||L.Founders!=C.Life.Founders||!L.Valid()||!FamilyRecord(In,NewRoute))return false;
    }
    In<<Sum;
    if(In.IsError()||!In.AtEnd()||Sum!=FCrc::MemCrc32(Bytes.GetData(),Bytes.Num()-4))return false;
    Epoch=Start;Through=Day;
    for(int I=0;I<N;I++){
        auto& C=Tracks[I];
        C.Life=MoveTemp(Loaded[I].Life);C.Members=C.Life.Elk.Num();
        C.Kin=MoveTemp(Loaded[I].Kin);C.Patients=MoveTemp(Loaded[I].Patients);
    }
    Dirty=false;return true;
}
}

void AGenesis::SettleRanges()
{
    if(!LiveRanges||!Migration||Migration->Year>0||Migration->Tracks.IsEmpty())return;
    auto& Map=*Migration;
    Map.Settle(SystemDays,Poses[ActiveWorld].YearDays);
    if(Director)return; // Offline captures use the same rules with isolated state.
    Map.File=FPaths::ProjectSavedDir()/TEXT("SaveGames")/
        FString::Printf(TEXT("Ranges_%d_%d_%016llx_%016llx.bin"),Seed,ActiveWorld,
            std::bit_cast<uint64>(Map.Age),std::bit_cast<uint64>(Map.Star));
    if(IFileManager::Get().FileExists(*Map.File)){
        if(!Map.Restore()){
            Map.Protected=Map.WriteFailed=true;
            UE_LOG(LogTemp,Warning,TEXT("Incompatible range record preserved %s"),*Map.File);
        }else if(Map.Through>SystemDays){
            SystemDays=Map.Through;AdvanceSystem(0);
        }
    }
    AdvanceRanges(SystemDays);
}
void AGenesis::SaveRanges()
{
    for(const auto& Entry:Ranges){
        if(!Entry.Value)continue;
        auto& Map=*Entry.Value;
        if(Map.Year<=0||Map.File.IsEmpty()||Map.Protected)continue;
        Map.WriteFailed=!Map.Save();
        if(Map.WriteFailed)UE_LOG(LogTemp,Warning,TEXT("Could not save %s"),*Map.File);
    }
}
void AGenesis::AdvanceRanges(double Day)
{
    if(!LiveRanges)return;
    for(const auto& Entry:Ranges){
        if(!Entry.Value||Entry.Value->Year<=0)continue;
        auto& Map=*Entry.Value;
        const int Before=Map.Tracks[0].Life.Step;
        Map.Graze(Day);
        if(Before!=Map.Tracks[0].Life.Step&&Map.Dirty&&!Map.File.IsEmpty()&&!Map.Protected&&(Map.WriteFailed=!Map.Save()))
            UE_LOG(LogTemp,Warning,TEXT("Could not save %s"),*Map.File);
    }
}
void AGenesis::RemoveWolves()
{
    if(!Migration||Migration->Year<=0||Migration->Winter||DayWatch)return;
    for(auto& C:Migration->Tracks)C.Life.RemovePack();
    Migration->Dirty=true;PackView=false;SaveRanges();
}
void AGenesis::RecordEncounter()
{
    using namespace Biosphere;
    if(!DayWatch||!DayWatch->Surveyed||!Migration||Migration->Year<=0||!Migration->Tracks.IsValidIndex(Follow))return;
    auto& C=Migration->Tracks[Follow];
    auto& L=C.Life;
    auto& D=DayWatch->Now;
    const double Meal=FMath::Min(L.Grass,D.Grazed+D.HerdGrazed);
    L.Grass-=Meal;L.Rations+=Meal;
    for(int I=0;I<D.Count;I++){
        const auto& A=D.Life[I];
        if(A.Local())continue;
        const bool Pack=D.Hunter(I);
        const int Slot=A.Slot-(Pack?C.Members:0);
        auto& Group=Pack?L.Wolves:L.Elk;
        if(!Group.IsValidIndex(Slot)||!Group[Slot].Alive())continue;
        auto& Resident=Group[Slot];
        Resident.Damage=FMath::Max(Resident.Damage,float(1.-A.Trauma.Blood));
        if(A.Act!=EAct::Dead)continue;
        Resident.Id=0;
        if(Pack)++L.PackLost;
        else{
            ++L.Hunted;
            for(auto& P:C.Patients)if(P.Slot==Slot){P.DeathDay=SystemDays;P.Cause=ELoss::Predation;}
            for(auto& K:C.Kin)if(K.Slot==Slot&&!K.Lost){K.Lost=SystemDays;K.Cause=ELoss::Predation;}
        }
    }
    Migration->Dirty=true;
    AdvanceRanges(SystemDays);
    SaveRanges();
}
