#pragma once
#include "CRMysteryPickup.h"
#if !UE_BUILD_SHIPPING
// Only automated fixtures call this. Production pickup code has no reward override.
inline void CRSeedMysteryForQA(ECRPickupKind Kind)
{
    for(int32 Seed=1;Seed<10000;++Seed)
    {
        FMath::RandInit(Seed);
        if(CRMysteryPickup::Result(FMath::RandHelper(CRMysteryPickup::Tickets))==Kind)
        {FMath::RandInit(Seed);return;}
    }
    checkNoEntry();
}
#endif
