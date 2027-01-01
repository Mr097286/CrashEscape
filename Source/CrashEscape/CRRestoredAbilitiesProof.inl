// Opt-in recording of the real ability path; no modifications to the saved map.
#include "CRChaosAbilities.h"
#include "CRPolishFX.h"
#include "CRPhaseEcho.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/HUD.h"
static void CRRestoredAbilitiesProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRRestoredAbilitiesProof")))return;
 static int Stage=0,Scene=0,Frame=0,Doses=0;static float At=0,Next=0,Peak=0;static bool Fired=false,Observed=false;
 static TWeakObjectPtr<ACRVehicle> A,B;static TWeakObjectPtr<ACameraActor> View;
 static TWeakObjectPtr<ACRRoadTrap> Road;static TWeakObjectPtr<ACRCombatEffect> Spring;
 static FVector Start,Origin(-3500,-3500,0);static float HP=0;
 const TCHAR* Names[]={TEXT("01-shield"),TEXT("02-rockets"),TEXT("03-oil"),TEXT("04-phase"),TEXT("05-portal"),TEXT("06-spring"),TEXT("07-contact"),TEXT("08-panels")};
 auto* PC=W->GetFirstPlayerController();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;if(!D)return;
 const float Now=W->GetTimeSeconds();FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
 auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_RESTORED_PROOF_FAILED scene=%d %s"),Scene,Why);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);};
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto Camera=[&](FVector Focus,FVector Offset,float Fov=57.f){View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());View->GetCameraComponent()->SetFieldOfView(Fov);PC->SetViewTarget(View.Get());};
 auto Spawn=[&](ECRVehicleKind Kind,FVector Pos){Pos.Z=ACRBowl::HeightAt(Pos)+170;auto* C=W->SpawnActor<ACRVehicle>(Pos,FRotator::ZeroRotator,P);C->Configure(Kind);C->ParkOnGround();return C;};
 auto Use=[&](ECRPickupKind Kind,FVector Aim=FVector::ZeroVector){D->HeldAbility=Kind;D->AbilityReady=0;D->UseAbility(Aim);return D->HeldAbility==ECRPickupKind::None;};
 if(Stage==0&&Now>5)
 {
  FParse::Value(FCommandLine::Get(),TEXT("CRProofStart="),Scene);Scene=FMath::Clamp(Scene,0,7);
  FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./30);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=30;
  if(D->Vehicle)D->ExitVehicle(false);D->SetActorTickEnabled(false);D->SetActorHiddenInGame(true);D->SetActorEnableCollision(false);
  for(TActorIterator<ACRDriver> It(W);It;++It)if(*It!=D){It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);It->SetActorEnableCollision(false);}
  for(TActorIterator<ACRVehicle> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Origin)<7000)It->Destroy();
  for(TActorIterator<ACRPowerup> It(W);It;++It)It->ReadyAt=FLT_MAX;
  if(auto* S=W->GetGameState<ACRGameState>()){S->StartTime=Now-5;S->EndTime=Now+300;S->bOver=S->bLobby=S->bWaitingForHost=false;}
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetConstraintAspectRatio(false);Stage=1;
 }
 if(Stage==1)
 {
  if(D->Vehicle)D->ExitVehicle(true);if(A.IsValid())A->Destroy();if(B.IsValid())B->Destroy();
  for(TActorIterator<ACRRoadTrap> It(W);It;++It)It->Destroy();for(TActorIterator<ACRCombatEffect> It(W);It;++It)It->Destroy();
  Road.Reset();Spring.Reset();Frame=Doses=0;Fired=Observed=false;Peak=0;
  A=Spawn(Scene==1?ECRVehicleKind::Rocket:Scene==4?ECRVehicleKind::Trap:ECRVehicleKind::Muscle,Origin);
  D->SetActorLocation(A->GetActorLocation()+FVector(0,-310,70));if(!D->Enter(A.Get())){Fail(TEXT("enter source vehicle"));return;}
  D->ProtectedUntil=Now+200;
  if(Scene==1){B=Spawn(ECRVehicleKind::Armored,Origin+FVector(1800,0,0));HP=B->Health;Camera(Origin+FVector(750,0,70),FVector(-300,-2500,1450));}
  else if(Scene==2){B=Spawn(ECRVehicleKind::Nitro,Origin+FVector(-1050,0,0));Camera(Origin+FVector(400,0,50),FVector(-650,-2400,1850));}
  else if(Scene==6){B=Spawn(ECRVehicleKind::Trap,Origin+FVector(800,40,0));HP=B->Health;B->SetActorRotation(FRotator(0,155,0),ETeleportType::TeleportPhysics);Camera(Origin+FVector(350,0,70),FVector(-200,-1600,850));}
  else Camera(A->GetActorLocation()+FVector(0,0,50),FVector(650,-1050,650));
  Start=A->GetActorLocation();IFileManager::Get().MakeDirectory(*(Folder/Names[Scene]),true);
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();At=Now;Stage=2;
 }
 if(Stage==2&&Now-At>1.0f)
 {
  bool Ok=true;
  if(Scene==0)Ok=Use(ECRPickupKind::Shield);
  if(Scene==2){Ok=Use(ECRPickupKind::Oil);A->Collision->SetPhysicsLinearVelocity(FVector(850,0,0));A->SetDriveInput(.4,0);}
  if(Scene==3){Ok=Use(ECRPickupKind::PhaseEcho);A->Collision->SetPhysicsLinearVelocity(FVector(1200,0,0));A->SetDriveInput(.5,0);}
  if(Scene==4||Scene==5)
  {
   Ok=Use(Scene==4?ECRPickupKind::Teleport:ECRPickupKind::SpringTrap);
   FVector TrapAt;
   if(Scene==4){for(TActorIterator<ACRRoadTrap> It(W);It;++It)if(It->GetOwner()==D){Road=*It;TrapAt=It->GetActorLocation();}}
   else{for(TActorIterator<ACRCombatEffect> It(W);It;++It)if(It->Kind==ECRPickupKind::SpringTrap){Spring=*It;TrapAt=It->GetActorLocation();}}
   Ok&=Scene==4?Road.IsValid():Spring.IsValid();
   B=Spawn(Scene==4?ECRVehicleKind::Trap:ECRVehicleKind::Muscle,TrapAt+FVector(-900,Scene==4?0:155,0));
   // Move the source away from the demonstration lane after genuine placement.
   A->SetActorLocation(A->GetActorLocation()+FVector(0,3500,0),false,nullptr,ETeleportType::TeleportPhysics);A->ParkOnGround();
   Camera(TrapAt+FVector(0,0,90),FVector(-750,-1550,1000));Start=TrapAt;
  }
  if(!Ok){Fail(TEXT("ability activation/placement"));return;}
  Stage=3;At=Now;Next=Now;
 }
 if(Stage==3)
 {
  const float T=Now-At;
  if(Scene==0)
  {
   if(!Fired&&T>.7f){HP=A->Health;A->Damage(35,A->GetActorLocation()+FVector(180,-90,100));Fired=true;}
   Observed=A->ShieldBubble->IsVisible()&&(!Fired||A->Health==HP);
  }
  if(Scene==1)
  {
   if(!Fired&&T>.5f){if(!Use(ECRPickupKind::Rocket,B->GetActorLocation()+FVector(0,0,70))){Fail(TEXT("rocket launch"));return;}Fired=true;}
   Observed|=B->Health<HP;
  }
  if(Scene==2)
  {
   if(!Fired&&T>.5f){B->bCoasting=true;B->Collision->SetPhysicsLinearVelocity(FVector(1400,0,0));Fired=true;}
   if(T>1.5f)A->SetDriveInput(.4,.08);
   Observed|=B->OilUntil>Now;Camera((A->GetActorLocation()+B->GetActorLocation())*.5+FVector(0,0,30),FVector(-650,-2100,1550));
  }
  if(Scene==3){Observed|=A->IsPhasing();Camera(A->GetActorLocation()+FVector(-230,0,60),FVector(-700,-1300,700));}
  if(Scene==4||Scene==5)
  {
   if(!Fired&&T>.8f){B->bCoasting=true;B->Collision->SetPhysicsLinearVelocity(FVector(Scene==4?1000:1700,0,0));Fired=true;}
   if(Scene==4){Observed|=B->IsTeleporting();if(Observed&&!B->IsTeleporting())Camera(B->GetActorLocation(),FVector(850,-1400,650));}
   else{Peak=FMath::Max(Peak,float(B->GetActorLocation().Z-Start.Z));Observed|=Spring.IsValid()&&Spring->TriggeredAt>=0;Camera(B->GetActorLocation()+FVector(0,0,25),FVector(-500,-1900,800));}
  }
  if(Scene==6)
  {
   if(!Fired&&T>.6f){A->bCoasting=true;A->Collision->SetPhysicsLinearVelocity(FVector(1800,0,0));Fired=true;}
   Observed|=B->Health<HP;Camera((A->GetActorLocation()+B->GetActorLocation())*.5+FVector(0,0,80),FVector(-200,-1600,850));
  }
  if(Scene==7)
  {
   if(Doses<3&&T>.7f+Doses*.7f)
   {
    for(int Slot:{0,2}){const FVector Hit=A->GetActorTransform().TransformPosition(A->PanelHitPoint(Slot));A->DamagePanels(A->MaxHealth()*.19f,Hit);ACRPolishFX::Contact(W,Hit,A->GetActorForwardVector(),FVector::ZeroVector,.55f,0);}
    ++Doses;
   }
   Observed=A->IsPanelDetached(0)&&A->IsPanelDetached(2);
  }
  if(Now>=Next){FScreenshotRequest::RequestScreenshot(Folder/Names[Scene]/FString::Printf(TEXT("frame-%05d.png"),Frame++),false,false);Next=Now+1.f/30-.001f;}
  const float Length=Scene==0?3:Scene==1?3.5f:Scene==4?6:Scene==5?5:5;
  if(T>Length)
  {
   if(!Observed||(Scene==3&&A->IsPhasing())||(Scene==4&&(B->IsTeleporting()||!B->Collision->IsSimulatingPhysics()))||(Scene==5&&Peak<200))
   {Fail(TEXT("gameplay outcome missing"));return;}
   UE_LOG(LogTemp,Display,TEXT("CR_RESTORED_SCENE_OK %s frames=%d peak=%.1f"),Names[Scene],Frame,Peak);
   int Last=8;FParse::Value(FCommandLine::Get(),TEXT("CRProofEnd="),Last);
   if(++Scene<FMath::Min(Last,int(UE_ARRAY_COUNT(Names))))Stage=1;
   else{UE_LOG(LogTemp,Display,TEXT("CR_RESTORED_PROOF_OK last_scene=8"));Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);}
  }
 }
 if(Now>130&&Stage!=99)Fail(TEXT("timeout"));
#endif
}
