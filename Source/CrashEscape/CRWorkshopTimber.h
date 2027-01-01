#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRWorkshopTimber.generated.h"

class ACRBowl;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

// Only strikeable objects on the workshop verge use an actor. The distant
// forest is still a static instanced mesh on the bowl.
UCLASS(NotPlaceable)
class CRASHESCAPE_API ACRWorkshopTimber : public AActor
{
    GENERATED_BODY()
public:
    ACRWorkshopTimber();
    virtual void BeginPlay() override;
    virtual void NotifyHit(UPrimitiveComponent* MyComp,AActor* Other,UPrimitiveComponent* OtherComp,bool bSelfMoved,
        FVector HitLocation,FVector HitNormal,FVector NormalImpulse,const FHitResult& Hit) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Stem;
    UPROPERTY(Replicated) float HeightCm=950.f;
    UPROPERTY(Replicated) bool bFloodlight=false;
    UPROPERTY(Replicated) FColor Needles=FColor(56,112,54);
    UPROPERTY(ReplicatedUsing=OnRep_Fallen) bool bFallen=false;
private:
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Bulbs;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Plinth;
    UFUNCTION() void OnRep_Fallen();
    UFUNCTION(NetMulticast,Unreliable) void SnapCue(FVector_NetQuantize Point,FVector_NetQuantizeNormal Toward,bool Ground);
    void Tip(FVector Point,FVector Direction,double Closing);
    bool bPendingFall=false,bLanded=false;
};

namespace CRWorkshopTimber
{
    void Pine(ACRBowl& B,FVector Base,double H,FColor Colour);
    void Light(ACRBowl& B,const FTransform& T);
}
