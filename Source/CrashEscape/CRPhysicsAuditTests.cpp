#include "CRGame.h"
#include "CRDestructibleProp.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FAuditWorld
{
    UWorld* W;
    UBoxComponent* Floor;
    FActorSpawnParameters Spawn;
    FAuditWorld()
    {
        W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
        auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
        auto* Ground=W->SpawnActor<AActor>();Floor=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(Floor);
        Floor->SetBoxExtent(FVector(15000,15000,25));Floor->SetWorldLocation(FVector(0,0,-25));Floor->SetCollisionProfileName(TEXT("BlockAll"));Floor->SetMobility(EComponentMobility::Static);Floor->RegisterComponent();
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    }
    ~FAuditWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
    void Tick(float Dt=1.f/60){++GFrameCounter;W->Tick(LEVELTICK_All,Dt);}
    ACRVehicle* Car(int Kind,float Z=100)
    {
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,Z),FRotator::ZeroRotator,Spawn);C->Configure(ECRVehicleKind(Kind));return C;
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRParkingSupportAudit,"CrashEscape.Physics.ParkingSupportLoss",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRParkingSupportAudit::RunTest(const FString&)
{
    FAuditWorld A;
    for(int K=0;K<=int(ECRVehicleKind::Muscle);++K)
    {
        auto* C=A.Car(K,650);
        for(int I=0;I<30;++I)A.Tick();
        AddInfo(FString::Printf(TEXT("PARK_AIR kind=%d z=%.2f gravity=%d coast=%d"),K,C->GetActorLocation().Z,C->Collision->IsGravityEnabled(),C->bCoasting));
        TestTrue(TEXT("An upright undriven car cannot park in midair"),C->bCoasting&&C->Collision->IsGravityEnabled()&&C->GetActorLocation().Z<500);
        C->Destroy();
        C=A.Car(K);C->ParkOnGround();const FVector Parked=C->GetActorLocation();
        for(int I=0;I<30;++I)A.Tick();
        TestTrue(TEXT("A supported parked car stays at its authored position"),FVector::Dist(C->GetActorLocation(),Parked)<3);
        A.Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        for(int I=0;I<30;++I)A.Tick();
        AddInfo(FString::Printf(TEXT("PARK_SUPPORT_LOSS kind=%d drop=%.2f contacts=%d"),K,Parked.Z-C->GetActorLocation().Z,C->GroundedWheels));
        TestTrue(TEXT("Removing support releases the parking brake and starts a real fall"),C->bCoasting&&C->GetActorLocation().Z<Parked.Z-90&&C->GroundedWheels==0);
        C->Destroy();A.Floor->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFrameRatePhysicsAudit,"CrashEscape.Physics.FrameRateRecovery",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFrameRatePhysicsAudit::RunTest(const FString&)
{
    FAuditWorld A;
    float DriveSpeeds[14][4]={};
    for(int K=0;K<=int(ECRVehicleKind::Muscle);++K)for(int FPS:{20,30,60,120})
    {
        const float Dt=1.f/FPS;auto* C=A.Car(K);C->ParkOnGround();
        auto* D=A.W->SpawnActor<ACRDriver>(FVector(0,-300,100),FRotator::ZeroRotator,A.Spawn);auto* AI=A.W->SpawnActor<AAIController>();AI->Possess(D);
        TestTrue(TEXT("Frame-rate test driver enters"),D->Enter(C));
        for(int I=0;I<FPS;++I){C->SetDriveInput(0,0);A.Tick(Dt);}
        float PeakZ=C->GetActorLocation().Z,MinUp=1;
        for(int I=0;I<FPS*3;++I)
        {
            C->SetDriveInput(1,0);A.Tick(Dt);PeakZ=FMath::Max(PeakZ,float(C->GetActorLocation().Z));MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));
        }
        const float Speed=C->GetVelocity().Size2D();
        DriveSpeeds[K][FPS==20?0:FPS==30?1:FPS==60?2:3]=Speed;
        TestTrue(TEXT("Every vehicle accelerates at low and high frame rates"),Speed>700&&C->GetActorLocation().X>1100);
        // Reproduce a diagonal shove followed by a single 100ms frame.
        C->Collision->SetPhysicsLinearVelocity(C->GetActorForwardVector()*1200+C->GetActorRightVector()*450);C->CurrentGear=2;
        C->SetDriveInput(0,0);A.Tick(.1f);
        float PeakSpeed=C->GetVelocity().Size(),RestSpeed=0,RestVertical=0;
        for(int I=0;I<FPS*4;++I)
        {
            C->SetDriveInput(FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector())>60?-1.f:0.f,0);A.Tick(Dt);
            if(FPS==20&&(K==10||K==11||K==13)&&I>=FPS*4-6)
                AddInfo(FString::Printf(TEXT("REST_DIAG kind=%d frame=%d velocity=%s spin=%s pose=%s gear=%d contacts=%d"),K,I,*C->GetActorQuat().UnrotateVector(C->GetVelocity()).ToString(),*C->Collision->GetPhysicsAngularVelocityInRadians().ToString(),*C->GetActorRotation().ToString(),int(C->CurrentGear),C->GroundedWheels));
            PeakSpeed=FMath::Max(PeakSpeed,float(C->GetVelocity().Size()));PeakZ=FMath::Max(PeakZ,float(C->GetActorLocation().Z));MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));
            if(I>=FPS*3){RestSpeed=FMath::Max(RestSpeed,float(C->GetVelocity().Size2D()));RestVertical=FMath::Max(RestVertical,FMath::Abs(float(C->GetVelocity().Z)));}
        }
        AddInfo(FString::Printf(TEXT("FRAME_RATE kind=%d fps=%d drive=%.1f stop=%.1f peakZ=%.1f up=%.3f peakSpeed=%.1f rest=%.1f vertical=%.1f"),K,FPS,Speed,C->GetVelocity().Size2D(),PeakZ,MinUp,PeakSpeed,RestSpeed,RestVertical));
        TestTrue(TEXT("A frame hitch does not create a launch or rollover on flat ground"),PeakZ<200&&MinUp>.65f&&PeakSpeed<1700);
        TestTrue(TEXT("Braking settles after the shove without persistent jitter"),RestSpeed<25&&RestVertical<15);
        TestTrue(TEXT("Normal acceleration and braking cause no collision damage"),C->ImpactCount==0&&C->Health>C->MaxHealth()*.98f);
        D->Destroy();AI->Destroy();C->Destroy();
    }
    for(int K=0;K<=int(ECRVehicleKind::Muscle);++K)
    {
        float Low=FLT_MAX,High=0;for(float V:DriveSpeeds[K]){Low=FMath::Min(Low,V);High=FMath::Max(High,V);}
        TestTrue(FString::Printf(TEXT("Vehicle %d keeps comparable acceleration from 20 to 120 FPS"),K),Low>High*.85f);
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFallingTreeAudit,"CrashEscape.Physics.FallingTreeVariants",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFallingTreeAudit::RunTest(const FString&)
{
    const TCHAR* Names[]={TEXT("T01_Oak"),TEXT("T02_Pine"),TEXT("T03_MonkeyHideout"),TEXT("T04_TyreSwing"),TEXT("T05_Palm"),TEXT("T06_ProtectedTree")};
    for(const TCHAR* Name:Names)
    {
        FAuditWorld A;
        auto* PC=A.W->SpawnActor<APlayerController>();
        auto* Tree=A.W->SpawnActor<ACRDestructibleProp>(FVector::ZeroVector,FRotator::ZeroRotator,A.Spawn);
        Tree->Kind=ECRPropKind::Tree;Tree->IntactMesh=LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Environment/Toy/Meshes/SM_%s.SM_%s"),Name,Name));
        Tree->Rebuild();PC->SetViewTarget(Tree);
        TestTrue(TEXT("Impact breaks tree"),Tree->ReceiveImpact(1700,FVector(-60,0,80),PC));
        AStaticMeshActor* Falling=nullptr;
        for(TActorIterator<AStaticMeshActor> It(A.W);It;++It)if(It->ActorHasTag(TEXT("CR_PropDebris"))&&It->GetStaticMeshComponent()->GetStaticMesh()==Tree->IntactMesh)Falling=*It;
        if(!TestNotNull(TEXT("Broken tree produces a physical trunk"),Falling))continue;
        TestTrue(TEXT("Trunk and crown have a bounded combined mass"),FMath::IsNearlyEqual(Falling->GetStaticMeshComponent()->GetMass(),260.f,1.f));
        const float InitialMassZ=Falling->GetStaticMeshComponent()->GetCenterOfMass().Z;
        float MinUp=1,PeakZ=0;
        // The mesh origin is at the roots and rises naturally during a fall;
        // use the body's centre of mass to detect an unwanted upward launch.
        for(int I=0;I<150;++I){A.Tick();MinUp=FMath::Min(MinUp,float(Falling->GetActorUpVector().Z));PeakZ=FMath::Max(PeakZ,float(Falling->GetStaticMeshComponent()->GetCenterOfMass().Z)-InitialMassZ);}
        AddInfo(FString::Printf(TEXT("TREE_FALL model=%s minUp=%.3f up=%.3f rise=%.1f com=%s extent=%s"),Name,MinUp,Falling->GetActorUpVector().Z,PeakZ,*Falling->GetStaticMeshComponent()->GetCenterOfMass().ToString(),*Falling->GetStaticMeshComponent()->Bounds.BoxExtent.ToString()));
        TestTrue(TEXT("A severed tree tips over instead of remaining upright"),MinUp<.65f);
        TestTrue(TEXT("Tree breakup does not launch the trunk upwards"),PeakZ<100);
        TestTrue(TEXT("The fallen crown stays above the ground"),Falling->GetStaticMeshComponent()->GetCenterOfMass().Z>0);
        TestFalse(TEXT("Original tree stops blocking the road"),Tree->Mesh->IsCollisionEnabled());
    }
    return true;
}
#endif
