#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "CRBossEncounter.generated.h"
class ACRMeteorBoss;
// Shared by automatic events and all levers, isolated per match world.
UCLASS()
class CRASHESCAPE_API UCRBossEncounter : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    bool CanSchedule() const;
    bool IsPending() const;
    ACRMeteorBoss* LivingBoss() const;
    void Defeated(ACRMeteorBoss* Boss);
    float ReadyAt() const { return NextEncounterAt; }
    static constexpr float VictoryPause=45.f;
private:
    float NextEncounterAt=0;
    TSet<TWeakObjectPtr<ACRMeteorBoss>> Resolved;
};
