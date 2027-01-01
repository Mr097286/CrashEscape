#pragma once
#include "CoreMinimal.h"
#include "CRDrivingSurface.h"

namespace CRContactFoley
{
    // One bank table for preloading and playback. No filesystem probes during a hit.
    inline const FName Banks[]={
        TEXT("MetalLight"),TEXT("Metal"),TEXT("MetalHeavy"),TEXT("Hood"),TEXT("Bumper"),
        TEXT("Plastic"),TEXT("Lens"),TEXT("Tear"),TEXT("Scrape"),TEXT("Grind"),
        TEXT("Rubber"),TEXT("RollTire"),TEXT("Rattle"),TEXT("Touchdown"),TEXT("SoftLand")
    };

    inline bool HasBank(FName Bank)
    {
        for(FName Key:Banks)if(Key==Bank)return true;
        return false;
    }

    inline FName LandingBank(uint8 Surface)
    {
        return Surface==CRSurface::Dirt||Surface==CRSurface::Mud||Surface==CRSurface::Grass
            ?TEXT("SoftLand"):TEXT("Touchdown");
    }
}
