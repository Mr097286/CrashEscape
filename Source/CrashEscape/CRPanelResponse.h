#pragma once
#include "CoreMinimal.h"

class ACRVehicle;
namespace CRPanelResponse
{
    struct FRub
    {
        FVector Contact=FVector::ZeroVector;
        float Strength=0.f;
        int32 Wheel=INDEX_NONE;
    };
    FRub FrontTyreRub(const ACRVehicle& Car);
}
