#include "CRGame.h"
#include "CRCombatAbilities.h"
#include "CREMPWave.h"
#include "Components/BoxComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "UnrealClient.h"

void CRPolish15QA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    extern void CRChosenWavesQA(ACRController*);CRChosenWavesQA(PC);
    extern void CRHitsBotsQA(ACRController*);CRHitsBotsQA(PC);
    extern void CRSpringReviewQA(ACRController*);CRSpringReviewQA(PC);
    extern void CRRoofRubberQA(ACRController*);CRRoofRubberQA(PC);
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRPolish15QA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0,Shot=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Car,Target;
    const float Now=W->GetTimeSeconds();
    auto Fail=[&](const TCHAR* S){UE_LOG(LogTemp,Error,TEXT("CR_POLISH15_FAILED %s"),S);FPlatformMisc::RequestExitWithStatus(false,1);};
    if(Stage==0&&Now>5)
    {
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
        if(auto* State=W->GetGameState<ACRGameState>()){State->StartTime=Now;State->EndTime=Now+200;}
        if(D->Vehicle)D->ExitVehicle(false);
        Car=W->SpawnActor<ACRVehicle>(FVector(-3800,1800,160),FRotator::ZeroRotator);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        Target=W->SpawnActor<ACRVehicle>(FVector(-3050,1900,160),FRotator::ZeroRotator);Target->Configure(ECRVehicleKind::Jumper);Target->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,0));if(!D->Enter(Car.Get())){Fail(TEXT("enter"));return;}
        auto* Camera=W->SpawnActor<ACameraActor>();const bool Chase=FParse::Param(FCommandLine::Get(),TEXT("CRWaveChase"));const FVector Offset=Chase?FVector(-800,0,360):FVector(-1500,-1750,1200);Camera->GetCameraComponent()->SetFieldOfView(Chase?80:58);
        Camera->SetActorLocationAndRotation(Car->GetActorLocation()+FVector(180,0,0)+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera);
        Stage=1;At=Now;
    }
    if((Stage==1||Stage==3)&&Now-At>2.7f)
    {
        D->HeldAbility=Stage==1?ECRPickupKind::EMP:ECRPickupKind::Shockwave;D->AbilityReady=0;D->UseAbilitySlot(0,FVector::ZeroVector);
        if(D->HeldAbility!=ECRPickupKind::None){Fail(TEXT("activation"));return;}++Stage;At=Now;Shot=0;
    }
    if(Stage==2||Stage==4)
    {
        const float Age=Now-At;const float Times[]={.07f,.16f,.26f,.38f,.6f};
        if(Shot<5&&Age>=Times[Shot])
        {
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),FParse::Param(FCommandLine::Get(),TEXT("CRWaveChase"))?TEXT("QA/WavesSpring-2026-10-15/chase"):TEXT("QA/WavesSpring-2026-10-15/overview"),FString::Printf(TEXT("%s-%02d.png"),Stage==2?TEXT("emp"):TEXT("gravity"),Shot)),false,false);++Shot;
        }
        if(Stage==2&&Age>.85f){if(!Target->IsEngineDisabled()||Car->IsEngineDisabled()){Fail(TEXT("EMP target"));return;}Stage=3;At=Now;}
        if(Stage==4&&Age>1.2f){UE_LOG(LogTemp,Display,TEXT("CR_POLISH15_VISUAL_OK EMP_and_gravity_activated"));Stage=5;FPlatformMisc::RequestExitWithStatus(false,0);}
    }
    if(Now>25&&Stage!=5)Fail(TEXT("timeout"));
#endif
}
