#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "CRRunoverFX.generated.h"

class ACRDriver;
class ACRVehicle;
class ACRRunoverFX;
class UDecalComponent;
class UPoseableMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

USTRUCT()
struct FCRRunoverStamp
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize Position;
    UPROPERTY() FVector_NetQuantizeNormal Normal=FVector::UpVector;
    UPROPERTY() FVector_NetQuantizeNormal Direction=FVector::ForwardVector;
    UPROPERTY() FVector2D Size=FVector2D(160,160);
    UPROPERTY() uint8 Tile=0;
    UPROPERTY() float Opacity=.9f;
    UPROPERTY() float ProjectionDepth=16.f;
    UPROPERTY() FLinearColor Tint=FLinearColor::White;
};

// A shuffled bag and budget belong to one world, including PIE/travel worlds.
UCLASS()
class CRASHESCAPE_API UCRRunoverFXSystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    int32 NextVariant();
    void Register(ACRRunoverFX* Event);
    static constexpr int32 MaxEvents=32;
private:
    TArray<int32> Bag;
    int32 LastVariant=INDEX_NONE;
    TArray<TWeakObjectPtr<ACRRunoverFX>> Events;
};

// Server sends compact immutable ground stamps; clients render their own decals.
// Marks stay for the round. Only the non-colliding character echo fades away.
UCLASS()
class CRASHESCAPE_API ACRRunoverFX : public AActor
{
    GENERATED_BODY()
public:
    ACRRunoverFX();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    static ACRRunoverFX* Spawn(UWorld* World,const FVector& Point,const FVector& Velocity,ACRVehicle* Car,ACRDriver* Victim,int32 VariantOverride=INDEX_NONE,bool Radial=false);
    static constexpr int32 VariantCount=16;
    static constexpr int32 MaxStamps=28;
    static constexpr float BodyDuration=.85f;
    UPROPERTY(Replicated) int32 Variant=0;
    UPROPERTY(Replicated) int32 Seed=0;
    UPROPERTY(Replicated) bool bRadial=false;
    UPROPERTY(Replicated) float StartedAt=0;
    UPROPERTY(Replicated) FVector_NetQuantize ImpactVelocity;
    UPROPERTY(Replicated) TObjectPtr<ACRDriver> Victim;
    UPROPERTY(ReplicatedUsing=Rebuild) TArray<FCRRunoverStamp> Stamps;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UPoseableMeshComponent> BodyEcho;
    UPROPERTY() TArray<TObjectPtr<UDecalComponent>> Decals;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> BodyMaterials;
    UFUNCTION() void Rebuild();
    void SampleTyres();
    void SampleDrag();
    UPROPERTY(Replicated) FVector_NetQuantize DragPoint;
    UPROPERTY(Replicated) FVector_NetQuantizeNormal DragNormal=FVector::UpVector;
    UPROPERTY(Replicated) FVector_NetQuantizeNormal DragDirection=FVector::ForwardVector;
    bool EchoVisible() const;
private:
    UPROPERTY() TObjectPtr<UMaterialInterface> DecalMaterial;
    TWeakObjectPtr<ACRVehicle> TrackCar;
    FVector PreviousCarPosition=FVector::ZeroVector;
    FVector PreviousWheel[4];
    bool WheelWasGrounded[4]={};
    bool EmittedWheel[4]={};
    FVector LastStampPosition[4];
    float TrackDistance=0;
    uint8 TrackMode=0;
    bool bEchoStarted=false,bEchoFinished=false;
    FTransform EchoInitial;
    TArray<FVector4> EchoSupportPoints;
    float EchoHeading=0;
    FVector DragOffset=FVector::ZeroVector, PreviousDragCar=FVector::ZeroVector;
    FVector LastDragStamp=FVector::ZeroVector, VisualDragPoint=FVector::ZeroVector;
    float DragDistance=0;
    bool bDragStopped=false;
    float Age() const;
    void StartEcho();
    bool GroundAt(const FVector& Point,float Above,float Below,FHitResult& Hit) const;
    bool AppendStamp(const FHitResult& Hit,const FVector& Direction,FVector2D Size,int32 Tile,float Opacity);
};
