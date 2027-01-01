#include "CRCombatAbilities.h"
#include "CRPickups.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "HAL/FileManager.h"

void CRSelectedAbilitiesQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRSelectedAbilitiesQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;const float Now=W->GetTimeSeconds();
    static int Stage=0,Frame=0;static float At=0;static FVector Origin;static TWeakObjectPtr<ACRVehicle> Car,Rival;static TWeakObjectPtr<ACameraActor> Camera;static TWeakObjectPtr<ACRCombatEffect> Effect;
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_SELECTED_ABILITIES_FAILED %s"),Why);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Focus=[&](FVector P,FVector Offset){Camera->SetActorLocationAndRotation(P+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());};
    auto Use=[&](ECRPickupKind Kind){D->HeldAbility=Kind;D->AbilityReady=0;D->UseAbility(FVector::ZeroVector);Effect.Reset();for(TActorIterator<ACRCombatEffect> It(W);It;++It)if(It->Kind==Kind)Effect=*It;return Effect.IsValid();};
    auto Shot=[&](const FString& Folder){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/GravityDrive-2026-10-14"),Folder,FString::Printf(TEXT("frame-%04d.png"),Frame++)),false,false);};
    if(Stage==0&&Now>5)
    {
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        auto* State=W->GetGameState<ACRGameState>();State->StartTime=Now;State->EndTime=Now+300;
        if(D->Vehicle)D->ExitVehicle(false);
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(FVector(-3600,1600,150),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        Rival=W->SpawnActor<ACRVehicle>(FVector(-2900,1700,150),FRotator::ZeroRotator,P);Rival->Configure(ECRVehicleKind::Jumper);Rival->ParkOnGround();Origin=Car->GetActorLocation();
        D->SetActorLocation(Origin+FVector(0,-260,0));if(!D->Enter(Car.Get())){Fail(TEXT("enter source car"));return;}
        Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(58);Focus(Origin+FVector(120,0,20),FVector(1700,-1700,750));
        for(const TCHAR* Folder:{TEXT("gravity-video"),TEXT("spring-video")})IFileManager::Get().MakeDirectory(*FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/GravityDrive-2026-10-14"),Folder),true);
        Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>2){Stage=2;Frame=0;}
    if(Stage==2)
    {
        if(Frame==20&&!Use(ECRPickupKind::Shockwave)){Fail(TEXT("gravity ability activation"));return;}
        Shot(TEXT("gravity-video"));
        if(Frame==180){if(!Use(ECRPickupKind::SpringTrap)){Fail(TEXT("spring placement"));return;}Origin=Effect->GetActorLocation();Focus(Origin+FVector(180,0,250),FVector(-1350,-1550,720));Stage=3;Frame=0;}
    }
    else if(Stage==3)
    {
        if(Frame==45)
        {
            const FVector P=Origin+FVector(0,0,100);Rival->SetActorLocation(P,false,nullptr,ETeleportType::TeleportPhysics);Rival->Collision->SetPhysicsLinearVelocity(FVector(250,0,0));
            if(!Effect.IsValid()||!Effect->TrySpring(Rival.Get(),P)){Fail(TEXT("spring fails to launch"));return;}
        }
        if(Frame==48&&Rival->GetVelocity().Z<1000){Fail(TEXT("spring launch velocity after physics step"));return;}
        Shot(TEXT("spring-video"));
        if(Frame==180){UE_LOG(LogTemp,Display,TEXT("CR_SELECTED_ABILITIES_OK gameplay activation, spring impulse, two animation captures"));Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);}
    }
    if(Now>30&&Stage!=99)Fail(TEXT("timeout"));
#endif
}
