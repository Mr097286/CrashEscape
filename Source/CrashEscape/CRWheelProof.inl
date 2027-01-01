// Opt-in rendered regression: rear/front views, both sides, steering, spin and a detached wheel.
static void CRWheelProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRWheelProof")))return;
 static int Stage=0,Scene=0,Last=10,Frame=0;static float At=0,Next=0;static bool Detached=false;
 static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACameraActor> View;
 auto* PC=W->GetFirstPlayerController();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;if(!D)return;
 const bool BodyAudit=FParse::Param(FCommandLine::Get(),TEXT("CRWheelBodyProof"));
 const float Now=W->GetTimeSeconds();const FVector Origin(0,3800,0);
 FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
 auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_WHEEL_PROOF_FAILED %s"),Why);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);};
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 if(Stage==0&&Now>5)
 {
  FParse::Value(FCommandLine::Get(),TEXT("CRProofStart="),Scene);FParse::Value(FCommandLine::Get(),TEXT("CRProofEnd="),Last);Scene=FMath::Clamp(Scene,0,10);Last=FMath::Clamp(Last,Scene,10);
  FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./30);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=30;
  if(D->Vehicle)D->ExitVehicle(false);
  for(TActorIterator<ACRDriver> It(W);It;++It){It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);It->SetActorEnableCollision(false);}
  for(TActorIterator<ACRVehicle> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Origin)<9000)It->Destroy();
  for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(true);
  if(auto* S=W->GetGameState<ACRGameState>()){S->StartTime=Now-5;S->EndTime=Now+600;S->bOver=S->bLobby=S->bWaitingForHost=false;}
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetConstraintAspectRatio(false);Stage=1;
 }
 if(Stage==1)
 {
  if(D->Vehicle)D->ExitVehicle(true);if(Car.IsValid())Car->Destroy();for(TActorIterator<ACRPanelDebris> It(W);It;++It)It->Destroy();
  FVector Pos=Origin;Pos.Z=ACRBowl::HeightAt(Pos)+180;
  Car=W->SpawnActor<ACRVehicle>(Pos,FRotator::ZeroRotator,P);Car->Configure(CRMovingFleet::IntegratedModels[Scene].Kind);Car->ParkOnGround();
  D->SetActorLocation(Car->GetActorLocation()+FVector(0,-320,70));if(!D->Enter(Car.Get())){Fail(TEXT("enter"));return;}D->ProtectedUntil=Now+200;
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
  IFileManager::Get().MakeDirectory(*(Folder/FString::Printf(TEXT("car-%02d"),Scene)),true);Frame=0;Detached=false;At=Now;Stage=2;
 }
 float T=Now-At;
 if(Stage==2&&T>1){At=Now;Next=Now;Stage=3;T=0;Car->SetDriveInput(.15,.40);Car->Collision->SetPhysicsLinearVelocity(FVector(420,0,0));}
 if(Stage==3)
 {
  const float Yaw=FMath::DegreesToRadians(-140.f+FMath::Min(T,BodyAudit?12.f:6.f)*60.f);
  FVector Target=Car->GetActorLocation()+FVector(0,0,0);
  const bool Close=FParse::Param(FCommandLine::Get(),TEXT("CRWheelCloseProof"));
  if(Close&&T<6)Car->SetDriveInput(.15,FMath::Sin(T*1.7f)>.0f?1.f:-1.f);
  FVector Offset=FRotator(0,Car->GetActorRotation().Yaw,0).RotateVector(FVector(FMath::Cos(Yaw)*790,FMath::Sin(Yaw)*790,Close?-55:90));
  FVector Eye=Target+Offset;
  // Keep the inspection camera above the actual mesh, including terrain revisions.
  FHitResult GroundHit;FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(WheelProofGround),true);
  GroundQuery.AddIgnoredActor(Car.Get());GroundQuery.AddIgnoredActor(D);
  double GroundZ=ACRBowl::HeightAt(Eye);
  if(W->LineTraceSingleByChannel(GroundHit,Eye+FVector(0,0,3000),Eye-FVector(0,0,5000),ECC_Visibility,GroundQuery))GroundZ=FMath::Max(GroundZ,GroundHit.ImpactPoint.Z);
  Eye.Z=FMath::Max(Eye.Z,GroundZ+(Close?85.:90.));
  View->SetActorLocationAndRotation(Eye,(Target+FVector(0,0,20)-Eye).Rotation());View->GetCameraComponent()->SetFieldOfView(49);PC->SetViewTarget(View.Get());
  if(T>6&&!Detached)
  {
   Car->SetDriveInput(0,0);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
   const auto& M=CRMovingFleet::IntegratedModels[Scene];int Closest=INDEX_NONE;float Score=-FLT_MAX;
   for(int I=0;I<M.Count;++I)if(M.Parts[I].Type==2){const float S=M.Parts[I].Offset.X*FMath::Cos(Yaw)+M.Parts[I].Offset.Y*FMath::Sin(Yaw);if(S>Score){Score=S;Closest=I;}}
   if(BodyAudit)
   {
    uint32 All=0;for(int I=0;I<M.Count;++I)if(M.Parts[I].Type==2)All|=1u<<I;
    Car->BreakMechanicalParts(All,FVector::ZeroVector);Car->Collision->SetSimulatePhysics(false);
    // Diagnostic body inspection: hold the chassis still and clear detached
    // debris so every empty wheel arch can be inspected around the full orbit.
    for(TActorIterator<ACRPanelDebris> It(W);It;++It)It->Destroy();
   }
   else if(Closest!=INDEX_NONE)Car->BreakMechanicalParts(1u<<Closest,Car->GetActorQuat().RotateVector(FVector(-60,-120,30)));
   Detached=true;
  }
  if(Car->GetActorLocation().ContainsNaN()){Fail(TEXT("invalid transform"));return;}
  if(Now>=Next){FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("car-%02d/frame-%05d.png"),Scene,Frame++),false,false);Next=Now+1.f/15-.001f;}
  if(T>(BodyAudit?12.f:8.f))
  {
   UE_LOG(LogTemp,Display,TEXT("CR_WHEEL_SCENE_OK car=%d frames=%d"),Scene,Frame);
   if(++Scene<=Last)Stage=1;else{Stage=99;UE_LOG(LogTemp,Display,TEXT("CR_WHEEL_PROOF_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}
  }
 }
 if(Now>(BodyAudit?210:150)&&Stage!=99)Fail(TEXT("timeout"));
#endif
}
