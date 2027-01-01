#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Styling/SlateBrush.h"
#include "CRHUDPortrait.generated.h"
class USkeletalMeshComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class ACRDriver;
UCLASS()
class CRASHESCAPE_API ACRHUDPortrait : public AActor
{
    GENERATED_BODY()
public:
    ACRHUDPortrait();
    virtual void BeginPlay() override;
    virtual void Tick(float Delta) override;
    void Follow(ACRDriver* Driver);
    const FSlateBrush* GetBrush() const{return &Brush;}
    const FSlateBrush* GetVehicleBrush() const{return &VehicleBrush;}
private:
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> Model;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Capture;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Target;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> VehicleCapture;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> VehicleTarget;
    TWeakObjectPtr<ACRDriver> Subject;
    FSlateBrush Brush;
    FSlateBrush VehicleBrush;
    float NextVehicleCapture=0;
    int32 Style=-1;
};
