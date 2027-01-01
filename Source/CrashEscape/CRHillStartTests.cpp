#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRHillStart,"CrashEscape.Physics.HillStart",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRHillStart::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_HillStart")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* Ramp=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Ramp);Ramp->SetRootComponent(Box);Box->SetBoxExtent(FVector(30000,5000,25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->RegisterComponent();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(const auto& Model:CRMovingFleet::ActiveModels)for(int Run=0;Run<8;++Run)
    {
        const int Kind=int(Model.Kind);const int FPS=Run==6?30:Run==7?120:60;
        const float Dt=1.f/FPS,Angle=Run==1||Run==3?28.f:Run==4||Run==5?-18.f:18.f;
        const bool Reverse=Run==2||Run==3||Run==5;
        Box->SetWorldRotation(FRotator(Angle,0,0));Box->SetWorldLocation(-Box->GetUpVector()*25);
        auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,Dt);};Tick();
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,180),FRotator(0,Reverse?180:0,0),P);C->Configure(ECRVehicleKind(Kind));C->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-240,30),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Enter slope test car"),D->Enter(C));
        for(int I=0;I<FPS*2;++I){C->SetDriveInput(0,0);Tick();}
        const float Held=C->GetActorLocation().X;for(int I=0;I<FPS*2;++I){C->SetDriveInput(0,0);Tick();}
        TestTrue(TEXT("Grounded vehicle holds a stopped hill start"),FMath::Abs(C->GetActorLocation().X-Held)<40);
        if(Run==1||Run==3)C->Health=C->MaxHealth()*.65f;
        if(Run>=6){C->CurrentGear=1;C->Collision->SetPhysicsLinearVelocity(-C->GetActorForwardVector()*150);}
        const FVector Start=C->GetActorLocation();float Worst=0;
        for(int I=0;I<FPS*5;++I){C->SetDriveInput(Reverse?-1:1,0);Tick();Worst=FMath::Min(Worst,float(C->GetActorLocation().X-Start.X));}
        const float Travel=C->GetActorLocation().X-Start.X;
        AddInfo(FString::Printf(TEXT("HILL_START kind=%d fps=%d slope=%.0f reverse=%d travel=%.1f rollback=%.1f gear=%d"),Kind,FPS,Angle,Reverse,Travel,Worst,C->CurrentGear));
        TestTrue(TEXT("Selected drive direction traverses the slope without a run-up"),Travel>700&&Worst>-80&&(Reverse?C->CurrentGear<0:C->CurrentGear>0));
        D->Destroy();C->Destroy();AI->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
