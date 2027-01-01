// Runtime-only evidence capture. Never changes the saved level.
#include "CRCombatAbilities.h"
#include "CREMPWave.h"
#include "CRConceptRoute.h"
#include "CRPanelDebris.h"
static void CRSelectedProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRSelectedProof")))return;
 static int Stage=0,Index=0,Frame=0;static float At=0;static TWeakObjectPtr<ACameraActor> View;
 static TWeakObjectPtr<ACRVehicle> A,B;static TArray<TWeakObjectPtr<ACRPowerup>> Orbs;
 static TArray<FVector> Eyes,Targets;static TArray<FString> Names;
 const float Now=W->GetTimeSeconds();auto* PC=W->GetFirstPlayerController();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;if(!D)return;
 FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
 const FVector Origin(-3400,-3400,0);FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto Shot=[&](FString Name){FScreenshotRequest::RequestScreenshot(Folder/Name,false,false);};
 auto Camera=[&](FVector Target,FVector Offset,float Fov){View->SetActorLocationAndRotation(Target+Offset,(-Offset).Rotation());View->GetCameraComponent()->SetFieldOfView(Fov);PC->SetViewTarget(View.Get());};
 auto Spawn=[&](ECRVehicleKind Kind,FVector Point){Point.Z=ACRBowl::HeightAt(Point)+150;auto* C=W->SpawnActor<ACRVehicle>(Point,FRotator::ZeroRotator,P);C->Configure(Kind);C->ParkOnGround();return C;};
 if(Stage==0&&Now>5)
 {
  IFileManager::Get().MakeDirectory(*(Folder/TEXT("Frames")),true);
  if(D->Vehicle)D->ExitVehicle(false);D->SetActorHiddenInGame(true);D->SetActorEnableCollision(false);D->SetActorTickEnabled(false);
  for(TActorIterator<ACRDriver> It(W);It;++It)if(*It!=D){It->SetActorTickEnabled(false);It->SetActorEnableCollision(false);It->SetActorHiddenInGame(true);}
  if(auto* S=W->GetGameState<ACRGameState>()){S->EndTime=10000;S->bOver=S->bLobby=S->bWaitingForHost=false;}
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetConstraintAspectRatio(false);
  auto Add=[&](FString Name,FVector Target,FVector Offset){Names.Add(Name);Targets.Add(Target);Eyes.Add(Offset);};
  Add(TEXT("01-map-overview.png"),FVector(0,-1000,0),FVector(9000,-27000,30000));
  for(TActorIterator<ACRConceptRoute> It(W);It;++It)
  {
   if(It->Zone==6)
   {
    Add(TEXT("02-dirt-route.png"),It->RoutePoint(It->RouteLength()*.55),FVector(4000,-7000,6500));
    Add(TEXT("03-puddle-close.png"),It->RoutePoint(It->RouteLength()*.54),FVector(1900,-2400,1500));
   }
   if(It->Zone==7)Add(TEXT("04-dangerous-corner.png"),It->RoutePoint(It->RouteLength()*.12),FVector(-2800,-3800,3200));
  }
  Camera(Targets[0],Eyes[0],65);Stage=1;At=Now;
 }
 if(Stage==1&&Now-At>3)
 {
  Shot(Names[Index]);At=Now;Stage=2;
 }
 if(Stage==2&&Now-At>.3)
 {
  if(++Index<Names.Num()){Camera(Targets[Index],Eyes[Index],65);Stage=1;At=Now;}
  else
  {
   for(TActorIterator<ACRVehicle> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Origin)<4000)It->Destroy();
   for(TActorIterator<ACRPowerup> It(W);It;++It)It->ReadyAt=FLT_MAX;
   ECRPickupKind K[]={ECRPickupKind::Shield,ECRPickupKind::EMP,ECRPickupKind::Shockwave,ECRPickupKind::Oil,ECRPickupKind::Ram};
   for(int I=0;I<5;++I){auto* Orb=W->SpawnActor<ACRPowerup>(Origin+FVector((I-2)*185,0,260),FRotator::ZeroRotator,P);Orb->Kind=K[I];Orb->RefreshPickup();Orbs.Add(Orb);}
   Camera(Origin+FVector(0,0,260),FVector(0,-1400,240),43);
   if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();Stage=3;At=Now;
  }
 }
 if(Stage==3&&Now-At>1&&Now-At<4)
 {
  Shot(FString::Printf(TEXT("Frames/frame-%05d.png"),Frame++));UE_LOG(LogTemp,Display,TEXT("CR_SELECTED_FRAME %d %.6f spheres"),Frame-1,Now);
 }
 if(Stage==3&&Now-At>=4){Shot(TEXT("05-spheres.png"));Stage=4;At=Now;}
 if(Stage==4&&Now-At>.3)
 {
  for(auto Orb:Orbs)if(Orb.IsValid())Orb->Destroy();
  A=Spawn(ECRVehicleKind::Muscle,Origin);B=Spawn(ECRVehicleKind::Armored,Origin+FVector(500,520,0));
  D->SetActorLocation(A->GetActorLocation()+FVector(0,-250,50));D->Enter(A.Get());
  Camera(Origin+FVector(0,0,60),FVector(-500,-2000,1650),62);
  Stage=5;At=Now;
 }
 if(Stage==5&&Now-At>2){check(ACREMPWave::Activate(D));Stage=6;At=Now;}
 if(Stage==6||Stage==8)
 {
  Shot(FString::Printf(TEXT("Frames/frame-%05d.png"),Frame++));UE_LOG(LogTemp,Display,TEXT("CR_SELECTED_FRAME %d %.6f %s"),Frame-1,Now,Stage==6?TEXT("emp"):TEXT("gravity"));
 }
 if(Stage==6&&Now-At>2){Stage=7;At=Now;}
 if(Stage==7&&Now-At>.4){check(CRCombat::Activate(D,ECRPickupKind::Shockwave));Stage=8;At=Now;}
 if(Stage==8&&Now-At>3){D->ExitVehicle(false);A->Destroy();B->Destroy();Stage=9;Index=0;At=Now;}
 if(Stage==9)
 {
  const auto& M=CRMovingFleet::IntegratedModels[Index];A=Spawn(M.Kind,Origin);A->Collision->SetSimulatePhysics(false);
  Camera(A->GetActorLocation()+FVector(0,0,50),FVector(650,-850,420),45);Stage=10;At=Now;
 }
 if(Stage==10&&Now-At>1){Shot(FString::Printf(TEXT("vehicle-%02d-intact.png"),int(A->Kind)));Stage=11;At=Now;}
 if(Stage==11&&Now-At>.3)
 {
  const auto& M=CRMovingFleet::IntegratedModels[Index];uint32 Mask=0;
  for(int I=0;I<M.Count;++I)if(M.Parts[I].Type==2)Mask|=1u<<I;
  A->BreakMechanicalParts(Mask,FVector::ZeroVector);Stage=12;At=Now;
 }
 if(Stage==12&&Now-At>1.0){Shot(FString::Printf(TEXT("vehicle-%02d-detached.png"),int(A->Kind)));Stage=13;At=Now;}
 if(Stage==13&&Now-At>.3)
 {
  for(TActorIterator<ACRPanelDebris> It(W);It;++It)if(It->GetOwner()==A.Get())It->Destroy();A->Destroy();
  if(++Index<UE_ARRAY_COUNT(CRMovingFleet::IntegratedModels))Stage=9;
  else{UE_LOG(LogTemp,Display,TEXT("CR_SELECTED_PROOF_OK frames=%d"),Frame);FPlatformMisc::RequestExitWithStatus(false,0);Stage=14;}
 }
#endif
}
