#include "CRBowl.h"
#if WITH_DEV_AUTOMATION_TESTS
// Reproduce the reported manoeuvres with real Chaos bodies, not force-only tests.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRResponseLaunch,"CrashEscape.Response.LaunchTurnHill",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRResponseLaunch::RunTest(const FString&)
{
 for(int FPS:{30,60,120})for(int M=0;M<11;++M)
 {
  CRDynamicsQA::FScene R;const float Dt=1.f/FPS;const auto K=CRMovingFleet::IntegratedModels[M].Kind;R.Spawn(K,FPS);auto* C=R.C;
  float To40=-1,Speed3=0;
  AddInfo(FString::Printf(TEXT("RESPONSE_COM model=%d fps=%d mass=%.1f local=%s worldHeight=%.1f"),M,FPS,C->Collision->GetMass(),*C->GetActorTransform().InverseTransformPosition(C->Collision->GetCenterOfMass()).ToString(),C->Collision->GetCenterOfMass().Z));
  for(int I=0;I<5*FPS;++I){C->SetDriveInput(1,0);R.Tick(Dt);if(To40<0&&C->GetVelocity().Size2D()*.036f>=40)To40=(I+1)*Dt;if(I==3*FPS-1)Speed3=C->GetVelocity().Size2D()*.036f;}
  const FString L=FString::Printf(TEXT("model=%d fps=%d "),M,FPS);
  TestTrue(L+TEXT("0-40 response within 3 seconds"),To40>0&&To40<3);
  R.Spawn(K,FPS);C=R.C;C->CurrentGear=2;C->Collision->SetPhysicsLinearVelocity(FVector(1250,0,0));
  float Yaw=0,PeakSlip=0,MinUp=1;
  for(int I=0;I<2*FPS;++I){C->SetDriveInput(.35f,1);R.Tick(Dt);Yaw+=C->Collision->GetPhysicsAngularVelocityInRadians().Z*Dt;const FVector V=C->GetVelocity();PeakSlip=FMath::Max(PeakSlip,FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(FVector::DotProduct(V,C->GetActorRightVector())),FMath::Max(200.f,FMath::Abs(float(FVector::DotProduct(V,C->GetActorForwardVector())))))));MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));}
  TestTrue(L+TEXT("responsive 45 km/h turn"),Yaw>.65f);TestTrue(L+TEXT("turn grips and remains upright"),PeakSlip<18&&MinUp>.72f);
  AddInfo(FString::Printf(TEXT("RESPONSE_FLAT model=%d fps=%d to40=%.3f speed3=%.2f yaw2=%.3f slip=%.2f up=%.3f"),M,FPS,To40,Speed3,Yaw,PeakSlip,MinUp));
  for(int Reverse:{0,1})
  {
   R.Spawn(K,FPS);C=R.C;
   auto* Floor=Cast<UBoxComponent>(R.Floor->GetRootComponent());Floor->SetMobility(EComponentMobility::Movable);Floor->SetWorldRotation(FRotator(15,0,0));Floor->SetWorldLocation(-Floor->GetUpVector()*25);Floor->SetMobility(EComponentMobility::Static);
   C->SetActorLocationAndRotation(FVector(0,0,180),FRotator(Reverse?-15:15,Reverse?180:0,0),false,nullptr,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);C->ParkOnGround();
   for(int I=0;I<FPS*2;++I){C->SetDriveInput(0,0);R.Tick(Dt);}
   const FVector Start=C->GetActorLocation();float Worst=0,Speed=0;
   for(int I=0;I<FPS*5;++I){C->SetDriveInput(Reverse?-1:1,0);R.Tick(Dt);Worst=FMath::Min(Worst,float(C->GetActorLocation().X-Start.X));}
   Speed=FVector::DotProduct(C->GetVelocity(),Floor->GetForwardVector())*.036f;
   TestTrue(L+TEXT("15 degree hill starts in both directions without crawling"),Speed>12&&C->GetActorLocation().X-Start.X>900&&Worst>-60);
   AddInfo(FString::Printf(TEXT("RESPONSE_HILL model=%d fps=%d reverse=%d speed5=%.2f distance=%.1f rollback=%.1f gear=%d"),M,FPS,Reverse,Speed,C->GetActorLocation().X-Start.X,Worst,C->CurrentGear));
   R.Clear();Floor->SetMobility(EComponentMobility::Movable);Floor->SetWorldRotation(FRotator::ZeroRotator);Floor->SetWorldLocation(FVector(0,0,-25));Floor->SetMobility(EComponentMobility::Static);
  }
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRResponseCrest,"CrashEscape.Response.ArenaBank",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRResponseCrest::RunTest(const FString&)
{
 for(int FPS:{30,60,120})
 {
  CRDynamicsQA::FScene R;R.Floor->SetActorEnableCollision(false);R.W->SpawnActor<ACRBowl>();
  for(int M=0;M<11;++M)for(int Reverse:{0,1})
  {
   R.Spawn(CRMovingFleet::IntegratedModels[M].Kind,FPS);auto* C=R.C;
   const FVector P(0,4400,ACRBowl::HeightAt(FVector(0,4400,0))+180);
   C->SetActorLocationAndRotation(P,FRotator(0,Reverse?-90:90,0),false,nullptr,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);C->ParkOnGround();
   for(int I=0;I<FPS;++I){C->SetDriveInput(0,0);R.Tick(1.f/FPS);}
   float MaxGap=0,MinUp=1,Air=0,PeakAir=0,AtCrest=-1,MaxVy=0;
   for(int I=0;I<FPS*7;++I)
   {
    C->SetDriveInput(Reverse?-1:1,0);R.Tick(1.f/FPS);const FVector Q=C->GetActorLocation();
    if(Q.Y>5450&&AtCrest<0)AtCrest=(I+1.f)/FPS;
    MaxVy=FMath::Max(MaxVy,float(C->GetVelocity().Y));
    if(!C->GroundedWheels)Air+=1.f/FPS;else Air=0;PeakAir=FMath::Max(PeakAir,Air);
    MaxGap=FMath::Max(MaxGap,float(Q.Z-C->WheelBottom()-ACRBowl::HeightAt(Q)));MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));
    if(Q.Y>6100)break; // Stop before the outside exit ramp: only the arena bank is under test.
   }
   const FString L=FString::Printf(TEXT("model=%d fps=%d reverse=%d "),M,FPS,Reverse);
   TestTrue(L+TEXT("actual arena bank reaches shoulder promptly"),AtCrest>0&&AtCrest<5);
   TestTrue(L+TEXT("bank does not catapult the body"),PeakAir<.75f&&MaxGap<120&&MinUp>.70f);
   AddInfo(FString::Printf(TEXT("RESPONSE_BANK model=%d fps=%d reverse=%d crest=%.2f maxGap=%.1f air=%.2f minUp=%.3f peakKmh=%.1f"),M,FPS,Reverse,AtCrest,MaxGap,PeakAir,MinUp,MaxVy*.036f));
  }
 }
 return true;
}
#endif
