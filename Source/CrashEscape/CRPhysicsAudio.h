#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Components/ActorComponent.h"
#include "CRPhysicsAudio.generated.h"
class USoundWave;
class USoundAttenuation;
class USoundConcurrency;
class UAudioComponent;
class ACRVehicle;
class UStaticMeshComponent;

// Distance-based contacts avoid frame-rate dependent steps and teleport bursts.
struct FCRFootstepCadence
{
    FVector Previous=FVector::ZeroVector;
    float Distance=0;
    bool Initialized=false;
    bool Advance(const FVector& Point,bool Active,float Stride=105.f);
};

// A short damped response to a change of vertical speed at the damaged corner.
struct FCRBumperMotion
{
    FVector PreviousPoint=FVector::ZeroVector;
    float PreviousRise=0.f,Age=1.f,Energy=0.f;
    uint8 Samples=0;
    bool Advance(const FVector& Point,float Delta);
    float Shake() const;
};

UCLASS()
class CRASHESCAPE_API UCRPhysicsAudio : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& World) override;
    static void FeedbackPaths(TArray<FSoftObjectPath>& Paths);
    void Prepare();
    USoundWave* FeedbackWave(const TCHAR* Asset);
    void PlayFeedback(const FVector& Point,const TCHAR* Asset,float Gain);
    static FString Path(const FString& Name);
    static void WarmPaths(TArray<FSoftObjectPath>& Paths);
    USoundWave* Wave(FName Name);
    FName Select(FName Bank);
    void Play(const FVector& Point,FName Bank,float Strength,float Gain=1.f,bool bLocalImpact=false);
    void Configure(UAudioComponent* Component);
    static void Impact(UWorld* World,const FVector& Point,uint8 Material,float Strength,bool bLocalImpact=false);
    static void Cue(UWorld* World,const FVector& Point,FName Bank,float Strength,float Gain=1.f);
    int32 Played=0;
private:
    UPROPERTY() TMap<FName,TObjectPtr<USoundWave>> Waves;
    UPROPERTY() TMap<FName,TObjectPtr<USoundWave>> FeedbackWaves;
    UPROPERTY() TObjectPtr<USoundAttenuation> Attenuation;
    UPROPERTY() TObjectPtr<USoundAttenuation> LocalImpactAttenuation;
    UPROPERTY() TObjectPtr<USoundAttenuation> FeedbackAttenuation;
    UPROPERTY() TObjectPtr<USoundConcurrency> Impacts;
    UPROPERTY() TObjectPtr<USoundConcurrency> Loops;
    TMap<FName,int32> LastVariant;
    struct FRecent {FName Bank;FVector Point;float Time;};
    TArray<FRecent> Recent;
    void Settings();
    bool bPrepared=false;
};

UCLASS(ClassGroup=Audio)
class CRASHESCAPE_API UCRFootstepAudio : public UActorComponent
{
    GENERATED_BODY()
public:
    UCRFootstepAudio();
    virtual void BeginPlay() override;
    virtual void TickComponent(float Delta,ELevelTick Tick,FActorComponentTickFunction* Function) override;
    static FName BankAt(const FHitResult& Hit);
    int32 StepsPlayed=0;
private:
    FCRFootstepCadence Cadence;
};

// The service brake loads the contact patch. Only measured loss of grip
// feeds the separate skid voice. Speed inputs use centimetres per second.
struct FCRTyreFoley
{
    float Brake=0.f;
    float Skid=0.f;
    float SlideTime=0.f;
    void Advance(float Delta,float Forward,float Side,float Slip,float Pedal,int32 Gear,
        bool Handbrake,bool OnRoad);
};

// Local, spatial audio only. Physics and game authority are never driven by sound.
UCLASS(ClassGroup=Audio)
class CRASHESCAPE_API UCRSurfaceAudio : public UActorComponent
{
    GENERATED_BODY()
public:
    UCRSurfaceAudio();
    virtual void BeginPlay() override;
    virtual void TickComponent(float Delta,ELevelTick Tick,FActorComponentTickFunction* Function) override;
private:
    UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Rolling;
    FName Current;
    int Slot=0;
    uint8 Surface=0;
    float SplashAt=0;
    float Levels[3]={};
    FCRTyreFoley Tyres;
    void Level(UAudioComponent* Audio,int Index,float Target,float Pitch,float Delta);
    FCRBumperMotion BumperMotion;
    TWeakObjectPtr<UStaticMeshComponent> BumperPart;
    int32 BumperDent=INDEX_NONE;
    float PreviousBumperShake=0.f;
    void UpdateBumperRattle(const ACRVehicle& Car,bool Running,float Delta);
};
