#include "CRVehicleSize.h"
#include "CRVehicleVisualPolicy.h"
#include "CRGroundDamage.h"
#include "CRRocketScar.h"
#include "CRWindingTrack.h"
#include "CRBowl.h"
#include "CRConceptRoute.h"
#include "CRPanelDebris.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CRGame.h"
#include "CRCharacters.h"
#include "CRMovingFleetData.h"
#include "CRFleetPanelData.h"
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

void ACRController::VectorSmokeTick()
{
#if !UE_BUILD_SHIPPING
 int Target=15;FParse::Value(FCommandLine::Get(),TEXT("CRSizeCar="),Target);
 const float ExpectedScale=CRVehicleSize::Scale(Target);
 static int Stage=0,Previous=0,PreviousCharacter=INDEX_NONE;static double At=0,Started=FPlatformTime::Seconds();
 static FVector Start,DentPoint;static TWeakObjectPtr<ACameraActor> DentCamera;static FQuat Wheel;static float Yaw=0;static FString Report;static bool DidRoll=false;
 static TWeakObjectPtr<ACRConceptRoute> ProofBridge;
 const double Now=FPlatformTime::Seconds();
 FString Output;FParse::Value(FCommandLine::Get(),TEXT("CRVectorOutput="),Output);
 auto Finish=[&](bool OK,const TCHAR* Why){
  if(PreviousCharacter!=INDEX_NONE){
   CRCharacters::SaveSelection(PreviousCharacter);
   GConfig->SetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),Previous,GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);
  }
  Report+=FString::Printf(TEXT("%s stage=%d %s\n"),OK?TEXT("PASS"):TEXT("FAIL"),Stage,Why);
  FFileHelper::SaveStringToFile(Report,*FPaths::Combine(Output,TEXT("vector-test.txt")));
  UE_LOG(LogTemp,Display,TEXT("CR_VECTOR_%s %s"),OK?TEXT("PASS"):TEXT("FAIL"),Why);FPlatformMisc::RequestExitWithStatus(false,OK?0:1);Stage=99;
 };
 auto Shot=[&](const TCHAR* N){FScreenshotRequest::RequestScreenshot(FPaths::Combine(Output,N),true,false);};
 auto Key=[&](FKey K,EInputEvent E){InputKey(FInputKeyEventArgs::CreateSimulated(K,E,E==IE_Released?0.f:1.f));};
 if(Stage==99)return;
 if(Now-Started>180){Finish(false,TEXT("Timeout"));return;}
 if(Stage==0){
  if(!bMenuMap||!Menu.IsValid()||GetWorld()->GetTimeSeconds()<3)return;
  Previous=SelectedVehicle;PreviousCharacter=SelectedCharacter;
  if(Target==int32(ECRVehicleKind::Hornet)&&CRMovingFleet::IsSelectable(int32(ECRVehicleKind::Tricycle))){Finish(false,TEXT("Retired tricycle in menu"));return;}
  if(!CRMovingFleet::IsSelectable(Target)){Finish(false,TEXT("Missing roster entry"));return;}
  BeginCharacterSelection(0);ChooseVehicle(Target);SetMenuPage(EMenuPage::Vehicle);Stage=1;At=Now;return;
 }
 if(Stage==1){
  if(!CharacterPreview||!CharacterPreview->VehicleReady()||CharacterPreview->VehicleThumbnailCount()!=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)||Now-At<8)return;
  if(SelectedVehicle!=Target){Finish(false,TEXT("Menu selection failed"));return;}
  CharacterPreview->RotateVehicle(-35.f-CharacterPreview->VehicleYaw());
  Report+=FString::Printf(TEXT("Menu: vehicle %d selected, meshes loaded, gallery entry available.\n"),Target);Stage=11;At=Now;return;
 }
 // Let scene capture and occlusion history settle after changing turntable angle.
 if(Stage==11&&Now-At>1.0){Shot(TEXT("01-menu.png"));Stage=2;At=Now;return;}
 if(Stage==2&&Now-At>1.0){CharacterPreview->RotateVehicle(145.f-CharacterPreview->VehicleYaw());Stage=21;At=Now;return;}
 if(Stage==21&&Now-At>1.0){Shot(TEXT("01b-menu-rear.png"));Stage=20;At=Now;return;}
 if(Stage==20&&Now-At>1.0){
  ConfirmVehicle();
  if(MenuPage!=EMenuPage::Preparation||PendingPlayMode!=0||SelectedVehicle!=Target||ActorHasTag(TEXT("CR_Loading")))
  {Finish(false,TEXT("Vehicle did not open bot preparation"));return;}
  SetMenuPage(EMenuPage::Character);
  Stage=3;At=Now;return;
 }
 if(Stage==3&&Now-At>3){
  DraftCharacterSelection=CRCharacters::MirageSelection;
  ConfirmCharacter();
  if(MenuPage!=EMenuPage::Preparation||PendingPlayMode!=0||SelectedVehicle!=Target||
     SelectedCharacter!=CRCharacters::MirageSelection||ActorHasTag(TEXT("CR_Loading")))
  {Finish(false,TEXT("Pilot did not return to bot preparation with the selected car"));return;}
  LaunchPreparedMatch();Stage=4;At=Now;return;
 }
 auto* D=Cast<ACRDriver>(GetPawn());auto* Car=D?D->Vehicle.Get():nullptr;
 if(Stage==4&&!bMenuMap&&Car){
  if(D->ColorIndex!=CRCharacters::MirageSelection||int(Car->Kind)!=Target||!Car->HasMechanicalModel()||!Car->UsesRigidBody()){Finish(false,TEXT("Selected playable rigid car missing"));return;}
  if(Target==int32(ECRVehicleKind::Hornet))for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)if(It->Kind==ECRVehicleKind::Tricycle){Finish(false,TEXT("Retired tricycle on arena"));return;}
  int Triangles=0;
  const bool NewTripo=Car->Kind==ECRVehicleKind::BlackOrangeMuscle||Car->Kind==ECRVehicleKind::BlackOrangeMuscle43;
  const bool Mirage=Car->Kind==ECRVehicleKind::MirageCar;
  const auto* M=CRMovingFleet::Find(Car->Kind);
  if(!M||M->Count!=5){Finish(false,TEXT("Body/four wheel count"));return;}
  for(int i=0;i<5;++i){auto* P=Car->MechanicalParts[i].Get();
   if(!P||!P->GetStaticMesh()||P->GetStaticMesh()->GetPathName()!=M->Parts[i].Path){Finish(false,TEXT("Missing or wrong part"));return;}
   if(!CRVehicleVisualPolicy::ShowPart(Car->Kind,M->Parts[i].Type)){
    if(P->IsVisible()||Car->IsMechanicalWheelMissing(i-1)){Finish(false,TEXT("Body-only wheel visibility or retained mounts failed"));return;}
    Report+=FString::Printf(TEXT("Wheel %d: original mesh retained as hidden replacement mount; damage state intact.\n"),i);
   }
   else if(!P->IsVisible()){
    const auto* Panels=CRFleetPanels::Find(Car->Kind);
    if(i!=0||!Car->PanelDamageEnabled()||!Panels){Finish(false,TEXT("Unexpected hidden part"));return;}
    int VisiblePanels=0;
    for(int j=0;j<8;++j)if(Panels->Parts[j].Path){
     auto* Panel=Car->FleetPanels[j].Get();
     if(!Panel||!Panel->IsVisible()||!Panel->GetStaticMesh()||Panel->GetStaticMesh()->GetPathName()!=Panels->Parts[j].Path||!Panel->GetComponentScale().Equals(FVector(ExpectedScale),.001f)){Finish(false,TEXT("Body panel missing or incorrectly scaled"));return;}
     ++VisiblePanels;
    }
    Report+=FString::Printf(TEXT("Body uses %d visible damage panels; all panel assets and scales verified.\n"),VisiblePanels);
   }
   Triangles+=P->GetStaticMesh()->GetNumTriangles(0);
   if(i==0){
    const double Length=P->GetStaticMesh()->GetBounds().BoxExtent.X*2;
    const double Expected=(NewTripo||Mirage)?M->Extent.X*2:((Target==15||Target==int32(ECRVehicleKind::Hornet)||Target==int32(ECRVehicleKind::Ricochet)||Target==int32(ECRVehicleKind::Klyk)||Target==int32(ECRVehicleKind::Bizon)||Target==int32(ECRVehicleKind::Kometa)||Target==int32(ECRVehicleKind::Poloz)||Target==int32(ECRVehicleKind::Baklan))?460.f:Target==int32(ECRVehicleKind::Virazh)?455.f:Target==14?506.f:440.f);
    if(FMath::Abs(Length-Expected)>1.){Finish(false,TEXT("Body size not updated"));return;}
   }
   if(i&&FVector::Dist(P->GetRelativeLocation(),M->Parts[i].Offset)>1.f){Finish(false,TEXT("Wheel offset does not match scaled body"));return;}
   if(i){
    const FVector Centre=P->GetStaticMesh()->GetBounds().Origin;
    Report+=FString::Printf(TEXT("Wheel %d local bounds centre: %s\n"),i,*Centre.ToString());
    // Preserve the authored wheel asset and axle rather than recentering it
    // on asymmetric tread bounds during a uniform size change. Vector and
    // Barracuda were authored with centred bounds; the older MuscleCar was not.
    if(Target!=13&&FVector2D(Centre.X,Centre.Z).Size()>(NewTripo?4:1)){Finish(false,TEXT("Wheel pivot not on rotation axis"));return;}
   }
  }
  if(NewTripo&&(Triangles<=0||Triangles>135000)){Finish(false,TEXT("Tripo mid-poly mesh budget"));return;}
  if((Target==15||Target==int32(ECRVehicleKind::Hornet)||Target==int32(ECRVehicleKind::Ricochet)||Target==int32(ECRVehicleKind::Klyk)||Target==int32(ECRVehicleKind::Bizon)||Target==int32(ECRVehicleKind::Kometa)||Target==int32(ECRVehicleKind::Virazh)||Target==int32(ECRVehicleKind::Forsazh)||Target==int32(ECRVehicleKind::Tesak)||Target==int32(ECRVehicleKind::Poloz)||Target==int32(ECRVehicleKind::Baklan))&&(Triangles>201000||Triangles<190000)){Finish(false,TEXT("Mesh budget"));return;}
  if(!Car->GetActorScale3D().Equals(FVector(ExpectedScale),.001f)){Finish(false,TEXT("Assembly scale incorrect"));return;}
  auto* Box=Cast<UBoxComponent>(Car->GetRootComponent());
  if(!Box||!Box->GetScaledBoxExtent().Equals(Box->GetUnscaledBoxExtent()*ExpectedScale,.01)){Finish(false,TEXT("Collision scale incorrect"));return;}
  for(int i=0;i<5;++i){auto* P=Car->MechanicalParts[i].Get();
   if(!P->GetComponentScale().Equals(FVector(ExpectedScale),.001f)){Finish(false,TEXT("Part scale incorrect"));return;}
   if(i){
    const double Radius=P->GetComponentScale().Z*M->Parts[i].Radius;
    const FVector Actual=Car->GetActorQuat().UnrotateVector(P->GetComponentLocation()-Car->GetActorLocation());
    const FVector Expected=M->Parts[i].Offset*ExpectedScale;
    if(FVector2D::Distance(FVector2D(Actual),FVector2D(Expected))>.1){Finish(false,TEXT("Wheel spacing incorrect"));return;}
    Report+=FString::Printf(TEXT("Wheel %d: radius %.2f cm; spacing scaled uniformly.\n"),i,Radius);
   }
  }
  Report+=FString::Printf(TEXT("Size: kind %d; scale %.2f; body world length %.2f cm; root collision and all wheel components verified.\n"),Target,ExpectedScale,Car->MechanicalParts[0]->GetStaticMesh()->GetBounds().BoxExtent.X*2*ExpectedScale);
  Report+=FString::Printf(TEXT("Match: correct selected vehicle; original body/panels + 4 independent wheels; triangles=%d; original mesh assets and pivots retained; scaled wheel positions verified; rigid body active.\n"),Triangles);
  ChaseYaw=135;ChasePitch=-17;ChaseZoom=750;bCameraReady=false;Stage=5;At=Now;return;
 }
 if(Stage==5&&Car&&Now-At>2){
  const auto* Round=GetWorld()->GetGameState<ACRGameState>();
  if(!Round||GetWorld()->GetTimeSeconds()<Round->StartTime+.15f)return;
  Shot(TEXT("02-in-game.png"));Start=Car->GetActorLocation();Wheel=Car->MechanicalParts[1]->GetRelativeRotation().Quaternion();Yaw=Car->GetActorRotation().Yaw;Key(EKeys::W,IE_Pressed);Stage=6;At=Now;return;
 }
 if(Stage==6&&Car){
  DidRoll|=Wheel.AngularDistance(Car->MechanicalParts[1]->GetRelativeRotation().Quaternion())>.1;
  if(Now-At>1.5){
   const float Travel=FVector::Dist2D(Start,Car->GetActorLocation());
   if(Travel<80||!DidRoll){
    Report+=FString::Printf(TEXT("Driving: travel=%.1f cm; wheel_roll=%d; grounded_wheels=%d.\n"),Travel,DidRoll,Car->GroundedWheels);
    Finish(false,TEXT("Acceleration or wheel rotation failed"));return;
   }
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
 if(Stage==8&&Now-At>1){
  if(FParse::Param(FCommandLine::Get(),TEXT("CRImpactProof"))&&Car){
   Car->SetActorLocationAndRotation(FVector(3200,0,ACRBowl::HeightAt(FVector(3200,0,0))+170),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
   Car->ParkOnGround();Car->SetDriveInput(0,0);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
   Car->SetActorTickEnabled(false);Car->Collision->SetSimulatePhysics(false);
   auto* Cam=GetWorld()->SpawnActor<ACameraActor>();DentCamera=Cam;
   const FVector Focus=Car->GetActorLocation()+FVector(0,0,25),Eye=Focus+FVector(350,750,220);
   Cam->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());Cam->GetCameraComponent()->SetFieldOfView(43);SetViewTarget(Cam);
   DentPoint=Car->GetActorTransform().TransformPosition(FVector(0,105,45));
   Stage=30;At=Now;return;
  }
  if(!FParse::Param(FCommandLine::Get(),TEXT("CRWheelDentProof"))){Finish(true,TEXT("Menu selection, match spawn, geometry budget, acceleration, rolling and steering"));return;}
  if(!Car){Finish(false,TEXT("Lost car before crater test"));return;}
  const FVector Center=ACRWindingTrack::CircuitPoint(.16f);
  const FVector Direction=(ACRWindingTrack::CircuitPoint(.161f)-Center).GetSafeNormal2D();
  const FVector Rear=CRMovingFleet::Find(Car->Kind)->Parts[3].Offset*ExpectedScale;
  const FVector Spot=Center-Direction.Rotation().RotateVector(FVector(Rear.X,Rear.Y,0));
  Car->SetActorLocationAndRotation(FVector(Spot.X,Spot.Y,ACRBowl::HeightAt(Spot)+170),Direction.Rotation(),false,nullptr,ETeleportType::TeleportPhysics);
  Car->ParkOnGround();Car->SetDriveInput(0,0);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
  const FVector RearHub=Car->MechanicalParts[3]->GetComponentLocation();FHitResult Hit;
  if(!GetWorld()->LineTraceSingleByObjectType(Hit,RearHub+FVector(0,0,90),RearHub-FVector(0,0,220),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(WheelDentProof),true,Car))||!Cast<ACRBowl>(Hit.GetActor())){Finish(false,TEXT("No circuit support beneath wheel"));return;}
  if(!ACRRocketScar::Impact(GetWorld(),Hit,nullptr,1.35f)){Finish(false,TEXT("Rocket dent missing"));return;}
  DentPoint=Hit.ImpactPoint;auto* Cam=GetWorld()->SpawnActor<ACameraActor>();DentCamera=Cam;
  const FVector Look=Car->GetActorLocation()+FVector(0,0,7);
  const FVector Eye=Look+Car->GetActorRightVector()*800-Car->GetActorForwardVector()*250+FVector(0,0,123);
  Cam->SetActorLocationAndRotation(Eye,(Look-Eye).Rotation());Cam->GetCameraComponent()->SetFieldOfView(44);SetViewTarget(Cam);
  At=Now;Stage=9;return;
 }
 if(Stage==9&&Now-At>1.2&&Car){
  const auto* M=CRMovingFleet::Find(Car->Kind);auto* W=Car->MechanicalParts[3].Get();FHitResult Hit;
  const FVector Center=W->GetComponentLocation();const float Radius=M->Parts[3].Radius*ExpectedScale;
  if(!W->IsVisible()||W->bHiddenInGame||!GetWorld()->LineTraceSingleByObjectType(Hit,Center+FVector(0,0,90),Center-FVector(0,0,220),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(WheelDentProof),true,Car))){Finish(false,TEXT("Rear tyre vanished at crater"));return;}
  const float Gap=FVector::DotProduct(Center-Hit.ImpactPoint,Hit.ImpactNormal)-Radius;
  if(FVector::Dist2D(Center,DentPoint)>80.f){Finish(false,TEXT("Rear tyre moved out of the test crater"));return;}
  if(DentCamera.IsValid()){
   const FVector Focus=Car->GetActorLocation(),Eye=Focus+Car->GetActorRightVector()*790-Car->GetActorForwardVector()*265+FVector(0,0,125);
   DentCamera->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());SetViewTarget(DentCamera.Get());
  }
  Report+=FString::Printf(TEXT("Rear tyre on circuit dent: visible=1; signed clearance %.2f cm.\n"),Gap);
  if(Gap < -3.f){Finish(false,TEXT("Rear tyre sinks into crater support"));return;}
  Stage=91;At=Now;return;
 }
 if(Stage==91&&Now-At>.18){Shot(TEXT("04-circuit-wheel.png"));Stage=10;At=Now;return;}
 if(Stage==10&&Now-At>.7)Finish(true,TEXT("Drive and rear tyre on deformed circuit"));
 if(Stage==30&&Now-At>.8){Shot(TEXT("04-before-impact.png"));Stage=31;At=Now;return;}
 if(Stage==31&&Car&&Now-At>.8){Car->Damage(18.f,DentPoint,true,0,false);Stage=32;At=Now;return;}
 if(Stage==32&&Car&&Now-At>.8){Car->Damage(18.f,DentPoint,true,0,false);Stage=33;At=Now;return;}
 if(Stage==33&&Car&&Now-At>.8){Car->Damage(18.f,DentPoint,true,0,false);Stage=34;At=Now;return;}
 if(Stage==34&&Car&&Now-At>.8){
  if(Car->Dents.IsEmpty()){Finish(false,TEXT("Repeated impacts did not produce a dent"));return;}
  Report+=FString::Printf(TEXT("Impact proof: 3 contacts, dent depth %.2f cm, health %.1f. Original wheels retained.\n"),Car->Dents.Last().Push.Size()*ExpectedScale,Car->Health);
  Shot(TEXT("05-after-3-impacts.png"));Stage=35;At=Now;return;
 }
 if(Stage==35&&Car&&Now-At>.8){
  Car->Collision->SetSimulatePhysics(true);
  FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
  auto* Source=GetWorld()->SpawnActor<ACRVehicle>(Car->GetActorLocation()+FVector(0,480,0),FRotator::ZeroRotator,Spawn);
  Source->Configure(ECRVehicleKind::Muscle);Source->ParkOnGround();Source->Health=0;
  const float Before=Car->Health;const double Begin=FPlatformTime::Seconds();Source->ExplodeWreck();
  Report+=FString::Printf(TEXT("Explosion synchronous work: %.3f ms; neighbour damage %.2f.\n"),(FPlatformTime::Seconds()-Begin)*1000,Before-Car->Health);
  Stage=36;At=Now;return;
 }
 if(Stage==36&&Now-At>.4){Shot(TEXT("06-nearby-explosion.png"));Stage=37;At=Now;return;}
 if(Stage==37&&Now-At>.8){
  const FVector Origin(2500,-3500,1600);auto* R=GetWorld()->SpawnActorDeferred<ACRConceptRoute>(ACRConceptRoute::StaticClass(),FTransform(Origin));ProofBridge=R;
  R->Width=1000;R->bSupports=true;R->Points={{0,0,0},{400,0,0},{800,0,0},{1200,0,0},{1600,0,0},{2000,0,0},{2400,0,0},{2800,0,0},{3200,0,0}};R->FinishSpawning(FTransform(Origin));
  R->Piers->ClearInstances();R->Piers->AddInstance(FTransform(FQuat::Identity,FVector(1100,-430,-700),FVector(2.2,2.2,12)));R->Piers->AddInstance(FTransform(FQuat::Identity,FVector(1100,430,-700),FVector(2.2,2.2,12)));
  const FVector Focus=Origin+FVector(1250,0,-300),Eye=Focus+FVector(-1250,1900,1000);
  DentCamera->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());DentCamera->GetCameraComponent()->SetFieldOfView(62);SetViewTarget(DentCamera.Get());
  Stage=38;At=Now;return;
 }
 if(Stage==38&&Now-At>.8){Shot(TEXT("07-bridge-before.png"));Stage=39;At=Now;return;}
 if(Stage==39&&Now-At>.8&&ProofBridge.IsValid()){
  auto* R=ProofBridge.Get();R->BreakRail(R->GetActorLocation()+FVector(1100,-430,-700),4000,Car);Stage=40;At=Now;return;
 }
 if(Stage==40&&Now-At>.35){Shot(TEXT("08-bridge-falling.png"));Stage=41;At=Now;return;}
 if(Stage==41&&Now-At>2.4){Shot(TEXT("09-bridge-rubble.png"));Stage=42;At=Now;return;}
 if(Stage==42&&Now-At>.8){
  int Count=0;for(TActorIterator<ACRPanelDebris> It(GetWorld());It;++It)if(It->bStructural)++Count;
  Report+=FString::Printf(TEXT("Bridge proof: %d physical structural fragments.\n"),Count);
  Finish(Count>=12,TEXT("Impact and irregular bridge fracture proof"));
 }
#endif
}
