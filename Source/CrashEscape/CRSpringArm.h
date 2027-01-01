#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SpringArmComponent.h"
#include "CRSpringArm.generated.h"

UCLASS()
class UCRSpringArm : public USpringArmComponent
{
    GENERATED_BODY()
public:
    TWeakObjectPtr<AActor> FollowTarget;
    float FollowHeight=45;
    bool bRearView=false;
protected:
    virtual void UpdateDesiredArmLocation(bool bTrace,bool bLocationLag,bool bRotationLag,float DeltaTime) override;
};
