#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Styling/SlateBrush.h"
#include "CRCharacters.generated.h"

class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UMaterialInterface;
class UMaterialInstanceDynamic;
struct FStreamableHandle;

namespace CRCharacters
{
    constexpr int32 ModelCount=14;
    constexpr int32 RosterCount=ModelCount+3;
    constexpr int32 ModelSelection(int32 ModelIndex) { return ModelIndex==0?0:ModelIndex+5; }
    constexpr int32 MirageSelection=ModelSelection(ModelCount-1);
    constexpr int32 LynxSelection=ModelSelection(ModelCount);
    constexpr int32 FaraSelection=ModelSelection(ModelCount+1);
    constexpr int32 VegaSelection=ModelSelection(ModelCount+2);
    constexpr int32 Count=VegaSelection+1;
    constexpr bool UsesClayRunner(int32 Index)
    {
        return Index<6||(Index>=LynxSelection&&Index<=VegaSelection);
    }
    constexpr float MirageWalkSpeed=150.f;
    constexpr float MirageRunSpeed=390.f;
    inline constexpr TCHAR MiragePreviewMeshPath[]=TEXT("/Game/Characters/Humans/Mirazh/MenuPreview/SK_Mirage_Original.SK_Mirage_Original");
    struct FStyle { const TCHAR* Name; FLinearColor Color; bool bHasDetailedPreview=false; };
    const FStyle& Get(int32 Index);
    FString AssetFolder(int32 Index);
    FString GameplayAssetFolder(int32 Index);
    FSoftObjectPath SkeletalMeshPath(int32 Index,bool Preview=false);
    FSoftObjectPath DetailedPreviewPath(int32 Index);
    const TCHAR* ModelName(int32 Index);
    void ApplyModel(USkeletalMeshComponent* Mesh,int32 Index,bool Preview=false);
    int32 LoadSelection();
    void SaveSelection(int32 Index,bool Flush=true);
    void ApplyStyle(USkeletalMeshComponent* Mesh,int32 Index);
}

UCLASS()
class CRASHESCAPE_API ACRCharacterPreview : public AActor
{
    GENERATED_BODY()
public:
    ACRCharacterPreview();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float Delta) override;
    void Select(int32 Index);
    void WarmPreviewAssets();
    void Rotate(float Degrees);
    float CharacterYaw() const;
    void ShowTricycle(bool Enabled);
    void ShowArmored();
    void ShowMuscle();
    void ShowVehicle(uint8 Kind);
    void ShowCharacter();
    void HideModels();
    bool VehicleVisible() const;
    bool AnyModelVisible() const;
    void RequestVehicleThumbnails(){bThumbnailsRequested=true;}
    const FSlateBrush* GetVehicleBrush(int32 I) const {return VehicleBrushes.IsValidIndex(I)?&VehicleBrushes[I]:nullptr;}
    int32 VehicleThumbnailCount() const {return ThumbnailIndex;}
    int32 DisplayedVehicleKind() const {return DisplayedVehicle;}
    bool VehicleThumbnailReady(int32 Index) const {return ReadyVehicleThumbnails.Contains(Index);}

    void RotateVehicle(float Degrees);
    void SetVehicleStyle(int32 ID);
    int32 GetVehicleStyle() const {return VehicleStyle;}
    bool VehicleStyleReady() const;
    const TArray<TObjectPtr<UStaticMeshComponent>>& GetVehiclePieces() const {return VehiclePieces;}

    bool VehicleReady() const { return bPreviewFrameReady&&bVehicleMode&&DisplayedVehicle==RequestedVehicle&&DisplayedVehicle>=0; }
    void PrepareVehicleStyles();
    float VehicleYaw() const;
    // Center and size in normalized preview coordinates; -1 is the chassis shadow.
    FVector4 VehicleFloorShadow(int32 WheelIndex) const;
    const FSlateBrush* GetBrush() const { return &Brush; }
    const FSlateBrush* GetPortraitBrush(int32 Index) const { return PortraitBrushes.IsValidIndex(Index)?&PortraitBrushes[Index]:nullptr; }
    int32 PortraitCount() const { return PortraitBrushes.Num(); }
    bool SelectionReady() const {return bPreviewFrameReady&&!bVehicleMode&&DisplayedIndex==RequestedIndex&&DisplayedIndex>=0;}
    int32 DisplayedSelection() const {return DisplayedIndex;}
    const USkeletalMesh* DisplayedSkeletalMesh() const;
    bool IsCharacterPreviewAnimating() const;
    const UStaticMesh* DisplayedDetailedMesh() const;
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> GarageCar;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> VehiclePieces;
    int32 RequestedVehicle=-1,DisplayedVehicle=-1;
    int32 VehicleStyle=0, DisplayedStyle=0;
    bool bStyleReady=false;
    void TryApplyVehicleStyle();
    void WarmStyleTextures();
    float StyleResidencyTime=0;
    UPROPERTY() TArray<TObjectPtr<class UTexture2D>> StyleAtlases;
    TSharedPtr<FStreamableHandle> CosmeticLoad;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> StyleInstances;
    UPROPERTY() TObjectPtr<UMaterialInterface> CosmeticMaterial;
    bool bVehicleMode=false;
    bool bPreviewFrameReady=false;
    bool bPreviewFrameQueued=false;
    float VehicleCaptureTime=0;
    float VehicleRefreshTime=0;
    void InvalidatePreviewFrame();
    bool PreviewMaterialsReady();
    float PreviewMipWait=0;
    TSharedPtr<FStreamableHandle> WarmPreviewLoad,BackgroundVehicleLoad;
    bool bPortraitsRequested=false;
    float AutoRotatePause=0;
    bool bThumbnailsRequested=false;
    int32 ThumbnailIndex=0,ThumbnailFrames=0;
    int32 ThumbnailCurrent=INDEX_NONE;
    TSet<int32> ReadyVehicleThumbnails;
    UPROPERTY() TArray<TObjectPtr<UTextureRenderTarget2D>> VehicleTargets;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ThumbnailParts;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> ThumbnailCapture;
    TArray<FSlateBrush> VehicleBrushes;
    TSharedPtr<FStreamableHandle> ThumbnailLoad;
    void TickVehicleThumbnails();
    TSharedPtr<FStreamableHandle> VehiclePreviewLoad;
    TMap<uint8,TSharedPtr<FStreamableHandle>> ResidentVehicles;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> Model;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> DetailedModel;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Capture;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Target;
    UPROPERTY() TObjectPtr<UMaterialInterface> PreviewMaterial;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> PreviewMaterials;
    void BindPreviewBrush(FSlateBrush& Out, UTextureRenderTarget2D* RT, FVector2D Size);
    FSlateBrush Brush;
    UPROPERTY() TArray<TObjectPtr<USkeletalMeshComponent>> PortraitModels;
    UPROPERTY() TArray<TObjectPtr<USceneCaptureComponent2D>> PortraitCaptures;
    UPROPERTY() TArray<TObjectPtr<UTextureRenderTarget2D>> PortraitTargets;
    TArray<FSlateBrush> PortraitBrushes;
    float PortraitWarmup=0;
    float CharacterCaptureTime=0,CharacterRefreshTime=0;
    int32 PortraitPass=0;
    int32 RequestedIndex=-1,DisplayedIndex=-1;
    TSharedPtr<FStreamableHandle> SelectionLoad,PortraitLoad,GarageLoad;
    void FinishSelection(int32 Index);
    void SetCharacterVisible(bool Visible);
};

