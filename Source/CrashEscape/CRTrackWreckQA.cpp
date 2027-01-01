#include "CRGame.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Misc/App.h"
#include "EngineUtils.h"
#include "CRPickups.h"
void CRTrackWreckQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRTrackWreckQA")))return;
 auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());auto* S=W->GetGameState<ACRGameState>();if(!D||!S)return;
 static int Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> C;static TWeakObjectPtr<ACameraActor> Camera;const float Now=W->GetTimeSeconds();
 if(!Stage&&Now>9){PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(true);S->EndTime=Now+1000;if(D->Vehicle)D->ExitVehicle(false);FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;C=W->SpawnActor<ACRVehicle>(FVector(-2100,-700,110),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Ram);C->ParkOnGround();D->SetActorLocation(C->GetActorLocation()+FVector(0,-300,70));check(D->Enter(C.Get()));Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(43);PC->SetViewTarget(Camera.Get());const FVector Aim=C->GetActorLocation()+FVector(0,0,60),Off(580,950,390);Camera->SetActorLocationAndRotation(Aim+Off,(-Off).Rotation());Stage=1;At=Now;}
 if(!C.IsValid())return;
 if(FParse::Param(FCommandLine::Get(),TEXT("CRTrackFilm"))){
  static int Frame=0;FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./30);
  C->bCoasting=true;C->SetDriveInput(0,0);auto V=C->GetVelocity();V.X=Frame<120?140:Frame<150?0:Frame<270?-140:0;C->Collision->SetPhysicsLinearVelocity(V);
  const FVector Aim=C->GetActorLocation()+FVector(-30,0,45),Off(420,940,270);Camera->SetActorLocationAndRotation(Aim+Off,(-Off).Rotation());
  if(Frame<300)FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("TestReports/TrackPolish-2026-10-29/film"),FString::Printf(TEXT("frame-%04d.png"),Frame)),false,false);
  if(++Frame>301)FPlatformMisc::RequestExitWithStatus(false,0);
  return;
 }
 if(Stage<=5){C->bCoasting=true;C->SetDriveInput(0,0);auto V=C->GetVelocity();V.X=Stage<4?160:-160;C->Collision->SetPhysicsLinearVelocity(V);const FVector Aim=C->GetActorLocation()+FVector(0,0,60),Off(580,950,390);Camera->SetActorLocationAndRotation(Aim+Off,(-Off).Rotation());}
 if(Stage<=5&&Now-At>Stage*.8f){UE_LOG(LogTemp,Display,TEXT("TRACK_PHASE stage=%d left=%.3f right=%.3f mat=%s"),Stage,C->TrackPhase[0],C->TrackPhase[1],*C->MechanicalParts[1]->GetMaterial(0)->GetPathName());FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("TestReports/FlightTracks-2026-10-29"),FString::Printf(TEXT("track-%d.png"),Stage)),false,false);++Stage;}
 if(Stage==6&&Now-At>5){C->Damage(10000);Stage=7;}
 if(Stage==7&&Now-At>7.5){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("TestReports/FlightTracks-2026-10-29/wreck.png")),false,false);Stage=8;}
 if(Stage==8&&Now-At>8){UE_LOG(LogTemp,Display,TEXT("CR_TRACK_WRECK_QA_OK dead=%d"),D->bDead);FPlatformMisc::RequestExitWithStatus(false,D->bDead?0:1);Stage=9;}
#endif
}
