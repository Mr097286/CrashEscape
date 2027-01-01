#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "CRSalvageLook.generated.h"

class ACRVehicle;
enum class ECRVehicleKind : uint8;

namespace CRSalvageLook
{
    void Install(ACRVehicle& Target,int32 Slot,ECRVehicleKind Donor,int32 DonorSlot,FVector SourcePos);
    void Clear(ACRVehicle& Target);
}

// Server creates one small replicated component per fitted part. Only the
// original pickup event is networked. Clients follow their own animated mounts.
UCLASS()
class CRASHESCAPE_API UCRSalvageLook : public UActorComponent
{
    GENERATED_BODY()
public:
    UCRSalvageLook();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void TickComponent(float Delta,ELevelTick Type,FActorComponentTickFunction* Tick) override;
    virtual void OnComponentDestroyed(bool bHierarchy) override;
    UPROPERTY(Replicated) int32 Slot=INDEX_NONE;
    UPROPERTY(Replicated) int32 DonorSlot=INDEX_NONE;
    UPROPERTY(Replicated) uint8 Model=255;
    UPROPERTY(Replicated) uint8 Receiver=255;
    UPROPERTY(Replicated) float Started=0;
    UPROPERTY(Replicated) FVector_NetQuantize10 From=FVector::ZeroVector;
private:
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Piece;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Paint;
    UPROPERTY(Transient) TObjectPtr<class UStaticMesh> Raw;
    TWeakObjectPtr<UStaticMeshComponent> Masked;
    bool bFitted=false,bSplit=false,bWasHidden=false;
    void Unmask();
};
