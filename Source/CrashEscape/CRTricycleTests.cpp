#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRTricycleTest,"CrashEscape.Physics.Tricycle",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRTricycleTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_Tricycle")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* Ground=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(Box);Box->SetBoxExtent(FVector(30000,10000,25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->RegisterComponent();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const bool Trace=FParse::Param(FCommandLine::Get(),TEXT("CRTricycleTrace"));
    int32 OnlyRun=INDEX_NONE,Trials=0;FParse::Value(FCommandLine::Get(),TEXT("CRTricycleRun="),OnlyRun);
    for(int Run=0;Run<4;++Run)
    {
        if(OnlyRun!=INDEX_NONE&&Run!=OnlyRun)continue;++Trials;
        const int FPS=Run==0?30:60;const float Dt=1.f/FPS;Box->SetWorldRotation(FRotator(Run>=2?18:0,0,0));Box->SetWorldLocation(-Box->GetUpVector()*25);
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,200),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Tricycle);if(Run==3)C->SetActorScale3D(FVector(1.5f));C->ParkOnGround();
        TestTrue(TEXT("Separated trike assets load"),C->HasMechanicalModel());TestEqual(TEXT("Three contacts only"),C->WheelCount(),3);
        const auto* M=CRMovingFleet::Find(C->Kind);TestNotNull(TEXT("Trike model definition"),M);
        TestTrue(TEXT("Front pair and single centred rear wheel"),M&&M->Contacts[0].X>0&&M->Contacts[1].X>0&&M->Contacts[0].Y*M->Contacts[1].Y<0&&M->Contacts[2].X<0&&FMath::Abs(M->Contacts[2].Y)<.01f);
        auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-230,30),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Enter trike"),D->Enter(C));
        auto Drive=[&](float Seconds,float Throttle,float Steer=0,const TCHAR* Stage=TEXT("drive"))
        {
            const float StartYaw=C->GetActorRotation().Yaw;float MinUp=C->GetActorUpVector().Z,PeakTurn=0;
            AddInfo(FString::Printf(TEXT("TRIKE_PHASE run=%d fps=%d stage=%s point=before throttle=%.3f steer=%.3f signed_speed=%.6f yaw=%.6f up=%.6f gear=%d rack=%.6f"),Run,FPS,Stage,Throttle,Steer,FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector()),StartYaw,C->GetActorUpVector().Z,C->CurrentGear,C->FrontSteerAngle));
            for(int I=0;I<FPS*Seconds;++I)
            {
                C->SetDriveInput(Throttle,Steer);++GFrameCounter;W->Tick(LEVELTICK_All,Dt);
                MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));PeakTurn=FMath::Max(PeakTurn,FMath::Abs(FMath::FindDeltaAngleDegrees(StartYaw,float(C->GetActorRotation().Yaw))));
                if(Trace)AddInfo(FString::Printf(TEXT("TRIKE_FRAME run=%d fps=%d stage=%s frame=%d global=%llu time=%.6f signed_speed=%.6f yaw=%.6f yaw_rate=%.6f up=%.6f pitch=%.6f roll=%.6f gear=%d rack=%.6f contacts=%d"),
                    Run,FPS,Stage,I,GFrameCounter,W->GetTimeSeconds(),FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector()),C->GetActorRotation().Yaw,C->Collision->GetPhysicsAngularVelocityInRadians().Z,C->GetActorUpVector().Z,C->GetActorRotation().Pitch,C->GetActorRotation().Roll,C->CurrentGear,C->FrontSteerAngle,C->GroundedWheels));
            }
            AddInfo(FString::Printf(TEXT("TRIKE_PHASE run=%d fps=%d stage=%s point=after signed_speed=%.6f yaw=%.6f yaw_delta=%.6f peak_turn=%.6f up=%.6f min_up=%.6f gear=%d rack=%.6f"),
                Run,FPS,Stage,FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector()),C->GetActorRotation().Yaw,FMath::FindDeltaAngleDegrees(StartYaw,float(C->GetActorRotation().Yaw)),PeakTurn,C->GetActorUpVector().Z,MinUp,C->CurrentGear,C->FrontSteerAngle));
        };
        Drive(2,0);TestEqual(TEXT("All three wheels supported"),int(C->GroundedWheels),3);const FVector Start=C->GetActorLocation();
        auto Clearance=[&]()
        {
            float Minimum=FLT_MAX;
            for(int32 Part=0;Part<M->Count;++Part)if(M->Parts[Part].Type==2)
            {
                const auto* Wheel=C->MechanicalParts[Part].Get();
                const float Radius=M->Parts[Part].Radius*FMath::Abs(C->GetActorScale3D().Z);
                const float Gap=FVector::DotProduct(Wheel->GetComponentLocation(),Box->GetUpVector())-Radius;
                Minimum=FMath::Min(Minimum,Gap);
            }
            return Minimum;
        };
        TestTrue(TEXT("Visible tyres remain above road after settling, including scaled trike"),Clearance()>-3.f);
        Drive(5,1);AddInfo(FString::Printf(TEXT("TRIKE run=%d travel=%.0f speed=%.0f gear=%d up=%.3f"),Run,C->GetActorLocation().X-Start.X,C->GetVelocity().Size2D(),C->CurrentGear,C->GetActorUpVector().Z));
        TestTrue(TEXT("Climbs and accelerates with rear wheel drive"),C->GetActorLocation().X-Start.X>700&&C->CurrentGear>0);
        TestTrue(TEXT("No damage from ordinary driving"),C->Health>C->MaxHealth()*.98f&&C->ImpactCount==0);
        if(Run<2)
        {
            TestTrue(TEXT("Progresses through gearbox"),C->CurrentGear>=3);
            for(int I=0;I<FPS*4;++I){C->SetDriveInput(C->GetVelocity().Size2D()>50?-1.f:0.f,0);++GFrameCounter;W->Tick(LEVELTICK_All,Dt);}
            TestTrue(TEXT("Brakes stop trike"),C->GetVelocity().Size2D()<150);
            Drive(2,-1,0,TEXT("reverse"));TestTrue(TEXT("Reverse propels rearwards"),FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector())<-100);
            // Separate the gear change from steering. Reverse and forward
            // steering curve in opposite directions and can cancel each other.
            Drive(2,1,0,TEXT("reverse_to_forward"));
            TestTrue(TEXT("Returns to forward gear after reversing"),C->CurrentGear>0&&FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector())>100);
            const float SteeringStart=C->GetActorRotation().Yaw;
            Drive(3,1,.35f,TEXT("forward_steer"));
            const float Turn=FMath::FindDeltaAngleDegrees(SteeringStart,float(C->GetActorRotation().Yaw));
            TestTrue(TEXT("Steers without tipping over"),Turn>8&&C->GetActorUpVector().Z>.7);
            C->bHandbrake=true;Drive(2,0);C->bHandbrake=false;
            D->ExitVehicle(false);TestNull(TEXT("Driver exits trike"),D->Vehicle.Get());
        }
        D->Destroy();AI->Destroy();C->Destroy();
    }
    TestTrue(TEXT("Tricycle run filter selects an existing legacy case"),Trials>0);
    if(OnlyRun==INDEX_NONE)TestEqual(TEXT("All four original tricycle fixtures execute"),Trials,4);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
