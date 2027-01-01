#include "Components/LightComponent.h"
#include "Engine/DirectionalLight.h"
static void CRBurgundyProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRBurgundyProof")))return;
 static int Stage=0,Scene=0,Frame=0;static float At=0,Next=0;
 static TWeakObjectPtr<ACRPowerup> Orb;static TWeakObjectPtr<ACameraActor> Camera;
 static TArray<TPair<TWeakObjectPtr<ADirectionalLight>,float>> Suns;
 auto* PC=W->GetFirstPlayerController();if(!PC||!PC->GetPawn())return;
 FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);const float Now=W->GetTimeSeconds();
 if(Stage==0&&Now>5)
 {
  FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
  if(auto* D=Cast<ACRDriver>(PC->GetPawn());D&&D->Vehicle)D->ExitVehicle(false);
  for(TActorIterator<ACRDriver> I(W);I;++I){I->SetActorTickEnabled(false);I->SetActorHiddenInGame(true);I->SetActorEnableCollision(false);}
  for(TActorIterator<ACRPowerup> I(W);I;++I){I->SetActorHiddenInGame(true);I->SetActorTickEnabled(false);}
  for(TActorIterator<ADirectionalLight> I(W);I;++I)Suns.Add({*I,I->GetLightComponent()->Intensity});
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  const FVector Origin(-3400,-3400,260),Offset(0,-520,35);Camera=W->SpawnActor<ACameraActor>();
  Camera->GetCameraComponent()->SetFieldOfView(40);Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
  Camera->SetActorLocationAndRotation(Origin+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());
  Orb=W->SpawnActor<ACRPowerup>(Origin,FRotator::ZeroRotator);Orb->SetActorTickEnabled(false);Stage=1;
 }
 if(Stage==0||Stage==99)return;
 if(auto* S=W->GetGameState<ACRGameState>()){S->EndTime=Now+600;S->bOver=S->bLobby=S->bWaitingForHost=false;S->Monkeys=1;}
 if(Stage==1)
 {
  Orb->Kind=Scene<2?ECRPickupKind::Shield:Scene==2?ECRPickupKind::Oil:ECRPickupKind::Ram;Orb->ReadyAt=0;Orb->RefreshPickup();
  for(auto& Sun:Suns)if(Sun.Key.IsValid())Sun.Key->GetLightComponent()->SetIntensity(Scene==1?0:Sun.Value);
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
  IFileManager::Get().MakeDirectory(*(Folder/FString::Printf(TEXT("orb-%02d"),Scene)),true);At=Now;Frame=0;Stage=2;
 }
 Orb->Tick(0);Orb->Label->SetHiddenInGame(true);
 if(Stage==2&&Now-At>2){At=Now;Next=Now;Stage=3;}
 if(Stage==3)
 {
  if(Now>=Next){FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("orb-%02d/frame-%05d.png"),Scene,Frame++),false,false);Next=Now+1.f/30-.001f;}
  if(Now-At>6){UE_LOG(LogTemp,Display,TEXT("CR_BURGUNDY_SCENE scene=%d frames=%d material=%s"),Scene,Frame,*Orb->Visual->GetMaterial(0)->GetName());if(++Scene<4)Stage=1;else{Stage=99;UE_LOG(LogTemp,Display,TEXT("CR_BURGUNDY_PROOF_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}}
 }
#endif
}
