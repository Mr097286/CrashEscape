#include "CRGame.h"
#include "CRPolishFX.h"
#include "CRTrackProp.h"
#include "CRPickups.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

void CRToonFXQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    static int32 Frame=0,Warmup=24,ExplosionFrame=INDEX_NONE,PeakParticles=0;
    static bool Initialized=false,Finished=false;
    static FString Output;
    static TWeakObjectPtr<ACRVehicle> Attacker,Victim;
    static TWeakObjectPtr<ACameraActor> Camera;
    auto* World=PC->GetWorld();auto* Driver=Cast<ACRDriver>(PC->GetPawn());
    auto* State=World->GetGameState<ACRGameState>();
    if(Finished||PC->bMenuMap||!Driver||!State||World->GetTimeSeconds()<5.f)return;
    if(!Initialized)
    {
        Output=FPaths::ProjectSavedDir()/TEXT("QA/ToonFX");
        FParse::Value(FCommandLine::Get(),TEXT("CRToonFXOutput="),Output);
        IFileManager::Get().MakeDirectory(*Output,true);
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./24.);
        GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=24.f;
        State->EndTime=World->GetTimeSeconds()+600.f;
        PC->ConsoleCommand(TEXT("r.ScreenPercentage 100"));
        PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));
        PC->ConsoleCommand(TEXT("DisableAllScreenMessages"));
        for(TActorIterator<ACRDriver> It(World);It;++It)
        {
            if(It->Vehicle)It->ExitVehicle(false);
            It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);
            It->SetActorEnableCollision(false);It->SetActorLocation(FVector(-18000,-18000,400));
        }
        for(TActorIterator<ACRVehicle> It(World);It;++It)It->Destroy();
        for(TActorIterator<ACRPowerup> It(World);It;++It)It->Destroy();
        for(TActorIterator<ACRTrackProp> It(World);It;++It)
            if(It->GetActorLocation().Size2D()<2500)It->Destroy();
        FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Victim=World->SpawnActor<ACRVehicle>(FVector(0,0,180),FRotator(0,180,0),Spawn);
        Victim->Configure(ECRVehicleKind::Armored);Victim->ParkOnGround();Victim->Health=Victim->MaxHealth()*.10f;
        Attacker=World->SpawnActor<ACRVehicle>(FVector(-1100,0,180),FRotator::ZeroRotator,Spawn);
        Attacker->Configure(ECRVehicleKind::BlackOrangeMuscle);Attacker->ParkOnGround();
        Camera=World->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(55.f);
        Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
        const FVector Focus(0,0,130),Eye(-580,-1500,500);
        Camera->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());
        for(auto Car:{Attacker,Victim})for(auto& Part:Car->MechanicalParts)if(Part)Part->PrestreamTextures(5.f,true);
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
        Initialized=true;
    }
    PC->SetViewTarget(Camera.Get());
    if(Warmup>0){--Warmup;return;}
    if(Frame==12)
    {
        Attacker->bCoasting=true;Attacker->Collision->SetEnableGravity(true);
        Attacker->Collision->WakeAllRigidBodies();Attacker->Collision->SetPhysicsLinearVelocity(FVector(2400,0,0));
    }
    if(ExplosionFrame==INDEX_NONE&&Victim->bBombShattered)ExplosionFrame=Frame;
    if(auto* FX=ACRPolishFX::Get(World))PeakParticles=FMath::Max(PeakParticles,FX->ParticleCount());
    const bool Failed=Frame>96&&ExplosionFrame==INDEX_NONE;
    const bool Complete=ExplosionFrame!=INDEX_NONE&&Frame>=ExplosionFrame+120;
    if(Failed||Complete)
    {
        Finished=true;
        FFileHelper::SaveStringToFile(FString::Printf(
            TEXT("{\"passed\":%s,\"fps\":24,\"frames\":%d,\"explosion_frame\":%d,\"peak_particles\":%d,\"collision\":\"actual Chaos car contact\"}\n"),
            Failed?TEXT("false"):TEXT("true"),Frame,ExplosionFrame,PeakParticles),
            *(Output/TEXT("recording.json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        UE_LOG(LogTemp,Display,TEXT("CR_TOON_FX_QA_%s frame=%d explosion=%d peak=%d"),Failed?TEXT("FAILED"):TEXT("OK"),Frame,ExplosionFrame,PeakParticles);
        FPlatformMisc::RequestExitWithStatus(false,Failed?1:0);return;
    }
    FScreenshotRequest::RequestScreenshot(Output/FString::Printf(TEXT("frame-%06d.png"),Frame),false,false);++Frame;
#endif
}
