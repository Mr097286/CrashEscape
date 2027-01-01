#include "CRGame.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBotCombatTest,"CrashEscape.AI.CombatApproach",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBotCombatTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_BotCombat")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);
    auto* D=W->SpawnActor<ACRDriver>(FVector(0,-250,100),FRotator::ZeroRotator,P);W->SpawnActor<AAIController>()->Possess(D);TestTrue(TEXT("Bot enters"),D->Enter(C));
    auto* E=W->SpawnActor<ACRDriver>(FVector(600,0,100),FRotator::ZeroRotator,P);W->SpawnActor<AAIController>()->Possess(E);
    C->Collision->SetPhysicsLinearVelocity(FVector(1100,0,0));D->ThinkVehicleAI();
    TestTrue(TEXT("Combat approach does not brake before reaching opponent"),C->ThrottleInput>.8f);
    D->DriveBotTo(E->GetActorLocation(),100);
    TestTrue(TEXT("Normal arrival still slows before a repair or pickup destination"),C->ThrottleInput<0);
    E->SetActorLocation(FVector(6000,0,100));S->bOvertime=true;D->ThinkVehicleAI();
    TestTrue(TEXT("Final-stage bot actively pursues a distant survivor"),D->AITarget.Get()==E&&C->ThrottleInput>.8f);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBotStallRecovery,"CrashEscape.AI.StallRecovery",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBotStallRecovery::RunTest(const FString&)
{
    auto* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_BotStall")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();
    World->SetGameState(State);State->StartTime=-10;State->EndTime=10000;World->BeginPlay();State->HandleBeginPlay();
    auto StaticBox=[&](FVector Position,FVector Extent)
    {
        auto* Actor=World->SpawnActor<AActor>();
        auto* Box=NewObject<UBoxComponent>(Actor);
        Actor->SetRootComponent(Box);Box->SetBoxExtent(Extent);Box->SetWorldLocation(Position);
        Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetMobility(EComponentMobility::Static);Box->RegisterComponent();
    };
    StaticBox(FVector(0,0,-25),FVector(10000,10000,25));
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Car=World->SpawnActor<ACRVehicle>(FVector(0,0,110),FRotator::ZeroRotator,Params);
    Car->Configure(ECRVehicleKind::Tesak);Car->ParkOnGround();
    auto* Driver=World->SpawnActor<ACRDriver>(FVector(0,-260,120),FRotator::ZeroRotator,Params);
    World->SpawnActor<AAIController>()->Possess(Driver);
    TestTrue(TEXT("Driver seated for stall fixture"),Driver->Enter(Car));
    Car->SetActorTickEnabled(false);
    Car->Collision->SetEnableGravity(false);
    Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
    auto Tick=[&](int32 Frames)
    {
        for(int32 I=0;I<Frames;++I){++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);}
    };
    Tick(1);
    const FVector Goal(2400,0,100);
    Driver->DriveBotTo(Goal,0,false);
    Tick(123);
    Car->GroundedWheels=0;
    Driver->DriveBotTo(Goal,0,false);
    TestTrue(TEXT("Stationary bot with zero wheel support reaches physical recovery"),Driver->BotStuckEvents==1&&Car->RecoveryReadyAt>World->GetTimeSeconds());

    const FVector RepairStart=Car->GetActorLocation();
    Car->RecoveryReadyAt=0;
    Car->GroundedWheels=2;
    Driver->AbandonBotRepair(false);
    Tick(123);
    Driver->AbandonBotRepair(false);
    Driver->bBot=true;
    Driver->DriveBotTo(Goal,0,false);
    Driver->bBot=false;
    TestTrue(TEXT("Changing repair plans still frees a bot high-centred on two tyres"),
        Driver->BotStuckEvents==2&&FVector::Dist2D(RepairStart,Car->GetActorLocation())>250);

    const FVector Blocked(-980,0,Car->GetActorLocation().Z);
    StaticBox(FVector(-1000,0,120),FVector(14,400,120));
    Car->SetActorLocation(Blocked,false,nullptr,ETeleportType::TeleportPhysics);
    Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
    Car->RecoveryReadyAt=0;
    const float Health=Car->Health;
    TestTrue(TEXT("Embedded car can retreat to the original side of the wall"),Car->RecoverUpright()&&Car->GetActorLocation().X>Blocked.X+250);
    TestEqual(TEXT("Recovery keeps vehicle damage"),Car->Health,Health);

    World->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
