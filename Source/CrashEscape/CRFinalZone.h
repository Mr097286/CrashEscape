#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRFinalZone.generated.h"
class UProceduralMeshComponent;
UCLASS()
class CRASHESCAPE_API ACRFinalZone : public AActor
{
    GENERATED_BODY()
public:
    ACRFinalZone();
    virtual void Tick(float Delta) override;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Border;
private:
    float NextShape=0;
};
