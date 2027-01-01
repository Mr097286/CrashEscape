#pragma once

#include "CoreMinimal.h"

class ACRVehicle;
class ACameraActor;
class UStaticMeshComponent;
enum class ECRVehicleKind : uint8;

namespace CRCabin
{
    void Refresh(ACRVehicle& Car);
    void Wreck(UStaticMeshComponent& Shell,ECRVehicleKind Kind);
#if !UE_BUILD_SHIPPING
    void Inspect(ACRVehicle& Car,ACameraActor& Camera);
#endif
}
