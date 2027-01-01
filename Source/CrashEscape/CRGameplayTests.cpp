#include "CRGame.h"
#include "CRBowl.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRVehicleSurvivalTest,"CrashEscape.Gameplay.VehicleSurvival",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRVehicleSurvivalTest::RunTest(const FString& Parameters)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_TestWorld")));
    FWorldContext& Context=GEngine->CreateNewWorldContext(EWorldType::Game); Context.SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>(); World->SetGameState(State); State->EndTime=240;
    World->BeginPlay(); State->HandleBeginPlay();
    World->SpawnActor<ACRBowl>();
    FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Driver=World->SpawnActor<ACRDriver>(FVector(0,-250,105),FRotator::ZeroRotator,Spawn);
    auto* Rival=World->SpawnActor<ACRDriver>(FVector(0,250,105),FRotator::ZeroRotator,Spawn);
    auto* Car=World->SpawnActor<ACRVehicle>(FVector(0,0,80),FRotator::ZeroRotator,Spawn);
    Car->Configure(ECRVehicleKind::Nitro);
    TestTrue(TEXT("Nearby person enters available car"),Driver->Enter(Car));
    TestTrue(TEXT("Car and occupant agree"),Driver->Vehicle==Car && Car->Driver==Driver);
    TestFalse(TEXT("A seated driver cannot take part in rigid-body collision"),Driver->GetActorEnableCollision());
    TestEqual(TEXT("A seated driver's capsule is disabled"),Driver->GetCapsuleComponent()->GetCollisionEnabled(),ECollisionEnabled::NoCollision);
    TestFalse(TEXT("The seated capsule has no Chaos body"),Driver->GetCapsuleComponent()->IsPhysicsStateCreated());
    TestEqual(TEXT("A seated driver's skeletal mesh is disabled"),Driver->GetMesh()->GetCollisionEnabled(),ECollisionEnabled::NoCollision);
    TArray<FOverlapResult> Occupants;
    World->OverlapMultiByObjectType(Occupants,Driver->GetActorLocation(),FQuat::Identity,
        FCollisionObjectQueryParams(ECC_Pawn),FCollisionShape::MakeSphere(65.f),FCollisionQueryParams(SCENE_QUERY_STAT(SeatedDriverRegression)));
    TestFalse(TEXT("A seated driver is absent from pawn overlaps"),Occupants.ContainsByPredicate(
        [Driver](const FOverlapResult& Overlap){return Overlap.GetActor()==Driver;}));
    TestFalse(TEXT("Another player cannot steal an occupied car"),Rival->Enter(Car));
    Driver->Kill(); TestFalse(TEXT("Car protects the person from direct elimination"),Driver->bDead);
    auto* AI=World->SpawnActor<AAIController>(); AI->Possess(Driver);
    Driver->HeldAbility=ECRPickupKind::Boost;Driver->UseAbility(FVector(1000,0,0));
    TestTrue(TEXT("Nitro grants temporary boost"),Driver->BoostUntil>Driver->Time());
    const float Ready=Driver->AbilityReady;
    Driver->UseAbility(FVector(1000,0,0)); TestEqual(TEXT("Repeated ability cannot extend cooldown"),Driver->AbilityReady,Ready);
    Car->Damage(1000);
    TestTrue(TEXT("Lethal damage starts the hidden three-second escape window"),Car->IsCritical() &&
        FMath::IsNearlyEqual(Car->CriticalExplodesAt-Driver->Time(),3.f,.01f) && Driver->Vehicle==Car && Car->Driver==Driver);
    TestTrue(TEXT("A burning car cannot be reused"),Car->Health==0 && !Car->IsAvailable());
    Driver->ExitVehicle(false);
    TestTrue(TEXT("Leaving the burning car releases a living person"),!Driver->bDead && !Driver->Vehicle && !Car->Driver);
    TestTrue(TEXT("Escaping restores pedestrian collision"),Driver->GetActorEnableCollision());
    TestTrue(TEXT("The escaped pedestrian's capsule has a Chaos body"),Driver->GetCapsuleComponent()->IsPhysicsStateCreated());
    TestTrue(TEXT("The escaped pedestrian's capsule supports queries"),CollisionEnabledHasQuery(Driver->GetCapsuleComponent()->GetCollisionEnabled()));
    TestTrue(TEXT("Escaping grants brief pedestrian protection"),Driver->ProtectedUntil>Driver->Time());
    Driver->Kill(); TestFalse(TEXT("Protection blocks instant repeat kill"),Driver->bDead);
    auto* Spare=World->SpawnActor<ACRVehicle>(FVector(1500,0,80),FRotator::ZeroRotator,Spawn);
    TestFalse(TEXT("Server rejects remote entry"),Driver->Enter(Spare));
    Driver->SetActorLocation(FVector(1500,-250,105));
    TestTrue(TEXT("Survivor can enter another car"),Driver->Enter(Spare));
    Driver->ExitVehicle(false);
    TestTrue(TEXT("Voluntary exit releases intact vehicle"),!Driver->Vehicle && Spare->IsAvailable());
    TestTrue(TEXT("Voluntary exit restores pedestrian collision"),Driver->GetActorEnableCollision());
    TestTrue(TEXT("The exit capsule supports pedestrian queries"),CollisionEnabledHasQuery(Driver->GetCapsuleComponent()->GetCollisionEnabled()));
    Driver->ProtectedUntil=0; Driver->Kill();
    TestTrue(TEXT("Exposed person can be eliminated"),Driver->bDead);
    TestFalse(TEXT("Eliminated person cannot reenter"),Driver->Enter(Spare));
    State->bOver=true; const float Health=Spare->Health; Spare->Damage(30);
    TestEqual(TEXT("Round end freezes vehicle damage"),Spare->Health,Health);
    World->EndPlay(EEndPlayReason::Quit); GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRStartingSeatCollision,"CrashEscape.Gameplay.StartingSeatCollision",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRStartingSeatCollision::RunTest(const FString&)
{
    auto* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_StartingSeat")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();
    World->SetGameState(State);
    State->EndTime=240;

    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Car=World->SpawnActor<ACRVehicle>(FVector(0,0,240),FRotator::ZeroRotator,Spawn);
    auto* Driver=World->SpawnActor<ACRDriver>(FVector(0,250,240),FRotator::ZeroRotator,Spawn);
    TestFalse(TEXT("An authored car has not enabled its rigid body before BeginPlay"),Car->UsesRigidBody());
    TestTrue(TEXT("Round setup can seat a driver before the car begins play"),Driver->Enter(Car));
    TestTrue(TEXT("The pre-physics seat uses the legacy attachment"),Car->GetAttachParentActor()==Driver);

    World->BeginPlay();
    State->HandleBeginPlay();
    TestTrue(TEXT("Car starts physics without losing its assigned driver"),Car->UsesRigidBody() &&
        Car->Driver==Driver && Driver->Vehicle==Car && !Car->GetAttachParentActor());
    TestFalse(TEXT("Starting the rigid car immediately disables the seated actor collision"),Driver->GetActorEnableCollision());
    TestFalse(TEXT("Starting the rigid car removes its occupant's capsule from Chaos"),Driver->GetCapsuleComponent()->IsPhysicsStateCreated());

    World->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
