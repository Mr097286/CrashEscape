// Diagnostic scenarios run only with -CRContactProof. The saved arena is untouched.
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/TextRenderComponent.h"
#include "GameFramework/HUD.h"
#include "CRPickups.h"
#include "ShaderCompiler.h"
#include "CRSelectedProof.inl"

static void CRContactProof(UWorld* W)
{
 CRSelectedProof(W);
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRContactProof")))return;
 static int Stage=0,Scenario=0,Frame=0;static float At=0;static TWeakObjectPtr<ACRVehicle> A,B;
 static TWeakObjectPtr<ACameraActor> View;static TArray<TWeakObjectPtr<ACRPowerup>> Orbs;
 static double Clock=0;static FVector Origin(-3600,-3700,0);
 auto* PC=W->GetFirstPlayerController();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;if(!D)return;
 const float Now=W->GetTimeSeconds();FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
 FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto Shot=[&](const FString& Name){FScreenshotRequest::RequestScreenshot(Folder/Name,false,false);};
 auto StartPair=[&]()
 {
  if(A.IsValid())A->Destroy();if(B.IsValid())B->Destroy();
  FVector P=Origin+FVector(-850,0,0);P.Z=ACRBowl::HeightAt(P)+150;
  FVector Q=Origin+FVector(150,0,0);Q.Z=ACRBowl::HeightAt(Q)+150;
  A=W->SpawnActor<ACRVehicle>(P,FRotator::ZeroRotator,Params);A->Configure(Scenario==2?ECRVehicleKind::Ram:ECRVehicleKind::Nitro);A->ParkOnGround();
  B=W->SpawnActor<ACRVehicle>(Q,FRotator(0,Scenario==0?180:Scenario==1?90:135,0),Params);B->Configure(ECRVehicleKind::Muscle);B->ParkOnGround();
  const FVector Focus=Origin+FVector(100,0,80),Offset(-200,-1500,950);
  View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());View->GetCameraComponent()->SetFieldOfView(58);
  At=Now;Stage=1;UE_LOG(LogTemp,Display,TEXT("CR_CONTACT_SCENARIO %d"),Scenario);
 };
 if(Stage==0&&Now>4)
 {
  IFileManager::Get().MakeDirectory(*(Folder/TEXT("Frames")),true);
  if(D->Vehicle)D->ExitVehicle(false);D->SetActorHiddenInGame(true);D->SetActorEnableCollision(false);D->SetActorTickEnabled(false);
  for(TActorIterator<ACRDriver> It(W);It;++It)if(*It!=D){It->SetActorTickEnabled(false);It->SetActorEnableCollision(false);It->SetActorHiddenInGame(true);}
  for(TActorIterator<ACRVehicle> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Origin)<3000)It->Destroy();
  for(TActorIterator<ACRPowerup> It(W);It;++It)It->ReadyAt=FLT_MAX;
  if(auto* S=W->GetGameState<ACRGameState>()){S->EndTime=10000;S->bOver=false;}
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetConstraintAspectRatio(false);PC->SetViewTarget(View.Get());
  Clock=FPlatformTime::Seconds();StartPair();
 }
 if(Stage>=1&&Stage<=2)
 {
  Shot(FString::Printf(TEXT("Frames/frame-%05d.png"),Frame++));
  UE_LOG(LogTemp,Display,TEXT("CR_CONTACT_FRAME %.6f %d %d"),FPlatformTime::Seconds()-Clock,Frame-1,Scenario);
 }
 if(Stage==1&&Now-At>1)
 {
  A->bCoasting=true;A->Collision->SetEnableGravity(true);A->Collision->SetPhysicsLinearVelocity(FVector(1450,0,0));Stage=2;At=Now;
 }
 if(Stage==2)
 {
  const FVector Mid=(A->GetActorLocation()+B->GetActorLocation())*.5;
  const FVector Focus=Mid+FVector(0,0,50),Offset(-200,-1500,950);View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());
  if(Now-At>4)
  {
   if(++Scenario<3)StartPair();else{A->Destroy();B->Destroy();Stage=3;At=Now;}
  }
 }
 if(Stage==3)
 {
  const ECRPickupKind Types[]={ECRPickupKind::EMP,ECRPickupKind::Shockwave,ECRPickupKind::Ram,ECRPickupKind::Oil,ECRPickupKind::Shield};
  const FVector Focus=Origin+FVector(0,0,230);
  for(int I=0;I<5;++I)
  {
   auto* Orb=W->SpawnActor<ACRPowerup>(Focus+FVector((I-2)*185,0,0),FRotator::ZeroRotator,Params);Orb->Kind=Types[I];Orb->RefreshPickup();Orbs.Add(Orb);
  }
  const FVector Offset(0,-1500,270);View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());View->GetCameraComponent()->SetFieldOfView(40);
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();Stage=4;At=Now;
 }
 if(Stage==4&&Now-At>2){Shot(TEXT("spheres-in-engine.png"));Stage=5;At=Now;}
 if(Stage==5&&Now-At>1)
 {
  const FVector Focus=Orbs[0]->GetActorLocation(),Offset(0,-430,60);View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());Stage=6;At=Now;
 }
 if(Stage==6&&Now-At>1){Shot(TEXT("sphere-emp-close.png"));Stage=7;At=Now;}
 if(Stage==7&&Now-At>1){UE_LOG(LogTemp,Display,TEXT("CR_CONTACT_PROOF_OK scenarios=3 frames=%d"),Frame);FPlatformMisc::RequestExitWithStatus(false,0);Stage=8;}
#endif
}
