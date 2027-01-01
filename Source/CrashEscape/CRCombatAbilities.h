#pragma once
#include "CRGame.h"
#include "CRCombatAbilities.generated.h"
class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UPointLightComponent;

namespace CRGravity
{
    constexpr float Duration=2.10f, WaveDuration=1.20f, Travel=.58f, Radius=850.f;
    inline float Front(float Age){return FMath::Lerp(24.f,Radius,FMath::Clamp((Age-.04f)/(Travel-.04f),0.f,1.f));}
}

// One replicated lifetime drives the visual and gameplay on every peer.
UCLASS()
class CRASHESCAPE_API ACRCombatEffect : public AActor
{
    GENERATED_BODY()
public:
    ACRCombatEffect();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(ReplicatedUsing=BuildVisual) ECRPickupKind Kind=ECRPickupKind::None;
    UPROPERTY(Replicated) float BornAt=0;
    UPROPERTY(Replicated) float TriggeredAt=-1;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Lines;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> Pieces;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> GravityDebris;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> GravityLight;
    UFUNCTION() void BuildVisual();
    float Age() const;
    bool BlocksSight(const FVector& From,const FVector& To) const;
    bool TrySpring(ACRVehicle* Car,const FVector& Previous);
    void ApplyWave(ACRDriver* Source);
    void BuildGravityVisual(float Time);
    void BuildSpringCoils(float Lift);
private:
    ECRPickupKind BuiltKind=ECRPickupKind::None;
    bool bReadyCue=false,bTriggerCue=false;
    TMap<TWeakObjectPtr<ACRVehicle>,FVector> PreviousCars;
    TArray<FVector> GravityGround;
    TArray<FTransform> GravityTransforms;
    TWeakObjectPtr<ACRDriver> WaveSource;
    TWeakObjectPtr<ACRVehicle> WaveSourceCar;
    TSet<TWeakObjectPtr<AActor>> WaveHit;
    float PreviousWaveAge=0;
    TMap<TWeakObjectPtr<AActor>,FVector> PreviousWavePositions;
    // Reuse visual buffers; topology is uploaded only once for each section.
    TArray<FVector> GravityVertices,GravityNormals;
    TArray<FVector2D> GravityUV;
    TArray<FLinearColor> GravityColors;
    TArray<int32> GravityIndices;
};
namespace CRCombat
{
    bool IsAbility(ECRPickupKind Kind);
    bool Activate(ACRDriver* Driver,ECRPickupKind Selected=ECRPickupKind::None);
    bool Obscured(UWorld* World,const FVector& From,const FVector& To);
    bool ShouldBotUse(const ACRDriver* Driver,const ACRDriver* Target,ECRPickupKind Selected=ECRPickupKind::None);
    FVector InterceptAim(const FVector& Origin,const FVector& ShooterVelocity,const FVector& Target,const FVector& TargetVelocity,float ProjectileSpeed=4200.f);
}
