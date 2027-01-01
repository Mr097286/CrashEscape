#include "CRTyreDynamics.h"
#include "CRDriveProfiles.h"
#include "CRStuntRamp.h"
#include "CRVehicleContactDiagnostics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#if WITH_DEV_AUTOMATION_TESTS
namespace CRDynamicsQA
{
struct FScene
{
 UWorld* W; ACRGameState* S; AActor* Floor; ACRVehicle* C=nullptr; ACRDriver* D=nullptr; AAIController* AI=nullptr;
 FActorSpawnParameters P;
 FScene()
 {
  W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
  S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=100000;S->bLobby=S->bOver=S->bWaitingForHost=false;W->BeginPlay();S->HandleBeginPlay();
  Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(100000,100000,25));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->SetMobility(EComponentMobility::Static);B->SetWorldLocation(FVector(0,0,-25));B->RegisterComponent();
  P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 }
 void Clear(){if(D){D->ExitVehicle(false);D->Destroy();D=nullptr;}if(C){C->Destroy();C=nullptr;}if(AI){AI->Destroy();AI=nullptr;}}
 void Tick(float Dt){++GFrameCounter;W->Tick(LEVELTICK_All,Dt);}
 void Spawn(ECRVehicleKind K,int FPS)
 {
  Clear();Floor->Tags.Reset();C=W->SpawnActor<ACRVehicle>(FVector(0,0,160),FRotator::ZeroRotator,P);C->Configure(K);C->ParkOnGround();
  D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-260,30),FRotator::ZeroRotator,P);AI=W->SpawnActor<AAIController>();AI->Possess(D);D->Enter(C);
  for(int I=0;I<FPS*2;++I){C->SetDriveInput(0,0);Tick(1.f/FPS);}
 }
 ~FScene(){Clear();W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRealDriving,"CrashEscape.Dynamics.FleetBrakingSlalom",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRealDriving::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;float ReferenceSpeed[UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)]={};int Runs=0;
 for(int FPS:{60,20,120})for(int Model=0;Model<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++Model)
 {
  const auto K=CRMovingFleet::ActiveModels[Model].Kind;const float Dt=1.f/FPS;R.Spawn(K,FPS);auto* C=R.C;
  const FString L=FString::Printf(TEXT("model=%d fps=%d "),Model,FPS);
  TestNotNull(L+TEXT("driver entered"),C->Driver.Get());
  float SpeedAtOneSecond=0;
  for(int I=0;I<FPS*5;++I){C->SetDriveInput(1,0);R.Tick(Dt);if(I==FPS-1)SpeedAtOneSecond=C->GetVelocity().Size2D()*.036f;}
  const float Speed=C->GetVelocity().Size2D()*.036f;
  if(FPS==60)ReferenceSpeed[Model]=Speed;else TestTrue(L+TEXT("acceleration consistent across frame rates"),FMath::Abs(Speed-ReferenceSpeed[Model])<FMath::Max(4.f,ReferenceSpeed[Model]*.20f));
  // Top speeds differ by vehicle; the early checkpoint detects instant launch.
  TestTrue(L+TEXT("usable speed within configured governor"),Speed>25&&Speed<C->Speed()*.036f*1.03f);
  TestTrue(L+TEXT("acceleration builds progressively after the first second"),SpeedAtOneSecond>5&&SpeedAtOneSecond<Speed*.70f);
  float MinUp=1,PeakSlip=0;int Air=0;
  for(int I=0;I<FPS*6;++I){const float T=I*Dt;C->SetDriveInput(.55f,FMath::Sin(T*2.f)*.85f);R.Tick(Dt);MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));PeakSlip=FMath::Max(PeakSlip,float(FMath::Abs(FVector::DotProduct(C->GetVelocity(),C->GetActorRightVector()))));if(!C->GroundedWheels)++Air;}
  TestTrue(L+TEXT("normal slalom stays upright"),MinUp>.65f);TestTrue(L+TEXT("slalom maintains support"),Air<FPS*.5f);TestTrue(L+TEXT("no crash damage from steering"),C->Health>C->MaxHealth()*.97f);
  R.Spawn(K,FPS);C=R.C;C->CurrentGear=2;C->Collision->SetPhysicsLinearVelocity(FVector(1388.89f,0,0));const FVector Start=C->GetActorLocation();float Stop=-1,Distance=0;
  for(int I=0;I<FPS*7;++I){C->SetDriveInput(-1,0);R.Tick(Dt);if(C->GetVelocity().Size2D()<40){Stop=(I+1)*Dt;Distance=FVector::Dist2D(Start,C->GetActorLocation())*.01f;break;}}
  TestTrue(L+TEXT("brakes stop from 50 km/h"),Stop>1.f&&Stop<5.f);TestTrue(L+TEXT("finite realistic dry stopping distance"),Distance>7.f&&Distance<35.f);
  AddInfo(FString::Printf(TEXT("DYNAMICS_DRIVE model=%d fps=%d speed5=%.2f minUp=%.3f air=%d slip=%.1f brakeSeconds=%.3f brakeMetres=%.3f"),Model,FPS,Speed,MinUp,Air,PeakSlip,Stop,Distance));++Runs;
 }
 AddInfo(FString::Printf(TEXT("DYNAMICS_DRIVE_RUNS %d"),Runs));return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRealLanding,"CrashEscape.Dynamics.BallisticLanding",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRealLanding::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int FPS:{20,60,120})for(int Model=0;Model<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++Model)
 {
  R.Spawn(CRMovingFleet::ActiveModels[Model].Kind,FPS);auto* C=R.C;const FString L=FString::Printf(TEXT("model=%d fps=%d "),Model,FPS);
  C->SetActorLocationAndRotation(FVector(0,0,1600),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
  const float Dt=1.f/FPS;for(int I=0;I<FPS/2;++I){C->SetDriveInput(0,.8f);R.Tick(Dt);}
  const float Fall=-C->GetVelocity().Z;
  TestTrue(L+TEXT("ordinary vehicle fall uses the 1.5g arcade gravity setting"),FMath::Abs(Fall-FMath::Abs(R.W->GetGravityZ())*1.5f*.5f)<35.f);
  TestTrue(L+TEXT("steering cannot yaw an airborne vehicle"),FMath::Abs(C->Collision->GetPhysicsAngularVelocityInRadians().Z)<.03f);
  for(int I=0;I<FPS*5;++I){C->SetDriveInput(0,0);R.Tick(Dt);}
  TestTrue(L+TEXT("lands upright"),C->GetActorUpVector().Z>.7f);TestTrue(L+TEXT("suspension settles after landing"),C->GroundedWheels>=2&&FMath::Abs(C->GetVelocity().Z)<12.f);
  TestTrue(L+TEXT("finite body position above floor"),!C->GetActorLocation().ContainsNaN()&&C->GetActorLocation().Z>20.f);
  AddInfo(FString::Printf(TEXT("DYNAMICS_LANDING model=%d fps=%d fallHalfSecond=%.2f up=%.3f vz=%.2f contacts=%d"),Model,FPS,Fall,C->GetActorUpVector().Z,C->GetVelocity().Z,C->GroundedWheels));
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRealSurfaces,"CrashEscape.Dynamics.SurfaceTraction",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRealSurfaces::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int Model=0;Model<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++Model)
 {
  float Stops[4]={};
  for(int Surface=0;Surface<4;++Surface)
  {
   R.Spawn(CRMovingFleet::ActiveModels[Model].Kind,60);auto* C=R.C;
   if(Surface==1)R.Floor->Tags.Add(TEXT("CR_SurfaceDirt"));if(Surface==2)R.Floor->Tags.Add(TEXT("CR_SurfaceMud"));if(Surface==3)C->OilUntil=R.S->GetServerWorldTimeSeconds()+30;
   C->CurrentGear=2;C->Collision->SetPhysicsLinearVelocity(FVector(1388.89f,0,0));const FVector Start=C->GetActorLocation();bool Stopped=false;
   for(int I=0;I<60*15;++I){C->SetDriveInput(-1,0);R.Tick(1.f/60);if(C->GetVelocity().Size2D()<40){Stopped=true;break;}}
   Stops[Surface]=FVector::Dist2D(Start,C->GetActorLocation())*.01f;TestTrue(TEXT("every surface remains controllable and can stop"),Stopped);
  }
  TestTrue(TEXT("dirt braking longer than road"),Stops[1]>Stops[0]*1.1f);TestTrue(TEXT("mud braking longer than dirt"),Stops[2]>Stops[1]*1.25f);TestTrue(TEXT("oil substantially reduces braking grip"),Stops[3]>Stops[0]*2.5f);
  AddInfo(FString::Printf(TEXT("DYNAMICS_SURFACE model=%d asphalt=%.2fm dirt=%.2fm mud=%.2fm oil=%.2fm"),Model,Stops[0],Stops[1],Stops[2],Stops[3]));
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRealRamps,"CrashEscape.Dynamics.RampAndLanding",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRealRamps::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 const bool Trace=FParse::Param(FCommandLine::Get(),TEXT("CRRampTrace"));
#if !UE_BUILD_SHIPPING
 FString HullFile;
 if(FParse::Value(FCommandLine::Get(),TEXT("CRRampHullVertices="),HullFile))
 {
  const bool Replaced=CRVehicleContactDiagnostics::ReplaceMirageHullForQA(HullFile);
  TestTrue(TEXT("Transient Mirage hull cooks before ramp test"),Replaced);
  if(!Replaced)return false;
 }
#endif
 int32 OnlyKind=INDEX_NONE,OnlyFPS=INDEX_NONE,Trials=0;
 FParse::Value(FCommandLine::Get(),TEXT("CRRampKind="),OnlyKind);
 FParse::Value(FCommandLine::Get(),TEXT("CRRampFPS="),OnlyFPS);
 auto* Ramp=R.W->SpawnActorDeferred<ACRStuntRamp>(ACRStuntRamp::StaticClass(),FTransform(FVector(0,0,1)));
 Ramp->Length=1500;Ramp->Width=1800;Ramp->Height=250;Ramp->FinishSpawning(FTransform(FVector(0,0,1)));
 for(int FPS:{20,60,120})for(int Model=0;Model<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++Model)
 {
  const auto Kind=CRMovingFleet::ActiveModels[Model].Kind;
  if((OnlyKind!=INDEX_NONE&&int32(Kind)!=OnlyKind)||(OnlyFPS!=INDEX_NONE&&FPS!=OnlyFPS))continue;
  ++Trials;R.Spawn(Kind,FPS);auto* C=R.C;
  if(Trace)C->Tags.AddUnique(TEXT("CR_RampTrace"));
  auto TraceFrame=[&](const TCHAR* Stage,int32 Frame)
  {
   if(!Trace)return;
   const FVector Pos=C->GetActorLocation(),V=C->GetVelocity();const FRotator Pose=C->GetActorRotation();
   AddInfo(FString::Printf(TEXT("RAMP_FRAME kind=%d fps=%d stage=%s frame=%d global=%llu time=%.6f x=%.3f y=%.3f z=%.3f vx=%.3f vy=%.3f vz=%.3f pitch=%.3f roll=%.3f up=%.5f contacts=%d wheel0=%.3f wheel1=%.3f wheel2=%.3f wheel3=%.3f"),
    int32(Kind),FPS,Stage,Frame,GFrameCounter,R.W->GetTimeSeconds(),Pos.X,Pos.Y,Pos.Z,V.X,V.Y,V.Z,Pose.Pitch,Pose.Roll,C->GetActorUpVector().Z,C->GroundedWheels,C->WheelTravel[0],C->WheelTravel[1],C->WheelTravel[2],C->WheelTravel[3]));
  };
  // Spawn() settles at origin; reposition onto the flat run-up, not inside the ramp.
  C->SetActorLocationAndRotation(FVector(-2500,0,180),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);C->ParkOnGround();
  TraceFrame(TEXT("placed"),-1);
  for(int I=0;I<FPS;++I){C->SetDriveInput(0,0);R.Tick(1.f/FPS);TraceFrame(TEXT("settle"),I);}
  C->CurrentGear=3;C->Collision->SetPhysicsLinearVelocity(FVector(1800,0,0));
  bool Flew=false,Landed=false;float MinUp=1,MaxZ=0,AirTime=0,Takeoff=0;FRotator WorstPose=FRotator::ZeroRotator;
  int32 Departures=0;uint8 PreviousContacts=C->GroundedWheels;
  FVector PreviousPos=C->GetActorLocation(),PreviousVelocity=C->GetVelocity();
  float FirstDepartureX=0,FirstDepartureVz=0;
  TraceFrame(TEXT("runup"),-1);
  for(int I=0;I<FPS*7;++I)
  {
   C->SetDriveInput(.25f,0);R.Tick(1.f/FPS);const FVector Pos=C->GetActorLocation();
   TraceFrame(TEXT("drive"),I);
   if(Trace&&PreviousContacts>0&&C->GroundedWheels==0)
   {
    ++Departures;if(Departures==1){FirstDepartureX=Pos.X;FirstDepartureVz=C->GetVelocity().Z;}
    AddInfo(FString::Printf(TEXT("RAMP_DEPARTURE kind=%d fps=%d frame=%d event=%d previous_x=%.3f previous_z=%.3f previous_vz=%.3f previous_contacts=%d x=%.3f z=%.3f vz=%.3f legacy_x_gate=%d"),
     int32(Kind),FPS,I,Departures,PreviousPos.X,PreviousPos.Z,PreviousVelocity.Z,PreviousContacts,Pos.X,Pos.Z,C->GetVelocity().Z,Pos.X>1200));
   }
   if(Trace&&PreviousContacts==0&&C->GroundedWheels>0)
    AddInfo(FString::Printf(TEXT("RAMP_SUPPORT_RETURN kind=%d fps=%d frame=%d x=%.3f z=%.3f vz=%.3f contacts=%d"),int32(Kind),FPS,I,Pos.X,Pos.Z,C->GetVelocity().Z,C->GroundedWheels));
   PreviousContacts=C->GroundedWheels;PreviousPos=Pos;PreviousVelocity=C->GetVelocity();
   if(!Flew&&C->GroundedWheels==0&&Pos.X>1200)
   {
    Flew=true;Takeoff=C->GetVelocity().Z;
    if(Trace)AddInfo(FString::Printf(TEXT("RAMP_LEGACY_SAMPLE kind=%d fps=%d frame=%d x=%.3f z=%.3f vz=%.3f departures=%d"),int32(Kind),FPS,I,Pos.X,Pos.Z,Takeoff,Departures));
   }
   if(Flew&&!Landed){AirTime+=1.f/FPS;if(C->GroundedWheels>=2&&Pos.X>1750)Landed=true;}
   MaxZ=FMath::Max(MaxZ,float(Pos.Z));if(C->GetActorUpVector().Z<MinUp){MinUp=C->GetActorUpVector().Z;WorstPose=C->GetActorRotation();}
  }
  const FString L=FString::Printf(TEXT("model=%d kind=%d fps=%d "),Model,int32(Kind),FPS);
  if(Trace)AddInfo(FString::Printf(TEXT("RAMP_GATE_COMPARE kind=%d fps=%d first_departure_x=%.3f first_departure_vz=%.3f departure_count=%d legacy_takeoff=%.3f"),int32(Kind),FPS,FirstDepartureX,FirstDepartureVz,Departures,Takeoff));
  TestTrue(L+TEXT("ramp produces a real jump"),Flew&&Takeoff>70&&MaxZ>300);
  TestTrue(L+TEXT("jump returns to road"),Landed&&AirTime>.25f&&AirTime<3.f);
  TestTrue(L+TEXT("straight jump stays upright"),MinUp>.55f);
  TestTrue(L+TEXT("normal ramp leaves chassis intact"),C->Health>C->MaxHealth()*.90f);
  AddInfo(FString::Printf(TEXT("DYNAMICS_RAMP model=%d fps=%d takeoff=%.1f maxZ=%.1f air=%.2f minUp=%.3f hp=%.1f worstPitch=%.2f worstRoll=%.2f finalUp=%.3f"),Model,FPS,Takeoff,MaxZ,AirTime,MinUp,C->Health,WorstPose.Pitch,WorstPose.Roll,C->GetActorUpVector().Z));
 }
 TestTrue(TEXT("Ramp filters select at least one active vehicle and supported FPS"),Trials>0);
 if(OnlyKind==INDEX_NONE&&OnlyFPS==INDEX_NONE)TestEqual(TEXT("Ramp covers every active car at all three frame rates"),Trials,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels))*3);
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRealWall,"CrashEscape.Dynamics.HighSpeedWall",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRealWall::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 auto* Wall=R.W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Wall);Wall->SetRootComponent(B);B->SetBoxExtent(FVector(2,5000,500));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->SetMobility(EComponentMobility::Static);B->SetWorldLocation(FVector(1600,0,500));B->RegisterComponent();
 for(int FPS:{20,60,120})for(int Model=0;Model<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++Model)
 {
  R.Spawn(CRMovingFleet::ActiveModels[Model].Kind,FPS);auto* C=R.C;TestTrue(TEXT("wall located ahead of vehicle"),B->GetComponentLocation().X>1500);C->Collision->SetPhysicsLinearVelocity(FVector(3000,0,0));float MaxX=0,Peak=0;
  for(int I=0;I<FPS*3;++I){C->SetDriveInput(0,0);R.Tick(1.f/FPS);MaxX=FMath::Max(MaxX,float(C->GetActorLocation().X));Peak=FMath::Max(Peak,float(C->GetVelocity().Size()));}
  const FString L=FString::Printf(TEXT("model=%d fps=%d "),Model,FPS);
  TestTrue(L+TEXT("CCD prevents crossing a 4 cm wall at 108 km/h"),MaxX<1550&&MaxX>800);
  TestTrue(L+TEXT("impact cannot create excess speed"),Peak<3150);
  TestTrue(L+TEXT("collision leaves a finite stable state"),!C->GetActorLocation().ContainsNaN()&&C->GetVelocity().Size()<350);
  AddInfo(FString::Printf(TEXT("DYNAMICS_WALL model=%d fps=%d maxX=%.2f peak=%.2f finalSpeed=%.2f"),Model,FPS,MaxX,Peak,C->GetVelocity().Size()));
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRCoupeRoles,"CrashEscape.Dynamics.CoupeRoles",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRCoupeRoles::RunTest(const FString&)
{
    CRDynamicsQA::FScene Scene;
    const bool Trace=FParse::Param(FCommandLine::Get(),TEXT("CRCoupeTrace"));
    for(const int32 FPS : {30,60,120})
    {
        const float Dt=1.f/FPS;
        float MuscleLaunch=0,MuscleCruise=0,MuscleTurn=0,MuscleMass=0;
        for(const auto Kind : {ECRVehicleKind::Muscle,ECRVehicleKind::Barracuda})
        {
            Scene.Spawn(Kind,FPS);
            auto* Car=Scene.C;
            const float Mass=Car->Collision->GetMass();
            float At60=0,Cruise=0;
            for(int32 Frame=0;Frame<16*FPS;++Frame)
            {
                Car->SetDriveInput(1,0);Scene.Tick(Dt);
                const float Speed=Car->GetVelocity().Size2D()*.036f;
                if(!At60&&Speed>=60)At60=(Frame+1)*Dt;
                if(Frame>=15*FPS)Cruise+=Speed/FPS;
            }
            Scene.Spawn(Kind,FPS);Car=Scene.C;
            Car->CurrentGear=3;Car->Collision->SetPhysicsLinearVelocity(FVector(1250,0,0));
            const float InitialYaw=Car->GetActorRotation().Yaw;
            if(Trace)Car->Tags.AddUnique(TEXT("CR_CoupeTrace"));
            float QuarterTurn=0,HalfTurn=0,MeanSpeed=0,PeakSlip=0;
            for(int32 Frame=0;Frame<FPS;++Frame)
            {
                Car->SetDriveInput(.32f,.8f);Scene.Tick(Dt);
                const FVector V=Car->GetVelocity();
                const float ForwardSpeed=FVector::DotProduct(V,Car->GetActorForwardVector());
                if(Trace)
                {
                    const float SideSpeed=FVector::DotProduct(V,Car->GetActorRightVector());
                    const float Slip=FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(SideSpeed),FMath::Max(200.f,FMath::Abs(ForwardSpeed))));
                    AddInfo(FString::Printf(TEXT("COUPE_FRAME kind=%d fps=%d frame=%d global=%llu time=%.6f yaw=%.6f yaw_rate=%.6f forward=%.6f side=%.6f slip=%.6f rack=%.6f up=%.6f contacts=%d"),
                        int32(Kind),FPS,Frame,GFrameCounter,Scene.W->GetTimeSeconds(),Car->GetActorRotation().Yaw,Car->Collision->GetPhysicsAngularVelocityInRadians().Z,ForwardSpeed,SideSpeed,Slip,Car->FrontSteerAngle,Car->GetActorUpVector().Z,Car->GroundedWheels));
                }
                MeanSpeed+=V.Size2D()*.036f/FPS;
                PeakSlip=FMath::Max(PeakSlip,FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(float(FVector::DotProduct(V,Car->GetActorRightVector()))),FMath::Max(200.f,FMath::Abs(ForwardSpeed)))));
                if(Frame==FPS/4-1)QuarterTurn=FMath::Abs(FMath::FindDeltaAngleDegrees(InitialYaw,float(Car->GetActorRotation().Yaw)));
                if(Frame==FPS/2-1)HalfTurn=FMath::Abs(FMath::FindDeltaAngleDegrees(InitialYaw,float(Car->GetActorRotation().Yaw)));
            }
            const float Turn=FMath::Abs(FMath::FindDeltaAngleDegrees(InitialYaw,float(Car->GetActorRotation().Yaw)));
            AddInfo(FString::Printf(TEXT("COUPE_ROLE kind=%d fps=%d kg=%.0f zero60=%.3f cruise=%.2f turn=%.2f quarterTurn=%.2f halfTurn=%.2f meanTurnKmh=%.2f endTurnKmh=%.2f endRack=%.2f peakSlip=%.2f"),int32(Kind),FPS,Mass,At60,Cruise,Turn,QuarterTurn,HalfTurn,MeanSpeed,Car->GetVelocity().Size2D()*.036f,Car->FrontSteerAngle,PeakSlip));
            TestTrue(TEXT("both cars launch, turn and stay upright"),At60>0&&Turn>12&&Car->GetActorUpVector().Z>.85);
            if(Kind==ECRVehicleKind::Muscle)
            {
                MuscleLaunch=At60;MuscleCruise=Cruise;MuscleTurn=Turn;MuscleMass=Mass;
            }
            else
            {
                TestTrue(TEXT("visible mass difference in the actual Chaos assembly"),MuscleMass>Mass*1.20f);
                TestTrue(TEXT("muscle car pulls ahead off the line"),MuscleLaunch+.20f<At60);
                TestTrue(TEXT("Barracuda gains on long straights"),Cruise>MuscleCruise+10.f);
                TestTrue(TEXT("Barracuda changes heading faster on matching inputs"),Turn>MuscleTurn+2.f);
            }
        }
    }
    return true;
}

#endif
