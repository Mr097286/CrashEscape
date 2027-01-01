#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRTomato.generated.h"

class ACRDriver;
class ACRVehicle;
class UStaticMeshComponent;

UCLASS(Transient,NotPlaceable)
class ACRTomato final : public AActor
{
    GENERATED_BODY()
public:
    ACRTomato();
    static bool Throw(ACRDriver& From,const FVector& Aim);
    void Tick(float Seconds) override;
    void BeginPlay() override;
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(Replicated) TObjectPtr<ACRVehicle> Target;
    UPROPERTY(Replicated) FVector_NetQuantize10 Origin;
    UPROPERTY(Replicated) float Launched=0.f;
    UPROPERTY(Replicated) float Duration=0.f;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Fruit;
    TWeakObjectPtr<ACRDriver> Victim;
    TWeakObjectPtr<ACRDriver> Thrower;
};
