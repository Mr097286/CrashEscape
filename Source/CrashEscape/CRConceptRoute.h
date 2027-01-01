#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRDestructibleProp.h"
#include "CRConceptRoute.generated.h"
class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;

// Saved, editable route geometry: the visible road is also its collision surface.
UCLASS()
class CRASHESCAPE_API ACRConceptRoute : public AActor
{
    GENERATED_BODY()
public:
    ACRConceptRoute();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Road;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Guardrails;
    UPROPERTY(ReplicatedUsing=ApplyRailDamage) TArray<int32> BrokenRailPanels;
    UFUNCTION() void ApplyRailDamage();
    bool BreakRail(const FVector& Point,float Closing,AActor* Source);
    UFUNCTION(NetMulticast,Unreliable) void RailBreakCue(FVector_NetQuantize Point,FVector_NetQuantizeNormal Direction);
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Piers;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> BlueRails;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> YellowRails;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route",meta=(MakeEditWidget=true)) TArray<FVector> Points;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route",meta=(ClampMin="650",ClampMax="3000")) float Width=1450;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route") int32 Zone=1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route") bool bDirt=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route") bool bRails=true;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route") bool bSupports=true;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route") bool bJump=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route") bool bOneWay=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route") float NoSupportFrom=-1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route") float NoSupportTo=-1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route") TArray<float> WaterDistances;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route",meta=(ClampMin="50",ClampMax="200")) float DeckThickness=110;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route") float TunnelFrom=-1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route") float TunnelTo=-1;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Concept Route") TArray<FVector> AdjacentRoadPoints;
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Concept Route") void Rebuild();
    UFUNCTION(BlueprintPure,Category="Concept Route") float RouteLength() const;
    UFUNCTION(BlueprintPure,Category="Concept Route") FVector RoutePoint(float Distance) const;
    UFUNCTION(BlueprintPure,Category="Concept Route") FVector RouteDirection(float Distance) const;
    UFUNCTION(BlueprintPure,Category="Concept Route") FVector DirtDrivingPoint(float Distance) const;
    UFUNCTION(BlueprintPure,Category="Concept Route") float NearestDistance(const FVector& WorldPoint) const;
    float DirtOffset(float Across) const;
    bool ContainsWater(const FVector& WorldPoint) const;
};

UCLASS()
class CRASHESCAPE_API ACRConceptOilBarrel : public ACRDestructibleProp
{
    GENERATED_BODY()
public:
    ACRConceptOilBarrel();
    virtual void OnConstruction(const FTransform& Transform) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> MetalRings;
};
