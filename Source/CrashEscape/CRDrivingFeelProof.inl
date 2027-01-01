// Opt-in QA recording. All motion and contacts use the installed vehicle code.
static void CRDrivingFeelProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRDrivingFeelProof")))return;
 static int Stage=0,Scene=0,Frame=0;static float At=0,Next=0,Peak=0,Air=0,LongestAir=0,MinUp=1;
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
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;PC->SetActorTickEnabled(false);
  Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetConstraintAspectRatio(false);Camera->GetCameraComponent()->SetFieldOfView(65);Stage=1;
 }
 if(Stage==1)
 {
  if(D->Vehicle)D->ExitVehicle(false);if(Car.IsValid())Car->Destroy();if(Target.IsValid())Target->Destroy();if(Ramp.IsValid())Ramp->Destroy();
  const bool Turning=Scene==0||Scene==1||Scene==5;
  FVector Pos(Turning?-5000:-4500,Turning?-2800:-2500,180);Pos.Z=ACRBowl::HeightAt(Pos)+180;
  const ECRVehicleKind K=Scene==1?ECRVehicleKind::Armored:Scene==2?ECRVehicleKind::Nitro:Scene==4?ECRVehicleKind::Rocket:Scene==5?ECRVehicleKind::Tricycle:ECRVehicleKind::Muscle;
  Car=W->SpawnActor<ACRVehicle>(Pos,FRotator::ZeroRotator,P);Car->Configure(K);Car->ParkOnGround();D->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,30));D->Enter(Car.Get());D->ProtectedUntil=Now+100;
  if(Scene==2){Ramp=W->SpawnActorDeferred<ACRStuntRamp>(ACRStuntRamp::StaticClass(),FTransform(FVector(-2100,-2500,ACRBowl::HeightAt(FVector(-2100,-2500,0))+2)));Ramp->Length=1500;Ramp->Width=1200;Ramp->Height=250;Ramp->FinishSpawning(Ramp->GetActorTransform());}
  if(Scene==3||Scene==4){FVector T=Pos+FVector(Scene==3?700:1800,80,0);T.Z=ACRBowl::HeightAt(T)+180;Target=W->SpawnActor<ACRVehicle>(T,FRotator(0,180,0),P);Target->Configure(ECRVehicleKind::Muscle);Target->ParkOnGround();}
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
  IFileManager::Get().MakeDirectory(*(Folder/FString::Printf(TEXT("scene-%02d"),Scene)),true);Frame=0;Peak=Air=LongestAir=0;MinUp=1;At=Now;Stage=2;
 }
 if(Stage==2&&Now-At>1)
 {
  Car->CurrentGear=Scene==3?1:3;Car->Collision->SetPhysicsLinearVelocity(FVector(Scene==3?400:Scene==4?1800:Scene==2?1500:1950,0,0));
  At=Now;Next=Now;Stage=3;
 }
 if(Stage==3)
 {
  const float T=Now-At;const bool Manoeuvre=Scene==0||Scene==1||Scene==5;
  // Finish the slalom and brake before the arena's bank/outer barrier. The
  // dedicated ramp and impact scenes separately demonstrate those contacts.
  float Steer=Manoeuvre?(T<.5f?0:T<1.5f?.75f:T<2.5f?-.75f:T<3.5f?.75f:0):0;
  float Throttle=Manoeuvre?.25f:Scene==2?.12f:0;
  if((Scene==3||Scene==4)&&T>2.5f){Throttle=.65f;Steer=T<5?-.7f:0;}
  if(T>(Manoeuvre?4.f:6.5f)){Throttle=FVector::DotProduct(Car->GetVelocity(),Car->GetActorForwardVector())>60?-1.f:0;Steer=0;}
  Car->SetDriveInput(Throttle,Steer);
  const FVector Aim=Car->GetActorLocation()+FVector(0,0,45);
  FVector Eye=Aim+(Manoeuvre?Car->GetActorQuat().RotateVector(FVector(-760,-440,290)):FVector(-750,-1100,480));
  Eye.Z=FMath::Max(Eye.Z,double(ACRBowl::HeightAt(Eye))+150.);Camera->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());PC->SetViewTarget(Camera.Get());
  Peak=FMath::Max(Peak,float(Car->GetVelocity().Size2D()*.036f));MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));
  if(!Car->GroundedWheels)Air+=1.f/60;else Air=0;LongestAir=FMath::Max(LongestAir,Air);
  if(Car->GetActorLocation().ContainsNaN()){UE_LOG(LogTemp,Error,TEXT("CR_FEEL_PROOF_FAILED"));FPlatformMisc::RequestExitWithStatus(false,1);Stage=99;return;}
  if(Now>=Next){FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("scene-%02d/frame-%05d.png"),Scene,Frame++),false,false);Next=Now+1.f/30-.001f;}
  if(T>8){UE_LOG(LogTemp,Display,TEXT("CR_FEEL_SCENE scene=%d frames=%d peakKmh=%.1f longestAir=%.2f hp=%.1f targetHp=%.1f minUp=%.3f"),Scene,Frame,Peak,LongestAir,Car->Health,Target.IsValid()?Target->Health:-1,MinUp);if(++Scene<6)Stage=1;else{Stage=99;UE_LOG(LogTemp,Display,TEXT("CR_FEEL_PROOF_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}}
 }
#endif
}
