#include "Genesis.h"
#include "Migration.h"
#include "Botany.h"

namespace Biosphere
{
const FRecruit* FCrossing::Child(int Slot,double Day,double Year) const
{
    return Kin.FindByPredicate([&](const FRecruit& K){return K.Slot==Slot&&K.Alive(Day,Year);});
}
float FCrossing::Thrift(int Slot,const FRangeCensus& Census,double Day,double Year) const
{
    for(const auto& A:Patients)if(A.Slot==Slot&&A.At(Day,Year).Marked)return A.Thrift;
    if(const auto* K=Child(Slot,Day,Year))return K->Thrift;
    return Census.Resolve(int((int64(Slot)*RankStride+Key)%Members));
}
int FCrossing::Survivor(int Parent,double Day,double Year) const
{
    if(!Health(Parent,Day,Year).Expired)return Parent;
    for(const auto& K:Kin)if(K.Parent==Parent&&K.Alive(Day,Year))return K.Slot;
    return INDEX_NONE;
}
void FCrossing::Recruit(double Year)
{
    // Recompute only on a change of history. Birth, survival and mutation use
    // independent annual draws so skipping years cannot change the outcome.
    if(Life.Active())return;
    Kin.Reset();
    if(Members<3||Year<=0)return;
    const auto& R=FamilyRules;
    const uint32 Stream=FamilySeed==1?Key:HashCombineFast(Key,uint32(FamilySeed));
    for(auto& A:Patients){
        A.DeathDay=DBL_MAX;A.Cause=ELoss::None;
        if(A.Events.IsEmpty())continue;
        for(int Season=0;Season<VitalLaw.AdultYears;Season++){
            FRecruit K;
            K.Parent=A.Slot;K.Season=Season;
            const double Start=A.Events[0].Day+Season*Year;
            K.Born=Start+R.FirstCalfYears*Year;
            const auto Health=A.At(Start,Year);
            const auto Condition=A.At(K.Born,Year);
            if(Condition.Expired)break;
            const uint32 SeasonKey=HashCombineFast(Stream,HashCombineFast(uint32(A.Slot),uint32(Season)));
            FRandomStream Roll(SeasonKey);
            FRandomStream Risk(SeasonKey^0xCAF72B19u);
            const float Draw=Risk.FRand();
            const double Attack=R.AdultRisk+R.WoundRisk*(1.-Health.Walk);
            if(Draw<Attack+R.DryRisk*Dryness*(1.-A.Thrift)){
                A.DeathDay=Start+R.TrialEndYears*Year;
                A.Cause=Draw<Attack?ELoss::Predation:ELoss::Drought;
            }
            const double Chance=R.Fertility*(1.-R.DroughtPenalty*Dryness)*Health.Walk*Condition.Stamina;
            if(Roll.FRand()>=Chance)continue;
            K.Mate=(A.Slot+Roll.RandRange(1,Members-1))%Members;
            Kin.Add(K);
        }
    }
    Kin.Sort([](const FRecruit& A,const FRecruit& B){
        return A.Born==B.Born?A.Parent<B.Parent:A.Born<B.Born;
    });
    FRangeGenes Pool;
    for(auto& K:Kin){
        const int Start=int(HashCombineFast(Key+K.Parent,K.Season)%Members);
        for(int I=0;I<Members;I++){
            const int Slot=(Start+I)%Members;
            if(Slot==K.Mate||Slot==K.Parent||Child(Slot,K.Born,Year))continue;
            if(Patients.ContainsByPredicate([&](const FPatient& Patient){
                return Patient.Slot==Slot&&!Patient.Events.IsEmpty()&&Patient.Events[0].Day<=K.Born;
            }))continue;
            K.Slot=Slot;
            break;
        }
        if(K.Slot<0)continue;
        Pool.Seek(FMath::FloorToInt(FMath::Clamp(K.Born/(Year*RangeRules.YearsPerGeneration),0.,double(RangeRules.MaxGenerations))),Dryness);
        const auto Census=Pool.Count(Members);
        FRandomStream Roll(HashCombineFast(Stream^uint32(K.Parent),K.Season));
        Botany::FPedigree Young;
        Young.InheritThrift(Thrift(K.Parent,Census,K.Born,Year),Thrift(K.Mate,Census,K.Born,Year),Roll);
        K.Thrift=Young.Thrift;
        const double Risk=Botany::Kin.Predation+Botany::Kin.Vulnerable*Dryness*Young.Demand();
        const float Draw=Roll.FRand();
        if(Draw<Risk){
            K.Lost=K.Born+R.TrialYears*Year;
            K.Cause=Draw<Botany::Kin.Predation?ELoss::Predation:ELoss::Drought;
        }
    }
    Kin.RemoveAll([](const FRecruit& K){return K.Slot<0;});
}
}

void AGenesis::SeekReturn(double Phase)
{
    using namespace Biosphere;
    if(!Migration||!Migration->Tracks.IsValidIndex(Follow)||FamilyRoot<0)return;
    const auto& R=FamilyRules;
    const double Year=Poses[ActiveWorld].YearDays;
    const double Turn=FMath::Abs(SolarWorlds[ActiveWorld].SpinHours)/24.;
    const double Span=Turn>0?Turn*FMath::RoundToDouble(R.ReviewYears*Year/Turn):R.ReviewYears*Year;
    const double Years=FMath::SmoothStep(R.Orbit,R.Return,Phase);
    const double Flight=Phase<R.Leave?FMath::SmoothStep(0.,R.Leave*.75,Phase):
        1.-FMath::SmoothStep(R.Leave,R.Orbit,Phase)+FMath::SmoothStep(R.Return,R.Arrive,Phase);
    PatientSlot=FamilyRoot;
    // Sample whole rotations during the orbital time lapse to avoid day/night strobing.
    const double Elapsed=Turn>0?Turn*FMath::RoundToDouble(Span*Years/Turn):Span*Years;
    // Keep walking through the close-ups. Anchor both endpoints so frame
    // rate, seeking and rewinding cannot change which animal is on screen.
    const auto& Route=Migration->Tracks[Follow];
    const double Speed=FMath::Abs(Route.SpeedMPerDay(*this,ReturnStart+Elapsed));
    const double Step=Span>0?(Phase-Elapsed/Span)*R.TourSeconds*RangeRules.GroundRate(Speed):0.;
    SetDay(ReturnStart+Elapsed+Step);
    const int Heir=Route.Survivor(FamilyRoot,SystemDays,Year);
    if(Heir>=0)PatientSlot=Heir;
    TrackMigration(Flight);
    ReturnPhase=Phase>=1.?-1.:Phase;
}
