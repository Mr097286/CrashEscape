#include "CRGame.h"
#include "CRPickups.h"
#include "CRAbilityIconGeometry.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "ShaderCompiler.h"

void CRImpactOrbVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRImpactOrbVisuals")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    const float Now=W->GetTimeSeconds();static int32 Stage=0;static float At=0;
    static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACameraActor> View;
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),true,false);};
    if(Stage==0&&Now>7)
    {
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(true);
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if(D->Vehicle)D->ExitVehicle(false);
        Car=W->SpawnActor<ACRVehicle>(FVector(-2300,-800,100),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,60));check(D->Enter(Car.Get()));D->HeldAbility=ECRPickupKind::Rocket;
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(55);View->GetCameraComponent()->SetConstraintAspectRatio(false);
        const FVector Focus=Car->GetActorLocation()+FVector(0,120,90),Offset(650,-920,400);
        View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());
        const ECRPickupKind Kinds[]={ECRPickupKind::Rocket,ECRPickupKind::Shield,ECRPickupKind::Oil,ECRPickupKind::Teleport};
        for(int32 I=0;I<4;++I)
        {
            auto* O=W->SpawnActor<ACRPowerup>(Car->GetActorLocation()+FVector((I-1.5f)*230,450,90),FRotator::ZeroRotator,P);O->Kind=Kinds[I];O->RefreshPickup();
            check(O->Visual->GetMaterial(0)&&O->Visual->GetMaterial(0)->GetName()==TEXT("M_PickupBurgundy"));
            check(O->Visual->GetRelativeScale3D().X>1.1&&O->Visual->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
        }
        Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>1){if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();Stage=10;At=Now;}
    if(Stage==10&&Now-At>1){Shot(TEXT("impact-orbs-before.png"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.4f)
    {
        Car->Damage(36,Car->GetActorTransform().TransformPosition(FVector(65,-105,65)));
        Car->Damage(30,Car->GetActorTransform().TransformPosition(FVector(210,-55,65)));
        Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        check(Car->Dents.Num()==2);D->HeldAbility=ECRPickupKind::Shield;Stage=3;At=Now;
    }
    if(Stage==3&&Now-At>.8f){Shot(TEXT("impact-orbs-damaged.png"));Stage=4;At=Now;}
    if(Stage==4&&Now-At>.4f){Car->RepairAtGarage();check(Car->Dents.IsEmpty());D->HeldAbility=ECRPickupKind::Oil;D->AbilityReady=D->Time()+3;Stage=5;At=Now;}
    if(Stage==5&&Now-At>.5f){Shot(TEXT("impact-orbs-repaired.png"));Stage=6;At=Now;}
    if(Stage==6&&Now-At>.4f)
    {
        for(int32 K=1;K<=14;++K){TArray<FVector> V;TArray<int32> T;CRAbilityIcons::Build(ECRPickupKind(K),V,T);check(V.Num()>0&&T.Num()>0&&T.Num()%3==0);for(int32 I:T)check(V.IsValidIndex(I));}
        UE_LOG(LogTemp,Display,TEXT("CR_IMPACT_ORBS_VISUALS_OK burgundy orbs, 14 shared icons, damage and repair"));FPlatformMisc::RequestExitWithStatus(false,0);
    }
    if(Now>35){UE_LOG(LogTemp,Error,TEXT("CR_IMPACT_ORBS_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
