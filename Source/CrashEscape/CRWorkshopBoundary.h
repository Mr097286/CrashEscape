#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRWorkshopBoundary.generated.h"

class ACRVehicle;
class UProceduralMeshComponent;

namespace CRWorkshopBoundary
{
    void Install(UWorld* W);
}

// One always-relevant actor builds the perimeter on each machine. Only the
// impact point and its strength cross the network, never individual sectors.
UCLASS(NotPlaceable)
class CRASHESCAPE_API ACRWorkshopBoundary : public AActor
{
    GENERATED_BODY()
public:
    ACRWorkshopBoundary();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
private:
    friend class FCRWorkshopWallTest;
    struct FWave
    {
        double Angle,Height,RadiusScale,At;
    };
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Light;
    TMap<TWeakObjectPtr<ACRVehicle>,double> NextImpact;
    TArray<FWave> Waves;
    UFUNCTION() void WallContact(UPrimitiveComponent* Component,AActor* Other,UPrimitiveComponent* OtherPart,
        FVector NormalImpulse,const FHitResult& Hit);
    UFUNCTION(NetMulticast,Unreliable) void Propagate(FVector_NetQuantize Contact,uint8 Strength);
    void DrawWaves(double Now);
};
