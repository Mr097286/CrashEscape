#include "CRGame.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "UnrealClient.h"
#include "ShaderCompiler.h"
#include "Misc/Paths.h"
void CRDriveRefinementVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRDriveRefinementVisuals")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Wing,Tow;static TWeakObjectPtr<ACameraActor> View;
    const float Now=W->GetTimeSeconds();
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),true,false);};
    auto Frame=[&](ACRVehicle* C){const FVector F=C->GetActorLocation()+FVector(0,0,50),O(650,-850,330);View->SetActorLocationAndRotation(F+O,(-O).Rotation());};
    if(Stage==0&&Now>6)
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if(D->Vehicle)D->ExitVehicle(false);
        Wing=W->SpawnActor<ACRVehicle>(FVector(-2300,-800,100),FRotator::ZeroRotator,P);Wing->Configure(ECRVehicleKind::Wing);Wing->ParkOnGround();
        Tow=W->SpawnActor<ACRVehicle>(FVector(-2300,800,100),FRotator::ZeroRotator,P);Tow->Configure(ECRVehicleKind::Magnet);Tow->ParkOnGround();
        D->SetActorLocation(Wing->GetActorLocation()+FVector(0,-280,60));check(D->Enter(Wing.Get()));
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(55);View->GetCameraComponent()->SetConstraintAspectRatio(false);Frame(Wing.Get());PC->SetViewTarget(View.Get());
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>1){Shot(TEXT("refinement-wing-clean.png"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.4f){Frame(Tow.Get());Stage=3;At=Now;}
    if(Stage==3&&Now-At>.5f){Shot(TEXT("refinement-tow-clean.png"));Stage=4;At=Now;}
    if(Stage==4&&Now-At>.4f){Frame(Wing.Get());Stage=5;At=Now;}
    if(Stage==5&&Now-At>.4f)
    {
        Wing->Damage(25,Wing->GetActorTransform().TransformPosition(FVector(175,-70,65)));
        Wing->Damage(16,Wing->GetActorTransform().TransformPosition(FVector(-80,-100,65)));
        Stage=6;At=Now;
    }
    if(Stage==6&&Now-At>.18f)
    {
        int N=0;for(TActorIterator<AStaticMeshActor> It(W);It;++It)if(It->ActorHasTag(TEXT("CR_InternalScrap")))
        {++N;check(It->GetStaticMeshComponent()->IsSimulatingPhysics());check(It->GetStaticMeshComponent()->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Ignore);}
        check(N>=3&&N<=48);check(Wing->MissingMechanicalWheels()==0);
        UE_LOG(LogTemp,Display,TEXT("REFINEMENT_SCRAP particles=%d wheel_count=4 health=%.1f"),N,Wing->Health);
        Shot(TEXT("refinement-impact-scrap.png"));Stage=7;At=Now;
    }
    if(Stage==7&&Now-At>1){Shot(TEXT("refinement-wing-damage.png"));Stage=8;At=Now;}
    if(Stage==8&&Now-At>5)
    {
        int N=0;for(TActorIterator<AStaticMeshActor> It(W);It;++It)N+=It->ActorHasTag(TEXT("CR_InternalScrap"));check(N==0);
        Wing->RepairAtGarage();check(Wing->Dents.IsEmpty());UE_LOG(LogTemp,Display,TEXT("CR_DRIVE_REFINEMENT_VISUALS_OK cleaned wheel shells, moderate dents, visible nonblocking scrap, debris expires"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=9;
    }
    if(Now>40){UE_LOG(LogTemp,Error,TEXT("CR_DRIVE_REFINEMENT_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
