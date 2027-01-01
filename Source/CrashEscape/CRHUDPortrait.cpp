#include "CRHUDPortrait.h"
#include "CRGame.h"
#include "CRCharacters.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/PointLightComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/StaticMesh.h"
#include "Animation/AnimSingleNodeInstance.h"
ACRHUDPortrait::ACRHUDPortrait()
{
    PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickInterval=1.f/12;
    Model=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("PortraitModel"));SetRootComponent(Model);Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);Model->SetCanEverAffectNavigation(false);Model->SetCastShadow(false);
    Capture=CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("PortraitCamera"));Capture->SetupAttachment(Model);Capture->FOVAngle=27;Capture->bCaptureEveryFrame=false;Capture->bCaptureOnMovement=false;
    Capture->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;Capture->ShowOnlyComponent(Model);Capture->CaptureSource=ESceneCaptureSource::SCS_FinalColorLDR;
    Capture->ShowFlags.SetAtmosphere(false);Capture->ShowFlags.SetFog(false);Capture->ShowFlags.SetDynamicShadows(false);Capture->ShowFlags.SetTemporalAA(false);
    Capture->PostProcessSettings.bOverride_AutoExposureMethod=true;Capture->PostProcessSettings.AutoExposureMethod=EAutoExposureMethod::AEM_Manual;
    Capture->PostProcessSettings.bOverride_AutoExposureBias=true;Capture->PostProcessSettings.AutoExposureBias=1.5;
    auto* Light=CreateDefaultSubobject<UPointLightComponent>(TEXT("PortraitLight"));Light->SetupAttachment(Model);Light->SetRelativeLocation(FVector(180,-130,210));Light->SetIntensity(13000);Light->SetAttenuationRadius(550);Light->SetCastShadows(false);
    VehicleCapture=CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("VehiclePortraitCamera"));VehicleCapture->SetupAttachment(Model);
    VehicleCapture->FOVAngle=34;VehicleCapture->bCaptureEveryFrame=false;VehicleCapture->bCaptureOnMovement=false;
    VehicleCapture->PrimitiveRenderMode=ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    VehicleCapture->CaptureSource=ESceneCaptureSource::SCS_FinalColorLDR;
    VehicleCapture->ShowFlags.SetAtmosphere(false);VehicleCapture->ShowFlags.SetFog(false);VehicleCapture->ShowFlags.SetDynamicShadows(false);VehicleCapture->ShowFlags.SetTemporalAA(false);
    VehicleCapture->PostProcessSettings=Capture->PostProcessSettings;
}
void ACRHUDPortrait::BeginPlay()
{
    Super::BeginPlay();Target=NewObject<UTextureRenderTarget2D>(this);Target->ClearColor=FLinearColor(.028,.038,.045,1);Target->InitCustomFormat(192,192,PF_B8G8R8A8,false);Target->UpdateResourceImmediate(true);Capture->TextureTarget=Target;
    Brush.SetResourceObject(Target);Brush.ImageSize=FVector2D(192,192);Brush.DrawAs=ESlateBrushDrawType::Image;
    VehicleTarget=NewObject<UTextureRenderTarget2D>(this);VehicleTarget->ClearColor=Target->ClearColor;
    VehicleTarget->InitCustomFormat(192,192,PF_B8G8R8A8,false);VehicleTarget->UpdateResourceImmediate(true);VehicleCapture->TextureTarget=VehicleTarget;
    VehicleBrush.SetResourceObject(VehicleTarget);VehicleBrush.ImageSize=FVector2D(192,192);VehicleBrush.DrawAs=ESlateBrushDrawType::Image;
}
void ACRHUDPortrait::Follow(ACRDriver* D)
{
    Subject=D;
    if(!D||Style==D->ColorIndex)return;
    Style=D->ColorIndex;
    if(Style==CRCharacters::MirageSelection)
    {
        Model->SetTextureForceResidentFlag(false);
        Model->SetSkeletalMesh(nullptr);
        return;
    }
    CRCharacters::ApplyModel(Model,Style,true);
    Model->SetRelativeRotation(FRotator(0,-90,0));
    Model->SetTextureForceResidentFlag(true);
    Model->PrestreamTextures(3,true);
}
void ACRHUDPortrait::Tick(float Delta)
{
    Super::Tick(Delta);auto* D=Subject.Get();if(!D)return;
    if(Style!=CRCharacters::MirageSelection)
    {
        const bool Hurt=D->DamageNoticeUntil>D->Time();const float Bob=Hurt?FMath::Sin(GetWorld()->GetTimeSeconds()*20)*3:D->Vehicle?FMath::Sin(GetWorld()->GetTimeSeconds()*4)*.8f:0;
        const auto B=Model->Bounds;const FVector Focus(Model->GetComponentLocation().X,Model->GetComponentLocation().Y,B.Origin.Z+B.BoxExtent.Z-26);
        const float Distance=Style==8?185:Style==9||Style==11?110:Style==12?115:Style<6?125:140;
        const FVector Camera=Focus+FVector(Distance,-15,Bob);Capture->SetWorldLocation(Camera);Capture->SetWorldRotation((Focus-Camera).Rotation());Capture->CaptureScene();
    }
    // Capture the real car and its current damage, never spawn a gameplay vehicle for UI.
    if(auto* Car=D->Vehicle.Get();Car&&GetWorld()->GetTimeSeconds()>=NextVehicleCapture)
    {
        NextVehicleCapture=GetWorld()->GetTimeSeconds()+.25f;
        VehicleCapture->ClearShowOnlyComponents();FBox Bounds(ForceInit);
        TInlineComponentArray<UStaticMeshComponent*> Components(Car);
        for(auto* Part:Components)if(Part!=Car->ShieldBubble&&Part->IsVisible()&&!Part->bHiddenInGame&&Part->GetStaticMesh())
        {
            VehicleCapture->ShowOnlyComponent(Part);Bounds+=Part->GetStaticMesh()->GetBoundingBox().TransformBy(Part->GetComponentTransform());
        }
        if(Bounds.IsValid)
        {
            const FVector Aim=Bounds.GetCenter();
            const FVector Direction=Car->GetActorQuat().RotateVector(FVector(1.2,-1,.7).GetSafeNormal());
            const FQuat Rotation=(-Direction).Rotation().Quaternion();
            const FVector Right=Rotation.GetAxisY(),Up=Rotation.GetAxisZ();
            float Fit=0;
            for(const auto& Component:VehicleCapture->ShowOnlyComponents)
            {
                const auto* Part=Cast<UStaticMeshComponent>(Component.Get());if(!Part)continue;
                const FBox Local=Part->GetStaticMesh()->GetBoundingBox();
                for(int32 I=0;I<8;++I)
                {
                    const FVector Corner((I&1)?Local.Max.X:Local.Min.X,(I&2)?Local.Max.Y:Local.Min.Y,(I&4)?Local.Max.Z:Local.Min.Z);
                    const FVector P=Part->GetComponentTransform().TransformPosition(Corner)-Aim;
                    Fit=FMath::Max(Fit,float(FVector::DotProduct(P,Direction)+FMath::Max(FMath::Abs(FVector::DotProduct(P,Right)),FMath::Abs(FVector::DotProduct(P,Up)))/FMath::Tan(FMath::DegreesToRadians(17.f))));
                }
            }
            const FVector Eye=Aim+Direction*Fit*1.04f;
            VehicleCapture->SetWorldLocationAndRotation(Eye,(Aim-Eye).Rotation());VehicleCapture->CaptureScene();
        }
    }
}
