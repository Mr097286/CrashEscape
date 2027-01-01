#pragma once

#include "CoreMinimal.h"
#include "CRYardBase.h"
#include "CRYardBridge.generated.h"

class ACRVehicle;

// Two hinged approach plates keep both ends on the ground as the centre rocks.
UCLASS()
class CRASHESCAPE_API ACRYardBridge : public ACRYardBase
{
    GENERATED_BODY()
public:
    ACRYardBridge();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    friend class FCRYardBridgeTest;
    UPROPERTY() TObjectPtr<USceneComponent> Deck;
    UPROPERTY() TObjectPtr<USceneComponent> West;
    UPROPERTY() TObjectPtr<USceneComponent> East;
    UPROPERTY(ReplicatedUsing=OnRep_Tilt) int16 Tilt=0; // hundredths of a degree
    UFUNCTION() void OnRep_Tilt();
    float Pitch=0.f;
    float Rate=0.f;
    void BuildRoad();
    void Pose(float Degrees);
    float WheelLever(const FVector& WorldFoot,float Scale) const;
    float LoadMoment(TArray<ACRVehicle*,TInlineAllocator<4>>& Resting) const;
};
