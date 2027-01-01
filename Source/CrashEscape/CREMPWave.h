#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CREMPWave.generated.h"
class ACRVehicle;
class ACRDriver;
class UProceduralMeshComponent;
class UPointLightComponent;

// The expanding server front and the rendered front share the same clock/radius.
UCLASS()
class CRASHESCAPE_API ACREMPWave : public AActor
{
    GENERATED_BODY()
public:
    ACREMPWave();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    static bool Activate(ACRDriver* Driver);
    static constexpr float Duration=1.20f;
    static constexpr float TravelTime=.70f;
    static constexpr float Range=1000.f;
    static constexpr float DisableSeconds=2.f;
    static float RadiusAt(float Age){return FMath::Lerp(24.f,Range,FMath::Clamp((Age-.05f)/(TravelTime-.05f),0.f,1.f));}
    float Age() const;
    UPROPERTY(Replicated) float BornAt=0;
    UPROPERTY(Replicated) TObjectPtr<ACRVehicle> Source;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Energy;
    void BuildVisual(float Age);
    UPROPERTY() TObjectPtr<UPointLightComponent> Flash;
    void BuildContacts(float Age);
private:
    float PreviousAge=0;
    TArray<FVector> WaveVertices,WaveNormals;
    TArray<FVector2D> WaveUV;
    TArray<int32> WaveIndices;
    TArray<FLinearColor> WaveColors;
    TArray<float> GroundSamples;
    TSet<TWeakObjectPtr<ACRVehicle>> Touched;
    TMap<TWeakObjectPtr<ACRVehicle>,FVector> PreviousPositions;
    void Affect(float Age);
};
