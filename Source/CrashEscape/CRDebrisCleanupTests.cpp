#include "CRGame.h"
#include "CRPersistentDebris.h"
#include "CRBombShard.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDebrisCleanupTest,"CrashEscape.Physics.DebrisCleanup",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDebrisCleanupTest::RunTest(const FString&)
{
    UWorld* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=10000;State->StartTime=-10;W->BeginPlay();State->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* Ground=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Ground);Ground->SetBoxExtent(FVector(20000,20000,30));Ground->SetWorldLocation(FVector(0,0,-30));Ground->SetCollisionProfileName(TEXT("BlockAll"));Ground->SetMobility(EComponentMobility::Static);Ground->RegisterComponent();
    auto Tick=[&](float Seconds){for(int I=0;I<int(Seconds*30);++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/30);}};
    auto* Piece=W->SpawnActor<ACRBombShard>(FVector(5000,0,150),FRotator::ZeroRotator);
    Piece->Asset=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));Piece->Launch(FVector::ZeroVector,FVector::ZeroVector);Tick(1);
    TestTrue(TEXT("Launched debris receives finite cleanup"),Piece->ActorHasTag(TEXT("CR_DebrisCleanup")));
    TestEqual(TEXT("Fragment continues to block vehicles"),Piece->Body->GetCollisionResponseToChannel(ECC_GameTraceChannel1),ECR_Block);
    TWeakObjectPtr<AActor> Short=W->SpawnActor<AActor>();CRDebris::Schedule(Short.Get(),.2f);Tick(.4f);
    TestTrue(TEXT("Expired debris is removed by world timer"),!Short.IsValid()||Short->IsActorBeingDestroyed());
    auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,150),FRotator::ZeroRotator);Car->SetActorTickEnabled(false);Car->Collision->SetSimulatePhysics(false);
    TWeakObjectPtr<AActor> Support=W->SpawnActor<AActor>(Car->GetActorLocation(),FRotator::ZeroRotator);
    // A component gives the generic support a real transform.
    auto* Root=NewObject<UBoxComponent>(Support.Get());Support->SetRootComponent(Root);Root->RegisterComponent();Support->SetActorLocation(Car->GetActorLocation());
    CRDebris::Schedule(Support.Get(),.2f);Tick(.5f);
    TestTrue(TEXT("Cleanup postpones a fragment underneath a live car"),Support.IsValid()&&!Support->IsActorBeingDestroyed());
    Tick(25);
    TestTrue(TEXT("A parked car cannot retain clutter forever"),!Support.IsValid()||Support->IsActorBeingDestroyed());
    TWeakObjectPtr<AActor> MovingAway=W->SpawnActor<AActor>();CRDebris::Schedule(MovingAway.Get(),.2f);Tick(.5f);Car->SetActorLocation(FVector(8000,0,150));Tick(3.2f);
    TestTrue(TEXT("Deferred debris clears after the vehicle leaves"),!MovingAway.IsValid()||MovingAway->IsActorBeingDestroyed());
    TestTrue(TEXT("Wrecks outlive large panels and small scraps"),CRDebris::Lifetime(0,true)>CRDebris::Lifetime(150)&&CRDebris::Lifetime(150)>CRDebris::Lifetime(30));
    TWeakObjectPtr<ACRBombShard> ActualPiece=Piece;TestTrue(TEXT("Medium fragment remains physical for at least thirty seconds"),ActualPiece.IsValid()&&!ActualPiece->IsActorBeingDestroyed());
    Tick(120);TestTrue(TEXT("Real launched fragment is eventually removed"),!ActualPiece.IsValid()||ActualPiece->IsActorBeingDestroyed());
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
