#pragma once
#include "CoreMinimal.h"

class ACRVehicle;
struct FCRTrack;

namespace CRRaceBlink
{
    // All distances are centimetres. The station is absolute, including the
    // completed laps. A failed transfer leaves the car and both outputs intact.
    bool Shift(const FCRTrack& Track,ACRVehicle& Car,TConstArrayView<ACRVehicle*> Cars,
        double From,double Lane,double& OutDistance,double& OutLane);
}

