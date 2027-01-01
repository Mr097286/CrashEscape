#include "ProceduralMeshComponent.h"
#include "CRBombShard.h"
#include "CRVehicleContactDiagnostics.h"
#include "Physics/PhysicsInterfaceCore.h"
#include "Chaos/Box.h"
#if WITH_DEV_AUTOMATION_TESTS
namespace CRFleetQA
{
struct FOtherBodies
{
 int Bodies=0,Panels=0,Shards=0;float Nearest=-1;FString NearestBody;
};
inline FOtherBodies OtherBodies(UWorld* W,const ACRVehicle* A,const ACRVehicle* B=nullptr)
{
 FOtherBodies Result;
 for(TActorIterator<AActor> It(W);It;++It)
 {
  if(*It==A||*It==B)continue;
  TInlineComponentArray<UPrimitiveComponent*> Parts;It->GetComponents(Parts);bool Simulated=false;
  for(auto* Part:Parts)if(Part&&Part->IsSimulatingPhysics())
  {
   ++Result.Bodies;Simulated=true;
   const float Distance=FVector::Dist(Part->Bounds.Origin,FVector(550,0,80));
   if(Result.Nearest<0||Distance<Result.Nearest){Result.Nearest=Distance;Result.NearestBody=FString::Printf(TEXT("%s/%s@%s"),*It->GetName(),*Part->GetName(),*Part->Bounds.Origin.ToString());}
  }
  if(Simulated){if(It->IsA<ACRPanelDebris>())++Result.Panels;if(It->IsA<ACRBombShard>())++Result.Shards;}
 }
 return Result;
}
inline FString PairPose(const ACRVehicle* C)
{
 return FString::Printf(TEXT("p=(%s) v=(%s) spin=(%s) up=%.3f grounded=%d missing=%d travel=[%.2f,%.2f,%.2f,%.2f] hp=%.2f tears=%d"),
  *C->GetActorLocation().ToString(),*C->GetVelocity().ToString(),*C->Collision->GetPhysicsAngularVelocityInRadians().ToString(),C->GetActorUpVector().Z,int(C->GroundedWheels),C->MissingMechanicalWheels(),C->WheelTravel[0],C->WheelTravel[1],C->WheelTravel[2],C->WheelTravel[3],C->Health,C->TearFeedbackCount);
}
inline FString ContactState(const ACRVehicle* C)
{
 auto* Root=C->Collision.Get();auto* Belt=C->CabinCollision.Get();int Shapes=-1,SimShapes=0,CarShapes=0,BeltShapes=0;bool CCD=false;FString BeltGeometry;
 FPhysicsCommand::ExecuteRead(Root->BodyInstance.GetPhysicsActor(),[&](const FPhysicsActorHandle& Actor)
 {
  Shapes=FPhysicsInterface::GetNumShapes(Actor);CCD=FPhysicsInterface::IsCcdEnabled(Actor);
  TArray<FPhysicsShapeHandle> Handles;Root->BodyInstance.GetAllShapes_AssumesLocked(Handles);const auto* Welds=Root->BodyInstance.GetCurrentWeldInfo();
  for(const auto& Shape:Handles)
  {
   const bool Sim=FPhysicsInterface::IsSimulationShape(Shape);if(Sim)++SimShapes;
   const auto Filter=FPhysicsInterface::GetShapeFilterData(Shape);if(Sim&&(Filter.GetBlockChannels()&(uint64(1)<<ECC_PhysicsBody)))++CarShapes;
   const auto* Info=Welds?Welds->Find(Shape):nullptr;
   if(Info&&Info->ChildBI==&Belt->BodyInstance)
   {
    ++BeltShapes;const auto Geometry=FPhysicsInterface::GetGeometryCollection(Shape);FVector Half=FVector::ZeroVector;
    if(Geometry.GetType()==ECollisionShapeType::Box){const auto& Box=Geometry.GetBoxGeometry();Half=(FVector(Box.Max())-FVector(Box.Min()))*.5;}
    BeltGeometry+=FString::Printf(TEXT(" local=%s physicalHalf=%s sim=%d filter=%s"),*FPhysicsInterface::GetLocalTransform(Shape).ToString(),*Half.ToString(),int(Sim),*Filter.ToString());
   }
  }
 });
 bool Compiling=false;
#if WITH_EDITOR
 if(UStaticMesh* Mesh=C->MechanicalParts[0]->GetStaticMesh())Compiling=Mesh->IsCompiling();
#endif
 return FString::Printf(TEXT("shapes=%d simShapes=%d carShapes=%d beltShapes=%d ccd=%d requestedCCD=%d rootEnabled=%d rootBody=%d beltEnabled=%d beltBody=%d welded=%d beltRel=%s beltHalf=%s actorRot=%s compiling=%d physical=%s%s"),
  Shapes,SimShapes,CarShapes,BeltShapes,int(CCD),int(Root->BodyInstance.bUseCCD),int(Root->GetCollisionEnabled()),int(Root->GetCollisionResponseToChannel(ECC_PhysicsBody)),int(Belt->GetCollisionEnabled()),int(Belt->GetCollisionResponseToChannel(ECC_PhysicsBody)),int(Belt->IsWelded()),*Belt->GetRelativeTransform().ToString(),*Belt->GetUnscaledBoxExtent().ToString(),*C->GetActorRotation().ToString(),int(Compiling),*Root->BodyInstance.GetUnrealWorldTransform().ToString(),*BeltGeometry);
}
struct FProbe
{
 TArray<FVector> Vertices; TArray<TArray<FPlane>> Hulls;
 void AddMesh(UStaticMeshComponent* Component,const ACRVehicle* Car)
 {
  const FTransform Frame=Component->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform());
  for(const auto& Hull:Component->GetStaticMesh()->GetBodySetup()->AggGeom.ConvexElems)
  {
   const FTransform Local=Hull.GetTransform()*Frame;
   for(const FVector& Vertex:Hull.VertexData)Vertices.Add(Local.TransformPosition(Vertex));
   auto& Planes=Hulls.AddDefaulted_GetRef();TArray<FPlane> Source;Hull.GetPlanes(Source);
   for(const FPlane& Plane:Source)Planes.Add(Plane.TransformBy(Local.ToMatrixWithScale()));
  }
 }
 explicit FProbe(ACRVehicle* Car,bool Visual=false)
 {
  if(Visual){AddMesh(Car->MechanicalParts[0],Car);return;}
  // Measure the contact shapes which actually block another vehicle. The
  // sloping terrain shell intentionally ignores cars; measuring it as if it
  // participated in Chaos contact reports visual overlap as solver failure.
  for(auto* Box:{Car->Collision.Get(),Car->CabinCollision.Get()})
  {
   if(!Box||Box->GetCollisionEnabled()==ECollisionEnabled::NoCollision||Box->GetCollisionResponseToChannel(ECC_PhysicsBody)!=ECR_Block)continue;
   const FTransform Frame=Box->GetComponentTransform().GetRelativeTransform(Car->GetActorTransform());
   const FVector E=Box->GetUnscaledBoxExtent();
   for(int X:{-1,1})for(int Y:{-1,1})for(int Z:{-1,1})Vertices.Add(Frame.TransformPosition(E*FVector(X,Y,Z)));
   auto& Planes=Hulls.AddDefaulted_GetRef();
   for(int Axis=0;Axis<3;++Axis)for(int Sign:{-1,1})
   {
    FVector Normal=FVector::ZeroVector;Normal[Axis]=Sign;
    Planes.Add(FPlane(Normal*E[Axis],Normal).TransformBy(Frame.ToMatrixWithScale()));
   }
  }
  auto* Shell=Car->FindComponentByTag<UStaticMeshComponent>(TEXT("CR_FleetShellCollision"));
  if(Shell&&Shell->GetCollisionEnabled()!=ECollisionEnabled::NoCollision&&Shell->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block)AddMesh(Shell,Car);
 }
 float Depth(const ACRVehicle* A,const ACRVehicle* B,const FProbe& Other)const
 {
  float Result=0;
  for(const FVector& V:Vertices)
  {
   const FVector P=B->GetActorTransform().InverseTransformPosition(A->GetActorTransform().TransformPosition(V));
   for(const auto& Planes:Other.Hulls)
   {
    double Phi=-DBL_MAX;for(const auto& Plane:Planes){Phi=FMath::Max(Phi,Plane.PlaneDot(P));if(Phi>=0)break;}
    if(Phi<0)Result=FMath::Max(Result,float(-Phi));
   }
  }
  return Result;
 }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetPairMatrix,"CrashEscape.FleetQuality.AllPairs",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFleetPairMatrix::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 const bool Baseline=FParse::Param(FCommandLine::Get(),TEXT("CRFleetBaseline"));
 const bool Diagnostics=FParse::Param(FCommandLine::Get(),TEXT("CRFleetDiagnostics"));
 int FPSOnly=0;FParse::Value(FCommandLine::Get(),TEXT("CRFleetFPS="),FPSOnly);
 int OnlyA=-1,OnlyB=-1;FParse::Value(FCommandLine::Get(),TEXT("CRFleetA="),OnlyA);FParse::Value(FCommandLine::Get(),TEXT("CRFleetB="),OnlyB);
 float Speed=1600;FParse::Value(FCommandLine::Get(),TEXT("CRFleetSpeed="),Speed);
 int CaseLimit=0,CaseNumber=0;FParse::Value(FCommandLine::Get(),TEXT("CRFleetCaseLimit="),CaseLimit);
 int Replays=1;FParse::Value(FCommandLine::Get(),TEXT("CRFleetReplays="),Replays);Replays=FMath::Clamp(Replays,1,1000);
 const bool TraceFailures=FParse::Param(FCommandLine::Get(),TEXT("CRFleetTraceFailures"));
 const bool TraceFrames=FParse::Param(FCommandLine::Get(),TEXT("CRFleetTrace"));int TraceA=-1,TraceB=-1;FParse::Value(FCommandLine::Get(),TEXT("CRFleetTraceA="),TraceA);FParse::Value(FCommandLine::Get(),TEXT("CRFleetTraceB="),TraceB);
 for(int Replay=0;Replay<Replays;++Replay)for(int FPS:{30,60,120})for(int A=0;A<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++A)for(int B=0;B<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++B)for(int Angle:{0,45,90})
 {
  if(FPSOnly&&FPS!=FPSOnly)continue;
  if((OnlyA>=0&&A!=OnlyA)||(OnlyB>=0&&B!=OnlyB))continue;
  if(CaseLimit>0&&CaseNumber>=CaseLimit)return true;++CaseNumber;
  const bool TraceCase=TraceFrames&&(TraceA<0||A==TraceA)&&(TraceB<0||B==TraceB);
  TArray<FString> TraceBuffer;auto TraceInfo=[&](FString Message){if(TraceFailures)TraceBuffer.Add(MoveTemp(Message));else AddInfo(Message);};
  const auto Before=Diagnostics?CRFleetQA::OtherBodies(R.W,R.C):CRFleetQA::FOtherBodies{};
  const float Dt=1.f/FPS;R.Spawn(CRMovingFleet::ActiveModels[A].Kind,FPS);auto* C=R.C;
  auto* T=R.W->SpawnActor<ACRVehicle>(FVector(1100,Angle==0?0:60,160),FRotator(0,180-Angle,0),R.P);
  T->Configure(CRMovingFleet::ActiveModels[B].Kind);T->ParkOnGround();T->bCoasting=true;T->Collision->SetEnableGravity(true);
  for(int I=0;I<FPS;++I){C->SetDriveInput(0,0);R.Tick(Dt);}
  const auto StartBodies=Diagnostics?CRFleetQA::OtherBodies(R.W,C,T):CRFleetQA::FOtherBodies{};
  const CRFleetQA::FProbe PA(C),PB(T),VA(C,true),VB(T,true);const float ZA=C->GetActorLocation().Z,ZB=T->GetActorLocation().Z;
  if(TraceCase)
  {
   TraceInfo(FString::Printf(TEXT("FLEET_START case=%d a=%d b=%d angle=%d fps=%d time=%.4f A{%s} B{%s}"),CaseNumber,A,B,Angle,FPS,R.W->GetTimeSeconds(),*CRFleetQA::ContactState(C),*CRFleetQA::ContactState(T)));
#if !UE_BUILD_SHIPPING
   CRVehicleContactDiagnostics::Reset();CRVehicleContactDiagnostics::Observe(C);CRVehicleContactDiagnostics::Observe(T);
   TraceInfo(TEXT("FLEET_HIT_HEADER ")+CRVehicleContactDiagnostics::FHit::CsvHeader());
#endif
  }
  C->CurrentGear=Speed<1000?1:3;C->Collision->SetPhysicsLinearVelocity(FVector(Speed,0,0));
  const float EnergyBefore=.5f*C->Collision->GetMass()*Speed*Speed;
  float Lift=0,MinUp=1,Depth=0,VisualDepth=0,EnergyRatio=0,Gap=0,TargetSpeed=0,TargetSpin=0;bool Hit=false;
  FString PeakState,VisualPeakState;float PeakAt=-1,VisualPeakAt=-1;CRFleetQA::FOtherBodies PeakBodies;
  for(int I=0;I<FPS*3;++I)
  {
#if !UE_BUILD_SHIPPING
   if(TraceCase)CRVehicleContactDiagnostics::SetFrame(I);
#endif
   C->SetDriveInput(0,0);R.Tick(Dt);
#if !UE_BUILD_SHIPPING
   if(TraceCase)for(const auto& Contact:CRVehicleContactDiagnostics::Drain())TraceInfo(FString::Printf(TEXT("FLEET_HIT case=%d a=%d b=%d angle=%d fps=%d %s"),CaseNumber,A,B,Angle,FPS,*Contact.Csv()));
#endif
   if(TraceCase)
   {
    const CRFleetQA::FProbe LiveA(C),LiveB(T);const float LiveDepth=FMath::Max(LiveA.Depth(C,T,LiveB),LiveB.Depth(T,C,LiveA));
    TraceInfo(FString::Printf(TEXT("FLEET_FRAME case=%d a=%d b=%d angle=%d fps=%d frame=%d t=%.4f liveDepth=%.3f A{%s} B{%s} ASHAPE{%s} BSHAPE{%s}"),CaseNumber,A,B,Angle,FPS,I,(I+1)*Dt,LiveDepth,*CRFleetQA::PairPose(C),*CRFleetQA::PairPose(T),*CRFleetQA::ContactState(C),*CRFleetQA::ContactState(T)));
   }
   // A glancing tap can rotate the heavy dozer without translating its
   // centre faster than 30 cm/s. Both forms of transferred motion count.
   Hit|=T->GetVelocity().Size2D()>30||T->Collision->GetPhysicsAngularVelocityInRadians().Size()>.1f;
   TargetSpeed=FMath::Max(TargetSpeed,float(T->GetVelocity().Size2D()));TargetSpin=FMath::Max(TargetSpin,float(T->Collision->GetPhysicsAngularVelocityInRadians().Size()));
   Lift=FMath::Max3(Lift,float(C->GetActorLocation().Z-ZA),float(T->GetActorLocation().Z-ZB));
   MinUp=FMath::Min3(MinUp,float(C->GetActorUpVector().Z),float(T->GetActorUpVector().Z));
   const float KE=.5f*(C->Collision->GetMass()*C->GetVelocity().SizeSquared()+T->Collision->GetMass()*T->GetVelocity().SizeSquared());
   EnergyRatio=FMath::Max(EnergyRatio,KE/EnergyBefore);
   Gap=FVector::Dist2D(C->GetActorLocation(),T->GetActorLocation());
   if(I%FMath::Max(1,FPS/30)==0&&Gap<750)
   {
    const float SampleDepth=FMath::Max(PA.Depth(C,T,PB),PB.Depth(T,C,PA));
    const float SampleVisual=FMath::Max(VA.Depth(C,T,VB),VB.Depth(T,C,VA));
    // Capture only after the first failing sample exists. Healthy frames do
    // no extra physics reads, so observation cannot hide the original event.
    if(SampleDepth>=6.f&&Depth<6.f)
    {
     const CRFleetQA::FProbe LiveA(C),LiveB(T);const float LiveDepth=FMath::Max(LiveA.Depth(C,T,LiveB),LiveB.Depth(T,C,LiveA));
     const auto Others=CRFleetQA::OtherBodies(R.W,C,T);
     AddInfo(FString::Printf(TEXT("FLEET_FIRST_OUTLIER case=%d replay=%d a=%d b=%d angle=%d fps=%d frame=%d t=%.4f snapshotDepth=%.3f liveDepth=%.3f visualDepth=%.3f startZA=%.3f startZB=%.3f others=%d panels=%d shards=%d nearest=%s A{%s} ASHAPE{%s} B{%s} BSHAPE{%s}"),CaseNumber,Replay,A,B,Angle,FPS,I,(I+1)*Dt,SampleDepth,LiveDepth,SampleVisual,ZA,ZB,Others.Bodies,Others.Panels,Others.Shards,*Others.NearestBody,*CRFleetQA::PairPose(C),*CRFleetQA::ContactState(C),*CRFleetQA::PairPose(T),*CRFleetQA::ContactState(T)));
    }
    if(Diagnostics&&(SampleDepth>Depth||PeakState.IsEmpty())){PeakAt=(I+1)*Dt;PeakState=TEXT("A{")+CRFleetQA::PairPose(C)+TEXT("} B{")+CRFleetQA::PairPose(T)+TEXT("}");PeakBodies=CRFleetQA::OtherBodies(R.W,C,T);}
    if(Diagnostics&&(SampleVisual>VisualDepth||VisualPeakState.IsEmpty())){VisualPeakAt=(I+1)*Dt;VisualPeakState=TEXT("A{")+CRFleetQA::PairPose(C)+TEXT("} B{")+CRFleetQA::PairPose(T)+TEXT("}");}
    Depth=FMath::Max(Depth,SampleDepth);VisualDepth=FMath::Max(VisualDepth,SampleVisual);
   }
  }
  if(Depth>=6.f)AddInfo(FString::Printf(TEXT("FLEET_OUTLIER case=%d a=%d b=%d angle=%d fps=%d depth=%.3f visual=%.3f A{%s} B{%s}"),CaseNumber,A,B,Angle,FPS,Depth,VisualDepth,*CRFleetQA::ContactState(C),*CRFleetQA::ContactState(T)));
  // A severe T-bone may legitimately roll a light trike. Exercise the game's
  // existing recovery action in that case; a parking-speed tap must not need it.
  bool Reset=false;if(Speed>=1000&&C->GetActorUpVector().Z<.65f)Reset=C->RecoverUpright();
  const FVector RecoveryStart=C->GetActorLocation();
  for(int I=0;I<FPS*3;++I){C->SetDriveInput(-.75f,.5f);R.Tick(Dt);}
  const float Escape=FVector::Dist2D(RecoveryStart,C->GetActorLocation());
  const FString L=FString::Printf(TEXT("a=%d b=%d angle=%d fps=%d replay=%d case=%d "),A,B,Angle,FPS,Replay,CaseNumber);
  TestTrue(L+TEXT("real contact and no created linear energy"),Hit&&EnergyRatio<1.10f);
  TestTrue(L+TEXT("active contact shapes do not deeply intersect"),!PA.Hulls.IsEmpty()&&!PB.Hulls.IsEmpty()&&Depth<6.f);
  if(!Baseline)
  {
   if(Speed<1000)TestTrue(L+TEXT("light contact stays upright without climbing onto the other car"),Lift<45&&MinUp>.72f);
   else TestTrue(L+TEXT("severe contact remains within vehicle-height excursion"),Lift<160);
   TestTrue(L+TEXT("driver can reverse and steer away after contact"),Escape>180&&C->Health>0);
  }
  AddInfo(FString::Printf(TEXT("FLEET_PAIR %sspeed=%.0f lift=%.2f up=%.3f depth=%.2f visual_depth=%.2f energy=%.3f escape=%.1f hit=%d reset=%d"),*L,Speed,Lift,MinUp,Depth,VisualDepth,EnergyRatio,Escape,Hit,Reset));
  if(OnlyA>=0||!Hit)AddInfo(FString::Printf(TEXT("FLEET_CONTACT %stargetSpeed=%.3f targetSpin=%.4f gap=%.1f"),*L,TargetSpeed,TargetSpin,Gap));
  if(Diagnostics)
  {
   const auto After=CRFleetQA::OtherBodies(R.W,C,T);
   AddInfo(FString::Printf(TEXT("FLEET_DIAGNOSTIC %sfeatures=%d beforeBodies=%d beforePanels=%d beforeShards=%d startBodies=%d startPanels=%d startShards=%d afterBodies=%d afterPanels=%d afterShards=%d startNearest=%.2f startOther=%s peakBodies=%d peakOther=%s"),*L,int(R.S->GameplayFeatures),Before.Bodies,Before.Panels,Before.Shards,StartBodies.Bodies,StartBodies.Panels,StartBodies.Shards,After.Bodies,After.Panels,After.Shards,StartBodies.Nearest,*StartBodies.NearestBody,PeakBodies.Bodies,*PeakBodies.NearestBody));
   AddInfo(FString::Printf(TEXT("FLEET_PEAK %st=%.4f depth=%.3f %s visualT=%.4f visualDepth=%.3f %s"),*L,PeakAt,Depth,*PeakState,VisualPeakAt,VisualDepth,*VisualPeakState));
  }
#if !UE_BUILD_SHIPPING
  if(TraceCase)CRVehicleContactDiagnostics::Reset();
#endif
  if(TraceCase&&TraceFailures&&(Depth>=6.f||VisualDepth>=15.f||EnergyRatio>=1.10f||Lift>=160.f||Escape<=180.f||!Hit))for(const auto& Entry:TraceBuffer)AddInfo(Entry);
  T->Destroy();
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetResponse,"CrashEscape.FleetQuality.ThrottleAndSteering",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFleetResponse::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 for(int FPS:{30,60,120})for(int M=0;M<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++M)
 {
  R.Spawn(CRMovingFleet::ActiveModels[M].Kind,FPS);auto* C=R.C;const float Dt=1.f/FPS;
  float T40=-1,T60=-1,VQuarter=0,V1=0,V3=0,V5=0;
  for(int I=0;I<FPS*8;++I)
  {
   C->SetDriveInput(1,0);R.Tick(Dt);const float V=C->GetVelocity().Size2D()*.036f,T=(I+1)*Dt;
   if(T40<0&&V>=40)T40=T;if(T60<0&&V>=60)T60=T;
   if(I==FMath::CeilToInt(FPS*.25f)-1)VQuarter=V;
   if(I==FPS-1)V1=V;if(I==FPS*3-1)V3=V;if(I==FPS*5-1)V5=V;
  }
  const FString L=FString::Printf(TEXT("model=%d fps=%d "),M,FPS);
  TestTrue(L+TEXT("responsive progressive launch"),T40>0&&T40<3&&T60>0&&T60<6&&VQuarter<25&&V1>FMath::Max(10.f,VQuarter+5.f)&&V3>V1&&V5>V3);
  for(int Sign:{-1,1})
  {
   R.Spawn(CRMovingFleet::ActiveModels[M].Kind,FPS);C=R.C;C->CurrentGear=2;C->Collision->SetPhysicsLinearVelocity(FVector(1250,0,0));
   float Yaw=0,AfterRelease=0,SteerSettled=-1,BodySettled=-1,PeakSlip=0;
   for(int I=0;I<FPS*4;++I)
   {
    const float T=I*Dt;C->SetDriveInput(.35f,T<1.5f?float(Sign):0);R.Tick(Dt);
    const float Rate=C->Collision->GetPhysicsAngularVelocityInRadians().Z;Yaw+=Rate*Dt*Sign;
    if(T>=1.5f){AfterRelease+=FMath::Abs(Rate)*Dt;if(SteerSettled<0&&FMath::Abs(C->FrontSteerAngle)<.5f)SteerSettled=T-1.5f;if(BodySettled<0&&FMath::Abs(Rate)<.08f)BodySettled=T-1.5f;}
    const FVector V=C->GetVelocity();PeakSlip=FMath::Max(PeakSlip,FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(FVector::DotProduct(V,C->GetActorRightVector())),FMath::Max(300.f,FMath::Abs(float(FVector::DotProduct(V,C->GetActorForwardVector())))))));
   }
   TestTrue(L+TEXT("left and right steering respond and centre promptly"),Yaw>.5f&&SteerSettled>=0&&SteerSettled<.35f&&BodySettled>=0&&BodySettled<1&&PeakSlip<20);
   AddInfo(FString::Printf(TEXT("FLEET_RESPONSE %ssign=%d to40=%.3f to60=%.3f v1=%.2f v3=%.2f v5=%.2f yaw=%.3f releaseTurn=%.3f steerReturn=%.3f bodyReturn=%.3f slip=%.2f"),*L,Sign,T40,T60,V1,V3,V5,Yaw,AfterRelease,SteerSettled,BodySettled,PeakSlip));
  }
 }
 return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetRoughRoad,"CrashEscape.FleetQuality.RoughRoadAndDownhill",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFleetRoughRoad::RunTest(const FString&)
{
 CRDynamicsQA::FScene R;
 TArray<AActor*> Bumps;
 for(int I=0;I<5;++I)
 {
  auto* A=R.W->SpawnActor<AActor>();auto* Mesh=NewObject<UProceduralMeshComponent>(A);A->SetRootComponent(Mesh);
  Mesh->SetMobility(EComponentMobility::Static);Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->bUseComplexAsSimpleCollision=true;Mesh->RegisterComponent();
  TArray<FVector> V;TArray<int32> Indices;
  for(int J=0;J<=24;++J)
  {
   const float X=900+I*900+500.f*J/24,Z=(I%2?12.f:18.f)*.5f*(1-FMath::Cos(2*PI*J/24));
   V.Add(FVector(X,-350,Z+.1f));V.Add(FVector(X,350,Z*(I%2?.3f:1.f)+.1f));
   if(J<24){const int N=J*2;Indices.Append({N,N+3,N+2,N,N+1,N+3});}
  }
  Mesh->CreateMeshSection(0,V,Indices,TArray<FVector>(),TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>(),true);Bumps.Add(A);
 }
 for(int FPS:{30,60,120})for(int M=0;M<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++M)
 {
  R.Spawn(CRMovingFleet::ActiveModels[M].Kind,FPS);auto* C=R.C;const float Dt=1.f/FPS;
  C->CurrentGear=2;C->Collision->SetPhysicsLinearVelocity(FVector(1100,0,0));
  float Up=1,Air=0,PeakAir=0,Settled=-1;
  for(int I=0;I<FPS*10;++I)
  {
   C->SetDriveInput(I<FPS*7?.35f:0,0);R.Tick(Dt);
   if(M==7&&FPS==30&&I<100&&I%3==0&&FParse::Param(FCommandLine::Get(),TEXT("CRPhysicsDebug")))
    AddInfo(FString::Printf(TEXT("TRACK_DEBUG t=%.2f pos=%s rot=%s vel=%s spin=%s contacts=%d mass=%.1f com=%s inertia=%s"),I*Dt,*C->GetActorLocation().ToString(),*C->GetActorRotation().ToString(),*C->GetVelocity().ToString(),*C->Collision->GetPhysicsAngularVelocityInRadians().ToString(),C->GroundedWheels,C->Collision->GetMass(),*C->Collision->GetCenterOfMass().ToString(),*C->Collision->GetInertiaTensor().ToString()));
   Up=FMath::Min(Up,float(C->GetActorUpVector().Z));Air=C->GroundedWheels?0:Air+Dt;PeakAir=FMath::Max(PeakAir,Air);
   if(C->GetActorLocation().X>5600&&C->GroundedWheels>=2&&FMath::Abs(C->GetVelocity().Z)<15&&C->Collision->GetPhysicsAngularVelocityInRadians().Size()<.2f&&Settled<0)Settled=(I+1)*Dt;
  }
  const FString L=FString::Printf(TEXT("model=%d fps=%d "),M,FPS);
  TestTrue(L+TEXT("repeated small bumps preserve control and suspension settles"),Up>.75f&&PeakAir<.7f&&Settled>0&&C->Health>C->MaxHealth()*.95f&&C->MissingMechanicalWheels()==0);
  AddInfo(FString::Printf(TEXT("FLEET_ROUGH %sup=%.3f air=%.3f settled=%.2f x=%.1f"),*L,Up,PeakAir,Settled,C->GetActorLocation().X));
 }
 for(auto* A:Bumps)A->Destroy();R.Clear();
 auto* Floor=Cast<UBoxComponent>(R.Floor->GetRootComponent());Floor->SetMobility(EComponentMobility::Movable);Floor->SetWorldRotation(FRotator(-12,0,0));Floor->SetWorldLocation(-Floor->GetUpVector()*25);Floor->SetMobility(EComponentMobility::Static);
 for(int FPS:{30,60,120})for(int M=0;M<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++M)
 {
  R.Spawn(CRMovingFleet::ActiveModels[M].Kind,FPS);auto* C=R.C;const float Dt=1.f/FPS;
  C->SetActorRotation(FRotator(-12,0,0),ETeleportType::TeleportPhysics);C->ParkOnGround();
  for(int I=0;I<FPS;++I){C->SetDriveInput(0,0);R.Tick(Dt);}
  C->CurrentGear=2;C->Collision->SetPhysicsLinearVelocity(Floor->GetForwardVector()*1388.89f);const FVector Start=C->GetActorLocation();float Stop=-1,Up=1;
  for(int I=0;I<FPS*6;++I){C->SetDriveInput(-1,0);R.Tick(Dt);Up=FMath::Min(Up,float(FVector::DotProduct(C->GetActorUpVector(),Floor->GetUpVector())));if(C->GetVelocity().Size()<40){Stop=(I+1)*Dt;break;}}
  const float Metres=FVector::Dist(Start,C->GetActorLocation())*.01f;
  TestTrue(TEXT("all cars can brake downhill from 50 km/h without tipping"),Stop>0&&Stop<5.5f&&Up>.8f&&Metres<45);
  AddInfo(FString::Printf(TEXT("FLEET_DOWNHILL model=%d fps=%d stop=%.3f metres=%.2f up=%.3f"),M,FPS,Stop,Metres,Up));
 }
 return true;
}
#endif
