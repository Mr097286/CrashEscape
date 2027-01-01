#pragma once

#include "CoreMinimal.h"
#include "CRDestructibleProp.h"
#include "CRWorkshopRails.generated.h"

class ACRBowl;
class UProceduralMeshComponent;

// The underlying concrete prop owns all fracture stages, collision meshes,
// server impact thresholds, blast damage, hit cooldown and debris effects.
UCLASS(NotPlaceable)
class CRASHESCAPE_API ACRWorkshopRail : public ACRDestructibleProp
{
    GENERATED_BODY()
public:
    ACRWorkshopRail();
    virtual void BeginPlay() override;
    virtual void PostNetReceive() override;
    virtual void BreakCue_Implementation(FVector_NetQuantize Point,uint8 Stage,FVector_NetQuantize Incoming) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(Replicated) FColor Paint=FColor(235,226,194);
    UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Trim;
};

namespace CRWorkshopRails
{
    void Segment(ACRBowl& Bowl,const FTransform& T,double Length,FColor Color,double Height=108.);
}
