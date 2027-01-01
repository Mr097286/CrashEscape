#include "CRGame.h"
#include "CRBowl.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "AIController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SceneComponent.h"
#include "Components/BoxComponent.h"
#include "CRDrivingSurface.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBowlDriveTest,"CrashEscape.Gameplay.BowlDriving",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBowlDriveTest::RunTest(const FString& Parameters)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_DerbyTestWorld")));
    FWorldContext& Context=GEngine->CreateNewWorldContext(EWorldType::Game);Context.SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);State->EndTime=1000;
    World->BeginPlay();State->HandleBeginPlay();World->SpawnActor<ACRBowl>();
    float MaxSlope=0,MaxHeight=0;int32 Traces=0,Missing=0,Misaligned=0;
    for(float X=-7750;X<=7750;X+=500)
        for(float Y=-5750;Y<=5750;Y+=500)
        {
            const FVector P(X,Y,0);if(ACRBowl::BoundaryDistance(P)>-100)continue;
            ++Traces;FHitResult Hit;
            if(!World->LineTraceSingleByChannel(Hit,P+FVector(0,0,2000),P-FVector(0,0,300),ECC_Visibility)){++Missing;continue;}
            if(FMath::Abs(Hit.ImpactPoint.Z-ACRBowl::HeightAt(P))>8)++Misaligned;
            MaxHeight=FMath::Max(MaxHeight,float(Hit.ImpactPoint.Z));
            MaxSlope=FMath::Max(MaxSlope,FMath::RadiansToDegrees(FMath::Acos(float(Hit.ImpactNormal.Z))));
        }
    TestEqual(TEXT("Ground is continuous across the extended footprint"),Missing,0);
    TestEqual(TEXT("Visual height and physical floor agree"),Misaligned,0);
    TestTrue(TEXT("Authored rolling terrain stays below its 29 degree grade budget"),MaxSlope<29);
    TestTrue(TEXT("Banks rise no higher than five metres"),MaxHeight<=501);
    TestTrue(TEXT("Central hill remains part of the rolling arena"),ACRBowl::HeightAt(FVector(-2600,300,0))>250);
    const FVector Camera=ACRBowl::ClampToArena(FVector(7400,0,0));
    TestTrue(TEXT("Camera reaches the new long end instead of the former circular limit"),Camera.X>7300);
    TestTrue(TEXT("Camera stays within a rounded corner"),ACRBowl::BoundaryDistance(ACRBowl::ClampToArena(FVector(10000,10000,0)))<-140);
    AddInfo(FString::Printf(TEXT("Derby surface: %d traces, peak height %.1f cm, maximum slope %.2f degrees"),Traces,MaxHeight,MaxSlope));

    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(ECRVehicleKind Kind:{ECRVehicleKind::Nitro,ECRVehicleKind::Bike})
    {
        FVector Start(4800,0,ACRBowl::HeightAt(FVector(4800,0,0))+110);
        auto* Car=World->SpawnActor<ACRVehicle>(Start,FRotator::ZeroRotator,Spawn);Car->Configure(Kind);Car->ParkOnGround();
        auto* Driver=World->SpawnActor<ACRDriver>(Start+FVector(0,-240,30),FRotator::ZeroRotator,Spawn);
        auto* AI=World->SpawnActor<AAIController>();AI->Possess(Driver);
        TestTrue(TEXT("Vehicle can be entered on the flat approach"),Driver->Enter(Car));
        auto DriveTo=[&](const FVector& Target,int32 MaxFrames)
        {
            for(int32 Frame=0;Frame<MaxFrames;++Frame)
            {
                FVector Direction=Target-Car->GetActorLocation();Direction.Z=0;
                if(Direction.Size2D()<220)return true;
                Car->DriveToward(Direction);
                if(Car->GetVelocity().Size2D()>850)Car->SetDriveInput(-.2f,Car->SteeringInput);
                ++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);
            }
            return false;
        };
        const FVector Bank=ACRBowl::PointOnPerimeter(0,1100);
        TestTrue(TEXT("Vehicle climbs the bank without nitro"),DriveTo(Bank,480));
        TestTrue(TEXT("Vehicle reaches bank under engine power"),Car->GetActorLocation().Z>350 && Car->GetVelocity().Size2D()>400);
        TestTrue(TEXT("Vehicle stays grounded after climbing"),Car->GroundedWheels>=2);
        TestTrue(TEXT("Model visibly follows the gentle slope"),FVector::DotProduct(Car->VisualRoot->GetUpVector(),FVector::UpVector)<.98);
        int32 Waypoints=0;float Lowest=10000;
        for(int32 i=1;i<=64;++i)
        {
            if(!DriveTo(ACRBowl::PointOnPerimeter(2*PI*i/64,1100),600))break;
            ++Waypoints;Lowest=FMath::Min(Lowest,float(Driver->GetActorLocation().Z));
        }
        AddInfo(FString::Printf(TEXT("Vehicle %d completed %d/64 bank waypoints; height %.1f; health %.1f"),int32(Kind),Waypoints,Lowest,Car->Health));
        TestEqual(TEXT("Full lap includes all four straight sides and rounded corners"),Waypoints,64);
        TestTrue(TEXT("Lap stays on the raised bank"),Lowest>400);
        TestTrue(TEXT("No accidental collision damage during the lap"),Driver->Vehicle==Car && Car->Health>Car->MaxHealth()-15);
        const FVector Shoulder=ACRBowl::PointOnPerimeter(0,280);
        TestTrue(TEXT("Vehicle reaches the flat shoulder above the bank"),DriveTo(Shoulder,600));
        TestTrue(TEXT("Shoulder has full bank height"),Driver->GetActorLocation().Z>590);
        Driver->ExitVehicle(false);
        TestTrue(TEXT("Manual exit works on the shoulder"),!Driver->Vehicle && !Driver->bDead && Driver->GetActorLocation().Z>590);
        TestTrue(TEXT("Player can reenter the parked vehicle"),Driver->Enter(Car));
        TestTrue(TEXT("Vehicle descends to the field"),DriveTo(FVector(5000,0,0),900));
        TestTrue(TEXT("Vehicle follows current field elevation"),FMath::Abs(Car->GetActorLocation().Z-ACRBowl::HeightAt(Car->GetActorLocation())-Car->WheelBottom())<35);
        // Use an actual current basin, not coordinates of the removed flat map.
        const FVector Pond=ACRBowl::PuddleCentre(0);FVector Approach=Pond-FVector(1000,0,0);Approach.Z=ACRBowl::HeightAt(Approach)+110;
        Car->SetActorLocationAndRotation(Approach,FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);Car->ParkOnGround();
        bool CrossedWater=false;float Bottom=FLT_MAX;
        for(int32 Frame=0;Frame<1200 && Car->GetActorLocation().X<Pond.X+1000;++Frame)
        {
            Car->DriveToward(Pond+FVector(1200,0,0)-Car->GetActorLocation());if(Car->GetVelocity().Size2D()>950)Car->SetDriveInput(-.2f,Car->SteeringInput);++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);
            CrossedWater|=Car->DrivingSurface==CRSurface::Mud;Bottom=FMath::Min(Bottom,float(Car->GetActorLocation().Z-Car->WheelBottom()-Pond.Z));
        }
        TestTrue(TEXT("Suspension follows the wet basin below water level"),CrossedWater&&Bottom<0&&Bottom>-90);
        TestTrue(TEXT("Car can drive all the way through a puddle"),Car->GetActorLocation().X>=Pond.X+1000 && Driver->Vehicle==Car);
        Driver->Destroy();Car->Destroy();AI->Destroy();
    }
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);
    return true;
}
#endif
