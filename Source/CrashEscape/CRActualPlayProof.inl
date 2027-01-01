#include "CRPhysicsAudio.h"
void CRActualPlayProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRActualPlayProof")))return;
 static int Scene=-1,Frame=0;static float At=0,Next=0,Peak=0,LeftTurn=0,RightRate=0,Reverse=0;static TWeakObjectPtr<ACRVehicle> Car;
 auto* PC=Cast<ACRController>(W->GetFirstPlayerController());auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;
 if(!D||W->GetTimeSeconds()<4)return;
 FApp::SetUnfocusedVolumeMultiplier(1.f);FApp::SetVolumeMultiplier(1.f);
 FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
 const float Now=W->GetTimeSeconds();auto Key=[&](FKey K,bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
 if(Scene<0||Now-At>12)
 {
  if(Scene>=0)
  {
   UE_LOG(LogTemp,Display,TEXT("ACTUAL_RESULT scene=%d peak=%.2f left=%.3f counter=%.3f reverse=%.2f"),Scene,Peak,LeftTurn,RightRate,Reverse);
   if(Peak<25||LeftTurn>-.25f||RightRate<.08f||Reverse> -100)
   {UE_LOG(LogTemp,Error,TEXT("CR_ACTUAL_PROOF_FAILED keyboard response scene=%d"),Scene);FPlatformMisc::RequestExitWithStatus(false,1);return;}
  }
  for(auto K:{EKeys::W,EKeys::S,EKeys::A,EKeys::D})Key(K,false);
  if(D->Vehicle)D->ExitVehicle(false);
  if(Car.IsValid()){Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->SetDriveInput(0,0);Car->SetActorLocation(FVector(40000,40000,0),false,nullptr,ETeleportType::TeleportPhysics);}
  ++Scene;
  if(Scene>=4){UE_LOG(LogTemp,Display,TEXT("CR_ACTUAL_PROOF_OK"));FPlatformMisc::RequestExitWithStatus(false,0);return;}
  const auto Kind=Scene<2?ECRVehicleKind::Muscle:ECRVehicleKind::Rocket;Car=nullptr;
  if(Scene%2==0)for(TActorIterator<ACRVehicle> I(W);I;++I)if(I->Kind==Kind&&I->IsAvailable()){Car=*I;break;}
  if(!Car.IsValid()){FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;Car=W->SpawnActor<ACRVehicle>(FVector(-4700,-2600,180),FRotator::ZeroRotator,P);Car->Configure(Kind);}
  // Keep the input-response course inside the arena. The previous start sent
  // the van over the edge of an exit ramp during the final steering sample.
  FVector P(-4700,-400,200);P.Z=ACRBowl::HeightAt(P)+160;
  Car->SetActorLocationAndRotation(P,FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);Car->ParkOnGround();
  D->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,70));D->Enter(Car.Get());D->ProtectedUntil=Now+100;Key(EKeys::C,true);Key(EKeys::C,false);
  IFileManager::Get().MakeDirectory(*(Folder/FString::Printf(TEXT("scene-%d"),Scene)),true);At=Now;Next=Now;Frame=0;Peak=LeftTurn=RightRate=Reverse=0;
  UE_LOG(LogTemp,Display,TEXT("ACTUAL_PLACED scene=%d name=%s mass=%.2f gravity=%.1f scale=%s inertia=%s com=%s"),Scene,*Car->GetName(),Car->Collision->GetMass(),W->GetGravityZ(),*Car->GetActorScale3D().ToString(),*Car->Collision->GetInertiaTensor().ToString(),*Car->GetActorTransform().InverseTransformPosition(Car->Collision->GetCenterOfMass()).ToString());
 }
 if(!Car.IsValid())return;
 const float T=Now-At;
 Key(EKeys::W,T>.5&&T<7);Key(EKeys::A,T>3&&T<5);Key(EKeys::D,T>=5&&T<7);Key(EKeys::S,T>=7&&T<11.5);
 Peak=FMath::Max(Peak,float(Car->GetVelocity().Size2D()*.036));
 if(T>3&&T<5)LeftTurn+=Car->Collision->GetPhysicsAngularVelocityInRadians().Z*W->GetDeltaSeconds();
 // Observe the response to countersteering while supported, rather than the
 // final yaw after a later bank/obstacle contact has changed the trajectory.
 if(T>5&&T<6&&Car->GroundedWheels>=3)RightRate=FMath::Max(RightRate,float(Car->Collision->GetPhysicsAngularVelocityInRadians().Z));
 // The unmodified arena has solid barriers: the reversing car can reach one
 // before the final sample. Require real reverse travel, not a final speed
 // that would demand passing through that obstacle.
 if(T>7&&T<11.5)Reverse=FMath::Min(Reverse,float(FVector::DotProduct(Car->GetVelocity(),Car->GetActorForwardVector())));
 if(Now>=Next)
 {
  const FVector V=Car->GetVelocity();UE_LOG(LogTemp,Display,TEXT("ACTUAL_INPUT scene=%d t=%.3f dt=%.4f gas=%.2f steer=%.2f lock=%.2f v=%.2f slip=%.2f yaw=%.2f vz=%.1f contacts=%d surface=%d"),Scene,T,W->GetDeltaSeconds(),Car->ThrottleInput,Car->SteeringInput,Car->FrontSteerAngle,V.Size2D()*.036,FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(V,Car->GetActorRightVector()),FMath::Max(100.f,FMath::Abs(float(FVector::DotProduct(V,Car->GetActorForwardVector())))))),Car->GetActorRotation().Yaw,V.Z,Car->GroundedWheels,Car->DrivingSurface);
  if(!FParse::Param(FCommandLine::Get(),TEXT("CRActualNoFrames")))FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("scene-%d/frame-%04d.png"),Scene,Frame++),true,false);Next=Now+.1f;
 }
#endif
}

// Record the actual master audio mix while normal mapped keys move the player.
void CRActualFootstepProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRActualFootstepProof")))return;
 static int Stage=0,Before=0,Frame=0;static float At=0,Next=0;static double AudioAt=0;
 auto* PC=Cast<ACRController>(W->GetFirstPlayerController());auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;if(!D)return;
 const float Now=W->GetTimeSeconds();FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
 auto Key=[&](FKey K,bool Down){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));};
 FApp::SetUnfocusedVolumeMultiplier(1);FApp::SetVolumeMultiplier(1);
 if(Stage==0&&Now>4)
 {
  if(D->Vehicle)D->ExitVehicle(false);
  FVector P(-4000,2400,0);P.Z=ACRBowl::HeightAt(P)+120;D->SetActorLocation(P);PC->SetControlRotation(FRotator(0,0,0));D->ProtectedUntil=Now+100;
  for(TActorIterator<ACRVehicle> I(W);I;++I){I->EngineAudio->Stop();I->TyreAudio->Stop();}
  IFileManager::Get().MakeDirectory(*(Folder/TEXT("Frames")),true);At=Now;Stage=1;
 }
 if(Stage==1&&Now-At>1)
 {
  auto* Foot=D->FindComponentByClass<UCRFootstepAudio>();Before=Foot?Foot->StepsPlayed:0;
  UAudioMixerBlueprintLibrary::StartRecordingOutput(W,20);AudioAt=FPlatformTime::Seconds();At=Now;Next=Now;Stage=2;
 }
 if(Stage==2)
 {
  const float T=Now-At;Key(EKeys::W,T>1&&T<4);Key(EKeys::S,T>5&&T<8);
  if(Now>=Next){const FString Name=FString::Printf(TEXT("Frames/frame-%04d.png"),Frame++);FScreenshotRequest::RequestScreenshot(Folder/Name,true,false);UE_LOG(LogTemp,Display,TEXT("FOOTSTEP_FRAME %s %.6f"),*Name,FPlatformTime::Seconds()-AudioAt);Next=Now+.1f;}
  if(T>9)
  {
   auto* Foot=D->FindComponentByClass<UCRFootstepAudio>();const int Steps=Foot?Foot->StepsPlayed-Before:0;
   UAudioMixerBlueprintLibrary::StopRecordingOutput(W,EAudioRecordingExportType::WavFile,TEXT("footsteps"),Folder);
   UE_LOG(LogTemp,Display,TEXT("FOOTSTEP_RECORDED steps=%d played=%d duration=%.6f"),Steps,W->GetSubsystem<UCRPhysicsAudio>()->Played,FPlatformTime::Seconds()-AudioAt);
   if(Steps<12){UE_LOG(LogTemp,Error,TEXT("CR_ACTUAL_FOOTSTEP_FAILED"));FPlatformMisc::RequestExitWithStatus(false,1);return;}Stage=3;At=Now;
  }
 }
 if(Stage==3&&Now-At>2){UE_LOG(LogTemp,Display,TEXT("CR_ACTUAL_FOOTSTEP_OK"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=4;}
#endif
}
