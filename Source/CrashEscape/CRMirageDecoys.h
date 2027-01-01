#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/Actor.h"
#include "CRMirageDecoys.generated.h"

class ACRVehicle;
class UStaticMeshComponent;

USTRUCT()
struct FCRMirageRouteSample
{
    GENERATED_BODY()

    UPROPERTY() FVector_NetQuantize10 Position;
    UPROPERTY() FVector_NetQuantizeNormal Up = FVector::UpVector;
};

USTRUCT()
struct FCRMirageRoute
{
    GENERATED_BODY()

    UPROPERTY() TArray<FCRMirageRouteSample> Samples;
};

UCLASS(NotPlaceable)
class CRASHESCAPE_API ACRMirageDecoys : public AActor
{
    GENERATED_BODY()

public:
    static constexpr float Duration = 2.0f;

    ACRMirageDecoys();
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    void Tick(float DeltaSeconds) override;
    void EndPlay(const EEndPlayReason::Type Reason) override;

    bool Initialize(ACRVehicle* Vehicle);
    int32 DecoyCount() const { return Routes.Num(); }
    int32 VisibleDecoyCount() const;
    FVector DecoyLocation(int32 Index) const;
    bool TryGetRoutePosition(int32 Index, FVector& Position) const;

private:
    struct FWheelVisual
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        FQuat RestRotation;
        float Radius;
        int32 Branch;
    };

    UPROPERTY(Replicated) TObjectPtr<ACRVehicle> SourceCar;
    UPROPERTY(Replicated) TArray<FCRMirageRoute> Routes;
    UPROPERTY(Replicated) float StartedAt = 0.f;
    UPROPERTY(Replicated) FVector CopyScale = FVector::OneVector;
    UPROPERTY(Replicated) FRotator StartRotation = FRotator::ZeroRotator;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> Branches;
    TArray<FWheelVisual> Wheels;

    float Clock() const;
    float Age() const { return Clock() - StartedAt; }
    void BuildVisuals();
    bool SampleRoute(int32 Index, float Elapsed, FVector& Position, FQuat& Rotation, float& Distance) const;
};

namespace CRMirageDecoys
{
    bool Activate(ACRVehicle* Vehicle);
    bool TryGetLurePosition(const ACRVehicle* Source, uint32 Selector, FVector& Position);
}
