#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRWindingTrack.generated.h"
class UProceduralMeshComponent;
UCLASS()
class CRASHESCAPE_API ACRWindingTrack : public AActor
{
    GENERATED_BODY()
public:
    ACRWindingTrack();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Road;
    UFUNCTION(CallInEditor,BlueprintCallable,Category="Track") void Rebuild();
    UFUNCTION(BlueprintPure,Category="Track") static FVector CircuitPoint(float Progress);
    UFUNCTION(BlueprintPure,Category="Track") static FVector CircuitRight(float Progress);
    static constexpr float HalfRoadWidth=800.f;
};
