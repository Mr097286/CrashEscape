#include "CRBowl.h"
#include "CRGame.h"
#include "CRMirageDecoys.h"
#include "CRPickups.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void CRMirageOrbProof(ACRController* Controller)
{
#if !UE_BUILD_SHIPPING
    if(!Controller->HasAuthority()||!FParse::Param(FCommandLine::Get(),TEXT("CRMirageOrbProof")))return;
    auto* World=Controller->GetWorld();
    auto* Driver=Cast<ACRDriver>(Controller->GetPawn());
    auto* Match=World->GetGameState<ACRGameState>();
    if(!Driver||!Match)return;

    static int32 Stage=0;
    static float At=0.f;
    static FString Folder;
    static TWeakObjectPtr<ACRVehicle> Car;
    static TWeakObjectPtr<ACameraActor> View;
    static FVector StartingPoint;
    static bool bMoved=false;
    const float Now=World->GetTimeSeconds();
    auto Fail=[&](const TCHAR* Reason)
    {
        UE_LOG(LogTemp,Error,TEXT("CR_MIRAGE_ORB_PROOF_FAILED %s (stage %d, notice %s)"),Reason,Stage,*Driver->PickupNotice);
        Stage=99;
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    auto Shot=[&](const TCHAR* Name)
    {
        FScreenshotRequest::RequestScreenshot(Folder/Name,true,false);
    };
    const TCHAR* Before=TEXT("01-three-spheres.png");
    const TCHAR* During=TEXT("02-mirage-decoys.png");
    const TCHAR* After=TEXT("03-decoys-expired.png");

    if(Stage==0&&Now>6.f)
    {
        if(!FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder)||Folder.IsEmpty())
            Folder=FPaths::ProjectSavedDir()/TEXT("MirageOrbProof");
        Folder=FPaths::ConvertRelativePathToFull(Folder);
        IFileManager::Get().MakeDirectory(*Folder,true);

        if(Driver->Vehicle)Driver->ExitVehicle(true);
        for(TActorIterator<ACRDriver> It(World);It;++It)
            if(*It!=Driver){It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);It->SetActorEnableCollision(false);}
        for(TActorIterator<ACRVehicle> It(World);It;++It)It->Destroy();
        for(TActorIterator<ACRPowerup> It(World);It;++It){It->ReadyAt=FLT_MAX;It->SetActorHiddenInGame(true);}
        Match->StartTime=Now-20.f;
        Match->EndTime=Now+300.f;
        Match->bLobby=Match->bOver=Match->bWaitingForHost=Match->bOvertime=false;
        Driver->HeldAbility=Driver->SecondaryAbility=Driver->TertiaryAbility=ECRPickupKind::None;
        Driver->AbilityReady=Driver->SecondaryAbilityReady=Driver->TertiaryAbilityReady=Driver->SharedAbilityReady=0.f;

        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        FVector Start(-3400,-2200,0);
        Start.Z=ACRBowl::HeightAt(Start)+170.f;
        Car=World->SpawnActor<ACRVehicle>(Start,FRotator::ZeroRotator,Params);
        if(!Car.IsValid()){Fail(TEXT("Spawn failed"));return;}
        Car->Configure(ECRVehicleKind::MirageCar);
        Car->ParkOnGround();
        Driver->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,65));
        if(!Driver->Enter(Car.Get())){Fail(TEXT("Enter failed"));return;}
        for(auto Kind:{ECRPickupKind::Rocket,ECRPickupKind::Shield,ECRPickupKind::MirageDecoys})
        {
            auto* Orb=World->SpawnActor<ACRPowerup>(Driver->GetActorLocation()+FVector(0,0,32),FRotator::ZeroRotator,Params);
            if(!Orb){Fail(TEXT("Create sphere failed"));return;}
            Orb->Kind=Kind;
            if(!Orb->Collect(Driver)){Fail(TEXT("Sphere collect failed"));return;}
            Orb->Destroy();
        }
        if(Driver->AbilityInSlot(2)!=ECRPickupKind::MirageDecoys){Fail(TEXT("Mirage must fill third slot"));return;}
        View=World->SpawnActor<ACameraActor>();
        if(!View.IsValid()){Fail(TEXT("Camera failed"));return;}
        const FVector Focus=Car->GetActorLocation()+FVector(430,0,80),Offset(-1050,-1650,1220);
        View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());
        View->GetCameraComponent()->SetConstraintAspectRatio(false);
        View->GetCameraComponent()->SetFieldOfView(56.f);
        Controller->SetViewTarget(View.Get());
        At=Now;
        Stage=1;
    }

    if(Stage==1&&Now-At>.5f){Shot(Before);At=Now;Stage=2;}
    if(Stage==2&&Now-At>.22f)
    {
        StartingPoint=Car->GetActorLocation();
        Car->bCoasting=true;
        Car->Collision->WakeAllRigidBodies();
        Car->Collision->SetPhysicsLinearVelocity(FVector(840,0,0));
        Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Q,IE_Pressed,1.f));
        Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Q,IE_Released,0.f));
        At=Now;
        Stage=3;
    }

    if(Stage==3&&Now-At>.67f)
    {
        if(Driver->AbilityInSlot(2)!=ECRPickupKind::None||Driver->HeldAbility!=ECRPickupKind::Rocket||Driver->SecondaryAbility!=ECRPickupKind::Shield)
        {Fail(TEXT("Q did not consume exactly the third slot"));return;}
        ACRMirageDecoys* Decoys=nullptr;
        for(TActorIterator<ACRMirageDecoys> It(World);It;++It){Decoys=*It;break;}
        if(!Decoys||Decoys->DecoyCount()!=3||Decoys->VisibleDecoyCount()!=3||Driver->Vehicle!=Car.Get()
            ||!Car->GetActorEnableCollision()||Car->IsPhasing())
        {Fail(TEXT("Expected three visible decoys and a normal player car"));return;}
        bMoved=FVector::Dist2D(StartingPoint,Car->GetActorLocation())>90.f;
        Shot(During);
        Stage=4;
    }
    if(Stage==4&&Now-At>ACRMirageDecoys::Duration+.35f)
    {
        if(TActorIterator<ACRMirageDecoys>(World)||!bMoved){Fail(TEXT("Expiry or genuine car movement failed"));return;}
        Shot(After);
        Stage=5;
        At=Now;
    }
    if(Stage==5&&Now-At>.65f)
    {
        for(const TCHAR* Name:{Before,During,After})
            if(IFileManager::Get().FileSize(*(Folder/Name))<=0){Fail(TEXT("Expected all three screenshots"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_MIRAGE_ORB_PROOF_OK three slots, Q activation, three visible decoys, controlled car and expiry"));
        Stage=99;
        FPlatformMisc::RequestExitWithStatus(false,0);
    }
    if(Stage<99&&Now>70.f)Fail(TEXT("Timeout"));
#endif
}
