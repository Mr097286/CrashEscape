// Opt-in runtime proof on the real map. Does not save or modify the map asset.
#include "Misc/FileHelper.h"
static void CRIskraProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRIskraProof")))return;
 static int Stage=0,Frame=0;static float At=0,NextFrame=0;static FVector Origin,MoveStart;
 static TWeakObjectPtr<ACameraActor> Cam;static TWeakObjectPtr<ACRVehicle> Car;
 static float WalkSpeed=0,RunSpeed=0;
 const float Now=W->GetTimeSeconds();auto* PC=W->GetFirstPlayerController();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;
 FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
 auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_ISKRA_PROOF_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
 if(Now>90&&Stage<15){Fail(TEXT("timeout"));return;}if(!D)return;
 auto Shot=[&](const FString& Name){FScreenshotRequest::RequestScreenshot(Folder/Name,false,false);};
 auto Camera=[&](FVector Target,FVector Offset,float Fov){Cam->SetActorLocationAndRotation(Target+Offset,(-Offset).Rotation());Cam->GetCameraComponent()->SetFieldOfView(Fov);PC->SetViewTarget(Cam.Get());};
 if(Stage==0&&Now>4)
 {
  IFileManager::Get().MakeDirectory(*(Folder/TEXT("Frames")),true);
  if(D->Vehicle)D->ExitVehicle(false);
  for(TActorIterator<ACRDriver> It(W);It;++It)if(*It!=D){It->SetActorTickEnabled(false);It->SetActorEnableCollision(false);It->SetActorHiddenInGame(true);}
  Origin=FVector(-2300,-3000,0);Origin.Z=ACRBowl::HeightAt(Origin)+100;
  for(TActorIterator<ACRVehicle> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Origin)<4200)It->Destroy();
  for(TActorIterator<ACRPowerup> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Origin)<4200)It->SetActorHiddenInGame(true);
  if(auto* S=W->GetGameState<ACRGameState>()){S->EndTime=10000;S->bOver=S->bLobby=S->bWaitingForHost=false;}
  D->ColorIndex=16;D->Refresh();D->ProtectedUntil=10000;D->SetActorLocationAndRotation(Origin,FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
  D->GetCharacterMovement()->StopMovementImmediately();D->GetMesh()->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
  if(!D->GetMesh()->GetSkeletalMeshAsset()||!D->GetMesh()->GetSkeletalMeshAsset()->GetPathName().Contains(TEXT("/Iskra/"))){Fail(TEXT("wrong character mesh"));return;}
  FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
  Car=W->SpawnActor<ACRVehicle>(Origin+FVector(0,300,60),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Muscle);Car->ParkOnGround();
  Cam=W->SpawnActor<ACameraActor>();Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
  Camera(Origin+FVector(0,100,-10),FVector(620,-720,250),45);Stage=1;At=Now;
 }
 else if(Stage==1&&Now-At>3){Shot(TEXT("01-iskra-and-car.png"));Stage=2;At=Now;}
 else if(Stage==2&&Now-At>.4){Camera(D->GetActorLocation()+FVector(0,0,-5),FVector(560,-45,20),38);Stage=3;At=Now;}
 else if(Stage==3&&Now-At>1){Shot(TEXT("02-front.png"));Stage=4;At=Now;}
 else if(Stage==4&&Now-At>.4){Camera(D->GetActorLocation()+FVector(0,0,-5),FVector(0,-560,20),38);Stage=5;At=Now;}
 else if(Stage==5&&Now-At>1){Shot(TEXT("03-side.png"));Stage=6;At=Now;}
 else if(Stage==6&&Now-At>.4){Camera(D->GetActorLocation()+FVector(0,0,-5),FVector(-550,-100,20),38);Stage=7;At=Now;}
 else if(Stage==7&&Now-At>1){Shot(TEXT("04-back.png"));Stage=8;At=Now;MoveStart=D->GetActorLocation();}
 else if(Stage==8||Stage==9)
 {
  auto* Move=CastChecked<UCRMovement>(D->GetCharacterMovement());Move->bWantsSprint=Stage==9;
  D->AddMovementInput(FVector::ForwardVector,Stage==8?.42f:1.f);
  if(Stage==8)WalkSpeed=FMath::Max(WalkSpeed,float(D->GetVelocity().Size2D()));else RunSpeed=FMath::Max(RunSpeed,float(D->GetVelocity().Size2D()));
  Camera(D->GetActorLocation(),FVector(400,-450,120),42);
  if(Now>=NextFrame){Shot(FString::Printf(TEXT("Frames/frame-%04d.png"),Frame));UE_LOG(LogTemp,Display,TEXT("CR_ISKRA_FRAME %d %.6f stage=%d speed=%.1f"),Frame++,Now,Stage,D->GetVelocity().Size2D());NextFrame=Now+.1f;}
  if(Now-At>2.5f){++Stage;At=Now;if(Stage==9)PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftShift,IE_Pressed,1.f));}
 }
 else if(Stage==10&&Now-At>.5f)
 {
  auto* Move=CastChecked<UCRMovement>(D->GetCharacterMovement());Move->bWantsSprint=false;Move->StopMovementImmediately();
  PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftShift,IE_Released,0.f));
  UE_LOG(LogTemp,Display,TEXT("CR_ISKRA_LOCOMOTION walk=%.2f sprint=%.2f displacement=%.2f"),WalkSpeed,RunSpeed,D->GetActorLocation().X-MoveStart.X);
  if(WalkSpeed<100||RunSpeed<465||D->GetActorLocation().X-MoveStart.X<1000){Fail(TEXT("locomotion failed"));return;}
  D->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,110),false,nullptr,ETeleportType::TeleportPhysics);
  if(!D->Enter(Car.Get())||D->GetMesh()->IsVisible()){Fail(TEXT("enter vehicle failed"));return;}
  Camera(Car->GetActorLocation()+FVector(0,0,45),FVector(620,-720,300),45);Stage=11;At=Now;
 }
 else if(Stage==11&&Now-At>1){Shot(TEXT("05-entered-car.png"));Stage=12;At=Now;}
 else if(Stage==12&&Now-At>.4f){D->ExitVehicle(false);Stage=13;At=Now;}
 else if(Stage==13&&Now-At>1)
 {
  if(D->Vehicle||!D->GetMesh()->IsVisible()){Fail(TEXT("exit vehicle failed"));return;}
  Camera(D->GetActorLocation()+FVector(0,80,0),FVector(600,-600,230),45);Shot(TEXT("06-after-exit.png"));Stage=14;At=Now;
 }
 else if(Stage==14&&Now-At>.5f)
 {
  const FString Report=FString::Printf(TEXT("{\"status\":\"passed\",\"selection\":16,\"walk_cm_s\":%.2f,\"sprint_cm_s\":%.2f,\"frames\":%d,\"enter_vehicle\":true,\"exit_vehicle\":true,\"map\":\"CrashBowl\"}"),WalkSpeed,RunSpeed,Frame);
  FFileHelper::SaveStringToFile(Report,*(Folder/TEXT("runtime-check.json")));
  UE_LOG(LogTemp,Display,TEXT("CR_ISKRA_PROOF_OK %s"),*Report);Stage=15;FPlatformMisc::RequestExitWithStatus(false,0);
 }
#endif
}

