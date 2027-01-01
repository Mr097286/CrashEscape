#pragma once

#include "CRYardBase.h"
#include "CRYardCarrier.generated.h"

class ACRVehicle;

// The truck faces +X. The middle bed drops to make a jump, and the adjacent
// unloading bed fires a counter-running car on a separate lane.
UCLASS()
class CRASHESCAPE_API ACRYardCarrier : public ACRYardBase
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    bool IsDeployed() const { return ReleasedAt >= 0.; }
    bool HasReleasedCargo() const { return bUnloaded; }

private:
    UPROPERTY(ReplicatedUsing=OnRep_Carrier) double ReleasedAt = -1.;
    UPROPERTY(ReplicatedUsing=OnRep_Carrier) bool bUnloaded = false;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> JumpBed;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> SideBed;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> LoadDisplay;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> TripBar;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> WheelStop;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Shuttle;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> GoLight;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> StopLight;

    UFUNCTION() void OnRep_Carrier();
    double Clock() const;
    bool Struck() const;
    bool LaneClear(FVector Center,FVector HalfSize) const;
    void ApplyPose(double Age);
    void Unload();
    void BuildTruck();
    void BuildBeds();
};
