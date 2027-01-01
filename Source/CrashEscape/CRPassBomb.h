#pragma once
#include "CRGame.h"
#include "CRPassBomb.generated.h"
class UTextRenderComponent;
class UProceduralMeshComponent;

USTRUCT()
struct FCRBombCoat
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY() TObjectPtr<UMaterialInterface> Previous;
    int32 Slot=0;
};

// A single server-owned deadline travels with the bomb, never with the driver.
UCLASS()
class CRASHESCAPE_API ACRPassBomb : public AActor
{
    GENERATED_BODY()
public:
    ACRPassBomb();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    static constexpr float Duration=12.f;
    bool bKnockout=false;
    static ACRPassBomb* ForCar(const ACRVehicle* Car);
    static bool Throw(ACRDriver* Driver,const FVector& Aim);
    static void Contact(ACRVehicle* A,ACRVehicle* B);
    static bool DriveBot(ACRDriver* Driver);
    bool AttachToCar(ACRVehicle* Car);
    bool TryTransfer(ACRVehicle* Car);
    float Remaining() const;
    UPROPERTY(ReplicatedUsing=RefreshCarrier) TObjectPtr<ACRVehicle> Carrier;
    UPROPERTY(Replicated) float ExpiresAt=0;
    UPROPERTY(Replicated) FVector FlightVelocity=FVector::ZeroVector;
    UPROPERTY(Replicated) TObjectPtr<ACRVehicle> SourceCar;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Ball;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Ember;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Fuse;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> Countdown;
    // Restore the underlying materials before replacing meshes. Reapply the
    // temporary finish to the new set with RefreshCarrier afterwards.
    void ClearCoat();
    UFUNCTION() void RefreshCarrier();
    UFUNCTION(NetMulticast,Reliable) void BurstCue(FVector_NetQuantize Point,bool Explosion);
private:
    float Clock() const;
    void UpdateVisual();
    void Explode();
    UPROPERTY() TArray<FCRBombCoat> Coats;
    UPROPERTY() TObjectPtr<UMaterialInterface> Soot;
    TWeakObjectPtr<ACRVehicle> PaintedCar,PreviousCarrier;
    FVector FuseBase=FVector::ZeroVector;
    float FlightEnds=0,NextTransfer=0,NextSpark=0,NextBeep=0;
    bool bFinished=false,bPreviousSeparated=false;
};