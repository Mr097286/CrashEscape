#include "CRGame.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "CRBowl.h"
#include "Components/AudioComponent.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Misc/App.h"
#include "HAL/PlatformTime.h"
#include "Sound/SoundWave.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "CRContactProof.inl"
#include "CRCharactersProof.inl"
#include "CRStormProof.inl"
#include "CRSpektrProof.inl"
#include "CRIskraProof.inl"
#include "Components/TextRenderComponent.h"
#include "CRAllSpheresProof.inl"
#include "CRRestoredAbilitiesProof.inl"
#include "CRPolishProof.inl"
#include "CRWheelProof.inl"
#include "CRDynamicsProof.inl"
#include "CRBurgundyProof.inl"
#include "CRResponseProof.inl"
#include "CRDrivingFeelProof.inl"
#include "CRFleetQualityProof.inl"
#include "CRActualPlayProof.inl"
#include "CRActualCraterProof.inl"
#include "CRContactFeelProof.inl"
#include "CRSurfaceControlProof.inl"

void CRHandlingProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRHandlingProof")))return;
    FApp::SetUnfocusedVolumeMultiplier(1.f);FApp::SetVolumeMultiplier(1.f);
    static int Stage=0,Frame=0;static float At=0,NextFrame=0,Peak=0;static double AudioAt=0;
    static TWeakObjectPtr<ACRVehicle> Car;static FVector Start;
    auto* PC=Cast<ACRController>(W->GetFirstPlayerController());auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;
    if(!D)return;
    FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
    const float Now=W->GetTimeSeconds();
    auto Key=[&](FKey K,EInputEvent E){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,E,E==IE_Released?0.f:1.f));};
    auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_HANDLING_PROOF_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    if(Now>45){Fail(TEXT("timeout"));return;}
    if(Stage==0&&Now>3)
    {
        IFileManager::Get().MakeDirectory(*(Folder/TEXT("Frames")),true);
        if(D->Vehicle)D->ExitVehicle(false);
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        FVector Pos(-2800,-3700,0);Pos.Z=ACRBowl::HeightAt(Pos)+160;
        Car=W->SpawnActor<ACRVehicle>(Pos,FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Muscle);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,60));if(!D->Enter(Car.Get())){Fail(TEXT("enter"));return;}
        D->ProtectedUntil=Now+60;PC->ChaseZoom=820;PC->bCameraReady=false;Start=Car->GetActorLocation();At=Now;Stage=1;
    }
    if(Stage==1&&Now-At>1)
    {
        PC->ChaseYaw=-125;PC->ChasePitch=-16;
        UAudioMixerBlueprintLibrary::StartRecordingOutput(W,40);AudioAt=FPlatformTime::Seconds();At=Now;Stage=2;
    }
    if(Stage>=2&&Stage<7&&Now>=NextFrame)
    {
        if(Frame%15==0)
        {
            const auto* M=CRMovingFleet::Find(Car->Kind);int Slot=0;
            for(int I=0;M&&I<M->Count;++I)if(M->Parts[I].Type==2)
            {
                const FVector Centre=Car->MechanicalParts[I]->GetComponentLocation();FHitResult H;
                FCollisionQueryParams Q(SCENE_QUERY_STAT(ProofTyreContact),true,Car.Get());Q.AddIgnoredActor(D);
                if(W->LineTraceSingleByObjectType(H,Centre+FVector(0,0,130),Centre-FVector(0,0,220),FCollisionObjectQueryParams(ECC_WorldStatic),Q))
                    UE_LOG(LogTemp,Display,TEXT("CR_HANDLING_TYRE slot=%d travel=%.2f gap=%.2f ground=%s component=%s rootZ=%.2f"),Slot,Car->WheelTravel[Slot],Centre.Z-M->Parts[I].Radius-H.ImpactPoint.Z,*GetNameSafe(H.GetActor()),*GetNameSafe(H.GetComponent()),Car->VisualRoot->GetRelativeLocation().Z);
                ++Slot;
            }
        }
        const FString Name=FString::Printf(TEXT("Frames/frame-%05d.png"),Frame++);
        FScreenshotRequest::RequestScreenshot(Folder/Name,true,false);
        UE_LOG(LogTemp,Display,TEXT("CR_HANDLING_FRAME %s %.6f"),*Name,FPlatformTime::Seconds()-AudioAt);
        NextFrame=Now+1.f/15;
        Peak=FMath::Max(Peak,float(Car->GetVelocity().Size2D()));
    }
    if(Stage==2&&Now-At>2){Key(EKeys::W,IE_Pressed);Stage=3;At=Now;}
    if(Stage==3)
    {
        // Real mapped mouse events, same route used by a player's mouse.
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX,IE_Axis,1.f));
        if(Now-At>4){Key(EKeys::W,IE_Released);Key(EKeys::SpaceBar,IE_Pressed);Stage=4;At=Now;}
    }
    if(Stage==4&&Now-At>2)
    {
        Key(EKeys::SpaceBar,IE_Released);
        if(!Car->EngineAudio->Sound||!Car->EngineAudio->IsPlaying()){Fail(TEXT("motor not playing"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_HANDLING_MOTOR playing=1 pitch=%.3f volume=%.3f peakSpeed=%.2f travel=%.2f"),Car->EngineAudio->PitchMultiplier,Car->EngineAudio->VolumeMultiplier,Peak,FVector::Dist2D(Start,Car->GetActorLocation()));
        if(Peak<500){Fail(TEXT("drive input"));return;}Stage=5;At=Now;
    }
    if(Stage==5)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX,IE_Axis,5.f));
        if(Now-At>4){Key(EKeys::E,IE_Pressed);Key(EKeys::E,IE_Released);Stage=6;At=Now;}
    }
    if(Stage==6)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX,IE_Axis,3.f));
        if(Now-At>2)
        {
            if(D->Vehicle){Fail(TEXT("exit did not work"));return;}
            UAudioMixerBlueprintLibrary::StopRecordingOutput(W,EAudioRecordingExportType::WavFile,TEXT("drive-engine-recording"),Folder);
            UE_LOG(LogTemp,Display,TEXT("CR_HANDLING_END %.6f"),FPlatformTime::Seconds()-AudioAt);Stage=7;At=Now;
        }
    }
    if(Stage==7&&Now-At>2){UE_LOG(LogTemp,Display,TEXT("CR_HANDLING_PROOF_OK frames=%d"),Frame);FPlatformMisc::RequestExitWithStatus(false,0);Stage=8;}
#endif
}

// Opt-in recovery check: real match, possession, input, vehicle motion and HUD.
void CRRecoverySmoke(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    CRHandlingProof(W);
    CRRestoredAbilitiesProof(W);
    CRPolishProof(W);
    CRWheelProof(W);
    CRDynamicsProof(W);
    CRResponseProof(W);
    CRDrivingFeelProof(W);
    CRFleetQualityProof(W);
    CRActualPlayProof(W);
    CRActualFootstepProof(W);
    CRActualCraterProof(W);
    CRContactFeelProof(W);
    CRSurfaceControlProof(W);
    CRBurgundyProof(W);
    CRContactProof(W);
    CRCharactersProof(W);
    CRStormProof(W);
    CRSpektrProof(W);
    CRIskraProof(W);
    CRAllSpheresProof(W);
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRRecoverySmoke")))return;
    static int Stage=0;static float At=0,Peak=0;static FVector Start;
    static TWeakObjectPtr<ACRVehicle> Car;
    auto* PC=Cast<ACRController>(W->GetFirstPlayerController());
    auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;
    const float Now=W->GetTimeSeconds();
    FString Folder=FPaths::ProjectDir()/TEXT("Previews");
    FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
    auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_RECOVERY_SMOKE_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    if(Now>30){Fail(TEXT("timeout"));return;}
    if(!D)return;
    if(Stage==0&&Now>3)
    {
        int Players=0;for(TActorIterator<ACRDriver> I(W);I;++I)if(!I->IsA<ACRMonkey>()&&I->GetController())++Players;
        UE_LOG(LogTemp,Display,TEXT("CR_RECOVERY_PARTICIPANTS %d"),Players);
        if(Players!=15){Fail(TEXT("expected one human and fourteen bots"));return;}
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(FVector(-1000,0,140),FRotator::ZeroRotator,P);
        if(!Car.IsValid()){Fail(TEXT("car spawn"));return;}
        Car->Configure(ECRVehicleKind::Nitro);Car->ParkOnGround();
        if(D->Vehicle)D->ExitVehicle(false);
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,60));
        if(!D->Enter(Car.Get())){Fail(TEXT("enter car"));return;}
        Start=Car->GetActorLocation();At=Now;Stage=1;
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
    }
    if(Stage==1&&Car.IsValid())
    {
        Peak=FMath::Max(Peak,float(Car->GetVelocity().Size2D()));
        if(Now-At>6)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
            const float Travel=FVector::Dist2D(Start,Car->GetActorLocation());
            UE_LOG(LogTemp,Display,TEXT("CR_RECOVERY_DRIVE peak=%.1f travel=%.1f"),Peak,Travel);
            if(Peak<100||Travel<200){Fail(TEXT("input did not move car"));return;}
            IFileManager::Get().MakeDirectory(*Folder,true);
            FScreenshotRequest::RequestScreenshot(Folder/TEXT("recovery-match.png"),true,false);
            Stage=2;At=Now;
        }
    }
    if(Stage==2&&Now-At>2){if(IFileManager::Get().FileSize(*(Folder/TEXT("recovery-match.png")))<5000){Fail(TEXT("gameplay screenshot missing"));return;}UE_LOG(LogTemp,Display,TEXT("CR_RECOVERY_SMOKE_OK"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=3;}
#endif
}

