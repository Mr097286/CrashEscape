#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRScenery.generated.h"
class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;

UCLASS()
class CRASHESCAPE_API ACRScenery : public AActor
{
    GENERATED_BODY()
public:
    ACRScenery();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    UPROPERTY(EditAnywhere,Category="Layout") bool bEditableLayout=false;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Ground;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Trunks;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Leaves;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Rocks;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Fence;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> ToyTrees;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> DistantTrees;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> ToyProps;
    int32 TreeIndexForHit(const UPrimitiveComponent* Component,int32 Instance) const;
    static float TerrainHeight(const FVector& P);
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Arena") void RebuildTerrain(){BuildGround();Materials();}
private:
    void BuildGround();
    void Build();
    void Materials();
};
