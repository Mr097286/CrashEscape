#include "CRGame.h"
#include "CRConceptRoute.h"
#include "CRChaosAbilities.h"
#include "CRStuntRamp.h"
#include "CRPanelDebris.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/App.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"
#include "ShaderCompiler.h"

// Opt-in, unsaved demonstration scene. Inputs and initial test conditions are
// scripted; all subsequent motion, suspension and collisions use game physics.
void CRHandlingPortalFilmQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRHandlingPortalFilm")))return;
 UWorld* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());auto* S=W->GetGameState<ACRGameState>();if(!D||!S)return;
 static int OnlyScene=[](){int V=-1;FParse::Value(FCommandLine::Get(),TEXT("CRReviewScene="),V);return V;}();
 static int Scene=-1,Frame=-60;static bool Ready=false;
 static TWeakObjectPtr<ACameraActor> Camera;static TWeakObjectPtr<ACRVehicle> Car,Other;
 static TWeakObjectPtr<ACRRoadTrap> Portal;static TWeakObjectPtr<ACRConceptRoute> Bridge;static TArray<TWeakObjectPtr<AActor>> Temporary;
 static TArray<FString> CSV{TEXT("scene,frame,time,speed_kmh,steer_deg,throttle,steering,brake,grounded,health,x,y,z,up,other_health,bridge_collapsed")};
 static float PeakSpeed=0,MinUp=1;static int AirFrames=0;static FVector Begin;static FVector CameraEye;
 const FString Folder=FPaths::ProjectDir()/TEXT("TestReports/HandlingPortal-2026-10-30/Film");
 constexpr float Ground=2200;
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto Cube=[&](FVector Location,FVector Scale,FLinearColor Color,bool Collision)
 {
  auto* A=W->SpawnActor<AStaticMeshActor>(Location,FRotator::ZeroRotator,P);auto* M=A->GetStaticMeshComponent();M->SetMobility(EComponentMobility::Movable);
  M->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));M->SetWorldScale3D(Scale);M->SetCollisionProfileName(Collision?TEXT("BlockAll"):TEXT("NoCollision"));
  auto* Mat=UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype")),A);Mat->SetVectorParameterValue(TEXT("Color"),Color);M->SetMaterial(0,Mat);return A;
 };
 auto SpawnCar=[&](ECRVehicleKind Kind,FVector Pos,float Yaw,float Scale=1.f)
 {
  auto* C=W->SpawnActor<ACRVehicle>(Pos,FRotator(0,Yaw,0),P);C->Configure(Kind);C->SetActorScale3D(FVector(Scale));C->ParkOnGround();Temporary.Add(C);return C;
 };
 if(!Ready)
 {
  if(W->GetTimeSeconds()<9)return;
  S->EndTime=W->GetTimeSeconds()+10000;
  PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));PC->ConsoleCommand(TEXT("r.ScreenPercentage 100"));
  // A large tiled asphalt pad isolates manoeuvres from incidental arena props.
  auto* Pad=W->SpawnActor<AActor>();auto* Mesh=NewObject<UProceduralMeshComponent>(Pad);Pad->SetRootComponent(Mesh);Mesh->RegisterComponent();Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->bUseComplexAsSimpleCollision=true;
  TArray<FVector> V{{-9000,-6500,Ground},{9000,-6500,Ground},{9000,6500,Ground},{-9000,6500,Ground}};
  Mesh->CreateMeshSection(0,V,{0,2,1,0,3,2},{FVector::UpVector,FVector::UpVector,FVector::UpVector,FVector::UpVector},{{0,0},{60,0},{60,43},{0,43}},TArray<FColor>(),TArray<FProcMeshTangent>(),true);
  Mesh->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Materials/M_TrackAsphalt.M_TrackAsphalt")));
  for(int X=-8000;X<9000;X+=600)for(float Y:{-1800.f,1800.f})Cube(FVector(X,Y,Ground+1),FVector(2.5,.14,.02),FLinearColor(.8f,.84f,.86f),false);
  for(int X=-4000;X<7000;X+=1000)for(float Y:{-2600.f,2600.f})Cube(FVector(X,Y,Ground+35),FVector(.55,.55,.7),FLinearColor(.02f,.5f,.65f),false);
  Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(53);Camera->GetCameraComponent()->SetConstraintAspectRatio(false);PC->SetViewTarget(Camera.Get());
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
  FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./30);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=30;Ready=true;
 }
 if(Scene<0||Frame>=240)
 {
  if(Scene>=0)
  {
   FFileHelper::SaveStringArrayToFile(CSV,*(Folder/TEXT("telemetry.csv")));
   UE_LOG(LogTemp,Display,TEXT("PHYSICS_FILM_SCENE scene=%d peak=%.2f up=%.3f air=%d travel=%.1f health=%.2f other=%.2f broken=%d"),Scene,PeakSpeed,MinUp,AirFrames,FVector::Dist(Begin,Car->GetActorLocation()),Car->Health,Other.IsValid()?Other->Health:0,Bridge.IsValid()?Bridge->BrokenRailPanels.Num():0);
   if(Scene==0)checkf(MinUp>.80f&&AirFrames==0,TEXT("Slalom must remain on the test pad and upright"));
   if(Scene==1)checkf(Other.IsValid()&&Other->Health<Other->MaxHealth(),TEXT("Film collision must really hit the target"));
   if(Scene==3)checkf(AirFrames>5,TEXT("Film ramp must really launch the car"));
   if(Scene==4)checkf(Bridge.IsValid()&&Bridge->BrokenRailPanels.ContainsByPredicate([](int32 ID){return ID<=-300000;}),TEXT("Film impact must really collapse the bridge"));
  }
  if((Scene>=0&&OnlyScene>=0)||++Scene>=3)
  {
   FFileHelper::SaveStringArrayToFile(CSV,*(Folder/TEXT("telemetry.csv")));UE_LOG(LogTemp,Display,TEXT("CR_HANDLING_PORTAL_FILM_OK frames=%d fps=30 single_scene=%d"),CSV.Num()-1,OnlyScene);FPlatformMisc::RequestExitWithStatus(false,0);return;
  }
  if(OnlyScene>=0)Scene=OnlyScene;
  if(D->Vehicle)D->ExitVehicle(false);
  for(auto& A:Temporary)if(A.IsValid())A->Destroy();Temporary.Reset();Other.Reset();Bridge.Reset();
  for(TActorIterator<ACRPanelDebris> It(W);It;++It)if(It->GetActorLocation().Z>1500)It->Destroy();
  Frame=-60;PeakSpeed=0;MinUp=1;AirFrames=0;
  IFileManager::Get().MakeDirectory(*(Folder/FString::Printf(TEXT("scene-%d"),Scene)),true);
  if(Scene==0)Car=SpawnCar(ECRVehicleKind::Muscle,FVector(-2600,0,Ground+120),0);
  if(Scene==1)
  {
   Car=SpawnCar(ECRVehicleKind::Ram,FVector(-2200,0,Ground+120),0);
   Other=SpawnCar(ECRVehicleKind::Muscle,FVector(1000,90,Ground+120),180);
  }
  if(Scene==2)
  {
   Car=SpawnCar(ECRVehicleKind::Muscle,FVector(-850,650,Ground+120),-30);
   FTransform T(FVector(0,0,Ground+3));auto* A=W->SpawnActorDeferred<ACRRoadTrap>(ACRRoadTrap::StaticClass(),T);
   A->Kind=ECRPickupKind::Teleport;A->BornAt=W->GetGameState()->GetServerWorldTimeSeconds();A->FinishSpawning(T);Portal=A;Temporary.Add(A);
  }
  D->SetActorLocation(Car->GetActorLocation()+FVector(0,-300,100));checkf(D->Enter(Car.Get()),TEXT("Film driver cannot enter"));
  Begin=Car->GetActorLocation();CameraEye=FVector::ZeroVector;PC->SetViewTarget(Camera.Get());
 }
 if(Scene==1&&Frame==210&&Other.IsValid())
 {
  for(const auto& Dent:Other->Dents)UE_LOG(LogTemp,Display,TEXT("FILM_DENT point=%s push=%s"),*Dent.Point.ToString(),*Dent.Push.ToString());
  for(auto Part:Other->FleetPanels)if(Part&&Part->IsVisible())
  {const auto& Data=Part->GetCustomPrimitiveData().Data;UE_LOG(LogTemp,Display,TEXT("FILM_DENT_PANEL %s wpo=%d material=%s cpd=%d radius=%.2f push=%.2f,%.2f,%.2f"),*Part->GetName(),Part->bEvaluateWorldPositionOffset,*GetNameSafe(Part->GetMaterial(0)),Data.Num(),Data.Num()>3?Data[3]:0,Data.Num()>6?Data[4]:0,Data.Num()>6?Data[5]:0,Data.Num()>6?Data[6]:0);}
 }
 if(Frame==0){UE_LOG(LogTemp,Display,TEXT("FILM_CLOCK scene=%d world_dt=%.6f app_dt=%.6f"),Scene,W->GetDeltaSeconds(),FApp::GetDeltaTime());checkf(FMath::IsNearlyEqual(W->GetDeltaSeconds(),1.f/30,.001f),TEXT("Film time must match real simulation time"));}
 const float Time=FMath::Max(0.f,Frame/30.f);float Throttle=0,Steer=0;bool Brake=false;
 if(Frame>=0)
 {
  if(Scene==0)
  {
   Throttle=Time<1.8f?1.f:Time<4.2f?.40f:0;
   Steer=Time<1.8f?0:Time<3.0f?1.f:Time<4.2f?-1.f:Time<5.3f?.65f:0;
   Brake=Time>=4.2f;
  }
  if(Scene==1){Throttle=Time<4.f?1.f:0;Brake=Time>=4.f;}

 }
 Car->SetDriveInput(Throttle,Steer);Car->bHandbrake=Brake;
 FVector Aim,Offset;
 if(Scene==1)
 {Aim=(Car->GetActorLocation()+Other->GetActorLocation())*.5+FVector(0,0,50);Offset=FMath::Lerp(FVector(-1100,-3000,1800),FVector(-650,-1150,680),FMath::SmoothStep(2.7f,4.7f,Time));if(Time>3){Aim=Other->GetActorTransform().TransformPosition(FVector(145,-45,8));Offset=Other->GetActorQuat().RotateVector(FVector(760,-620,340));}}
 else if(Scene==2)
 {Aim=FVector(0,0,Ground+5);Offset=FVector(620,-860,810);}

 else
 {Aim=Car->GetActorLocation()+FVector(0,0,55);Offset=Car->GetActorQuat().RotateVector(FVector(780,-1250,850))*(Scene==1?1.18:1);}
 const FVector Target= Aim+Offset;
 CameraEye=CameraEye.IsNearlyZero()?Target:FMath::Lerp(CameraEye,Target,.20);
 Camera->SetActorLocationAndRotation(CameraEye,(Aim-CameraEye).Rotation());PC->SetViewTarget(Camera.Get());
 if(Frame>=0)
 {
  const float Speed=Car->GetVelocity().Size2D()*.036f;PeakSpeed=FMath::Max(PeakSpeed,Speed);MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));AirFrames+=Car->GroundedWheels==0;
  const FVector Pos=Car->GetActorLocation();const bool Broken=Bridge.IsValid()&&Bridge->BrokenRailPanels.ContainsByPredicate([](int32 ID){return ID<=-300000;});
  CSV.Add(FString::Printf(TEXT("%d,%d,%.4f,%.3f,%.3f,%.2f,%.2f,%d,%d,%.2f,%.1f,%.1f,%.1f,%.4f,%.2f,%d"),Scene,Frame,Time,Speed,Car->FrontSteerAngle,Throttle,Steer,Brake,Car->GroundedWheels,Car->Health,Pos.X,Pos.Y,Pos.Z,Car->GetActorUpVector().Z,Other.IsValid()?Other->Health:0,Broken));
  FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("scene-%d/frame-%04d.png"),Scene,Frame),false,false);
 }
 ++Frame;
#endif
}
