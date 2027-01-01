#include "CRGame.h"
#include "CRPickups.h"
#include "CRWindingTrack.h"
#include "AIController.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "GameFramework/HUD.h"
#include "UnrealClient.h"

void CRChosenWavesQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRChosenWavesQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    const float Now=W->GetTimeSeconds();
    static int Stage=0,Frame=0,Shot=0;static float At=0,BaseZ=0,Peak=0;static bool Disabled=false;
    static TWeakObjectPtr<ACRVehicle> Car,Target;static TWeakObjectPtr<ACameraActor> Camera;
    const bool Road=FParse::Param(FCommandLine::Get(),TEXT("CRWaveRoad"));
    auto Fail=[&](const TCHAR* S){UE_LOG(LogTemp,Error,TEXT("CR_CHOSEN_WAVES_FAILED %s"),S);FPlatformMisc::RequestExitWithStatus(false,1);};
    if(Stage==0&&Now>5)
    {
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
        if(auto* S=W->GetGameState<ACRGameState>()){S->StartTime=Now-3;S->EndTime=Now+500;}
        if(D->Vehicle)D->ExitVehicle(false);D->ProtectedUntil=Now+500;
        auto* Observer=W->SpawnActor<ACRDriver>(FVector(-12000,-12000,200),FRotator::ZeroRotator);
        W->SpawnActor<AAIController>()->Possess(Observer);Observer->SetActorTickEnabled(false);Observer->SetActorHiddenInGame(true);Observer->SetActorEnableCollision(false);Observer->ProtectedUntil=Now+500;
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const FVector Origin=Road?ACRWindingTrack::CircuitPoint(.13f)+FVector(0,0,250):FVector(-3800,1800,160);
        const FVector AlongRoad=(ACRWindingTrack::CircuitPoint(.131f)-ACRWindingTrack::CircuitPoint(.129f)).GetSafeNormal2D();
        Car=W->SpawnActor<ACRVehicle>(Origin,FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        Target=W->SpawnActor<ACRVehicle>(Origin+(Road?AlongRoad*650: FVector(650,180,0)),FRotator(0,140,0),P);Target->Configure(ECRVehicleKind::Jumper);Target->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-270,0));if(!D->Enter(Car.Get())){Fail(TEXT("enter"));return;}
        Camera=W->SpawnActor<ACameraActor>();const FVector Offset(-1400,-1650,1450);Camera->GetCameraComponent()->SetFieldOfView(61);
        Camera->SetActorLocationAndRotation(Car->GetActorLocation()+FVector(200,0,0)+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());
        if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
        D->HeldAbility=ECRPickupKind::EMP;D->SecondaryAbility=ECRPickupKind::Shockwave;
        Stage=1;At=Now;
    }
    if(Stage==0)return;
    if(Frame%2==0)FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/SelectedWaves-2026-10-15"),Road?TEXT("road"):TEXT("arena"),FString::Printf(TEXT("frame-%04d.png"),Shot++)),false,false);++Frame;
    const float Age=Now-At;
    if(Stage==1&&Age>.8f)
    {
        D->AbilityReady=0;D->UseAbilitySlot(0,FVector::ZeroVector);
        if(D->HeldAbility!=ECRPickupKind::None){Fail(TEXT("EMP activation"));return;}Stage=2;At=Now;
    }
    if(Stage==2)
    {
        Disabled|=Target->IsEngineDisabled();
        if(Age>3.1f)
        {
            if(!Disabled||Target->IsEngineDisabled()||Car->IsEngineDisabled()){Fail(TEXT("EMP shutdown/recovery"));return;}
            BaseZ=Target->GetActorLocation().Z;D->AbilityReady=0;D->UseAbilitySlot(1,FVector::ZeroVector);
            if(D->SecondaryAbility!=ECRPickupKind::None){Fail(TEXT("gravity activation"));return;}Stage=3;At=Now;
        }
    }
    if(Stage==3)
    {
        Peak=FMath::Max(Peak,float(Target->GetActorLocation().Z-BaseZ));
        if(Age>3.3f)
        {
            if(Peak<80||FMath::Abs(Target->GetActorLocation().Z-BaseZ)>100){Fail(TEXT("gravity flight/landing"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_CHOSEN_WAVES_PHYSICS_OK EMP_recovered=true gravity_peak_cm=%.1f landing_delta_cm=%.1f"),Peak,Target->GetActorLocation().Z-BaseZ);
            const FVector Center=Car->GetActorLocation()+FVector(-400,-250,100);
            for(int K=0;K<2;++K){auto* Orb=W->SpawnActor<ACRPowerup>(Center+FVector(0,K*170,0),FRotator::ZeroRotator);Orb->Kind=K?ECRPickupKind::Shockwave:ECRPickupKind::EMP;Orb->RefreshPickup();Orb->SetActorScale3D(FVector(1.5));}
            Camera->SetActorLocationAndRotation(Center+FVector(-430,85,50),FVector(430,0,-30).Rotation());Camera->GetCameraComponent()->SetFieldOfView(49);Stage=4;At=Now;
        }
    }
    if(Stage==4&&Now-At>1.2f){UE_LOG(LogTemp,Display,TEXT("CR_CHOSEN_WAVES_QA_OK"));Stage=5;FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>30&&Stage!=5)Fail(TEXT("timeout"));
#endif
}
