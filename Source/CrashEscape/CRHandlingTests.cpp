#include "CRGame.h"
#include "CRBowl.h"
#include "CRMovingFleetData.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRHandlingTest,"CrashEscape.Physics.Handling",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRHandlingTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_Handling")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(50000,50000,25));Box->SetWorldLocation(FVector(0,0,-25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetCollisionObjectType(ECC_WorldStatic);Box->SetMobility(EComponentMobility::Static);Box->RegisterComponent();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int32 FPS:{30,60,120})for(const auto& ActiveModel:CRMovingFleet::ActiveModels)
    {
        const int32 Kind=int32(ActiveModel.Kind);const float Dt=1.f/FPS;auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,Dt);};
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,90),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind(Kind));Car->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(FVector(0,-300,100),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);D->Enter(Car);
        auto Reset=[&](){Car->SetActorLocationAndRotation(FVector(0,0,90),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);for(int32 F=0;F<FPS*2;++F){Car->SetDriveInput(0,0);Tick();}};
        for(float Throttle:{.45f,1.f})
        {
            Reset();float MinUp=1,MaxSlip=0;int32 AirFrames=0;
            for(int32 F=0;F<FPS*10;++F)
            {
                const float T=F*Dt;const float Steer=T<1?0:((int32((T-1)/.65f)%2)?-1.f:1.f);
                Car->SetDriveInput(Throttle,Steer);Tick();
                MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));
                MaxSlip=FMath::Max(MaxSlip,float(FMath::Abs(FVector::DotProduct(Car->GetVelocity(),Car->GetActorRightVector()))));
                if(Car->GroundedWheels==0)++AirFrames;
            }
            AddInfo(FString::Printf(TEXT("HANDLING kind=%d fps=%d throttle=%.2f minUp=%.3f maxSlip=%.1f airFrames=%d"),Kind,FPS,Throttle,MinUp,MaxSlip,AirFrames));
            TestTrue(TEXT("Rapid left-right steering stays upright on level ground"),MinUp>.82f);
            TestTrue(TEXT("Slalom keeps road contact"),AirFrames<FPS/4);
            TestTrue(TEXT("No damage from steering alone"),Car->ImpactCount==0);
        }
        Reset();Car->Collision->SetPhysicsLinearVelocity(FVector(600,0,0));
        float ReversedAt=-1;for(int32 F=0;F<FPS*2;++F){Car->SetDriveInput(.45f,F<FPS?1:-1);Tick();if(F>=FPS&&ReversedAt<0&&Car->Collision->GetPhysicsAngularVelocityInRadians().Z<-.1f)ReversedAt=(F-FPS)*Dt;}
        AddInfo(FString::Printf(TEXT("COUNTERSTEER kind=%d fps=%d reversal=%.3f"),Kind,FPS,ReversedAt));
        TestTrue(TEXT("Opposite steering changes yaw direction within half a second"),ReversedAt>=0&&ReversedAt<.5f);
        for(int32 Active=0;Active<2;++Active)
        {
            Reset();Car->Collision->SetPhysicsLinearVelocity(FVector(1400,0,0));const FVector Start=Car->GetActorLocation();float StoppedAt=-1,Distance=0;
            for(int32 F=0;F<FPS*3;++F){Car->SetDriveInput(Active?-1.f:0.f,0);Tick();if(Car->GetVelocity().Size2D()<60){StoppedAt=(F+1)*Dt;Distance=FVector::Dist2D(Start,Car->GetActorLocation());break;}}
            AddInfo(FString::Printf(TEXT("BRAKE kind=%d fps=%d active=%d time=%.2f distance=%.0f"),Kind,FPS,Active,StoppedAt,Distance));
            if(Active)
            {
                TestTrue(TEXT("Brake input stops promptly"),StoppedAt>0&&StoppedAt<1.5f);
                TestTrue(TEXT("Braking distance from 50 km/h stays bounded"),Distance<1150);
            }
            else TestTrue(TEXT("Releasing throttle preserves inertia with engine braking"),StoppedAt<0&&Car->GetVelocity().Size2D()>100&&Car->GetVelocity().Size2D()<1300);
        }
        D->Destroy();Car->Destroy();AI->Destroy();
    }
    Floor->Destroy();W->SpawnActor<ACRBowl>();
    for(const auto& ActiveModel:CRMovingFleet::ActiveModels)
    {
        const int32 Kind=int32(ActiveModel.Kind);auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);};
        FVector Start=ACRBowl::PointOnPerimeter(0,1300);Start.Z+=90;
        const FRotator Rotation=FRotationMatrix::MakeFromZX(ACRBowl::NormalAt(Start),FVector(0,1,0)).Rotator();
        auto* Car=W->SpawnActor<ACRVehicle>(Start,Rotation,P);Car->Configure(ECRVehicleKind(Kind));Car->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(Start+FVector(0,-300,100),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);D->Enter(Car);
        float MinUp=1;for(int32 F=0;F<600;++F)
        {
            const float Steer=F<60?0:(F<270?1.f:F<450?-1.f:1.f);
            Car->SetDriveInput(.55f,Steer);Tick();MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));
        }
        AddInfo(FString::Printf(TEXT("BANK kind=%d minUp=%.3f health=%.1f"),Kind,MinUp,Car->Health));
        TestTrue(TEXT("Turning across the actual arena bank does not overturn a healthy vehicle"),MinUp>.35f);
        D->Destroy();Car->Destroy();AI->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif


