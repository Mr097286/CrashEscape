#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "CRCharacters.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "TimerManager.h"

void ACRController::StartArmoredTest()
{
    if(!bMenuMap||ActorHasTag(TEXT("CR_Loading")))return;
    Tags.Add(TEXT("CR_Loading"));CRCharacters::SaveSelection(SelectedCharacter);
    UGameplayStatics::OpenLevel(this,TEXT("/Game/Maps/CrashBowl"),true,TEXT("Bots=0?Match=1?TricycleTest=1?ArmoredTest=1"));
}
void ACRController::StartTricycleTest()
{
    if(!bMenuMap||ActorHasTag(TEXT("CR_Loading")))return;
    Tags.Add(TEXT("CR_Loading"));CRCharacters::SaveSelection(SelectedCharacter);
    UGameplayStatics::OpenLevel(this,TEXT("/Game/Maps/CrashBowl"),true,TEXT("Bots=0?Match=1?TricycleTest=1"));
}
void ACRController::TricycleTestTick()
{
#if !UE_BUILD_SHIPPING
    if(bMenuMap&&FParse::Param(FCommandLine::Get(),TEXT("CRArmoredGarageQA")))
    {
        static int Stage=0;const float Now=GetWorld()->GetTimeSeconds();
        if(Stage==0&&Now>2&&CharacterPreview){bGarageArmored=true;CharacterPreview->ShowArmored();Stage=1;}
        if(Stage==1&&Now>9){FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/TEXT("Previews/armored-garage.png"),true,false);Stage=2;}
        if(Stage==2&&Now>10){Stage=3;StartArmoredTest();}
    }
    if(bMenuMap&&FParse::Param(FCommandLine::Get(),TEXT("CRTrikeGarageQA")))
    {
        static int Stage=0;const float Now=GetWorld()->GetTimeSeconds();
        if(Stage==0&&Now>2&&CharacterPreview){CharacterPreview->ShowTricycle(true);Stage=1;}
        if(Stage==1&&Now>9){FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/TEXT("Previews/tricycle-garage.png"),true,false);Stage=2;}
        if(Stage==2&&Now>10){Stage=3;StartTricycleTest();}
    }
#endif
    const bool Armored=GetWorld()->URL.HasOption(TEXT("ArmoredTest"));
    const bool KlinQA=FParse::Param(FCommandLine::Get(),TEXT("CRKlinVisualQA"));
    if(!HasAuthority()||bMenuMap||!GetWorld()->URL.HasOption(TEXT("TricycleTest")))return;
    auto* D=Cast<ACRDriver>(GetPawn());if(!D)return;
    if(!ActorHasTag(TEXT("CR_TrikeStarted")))
    {
        // Use the dedicated authored parking place; never convert an existing car.
        ACRVehicle* Car=nullptr;
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
            if(It->Kind==(Armored?ECRVehicleKind::Armored:KlinQA?ECRVehicleKind::Klin:ECRVehicleKind::Tricycle)&&It->IsAvailable()){Car=*It;break;}
        if(!Car)return;
        D->SetActorLocation(Car->GetActorLocation()+Car->GetActorRightVector()*220+FVector(0,0,40),false,nullptr,ETeleportType::TeleportPhysics);
        if(D->Enter(Car)){Tags.Add(TEXT("CR_TrikeStarted"));UE_LOG(LogTemp,Display,TEXT("CR_TRIKE_TEST_ENTERED"));}
    }
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRWheelDetachQA"))&&D->Vehicle)
    {
        const float Now=GetWorld()->GetTimeSeconds();static int Shot=0;static TWeakObjectPtr<ACameraActor> Camera;
        auto* C=D->Vehicle.Get();
        if(!Camera.IsValid())
        {
            Camera=GetWorld()->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(45);
            C->SetActorTickEnabled(false);C->Collision->SetSimulatePhysics(false);
        }
        if(Now<7+Shot*2)return;
        if(Shot>=8){UE_LOG(LogTemp,Display,TEXT("CR_PARTS_VISUAL_QA_OK"));FPlatformMisc::RequestExitWithStatus(false,0);return;}
        const auto* Model=CRMovingFleet::Find(C->Kind);
        if(Shot>=4)
        {
            uint32 Mask=0;
            for(int I=0;I<Model->Count;++I)if(Model->Parts[I].Type==2&&(Shot>=6||Model->Parts[I].Offset.X>0))Mask|=1u<<I;
            C->BreakMechanicalParts(Mask,FVector::ZeroVector);
            if(Shot==6){C->Damage(C->MaxHealth()*.65f,C->GetActorTransform().TransformPosition(FVector(100,40,-25)));}
        }
        C->FrontSteerAngle=Shot%2?38.f:-38.f;C->AnimateMechanicalParts(0);C->UpdateWheelJoints();
        const FVector LocalOffset(Shot>=6?-490:490,Shot%2?480:-480,250);
        const FVector Offset=C->GetActorRotation().RotateVector(LocalOffset)*(KlinQA?1.45f:1.55f);
        const FVector Focus=C->GetActorLocation()+FVector(0,0,-25);
        Camera->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());SetViewTarget(Camera.Get());
        const FString Filename=FPaths::ProjectDir()/FString::Printf(TEXT("Previews/%s-parts-%d.png"),Armored?TEXT("armored"):KlinQA?TEXT("klin"):TEXT("tricycle"),Shot);
        FTimerHandle CaptureTimer;GetWorldTimerManager().SetTimer(CaptureTimer,[Filename](){FScreenshotRequest::RequestScreenshot(Filename,false,false);},.4f,false);
        UE_LOG(LogTemp,Display,TEXT("PARTS_SHOT %d detached=%u"),Shot,C->DetachedMechanical);++Shot;return;
    }
    if((FParse::Param(FCommandLine::Get(),TEXT("CRArmoredVisualQA"))||FParse::Param(FCommandLine::Get(),TEXT("CRArmoredGarageQA"))||KlinQA||FParse::Param(FCommandLine::Get(),TEXT("CRTrikeVisualQA"))||FParse::Param(FCommandLine::Get(),TEXT("CRTrikeGarageQA")))&&D->Vehicle)
    {
        const float Now=GetWorld()->GetTimeSeconds();static int Stage=0;static TWeakObjectPtr<ACameraActor> View;
        if(!View.IsValid()){View=GetWorld()->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(48);View->GetCameraComponent()->SetConstraintAspectRatio(false);}
        if(FParse::Param(FCommandLine::Get(),TEXT("CRCompactDamageQA"))&&!D->Vehicle->ActorHasTag(TEXT("DamagePreview")))
        {
            auto* C=D->Vehicle.Get();C->Tags.Add(TEXT("DamagePreview"));
            C->Damage(C->MaxHealth()*.30f,C->GetActorTransform().TransformPosition(FVector(95,-45,0)));
            C->Damage(C->MaxHealth()*.30f,C->GetActorTransform().TransformPosition(FVector(-70,-40,15)));
        }
        const bool BoostQA=FParse::Param(FCommandLine::Get(),TEXT("CRTrikeBoostQA"));
        if(BoostQA)D->BoostUntil=D->Time()+1.f;
        D->Vehicle->FrontSteerAngle=Stage<2?38.f:-38.f;D->Vehicle->AnimateMechanicalParts(0);
        const FVector Offset=BoostQA?D->Vehicle->GetActorRotation().RotateVector(FVector(-640,Stage<2?-460:460,260)):(Stage<2?FVector(420,-430,270):FVector(-440,390,230));
        const FVector Focus=D->Vehicle->GetActorLocation()+FVector(0,0,-20);
        View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());SetViewTarget(View.Get());
        if(Stage==0&&Now>7){FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/(Armored?TEXT("Previews/armored-front.png"):KlinQA?TEXT("Previews/klin-front.png"):(BoostQA?TEXT("Previews/tricycle-boost-left.png"):TEXT("Previews/tricycle-front.png"))),false,false);Stage=1;}
        if(Stage==1&&Now>8)Stage=2;
        if(Stage==2&&Now>10){FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/(Armored?TEXT("Previews/armored-rear.png"):KlinQA?TEXT("Previews/klin-rear.png"):(BoostQA?TEXT("Previews/tricycle-boost-right.png"):TEXT("Previews/tricycle-rear.png"))),false,false);Stage=3;}
        if(Stage==3&&Now>12){UE_LOG(LogTemp,Display,TEXT("CR_TRIKE_VISUAL_QA_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}
    }
#endif
}



