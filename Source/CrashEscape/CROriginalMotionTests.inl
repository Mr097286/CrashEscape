#include "CRVehicleUnderbody.h"
#include "ProceduralMeshComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCROriginalMotionTest,"CrashEscape.OriginalMotion.AuthoredAssembly",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCROriginalMotionTest::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 int Wheels=0,ExpectedWheels=0,Cars=0;
 // Source identity comes from the current model declaration; the playable roster
 // deliberately includes both OriginalMotion restorations and later supplied cars.
 for(const auto& M:CRMovingFleet::ActiveModels)
 {
  auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,500),FRotator::ZeroRotator,P);C->Configure(M.Kind);
  const FString Label=FString::Printf(TEXT("kind=%d "),int(M.Kind));
  TestTrue(Label+TEXT("authored assembly loads"),C->HasMechanicalModel());
  int32 ModelWheels=0;
  for(int I=0;I<M.Count;++I)
  {
   if(!TestTrue(Label+TEXT("declared mechanical component exists"),C->MechanicalParts.IsValidIndex(I)))continue;
   auto* Part=C->MechanicalParts[I].Get();UStaticMesh* Mesh=Part->GetStaticMesh();if(!TestNotNull(Label+TEXT("declared part mesh"),Mesh))continue;
   TestEqual(Label+TEXT("declared source asset is retained"),Mesh->GetPathName(),FString(M.Parts[I].Path));
   TestTrue(Label+TEXT("authored pivot retained, no widened axle"),Part->GetRelativeLocation().Equals(M.Parts[I].Offset,.01));
   TestTrue(Label+TEXT("source part dimensions retained"),Part->GetRelativeScale3D().Equals(FVector::OneVector,.001));
   for(const auto& Mat:Mesh->GetStaticMaterials())TestTrue(Label+TEXT("solid surfaces remain opaque"),Mat.MaterialInterface&&Mat.MaterialInterface->GetBlendMode()==BLEND_Opaque);
   if(M.Parts[I].Type==2)
   {
    ++ExpectedWheels;++Wheels;
    TestTrue(Label+TEXT("each authored rotating wheel is initially visible"),Part->IsVisible());
    for(int32 Link=0;Link<3;++Link)
    {
     const int32 Index=ModelWheels*3+Link;
     if(TestTrue(Label+TEXT("wheel support component exists"),C->WheelJoints.IsValidIndex(Index)))
     {
      const auto* Joint=C->WheelJoints[Index].Get();
      TestTrue(Label+TEXT("installed wheel support is visible without gameplay collision"),Joint->IsVisible()&&Joint->GetStaticMesh()&&Joint->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
     }
    }
    for(int32 Element=0;Element<2;++Element)
    {
     const int32 Index=ModelWheels*2+Element;
     if(TestTrue(Label+TEXT("brake component exists"),C->WheelBrakes.IsValidIndex(Index)))
     {
      const auto* Brake=C->WheelBrakes[Index].Get();
      TestTrue(Label+TEXT("installed brake is visible without extra collision"),Brake->IsVisible()&&Brake->GetStaticMesh()&&Brake->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
     }
    }
    ++ModelWheels;
   }
  }
  TestEqual(Label+TEXT("physical wheel capability matches authored rotating parts"),C->WheelCount(),ModelWheels);
  if(const auto* Interior=C->FindComponentByTag<UProceduralMeshComponent>(CRVehicleUnderbody::InteriorTag))
   TestFalse(Label+TEXT("undamaged source exterior has no visible replacement damage interior"),Interior->IsVisible());
  // Damage-only opaque wells, repair and buffer reuse have their own active-roster
  // contract in CrashEscape.Damage.FleetInteriorCoverage.
  C->Destroy();++Cars;
 }
 // Archived integrated assets remain loadable by stable ID even though saved
 // player maps remap them. Preserve their source and special-motion invariants.
 int32 Archived=0;
 for(const auto& M:CRMovingFleet::IntegratedModels)if(!CRMovingFleet::IsSelectable(int32(M.Kind)))
 {
  auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,500),FRotator::ZeroRotator,P);C->Configure(M.Kind);
  const FString Label=FString::Printf(TEXT("archived kind=%d "),int32(M.Kind));
  TestTrue(Label+TEXT("archived authored assembly still loads"),C->HasMechanicalModel());
  for(int32 I=0;I<M.Count;++I)
  {
   auto* Part=C->MechanicalParts[I].Get();UStaticMesh* Mesh=Part->GetStaticMesh();if(!TestNotNull(Label+TEXT("declared source part"),Mesh))continue;
   TestEqual(Label+TEXT("declared source asset retained"),Mesh->GetPathName(),FString(M.Parts[I].Path));
   TestTrue(Label+TEXT("authored pivot retained"),Part->GetRelativeLocation().Equals(M.Parts[I].Offset,.01));
   TestTrue(Label+TEXT("source dimensions retained"),Part->GetRelativeScale3D().Equals(FVector::OneVector,.001));
   for(const auto& Mat:Mesh->GetStaticMaterials())TestTrue(Label+TEXT("solid surfaces remain opaque"),Mat.MaterialInterface&&Mat.MaterialInterface->GetBlendMode()==BLEND_Opaque);
   if(M.Parts[I].Type==4)
   {
    TestFalse(Label+TEXT("static belt hidden behind moving links"),Part->IsVisible());
    TestEqual(Label+TEXT("closed rigid track source triangles retained"),Mesh->GetNumTriangles(0),2592);
   }
   if(M.Parts[I].Type==3)
   {
    auto* D=W->SpawnActor<ACRDriver>();C->Driver=D;C->AnimateMechanicalParts(.1f);
    TestTrue(Label+TEXT("fan rotates about rear longitudinal shaft"),FMath::Abs(Part->GetRelativeRotation().Roll)>1.f&&FMath::Abs(Part->GetRelativeRotation().Pitch)<.01f);
    C->Driver=nullptr;D->Destroy();
   }
  }
  if(M.Kind==ECRVehicleKind::Ram)
  {
   TestTrue(TEXT("archived rigid links visible"),C->TrackLinks->IsVisible());TestEqual(TEXT("archived 64 moving links"),C->TrackLinks->GetInstanceCount(),64);
   if(TestEqual(TEXT("archived four separate roller faces"),C->TrackRollers.Num(),4))
   {
    const FQuat RollerBefore=C->TrackRollers[0]->GetRelativeRotation().Quaternion();FTransform Before,After,Reverse;
    C->TrackLinks->GetInstanceTransform(0,Before);C->Collision->SetPhysicsLinearVelocity(FVector(160,0,0));C->AnimateSpecialMotion(.1f);C->TrackLinks->GetInstanceTransform(0,After);
    TestTrue(TEXT("archived roller rotates with belt"),!C->TrackRollers[0]->GetRelativeRotation().Quaternion().Equals(RollerBefore,.001));
    TestTrue(TEXT("archived link moves with driving speed"),FVector::Dist(Before.GetLocation(),After.GetLocation())>10);
    C->Collision->SetPhysicsLinearVelocity(FVector(-160,0,0));C->AnimateSpecialMotion(.1f);C->TrackLinks->GetInstanceTransform(0,Reverse);
    TestTrue(TEXT("archived reverse returns link along circuit"),Reverse.GetLocation().Equals(Before.GetLocation(),.1));
   }
  }
  C->Destroy();++Archived;
 }
 AddInfo(FString::Printf(TEXT("ARCHIVED_AUTHORED_ASSEMBLY cars=%d"),Archived));

 // Compute coverage independently of asset load success: a missing part cannot
 // shrink the expected roster simply by failing to load above.
 ExpectedWheels=0;for(const auto& M:CRMovingFleet::ActiveModels)for(int32 I=0;I<M.Count;++I)ExpectedWheels+=M.Parts[I].Type==2;
 TestEqual(TEXT("every active authored assembly inspected"),Cars,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
 TestEqual(TEXT("every active authored wheel inspected"),Wheels,ExpectedWheels);
 AddInfo(FString::Printf(TEXT("ACTIVE_AUTHORED_ASSEMBLY cars=%d wheels=%d"),Cars,Wheels));
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRWheelClosedShellTest,"CrashEscape.OriginalMotion.ClosedWheelShells",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRWheelClosedShellTest::RunTest(const FString&)
{
 int Wheels=0;
 for(const auto& M:CRMovingFleet::IntegratedModels)if(FString(M.Parts[0].Path).Contains(TEXT("/OriginalMotion/")))for(int I=0;I<M.Count;++I)if(M.Parts[I].Type==2)
 {
  auto* Mesh=LoadObject<UStaticMesh>(nullptr,M.Parts[I].Path);
  if(!TestTrue(TEXT("wheel render surface exists"),Mesh&&Mesh->GetRenderData()&&Mesh->GetRenderData()->LODResources.Num()))continue;
  const auto& L=Mesh->GetRenderData()->LODResources[0];const auto& VB=L.VertexBuffers.PositionVertexBuffer;const auto Indices=L.IndexBuffer.GetArrayView();
  TMap<FIntVector,uint32> Positions;TArray<uint32> Weld;Weld.SetNum(VB.GetNumVertices());float MaxRadius=0;
  for(uint32 V=0;V<VB.GetNumVertices();++V)
  {
   const auto P=VB.VertexPosition(V);MaxRadius=FMath::Max(MaxRadius,FMath::Sqrt(P.X*P.X+P.Z*P.Z));
   const FIntVector Key(FMath::RoundToInt(P.X*1000),FMath::RoundToInt(P.Y*1000),FMath::RoundToInt(P.Z*1000));
   if(const auto* Found=Positions.Find(Key))Weld[V]=*Found;else{Weld[V]=Positions.Num();Positions.Add(Key,Weld[V]);}
  }
  TMap<uint64,int32> Edges;
  for(int T=0;T+2<Indices.Num();T+=3)
  {
   const uint32 V[3]={Weld[Indices[T]],Weld[Indices[T+1]],Weld[Indices[T+2]]};if(V[0]==V[1]||V[1]==V[2]||V[0]==V[2])continue;
   for(int J=0;J<3;++J){uint32 A=V[J],B=V[(J+1)%3];if(A>B)Swap(A,B);++Edges.FindOrAdd((uint64(A)<<32)|B);}
  }
  int Open=0;TMap<uint32,TArray<uint32>> Boundary;
  for(const auto& E:Edges)if(E.Value==1){++Open;const uint32 A=uint32(E.Key>>32),B=uint32(E.Key);Boundary.FindOrAdd(A).Add(B);Boundary.FindOrAdd(B).Add(A);}
  TArray<FVector> WeldPositions;WeldPositions.SetNum(Positions.Num());for(const auto& P:Positions)WeldPositions[P.Value]=FVector(P.Key)/1000.;
  TSet<uint32> Pending;for(const auto& E:Boundary)Pending.Add(E.Key);
  int VisibleSeams=0;double MaxSeamWidth=0;
  while(Pending.Num())
  {
   TArray<uint32> Queue,Group;const uint32 Start=*Pending.CreateConstIterator();Queue.Add(Start);Pending.Remove(Start);
   while(Queue.Num()){const uint32 V=Queue.Pop(EAllowShrinking::No);Group.Add(V);for(uint32 N:Boundary[V])if(Pending.Remove(N))Queue.Add(N);}
   FVector A=WeldPositions[Group[0]],B=A;double Longest=0;
   for(uint32 J:Group)for(uint32 K:Group){const double D=FVector::DistSquared(WeldPositions[J],WeldPositions[K]);if(D>Longest){Longest=D;A=WeldPositions[J];B=WeldPositions[K];}}
   double Width=0;for(uint32 J:Group)Width=FMath::Max(Width,double(FMath::PointDistToSegment(WeldPositions[J],A,B)));
   MaxSeamWidth=FMath::Max(MaxSeamWidth,Width);
   // FBX removes near-degenerate scan triangles even with degeneracy removal
   // disabled. Ignore only sub-0.2-mm slivers, backed by the opaque inner skin.
   // A real open sidewall is centimetres wide and must still fail this check.
   VisibleSeams+=Width>.02;
  }
  const FString Label=FString::Printf(TEXT("kind=%d wheel=%d "),int(M.Kind),I);
  TestEqual(Label+TEXT("no open render-mesh seams wider than 0.2 mm"),VisibleSeams,0);
  TestTrue(Label+TEXT("no suspension shards rotating outside tyre envelope"),MaxRadius<=M.Parts[I].Radius*1.05f+.02f);
  TestTrue(Label+TEXT("no chassis-length axle rotates with tyre"),Mesh->GetBoundingBox().GetSize().Y<=M.Parts[I].Radius*1.8f);
  AddInfo(Label+FString::Printf(TEXT("raw_boundary_edges=%d max_seam_width_cm=%.6f visible_seams=%d radius=%.2f nominal=%.2f"),Open,MaxSeamWidth,VisibleSeams,MaxRadius,M.Parts[I].Radius));++Wheels;
 }
 // Detached rear tyre must not leave loose rubber rings on the tricycle forks.
 for(const auto& M:CRMovingFleet::IntegratedModels)if(FString(M.Parts[0].Path).Contains(TEXT("/RedTricycleBuggy/")))
 {
  const auto& Rear=M.Parts[3];auto* Body=LoadObject<UStaticMesh>(nullptr,M.Parts[0].Path);
  if(TestTrue(TEXT("tricycle body render surface exists"),Body&&Body->GetRenderData()&&Body->GetRenderData()->LODResources.Num()))
  {
   const auto& V=Body->GetRenderData()->LODResources[0].VertexBuffers.PositionVertexBuffer;int Remnants=0;
   for(uint32 I=0;I<V.GetNumVertices();++I)
   {
    const FVector P=FVector(V.VertexPosition(I))-Rear.Offset;const double R=Rear.Radius;
    Remnants+=P.X<0&&P.Z<-.2*R&&FMath::Abs(P.Y)>.45*R&&FMath::Abs(P.Y)<.72*R&&P.X*P.X+P.Z*P.Z<1.21*R*R;
   }
   TestEqual(TEXT("no stationary rubber bands behind detached rear axle"),Remnants,0);
  }
 }
 TestEqual(TEXT("all wheel surfaces checked after Unreal import"),Wheels,35);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRStationaryTyreTest,"CrashEscape.OriginalMotion.NoStationaryTyreFragments",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRStationaryTyreTest::RunTest(const FString&)
{
 int Wheels=0;
 for(const auto& M:CRMovingFleet::IntegratedModels)if(FString(M.Parts[0].Path).Contains(TEXT("/OriginalMotion/")))
 {
  auto* Body=LoadObject<UStaticMesh>(nullptr,M.Parts[0].Path);
  if(!TestTrue(TEXT("body available for wheel-off inspection"),Body&&Body->GetRenderData()&&Body->GetRenderData()->LODResources.Num()))continue;
  const auto& B=Body->GetRenderData()->LODResources[0];const auto& V=B.VertexBuffers.PositionVertexBuffer;const auto Indices=B.IndexBuffer.GetArrayView();
  for(int J=0;J<M.Count;++J)if(M.Parts[J].Type==2)
  {
   auto* Tyre=LoadObject<UStaticMesh>(nullptr,M.Parts[J].Path);if(!Tyre)continue;
   const float R=M.Parts[J].Radius;const FBox Bounds=Tyre->GetBoundingBox();
   int FixedTread=0;
   for(int T=0;T+2<Indices.Num();T+=3)
   {
    const FVector P=(FVector(V.VertexPosition(Indices[T]))+FVector(V.VertexPosition(Indices[T+1]))+FVector(V.VertexPosition(Indices[T+2])))/3.-M.Parts[J].Offset;
    const double Radial=FMath::Sqrt(P.X*P.X+P.Z*P.Z);
    // The exposed lower tread annulus belongs entirely to the detachable tyre.
    // Axles/hubs are nearer the centre; arches and springs are above this zone.
    FixedTread+=P.Z<-.35*R&&Radial>.75*R&&Radial<1.01*R&&P.Y>Bounds.Min.Y+.03*R&&P.Y<Bounds.Max.Y-.03*R;
   }
   const FString Label=FString::Printf(TEXT("kind=%d wheel=%d"),int(M.Kind),J);
   TestEqual(Label+TEXT(" no tyre tread remains on fixed chassis after detachment"),FixedTread,0);++Wheels;
  }
 }
 TestEqual(TEXT("all 35 wheel locations inspected on stationary bodies"),Wheels,35);return true;
}
#endif
