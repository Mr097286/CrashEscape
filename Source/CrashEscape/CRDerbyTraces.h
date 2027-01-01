#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "CRDerbyTraces.generated.h"

class UInstancedStaticMeshComponent;

// A rematch travels to a new world. Neither debris nor visual buffers survive travel.
// Original salvage actors stay authoritative. All other traces are inert local ISMs.
UCLASS()
class UCRDerbyTraces final : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    bool KeepSalvage(AActor& Piece);
    void Watch(AActor& Source);
    void Settled(int32 Material,UInstancedStaticMeshComponent& Source,const FTransform& Pose);
    void Skid(UInstancedStaticMeshComponent& Source,const FVector& Point,const FQuat& Orientation,
        const FVector& Size,float Strength);
private:
    struct FLayer
    {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Mesh;
        int32 Cursor=0;
    };
    TArray<TWeakObjectPtr<AActor>> Salvage;
    TWeakObjectPtr<AActor> Host;
    TMap<int32,FLayer> Layers;
    UInstancedStaticMeshComponent* Layer(int32 Key,UInstancedStaticMeshComponent* Source=nullptr);
    void Write(int32 Key,int32 Capacity,const FTransform& Pose,UInstancedStaticMeshComponent* Source=nullptr,
        float Strength=0.f);
    void Stamp(int32 Key,const FVector& Point,FVector Axis,const FVector& Size);
    UFUNCTION() void Retire(AActor* Source);
#if WITH_DEV_AUTOMATION_TESTS
    friend class FCRDerbyTracesTest;
#endif
};
