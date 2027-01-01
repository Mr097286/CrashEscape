#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "CRDriveProfiles.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/SpringArmComponent.h"
#include "Sound/SoundWave.h"
#include "PhysicsEngine/BodySetup.h"
#include "CRPanelDebris.h"
#include "EngineUtils.h"
#include "CRPolishRegression.inl"
#include "CRWheelSurfaceTests.inl"
#include "CROriginalMotionTests.inl"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRIntegratedFleetTest,"CrashEscape.IntegratedFleet.DriveAndAssembly",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRIntegratedFleetTest::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_IntegratedFleetQA")));
 GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
 auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Box->SetBoxExtent(FVector(50000,50000,25));Box->SetWorldLocation(FVector(0,0,-25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetMobility(EComponentMobility::Static);Box->RegisterComponent();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);};
 float RaceSpeed=0,RamSpeed=0;
 for(const auto& M:CRMovingFleet::IntegratedModels)
 {
  const FString Label=FString::Printf(TEXT("kind=%d "),int(M.Kind));
  auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,130),FRotator::ZeroRotator,P);Car->Configure(M.Kind);Car->ParkOnGround();
  if(!TestTrue(Label+TEXT("all supplied parts load"),Car->HasMechanicalModel())){Car->Destroy();continue;}
  for(auto Part:Car->Parts)TestFalse(Label+TEXT("fallback hidden"),Part->IsVisible());
  TestTrue(Label+TEXT("profile mass"),FMath::IsNearlyEqual(Car->Collision->GetMass(),CRDriveProfiles::Get(M.Kind).Mass,2.f));
  int Wheels=0,Steering=0,Springs=0;
  for(int I=0;I<M.Count;++I)
  {
   TestTrue(Label+TEXT("mesh"),Car->MechanicalParts[I]->GetStaticMesh()!=nullptr);
   Wheels+=M.Parts[I].Type==2;Steering+=M.Parts[I].Type==5;Springs+=M.Parts[I].Type==6;
   if(M.Parts[I].Type==2)
   {
    const FBox B=Car->MechanicalParts[I]->GetStaticMesh()->GetBoundingBox();
    TestTrue(Label+TEXT("wheel diameter and pivot are measured in cm"),B.GetExtent().X>M.Parts[I].Radius*.8f&&B.GetExtent().X<M.Parts[I].Radius*1.3f);
   }
  }
  TestEqual(Label+TEXT("original appearance has no added cabin steering"),Steering,0);
  TestEqual(Label+TEXT("separate springs"),Springs,M.Kind==ECRVehicleKind::Jumper?4:0);
  TestEqual(Label+TEXT("wheel count"),Wheels,M.Kind==ECRVehicleKind::Hover||M.Kind==ECRVehicleKind::Ram?0:M.Kind==ECRVehicleKind::Tricycle?3:4);
  if(M.Kind==ECRVehicleKind::Hover)
  {
   int32 Triangles=0,Rotors=0;for(int I=0;I<M.Count;++I){Triangles+=Car->MechanicalParts[I]->GetStaticMesh()->GetNumTriangles(0);Rotors+=M.Parts[I].Type==3;}
   TestEqual(Label+TEXT("original hover geometry preserved across body and rotor"),Triangles,100000);TestEqual(Label+TEXT("original fan separated"),Rotors,1);
  }
  auto* Driver=W->SpawnActor<ACRDriver>(FVector(0,-350,120),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(Driver);
  TestFalse(Label+TEXT("cannot enter beyond 340 cm"),Driver->Enter(Car));
  Driver->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,60));
  if(!TestTrue(Label+TEXT("enter"),Driver->Enter(Car))){Driver->Destroy();Car->Destroy();AI->Destroy();continue;}
  for(int I=0;I<60;++I)Tick();
  const FVector Start=Car->GetActorLocation();float Speed3=0;
  for(int I=0;I<600;++I){Car->SetDriveInput(1,0);Tick();if(I==179)Speed3=Car->GetVelocity().Size2D()*.036f;}
  const float Speed=Car->GetVelocity().Size2D()*.036f;
  TestTrue(Label+TEXT("accelerates"),Speed>30);TestTrue(Label+TEXT("moves forward"),Car->GetActorLocation().X>Start.X+500);TestTrue(Label+TEXT("upright after acceleration"),Car->GetActorUpVector().Z>.8);
  TestTrue(Label+TEXT("gearbox shifts"),Car->CurrentGear>=2);
  if(Wheels)TestTrue(Label+TEXT("wheel rotation advances"),!Car->MechanicalParts[1]->GetRelativeRotation().IsNearlyZero(.1f));
  const float Yaw=Car->GetActorRotation().Yaw;
  Car->Collision->SetPhysicsLinearVelocity(Car->GetActorForwardVector()*600);
  for(int I=0;I<90;++I){Car->SetDriveInput(.15f,.6f);Tick();}
  TestTrue(Label+TEXT("steering changes heading"),FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw,Car->GetActorRotation().Yaw))>5);
  TestTrue(Label+TEXT("turn stays upright"),Car->GetActorUpVector().Z>.7);
  for(int I=0;I<480;++I){Car->SetDriveInput(-1,0);Tick();}
  TestTrue(Label+TEXT("reverse works"),Car->CurrentGear==-1);
  AddInfo(FString::Printf(TEXT("INTEGRATED_DRIVE kind=%d mass=%.1f speed3=%.2f speed10=%.2f parts=%d wheels=%d"),int(M.Kind),Car->Collision->GetMass(),Speed3,Speed,M.Count,Wheels));
  if(M.Kind==ECRVehicleKind::Klin)RaceSpeed=Speed3;if(M.Kind==ECRVehicleKind::Ram)RamSpeed=Speed3;
  Driver->ExitVehicle(false);TestNull(Label+TEXT("exit"),Driver->Vehicle.Get());Driver->Destroy();Car->Destroy();AI->Destroy();
 }
 TestTrue(TEXT("race buggy accelerates faster than heavy dozer"),RaceSpeed>RamSpeed*1.1f);
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRHandlingRegression,"CrashEscape.IntegratedFleet.WheelStabilityAndCameraAudio",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRHandlingRegression::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_HandlingQA")));
 GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();S->bLobby=S->bOver=false;
 auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Box->SetBoxExtent(FVector(50000,50000,25));Box->SetWorldLocation(FVector(0,0,-25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetMobility(EComponentMobility::Static);Box->RegisterComponent();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto Tick=[&](float Dt){++GFrameCounter;W->Tick(LEVELTICK_All,Dt);};
 for(const auto& M:CRMovingFleet::IntegratedModels)for(int FPS:{20,60,120})
 {
  auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,140),FRotator::ZeroRotator,P);C->Configure(M.Kind);C->ParkOnGround();
  auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-280,60),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("enter stability test"),D->Enter(C));
  const float Dt=1.f/FPS;float Last[4]={},MaxStep=0,MaxTravel=0,RestStep=0;
  for(int I=0;I<FPS*7;++I)
  {
   C->SetDriveInput(I<FPS*4&&I>=FPS? .65f:0,0);Tick(Dt);
   for(int J=0;J<C->WheelCount();++J)
   {
    const float T=C->WheelTravel[J];TestTrue(TEXT("finite suspension"),FMath::IsFinite(T));
    if(I>FPS)MaxStep=FMath::Max(MaxStep,FMath::Abs(T-Last[J]));
    if(I>FPS*6)RestStep=FMath::Max(RestStep,FMath::Abs(T-Last[J]));
    MaxTravel=FMath::Max(MaxTravel,FMath::Abs(T));Last[J]=T;
   }
  }
  TestTrue(TEXT("wheel stays within suspension travel"),MaxTravel<=(M.Kind==ECRVehicleKind::Jumper?24.1f:14.1f));
  TestTrue(TEXT("flat-ground wheel cannot jump each frame"),MaxStep<5.f);
  TestTrue(TEXT("settled suspension has no sustained jitter"),RestStep<.5f);
  TestTrue(TEXT("physical chassis has no extra visual lift"),C->VisualRoot->GetRelativeLocation().IsNearlyZero(.01f));
  AddInfo(FString::Printf(TEXT("WHEEL_STABILITY kind=%d fps=%d maxTravel=%.3f maxStep=%.3f restStep=%.3f"),int(M.Kind),FPS,MaxTravel,MaxStep,RestStep));
  D->ExitVehicle(false);D->Destroy();AI->Destroy();C->Destroy();
 }
 TestFalse(TEXT("mouse aim independent of camera FOV"),GetDefault<UInputSettings>()->bEnableFOVScaling);
 for(const auto& A:GetDefault<UInputSettings>()->AxisConfig)if(A.AxisKeyName==TEXT("MouseX")||A.AxisKeyName==TEXT("MouseY"))TestEqual(TEXT("mouse is scaled only once"),A.AxisProperties.Sensitivity,1.f);
 auto* PC=W->SpawnActor<ACRController>();auto* D=W->SpawnActor<ACRDriver>(FVector(0,0,120),FRotator::ZeroRotator,P);PC->Possess(D);PC->Menu.Reset();PC->bUICursor=false;PC->bMenuMap=false;
 PC->UpdateCamera(1.f/60);PC->ChaseYaw=0;PC->LookHorizontal(100);TestEqual(TEXT("100 input counts orbit 16 degrees"),PC->ChaseYaw,16.f);
 PC->ChasePitch=0;PC->LookVertical(10000);TestEqual(TEXT("pitch limit up"),PC->ChasePitch,20.f);PC->LookVertical(-10000);TestEqual(TEXT("pitch limit down"),PC->ChasePitch,-60.f);
 PC->bUICursor=true;const float Before=PC->ChaseYaw;PC->LookHorizontal(100);TestEqual(TEXT("UI cursor blocks orbit"),PC->ChaseYaw,Before);PC->bUICursor=false;
 PC->ChaseYaw=123;PC->ChasePitch=-18;for(int I=0;I<120;++I)PC->UpdateCamera(1.f/120);
 TestTrue(TEXT("orbit settles at requested angle"),FMath::Abs(FMath::FindDeltaAngleDegrees(D->Boom->GetComponentRotation().Yaw,123.f))<.1f);
 for(const TCHAR* Name:{TEXT("Engine"),TEXT("RoadLoop"),TEXT("DirtLoop"),TEXT("GrassLoop"),TEXT("MudLoop"),TEXT("SkidLoop")})
 {
  const FString Path=FString(Name)==TEXT("Engine")?TEXT("/Game/Audio/FX/SW_Engine.SW_Engine"):FString::Printf(TEXT("/Game/Audio/FX/Physics/SW_Phys_%sLoop.SW_Phys_%sLoop"),Name,Name).Replace(TEXT("LoopLoop"),TEXT("Loop"));
  auto* Sound=LoadObject<USoundWave>(nullptr,*Path);if(TestNotNull(*Path,Sound)){TestTrue(TEXT("real imported mono loop"),Sound->bLooping&&Sound->NumChannels==1&&Sound->Duration>3.f);}
 }
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRContactGeometryTest,"CrashEscape.IntegratedFleet.ContactGeometry",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRContactGeometryTest::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_FleetContactQA")));
 GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=100000;W->BeginPlay();S->HandleBeginPlay();
 auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Box->SetBoxExtent(FVector(50000,50000,25));Box->SetWorldLocation(FVector(0,0,-25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetMobility(EComponentMobility::Static);Box->RegisterComponent();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto Tick=[&](float Dt){++GFrameCounter;W->Tick(LEVELTICK_All,Dt);};
 for(const auto& M:CRMovingFleet::IntegratedModels)for(int FPS:{20,60,120})for(int Angle:{0,45,90})
 {
  const FString Label=FString::Printf(TEXT("kind=%d fps=%d angle=%d "),int(M.Kind),FPS,Angle);
  auto* A=W->SpawnActor<ACRVehicle>(FVector(-1100,0,140),FRotator::ZeroRotator,P);A->Configure(M.Kind);A->ParkOnGround();
  auto* B=W->SpawnActor<ACRVehicle>(FVector(0,0,140),FRotator(0,180-Angle,0),P);B->Configure(ECRVehicleKind::Muscle);B->ParkOnGround();
  auto* Shell=A->FindComponentByTag<UStaticMeshComponent>(TEXT("CR_FleetShellCollision"));
  TestTrue(Label+TEXT("welded shell supports terrain; low belt carries inter-vehicle contact"),
      Shell&&Shell->IsWelded()&&Shell->GetCollisionResponseToChannel(ECC_WorldStatic)==ECR_Block
      &&Shell->GetCollisionResponseToChannel(ECC_PhysicsBody)==(M.Kind==ECRVehicleKind::Ram?ECR_Block:ECR_Ignore)
      &&A->CabinCollision->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block);
  TestTrue(Label+TEXT("configured mass preserved"),FMath::IsNearlyEqual(A->Collision->GetMass(),CRDriveProfiles::Get(M.Kind).Mass,2.f));
  A->bCoasting=true;A->Collision->SetEnableGravity(true);
  for(int I=0;I<FPS;++I)Tick(1.f/FPS);
  A->Collision->SetPhysicsLinearVelocity(FVector(1800,0,0));
  const FVector BStart=B->GetActorLocation();float Peak=0,MaxDepth=0,MinOrder=10000;int Contacts=0;
  // Probe the actual convex vertices, including bumper and side faces, against
  // the other welded body. This detects intersection hidden by centre-distance tests.
  TArray<FVector> Samples;
  if(Shell)for(const auto& Hull:Shell->GetStaticMesh()->GetBodySetup()->AggGeom.ConvexElems)
      for(const FVector& V:Hull.VertexData)Samples.Add(Hull.GetTransform().TransformPosition(V));
  TArray<TArray<FPlane>> TargetHulls;
  for(const auto& Hull:B->MechanicalParts[0]->GetStaticMesh()->GetBodySetup()->AggGeom.ConvexElems)
  {
   auto& Planes=TargetHulls.AddDefaulted_GetRef();Hull.GetPlanes(Planes);
   FVector Inside=FVector::ZeroVector;for(const auto& V:Hull.VertexData)Inside+=V;Inside/=Hull.VertexData.Num();
   double Phi=-DBL_MAX;for(const auto& Plane:Planes)Phi=FMath::Max(Phi,Plane.PlaneDot(Inside));
   TestTrue(Label+TEXT("penetration probe detects known interior point"),Planes.Num()>=4&&Phi<0);
  }
  for(int I=0;I<FPS*3;++I)
  {
   Tick(1.f/FPS);Peak=FMath::Max(Peak,float(FMath::Max(A->GetVelocity().Size(),B->GetVelocity().Size())));
   const FVector Separation=B->GetActorLocation()-A->GetActorLocation();
   // A hovercraft can ride over the bonnet or slide past the side. Signed X
   // order alone incorrectly calls those non-intersecting paths penetration.
   if(FMath::Abs(Separation.Z)<100&&FMath::Abs(Separation.Y)<140)MinOrder=FMath::Min(MinOrder,float(Separation.X));
   if(I%FMath::Max(1,FPS/30)==0&&FVector::DistSquared(A->GetActorLocation(),B->GetActorLocation())<FMath::Square(800.f))
   {
    for(int J=0;J<Samples.Num();J+=2)
    {
     const FVector Point=B->GetActorTransform().InverseTransformPosition(A->GetActorTransform().TransformPosition(Samples[J]));
     for(const auto& Planes:TargetHulls)
     {
      double Phi=-DBL_MAX;for(const auto& Plane:Planes){Phi=FMath::Max(Phi,Plane.PlaneDot(Point));if(Phi>=0)break;}
      if(Phi<0){MaxDepth=FMath::Max(MaxDepth,float(-Phi));++Contacts;}
     }
    }
   }
  }
  AddInfo(FString::Printf(TEXT("FLEET_CONTACT %sdepth=%.2f peak=%.1f minOrder=%.1f displacement=%.1f samples=%d hits=%d"),*Label,MaxDepth,Peak,MinOrder,FVector::Dist2D(BStart,B->GetActorLocation()),Samples.Num(),Contacts));
  TestTrue(Label+TEXT("no deep body penetration"),MaxDepth<6.f);
  TestTrue(Label+TEXT("target receives contact momentum"),FVector::Dist2D(BStart,B->GetActorLocation())>20);
  TestTrue(Label+TEXT("finite motion without collision energy explosion"),Peak<2600&&!A->GetActorLocation().ContainsNaN()&&!B->GetActorLocation().ContainsNaN());
  if(Angle==0)TestTrue(Label+TEXT("head-on cars cannot pass through each other"),MinOrder>150);
  A->Destroy();B->Destroy();Tick(1.f/FPS);
 }
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWheelDetachRegression,"CrashEscape.IntegratedFleet.DetachedWheelAssemblies",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWheelDetachRegression::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_WheelDetachQA")));
 GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 TArray<TWeakObjectPtr<ACRPanelDebris>> Fragments;
 for(const auto& M:CRMovingFleet::IntegratedModels)
 {
  auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,600),FRotator(12,25,8),P);C->Configure(M.Kind);
  int Expected=0;uint32 Mask=0;
  TMap<UStaticMesh*,FTransform> Before;
  for(int I=0;I<M.Count;++I)if(M.Parts[I].Type==2||M.Parts[I].Type==6)
  {++Expected;Before.Add(C->MechanicalParts[I]->GetStaticMesh(),C->MechanicalParts[I]->GetComponentTransform());if(M.Parts[I].Type==2)Mask|=1u<<I;}
  C->BreakMechanicalParts(Mask|0x80000000u,FVector(400,100,0));
  TestFalse(TEXT("invalid part bits ignored"),(C->DetachedMechanical&0x80000000u)!=0);
  int Actual=0;
  for(TActorIterator<ACRPanelDebris> It(W);It;++It)if(It->GetOwner()==C)
  {
   ++Actual;const auto* Original=Before.Find(It->Mesh->GetStaticMesh());
   TestTrue(TEXT("detached asset matches complete wheel or spring"),Original!=nullptr);
   if(Original)TestTrue(TEXT("part preserves position and orientation at release"),Original->Equals(It->Mesh->GetComponentTransform(),.1f));
   Fragments.Add(*It);
  }
  TestEqual(TEXT("one physical fragment per released component"),Actual,Expected);
  C->BreakMechanicalParts(Mask,FVector::ZeroVector);
  Actual=0;for(TActorIterator<ACRPanelDebris> It(W);It;++It)if(It->GetOwner()==C)++Actual;
  TestEqual(TEXT("repeated damage never duplicates fragments"),Actual,Expected);
  C->RefreshMechanicalParts();
  for(int I=0;I<M.Count;++I)if(M.Parts[I].Type==2||M.Parts[I].Type==6)TestFalse(TEXT("released tyre and paired spring stay hidden"),C->MechanicalParts[I]->IsVisible());
  C->RepairAtGarage();
  for(int I=0;I<M.Count;++I)if(M.Parts[I].Type==2||M.Parts[I].Type==6)TestTrue(TEXT("repair restores complete wheel assembly"),C->MechanicalParts[I]->IsVisible());
  C->Destroy();
 }
 for(int I=0;I<320;++I){++GFrameCounter;W->Tick(LEVELTICK_All,.5f);}
 for(const auto& Fragment:Fragments)TestFalse(TEXT("detached fragments expire within bounded cleanup time"),Fragment.IsValid());
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif


#include "CRRealDynamicsTests.inl"
#include "CRControlTests.inl"
#include "CRResponseTests.inl"
#include "CRDrivingFeelTests.inl"
#include "CRFleetQualityTests.inl"
#include "CRActualPlayTests.inl"
#include "CRContactFeelTests.inl"
