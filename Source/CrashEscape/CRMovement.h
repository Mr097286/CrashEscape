#pragma once
#include "GameFramework/CharacterMovementComponent.h"
#include "CRMovement.generated.h"

UCLASS()
class CRASHESCAPE_API UCRMovement : public UCharacterMovementComponent
{
    GENERATED_BODY()
public:
    bool bWantsSprint=false;
    virtual float GetMaxSpeed() const override;
    virtual void TickComponent(float Delta,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;
    virtual void RequestDirectMove(const FVector& MoveVelocity,bool ForceMaxSpeed) override;
    virtual void RequestPathMove(const FVector& MoveInput) override;
    virtual void UpdateFromCompressedFlags(uint8 Flags) override;
    virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
protected:
    virtual bool ShouldCatchAir(const FFindFloorResult& OldFloor,const FFindFloorResult& NewFloor) override;
    virtual void HandleWalkingOffLedge(const FVector& FloorNormal,const FVector& ContactNormal,const FVector& PreviousLocation,float TimeDelta) override;
    virtual void PhysFalling(float DeltaTime,int32 Iterations) override;
    virtual void PhysicsRotation(float DeltaTime) override;
    virtual void ProcessLanded(const FHitResult& Hit,float RemainingTime,int32 Iterations) override;
    virtual bool MoveUpdatedComponentImpl(const FVector& Delta,const FQuat& NewRotation,bool bSweep,FHitResult* OutHit=nullptr,ETeleportType Teleport=ETeleportType::None) override;
};

class FCRSavedMove : public FSavedMove_Character
{
public:
    using Super=FSavedMove_Character;
    bool bSavedSprint=false;
    virtual void Clear() override;
    virtual uint8 GetCompressedFlags() const override;
    virtual bool CanCombineWith(const FSavedMovePtr& Other,ACharacter* Character,float MaxDelta) const override;
    virtual void SetMoveFor(ACharacter* Character,float Delta,FVector const& InAcceleration,FNetworkPredictionData_Client_Character& Client) override;
    virtual void PrepMoveFor(ACharacter* Character) override;
};
