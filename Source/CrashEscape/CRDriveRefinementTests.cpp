#include "CRGame.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDriveRefinement,"CrashEscape.Physics.DriveRefinement",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDriveRefinement::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_DriveRefinement")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Box->SetBoxExtent(FVector(30000,30000,25));Box->SetWorldLocation(FVector(0,0,-25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetMobility(EComponentMobility::Static);Box->RegisterComponent();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    float Speeds[3]={};
    for(int Run=0;Run<3;++Run)
    {
        const int FPS=Run==0?30:Run==1?60:120;const float Dt=1.f/FPS;
        auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,Dt);};
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,90),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Rocket);C->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(FVector(0,-300,100),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Driver enters gearbox test car"),D->Enter(C));
        for(int I=0;I<FPS;++I)Tick();
        int LastGear=0,Mask=0,Cuts=0;float At90=-1,At81=-1,Speed3=0;float StartRPM=0;bool SawRPMDrop=false;
        for(int I=0;I<FPS*16;++I)
        {
            C->SetDriveInput(1,0);Tick();
            const int Gear=C->CurrentGear;Mask|=1<<FMath::Max(0,Gear);
            if(Gear>LastGear&&LastGear>0)
            {
                TestEqual(TEXT("Full throttle gears advance one at a time"),Gear,LastGear+1);++Cuts;StartRPM=C->EngineRPM;
                TestTrue(TEXT("Clutch shift cuts transmitted wheel force"),C->TransmissionTorque()<.12f);
                AddInfo(FString::Printf(TEXT("GEAR_TRACE fps=%d t=%.2f gear=%d speed=%.1f rpm=%.0f"),FPS,I*Dt,Gear,C->GetVelocity().Size2D()*.036f,C->EngineRPM));
            }
            if(StartRPM>0&&C->EngineRPM<StartRPM-400)SawRPMDrop=true;
            LastGear=Gear;const float V=C->GetVelocity().Size2D();
            if(I==FPS*3-1)Speed3=V;
            if(At90<0&&V>C->Speed()*.90f)At90=I*Dt;
            if(At81<0&&V>2250.f)At81=I*Dt;
            if(C->GetActorLocation().X>7000)C->SetActorLocation(FVector(0,0,C->GetActorLocation().Z),false,nullptr,ETeleportType::TeleportPhysics);
        }
        Speeds[Run]=C->GetVelocity().Size2D();
        AddInfo(FString::Printf(TEXT("DRIVE_REFINEMENT fps=%d speed3=%.1f final=%.1f time90=%.2f shifts=%d time81kmh=%.2f"),FPS,Speed3*.036f,Speeds[Run]*.036f,At90,Cuts,At81));
        TestTrue(TEXT("All five gears are physically reached"),(Mask&62)==62&&Cuts==4);
        TestTrue(TEXT("Engine speed visibly drops after a gear change"),SawRPMDrop);
        TestTrue(TEXT("Acceleration stays progressive while reaching the higher cruise speed sooner"),At90>4&&At90<6.5f&&Speed3>C->Speed()*.5f&&Speed3<C->Speed()*.85f);
        TestTrue(TEXT("Acceleration to the old 81 kmh benchmark is noticeably faster than 6.8 seconds"),At81>0&&At81<5.8f);
        const float Before=C->GetVelocity().Size2D();for(int I=0;I<FPS;++I){C->SetDriveInput(0,0);Tick();}
        TestTrue(TEXT("Lifting throttle coasts with engine braking instead of instant stop"),C->GetVelocity().Size2D()>Before*.55f&&C->GetVelocity().Size2D()<Before);
        for(int I=0;I<FPS*4;++I){C->SetDriveInput(-1,0);Tick();}
        TestTrue(TEXT("Braking reaches a stop before reverse engages"),C->CurrentGear==-1&&FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector())<-400);
        C->RepairAtGarage();for(int I=0;I<15;++I)C->Damage(6,C->GetActorLocation()+FVector(180,0,65));
        TestEqual(TEXT("Repeated light damage cannot tear off healthy wheels"),C->MissingMechanicalWheels(),0);
        TestTrue(TEXT("Accumulated dents remain compact"),C->Dents.Num()>0&&C->Dents[0].Push.Size()<=35.01f);
        D->Destroy();C->Destroy();AI->Destroy();
    }
    TestTrue(TEXT("30 and 120 FPS deliver similar top speed"),FMath::Abs(Speeds[0]-Speeds[2])<Speeds[1]*.08f);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
