#pragma once
#include "CoreMinimal.h"
#include "CRMatchRoster.generated.h"

class ACRDriver;

USTRUCT()
struct FCRMatchParticipant
{
    GENERATED_BODY()
    UPROPERTY() int32 Id=0;
    UPROPERTY() FString Name;
    UPROPERTY() int32 VehicleKind=INDEX_NONE;
    UPROPERTY() int32 PingMilliseconds=INDEX_NONE;
    UPROPERTY() int32 Place=0;
    UPROPERTY() bool bReady=false;
    UPROPERTY() bool bBot=false;
    UPROPERTY() bool bReplacement=false;
    UPROPERTY() bool bConnected=true;
    UPROPERTY() bool bAlive=true;
    UPROPERTY() bool bInVehicle=false;
};

namespace CRMatchRoster
{
    constexpr int32 Capacity=15;
    FString CleanName(const FString& Name);
    FString NameFor(const ACRDriver* Driver);
}
