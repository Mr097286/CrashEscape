#include "CRRocketScar.h"
void CRActualCraterProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRActualCraterProof")))return;
 static int Stage=0,Scene=0,Frame=0;static float At=0;static bool Fired=false,Seen=false;
 static FVector Point;static TWeakObjectPtr<ACameraActor> Camera;static TWeakObjectPtr<ACRVehicle> Car;
 auto* PC=W->GetFirstPlayerController();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;if(!D)return;
 const float Now=W->GetTimeSeconds();FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 if(Stage==0&&Now>4)
 {
  FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./30);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=30;
  if(D->Vehicle)D->ExitVehicle(false);D->SetActorTickEnabled(false);D->SetActorHiddenInGame(true);D->SetActorEnableCollision(false);
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetConstraintAspectRatio(false);Camera->GetCameraComponent()->SetFieldOfView(55);
  Stage=1;
 }
 if(Stage==1)
 {
  Point=Scene<2?FVector(-4200,-2200,0):FVector(1200,-5400,0);Point.X+=Scene%2*1000;Point.Z=ACRBowl::HeightAt(Point);
  for(TActorIterator<ACRVehicle> I(W);I;++I)if(FVector::Dist2D(I->GetActorLocation(),Point)<2600)I->Destroy();
  for(TActorIterator<ACRPowerup> I(W);I;++I)I->ReadyAt=FLT_MAX;
  Car=W->SpawnActor<ACRVehicle>(Point+FVector(-850,-450,160),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Muscle);Car->ParkOnGround();
  if(Scene%2){Car->SetActorLocation(Point+FVector(-1000,0,160),false,nullptr,ETeleportType::TeleportPhysics);Car->ParkOnGround();W->SpawnActor<ACRMine>(Point+FVector(0,0,20),FRotator::ZeroRotator,P);}
  const FVector Offset(-900,-1350,1250);Camera->SetActorLocationAndRotation(Point+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());
  IFileManager::Get().MakeDirectory(*(Folder/FString::Printf(TEXT("scene-%d"),Scene)),true);
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();At=Now;Frame=0;Fired=Seen=false;Stage=2;
 }
 if(Stage==2)
 {
  const float T=Now-At;
  if(!Fired&&T>1.3f)
  {
   Fired=true;
   if(Scene%2){Car->bCoasting=true;Car->Collision->SetPhysicsLinearVelocity(FVector(1300,0,0));}
   else{const FVector Start=Point+FVector(-1300,0,650),Direction=(Point-Start).GetSafeNormal();auto* Rocket=W->SpawnActor<ACRRocket>(Start,Direction.Rotation(),P);Rocket->Movement->Velocity=Direction*3200;}
  }
  if(!Seen)for(TActorIterator<ACRRocketScar> I(W);I;++I)if(FVector::Dist2D(I->GetActorLocation(),Point)<100&&I->Radius>180)
  {Seen=true;UE_LOG(LogTemp,Display,TEXT("ACTUAL_CRATER scene=%d radius=%.1f surface=%d"),Scene,I->Radius,I->Surface);}
  FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("scene-%d/frame-%04d.png"),Scene,Frame++),false,false);
  if(T>5)
  {
   if(!Seen){UE_LOG(LogTemp,Error,TEXT("CR_ACTUAL_CRATER_FAILED scene=%d"),Scene);FPlatformMisc::RequestExitWithStatus(false,1);return;}
   if(++Scene<4)Stage=1;else{UE_LOG(LogTemp,Display,TEXT("CR_ACTUAL_CRATER_OK"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=3;}
  }
 }
#endif
}
