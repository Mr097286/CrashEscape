#include "CRDestructibleProp.h"
#include "CRTrackProp.h"
#include "CRPanelDebris.h"
void CRContactFeelProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRContactFeelProof")))return;
 static int Scene=-1,Frame=0,Pass=-1;static float At=0;static FVector Start,Focus;
 static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<AActor> Obstacle;static TWeakObjectPtr<ACameraActor> View;
 auto* PC=W->GetFirstPlayerController();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;if(!D||W->GetTimeSeconds()<4)return;
 FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);const float Now=W->GetTimeSeconds();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 if(Scene<0||Now-At>(Scene<2?18.f:6.f))
 {
  if(Scene>=0)
  {
   int Pieces=0;for(TActorIterator<ACRPanelDebris> I(W);I;++I)if(I->GetOwner()==Car.Get())++Pieces;
   UE_LOG(LogTemp,Display,TEXT("CONTACT_PROOF scene=%d health=%.1f dents=%d front=%d rear=%d debris=%d"),Scene,Car->Health,Car->Dents.Num(),Car->PanelWear.IsValidIndex(0)?Car->PanelWear[0]:0,Car->PanelWear.IsValidIndex(1)?Car->PanelWear[1]:0,Pieces);
   bool Valid=Scene<2?Car->Dents.Num()>0&&Pieces>0:Scene==2?Cast<ACRDestructibleProp>(Obstacle.Get())->DamageStage==3:FVector::Dist2D(Obstacle->GetActorLocation(),Focus)>40;
   if(!Valid){UE_LOG(LogTemp,Error,TEXT("CR_CONTACT_FEEL_FAILED scene=%d"),Scene);FPlatformMisc::RequestExitWithStatus(false,1);return;}
   Car->Destroy();Obstacle->Destroy();for(TActorIterator<ACRPanelDebris> I(W);I;++I)if(!I->ActorHasTag(TEXT("CR_MechanicalDebris")))I->Destroy();
  }
  if(++Scene==4){UE_LOG(LogTemp,Display,TEXT("CR_CONTACT_FEEL_OK"));FPlatformMisc::RequestExitWithStatus(false,0);return;}
  if(D->Vehicle)D->ExitVehicle(false);D->SetActorHiddenInGame(true);D->SetActorEnableCollision(false);D->SetActorTickEnabled(false);
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./30);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=30;
  Start=FVector(-2800,-4700,0);Start.Z=ACRBowl::HeightAt(Start)+160;Focus=Start+FVector(1050,0,-160);Focus.Z=ACRBowl::HeightAt(Focus);
  for(TActorIterator<ACRVehicle> I(W);I;++I)if(FVector::Dist2D(I->GetActorLocation(),Start)<2800)I->Destroy();
  for(TActorIterator<ACRPowerup> I(W);I;++I)I->ReadyAt=FLT_MAX;
  Car=W->SpawnActor<ACRVehicle>(Start,FRotator(0,Scene==1?180:0,0),P);Car->Configure(Scene==1?ECRVehicleKind::Rocket:ECRVehicleKind::Muscle);Car->ParkOnGround();
  if(Scene<2)
  {
   auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UStaticMeshComponent>(A);A->SetRootComponent(B);B->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));B->SetWorldLocation(Focus+FVector(0,0,150));B->SetWorldScale3D(FVector(.6,7,3));B->SetCollisionProfileName(TEXT("BlockAll"));B->RegisterComponent();Obstacle=A;
  }
  else if(Scene==2){auto* A=W->SpawnActor<ACRDestructibleProp>(Focus,FRotator(0,90,0),P);A->Kind=ECRPropKind::Fence;A->Rebuild();Obstacle=A;}
  else
  {
   const FTransform T(FRotator(90,0,0),Focus+FVector(0,70,50));auto* A=W->SpawnActorDeferred<ACRTrackProp>(ACRTrackProp::StaticClass(),T,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
   A->PropMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Vehicles/IntegratedFleet/MuscleCar/IF_Wheel_0.IF_Wheel_0"));A->FinishSpawning(T);Obstacle=A;
  }
  if(!View.IsValid()){View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(52);View->GetCameraComponent()->SetConstraintAspectRatio(false);}
  const FVector Offset(-1000,-1400,650);const FVector Aim=Focus+FVector(-350,0,90);View->SetActorLocationAndRotation(Aim+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());
  IFileManager::Get().MakeDirectory(*(Folder/FString::Printf(TEXT("scene-%d"),Scene)),true);if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();At=Now;Frame=0;Pass=-1;
 }
 const float T=Now-At;const int Wanted=Scene<2?FMath::Min(3,int(T/3.5f)):0;
 if(Wanted!=Pass&&T>Wanted*3.5f+.8f)
 {
  Pass=Wanted;Car->SetActorLocationAndRotation(Start,FRotator(0,Scene==1?180:0,0),false,nullptr,ETeleportType::TeleportPhysics);Car->ParkOnGround();Car->bCoasting=true;Car->Collision->SetEnableGravity(true);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);Car->Collision->SetPhysicsLinearVelocity(FVector(1700,0,0));Car->Collision->WakeAllRigidBodies();
 }
 if(Scene<2&&T>14.f)
 {
  // Remove the test obstacle after all four contacts, then let the car settle
  // before inspection. An invisible wall must not prop up the damaged nose.
  Obstacle->SetActorHiddenInGame(true);
  Obstacle->SetActorEnableCollision(false);
  const FVector Aim=Car->GetActorLocation()+FVector(90,0,20),Offset(620,-720,300);
  View->SetActorLocationAndRotation(Aim+Offset,(-Offset).Rotation());
 }
 FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("scene-%d/frame-%04d.png"),Scene,Frame++),false,false);
#endif
}
