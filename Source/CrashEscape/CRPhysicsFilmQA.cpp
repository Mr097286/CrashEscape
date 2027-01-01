#include "CRGame.h"
#include "CRConceptRoute.h"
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
void CRPhysicsFilmQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
 extern void CRHandlingPortalFilmQA(ACRController*);CRHandlingPortalFilmQA(PC);
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRPhysicsFilm")))return;
 UWorld* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());auto* S=W->GetGameState<ACRGameState>();if(!D||!S)return;
 static int OnlyScene=[](){int V=-1;FParse::Value(FCommandLine::Get(),TEXT("CRFilmScene="),V);return V;}();
 static int Scene=-1,Frame=-60;static bool Ready=false;
 static TWeakObjectPtr<ACameraActor> Camera;static TWeakObjectPtr<ACRVehicle> Car,Other;
 static TWeakObjectPtr<ACRConceptRoute> Bridge;static TArray<TWeakObjectPtr<AActor>> Temporary;
 static TArray<FString> CSV{TEXT("scene,frame,time,speed_kmh,steer_deg,throttle,steering,brake,grounded,health,x,y,z,up,other_health,bridge_collapsed")};
 static float PeakSpeed=0,MinUp=1;static int AirFrames=0;static FVector Begin;static FVector CameraEye;
 FString Folder=FPaths::ProjectDir()/(OnlyScene>=0?TEXT("TestReports/PhysicsFilm-2026-10-30/Take3"):TEXT("TestReports/PhysicsFilm-2026-10-30/Take2"));
 FParse::Value(FCommandLine::Get(),TEXT("CRFilmOutput="),Folder);
 constexpr float Ground=2200;
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto Cube=[&](FVector Location,FVector Scale,FLinearColor Color,bool Collision)
 {
  auto* A=W->SpawnActor<AStaticMeshActor>(Location,FRotator::ZeroRotator,P);auto* M=A->GetStaticMeshComponent();M->SetMobility(EComponentMobility::Movable);
  M->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));M->SetWorldScale3D(Scale);M->SetCollisionProfileName(Collision?TEXT("BlockAll"):TEXT("NoCollision"));
  auto* Mat=UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype")),A);Mat->SetVectorParameterValue(TEXT("Color"),Color);M->SetMaterial(0,Mat);return A;
 };
 auto SpawnCar=[&](ECRVehicleKind Kind,FVector Pos,float Yaw)
 {
  auto* C=W->SpawnActor<ACRVehicle>(Pos,FRotator(0,Yaw,0),P);C->Configure(Kind);C->ParkOnGround();Temporary.Add(C);return C;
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
   if(Scene<2)checkf(MinUp>.80f&&AirFrames==0,TEXT("Slalom must remain on the test pad and upright"));
   if(Scene==2)checkf(Other.IsValid()&&Other->Health<Other->MaxHealth(),TEXT("Film collision must really hit the target"));
   if(Scene==3)checkf(AirFrames>5,TEXT("Film ramp must really launch the car"));
   if(Scene==4)checkf(Bridge.IsValid()&&Bridge->BrokenRailPanels.ContainsByPredicate([](int32 ID){return ID<=-300000;}),TEXT("Film impact must really collapse the bridge"));
  }
  if((Scene>=0&&OnlyScene>=0)||++Scene>=5)
  {
   FFileHelper::SaveStringArrayToFile(CSV,*(Folder/TEXT("telemetry.csv")));UE_LOG(LogTemp,Display,TEXT("CR_PHYSICS_FILM_OK frames=%d fps=30 single_scene=%d"),CSV.Num()-1,OnlyScene);FPlatformMisc::RequestExitWithStatus(false,0);return;
  }
  if(OnlyScene>=0)Scene=OnlyScene;
  if(D->Vehicle)D->ExitVehicle(false);
  for(auto& A:Temporary)if(A.IsValid())A->Destroy();Temporary.Reset();Other.Reset();Bridge.Reset();
  for(TActorIterator<ACRPanelDebris> It(W);It;++It)if(It->GetActorLocation().Z>1500)It->Destroy();
  Frame=-60;PeakSpeed=0;MinUp=1;AirFrames=0;
  IFileManager::Get().MakeDirectory(*(Folder/FString::Printf(TEXT("scene-%d"),Scene)),true);
  if(Scene==0||Scene==1)Car=SpawnCar(Scene?ECRVehicleKind::Hornet:ECRVehicleKind::Klin,FVector(-2600,0,Ground+120),0);
  if(Scene==2)
  {
   Car=SpawnCar(ECRVehicleKind::Bizon,FVector(-2200,0,Ground+120),0);
   Other=SpawnCar(ECRVehicleKind::Klin,FVector(1000,90,Ground+120),180);
  }
  if(Scene==3)
  {
   auto* Ramp=W->SpawnActorDeferred<ACRStuntRamp>(ACRStuntRamp::StaticClass(),FTransform(FVector(-500,0,Ground)));Ramp->Length=1400;Ramp->Width=1200;Ramp->Height=230;Ramp->RouteName=TEXT("PHYSICS / JUMP");Ramp->FinishSpawning(FTransform(FVector(-500,0,Ground)));Temporary.Add(Ramp);
   Car=SpawnCar(ECRVehicleKind::Klin,FVector(-2300,0,Ground+120),0);
  }
  if(Scene==4)
  {
   const FVector Origin(-1600,0,Ground+650);auto* R=W->SpawnActorDeferred<ACRConceptRoute>(ACRConceptRoute::StaticClass(),FTransform(Origin));
   R->Width=1000;R->bSupports=true;R->Points={{0,0,0},{400,0,0},{800,0,0},{1200,0,0},{1600,0,0},{2000,0,0},{2400,0,0},{2800,0,0},{3200,0,0}};R->FinishSpawning(FTransform(Origin));
   R->Piers->ClearInstances();for(float X:{1100.f,2500.f})for(float Y:{-430.f,430.f})R->Piers->AddInstance(FTransform(FQuat::Identity,FVector(X,Y,-380),FVector(2.2,2.2,5.4)));
   Bridge=R;Temporary.Add(R);Other=SpawnCar(ECRVehicleKind::Poloz,Origin+FVector(1150,0,120),0);
   Car=SpawnCar(ECRVehicleKind::Bizon,FVector(-500,-2200,Ground+120),90);
  }
  D->SetActorLocation(Car->GetActorLocation()+FVector(0,-300,100));checkf(D->Enter(Car.Get()),TEXT("Film driver cannot enter"));
  Begin=Car->GetActorLocation();CameraEye=FVector::ZeroVector;PC->SetViewTarget(Camera.Get());
 }
 if(Frame==0){UE_LOG(LogTemp,Display,TEXT("FILM_CLOCK scene=%d world_dt=%.6f app_dt=%.6f"),Scene,W->GetDeltaSeconds(),FApp::GetDeltaTime());checkf(FMath::IsNearlyEqual(W->GetDeltaSeconds(),1.f/30,.001f),TEXT("Film time must match real simulation time"));}
 const float Time=FMath::Max(0.f,Frame/30.f);float Throttle=0,Steer=0;bool Brake=false;
 if(Frame>=0)
 {
  if(Scene<2)
  {
   Throttle=Time<1.2f?1.f:Time<4.3f?.42f:Time<6.1f?0:.65f;
   Steer=Time<1.2f?0:Time<2.3f?.65f:Time<3.4f?-.65f:Time<4.3f?.55f:0;
   Brake=Time>=4.3f&&Time<6.1f;
  }
  if(Scene==2){Throttle=Time<4.f?1.f:0;Brake=Time>=4.f;}
  if(Scene==3){Throttle=Time<4.3f?.85f:0;Brake=Time>=4.3f&&Car->GroundedWheels>0;}
  if(Scene==4)
  {
   // Explicit initial-condition impact at 75.6 km/h; no driven transforms or
   // repeated velocity forcing. Chaos supplies contact, fracture and falling.
   if(Frame==30){Car->bCoasting=true;Car->Collision->SetEnableGravity(true);Car->Collision->SetPhysicsLinearVelocity(FVector(0,2100,0));}
   Throttle=Time>=1&&Time<2.3f?1.f:0;Brake=Time>=2.3f;
  }
 }
 Car->SetDriveInput(Throttle,Steer);Car->bHandbrake=Brake;
 FVector Aim,Offset;
 if(Scene==2)
 {Aim=(Car->GetActorLocation()+Other->GetActorLocation())*.5+FVector(0,0,50);Offset=FMath::Lerp(FVector(-1100,-3300,2100),FVector(-750,-2100,1350),FMath::SmoothStep(1.2f,3.f,Time));}
 else if(Scene==4)
 {Aim=FVector(-250,-200,Ground+320);Offset=FVector(2300,-3800,2200);}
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
