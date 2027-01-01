#include "CRGame.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void ACRController::JumpKartSmokeTick(float Delta)
{
#if !UE_BUILD_SHIPPING
    const bool Smoke=FParse::Param(FCommandLine::Get(),TEXT("CRKartSmoke"));
    const bool Demo=FParse::Param(FCommandLine::Get(),TEXT("CRKartDemo"));
    if((!Smoke&&!Demo)||bMenuMap)return;
    auto* Driver=Cast<ACRDriver>(GetPawn());if(!Driver)return;
    static int32 Stage=0;static float At=0;static bool RollingShot=false;static TWeakObjectPtr<ACRVehicle> Car;
    const float Time=GetWorld()->GetTimeSeconds();
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),Name),true,false);};
    auto Key=[&](FKey Code,EInputEvent Event){InputKey(FInputKeyEventArgs::CreateSimulated(Code,Event,Event==IE_Released?0.f:1.f));};
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_KART_SMOKE_FAILED stage=%d %s"),Stage,Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    if(Stage==0&&Time>.7f)
    {
        for(TActorIterator<ACRBoss> It(GetWorld());It;++It)It->Destroy();
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)It->Destroy();
        FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Driver->SetActorLocation(FVector(-1200,-260,110));Driver->SetActorRotation(FRotator::ZeroRotator);
        Car=GetWorld()->SpawnActor<ACRVehicle>(FVector(-1200,0,90),FRotator::ZeroRotator,Spawn);Car->Configure(ECRVehicleKind::Jumper);Car->ParkOnGround();
        for(int32 i=0;i<2;++i){auto* Spare=GetWorld()->SpawnActor<ACRVehicle>(FVector(-1000,650+i*650,90),FRotator::ZeroRotator,Spawn);Spare->Configure(ECRVehicleKind::Jumper);Spare->ParkOnGround();}
        auto* Wall=GetWorld()->SpawnActor<AStaticMeshActor>(FVector(0,0,150),FRotator::ZeroRotator,Spawn);
        Wall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
        Wall->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        Wall->SetActorScale3D(FVector(1,16,3));Wall->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
        GetWorld()->GetGameState<ACRGameState>()->EndTime=Time+3600;
        ChaseYaw=-40;ChasePitch=-15;bCameraReady=false;Stage=1;
        if(!Car->HasJumpKartModel()){Fail(TEXT("Model missing"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_KART_TEST_READY 3 cars, collision barrier"));
        if(Demo)return;
        if(!Driver->Enter(Car.Get())){Fail(TEXT("Cannot enter"));return;}
    }
    if(Demo)return;
    if(Stage==1&&Time>1.2f){ChaseYaw=90;ChasePitch=-8;}
    if(Stage==1&&Time>2){Shot(TEXT("user-kart-game.png"));Stage=2;}
    if(Stage==2&&Time>2.4){Key(EKeys::W,IE_Pressed);Stage=3;}
    if(Stage==3&&!RollingShot&&Time>2.9f&&!Car->DetachedModules){Shot(TEXT("user-kart-rolling.png"));RollingShot=true;}
    if(Stage==3&&Car->DetachedModules)
    {
        Key(EKeys::W,IE_Released);Driver->GetCharacterMovement()->StopMovementImmediately();
        if(Car->Health<=0){Fail(TEXT("One impact destroyed the whole car"));return;}
        At=Time;Stage=4;
    }
    if(Stage==4&&Time>At+.3){Shot(TEXT("user-kart-impact.png"));At=Time;Stage=5;}
    if(Stage==5&&Time>At+1.1){Car->Damage(25,Car->GetActorTransform().TransformPosition(FVector(-135,-120,0)));At=Time;Stage=6;}
    if(Stage==6&&Time>At+.7){Shot(TEXT("user-kart-damaged.png"));At=Time;Stage=7;}
    if(Stage==7&&Time>At+1.1){Car->Damage(1000);At=Time;Stage=8;}
    if(Stage==8&&Time>At+.4){Shot(TEXT("user-kart-wreck.png"));At=Time;Stage=9;}
    if(Stage==9&&Time>At+1)
    {
        if(Driver->Vehicle||Driver->bDead){Fail(TEXT("Wreck ejection failed"));return;}
        if(!Car->JumpKartChassis->IsVisible()||!Car->JumpKartParts[1]->IsVisible()){Fail(TEXT("Wreck body must stay closed"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_KART_SMOKE_OK imported model, real collision, staged breakup, ejection"));FPlatformMisc::RequestExitWithStatus(false,0);
    }
    if(Time>20)Fail(TEXT("Timeout"));
#endif
}
