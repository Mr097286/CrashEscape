#include "CRGame.h"
#include "CRDestructibleProp.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "UnrealClient.h"

void CRRoofRubberQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRRoofRubberQA")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();if(Now<5)return;
    auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRDestructibleProp> Fence;static TWeakObjectPtr<ACameraActor> Cam;
    static int Case=0,Frame=0,Shot=0;static float At=0;static bool Started=false;
    if(auto* S=W->GetGameState<ACRGameState>()){S->StartTime=Now;S->EndTime=Now+500;}
    if(!Cam.IsValid())
    {
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
        if(D->Vehicle)D->ExitVehicle(false);D->ProtectedUntil=Now+500;D->SetActorLocation(FVector(-5000,-5000,150));
        Cam=W->SpawnActor<ACameraActor>();Cam->GetCameraComponent()->SetFieldOfView(60);PC->SetViewTarget(Cam.Get());
        float Best=FLT_MAX;
        for(TActorIterator<ACRDestructibleProp> I(W);I;++I)if(I->bArenaRubberFence)
        {
            const float Dist=FVector::DistSquared2D(I->GetActorLocation(),FVector(2760,8660,0));if(Dist<Best){Fence=*I;Best=Dist;}
        }
        if(!Fence.IsValid()){UE_LOG(LogTemp,Error,TEXT("CR_ROOF_RUBBER_QA no installed fence"));FPlatformMisc::RequestExitWithStatus(false,1);return;}
        UE_LOG(LogTemp,Display,TEXT("CR_ROOF_RUBBER_QA fence=%s tyres=%d"),*Fence->GetName(),Fence->RubberTyres->GetInstanceCount());
    }
    if(!Car.IsValid())
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        FVector Out=Fence->GetActorRightVector();if(FVector::DotProduct(Out,Fence->GetActorLocation())<0)Out=-Out;
        FVector Origin=Case==0?Fence->GetActorLocation()-Out*1500+FVector(0,0,180):FVector(-3500,-2300,Case==1?700:220);
        Car=W->SpawnActor<ACRVehicle>(Origin,Case==0?Out.Rotation():Case==1?FRotator(12,0,155):FRotator(0,0,180),P);Car->Configure(ECRVehicleKind::Muscle);
        if(Case==0)Car->ParkOnGround();else{Car->bCoasting=true;Car->SpringFlightUntil=Now+3;Car->Collision->SetPhysicsLinearVelocity(FVector(1400,0,-120));Car->Collision->SetPhysicsAngularVelocityInRadians(Case==1?FVector(-1.1,.35,.15):FVector::ZeroVector);}
        At=Now;Frame=0;Started=false;
    }
    if(Case==0)
    {
        FVector Out=Fence->GetActorRightVector();if(FVector::DotProduct(Out,Fence->GetActorLocation())<0)Out=-Out;
        const FVector Aim=Fence->GetActorLocation()+FVector(0,0,65),Offset=-Out*950+Fence->GetActorForwardVector()*750+FVector(0,0,450);
        Cam->SetActorLocationAndRotation(Aim+Offset,(-Offset).Rotation());
        if(!Started&&Now-At>1.6f)
        {Started=true;Car->bCoasting=true;Car->Collision->SetEnableGravity(true);Car->Collision->WakeAllRigidBodies();Car->Collision->SetPhysicsLinearVelocity(Out*1800);}
        if(Frame==45)FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/TEXT("QA/RoofRubber-2026-10-15/fence04-in-game.png"),false,false);
    }
    else
    {
        const FVector Aim=Car->GetActorLocation()+FVector(100,0,20),Offset(-900,-1000,450);Cam->SetActorLocationAndRotation(Aim+Offset,(-Offset).Rotation());
    }
    if(Frame%3==0&&Frame!=45)FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/RoofRubber-2026-10-15/review"),FString::Printf(TEXT("frame-%04d.png"),Shot++)),false,false);
    ++Frame;
    if(Now-At>8)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_ROOF_RUBBER_QA case=%d up=%.2f health=%.1f"),Case,Car->GetActorUpVector().Z,Car->Health);
        if(Case==0&&Fence->DamageStage<3){UE_LOG(LogTemp,Error,TEXT("CR_ROOF_RUBBER_QA fence did not break"));FPlatformMisc::RequestExitWithStatus(false,1);return;}
        Car->Destroy();Car.Reset();
        if(++Case>=3){UE_LOG(LogTemp,Display,TEXT("CR_ROOF_RUBBER_QA_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}
    }
#endif
}
