#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "CRTrioInvites.generated.h"

class ACRController;
struct FCRTrioInviteHandler;

UCLASS()
class UCRTrioInviteSession final : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    void Initialize(FSubsystemCollectionBase& Collection) override;
    void Deinitialize() override;
    TSharedPtr<FCRTrioInviteHandler> Invites;
};
namespace CRTrioInvites
{
    void Open(ACRController& Host);
    void Pump(ACRController& Local,int32 Vehicle);
}
