#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Info.h"
#include "CRTrioQueue.generated.h"

class ACRController;
class ACRGameMode;
class ACRGameState;
struct FCRQueueRuntime;

namespace CRTrioQueue
{
    void Install(ACRGameMode& GM,bool Quick);
    bool Searching(const UWorld* W);
    bool Locked(const UWorld* W);
    bool Available(const UWorld* W);
    bool Online();
    FString Status(const UWorld* W);
    void Toggle(ACRController* Host);
    bool CanStart(UWorld* W);
    FString Validate(UWorld* W,const FString& Options,APlayerController* Joining=nullptr);
    int32 Seat(UWorld* W,AController* PC);
}

// One per waiting Trio room. Private addresses and tickets never replicate
// with lobby UI. Only the server can choose seats and order a transfer.
UCLASS(NotPlaceable,Transient)
class ACRTrioQueue final : public AInfo
{
    GENERATED_BODY()
public:
    ACRTrioQueue();
    void Tick(float DeltaSeconds) override;
    void EndPlay(const EEndPlayReason::Type Reason) override;
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    UPROPERTY(Replicated) uint8 Phase=0;
    UPROPERTY(Replicated) FString Notice;
    bool Auto=false;
    TSharedPtr<FCRQueueRuntime> Pool;
    void Change();
    void ResetQueue(const FString& Why);
    void Pulse();
};
