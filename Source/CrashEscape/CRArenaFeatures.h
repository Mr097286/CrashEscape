#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRArenaFeatures.generated.h"

class ACRVehicle;
class UMaterialInterface;
class ACRDriver;
class UStaticMeshComponent;
class UBoxComponent;
class UTextRenderComponent;
class USceneComponent;
class UProceduralMeshComponent;

UENUM(BlueprintType)
enum class ECRArenaStationKind : uint8 { Repair, Meteor };

// Authored actors: designers can move, tune or remove each station in the map.
UCLASS()
class CRASHESCAPE_API ACRArenaStation : public AActor
{
    GENERATED_BODY()
public:
    ACRArenaStation();
    virtual void OnConstruction(const FTransform& Transform) override;
    UFUNCTION(BlueprintCallable,CallInEditor,Category="Arena") void UpdateAppearance(){OnConstruction(GetActorTransform());}
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Arena") ECRArenaStationKind Kind=ECRArenaStationKind::Repair;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Arena",meta=(ClampMin="1")) float RepairSeconds=5;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Arena",meta=(ClampMin="10")) float CooldownSeconds=35;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Arena",meta=(ClampMin="3")) float MeteorWarningSeconds=6;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Arena") FVector MeteorLandingOffset=FVector(1800,0,0);
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Scene;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Bumper;
    UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Meteor;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> Label;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> GroundMarking;
    void ProjectGroundMarking();
    UPROPERTY(Replicated) float CooldownUntil=0;
    UPROPERTY(Replicated) float Progress=0;
    UPROPERTY(Replicated) float ImpactAt=0;
    UPROPERTY(Replicated) FVector LandingPoint=FVector::ZeroVector;
    UPROPERTY(Replicated) TObjectPtr<ACRVehicle> Repairing;
    UFUNCTION(BlueprintCallable,Category="Arena") bool TriggerMeteor(ACRDriver* Driver);
    bool ScheduleMeteor();
    bool CanRepair(const ACRVehicle* Car) const;
    bool ContainsCar(const ACRVehicle* Car) const;
    // Server-only leases distribute approaching bots before a car enters the pad.
    bool CanReserveRepair(const ACRDriver* Driver) const;
    bool ReserveRepair(ACRDriver* Driver);
    void ReleaseRepair(ACRDriver* Driver);
    TWeakObjectPtr<ACRDriver> RepairReservation;
    float ReservationUntil=0;
    UFUNCTION(NetMulticast,Unreliable) void StationCue(uint8 Cue,FVector_NetQuantize Point);
private:
    float NextSearch=0;
    float NextCue=0;
    bool bImpactSpawned=false;
    void LandMeteor();
};

// Local, short-lived visual feedback; no replicated physics debris or navigation.
UCLASS()
class CRASHESCAPE_API ACRFeedback : public AActor
{
    GENERATED_BODY()
public:
    ACRFeedback();
    virtual void Tick(float Delta) override;
    void Initialize(uint8 Style,float Strength);
    static void Emit(UWorld* World,const FVector& Point,uint8 Style,float Strength=1);
    static void Sound(UWorld* World,const FVector& Point,const TCHAR* Asset,float Volume=1);
private:
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Bits;
    TArray<FVector> Velocities;
    float Age=0;
    float Duration=.7f;
    uint8 EffectStyle=0;
};

