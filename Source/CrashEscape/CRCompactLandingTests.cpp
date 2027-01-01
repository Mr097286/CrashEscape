#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRCompactLanding,"CrashEscape.Physics.CompactLanding",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRCompactLanding::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CompactLanding")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=10000;W->BeginPlay();State->HandleBeginPlay();
 auto* Ground=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(Box);Box->SetBoxExtent(FVector(20000,20000,10));Box->SetWorldLocation(FVector(0,0,-10));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->RegisterComponent();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 for(int Run=0;Run<6;++Run)
 {
  const auto Kind=Run<2?ECRVehicleKind::Klin:Run<4?ECRVehicleKind::Tricycle:ECRVehicleKind::Armored;const int FPS=Run%2?60:30;const float Dt=1.f/FPS;
  auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,400),FRotator::ZeroRotator,P);C->Configure(Kind);if(Kind==ECRVehicleKind::Tricycle)C->SetActorScale3D(FVector(1.5));C->bCoasting=true;
  C->Collision->SetEnableGravity(true);C->Collision->SetPhysicsLinearVelocity(FVector(600,0,-300));
  const auto* M=CRMovingFleet::Find(Kind);bool Landed=false;float MaxRebound=0,MinHull=FLT_MAX,MaxTravel=0;
  for(int Frame=0;Frame<FPS*6;++Frame)
  {
   ++GFrameCounter;W->Tick(LEVELTICK_All,Dt);
   if(C->GroundedWheels==C->WheelCount())Landed=true;
   if(Landed)MaxRebound=FMath::Max(MaxRebound,float(C->GetVelocity().Z));
   const auto Bounds=C->MechanicalParts[0]->GetStaticMesh()->GetBounds();
   const FVector Bottom=Bounds.Origin-FVector(0,0,Bounds.BoxExtent.Z);
   MinHull=FMath::Min(MinHull,float(C->MechanicalParts[0]->GetComponentTransform().TransformPosition(Bottom).Z));
   for(int i=0;i<C->WheelCount();++i)MaxTravel=FMath::Max(MaxTravel,FMath::Abs(C->WheelTravel[i]));
  }
  AddInfo(FString::Printf(TEXT("COMPACT kind=%d fps=%d rebound=%.2f hull=%.2f travel=%.2f"),int(Kind),FPS,MaxRebound,MinHull,MaxTravel));
  TestTrue(TEXT("Lands on thin road collider"),Landed);TestTrue(TEXT("Underside does not pass through road"),MinHull>-4);TestTrue(TEXT("Landing does not launch car upward"),MaxRebound<220);TestTrue(TEXT("Wheel travel stays within linkage range"),MaxTravel<=14.1f);
  C->FrontSteerAngle=38;C->UpdateWheelJoints();
  int Slot=0;for(int i=0;i<M->Count;++i)if(M->Parts[i].Type==2)
  {
   auto* Wheel=C->MechanicalParts[i].Get();
   TestTrue(TEXT("Authored wheel mesh exists"),Wheel->GetStaticMesh()!=nullptr);
   TestFalse(TEXT("Wheel transform remains finite after landing and steering"),Wheel->GetRelativeTransform().ContainsNaN());
   if(!CRMovingFleet::IsIntegrated(Kind))
   {
    auto* Hub=C->WheelJoints[Slot*3].Get();TestTrue(TEXT("Hub stays at wheel centre while steering"),Hub->GetRelativeLocation().Equals(Wheel->GetRelativeLocation(),.01));TestTrue(TEXT("Hub mesh exists"),Hub->GetStaticMesh()!=nullptr);
   }
   ++Slot;
  }
  C->Health=0;
  for(int Frame=0;Frame<FPS*2;++Frame){++GFrameCounter;W->Tick(LEVELTICK_All,Dt);}
  const auto B=C->MechanicalParts[0]->GetStaticMesh()->GetBounds();
  TestTrue(TEXT("Wreck hull remains above road"),C->MechanicalParts[0]->GetComponentTransform().TransformPosition(B.Origin-FVector(0,0,B.BoxExtent.Z)).Z>-4);
  C->Destroy();
 }
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWheelPoseOnRoad,"CrashEscape.Physics.WheelPoseOnRoad",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWheelPoseOnRoad::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("WheelPoseOnRoad")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=10000;W->BeginPlay();State->HandleBeginPlay();
    auto Surface=[&](const FVector& P,const FVector& Extent,ECollisionEnabled::Type Mode)
    {
        auto* Actor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Actor);
        Actor->SetRootComponent(Box);Box->SetBoxExtent(Extent);Box->SetWorldLocation(P);
        Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetCollisionEnabled(Mode);Box->RegisterComponent();
    };
    Surface(FVector(0,0,-10),FVector(2000,2000,10),ECollisionEnabled::QueryAndPhysics);
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,180),FRotator::ZeroRotator,Spawn);
    Car->Configure(ECRVehicleKind::Tesak);Car->ParkOnGround();
    const auto* Model=CRMovingFleet::Find(Car->Kind);
    const auto& Spec=Model->Parts[1];
    auto* Wheel=Car->MechanicalParts[1].Get();
    const FVector Rest=Car->GetActorTransform().TransformPosition(Spec.Offset);
    Surface(Rest+FVector(0,0,65),FVector(25,25,2),ECollisionEnabled::QueryOnly);
    Car->WheelTravel[0]=12;
    Car->UpdateWheelSuspension(1.f/60);
    const double WorldRadius=Spec.Radius*Car->GetActorScale3D().Z;
    TestTrue(TEXT("Current road plane clears the tread despite stale compression and a deck over the axle"),
        FMath::Abs(Wheel->GetComponentLocation().Z-WorldRadius)<3.);
    const auto* Disc=Car->WheelBrakes[0].Get();
    const FVector Axle=Wheel->GetRelativeRotation().RotateVector(FVector::RightVector);
    TestTrue(TEXT("Rotor stays concentric with the wheel in the same completed frame"),
        Disc->IsVisible()&&FVector::VectorPlaneProject(Disc->GetRelativeLocation()-Wheel->GetRelativeLocation(),Axle).IsNearlyZero(.1));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif

