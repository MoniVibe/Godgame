#include <bit>
#include "Genesis.h"
#include "SmallGame.h"
#include "TrailHabitat.h"
#include "Diet.h"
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
    Trail.Settle(Key,Step);
    for(int I=0;I<Count;I++){
        FRangeAnimal A{Next++,0,0,I?-Pasture.AdultSteps:0};
        A.Soul=Souls.Founder(EFaunaKind::Elk,Dice);
        A.Gut=DietLaw.Founder(Key^A.Id,false);
        A.Male=BornMale(Key,A.Id);
        Elk.Add(A);
    }
    // The founding newborn's mother is the first adult cow.
    for(int I=1;I<Count;I++)if(!Elk[I].Male){Elk[0].Parent=Elk[I].Id;break;}
    for(int I=0;I<RangeRules.PackCount*RangeRules.PackSize;I++){
        FRangeAnimal W{Next++,0,0,-Pasture.AdultSteps};
        W.Soul=Souls.Founder(EFaunaKind::Wolf,Dice);
        W.Gut=DietLaw.Founder(Key^W.Id,true);
        W.Male=BornMale(Key,W.Id);
        Wolves.Add(W);
    }
}
// Wolf identities follow the animal, never a reusable pack slot. Its birth
// route and a possible second route both know it by a local number. It may
// already have bred on its natal trail in the spring that it left.
static uint64 WolfId(uint32 Route,int Local)
{
    return Local>0?(uint64(Route)<<32)|uint32(Local):0;
}
static FNatalTrail OriginOf(const FRangeLife& L,int Local)
{
    if(const auto* Arrival=L.Abroad.FindByPredicate([&](const auto& A){return A.Local==Local;}))return *Arrival;
    return {Local};
}
static uint64 BirthKey(uint32 Route,const FNatalTrail& A)
{
    return A.Native?WolfId(A.Home,A.Native):WolfId(Route,A.Local);
}
static FWolfFate LifeOf(const FRangeLife& L,const FRangeAnimal& A)
{
    return {OriginOf(L,A.Id),A.Parent,A.Sire,A.Born,INDEX_NONE,int16(A.Soul[ESoulAxis::Bold]),A.Male};
}
uint64 FCrossing::WolfKey(int Slot) const
{
    if(!Life.Wolves.IsValidIndex(Slot)||!Life.Wolves[Slot].Alive())return 0;
    return BirthKey(Key,OriginOf(Life,Life.Wolves[Slot].Id));
}
uint64 FRangeMap::WolfKey(int Track,int Slot) const
{
    return Tracks.IsValidIndex(Track)?Tracks[Track].WolfKey(Slot):0;
}
bool FRangeMap::WolfHistoryPartial() const
{
    for(const auto& C:Tracks){
        const auto& L=C.Life;
        if(L.EarlierWolves||L.Abroad.ContainsByPredicate([](const auto& A){return A.Moved==INDEX_NONE;})||
           L.WolfFates.ContainsByPredicate([](const auto& A){return A.Identity.Native&&A.Identity.Moved==INDEX_NONE;}))return true;
    }
    return false;
}
// Resolve a parent's number as used on the pup's birth route. A wolf that
// emigrated after breeding has its original number in the pup's record.
static uint64 ParentKey(const FRangeMap& Map,int Home,int Local)
{
    if(!Local)return 0;
    const auto& C=Map.Tracks[Home];
    const auto& L=C.Life;
    for(const auto& A:L.Abroad)if(A.Local==Local)return BirthKey(C.Key,A);
    for(const auto& A:L.WolfFates)if(A.Identity.Local==Local)return BirthKey(C.Key,A.Identity);
    const uint64 Key=WolfId(C.Key,Local);
    if(!L.EarlierWolves||L.Index(true,Local)>=0)return Key;
    for(const auto& Route:Map.Tracks){
        for(const auto& A:Route.Life.Abroad)if(A.Home==C.Key&&A.Native==Local)return Key;
        for(const auto& A:Route.Life.WolfFates)if(A.Identity.Home==C.Key&&A.Identity.Native==Local)return Key;
    }
    return 0; // an unavailable record, never a guessed parent
}
bool FRangeMap::WolfStory(uint64 Key,FWolfStory& Out) const
{
    Out={};
    if(!Key)return false;
    const int Home=Tracks.IndexOfByPredicate([&](const auto& C){return C.Key==uint32(Key>>32);});
    if(Home==INDEX_NONE)return false;
    auto Read=[&](int Track,int Slot,const FWolfFate& A){
        Out={Key,ParentKey(*this,Home,A.Parent),ParentKey(*this,Home,A.Sire),Home,Track,Slot,A.Identity.Local,
             A.Born,A.Identity.Moved,A.Died,A.Bold,A.Male,A.Cause};
        return true;
    };
    // The live roster is small. Only consult the archive after the wolf dies.
    for(int T=0;T<Tracks.Num();T++){
        const auto& L=Tracks[T].Life;
        for(int I=0;I<L.Wolves.Num();I++)if(Tracks[T].WolfKey(I)==Key)return Read(T,I,LifeOf(L,L.Wolves[I]));
    }
    for(int T=0;T<Tracks.Num();T++)for(const auto& A:Tracks[T].Life.WolfFates)
        if(BirthKey(Tracks[T].Key,A.Identity)==Key)return Read(T,INDEX_NONE,A);
    return false;
}
template<typename F>
static void EachWolf(const TArray<FCrossing>& Routes,F Visit)
{
    for(const auto& C:Routes){
        for(const auto& W:C.Life.Wolves)if(W.Alive())Visit(C,LifeOf(C.Life,W));
        for(const auto& A:C.Life.WolfFates)Visit(C,A);
    }
}
// Build the reverse links only on demand. Walk both parents and deduplicate
// by birth identity, including when branches meet again many generations on.
static void FamilyOf(const FRangeMap& Map,uint64 Key,bool Direct,TArray<uint64>& Out)
{
    Out.Reset();
    FWolfStory Root;
    if(!Map.WolfStory(Key,Root))return;
    struct FChild{uint64 Birth,Local;int Born;bool Alive;};
    const uint64 RootLocal=WolfId(Map.Tracks[Root.Track].Key,Root.LocalId);
    TMultiMap<uint64,FChild> Links;
    EachWolf(Map.Tracks,[&](const FCrossing& C,const FWolfFate& A){
        const uint64 Birth=BirthKey(C.Key,A.Identity);
        for(int Parent:{A.Parent,A.Sire}){
            const uint64 Id=WolfId(uint32(Birth>>32),Parent);
            if(!Id||(Direct&&Id!=Key&&Id!=RootLocal))continue;
            Links.Add(Id,FChild{Birth,WolfId(C.Key,A.Identity.Local),A.Born,A.Died==INDEX_NONE});
        }
    });
    TSet<uint64> Seen;
    Seen.Add(Key);
    TArray<FChild> Generation{{Key,RootLocal,Root.Born,Root.Died==INDEX_NONE}},Next;
    while(!Generation.IsEmpty()){
        Next.Reset();
        auto AddChildren=[&](uint64 Id){
            for(auto It=Links.CreateConstKeyIterator(Id);It;++It){
                const auto& A=It.Value();
                if(Seen.Contains(A.Birth))continue;
                Seen.Add(A.Birth);
                Next.Add(A);
            }
        };
        for(const auto& P:Generation){
            AddChildren(P.Birth);
            if(P.Birth!=P.Local)AddChildren(P.Local);
        }
        Next.Sort([](const auto& A,const auto& B){return A.Born!=B.Born?A.Born<B.Born:A.Birth<B.Birth;});
        for(const auto& A:Next)if(Direct||A.Alive)Out.Add(A.Birth);
        if(Direct)break;
        Swap(Generation,Next);
    }
}
void FRangeMap::WolfChildren(uint64 Key,TArray<uint64>& Out) const{FamilyOf(*this,Key,true,Out);}
void FRangeMap::WolfDescendants(uint64 Key,TArray<uint64>& Out) const{FamilyOf(*this,Key,false,Out);}
// Every death goes through here: the ledger, the counters and the marked
// animal and family records all hear of it with its cause and killer.
static void Bury(FRangeLife& L,FCrossing& Route,bool Wolf,int Slot,ELoss Cause,int By,double Date)
{
    auto& A=(Wolf?L.Wolves:L.Elk)[Slot];
    if(!A.Alive())return;
    if(L.Tally)++(Wolf?L.Tally->WolfDeaths:L.Tally->ElkDeaths)[int(Cause)][FHuntTally::Third(A.Soul)];
    L.Dead.Add({A.Id,By,L.Step,Cause,Wolf});
    if(L.Dead.Num()>HuntLaw.LedgerSize)L.Dead.RemoveAt(0,L.Dead.Num()-HuntLaw.LedgerSize,EAllowShrinking::No);
    if(Wolf){
        if(L.WolfFates.Num()>=HuntLaw.WolfRecords){
            L.WolfFates.RemoveAt(0,1,EAllowShrinking::No);
            ++L.EarlierWolves;
        }
        auto& Fate=L.WolfFates.Add_GetRef(LifeOf(L,A));
        Fate.Died=L.Step;Fate.Cause=Cause;
        if(Fate.Identity.Native){
            L.Abroad.RemoveAll([&](const auto& Entry){return Entry.Local==A.Id;});
            A.Parent=A.Sire=0; // foreign IDs now belong to the completed life
        }
    }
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
static double HungerOf(const FRangeAnimal& W,int Pack,double Food,const FPastureLaw& R)
{
    const double Fed=Pack?FMath::Min(1.,Food/Pack/R.PackRation):0.;
    return FMath::Clamp(1.-Fed+W.Lean*HuntLaw.HungerPerLean,0.,1.);
}
static bool Hunts(const FRangeAnimal& W,int Step,double Hunger)
{
    return W.Alive()&&Step-W.Born>=HuntLaw.FirstHuntSteps&&ChoosesHunt(W.Soul,Hunger,W.Damage);
}
double FRangeLife::Hunger(const FRangeAnimal& W)const{return HungerOf(W,Living(true),LocalFood,Pasture);}
bool FRangeLife::WillHunt(const FRangeAnimal& W)const{return Hunts(W,Step,Hunger(W));}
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
void FRangeLife::Advance(int Goal,FCrossing& Route,double Origin,double Year,const FPastureLaw& R)
{
    const uint32 Key=Route.Key;
    const float Dry=Route.Dryness;
    const auto& H=HuntLaw;
    const auto& Souls=FFaunaSouls::Shared();
    TArray<int> Herd; // living elk this step, in a shuffled order
    Herd.Reserve(Elk.Num());
    TArray<TPair<double,int>> Scramble; // grazing order keys when grass is short
    while(Step<Goal){
        Trail.IntervalS=Year*TrailLaw.SecondsPerDay/R.StepsPerYear;
        Trail.Pass(*this,Key,Trail.IntervalS);
        FRandomStream Dice(Key+uint32(++Step)*0x9e3779b9u);
        const double Capacity=Founders*R.StorageSteps;
        Grass=FMath::Min(Capacity,Grass+Capacity*R.Regrowth*(Cover()+R.SeedBank)*(1.-Cover())*(1.-R.SeedBank*Dry));
        const double Released=FMath::Min(Capacity-Grass,Trail.Litter*DietLaw.Decay);
        Trail.Litter-=Released;Trail.Recycled+=Released;Grass+=Released;
        const double Cycle=FMath::Fmod(Origin/Year+double(Step)/R.StepsPerYear,1.)*Pasture.StepsPerYear;
        const int Base=FMath::FloorToInt(Cycle);
        const int Month=(Base+Pasture.StepsPerYear)%Pasture.StepsPerYear;
        Trail.Forage(*this,Key,FMath::Lerp(Route.SunCycle[Month],
            Route.SunCycle[(Month+1)%Pasture.StepsPerYear],Cycle-Base));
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
            const double Hunger=HungerOf(W,Pack,LocalFood,R);
            const bool Go=Hunts(W,Step,Hunger);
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
            N.Hunger=float(HungerOf(W,Pack,LocalFood,R));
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
                    N.Help=PressOrWithdraw(Mate.Soul,NurseryLaw.Jaw*(1.+NurseryLaw.Backup),Defence,HungerOf(Mate,Pack,LocalFood,R));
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
        const int Fallen=Lost,Famished=Starved;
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
            DietLaw.Spend(A.Gut);
            DietLaw.Eat(A.Gut,false,float(Meal/Need));
            Feed(false,I,Meal>=Need);
        }
        // A kill is divided across the pack. Fractional leftovers carry to the next hunt.
        const double Carrion=R.FallenShare*(Lost-Fallen)+R.StarvedShare*(Starved-Famished);
        LocalFood=FMath::Min(double(Pack),LocalFood+Kills+Carrion);
        for(int I=0;I<Wolves.Num();I++){
            const int Slot=(I+Step)%Wolves.Num();
            if(!Wolves[Slot].Alive())continue;
            const double Need=R.PackRation*(Step-Wolves[Slot].Born<R.AdultSteps?R.PupRation:1.);
            const bool Fed=LocalFood>=Need;
            auto& Gut=Wolves[Slot].Gut;
            DietLaw.Spend(Gut);
            if(Fed||!R.CacheMeat){
                const double Eaten=FMath::Min(LocalFood,Need);
                DietLaw.Eat(Gut,true,float(Eaten/Need));
                LocalFood-=Eaten;
            }
            Feed(true,Slot,Fed);
        }
        for(auto& P:Route.Patients)if(P.DeathDay==DBL_MAX&&Elk.IsValidIndex(P.Slot)){
            if(Elk[P.Slot].Alive()&&P.At(Date,Year).Expired)Bury(*this,Route,false,P.Slot,ELoss::Natural,0,Date);
            if(!Elk[P.Slot].Alive())P.DeathDay=Date;
        }
        for(auto& K:Route.Kin)if(!K.Lost&&!Elk[K.Slot].Alive())K.Lost=Date;
        if(Step%R.StepsPerYear)continue;
        // A fed adult female and a fed adult male of the group make a young;
        // it inherits both parents' souls, and its sex is its own draw.
        auto Breed=[&](TArray<FRangeAnimal>& Group,EFaunaKind Kind,int& Births,double Chance,int Begin,int End,int Litter){
            TArray<int> Mothers,Sires,Vacant;
            for(int I=Begin;I<End;I++){
                const auto& A=Group[I];
                if(!A.Alive()){
                    if(&Group==&Elk&&Route.Patients.ContainsByPredicate([I](const auto& P){return P.Slot==I;}))continue;
                    Vacant.Add(I);
                }
                else if(!A.Lean&&Step-A.Born>=R.AdultSteps&&DietLaw.Weakest(A.Gut)>DietLaw.MinimumStore)
                    (A.Male?Sires:Mothers).Add(I);
            }
            if(Mothers.IsEmpty()||Sires.IsEmpty())return;
            // One fed pair breeds per pack, chosen among real adults. One vacancy per pup.
            const int Pair=Litter?Dice.RandRange(0,Mothers.Num()-1):INDEX_NONE;
            const int Mate=Litter?Sires[Dice.RandRange(0,Sires.Num()-1)]:INDEX_NONE;
            for(int I=0;I<(Litter?Litter:Mothers.Num());I++)if(Dice.FRand()<Chance){
                if(Vacant.IsEmpty()&&Litter)break;
                const int K=Litter?Pair:I;
                const int Sire=Litter?Mate:Sires[Dice.RandRange(0,Sires.Num()-1)];
                FRangeAnimal Child{Next++,Group[Mothers[K]].Id,Group[Sire].Id,Step};
                Child.Soul=Souls.Child(Kind,Group[Mothers[K]].Soul,Group[Sire].Soul,Dice);
                Child.Gut=DietLaw.Child(Group[Mothers[K]].Gut,Group[Sire].Gut,Key^Child.Id);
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
        Breed(Elk,EFaunaKind::Elk,Calves,R.AnnualCalves,0,Elk.Num(),0);
        // A crowded pack can bud a new one when two fed adults choose to
        // leave, a pair stays and stored meat can provision the new den.
        const int Width=RangeRules.PackSize;
        const int Existing=Wolves.Num();
        const double Provision=Width*R.PackRation;
        const bool Expansion=Living()>Founders*TrailHabitat.DenHerdShare*
            (Existing+Width)/double(RangeRules.PackCount*Width);
        for(int Start=0;Start<Existing&&Expansion&&R.LitterSize&&LocalFood>=Provision;Start+=Width){
            int Adults[2]{},Leave[2]={INDEX_NONE,INDEX_NONE};
            bool Full=true;
            for(int J=Start;J<Start+Width;++J){
                const auto& W=Wolves[J];
                if(!W.Alive()){Full=false;break;}
                if(W.Lean||Step-W.Born<R.AdultSteps)continue;
                ++Adults[W.Male];
                const FFaunaOffer Offer[]={
                    {EFaunaAct::Stay,Souls.Worth(EFaunaAct::Stay,0)},
                    {EFaunaAct::Disperse,Souls.Worth(EFaunaAct::Disperse,R.SpaceQ/Width)}};
                if(Souls.Choose(W.Soul,Offer)==EFaunaAct::Disperse)Leave[W.Male]=J;
            }
            if(!Full||Adults[0]<2||Adults[1]<2||Leave[0]<0||Leave[1]<0)continue;
            int Den=0;
            for(;Den<Wolves.Num();Den+=Width){
                int J=0;
                while(J<Width&&!Wolves[Den+J].Alive())++J;
                if(J==Width)break;
            }
            if(Den==Wolves.Num())Wolves.AddDefaulted(Width);
            LocalFood-=Provision;
            for(int J=0;J<2;++J)Wolves.Swap(Den+J,Leave[J]);
        }
        const int Size=R.LitterSize?RangeRules.PackSize:Wolves.Num();
        const int Bands=Wolves.Num();
        for(int I=0;I<Bands;I+=Size)
            Breed(Wolves,EFaunaKind::Wolf,Pups,R.LitterSize?R.PupChance:R.AnnualPups,I,I+Size,R.LitterSize);
        if(Wolves.Num()%Width)Wolves.AddDefaulted(Width-Wolves.Num()%Width);
    }
}
bool FRangeLife::Valid()const
{
    if(!Active()||Step<0||Step>MAX_int32-RangeRules.MaxGenerations||!Trail.Valid(*this)||Next<1||Grass<0||!FMath::IsFinite(Grass)||Cover()>1.000001||
       !FMath::IsFinite(Rations)||!FMath::IsFinite(LocalFood)||Rations<0||LocalFood<0)return false;
    const int OriginalWolves=RangeRules.PackCount*RangeRules.PackSize;
    if(Elk.Num()<Founders||Wolves.Num()<OriginalWolves||Wolves.Num()%RangeRules.PackSize||
       Calves<0||Pups<0||Hunted<0||Starved<0||Lost<0||PackLost<0||Taken<0||PackTaken<0||
       Arrived<0||Departed<0||Arrived<Abroad.Num()||
       int64(Founders)+OriginalWolves+Calves+Pups+Arrived+1!=Next||Dead.Num()>HuntLaw.LedgerSize)return false;
    if(EarlierWolves<0||WolfFates.Num()>HuntLaw.WolfRecords||
       int64(EarlierWolves)+WolfFates.Num()!=int64(PackLost)+PackTaken)return false;
    TSet<int> Seen,Visitors;
    for(const auto& A:Abroad){
        if(A.Native<=0||Index(true,A.Local)<0||Visitors.Contains(A.Local))return false;
        Visitors.Add(A.Local);
    }
    for(auto* Group:{&Elk,&Wolves})for(const auto& A:*Group){
        if(!A.Contact.Valid()||A.Foot.ContainsNaN()||!DietLaw.Valid(A.Gut)||A.Id<0||A.Id>=Next||A.Parent<0||A.Sire<0||A.Born>Step||A.Born<-Pasture.AdultSteps||A.Lean<0||A.Lean>Pasture.LeanSteps||
           ((A.Parent>=Next||A.Sire>=Next)&&!Visitors.Contains(A.Id))||
           !FMath::IsFinite(A.Damage)||A.Damage<0||A.Damage>1)return false;
        for(int Q:A.Soul.Q)if(Q<-1000||Q>1000)return false;
        if(A.Alive()){if(Seen.Contains(A.Id))return false;Seen.Add(A.Id);}
    }
    for(const auto& D:Dead)
        if(D.Id<=0||D.Id>=Next||Seen.Contains(D.Id)||D.Step<0||D.Step>Step||D.Cause<=ELoss::None||D.Cause>=ELoss::Count)return false;
    int Last=0;
    for(const auto& A:WolfFates){
        const int Local=A.Identity.Local;
        if(Local<=Founders||Local>=Next||Seen.Contains(Local)||A.Died<Last||A.Died>Step||
           A.Born<-Pasture.AdultSteps||A.Born>A.Died||A.Bold< -1000||A.Bold>1000||
           A.Cause<=ELoss::None||A.Cause>=ELoss::Count)return false;
        Last=A.Died;
        Seen.Add(Local);
    }
    return int64(Founders)+Calves-Hunted-Starved-Lost-Taken==Living()&&
        int64(RangeRules.PackCount*RangeRules.PackSize)+Pups+Arrived-Departed-PackLost-PackTaken==Living(true);
}
static FArchive& RangeRecord(FArchive& Ar,FRangeLife& L,bool Origins,bool Line,bool Mixed,bool Families,bool Experience,bool Habitat,bool Diet,bool TravelSites,bool Awareness,bool Feeding)
{
    Ar<<L.Founders<<L.Step<<L.Next<<L.Calves<<L.Pups<<L.Hunted<<L.Starved<<L.Lost<<L.PackLost<<L.Taken<<L.PackTaken
      <<L.Grass<<L.Rations<<L.LocalFood;
    if(Origins){
        Ar<<L.Arrived<<L.Departed;
        int Visitors=L.Abroad.Num();Ar<<Visitors;
        if(Visitors<0||Visitors>Pasture.MaxSlots){Ar.SetError();return Ar;}
        if(Ar.IsLoading())L.Abroad.SetNum(Visitors);
        for(auto& Entry:L.Abroad){
            if(Line)Ar<<Entry;
            else Ar<<Entry.Local<<Entry.Native<<Entry.Home;
        }
    }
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
    if(Line){
        int Lives=L.WolfFates.Num();
        Ar<<L.EarlierWolves<<Lives;
        if(Lives<0||Lives>HuntLaw.WolfRecords){Ar.SetError();return Ar;}
        if(Ar.IsLoading())L.WolfFates.SetNum(Lives);
        for(auto& A:L.WolfFates)Ar<<A;
    }else{
        // Older worlds retain every surviving wolf. They never stored full
        // deaths or dates of dispersal, so don't manufacture these.
        const int64 Earlier=int64(L.PackLost)+L.PackTaken;
        if(Earlier<0||Earlier>MAX_int32)Ar.SetError();
        else L.EarlierWolves=int(Earlier);
    }
    if(Mixed){
        Ar<<L.Trail;
        if(!Ar.IsError())L.Trail.Families(Ar,!Families);
        if(Experience&&!Ar.IsError())L.Trail.Experience(Ar);
        if(Habitat&&!Ar.IsError()){
            Ar<<L.Trail.Arrivals<<L.Trail.Departures<<L.Trail.Season;
            for(auto& A:L.Trail.Small)Ar<<A.BirthRoute<<A.BirthId<<A.BirthParent;
        }
    }
    if(Diet&&!Ar.IsError()){
        Ar<<L.Trail.Litter<<L.Trail.Recycled;
        for(auto& A:L.Trail.Small)Ar<<A.Gut;
        for(auto* Group:{&L.Elk,&L.Wolves})for(auto& A:*Group)Ar<<A.Gut;
    }
    if(TravelSites&&!Ar.IsError()){
        for(auto& A:L.Trail.Small)Ar<<A.Placed<<A.Foot;
        for(auto& W:L.Wolves)Ar<<W.Placed<<W.Foot;
        for(auto& M:L.Trail.Moves)Ar<<M.Destination<<M.DepartS<<M.TravelMps;
    }
    if(Awareness&&!Ar.IsError()){
        for(auto& A:L.Trail.Small)Ar<<A.Contact;
        for(auto* Group:{&L.Elk,&L.Wolves})for(auto& A:*Group)Ar<<A.Contact;
    }
    if(Feeding&&!Ar.IsError()){
        Ar<<L.Trail.HunterFood<<L.Trail.IntervalS;
        for(auto& M:L.Trail.Moves)Ar<<M.Fed<<M.Alarmed<<M.TravelledM;
    }
    return Ar;
}
FArchive& operator<<(FArchive& Ar,FRangeLife& L){return RangeRecord(Ar,L,true,true,true,true,true,true,true,true,true,true);}
void FRangeMap::Settle(double Day,double YearDays)
{
    if(Year>0||Tracks.IsEmpty()||YearDays<=0)return;
    Epoch=Through=Day;Year=YearDays;
    for(auto& C:Tracks){
        C.Life.Start(C.Members,C.Key);
        C.Life.Trail.IntervalS=Year*TrailLaw.SecondsPerDay/Pasture.StepsPerYear;
    }
    Dirty=true;
}
// A young adult may leave its range once, at its first yearly crossing.
// Older wolves lacking a mate can still join the other pack on their own route.
// Finish the whole year's grazing everywhere before moving a single wolf.
static void Disperse(FRangeMap& Map,const FPastureLaw& R)
{
    const auto& Souls=FFaunaSouls::Shared();
    const int Size=RangeRules.PackSize;
    const int Trails=Map.Tracks.Num();
    if(Map.Junctions.Num()!=Trails)return; // a survey must have finished
    struct FBand{int Count=0,Male=0,Female=0;};
    auto Adults=[&](const FRangeLife& L,int First){
        FBand N;
        for(int I=First;I<First+Size;I++){
            const auto& A=L.Wolves[I];
            if(!A.Alive())continue;
            ++N.Count;
            if(L.Step-A.Born>=R.AdultSteps)(A.Male?N.Male:N.Female)++;
        }
        return N;
    };
    TBitArray<> Herds(false,Trails);
    for(int J=0;J<Trails;J++)Herds[J]=Map.Tracks[J].Life.Living()>0;

    // Recheck each opening after the previous move. A pup can move just once
    // this season, even when its new pack comes later in trail order.
    for(int I=0;I<Trails;I++){
        auto& Home=Map.Tracks[I].Life;
        TBitArray<> Settled(false,Home.Wolves.Num());
        for(int K=0;K<Home.Wolves.Num();K++){
            auto& W=Home.Wolves[K];
            const int Age=Home.Step-W.Born;
            if(Settled[K]||!W.Alive()||Age<R.AdultSteps)continue;
            const auto Own=Adults(Home,K/Size*Size);
            const bool Paired=Own.Female&&Own.Male;
            const bool NewAdult=Age<R.AdultSteps+R.StepsPerYear;
            if(!NewAdult&&Paired)continue;
            if(NewAdult&&Home.Abroad.ContainsByPredicate([&](const auto& A){return A.Local==W.Id;}))continue;
            if(Paired&&(W.Male?Own.Male:Own.Female)==1)continue;
            int Search=0,To=INDEX_NONE,Band=INDEX_NONE;
            for(int J:Map.Junctions[I]){
                const auto& Other=Map.Tracks[J].Life;
                if(!Herds[J])continue;
                if(J!=I&&!NewAdult)continue;
                for(int B=0;B<Other.Wolves.Num();B+=Size){
                    if(J==I&&B==K/Size*Size)continue;
                    const auto Target=Adults(Other,B);
                    if(Target.Count==Size)continue;
                    const bool Pair=W.Male?Target.Female&&!Target.Male:Target.Male&&!Target.Female;
                    if(!NewAdult&&!Pair)continue;
                    const int Score=R.SpaceQ*(Own.Count-Target.Count-1)/Size+R.TrailHungerQ*W.Lean/R.LeanSteps+(Pair?R.MateQ:0);
                    if(Score>Search){Search=Score;To=J;Band=B;}
                }
            }
            if(To==INDEX_NONE)continue;
            const FFaunaOffer Choices[]={
                {EFaunaAct::Stay,Souls.Worth(EFaunaAct::Stay,0)},
                {EFaunaAct::Disperse,Souls.Worth(EFaunaAct::Disperse,Search)}};
            if(Souls.Choose(W.Soul,Choices)!=EFaunaAct::Disperse)continue;
            auto& There=Map.Tracks[To].Life;
            int Empty=Band;
            while(There.Wolves[Empty].Alive())++Empty;
            auto& New=There.Wolves[Empty];
            New=W;
            if(To!=I){
                New.Id=There.Next++;New.Contact={};New.Placed=false;New.Foot={0,0};
                There.Abroad.Add({New.Id,W.Id,Map.Tracks[I].Key,Home.Step});
                ++There.Arrived;++Home.Departed;
            }
            else Settled[Empty]=true;
            W=FRangeAnimal{};
        }
    }
}
// Dispersal is a juvenile's first independent range choice. Count resources
// at the annual crossing, then debit each chosen destination as animals arrive.
static void SpreadResidents(FRangeMap& Map,const FPastureLaw& R)
{
    if(Map.Junctions.Num()!=Map.Tracks.Num())return;
    struct FGround{int Mouths[2]{};double Browse=0;};
    TArray<FGround,TInlineAllocator<32>> Grounds;
    for(const auto& C:Map.Tracks){
        auto& G=Grounds.AddDefaulted_GetRef();
        G.Browse=C.Life.Cover()*(1.-C.Dryness*R.SeedBank);
        for(const auto& A:C.Life.Trail.Small)if(A.Alive())++G.Mouths[A.Hunter];
    }
    const auto& Souls=FFaunaSouls::Shared();
    for(int I=0;I<Map.Tracks.Num();++I){
        auto& Home=Map.Tracks[I];
        auto& Source=Home.Life.Trail;
        const auto& Links=Map.Junctions[I];
        if(Links.Num()<2||Home.GapKm.Num()!=Links.Num())continue;
        for(auto& A:Source.Small){
            const int Age=Home.Life.Step-A.Born;
            if(!A.Alive()||A.BirthId||Age<TrailLaw.MatureSteps)continue;
            if(Age>=TrailLaw.MatureSteps+R.StepsPerYear&&A.Food>=Web.Sated)continue;
            if(Source.Small.ContainsByPredicate([&](const auto& B){return B.Alive()&&B.Parent==A.Id&&
                Home.Life.Step-B.Born<=TrailLaw.MatureSteps;}))continue;
            const int Patch=TrailHabitat.Patch(A.Home);
            auto Supply=[&](int J){
                const auto& G=Grounds[J];
                const int Mouths=G.Mouths[A.Hunter]+int(J!=I);
                const double Food=A.Hunter?double(G.Mouths[0]):G.Browse*TrailHabitat.Yield(Patch,Map.Tracks[J].Life.Trail.Season);
                return Food/Mouths;
            };
            const double Here=Supply(I);
            int Best=0,To=INDEX_NONE;
            float Cost=0;
            for(int K=1;K<Links.Num();++K){
                const int J=Links[K];
                const double Away=Supply(J);
                if(Away<=Here)continue;
                const double Travel=TrailHabitat.SettleShare+Home.GapKm[K]/RangeRules.DispersalKm;
                const float Price=TrailLaw.CrossingFood*Travel*(1.+A.Damage);
                if(Price>=A.Food)continue;
                const int Value=FMath::RoundToInt(R.SpaceQ*(Away-Here)/Away-TrailLaw.CrossingQ*Travel+
                    R.TrailHungerQ*FMath::Max(0.f,Web.Sated-A.Food));
                if(Value>Best){Best=Value;To=J;Cost=Price;}
            }
            if(To<0)continue;
            const FFaunaOffer Options[]={
                {EFaunaAct::Stay,Souls.Worth(EFaunaAct::Stay,0)},
                {EFaunaAct::Disperse,Souls.Worth(EFaunaAct::Disperse,Best)}};
            if(Souls.Choose(A.Soul,Options)!=EFaunaAct::Disperse)continue;
            auto& Dest=Map.Tracks[To].Life.Trail;
            FTrailAnimal Arrival=A;
            Arrival.Contact={};Arrival.Placed=false;Arrival.Foot={0,0};
            Arrival.BirthRoute=Home.Key;Arrival.BirthId=A.Id;Arrival.BirthParent=A.Parent;
            Arrival.Id=Dest.Next++;Arrival.Food-=Cost;
            // A local parent ID and patch memory cannot refer to a stranger in the new range.
            Arrival.Parent=Arrival.Mentor=0;Arrival.FedStep=INDEX_NONE;Arrival.Feeding=FVector2D::ZeroVector;
            const int Free=Dest.Small.IndexOfByPredicate([](const auto& B){return !B.Alive();});
            if(Free<0)Dest.Small.Add(Arrival);else Dest.Small[Free]=Arrival;
            --Grounds[I].Mouths[A.Hunter];++Grounds[To].Mouths[A.Hunter];
            ++Source.Departures;++Dest.Arrivals;
            A=FTrailAnimal{};
        }
    }
}
void FRangeMap::Graze(double Day,const FPastureLaw& R)
{
    if(Tracks.IsEmpty()||Year<=0||Day<=Through||Winter||!FMath::IsFinite(Day))return;
    // Geological jumps can span millions of years. Retain the backlog, bound one frame.
    const double Target=(Day-Epoch)*R.StepsPerYear/Year;
    const int Limit=Tracks[0].Life.Step+RangeRules.MaxGenerations;
    const int Goal=FMath::FloorToInt32(FMath::Clamp(Target+1.e-8,0.,double(Limit)));
    Through=Target>Limit?Epoch+Goal*Year/R.StepsPerYear:Day;
    while(Tracks[0].Life.Step<Goal){
        const int From=Tracks[0].Life.Step;
        const int Stop=FMath::Min(Goal,From+R.StepsPerYear-From%R.StepsPerYear);
        for(auto& C:Tracks){
            C.Life.Advance(Stop,C,Epoch,Year,R);
            C.Members=C.Life.Elk.Num();
        }
        if(Stop%R.StepsPerYear==0){
            SpreadResidents(*this,R);
            if(R.Disperse)Disperse(*this,R);
        }
    }
    const double S=(Through-(Epoch+Goal*Year/R.StepsPerYear))*TrailLaw.SecondsPerDay;
    if(Target-Goal>1.e-8)for(auto& C:Tracks){
        C.Life.Trail.IntervalS=Year*TrailLaw.SecondsPerDay/R.StepsPerYear;
        C.Life.Trail.Pass(C.Life,C.Key,S);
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
// GRA4 had only local IDs. GRA5 kept living arrivals. GRA6 adds the
// dispersal date and closed lives, leaving both older formats readable.
static constexpr uint32 LocalFormat=0x47524134,TravelFormat=0x47524135,LineFormat=0x47524136;
static constexpr uint32 TrailFormat=0x47524137;
static constexpr uint32 FamilyFormat=0x47524138,ExperienceFormat=0x47524139;
static constexpr uint32 HabitatFormat=0x47524141; // GRAA
static constexpr uint32 DietFormat=0x47524142; // GRAB
static constexpr uint32 SavannaFormat=0x47524143; // GRAC
static constexpr uint32 AwarenessFormat=0x47524144; // GRAD
static constexpr uint32 FeedingFormat=0x47524145; // GRAE
static constexpr int MaxRangeBytes=16*1024*1024;
static bool TravelValid(const TArray<FCrossing>& Routes)
{
    // A parent number is local to the pup's birthplace, including after a
    // move. Both aliases must describe the same animal in the proper years.
    struct FLifetime{int First,Last;bool Male;};
    TMap<uint64,FLifetime> Parents;
    TMap<uint32,int> Abroad;
    int64 In=0,Out=0;
    bool Partial=false;
    for(const auto& C:Routes){
        const auto& L=C.Life;
        if(L.Step!=Routes[0].Life.Step)return false;
        In+=L.Arrived;Out+=L.Departed;
        Partial|=L.EarlierWolves!=0;
        int Arrivals=L.Abroad.Num();
        for(const auto& A:L.WolfFates)Arrivals+=A.Identity.Native!=0;
        if(Arrivals>L.Arrived||L.Arrived-Arrivals>L.EarlierWolves)return false;
    }
    if(In!=Out)return false;
    const int OriginalWolves=RangeRules.PackCount*RangeRules.PackSize;
    TSet<uint64> Residents;
    int64 Balance=0;
    for(const auto& C:Routes){
        const auto& T=C.Life.Trail;
        Balance+=int64(T.Arrivals)-T.Departures;
        if(!FMath::IsFinite(T.Season)||FMath::Abs(T.Season)>1.)return false;
        int Visitors=0;
        for(const auto& A:T.Small){
            if(A.BirthId){
                const auto* Home=Routes.FindByPredicate([&](const auto& B){return B.Key==A.BirthRoute;});
                if(!Home||Home==&C||A.BirthId<1||A.BirthId>=Home->Life.Trail.Next||A.Parent||
                    A.BirthParent<0||A.BirthParent>=A.BirthId||++Visitors>T.Arrivals)return false;
            }else if(A.BirthRoute||A.BirthParent)return false;
            if(!A.Alive())continue;
            const uint64 Id=A.BirthId?WolfId(A.BirthRoute,A.BirthId):WolfId(C.Key,A.Id);
            if(Residents.Contains(Id))return false;
            Residents.Add(Id);
        }
    }
    if(Balance)return false;
    bool Valid=true;
    EachWolf(Routes,[&](const FCrossing& C,const FWolfFate& A){
        if(!Valid)return;
        const auto& Id=A.Identity;
        const uint64 Birth=BirthKey(C.Key,Id),Local=WolfId(C.Key,Id.Local);
        const int Native=Id.Native?Id.Native:Id.Local;
        const int Last=A.Died==INDEX_NONE?C.Life.Step:A.Died;
        const int Adult=A.Born+Pasture.AdultSteps;
        if(Native<=0||Parents.Contains(Birth)||Parents.Contains(Local)||
           BornMale(uint32(Birth>>32),Native)!=A.Male){Valid=false;return;}
        if(Id.Native){
            const auto* Home=Routes.FindByPredicate([&](const auto& Route){return Route.Key==Id.Home;});
            if(!Home||Home==&C||Native>=Home->Life.Next||Native<=Home->Life.Founders+OriginalWolves||
               Id.Local<=C.Life.Founders+OriginalWolves||A.Born<=0||++Abroad.FindOrAdd(Id.Home)>Home->Life.Departed||
               (Id.Moved!=INDEX_NONE&&(Id.Moved<Adult||Id.Moved-Adult>=Pasture.StepsPerYear||
                Id.Moved>Last||Id.Moved%Pasture.StepsPerYear))){Valid=false;return;}
            Parents.Add(Birth,FLifetime{Adult,Id.Moved==INDEX_NONE?Last:Id.Moved,A.Male});
            Parents.Add(Local,FLifetime{FMath::Max(Adult,Id.Moved+1),Last,A.Male});
        }else{
            if(Id.Home||Id.Moved!=INDEX_NONE||Id.Local<=C.Life.Founders){Valid=false;return;}
            const bool Founder=Id.Local<=C.Life.Founders+OriginalWolves;
            if(Founder?(A.Born!=-Pasture.AdultSteps||A.Parent||A.Sire):A.Born<=0){Valid=false;return;}
            Parents.Add(Local,FLifetime{Adult,Last,A.Male});
        }
        if(A.Born>0&&(A.Born%Pasture.StepsPerYear||A.Parent<=0||A.Parent>=Native||
           A.Sire<=0||A.Sire>=Native||A.Parent==A.Sire))Valid=false;
    });
    if(!Valid)return false;
    for(const auto& C:Routes){
        for(const auto& A:C.Life.Elk)if(A.Alive()&&Parents.Contains(WolfId(C.Key,A.Id)))return false;
        for(const auto& A:C.Life.Dead){
            const auto* Life=Parents.Find(WolfId(C.Key,A.Id));
            if(Life&&(!A.Wolf||Life->Last!=A.Step))return false;
        }
    }
    EachWolf(Routes,[&](const FCrossing& C,const FWolfFate& A){
        if(!Valid||A.Born<=0)return;
        const uint32 Home=A.Identity.Native?A.Identity.Home:C.Key;
        auto Possible=[&](int Id,bool Male){
            const auto* P=Parents.Find(WolfId(Home,Id));
            return P?P->Male==Male&&P->First<=A.Born&&A.Born<=P->Last:Partial;
        };
        Valid=Possible(A.Parent,false)&&Possible(A.Sire,true);
    });
    return Valid;
}
bool FRangeMap::Save()
{
    if(File.IsEmpty()||Year<=0||Protected)return false;
    TArray<uint8> Bytes;
    FMemoryWriter Out(Bytes);
    if(!TravelValid(Tracks))return false;
    uint32 Tag=FeedingFormat;
    int Count=Tracks.Num();
    Out<<Tag<<Seed<<Age<<Star<<Epoch<<Through<<Year<<Count;
    for(auto& C:Tracks){
        if(!C.Life.Valid())return false;
        Out<<C.Key;
        Out<<C.Life;
        if(!FamilyRecord(Out,C))return false;
    }
    uint32 Sum=FCrc::MemCrc32(Bytes.GetData(),Bytes.Num());Out<<Sum;
    auto& Files=IFileManager::Get();
    const auto Tmp=File+TEXT(".tmp");
    if(Out.IsError()||Bytes.Num()>MaxRangeBytes||!Files.MakeDirectory(*FPaths::GetPath(File),true)||
       !FFileHelper::SaveArrayToFile(Bytes,*Tmp)||!Files.Move(*File,*Tmp,true,false,false,true))return false;
    Dirty=false;return true;
}
bool FRangeMap::Restore()
{
    TArray<uint8> Bytes;
    const auto Size=IFileManager::Get().FileSize(*File);
    if(Size<52||Size>MaxRangeBytes||!FFileHelper::LoadFileToArray(Bytes,*File)||Bytes.Num()!=Size)return false;
    FMemoryReader In(Bytes);
    uint32 Tag=0,Sum=0;int WorldSeed=0,N=0;
    double Myr=0,Light=0,Start=0,Day=0,Period=0;
    In<<Tag<<WorldSeed<<Myr<<Light<<Start<<Day<<Period<<N;
    if(((Tag<LocalFormat||Tag>ExperienceFormat)&&Tag!=HabitatFormat&&Tag!=DietFormat&&Tag!=SavannaFormat&&Tag!=AwarenessFormat&&Tag!=FeedingFormat)||WorldSeed!=Seed||Myr!=Age||Light!=Star||N!=Tracks.Num()||Period!=Year||
        !FMath::IsFinite(Start)||!FMath::IsFinite(Day)||Day<Start)return false;
    TArray<FCrossing> Loaded;
    for(const auto& C:Tracks){
        uint32 Key=0;auto& NewRoute=Loaded.AddDefaulted_GetRef();auto& L=NewRoute.Life;In<<Key;
        NewRoute.Key=Key;
        RangeRecord(In,L,Tag!=LocalFormat,Tag>=LineFormat,Tag>=TrailFormat,Tag>=FamilyFormat,Tag>=ExperienceFormat,Tag>=HabitatFormat,Tag>=DietFormat,Tag>=SavannaFormat,Tag>=AwarenessFormat,Tag>=FeedingFormat);
        const double Interval=Period*TrailLaw.SecondsPerDay/Pasture.StepsPerYear;
        if(Tag<FeedingFormat){
            L.Trail.IntervalS=Interval;
            for(auto& M:L.Trail.Moves)
                M.Fed=M.Meal&&M.Until+Web.FeedDelayS<=L.Trail.Seconds;
        }
        else if(L.Trail.IntervalS&&!FMath::IsNearlyEqual(L.Trail.IntervalS,Interval))return false;
        if(!In.IsError()&&Tag<DietFormat){
            for(auto& A:L.Elk)A.Gut=DietLaw.Founder(Key^A.Id,false);
            for(auto& A:L.Wolves)A.Gut=DietLaw.Founder(Key^A.Id,true);
            for(auto& A:L.Trail.Small)A.Gut=DietLaw.Founder(Key^A.Id,A.Hunter);
        }
        if(!In.IsError()&&Tag<TrailFormat&&L.Step>=0)L.Trail.Settle(Key,L.Step);
        if(In.IsError()||Key!=C.Key||L.Founders!=C.Life.Founders||!L.Valid()||!FamilyRecord(In,NewRoute))return false;
    }
    In<<Sum;
    if(In.IsError()||!In.AtEnd()||!TravelValid(Loaded)||Sum!=FCrc::MemCrc32(Bytes.GetData(),Bytes.Num()-4))return false;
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
    if(DayWatch->Settled||DayWatch->Tick<=0)return;
    DayWatch->Settled=true;
    auto& C=Migration->Tracks[Follow];
    auto& L=C.Life;
    auto& D=DayWatch->Now;
    auto& Trail=L.Trail;
    if(Trail.Moves.IsEmpty())Trail.Begin(L,C.Key);
    const auto H=Migration->Locate(*this,Follow);
    for(int I=0;I<C.Members+L.Wolves.Num();I++)if(C.Present(I)){C.Member(*this,H,I);break;}
    Trail.Approaches.Reset();Trail.Scanned=false;
    // Return each participant to its exit point in the moving frame.
    auto Remember=[&](FRangeAnimal& Resident,const FSubject& A,bool Hunter){
        auto& Cue=Resident.Contact;
        Cue={};
        if(A.Act==EAct::Dead)return;
        const bool Danger=!Hunter||A.Panic>0;
        const double Left=Danger?(Hunter?A.Panic:A.Alarm):FMath::Max(A.Trace,A.ScentS);
        if(Left<=0)return;
        const auto Point=Hunter&&Danger?A.Escape:A.LastKnown;
        Cue.Remember(Point-FVector2D(H.RearM,0.),Trail.Seconds+DayWatch->Seconds+Left,Danger);
    };
    auto Finish=[&](int Index,const FSubject& A){
        auto& M=Trail.Moves[Index];
        M.Fed|=A.MeatEaten>0;
        M.Alarmed|=M.Fleeing;
        M.TravelledM+=A.Travel;
        M.Start=A.At-FVector2D(H.RearM,0.);
        M.DepartS=A.Act==EAct::Dead?FMath::Min(Trail.IntervalS,Trail.Seconds+DayWatch->Seconds):0.;
        M.TravelMps=0;M.Destination=M.Start;
        M.Velocity=FVector2D::ZeroVector;M.StartS=M.Until=0;M.Target=INDEX_NONE;M.Fleeing=M.Returning=false;M.Meal=0;
    };
    const double Meal=FMath::Min(L.Grass,D.Grazed+D.HerdGrazed);
    L.Grass-=Meal;L.Rations+=Meal;
    // Capture attribution before any death clears a resident's id.
    TArray<int> Identity;
    Identity.Reserve(D.Count);
    for(int I=0;I<D.Count;I++){
        const auto& A=D.Life[I];
        const bool Pack=D.Hunter(I);
        const auto& Group=Pack?L.Wolves:L.Elk;
        const int Slot=A.Slot-(Pack?C.Members:0);
        Identity.Add(!A.Local()&&Group.IsValidIndex(Slot)?Group[Slot].Id:0);
    }
    auto Killer=[&](const FSubject& A){
        return Identity.IsValidIndex(A.LastAttacker)?Identity[A.LastAttacker]:0;
    };
    for(int I=0;I<D.Count;I++){
        const auto& A=D.Life[I];
        if(A.Local()){
            if(!L.Trail.Small.IsValidIndex(A.PlotSlot))continue;
            auto& B=L.Trail.Small[A.PlotSlot];
            if(!B.Alive()&&Trail.Moves[A.PlotSlot].Id==A.Slot){
                // An existing body may have been picked up and set down.
                if(A.History.Used)Finish(A.PlotSlot,A);
                B.Food=float(A.Meat);
                continue;
            }
            if(!B.Alive()||B.Id!=A.Slot)continue;
            Finish(A.PlotSlot,A);
            Remember(B,A,B.Hunter);
            // Carry a witnessed escape through to the same learning step as a trail flight.
            for(int K=0;K<A.History.Used;K++)if(A.History.Recent(K).Kind==EIncident::Fled){
                Trail.Moves[A.PlotSlot].Fleeing=true;
                break;
            }
            B.Damage=FMath::Max(B.Damage,float(1.-A.Trauma.Blood));
            B.Food=float(A.Food);
            B.Gut=A.Gut;
            if(A.Act==EAct::Dead){
                if(D.PackMember(A.LastAttacker))++L.Trail.PackKills;
                else if(A.LastAttacker>=0)++L.Trail.OtherKills;
                else ++L.Trail.Losses;
                B.Id=0;B.Food=float(A.Meat);
            }
            continue;
        }
        const bool Pack=D.Hunter(I);
        const int Slot=A.Slot-(Pack?C.Members:0);
        auto& Group=Pack?L.Wolves:L.Elk;
        if(!Group.IsValidIndex(Slot)||!Group[Slot].Alive())continue;
        auto& Resident=Group[Slot];
        if(!Pack)Resident.Gut=A.Gut; // pack food enters the shared stock below
        if(Pack)Finish(Trail.Small.Num()+Slot,A);
        Remember(Resident,A,Pack);
        if(Pack&&A.MeatEaten>0){
            const double Food=A.MeatEaten*Web.FoxEfficiency*TrailLaw.MeatShare;
            L.Trail.PackMeals+=Food;L.LocalFood+=Food;
        }
        Resident.Damage=FMath::Max(Resident.Damage,float(1.-A.Trauma.Blood));
        if(A.Act!=EAct::Dead)continue;
        const int By=Killer(A);
        Bury(L,C,Pack,Slot,Pack?ELoss::Wounds:By?ELoss::Predation:ELoss::Wounds,By,SystemDays);
    }
    // Detailed motion already paid for this interval. Resume the feeding
    // leg at the exit points without advancing them through those seconds twice.
    const double Start=Migration->Epoch+L.Step*Migration->Year/Pasture.StepsPerYear;
    Trail.Seconds=FMath::Max(Trail.Seconds,(SystemDays-Start)*TrailLaw.SecondsPerDay);
    if(Trail.Seconds>RecoveryS)Trail.ResumeFeeding(L,C.Key);
    else if(Trail.Seconds>TrailEndS)Trail.SeekSites(L,C.Key);
    Migration->Dirty=true;
    AdvanceRanges(SystemDays);
    SaveRanges();
}
