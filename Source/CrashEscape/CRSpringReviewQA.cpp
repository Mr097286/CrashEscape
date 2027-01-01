#include "CRCombatAbilities.h"
#include "Components/BoxComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "UnrealClient.h"

void CRSpringReviewQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRSpringReviewQA")))return;
    UWorld* W=PC->GetWorld();const float Now=W->GetTimeSeconds();if(Now<5)return;
    static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRCombatEffect> Trap;static TWeakObjectPtr<ACameraActor> Camera;
    static int Case=0,Frame=0,Shot=0;static float At=0;static bool Started=false,Triggered=false;
    auto Fail=[&](const TCHAR* Message){UE_LOG(LogTemp,Error,TEXT("CR_SPRING_REVIEW_FAILED %s"),Message);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    if(auto* State=W->GetGameState<ACRGameState>()){State->StartTime=Now;State->EndTime=Now+500;}
    if(!Camera.IsValid())
    {
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
        if(D->Vehicle)D->ExitVehicle(false);D->ProtectedUntil=Now+100;D->SetActorLocation(FVector(-5000,-5000,150));
        Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(65);PC->SetViewTarget(Camera.Get());
    }
    if(!Car.IsValid())
    {
        const FVector Origin(-3500,1000,2);FActorSpawnParameters SP;SP.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(Origin+FVector(Case==0?0:Case==2?650:-650,Case==1?205:0,160),FRotator::ZeroRotator,SP);Car->Configure(ECRVehicleKind::Muscle);Car->ParkOnGround();
        const FTransform Pose(Origin);Trap=W->SpawnActorDeferred<ACRCombatEffect>(ACRCombatEffect::StaticClass(),Pose);Trap->Kind=ECRPickupKind::SpringTrap;Trap->BornAt=Now+.3f;Trap->FinishSpawning(Pose);
        At=Now;Frame=0;Started=false;Triggered=false;
    }
    const FVector Aim=Car->GetActorLocation()+FVector(120,0,40),Offset(-1050,-1300,600);
    Camera->SetActorLocationAndRotation(Aim+Offset,(-Offset).Rotation());
    if(!Started&&Now-At>.6f)
    {
        Started=true;Car->bCoasting=true;Car->Collision->SetEnableGravity(true);Car->Collision->WakeAllRigidBodies();Car->Collision->SetPhysicsLinearVelocity(FVector(Case==0?160:Case==2?-1800:1800,0,0));
    }
    if(Frame%3==0)
    {
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/WavesSpring-2026-10-15/spring"),FString::Printf(TEXT("frame-%04d.png"),Shot++)),false,false);
    }
    ++Frame;
    if(Trap.IsValid()&&Trap->TriggeredAt>=0)Triggered=true;
    if(Now-At>4.2f)
    {
        if(!Triggered){Fail(TEXT("trap missed"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_SPRING_REVIEW case=%d up=%.3f"),Case,Car->GetActorUpVector().Z);
        Car->Destroy();Car.Reset();if(Trap.IsValid())Trap->Destroy();Trap.Reset();
        if(++Case>=3){UE_LOG(LogTemp,Display,TEXT("CR_SPRING_REVIEW_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}
    }
#endif
}
