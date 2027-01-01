#include "CRConceptRoute.h"
#include "CRPassBomb.h"
#include "ProceduralMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPolishRegression,"CrashEscape.Polish.BombCoatsAndBridge",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPolishRegression::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=10000;State->StartTime=-10;W->BeginPlay();State->HandleBeginPlay();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 auto* Soot=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_PassBombSoot.M_PassBombSoot"));
 TestNotNull(TEXT("Bomb black coat is installed"),Soot);if(Soot)TestTrue(TEXT("Black coat remains opaque"),Soot->GetBlendMode()==BLEND_Opaque);
 for(const auto& Model:CRMovingFleet::IntegratedModels)
 {
  auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,300),FRotator::ZeroRotator,P);C->Configure(Model.Kind);
  auto* D=W->SpawnActor<ACRDriver>(FVector(0,-260,300),FRotator::ZeroRotator,P);TestTrue(TEXT("Rider enters supplied car"),D->Enter(C));
  auto* B=W->SpawnActor<ACRPassBomb>();TestTrue(TEXT("Bomb attaches"),B->AttachToCar(C));
  int Painted=0;TInlineComponentArray<UStaticMeshComponent*> Meshes(C);
  for(auto* M:Meshes)if(M->IsVisible()&&!M->bHiddenInGame&&M!=C->ShieldBubble&&M->GetStaticMesh())for(int I=0;I<M->GetNumMaterials();++I){TestTrue(TEXT("All visible panels and wheels immediately turn black"),M->GetMaterial(I)==Soot);++Painted;}
  TestTrue(TEXT("At least one visible car material checked"),Painted>0);TestTrue(TEXT("Fuse geometry exists"),B->Fuse->GetNumSections()>0);
  B->Destroy();for(auto* M:Meshes)for(int I=0;I<M->GetNumMaterials();++I)TestTrue(TEXT("Black coat restored on removal"),M->GetMaterial(I)!=Soot);
  C->AddDent(C->GetActorLocation()+FVector(150,80,0),120);for(const auto& Dent:C->Dents)TestTrue(TEXT("Dent remains bounded"),Dent.Push.Size()<=24.01f);
  D->Destroy();C->Destroy();
 }
 auto* Route=W->SpawnActor<ACRConceptRoute>(FVector(0,0,0),FRotator::ZeroRotator,P);Route->Points={FVector(-2400,0,950),FVector(0,0,950),FVector(2400,0,950)};Route->Zone=1;Route->Width=1400;Route->Rebuild();
 const int Count=Route->Piers->GetInstanceCount();TestTrue(TEXT("Elevated route has supports"),Count>0);
 int Index=INDEX_NONE;FTransform Pillar;
 for(int I=0;I<Count;++I){FTransform T;Route->Piers->GetInstanceTransform(I,T);if(T.GetScale3D().Z>2){Index=I;Pillar=T;break;}}
 auto* Source=W->SpawnActor<ACRVehicle>(FVector(-1000,0,200),FRotator::ZeroRotator,P);
 if(Index>=0)
 {
  const FVector Hit=Route->GetActorTransform().TransformPosition(Pillar.GetLocation());
  const int Chunk=FMath::FloorToInt(Route->NearestDistance(Hit)/800.f);const auto* Before=Route->Road->GetProcMeshSection(200+Chunk*3);
  TestTrue(TEXT("Raised span has independent physical surface"),Before&&!Before->ProcIndexBuffer.IsEmpty()&&Before->bEnableCollision);
  Route->BreakRail(Hit,900,Source);TestEqual(TEXT("Minor contact cannot collapse bridge"),Route->Piers->GetInstanceCount(),Count);
  TestTrue(TEXT("Severe pillar impact collapses local span"),Route->BreakRail(Hit,2800,Source));
  TestTrue(TEXT("Pillar and footing removed"),Route->Piers->GetInstanceCount()<Count);
  const auto* After=Route->Road->GetProcMeshSection(200+Chunk*3);TestTrue(TEXT("Missing span has no invisible collision triangles"),!After||After->ProcIndexBuffer.IsEmpty());
  int Remaining=0;for(int I=200;I<Route->Road->GetNumSections();I+=3)if(const auto* S=Route->Road->GetProcMeshSection(I);S&&!S->ProcIndexBuffer.IsEmpty())++Remaining;
  TestTrue(TEXT("Other bridge spans survive"),Remaining>0);const int Broken=Route->Piers->GetInstanceCount();Route->ApplyRailDamage();TestEqual(TEXT("Damage replay is idempotent"),Route->Piers->GetInstanceCount(),Broken);
 }
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
