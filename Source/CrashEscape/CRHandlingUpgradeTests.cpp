#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "CRDriveProfiles.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRHandlingUpgrade,"CrashEscape.Control.HillTurnBrake",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRHandlingUpgrade::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
 auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Box->SetBoxExtent(FVector(60000,60000,25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->RegisterComponent();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 for(const auto& Model:CRMovingFleet::ActiveModels)for(int Run=0;Run<8;++Run)
 {
  const int K=int(Model.Kind);
  const float Angle=Run==1?18:Run==2?28:0;Box->SetWorldRotation(FRotator(Angle,0,0));Box->SetWorldLocation(-Box->GetUpVector()*25);
  // Flush the moved test ramp before spawning; otherwise Chaos sees a moving
  // platform on the first contact and injects a launch impulse into the fixture.
  ++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);
  auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,180),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind(K));if(K==10)C->SetActorScale3D(FVector(1.5));C->ParkOnGround();
  auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-260,30),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Input driver enters"),D->Enter(C));
  auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);};
  // Reconfiguration welds the imported collision shell at Enter. Establish
  // the test pose after that rebuild, with no inherited solver impulse.
  C->ParkOnGround();C->SetActorRotation(FRotator(Angle,0,0),ETeleportType::TeleportPhysics);
  C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
  for(int F=0;F<120;++F){C->SetDriveInput(0,0);Tick();}
  AddInfo(FString::Printf(TEXT("SETTLED kind=%d run=%d up=%.3f grounded=%d pitch=%.1f health=%.1f"),K,Run,C->GetActorUpVector().Z,C->GroundedWheels,C->GetActorRotation().Pitch,C->Health));
  if(Run==3||Run==5)C->Collision->SetPhysicsLinearVelocity(C->GetActorForwardVector()*(80/.036f));
  if(Run==4)C->Collision->SetPhysicsLinearVelocity(FVector(2000,600,0));
  const bool SteeringUnderBrake=Run>=6;
  if(SteeringUnderBrake)C->Collision->SetPhysicsLinearVelocity(C->GetActorForwardVector()*(54/.036f));
  const FVector Start=C->GetActorLocation();float At60=-1,At80=-1,Up=1,MaxSide=0,Stop=-1,Distance=0,TurnYaw=0;int Air=0;
  for(int F=0;F<(Run==3||Run>=5?120:480);++F)
  {
   C->SetDriveInput(Run<3?1:0,Run==3||Run==6?1:Run==5||Run==7?-1:Run==4?.65f:0);
   C->bHandbrake=Run==4||SteeringUnderBrake;Tick();
   const float Speed=C->GetVelocity().Size2D()*.036f,Side=FMath::Abs(FVector::DotProduct(C->GetVelocity(),C->GetActorRightVector()));
   if(Speed>=60&&At60<0)At60=(F+1)/60.f;if(Speed>=80&&At80<0)At80=(F+1)/60.f;
   if(C->bHandbrake&&Speed<3&&Stop<0){Stop=(F+1)/60.f;Distance=FVector::Dist2D(Start,C->GetActorLocation());}
   Up=FMath::Min(Up,float(C->GetActorUpVector().Z));MaxSide=FMath::Max(MaxSide,Side);Air+=C->GroundedWheels==0;
   if(Run==3||Run>=5)TurnYaw+=C->Collision->GetPhysicsAngularVelocityInRadians().Z/60.f;
  }
  AddInfo(FString::Printf(TEXT("HANDLING_UPGRADE kind=%d run=%d slope=%.0f at60=%.3f at80=%.3f endSpeed=%.2f travel=%.1f yaw=%.3f stop=%.3f distance=%.1f maxSide=%.1f up=%.3f air=%d"),K,Run,Angle,At60,At80,C->GetVelocity().Size2D()*.036f,FVector::Dist2D(Start,C->GetActorLocation()),TurnYaw,Stop,Distance,MaxSide,Up,Air));
  TestTrue(TEXT("Full steering and braking stay grounded and upright"),Up>.75f&&Air<15);
  if(Run==3||Run==5)TestTrue(TEXT("Full lock turns in the requested direction at road speed"),(Run==3?TurnYaw:-TurnYaw)>.4f&&MaxSide<1100);
  if(Run==4)TestTrue(TEXT("Space arrests a sideways approach without a long slide"),Stop>0&&Stop<2.6f&&Distance<2600);
  if(SteeringUnderBrake)
  {
   TestTrue(FString::Printf(TEXT("Handbrake retains requested direction for kind %d, run %d"),K,Run),
    (Run==6?TurnYaw:-TurnYaw)>.14f);
   TestTrue(TEXT("Handbrake turn still loses road speed"),C->GetVelocity().Size2D()<270);
  }
  if(Run==1||Run==2)TestTrue(TEXT("Climb from rest makes useful progress"),FVector::Dist2D(Start,C->GetActorLocation())>1800);
  TestFalse(TEXT("No invalid transform"),C->GetActorTransform().ContainsNaN());
  D->Destroy();AI->Destroy();C->Destroy();Tick();
 }
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
