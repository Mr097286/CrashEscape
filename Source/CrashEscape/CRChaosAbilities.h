#pragma once
#include "CRGame.h"
#include "CRChaosAbilities.generated.h"
class UProceduralMeshComponent;
class UAudioComponent;
USTRUCT()
struct FCROilSample
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize10 Center;
    UPROPERTY() FVector_NetQuantize10 Left;
    UPROPERTY() FVector_NetQuantize10 Right;
    UPROPERTY() float LaidAt=0;
};
UCLASS()
class CRASHESCAPE_API ACRRoadTrap : public AActor
{
    GENERATED_BODY()
public:
    ACRRoadTrap();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(ReplicatedUsing=BuildVisual) ECRPickupKind Kind=ECRPickupKind::Teleport;
    UPROPERTY(Replicated) float BornAt=0;
    UPROPERTY(Replicated) bool bTriggered=false;
    UPROPERTY(Replicated) float TriggeredAt=0;
    UPROPERTY(Replicated) float CaptureDuration=.68f;
    TWeakObjectPtr<ACRVehicle> PortalDeployerInField;
    UPROPERTY(Replicated) TObjectPtr<ACRVehicle> OilSource;
    UPROPERTY(Replicated) float OilStopAt=0;
    UPROPERTY(ReplicatedUsing=BuildOilVisual) TArray<FCROilSample> OilSamples;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Surface;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> PortalHum;
    UFUNCTION() void BuildVisual();
    UFUNCTION() void BuildOilVisual();
    bool AppendOilSample(ACRVehicle* Car);
    void TickOil(float Now);
    bool TouchesOil(ACRVehicle* Car,const FVector& Previous) const;
    UFUNCTION(NetMulticast,Unreliable) void TriggerCue(FVector_NetQuantize Destination);
    bool TryAffect(ACRVehicle* Car,const FVector& Previous);
private:
    TMap<TWeakObjectPtr<ACRVehicle>,FVector> PreviousCars;
    float NextOilSample=0,OilDistance=0,NextOilVisual=0;
    void BuildOilSpray(float Now);
    void PullNearbyVehicle(ACRVehicle* Car);
};
namespace CRChaos
{
    bool FindPortalDestination(ACRVehicle* Car,const FVector& Source,FVector& Destination);
    FVector PortalExitVelocity(const FVector& Incoming);
    bool IsAbility(ECRPickupKind Kind);
    bool Activate(ACRDriver* Driver,const FVector& Aim,ECRPickupKind Selected=ECRPickupKind::None);
    bool FindRoadPlacement(ACRVehicle* Car,ACRDriver* Driver,FTransform& Transform);
    void ShakeMonkeys(ACRVehicle* Car);
    bool HasMonkey(const ACRVehicle* Car);
}


