#include "CRGame.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBikeTest,"CrashEscape.Physics.BikeRegression",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBikeTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_BikeRegression")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=100000;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(50000,50000,25));B->SetCollisionProfileName(TEXT("BlockAll"));B->RegisterComponent();B->SetWorldLocation(FVector(0,0,-25));
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int FPS:{30,60,120})
    {
        auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/FPS);};
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,110),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Bike);C->ParkOnGround();Tick();
        TestEqual(TEXT("Parked bike reports two wheels"),int(C->GroundedWheels),2);
        auto* D=W->SpawnActor<ACRDriver>(FVector(0,-220,120),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Rider mounts bike"),D->Enter(C));
        for(int I=0;I<FPS;++I){C->SetDriveInput(0,0);Tick();}
        const FVector Start=C->GetActorLocation();
        for(int I=0;I<FPS*3;++I){C->DriveToward(FVector(-1,0,0));Tick();}
        AddInfo(FString::Printf(TEXT("BIKE_REVERSE fps=%d x=%.1f y=%.1f yaw=%.2f"),FPS,C->GetActorLocation().X-Start.X,C->GetActorLocation().Y-Start.Y,C->GetActorRotation().Yaw));
        TestTrue(TEXT("Straight reverse does not apply full steering"),C->GetActorLocation().X<Start.X-700&&FMath::Abs(C->GetActorLocation().Y-Start.Y)<80&&FMath::Abs(C->GetActorRotation().Yaw)<5);
        C->SetActorLocation(FVector(0,0,110),false,nullptr,ETeleportType::TeleportPhysics);C->SetActorRotation(FRotator::ZeroRotator,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        int Gears=0;float Top=0;for(int I=0;I<FPS*10;++I){C->SetDriveInput(1,0);Tick();Gears|=1<<FMath::Max(0,C->CurrentGear);Top=FMath::Max(Top,float(C->GetVelocity().Size2D()));if(C->GetActorLocation().X>7000)C->SetActorLocation(FVector(0,0,C->GetActorLocation().Z),false,nullptr,ETeleportType::TeleportPhysics);}
        TestTrue(TEXT("Bike reaches all five gears and road speed"),(Gears&62)==62&&Top>2500);TestTrue(TEXT("Straight riding keeps both wheels planted"),C->GroundedWheels==2&&C->GetActorUpVector().Z>.95);
        for(int I=0;I<FPS*2;++I){C->SetDriveInput(.6f,.45f);Tick();}
        TestTrue(TEXT("High-speed bend does not flip the bike"),C->GetActorUpVector().Z>.6&&C->Health>C->MaxHealth()*.97f);
        TestTrue(TEXT("Both visible wheels remain attached"),C->MissingMechanicalWheels()==0);
        AddInfo(FString::Printf(TEXT("BIKE_DRIVE fps=%d top_kmh=%.1f gear=%d up=%.3f hp=%.1f"),FPS,Top*.036f,C->CurrentGear,C->GetActorUpVector().Z,C->Health));
        D->ExitVehicle(false);TestTrue(TEXT("Rider dismounts alive"),D->Vehicle==nullptr&&!D->bDead);D->SetActorLocation(C->GetActorLocation()+FVector(0,-200,20));TestTrue(TEXT("Rider can remount"),D->Enter(C));
        D->Destroy();C->Destroy();AI->Destroy();Tick();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
