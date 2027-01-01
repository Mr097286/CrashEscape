#include "CRDestructibleProp.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRControlledDriving,"CrashEscape.Control.GripAndRecovery",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRControlledDriving::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int FPS:{60,20,120})for(int Model=0;Model<11;++Model)for(int Surface=0;Surface<3;++Surface)
 {
  R.Spawn(CRMovingFleet::IntegratedModels[Model].Kind,FPS);auto* C=R.C;const float Dt=1.f/FPS;
  if(Surface==1)R.Floor->Tags.Add(TEXT("CR_SurfaceDirt"));if(Surface==2)R.Floor->Tags.Add(TEXT("CR_SurfaceGrass"));
  const FString L=FString::Printf(TEXT("model=%d fps=%d surface=%d "),Model,FPS,Surface);
  float LaunchSlip=0,MinUp=1,PeakAngle=0,RecoveryAngle=0,Yaw=0;
  for(int I=0;I<FPS*3;++I){C->SetDriveInput(1,0);R.Tick(Dt);LaunchSlip=FMath::Max(LaunchSlip,C->WheelSlip);}
  TestTrue(L+TEXT("normal launch is not a burnout"),LaunchSlip<.15f);
  TestTrue(L+TEXT("usable launch on dry ground"),C->GetVelocity().Size2D()>450);
  C->Collision->SetPhysicsLinearVelocity(C->GetActorForwardVector()*1000);C->CurrentGear=2;
  for(int I=0;I<FPS*8;++I)
  {
   const float T=I*Dt;C->SetDriveInput(.65f,T<3?.65f:T<5?-.65f:0.f);R.Tick(Dt);
   const FVector V=C->GetVelocity();const float F=FVector::DotProduct(V,C->GetActorForwardVector()),S=FVector::DotProduct(V,C->GetActorRightVector());
   const float Angle=FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(S),FMath::Max(200.f,FMath::Abs(F))));
   PeakAngle=FMath::Max(PeakAngle,Angle);MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));
   if(T<3)Yaw+=C->Collision->GetPhysicsAngularVelocityInRadians().Z*Dt;
   if(T>7)RecoveryAngle=FMath::Max(RecoveryAngle,Angle);
  }
  TestTrue(L+TEXT("turns under throttle without sustained broadside slide"),PeakAngle<(C->Kind==ECRVehicleKind::Hover?30.f:18.f));
  TestTrue(L+TEXT("straightens after releasing steering"),RecoveryAngle<3.f);
  TestTrue(L+TEXT("responds to steering"),Yaw>.25f);
  TestTrue(L+TEXT("normal turn stays on wheels"),MinUp>.7f);
  TestTrue(L+TEXT("normal manoeuvre does not damage vehicle"),C->Health>C->MaxHealth()*.97f);
  AddInfo(FString::Printf(TEXT("CONTROL model=%d fps=%d surface=%d launchSlip=%.3f peakAngle=%.2f recovered=%.2f yaw=%.2f minUp=%.3f"),Model,FPS,Surface,LaunchSlip,PeakAngle,RecoveryAngle,Yaw,MinUp));
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRollingWheels,"CrashEscape.Control.WheelRollingAndSteer",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRollingWheels::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int Model=0;Model<11;++Model)
 {
  const auto& M=CRMovingFleet::IntegratedModels[Model];R.Spawn(M.Kind,60);auto* C=R.C;
  C->Collision->SetPhysicsLinearVelocity(FVector(350,0,0));C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);C->FrontSteerAngle=20;
  // A lateral skid indicator must never spin stationary wheels or steer the axle out of its plane.
  C->WheelSlip=1;C->ThrottleInput=1;
  for(int I=0;I<M.Count;++I)if(M.Parts[I].Type==2)C->MechanicalParts[I]->SetRelativeRotation(FQuat::Identity);
  const float Dt=1.f/120;C->AnimateMechanicalParts(Dt);
  float Front=-FLT_MAX,Rear=FLT_MAX;for(int I=0;I<C->WheelCount();++I){Front=FMath::Max(Front,C->PhysicsContact(I).X);Rear=FMath::Min(Rear,C->PhysicsContact(I).X);}
  for(int I=0;I<M.Count;++I)if(M.Parts[I].Type==2)
  {
   const auto& P=M.Parts[I];const float Steer=CRTyreDynamics::Steering(20,P.Offset,FMath::Max(180.f,Front-Rear));const FQuat Turn(FVector::UpVector,FMath::DegreesToRadians(Steer));
   const float Distance=350*FMath::Cos(FMath::DegreesToRadians(Steer))*Dt;const FQuat Roll(FVector::RightVector,Distance/P.Radius);
   const FQuat Actual=C->MechanicalParts[I]->GetRelativeRotation().Quaternion();
   TestTrue(TEXT("each wheel rolls by contact travel, not fake global slip"),Actual.AngularDistance(Turn*Roll)<.015f);
   TestTrue(TEXT("wheel spin preserves steering axle"),Actual.RotateVector(FVector::RightVector).Equals(Turn.RotateVector(FVector::RightVector),.001f));
  }
  AddInfo(FString::Printf(TEXT("CONTROL_WHEELS model=%d"),Model));
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRControlEnvironment,"CrashEscape.Control.EnvironmentContacts",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRControlEnvironment::RunTest(const FString&)
{
 for(int Model=0;Model<11;++Model)for(int Case=0;Case<3;++Case)
 {
  CRDynamicsQA::FScene R;R.Spawn(CRMovingFleet::IntegratedModels[Model].Kind,60);auto* C=R.C;
  ACRDestructibleProp* Fence=nullptr;UBoxComponent* Box=nullptr;AActor* Object=nullptr;
  if(Case==1)
  {
   Fence=R.W->SpawnActorDeferred<ACRDestructibleProp>(ACRDestructibleProp::StaticClass(),FTransform(FRotator(0,90,0),FVector(1400,0,0)));
   Fence->Kind=ECRPropKind::Fence;Fence->FinishSpawning(Fence->GetActorTransform());
  }
  else
  {
   Object=R.W->SpawnActor<AActor>();Box=NewObject<UBoxComponent>(Object);Object->SetRootComponent(Box);
   Box->SetBoxExtent(Case==0?FVector(900,1600,4):FVector(25,80,40));Box->SetCollisionProfileName(TEXT("BlockAll"));
   Box->SetCollisionObjectType(Case==0?ECC_WorldStatic:ECC_PhysicsBody);Box->SetMobility(Case==0?EComponentMobility::Static:EComponentMobility::Movable);
   Box->SetWorldLocation(Case==0?FVector(2200,0,4):FVector(1400,0,40));Box->RegisterComponent();
   if(Case==2){Box->SetSimulatePhysics(true);Box->SetMassOverrideInKg(NAME_None,25,true);Box->SetUseCCD(true);}
  }
  if(Model==7&&Case==0)
  {
   FCollisionQueryParams Q(SCENE_QUERY_STAT(DozerBladeClearance),false);Q.AddIgnoredActor(R.D);
   for(float Z:{2.f,8.f,15.f,30.f}){FHitResult H;const bool Hit=R.W->LineTraceSingleByObjectType(H,FVector(600,0,Z),FVector(-50,0,Z),FCollisionObjectQueryParams(ECC_PhysicsBody),Q);AddInfo(FString::Printf(TEXT("DOZER_CLEARANCE z=%.1f hit=%d x=%.1f actor=%s"),Z,Hit,H.ImpactPoint.X,*GetNameSafe(H.GetActor())));}
  }
  C->CurrentGear=2;C->Collision->SetPhysicsLinearVelocity(FVector(1000,0,0));float MinUp=1,Peak=0,MaxVz=0;
  for(int I=0;I<60*7;++I){C->SetDriveInput(.2f,0);R.Tick(1.f/60);MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));Peak=FMath::Max(Peak,float(C->GetVelocity().Size()));MaxVz=FMath::Max(MaxVz,float(FMath::Abs(C->GetVelocity().Z)));}
  const FString L=FString::Printf(TEXT("model=%d case=%d "),Model,Case);
  TestTrue(L+TEXT("contact does not launch or overturn vehicle"),MinUp>.75f&&MaxVz<350&&Peak<2400);
  if(Case==1)TestTrue(L+TEXT("wood breaks without a large chassis wheelie"),MinUp>.90f&&MaxVz<180);
  if(Model==7&&Case==0)
  {
   // The lowered dozer blade has only 2 cm of clearance in its authored
   // convex shell. An 8 cm vertical curb must stop it, not pass through it.
   TestTrue(L+TEXT("lowered blade is blocked by the curb without penetration"),C->GetActorLocation().X>900&&C->GetActorLocation().X<1300&&C->GetVelocity().Size2D()<150);
   const float BlockedX=C->GetActorLocation().X;
   for(int I=0;I<180;++I){C->SetDriveInput(-.6f,0);R.Tick(1.f/60);}
   TestTrue(L+TEXT("dozer can reverse away from the blocked blade"),C->GetActorLocation().X<BlockedX-300);
   AddInfo(FString::Printf(TEXT("DOZER_CURB blocked_x=%.1f reversed_x=%.1f"),BlockedX,C->GetActorLocation().X));
  }
  else TestTrue(L+TEXT("drives across curb / through broken fence / pushes light prop"),C->GetActorLocation().X>3300);
  if(Fence)TestEqual(L+TEXT("actual wooden fence fractures on impact"),int(Fence->DamageStage),3);
  if(Case==2)TestTrue(L+TEXT("movable body receives momentum"),Box->GetComponentLocation().X>1550);
  AddInfo(FString::Printf(TEXT("CONTROL_ENV model=%d case=%d x=%.1f minUp=%.3f maxVz=%.1f peak=%.1f"),Model,Case,C->GetActorLocation().X,MinUp,MaxVz,Peak));
 }
 return true;
}
#endif
