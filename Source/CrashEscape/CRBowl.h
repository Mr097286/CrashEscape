#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InstanceDataTypes.h"
#include "CRBowl.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;

// Centimetres. A derby field with rounded corners, shallow banks and a level shoulder.
UCLASS()
class CRASHESCAPE_API ACRBowl : public AActor
{
    GENERATED_BODY()
public:
    ACRBowl();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Surface;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> MeteorScorch;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> GateMarkers;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> BreakableBarrier;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> ChippedBarrier;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> BreachedBarrier;
    UPROPERTY(ReplicatedUsing=ApplyBarrierDamage) TArray<uint8> BarrierDamage;
    UPROPERTY(ReplicatedUsing=ApplyBarrierDamage) TArray<uint8> BarrierHitSlots;
    UFUNCTION() void RebuildBarriers();
    UFUNCTION() void ApplyBarrierDamage();
    UPROPERTY(ReplicatedUsing=RebuildMeteorCraters) TArray<FVector> MeteorCraters;
    UFUNCTION() void RebuildMeteorCraters();
    void InitializeCraterCollision();
    bool TraceSurface(FHitResult& Hit,const FVector& Start,const FVector& End,const FCollisionQueryParams& Params) const;
    UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> CraterCollisionTiles;
    bool AddMeteorCrater(const FVector& WorldPoint);
    bool HitBarrier(const FVector& Point,float Closing,AActor* Source);
    UFUNCTION(NetMulticast,Unreliable) void BarrierBreakCue(FVector_NetQuantize Point,uint8 Stage);
    UFUNCTION(BlueprintCallable,CallInEditor,Category="Arena") void RebuildArena(){BuildSurface();}
    static constexpr float HalfLength=8000.f;
    static constexpr float HalfWidth=6000.f;
    static constexpr float CornerRadius=2800.f;
    static constexpr float BankWidth=2000.f;
    static constexpr float ShoulderWidth=500.f;
    static constexpr float RimHeight=500.f;
    static constexpr float OuterApron=10200.f;
    static float BoundaryDistance(const FVector& Position);
    static FVector PointOnPerimeter(float Angle,float Inset=0.f);
    static FVector ClampToArena(const FVector& Position,float Margin=150.f);
    UFUNCTION(BlueprintPure,Category="Arena|Terrain") static float HeightAt(const FVector& Position);
    static FVector NormalAt(const FVector& Position);
    static bool IsWaterAt(const FVector& Position);
    UFUNCTION(BlueprintPure,Category="Arena|Terrain") static int32 PuddleCount();
    UFUNCTION(BlueprintPure,Category="Arena|Terrain") static FVector PuddleCentre(int32 Index);
private:
    TArray<FVector> MeteorOriginalFloor;
    TArray<FVector> MeteorOriginalNormals;
    struct FCraterTile { int32 SourceSection=0; TArray<int32> SourceVertices,Indices; };
    TArray<FCraterTile> CraterTiles;
    TMap<TWeakObjectPtr<AActor>,float> BarrierHitCooldown;
    struct FWallSegment
    {
        FPrimitiveInstanceId Instance;
        uint8 Layer=3;
    };
    TArray<FWallSegment> WallSegments;
    TArray<uint8> AppliedWallStages;
    void UpdateWallSection(int32 Section,bool bConcept);
    void BuildSurface();
    void ApplyMaterials();
};
