#include "CRGame.h"
#include "CRDriveProfiles.h"
#include "CRTyreDynamics.h"
#include "CRConceptRoute.h"
#include "CRPanelDebris.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FGripWorld
{
 UWorld* W;AActor* Floor;FActorSpawnParameters Spawn;
 FGripWorld()
 {
  W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
  auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
  Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(100000,100000,25));B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->SetMobility(EComponentMobility::Static);B->RegisterComponent();
  Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 }
 void Tick(int N,int FPS=60){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/FPS);}}
 ~FGripWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRGripBalance,"CrashEscape.Control.GripAndBalance",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRGripBalance::RunTest(const FString&)
{
 FGripWorld T;float Acceleration[14]={};
 for(int FPS:{30,60})for(int Surface=0;Surface<3;++Surface)for(int K=0;K<14;++K)
 {
  T.Floor->Tags.Reset();if(Surface)T.Floor->Tags.Add(Surface==1?TEXT("CR_SurfaceDirt"):TEXT("CR_SurfaceMud"));
  auto* C=T.W->SpawnActor<ACRVehicle>(FVector(0,0,120),FRotator::ZeroRotator,T.Spawn);C->Configure(ECRVehicleKind(K));C->ParkOnGround();
  auto* D=T.W->SpawnActor<ACRDriver>(FVector(0,-250,120),FRotator::ZeroRotator,T.Spawn);auto* AI=T.W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Driver enters"),D->Enter(C));
  T.Tick(FPS,FPS);
  C->Collision->SetPhysicsLinearVelocity(FVector(1250,350,0));
  for(int F=0;F<FPS;++F){C->SetDriveInput(0,0);T.Tick(1,FPS);}
  const float Side=FMath::Abs(FVector::DotProduct(C->GetVelocity(),C->GetActorRightVector()));
  TestTrue(TEXT("Dry tyres recover a lateral skid without an endless slide"),Surface||K==int(ECRVehicleKind::Hover)||Side<120);
  C->SetActorRotation(FRotator::ZeroRotator,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
  C->Collision->SetPhysicsLinearVelocity(FVector(1700,0,0));C->CurrentGear=3;float Time=-1,Path=0,MinUp=1;FVector Prev=C->GetActorLocation();
  for(int F=0;F<FPS*4;++F)
  {
   C->SetDriveInput(0,.6f);C->bHandbrake=true;T.Tick(1,FPS);
   Path+=FVector::Dist2D(Prev,C->GetActorLocation());Prev=C->GetActorLocation();MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));
   if(C->GetVelocity().Size2D()<80){Time=(F+1.f)/FPS;break;}
  }
  AddInfo(FString::Printf(TEXT("GRIP kind=%d fps=%d surface=%d skid1=%.1f turnStop=%.3f path=%.1f up=%.3f"),K,FPS,Surface,Side,Time,Path,MinUp));
  TestTrue(TEXT("Braking while steering stops on every surface"),Time>0&&Time<(Surface==2?3.8f:2.3f));
  TestTrue(TEXT("Steered braking stays upright"),MinUp>.74f);TestFalse(TEXT("Transforms stay finite"),C->GetActorTransform().ContainsNaN());
  C->bHandbrake=false;
  if(FPS==60&&Surface==0)
  {
   C->SetActorLocationAndRotation(FVector(0,0,120),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
   for(int F=0;F<60;++F){C->SetDriveInput(0,0);T.Tick(1);}
   for(int F=0;F<180;++F){C->SetDriveInput(1,0);T.Tick(1);}Acceleration[K]=C->GetVelocity().Size2D()*.036f;
   AddInfo(FString::Printf(TEXT("CLASS_ACCEL kind=%d speed3=%.1f target=%.1f hp=%.0f"),K,Acceleration[K],CRDriveProfiles::Get(ECRVehicleKind(K)).MaxKmh,C->MaxHealth()));
  }
  D->Destroy();AI->Destroy();C->Destroy();T.Tick(1,FPS);
 }
 TestTrue(TEXT("Racer accelerates distinctly faster than heavy armour"),Acceleration[11]>Acceleration[6]*1.15f);
 TestTrue(TEXT("Tricycle accelerates distinctly faster than heavy armour"),Acceleration[10]>Acceleration[6]*1.10f);
 TestTrue(TEXT("Heavy armour trades speed for durability"),CRDriveProfiles::Get(ECRVehicleKind::Shield).Durability>CRDriveProfiles::Get(ECRVehicleKind::Klin).Durability*2);
 for(float Corner:{-5000.f,0.f,5000.f})for(float Brake:{-5000.f,0.f,5000.f})
 {
  const FVector F=CRTyreDynamics::BrakeForce(FVector::ForwardVector,FVector::RightVector,Brake,Corner,1000);
  TestTrue(TEXT("Combined ABS force obeys friction circle"),F.Size()<=1000.01f);
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBridgeRubble,"CrashEscape.Environment.BridgePhysicalCollapse",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBridgeRubble::RunTest(const FString&)
{
 FGripWorld T;const FVector Origin(0,0,5000);
 auto* R=T.W->SpawnActorDeferred<ACRConceptRoute>(ACRConceptRoute::StaticClass(),FTransform(Origin),nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
 R->Width=1000;R->bSupports=true;R->Points={{0,0,0},{400,0,0},{800,0,0},{1200,0,0},{1600,0,0},{2000,0,0},{2400,0,0},{2800,0,0},{3200,0,0}};R->FinishSpawning(FTransform(Origin));
 // Deterministic support location avoids the arena's no-pier road cutouts.
 R->Piers->ClearInstances();R->Piers->AddInstance(FTransform(FQuat::Identity,FVector(1100,-430,-300),FVector(2.2,2.2,4)));R->Piers->AddInstance(FTransform(FQuat::Identity,FVector(1100,430,-300),FVector(2.2,2.2,4)));
 T.Tick(2);const FVector Impact=Origin+FVector(1100,-430,-300);
 auto RoadTrace=[&](float X){FHitResult H;return R->Road->LineTraceComponent(H,Origin+FVector(X,0,100),Origin+FVector(X,0,-250),FCollisionQueryParams());};
 TestTrue(TEXT("Bridge span is collidable before impact"),RoadTrace(1150));
 TestFalse(TEXT("Low-speed scrape preserves support"),R->BreakRail(Impact,400,T.Floor));
 R->BreakRail(Impact,1800,T.Floor);TestTrue(TEXT("Medium impact cracks a pillar first"),R->BrokenRailPanels.Contains(-100000));
 TestTrue(TEXT("Cracked support retains deck"),RoadTrace(1150));TestEqual(TEXT("Crack exposes two displaced pillar sections"),R->Piers->GetInstanceCount(),3);
 auto* SupportedCar=T.W->SpawnActor<ACRVehicle>(Origin+FVector(1150,0,100),FRotator::ZeroRotator,T.Spawn);
 SupportedCar->Configure(ECRVehicleKind::Trap);SupportedCar->ParkOnGround();T.Tick(60);
 const float CarStartZ=SupportedCar->GetActorLocation().Z;
 TestTrue(TEXT("Second impact collapses the weakened span"),R->BreakRail(Impact,1800,T.Floor));
 TestFalse(TEXT("Collapsed span has no hidden road collision"),RoadTrace(1150));TestTrue(TEXT("Adjacent span is still intact"),RoadTrace(2050));
 TArray<ACRPanelDebris*> Rubble;for(TActorIterator<ACRPanelDebris> It(T.W);It;++It)if(It->bStructural)Rubble.Add(*It);
 TestEqual(TEXT("Six road slabs, four parapet pieces and both three-piece pillars"),Rubble.Num(),16);
 int RemainingRails=0;
 for(int I=0;I<R->Guardrails->GetNumSections();++I)if(const auto* S=R->Guardrails->GetProcMeshSection(I))
 {
  for(int J=0;J+2<S->ProcIndexBuffer.Num();J+=3)
  {
   FVector Centre=FVector::ZeroVector;for(int K=0;K<3;++K)Centre+=S->ProcVertexBuffer[S->ProcIndexBuffer[J+K]].Position/3;
   const float D=R->NearestDistance(R->GetActorTransform().TransformPosition(Centre));
   TestTrue(TEXT("No guardrail triangle floats above the collapsed deck"),D<=800.01f||D>=1599.99f);++RemainingRails;
  }
 }
 TestTrue(TEXT("Supported guardrails survive the collapse"),RemainingRails>0);
 for(auto* A:Rubble)
 {
  TestTrue(TEXT("Structural debris has movement replication"),A->GetIsReplicated()&&A->IsReplicatingMovement());
  TestTrue(TEXT("Rubble is a real Chaos body"),A->Mesh->IsSimulatingPhysics());
  TestTrue(TEXT("Bridge collapse has no artificial launch velocity"),A->Mesh->GetPhysicsLinearVelocity().IsNearlyZero(1.f));
  TestTrue(TEXT("Bridge collapse has no artificial spin"),A->Mesh->GetPhysicsAngularVelocityInDegrees().IsNearlyZero(1.f));
  UStaticMesh* Asset=A->Mesh->GetStaticMesh();
  TestTrue(TEXT("Bridge uses authored fracture meshes instead of cube placeholders"),Asset&&Asset->GetPathName().StartsWith(TEXT("/Game/Environment/BridgeFractures/")));
  TestTrue(TEXT("Fracture collision contains solid simple shapes"),Asset&&Asset->GetBodySetup()&&Asset->GetBodySetup()->AggGeom.GetElementCount()>0);
  if(Asset&&Asset->GetBodySetup())
  {
   const auto& Hulls=Asset->GetBodySetup()->AggGeom.ConvexElems;
   TestEqual(TEXT("Each fragment uses one lightweight convex hull"),Hulls.Num(),1);
   if(Hulls.Num())
   {
    const auto& H=Hulls[0];FBox B(ForceInit);for(const FVector& V:H.VertexData)B+=V;
    bool NonBox=false;
    for(const FVector& V:H.VertexData)for(int Axis=0;Axis<3;++Axis)
     NonBox|=V[Axis]>B.Min[Axis]+1.f&&V[Axis]<B.Max[Axis]-1.f;
    TestTrue(TEXT("Fracture has slanted edges rather than a rectangular brick"),NonBox);
   }
   if(Asset->GetName().Contains(TEXT("Slab")))
   {
    TestTrue(TEXT("Road surface and concrete fracture use different material slots"),Asset->GetStaticMaterials().Num()>=2&&A->Mesh->GetMaterial(0)!=A->Mesh->GetMaterial(1));
   }
  }
  TestEqual(TEXT("Rubble immediately blocks vehicles"),A->Mesh->GetCollisionResponseToChannel(ECC_GameTraceChannel1),ECR_Block);
  TestEqual(TEXT("Tyre queries can support on rubble"),A->Mesh->GetCollisionResponseToChannel(ECC_Visibility),ECR_Block);
 }
 if(Rubble.Num())
 {
  auto* A=Rubble[0];const FVector Start=A->GetActorLocation();T.Tick(20);TestTrue(TEXT("Unsupported bridge chunks actually fall"),A->GetActorLocation().Z<Start.Z-20);
  TestTrue(TEXT("Vehicle drops with the failed span rather than floating on hidden collision"),SupportedCar->GetActorLocation().Z<CarStartZ-15);
  // Repeated replication/reconstruction must not create another set of rubble.
  R->ApplyRailDamage();int Count=0;for(TActorIterator<ACRPanelDebris> It(T.W);It;++It)Count+=It->bStructural;
  TestEqual(TEXT("Reapplying replicated damage is idempotent"),Count,Rubble.Num());
 }
 // A loose 180 kg fragment transfers momentum in an actual vehicle contact.
 auto* Fragment=T.W->SpawnActorDeferred<ACRPanelDebris>(ACRPanelDebris::StaticClass(),FTransform(FQuat::Identity,FVector(650,5000,70),FVector(1.2,.7,1.2)));
 Fragment->bStructural=true;Fragment->PartMass=180;Fragment->FinishSpawning(FTransform(FQuat::Identity,FVector(650,5000,70),FVector(1.2,.7,1.2)));
 Fragment->LaunchPanel(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")),FVector::ZeroVector);
 auto* Pusher=T.W->SpawnActor<ACRVehicle>(FVector(0,5000,100),FRotator::ZeroRotator,T.Spawn);Pusher->Configure(ECRVehicleKind::Klin);Pusher->ParkOnGround();T.Tick(30);
 const FVector FragmentStart=Fragment->GetActorLocation();Pusher->bCoasting=true;Pusher->Collision->SetEnableGravity(true);Pusher->Collision->SetPhysicsLinearVelocity(FVector(1400,0,0));T.Tick(90);
 AddInfo(FString::Printf(TEXT("BRIDGE_RUBBLE shove=%.1f carX=%.1f carZ=%.1f"),FVector::Dist2D(FragmentStart,Fragment->GetActorLocation()),Pusher->GetActorLocation().X,Pusher->GetActorLocation().Z));
 TestTrue(TEXT("Vehicle physically pushes a substantial bridge fragment"),FVector::Dist2D(FragmentStart,Fragment->GetActorLocation())>80);
 TestTrue(TEXT("Fragment cannot act as an immovable invisible wall"),Pusher->GetActorLocation().X>550);
 return true;
}
#endif

