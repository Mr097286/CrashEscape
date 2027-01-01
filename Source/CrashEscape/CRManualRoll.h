#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CRManualRoll.generated.h"

class ACRDriver;
class ACRVehicle;

// The owner's physics tick supplies actual contact samples. No tick, RPC,
// replication or persistent vehicle state of its own.
UCLASS(Transient)
class UCRManualRoll final : public UActorComponent
{
    GENERATED_BODY()
public:
    void Step(ACRVehicle& Car,TConstArrayView<FHitResult> Contacts,float Dt);
private:
    TWeakObjectPtr<ACRDriver> Occupant;
    float LastSample=-1.f;
    float Settled=0.f;
    float PulseEnd=-1.f;
    int32 Previous=0;
};
