#include "Chimes.h"
#include "DayZero.h"
#include "Audio.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
// A family of small handbells. Attack, decay and offsets are in seconds.
constexpr int32 Hz=22050;
constexpr float ExitFadeSeconds=.065f,TakeFadeSeconds=.18f;
struct FNote
{
    float Start,FrequencyHz,Gain,Attack,Decay;
};
constexpr FNote Bloom[]={
    {0,293.66f,.174f,.013f,.51f},{.074f,440,.131f,.021f,.63f},
    {.17f,554.37f,.082f,.037f,.73f},{.39f,880,.049f,.04f,.49f}
};
constexpr FNote Water[]={
    {0,739.99f,.102f,.006f,.17f},{.06f,493.88f,.123f,.009f,.23f},
    {.141f,329.63f,.16f,.019f,.47f},{.31f,659.25f,.062f,.011f,.36f},
    {.53f,987.77f,.039f,.016f,.34f}
};
constexpr FNote Arrival[]={
    {0,146.83f,.132f,.24f,1.03f},{.18f,220,.095f,.38f,1.02f},
    {.41f,329.63f,.054f,.13f,.84f},{.84f,554.37f,.048f,.18f,.76f}
};
constexpr FNote Lantern[]={
    {0,440,.082f,.047f,.57f},{.27f,659.25f,.044f,.09f,.68f}
};
constexpr FNote CloudPad[]={
    {0,73.416f,.126f,1.8f,3.9f},{.38f,110,.079f,2.36f,3.8f},
    {1.04f,164.81f,.066f,2.6f,3.5f},{1.32f,293.66f,.032f,1.82f,2.94f}
};
constexpr FNote Ignition[]={
    {0,73.416f,.163f,.13f,2.61f},{.012f,146.83f,.112f,.08f,1.93f},
    {.09f,220,.13f,.11f,2.53f},{.18f,369.99f,.083f,.27f,1.69f},
    {.31f,554.37f,.049f,.23f,1.87f},{.59f,880,.022f,.29f,1.73f}
};
constexpr float Chord[]={1.f,1.33333f,1.49831f,2.f};
constexpr double GlowCues[]={.53,.702,.868};

// Rotate each partial by one sample and decay its amplitude. A slightly
// detuned pair creates a slower shimmer under the bright struck overtone.
void Ring(TArray<float>& Mix,int32 Start,float Frequency,float Gain,float Attack,float Decay)
{
    float Sine,Cosine;
    FMath::SinCos(&Sine,&Cosine,2.f*UE_PI*Frequency/Hz);
    const float Loss=FMath::Exp(-1.f/(Hz*Decay));
    Sine*=Loss;Cosine*=Loss;
    const float Ramp=1.f/(Hz*Attack);
    float X=Gain,Y=0;
    for(int32 I=Start;I<Mix.Num();++I){
        Mix[I]+=Y*FMath::Min(1.f,(I-Start)*Ramp);
        const float Rotated=X*Cosine-Y*Sine;
        Y=X*Sine+Y*Cosine;
        X=Rotated;
    }
}

TArray<int16> Strike(TConstArrayView<FNote> Notes,float Gain,float Ratio)
{
    float Seconds=0;
    for(const auto& Note:Notes)Seconds=FMath::Max(Seconds,Note.Start+Note.Decay*4.f);
    TArray<float> Mix;
    Mix.SetNumZeroed(FMath::CeilToInt32(Hz*Seconds));
    for(const auto& Note:Notes){
        const int32 Start=FMath::RoundToInt(Note.Start*Hz);
        const float Base=Note.FrequencyHz*Ratio,Level=Note.Gain*Gain;
        Ring(Mix,Start,Base,Level,Note.Attack,Note.Decay);
        Ring(Mix,Start,Base*2.006f,Level*.32f,Note.Attack,Note.Decay*.79f);
        Ring(Mix,Start,Base*2.687f,Level*.19f,Note.Attack*.67f,Note.Decay*.31f);
    }
    TArray<int16> Samples;
    Samples.Reserve(Mix.Num());
    for(int32 I=0;I<Mix.Num();++I){
        const float Fade=FMath::Min(1.f,(Mix.Num()-1-I)/(ExitFadeSeconds*Hz));
        Samples.Add(int16(32767.f*FMath::Clamp(Mix[I]*Fade,-1.f,1.f)));
    }
    return Samples;
}
}

void FChimes::Quiet()
{
    for(auto& Ref:Voices){
        if(auto* Voice=Ref.Get()){
            if(Voice->bIsPaused)Voice->Stop();
            else Voice->FadeOut(ExitFadeSeconds,0.f);
        }
        Ref.Reset();
    }
}

void FChimes::Stop()
{
    Quiet();
    Scene=EScene::Quiet;LastTime=-1.;
    Track.Reset();
}

void FChimes::Update(AGenesis& P,int32 Frame,int32 FramesPerSecond)
{
    const auto Current=P.Forming?EScene::Formation:P.Twilight?EScene::Herd:P.Divine?EScene::Touch:EScene::Quiet;
    if(Frame==0)Stop();
    if(Scene!=Current){
        Quiet();
        Scene=Current;LastTime=-1.;
    }
    if(Scene==EScene::Quiet)return;
    const bool Recording=Frame>=0;
    if(!Recording&&!P.GetWorld()->AllowAudioPlayback())return;
    double Time=P.Forming?P.Birth->Time:P.Twilight?P.DreamFraction:P.Blessing.Seconds;
    const bool ClosePass=P.Forming&&P.Birth->Sling.Active()&&P.Birth->Sling.Miss();
    if(ClosePass){
        using namespace Nursery;
        const auto& Cast=P.Birth->Sling;
        if(Cast.Stage==EStage::Fall)Time=FMath::Lerp(Time,1.,Cast.Clock/(Cast.Ground?Recovery.FlyInS:Fields.FallS));
        else if(Cast.Ground)Time=Cast.Stage==EStage::Flood?1.+Cast.Clock/Recovery.DisasterS:2.+Cast.Clock/Recovery.GrowthS;
        else Time=Cast.Stage==EStage::Breakup?1.+Cast.Unfold():Cast.Stage==EStage::Dive?2.+Cast.Clock/Fields.DiveS:3.;
    }
    const bool Paused=P.Forming?P.Birth->Paused:P.ClockPaused;
    if(P.Forming?P.Birth->Reverse:P.TimeRate<0){
        Quiet();LastTime=Time;
        return;
    }
    for(auto& Ref:Voices){
        if(auto* Voice=Ref.Get();Voice&&Voice->bIsPaused!=Paused)Voice->SetPaused(Paused);
    }
    if(Paused||Time==LastTime)return;
    if(Time<LastTime){Quiet();LastTime=-1.;}
    auto Play=[&](TConstArrayView<FNote> Notes,float Gain,float Ratio){
        const auto Samples=Strike(Notes,Gain,Ratio);
        if(Recording){
            const int32 Offset=int32(int64(Frame)*Hz/FramesPerSecond);
            const int32 End=Offset+Samples.Num();
            if(Track.Num()<End)Track.SetNumZeroed(End);
            for(int32 K=0;K<Samples.Num();++K){
                int16& Out=Track[Offset+K];
                Out=int16(FMath::Clamp(int32(Out)+Samples[K],-32768,32767));
            }
            return;
        }
        auto& Slot=Voices[Next];
        Next=(Next+1)%UE_ARRAY_COUNT(Voices);
        if(auto* Playing=Slot.Get())Playing->FadeOut(ExitFadeSeconds,0.f);
        auto* Wave=NewObject<USoundWaveProcedural>(&P);
        Wave->NumChannels=1;Wave->SetSampleRate(Hz);
        Wave->Duration=Samples.Num()/float(Hz);
        Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()),Samples.Num()*sizeof(int16));
        Slot=UGameplayStatics::SpawnSound2D(&P,Wave);
        if(Slot.IsValid())Slot->StopDelayed(Wave->Duration);
    };
    if(P.Forming){
        const auto& C=Nursery::Rules;
        auto Crossed=[&](double Mark){return LastTime<Mark&&Time>=Mark;};
        if(ClosePass){
            const bool Strike=P.Birth->Sling.Fate==Nursery::EFate::Impact;
            if(Crossed(1.)){
                Play(Ignition,Strike?1.16f:.62f,Strike?.58f:1.28f);
                if(!Strike)Play(Water,.81f,.86f);
            }else if(P.Birth->Sling.Ground&&Crossed(1.52)&&P.Birth->Sling.SurgeM>0.)Play(Water,1.12f,.57f);
            else if(P.Birth->Sling.Ground&&Crossed(2.51))Play(Bloom,.91f,1.f);
            else if(Crossed(2.))Play(CloudPad,.83f,Strike?.62f:1.f);
            else if(Crossed(2.83))Play(Arrival,.73f,Strike?.69f:1.29f);
        }else if(LastTime<0.||Time-LastTime>C.SeekStep*2.)Play(CloudPad,1.f,1.f);
        else if(Crossed(C.ApproachAt*C.Ignition))Play(Ignition,1.f,1.f);
        else if(Crossed(C.ApproachAt*.55))Play(CloudPad,.86f,.75f);
        else if(Crossed(C.ApproachAt*.73))Play(Lantern,.84f,1.f);
        else if(Crossed(C.ApproachAt))Play(Arrival,1.f,1.f);
        else if(Crossed(C.OrbitAt))Play(CloudPad,.95f,1.f);
        else if(Crossed(.89))Play(Bloom,.82f,1.f);
    }else if(P.Twilight){
        if(LastTime<0.)Play(Arrival,1.f,1.f);
        else if(P.MoteCount>0)for(int32 K=0;K<UE_ARRAY_COUNT(GlowCues);K++){
            if(LastTime>=GlowCues[K]||Time<GlowCues[K])continue;
            const uint32 Day=uint32(FMath::FloorToInt64(P.DreamStart));
            const float Ratio=Chord[(Day+uint32(P.Seed)+K)%UE_ARRAY_COUNT(Chord)];
            const float Gain=.51f+.49f*FMath::Min(1.f,P.MoteCount/120.f);
            Play(Lantern,Gain,Ratio);
            break;
        }
    }else{
        // Playback after a rewind can cross an older release. Use the
        // impulse still on this branch, never the current pointer target.
        for(const auto& Cast:P.Blessing.Casts){
            if(Cast.Start<=LastTime||Cast.Start>Time)continue;
            const float Gain=.46f+.54f*float(Cast.Power);
            if(Cast.Water)Play(Water,Gain,1.f);
            else Play(Bloom,Gain,1.f);
        }
    }
    LastTime=Time;
}

bool FChimes::SaveTake(const FString& Folder,int32 Frames,int32 FramesPerSecond)
{
    if(Track.IsEmpty())return true;
    const int32 Count=int32(int64(Frames)*Hz/FramesPerSecond);
    Track.SetNumZeroed(Count);
    const int32 Fade=FMath::Min(Count,FMath::RoundToInt(Hz*TakeFadeSeconds));
    for(int32 K=0;K<Fade;++K)Track[Count-1-K]=int16(Track[Count-1-K]*float(K)/Fade);
    TArray<uint8> Wav;
    SerializeWaveFile(Wav,reinterpret_cast<const uint8*>(Track.GetData()),Count*sizeof(int16),1,Hz);
    return FFileHelper::SaveArrayToFile(Wav,*(Folder/TEXT("Chimes.wav")));
}
