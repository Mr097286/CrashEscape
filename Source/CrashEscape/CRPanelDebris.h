#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRPanelDebris.generated.h"
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
namespace CRDebris
{
    // Both detached vehicle wheels and track tyres use actual support contacts.
    void TireRoll(UPrimitiveComponent& Wheel,const FVector& Point,const FVector& Normal,
        float NormalDeltaV,float& NextRoll);
}
// Persistent server-owned bodywork, including detached wheels and trim.
UCLASS()
class CRASHESCAPE_API ACRPanelDebris : public AActor
{
    GENERATED_BODY()
public:
    ACRPanelDebris();
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(ReplicatedUsing=RefreshPanel) int32 ModuleIndex=-1;
    UPROPERTY(ReplicatedUsing=RefreshPanel) TObjectPtr<UStaticMesh> PanelMesh;
    UPROPERTY(ReplicatedUsing=RefreshPanel) bool bTintPanel=false;
    UPROPERTY(ReplicatedUsing=RefreshPanel) FLinearColor PanelColor=FLinearColor::White;
    UPROPERTY(ReplicatedUsing=RefreshPanel) float PartMass=6;
    // Bridge slabs/pillars collide immediately: a car may already rest on them.
    UPROPERTY(ReplicatedUsing=RefreshPanel) bool bStructural=false;
    UPROPERTY(ReplicatedUsing=RefreshPanel) TObjectPtr<UMaterialInterface> PanelMaterial;
    void LaunchPanel(UStaticMesh* Asset,const FVector& Velocity,bool Tint=false,FLinearColor Color=FLinearColor::White);
    UFUNCTION() void RefreshPanel();
    virtual void NotifyHit(UPrimitiveComponent* MyComp,AActor* Other,UPrimitiveComponent* OtherComp,bool bSelfMoved,
        FVector HitLocation,FVector HitNormal,FVector NormalImpulse,const FHitResult& Hit) override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    void Launch(int32 Module,const FVector& Velocity);
private:
    FName ImpactBank;
    float NextImpactAudio=0.f,NextRollAudio=0.f;
};
