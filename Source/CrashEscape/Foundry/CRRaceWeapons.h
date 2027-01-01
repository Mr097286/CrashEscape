#pragma once

class AActor;
class ACRRocket;
class ACRVehicle;
struct FHitResult;

namespace CRRaceWeapons
{
    bool Fire(ACRVehicle& Source);
    bool Spill(ACRVehicle& Source);
    bool Impact(ACRRocket& Shot,AActor* Other,const FHitResult& Hit);
}
