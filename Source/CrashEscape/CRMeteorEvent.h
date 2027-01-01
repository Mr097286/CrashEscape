#pragma once
#include "CoreMinimal.h"
#include "CRGame.h"
#include "CRMeteorEvent.generated.h"

class UProceduralMeshComponent;
class UPointLightComponent;
class UStaticMeshComponent;

namespace CRMeteor
{
    constexpr float Radius=900.f,Depth=245.f,RiseDelay=.85f,RiseDuration=2.6f;
    constexpr float FlightSeconds=3.2f;
    constexpr float BossHealth=320.f;
    float CraterOffset(const FVector& Point,const FVector& Centre);
    FVector FlightPosition(const FVector& Point,float Progress);
    FVector FlightVelocity(float Progress);
    FVector DebrisBounce(const FVector& Velocity,const FVector& Normal);
}

// A replicated clock drives the same sequence on the server and late-joining clients.
UCLASS()
class CRASHESCAPE_API ACRMeteorEvent : public AActor
{
    GENERATED_BODY()
public:
    ACRMeteorEvent();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(Replicated) FVector ImpactPoint=FVector::ZeroVector;
    UPROPERTY(Replicated) float StartedAt=0;
    UPROPERTY(Replicated) float ImpactTime=0;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Rock;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ConceptRock;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Warning;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> Glow;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Fragments;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> FlightChips;
    UPROPERTY(Replicated) bool bImpacted=false;
    UPROPERTY(Replicated) TObjectPtr<ACRMonkey> SpawnedBoss;
    static FVector FindLandingPoint(UWorld* World,const FVector& Requested);
private:
    bool bImpactVisuals=false,bBossAttempted=false;
    float NextTrail=0;
    struct FDebrisState
    {
        FVector Position=FVector::ZeroVector,Velocity=FVector::ZeroVector;
        FRotator Rotation=FRotator::ZeroRotator,Spin=FRotator::ZeroRotator;
        float Radius=30;
        int32 Contacts=0;
        bool bResting=false;
    };
    TArray<FDebrisState> FragmentStates;
    float FragmentSimulatedAge=0;
    void UpdateDebris(float Age);
    void Impact();
    void SpawnBoss();
    void ImpactVisuals();
    void BuildWarning();
};

UCLASS()
class CRASHESCAPE_API ACRMeteorBoss : public ACRMonkey
{
    GENERATED_BODY()
public:
    ACRMeteorBoss(const FObjectInitializer& Initializer=FObjectInitializer::Get());
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(Replicated) float RiseStartedAt=0;
    UPROPERTY(Replicated) FVector RiseFloor=FVector::ZeroVector;
    bool IsEmerging() const;
    virtual void ThinkAI() override;
    virtual void Hurt(float Amount,const FString& Reason) override;
    // 0 = pursuit, 1 = charge, 2 = ground slam, 3 = rock throw, 4 = exposed recovery.
    UPROPERTY(Replicated) uint8 BossAction=0;
    UPROPERTY(Replicated) float BossActionStarted=0;
    UPROPERTY(Replicated) float BossStrikeAt=0;
    UPROPERTY(Replicated) float BossActionEnds=0;
    UPROPERTY(Replicated) FVector BossAim=FVector::ZeroVector;
    UPROPERTY(Replicated) FVector BossOrigin=FVector::ZeroVector;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> AttackWarning;
    bool StartBossAttack(uint8 Action,const FVector& Target);
    bool IsVulnerable() const { return BossAction==4&&!bDead; }
    void TickBossCombat(float Delta);
    UFUNCTION(NetMulticast,Unreliable) void BossSlamCue(FVector_NetQuantize Point);
private:
    bool bReleased=false;
    bool bBossStrikeApplied=false;
    uint8 LastBossAttack=0,WarningAction=255;
    float NextBossDecision=0,NextWarningUpdate=0;
    FVector PreviousChargePosition=FVector::ZeroVector;
    TSet<TWeakObjectPtr<AActor>> StruckActors;
    void RecoverFromAttack();
    void BossAreaHit(const FVector& Start,const FVector& End,float Radius,float Damage,float Push);
    void UpdateBossWarning();
};

UCLASS()
class CRASHESCAPE_API ACRBossRock : public AActor
{
    GENERATED_BODY()
public:
    ACRBossRock();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Visual;
    FVector FlightVelocity=FVector::ZeroVector;
    void Strike(const FVector& Point);
    UFUNCTION(NetMulticast,Unreliable) void ImpactCue(FVector_NetQuantize Point);
private:
    bool bStruck=false;
};
