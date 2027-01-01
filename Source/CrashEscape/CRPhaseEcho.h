#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CRPhaseEcho.generated.h"
class ACRVehicle;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class UPrimitiveComponent;
class UStaticMesh;

USTRUCT()
struct FCRPhasePart
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Materials;
    bool Shadow=true;
};

UCLASS()
class CRASHESCAPE_API UCRPhaseEcho : public UActorComponent
{
    GENERATED_BODY()
public:
    UCRPhaseEcho();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void TickComponent(float Delta,ELevelTick TickType,FActorComponentTickFunction* Function) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(ReplicatedUsing=OnPhaseChanged) bool bPhased=false;
    UPROPERTY(Replicated) float StartedAt=0;
    UPROPERTY(Replicated) float EndsAt=0;
    UFUNCTION() void OnPhaseChanged();
    bool Activate();
    float Remaining() const;
    float DriveMultiplier() const;
    static bool IsSupport(const UPrimitiveComponent* Component);
    static bool HasOutlineGeometry(UStaticMesh* Mesh);
    bool IsClear(const FTransform& Transform) const;
    static constexpr float Duration=2.5f;
    static constexpr ECollisionChannel Channel=ECC_GameTraceChannel2;
private:
    float Clock() const;
    void SetPhaseCollision(bool Enabled);
    void BuildVisuals();
    void UpdateVisuals(float Delta);
    void ClearVisuals();
    void Finish();
    UPROPERTY() TObjectPtr<ACRVehicle> Car;
    UPROPERTY() TArray<FCRPhasePart> Originals;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BodyMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> EdgeMaterial;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> LiveEdges;
    UPROPERTY() TArray<TObjectPtr<AActor>> Echoes;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> EchoMaterials;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> EchoEdges;
    TArray<float> EchoBorn;
    FTransform LastClear;
    TArray<FTransform> ClearHistory;
    FVector LastEcho=FVector::ZeroVector;
    float NextEcho=0,EndedVisualAt=-1;
    int32 EchoSlot=0;
    bool bCollisionApplied=false,bEndWarningPlayed=false;
    FCollisionResponseContainer SavedResponses[2];
    ECollisionChannel SavedTypes[2]={ECC_PhysicsBody,ECC_PhysicsBody};
};
