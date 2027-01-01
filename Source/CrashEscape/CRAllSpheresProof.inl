// Opt-in runtime catalogue of the actual pickup actors; no saved-level changes.
static void CRAllSpheresProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 const bool InventoryOnly=FParse::Param(FCommandLine::Get(),TEXT("CRSphereInventoryAudit"));
 if(!InventoryOnly&&!FParse::Param(FCommandLine::Get(),TEXT("CRAllSpheresProof")))return;
 constexpr int LastKind=int(ECRPickupKind::MirageDecoys);
 static int Stage=0,Kind=1;static float At=0;static TWeakObjectPtr<ACRPowerup> Orb;static TWeakObjectPtr<ACameraActor> Camera;
 const float Now=W->GetTimeSeconds();auto* PC=W->GetFirstPlayerController();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;if(!D)return;
 FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
 auto* State=W->GetGameState<ACRGameState>();if(!State)return;
 if(Stage==0&&Now>4)
 {
  // Count the normal match pickups BEFORE the showcase spawns or changes anything.
  if(InventoryOnly)
  {
   int Counts[LastKind+1]={},Visible[LastKind+1]={};int Total=0,Types=0;bool AssetsOK=true;
   FString Report=TEXT("kind,name,count,visible\n");
   for(TActorIterator<ACRPowerup> It(W);It;++It)
   {
    const int K=int(It->Kind);if(K<1||K>LastKind)continue;
    ++Counts[K];++Total;if(It->Visual->IsVisible()&&!It->IsHidden())++Visible[K];
    AssetsOK&=It->Visual->GetStaticMesh()!=nullptr&&It->Visual->GetMaterial(0)!=nullptr;
   }
   for(int K=1;K<=LastKind;++K)
   {
    Types+=Counts[K]>0;
    Report+=FString::Printf(TEXT("%d,%s,%d,%d\n"),K,*CRPickups::Name(ECRPickupKind(K)),Counts[K],Visible[K]);
    UE_LOG(LogTemp,Display,TEXT("CR_SPHERE_INVENTORY kind=%d name=%s count=%d visible=%d"),K,*CRPickups::Name(ECRPickupKind(K)),Counts[K],Visible[K]);
   }
   FFileHelper::SaveStringToFile(Report,*(Folder/TEXT("sphere-inventory.csv")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
   const bool OK=Types==LastKind&&AssetsOK;
   UE_LOG(LogTemp,Display,TEXT("CR_SPHERE_INVENTORY_RESULT types=%d total=%d assets=%d pass=%d"),Types,Total,AssetsOK,OK);
   Stage=4;FPlatformMisc::RequestExitWithStatus(false,OK?0:1);return;
  }
  if(D->Vehicle)D->ExitVehicle(false);
  for(TActorIterator<ACRDriver> It(W);It;++It){It->SetActorHiddenInGame(true);It->SetActorEnableCollision(false);It->SetActorTickEnabled(false);}
  for(TActorIterator<ACRPowerup> It(W);It;++It){It->SetActorHiddenInGame(true);It->SetActorTickEnabled(false);}
  const FVector Origin(-3400,-3400,260);
  Camera=W->SpawnActor<ACameraActor>();const FVector Offset(0,-440,50);
  Camera->SetActorLocationAndRotation(Origin+Offset,(-Offset).Rotation());Camera->GetCameraComponent()->SetFieldOfView(40);Camera->GetCameraComponent()->SetConstraintAspectRatio(false);PC->SetViewTarget(Camera.Get());
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
  Orb=W->SpawnActor<ACRPowerup>(Origin,FRotator::ZeroRotator,P);Orb->SetActorTickEnabled(false);Orb->Label->SetHiddenInGame(true);
  Stage=1;
 }
 if(Stage==0||Stage==4)return;
 State->EndTime=10000;State->bOver=State->bLobby=State->bWaitingForHost=State->bOvertime=false;State->Monkeys=1;
 if(Stage==1)
 {
  Orb->Kind=ECRPickupKind(Kind);Orb->ReadyAt=0;Orb->RefreshPickup();Orb->Label->SetHiddenInGame(true);
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();At=Now;Stage=2;
 }
 Orb->Tick(0);
 if(Stage==2&&Now-At>1)
 {
  FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("sphere-%02d.png"),Kind),false,false);
  UE_LOG(LogTemp,Display,TEXT("CR_SPHERE_CAPTURE kind=%d name=%s visible=%d"),Kind,*CRPickups::Name(Orb->Kind),Orb->Visual->IsVisible());Stage=3;At=Now;
 }
 if(Stage==3&&Now-At>.3f)
 {
  if(++Kind<=LastKind)Stage=1;
  else{UE_LOG(LogTemp,Display,TEXT("CR_ALL_SPHERES_OK count=%d"),LastKind);FPlatformMisc::RequestExitWithStatus(false,0);Stage=4;}
 }
#endif
}
