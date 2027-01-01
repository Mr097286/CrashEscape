#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "CRDentZones.h"
#include "CRPanelDebris.h"
#include "CRDestructibleProp.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FSteeringWorld
{
 UWorld* W;AActor* Floor;FActorSpawnParameters P;
 FSteeringWorld()
 {
  W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
  auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
  Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(50000,50000,25));B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->SetMobility(EComponentMobility::Static);B->RegisterComponent();
  P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 }
 void Tick(int FPS=60){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/FPS);}
 ~FSteeringWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSteeringContact,"CrashEscape.Control.SteeringTransient",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSteeringContact::RunTest(const FString&)
{
 FSteeringWorld T;
 for(int FPS:{30,60,120})for(const auto& Model:CRMovingFleet::ActiveModels)
 {
  const int K=int(Model.Kind);auto* C=T.W->SpawnActor<ACRVehicle>(FVector(0,0,120),FRotator::ZeroRotator,T.P);C->Configure(Model.Kind);if(K==10)C->SetActorScale3D(FVector(1.5));C->ParkOnGround();
  auto* D=T.W->SpawnActor<ACRDriver>(FVector(0,-300,120),FRotator::ZeroRotator,T.P);auto* AI=T.W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Driver enters for real input simulation"),D->Enter(C));
  for(int F=0;F<FPS;++F){C->SetDriveInput(0,0);T.Tick(FPS);}
  C->Collision->SetPhysicsLinearVelocity(FVector(900,0,0));float StartYaw=-1,Reversed=-1,MinUp=1,ReturnYaw=0;
  for(int F=0;F<FPS*3;++F)
  {
   const float Time=float(F)/FPS;C->SetDriveInput(0,Time<.6f?.8f:Time<1.2f?0:Time<1.8f?.8f:-.8f);T.Tick(FPS);
   const float Yaw=C->Collision->GetPhysicsAngularVelocityInRadians().Z;MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));
   if(Time<.6f&&Yaw>.1f&&StartYaw<0)StartYaw=(F+1.f)/FPS;
   if(F==FMath::RoundToInt(1.1f*FPS))ReturnYaw=FMath::Abs(Yaw);
   if(Time>=1.8f&&Yaw<-.1f&&Reversed<0)Reversed=(F+1.f)/FPS-1.8f;
  }
  AddInfo(FString::Printf(TEXT("STEER_TRANSIENT kind=%d fps=%d start=%.4f reverse=%.4f releaseYaw=%.4f up=%.4f"),K,FPS,StartYaw,Reversed,ReturnYaw,MinUp));
  TestTrue(TEXT("Steering begins rotating chassis within 0.25 s"),StartYaw>0&&StartYaw<=.25f);
  TestTrue(TEXT("Countersteering reverses chassis within 0.45 s"),Reversed>0&&Reversed<=.45f);
  TestTrue(TEXT("Released steering removes residual yaw"),ReturnYaw<.18f);
  TestTrue(TEXT("Input transients do not overturn a car"),MinUp>.8f);
  TestFalse(TEXT("No invalid physics transform"),C->GetActorTransform().ContainsNaN());
  D->Destroy();AI->Destroy();C->Destroy();T.Tick(FPS);
 }
 // Measure the same model at two scales under identical world-speed conditions.
 // Large cars need proportionally more lock to trace the same safe turn radius.
 float Lock[2]={};
 for(int I=0;I<2;++I)
 {
  auto* C=T.W->SpawnActor<ACRVehicle>(FVector(0,0,120),FRotator::ZeroRotator,T.P);C->Configure(ECRVehicleKind::Tricycle);C->SetActorScale3D(FVector(I?1.5:1));C->ParkOnGround();
  auto* D=T.W->SpawnActor<ACRDriver>(FVector(0,-300,120),FRotator::ZeroRotator,T.P);auto* AI=T.W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Driver enters for real input simulation"),D->Enter(C));
  for(int F=0;F<120;++F)
  {
   C->SetDriveInput(0,1);C->Collision->SetPhysicsLinearVelocity(C->GetActorForwardVector()*2500);T.Tick();
  }
  Lock[I]=C->FrontSteerAngle;TestTrue(TEXT("Scaled tricycle stays upright at speed"),C->GetActorUpVector().Z>.8f);
  D->Destroy();AI->Destroy();C->Destroy();T.Tick();
 }
 AddInfo(FString::Printf(TEXT("STEER_SCALE unit=%.4f enlarged=%.4f ratio=%.4f"),Lock[0],Lock[1],Lock[1]/FMath::Max(.01f,Lock[0])));
 TestTrue(TEXT("Safe turn radius accounts for actual wheelbase scale"),Lock[1]/Lock[0]>1.40f&&Lock[1]/Lock[0]<1.60f);
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRStructuralContact,"CrashEscape.Environment.StructuralContact",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRStructuralContact::RunTest(const FString&)
{
 FSteeringWorld T;auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 auto Fragment=[&](const FVector& Loc,const FVector& Scale,float Mass,bool Structural)
 {
  FTransform Tr(FQuat::Identity,Loc,Scale);auto* A=T.W->SpawnActorDeferred<ACRPanelDebris>(ACRPanelDebris::StaticClass(),Tr);
  A->bStructural=Structural;A->PartMass=Mass;A->FinishSpawning(Tr);A->LaunchPanel(Cube,FVector::ZeroVector);A->Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);return A;
 };
 // Freshly fractured deck must immediately carry the suspension, not wait for
 // the small-bodywork grace period while the chassis falls through its road.
 auto* C=T.W->SpawnActor<ACRVehicle>(FVector(0,0,120),FRotator::ZeroRotator,T.P);C->Configure(ECRVehicleKind::Klin);C->ParkOnGround();
 auto* D=T.W->SpawnActor<ACRDriver>(FVector(0,-300,120),FRotator::ZeroRotator,T.P);auto* AI=T.W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Driver enters for real input simulation"),D->Enter(C));
 for(int F=0;F<60;++F){C->SetDriveInput(0,0);T.Tick();}
 C->SetActorLocation(C->GetActorLocation()+FVector(0,0,500),false,nullptr,ETeleportType::TeleportPhysics);
 auto* Deck=Fragment(FVector(0,0,450),FVector(12,12,1),2400,true);C->SetDriveInput(0,0);C->PhysicsDrive(1.f/60);
 AddInfo(FString::Printf(TEXT("FRESH_DECK grounded=%d age=%.4f"),C->GroundedWheels,Deck->GetGameTimeSinceCreation()));
 TestEqual(TEXT("All four tyres see a newly fractured deck immediately"),int(C->GroundedWheels),4);
 D->Destroy();AI->Destroy();C->Destroy();Deck->Destroy();T.Tick();
 // Real Chaos collisions, not synthetic hit callbacks. Loose trim must remain
 // harmless, but a heavy pillar should absorb momentum and damage bodywork.
 for(int Heavy=0;Heavy<2;++Heavy)
 {
  auto* A=Fragment(FVector(650,0,80),FVector(1.2,4,1.6),Heavy?650:6,Heavy!=0);
  auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(0,0,120),FRotator::ZeroRotator,T.P);Car->Configure(ECRVehicleKind::Klin);Car->ParkOnGround();for(int F=0;F<60;++F)T.Tick();
  const float HP=Car->Health;const FVector Begin=A->GetActorLocation();Car->bCoasting=true;Car->Collision->SetEnableGravity(true);Car->Collision->SetPhysicsLinearVelocity(FVector(1700,0,0));float Peak=1700,MinUp=1;
  for(int F=0;F<100;++F){T.Tick();Peak=FMath::Max(Peak,float(Car->GetVelocity().Size()));MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));}
  const float Damage=HP-Car->Health;
  AddInfo(FString::Printf(TEXT("RUBBLE_CONTACT heavy=%d damage=%.3f travel=%.1f peak=%.1f up=%.3f"),Heavy,Damage,FVector::Dist2D(Begin,A->GetActorLocation()),Peak,MinUp));
  TestTrue(TEXT("Physical fragment receives momentum"),FVector::Dist2D(Begin,A->GetActorLocation())>50);
  TestTrue(TEXT("Impact never adds a second explosive rebound"),Peak<2300);
  TestTrue(TEXT("Structural impacts damage panels, small trim does not"),Heavy?(Damage>1&&Damage<HP*.15f):Damage<.1f);
  Car->Destroy();A->Destroy();T.Tick();
 }
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRReciprocalImpacts,"CrashEscape.Environment.ReciprocalImpacts",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRReciprocalImpacts::RunTest(const FString&)
{
 FSteeringWorld T;
 auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 for(int Run=0;Run<5;++Run)
 {
  const bool Drop=Run>=3;
  const bool Corner=Run==4;
  auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(0,0,120),FRotator::ZeroRotator,T.P);
  Car->Configure(Corner?ECRVehicleKind::MirageCar:ECRVehicleKind::Muscle);Car->ParkOnGround();
  for(int I=0;I<40;++I)T.Tick();
  if(Run==2)Car->ShieldUntil=T.W->GetTimeSeconds()+10.f;
  const FVector Start=Car->GetActorLocation();
  const float HP=Car->Health;
  FTransform Pose(FQuat::Identity,Drop?Start+FVector(90,0,1160):FVector(-650,0,90),FVector(1.2,2.4,1.6));
  auto* Asset=Cube;
  if(Corner)
  {
   Asset=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/BridgeFractures/SM_BridgeSlab_0.SM_BridgeSlab_0"));
   if(!TestNotNull(TEXT("Slab contact asset"),Asset))return false;
   const double Scale=330./Asset->GetBoundingBox().GetSize().GetMax();
   const FRotator Rotation(7,28,12);
   Pose=FTransform(Rotation,Start+FVector(100,0,850)-Rotation.RotateVector(Asset->GetBoundingBox().GetCenter()*Scale),FVector(Scale));
  }
  auto* Object=T.W->SpawnActorDeferred<ACRPanelDebris>(ACRPanelDebris::StaticClass(),Pose);
  Object->bStructural=Run!=0;Object->PartMass=Run?690:6;
  Object->FinishSpawning(Pose);
  Object->LaunchPanel(Asset,Corner?FVector(30,-32,-150):Drop?FVector::ZeroVector:FVector(1750,0,0));
  Object->Mesh->SetPhysicsAngularVelocityInDegrees(Corner?FVector(8,3,7):FVector::ZeroVector);
  float Peak=0.f;
  for(int Frame=0;Frame<145;++Frame)
  {
   T.Tick();Peak=FMath::Max(Peak,float(Car->GetVelocity().Size()));
  }
  const float Loss=HP-Car->Health;
  AddInfo(FString::Printf(TEXT("RECIPROCAL run=%d loss=%.3f peak=%.1f dents=%d"),Run,Loss,Peak,Car->Dents.Num()));
  TestTrue(TEXT("No duplicate boost from the second body"),Peak<1400);
  if(Run==1||Drop)
  {
   TestTrue(TEXT("Moving or falling heavy body damages a stationary car"),Loss>1&&Loss<HP*.16f);
   TestTrue(TEXT("Impact deforms the shell locally"),!Car->Dents.IsEmpty());
   if(!Drop)TestTrue(TEXT("A parked car accepts the physical impulse"),Peak>60);
  }
  else TestTrue(TEXT("Light trim and shielded hits cause no damage"),Loss<.01f&&Car->Dents.IsEmpty());
  Object->Destroy();Car->Destroy();T.Tick();
 }
 auto* Wreck=T.W->SpawnActor<ACRVehicle>(FVector(0,0,90),FRotator::ZeroRotator,T.P);
 Wreck->Configure(ECRVehicleKind::Muscle);
 auto Fence=[&](float Y)
 {
  const FTransform Pose(FQuat::Identity,FVector(0,Y,95),FVector(3,.25,1.9));
  auto* A=T.W->SpawnActorDeferred<ACRDestructibleProp>(ACRDestructibleProp::StaticClass(),Pose);
  A->Kind=ECRPropKind::Fence;A->IntactMesh=Cube;A->FinishSpawning(Pose);return A;
 };
 auto* Close=Fence(250);auto* Covered=Fence(330);auto* Distant=Fence(-850);
 Wreck->ExplodeWreck();Wreck->ExplodeWreck();
 TestTrue(TEXT("Nearby exposed rail breaks and no longer blocks"),Close->DamageStage==3&&!Close->Mesh->IsCollisionEnabled());
 TestTrue(TEXT("Cover and range protect the other rails"),Covered->DamageStage==0&&Distant->DamageStage==0);
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRCrushTransfer,"CrashEscape.Damage.FrontCrushTransfer",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRCrushTransfer::RunTest(const FString&)
{
 FSteeringWorld T;
 for(const auto Kind:{ECRVehicleKind::Muscle,ECRVehicleKind::MirageCar,ECRVehicleKind::BlackOrangeMuscle,ECRVehicleKind::Armored})
 for(const double Side:{-1.,1.})
 {
  const FString Label=FString::Printf(TEXT("crush kind=%d flank=%.0f "),int32(Kind),Side);
  auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(0,0,180),FRotator(0,32,0),T.P);
  Car->Configure(Kind);Car->ParkOnGround();
  if(!TestTrue(Label+TEXT("body present"),Car->HasMechanicalModel())){Car->Destroy();continue;}
  const auto Z=CRDentZones::ForVehicle(*Car,*Car->MechanicalParts[0]);
  const FVector Front=Z.FrontBumper.GetCenter()+Z.FrontBumper.GetExtent()*FVector(.85,Side*.56,0.);
  const FVector Contact=Car->GetActorTransform().TransformPosition(Front);
  const float Full=Car->MaxHealth();
  auto Apply=[&](float Severity){Car->Damage(Full*.08f,Contact,false,0,false,Full*Severity);};
  Car->ShieldUntil=1000.f;Apply(.23f);
  TestTrue(Label+TEXT("shield suppresses both folds"),Car->Dents.IsEmpty()&&Car->Health==Full);
  Car->ShieldUntil=0;Apply(.08f);
  TestEqual(Label+TEXT("small hit leaves only a local mark"),Car->Dents.Num(),1);
  Car->RepairAtGarage();
  const int Feedback=Car->ContactFeedbackCount;
  Apply(.23f);
  TestTrue(Label+TEXT("one HP charge"),FMath::IsNearlyEqual(Car->Health,Full*.92f,.01f));
  TestEqual(Label+TEXT("one feedback event"),Car->ContactFeedbackCount-Feedback,1);
  TestEqual(Label+TEXT("severe impact bends bumper and bonnet"),Car->Dents.Num(),2);
  TestTrue(Label+TEXT("bonnet buckles on struck side"),Car->Dents.ContainsByPredicate([&](const FCRDent& D){
   return D.Push.Z<-3.&&Side*(D.Point.Y-Z.Hood.GetCenter().Y)>0.&&Z.Hood.IsInsideOrOn(D.Point);}));
  if(Kind==ECRVehicleKind::Muscle)
  {
   auto* Hood=Car->PanelComponent(2);
   if(TestNotNull(Label+TEXT("physical bonnet"),Hood))
   {
    Car->AnimateFleetPanels(0.f);
    const FTransform Rest=Hood->GetRelativeTransform();
    Car->PanelFlexTime=T.W->GetTimeSeconds()-.04f;Car->AnimateFleetPanels(0.f);
    TestFalse(Label+TEXT("brief local spring response"),Rest.Equals(Hood->GetRelativeTransform(),.001));
    Car->PanelFlexTime=T.W->GetTimeSeconds()-.5f;Car->AnimateFleetPanels(0.f);
    TestTrue(Label+TEXT("returns to the bent rest pose"),Rest.Equals(Hood->GetRelativeTransform(),.001));
   }
  }
  Car->RepairAtGarage();
  TestTrue(Label+TEXT("repair clears both marks and rebound"),Car->Dents.IsEmpty()&&Car->PanelFlexStrength==0);
  Car->Destroy();T.Tick();
 }
 return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRLocalImpactTest,"CrashEscape.Damage.LocalizedImpacts",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRLocalImpactTest::RunTest(const FString&)
{
 FSteeringWorld T;
 for(const auto& Model:CRMovingFleet::ActiveModels)
 {
  auto* Car=T.W->SpawnActor<ACRVehicle>(FVector(0,int32(Model.Kind)*1000,120),FRotator::ZeroRotator,T.P);
  Car->Configure(Model.Kind);Car->ParkOnGround();
  const float Full=Car->MaxHealth();
  const int N=Car->WheelCount();
  if(N>0&&Model.Kind!=ECRVehicleKind::Hover)
  {
   const int W=N-1;
   const FVector Target=Car->GetActorTransform().TransformPosition(Car->PhysicsContact(W)+FVector(0,0,23));
   Car->DamagePanels(Full*.18f,Target);
   for(int I=0;I<N;++I)
    TestTrue(*FString::Printf(TEXT("Local suspension kind=%d target=%d wheel=%d"),int(Model.Kind),W,I),I==W?Car->SuspensionDamage(I)>.1f:Car->SuspensionDamage(I)==0.f);
   Car->ImpactCount=6;Car->Health=Full*.30f;Car->Damage(Full*.10f,Target);
   TestTrue(*FString::Printf(TEXT("Nearest wheel lost first kind=%d"),int(Model.Kind)),Car->IsMechanicalWheelMissing(W)&&Car->MissingMechanicalWheels()==1);
   Car->RepairAtGarage();
   TestTrue(TEXT("Garage restores wheel and suspension"),Car->MissingMechanicalWheels()==0&&Car->SuspensionDamage(W)==0.f);
  }
  const auto Pose=Car->GetActorTransform();
  const FVector Nose=Pose.TransformPosition(FVector(175,0,0)),Tail=Pose.TransformPosition(FVector(-175,0,0));
  Car->Damage(2.f,Nose,true,1);
  Car->Damage(Full*.14f,Nose,true,2);
  const float Hit=Car->Health;
  Car->Damage(Full*.14f,Nose,true,2);
  // A 14% panel load now spends 4.76% durability. The first light
  // contact is included in this budget, never charged a second time.
  const float ExpectedLoss=Full*.0476f;
  TestTrue(TEXT("Light hit cannot suppress heavy impact or double charge it"),FMath::IsNearlyEqual(Hit,Car->Health)&&FMath::IsNearlyEqual(Full-Hit,ExpectedLoss,.1f));
  for(int I=0;I<13;++I)T.Tick();
  Car->Damage(Full*.14f,Tail,true,2);
  TestTrue(TEXT("New hit on opposite end counts once during spin"),FMath::IsNearlyEqual(Hit-Car->Health,ExpectedLoss,.1f));
  Car->RepairAtGarage();
  TestTrue(TEXT("Garage restores durability and removes deformations"),Car->Dents.IsEmpty()&&Car->Health==Full);
  Car->Destroy();T.Tick();
 }
 return true;
}
#endif

