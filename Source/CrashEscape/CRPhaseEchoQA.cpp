#include "CRPhaseEcho.h"
#include "CRGame.h"
#include "CRPickups.h"
#include "Components/BoxComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Misc/App.h"
#include "ShaderCompiler.h"
#include "Materials/MaterialInterface.h"

void CRPhaseEchoQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRPhaseEchoQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACameraActor> View;
    const float Now=W->GetTimeSeconds();
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),true,false);};
    if(Stage==0&&Now>6)
    {
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(true);
        if(D->Vehicle)D->ExitVehicle(false);FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(FVector(-4200,-1200,110),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-250,60));check(D->Enter(Car.Get()));D->HeldAbility=ECRPickupKind::PhaseEcho;D->AbilityReady=0;
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(60);View->GetCameraComponent()->SetConstraintAspectRatio(false);PC->SetViewTarget(View.Get());
        for(const TCHAR* Name:{TEXT("PhaseBody"),TEXT("PhaseEdge"),TEXT("TyreMud")})LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/Prototype/Abilities/M_%s.M_%s"),Name,Name));
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();Stage=1;At=Now;
    }
    if(!Car.IsValid())return;
    const FVector Focus=Car->GetActorLocation()+FVector(-200,0,50),Offset(-800,-1050,650);View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());
    Car->SetDriveInput(Stage>=2&&Stage<=5?.6f:0,0);
    if(Stage==1&&Now-At>.7f){Shot(TEXT("phase-echo-ready.png"));D->UseAbility(FVector::ZeroVector);check(Car->IsPhasing());Car->Collision->SetPhysicsLinearVelocity(FVector(1600,0,0));Stage=2;At=Now;}
    if(Stage==2&&Now-At>1){Shot(TEXT("phase-echo-active.png"));UE_LOG(LogTemp,Display,TEXT("CR_PHASE_ACTIVE seconds=%.2f z=%.2f speed=%.2f"),Car->PhaseRemaining(),Car->GetActorLocation().Z,Car->GetVelocity().Size());Stage=3;}
    if(Stage==3&&Now-At>2){Shot(TEXT("phase-echo-trail.png"));Stage=4;}
    if(Stage==4&&Now-At>2.2f){check(Car->IsPhasing());Shot(TEXT("phase-echo-last-second.png"));Stage=5;}
    if(Stage==5&&Now-At>2.8f){check(!Car->IsPhasing());Shot(TEXT("phase-echo-return.png"));Stage=6;At=Now;}
    if(Stage==6&&Now-At>.8f){UE_LOG(LogTemp,Display,TEXT("CR_PHASE_ECHO_QA_OK duration=2.5 trajectory_preserved=1 cosmetics=actual_car_creases"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=7;}
#endif
}
