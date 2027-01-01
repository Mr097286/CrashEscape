#include "CRPassBomb.h"
#include "CRMysteryPickupQA.h"
#include "CRConceptRoute.h"
#include "CRRunoverFX.h"
#include "Components/InstancedStaticMeshComponent.h"
static void CRPolishProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRPolishProof")))return;
 static int Stage=0,Scene=0,Frame=0,First=0,Last=16;static float At=0,Next=0,Deadline=0;static bool Fired=false,Observed=false;
 static TWeakObjectPtr<ACRVehicle> A,B;static TWeakObjectPtr<ACRDriver> Rider;static TWeakObjectPtr<ACameraActor> View;static TWeakObjectPtr<ACRPassBomb> Bomb;static TWeakObjectPtr<ACRConceptRoute> Route;static TArray<TWeakObjectPtr<ACRPowerup>> Orbs;static FVector Focus,Hit;
 const FVector Origin(-3500,-3500,0);auto* PC=W->GetFirstPlayerController();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;if(!D)return;
 const float Now=W->GetTimeSeconds();FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);const FString Name=FString::Printf(TEXT("scene-%02d"),Scene);
 auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_POLISH_PROOF_FAILED scene=%d %s"),Scene,Why);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);};
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto Camera=[&](FVector Target,FVector Offset,float Fov=52.f){View->SetActorLocationAndRotation(Target+Offset,(-Offset).Rotation());View->GetCameraComponent()->SetFieldOfView(Fov);PC->SetViewTarget(View.Get());};
 auto Spawn=[&](ECRVehicleKind Kind,FVector Pos){Pos.Z=ACRBowl::HeightAt(Pos)+170;auto* C=W->SpawnActor<ACRVehicle>(Pos,FRotator::ZeroRotator,P);C->Configure(Kind);C->ParkOnGround();return C;};
 if(Stage==0&&Now>5)
 {
  FParse::Value(FCommandLine::Get(),TEXT("CRProofStart="),Scene);Scene=FMath::Clamp(Scene,0,16);First=Scene;
  FParse::Value(FCommandLine::Get(),TEXT("CRProofEnd="),Last);Last=FMath::Clamp(Last,Scene,16);
  FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./30);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=30;
  if(D->Vehicle)D->ExitVehicle(false);
  for(TActorIterator<ACRDriver> It(W);It;++It){It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);It->SetActorEnableCollision(false);}
  for(TActorIterator<ACRVehicle> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Origin)<7000)It->Destroy();
  for(TActorIterator<ACRPowerup> It(W);It;++It){It->ReadyAt=FLT_MAX;It->SetActorHiddenInGame(true);}
  if(auto* S=W->GetGameState<ACRGameState>()){S->StartTime=Now-5;S->EndTime=Now+600;S->bOver=S->bLobby=S->bWaitingForHost=false;}
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetConstraintAspectRatio(false);Stage=1;
 }
 if(Stage==1)
 {
  if(Bomb.IsValid())Bomb->Destroy();if(D->Vehicle)D->ExitVehicle(true);if(Rider.IsValid())Rider->Destroy();if(A.IsValid())A->Destroy();if(B.IsValid())B->Destroy();
  for(TActorIterator<ACRPanelDebris> It(W);It;++It)It->Destroy();
  for(auto O:Orbs)if(O.IsValid())O->Destroy();Orbs.Reset();Frame=0;Fired=Observed=false;Focus=Origin;
  for(TActorIterator<ACRCombatEffect> It(W);It;++It)It->Destroy();
  if(Scene<12||Scene==15)
  {
   A=Spawn(Scene<11?CRMovingFleet::IntegratedModels[Scene].Kind:Scene==11?ECRVehicleKind::Muscle:ECRVehicleKind::Rocket,Origin);
   D->SetActorLocation(A->GetActorLocation()+FVector(0,-310,70));if(!D->Enter(A.Get())){Fail(TEXT("enter"));return;}
   D->ProtectedUntil=Now+200;Camera(A->GetActorLocation()+FVector(0,0,45),FVector(680,-950,430));
   if(Scene==11)
   {
    B=Spawn(ECRVehicleKind::Rocket,Origin+FVector(950,0,0));Rider=W->SpawnActor<ACRDriver>(B->GetActorLocation()+FVector(0,-310,70),FRotator::ZeroRotator,P);Rider->SetActorTickEnabled(false);if(!Rider->Enter(B.Get())){Fail(TEXT("rival enter"));return;}
    Camera((A->GetActorLocation()+B->GetActorLocation())*.5,FVector(300,-1900,1050));
   }
  }
  if(Scene==12)
  {
   int Index=0;for(auto Kind:{ECRPickupKind::Shield,ECRPickupKind::Oil,ECRPickupKind::Ram})
   {
    auto* O=W->SpawnActor<ACRPowerup>(Origin+FVector(0,(Index++-1)*200,210),FRotator::ZeroRotator,P);O->Kind=Kind;O->ReadyAt=0;O->RefreshPickup();O->Label->SetHiddenInGame(true);Orbs.Add(O);
   }
   Camera(Origin+FVector(0,0,205),FVector(730,-170,240),46);
  }
  if(Scene==13)
  {
   for(TActorIterator<ACRConceptRoute> It(W);It;++It)if(It->Zone==6){Route=*It;break;}
   if(!Route.IsValid()){Fail(TEXT("dirt route missing"));return;}
   const float Distance=Route->RouteLength()*.54f;const FVector F=Route->RouteDirection(Distance);
   Focus=Route->RoutePoint(Distance)+FVector(-F.Y,F.X,0)*-100+FVector(0,0,52);Camera(Focus,FVector(-650,-1250,1100));
  }
  if(Scene==14)
  {
   Route.Reset();int Index=INDEX_NONE;
   for(TActorIterator<ACRConceptRoute> It(W);It&&!Route.IsValid();++It)if(It->bSupports&&!It->bDirt)for(int I=0;I<It->Piers->GetInstanceCount();++I)
   {FTransform T;It->Piers->GetInstanceTransform(I,T);if(T.GetScale3D().Z>5){Route=*It;Index=I;Hit=It->GetActorTransform().TransformPosition(T.GetLocation());break;}}
   if(!Route.IsValid()){Fail(TEXT("bridge pillar missing"));return;}
   Focus=Hit+FVector(0,0,270);Camera(Focus,FVector(-1500,-2100,1600));A=Spawn(ECRVehicleKind::Ram,Hit+FVector(-450,0,0));
  }
  if(Scene==16)
  {
   FVector Pos=Origin;Pos.Z=ACRBowl::HeightAt(Pos)+2;for(int I=0;I<3;++I)ACRRunoverFX::Spawn(W,Pos+FVector(0,(I-1)*260,0),FVector(1100,0,0),nullptr,nullptr,8+I);
   Camera(Pos+FVector(70,0,0),FVector(-400,-850,1100));
  }
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();IFileManager::Get().MakeDirectory(*(Folder/Name),true);At=Now;Stage=2;
 }
 if(Stage==2&&Now-At>1)
 {
  At=Now;Next=Now;Stage=3;
  if(Scene<11){A->Collision->SetPhysicsLinearVelocity(FVector(650,0,0));A->SetDriveInput(.35f,.35f);}
  if(Scene==11){D->HeldAbility=ECRPickupKind::PassBomb;D->AbilityReady=D->SharedAbilityReady=0;CRSeedMysteryForQA(ECRPickupKind::PassBomb);D->UseAbilitySlot(0,FVector::ZeroVector);Bomb=ACRPassBomb::ForCar(A.Get());if(!Bomb.IsValid()){Fail(TEXT("mystery ignition"));return;}Deadline=Bomb->ExpiresAt;}
  if(Scene==15){D->HeldAbility=ECRPickupKind::Smoke;D->AbilityReady=D->SharedAbilityReady=0;D->UseAbility(Origin);}
 }
 if(Stage==3)
 {
  const float T=Now-At;
  if(Scene<11)
  {
   Camera(A->GetActorLocation()+FVector(0,0,40),FVector(650,-900,320));
   if(!Fired&&T>2)
   {
    A->SetDriveInput(0,0);A->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);A->Collision->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    const auto& M=CRMovingFleet::IntegratedModels[Scene];for(int I=0;I<M.Count;++I)if(M.Parts[I].Type==2){A->DetachedMechanical|=1u<<I;A->BreakMechanicalParts(1u<<I,FVector(90,-150,80));A->RefreshMechanicalParts();break;}
    for(int N=0;N<3;++N)for(int Slot:{0,2})A->DamagePanels(A->MaxHealth()*.19f,A->GetActorTransform().TransformPosition(A->PanelHitPoint(Slot)));Fired=true;
   }
   Observed=A->HasMechanicalModel()&&!A->GetActorLocation().ContainsNaN();
  }
  if(Scene==11)
  {
   if(!Fired&&T>1.2){A->SetDriveInput(.5,0);A->Collision->SetPhysicsLinearVelocity(FVector(1100,0,0));Fired=true;}
   if(Bomb.IsValid()&&Bomb->Carrier==B)
   {if(Bomb->ExpiresAt!=Deadline){Fail(TEXT("bomb deadline changed"));return;}Observed=true;A->SetDriveInput(0,0);Camera(B->GetActorLocation()+FVector(0,0,95),FVector(850,-1250,650));}
   if(Observed&&B->Health<=0)Camera(B->GetActorLocation(),FVector(1100,-1600,950));
  }
  if(Scene==12)Observed=Orbs.Num()==3;
  if(Scene==13){Camera(Focus,FVector(-650+T*60,-1250,1100-T*70));Observed=true;}
  if(Scene==14&&!Fired&&T>1.4){Observed=Route->BreakRail(Hit,2800,A.Get());Fired=true;}
  if(Scene==15){Camera(A->GetActorLocation()+FVector(-200,0,100),FVector(2000,-2800,1400));for(TActorIterator<ACRCombatEffect> It(W);It;++It)Observed|=It->Kind==ECRPickupKind::Smoke;}
  if(Scene==16)Observed=true;
  if(Now>=Next){FScreenshotRequest::RequestScreenshot(Folder/Name/FString::Printf(TEXT("frame-%05d.png"),Frame++),false,false);Next=Now+1.f/30-.001f;}
  const float Length=Scene==11?14.f:Scene==15?5.f:Scene==12||Scene==16?3.f:4.f;
  if(T>Length)
  {
   if(!Observed||(Scene==11&&B->Health>0)){Fail(TEXT("expected outcome missing"));return;}
   UE_LOG(LogTemp,Display,TEXT("CR_POLISH_SCENE_OK scene=%d frames=%d"),Scene,Frame);
   if(++Scene<=Last)Stage=1;else{Stage=99;UE_LOG(LogTemp,Display,TEXT("CR_POLISH_PROOF_OK first=%d last=%d"),First,Last);FPlatformMisc::RequestExitWithStatus(false,0);}
  }
 }
 if(Now>200&&Stage!=99)Fail(TEXT("timeout"));
#endif
}
