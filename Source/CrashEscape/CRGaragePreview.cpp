#include "CRVehicleSize.h"
#include "Foundry/CRFoundryLamps.h"
#include "CRVehicleStyles.h"
#include "CRVehicleVisualPolicy.h"
#include "CRCharacters.h"
#include "CRMovingFleetData.h"
#include "UObject/ConstructorHelpers.h"
#include "Materials/Material.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "MaterialShared.h"

namespace
{
    constexpr double MiragePreviewHeight=220.0;
    // Camera looks from +X: a positive yaw presents the hood toward screen-left.
    constexpr float GaragePresentationYaw=38.f;
    constexpr float ThumbnailPresentationYaw=GaragePresentationYaw;

    // The isolated turntable has no arena skylight. Keep a weak rim in its
    // place and match the sun and fill used by CRApplySceneLighting.
    void SetGarageLighting(ACRCharacterPreview& Preview,bool Vehicle)
    {
        if(auto* Key=Cast<UDirectionalLightComponent>(Preview.GetDefaultSubobjectByName(TEXT("KeyLight"))))
        {
            Key->SetIntensity(Vehicle?3.2f:2.6f);
            Key->SetLightColor(Vehicle?FLinearColor(1.f,.965f,.895f):FLinearColor(1.f,.99f,.97f));
            Key->SetSpecularScale(Vehicle?.24f:.12f);
            Key->SetLightSourceAngle(Vehicle?2.8f:6.f);
        }
        if(auto* Fill=Cast<UDirectionalLightComponent>(Preview.GetDefaultSubobjectByName(TEXT("FillLight"))))
        {
            Fill->SetRelativeRotation(Vehicle?FRotator(-38,-50,0):FRotator(-28,-22,0));
            Fill->SetIntensity(Vehicle?1.f:1.35f);
            Fill->SetSpecularScale(Vehicle?.05f:.08f);
            Fill->SetLightColor(Vehicle?FLinearColor(.85f,.92f,1.f):FLinearColor(.97f,.985f,1.f));
        }
        if(auto* Rim=Cast<UDirectionalLightComponent>(Preview.GetDefaultSubobjectByName(TEXT("RimLight"))))
            Rim->SetIntensity(Vehicle?.55f:.8f);
    }

    // Keep the catalogue and the playable car on the same local transforms.
    // Size belongs to the assembly. Offsets and wheel radii are in its local space.
    bool GaragePartVisible(const CRMovingFleet::FModel& Car,int32 Index)
    {
        const auto Type=Car.Parts[Index].Type;
        return Type!=1&&CRVehicleVisualPolicy::ShowPart(Car.Kind,Type);
    }

    void SetGaragePiece(UStaticMeshComponent& Piece,UStaticMesh* Mesh,
        const CRMovingFleet::FModel& Car,int32 Index,bool Visible)
    {
        const auto& Part=Car.Parts[Index];
        Piece.EmptyOverrideMaterials();
        Piece.SetStaticMesh(Mesh);
        Piece.SetCustomPrimitiveDataFloat(31,Part.Type==2?Part.Radius:0.f);
        Piece.SetRelativeTransform(FTransform(FQuat::Identity,Part.Offset));
        Piece.SetVisibility(Visible&&GaragePartVisible(Car,Index));
        Piece.SetReceivesDecals(false);
        Piece.SetForcedLodModel(1);
    }

    // Mesh load completion can precede both shader and texture publication.
    // Poll the bound material (including a selected livery) without blocking.
    bool GarageMaterialsReady(const TArray<TObjectPtr<UStaticMeshComponent>>& Parts,bool WaitForDetail,bool Thumbnail=false)
    {
        if(!FApp::CanEverRender())return true;
        TSet<UMaterialInterface*> Seen;
        bool Visible=false,PendingMips=false;
        for(const auto& Part:Parts)
        {
            if(!Part||!Part->IsVisible())continue;
            Visible=true;
            if(!Part->GetStaticMesh()||Part->GetStaticMesh()->IsCompiling())return false;
            for(int32 Slot=0;Slot<Part->GetNumMaterials();++Slot)
            {
                auto* Material=Part->GetMaterial(Slot);
                if(!Material||Seen.Contains(Material))continue;
                Seen.Add(Material);
                if(Material->IsCompiling())return false;
                const auto* Resource=Material->GetMaterialResource(GMaxRHIShaderPlatform);
                if(!Resource)Resource=Material->GetMaterial()->GetMaterialResource(GMaxRHIShaderPlatform);
                if(!Resource||!Resource->IsCompilationFinished()||!Resource->GetGameThreadShaderMap()
                    ||!Resource->GetGameThreadShaderMap()->IsValidForRendering())return false;
                TArray<UTexture*> Textures;
                Material->GetUsedTextures(Textures);
                for(auto* Texture:Textures)
                {
                    if(!Texture)continue;
                    if(!Texture->GetResource()||Texture->IsDefaultTexture())return false;
                    auto* Image=Cast<UTexture2D>(Texture);
                    if(WaitForDetail&&Image)
                    {
                        const auto& State=Image->GetStreamableResourceState();
                        if(!State.IsValid()||!State.bSupportsStreaming)continue;
                        // Only the current capture needs detailed paint. A completed
                        // package or a valid 64px streaming tail isn't a finished card.
                        // Ask asynchronously, even when the arena uses low textures.
                        const int32 Available=FMath::Min(int32(State.NumNonOptionalLODs),Image->GetNumMipsAllowed(false));
                        const int32 Detail=FMath::Min(Available,Thumbnail?11:12);
                        if(State.NumResidentLODs<Detail)
                        {
                            PendingMips=true;
                            if(State.NumRequestedLODs<Detail&&!Image->HasPendingInitOrStreaming())
                                Image->StreamIn(Detail,true);
                        }
                    }
                }
            }
        }
        return Visible&&!PendingMips;
    }

    void FitGarageVehicle(USceneCaptureComponent2D* Capture,
        const TArray<TObjectPtr<UStaticMeshComponent>>& Pieces,const FBox& Bounds)
    {
        if(!Capture||!Bounds.IsValid)return;
        const FVector Size=Bounds.GetSize();
        const float FocusZ=float(Size.Z)*.45f;
        float Distance=FMath::Max(1160.f,FMath::Max(float(Size.Z)*5.5f,FVector2D(Size.X,Size.Y).Size()*2.2f));
        const double Tan=FMath::Tan(FMath::DegreesToRadians(Capture->FOVAngle*.5));
        const double Aspect=Capture->TextureTarget?double(Capture->TextureTarget->SizeX)/Capture->TextureTarget->SizeY:16./9.;
        // The garage shows a cropped portion of the capture. Keep every part inside
        // that visible area, with a small margin above the cards and below the title.
        // Test local bounds before transforming: world AABBs overestimate angled cars.
        const FVector2D SafeMin(.211,.238),SafeMax(.784,.759);
        for(int32 Attempt=0;Attempt<=40;++Attempt)
        {
            const FVector Eye(Distance,0,FocusZ+Distance*.30f);
            Capture->SetRelativeLocation(Eye);
            Capture->SetRelativeRotation((FVector(0,0,FocusZ)-Eye).Rotation());
            const FTransform View=Capture->GetComponentTransform();
            bool Fits=true;
            for(const auto& Piece:Pieces)
            {
                if(!Piece||!Piece->IsVisible()||!Piece->GetStaticMesh())continue;
                const FBox LocalBounds=Piece->GetStaticMesh()->GetBoundingBox();
                const FTransform Transform=Piece->GetComponentTransform();
                for(int32 Corner=0;Corner<8;++Corner)
                {
                    const FVector Local(Corner&1?LocalBounds.Max.X:LocalBounds.Min.X,
                        Corner&2?LocalBounds.Max.Y:LocalBounds.Min.Y,
                        Corner&4?LocalBounds.Max.Z:LocalBounds.Min.Z);
                    const FVector P=View.InverseTransformPosition(Transform.TransformPosition(Local));
                    if(P.X<=1){Fits=false;break;}
                    const FVector2D UV(.5+P.Y/(2.*P.X*Tan),.5-P.Z*Aspect/(2.*P.X*Tan));
                    if(!FMath::IsFinite(UV.X)||!FMath::IsFinite(UV.Y)||
                        UV.X<SafeMin.X||UV.X>SafeMax.X||UV.Y<SafeMin.Y||UV.Y>SafeMax.Y)
                    {Fits=false;break;}
                }
                if(!Fits)break;
            }
            if(Fits)return;
            Distance*=1.02f;
        }
        UE_LOG(LogTemp,Warning,TEXT("CR_GARAGE_FRAME_FIT_LIMIT: vehicle bounds exceed preview after 40 camera steps"));
    }
}

ACRCharacterPreview::ACRCharacterPreview()
{
    PrimaryActorTick.bCanEverTick=true;
    static ConstructorHelpers::FObjectFinder<UMaterial> UI(TEXT("/Game/UI/M_MenuPreview.M_MenuPreview"));
    PreviewMaterial=UI.Object;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    Model=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Model"));Model->SetupAttachment(GetRootComponent());
    Model->SetRelativeLocation(FVector(70,-35,0));Model->SetRelativeRotation(FRotator(0,-90,0));Model->SetRelativeScale3D(FVector(1.32));
    Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);Model->SetCanEverAffectNavigation(false);Model->SetLightingChannels(false,true,false);
    Model->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    DetailedModel=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DetailedModel"));
    DetailedModel->SetupAttachment(Model);
    DetailedModel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DetailedModel->SetCanEverAffectNavigation(false);
    DetailedModel->SetLightingChannels(false,true,false);
    DetailedModel->SetVisibility(false);
    auto* Key=CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("KeyLight"));
    Key->SetupAttachment(GetRootComponent());
    // The character rig is restored when the turntable closes.
    Key->SetRelativeRotation(FRotator(-55,155,0));
    Key->SetIntensity(2.6f);
    Key->SetLightColor(FLinearColor(1.f,.99f,.97f));
    Key->SetSpecularScale(.12f);
    Key->SetLightSourceAngle(6.f);
    Key->SetForwardShadingPriority(10);
    Key->SetLightingChannels(false,true,false);
    // Directional fill reaches the separate thumbnail stage as well as the full-size preview.
    auto* Fill=CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("FillLight"));
    Fill->SetupAttachment(GetRootComponent());
    Fill->SetRelativeRotation(FRotator(-28,-22,0));
    Fill->SetIntensity(1.35f);
    Fill->SetSpecularScale(.08f);
    Fill->SetLightColor(FLinearColor(.97f,.985f,1.f));
    Fill->SetCastShadows(false);
    Fill->SetLightingChannels(false,true,false);
    auto* Rim=CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("RimLight"));
    Rim->SetupAttachment(GetRootComponent());
    Rim->SetRelativeRotation(FRotator(-38,-105,0));
    Rim->SetIntensity(.8f);
    Rim->SetSpecularScale(.06f);
    Rim->SetLightColor(FLinearColor(.985f,.99f,1.f));
    Rim->SetCastShadows(false);
    Rim->SetLightingChannels(false,true,false);
    const auto AddMirageLight=[this](FName Name,const FRotator& Rotation,float Intensity,const FLinearColor& Color)
    {
        auto* Light=CreateDefaultSubobject<UDirectionalLightComponent>(Name);
        Light->SetupAttachment(GetRootComponent());
        Light->SetRelativeRotation(Rotation);
        Light->SetIntensity(Intensity);
        Light->SetLightColor(Color);
        Light->SetSpecularScale(.18f);
        Light->SetCastShadows(false);
        Light->SetLightingChannels(false,false,true);
    };
    AddMirageLight(TEXT("MirageSoftKey"),FRotator(-21.f,-158.f,0),1.37f,FLinearColor(1.f,.995f,.985f));
    AddMirageLight(TEXT("MirageSoftFill"),FRotator(-12.f,153.f,0),1.22f,FLinearColor(.979f,.99f,1.f));
    AddMirageLight(TEXT("MirageBackFill"),FRotator(-34.f,12.f,0),.62f,FLinearColor(.99f,.985f,1.f));
    Capture=CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));Capture->SetupAttachment(GetRootComponent());
    Capture->SetRelativeLocation(FVector(800,0,230));Capture->SetRelativeRotation((FVector(0,0,100)-Capture->GetRelativeLocation()).Rotation());
    Capture->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Capture->FOVAngle=57;Capture->PostProcessBlendWeight=1.f;
    Capture->PostProcessSettings.bOverride_FilmGrainIntensity=true;Capture->PostProcessSettings.FilmGrainIntensity=0;
    Capture->PostProcessSettings.bOverride_DynamicGlobalIlluminationMethod=true;Capture->PostProcessSettings.DynamicGlobalIlluminationMethod=EDynamicGlobalIlluminationMethod::None;
    Capture->PostProcessSettings.bOverride_ReflectionMethod=true;Capture->PostProcessSettings.ReflectionMethod=EReflectionMethod::None;Capture->CaptureSource=ESceneCaptureSource::SCS_SceneColorHDR;
    Capture->ShowFlags.SetFog(false);Capture->ShowFlags.SetAtmosphere(false);Capture->ShowFlags.SetSkyLighting(false);Capture->ShowFlags.SetAmbientOcclusion(false);
    Capture->ShowFlags.SetTemporalAA(true);Capture->bAlwaysPersistRenderingState=true;Capture->ShowFlags.SetMotionBlur(false);
    Capture->bCaptureEveryFrame=false;
    Capture->bCaptureOnMovement=false;
    Capture->PostProcessSettings.bOverride_AutoExposureMethod=true;Capture->PostProcessSettings.AutoExposureMethod=EAutoExposureMethod::AEM_Manual;
    Capture->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure=true;Capture->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure=false;
    Capture->PostProcessSettings.bOverride_AutoExposureBias=true;Capture->PostProcessSettings.AutoExposureBias=.3f;
    Capture->PostProcessSettings.bOverride_MotionBlurAmount=true;Capture->PostProcessSettings.MotionBlurAmount=0;
}

void ACRCharacterPreview::BeginPlay()
{
    Super::BeginPlay();
    // Capture only the selected meshes. The Slate menu supplies the background;
    // environment/fog/exposure in the arena must never produce a white rectangle.
    Capture->ShowOnlyComponent(Model);
    Capture->ShowOnlyComponent(DetailedModel);
    auto* Car=NewObject<UStaticMeshComponent>(this);GarageCar=Car;AddInstanceComponent(Car);Car->SetupAttachment(GetRootComponent());
    Car->SetRelativeLocation(FVector(-250,165,60));Car->SetRelativeRotation(FRotator(0,210,0));Car->SetRelativeScale3D(FVector(.8));
    Car->SetCollisionEnabled(ECollisionEnabled::NoCollision);Car->SetCanEverAffectNavigation(false);Car->RegisterComponent();Capture->ShowOnlyComponent(Car);
    Car->SetVisibility(false,true);SetCharacterVisible(false);
    Target=NewObject<UTextureRenderTarget2D>(this);Target->ClearColor=FLinearColor(0,0,0,1);
    Target->InitCustomFormat(1920,1080,PF_FloatRGBA,true);Capture->TextureTarget=Target;
    BindPreviewBrush(Brush,Target,FVector2D(1920,1080));
    VehicleBrushes.SetNum(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels));
    for(int I=0;I<VehicleBrushes.Num();++I){auto* RT=NewObject<UTextureRenderTarget2D>(this);RT->ClearColor=FLinearColor(0,0,0,1);RT->InitCustomFormat(384,216,PF_FloatRGBA,true);VehicleTargets.Add(RT);BindPreviewBrush(VehicleBrushes[I],RT,FVector2D(384,216));}
    ThumbnailCapture=NewObject<USceneCaptureComponent2D>(this);AddInstanceComponent(ThumbnailCapture);ThumbnailCapture->SetupAttachment(GetRootComponent());
    ThumbnailCapture->CaptureSource=Capture->CaptureSource;ThumbnailCapture->PostProcessSettings=Capture->PostProcessSettings;
    ThumbnailCapture->ShowFlags.SetAmbientOcclusion(false);ThumbnailCapture->ShowFlags.SetMotionBlur(false);
    ThumbnailCapture->bIgnoreScreenPercentage=true;
    ThumbnailCapture->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    ThumbnailCapture->ShowFlags.SetSkyLighting(false);ThumbnailCapture->ShowFlags.SetAtmosphere(false);ThumbnailCapture->ShowFlags.SetFog(false);ThumbnailCapture->ShowFlags.SetTemporalAA(false);
    ThumbnailCapture->bCaptureEveryFrame=false;ThumbnailCapture->bCaptureOnMovement=false;ThumbnailCapture->RegisterComponent();
    PortraitBrushes.SetNum(CRCharacters::ModelCount);
    for(int32 i=0;i<CRCharacters::ModelCount;++i)
    {
        auto* Face=NewObject<USkeletalMeshComponent>(this);AddInstanceComponent(Face);Face->SetupAttachment(GetRootComponent());
        Face->SetRelativeLocation(FVector(3500,i*400,0));Face->SetRelativeRotation(FRotator(0,-90,0));
        Face->SetCollisionEnabled(ECollisionEnabled::NoCollision);Face->SetCanEverAffectNavigation(false);Face->SetLightingChannels(false,true,false);Face->RegisterComponent();
        Face->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        // Assets warm asynchronously; load one portrait per capture pass instead of nine at menu construction.
        PortraitModels.Add(Face);
        auto* RT=NewObject<UTextureRenderTarget2D>(this);RT->ClearColor=FLinearColor(0,0,0,1);
        RT->InitCustomFormat(256,256,PF_FloatRGBA,true);PortraitTargets.Add(RT);
        auto* View=NewObject<USceneCaptureComponent2D>(this);AddInstanceComponent(View);View->SetupAttachment(GetRootComponent());
        View->FOVAngle=28;View->CaptureSource=ESceneCaptureSource::SCS_SceneColorHDR;View->TextureTarget=RT;
        View->PostProcessSettings=Capture->PostProcessSettings;
        View->PostProcessSettings.AutoExposureBias=1.25f;
        View->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;View->ShowOnlyComponent(Face);
        View->ShowFlags.SetSkyLighting(false);
        View->ShowFlags.SetTemporalAA(false);View->ShowFlags.SetDynamicShadows(false);View->ShowFlags.SetAtmosphere(false);View->ShowFlags.SetFog(false);
        View->bCaptureEveryFrame=false;View->bCaptureOnMovement=false;View->RegisterComponent();PortraitCaptures.Add(View);
        BindPreviewBrush(PortraitBrushes[i],RT,FVector2D(256,256));
    }
}
void ACRCharacterPreview::BindPreviewBrush(FSlateBrush& Out,UTextureRenderTarget2D* RT,FVector2D Size)
{
    if(ensure(PreviewMaterial)){
        auto* MID=UMaterialInstanceDynamic::Create(PreviewMaterial,this);
        MID->SetTextureParameterValue(TEXT("Preview"),RT);
        MID->SetVectorParameterValue(TEXT("TexelSize"),FLinearColor(1.f/RT->SizeX,1.f/RT->SizeY,RT->SizeX,RT->SizeY));
        PreviewMaterials.Add(MID);Out.SetResourceObject(MID);
    }
    Out.ImageSize=Size;Out.DrawAs=ESlateBrushDrawType::Image;
}
void ACRCharacterPreview::WarmPreviewAssets()
{
    if(WarmPreviewLoad||!FApp::CanEverRender())return;
    // Warm only the saved car while the menu settles. Loading every vehicle and
    // every skeletal character together competes with the first requested car.
    int32 Preferred=int32(ECRVehicleKind::Muscle);
    GConfig->GetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),Preferred,GGameUserSettingsIni);
    const auto* Fleet=CRMovingFleet::IsSelectable(Preferred)?CRMovingFleet::Find(ECRVehicleKind(Preferred)):nullptr;
    if(!Fleet)Fleet=&CRMovingFleet::ActiveModels[0];
    TSet<FSoftObjectPath> Unique;
    for(int32 I=0;I<Fleet->Count;++I)Unique.Add(FSoftObjectPath(Fleet->Parts[I].Path));
    // The menu's queue owns the rest of the fleet. Avoid a second all-car request.
    WarmPreviewLoad=UAssetManager::GetStreamableManager().RequestAsyncLoad(Unique.Array());
}

void ACRCharacterPreview::InvalidatePreviewFrame()
{
    bPreviewFrameReady=false;
    bPreviewFrameQueued=false;
    PreviewMipWait=0;
}

bool ACRCharacterPreview::PreviewMaterialsReady()
{
    if(bVehicleMode)return GarageMaterialsReady(VehiclePieces,PreviewMipWait<1.0f);
    const bool bMiragePreview=!bVehicleMode&&DisplayedIndex==CRCharacters::MirageSelection;
    const auto IsReady=[this,bMiragePreview](const UMeshComponent* Mesh)
    {
        if(const auto* Static=Cast<UStaticMeshComponent>(Mesh);Static&&Static->GetStaticMesh()&&Static->GetStaticMesh()->IsCompiling())return false;
        if(const auto* Skinned=Cast<USkeletalMeshComponent>(Mesh);Skinned&&Skinned->GetSkeletalMeshAsset()&&Skinned->GetSkeletalMeshAsset()->IsCompiling())return false;
        TArray<UMaterialInterface*> Materials;
        Mesh->GetUsedMaterials(Materials);
        for(auto* Material:Materials)
        {
            if(!Material)continue;
            if(Material->IsCompiling())return false;
            const auto* Resource=Material->GetMaterial()->GetMaterialResource(GMaxRHIShaderPlatform);
            if(Resource&&!Resource->IsCompilationFinished())return false;
            TArray<UTexture*> Textures;
            Material->GetUsedTextures(Textures);
            for(auto* Texture:Textures)
            {
                if(Texture&&(!Texture->GetResource()||Texture->IsDefaultTexture()))return false;
                auto* Image=Cast<UTexture2D>(Texture);
                if(!Image||(!bMiragePreview&&PreviewMipWait>=2.0f))continue;
                const auto& State=Image->GetStreamableResourceState();
                if(State.IsValid()&&State.bSupportsStreaming&&State.NumResidentLODs<FMath::Min(int32(State.NumNonOptionalLODs),Image->GetNumMipsAllowed(false)))
                    return false;
            }
        }
        return true;
    };
    if(!FApp::CanEverRender())return true;
    return IsReady(DetailedModel->IsVisible()?static_cast<UMeshComponent*>(DetailedModel.Get()):Model.Get());
}

void ACRCharacterPreview::Tick(float Delta)
{
    Super::Tick(Delta);
    if(bPreviewFrameQueued)
    {
        bPreviewFrameQueued=false;
        bPreviewFrameReady=!bVehicleMode||PreviewMaterialsReady();
    }
    if(bVehicleMode&&VehicleStyle&&CosmeticMaterial&&(StyleResidencyTime-=Delta)<=0)WarmStyleTextures();
    if(bVehicleMode&&VehicleStyle!=DisplayedStyle)
    {
        const int32 PreviousStyle=DisplayedStyle;
        TryApplyVehicleStyle();
        if(DisplayedStyle!=PreviousStyle){VehicleRefreshTime=.3f;VehicleCaptureTime=0;}
    }

    const bool MeshPrepared=bVehicleMode?DisplayedVehicle>=0&&DisplayedVehicle==RequestedVehicle:
        DisplayedIndex>=0&&DisplayedIndex==RequestedIndex;
    if(AnyModelVisible()&&MeshPrepared)
    {
        if(!bPreviewFrameReady)
        {
            PreviewMipWait+=Delta;
            if(PreviewMaterialsReady())
            {
                Capture->bIgnoreScreenPercentage=bVehicleMode||DisplayedIndex==CRCharacters::MirageSelection;
                Capture->bCameraCutThisFrame=true;
                Capture->CaptureSceneDeferred();
                bPreviewFrameQueued=true;
            }
        }
        else if(bVehicleMode)
        {
            // Static cars retain their render target. Refresh only while an
            // interaction or recently streamed texture can change the image.
            if(DisplayedVehicle==int32(ECRVehicleKind::Tesak)&&VehiclePieces.Num()&&
               CRFoundryLamps::Preview(*GarageCar,*VehiclePieces[0],*Capture,Delta))VehicleRefreshTime=FMath::Max(.11f,VehicleRefreshTime);
            const bool Refresh=VehicleRefreshTime>0.f;
            VehicleRefreshTime=FMath::Max(0.f,VehicleRefreshTime-Delta);
            VehicleCaptureTime-=Delta;
            if(Refresh&&VehicleCaptureTime<=0.f)
            {
                Capture->CaptureSceneDeferred();
                VehicleCaptureTime=1.f/30.f;
            }
        }
        else
        {
            CharacterCaptureTime-=Delta;
            CharacterRefreshTime=FMath::Max(0.f,CharacterRefreshTime-Delta);
            if(CharacterRefreshTime>0&&CharacterCaptureTime<=0)
            {
                Capture->CaptureSceneDeferred();
                CharacterCaptureTime=1.f/20.f;
            }
        }
    }
    if(VehicleReady())TickVehicleThumbnails();
    if(SelectionReady())PortraitWarmup+=Delta;
    // Cache face renders after animation and texture streaming have warmed up.
    // Nine continuous scene captures would waste GPU time throughout the menu.
    if(!bPortraitsRequested||!SelectionReady())return;
    if(PortraitLoad&&!PortraitLoad->HasLoadCompleted())return;
    if(PortraitPass<PortraitModels.Num()*2 && PortraitWarmup>.15f+PortraitPass*.07f)
    {
        const int32 i=PortraitPass%PortraitModels.Num();
        {
            auto* Face=PortraitModels[i].Get();Face->SetComponentTickEnabled(true);
            if(!Face->GetSkeletalMeshAsset())
            {
                if(!PortraitLoad)
                {
                    const int Index=CRCharacters::ModelSelection(i);const FString Folder=CRCharacters::AssetFolder(Index);
                    const TArray<FSoftObjectPath> Paths={CRCharacters::SkeletalMeshPath(Index,true),FSoftObjectPath(Folder+TEXT("/A_Idle.A_Idle"))};
                    PortraitLoad=UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);return;
                }
                CRCharacters::ApplyModel(Face,CRCharacters::ModelSelection(i),true);Face->UpdateBounds();
                // 256px thumbnails must not force all nine characters' largest texture mips resident.
                Face->SetTextureForceResidentFlag(false);PortraitLoad.Reset();
            }
            ++PortraitPass;
            const auto Bounds=Face->Bounds;const float Top=Bounds.Origin.Z+Bounds.BoxExtent.Z;
            const FVector Focus(Face->GetComponentLocation().X,Face->GetComponentLocation().Y,Top-29);
            PortraitCaptures[i]->SetWorldLocation(Focus+FVector(160,0,1));PortraitCaptures[i]->SetWorldRotation(FRotator::ZeroRotator+FRotator(0,180,0));
            PortraitCaptures[i]->CaptureSceneDeferred();
        }
    }
    else if(PortraitPass>=PortraitModels.Num()*2)
    {
        for(const auto& Face:PortraitModels)Face->SetComponentTickEnabled(false);
        // Keep the inexpensive turntable tick alive after portrait warmup.
    }
}
void ACRCharacterPreview::Select(int32 Index)
{
    Index=FMath::Clamp(Index,0,CRCharacters::Count-1);
    if(RequestedIndex==Index&&SelectionLoad)return;
    RequestedIndex=Index;
    InvalidatePreviewFrame();
    if(SelectionLoad){SelectionLoad->CancelHandle();SelectionLoad.Reset();}
    const FSoftObjectPath StandalonePreview=Index==CRCharacters::MirageSelection
        ?FSoftObjectPath(CRCharacters::MiragePreviewMeshPath):CRCharacters::DetailedPreviewPath(Index);
    if(!StandalonePreview.IsNull())
    {
        SelectionLoad=UAssetManager::GetStreamableManager().RequestAsyncLoad(
            StandalonePreview,FStreamableDelegate::CreateUObject(this,&ACRCharacterPreview::FinishSelection,Index),
            FStreamableManager::AsyncLoadHighPriority);
        return;
    }
    const FString Folder=CRCharacters::AssetFolder(Index);
    TArray<FSoftObjectPath> Paths={CRCharacters::SkeletalMeshPath(Index,true),FSoftObjectPath(Folder+TEXT("/A_Idle.A_Idle"))};
    if(CRCharacters::UsesClayRunner(Index))Paths.Add(FSoftObjectPath(TEXT("/Game/Characters/ClayRunner/M_SelectableRunner.M_SelectableRunner")));
    SelectionLoad=UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,FStreamableDelegate::CreateUObject(this,&ACRCharacterPreview::FinishSelection,Index),FStreamableManager::AsyncLoadHighPriority);
}
void ACRCharacterPreview::FinishSelection(int32 Index)
{
    // A slower request must never overwrite a newer button selection.
    if(Index!=RequestedIndex||IsActorBeingDestroyed())return;
    const bool Visible=Model->IsVisible()||DetailedModel->IsVisible();
    Model->SetTextureForceResidentFlag(false);
    DetailedModel->SetTextureForceResidentFlag(false);
    const bool bMirage=Index==CRCharacters::MirageSelection;
    Model->SetRelativeLocation(FVector(70,-35,0));
    Model->SetRelativeRotation(FRotator(0,-90,0));
    Model->SetRelativeScale3D(FVector(1.32));
    Model->SetForceRefPose(bMirage);
    Model->SetLightingChannels(false,!bMirage,bMirage);
    auto* Detail=Cast<UStaticMesh>(CRCharacters::DetailedPreviewPath(Index).ResolveObject());
    DetailedModel->SetStaticMesh(Detail);
    DetailedModel->SetForcedLodModel(1);
    if(bMirage)
    {
        auto* Preview=Cast<USkeletalMesh>(FSoftObjectPath(CRCharacters::MiragePreviewMeshPath).ResolveObject());
        if(!Preview)
        {
            UE_LOG(LogTemp,Error,TEXT("CR_MIRAGE_PREVIEW_MISSING %s"),CRCharacters::MiragePreviewMeshPath);
            return;
        }
        Model->EmptyOverrideMaterials();
        Model->SetSkeletalMesh(Preview);
        if(Model->GetSingleNodeInstance())Model->SetAnimation(nullptr);
        // The Tripo skeleton imports with its height along local X.
        const FQuat Upright(FVector::RightVector,-UE_HALF_PI);
        const FQuat Facing(FVector::UpVector,FMath::DegreesToRadians(-66.0));
        Model->SetRelativeRotation(Facing*Upright);
        const FBox Bounds=Preview->GetBounds().GetBox().TransformBy(FTransform(Upright));
        const double Scale=MiragePreviewHeight/FMath::Max(Bounds.GetSize().Z,1.0);
        Model->SetRelativeScale3D(FVector(Scale));
        Model->SetRelativeLocation(FVector(70,-35,-Bounds.Min.Z*Scale));
        Model->RefreshBoneTransforms();
        Model->SetForcedLOD(1);
        Model->PrestreamTextures(8.f,true);
    }
    else if(Detail)
    {
        Model->SetSkeletalMesh(nullptr);
        DetailedModel->PrestreamTextures(8.f,true);
    }
    else
    {
        CRCharacters::ApplyModel(Model,Index,true);
        if(!Model->GetSkeletalMeshAsset())return;
        Model->TickAnimation(0.f,false);
        Model->RefreshBoneTransforms();
        Model->SetForcedLOD(1);
        Model->PrestreamTextures(8.f,true);
    }
    DisplayedIndex=Index;
    SetCharacterVisible(Visible);
    CharacterRefreshTime=1.25f;
    CharacterCaptureTime=0;
}
void ACRCharacterPreview::SetCharacterVisible(bool Visible)
{
    const bool HasDetail=DetailedModel->GetStaticMesh()!=nullptr;
    Model->SetVisibility(Visible&&!HasDetail);
    Model->SetComponentTickEnabled(Visible&&!HasDetail&&DisplayedIndex!=CRCharacters::MirageSelection);
    DetailedModel->SetVisibility(Visible&&HasDetail);
}
const USkeletalMesh* ACRCharacterPreview::DisplayedSkeletalMesh() const
{
    return Model->IsVisible()?Model->GetSkeletalMeshAsset():nullptr;
}
bool ACRCharacterPreview::IsCharacterPreviewAnimating() const
{
    return Model->IsVisible()&&Model->GetSingleNodeInstance()&&Model->IsPlaying();
}
const UStaticMesh* ACRCharacterPreview::DisplayedDetailedMesh() const
{
    return DetailedModel->IsVisible()?DetailedModel->GetStaticMesh():nullptr;
}
void ACRCharacterPreview::Rotate(float Degrees)
{
    if(!SelectionReady())return;
    Model->AddWorldRotation(FRotator(0,Degrees,0));
    // Queue the last drag even if a slow frame consumes the refresh window.
    Capture->bCameraCutThisFrame=true;
    Capture->CaptureSceneDeferred();
    CharacterRefreshTime=.25f;
}
float ACRCharacterPreview::CharacterYaw() const
{
    return Model->GetRelativeRotation().RotateVector(FVector::RightVector).Rotation().Yaw;
}
void ACRCharacterPreview::EndPlay(const EEndPlayReason::Type Reason)
{
    if(CosmeticLoad)CosmeticLoad->CancelHandle();
    if(ThumbnailLoad)ThumbnailLoad->CancelHandle();
    if(SelectionLoad)SelectionLoad->CancelHandle();if(PortraitLoad)PortraitLoad->CancelHandle();if(GarageLoad)GarageLoad->CancelHandle();if(VehiclePreviewLoad)VehiclePreviewLoad->CancelHandle();SelectionLoad.Reset();PortraitLoad.Reset();GarageLoad.Reset();
    if(WarmPreviewLoad){WarmPreviewLoad->CancelHandle();WarmPreviewLoad.Reset();}
    if(BackgroundVehicleLoad){BackgroundVehicleLoad->CancelHandle();BackgroundVehicleLoad.Reset();}
    Model->SetTextureForceResidentFlag(false);DetailedModel->SetTextureForceResidentFlag(false);for(const auto& Face:PortraitModels)Face->SetTextureForceResidentFlag(false);
    Super::EndPlay(Reason);
}

void ACRCharacterPreview::ShowArmored()
{
    if(!GarageCar)return;
    if(GarageLoad)GarageLoad->CancelHandle();
    if(VehiclePreviewLoad)VehiclePreviewLoad->CancelHandle();
    const FSoftObjectPath Path(TEXT("/Game/Vehicles/ArmoredBuggy/SM_Armored_Preview.SM_Armored_Preview"));
    SetCharacterVisible(false);
    GarageCar->SetRelativeLocation(FVector(0,20,75));GarageCar->SetRelativeScale3D(FVector(1));GarageCar->SetRelativeRotation(FRotator(0,-28,0));
    VehiclePreviewLoad=UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,FStreamableDelegate::CreateWeakLambda(this,[this,Path](){GarageCar->SetStaticMesh(Cast<UStaticMesh>(Path.ResolveObject()));GarageCar->PrestreamTextures(20,true);}));
}
void ACRCharacterPreview::ShowTricycle(bool Enabled)
{
    if(!GarageCar)return;
    if(GarageLoad)GarageLoad->CancelHandle();
    if(VehiclePreviewLoad)VehiclePreviewLoad->CancelHandle();
    const FSoftObjectPath Path(Enabled?TEXT("/Game/Vehicles/RedTricycle/SM_Trike_Preview.SM_Trike_Preview"):TEXT("/Game/Vehicles/TrapPickup/SM_TrapPickup.SM_TrapPickup"));
    SetCharacterVisible(!Enabled);
    GarageCar->SetRelativeLocation(Enabled?FVector(45,45,97.5):FVector(-250,165,60));GarageCar->SetRelativeScale3D(FVector(Enabled?1.3f:.8f));GarageCar->SetRelativeRotation(FRotator(0,Enabled?-28:210,0));
    VehiclePreviewLoad=UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,FStreamableDelegate::CreateWeakLambda(this,[this,Path](){GarageCar->SetStaticMesh(Cast<UStaticMesh>(Path.ResolveObject()));GarageCar->PrestreamTextures(20,true);}));
}

void ACRCharacterPreview::ShowVehicle(uint8 Kind)
{
    const auto* Fleet=CRMovingFleet::Find(ECRVehicleKind(Kind));
    if(!GarageCar||!Fleet||!CRMovingFleet::IsSelectable(Kind))return;
    SetActorTickEnabled(true);
    if(!bVehicleMode)SetGarageLighting(*this,true);
    if(!bVehicleMode||RequestedVehicle!=Kind)InvalidatePreviewFrame();
    const bool RestartLamps=!bVehicleMode||RequestedVehicle!=Kind||Kind!=uint8(ECRVehicleKind::Tesak);
    bVehicleMode=true;bPortraitsRequested=false;SetCharacterVisible(false);GarageCar->SetVisibility(true,true);
    if(RestartLamps)CRFoundryLamps::ResetPreview(*GarageCar);
    VehicleRefreshTime=.75f;VehicleCaptureTime=0;
    GarageCar->SetRelativeRotation(FRotator(0,GaragePresentationYaw,0));
    Capture->SetRelativeLocation(FVector(1120,0,405));
    Capture->SetRelativeRotation((FVector(0,0,70)-Capture->GetRelativeLocation()).Rotation());
    if(RequestedVehicle==Kind){
        FBox B(ForceInit);
        for(int32 I=0;I<VehiclePieces.Num();++I){
            const auto& P=VehiclePieces[I];
            P->SetVisibility(DisplayedVehicle==Kind&&I<Fleet->Count&&GaragePartVisible(*Fleet,I));
            if(P->IsVisible()&&P->GetStaticMesh())B+=P->GetStaticMesh()->GetBoundingBox().TransformBy(P->GetRelativeTransform());
        }
        FitGarageVehicle(Capture,VehiclePieces,B);
        return;
    }
    const int32 PreviousVehicle=RequestedVehicle;
    RequestedVehicle=Kind;DisplayedVehicle=-1;VehicleStyle=DisplayedStyle=0;bStyleReady=false;StyleInstances.Reset();StyleAtlases.Reset();StyleResidencyTime=0;CosmeticMaterial=nullptr;
    if(CosmeticLoad){CosmeticLoad->CancelHandle();CosmeticLoad.Reset();}
    if(GarageLoad)GarageLoad->CancelHandle();
    if(VehiclePreviewLoad)
    {
        if(VehiclePreviewLoad->HasLoadCompleted())ResidentVehicles.Add(PreviousVehicle,VehiclePreviewLoad);
        else VehiclePreviewLoad->CancelHandle();
    }
    GarageCar->SetStaticMesh(nullptr);
    while(VehiclePieces.Num()>Fleet->Count)
    {
        auto* Piece=VehiclePieces.Pop().Get();
        Capture->RemoveShowOnlyComponent(Piece);Piece->DestroyComponent();
    }
    GarageCar->SetRelativeLocation(FVector(0,0,85));
    GarageCar->SetRelativeScale3D(FVector(CRVehicleSize::Scale(Kind)));GarageCar->SetRelativeRotation(FRotator(0,GaragePresentationYaw,0));
    TArray<FSoftObjectPath> Paths;
    for(int32 I=0;I<Fleet->Count;++I)Paths.Add(FSoftObjectPath(Fleet->Parts[I].Path));
    auto Finish=FStreamableDelegate::CreateWeakLambda(this,[this,Kind]()
    {
        if(RequestedVehicle!=Kind)return;
        const auto* F=CRMovingFleet::Find(ECRVehicleKind(Kind));bool Complete=true;
        FBox Bounds(ForceInit);
        for(int32 I=0;I<F->Count;++I)
        {
            auto* Mesh=Cast<UStaticMesh>(FSoftObjectPath(F->Parts[I].Path).ResolveObject());
            if(!Mesh){Complete=false;break;}
            if(!VehiclePieces.IsValidIndex(I))
            {
                auto* Piece=NewObject<UStaticMeshComponent>(this);
                AddInstanceComponent(Piece);Piece->SetupAttachment(GarageCar);
                Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Piece->SetCanEverAffectNavigation(false);Piece->SetLightingChannels(false,true,false);
                Piece->RegisterComponent();Capture->ShowOnlyComponent(Piece);VehiclePieces.Add(Piece);
            }
            auto* P=VehiclePieces[I].Get();
            SetGaragePiece(*P,Mesh,*F,I,bVehicleMode);
            if(!GaragePartVisible(*F,I))continue;
            if(!Mesh->IsCompiling())P->PrestreamTextures(8.f,true);
            Bounds+=Mesh->GetBoundingBox().TransformBy(P->GetRelativeTransform());
        }
        TSet<UTexture2D*> SelectedTextures;
        for(const auto& Piece:VehiclePieces)for(int32 Slot=0;Slot<Piece->GetNumMaterials();++Slot)
        {
            auto* Material=Piece->GetMaterial(Slot);if(!Material)continue;
            TArray<UTexture*> Textures;Material->GetUsedTextures(Textures);
            for(auto* Texture:Textures)if(auto* Image=Cast<UTexture2D>(Texture))SelectedTextures.Add(Image);
        }
        for(auto* Texture:SelectedTextures)Texture->SetForceMipLevelsToBeResident(8.f);
        if(Bounds.IsValid){
            GarageCar->SetRelativeLocation(FVector(0,0,-Bounds.Min.Z*CRVehicleSize::Scale(Kind)-2.f));
            // A completed car request must not move the character camera after a fast page change.
            if(bVehicleMode)FitGarageVehicle(Capture,VehiclePieces,Bounds);
        }
        if(Complete)DisplayedVehicle=Kind;
    });
    if(const auto* Cached=ResidentVehicles.Find(Kind))
    {
        VehiclePreviewLoad=*Cached;
        Finish.ExecuteIfBound();
    }
    else VehiclePreviewLoad=UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,MoveTemp(Finish),FStreamableManager::AsyncLoadHighPriority);
}
void ACRCharacterPreview::ShowCharacter()
{
    if(bVehicleMode)SetGarageLighting(*this,false);
    SetActorTickEnabled(true);Capture->bCaptureEveryFrame=false;
    CharacterRefreshTime=1.25f;CharacterCaptureTime=0;
    if(bVehicleMode||!AnyModelVisible())InvalidatePreviewFrame();
    bVehicleMode=false;bPortraitsRequested=RequestedIndex!=CRCharacters::MirageSelection;SetCharacterVisible(true);GarageCar->SetVisibility(false,true);
    Capture->SetRelativeLocation(FVector(594,-35,147));
    Capture->SetRelativeRotation((FVector(70,-35,115)-Capture->GetRelativeLocation()).Rotation());
}
void ACRCharacterPreview::RotateVehicle(float Degrees)
{
    if(GarageCar){GarageCar->AddLocalRotation(FRotator(0,Degrees,0));AutoRotatePause=3.f;VehicleRefreshTime=.25f;VehicleCaptureTime=0;}
}
float ACRCharacterPreview::VehicleYaw() const {return GarageCar?GarageCar->GetRelativeRotation().Yaw:0.f;}

FVector4 ACRCharacterPreview::VehicleFloorShadow(int32 WheelIndex) const
{
    if(!VehicleReady()||!Capture)return FVector4(0,0,0,0);
    const auto* Fleet=CRMovingFleet::Find(ECRVehicleKind(DisplayedVehicle));
    if(!Fleet)return FVector4(0,0,0,0);
    if(WheelIndex>=0&&!CRVehicleVisualPolicy::ShowWheels(Fleet->Kind))return FVector4(0,0,0,0);
    const FTransform View=Capture->GetComponentTransform();
    const double Tan=FMath::Tan(FMath::DegreesToRadians(Capture->FOVAngle*.5));
    const double Aspect=Target?double(Target->SizeX)/Target->SizeY:16./9.;
    auto Project=[&](const FVector& Point)
    {
        const FVector P=View.InverseTransformPosition(Point);
        const double Denominator=2.*FMath::Max(P.X,1.)*Tan;
        return FVector2D(.5+P.Y/Denominator,.5-P.Z*Aspect/Denominator);
    };
    FBox2D Footprint(ForceInit);
    int32 Wheel=0;
    for(int32 I=0;I<Fleet->Count;++I)
    {
        if(Fleet->Parts[I].Type!=2||!VehiclePieces.IsValidIndex(I))continue;
        const auto* Piece=VehiclePieces[I].Get();
        if(!Piece||!Piece->GetStaticMesh())continue;
        const FBox Bounds=Piece->GetStaticMesh()->GetBoundingBox().TransformBy(Piece->GetComponentTransform());
        const FVector Contact(Bounds.GetCenter().X,Bounds.GetCenter().Y,Bounds.Min.Z);
        const FVector2D Center=Project(Contact);
        const double Depth=View.InverseTransformPosition(Contact).X;
        // A compact penumbra at the actual tire contact, sized to this vehicle.
        const double Width=Bounds.GetSize().Z*1.12/(2.*FMath::Max(Depth,1.)*Tan);
        const FVector2D Size(Width,Width*Aspect*.32);
        Footprint+=Center-Size*.5;
        Footprint+=Center+Size*.5;
        if(Wheel++==WheelIndex)return FVector4(Center.X,Center.Y,Size.X,Size.Y);
    }
    if(WheelIndex<0&&Footprint.bIsValid)
    {
        const FVector2D Center=Footprint.GetCenter(),Size=Footprint.GetSize()*FVector2D(1.12,1.15);
        return FVector4(Center.X,Center.Y,Size.X,Size.Y);
    }
    return FVector4(0,0,0,0);
}

void ACRCharacterPreview::HideModels()
{
 if(bVehicleMode)SetGarageLighting(*this,false);
 InvalidatePreviewFrame();
 bVehicleMode=false;bPortraitsRequested=false;Capture->bCaptureEveryFrame=false;Capture->bCaptureOnMovement=false;
 SetCharacterVisible(false);if(GarageCar)GarageCar->SetVisibility(false,true);
 for(const auto& Face:PortraitModels)Face->SetComponentTickEnabled(false);SetActorTickEnabled(false);
}
bool ACRCharacterPreview::VehicleVisible() const{return GarageCar&&GarageCar->IsVisible();}
bool ACRCharacterPreview::AnyModelVisible() const{return VehicleVisible()||Model->IsVisible()||DetailedModel->IsVisible();}
void ACRCharacterPreview::TickVehicleThumbnails()
{
 if(!bVehicleMode||!bThumbnailsRequested||ThumbnailIndex>=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels))return;
 if(ThumbnailCurrent==INDEX_NONE)
 {
  int32 Selected=0;
  for(int32 I=0;I<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++I)
   if(int32(CRMovingFleet::ActiveModels[I].Kind)==RequestedVehicle){Selected=I;break;}
  int32 Best=MAX_int32;
  for(int32 I=0;I<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++I)
   if(!ReadyVehicleThumbnails.Contains(I)&&FMath::Abs(I-Selected)<Best)
   {Best=FMath::Abs(I-Selected);ThumbnailCurrent=I;}
  if(ThumbnailCurrent==INDEX_NONE)return;
 }
 const auto& F=CRMovingFleet::ActiveModels[ThumbnailCurrent];
 if(!ThumbnailLoad){TArray<FSoftObjectPath> Paths;for(int I=0;I<F.Count;++I)Paths.Add(FSoftObjectPath(F.Parts[I].Path));ThumbnailLoad=UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);return;}
 if(!ThumbnailLoad->HasLoadCompleted())return;
 if(ThumbnailParts.IsEmpty()){
   for(int I=0;I<F.Count;++I){const auto* Mesh=Cast<UStaticMesh>(FSoftObjectPath(F.Parts[I].Path).ResolveObject());if(!Mesh||Mesh->IsCompiling())return;}
   ThumbnailCapture->ClearShowOnlyComponents();FBox B(ForceInit);
   const FTransform Stage(FRotator(0,ThumbnailPresentationYaw,0),GetActorLocation()+FVector(5000,3000,0),
       FVector(CRVehicleSize::Scale(int32(F.Kind))));
   for(int I=0;I<F.Count;++I){auto* Mesh=Cast<UStaticMesh>(FSoftObjectPath(F.Parts[I].Path).ResolveObject());if(!Mesh)continue;
    if(!GaragePartVisible(F,I))continue;
    auto* C=NewObject<UStaticMeshComponent>(this);AddInstanceComponent(C);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);C->SetCanEverAffectNavigation(false);
    C->SetLightingChannels(false,true,false);
    SetGaragePiece(*C,Mesh,F,I,true);
    C->SetWorldTransform(C->GetRelativeTransform()*Stage);
    C->RegisterComponent();C->PrestreamTextures(.6f,true);ThumbnailParts.Add(C);
    ThumbnailCapture->ShowOnlyComponent(C);B+=C->Bounds.GetBox();}
   const FVector Center=B.GetCenter();const float Distance=FMath::Max(B.GetSize().X*1.65f,B.GetSize().Z*3.6f);
   const FVector View=Center+FVector(Distance,0,Distance*.30f);ThumbnailCapture->SetWorldLocation(View);ThumbnailCapture->SetWorldRotation((Center-View).Rotation());ThumbnailCapture->FOVAngle=40;ThumbnailCapture->TextureTarget=VehicleTargets[ThumbnailCurrent];ThumbnailFrames=0;
 }
 // A newly imported material/texture may still use its grey fallback after async mesh load.
 // Keep the thumbnail uncached until those resources are ready; never block the menu thread.
 if(ThumbnailFrames<=0)
 {
    if(!GarageMaterialsReady(ThumbnailParts,true,true))
    {
        // Avoid starving all subsequent cards if a high mip is unavailable.
        // A missing material or fallback texture still cannot be captured.
        --ThumbnailFrames;
        if(ThumbnailFrames>-120||!GarageMaterialsReady(ThumbnailParts,false,true))return;
        UE_LOG(LogTemp,Warning,TEXT("CR_MENU_LIMITED_DETAIL kind=%d"),int32(F.Kind));
    }
    ThumbnailCapture->bCameraCutThisFrame=true;
    ThumbnailCapture->CaptureSceneDeferred();
    ThumbnailFrames=1;
    return;
 }
 // Keep the proxies until the deferred render has consumed the frame.
 if(++ThumbnailFrames<3)return;
 for(const auto& C:ThumbnailParts)C->DestroyComponent();
 ThumbnailParts.Empty();ThumbnailCapture->ClearShowOnlyComponents();
 ResidentVehicles.Add(uint8(F.Kind),ThumbnailLoad);ThumbnailLoad.Reset();
 ReadyVehicleThumbnails.Add(ThumbnailCurrent);ThumbnailCurrent=INDEX_NONE;++ThumbnailIndex;
}
