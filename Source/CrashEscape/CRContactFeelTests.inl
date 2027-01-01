#include "CRDestructibleProp.h"
#include "CRFleetPanelData.h"
#include "CRTrackProp.h"
#include "CRGameplayExperiments.h"
#include "CRVehicleContactDiagnostics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPrecisionManeuvers,"CrashEscape.SurfaceControl.PrecisionManeuvers",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPrecisionManeuvers::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int FPS:{30,60,120})for(int M=0;M<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++M)for(int Reverse:{0,1})
 {
  R.Spawn(CRMovingFleet::ActiveModels[M].Kind,FPS);auto* C=R.C;const float Dt=1.f/FPS;
  C->CurrentGear=Reverse?-1:1;C->Collision->SetPhysicsLinearVelocity(FVector(Reverse?-400.f:400.f,0,0));
  const float StartYaw=C->GetActorRotation().Yaw;float Up=1,Slip=0,Lock=0;
  for(int I=0;I<FPS;++I){C->SetDriveInput(Reverse?-.22f:.22f,1);R.Tick(Dt);Up=FMath::Min(Up,float(C->GetActorUpVector().Z));Lock=FMath::Max(Lock,FMath::Abs(C->FrontSteerAngle));Slip=FMath::Max(Slip,FMath::Abs(float(FVector::DotProduct(C->GetVelocity(),C->GetActorRightVector()))));}
  const float Turn=FMath::FindDeltaAngleDegrees(StartYaw,C->GetActorRotation().Yaw)*(Reverse?-1:1);
  TestTrue(TEXT("parking turn follows requested direction without tipping"),Turn>8&&Turn<110&&Up>.80f&&Slip<500);
  for(int I=0;I<FPS;++I){C->SetDriveInput(Reverse?-.22f:.22f,0);R.Tick(Dt);}
  TestTrue(TEXT("straight wheels after maneuver"),FMath::Abs(C->FrontSteerAngle)<.1f);
  AddInfo(FString::Printf(TEXT("PRECISION model=%d fps=%d reverse=%d angle=%.2f lock=%.2f up=%.3f side=%.2f"),M,FPS,Reverse,Turn,Lock,Up,Slip));
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRContactSteering,"CrashEscape.ContactFeel.SteeringRecovery",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRContactSteering::RunTest(const FString&)
{
 int OnlyKind=-1,OnlyFPS=0;FParse::Value(FCommandLine::Get(),TEXT("CRSteeringKind="),OnlyKind);FParse::Value(FCommandLine::Get(),TEXT("CRSteeringFPS="),OnlyFPS);
 FString HullFile;
#if !UE_BUILD_SHIPPING
 if(FParse::Value(FCommandLine::Get(),TEXT("CRSteeringHullVertices="),HullFile))
 {
  const bool Replaced=CRVehicleContactDiagnostics::ReplaceMirageHullForQA(HullFile);
  TestTrue(TEXT("QA-only hull override cooks before the steering fixture is spawned"),Replaced);
  if(!Replaced)return false;
 }
#endif
 const bool Trace=FParse::Param(FCommandLine::Get(),TEXT("CRSteeringTrace"));
 CRDynamicsQA::FScene R;
 for(int FPS:{30,60,120})for(int M=0;M<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++M)for(int Fast:{0,1})
 {
  if((OnlyKind>=0&&int(CRMovingFleet::ActiveModels[M].Kind)!=OnlyKind)||(OnlyFPS>0&&FPS!=OnlyFPS))continue;
  R.Spawn(CRMovingFleet::ActiveModels[M].Kind,FPS);auto* C=R.C;const float Dt=1.f/FPS;
  if(Trace)AddInfo(FString::Printf(TEXT("CONTACT_STEER_SETUP kind=%d fps=%d fast=%d time=%.6f hull=%s mass=%.6f inertia=%s mass_space=%s pose=%s"),int(C->Kind),FPS,Fast,R.W->GetTimeSeconds(),HullFile.IsEmpty()?TEXT("saved_asset"):*HullFile,C->Collision->GetMass(),*C->Collision->GetInertiaTensor().ToString(),*C->Collision->BodyInstance.GetMassSpaceLocal().ToString(),*C->GetActorTransform().ToString()));
  auto TraceFrame=[&](const TCHAR* Stage,int Frame)
  {
   if(Trace)AddInfo(FString::Printf(TEXT("CONTACT_STEER_FRAME stage=%s kind=%d fps=%d fast=%d frame=%d t=%.6f time=%.6f v=%s yaw_rate=%.6f rack=%.6f gear=%d rpm=%.3f up=%.6f slip=%.6f"),Stage,int(C->Kind),FPS,Fast,Frame,(Frame+1)*Dt,R.W->GetTimeSeconds(),*C->GetVelocity().ToString(),C->Collision->GetPhysicsAngularVelocityInRadians().Z,C->FrontSteerAngle,C->CurrentGear,C->EngineRPM,C->GetActorUpVector().Z,FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(FVector::DotProduct(C->GetVelocity(),C->GetActorRightVector())),FMath::Max(200.f,FMath::Abs(float(FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector()))))))));
  };
  C->CurrentGear=Fast?3:2;C->Collision->SetPhysicsLinearVelocity(FVector(Fast?1944.f:833.f,0,0));
  for(int I=0;I<FPS;++I){C->SetDriveInput(.35f,1);R.Tick(Dt);TraceFrame(TEXT("turn"),I);}
  const float EntrySlip=FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(FVector::DotProduct(C->GetVelocity(),C->GetActorRightVector())),FMath::Max(200.f,FMath::Abs(float(FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector()))))));
  // Countersteering inherits lateral momentum from the initial full-lock turn.
  // A first-frame peak gives 120 FPS only 8 ms to respond but 30 FPS 33 ms. Use the
  // same 100 ms response interval, forbid worsening the entry envelope, and
  // retain the existing absolute slip limit for every sample thereafter.
  constexpr float ResponseSeconds=.1f;const float SlipLimit=C->Kind==ECRVehicleKind::Hover?35.f:18.f;
  float ResponsePeak=0,SettledPeak=0,BelowLimitAt=EntrySlip<SlipLimit?0.f:-1.f;
  float Cross=-1,Up=1,Slip=0,PeakAt=0,SlipAt100=-1,SlipAt200=-1,SlipAt500=-1,FinalSlip=0;
  for(int I=0;I<FPS;++I)
  {
   C->SetDriveInput(.35f,-1);R.Tick(Dt);const float Yaw=C->Collision->GetPhysicsAngularVelocityInRadians().Z;
   if(Yaw<-.05f&&Cross<0)Cross=(I+1)*Dt;Up=FMath::Min(Up,float(C->GetActorUpVector().Z));
   const float SampleSlip=FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(FVector::DotProduct(C->GetVelocity(),C->GetActorRightVector())),FMath::Max(200.f,FMath::Abs(float(FVector::DotProduct(C->GetVelocity(),C->GetActorForwardVector()))))));if(SampleSlip>Slip){Slip=SampleSlip;PeakAt=(I+1)*Dt;}
   FinalSlip=SampleSlip;const float CounterTime=(I+1)*Dt;
   if(CounterTime+KINDA_SMALL_NUMBER<ResponseSeconds)ResponsePeak=FMath::Max(ResponsePeak,SampleSlip);
   else SettledPeak=FMath::Max(SettledPeak,SampleSlip);
   if(BelowLimitAt<0&&SampleSlip<SlipLimit)BelowLimitAt=CounterTime;
   if(SlipAt100<0&&CounterTime+KINDA_SMALL_NUMBER>=.1f)SlipAt100=SampleSlip;
   if(SlipAt200<0&&CounterTime+KINDA_SMALL_NUMBER>=.2f)SlipAt200=SampleSlip;
   if(SlipAt500<0&&CounterTime+KINDA_SMALL_NUMBER>=.5f)SlipAt500=SampleSlip;
   TraceFrame(TEXT("counter"),I);
  }
  float Centre=-1;for(int I=0;I<FPS;++I){C->SetDriveInput(.35f,0);R.Tick(Dt);if(FMath::Abs(C->FrontSteerAngle)<.1f&&Centre<0)Centre=(I+1)*Dt;}
  const FString L=FString::Printf(TEXT("model=%d fps=%d fast=%d "),M,FPS,Fast);
  AddInfo(FString::Printf(TEXT("CONTACT_STEER %scounter=%.3f centre=%.3f slip=%.4f up=%.3f yaw=%.3f entrySlip=%.3f peakAt=%.3f"),*L,Cross,Centre,Slip,Up,C->Collision->GetPhysicsAngularVelocityInRadians().Z,EntrySlip,PeakAt));
  AddInfo(FString::Printf(TEXT("CONTACT_STEER_RECOVERY %sentry=%.4f peak=%.4f slip100=%.4f slip200=%.4f slip500=%.4f final_counter=%.4f"),*L,EntrySlip,Slip,SlipAt100,SlipAt200,SlipAt500,FinalSlip));
  AddInfo(FString::Printf(TEXT("CONTACT_STEER_ENVELOPE %sresponse_seconds=%.3f entry=%.4f response_peak=%.4f settled_peak=%.4f below_limit_at=%.4f absolute_limit=%.1f"),*L,ResponseSeconds,EntrySlip,ResponsePeak,SettledPeak,BelowLimitAt,SlipLimit));
  TestTrue(L+TEXT("countersteer does not increase the entry slip envelope during the response interval"),ResponsePeak<=FMath::Max(EntrySlip,SlipLimit));
  TestTrue(L+TEXT("countersteer reaches the normal slip envelope within 100 milliseconds"),BelowLimitAt>=0&&BelowLimitAt<=ResponseSeconds+KINDA_SMALL_NUMBER);
  TestTrue(L+TEXT("direction changes remain controlled and supported"),Cross>0&&Cross<.8f&&Up>.8f&&SettledPeak<SlipLimit);
  TestTrue(L+TEXT("released steering centres without residual circling"),Centre>0&&Centre<.55f&&FMath::Abs(C->Collision->GetPhysicsAngularVelocityInRadians().Z)<.15f);
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRContactEnvironment,"CrashEscape.ContactFeel.Environment",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRContactEnvironment::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int M=0;M<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++M)for(int Type=0;Type<3;++Type)
 {
  R.Spawn(CRMovingFleet::ActiveModels[M].Kind,60);auto* C=R.C;AActor* Obstacle=nullptr;
  if(Type==0){Obstacle=R.W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Obstacle);Obstacle->SetRootComponent(B);B->SetBoxExtent(FVector(40,400,250));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetWorldLocation(FVector(900,0,250));B->RegisterComponent();}
  if(Type==1){auto* F=R.W->SpawnActor<ACRDestructibleProp>(FVector(900,0,0),FRotator(0,90,0),R.P);F->Kind=ECRPropKind::Fence;F->Rebuild();Obstacle=F;}
  if(Type==2){const FTransform T(FRotator(90,0,0),FVector(900,75,48));auto* F=R.W->SpawnActorDeferred<ACRTrackProp>(ACRTrackProp::StaticClass(),T,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);F->PropMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Vehicles/IntegratedFleet/MuscleCar/IF_Wheel_0.IF_Wheel_0"));F->FinishSpawning(T);TestTrue(TEXT("loose obstacle has a real simulated asset"),F->Body->IsSimulatingPhysics());Obstacle=F;}
  if(Type==1&&M==0)
  {
   auto* F=CastChecked<ACRDestructibleProp>(Obstacle);FHitResult H;
   const bool Found=R.W->LineTraceSingleByObjectType(H,FVector(550,0,80),FVector(1250,0,80),FCollisionObjectQueryParams(ECC_WorldStatic));
   AddInfo(FString::Printf(TEXT("FENCE_FIXTURE position=%s mesh=%s scale=%s contact=%s"),*F->GetActorLocation().ToString(),*GetNameSafe(F->Mesh->GetStaticMesh()),*F->GetActorScale3D().ToString(),*GetNameSafe(H.GetActor())));
   TestTrue(TEXT("the lower wooden rail occupies its visible position"),Found&&H.GetActor()==F);
  }
  const FVector Before=Obstacle->GetActorLocation();const float Z=C->GetActorLocation().Z;
  C->CurrentGear=2;C->Collision->SetPhysicsLinearVelocity(FVector(1400,0,0));float Lift=0,Up=1;
  for(int I=0;I<150;++I){C->SetDriveInput(0,0);R.Tick(1.f/60);Lift=FMath::Max(Lift,float(C->GetActorLocation().Z-Z));Up=FMath::Min(Up,float(C->GetActorUpVector().Z));}
  const FString L=FString::Printf(TEXT("model=%d type=%d "),M,Type);
  if(Type==0)TestTrue(L+TEXT("solid wall stops chassis and produces local damage"),C->GetActorLocation().X<860&&C->Health<C->MaxHealth()-2&&!C->Dents.IsEmpty());
  if(Type==1)TestTrue(L+TEXT("wooden fence breaks and allows passage"),Cast<ACRDestructibleProp>(Obstacle)->DamageStage==3&&C->GetActorLocation().X>1000);
  if(Type==2)TestTrue(L+TEXT("loose tyre is displaced without wall-sized health loss"),FVector::Dist(Before,Obstacle->GetActorLocation())>40&&C->Health>C->MaxHealth()*.95f);
  TestTrue(L+TEXT("environment contact is bounded"),Lift<180&&C->Health>0&&!C->GetVelocity().ContainsNaN());
  AddInfo(FString::Printf(TEXT("CONTACT_ENV %sx=%.1f lift=%.1f up=%.3f health=%.1f dents=%d moved=%.1f"),*L,C->GetActorLocation().X,Lift,Up,C->Health,C->Dents.Num(),FVector::Dist(Before,Obstacle->GetActorLocation())));
  Obstacle->Destroy();R.Clear();for(TActorIterator<ACRPanelDebris> I(R.W);I;++I)I->Destroy();
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRContactBodywork,"CrashEscape.ContactFeel.Bodywork",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRContactBodywork::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int M=0;M<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++M)
 {
  R.Spawn(CRMovingFleet::ActiveModels[M].Kind,60);auto* C=R.C;
  for(int Slot=0;Slot<7;++Slot)if(auto* Part=C->PanelComponent(Slot))
  {
   C->RepairAtGarage();for(int I=0;I<80;++I){C->SetDriveInput(0,0);R.Tick(1.f/60);}const FVector Local=C->PanelHitPoint(Slot);const FVector Hit=C->GetActorTransform().TransformPosition(Local);
   C->Damage(C->MaxHealth()*.20f,Hit,true);
   TestTrue(TEXT("first substantial impact dents but keeps panel attached"),!C->Dents.IsEmpty()&&!C->IsPanelDetached(Slot)&&Part->IsVisible());
   const float Depth=C->Dents.IsEmpty()?0:C->Dents[0].Push.Size();
   TestTrue(TEXT("initial dent is visible but bounded to eighteen centimetres"),Depth>.25f&&Depth<=18.01f);
   TestTrue(TEXT("dent remains close to actual contact height"),C->Dents.Num()>0&&FMath::Abs(C->Dents[0].Point.Z-Local.Z)<15);
   int Hits=1;for(;Hits<7&&!C->IsPanelDetached(Slot);++Hits){for(int I=0;I<80;++I){C->SetDriveInput(0,0);R.Tick(1.f/60);}C->Damage(C->MaxHealth()*.20f,Hit,true);}
   int Pieces=0;for(TActorIterator<ACRPanelDebris> I(R.W);I;++I)if(I->Mesh->GetStaticMesh()==Part->GetStaticMesh())++Pieces;
   TestTrue(TEXT("repeated impact detaches exactly one corresponding panel while car survives"),C->IsPanelDetached(Slot)&&!Part->IsVisible()&&Pieces==1&&C->Health>0);
   TestTrue(TEXT("panel loss requires progressive impacts and dents stay bounded"),Hits>=4&&C->Dents[0].Push.Size()<=24.01f);
   AddInfo(FString::Printf(TEXT("CONTACT_BODY model=%d slot=%d hits=%d firstDent=%.2f health=%.1f"),M,Slot,Hits,Depth,C->Health));
   C->RepairAtGarage();
   const bool BodyVisible=Part->IsVisible()||(CRFleetPanels::HasImpactParts(C->Kind)&&C->MechanicalParts[0]->IsVisible());
   TestTrue(TEXT("repair restores complete body and clears dents"),BodyVisible&&C->Dents.IsEmpty()&&!C->IsPanelDetached(Slot));
   for(TActorIterator<ACRPanelDebris> I(R.W);I;++I)I->Destroy();
  }
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRContactWheelPose,"CrashEscape.ContactFeel.DamagedWheelPose",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRContactWheelPose::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int Model=0;Model<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++Model)
 {
  R.Spawn(CRMovingFleet::ActiveModels[Model].Kind,60);auto* C=R.C;const auto* M=CRMovingFleet::Find(C->Kind);
  if(C->Kind==ECRVehicleKind::Hover)continue;
  const FVector Hit=C->GetActorTransform().TransformPosition(C->PhysicsContact(0)+FVector(0,0,20));
  C->DamagePanels(C->MaxHealth()*.14f,Hit);C->DamagePanels(C->MaxHealth()*.14f,Hit);
  float Front=-FLT_MAX,Rear=FLT_MAX;for(int J=0;J<C->WheelCount();++J){Front=FMath::Max(Front,C->PhysicsContact(J).X);Rear=FMath::Min(Rear,C->PhysicsContact(J).X);}
  const float WB=FMath::Max(180.f,Front-Rear);float Error=0,StillError=0;
  for(int Frame=0;Frame<120;++Frame)
  {
   C->SetDriveInput(.5f,Frame<60?.7f:-.7f);R.Tick(1.f/60);int Wheel=0;
   for(int I=0;I<M->Count;++I)if(M->Parts[I].Type==2)
   {
    const auto& Part=M->Parts[I];const float Wear=C->SuspensionDamage(Wheel++),Side=Part.Offset.Y>=0?1.f:-1.f;
    const FQuat Expected=FRotator(0,CRTyreDynamics::Steering(C->FrontSteerAngle,Part.Offset,WB)+Side*Wear*1.8f,Side*Wear*7.f).Quaternion();
    const FQuat Actual=C->MechanicalParts[I]->GetRelativeRotation().Quaternion();
    Error=FMath::Max(Error,float(FVector::Dist(Expected.RotateVector(FVector::RightVector),Actual.RotateVector(FVector::RightVector))));
   }
  }
  TArray<FQuat> Poses;for(int I=0;I<M->Count;++I)Poses.Add(C->MechanicalParts[I]->GetRelativeRotation().Quaternion());
  for(int J=0;J<30;++J){C->AnimateMechanicalParts(0);C->AnimateDamagedPanels(0);}
  for(int I=0;I<M->Count;++I)if(M->Parts[I].Type==2)StillError=FMath::Max(StillError,float(Poses[I].AngularDistance(C->MechanicalParts[I]->GetRelativeRotation().Quaternion())));
  TestTrue(TEXT("damaged wheel axles retain Ackermann steering and camber"),Error<.002f);
  TestTrue(TEXT("updating a paused damaged wheel never resets or advances its roll"),StillError<.003f);
  AddInfo(FString::Printf(TEXT("CONTACT_WHEEL model=%d axleError=%.6f pausedPhaseError=%.6f"),Model,Error,StillError));
 }
 return true;
}
#endif
