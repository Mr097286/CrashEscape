#pragma once

#include "CoreMinimal.h"

class ACRVehicle;
class UMaterialInstanceDynamic;

// The circuit has a separate local collection. Derby loadouts never depend on it.
namespace CRFoundryProgress
{
    int32 Balance();
    void Award(int32 Points);

    int32 Selection();
    void SaveSelection(int32 VehicleKind);
    int32 Price(int32 VehicleKind);
    bool Unlocked(int32 VehicleKind);
    bool Purchase(int32 VehicleKind);

    int32 Style(int32 VehicleKind);
    int32 StylePrice(int32 Id);
    bool OwnsStyle(int32 VehicleKind,int32 Id);
    bool EquipStyle(int32 VehicleKind,int32 Id);
    void ConfigureMaterial(UMaterialInstanceDynamic& Material,int32 Kind,int32 Id,bool bWheel,bool bRear);
    void ApplyStyle(ACRVehicle* Car);
}
