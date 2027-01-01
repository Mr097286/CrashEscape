#pragma once
#include "CoreMinimal.h"
#include "CRYardBase.h"
#include "CRWorkshopRack.generated.h"

// Two rows are independent passive loads until the support buckles. The
// server hands each load to a normal vehicle only once the slide is clear.
UCLASS(NotPlaceable)
class ACRWorkshopRack : public ACRYardBase
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void Tick(float Seconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual void NotifyHit(UPrimitiveComponent* Mine,AActor* Other,UPrimitiveComponent* OtherPart,
        bool Moved,FVector Point,FVector Normal,FVector Impulse,const FHitResult& Hit) override;
    void Release();
    UPROPERTY(ReplicatedUsing=Animate) float LetGo=-1.f;
    UPROPERTY(ReplicatedUsing=Animate) uint8 Gone=0;
private:
    UFUNCTION() void Animate();
    UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Rails;
    UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Loads;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Supports;
    float Retry[4]={};
    void Unload(int Index);
};
