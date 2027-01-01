#include "CRBowl.h"
#include "CRChaosAbilities.h"
#include "CRMonkeyAssets.h"
#include "CRPickups.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

// Record the normal sphere collection, activation and damage path in an opt-in match.
void CRMonkeyAttackProof(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRMonkeyAttackProof"))||!PC->HasAuthority())return;
    auto* World=PC->GetWorld();
    auto* Driver=Cast<ACRDriver>(PC->GetPawn());
    auto* Match=World->GetGameState<ACRGameState>();
    if(!Driver||!Match)return;

    const bool bCaptureAudio=FParse::Param(FCommandLine::Get(),TEXT("CRMonkeyProofAudio"));
    constexpr int32 FPS=30, TotalFrames=78, ActivateFrame=8;
    struct FProof
    {
        TWeakObjectPtr<ACRVehicle> Target;
        TWeakObjectPtr<ACRPowerup> Sphere;
        TWeakObjectPtr<ACameraActor> Camera;
        FString Folder, Clips[2];
        FVector Mounts[2]={FVector::ZeroVector,FVector::ZeroVector};
        float FirstClipTime[2]={-1.f,-1.f};
        bool bClipAdvanced[2]={false,false};
        float ReadyAt=0, InitialHealth=0, HealthAfterFirstHits=0;
        float AudioStoppedAt=-1.f;
        int32 Frame=0;
        bool bSetup=false, bFinished=false, bCheckedFirstHits=false;
    };
    static FProof Proof;
    if(Proof.bFinished)return;

    auto Fail=[&](const TCHAR* Reason)
    {
        Proof.bFinished=true;
        UE_LOG(LogTemp,Error,TEXT("CR_MONKEY_ATTACK_PROOF_FAILED frame=%d %s"),Proof.Frame,Reason);
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    const float Now=World->GetTimeSeconds();
    if(!Proof.bSetup)
    {
        if(Now<5.f)return;
        FApp::SetUseFixedTimeStep(true);
        FApp::SetFixedDeltaTime(1.0/FPS);
        GEngine->bUseFixedFrameRate=true;
        GEngine->FixedFrameRate=FPS;
        if(bCaptureAudio)
        {
            FApp::SetUnfocusedVolumeMultiplier(1.f);
            FApp::SetVolumeMultiplier(1.f);
        }
        Match->StartTime=Now-5.f;
        Match->EndTime=Now+300.f;
        Match->bOver=Match->bLobby=Match->bWaitingForHost=Match->bOvertime=false;
        if(Driver->Vehicle)Driver->ExitVehicle(true);
        for(TActorIterator<ACRDriver> It(World);It;++It)
        {
            It->SetActorTickEnabled(false);
            It->SetActorHiddenInGame(true);
            It->SetActorEnableCollision(false);
        }
        for(TActorIterator<ACRVehicle> It(World);It;++It)It->Destroy();
        for(TActorIterator<ACRMonkey> It(World);It;++It)It->Destroy();
        for(TActorIterator<ACRPowerup> It(World);It;++It)
        {
            It->ReadyAt=FLT_MAX;
            It->SetActorHiddenInGame(true);
        }
        if(auto* HUD=PC->GetHUD())HUD->bShowHUD=false;
        PC->bShowMouseCursor=false;

        if(!FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Proof.Folder)||Proof.Folder.IsEmpty())
            Proof.Folder=FPaths::ProjectSavedDir()/TEXT("MonkeyAttackProof");
        Proof.Folder=FPaths::ConvertRelativePathToFull(Proof.Folder);
        if(!IFileManager::Get().DirectoryExists(*Proof.Folder)&&!IFileManager::Get().MakeDirectory(*Proof.Folder,true))
        {
            Fail(TEXT("Could not create the capture folder"));
            return;
        }

        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto CreateCar=[&](ECRVehicleKind Kind,FVector Location)
        {
            Location.Z=ACRBowl::HeightAt(Location)+170.f;
            auto* Car=World->SpawnActor<ACRVehicle>(Location,FRotator::ZeroRotator,Spawn);
            if(Car)
            {
                Car->Configure(Kind);
                Car->ParkOnGround();
            }
            return Car;
        };
        const FVector Origin(-3500,-3500,0);
        int32 VehicleKind=int32(ECRVehicleKind::Muscle);
        FParse::Value(FCommandLine::Get(),TEXT("CRMonkeyProofVehicle="),VehicleKind);
        VehicleKind=FMath::Clamp(VehicleKind,0,int32(ECRVehicleKind::Count)-1);
        auto* Source=CreateCar(ECRVehicleKind::Trap,Origin);
        Proof.Target=CreateCar(ECRVehicleKind(VehicleKind),Origin+FVector(1250,0,0));
        Proof.Camera=World->SpawnActor<ACameraActor>();
        if(!Source||!Proof.Target.IsValid()||!Proof.Camera.IsValid())
        {
            Fail(TEXT("Could not spawn the cars or camera"));
            return;
        }

        Driver->SetActorLocation(Source->GetActorLocation()+FVector(0,-290,65));
        Driver->ProtectedUntil=Now+200.f;
        Driver->HeldAbility=Driver->SecondaryAbility=ECRPickupKind::None;
        Driver->AbilityReady=Driver->SharedAbilityReady=0.f;
        if(!Driver->Enter(Source))
        {
            Fail(TEXT("Could not enter the source car"));
            return;
        }
        Source->SetActorHiddenInGame(true);
        Proof.Sphere=World->SpawnActor<ACRPowerup>(Driver->GetActorLocation()+FVector(165,0,40),FRotator::ZeroRotator,Spawn);
        if(!Proof.Sphere.IsValid())
        {
            Fail(TEXT("Could not spawn the monkey sphere"));
            return;
        }
        Proof.Sphere->Kind=ECRPickupKind::MonkeyAttack;
        Proof.Sphere->SetActorTickEnabled(false);
        Proof.Sphere->RefreshPickup();
        Proof.Sphere->SetActorHiddenInGame(true);
        Proof.InitialHealth=Proof.Target->Health;
        const FVector Focus=Proof.Target->GetActorLocation()+FVector(5,0,115);
        const FVector Offset(510,-800,445);
        Proof.Camera->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());
        Proof.Camera->GetCameraComponent()->SetFieldOfView(39.f);
        Proof.Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
        PC->SetViewTarget(Proof.Camera.Get());
#if WITH_EDITOR
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
#endif
        Proof.ReadyAt=Now+1.f;
        Proof.bSetup=true;
        return;
    }

    if(Now<Proof.ReadyAt)return;
    auto* Target=Proof.Target.Get();
    if(!Target||!Proof.Camera.IsValid())
    {
        Fail(TEXT("Lost the target car or camera"));
        return;
    }
    if(PC->GetViewTarget()!=Proof.Camera.Get())PC->SetViewTarget(Proof.Camera.Get());

    if(Proof.Frame==ActivateFrame)
    {
        if(!Proof.Sphere.IsValid()||!Proof.Sphere->Collect(Driver)||Driver->HeldAbility!=ECRPickupKind::MonkeyAttack)
        {
            Fail(TEXT("Monkey sphere did not enter the player's ability slot"));
            return;
        }
        if(bCaptureAudio)UAudioMixerBlueprintLibrary::StartRecordingOutput(World,2.6f);
        Driver->UseAbility(Target->GetActorLocation()+FVector(0,0,80));
        Proof.Sphere->Destroy();
        if(Driver->HeldAbility!=ECRPickupKind::None)
        {
            Fail(TEXT("Monkey sphere did not affect the target car"));
            return;
        }
    }

    if(Proof.Frame>=ActivateFrame)
    {
        int32 AttachedSlots=0;
        for(TActorIterator<ACRMonkey> It(World);It;++It)
        {
            if(It->LatchedCar!=Target)continue;
            const int32 Slot=It->LatchSlot;
            auto* Mesh=It->GetMesh();
            const auto* Asset=Mesh->GetSkeletalMeshAsset();
            if(Slot<0||Slot>1||It->GetAttachParentActor()!=Target||It->GetActorEnableCollision()||
                !Mesh->IsVisible()||!Asset||!Asset->GetPathName().Contains(TEXT("/Game/Characters/Monkey01/")))
            {
                Fail(TEXT("An attachment is missing, obstructive, or using the fallback mesh"));
                return;
            }
            AttachedSlots|=1<<Slot;
            Proof.Mounts[Slot]=Target->GetActorTransform().InverseTransformPosition(It->GetActorLocation());
            const double Height=Asset->GetBounds().GetBox().GetSize().Z*Mesh->GetComponentScale().Z;
            const double ExpectedHeight=.7*CRMonkeyAssets::SphereMeshHeight;
            if(Proof.Frame-ActivateFrame>15&&!FMath::IsNearlyEqual(Height,ExpectedHeight,1.))
            {
                Fail(TEXT("A mounted monkey is the wrong size"));
                return;
            }
            auto* Animation=Mesh->GetSingleNodeInstance();
            auto* Clip=Animation?Cast<UAnimSequence>(Animation->GetCurrentAsset()):nullptr;
            const TCHAR* Role=Slot==0?TEXT("Hood"):TEXT("Roof");
            if(Clip&&Clip->GetName().Contains(Role))
            {
                const float Position=Animation->GetCurrentTime();
                if(Proof.FirstClipTime[Slot]<0.f)Proof.FirstClipTime[Slot]=Position;
                Proof.bClipAdvanced[Slot]|=FMath::Abs(Position-Proof.FirstClipTime[Slot])>.08f;
                Proof.Clips[Slot]=Clip->GetName();
            }
        }
        if(AttachedSlots!=3)
        {
            Fail(TEXT("Expected both roof and hood attachments"));
            return;
        }
        if(!Proof.bCheckedFirstHits&&Proof.Frame-ActivateFrame>=34)
        {
            Proof.HealthAfterFirstHits=Target->Health;
            Proof.bCheckedFirstHits=true;
        }
    }

    const auto FramePath=[&](int32 Frame)
    {
        return Proof.Folder/FString::Printf(TEXT("frame-%05d.png"),Frame);
    };
    if(Proof.Frame<TotalFrames)
    {
        FScreenshotRequest::RequestScreenshot(FramePath(Proof.Frame++),false,false);
        return;
    }

    if(bCaptureAudio)
    {
        const FString Filename=TEXT("monkey-attack");
        if(Proof.AudioStoppedAt<0.f)
        {
            UAudioMixerBlueprintLibrary::StopRecordingOutput(World,EAudioRecordingExportType::WavFile,Filename,Proof.Folder);
            Proof.AudioStoppedAt=Now;
            return;
        }
        if(Now-Proof.AudioStoppedAt<.35f)return;
        if(IFileManager::Get().FileSize(*(Proof.Folder/(Filename+TEXT(".wav"))))<=44)
        {
            if(Now-Proof.AudioStoppedAt<3.f)return;
            Fail(TEXT("The mixer did not write sound for the attack"));
            return;
        }
    }

    const bool bDifferentMounts=Proof.Mounts[0].X>Proof.Mounts[1].X+35.f;
    const bool bDifferentClips=!Proof.Clips[0].IsEmpty()&&!Proof.Clips[1].IsEmpty()&&Proof.Clips[0]!=Proof.Clips[1];
    if(!bDifferentMounts||!bDifferentClips||!Proof.bClipAdvanced[0]||!Proof.bClipAdvanced[1]||
        !Proof.bCheckedFirstHits||Proof.HealthAfterFirstHits>=Proof.InitialHealth||Target->Health>=Proof.HealthAfterFirstHits)
    {
        UE_LOG(LogTemp,Error,TEXT("CR_MONKEY_ATTACK_PROOF_DETAILS hood=%s roof=%s clips=%s,%s moving=%d,%d hp=%.1f/%.1f/%.1f"),
            *Proof.Mounts[0].ToString(),*Proof.Mounts[1].ToString(),*Proof.Clips[0],*Proof.Clips[1],
            Proof.bClipAdvanced[0],Proof.bClipAdvanced[1],Proof.InitialHealth,Proof.HealthAfterFirstHits,Target->Health);
        Fail(TEXT("Expected distinct moving hood/roof poses and two rounds of real damage"));
        return;
    }
    for(int32 Frame=0;Frame<TotalFrames;++Frame)
    {
        if(IFileManager::Get().FileSize(*FramePath(Frame))<=0)
        {
            Fail(TEXT("At least one screenshot was not written"));
            return;
        }
    }

    UE_LOG(LogTemp,Display,TEXT("CR_MONKEY_ATTACK_PROOF_OK frames=%d fps=%d hood=%s %s roof=%s %s hp=%.1f/%.1f/%.1f"),
        TotalFrames,FPS,*Proof.Clips[0],*Proof.Mounts[0].ToString(),*Proof.Clips[1],*Proof.Mounts[1].ToString(),
        Proof.InitialHealth,Proof.HealthAfterFirstHits,Target->Health);
    Proof.bFinished=true;
    FPlatformMisc::RequestExitWithStatus(false,0);
#endif
}
