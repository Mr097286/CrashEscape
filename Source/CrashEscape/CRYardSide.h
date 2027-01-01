#pragma once
#include "CoreMinimal.h"
#include "CRYardBase.h"
#include "CRYardSide.generated.h"

UCLASS(NotPlaceable)
class CRASHESCAPE_API ACRYardTyres : public ACRYardBase
{
    GENERATED_BODY()
public:
    ACRYardTyres();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    bool IsReleased() const { return Released; }
    void ReleaseByWave(){ Spill(); }
    virtual void NotifyHit(UPrimitiveComponent* Mine,AActor* Other,UPrimitiveComponent* OtherPart,bool Moved,
        FVector Point,FVector Normal,FVector J,const FHitResult& Hit) override;
private:
    UPROPERTY() TObjectPtr<UStaticMesh> Rubber;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Stock;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> Latch;
    UPROPERTY(ReplicatedUsing=OnRep_Released) bool Released=false;
    UFUNCTION() void OnRep_Released();
    void Spill();
    void Restock();
    float Lift=0;
};

UCLASS(NotPlaceable)
class CRASHESCAPE_API ACRYardBays : public ACRYardBase
{
    GENERATED_BODY()
public:
    ACRYardBays();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    float Opening() const { return Travel; }
    bool IsBroken() const { return RepairLift>1.f; }
    virtual void NotifyHit(UPrimitiveComponent* MyComp,AActor* Other,UPrimitiveComponent* OtherComp,bool bSelfMoved,
        FVector HitLocation,FVector HitNormal,FVector NormalImpulse,const FHitResult& Hit) override;
private:
    UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Shutters;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Lights;
    UPROPERTY(ReplicatedUsing=PoseDoors) float Travel=0;
    // Travel holds the opposite lane open during repairs. Above 1 the
    // broken curtain is absent, from 1 down to 0 it lowers from the drum.
    UPROPERTY(ReplicatedUsing=PoseDoors) float RepairLift=0;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Curtains;
    UFUNCTION() void PoseDoors();
    UFUNCTION(NetMulticast,Unreliable) void Scatter(int32 Lane,float Direction);
    bool LaneClear(double Y) const;
    float RepairDelay=0;
    int32 HitLane=INDEX_NONE;
    float HitDirection=1;
    bool Armed=false;
    bool ToRight=true;
};
