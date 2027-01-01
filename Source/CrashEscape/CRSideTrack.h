#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "CRSideTrack.generated.h"

class ACRVehicle;

USTRUCT()
struct FCRSideStroke
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize10 Start=FVector::ZeroVector;
    UPROPERTY() FVector_NetQuantize10 End=FVector::ZeroVector;
};

UCLASS()
class CRASHESCAPE_API UCRSideTrack : public UActorComponent
{
    GENERATED_BODY()
public:
    UCRSideTrack();
    float ReleasePull(double Side) const;
    static void Touch(ACRVehicle& Car,ACRVehicle& Other,const FVector& Point,const FVector& Out,const FVector& Relative);
    static void Refresh(ACRVehicle& Car);
    static void Clear(ACRVehicle& Car);
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* TickFunction) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
private:
    friend class FCRSideTrackTest;
    // Replicate the two local strokes and a timestamp for the short release.
    UPROPERTY(ReplicatedUsing=OnRep_Tracks) FCRSideStroke Positive;
    UPROPERTY(ReplicatedUsing=OnRep_Tracks) FCRSideStroke Negative;
    UFUNCTION() void OnRep_Tracks();
    UPROPERTY(Replicated) float HookAt=-100.f;
    UPROPERTY(Replicated) int8 HookSide=0;

    struct FContact
    {
        TWeakObjectPtr<ACRVehicle> Other;
        FVector Anchor=FVector::ZeroVector,Origin=FVector::ZeroVector,Last=FVector::ZeroVector;
        FVector First=FVector::ZeroVector,Low=FVector::ZeroVector,High=FVector::ZeroVector;
        float LastMotion=0.f;
        int32 Bumper=0;
        bool Started=false,Reverse=false;
    };
    FContact Active[2];
    void Follow(ACRVehicle& Car,int32 SideIndex);
    void Upload(ACRVehicle& Car) const;
};
