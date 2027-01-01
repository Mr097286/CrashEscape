#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "CRDriveProfiles.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetBalance,"CrashEscape.Physics.FleetBalance",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFleetBalance::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_FleetBalance")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
 auto* Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(50000,50000,25));B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetMobility(EComponentMobility::Static);B->RegisterComponent();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 constexpr int Count=int(ECRVehicleKind::Count);
 float Speed3[Count]={},Cruise[Count]={},BrakeDistance[Count]={},TurnAngle[Count]={};
 auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);};
 for(const auto& Model:CRMovingFleet::ActiveModels)
 {
  const int K=int(Model.Kind);
  auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind(K));if(K==int(ECRVehicleKind::Tricycle))C->SetActorScale3D(FVector(1.5));C->ParkOnGround();
  auto* D=W->SpawnActor<ACRDriver>(FVector(0,-300,100),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Driver enters"),D->Enter(C));for(int I=0;I<60;++I)Tick();
  TestTrue(TEXT("Welded chassis and cabin sum to the declared vehicle mass"),FMath::IsNearlyEqual(C->Collision->GetMass(),CRDriveProfiles::Get(C->Kind).Mass,1.f));
  const auto& Profile=CRDriveProfiles::Get(C->Kind);const float Max=Profile.MaxKmh*1.06f/.036f;
  TestEqual(TEXT("Undamaged speed includes the arena pace multiplier"),C->Speed(),Max);TestEqual(TEXT("Durability uses the same profile as the garage"),C->MaxHealth(),Profile.Durability);
  int Mask=0;float At60=-1;
  for(int I=0;I<60*35;++I)
  {
   C->SetDriveInput(1,0);Tick();float V=C->GetVelocity().Size2D();Mask|=1<<FMath::Max(0,int(C->CurrentGear));if(I==179)Speed3[K]=V;if(At60<0&&V*.036f>=60)At60=I/60.f;
   if(C->GetActorLocation().X>12000)C->SetActorLocation(FVector(0,0,C->GetActorLocation().Z),false,nullptr,ETeleportType::TeleportPhysics);
  }
  Cruise[K]=C->GetVelocity().Size2D();AddInfo(FString::Printf(TEXT("FLEET_BALANCE kind=%d mass=%.0f speed3=%.2f time60=%.2f cruise=%.2f gears=%d"),K,C->Collision->GetMass(),Speed3[K]*.036f,At60,Cruise[K]*.036f,Mask));
  TestTrue(TEXT("All five gears reached under real wheel drive"),(Mask&62)==62);TestTrue(TEXT("Physical cruise follows the individual speed ceiling"),Cruise[K]>Max*.85f&&Cruise[K]<Max*1.07f);TestTrue(TEXT("Vehicle stays upright"),C->GetActorUpVector().Z>.85f);
  C->SetActorLocationAndRotation(FVector(0,0,C->GetActorLocation().Z),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsLinearVelocity(FVector(60/.036f,0,0));C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);C->CurrentGear=3;
  for(int I=0;I<240;++I){C->SetDriveInput(-1,0);Tick();if(C->GetVelocity().X<20)break;}
  BrakeDistance[K]=C->GetActorLocation().X;TestTrue(TEXT("Service brake stops a car from 60 km/h within four seconds"),C->GetVelocity().X<20&&BrakeDistance[K]>0);
  for(int I=0;I<300;++I){C->SetDriveInput(-1,0);Tick();}TestTrue(TEXT("Every profile can brake then reverse"),C->CurrentGear==-1);
  C->SetActorLocationAndRotation(FVector(0,0,C->GetActorLocation().Z),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsLinearVelocity(FVector(800,0,0));C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);C->CurrentGear=2;C->FrontSteerAngle=0;
  for(int I=0;I<90;++I){C->SetDriveInput(0,.7f);Tick();}TurnAngle[K]=FMath::Abs(C->GetActorRotation().Yaw);
  TestTrue(TEXT("Steering remains controllable and upright"),TurnAngle[K]>10&&C->GetActorUpVector().Z>.75f);
  AddInfo(FString::Printf(TEXT("FLEET_CONTROLS kind=%d brake60_metres=%.2f turn=%.2f hp=%.0f"),K,BrakeDistance[K]/100,TurnAngle[K],C->MaxHealth()));
  D->Destroy();C->Destroy();AI->Destroy();
 }
 TestTrue(TEXT("Race buggy accelerates faster than heavy rocket van"),Speed3[11]>Speed3[1]*1.1f);
 TestTrue(TEXT("Barracuda has a higher speed ceiling than muscle car"),Cruise[14]>Cruise[13]*1.05f);
 TestTrue(TEXT("Race buggy is faster than armoured buggy"),Cruise[11]>Cruise[12]*1.2f);
 TestTrue(TEXT("Race buggy brakes over a shorter distance than rocket van"),BrakeDistance[11]<BrakeDistance[1]);
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif

