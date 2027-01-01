#pragma once
#include "CoreMinimal.h"

namespace CRDentCapacity
{
    // One mesh has four 8-float channels. Other parts can still display
    // independent contacts stored in the replicated history.
    constexpr int32 MaterialSlots=4;
    constexpr int32 History=8;
    static_assert(History>MaterialSlots);
}
