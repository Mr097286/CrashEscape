// Optional, real-engine QA capture. No changes to normal matches.
static void CRFleetQualityProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRFleetQualityProof")))return;
 static int Stage=0,Scene=0,Frame=0;static float At=0,Next=0,Peak=0,MinUp=1;
 static TWeakObjectPtr<ACRVehicle> Car,Target;static TWeakObjectPtr<ACameraActor> Camera;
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
  if(D->Vehicle)D->ExitVehicle(false);if(Car.IsValid())Car->Destroy();if(Target.IsValid())Target->Destroy();
  const int Models[]={2,9,8},Others[]={6,9,1};const int Model=Scene<11?Scene:Models[Scene-11];
  FVector Pos(-4700,-2600,0);Pos.Z=ACRBowl::HeightAt(Pos)+180;
  Car=W->SpawnActor<ACRVehicle>(Pos,FRotator::ZeroRotator,P);Car->Configure(CRMovingFleet::IntegratedModels[Model].Kind);Car->ParkOnGround();D->SetActorLocation(Pos+FVector(0,-260,30));D->Enter(Car.Get());D->ProtectedUntil=Now+100;
  if(Scene>=11)
  {
   FVector T=Pos+FVector(1400,Scene==12?60:0,0);T.Z=ACRBowl::HeightAt(T)+180;
   Target=W->SpawnActor<ACRVehicle>(T,FRotator(0,Scene==12?135:180,0),P);Target->Configure(CRMovingFleet::IntegratedModels[Others[Scene-11]].Kind);Target->ParkOnGround();Target->bCoasting=true;
  }
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
  IFileManager::Get().MakeDirectory(*(Folder/FString::Printf(TEXT("scene-%02d"),Scene)),true);Frame=0;Peak=0;MinUp=1;At=Now;Stage=2;
 }
 if(Stage==2||Stage==3)
 {
  const FVector Aim=Car->GetActorLocation()+FVector(0,0,45);
  FVector Eye=Aim+(Scene<11?Car->GetActorQuat().RotateVector(FVector(-760,-470,300)):FVector(-750,-1100,480));
  Eye.Z=FMath::Max(Eye.Z,double(ACRBowl::HeightAt(Eye))+150.);Camera->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());PC->SetViewTarget(Camera.Get());
 }
 if(Stage==2&&Now-At>1.5f)
 {
  if(Scene>=11){Car->CurrentGear=3;Car->Collision->SetPhysicsLinearVelocity(FVector(1600,0,0));}
  At=Now;Next=Now;Stage=3;
 }
 if(Stage==3)
 {
  const float T=Now-At;float Throttle=Scene<11?.85f:0,Steer=Scene<11?(T<1?0:T<2.3f?.65f:T<3.6f?-.65f:0):0;
  if(Scene>=11&&T>3){Throttle=-.75f;Steer=.4f;}
  if(T>(Scene<11?4.f:6.f)){const float V=FVector::DotProduct(Car->GetVelocity(),Car->GetActorForwardVector());Throttle=FMath::Abs(V)>60?-FMath::Sign(V):0;Steer=0;}
  Car->SetDriveInput(Throttle,Steer);Peak=FMath::Max(Peak,float(Car->GetVelocity().Size2D()*.036f));MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));
  if(Car->GetActorLocation().ContainsNaN()){UE_LOG(LogTemp,Error,TEXT("CR_FLEET_PROOF_FAILED"));FPlatformMisc::RequestExitWithStatus(false,1);Stage=99;return;}
  if(Now>=Next){FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("scene-%02d/frame-%05d.png"),Scene,Frame++),false,false);Next=Now+1.f/30-.001f;}
  if(T>8)
  {
   UE_LOG(LogTemp,Display,TEXT("CR_FLEET_SCENE scene=%d frames=%d peakKmh=%.1f hp=%.1f minUp=%.3f"),Scene,Frame,Peak,Car->Health,MinUp);
   if(++Scene<14)Stage=1;else{Stage=99;UE_LOG(LogTemp,Display,TEXT("CR_FLEET_PROOF_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}
  }
 }
#endif
}
