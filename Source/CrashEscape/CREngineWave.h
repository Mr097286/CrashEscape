#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "CREngineDSP.h"
#include <atomic>
#include "CREngineWave.generated.h"

// A sound instance belongs to one audio component. The game thread publishes
// a single snapshot, the mixer consumes it without touching vehicle objects.
UCLASS(Transient)
class UCREngineWave final : public USoundWaveProcedural
{
    GENERATED_BODY()
public:
    UCREngineWave(const FObjectInitializer& Init);
    void Setup(const CREngineDSP::FProfile& Profile,uint32 Instance);
    int32 Kind() const { return Voice.Spec?Voice.Spec->Kind:INDEX_NONE; }
    void SetDrive(float RPM,float Load,bool Shifting,bool Damaged);
    virtual int32 OnGeneratePCMAudio(TArray<uint8>& Buffer,int32 Samples) override;
private:
    CREngineDSP::FVoice Voice;
    std::atomic<uint32> Packet{850u};
};
