#pragma once

#include "CRYardBase.h"
#include "CRPanelDebris.h"
#include "Engine/NetSerialization.h"
#include "CRWorkshopCargo.generated.h"

class ACRVehicle;

namespace CRWorkshopCargo
{
    void Install(UWorld* W);
}

// The existing structural debris contact solver handles the vehicle side
// of each impact. There is only one physics hull under the painted skin.
UCLASS(NotPlaceable)
class CRASHESCAPE_API ACRWorkshopDrop : public ACRPanelDebris
{
    GENERATED_BODY()
public:
    ACRWorkshopDrop();
};

UCLASS(NotPlaceable)
class CRASHESCAPE_API ACRWorkshopCargo : public ACRYardBase
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    enum EStation : uint8 { Steel,Fuel,Oil };
    UPROPERTY(Replicated) uint8 Station=Steel;
private:
    friend class FCRWorkshopCargoTest;
    UPROPERTY(ReplicatedUsing=Sync) float TriggerAt=-1.f;
    UPROPERTY(ReplicatedUsing=Sync) bool bSpent=false;
    UPROPERTY(ReplicatedUsing=Sync) TObjectPtr<ACRWorkshopDrop> Loose;
    UPROPERTY(ReplicatedUsing=Sync) FVector_NetQuantize10 Crease=FVector::ZeroVector;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Load;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Cables;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Lamps;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Folds;
    TArray<FTransform> Rest;
    void Gantry();
    void Barrel();
    void Drop();
    void BurstDrum(ACRVehicle& Car,float Now);
    void ResetStation();
    ACRVehicle* Contact() const;
    UFUNCTION() void Sync();
    UFUNCTION(NetMulticast,Unreliable) void Signal(uint8 Event,FVector_NetQuantize Where);
    UFUNCTION() void Strike(UPrimitiveComponent* Mine,AActor* Other,UPrimitiveComponent* OtherPart,FVector Impulse,const FHitResult& Hit);
};
