#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRArmoredTest,"CrashEscape.Physics.Armored",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRArmoredTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_Armored")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* Ground=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(Box);Box->SetBoxExtent(FVector(30000,10000,25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->RegisterComponent();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int Run=0;Run<4;++Run)
    {
        const int FPS=Run==0?30:60;const float Dt=1.f/FPS;Box->SetWorldRotation(FRotator(Run>=2?18:0,0,0));Box->SetWorldLocation(-Box->GetUpVector()*25);
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,200),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Armored);if(Run==3)C->SetActorRotation(FRotator(0,180,0));C->ParkOnGround();
        TestTrue(TEXT("Separated armoured buggy assets load"),C->HasMechanicalModel());TestEqual(TEXT("Four separate wheels"),C->WheelCount(),4);
        const auto* M=CRMovingFleet::Find(C->Kind);TestNotNull(TEXT("Armoured buggy model definition"),M);
        for(int Part=0;M&&Part<M->Count;++Part)
        {
            UStaticMesh* Mesh=C->MechanicalParts[Part]->GetStaticMesh();
            TestNotNull(TEXT("Original body/wheel mesh loaded"),Mesh);
            if(Mesh)TestEqual(TEXT("Four LODs per moving part"),Mesh->GetNumLODs(),4);
        }
        TestTrue(TEXT("Front and rear pairs have independent contacts"),M&&M->Contacts[0].X>0&&M->Contacts[1].X>0&&M->Contacts[0].Y*M->Contacts[1].Y<0&&M->Contacts[2].X<0&&M->Contacts[2].Y*M->Contacts[3].Y<0);
        auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-230,30),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Enter armoured buggy"),D->Enter(C));
        auto Drive=[&](float Seconds,float Throttle,float Steer=0){for(int I=0;I<FPS*Seconds;++I){C->SetDriveInput(Throttle,Steer);++GFrameCounter;W->Tick(LEVELTICK_All,Dt);}};
        Drive(2,0);TestEqual(TEXT("Four suspension contacts supported"),int(C->GroundedWheels),4);const FVector Start=C->GetActorLocation();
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
        TestTrue(TEXT("Visible tyres remain above road after settling, including scaled armoured buggy"),Clearance()>-3.f);
        const FQuat WheelBefore=C->MechanicalParts[1]->GetRelativeRotation().Quaternion();Drive(5,Run==3?-1:1);
        TestTrue(TEXT("Wheel spin advances with travel"),!WheelBefore.Equals(C->MechanicalParts[1]->GetRelativeRotation().Quaternion(),.001));AddInfo(FString::Printf(TEXT("ARMORED run=%d travel=%.0f speed=%.0f gear=%d up=%.3f"),Run,C->GetActorLocation().X-Start.X,C->GetVelocity().Size2D(),C->CurrentGear,C->GetActorUpVector().Z));
        TestTrue(TEXT("All-wheel drive climbs from rest forward and reverse"),C->GetActorLocation().X-Start.X>700&&(Run==3?C->CurrentGear==-1:C->CurrentGear>0));
        TestTrue(TEXT("No damage from ordinary driving"),C->Health>C->MaxHealth()*.98f&&C->ImpactCount==0);
        if(Run<2)
        {
            TestTrue(TEXT("Progresses through gearbox"),C->CurrentGear>=3);
            for(int I=0;I<FPS*4;++I){C->SetDriveInput(C->GetVelocity().Size2D()>50?-1.f:0.f,0);++GFrameCounter;W->Tick(LEVELTICK_All,Dt);}
            TestTrue(TEXT("Brakes stop armoured buggy"),C->GetVelocity().Size2D()<150);
            Drive(2,-1);TestTrue(TEXT("Reverse propels rearwards"),FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector())<-100);
            Drive(3,1,.35f);TestTrue(TEXT("Steers without tipping over"),FMath::Abs(C->GetActorRotation().Yaw)>8&&C->GetActorUpVector().Z>.7);
            C->bHandbrake=true;Drive(2,0);TestTrue(TEXT("Handbrake removes most speed"),C->GetVelocity().Size2D()<220);C->bHandbrake=false;
            D->ExitVehicle(false);TestNull(TEXT("Driver exits armoured buggy"),D->Vehicle.Get());
        }
        const int32 StruckWheel=Run%4;
        const FVector WheelHit=C->GetActorTransform().TransformPosition(C->PhysicsContact(StruckWheel)+FVector(0,0,23));
        C->Damage(C->MaxHealth()*.8f,WheelHit);
        TestTrue(TEXT("Severe local impact dents armour and releases only the struck wheel"),
            C->Dents.Num()>0&&C->MissingMechanicalWheels()==1&&C->IsMechanicalWheelMissing(StruckWheel));
        for(const auto& Dent:C->Dents)TestTrue(TEXT("Armour cannot fold through the cabin"),Dent.Push.Size()<=28.01f);
        C->RepairAtGarage();TestEqual(TEXT("Repair restores all four wheels"),C->MissingMechanicalWheels(),0);
        TestTrue(TEXT("Repair clears wear and restores health"),C->Dents.IsEmpty()&&C->Health==C->MaxHealth());
        D->Destroy();AI->Destroy();C->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
