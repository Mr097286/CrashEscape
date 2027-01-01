#pragma once

#include "CoreMinimal.h"

class AActor;
class ACRVehicle;
class UMaterialInterface;
class UStaticMeshComponent;

namespace CRVehicleUnderbody
{
    inline const FName Tag(TEXT("CR_VehicleUnderbody"));
    inline const FName FrontBackingTag(TEXT("CR_VehicleFrontBacking"));
    inline const FName InteriorTag(TEXT("CR_VehicleDamageInterior"));
    // Sections 0..6 back detached body panels; 7..10 line the four wheel wells.
    inline constexpr int32 WheelSection = 7;
    void RefreshEngine(ACRVehicle& Vehicle);
    void RefreshCritical(ACRVehicle& Vehicle);
    void RefreshWreck(AActor& Owner, UStaticMeshComponent& Shell, UMaterialInterface* Charcoal);
}
