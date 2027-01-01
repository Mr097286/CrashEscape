#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "CRFleetPanelData.h"
#include "CRBombShard.h"
#include "CRPanelDebris.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Engine/StaticMeshActor.h"
#include "PhysicsEngine/BodySetup.h"
#include "Materials/MaterialInterface.h"
#include "AIController.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRModularKartTest,"CrashEscape.Gameplay.ArchivedJumperCompatibility",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRModularKartTest::RunTest(const FString&)
{
    auto* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_ImportedJumperCompatibility")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);State->StartTime=-10;State->EndTime=1000;
    World->BeginPlay();State->HandleBeginPlay();
    auto Tick=[&](int32 Frames){for(int32 Frame=0;Frame<Frames;++Frame){++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);}};
    auto* Floor=World->SpawnActor<AActor>();auto* FloorBox=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(FloorBox);
    FloorBox->SetBoxExtent(FVector(10000,10000,25));FloorBox->SetWorldLocation(FVector(0,0,-25));FloorBox->SetCollisionProfileName(TEXT("BlockAll"));FloorBox->SetMobility(EComponentMobility::Static);FloorBox->RegisterComponent();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Car=World->SpawnActor<ACRVehicle>(FVector(-1200,0,100),FRotator::ZeroRotator,Spawn);Car->Configure(ECRVehicleKind::Jumper);Car->ParkOnGround();
    const auto* Model=CRMovingFleet::Find(ECRVehicleKind::Jumper);
    TestFalse(TEXT("Archived Jumper remains excluded from player selection"),CRMovingFleet::IsSelectable(int32(ECRVehicleKind::Jumper)));
    TestTrue(TEXT("Saved-map replacement Forsazh is playable"),CRMovingFleet::IsSelectable(int32(ECRVehicleKind::Forsazh)));
    TestTrue(TEXT("Direct stable-ID configuration loads the integrated supplied model"),Model&&Car->HasMechanicalModel());
    TestFalse(TEXT("Integrated Jumper cannot also enable the replaced23-module generation"),Car->HasJumpKartModel());
    for(const auto& Part:Car->JumpKartParts)TestFalse(TEXT("Replaced modular parts stay hidden"),Part->IsVisible());
    TestFalse(TEXT("Replaced modular chassis stays hidden"),Car->JumpKartChassis->IsVisible());
    if(!Model){World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);return false;}
    const float HealthySpeed=Car->Speed();UStaticMesh* BodySource=Car->MechanicalParts[0]->GetStaticMesh();
    int32 Wheels=0,RearRight=INDEX_NONE,RearRightOrdinal=INDEX_NONE;TMap<UStaticMesh*,int32> WheelSources;
    for(int32 Part=0;Part<Model->Count;++Part)
    {
        const auto* Component=Car->MechanicalParts[Part].Get();UStaticMesh* Mesh=Component->GetStaticMesh();
        if(TestNotNull(TEXT("Declared imported part loads"),Mesh))TestEqual(TEXT("Imported part uses its declared source"),Mesh->GetPathName(),FString(Model->Parts[Part].Path));
        TestTrue(TEXT("Imported source pivot and dimensions remain intact"),Component->GetRelativeLocation().Equals(Model->Parts[Part].Offset,.01)&&Component->GetRelativeScale3D().Equals(FVector::OneVector,.001));
        if(Mesh)
        {
            TestTrue(TEXT("Imported parts retain source material slots"),Mesh->GetStaticMaterials().Num()>0);
            for(const auto& Material:Mesh->GetStaticMaterials())
                TestTrue(TEXT("Imported material bindings do not fall back to engine default grey"),Material.MaterialInterface&&!Material.MaterialInterface->GetPathName().StartsWith(TEXT("/Engine/EngineMaterials/DefaultMaterial")));
        }
        if(Model->Parts[Part].Type==2)
        {
            TestTrue(TEXT("Every actual supplied wheel is visible with authored simple collision"),Component->IsVisible()&&Mesh&&Mesh->GetBodySetup()&&Mesh->GetBodySetup()->AggGeom.GetElementCount()>0);
            if(Mesh)++WheelSources.FindOrAdd(Mesh);
            if(Model->Parts[Part].Offset.X<0&&Model->Parts[Part].Offset.Y<0){RearRight=Part;RearRightOrdinal=Wheels;}
            ++Wheels;
        }
    }
    TestEqual(TEXT("Actual wheel capability follows supplied wheel parts"),Car->WheelCount(),Wheels);
    auto* Driver=World->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,-270,60),FRotator::ZeroRotator,Spawn);
    auto* AI=World->SpawnActor<AAIController>();AI->Possess(Driver);TestTrue(TEXT("Driver can enter the archived supplied car"),Driver->Enter(Car));Driver->SetSteeringControls(true);
    auto* Wall=World->SpawnActor<AStaticMeshActor>(FVector(0,0,180),FRotator::ZeroRotator,Spawn);Wall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Wall->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));Wall->SetActorScale3D(FVector(1,18,3.6));Wall->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
    for(int32 Frame=0;Frame<180&&Car->ImpactCount==0;++Frame){Driver->AddMovementInput(FVector::ForwardVector,1,true);Tick(1);}
    TestTrue(TEXT("Real first wall impact damages internals while preserving shell"),Car->Health<Car->MaxHealth()&&Car->Health>Car->MaxHealth()*.9f&&!Car->bBombShattered);
    TestTrue(TEXT("First impact retains the occupied driveable car and all wheels"),Driver->Vehicle==Car&&Car->MissingMechanicalWheels()==0);
    TestEqual(TEXT("First impact retains normal speed capability"),Car->Speed(),HealthySpeed);
    Driver->GetCharacterMovement()->StopMovementImmediately();Car->SetDriveInput(0,0);Car->Collision->SetSimulatePhysics(false);
    if(TestTrue(TEXT("Supplied model declares a rear-right wheel"),RearRight!=INDEX_NONE))
    {
        UStaticMesh* Wheel=Car->MechanicalParts[RearRight]->GetStaticMesh();Car->BreakMechanicalParts(1u<<RearRight,FVector::ZeroVector);
        TestEqual(TEXT("Explicit wheel loss removes exactly one mechanical wheel"),Car->MissingMechanicalWheels(),1);
        TestTrue(TEXT("Rear-right source wheel is the missing corner"),Car->IsMechanicalWheelMissing(RearRightOrdinal)&&!Car->MechanicalParts[RearRight]->IsVisible());
        TestTrue(TEXT("One missing wheel retains the supported18percent speed penalty"),FMath::IsNearlyEqual(Car->Speed(),HealthySpeed*.82f,.01f));
        int32 WheelDebris=0;
        for(TActorIterator<ACRPanelDebris> It(World);It;++It)if(It->GetOwner()==Car&&It->PanelMesh==Wheel){++WheelDebris;TestTrue(TEXT("Detached wheel uses its actual mesh as a physical fragment"),It->Mesh->IsSimulatingPhysics());}
        TestEqual(TEXT("Exactly the lost source wheel is emitted"),WheelDebris,1);
        int32 AdjacentSprings=0;
        for(int32 Part=0;Part<Model->Count;++Part)if(Model->Parts[Part].Type==6&&Model->Parts[Part].Offset.X<0&&Model->Parts[Part].Offset.Y<0)
        {
            ++AdjacentSprings;TestTrue(TEXT("The exposed spring leaves with its adjacent missing wheel"),(Car->DetachedMechanical&(1u<<Part))!=0&&!Car->MechanicalParts[Part]->IsVisible());
            int32 Pieces=0;for(TActorIterator<ACRPanelDebris> It(World);It;++It)if(It->GetOwner()==Car&&It->PanelMesh==Car->MechanicalParts[Part]->GetStaticMesh()){++Pieces;TestTrue(TEXT("Detached spring is a real physical source fragment"),It->Mesh->IsSimulatingPhysics());}
            TestEqual(TEXT("Exactly one adjacent source spring is emitted"),Pieces,1);
        }
        TestEqual(TEXT("The supplied rear-right assembly declares its adjacent spring"),AdjacentSprings,1);
        auto* Snapshot=World->SpawnActor<ACRVehicle>(FVector(0,3000,100),FRotator::ZeroRotator,Spawn);Snapshot->Configure(ECRVehicleKind::Jumper);Snapshot->Health=Car->Health;Snapshot->DetachedMechanical=Car->DetachedMechanical;Snapshot->Refresh();
        TestTrue(TEXT("Replicated refresh restores the real missing source wheel state"),Snapshot->MissingMechanicalWheels()==1&&!Snapshot->MechanicalParts[RearRight]->IsVisible());Snapshot->Destroy();
    }
    Car->RepairAtGarage();Car->Collision->SetSimulatePhysics(false);
    TestTrue(TEXT("Repair restores source wheels and original shell without changing generation"),Car->MissingMechanicalWheels()==0&&Car->MechanicalParts[0]->GetStaticMesh()==BodySource&&!Car->HasJumpKartModel());
    TestEqual(TEXT("Repair restores healthy speed capability"),Car->Speed(),HealthySpeed);
    UStaticMesh* HullSource=BodySource;if(const auto* Panels=CRFleetPanels::Find(Car->Kind);Panels&&Panels->Parts[7].Path)HullSource=LoadObject<UStaticMesh>(nullptr,Panels->Parts[7].Path);
    TestNotNull(TEXT("Declared original hull/core source loads"),HullSource);
    Car->Damage(10000);TestTrue(TEXT("Weapon death retains its escape window"),Car->IsCritical()&&!Car->bBombShattered);Tick(174);
    TestTrue(TEXT("Weapon death does not detonate before three seconds"),Car->IsCritical()&&!Car->bBombShattered);Tick(10);
    TestTrue(TEXT("Detonation disables original actor and kills its occupant"),Car->bBombShattered&&!Car->GetActorEnableCollision()&&Car->IsHidden()&&Driver->bDead&&!Driver->Vehicle&&!Car->Driver);
    int32 Hulls=0,MatchingHulls=0;TMap<UStaticMesh*,int32> ReleasedWheels;
    for(TActorIterator<ACRBombShard> It(World);It;++It)if(It->GetOwner()==Car)
    {
        Hulls+=It->bCharredHull;MatchingHulls+=It->bCharredHull&&It->Asset==HullSource;if(!It->bCharredHull)++ReleasedWheels.FindOrAdd(It->Asset.Get());
        TestTrue(TEXT("Actual source fragments retain physical bodies"),It->Body->IsSimulatingPhysics()&&It->Body->IsCollisionEnabled());
    }
    TestEqual(TEXT("One original charred hull remains"),Hulls,1);TestEqual(TEXT("Charred hull preserves declared source identity"),MatchingHulls,1);
    for(const auto& Wheel:WheelSources)TestEqual(TEXT("Explosion releases repaired source wheel multiplicity: ")+Wheel.Key->GetPathName(),ReleasedWheels.FindRef(Wheel.Key),Wheel.Value);
    Tick(660);int32 Persistent=0;
    for(TActorIterator<ACRBombShard> It(World);It;++It)if(It->GetOwner()==Car)
    {
        ++Persistent;
        const UStaticMesh* Mesh=It->Body->GetStaticMesh();
        const FStaticMeshRenderData* RenderData=Mesh?Mesh->GetRenderData():nullptr;
        if(!TestTrue(TEXT("Settled fragment has real source geometry"),RenderData&&!RenderData->LODResources.IsEmpty()))
            continue;
        const FPositionVertexBuffer& Vertices=RenderData->LODResources[0].VertexBuffers.PositionVertexBuffer;
        const FTransform Transform=It->Body->GetComponentTransform();
        double MinZ=TNumericLimits<double>::Max();
        for(uint32 Vertex=0;Vertex<Vertices.GetNumVertices();++Vertex)
            MinZ=FMath::Min(MinZ,Transform.TransformPosition(FVector(Vertices.VertexPosition(Vertex))).Z);
        AddInfo(FString::Printf(TEXT("ARCHIVED_KART_SHARD asset=%s hull=%d vertex_min_z=%.3f bounds_min_z=%.3f"),
            *GetNameSafe(Mesh),It->bCharredHull,MinZ,It->Body->Bounds.GetBox().Min.Z));
        TestTrue(TEXT("Persistent source fragments stay above the old floor"),
            Vertices.GetNumVertices()>0&&MinZ>-25.);
    }
    TestTrue(TEXT("Original hull and wheels remain beyond the old nine-second expiry"),Persistent>=Wheels+1);
    TestTrue(TEXT("Disabled wreck actor persists after eleven seconds"),!Car->IsActorBeingDestroyed()&&Car->GetLifeSpan()==0);
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);return true;
}
#endif
