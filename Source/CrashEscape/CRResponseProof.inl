static void CRResponseProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRResponseProof")))return;
 static int Stage=0,Scene=0,Frame=0;static float At=0,Next=0,Peak=0,Air=0,LongestAir=0;
 static TWeakObjectPtr<ACRVehicle> Car,Target;static TWeakObjectPtr<ACameraActor> Camera;static TWeakObjectPtr<ACRStuntRamp> Ramp;
 auto* PC=Cast<ACRController>(W->GetFirstPlayerController());auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;if(!D)return;
 const float Now=W->GetTimeSeconds();FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 if(Stage==0&&Now>5)
 {
  FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
  if(D->Vehicle)D->ExitVehicle(false);
  for(TActorIterator<ACRDriver> It(W);It;++It){It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);It->SetActorEnableCollision(false);}
  for(TActorIterator<ACRVehicle> It(W);It;++It)It->Destroy();
  for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(true);
  if(auto* S=W->GetGameState<ACRGameState>()){S->StartTime=Now-5;S->EndTime=Now+600;S->bOver=S->bLobby=S->bWaitingForHost=false;}
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  // This opt-in recording supplies its own inputs and camera. The idle
  // controller must not overwrite them with zero axes during the same frame.
  PC->SetActorTickEnabled(false);
  Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetConstraintAspectRatio(false);Camera->GetCameraComponent()->SetFieldOfView(65);Stage=1;
 }
 if(Stage==1)
 {
  if(D->Vehicle)D->ExitVehicle(true);if(Car.IsValid())Car->Destroy();if(Target.IsValid())Target->Destroy();if(Ramp.IsValid())Ramp->Destroy();
  FVector Pos=Scene==0?FVector(0,4400,180):FVector(-4500,-3300,180);Pos.Z=ACRBowl::HeightAt(Pos)+180;
  const ECRVehicleKind K=Scene==2?ECRVehicleKind::Nitro:Scene==3?ECRVehicleKind::Rocket:Scene==4?ECRVehicleKind::Tricycle:ECRVehicleKind::Muscle;
  Car=W->SpawnActor<ACRVehicle>(Pos,FRotator(0,Scene==0?-90:0,0),P);Car->Configure(K);Car->ParkOnGround();D->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,30));D->Enter(Car.Get());D->ProtectedUntil=Now+100;
  if(Scene==2){Ramp=W->SpawnActorDeferred<ACRStuntRamp>(ACRStuntRamp::StaticClass(),FTransform(FVector(-2100,-3300,ACRBowl::HeightAt(FVector(-2100,-3300,0))+2)));Ramp->Length=1500;Ramp->Width=1200;Ramp->Height=250;Ramp->FinishSpawning(Ramp->GetActorTransform());}
  if(Scene==3){FVector T(-1000,-3000,180);T.Z=ACRBowl::HeightAt(T)+180;Target=W->SpawnActor<ACRVehicle>(T,FRotator(0,180,0),P);Target->Configure(ECRVehicleKind::Armored);Target->ParkOnGround();}
  if(Scene==5){D->ExitVehicle(false);D->ColorIndex=10;D->Refresh();D->SetActorHiddenInGame(false);D->SetActorEnableCollision(true);D->SetActorTickEnabled(true);D->SetActorRotation(FRotator(0,0,0));FVector Standing=Car->GetActorLocation()+FVector(100,-300,0);Standing.Z=ACRBowl::HeightAt(Standing)+99;D->SetActorLocation(Standing,false,nullptr,ETeleportType::TeleportPhysics);D->GetCharacterMovement()->StopMovementImmediately();}
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
  IFileManager::Get().MakeDirectory(*(Folder/FString::Printf(TEXT("scene-%02d"),Scene)),true);Frame=0;Peak=Air=LongestAir=0;At=Now;Stage=2;
 }
 if(Stage==2&&Now-At>1){At=Now;Next=Now;Stage=3;}
 if(Stage==3)
 {
  const float T=Now-At;const bool Manoeuvre=Scene==1||Scene==4;
  const float Steer=Manoeuvre?(T>2&&T<6?FMath::Sin((T-2)*1.6f)*.85f:0):Scene==3?.08f:0;
  const bool Brake=T>6;
  float Throttle=Brake?(FMath::Abs(FVector::DotProduct(Car->GetVelocity(),Car->GetActorForwardVector()))>60?(Scene==0?1.f:-1.f):0.f):Scene==0?-1.f:1.f;
  if(Scene==2&&Car->GetVelocity().Size2D()>1800)Throttle=.05f;
  if(Scene==3&&T>4)Throttle=0;
  if(Scene==5)Throttle=0;
  Car->SetDriveInput(Throttle,Steer);
  const FVector Aim=Car->GetActorLocation()+FVector(0,0,35);
  FVector Eye=Aim+(Scene==5?FVector(750,-850,260):Scene==0?FVector(850,-700,380):Manoeuvre?Car->GetActorQuat().RotateVector(FVector(-720,-420,270)):FVector(-820,-920,440));
  Eye.Z=FMath::Max(Eye.Z,double(ACRBowl::HeightAt(Eye))+150.);Camera->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());PC->SetViewTarget(Camera.Get());
  Peak=FMath::Max(Peak,float(Car->GetVelocity().Size2D()*.036f));if(!Car->GroundedWheels)Air+=1.f/60;else Air=0;LongestAir=FMath::Max(LongestAir,Air);
  if(Car->GetActorLocation().ContainsNaN()){UE_LOG(LogTemp,Error,TEXT("CR_RESPONSE_PROOF_FAILED"));FPlatformMisc::RequestExitWithStatus(false,1);Stage=99;return;}
  if(Now>=Next){FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("scene-%02d/frame-%05d.png"),Scene,Frame++),false,false);Next=Now+1.f/30-.001f;}
  if(T>(Scene==5?3:8)){UE_LOG(LogTemp,Display,TEXT("CR_RESPONSE_SCENE scene=%d frames=%d peakKmh=%.1f longestAir=%.2f hp=%.1f up=%.3f"),Scene,Frame,Peak,LongestAir,Car->Health,Car->GetActorUpVector().Z);if(++Scene<6)Stage=1;else{Stage=99;UE_LOG(LogTemp,Display,TEXT("CR_RESPONSE_PROOF_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}}
 }
#endif
}
