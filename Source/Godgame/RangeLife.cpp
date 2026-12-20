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
int FRangeLife::Index(bool Wolf,int Id)const
{
    if(Id<=0)return INDEX_NONE;
    return (Wolf?Wolves:Elk).IndexOfByPredicate([Id](const FRangeAnimal& A){return A.Id==Id;});
}
// Founder souls and inherited souls draw from their own streams, so adding
// souls leaves the founding roster and its ids where they were.
static constexpr uint32 SoulSalt=0x5f0e17c3u;
// Sex is drawn once, at birth, from a stream keyed by the route and the id.
static bool BornMale(uint32 Key,int Id)
{
    FRandomStream Sex(Key^0x53455821u^uint32(Id)*0x9e3779b9u);
    return Sex.FRand()<Pasture.MaleShare;
}
void FRangeLife::Start(int Count,uint32 Key)
{
    if(Active()||Count<=0)return;
    const auto& Souls=FFaunaSouls::Shared();
    FRandomStream Dice(Key^SoulSalt);
    Founders=Count;Grass=Count*Pasture.StorageSteps;
    for(int I=0;I<Count;I++){
        FRangeAnimal A{Next++,0,0,I?-Pasture.AdultSteps:0};
        A.Soul=Souls.Founder(EFaunaKind::Elk,Dice);
        A.Male=BornMale(Key,A.Id);
        Elk.Add(A);
    }
    // The founding newborn's mother is the first adult cow.
    for(int I=1;I<Count;I++)if(!Elk[I].Male){Elk[0].Parent=Elk[I].Id;break;}
    for(int I=0;I<RangeRules.PackCount*RangeRules.PackSize;I++){
        FRangeAnimal W{Next++,0,0,-Pasture.AdultSteps};
        W.Soul=Souls.Founder(EFaunaKind::Wolf,Dice);
        W.Male=BornMale(Key,W.Id);
        Wolves.Add(W);
    }
}
// Every death goes through here: the ledger, the counters and the marked
// animal and family records all hear of it with its cause and killer.
static void Bury(FRangeLife& L,FCrossing& Route,bool Wolf,int Slot,ELoss Cause,int By,double Date)
{
    auto& A=(Wolf?L.Wolves:L.Elk)[Slot];
    if(!A.Alive())return;
    if(L.Tally)++(Wolf?L.Tally->WolfDeaths:L.Tally->ElkDeaths)[int(Cause)][FHuntTally::Third(A.Soul)];
    L.Dead.Add({A.Id,By,L.Step,Cause,Wolf});
    if(L.Dead.Num()>HuntLaw.LedgerSize)L.Dead.RemoveAt(0,L.Dead.Num()-HuntLaw.LedgerSize,EAllowShrinking::No);
    A.Id=0;
    if(Wolf){
        if(Cause==ELoss::Taken)++L.PackTaken;else ++L.PackLost;
        return;
    }
    switch(Cause){
    case ELoss::Predation:++L.Hunted;break;
    case ELoss::Starved:++L.Starved;break;
    case ELoss::Taken:++L.Taken;break;
    default:++L.Lost;break;
    }
    for(auto& P:Route.Patients)if(P.Slot==Slot&&P.DeathDay==DBL_MAX){P.DeathDay=Date;P.Cause=Cause;}
    for(auto& K:Route.Kin)if(K.Slot==Slot&&!K.Lost){K.Lost=Date;K.Cause=Cause;}
}
void FRangeLife::RemovePack()
{
    FCrossing None;
    for(int I=0;I<Wolves.Num();I++)if(Wolves[I].Alive())Bury(*this,None,true,I,ELoss::Removed,0,0);
}
static double HungerOf(const FRangeAnimal& W,int Pack,double Food)
{
    const double Fed=Pack?FMath::Min(1.,Food/Pack/Pasture.PackRation):0.;
    return FMath::Clamp(1.-Fed+W.Lean*HuntLaw.HungerPerLean,0.,1.);
}
static bool Hunts(const FRangeAnimal& W,double Hunger)
{
    const auto& S=FFaunaSouls::Shared();
    const FFaunaOffer Offers[]={
        {EFaunaAct::Hunt,S.Worth(EFaunaAct::Hunt,FMath::RoundToInt(FaunaLaw.HungerQ*Hunger-FaunaLaw.WolfWoundQ*W.Damage))},
        {EFaunaAct::Rest,S.Worth(EFaunaAct::Rest,FMath::RoundToInt(FaunaLaw.HungerQ*(1.-Hunger)))}};
    return S.Choose(W.Soul,Offers)==EFaunaAct::Hunt;
}
double FRangeLife::Hunger(const FRangeAnimal& W)const{return HungerOf(W,Living(true),LocalFood);}
bool FRangeLife::WillHunt(const FRangeAnimal& W)const{return W.Alive()&&Hunts(W,Hunger(W));}
// How easy an elk is to bring down, as its hunters judge it from its body
// (age, wounds, lameness, hunger) and its soul (the cautious notice sooner).
static double Exposure(const FCrossing& Route,const FRangeAnimal& B,int Slot,int Step,double Date,double Year)
{
    const auto& L=HuntLaw;
    const int Age=Step-B.Born;
    const double Young=FMath::Max(0.,1.-double(Age)/Pasture.AdultSteps);
    const double Old=FMath::Max(0.,double(Age-L.OldSteps)/L.OldSteps);
    double Lame=B.Damage;
    if(!Route.Patients.IsEmpty())Lame+=1.-Route.Health(Slot,Date,Year).Walk;
    const double Lean=FMath::Min(1.,double(B.Lean)/Pasture.LeanSteps);
    return (1.+L.YoungExposure*Young+L.OldExposure*Old+L.WoundExposure*Lame+L.LeanExposure*Lean)/(1.+L.CautionCover*Caution(B.Soul));
}
void FRangeLife::Advance(int Goal,FCrossing& Route,double Origin,double Year)
{
    const uint32 Key=Route.Key;
    const float Dry=Route.Dryness;
    const auto& R=Pasture;
    const auto& H=HuntLaw;
    const auto& Souls=FFaunaSouls::Shared();
    TArray<int> Herd; // living elk this step, in a shuffled order
    Herd.Reserve(Elk.Num());
    TArray<TPair<double,int>> Scramble; // grazing order keys when grass is short
    while(Step<Goal){
        if(!Living()&&!Living(true)&&Cover()>=1.){Step=Goal;break;}
        FRandomStream Dice(Key+uint32(++Step)*0x9e3779b9u);
        const double Capacity=Founders*R.StorageSteps;
        Grass=FMath::Min(Capacity,Grass+Capacity*R.Regrowth*(Cover()+R.SeedBank)*(1.-Cover())*(1.-R.SeedBank*Dry));
        const double Date=Origin+Step*Year/R.StepsPerYear;
        Herd.Reset();
        for(int I=0;I<Elk.Num();I++)if(Elk[I].Alive())Herd.Add(I);
        for(int I=Herd.Num()-1;I>0;--I)Herd.Swap(I,Dice.RandRange(0,I));
        for(auto* Group:{&Elk,&Wolves})for(auto& A:*Group)if(A.Alive())A.Damage=FMath::Max(0.f,A.Damage-H.HealPerStep);
        // Classes an elk is counted in, for a check's tally.
        auto Classes=[&](int Slot,int64* Out[4]){
            const auto& B=Elk[Slot];
            const int Age=Step-B.Born;
            auto* T=Tally;
            const bool Hurt=B.Damage>0||(!Route.Patients.IsEmpty()&&Route.Health(Slot,Date,Year).Walk<1.);
            Out[0]=T->Age[Age<R.AdultSteps?0:Age>=H.OldSteps?2:1];
            Out[1]=T->Wound[Hurt];Out[2]=T->Lean[B.Lean>0];Out[3]=T->Soul[FHuntTally::Third(B.Soul)];
        };
        auto Tick=[&](int Slot,int Column){
            if(!Tally)return;
            int64* Rows[4];Classes(Slot,Rows);
            for(auto* Row:Rows)++Row[Column];
        };
        if(Tally){
            for(const auto& W:Wolves)if(W.Alive())++Tally->WolfSteps[FHuntTally::Third(W.Soul)];
            for(int I:Herd)++Tally->ElkSteps[FHuntTally::Third(Elk[I].Soul)];
        }
        // Each wolf weighs its hunger against rest through its own soul.
        const int Pack=Living(true);
        TArray<int,TInlineAllocator<16>> Hunters;
        for(int I=0;I<Wolves.Num();I++){
            const auto& W=Wolves[I];
            if(!W.Alive())continue;
            const double Hunger=HungerOf(W,Pack,LocalFood);
            const bool Go=Hunts(W,float(Hunger));
            if(Go)Hunters.Add(I);
            if(Go&&Tally)++Tally->Hunts[FHuntTally::Third(W.Soul)];
            // A decision note carries the chosen act (hunt or rest); an attempt note the victim's answer.
            if(Notes){FHuntNote N;N.Step=Step;N.Hunter=W.Id;N.Hunted=Go;N.Hunger=float(Hunger);N.HunterSoul=W.Soul;N.Damage=W.Damage;
                N.Act=Go?EFaunaAct::Hunt:EFaunaAct::Rest;Notes->Add(N);}
        }
        // Elk at risk: those of a range where some wolf hunts this step.
        if(Tally&&!Hunters.IsEmpty())for(int I:Herd)Tick(I,FHuntTally::AtRisk);
        int Kills=0;
        for(int K=0;K<Hunters.Num()&&!Herd.IsEmpty();K++){
            const int Lead=Hunters[(K+Step)%Hunters.Num()];
            auto& W=Wolves[Lead];
            if(!W.Alive())continue;
            FHuntNote N;N.Step=Step;N.Hunter=W.Id;N.Hunted=true;N.HunterSoul=W.Soul;
            N.Hunger=float(HungerOf(W,Pack,LocalFood));
            if(Tally)++Tally->Led[FHuntTally::Third(W.Soul)];
            int Helper=INDEX_NONE;
            for(int J=1;J<Hunters.Num()&&H.AssistMax>0;J++){
                const int M=Hunters[(K+Step+J)%Hunters.Num()];
                if(M/RangeRules.PackSize!=Lead/RangeRules.PackSize||!Wolves[M].Alive())continue;
                Helper=M;break;
            }
            if(Helper>=0)N.Helper=Wolves[Helper].Id;
            // A thinner herd is harder to find. A search that finds nothing is still a hunt.
            N.Found=Dice.FRand()<FMath::Min(1.,double(Herd.Num())/Founders);
            if(!N.Found){if(Notes)Notes->Add(N);continue;}
            int At=INDEX_NONE;
            double Most=-1;
            for(int M=0;M<H.MeetSample;M++){
                const int Pick=Dice.RandRange(0,Herd.Num()-1);
                Tick(Herd[Pick],FHuntTally::Met);
                const double E=Exposure(Route,Elk[Herd[Pick]],Herd[Pick],Step,Date,Year);
                if(E>Most){Most=E;At=Pick;}
            }
            const int Victim=Herd[At];
            auto& B=Elk[Victim];
            Tick(Victim,FHuntTally::Chosen);
            const bool Young=Step-B.Born<R.AdultSteps;
            const int Mother=Young?Herd.IndexOfByPredicate([&](int I){return Elk[I].Id==B.Parent&&Step-Elk[I].Born>=R.AdultSteps;}):INDEX_NONE;
            double Factor=H.FleeExposure;
            if(Mother>=0){
                // The mother answers first; the young hides behind a mother who stands.
                const FFaunaOffer Stand[]={{EFaunaAct::Guard,Souls.Worth(EFaunaAct::Guard,0)},{EFaunaAct::Leave,Souls.Worth(EFaunaAct::Leave,0)}};
                N.Guard=Souls.Choose(Elk[Herd[Mother]].Soul,Stand);
                const bool Guarded=N.Guard==EFaunaAct::Guard;
                const FFaunaOffer Escape[]={{EFaunaAct::Hide,Souls.Worth(EFaunaAct::Hide,Guarded?NurseryLaw.DefenceBonus:0)},{EFaunaAct::Bolt,Souls.Worth(EFaunaAct::Bolt,0)}};
                N.Act=Souls.Choose(B.Soul,Escape);
                Factor=(N.Act==EFaunaAct::Hide?H.HideExposure:H.BoltExposure)*(Guarded?H.GuardExposure:H.LeaveExposure);
            }else{
                // Antlers make a charge possible; the soul decides whether to use them.
                const bool Crowned=FRangeRules::Antlered(false,B.Male,Step-B.Born,R.AdultSteps)&&B.Damage<H.BraceDamage;
                TArray<FFaunaOffer,TInlineAllocator<2>> Offers{{EFaunaAct::Flee,Souls.Worth(EFaunaAct::Flee,0)}};
                if(Crowned)Offers.Add({EFaunaAct::Charge,Souls.Worth(EFaunaAct::Charge,0)});
                N.Act=Souls.Choose(B.Soul,Offers);
                Factor=N.Act==EFaunaAct::Charge?H.ChargeExposure:H.FleeExposure;
            }
            N.Victim=B.Id;N.VictimSoul=B.Soul;N.Age=Step-B.Born;N.Damage=B.Damage;N.Exposure=float(Most*Factor);
            // A defended quarry: the lead wolf, then its packmate, press on or
            // withdraw by soul, hunger and the defenders (the wolf-crowd row).
            const bool Defended=N.Act==EFaunaAct::Charge||N.Guard==EFaunaAct::Guard;
            double Strength=1.-W.Damage;
            if(Defended){
                const double Defence=(1.+H.FormationNeighbours*FMath::Min(1.,double(Herd.Num())/Founders))*NurseryLaw.AdultPower;
                N.Lead=PressOrWithdraw(W.Soul,NurseryLaw.Jaw*(1.+(Helper>=0?NurseryLaw.Backup:0.)),Defence,N.Hunger);
                if(Tally)++(N.Lead==EFaunaAct::Press?Tally->Pressed:Tally->Withdrew)[FHuntTally::Third(W.Soul)];
                if(N.Lead==EFaunaAct::Withdraw){if(Notes)Notes->Add(N);continue;}
                if(Helper>=0){
                    const auto& Mate=Wolves[Helper];
                    N.Help=PressOrWithdraw(Mate.Soul,NurseryLaw.Jaw*(1.+NurseryLaw.Backup),Defence,HungerOf(Mate,Pack,LocalFood));
                    if(Tally)++(N.Help==EFaunaAct::Press?Tally->Pressed:Tally->Withdrew)[FHuntTally::Third(Mate.Soul)];
                    if(N.Help==EFaunaAct::Press)Strength+=H.AssistShare*(1.-Mate.Damage);
                }
            }else if(Helper>=0)Strength+=H.AssistShare*(1.-Wolves[Helper].Damage);
            N.Killed=Dice.FRand()<1.-FMath::Exp(-H.KillRate*Strength*Most*Factor);
            if(N.Killed){
                Tick(Victim,FHuntTally::Killed);
                if(Tally)++Tally->Kills[FHuntTally::Third(W.Soul)];
                Bury(*this,Route,false,Victim,ELoss::Predation,W.Id,Date);
                Herd.RemoveAt(At,EAllowShrinking::No);
                ++Kills;
            }else{
                const bool Struck=(N.Act==EFaunaAct::Charge&&Dice.FRand()<H.ChargeWoundChance)||
                    (N.Guard==EFaunaAct::Guard&&Dice.FRand()<H.GuardWoundChance);
                if(Struck){
                    N.HunterWounded=true;
                    if(Tally)++Tally->Wounded[FHuntTally::Third(W.Soul)];
                    W.Damage=FMath::Min(1.f,W.Damage+H.HunterWound);
                    if(W.Damage>=1.f)Bury(*this,Route,true,Lead,ELoss::Wounds,Mother>=0?Elk[Herd[Mother]].Id:B.Id,Date);
                }
                if(Dice.FRand()<H.EscapeWoundChance){
                    N.VictimWounded=true;
                    B.Damage=FMath::Min(1.f,B.Damage+H.VictimWound);
                    // A marked animal keeps the bite in its body record.
                    for(auto& P:Route.Patients)if(P.Slot==Victim&&P.DeathDay==DBL_MAX){
                        int Legs[UE_ARRAY_COUNT(Organs)],Count=0;
                        for(int O=0;O<UE_ARRAY_COUNT(Organs);O++)if(Organs[O].Fore)Legs[Count++]=O;
                        if(Count)P.Record({Date,Legs[Dice.RandRange(0,Count-1)],ECase::Wound},Year);
                    }
                    if(B.Damage>=1.f){
                        Bury(*this,Route,false,Victim,ELoss::Wounds,W.Id,Date);
                        Herd.RemoveAt(At,EAllowShrinking::No);
                    }
                }
            }
            if(Notes)Notes->Add(N);
        }
        auto Feed=[&](bool Wolf,int Slot,bool Fed){
            auto& A=(Wolf?Wolves:Elk)[Slot];
            A.Lean=Fed?FMath::Max(0,A.Lean-1):A.Lean+1;
            const bool Hungry=A.Lean>=R.LeanSteps;
            const double Risk=Wolf?R.PackMortality:Step-A.Born<R.AdultSteps?R.CalfLoss:R.AdultMortality;
            if(!Hungry&&Dice.FRand()>=Risk/R.StepsPerYear)return;
            Bury(*this,Route,Wolf,Slot,Hungry?ELoss::Starved:ELoss::Natural,0,Date);
        };
        // Short grass: the scramble order weighs each elk's biting time.
        double Demand=0;
        for(int I:Herd)if(Elk[I].Alive())Demand+=Step-Elk[I].Born<R.AdultSteps?R.CalfRation:1.;
        if(Demand>Grass&&Herd.Num()>1){
            Scramble.Reset();
            for(int I:Herd)Scramble.Add({FMath::Loge(FMath::Max(1.e-12,double(Dice.FRand())))/GrazeLaw.Biting(Caution(Elk[I].Soul)),I});
            Scramble.Sort([](const TPair<double,int>& A,const TPair<double,int>& B){return A.Key>B.Key||(A.Key==B.Key&&A.Value<B.Value);});
            for(int K=0;K<Herd.Num();K++)Herd[K]=Scramble[K].Value;
        }
        for(int I:Herd){
            auto& A=Elk[I];
            if(!A.Alive())continue;
            const double Need=Step-A.Born<R.AdultSteps?R.CalfRation:1.;
            const double Meal=FMath::Min(Grass,Need);
            Grass-=Meal;Rations+=Meal;
            Feed(false,I,Meal>=Need);
        }
        // A kill is divided across the pack. Fractional leftovers carry to the next hunt.
        LocalFood=FMath::Min(double(Pack),LocalFood+Kills);
        for(int I=0;I<Wolves.Num();I++){
            const int Slot=(I+Step)%Wolves.Num();
            if(!Wolves[Slot].Alive())continue;
            const double Meal=FMath::Min(LocalFood,R.PackRation);
            LocalFood-=Meal;
            Feed(true,Slot,Meal>=R.PackRation);
        }
        for(auto& P:Route.Patients)if(P.DeathDay==DBL_MAX&&Elk.IsValidIndex(P.Slot)){
            if(Elk[P.Slot].Alive()&&P.At(Date,Year).Expired)Bury(*this,Route,false,P.Slot,ELoss::Natural,0,Date);
            if(!Elk[P.Slot].Alive())P.DeathDay=Date;
        }
        for(auto& K:Route.Kin)if(!K.Lost&&!Elk[K.Slot].Alive())K.Lost=Date;
        if(Step%R.StepsPerYear)continue;
        // A fed adult female and a fed adult male of the group make a young;
        // it inherits both parents' souls, and its sex is its own draw.
        auto Breed=[&](TArray<FRangeAnimal>& Group,EFaunaKind Kind,int& Births,double Chance,int Limit){
            TArray<int> Mothers,Sires,Vacant;
            for(int I=0;I<Group.Num();I++){
                const auto& A=Group[I];
                if(!A.Alive()){
                    if(&Group==&Elk&&Route.Patients.ContainsByPredicate([I](const auto& P){return P.Slot==I;}))continue;
                    Vacant.Add(I);
                }
                else if(!A.Lean&&Step-A.Born>=R.AdultSteps)(A.Male?Sires:Mothers).Add(I);
            }
            if(Mothers.IsEmpty()||Sires.IsEmpty())return;
            for(int K=0;K<Mothers.Num();K++)if(Dice.FRand()<Chance){
                if(Vacant.IsEmpty()&&Group.Num()>=Limit)break;
                const int Sire=Sires[Dice.RandRange(0,Sires.Num()-1)];
                FRangeAnimal Child{Next++,Group[Mothers[K]].Id,Group[Sire].Id,Step};
                Child.Soul=Souls.Child(Kind,Group[Mothers[K]].Soul,Group[Sire].Soul,Dice);
                Child.Male=BornMale(Key,Child.Id);
                const int Slot=Vacant.IsEmpty()?Group.Add(Child):Vacant.Pop(EAllowShrinking::No);
                Group[Slot]=Child;
                if(&Group==&Elk)for(const auto& P:Route.Patients)if(Elk[P.Slot].Id==Child.Parent){
                    FRecruit Kid;Kid.Slot=Slot;Kid.Parent=P.Slot;Kid.Born=Date;Kid.Thrift=P.Thrift;
                    Route.Kin.Add(Kid);
                }
                ++Births;
            }
        };
        Breed(Elk,EFaunaKind::Elk,Calves,R.AnnualCalves,R.MaxSlots);
        Breed(Wolves,EFaunaKind::Wolf,Pups,R.AnnualPups,RangeRules.PackSize*RangeRules.PackCount);
    }
}
bool FRangeLife::Valid()const
{
    if(!Active()||Step<0||Step>MAX_int32-RangeRules.MaxGenerations||Next<1||Grass<0||!FMath::IsFinite(Grass)||Cover()>1.000001||
       !FMath::IsFinite(Rations)||!FMath::IsFinite(LocalFood)||Rations<0||LocalFood<0)return false;
    if(Elk.Num()<Founders||Wolves.Num()!=RangeRules.PackCount*RangeRules.PackSize||
       Calves<0||Pups<0||Hunted<0||Starved<0||Lost<0||PackLost<0||Taken<0||PackTaken<0||
       int64(Founders)+Wolves.Num()+Calves+Pups+1!=Next||Dead.Num()>HuntLaw.LedgerSize)return false;
    TSet<int> Seen;
    for(auto* Group:{&Elk,&Wolves})for(const auto& A:*Group){
        if(A.Id<0||A.Id>=Next||A.Parent<0||A.Parent>=Next||A.Sire<0||A.Sire>=Next||A.Born>Step||A.Lean<0||
           !FMath::IsFinite(A.Damage)||A.Damage<0||A.Damage>1)return false;
        for(int Q:A.Soul.Q)if(Q<-1000||Q>1000)return false;
        if(A.Alive()){if(Seen.Contains(A.Id))return false;Seen.Add(A.Id);}
    }
    for(const auto& D:Dead)
        if(D.Id<=0||D.Id>=Next||Seen.Contains(D.Id)||D.Step<0||D.Step>Step||D.Cause<=ELoss::None||D.Cause>=ELoss::Count)return false;
    return int64(Founders)+Calves-Hunted-Starved-Lost-Taken==Living()&&
        int64(RangeRules.PackCount*RangeRules.PackSize)+Pups-PackLost-PackTaken==Living(true);
}
FArchive& operator<<(FArchive& Ar,FRangeLife& L)
{
    Ar<<L.Founders<<L.Step<<L.Next<<L.Calves<<L.Pups<<L.Hunted<<L.Starved<<L.Lost<<L.PackLost<<L.Taken<<L.PackTaken
      <<L.Grass<<L.Rations<<L.LocalFood;
    for(auto* Group:{&L.Elk,&L.Wolves}){
        int N=Group->Num();Ar<<N;
        if(N<0||N>Pasture.MaxSlots){Ar.SetError();return Ar;}
        if(Ar.IsLoading())Group->SetNum(N);
        for(auto& A:*Group)Ar<<A;
    }
    int Deaths=L.Dead.Num();Ar<<Deaths;
    if(Deaths<0||Deaths>HuntLaw.LedgerSize){Ar.SetError();return Ar;}
    if(Ar.IsLoading())L.Dead.SetNum(Deaths);
    for(auto& D:L.Dead)Ar<<D;
    return Ar;
}
void FRangeMap::Settle(double Day,double YearDays)
{
    if(Year>0||Tracks.IsEmpty()||YearDays<=0)return;
    Epoch=Through=Day;Year=YearDays;
    for(auto& C:Tracks)C.Life.Start(C.Members,C.Key);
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
        if(!C.Life.Elk.IsValidIndex(P.Slot)||Cases<1||Cases>VitalLaw.MaxCases||P.Cause>=ELoss::Count||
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
        if(!C.Life.Elk.IsValidIndex(K.Parent)||!C.Life.Elk.IsValidIndex(K.Slot)||K.Parent==K.Slot||K.Cause>=ELoss::Count||
           !FMath::IsFinite(K.Born)||!FMath::IsFinite(K.Lost)||!FMath::IsFinite(K.Thrift))return false;
    }
    return !Ar.IsError();
}
// Version 3: stored souls, sires and the death ledger. Older records are refused and kept.
static constexpr uint32 Format=0x47524134;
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
void FRangeMap::Within(const AGenesis& P,FVector Place,double RadiusM,bool Wolves,TArray<FRangeContact>& Out) const
{
    Out.Reset();
    // Every member is placed and measured: a village asks on events, not every frame.
    for(int T=0;T<Tracks.Num();T++){
        const auto& C=Tracks[T];
        if(!C.Life.Active())continue;
        const auto H=Locate(P,T);
        const auto& Group=Wolves?C.Life.Wolves:C.Life.Elk;
        for(int Slot=0;Slot<Group.Num();Slot++){
            const auto& A=Group[Slot];
            if(!A.Alive())continue;
            const auto M=C.Member(P,H,Wolves?C.Members+Slot:Slot);
            const double Gap=FVector::Dist(M.Position,Place);
            if(Gap>RadiusM)continue;
            FRangeContact Found;
            Found.Track=T;Found.Slot=Slot;Found.Id=A.Id;Found.Wolf=Wolves;Found.DistanceM=Gap;
            Found.AgeSteps=C.Life.Step-A.Born;Found.Damage=A.Damage;
            Found.Hunger=Wolves?float(C.Life.Hunger(A)):0.f;
            Out.Add(Found);
        }
    }
    Out.StableSort([](const FRangeContact& A,const FRangeContact& B){return A.DistanceM<B.DistanceM;});
}
void FRangeMap::Threats(const AGenesis& P,FVector Place,double RadiusM,TArray<FRangeContact>& Out) const
{
    Within(P,Place,RadiusM,true,Out);
    Out.RemoveAll([&](const FRangeContact& C){return !Tracks[C.Track].Life.WillHunt(Tracks[C.Track].Life.Wolves[C.Slot]);});
    Out.StableSort([](const FRangeContact& A,const FRangeContact& B){return A.Hunger>B.Hunger;});
}
bool FRangeMap::Take(int Track,bool Wolf,int Id,int Hunter)
{
    if(!Tracks.IsValidIndex(Track)||Year<=0)return false;
    auto& C=Tracks[Track];
    const int Slot=C.Life.Index(Wolf,Id);
    if(Slot<0||!C.Life.Active())return false;
    Bury(C.Life,C,Wolf,Slot,ELoss::Taken,Hunter,Through);
    Dirty=true;
    return true;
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
    // The id of whoever last struck a subject, when it is a range animal.
    auto Killer=[&](const FSubject& A){
        if(!D.Life.IsValidIndex(A.LastAttacker))return 0;
        const auto& K=D.Life[A.LastAttacker];
        if(K.Local()||K.Slot<0)return 0;
        const bool Pack=D.Hunter(A.LastAttacker);
        const auto& Group=Pack?L.Wolves:L.Elk;
        const int Slot=K.Slot-(Pack?C.Members:0);
        return Group.IsValidIndex(Slot)?Group[Slot].Id:0;
    };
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
        const int By=Killer(A);
        Bury(L,C,Pack,Slot,Pack?ELoss::Wounds:By?ELoss::Predation:ELoss::Wounds,By,SystemDays);
    }
    Migration->Dirty=true;
    AdvanceRanges(SystemDays);
    SaveRanges();
}
