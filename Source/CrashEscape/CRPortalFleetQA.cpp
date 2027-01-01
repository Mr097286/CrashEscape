#include "CRChaosAbilities.h"
#include "CRBowl.h"
#include "CRPickups.h"
#include "Components/BoxComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"

// Real-map, rendered integration check. Invoked only by an explicit QA flag.
void CRPortalFleetQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    const bool bPullQA=FParse::Param(FCommandLine::Get(),TEXT("CRPortalPullQA"));
    if(!bPullQA&&!FParse::Param(FCommandLine::Get(),TEXT("CRPortalFleetQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0,Batch=0;static float At=0;static FVector Ground;
    static TArray<TWeakObjectPtr<ACRVehicle>> Cars;
    static TWeakObjectPtr<ACRRoadTrap> Portal;static TWeakObjectPtr<ACameraActor> Camera;
    static FString Report,Out;static bool bCaptureShot=false,bExitShot=false;
    const float Now=W->GetTimeSeconds();
    auto Finish=[&](bool Pass,const FString& Why){Report+=FString::Printf(TEXT("RESULT %s: %s\n"),Pass?TEXT("PASS"):TEXT("FAIL"),*Why);FFileHelper::SaveStringToFile(Report,*FPaths::Combine(Out,TEXT("runtime.txt")));UE_LOG(LogTemp,Display,TEXT("CR_PORTAL_FLEET_%s %s"),Pass?TEXT("PASSED"):TEXT("FAILED"),*Why);Stage=99;FPlatformMisc::RequestExitWithStatus(false,Pass?0:1);};
    auto Check=[&](bool Pass,const FString& Why){if(!Pass)Finish(false,Why);return Pass;};
    auto Focus=[&](FVector Target,FVector Offset){if(!Camera.IsValid())Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(58);Camera->SetActorLocationAndRotation(Target+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(Out,Name),false,false);};
    if(Stage==0&&Now>5)
    {
        Out=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("PortalFleetQA"));FParse::Value(FCommandLine::Get(),TEXT("CRPortalFleetOut="),Out);IFileManager::Get().MakeDirectory(*Out,true);
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
        auto* S=W->GetGameState<ACRGameState>();S->StartTime=Now;S->EndTime=Now+180;
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        if(D->Vehicle)D->ExitVehicle(false);D->SetActorLocation(FVector(-6000,3000,140));
        FHitResult H;W->LineTraceSingleByObjectType(H,FVector(-3800,1800,1200),FVector(-3800,1800,-1200),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());
        if(!Check(H.bBlockingHit,TEXT("Arena ground found")))return;Ground=H.ImpactPoint;
        for(TActorIterator<ACRVehicle> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Ground)<2000)It->Destroy();
        for(TActorIterator<ACRPowerup> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Ground)<1500)It->SetActorHiddenInGame(true);
        Portal=W->SpawnActor<ACRRoadTrap>(Ground+FVector(0,0,3),FRotator::ZeroRotator);Portal->BornAt=Now;
        Stage=1;
    }
    if(Stage==1)
    {
        static const ECRVehicleKind Kinds[]={ECRVehicleKind::Muscle,ECRVehicleKind::Vector,ECRVehicleKind::Barracuda,ECRVehicleKind::Rocket,ECRVehicleKind::Trap,ECRVehicleKind::Armored};
        FActorSpawnParameters SP;SP.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        for(int I=0;I<2;++I){auto* C=W->SpawnActor<ACRVehicle>(Ground+FVector(I?(bPullQA?620:680):-(bPullQA?620:680),0,140),FRotator(0,I?180:0,0),SP);C->Configure(Kinds[Batch*2+I]);C->ParkOnGround();C->bCoasting=!bPullQA;Cars.Add(C);}
        Focus(Ground+FVector(0,0,60),FVector(-1000,-1200,900));if(bPullQA&&Batch==0)Shot(TEXT("00-nearby-cars.png"));At=Now;Stage=2;
    }
    if(Stage==2&&Now-At>.55f)
    {
        if(!bPullQA)for(int I=Batch*2;I<Batch*2+2;++I){Cars[I]->Collision->SetPhysicsLinearVelocity(Cars[I]->GetActorForwardVector()*1300);Cars[I]->Collision->WakeAllRigidBodies();}
        At=Now;Stage=3;
    }
    if(Stage==3)
    {
        auto* A=Cars[Batch*2].Get();auto* B=Cars[Batch*2+1].Get();
        if(!bCaptureShot&&A->IsTeleporting()&&B->IsTeleporting()&&Now-A->PortalState.Started>.12f){Shot(TEXT("01-two-cars-enter.png"));bCaptureShot=true;}
        if(A->PortalState.Completed&&B->PortalState.Completed)
        {
            if(!Check(Portal.IsValid()&&!Portal->IsActorBeingDestroyed(),TEXT("Portal persisted after two cars")))return;
            for(auto* C:{A,B}){
                if(!Check(C->Collision->IsSimulatingPhysics(),TEXT("Vehicle physics resumes after transit")))return;
                for(auto Other:Cars)if(Other.Get()!=C&&(Other->IsTeleporting()||Other->PortalState.Completed))
                    if(!Check(FVector::Dist2D(C->PortalState.Destination,Other->PortalState.Destination)>=1800,TEXT("Separate random exit positions")))return;
                Report+=FString::Printf(TEXT("CAPTURE batch=%d kind=%d destination=%s outside=%.1f\n"),Batch,int(C->Kind),*C->PortalState.Destination.ToString(),ACRBowl::BoundaryDistance(C->PortalState.Destination));
            }
            Focus(A->GetActorLocation(),FVector(-1000,-1200,450));At=Now;Stage=4;
        }
        else if(Now-At>(bPullQA?5.f:3.f))Finish(false,FString::Printf(TEXT("Portal capture timed out batch %d A=%d B=%d ground=%d/%d"),Batch,int(A->IsTeleporting()),int(B->IsTeleporting()),A->GroundedWheels,B->GroundedWheels));
    }
    if(Stage==4)
    {
        auto* C=Cars[Batch*2].Get();Focus(C->GetActorLocation(),FVector(-1000,-1200,450));
        if(!bExitShot&&Now-At>.12f){Shot(TEXT("02-random-fall.png"));bExitShot=true;}
        if(Now-At>2.8f){++Batch;if(Batch<3)Stage=1;else {At=Now;Stage=5;}}
    }
    if(Stage==5&&Now-At>1)
    {
        int Outside=0;
        for(auto C:Cars){
            Report+=FString::Printf(TEXT("LANDED kind=%d grounded=%d up=%.3f hp=%.1f position=%s\n"),int(C->Kind),C->GroundedWheels,C->GetActorUpVector().Z,C->Health,*C->GetActorLocation().ToString());
            if(!Check(C->GroundedWheels>0&&C->GetActorUpVector().Z>.65f&&C->Health>0,TEXT("All cars land upright on the actual map")))return;
            if(ACRBowl::BoundaryDistance(C->PortalState.Destination)>350)++Outside;
        }
        if(!Check(Outside>0,TEXT("At least one exit lies outside the arena")))return;
        Focus(Cars.Last()->GetActorLocation(),FVector(-900,-1100,600));Shot(TEXT("03-landed.png"));At=Now;Stage=6;
    }
    if(Stage==6&&Now-At>.5f)Finish(true,FString::Printf(TEXT("%d cars %s one persistent portal, separate destinations and safe landings"),Cars.Num(),bPullQA?TEXT("pulled into"):TEXT("drove into")));
#endif
}


