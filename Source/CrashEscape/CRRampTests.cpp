#include "CRGame.h"
#include "CRBowl.h"
#include "CRMovement.h"
#include "CRScenery.h"
#include "AIController.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRampMotionTest,"CrashEscape.Gameplay.RampMomentum",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRampMotionTest::RunTest(const FString&)
{
    auto* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_RampTest")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);State->EndTime=1000;World->BeginPlay();State->HandleBeginPlay();
    auto* Floor=World->SpawnActor<AActor>();auto* Ground=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Ground);Ground->SetBoxExtent(FVector(18000,10000,25));Ground->SetWorldLocation(FVector(0,0,-25));Ground->SetCollisionProfileName(TEXT("BlockAll"));Ground->RegisterComponent();
    auto* Ramp=World->SpawnActor<AActor>();auto* Mesh=NewObject<UProceduralMeshComponent>(Ramp);Ramp->SetRootComponent(Mesh);Mesh->RegisterComponent();
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->bUseComplexAsSimpleCollision=false;
    const TArray<FVector> V={{0,-650,2},{1200,-650,402},{1200,650,402},{0,650,2},{0,-650,-20},{1200,-650,-20},{1200,650,-20},{0,650,-20}};
    const TArray<int32> I={0,1,2,0,2,3,4,6,5,4,7,6,0,4,5,0,5,1,3,2,6,3,6,7,0,3,7,0,7,4,1,5,6,1,6,2};
    Mesh->CreateMeshSection(0,V,I,TArray<FVector>(),TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>(),false);Mesh->AddCollisionConvexMesh(V);
    auto Tick=[&](){++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);};for(int32 i=0;i<90;++i)Tick();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    float Rolls[3]={};float Rises[3]={};
    for(int32 Trial=0;Trial<3;++Trial)
    {
        const float Yaw=Trial==0?0.f:Trial==1?12.f:-12.f;
        const FVector Direction=FRotator(0,Yaw,0).Vector();const FVector Start=FVector(0,0,90)-Direction*10000;
        auto* Car=World->SpawnActor<ACRVehicle>(Start,FRotator(0,Yaw,0),Spawn);Car->Configure(ECRVehicleKind::Nitro);Car->ParkOnGround();
        auto* D=World->SpawnActor<ACRDriver>(Start+FVector(0,-250,20),FRotator(0,Yaw,0),Spawn);auto* AI=World->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Enter test car"),D->Enter(Car));
        auto* Move=D->GetCharacterMovement();bool Flew=false,Landed=false;float LaunchZ=0,PeakZ=0,LaunchX=0,AirTime=0,InitialSpeed=0;
        for(int32 Frame=0;Frame<900;++Frame)
        {
            D->AddMovementInput(Direction,1,true);Tick();const FVector P=D->GetActorLocation();
            if(!Flew&&Car->GroundedWheels==0&&P.X>700)
            {
                Flew=true;LaunchZ=PeakZ=P.Z;LaunchX=P.X;InitialSpeed=Car->GetVelocity().Z;Rolls[Trial]=Car->GetActorRotation().Roll;
            }
            if(Flew&&!Landed)
            {
                PeakZ=FMath::Max(PeakZ,float(P.Z));AirTime+=1.f/60;
                if(Car->GroundedWheels>0)Landed=true;
            }
            if(Landed)break;
        }
        Rises[Trial]=PeakZ-LaunchZ;
        AddInfo(FString::Printf(TEXT("Ramp yaw %.0f: launchX %.1f Z-speed %.1f rise %.1f air %.2f roll %.2f"),Yaw,LaunchX,InitialSpeed,Rises[Trial],AirTime,Rolls[Trial]));
        TestTrue(TEXT("Ramp supplies positive takeoff velocity without jump input"),Flew&&InitialSpeed>100);
        TestTrue(TEXT("Car rises beyond the lip before descending"),Rises[Trial]>10);
        TestTrue(TEXT("Flight ends in a real landing"),Landed&&AirTime>.35f&&AirTime<3.f);
        D->Destroy();Car->Destroy();AI->Destroy();
    }
    TestTrue(TEXT("Opposite diagonal approaches bank in opposite directions"),Rolls[1]*Rolls[2]<-.3f);
    TestTrue(TEXT("Straight ramp does not introduce sideways rotation"),FMath::Abs(Rolls[0])<2);
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRGarageContactTest,"CrashEscape.Gameplay.GarageContact",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRGarageContactTest::RunTest(const FString&)
{
    auto* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_GarageTest")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);State->EndTime=1000;World->BeginPlay();State->HandleBeginPlay();World->SpawnActor<ACRBowl>();
    auto* Garage=World->SpawnActor<AStaticMeshActor>();auto* Wall=Garage->GetStaticMeshComponent();Wall->SetMobility(EComponentMobility::Movable);
    Wall->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/Toy/Meshes/SM_P06_Garage.SM_P06_Garage")));Wall->SetCollisionProfileName(TEXT("BlockAll"));Wall->SetCollisionObjectType(ECC_WorldStatic);
    // A command-line test can finish its simulated seconds before an async mesh
    // finishes compiling. Access render data to wait before probing collision.
    Wall->GetStaticMesh()->GetRenderData();Wall->RecreatePhysicsState();
    Wall->CanCharacterStepUpOn=ECB_No;Wall->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable,0));
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int32 Side=0;Side<4;++Side)
    {
        const FVector Out=FRotator(0,Side*90,0).Vector(),Start=Out*1500+FVector(0,0,90);
        auto* Car=World->SpawnActor<ACRVehicle>(Start,(-Out).Rotation(),Spawn);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        auto* D=World->SpawnActor<ACRDriver>(Start+FVector(0,0,200),(-Out).Rotation(),Spawn);auto* AI=World->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Enter pickup for garage impact"),D->Enter(Car));
        float MaxZ=0;
        for(int32 Frame=0;Frame<240&&Car->ImpactCount==0;++Frame)
        {D->AddMovementInput(-Out,1,true);++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);MaxZ=FMath::Max(MaxZ,float(D->GetActorLocation().Z-ACRBowl::HeightAt(D->GetActorLocation())));}
        AddInfo(FString::Printf(TEXT("Garage contact side %d position %s speed %.1f health %.1f hits %d"),Side,*D->GetActorLocation().ToString(),D->GetVelocity().Size2D(),Car->Health,Car->ImpactCount));
        TestTrue(TEXT("Garage wall registers a bumper impact"),Car->ImpactCount>0);
        TestTrue(TEXT("Vehicle cannot climb the garage wall"),MaxZ<130);
        D->ExitVehicle(false);
        TestTrue(TEXT("Can leave the car after garage impact"),!D->Vehicle);
        TestTrue(TEXT("Parked pickup returns to terrain, not a garage ledge"),Car->GetActorLocation().Z-ACRBowl::HeightAt(Car->GetActorLocation())<100);
        AddInfo(FString::Printf(TEXT("Garage side %d: max chassis height %.1f parked %.1f"),Side,MaxZ,Car->GetActorLocation().Z));
        Car->Destroy();D->Destroy();AI->Destroy();
    }
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);return true;
}
#endif
