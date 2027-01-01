#include "CRGame.h"
#include "CRPhaseEcho.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRLifecycleTest,"CrashEscape.Gameplay.LifecycleSafety",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRLifecycleTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_Lifecycle")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    auto Solid=[&](FVector P,FVector E,bool Support=false){auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(E);B->SetWorldLocation(P);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetMobility(EComponentMobility::Static);if(Support)B->ComponentTags.Add(TEXT("CR_PhaseSupport"));B->RegisterComponent();return A;};
    Solid(FVector(0,0,-25),FVector(50000,50000,25),true);
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);C->ParkOnGround();
    auto* D=W->SpawnActor<ACRDriver>(FVector(0,-250,100),FRotator::ZeroRotator,P);auto* PC=W->SpawnActor<APlayerController>();PC->Possess(D);
    auto Enter=[&](){D->SetActorLocation(C->GetActorLocation()+FVector(0,-250,40));return D->Enter(C);};
    auto Tick=[&](int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    TestTrue(TEXT("Driver enters under bridge"),Enter());auto* Bridge=Solid(FVector(0,0,600),FVector(1800,1800,25),true);D->ExitVehicle(false);
    TestTrue(TEXT("Exit stays below bridge instead of teleporting onto roof"),!D->Vehicle&&D->GetActorLocation().Z<160);Bridge->Destroy();
    TestTrue(TEXT("Driver reenters before wall exit"),Enter());auto* Wall=Solid(FVector(0,145,125),FVector(400,12,125));D->ExitVehicle(false);
    TestTrue(TEXT("Exit cannot teleport through a thin wall"),!D->Vehicle&&D->GetActorLocation().Y<0);Wall->Destroy();
    TestTrue(TEXT("Driver reenters before disconnect"),Enter());D->DriveVehicle(1,.5,true);D->Destroy();
    TestTrue(TEXT("Disconnect immediately frees vehicle"),C->Driver==nullptr&&C->IsAvailable());
    TestTrue(TEXT("Disconnect clears throttle steering and handbrake"),C->ThrottleInput==0&&C->SteeringInput==0&&!C->bHandbrake);
    // A second car can occupy the most recent clear position at phase expiry.
    // Earlier positions actually driven through must remain available as fallback.
    C->Destroy();PC->Destroy();Tick(1);
    C=W->SpawnActor<ACRVehicle>(FVector(1000,5000,100),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);C->ParkOnGround();
    D=W->SpawnActor<ACRDriver>(FVector(1000,4750,100),FRotator::ZeroRotator,P);PC=W->SpawnActor<APlayerController>();PC->Possess(D);TestTrue(TEXT("Phase driver enters"),Enter());Tick(2);
    TestTrue(TEXT("Phase starts in clear space"),C->PhaseEcho->Activate());const FVector FirstSafe=C->GetActorLocation();
    C->SetActorLocation(FVector(1700,5000,75),false,nullptr,ETeleportType::TeleportPhysics);Tick(1);
    Solid(FVector(2050,5000,150),FVector(580,350,150));C->SetActorLocation(FVector(2400,5000,75),false,nullptr,ETeleportType::TeleportPhysics);C->PhaseEcho->EndsAt=D->Time()+.01f;Tick(2);
    TestFalse(TEXT("Occupied last position cannot strand phase indefinitely"),C->IsPhasing());
    TestTrue(TEXT("Phase returns to earlier driven position without rising"),FVector::Dist(C->GetActorLocation(),FirstSafe)<20);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
