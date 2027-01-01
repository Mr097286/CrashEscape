#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/StaticMeshComponent.h"
#include "CRBombShard.generated.h"
class UBoxComponent;
class UStaticMeshComponent;
class UStaticMesh;

// Persistent replicated fragments; a short contact grace prevents spawn-overlap impulses.
UCLASS()
class CRASHESCAPE_API ACRBombShard : public AActor
{
    GENERATED_BODY()
public:
    ACRBombShard();
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(ReplicatedUsing=RefreshShard) TObjectPtr<UStaticMesh> Asset;
    UPROPERTY(ReplicatedUsing=RefreshShard) bool bTint=false;
    UPROPERTY(ReplicatedUsing=RefreshShard) bool bCharredHull=false;
    UPROPERTY(ReplicatedUsing=RefreshShard) FLinearColor Tint=FLinearColor::White;
    UFUNCTION() void RefreshShard();
    void Launch(const FVector& Velocity,const FVector& Spin);
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
};
