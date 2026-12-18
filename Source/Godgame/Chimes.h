#pragma once
#include "CoreMinimal.h"

class AGenesis;
class UAudioComponent;

// One observer for the live clock and frame-stepped camera. No simulation
// state depends on the presence of a sound device or a recorded track.
struct FChimes
{
    void Update(AGenesis& P,int32 Frame=INDEX_NONE,int32 FramesPerSecond=30);
    bool SaveTake(const FString& Folder,int32 Frames,int32 FramesPerSecond);
    void Stop();

private:
    TWeakObjectPtr<UAudioComponent> Voices[3];
    int32 Next=0;
    enum class EScene { Quiet, Touch, Herd, Formation };
    EScene Scene=EScene::Quiet;
    double LastTime=-1.;
    TArray<int16> Track;
    void Quiet();
};
