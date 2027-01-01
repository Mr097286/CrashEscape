#pragma once
#include "CRGame.h"
#include "CRPickups.generated.h"
class UTextRenderComponent;
class UStaticMeshComponent;
class UProceduralMeshComponent;
UCLASS()
class CRASHESCAPE_API ACRPowerup : public AActor
{
    GENERATED_BODY()
public:
    ACRPowerup();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,ReplicatedUsing=RefreshPickup,Category="Pickup") ECRPickupKind Kind=ECRPickupKind::Boost;
    UPROPERTY(ReplicatedUsing=RefreshPickup) float ReadyAt=0;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> Label;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Icon;
    UFUNCTION() void RefreshPickup();
    UFUNCTION(NetMulticast,Unreliable) void PickupRibbonCue();
    bool Collect(ACRDriver* Driver);
    bool Available() const;
    bool Relocate();
    int32 SpawnZone=0;
    bool bRelocateOnReady=false;
private:
    float NextCheck=0;
};
UCLASS()
class CRASHESCAPE_API ACRBananaLure : public AActor
{
    GENERATED_BODY()
public:
    ACRBananaLure();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Visual;
    static bool Throw(ACRDriver* Driver,const FVector& Target);
    bool Attract(ACRMonkey* Monkey);
private:
    float ExpiresAt=0;
    TWeakObjectPtr<ACRMonkey> Claimed;
};
namespace CRPickups { FString Name(ECRPickupKind Kind); void Spawn(UWorld* World); bool FindSpawn(UWorld* World,int32 Zone,FVector& Position,const AActor* Ignore=nullptr,ECRPickupKind Kind=ECRPickupKind::None); }
