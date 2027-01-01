#include "CRGame.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRHandbrakeMudTest,"CrashEscape.Physics.HandbrakeMud",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRHandbrakeMudTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_HandbrakeMud")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Box->SetBoxExtent(FVector(50000,10000,25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->RegisterComponent();Box->SetWorldLocation(FVector(0,0,-25));
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Tick=[&](int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    float Distance[2]={},Slip[2]={};
    for(int Run=0;Run<2;++Run)
    {
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);C->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(FVector(0,-250,100),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Brake test driver enters"),D->Enter(C));
        Tick(30);C->Collision->SetPhysicsLinearVelocity(FVector(1800,0,0));
        for(int I=0;I<90;++I){D->DriveVehicle(0,0,Run==1);Tick(1);Slip[Run]=FMath::Max(Slip[Run],C->WheelSlip);}
        Distance[Run]=C->GetActorLocation().X;
        AddInfo(FString::Printf(TEXT("HANDBRAKE run=%d distance=%.1f speed=%.1f slip=%.2f"),Run,Distance[Run],C->GetVelocity().Size2D(),Slip[Run]));
        if(Run==1)
        {
            D->DriveVehicle(0,0,false);Tick(2);TestFalse(TEXT("Releasing Space releases brake"),C->bHandbrake);
            D->DriveVehicle(0,0,true);Tick(45);TestFalse(TEXT("Lost input cannot leave brake stuck"),C->bHandbrake);
            Floor->Tags.Add(TEXT("CR_SurfaceMud"));for(int I=0;I<100;++I){D->DriveVehicle(1,0,false);Tick(1);}
            TestTrue(TEXT("Mud coats tyres when in contact"),C->TyreMud>.75f);
            const float Dirty=C->TyreMud;Floor->Tags.Reset();for(int I=0;I<120;++I){D->DriveVehicle(.3f,0,false);Tick(1);}
            TestTrue(TEXT("Dirt persists briefly and wears off on asphalt"),C->TyreMud>.3f&&C->TyreMud<Dirty-.05f);
        }
        D->Destroy();AI->Destroy();C->Destroy();Tick(1);
    }
    TestTrue(TEXT("Rear brake appreciably shortens stopping distance"),Distance[1]<Distance[0]*.75f&&Distance[1]>150);
    TestTrue(TEXT("Locked rear tyres produce skid feedback"),Slip[1]>.5f&&Slip[1]>Slip[0]+.2f);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetSlopeBrake,"CrashEscape.Physics.FleetSlopeBrake",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFleetSlopeBrake::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_FleetSlopeBrake")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();
    W->SetGameState(State);
    State->EndTime=10000;
    W->BeginPlay();
    State->HandleBeginPlay();

    auto* Floor=W->SpawnActor<AActor>();
    auto* Box=NewObject<UBoxComponent>(Floor);
    Floor->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(7500,7500,25));
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    const FQuat Slope=FRotator(16,0,0).Quaternion();
    const FVector Normal=Slope.GetUpVector();
    Box->SetWorldLocationAndRotation(-Normal*25,Slope);
    Box->RegisterComponent();

    FActorSpawnParameters P;
    P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    constexpr float Step=1.f/60.f;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        for(const float Yaw:{0.f,90.f,180.f})
        {
            auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,150),FRotator(0,Yaw,0),P);
            Car->Configure(Model.Kind);
            Car->ParkOnGround();
            auto* Driver=W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,0,180),FRotator::ZeroRotator,P);
            auto* AI=W->SpawnActor<AAIController>();
            AI->Possess(Driver);
            TestTrue(TEXT("Driver seats on the incline"),Driver->Enter(Car));

            FVector Held;
            double Drift=0,PeakVertical=0,MaxPenetration=0;
            uint8 MinContacts=4;
            for(int Frame=0;Frame<240;++Frame)
            {
                Driver->DriveVehicle(0,0,true);
                ++GFrameCounter;
                W->Tick(LEVELTICK_All,Step);
                if(Frame==60)Held=Car->GetActorLocation();
                if(Frame<=60)continue;
                Drift=FMath::Max(Drift,FVector::Dist2D(Held,Car->GetActorLocation()));
                PeakVertical=FMath::Max(PeakVertical,FMath::Abs(Car->GetVelocity().Z));
                MinContacts=FMath::Min(MinContacts,Car->GroundedWheels);
                for(int Index=0;Index<Model.Count;++Index)
                {
                    if(Model.Parts[Index].Type!=2)continue;
                    const FVector Centre=Car->MechanicalParts[Index]->GetComponentLocation();
                    const double Radius=Model.Parts[Index].Radius*Car->GetActorScale3D().Z;
                    MaxPenetration=FMath::Max(MaxPenetration,Radius-FVector::DotProduct(Centre,Normal));
                }
            }
            AddInfo(FString::Printf(TEXT("SLOPE_BRAKE model=%d yaw=%.0f drift_cm=%.1f vz_cmps=%.1f supported=%u tire_depth_cm=%.1f"),
                int(Model.Kind),Yaw,Drift,PeakVertical,MinContacts,MaxPenetration));
            TestTrue(TEXT("Held handbrake keeps a healthy car stationary on a dry bank"),Drift<20&&PeakVertical<18&&MinContacts>=3);
            TestTrue(TEXT("Tyres stay above the support plane within tread tolerance"),MaxPenetration<4);
            Driver->ExitVehicle(false);
            Driver->Destroy();
            AI->Destroy();
            Car->Destroy();
        }
    }
    W->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(W);
    W->DestroyWorld(false);
    return true;
}
#endif
