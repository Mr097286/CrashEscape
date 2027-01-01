#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ProceduralMeshComponent.h"
#include "CRGroundDamage.generated.h"

USTRUCT()
struct FCRGroundDent
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<AActor> Receiver;
    UPROPERTY() FVector Point=FVector::ZeroVector;
    UPROPERTY() FVector Normal=FVector::UpVector;
    UPROPERTY() float Radius=110;
    UPROPERTY() float Depth=22;
};

// Match-lived replicated terrain edits, independent of the fading scorch decals.
UCLASS()
class CRASHESCAPE_API ACRGroundDamage : public AActor
{
    GENERATED_BODY()
public:
    ACRGroundDamage();
    UPROPERTY(ReplicatedUsing=Rebuild) TArray<FCRGroundDent> Dents;
    UFUNCTION() void Rebuild();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    static bool Impact(UWorld* World,const FHitResult& Hit,float Radius);
    // Meteor terrain rebuilding needs the unrefined authored indices first.
    static void RestoreBeforeTerrainRebuild(AActor* Receiver);
    static void ReapplyAfterTerrainRebuild(AActor* Receiver);
private:
    struct FBaseSection
    {
        TWeakObjectPtr<UProceduralMeshComponent> Mesh;
        int32 Index;
        FProcMeshSection Section;
        FProcMeshSection RefinedCircuit;
        TArray<FCRGroundDent> Applied;
        FTransform AppliedTransform;
    };
    TArray<FBaseSection> Bases;
};
