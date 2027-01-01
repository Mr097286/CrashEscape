#pragma once

#include "CoreMinimal.h"
#include "../CRTrackProp.h"
#include "CRRaceTyres.generated.h"

// Keep the derby prop's suspension response, contact compression, solver
// callbacks, rolling audio and replicated body on every loose circuit tyre.
UCLASS()
class CRASHESCAPE_API ACRRaceTyre : public ACRTrackProp
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void ContactCue_Implementation(float Amount,FVector_NetQuantizeNormal Normal) override;
private:
    float LastLanding=-10.f;
};

namespace CRRaceTyres
{
    void Build(AActor* Owner);
}
