#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CRStuntRamp.generated.h"
class UProceduralMeshComponent;
class UTextRenderComponent;
UCLASS()
class CRASHESCAPE_API ACRStuntRamp : public AActor
{
    GENERATED_BODY()
public:
    ACRStuntRamp();
    virtual void OnConstruction(const FTransform& Transform) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Surface;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UTextRenderComponent> Sign;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Stunt",meta=(ClampMin="1000",ClampMax="4000")) float Length=1800;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Stunt",meta=(ClampMin="700",ClampMax="2400")) float Width=1050;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Stunt",meta=(ClampMin="100",ClampMax="1100")) float Height=420;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Stunt") bool bLanding=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Stunt") FString RouteName=TEXT("JUMP");
    UFUNCTION(BlueprintCallable,CallInEditor,Category="Stunt") void Rebuild();
    float SurfaceHeight(float X) const;
};
