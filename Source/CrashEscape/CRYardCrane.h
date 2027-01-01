#pragma once

#include "CoreMinimal.h"
#include "CRYardBase.h"
#include "CRYardCrane.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

// Only the collision body needs independent movement replication. The
// painted shell and loose pieces already belong to the parent gantry.
UCLASS(NotPlaceable)
class CRASHESCAPE_API ACRYardWreck : public AActor
{
    GENERATED_BODY()
public:
    ACRYardWreck();
    UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Body;
    void SetVehicleContact(bool Enabled);
};

USTRUCT()
struct FCRYardHoist
{
    GENERATED_BODY()
    UPROPERTY() uint8 Mode=0;
    UPROPERTY() float At=0.f;
    UPROPERTY() float From=0.f;
    UPROPERTY() float CycleAt=-1.f;
    UPROPERTY() TObjectPtr<ACRYardWreck> Wreck;
    UPROPERTY() bool bSolid=false;
    UPROPERTY() bool bCaught=false;
};

// Cargo belongs to the hoist. A playable vehicle never becomes a child
// of the crane, even if it is parked exactly below the magnet.
UCLASS()
class CRASHESCAPE_API ACRYardCrane : public ACRYardBase
{
    GENERATED_BODY()
public:
    ACRYardCrane();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    friend class FCRYardCraneTest;
    UPROPERTY(ReplicatedUsing=OnRep_Hoist) FCRYardHoist Hoist;
    UFUNCTION() void OnRep_Hoist();
    UPROPERTY() TObjectPtr<UBoxComponent> GroundStop;
    UPROPERTY() TObjectPtr<USceneComponent> Hook;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Cargo;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Lines;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Signals;
    float CableScale=1.f,HookTop=0.f;
    int32 Lit=INDEX_NONE;
    UPROPERTY() TObjectPtr<USceneComponent> Salvage;
    UPROPERTY() TObjectPtr<USceneComponent> Tower;
    UPROPERTY() TObjectPtr<USceneComponent> Guide;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Panels;
    TArray<FTransform> PanelOrigins;
    FTransform ShellOrigin;
    bool bLanded=false,bPanelsOff=false;
    void ReleaseLoad(float Now);
    void ResetLoad(float Now);
    void SyncLoad();
    bool ContactClear() const;
    UFUNCTION() void CargoHit(UPrimitiveComponent* Mine,AActor* Other,UPrimitiveComponent* Their,
                              FVector Impulse,const FHitResult& Hit);
    float ServerClock() const;
    float HeightAt(float Now) const;
    bool Occupied(bool Strip) const;
    void SwitchTo(uint8 Next,float Now);
    void StepHoist(float Now);
    void PoseHoist(float Now);
    void MakeGantry();
    void MakeLoad();
};
