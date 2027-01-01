#include "CRGameplayExperiments.h"
#include "CRGame.h"
#include "Engine/World.h"
#include "Misc/ConfigCacheIni.h"

uint8 CRGameplay::ReadFeatures()
{
    uint8 Mask=0;const TCHAR* Keys[]={TEXT("CombatAI"),TEXT("VehicleRoles"),TEXT("ImpactCues"),TEXT("BossAttacks"),TEXT("AbilityCues"),TEXT("FinalZone"),TEXT("PanelDamage")};
    for(int I=0;I<UE_ARRAY_COUNT(Keys);++I){bool Value=true;GConfig->GetBool(TEXT("CrashEscape.GameplayExperiments"),Keys[I],Value,GGameIni);if(Value)Mask|=1<<I;}
    return Mask;
}
bool CRGameplay::Enabled(const UWorld* World,EFeature Feature)
{
    const auto* State=World?World->GetGameState<ACRGameState>():nullptr;
    return ((State?State->GameplayFeatures:All)&Feature)!=0;
}
CRSurface::FResponse CRGameplay::SurfaceResponse(const UWorld* World,ECRVehicleKind Kind,CRSurface::EType Surface)
{
    auto R=CRSurface::Response(Surface);if(!Enabled(World,VehicleRoles))return R;
    const bool Offroad=Kind==ECRVehicleKind::Trap||Kind==ECRVehicleKind::Jumper||Kind==ECRVehicleKind::Armored;
    const bool Road=Kind==ECRVehicleKind::Muscle||Kind==ECRVehicleKind::Klin;
    if(Surface==CRSurface::Dirt||Surface==CRSurface::Grass||Surface==CRSurface::Mud)
    {
        if(Offroad){R.Grip*=Surface==CRSurface::Mud?1.22f:1.16f;R.SideGrip*=1.15f;R.Rolling*=.84f;}
        else if(Road){R.Grip*=.90f;R.SideGrip*=.88f;R.Rolling*=1.12f;}
        else if(Kind==ECRVehicleKind::Bike||Kind==ECRVehicleKind::Tricycle){R.SideGrip*=.92f;R.Rolling*=1.05f;}
    }
    else if(Surface==CRSurface::Asphalt&&Road){R.SideGrip*=1.10f;R.Grip*=1.05f;}
    return R;
}
const TCHAR* CRGameplay::RoleName(ECRVehicleKind K)
{
    switch(K)
    {
    case ECRVehicleKind::Trap:case ECRVehicleKind::Jumper:case ECRVehicleKind::Armored:return TEXT("Внедорожник · сцепление на грунте");
    case ECRVehicleKind::Ram:case ECRVehicleKind::Shield:case ECRVehicleKind::Magnet:return TEXT("Тяжёлый · сильный таран");
    case ECRVehicleKind::Muscle:case ECRVehicleKind::Klin:return TEXT("Дорожный · точное руление");
    case ECRVehicleKind::Bike:case ECRVehicleKind::Tricycle:return TEXT("Лёгкий · быстрый разгон");
    case ECRVehicleKind::Hover:return TEXT("Ховер · плавное скольжение");
    default:return TEXT("Универсал · разгон и манёвренность");
    }
}
float CRGameplay::RamMultiplier(const UWorld* World,ECRVehicleKind K)
{
    if(!Enabled(World,VehicleRoles))return 1;
    switch(K){case ECRVehicleKind::Ram:return 1.18f;case ECRVehicleKind::Shield:case ECRVehicleKind::Magnet:return 1.10f;case ECRVehicleKind::Bike:case ECRVehicleKind::Tricycle:return .92f;default:return 1;}
}
