#include "CRGame.h"
#include "CRBowl.h"
#include "CRMovement.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRVehicleHullTest,"CrashEscape.Gameplay.VehicleHullCollision",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRVehicleHullTest::RunTest(const FString&)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_HullTest")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);State->EndTime=1000;World->BeginPlay();State->HandleBeginPlay();World->SpawnActor<ACRBowl>();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto MakeCar=[&](FVector P,ECRVehicleKind Kind,FRotator R){auto* C=World->SpawnActor<ACRVehicle>(P,R,Spawn);C->Configure(Kind);C->ParkOnGround();return C;};
    auto MakeDriver=[&](ACRVehicle* Car){auto* D=World->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,-310,40),FRotator::ZeroRotator,Spawn);auto* AI=World->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Driver enters car"),D->Enter(Car));D->SetSteeringControls(true);return D;};
    auto* A=MakeCar(FVector(-1500,0,90),ECRVehicleKind::Magnet,FRotator::ZeroRotator);
    auto* B=MakeCar(FVector(1000,0,90),ECRVehicleKind::Armored,FRotator(0,180,0));
    auto* DA=MakeDriver(A);auto* DB=MakeDriver(B);auto* Move=DA->GetCharacterMovement();

    ++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);
    if(A->UsesRigidBody()&&B->UsesRigidBody())
    {
        TestTrue(TEXT("Occupied chassis keeps query and physics collision"),A->Collision->GetCollisionEnabled()==ECollisionEnabled::QueryAndPhysics&&B->Collision->GetCollisionEnabled()==ECollisionEnabled::QueryAndPhysics);
        TestTrue(TEXT("Occupied hull is simulated independently of character movement"),A->Collision->IsSimulatingPhysics()&&B->Collision->IsSimulatingPhysics());
        FCollisionQueryParams Q(SCENE_QUERY_STAT(RigidHullRegression),false,A);Q.AddIgnoredActor(DA);Q.AddIgnoredActor(DB);
        auto Sweep=[&](float Lane)
        {
            FHitResult H;FVector P=A->Collision->GetComponentLocation()+FVector(0,Lane,0);
            World->SweepSingleByObjectType(H,P,P+FVector(8000,0,0),FQuat::Identity,FCollisionObjectQueryParams(ECC_PhysicsBody),FCollisionShape::MakeBox(A->Collision->GetScaledBoxExtent()),Q);
            return H;
        };
        TestTrue(TEXT("High-speed head-on hull sweep catches occupied vehicle"),Sweep(0).GetActor()==B);
        B->SetActorRotation(FRotator(0,90,0),ETeleportType::TeleportPhysics);
        TestTrue(TEXT("Side collision uses the full rotated hull"),Sweep(0).GetActor()==B);
        TestFalse(TEXT("Clear parallel lane stays unblocked"),Sweep(1000).bBlockingHit);
        DB->ExitVehicle(false);DB->SetActorLocation(FVector(5000,3000,200));
        TestTrue(TEXT("Parked chassis remains collidable"),Sweep(0).GetActor()==B);
        B->SetActorRotation(FRotator(0,180,0),ETeleportType::TeleportPhysics);
        DA->SetActorTickEnabled(false);A->bCoasting=true;A->Collision->SetPhysicsLinearVelocity(FVector(1800,0,0));
        for(int I=0;I<180;++I){++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);}
        TestTrue(TEXT("Real Chaos contact damages both occupied and parked car"),A->ImpactCount>0&&B->ImpactCount>0&&A->Health<A->MaxHealth()&&B->Health<B->MaxHealth());
        TestTrue(TEXT("Contact keeps both cars driveable"),A->Health>A->MaxHealth()*.5f&&B->Health>B->MaxHealth()*.5f);
        TestTrue(TEXT("Car bodies do not stay interpenetrating"),FVector::Dist2D(A->GetActorLocation(),B->GetActorLocation())>A->Collision->GetScaledBoxExtent().X+B->Collision->GetScaledBoxExtent().X-8);
        World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);return true;
    }
    TestTrue(TEXT("Occupied chassis stays queryable"),A->Collision->GetCollisionEnabled()==ECollisionEnabled::QueryOnly&&B->Collision->GetCollisionEnabled()==ECollisionEnabled::QueryOnly);
    auto Reset=[&](FVector P){DA->SetActorLocation(P,false,nullptr,ETeleportType::TeleportPhysics);Move->StopMovementImmediately();};
    const float Z=DA->GetActorLocation().Z;
    FHitResult Hit;
    Move->MoveUpdatedComponent(FVector(8000,0,0),FQuat::Identity,true,&Hit);
    const float Gap=B->GetActorLocation().X-A->GetActorLocation().X;
    TestTrue(TEXT("Fast occupied head-on sweep blocks"),Hit.bBlockingHit&&Hit.GetActor()==B);
    TestTrue(TEXT("Full hulls stop before intersecting"),Gap>=A->Collision->GetScaledBoxExtent().X+B->Collision->GetScaledBoxExtent().X-.1f);
    const FVector Stopped=DA->GetActorLocation();Move->MoveUpdatedComponent(FVector(-200,0,0),FQuat::Identity,true,&Hit);
    TestTrue(TEXT("Driver can reverse away from contact"),DA->GetActorLocation().X<Stopped.X-190);

    Reset(FVector(-1500,0,Z));DB->SetActorRotation(FRotator(0,90,0));
    Move->MoveUpdatedComponent(FVector(8000,0,0),FQuat::Identity,true,&Hit);
    TestTrue(TEXT("Side impact hits occupied hull"),Hit.bBlockingHit&&Hit.GetActor()==B);
    TestTrue(TEXT("Side clearance uses rotated truck width"),B->GetActorLocation().X-A->GetActorLocation().X>=A->Collision->GetScaledBoxExtent().X+B->Collision->GetScaledBoxExtent().Y-.1f);

    Reset(FVector(-1500,1000,Z));Move->MoveUpdatedComponent(FVector(3000,0,0),FQuat::Identity,true,&Hit);
    TestTrue(TEXT("Clear parallel lane is not falsely blocked"),DA->GetActorLocation().X>1490);

    Reset(FVector(-1500,0,Z));DB->ExitVehicle(false);DB->SetActorLocation(FVector(5000,3000,Z));
    Move->MoveUpdatedComponent(FVector(8000,0,0),FQuat::Identity,true,&Hit);
    TestTrue(TEXT("Parked vehicle also blocks full hull"),Hit.bBlockingHit&&Hit.GetActor()==B);

    Reset(FVector(-1500,0,Z));B->SetActorLocation(FVector(-1500,A->Collision->GetScaledBoxExtent().Y+B->Collision->GetScaledBoxExtent().Y+15,75));B->SetActorRotation(FRotator::ZeroRotator);
    Move->MoveUpdatedComponent(FVector::ZeroVector,FRotator(0,90,0).Quaternion(),false,&Hit);
    TestTrue(TEXT("Turning cannot rotate the chassis through a neighbour"),DA->GetActorQuat().Equals(FQuat::Identity,.01f));

    B->SetActorLocation(FVector(1000,0,75));B->SetActorRotation(FRotator(0,180,0));B->ParkOnGround();DB->SetActorLocation(B->GetActorLocation()+FVector(0,-310,40));TestTrue(TEXT("Second driver re-enters"),DB->Enter(B));
    Reset(FVector(-1500,0,Z));DA->GetController()->SetControlRotation(FRotator::ZeroRotator);DB->GetController()->SetControlRotation(FRotator(0,180,0));
    for(int32 Frame=0;Frame<250&&A->ImpactCount==0;++Frame){DA->AddMovementInput(FVector::ForwardVector,1,true);++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);}
    TestTrue(TEXT("Actual driving contact damages both cars"),A->ImpactCount==1&&B->ImpactCount==1&&A->Health<A->MaxHealth()&&B->Health<B->MaxHealth());
    TestTrue(TEXT("Actual contact preserves both cars and drivers"),A->Health>A->MaxHealth()*.8f&&B->Health>B->MaxHealth()*.8f&&DA->Vehicle==A&&DB->Vehicle==B);
    TestTrue(TEXT("Real movement stops before body overlap"),B->GetActorLocation().X-A->GetActorLocation().X>=A->Collision->GetScaledBoxExtent().X+B->Collision->GetScaledBoxExtent().X-2.f);
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);return true;
}
#endif
