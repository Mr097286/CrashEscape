#include "CRCharacters.h"
#include "CRMovement.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "AIController.h"
static void CRCharactersProof(UWorld* W)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRCharactersProof")))return;
 static int Stage=0,Index=0,Frame=0;static float At=0,NextFrame=0;static TArray<TWeakObjectPtr<ACRDriver>> People;static TWeakObjectPtr<ACameraActor> Cam;
 const float Now=W->GetTimeSeconds();auto* PC=W->GetFirstPlayerController();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;if(!D)return;
 FString Folder;FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
 auto Shot=[&](FString Name){FScreenshotRequest::RequestScreenshot(Folder/Name,false,false);};
 auto Camera=[&](FVector Target,FVector Offset,float Fov){Cam->SetActorLocationAndRotation(Target+Offset,(-Offset).Rotation());Cam->GetCameraComponent()->SetFieldOfView(Fov);PC->SetViewTarget(Cam.Get());};
 auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_CHARACTERS_PROOF_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
 if(Stage==0&&Now>4)
 {
  IFileManager::Get().MakeDirectory(*(Folder/TEXT("Frames")),true);
  if(D->Vehicle)D->ExitVehicle(false);D->SetActorHiddenInGame(true);D->SetActorEnableCollision(false);D->SetActorTickEnabled(false);
  for(TActorIterator<ACRDriver> It(W);It;++It)if(*It!=D){It->SetActorTickEnabled(false);It->SetActorEnableCollision(false);It->SetActorHiddenInGame(true);}
  const FVector Origin(-2300,-3000,0);
  for(TActorIterator<ACRVehicle> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Origin)<4200)It->Destroy();
  for(TActorIterator<ACRPowerup> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),Origin)<4200)It->SetActorHiddenInGame(true);
  if(auto* S=W->GetGameState<ACRGameState>()){S->EndTime=10000;S->bOver=S->bLobby=S->bWaitingForHost=false;}
  if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
  FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;Cam=W->SpawnActor<ACameraActor>();Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
  for(int I=0;I<9;++I){FVector Pos=Origin+FVector(0,(I-4)*210,0);Pos.Z=ACRBowl::HeightAt(Pos)+94;auto* A=W->SpawnActor<ACRDriver>(Pos,FRotator::ZeroRotator,P);A->ColorIndex=CRCharacters::ModelSelection(I);A->Refresh();A->ProtectedUntil=10000;auto* Controller=W->SpawnActor<AAIController>();Controller->Possess(A);A->GetCharacterMovement()->bRunPhysicsWithNoController=true;A->GetMesh()->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;if(!A->GetMesh()->GetSkeletalMeshAsset()){Fail(TEXT("missing mesh"));return;}People.Add(A);}
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();Camera(Origin+FVector(0,0,100),FVector(1900,0,650),65);Stage=1;At=Now;
 }
 if(Stage==1&&Now-At>3){Shot(TEXT("00-all-characters.png"));Stage=2;At=Now;}
 if(Stage==2&&Now-At>.3){Camera(People[Index]->GetActorLocation()+FVector(0,0,5),FVector(460,-175,65),38);Stage=3;At=Now;}
 if(Stage==3&&Now-At>1.2){Shot(FString::Printf(TEXT("character-%02d.png"),Index));Stage=4;At=Now;}
 if(Stage==4&&Now-At>.3){if(++Index<9){Stage=2;At=Now;}else{Stage=5;At=Now;}}
 if(Stage==5||Stage==6)
 {
  FVector Mid=FVector::ZeroVector;
  for(auto A:People){if(!A.IsValid()){Fail(TEXT("lost actor"));return;}auto* M=CastChecked<UCRMovement>(A->GetCharacterMovement());M->bWantsSprint=Stage==6;A->AddMovementInput(FVector::ForwardVector,1);Mid+=A->GetActorLocation()/9;}
  Camera(Mid+FVector(0,0,20),FVector(1800,-500,700),65);
  if(Now>=NextFrame){Shot(FString::Printf(TEXT("Frames/frame-%05d.png"),Frame));UE_LOG(LogTemp,Display,TEXT("CR_CHARACTER_FRAME %d %.6f %s"),Frame++,Now,Stage==5?TEXT("run"):TEXT("sprint"));NextFrame=Now+.10f;}
  if(Now-At>2.6f){++Stage;At=Now;}
 }
 if(Stage==7&&Now-At>.4){UE_LOG(LogTemp,Display,TEXT("CR_CHARACTERS_PROOF_OK models=9 frames=%d"),Frame);FPlatformMisc::RequestExitWithStatus(false,0);Stage=8;}
#endif
}
