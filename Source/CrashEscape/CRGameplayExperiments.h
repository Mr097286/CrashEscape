#pragma once
#include "CoreMinimal.h"
#include "CRDrivingSurface.h"
enum class ECRVehicleKind : uint8;
class UWorld;

namespace CRGameplay
{
    enum EFeature : uint8 { CombatAI=1, VehicleRoles=2, ImpactCues=4, BossAttacks=8, AbilityCues=16, FinalZone=32, PanelDamage=64 };
    constexpr uint8 All=127;
    uint8 ReadFeatures();
    bool Enabled(const UWorld* World,EFeature Feature);
    CRSurface::FResponse SurfaceResponse(const UWorld* World,ECRVehicleKind Kind,CRSurface::EType Surface);
    const TCHAR* RoleName(ECRVehicleKind Kind);
    float RamMultiplier(const UWorld* World,ECRVehicleKind Kind);
}
