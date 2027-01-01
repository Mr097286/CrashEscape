#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "CRWarmup.generated.h"
struct FStreamableHandle;
UCLASS()
class CRASHESCAPE_API UCRWarmup : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    void PrepareMatch();
    void PrioritizeVehicle(int32 Kind);
private:
    TArray<FSoftObjectPath> Pending;
    TArray<TSharedPtr<FStreamableHandle>> Assets;
    TSharedPtr<FStreamableHandle> FocusedCar;
    FTSTicker::FDelegateHandle Ticker;
    FTSTicker::FDelegateHandle MipTicker;
    int32 NextAsset=0;
    int32 FleetEnd=0;
    int32 PreferredVehicle=INDEX_NONE;
    bool TickWarmup(float Delta);
    void Loading(const FString& Map);
};
