#include "CRGame.h"
#include "CRTrackProp.h"
#include "CRDrivingSurface.h"
#include "CRDestructibleProp.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "PhysicsEngine/BodySetup.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSurfacePhysics,"CrashEscape.Physics.SurfaceProps",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSurfacePhysics::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_SurfacePhysics")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Box->SetBoxExtent(FVector(50000,10000,25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->RegisterComponent();Box->SetWorldLocation(FVector(0,0,-25));
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Tick=[&](float Dt=1.f/60){++GFrameCounter;W->Tick(LEVELTICK_All,Dt);};
    float Travels[3]={},Slips[3]={};
    for(int Run=0;Run<3;++Run)
    {
        Floor->Tags.Reset();if(Run)Floor->Tags.Add(Run==1?TEXT("CR_SurfaceDirt"):TEXT("CR_SurfaceMud"));
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,180),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);C->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(FVector(0,-240,150),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Surface test driver enters"),D->Enter(C));
        for(int I=0;I<60;++I){C->SetDriveInput(0,0);Tick();}
        for(int I=0;I<180;++I){C->SetDriveInput(1,0);Tick();Slips[Run]=FMath::Max(Slips[Run],C->WheelSlip);}
        Travels[Run]=C->GetActorLocation().X;
        TestEqual(TEXT("Wheel rays classify the driven surface"),int(C->DrivingSurface),Run);
        AddInfo(FString::Printf(TEXT("SURFACE_DRIVE type=%d travel=%.0f slip=%.3f speed=%.1f"),Run,Travels[Run],Slips[Run],C->GetVelocity().Size2D()));
        D->Destroy();AI->Destroy();C->Destroy();Tick();
    }
    TestTrue(TEXT("Mud has less traction than asphalt but remains traversable"),Travels[2]>700&&Travels[2]<Travels[0]*.91f);
    TestTrue(TEXT("Dirt is intermediate"),Travels[1]>Travels[2]&&Travels[1]<Travels[0]);
    // Torque limiting is not wheelspin: straight-line traction control must not
    // fabricate skid feedback. Lateral recovery is covered by GripAndBalance.
    TestTrue(TEXT("Traction control does not fabricate straight-line wheelspin"),Slips[0]<.15f&&Slips[1]<.15f&&Slips[2]<.15f);
    Floor->Tags.Reset();
    auto* TyreMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/ArenaRubber04/SM_ArenaRubberTyre.SM_ArenaRubberTyre"));
    TestNotNull(TEXT("Imported tyre exists"),TyreMesh);
    for(int Run=0;Run<5;++Run)
    {
        const bool IsTyre=Run==0;const bool Tree=Run>=3;const float StartSpeed=(Run==2||Run==4)?2200:1000;
        ACRDestructibleProp* Wood=nullptr;ACRTrackProp* Rubber=nullptr;
        if(IsTyre&&TyreMesh)
        {
            Rubber=W->SpawnActorDeferred<ACRTrackProp>(ACRTrackProp::StaticClass(),FTransform(FVector(650,0,2)),nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            Rubber->PropMesh=TyreMesh;Rubber->MassKg=38;Rubber->FinishSpawning(FTransform(FVector(650,0,2)));
            TestTrue(TEXT("Hollow tyre uses several convex collision hulls"),TyreMesh->GetBodySetup()&&TyreMesh->GetBodySetup()->AggGeom.ConvexElems.Num()>4);
            for(float Dt:{1.f/30,1.f/60,1.f/120})
            {
                Rubber->Compress(.18f,FVector::RightVector);TestTrue(TEXT("Tyre deforms under contact"),Rubber->Compression()>.15f);
                for(int I=0;I<FMath::CeilToInt(2.f/Dt);++I)Rubber->Tick(Dt);
                TestTrue(TEXT("Damped rubber returns to rest at all frame rates"),FMath::Abs(Rubber->Compression())<.001f);
            }
        }
        else
        {
            Wood=W->SpawnActorDeferred<ACRDestructibleProp>(ACRDestructibleProp::StaticClass(),FTransform(FRotator(0,Tree?0:90,0),FVector(650,0,0)),nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            Wood->Kind=Tree?ECRPropKind::Tree:ECRPropKind::Fence;
            Wood->IntactMesh=LoadObject<UStaticMesh>(nullptr,Tree?TEXT("/Game/Environment/Toy/Meshes/SM_T01_Oak.SM_T01_Oak"):TEXT("/Game/Environment/Toy/Meshes/SM_P03_Fence.SM_P03_Fence"));
            Wood->FinishSpawning(FTransform(FRotator(0,Tree?0:90,0),FVector(650,0,0)));
        }
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,180),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);C->ParkOnGround();
        C->bCoasting=true;C->Collision->SetEnableGravity(true);C->Collision->SetPhysicsLinearVelocity(FVector(StartSpeed,0,0));
        float Lowest=StartSpeed,Top=0;
        for(int I=0;I<60;++I){Tick();Lowest=FMath::Min(Lowest,float(C->GetVelocity().Size2D()));Top=FMath::Max(Top,float(C->GetActorLocation().Z));}
        AddInfo(FString::Printf(TEXT("PROP_CONTACT run=%d distance=%.0f minSpeed=%.0f top=%.0f hp=%.1f"),Run,C->GetActorLocation().X,Lowest,Top,C->Health));
        TestTrue(TEXT("Light obstacle does not act like a fixed concrete wall"),C->GetActorLocation().X>500&&Lowest>StartSpeed*.4f);
        TestTrue(TEXT("No launch from light obstacle"),Top<300);
        if(Wood){TestEqual(TEXT("Fence/tree fractures on impact"),int(Wood->DamageStage),3);Wood->Destroy();}
        if(Rubber){TestTrue(TEXT("Rubber transfers momentum and moves"),FVector::Dist2D(Rubber->GetActorLocation(),FVector(650,0,0))>50);Rubber->Destroy();}
        C->Destroy();Tick();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
