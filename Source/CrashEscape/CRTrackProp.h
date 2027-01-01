#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRTrackProp.generated.h"
class UStaticMeshComponent;
// The rigid collision body retains its shape; a separate skin compresses at contact.
UCLASS()
class CRASHESCAPE_API ACRTrackProp : public AActor
{
    GENERATED_BODY()
public:
    ACRTrackProp();
    virtual void OnConstruction(const FTransform& T) override;
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Skin;
    UPROPERTY(ReplicatedUsing=RefreshPhysics,EditAnywhere,Category="Track prop") TObjectPtr<UStaticMesh> PropMesh;
    UPROPERTY(ReplicatedUsing=RefreshPhysics,EditAnywhere,Category="Track prop") bool bRubber=true;
    UPROPERTY(ReplicatedUsing=RefreshPhysics,EditAnywhere,Category="Track prop",meta=(ClampMin="5",ClampMax="150")) float MassKg=32;
    // Authored, supported props begin asleep; impacts and loss of support still wake Chaos.
    UPROPERTY(EditAnywhere,Category="Track prop") bool bStartAtRest=false;
    UFUNCTION(CallInEditor,BlueprintCallable) void Rebuild();
    UFUNCTION() void Hit(UPrimitiveComponent* C,AActor* Other,UPrimitiveComponent* OtherC,FVector Impulse,const FHitResult& H);
    void Compress(float Amount,const FVector& WorldNormal);
    UFUNCTION(NetMulticast,Unreliable) void ContactCue(float Amount,FVector_NetQuantizeNormal Normal);
    float Compression() const {return Squash;}
private:
    UFUNCTION() void RefreshPhysics();
    UFUNCTION() void ApplyCrush();
    // Signed permanent compression along the canister's local axes.
    UPROPERTY(ReplicatedUsing=ApplyCrush) FVector_NetQuantize100 Crush=FVector::ZeroVector;
    float Squash=0,SquashVelocity=0,NextCue=0;
    float NextCrush=0;
    FVector Axis=FVector::UpVector;
};
