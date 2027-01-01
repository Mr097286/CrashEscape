#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "CRBotLearning.generated.h"

// Bounded outcome learning. Scores change decisions, never vehicle capabilities.
struct FCRRouteExperience
{
    float Quality=.5f;
    int32 Samples=0;
};

UCLASS()
class CRASHESCAPE_API UCRBotLearning : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Deinitialize() override;
    float Cost(const FString& Key);
    int32 Samples(const FString& Key);
    void Observe(const FString& Key,float Reward);
    bool LoadProfile(const FString& File);
    bool SaveProfile(const FString& File) const;
    void Flush();
    static FString Cell(const FVector& P);
private:
    TMap<FString,FCRRouteExperience> Experience;
    bool bLoaded=false,bDirty=false;
    FString ProfilePath;
    void EnsureLoaded();
};
