#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRRocketScar.generated.h"
class UDecalComponent;
class UProceduralMeshComponent;
class UMaterialInterface;
class UPrimitiveComponent;

// Fading surface scarring; CRGroundDamage owns persistent physical depressions.
UCLASS()
class CRASHESCAPE_API ACRRocketScar : public AActor
{
    GENERATED_BODY()
public:
    ACRRocketScar();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    static ACRRocketScar* Impact(UWorld* World,const FHitResult& Hit,AActor* Projectile,float SizeMultiplier=1.f);
    static constexpr int32 Budget=48;
    static constexpr float Duration=100.f;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UDecalComponent> Mark;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Fractures;
    UPROPERTY(ReplicatedUsing=Rebuild) uint8 Surface=0; // 0 hard, 1 soil, 2 small metal/prop
    UPROPERTY(ReplicatedUsing=Rebuild) uint8 Variant=0;
    UPROPERTY(ReplicatedUsing=Rebuild) float Radius=110;
    UPROPERTY(ReplicatedUsing=Rebuild) float Depth=12;
    UPROPERTY(ReplicatedUsing=Rebuild) float BornAt=0;
    UFUNCTION() void Rebuild();
private:
    UPROPERTY() TObjectPtr<UMaterialInterface> Material;
    TWeakObjectPtr<AActor> Receiver;
    TWeakObjectPtr<UPrimitiveComponent> ReceiverComponent;
    bool bTrackedReceiver=false;
    void BuildFractures();
    uint32 FractureSignature=0;
};
