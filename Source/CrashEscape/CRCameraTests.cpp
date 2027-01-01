#include "CRBowl.h"
#include "CRGame.h"
#include "CRMovement.h"
#include "CRCharacters.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "CRSpringArm.h"
#include "CRMovingFleetData.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "AIController.h"
#include "GameFramework/CharacterMovementComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRApronTest,"CrashEscape.Gameplay.ApronAndSteering",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRApronTest::RunTest(const FString& Parameters)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_ApronTestWorld")));
    FWorldContext& Context=GEngine->CreateNewWorldContext(EWorldType::Game);Context.SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);State->EndTime=1000;
    World->BeginPlay();State->HandleBeginPlay();World->SpawnActor<ACRBowl>();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int32 Gate=0;Gate<4;++Gate)
    {
        const float Angle=PI*.5f*Gate;const FVector Direction(FMath::Cos(Angle),FMath::Sin(Angle),0);
        FVector Start=ACRBowl::PointOnPerimeter(Angle,600);Start.Z+=110;
        auto* Driver=World->SpawnActor<ACRDriver>(Start+FVector(0,0,100),Direction.Rotation(),Spawn);
        auto* Car=World->SpawnActor<ACRVehicle>(Start,Direction.Rotation(),Spawn);Car->Configure(ECRVehicleKind::Rocket);Car->ParkOnGround();
        const float InitialHealth=Car->Health;
        Driver->SetActorLocation(Car->GetActorLocation()+FVector(0,0,110));
        auto* AI=World->SpawnActor<AAIController>();AI->Possess(Driver);
        TestTrue(TEXT("Can enter car beside a gateway"),Driver->Enter(Car));
        for(int32 Frame=0;Frame<240 && ACRBowl::BoundaryDistance(Driver->GetActorLocation())<2100;++Frame)
        {Car->SetDriveInput(1,0);++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);}
        TestTrue(TEXT("Vehicle passes an open gateway onto the grass"),ACRBowl::BoundaryDistance(Driver->GetActorLocation())>2000);
        TestTrue(TEXT("Outer apron is driveable and at ground level"),Driver->GetActorLocation().Z<150&&Car->GroundedWheels>=2);
        Driver->ExitVehicle(false);TestTrue(TEXT("Player can exit the car in the outer area"),!Driver->Vehicle&&!Driver->bDead);
        TestTrue(TEXT("Can reenter the car outside the arena"),Driver->Enter(Car));
        // Real rigid-body braking and reverse acceleration require time; the
        // former CharacterMovement fixture could reverse velocity immediately.
        for(int32 Frame=0;Frame<900 && ACRBowl::BoundaryDistance(Driver->GetActorLocation())>-600;++Frame)
        {Car->SetDriveInput(-1,0);++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);}
        TestTrue(TEXT("Each gateway also permits the return trip"),ACRBowl::BoundaryDistance(Driver->GetActorLocation())<-500);
        TestTrue(TEXT("Tall van crosses both ways without impact damage (only normal wear)"),Car->Health>InitialHealth-2.f);
        Driver->Destroy();Car->Destroy();AI->Destroy();
    }
    auto* Driver=World->SpawnActor<ACRDriver>(FVector(0,-300,110),FRotator::ZeroRotator,Spawn);
    auto* Car=World->SpawnActor<ACRVehicle>(FVector(0,0,85),FRotator::ZeroRotator,Spawn);Car->Configure(ECRVehicleKind::Nitro);
    // An AI controller ticks authority movement without requiring a real local player connection.
    auto* Controller=World->SpawnActor<AAIController>();Controller->Possess(Driver);Controller->SetControlRotation(FRotator::ZeroRotator);
    Car->ParkOnGround();TestTrue(TEXT("Test vehicle entered"),Driver->Enter(Car));Driver->SetSteeringControls(true);
    const FVector ReverseStart=Driver->GetActorLocation();
    const FVector StartHeading=Driver->GetActorForwardVector().GetSafeNormal2D();
    for(int32 Frame=0;Frame<180;++Frame){Car->SetDriveInput(-1,0);++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);}
    AddInfo(FString::Printf(TEXT("Reverse result position=%s yaw=%.1f steering=%d orient=%d desired=%d control=%s"),*Driver->GetActorLocation().ToString(),Driver->GetActorRotation().Yaw,Driver->bSteeringControls,Driver->GetCharacterMovement()->bOrientRotationToMovement,Driver->GetCharacterMovement()->bUseControllerDesiredRotation,*Controller->GetControlRotation().ToString()));
    const FVector Travel=Driver->GetActorLocation()-ReverseStart;
    const FVector EndHeading=Driver->GetActorForwardVector().GetSafeNormal2D();
    TestTrue(TEXT("Reverse travels at least seven metres along the original heading"),FVector::DotProduct(Travel,StartHeading)<-700);
    TestTrue(TEXT("Reverse keeps the driver facing within ten degrees of the original heading"),
        FVector::DotProduct(StartHeading,EndHeading)>FMath::Cos(FMath::DegreesToRadians(10.)));
    Driver->ExitVehicle(false);TestFalse(TEXT("Ejection clears vehicle steering mode"),Driver->bSteeringControls);
    TestTrue(TEXT("On-foot movement faces travel direction again"),Driver->GetCharacterMovement()->bOrientRotationToMovement);
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRJumpCameraTest,"CrashEscape.Camera.JumpClearance",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRJumpCameraTest::RunTest(const FString&)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);State->EndTime=1000;
    World->BeginPlay();State->HandleBeginPlay();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Driver=World->SpawnActor<ACRDriver>(FVector(0,0,120),FRotator::ZeroRotator,Spawn);
    auto* Arm=CastChecked<UCRSpringArm>(Driver->Boom.Get());
    Arm->FollowTarget=Driver;Arm->FollowHeight=110.f;Arm->TargetArmLength=850.f;
    auto* Barrier=World->SpawnActor<AActor>();
    auto* Box=NewObject<UBoxComponent>(Barrier);
    Barrier->SetRootComponent(Box);
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionResponseToAllChannels(ECR_Ignore);
    Box->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
    Box->RegisterComponent();
    const FVector Centre(230,110,720);
    const auto MoveBarrier=[&](FVector Offset,FVector Half)
    {
        Box->SetBoxExtent(Half);
        Barrier->SetActorLocation(Centre+Offset,false,nullptr,ETeleportType::TeleportPhysics);
    };
    const auto Sample=[&](int32 FPS)
    {
        Arm->TickComponent(1.f/FPS,LEVELTICK_All,&Arm->PrimaryComponentTick);
        return Driver->Camera->GetComponentLocation();
    };
    int32 Cars=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Id=FString::Printf(TEXT("kind=%d "),int32(Model.Kind));
        auto* Car=World->SpawnActor<ACRVehicle>(Centre,FRotator::ZeroRotator,Spawn);
        Car->Configure(Model.Kind);
        Driver->Vehicle=Car;
        // A newly attached cosmetic with a blocking profile must never pull in the camera.
        auto* Own=NewObject<UBoxComponent>(Car);
        Own->SetupAttachment(Car->GetRootComponent());
        Own->SetBoxExtent(FVector(130,100,170));
        Own->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Own->SetCollisionResponseToAllChannels(ECR_Ignore);
        Own->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
        Own->RegisterComponent();
        for(int32 FPS:{30,60,120})
        {
            MoveBarrier(FVector(0,0,3000),FVector(10));
            Arm->SetWorldRotation(FRotator(-18,0,0));
            Arm->bIsCameraFixed=false;
            // Deliberately leave the seated pawn at its old position until after physics.
            for(double Phase:{0.,.25,.5,.75,1.})
            {
                const double Lift=FMath::Sin(UE_DOUBLE_PI*Phase);
                const FVector Pose=Centre+FVector((Phase-1.)*360.,0,410.*Lift);
                Car->SetActorLocationAndRotation(Pose,FRotator(45.*FMath::Sin(2.*UE_DOUBLE_PI*Phase),0,58.*Lift),
                    false,nullptr,ETeleportType::TeleportPhysics);
                const FVector Eye=Sample(FPS);
                const FVector Target=Pose+FVector(0,0,102.15-Car->WheelBottom()+110.);
                TestTrue(Id+TEXT("jump and landing track chassis without inheriting tilt"),
                    Eye.Equals(Target-Arm->GetForwardVector()*Arm->TargetArmLength,.1));
            }
            MoveBarrier(FVector(-290,0,0),FVector(12,1800,1800));
            const FVector Wall=Sample(FPS)-Centre;
            TestTrue(Id+TEXT("wall stops camera outside bonnet"),Wall.X>=-278.+Arm->ProbeSize-.1&&Wall.Size()>350.);
            MoveBarrier(FVector(0,0,168),FVector(1800,1800,12));
            const FVector Bridge=Sample(FPS)-Centre;
            TestTrue(Id+TEXT("jump retains third person below the bridge"),
                Bridge.Z<=156.-Arm->ProbeSize+.1&&Bridge.Size()>350.&&Bridge.X<0.);
            MoveBarrier(FVector(0,0,3000),FVector(10));
            const FVector Release=Sample(FPS)-Centre;
            TestTrue(Id+TEXT("clearing the bridge avoids snapping back in one frame"),
                FVector::Dist(Release,Bridge)<175.&&Release.Size()>350.);
            Arm->SetWorldRotation(FRotator(-11,94,0));
            for(int32 Tick=0;Tick<FPS;++Tick)Sample(FPS);
            TestTrue(Id+TEXT("unblocked camera restores requested orbit"),
                Driver->Camera->GetComponentRotation().Equals(FRotator(-11,94,0),.1)&&
                Driver->Camera->GetComponentLocation().Equals(Arm->GetUnfixedCameraPosition(),.1));
            Arm->SetWorldRotation(FRotator(20,0,0));
            const FVector OrbitEye=Sample(FPS);
            TestTrue(Id+TEXT("looking up over a crest cannot expose the underside"),
                OrbitEye.Z>=Centre.Z+60.&&(OrbitEye-Centre).Size()>350.);
        }
        Driver->Vehicle=nullptr;Car->Destroy();++Cars;
    }
    TestEqual(TEXT("All playable cars traversed jump, wall and bridge"),Cars,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSprintTest,"CrashEscape.Gameplay.SprintPrediction",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSprintTest::RunTest(const FString& Parameters)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_SprintTest")));
    FWorldContext& Context=GEngine->CreateNewWorldContext(EWorldType::Game);Context.SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);State->EndTime=1000;
    World->BeginPlay();State->HandleBeginPlay();World->SpawnActor<ACRBowl>();
    auto* Driver=World->SpawnActor<ACRDriver>(FVector(0,0,105),FRotator::ZeroRotator);
    auto* AI=World->SpawnActor<AAIController>();AI->Possess(Driver);
    auto* Move=CastChecked<UCRMovement>(Driver->GetCharacterMovement());
    // BeginPlay randomizes unpossessed drivers. Exercise the three movement
    // profiles explicitly, then measure actual travel for the standard runner.
    FCRSavedMove ProfileMove;
    auto CheckProfile=[&](uint8 Selection,float Walk,float Run)
    {
        Driver->ColorIndex=Selection;
        ProfileMove.bSavedSprint=true;
        Move->UpdateFromCompressedFlags(ProfileMove.GetCompressedFlags());
        TestEqual(TEXT("Sprint respects the selected runner"),Move->GetMaxSpeed(),Run);
        ProfileMove.Clear();
        Move->UpdateFromCompressedFlags(ProfileMove.GetCompressedFlags());
        TestEqual(TEXT("Release respects the selected runner"),Move->GetMaxSpeed(),Walk);
    };
    CheckProfile(CRCharacters::MirageSelection,CRCharacters::MirageWalkSpeed,CRCharacters::MirageRunSpeed);
    CheckProfile(CRCharacters::ModelSelection(12),260.f,490.f);
    CheckProfile(CRCharacters::ModelSelection(0),360.f,650.f);
    auto Travel=[&](){for(int32 i=0;i<70;++i){Driver->AddMovementInput(FVector(1,0,0),1,true);++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);}return Driver->GetVelocity().Size2D();};
    const double RunSpeed=Travel();TestTrue(TEXT("Normal run is 3.6 m/s"),FMath::IsNearlyEqual(RunSpeed,360.,5.));
    FCRSavedMove Saved;Saved.bSavedSprint=true;
    Move->UpdateFromCompressedFlags(Saved.GetCompressedFlags());const double SprintSpeed=Travel();
    TestTrue(TEXT("Server decodes sprint flag into accelerated movement"),FMath::IsNearlyEqual(SprintSpeed,650.,5.));
    Saved.Clear();Move->UpdateFromCompressedFlags(Saved.GetCompressedFlags());
    TestTrue(TEXT("Releasing sprint returns to normal running"),FMath::IsNearlyEqual(Travel(),360.,5.));
    State->bOver=true;TestEqual(TEXT("Sprint cannot bypass end of round"),Move->GetMaxSpeed(),0.f);
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);return true;
}
#endif
