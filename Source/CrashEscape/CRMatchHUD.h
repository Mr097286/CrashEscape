#pragma once
#include "CoreMinimal.h"
class ACRDriver;
class ACRMeteorBoss;
namespace CRMatchHUD
{
    FString Alert(const ACRDriver* Driver);
    ACRMeteorBoss* NearbyBoss(const ACRDriver* Driver);
}
