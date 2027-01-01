#include "CRGame.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRigidPhysicsTest,"CrashEscape.Physics.RigidFleet",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRigidPhysicsTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_RigidFleet")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto Box=[W](FVector P,FVector Extent){auto* A=W->SpawnActor<AActor>(P,FRotator::ZeroRotator);auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetWorldLocation(P);B->SetBoxExtent(Extent);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->SetMobility(EComponentMobility::Static);B->RegisterComponent();A->SetActorLocation(P);return A;};
    Box(FVector(0,0,-25),FVector(12000,12000,25));
    auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);};
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int32 Kind=0;Kind<=int(ECRVehicleKind::Muscle);++Kind)
    {
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(-3000,0,90),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind(Kind));Car->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(FVector(-3000,-280,100),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);
        TestTrue(TEXT("Enter physical vehicle"),D->Enter(Car));
        for(int32 F=0;F<100;++F){Car->SetDriveInput(0,0);Tick();}
        TestTrue(TEXT("Rigid body simulates"),Car->Collision->IsSimulatingPhysics());
        TestTrue(TEXT("Suspension holds vehicle above floor"),Car->GroundedWheels>=2&&Car->GetActorLocation().Z>45&&Car->GetActorLocation().Z<110);
        const FVector Start=Car->GetActorLocation();
        for(int32 F=0;F<180;++F){Car->SetDriveInput(1,0);Tick();}
        const float Speed=Car->GetVelocity().Size2D();
        AddInfo(FString::Printf(TEXT("Kind %d: speed %.0f displacement %.0f height %.1f contacts %d health %.1f"),Kind,Speed,float(FVector::Dist2D(Start,Car->GetActorLocation())),Car->GetActorLocation().Z,Car->GroundedWheels,Car->Health));
        TestTrue(TEXT("Engine accelerates body without translation"),Speed>850&&FVector::Dist2D(Start,Car->GetActorLocation())>1400);
        TestTrue(TEXT("Normal driving causes no crash damage"),Car->Health>Car->MaxHealth()*.98f&&Car->ImpactCount==0);
        for(int32 F=0;F<210;++F){Car->SetDriveInput(FVector::DotProduct(Car->GetVelocity(),Car->GetActorForwardVector())>60?-1.f:0.f,0);Tick();}
        AddInfo(FString::Printf(TEXT("Kind %d brake speed %.1f"),Kind,Car->GetVelocity().Size2D()));
        TestTrue(TEXT("Braking slows rigid body"),Car->GetVelocity().Size2D()<150);
        for(int32 F=0;F<120;++F){Car->SetDriveInput(1,.55f);Tick();}
        TestTrue(TEXT("Tyre forces steer vehicle"),FMath::Abs(Car->GetActorRotation().Yaw)>8);
        TestTrue(TEXT("Routine steering keeps wheels on ground"),Car->GetActorUpVector().Z>.6);
        D->Destroy();Car->Destroy();AI->Destroy();
    }
    auto* Moving=W->SpawnActor<ACRVehicle>(FVector(-1100,5000,90),FRotator::ZeroRotator,P);Moving->Configure(ECRVehicleKind::Jumper);Moving->ParkOnGround();
    auto* Parked=W->SpawnActor<ACRVehicle>(FVector(0,5000,90),FRotator::ZeroRotator,P);Parked->Configure(ECRVehicleKind::Trap);Parked->ParkOnGround();
    for(int32 F=0;F<90;++F)Tick();const FVector Before=Parked->GetActorLocation();Moving->bCoasting=true;Moving->Collision->SetPhysicsLinearVelocity(FVector(1600,0,0));
    float MaxPushedSpeed=0;for(int32 F=0;F<120;++F){Tick();MaxPushedSpeed=FMath::Max(MaxPushedSpeed,float(Parked->GetVelocity().Size2D()));}
    TestTrue(TEXT("Collision transfers impulse to parked car"),MaxPushedSpeed>100&&FVector::Dist2D(Before,Parked->GetActorLocation())>30);
    TestTrue(TEXT("Cars remain separated after impact"),FVector::Dist2D(Moving->GetActorLocation(),Parked->GetActorLocation())>350);
    AddInfo(FString::Printf(TEXT("Impact health moving %.1f parked %.1f pushed speed %.0f"),Moving->Health,Parked->Health,MaxPushedSpeed));
    // Current ram factors are 1.65 for the victim and .60 for the attacker (2.75x before panel multipliers).
    TestTrue(TEXT("Real ram damages the victim more without destroying either vehicle"),Moving->Health<Moving->MaxHealth()&&Moving->Health>Moving->MaxHealth()*.85f&&Parked->Health<Parked->MaxHealth()&&Parked->Health>=Parked->MaxHealth()*.68f&&Parked->MaxHealth()-Parked->Health>2*(Moving->MaxHealth()-Moving->Health));
    Moving->SetActorLocation(FVector(0,-5000,1300),false,nullptr,ETeleportType::TeleportPhysics);Moving->Collision->SetPhysicsLinearVelocity(FVector(0,0,0));Moving->Collision->SetPhysicsAngularVelocityInDegrees(FVector(190,0,0));
    bool Flipped=false;for(int32 F=0;F<70;++F){Tick();Flipped|=Moving->GetActorUpVector().Z<0;}
    TestTrue(TEXT("Airborne body can roll past ninety degrees"),Flipped);
    auto* Rolling=W->SpawnActor<ACRVehicle>(FVector(0,-3200,4000),FRotator::ZeroRotator,P);
    Rolling->Configure(ECRVehicleKind::Trap);Rolling->bCoasting=true;
    const FQuat AirStart=Rolling->GetActorQuat();
    const FVector InitialSpin(190,0,0);
    Rolling->Collision->SetPhysicsAngularVelocityInDegrees(InitialSpin);
    for(int32 Frame=0;Frame<30;++Frame)Tick();
    const FVector AirSpin=Rolling->Collision->GetPhysicsAngularVelocityInDegrees();
    TestTrue(TEXT("Airborne roll retains its rate and continues through ninety degrees"),
        FVector::DotProduct(AirSpin,InitialSpin)>.92*InitialSpin.SizeSquared()&&AirStart.AngularDistance(Rolling->GetActorQuat())>1.5);
    Rolling->Destroy();

    auto* Striker=W->SpawnActor<ACRVehicle>(FVector(-1100,6600,90),FRotator::ZeroRotator,P);
    auto* Shield=W->SpawnActor<ACRVehicle>(FVector(0,6600,90),FRotator::ZeroRotator,P);
    for(auto* Car:{Striker,Shield}){Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();}
    for(int32 Frame=0;Frame<60;++Frame)Tick();
    const FVector ShieldStart=Shield->GetActorLocation();
    Shield->ShieldUntil=W->GetTimeSeconds()+10.f;
    Striker->bCoasting=true;Striker->Collision->SetPhysicsLinearVelocity(FVector(1600,0,0));
    for(int32 Frame=0;Frame<100;++Frame)Tick();
    TestTrue(TEXT("A shielded hull still blocks and exchanges momentum through Chaos"),
        Shield->GetActorLocation().X>ShieldStart.X+60.f&&
        Shield->GetActorLocation().X-Striker->GetActorLocation().X>
            Striker->CabinCollision->GetScaledBoxExtent().X+Shield->CabinCollision->GetScaledBoxExtent().X-5.f);
    TestTrue(TEXT("Shield blocks contact damage while the attacker loses durability"),
        Shield->Health==Shield->MaxHealth()&&Shield->Dents.IsEmpty()&&Striker->Health<Striker->MaxHealth());
    Striker->Destroy();Shield->Destroy();

    auto* Wall=Box(FVector(3000,-8500,300),FVector(15,800,300));
    FHitResult WallHit;TestTrue(TEXT("Thin wall fixture is present at the intended position"),W->LineTraceSingleByChannel(WallHit,FVector(2500,-8500,100),FVector(3500,-8500,100),ECC_Visibility)&&WallHit.GetActor()==Wall);
    auto* WallCar=W->SpawnActor<ACRVehicle>(FVector(0,-8500,90),FRotator::ZeroRotator,P);WallCar->Configure(ECRVehicleKind::Rocket);WallCar->ParkOnGround();
    auto* Driver=W->SpawnActor<ACRDriver>(FVector(0,-8800,110),FRotator::ZeroRotator,P);W->SpawnActor<AAIController>()->Possess(Driver);TestTrue(TEXT("Enter wall test vehicle"),Driver->Enter(WallCar));
    float Furthest=-FLT_MAX;for(int32 F=0;F<360;++F){WallCar->SetDriveInput(1,0);Tick();Furthest=FMath::Max(Furthest,float(WallCar->GetActorLocation().X));}
    AddInfo(FString::Printf(TEXT("WALL_DIAG furthest=%.1f hp=%.1f impacts=%d position=%s"),Furthest,WallCar->Health,WallCar->ImpactCount,*WallCar->GetActorLocation().ToString()));
    TestTrue(TEXT("CCD stops vehicle at thin wall"),Furthest<2850&&Furthest>2400);
    TestTrue(TEXT("Persistent wall contact does not drain health continuously"),WallCar->ImpactCount>0&&WallCar->ImpactCount<=2&&WallCar->Health>WallCar->MaxHealth()*.8f);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
