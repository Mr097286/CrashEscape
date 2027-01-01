#include "CRGame.h"
#include "CRBowl.h"
#include "CRArenaFeatures.h"
#include "CRMovingFleetData.h"
#include "Engine/StaticMesh.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMotionUpgradeTest,"CrashEscape.Physics.ParkingBankAndWings",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMotionUpgradeTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_MotionUpgrade")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();auto* Bowl=W->SpawnActor<ACRBowl>();
    auto Tick=[&](int32 N){for(int32 i=0;i<N;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int32 Kind=0;Kind<10;++Kind)
    {
        FVector Position(0,4500,ACRBowl::HeightAt(FVector(0,4500,0))+100);
        auto* C=W->SpawnActor<ACRVehicle>(Position,FRotator(0,90,0),P);C->Configure(ECRVehicleKind(Kind));C->ParkOnGround();const FTransform Start=C->GetActorTransform();Tick(300);
        TestTrue(TEXT("Untouched cars remain parked on a bank for five seconds"),FVector::Dist(C->GetActorLocation(),Start.GetLocation())<1&&C->GetActorQuat().AngularDistance(Start.GetRotation())<.01);
        auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(280,0,20),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Enter parked car on incline"),D->Enter(C));
        // Stop after clearing the bank, before the visible outer wall at Y=8600.
        // Allow the heavy vehicles' measured first-gear acceleration. This is a
        // passability test, not a requirement to cover 33 metres in four seconds.
        float Furthest=0;for(int32 F=0;F<480&&Furthest<7800;++F){C->SetDriveInput(1,0);Tick(1);Furthest=FMath::Max(Furthest,float(C->GetActorLocation().Y));}
        AddInfo(FString::Printf(TEXT("BANK kind=%d selectable=%d mechanical=%d y=%.0f hp=%.1f impacts=%d up=%.2f"),Kind,CRMovingFleet::IsSelectable(Kind),C->HasMechanicalModel(),Furthest,C->Health,C->ImpactCount,C->GetActorUpVector().Z));
        TestTrue(TEXT("Drive up the bank and through open gateway without invisible collision"),Furthest>7800&&C->ImpactCount==0&&C->Health>C->MaxHealth()*.98f);
        if(Kind==8){TestEqual(TEXT("Both tracks contain moving links"),C->TrackLinks->GetInstanceCount(),64);TestTrue(TEXT("Tracks advance with actual travel"),FMath::Abs(C->TrackPhase[0])>1);}
        D->Destroy();C->Destroy();AI->Destroy();
    }
    auto* Repair=W->SpawnActor<ACRArenaStation>(FVector(0,4800,ACRBowl::HeightAt(FVector(0,4800,0))+80),FRotator(0,24,0),P);Repair->ProjectGroundMarking();
    auto* Section=Repair->GroundMarking->GetProcMeshSection(0);TestNotNull(TEXT("Repair marking generated"),Section);
    float Error=0;
    if(Section)for(const auto& V:Section->ProcVertexBuffer){const FVector Point=Repair->GetActorTransform().TransformPosition(V.Position);FHitResult H;FCollisionQueryParams Q;Bowl->TraceSurface(H,Point+FVector(0,0,100),Point-FVector(0,0,100),Q);Error=FMath::Max(Error,float(FVector::Dist(Point,H.ImpactPoint)));}
    TestTrue(TEXT("Every repair outline vertex follows actual terrain within two centimetres"),Error<2);TestEqual(TEXT("Repair outline never blocks cars"),Repair->GroundMarking->GetCollisionEnabled(),ECollisionEnabled::NoCollision);
    auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Wing);C->ParkOnGround();auto* D=W->SpawnActor<ACRDriver>(FVector(0,-280,100),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);D->Enter(C);Tick(10);
    TestFalse(TEXT("Wings cannot open on ground"),C->ToggleWings());C->SetActorLocation(FVector(0,0,1800),false,nullptr,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsLinearVelocity(FVector(1700,0,0));Tick(1);
    TestTrue(TEXT("Wings open in sufficiently fast flight"),C->ToggleWings());Tick(30);TestTrue(TEXT("Both wings complete deployment"),C->bWingsDeployed&&C->WingBlend>.99f);
    // Wing is archived from selection, but its F-key gameplay path remains
    // exposed for existing Wing actors. Retain deployment and outward bounds
    // contracts and report absent source meshes as an explicit dependency.
    AddInfo(FString::Printf(TEXT("WING_FIXTURE kind=%d selectable=%d mechanical=%d deployed=%d blend=%.6f"),int32(C->Kind),CRMovingFleet::IsSelectable(int32(C->Kind)),C->HasMechanicalModel(),C->bWingsDeployed,C->WingBlend));
    for(int32 Wing=0;Wing<2;++Wing)
    {
        const TCHAR* Expected=Wing?TEXT("/Game/Prototype/MotionUpgrade/SM_Wing_R.SM_Wing_R"):TEXT("/Game/Prototype/MotionUpgrade/SM_Wing_L.SM_Wing_L");
        const auto* Part=C->FoldingWings[Wing].Get();const UStaticMesh* Mesh=Part->GetStaticMesh();
        const FString Label=FString::Printf(TEXT("wing=%d expected=%s "),Wing,Expected);
        TestNotNull(Label+TEXT("deployed gameplay wing has its source mesh"),Mesh);
        const FVector Centre=C->GetActorTransform().InverseTransformPosition(Part->Bounds.Origin);
        AddInfo(FString::Printf(TEXT("WING_GEOMETRY wing=%d expected=%s actual=%s visible=%d local_centre=%s world_extent=%s relative_location=%s relative_rotation=%s relative_scale=%s"),
            Wing,Expected,*GetPathNameSafe(Mesh),Part->IsVisible(),*Centre.ToString(),*Part->Bounds.BoxExtent.ToString(),*Part->GetRelativeLocation().ToString(),*Part->GetRelativeRotation().ToString(),*Part->GetRelativeScale3D().ToString()));
    }
    TestTrue(TEXT("Left wing extends outwards, not into cabin"),C->GetActorTransform().InverseTransformPosition(C->FoldingWings[0]->Bounds.Origin).Y<-120);
    TestTrue(TEXT("Right wing extends outwards, not into cabin"),C->GetActorTransform().InverseTransformPosition(C->FoldingWings[1]->Bounds.Origin).Y>120);
    C->SetActorLocationAndRotation(FVector(0,0,75),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsLinearVelocity(FVector(0,0,0));Tick(30);TestFalse(TEXT("Wings fold automatically on landing"),C->bWingsDeployed);TestTrue(TEXT("Folded wings finish retracting"),C->WingBlend<.01f);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
