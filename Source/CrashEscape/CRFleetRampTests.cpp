#include "CRGame.h"
#include "CRMovingFleetData.h"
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
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetRampTest,"CrashEscape.Gameplay.FleetRampEntries",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFleetRampTest::RunTest(const FString&)
{
    auto* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_FleetRampTest")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);State->EndTime=1000;World->BeginPlay();State->HandleBeginPlay();
    // Keep the approach level: the real bowl has a bank at the longer run-up's start.
    auto* Floor=World->SpawnActor<AActor>();auto* Ground=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Ground);
    Ground->SetBoxExtent(FVector(18000,10000,25));Ground->SetWorldLocation(FVector(0,0,-25));Ground->SetCollisionProfileName(TEXT("BlockAll"));Ground->SetMobility(EComponentMobility::Static);Ground->RegisterComponent();
    auto* Ramp=World->SpawnActor<AActor>();auto* Mesh=NewObject<UProceduralMeshComponent>(Ramp);Ramp->SetRootComponent(Mesh);Mesh->RegisterComponent();
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->bUseComplexAsSimpleCollision=false;
    // A drivable ramp meets the road. The old 38 cm vertical entry wall
    // tested a curb strike, and seven seconds could not cover a heavy car's 100 m run-up.
    const TArray<FVector> V={{0,-650,0},{1200,-650,402},{1200,650,402},{0,650,0},{0,-650,-20},{1200,-650,-20},{1200,650,-20},{0,650,-20}};
    const TArray<int32> I={0,1,2,0,2,3,4,6,5,4,7,6,0,4,5,0,5,1,3,2,6,3,6,7,0,3,7,0,7,4,1,5,6,1,6,2};
    Mesh->CreateMeshSection(0,V,I,TArray<FVector>(),TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>(),false);Mesh->AddCollisionConvexMesh(V);
    auto Tick=[&](){++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);};for(int32 i=0;i<90;++i)Tick();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    constexpr int Half=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)*3,Trials=Half*2;
    float Rolls[Trials]={};float Rises[Trials]={};
    for(int32 Trial=0;Trial<Trials;++Trial)
    {
        const bool FullRunup=Trial>=Half;const int32 Kind=int(CRMovingFleet::ActiveModels[(Trial%Half)/3].Kind);
        const float Yaw=Trial%3==0?0.f:Trial%3==1?12.f:-12.f;
        const FVector Direction=FRotator(0,Yaw,0).Vector();const FVector Start=FVector(0,0,90)-Direction*(FullRunup?10000.f:4500.f);
        auto* Car=World->SpawnActor<ACRVehicle>(Start,FRotator(0,Yaw,0),Spawn);Car->Configure(ECRVehicleKind(Kind));Car->ParkOnGround();
        auto* D=World->SpawnActor<ACRDriver>(Start+FVector(0,-250,20),FRotator(0,Yaw,0),Spawn);auto* AI=World->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Enter test car"),D->Enter(Car));
        auto* Move=D->GetCharacterMovement();bool Flew=false,Landed=false;float LaunchZ=0,PeakZ=0,LaunchX=0,AirTime=0,InitialSpeed=0;
        for(int32 Frame=0;Frame<1200;++Frame)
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
        AddInfo(FString::Printf(TEXT("Car %d yaw %.0f run-up %.0fm: launchX %.1f Z-speed %.1f rise %.1f air %.2f roll %.2f health %.1f/%.1f impacts %d"),Kind,Yaw,FullRunup?100.f:45.f,LaunchX,InitialSpeed,Rises[Trial],AirTime,Rolls[Trial],Car->Health,Car->MaxHealth(),Car->ImpactCount));
        TestTrue(TEXT("Even the short approach clears the ramp without stalling"),Flew&&LaunchX>1100&&LaunchZ>402);
        if(FullRunup)
        {
            TestTrue(TEXT("A speed approach supplies positive takeoff velocity without jump input"),Flew&&InitialSpeed>100);
            TestTrue(TEXT("At speed the car rises beyond the lip before descending"),Rises[Trial]>10);
        }
        TestTrue(TEXT("Flight ends in a real landing"),Landed&&AirTime>.35f&&AirTime<3.f);
        TestTrue(TEXT("Ramp entry cannot inflict collision damage"),Car->Health>Car->MaxHealth()*.98f&&Car->ImpactCount==0);
        D->Destroy();Car->Destroy();AI->Destroy();
    }
    for(int32 Offset=0;Offset<Trials;Offset+=3)
    {
        TestTrue(TEXT("Opposite diagonal approaches bank in opposite directions"),Rolls[Offset+1]*Rolls[Offset+2]<-.3f);
        TestTrue(TEXT("Straight ramp does not introduce sideways rotation"),FMath::Abs(Rolls[Offset])<2);
    }
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);return true;
}

#endif
