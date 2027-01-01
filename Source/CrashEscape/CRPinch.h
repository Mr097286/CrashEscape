#pragma once

#include "CoreMinimal.h"

class ACRVehicle;
namespace CRPinch
{
    // Called only for an accepted car-to-car bodywork load, on the server.
    TOptional<FVector> Apply(ACRVehicle& Car,const FVector& WorldPoint,float Sheet,const FVector* RecentWallLocal);
}
