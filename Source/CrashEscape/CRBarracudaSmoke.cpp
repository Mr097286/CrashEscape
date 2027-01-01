#include "CRGame.h"
#include "CRCharacters.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformTime.h"
#include "UnrealClient.h"

void ACRController::BarracudaSmokeTick()
{
#if !UE_BUILD_SHIPPING
 static int Stage=0,Previous=0,PreviousCharacter=INDEX_NONE;static double At=0,Started=FPlatformTime::Seconds();
 static FVector Start;static FQuat Wheel;static float Yaw=0;static FString Report;static bool DidRoll=false;
 const double Now=FPlatformTime::Seconds();
 FString Output;FParse::Value(FCommandLine::Get(),TEXT("CRBarracudaOutput="),Output);
 auto Finish=[&](bool OK,const TCHAR* Why){
  if(PreviousCharacter!=INDEX_NONE){
   CRCharacters::SaveSelection(PreviousCharacter);
   GConfig->SetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),Previous,GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);
  }
  Report+=FString::Printf(TEXT("%s stage=%d %s\n"),OK?TEXT("PASS"):TEXT("FAIL"),Stage,Why);
  FFileHelper::SaveStringToFile(Report,*FPaths::Combine(Output,TEXT("barracuda-test.txt")));
  UE_LOG(LogTemp,Display,TEXT("CR_BARRACUDA_%s %s"),OK?TEXT("PASS"):TEXT("FAIL"),Why);FPlatformMisc::RequestExitWithStatus(false,OK?0:1);Stage=99;
 };
 auto Shot=[&](const TCHAR* N){FScreenshotRequest::RequestScreenshot(FPaths::Combine(Output,N),true,false);};
 auto Key=[&](FKey K,EInputEvent E){InputKey(FInputKeyEventArgs::CreateSimulated(K,E,E==IE_Released?0.f:1.f));};
 if(Stage==99)return;
 if(Now-Started>180){Finish(false,TEXT("Timeout"));return;}
 if(Stage==0){
  if(!bMenuMap||!Menu.IsValid()||GetWorld()->GetTimeSeconds()<3)return;
  Previous=SelectedVehicle;PreviousCharacter=SelectedCharacter;
  if(!CRMovingFleet::IsSelectable(int(ECRVehicleKind::Barracuda))){Finish(false,TEXT("Missing roster entry"));return;}
  BeginCharacterSelection(0);ChooseVehicle(int(ECRVehicleKind::Barracuda));SetMenuPage(EMenuPage::Vehicle);Stage=1;At=Now;return;
 }
 if(Stage==1){
  if(!CharacterPreview||!CharacterPreview->VehicleReady()||CharacterPreview->VehicleThumbnailCount()!=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)||Now-At<8)return;
  if(SelectedVehicle!=int(ECRVehicleKind::Barracuda)){Finish(false,TEXT("Menu selection failed"));return;}
  CharacterPreview->RotateVehicle(-35.f-CharacterPreview->VehicleYaw());
  Report+=TEXT("Menu: Barracuda selected, meshes loaded, gallery entry available.\n");Stage=11;At=Now;return;
 }
 // Let scene capture and occlusion history settle after changing turntable angle.
 if(Stage==11&&Now-At>1.0){Shot(TEXT("01-menu.png"));Stage=2;At=Now;return;}
 if(Stage==2&&Now-At>1.0){CharacterPreview->RotateVehicle(145.f-CharacterPreview->VehicleYaw());Stage=21;At=Now;return;}
 if(Stage==21&&Now-At>1.0){Shot(TEXT("01b-menu-rear.png"));Stage=20;At=Now;return;}
 if(Stage==20&&Now-At>1.0){
  ConfirmVehicle();
  if(MenuPage!=EMenuPage::Preparation||PendingPlayMode!=0||SelectedVehicle!=int32(ECRVehicleKind::Barracuda)||ActorHasTag(TEXT("CR_Loading")))
  {Finish(false,TEXT("Vehicle did not open bot preparation"));return;}
  SetMenuPage(EMenuPage::Character);
  Stage=3;At=Now;return;
 }
 if(Stage==3&&Now-At>3){
  DraftCharacterSelection=CRCharacters::MirageSelection;
  ConfirmCharacter();
  if(MenuPage!=EMenuPage::Preparation||PendingPlayMode!=0||SelectedVehicle!=int32(ECRVehicleKind::Barracuda)||
     SelectedCharacter!=CRCharacters::MirageSelection||ActorHasTag(TEXT("CR_Loading")))
  {Finish(false,TEXT("Pilot did not return to bot preparation with the selected car"));return;}
  LaunchPreparedMatch();Stage=4;At=Now;return;
 }
 auto* D=Cast<ACRDriver>(GetPawn());auto* Car=D?D->Vehicle.Get():nullptr;
 if(Stage==4&&!bMenuMap&&Car){
  if(D->ColorIndex!=CRCharacters::MirageSelection||Car->Kind!=ECRVehicleKind::Barracuda||!Car->HasMechanicalModel()||!Car->UsesRigidBody()){Finish(false,TEXT("Selected playable rigid car missing"));return;}
  int Triangles=0;
  const auto* M=CRMovingFleet::Find(Car->Kind);
  if(!M||M->Count!=5){Finish(false,TEXT("Body/four wheel count"));return;}
  for(int i=0;i<5;++i){auto* P=Car->MechanicalParts[i].Get();
   if(!P||!P->GetStaticMesh()||!P->IsVisible()||!P->GetStaticMesh()->GetPathName().Contains(TEXT("/Barracuda/"))){Finish(false,TEXT("Missing or wrong part"));return;}
   Triangles+=P->GetStaticMesh()->GetNumTriangles(0);
   if(i==0&&FMath::Abs(P->GetStaticMesh()->GetBounds().BoxExtent.X*2.f-506.f)>1.f){Finish(false,TEXT("Body size not updated"));return;}
   if(i&&FVector::Dist(P->GetRelativeLocation(),M->Parts[i].Offset)>1.f){Finish(false,TEXT("Wheel offset does not match scaled body"));return;}
   if(i&&FVector::Dist(P->GetStaticMesh()->GetBounds().Origin,FVector::ZeroVector)>1){Finish(false,TEXT("Wheel pivot not centred"));return;}
  }
  if(Triangles>201000||Triangles<190000){Finish(false,TEXT("Mesh budget"));return;}
  Report+=FString::Printf(TEXT("Match: correct selected vehicle; 1 body + 4 independent wheels; triangles=%d; centred pivots; length 506 cm; scaled wheel positions verified; rigid body active.\n"),Triangles);
  ChaseYaw=135;ChasePitch=-17;ChaseZoom=750;bCameraReady=false;Stage=5;At=Now;return;
 }
 if(Stage==5&&Car&&Now-At>2){Shot(TEXT("02-in-game.png"));Start=Car->GetActorLocation();Wheel=Car->MechanicalParts[1]->GetRelativeRotation().Quaternion();Yaw=Car->GetActorRotation().Yaw;Key(EKeys::W,IE_Pressed);Stage=6;At=Now;return;}
 if(Stage==6&&Car){
  DidRoll|=Wheel.AngularDistance(Car->MechanicalParts[1]->GetRelativeRotation().Quaternion())>.1;
  if(Now-At>1.5){
   const float Travel=FVector::Dist2D(Start,Car->GetActorLocation());
   if(Travel<80||!DidRoll){Finish(false,TEXT("Acceleration or wheel rotation failed"));return;}
   Report+=FString::Printf(TEXT("Driving: travel=%.1f cm; wheel rolling detected.\n"),Travel);
   Key(EKeys::D,IE_Pressed);Stage=7;At=Now;return;
  }
 }
 if(Stage==7&&Car&&Now-At>1){
  const float Steer=FMath::Abs(Car->FrontSteerAngle);
  if(Steer<1){Finish(false,TEXT("Front steering failed"));return;}
  Report+=FString::Printf(TEXT("Steering: front angle=%.2f deg; yaw change=%.2f deg.\n"),Steer,FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw,Car->GetActorRotation().Yaw)));
  Shot(TEXT("03-driving.png"));Key(EKeys::W,IE_Released);Key(EKeys::D,IE_Released);Stage=8;At=Now;return;
 }
 if(Stage==8&&Now-At>1)Finish(true,TEXT("Menu selection, match spawn, geometry budget, acceleration, rolling and steering"));
#endif
}
