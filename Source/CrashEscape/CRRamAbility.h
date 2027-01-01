#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRRamAbility.generated.h"
class ACRVehicle;class ACRDriver;class UProceduralMeshComponent;class UPointLightComponent;
UCLASS()
class CRASHESCAPE_API ACRRamAbility : public AActor
{
    GENERATED_BODY()
public:
    ACRRamAbility();
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    static bool Activate(ACRDriver* Driver);
    static ACRRamAbility* ForCar(const ACRVehicle* Car);
    static bool ResolveContact(ACRVehicle* Car,AActor* Other,const FHitResult& Hit);
    bool Strike(AActor* Other,const FVector& Point,float Closing);
    bool IsArmed() const;
    float Remaining() const;
    static constexpr float Duration=3.f;
    UPROPERTY(Replicated) TObjectPtr<ACRVehicle> Source;
    UPROPERTY(Replicated) float BornAt=0;
    UPROPERTY(Replicated) float HitAt=-1;
    UPROPERTY(Replicated) FVector LocalCenter=FVector::ZeroVector;
    UPROPERTY(Replicated) FVector HalfSize=FVector(34,130,55);
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Hologram;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Glow;
    UFUNCTION(NetMulticast,Unreliable) void ImpactCue(FVector Point);
private:
    void BuildVisual();
    void SweepFront();
    bool bBuilt=false,bHavePrevious=false;
    FVector PreviousCenter=FVector::ZeroVector;
    TWeakObjectPtr<AActor> LastTarget;
};
