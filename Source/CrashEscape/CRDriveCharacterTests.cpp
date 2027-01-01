#include "CRGame.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "CRDriveCharacter.h"
#include "CRBowl.h"
#include "CRDriveProfiles.h"
#include "CRMovingFleetData.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDriveCharacters,"CrashEscape.Physics.DriveCharacters",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDriveCharacters::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-3;State->EndTime=10000;
    W->BeginPlay();State->HandleBeginPlay();
    auto* Ground=W->SpawnActor<AActor>();
    auto* Floor=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(Floor);
    Floor->SetBoxExtent(FVector(25000,25000,25));
    Floor->SetWorldLocation({0,0,-25});Floor->SetCollisionProfileName(TEXT("BlockAll"));Floor->RegisterComponent();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Step=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);};
    TSet<FString> Profiles;
    double Fast=0.,Slow=1000.,Tight=0.,Wide=360.;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const auto Tune=CRDriveCharacter::For(Model.Kind);
        const FString Id=FString::Printf(TEXT("kind=%d "),int(Model.Kind));
        Profiles.Add(FString::Printf(TEXT("%.2f/%.2f/%.2f/%.2f/%.2f"),Tune.Spool,Tune.Launch,Tune.Mid,Tune.Rack,Tune.Arc));
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,140),FRotator::ZeroRotator,Spawn);
        Car->Configure(Model.Kind);Car->ParkOnGround();
        auto* Driver=W->SpawnActor<ACRDriver>(FVector(0,-320,125),FRotator::ZeroRotator,Spawn);
        auto* AI=W->SpawnActor<AAIController>();AI->Possess(Driver);
        TestTrue(Id+TEXT("driver seated"),Driver->Enter(Car));
        TestTrue(Id+TEXT("mass, health and terminal torque preserved"),
            FMath::Abs(Car->Collision->GetMass()-CRDriveProfiles::Get(Model.Kind).Mass)<1.f&&
            Car->MaxHealth()==CRDriveProfiles::Get(Model.Kind).Durability&&
            CRDriveCharacter::TorqueScale(Tune,Car->Speed(),Car->Speed(),0.f)==1.f);
        auto Drive=[&](float Gas,float Steer){Car->SetDriveInput(Gas,Steer);Step();};
        for(int I=0;I<40;++I)Drive(0,0);
        // Same driver demand on every chassis. No velocity writes within a run.
        for(int I=0;I<90;++I)Drive(1,0);
        const double Launch=Car->GetVelocity().Size2D()*.036;
        auto StartAt60=[&]()
        {
            for(int I=0;I<30;++I)Drive(0,0);
            Car->SetActorLocationAndRotation(FVector(0,0,Car->GetActorLocation().Z),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
            Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
            Car->Collision->SetPhysicsLinearVelocity({60./.036,0,0});Car->Collision->WakeAllRigidBodies();
            Car->CurrentGear=3;Car->GearShiftUntil=0;Car->FrontSteerAngle=0;
        };
        StartAt60();
        double PeakSlip=0.,MinUp=1.,Rack=0.;
        for(int I=0;I<48;++I)
        {
            Drive(0,.70f);
            if(I==5)Rack=Car->FrontSteerAngle;
            PeakSlip=FMath::Max(PeakSlip,FMath::Abs(Car->GetVelocity()|Car->GetActorRightVector()));
            MinUp=FMath::Min(MinUp,Car->GetActorUpVector().Z);
        }
        const double Yaw=Car->GetActorRotation().Yaw;
        StartAt60();
        int Frames=0;
        while(Frames<180&&Car->Collision->GetPhysicsLinearVelocity().X>25.){Drive(-1,0);++Frames;}
        const double Brake=Car->GetActorLocation().X*.01;
        AddInfo(FString::Printf(TEXT("CR_HANDLING_FLEET kind=%d v1.5_kmh=%.2f rack100ms_deg=%.2f yaw800ms_deg=%.2f slip_kmh=%.2f brake60_m=%.2f time=%.2f min_up=%.3f"),
            int(Model.Kind),Launch,Rack,Yaw,PeakSlip*.036,Brake,Frames/60.,MinUp));
        TestTrue(Id+TEXT("progressive input, positive turn, stable tyres"),Launch>12.&&Rack>0.&&Yaw>2.&&Yaw<80.&&PeakSlip<950.&&MinUp>.82);
        TestTrue(Id+TEXT("service braking and no impacts"),Frames>5&&Frames<180&&Brake>1.&&Brake<30.&&Car->ImpactCount==0);
        Fast=FMath::Max(Fast,Launch);Slow=FMath::Min(Slow,Launch);
        Tight=FMath::Max(Tight,Yaw);Wide=FMath::Min(Wide,Yaw);
        Driver->Destroy();AI->Destroy();Car->Destroy();Step();
    }
    TestEqual(TEXT("Each playable model has its own response"),Profiles.Num(),19);
    TestTrue(TEXT("Identical pedals and steering produce distinct motion"),Fast>Slow*1.1&&Tight>Wide*1.12);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}

// Repeat the in-arena bank sequence separately so every model experiences
// exactly the same order of changes to the breakable perimeter as in Handling.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDrivingBank,"CrashEscape.Physics.DriveBank",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDrivingBank::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-3;S->EndTime=10000;
    W->BeginPlay();S->HandleBeginPlay();
    W->SpawnActor<ACRBowl>();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        FVector Start=ACRBowl::PointOnPerimeter(0,1300);Start.Z+=90;
        const auto Rotation=FRotationMatrix::MakeFromZX(ACRBowl::NormalAt(Start),FVector(0,1,0)).Rotator();
        auto* Car=W->SpawnActor<ACRVehicle>(Start,Rotation,P);Car->Configure(Model.Kind);Car->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(Start+FVector(0,-300,100),FRotator::ZeroRotator,P);
        auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);
        TestTrue(TEXT("Driver enters bank car"),D->Enter(Car));
        double Up=1.;int At=0;FVector Worst=Start;int Wheels=0;
        for(int I=0;I<600;++I)
        {
            Car->SetDriveInput(.55f,I<60?0.f:I<270?1.f:I<450?-1.f:1.f);
            ++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60.f);
            if(Car->GetActorUpVector().Z<Up)
            {
                Up=Car->GetActorUpVector().Z;At=I;Worst=Car->GetActorLocation();Wheels=Car->GroundedWheels;
            }
        }
        AddInfo(FString::Printf(TEXT("DRIVE_BANK kind=%d minimum=%.3f frame=%d position=%s contacts=%d"),
            int(Model.Kind),Up,At,*Worst.ToString(),Wheels));
        TestTrue(TEXT("Full lock across the bank keeps the chassis upright"),Up>.35);
        D->Destroy();Car->Destroy();AI->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
