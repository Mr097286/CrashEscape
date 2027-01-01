#include "CRGame.h"
#include "CRBowl.h"
#include "CRDestructibleProp.h"
#include "CRMonkeyAssets.h"
#include "CRMovement.h"
#include "CRScenery.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Camera/CameraComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/SpringArmComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void ACRController::FreeLookSmokeTick(float Delta)
{
#if !UE_BUILD_SHIPPING
    const bool bTreeOnly=FParse::Param(FCommandLine::Get(),TEXT("CRMonkeyTreeCollision"));
    if(!bTreeOnly&&!FParse::Param(FCommandLine::Get(),TEXT("CRFreeLookSmoke")))return;
    auto* Driver=Cast<ACRDriver>(GetPawn());if(!Driver)return;
    static int32 Stage=0;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRMonkey> Monkey;
    static TWeakObjectPtr<ACRDestructibleProp> TestOak;
    static float FreeYaw=0;static int32 TreesBefore=0;const float Time=GetWorld()->GetTimeSeconds();
    auto Key=[&](FKey Code,EInputEvent Event){InputKey(FInputKeyEventArgs::CreateSimulated(Code,Event,Event==IE_Released?0.f:1.f));};
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_FREELOOK_FAILED stage=%d %s"),Stage,Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Screenshot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),Name),true,false);};
    if(Stage==0&&bTreeOnly)Stage=10;
    if(Stage==0&&Time>1)
    {
        for(TActorIterator<ACRBoss> It(GetWorld());It;++It)It->Destroy();
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)It->Destroy();
        if(!Driver->GetMesh()->GetSkeletalMeshAsset()||!Driver->GetMesh()->GetSingleNodeInstance()){Fail(TEXT("Default camera or imported animated mesh missing"));return;}
        Driver->SetActorLocation(FVector(-1500,0,105));Driver->SetActorRotation(FRotator::ZeroRotator);bCameraReady=false;
        Key(EKeys::W,IE_Pressed);Stage=1;
    }
    if(Stage==1&&Time>2.4f)
    {
        if(Driver->GetVelocity().Size2D()<330||Driver->GetVelocity().Size2D()>390){Fail(TEXT("Normal run speed"));return;}
        Key(EKeys::LeftShift,IE_Pressed);Stage=2;
    }
    if(Stage==2&&Time>3.5f)
    {
        if(Driver->GetVelocity().Size2D()<490){Fail(TEXT("Shift did not accelerate character"));return;}
        Screenshot(TEXT("character-running-preview.png"));Key(EKeys::W,IE_Released);Key(EKeys::LeftShift,IE_Released);
        InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX,IE_Axis,900.f));Stage=3;
    }
    if(Stage==3&&Time>4.5f)
    {
        if(FMath::Abs(ChaseYaw)<60){Fail(TEXT("Mouse axis did not orbit camera"));return;}
        Screenshot(TEXT("character-front-preview.png"));Key(EKeys::F2,IE_Pressed);Stage=4;
    }
    if(Stage==4&&Time>5)
    {
        if(!bShowMouseCursor||!bUICursor){Fail(TEXT("F2 did not release UI cursor"));return;}
        Key(EKeys::F2,IE_Released);ShowMenu();Stage=5;
    }
    if(Stage==5&&Time>5.4f)
    {
        const float Before=ChaseYaw;LookHorizontal(300);
        if(!bShowMouseCursor||ChaseYaw!=Before){Fail(TEXT("Menu did not block free look"));return;}
        HideMenu();
        FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=GetWorld()->SpawnActor<ACRVehicle>(FVector(0,0,85),FRotator::ZeroRotator,Spawn);Car->Configure(ECRVehicleKind::Rocket);
        Driver->SetActorLocation(FVector(0,-260,105));if(!Driver->Enter(Car.Get())){Fail(TEXT("Entry"));return;}
        ChaseYaw=90;ChasePitch=0;FreeYaw=ChaseYaw;Stage=6;
    }
    if(Stage==6&&Time>7)
    {
        if(FMath::Abs(FMath::FindDeltaAngleDegrees(FreeYaw,ChaseYaw))>.1f||bShowMouseCursor){Fail(TEXT("Camera forced itself behind car"));return;}
        Screenshot(TEXT("camera-free-aim-preview.png"));Driver->HeldAbility=ECRPickupKind::Rocket;Driver->AbilityReady=Driver->SharedAbilityReady=0;Key(EKeys::LeftMouseButton,IE_Pressed);Key(EKeys::LeftMouseButton,IE_Released);Stage=7;
    }
    if(Stage==7)
    {
        bool Found=false;for(TActorIterator<ACRRocket> It(GetWorld());It;++It)Found|=It->GetActorForwardVector().Y>.95;
        if(Found)
        {
            auto* Mode=GetWorld()->GetAuthGameMode<ACRGameMode>();Mode->TriggerTreeAmbush(9999,FVector(9500,0,0),Driver);
            for(TActorIterator<ACRMonkey> It(GetWorld());It;++It)Monkey=*It;
            if(!Monkey.IsValid()){Fail(TEXT("Tree ambush did not spawn"));return;}
            FVector P=Monkey->GetActorLocation()+FVector(180,0,0);P.Z=ACRBowl::HeightAt(P)+85;
            FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Spare=GetWorld()->SpawnActor<ACRVehicle>(P,FRotator::ZeroRotator,Spawn);Spare->Configure(ECRVehicleKind::Nitro);Spare->ParkOnGround();Stage=8;
        }
        else if(Time>7.4f){Fail(TEXT("Rocket did not follow center aim"));return;}
    }
    if(Stage==8&&Time>9)
    {
        if(!Monkey.IsValid()||!Monkey->Vehicle){Fail(TEXT("Monkey did not take nearby car"));return;}
        Car->Damage(1000);Stage=9;
    }
    if(Stage==9&&Time>10.5f)
    {
        if(Driver->Vehicle||Driver->bDead||!Driver->GetMesh()->IsVisible()){Fail(TEXT("Animated person did not return after wreck"));return;}
        Key(EKeys::C,IE_Pressed);Key(EKeys::C,IE_Released);Stage=10;
    }
    if(Stage==10&&Time>(bTreeOnly?5.f:12.f))
    {
        if(!bTreeOnly&&(bShowMouseCursor||Driver->Boom->GetComponentRotation().Pitch < -56)){Fail(TEXT("C must not switch to top view"));return;}
        if(bTreeOnly&&Driver->Vehicle)Driver->ExitVehicle(false);
        TreesBefore=Driver->TreesAwakened;
        for(TActorIterator<ACRMonkey> It(GetWorld());It;++It)It->Destroy();
        FVector Direction,TreeLocation;
        if(bTreeOnly)
        {
            for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)It->Destroy();
            auto* Match=GetWorld()->GetGameState<ACRGameState>();
            Match->StartTime=Time-10;
            Direction=FVector::ForwardVector;
            TreeLocation=FVector(-2400,-3500,0);
            TreeLocation.Z=ACRBowl::HeightAt(TreeLocation)+2;
            const FTransform Transform(TreeLocation);
            TestOak=GetWorld()->SpawnActorDeferred<ACRDestructibleProp>(ACRDestructibleProp::StaticClass(),Transform);
            if(!TestOak.IsValid()){Fail(TEXT("Could not spawn destructible tree"));return;}
            TestOak->Kind=ECRPropKind::Tree;
            TestOak->IntactMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/Toy/Meshes/SM_T01_Oak.SM_T01_Oak"));
            TestOak->Tags.Add(TEXT("CR_TreeID_100001"));
            TestOak->FinishSpawning(Transform);
            if(!TestOak->IntactMesh){Fail(TEXT("Oak mesh missing"));return;}
        }
        else
        {
            ACRScenery* Scenery=nullptr;for(TActorIterator<ACRScenery> It(GetWorld());It;++It){Scenery=*It;break;}
            FTransform Tree;if(!Scenery||!Scenery->ToyTrees[0]->GetInstanceTransform(0,Tree,true)){Fail(TEXT("Missing tree collision"));return;}
            TreeLocation=Tree.GetLocation();
            Direction=TreeLocation.GetSafeNormal2D();
        }
        FVector P=TreeLocation-Direction*1000;P.Z=ACRBowl::HeightAt(P)+85;
        FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=GetWorld()->SpawnActor<ACRVehicle>(P,Direction.Rotation(),Spawn);Car->Configure(ECRVehicleKind::Nitro);Car->ParkOnGround();
        Driver->SetActorLocation(P-Direction*270+FVector(0,0,40));
        if(!Driver->Enter(Car.Get())){Fail(TEXT("Tree collision test entry"));return;}
        if(bTreeOnly)
        {
            Car->Collision->WakeAllRigidBodies();
            Car->Collision->SetPhysicsLinearVelocity(Direction*1350);
        }
        Key(EKeys::W,IE_Pressed);Stage=11;
    }
    if(Stage==11)
    {
        for(TActorIterator<ACRMonkey> It(GetWorld());It;++It)
        {
            if(It->PursuitTarget.Get()!=Driver||Driver->TreesAwakened<=TreesBefore)continue;
            if(bTreeOnly&&(!TestOak.IsValid()||TestOak->DamageStage!=3)){Fail(TEXT("The actual tree collision did not break the oak"));return;}
            const auto* Mesh=It->GetMesh()->GetSkeletalMeshAsset();
            if(!Mesh||Mesh->GetPathName()!=CRMonkeyAssets::Mesh){Fail(TEXT("Tree impact did not spawn the shared Monkey01 model"));return;}
            Key(EKeys::W,IE_Released);
            if(bTreeOnly)
            {
                UE_LOG(LogTemp,Display,TEXT("CR_MONKEY_TREE_COLLISION_OK actual car impact, pursuit, shared Monkey01 mesh"));
            }
            else
            {
                UE_LOG(LogTemp,Display,TEXT("CR_FREELOOK_OK imported mesh, animation, normal run, Shift, mouse orbit, Tab, menu, camera independence, aimed rocket, monkey entry, actual tree impact, wreck, third person only"));
            }
            FPlatformMisc::RequestExitWithStatus(false,0);Stage=12;return;
        }
    }
    if(Time>24)Fail(TEXT("Timeout"));
#endif
}
