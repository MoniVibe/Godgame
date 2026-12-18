#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "Genesis.h"
#include "Shallows.h"
#include "Misc/AutomationTest.h"

namespace Grace
{
// Invoke from Genesis.Surface on the temperate landing. Keep the same tick
// order as the player, including the ecological step before pointer release.
inline bool CheckBlessing(FAutomationTestBase& Test,AGenesis& P)
{
    const double OriginalDay=P.SystemDays;
    const int OriginalRate=P.TimeRate;
    const bool OriginalPause=P.ClockPaused;
    P.TimeRate=1;
    P.ClockPaused=false;
    const auto Exercise=[&]() -> bool {
        const double Dt=Biosphere::Web.StepSeconds;
        const FVector2D Center(.5,.5);
        auto Step=[&](bool Held,FVector2D UV){
            P.TickDay(float(Dt));
            P.TickEcology(Dt);
            P.Refresh();
            P.TickBlessing(Dt,UV,Held);
        };
        if(!P.Plot||P.Plot->Plants.IsEmpty())P.WatchHabitat(TEXT("wildlife"));
        if(!Test.TestTrue(TEXT("A live herb patch is available for the blessing"),P.Plot&&!P.Plot->Plants.IsEmpty()))return false;
        if(!Test.TestTrue(TEXT("Open the divine hand"),P.BeginBlessing()&&P.Divine))return false;
        // Aim straight down at an actual herb. No terrain, rain, plant or
        // inventory values are injected to force a successful spell.
        if(!Test.TestTrue(TEXT("Hand retains a near-ground plot"),P.Plot&&!P.Plot->Plants.IsEmpty()))return false;
        const auto& Plants=P.Plot->Plants;
        int Nearest=0;
        for(int K=1;K<Plants.Num();K++)
            if(FVector::DistSquared(Plants[K].Base,P.EyeMetres)<FVector::DistSquared(Plants[Nearest].Base,P.EyeMetres))Nearest=K;
        P.Axis=Plants[Nearest].Base.GetSafeNormal();
        P.PitchOffset=-P.BasePitch();
        P.Refresh();
        auto& Touch=P.Blessing;
        Step(true,Center);
        if(!Test.TestTrue(TEXT("Initial press charges over real soil"),Touch.Valid&&Touch.Fertile&&!Touch.Water&&Touch.Held&&Touch.Charge>0.&&Touch.Casts.IsEmpty()))return false;
        Step(false,FVector2D(-1.,-1.));
        if(!Test.TestTrue(TEXT("Leaving the viewport cancels a pending cast"),!Touch.Valid&&!Touch.Held&&Touch.Casts.IsEmpty()))return false;
        for(int K=0;K<=FMath::CeilToInt(Rules.ChargeSeconds/Dt);K++)Step(true,Center);
        if(!Test.TestTrue(TEXT("Hold reaches full strength without casting early"),Touch.Charge==1.&&Touch.Casts.IsEmpty()))return false;
        Step(false,Center);
        if(!Test.TestTrue(TEXT("Release creates a single fertile impulse"),P.Plot&&Touch.Casts.Num()==1&&
            !Touch.Casts[0].Water&&!Touch.Casts[0].Shoots.IsEmpty()&&Touch.Charge==0.))return false;
        const double ReleasedAt=Touch.Seconds;
        const int ReleasedTick=P.Plot->Now.Ticks;
        P.ClockPaused=true;
        Step(true,Center);
        if(!Test.TestTrue(TEXT("Pause freezes the wave and the food web"),Touch.Seconds==ReleasedAt&&Touch.Charge==0.&&P.Plot->Now.Ticks==ReleasedTick))return false;
        P.ClockPaused=false;

        // A detached plot advances with the same sunlight and weather, but
        // only the exact local patch that received the impulse is irrigated.
        auto Water=[](const Biosphere::FCommunity& S){
            double Sum=0.;
            for(const auto& Herb:S.Herbs)Sum+=Herb.Water;
            return Sum;
        };
        const double Before=Water(P.Plot->Now);
        Biosphere::FPlot Control=*P.Plot;
        Step(false,Center);
        Control.Advance(P);
        const double After=Water(P.Plot->Now),Untouched=Water(Control.Now);
        if(!Test.TestTrue(TEXT("Water reaches local herbs without adding nutrients"),After>Untouched&&
            FMath::IsNearlyEqual(P.Plot->Now.Stock(),Control.Now.Stock(),1.e-6)))return false;
        P.TimeRate=-1;
        Step(false,Center);
        if(!Test.TestTrue(TEXT("Rewind recovers pre-irrigation water"),P.Plot->Now.Ticks==ReleasedTick&&Water(P.Plot->Now)==Before))return false;
        P.TimeRate=1;
        Step(false,Center);
        if(!Test.TestEqual(TEXT("Forward replay recharges exactly once"),Water(P.Plot->Now),After,1.e-6))return false;
        const int SpreadSteps=FMath::CeilToInt((Rules.WaveSeconds+Rules.PetalSeconds)/Dt);
        for(int K=0;K<SpreadSteps;K++)Step(false,Center);
        const int Flowers=Touch.Flowers;
        if(!Test.TestTrue(TEXT("A single release opens flowers over time"),Flowers>0&&Touch.Casts.Num()==1))return false;
        P.TimeRate=-1;
        for(int K=0;K<SpreadSteps+5;K++)Step(false,Center);
        if(!Test.TestTrue(TEXT("Rewind hides the future flowers"),Touch.Flowers==0&&Touch.Seconds<ReleasedAt))return false;
        P.TimeRate=1;
        Step(true,Center);
        Step(false,Center);
        if(!Test.TestTrue(TEXT("Earlier tap replaces the future cast with a smaller one"),Touch.Casts.Num()==1&&
            Touch.Casts[0].Start<ReleasedAt&&Touch.Casts[0].RadiusM<Rules.MaxRadiusM))return false;
        P.EndBlessing();
        if(!Test.TestTrue(TEXT("Closing the hand clears the local effects"),!P.Divine&&Touch.Casts.IsEmpty()&&Touch.Flowers==0))return false;

        if(!Test.TestTrue(TEXT("Reach a tidal shore"),P.WatchHeavens(Aurum::EView::Shore)))return false;
        P.LookUp(.5);
        if(!Test.TestTrue(TEXT("Enter divine touch from the shore"),P.BeginBlessing()&&P.Divine&&P.Observatory.View==Aurum::EView::Free))return false;
        // The coastline can cut across either half of the viewport.
        FVector2D Sea=Center;
        for(int K=0;K<25&&!Touch.Water;K++){
            Sea=FVector2D(.1+.2*(K%5),.1+.2*(K/5));
            P.TickBlessing(0.,Sea,false);
        }
        if(!Test.TestTrue(TEXT("Pick liquid water with the hand"),Touch.Valid&&Touch.Water&&!Touch.Fertile))return false;
        Step(true,Sea);
        Step(false,Sea);
        if(!Test.TestTrue(TEXT("Water ripples without underwater flowers"),Touch.Casts.Num()==1&&
            Touch.Casts[0].Water&&Touch.Casts[0].Shoots.IsEmpty()&&Touch.Flowers==0))return false;
        if(!Test.TestTrue(TEXT("Coast has a touch-scale water grid"),P.Surf&&P.Surf->Mode==Coast::EScale::Touch))return false;
        const auto Where=Touch.Casts[0].Origin;
        const double Still=P.Surf->Offset(Where);
        Step(false,Sea);
        const double Pulse=P.Surf->Offset(Where);
        const int Tick=P.Surf->Grid.Tick;
        P.ClockPaused=true;
        Step(false,Sea);
        if(!Test.TestTrue(TEXT("Paused water holds its level"),P.Surf->Grid.Tick==Tick&&P.Surf->Offset(Where)==Pulse))return false;
        P.ClockPaused=false;
        P.TimeRate=-1;
        Step(false,Sea);
        const double Rewound=P.Surf->Offset(Where);
        P.TimeRate=1;
        Step(false,Sea);
        UE_LOG(LogTemp,Display,TEXT("Shallows tap initial_m=%.5f pulse_m=%.5f rewind_m=%.5f replay_m=%.5f"),Still,Pulse,Rewound,P.Surf->Offset(Where));
        if(!Test.TestTrue(TEXT("Touch displaces water and follows rewind"),Pulse<Still-.0001&&FMath::Abs(Rewound-Still)<.001&&
            FMath::Abs(P.Surf->Offset(Where)-Pulse)<.001))return false;
        UE_LOG(LogTemp,Display,TEXT("Blessing proof flowers=%d water_gain=%.6f shore_radius_m=%.3f replay=1 branch=1"),
            Flowers,After-Untouched,Touch.Casts[0].RadiusM);
        return true;
    };
    const bool Passed=Exercise();
    if(P.Divine)P.EndBlessing();
    P.ReturnFromSky();
    P.SetDay(OriginalDay,true);
    P.TimeRate=OriginalRate;
    P.ClockPaused=OriginalPause;
    P.Home();P.Route(1.);P.Refresh();
    return Test.TestTrue(TEXT("Landing restored after blessing trials"),!P.Divine&&P.Observatory.View==Aurum::EView::Free&&
        P.Plot&&P.Plot->Now.Ticks==0&&P.SystemDays==OriginalDay)&&Passed;
}
}
#endif
