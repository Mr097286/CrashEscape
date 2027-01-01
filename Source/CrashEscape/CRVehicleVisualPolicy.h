#pragma once

#include "CRGame.h"

namespace CRVehicleVisualPolicy
{
    // Every active car now has its wheel assembly installed, including Onyx's replacement set.
    inline bool ShowWheels(ECRVehicleKind /*Kind*/)
    {
        return true;
    }

    inline bool ShowPart(ECRVehicleKind Kind, int32 Type)
    {
        return Type != 2 || ShowWheels(Kind);
    }
}
