#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDrivingFeelTurns,"CrashEscape.DrivingFeel.FastTransitions",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDrivingFeelTurns::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int FPS:{30,60,120})for(int M=0;M<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++M)
 {
  R.Spawn(CRMovingFleet::ActiveModels[M].Kind,FPS);auto* C=R.C;const float Dt=1.f/FPS;
  C->CurrentGear=3;C->Collision->SetPhysicsLinearVelocity(FVector(2222,0,0));
  float PeakSlip=0,FinalSlip=0,PeakRoll=0,MinUp=1,MaxYawAcceleration=0,LastYaw=0,Turn=0;
  for(int I=0;I<FPS*9;++I)
  {
   const float T=I*Dt;const float Steer=T<1?0:T<2.5f?.8f:T<4.f?-.8f:T<5.5f?.8f:0;
   C->SetDriveInput(.45f,Steer);R.Tick(Dt);
   const FVector V=C->GetVelocity();const float Slip=FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(FVector::DotProduct(V,C->GetActorRightVector())),FMath::Max(200.f,FMath::Abs(float(FVector::DotProduct(V,C->GetActorForwardVector()))))));
   PeakSlip=FMath::Max(PeakSlip,Slip);if(T>8)FinalSlip=FMath::Max(FinalSlip,Slip);
   PeakRoll=FMath::Max(PeakRoll,FMath::Abs(float(C->GetActorRotation().Roll)));MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));
   const float Yaw=C->Collision->GetPhysicsAngularVelocityInRadians().Z;
   MaxYawAcceleration=FMath::Max(MaxYawAcceleration,FMath::Abs(Yaw-LastYaw)/Dt);LastYaw=Yaw;Turn+=FMath::Abs(Yaw)*Dt;
  }
  const FString L=FString::Printf(TEXT("model=%d fps=%d "),M,FPS);
  TestTrue(L+TEXT("fast consecutive turns remain controllable"),PeakSlip<(C->Kind==ECRVehicleKind::Hover?30.f:18.f)&&FinalSlip<3&&MinUp>.8f);
  TestTrue(L+TEXT("steering retains useful response"),Turn>.6f);
  TestTrue(L+TEXT("ordinary turns do not tear parts off"),C->Health>C->MaxHealth()*.97f&&C->MissingMechanicalWheels()==0);
  AddInfo(FString::Printf(TEXT("FEEL_TURN model=%d fps=%d slip=%.3f recovered=%.3f roll=%.3f yawAccel=%.3f turn=%.3f"),M,FPS,PeakSlip,FinalSlip,PeakRoll,MaxYawAcceleration,Turn));
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDrivingFeelLanding,"CrashEscape.DrivingFeel.SuspensionSettling",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDrivingFeelLanding::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int FPS:{30,60,120})for(int M=0;M<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++M)
 {
  R.Spawn(CRMovingFleet::ActiveModels[M].Kind,FPS);auto* C=R.C;const float Dt=1.f/FPS,RestZ=C->GetActorLocation().Z;
  C->SetActorLocationAndRotation(FVector(0,0,RestZ+80),FRotator(3,0,2),false,nullptr,ETeleportType::TeleportPhysics);
  C->Collision->SetPhysicsLinearVelocity(FVector(700,0,0));C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
  float Touch=-1,Settled=-1,Rebound=0,MaxTravel=0,PeakRoll=0,StableFor=0,LongestStable=0;
  for(int I=0;I<FPS*5;++I)
  {
   C->SetDriveInput(0,0);R.Tick(Dt);const float T=(I+1)*Dt;
   if(Touch<0&&C->GroundedWheels>=2)Touch=T;
   if(Touch>=0)
   {
    Rebound=FMath::Max(Rebound,float(C->GetVelocity().Z));
    PeakRoll=FMath::Max(PeakRoll,FMath::Abs(float(C->GetActorRotation().Roll)));
    const bool Stable=C->GroundedWheels>=2&&FMath::Abs(C->GetVelocity().Z)<12&&C->Collision->GetPhysicsAngularVelocityInRadians().Size()<.12f;
    StableFor=Stable?StableFor+Dt:0;LongestStable=FMath::Max(LongestStable,StableFor);if(StableFor>.4f&&Settled<0)Settled=T-Touch-.4f;
    for(int J=0;J<C->WheelCount();++J)MaxTravel=FMath::Max(MaxTravel,FMath::Abs(C->WheelTravel[J]));
   }
  }
  const FString L=FString::Printf(TEXT("model=%d fps=%d "),M,FPS);
  TestTrue(L+TEXT("short uneven landing settles without repeated bouncing"),Touch>0&&Settled>=0&&Settled<2.5f&&Rebound<260&&PeakRoll<25);
  TestTrue(L+TEXT("landing preserves wheel assembly"),C->MissingMechanicalWheels()==0&&C->Health>C->MaxHealth()*.90f);
  AddInfo(FString::Printf(TEXT("FEEL_LANDING model=%d fps=%d settle=%.3f rebound=%.3f travel=%.3f roll=%.3f stableWindow=%.3f finalVelocity=%s finalSpin=%s"),M,FPS,Settled,Rebound,MaxTravel,PeakRoll,LongestStable,*C->GetVelocity().ToString(),*C->Collision->GetPhysicsAngularVelocityInRadians().ToString()));
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDrivingFeelImpact,"CrashEscape.DrivingFeel.ImpactSeverity",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDrivingFeelImpact::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int FPS:{30,60,120})for(int M=0;M<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++M)
 {
  float Loss[3]={};
  for(int Level=0;Level<3;++Level)
  {
   R.Spawn(CRMovingFleet::ActiveModels[M].Kind,FPS);auto* C=R.C;const float Dt=1.f/FPS;
   auto* B=R.W->SpawnActor<ACRVehicle>(FVector(900,Level==0?100:70,160),FRotator(0,180,0),R.P);B->Configure(ECRVehicleKind::Muscle);B->ParkOnGround();
   for(int I=0;I<FPS;++I){C->SetDriveInput(0,0);R.Tick(Dt);}
   const float InitialHP=C->Health+B->Health,Speed=Level==0?400.f:Level==1?1200.f:2200.f;
   C->CurrentGear=Level==0?1:3;C->Collision->SetPhysicsLinearVelocity(FVector(Speed,0,0));
   float Peak=Speed,MinUp=1,RecoverySlip=0;bool Hit=false;FVector After;
   for(int I=0;I<FPS*5;++I)
   {
    C->SetDriveInput(0,0);R.Tick(Dt);Hit|=B->bCoasting;
    Peak=FMath::Max(Peak,float(FMath::Max(C->GetVelocity().Size(),B->GetVelocity().Size())));MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));
   }
   Loss[Level]=InitialHP-C->Health-B->Health;After=C->GetActorLocation();
   for(int I=0;I<FPS*3;++I){C->SetDriveInput(.6f,.5f);R.Tick(Dt);if(I>FPS*2){const FVector V=C->GetVelocity();RecoverySlip=FMath::Max(RecoverySlip,FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(FVector::DotProduct(V,C->GetActorRightVector())),FMath::Max(200.f,FMath::Abs(float(FVector::DotProduct(V,C->GetActorForwardVector())))))));}}
   const FString L=FString::Printf(TEXT("model=%d fps=%d level=%d "),M,FPS,Level);
   TestTrue(L+TEXT("real contact exchanges momentum without energy spike"),Hit&&Peak<Speed*1.15f+100);
   TestTrue(L+TEXT("driver can continue after ordinary collision"),C->Health>0&&MinUp>.65f&&FVector::Dist2D(After,C->GetActorLocation())>120&&RecoverySlip<25);
   if(Level==0)TestTrue(L+TEXT("light contact cannot wreck wheels or body"),Loss[Level]<8&&C->MissingMechanicalWheels()==0);
   AddInfo(FString::Printf(TEXT("FEEL_IMPACT model=%d fps=%d level=%d loss=%.3f peak=%.1f up=%.3f recover=%.2f moved=%.1f hit=%d"),M,FPS,Level,Loss[Level],Peak,MinUp,RecoverySlip,FVector::Dist2D(After,C->GetActorLocation()),Hit));
   B->Destroy();
  }
  TestTrue(TEXT("harder contact damages more than a light tap"),Loss[2]>Loss[0]+3&&Loss[1]>Loss[0]);
 }
 return true;
}
#endif
