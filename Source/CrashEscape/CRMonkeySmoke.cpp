#include "CRGame.h"
#include "CRBowl.h"
#include "CRMonkeyAssets.h"
#include "AIController.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void ACRController::MonkeySmokeTick()
{
#if !UE_BUILD_SHIPPING
    const bool Smoke=FParse::Param(FCommandLine::Get(),TEXT("CRMonkeySmoke"));
    const bool Demo=FParse::Param(FCommandLine::Get(),TEXT("CRMonkeyDemo"));
    if((!Smoke&&!Demo)||bMenuMap)return;
    auto* Person=Cast<ACRDriver>(GetPawn());if(!Person)return;
    static int32 Stage=0;static float At=0;static FVector Start;
    static TWeakObjectPtr<ACRMonkey> Monkey;static TWeakObjectPtr<ACameraActor> View;
    static FString ProofFolder;
    static bool bCapturedFall=false;
    const float Time=GetWorld()->GetTimeSeconds();
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_MONKEY_FAILED stage=%d %s"),Stage,Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(ProofFolder,Name),false,false);};
    auto HasClip=[&](const TCHAR* Path)
    {
        auto* Anim=Monkey->GetMesh()->GetSingleNodeInstance();
        return Anim&&Anim->GetCurrentAsset()&&Anim->GetCurrentAsset()->GetPathName()==Path;
    };
    if(Stage==0&&Time>2)
    {
        if(!FParse::Value(FCommandLine::Get(),TEXT("CRMonkeyTreeProofFolder="),ProofFolder))
            ProofFolder=FPaths::ProjectDir();
        IFileManager::Get().MakeDirectory(*ProofFolder,true);
        Person->ProtectedUntil=Time+300;
        auto* Match=GetWorld()->GetGameState<ACRGameState>();
        Match->EndTime=Time+3600;
        if(!Demo)Match->StartTime=Time-10;
        if(!Demo)for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)It->Destroy();
        FVector Target(Demo?FVector(0,-500,90):FVector(-1600,-3400,0));
        if(!Demo)Target.Z=ACRBowl::HeightAt(Target)+100;
        Person->SetActorLocation(Target);
        if(Demo){Person->SetActorRotation(FRotator(0,60,0));ChaseZoom=800;bCameraReady=false;}
        GetWorld()->GetAuthGameMode<ACRGameMode>()->TriggerTreeAmbush(1000000,Demo?FVector(-200,0,0):FVector(-3900,-3500,0),Person);
        for(TActorIterator<ACRMonkey> It(GetWorld());It;++It){Monkey=*It;break;}
        if(!Monkey.IsValid()){Fail(TEXT("Tree ambush did not spawn"));return;}
        auto* Mesh=Monkey->GetMesh();
        if(!Mesh->GetSkeletalMeshAsset()||Mesh->GetSkeletalMeshAsset()->GetPathName()!=CRMonkeyAssets::Mesh||!HasClip(CRMonkeyAssets::Idle)){Fail(TEXT("Shared Monkey01 model or idle animation missing"));return;}
        const auto* Data=Mesh->GetSkeletalMeshAsset()->GetResourceForRendering();
        if(!Data||Data->LODRenderData.IsEmpty()){Fail(TEXT("Missing render mesh"));return;}
        uint32 Triangles=0;for(const auto& Section:Data->LODRenderData[0].RenderSections)Triangles+=Section.NumTriangles;
        const double Height=Mesh->GetSkeletalMeshAsset()->GetBounds().GetBox().GetSize().Z*Mesh->GetComponentScale().Z;
        if(Triangles==0||!FMath::IsNearlyEqual(Height,CRMonkeyAssets::GroundHeight,1.)){Fail(TEXT("Unexpected Monkey01 geometry size"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_MONKEY_MESH triangles=%u height=%.1f"),Triangles,Height);
        for(const auto& Part:Monkey->ClayParts)if(Part->IsVisible()){Fail(TEXT("Primitive fallback visible"));return;}
        Start=Monkey->GetActorLocation();Stage=1;At=Time;
        if(!Demo){View=GetWorld()->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(42);SetViewTarget(View.Get());}
        UE_LOG(LogTemp,Display,TEXT("CR_MONKEY_READY tree spawn, imported mesh, animations, hidden fallback"));
    }
    if(Demo)return;
    if(Monkey.IsValid()&&View.IsValid())
    {
        const FVector Focus=Monkey->GetActorLocation()+FVector(0,0,0);
        const FVector Offset=Monkey->GetActorForwardVector()*420.+Monkey->GetActorRightVector()*310.+FVector(0,0,144);
        const FVector Eye=Focus+Offset;
        View->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());
    }
    if(Stage==1&&!bCapturedFall&&Time>At+.10f&&HasClip(CRMonkeyAssets::Fall))
    {
        Shot(TEXT("monkey-falling-game.png"));
        bCapturedFall=true;
    }
    if(Stage==1&&Time>At+1.6f)
    {
        if(FVector::Dist2D(Start,Monkey->GetActorLocation())<100||Monkey->GetVelocity().Size2D()<100)
        {
            UE_LOG(LogTemp,Error,TEXT("CR_MONKEY_PURSUIT start=%s current=%s target=%s speed=%.1f"),*Start.ToString(),*Monkey->GetActorLocation().ToString(),*Person->GetActorLocation().ToString(),Monkey->GetVelocity().Size2D());
            Fail(TEXT("Pursuit did not move"));return;
        }
        if(!HasClip(CRMonkeyAssets::Run)||!bCapturedFall){Fail(TEXT("Falling or running animation missing"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_MONKEY_RUN_OK speed=%.1f"),Monkey->GetVelocity().Size2D());
        Shot(TEXT("monkey-running-game.png"));At=Time;Stage=2;
    }
    if(Stage==2&&Time>At+.25f)
    {
        CastChecked<AAIController>(Monkey->GetController())->StopMovement();
        Monkey->GetCharacterMovement()->DisableMovement();At=Time;Stage=3;
    }
    if(Stage==3&&Time>At+1)
    {
        if(!HasClip(CRMonkeyAssets::Idle)){Fail(TEXT("Idle animation did not recover after running"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_MONKEY_IDLE feet_z=%.2f,%.2f actor_z=%.2f"),Monkey->GetMesh()->GetSocketLocation(TEXT("foot.L")).Z,Monkey->GetMesh()->GetSocketLocation(TEXT("foot.R")).Z,Monkey->GetActorLocation().Z);
        Shot(TEXT("monkey-idle-game.png"));At=Time;Stage=4;
    }
    if(Stage==4&&Time>At+.25f)
    {
        FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Car=GetWorld()->SpawnActor<ACRVehicle>(Monkey->GetActorLocation()+FVector(0,250,0),FRotator::ZeroRotator,Spawn);
        Car->Configure(ECRVehicleKind::Jumper);Car->ParkOnGround();
        if(!Monkey->Enter(Car)||Monkey->GetMesh()->IsVisible()){Fail(TEXT("Vehicle entry visual state"));return;}
        Monkey->ExitVehicle(false);
        if(Monkey->Vehicle||!Monkey->GetMesh()->IsVisible()||!Monkey->GetMesh()->GetSingleNodeInstance()||Monkey->GetMesh()->GetSkeletalMeshAsset()->GetPathName()!=CRMonkeyAssets::Mesh){Fail(TEXT("Vehicle exit changed monkey model"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_MONKEY_SMOKE_OK tree spawn, shared Monkey01, fall, pursuit, idle, vehicle entry and exit"));
        FPlatformMisc::RequestExitWithStatus(false,0);Stage=5;
    }
    if(Time>30)Fail(TEXT("Timeout"));
#endif
}
