#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRActualPlayDrive,"CrashEscape.ActualPlay.FullThrottleTurns",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRActualPlayDrive::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int FPS:{30,60,120})for(int Model=0;Model<11;++Model)for(int Dirt=0;Dirt<2;++Dirt)
 {
  R.Spawn(CRMovingFleet::IntegratedModels[Model].Kind,FPS);auto* C=R.C;const float Dt=1.f/FPS;
  if(Dirt)R.Floor->Tags.Add(TEXT("CR_SurfaceDirt"));
  C->CurrentGear=2;C->Collision->SetPhysicsLinearVelocity(FVector(1111.11f,0,0));
  float MaxSlip=0,MinUp=1,AtOne=0,Angle=0,Previous=0,Air=0;
  for(int I=0;I<FPS*3;++I)
  {
   C->SetDriveInput(1,I<FPS*2?1:-1);R.Tick(Dt);
   const float Yaw=C->GetActorRotation().Yaw;Angle+=FMath::FindDeltaAngleDegrees(Previous,Yaw);Previous=Yaw;
   if(I==FPS-1)AtOne=Angle;
   const FVector V=C->GetVelocity();MaxSlip=FMath::Max(MaxSlip,FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(FVector::DotProduct(V,C->GetActorRightVector())),FMath::Max(200.f,FMath::Abs(float(FVector::DotProduct(V,C->GetActorForwardVector())))))));
   MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));if(C->GroundedWheels<2)Air+=Dt;
  }
  AddInfo(FString::Printf(TEXT("ACTUAL_TURN model=%d fps=%d dirt=%d yaw1=%.2f angle=%.2f slip=%.2f up=%.3f air=%.2f speed=%.2f steer=%.2f yawRate=%.3f"),Model,FPS,Dirt,AtOne,Angle,MaxSlip,MinUp,Air,C->GetVelocity().Size2D()*.036,C->FrontSteerAngle,C->Collision->GetPhysicsAngularVelocityInRadians().Z));
  if(!FParse::Param(FCommandLine::Get(),TEXT("CRActualBaseline")))
  {
   const FString L=FString::Printf(TEXT("model %d fps %d dirt %d: "),Model,FPS,Dirt);
   TestTrue(L+TEXT("full throttle still produces an immediate turn"),AtOne>13);
   TestTrue(L+TEXT("countersteering reverses yaw within one second"),C->Collision->GetPhysicsAngularVelocityInRadians().Z<-.08f);
   TestTrue(L+TEXT("ordinary cornering stays supported"),MinUp>.75f&&Air<.15f);
   TestTrue(L+TEXT("ordinary steering is not a sustained drift"),MaxSlip<(C->Kind==ECRVehicleKind::Hover?35.f:18.f));
  }
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRActualReverseSlope,"CrashEscape.ActualPlay.SlopeDirectionChange",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRActualReverseSlope::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 auto* Floor=Cast<UBoxComponent>(R.Floor->GetRootComponent());
 for(int FPS:{30,60,120})for(int Model=0;Model<11;++Model)for(int Sign:{-1,1})for(int Slope:{12,18})
 {
  R.Clear();Floor->SetMobility(EComponentMobility::Movable);Floor->SetWorldRotation(FRotator(-Sign*Slope,0,0));Floor->SetWorldLocation(-Floor->GetUpVector()*25);Floor->SetMobility(EComponentMobility::Static);
  R.Spawn(CRMovingFleet::IntegratedModels[Model].Kind,FPS);auto* C=R.C;const float Dt=1.f/FPS;
  C->SetActorRotation(FRotator(-Sign*Slope,0,0),ETeleportType::TeleportPhysics);C->ParkOnGround();
  for(int I=0;I<FPS;++I){C->SetDriveInput(0,0);R.Tick(Dt);}
  C->CurrentGear=Sign;C->Collision->SetPhysicsLinearVelocity(Floor->GetForwardVector()*500*Sign);
  float Changed=-1;
  for(int I=0;I<FPS*4;++I){C->SetDriveInput(-Sign,0);R.Tick(Dt);if(C->CurrentGear*Sign<0&&Changed<0)Changed=(I+1)*Dt;}
  const float Speed=FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector())*Sign;
  const FString L=FString::Printf(TEXT("model=%d fps=%d sign=%d slope=%d "),Model,FPS,Sign,Slope);
  AddInfo(FString::Printf(TEXT("ACTUAL_REVERSE %sswitch=%.3f speed=%.2f gear=%d"),*L,Changed,Speed,C->CurrentGear));
  TestTrue(L+TEXT("braking downhill reaches opposite gear instead of crawling forever"),Changed>0&&Changed<2.f);
  TestTrue(L+TEXT("opposite input climbs back up the slope"),Speed< -100&&C->GroundedWheels>=2);
 }
 return true;
}
#endif
