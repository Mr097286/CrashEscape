#pragma once

#include "CoreMinimal.h"

class ACRGameMode;
class SWidget;
class UWorld;

namespace CRDerbyRooms
{
    // Called after the waiting room has been named. Does nothing for private or team games.
    void Advertise(ACRGameMode& Mode, bool bPublicDerby);
    // Browser only reports the chosen host. The menu still owns vehicle and pilot selection.
    TSharedRef<SWidget> Browser(TFunction<void(FString)> Pick);
    // For requests coming from search only. Manual invites retain the normal join policy.
    FString Validate(const UWorld* World);
}
