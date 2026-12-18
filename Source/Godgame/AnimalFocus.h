#pragma once
#include "CoreMinimal.h"

namespace Biosphere
{
// One unit is a novice's full ready reserve. Rates use local simulation seconds.
enum class EEffort:uint8 {Stride,Endurance,Stealth,Sight,Hearing,Strike,Dodge,Grip,None};
inline constexpr const TCHAR* EffortNames[]={TEXT("Sprint"),TEXT("Endurance"),TEXT("Stealth"),TEXT("Sight"),
    TEXT("Hearing"),TEXT("Strike"),TEXT("Dodge"),TEXT("Grip"),TEXT("Idle")};
struct FFocusRules
{
    float Ready=1,Core=1.5f,ReadyGrowth=.8f,CoreGrowth=4;
    float TransferPerS=.026f,RestTransferPerS=.14f,SleepCorePerS=.22f,RestCorePerS=.04f;
    float RestCeiling=.25f,FullFuel=.35f,SleepLight=.15f;
    float GeneralHalfUnits=3,SkillHalfUnits=.85f,BasePower=.20f,GeneralPower=.20f,SkillPower=.60f;
    float TravelPerS=.081f,StalkPerS=.054f,ScanPerS=.024f,CarryPerS=.068f;
    float ContactCost=.16f,DodgeCost=.10f,LowWind=.48f;
    float SpeedGain=.32f,WindSaving=.64f,RangeGain=.55f,MaskGain=.12f,GripSaving=.55f;
    float ForceGain=.54f,CritChance=.96f,CritForce=1.65f,DodgeChance=.64f;
    float MassExponent=.333333f,MaxLeverage=2,MinForce=.76f;
    float Inheritance=.75f,Variation=.32f,AptitudeLimit=.40f;
};
inline constexpr FFocusRules FocusLaw{};
struct FAnimalFocus
{
    static constexpr int Channels=int(EEffort::None);
    float Ready=FocusLaw.Ready,Core=FocusLaw.Core,Spent=0;
    float Practice[Channels]{};
    int8 Aptitude[Channels]{}; // inherited signed percent, independent of learned skill
    EEffort Active=EEffort::None;
    float General() const{return Spent/(Spent+FocusLaw.GeneralHalfUnits);}
    float MaxReady() const{return FocusLaw.Ready+General()*FocusLaw.ReadyGrowth;}
    float MaxCore() const{return FocusLaw.Core+General()*FocusLaw.CoreGrowth;}
    float Skill(EEffort Use) const{
        const float Units=Practice[int(Use)];
        return Units/(Units+FocusLaw.SkillHalfUnits);
    }
    void Advance(float Dt,float Food,bool Rest,bool Sleep){
        const auto& L=FocusLaw;
        Active=EEffort::None;
        const float Fuel=FMath::Clamp(Food/L.FullFuel,0.f,1.f);
        const float Ceiling=MaxCore()*(Sleep?1.f:L.RestCeiling);
        if((Sleep||Rest)&&Core<Ceiling)
            Core=FMath::Min(Ceiling,Core+Dt*Fuel*(Sleep?L.SleepCorePerS:L.RestCorePerS));
        const float Draw=FMath::Min3(Core,MaxReady()-Ready,Dt*(Sleep||Rest?L.RestTransferPerS:L.TransferPerS));
        Ready+=Draw;Core-=Draw;
    }
    float Spend(EEffort Use,float Cost,float Food){
        if(Cost<=0||Ready<=0||Food<=0)return 0;
        const auto& L=FocusLaw;
        const float Paid=FMath::Min(Ready,Cost*FMath::Min(1.f,Food/L.FullFuel));
        const float Power=L.BasePower+L.GeneralPower*General()+L.SkillPower*Skill(Use);
        Active=Use;Ready-=Paid;Spent+=Paid;Practice[int(Use)]+=Paid;
        return Paid/Cost*Power*(1.f+Aptitude[int(Use)]*.01f);
    }
    FAnimalFocus Offspring(uint32 Key,const FAnimalFocus* Mate=nullptr) const{
        FRandomStream R(Key);
        FAnimalFocus Child;
        const auto& L=FocusLaw;
        for(int I=0;I<Channels;I++){
            const auto& Parent=Mate&&R.RandRange(0,1)?*Mate:*this;
            const float Variation=R.FRandRange(-L.Variation,L.Variation)*Parent.Skill(EEffort(I));
            Child.Aptitude[I]=FMath::RoundToInt(100.f*FMath::Clamp(
                Parent.Aptitude[I]*.01f*L.Inheritance+Variation,-L.AptitudeLimit,L.AptitudeLimit));
        }
        return Child;
    }
};
}
