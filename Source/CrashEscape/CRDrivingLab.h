#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "CRDrivingLab.generated.h"

// Separate practice map. It cannot trigger arena pressure, bosses or round rewards.
UCLASS()
class CRASHESCAPE_API ACRDrivingLabMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ACRDrivingLabMode();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
private:
    float NextService=0;
};
