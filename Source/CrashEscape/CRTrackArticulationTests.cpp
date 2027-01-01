#include "CRGame.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRTrackArticulation,"CrashEscape.OriginalMotion.TrackArticulation",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRTrackArticulation::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
 auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,500),FRotator::ZeroRotator);C->Configure(ECRVehicleKind::Ram);C->bCoasting=true;
 auto Link=[&](int I){FTransform T;C->TrackLinks->GetInstanceTransform(I,T);return T;};
 C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);C->Collision->SetPhysicsLinearVelocity(FVector(120,0,0));
 for(int F=0;F<600;++F){const auto Prev=Link(0);const auto Roller=C->TrackRollers[0]->GetRelativeRotation().Quaternion();C->AnimateSpecialMotion(1.f/60);const auto Next=Link(0);TestTrue(TEXT("No jump at straight/arc/loop boundary"),FVector::Dist(Prev.GetLocation(),Next.GetLocation())<2.1);TestTrue(TEXT("Roller has no wrap discontinuity"),Roller.AngularDistance(C->TrackRollers[0]->GetRelativeRotation().Quaternion())<.05);}
 C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);const auto Stopped=Link(0);const auto StoppedRoller=C->TrackRollers[0]->GetRelativeRotation().Quaternion();C->AnimateSpecialMotion(.5);
 TestTrue(TEXT("Stopped belt holds position"),Link(0).Equals(Stopped,.001));TestTrue(TEXT("Stopped roller holds angle"),C->TrackRollers[0]->GetRelativeRotation().Quaternion().Equals(StoppedRoller,.001));
 C->Collision->SetPhysicsLinearVelocity(FVector(120,0,0));C->AnimateSpecialMotion(.2);C->Collision->SetPhysicsLinearVelocity(FVector(-120,0,0));C->AnimateSpecialMotion(.2);TestTrue(TEXT("Reverse follows same circuit"),Link(0).Equals(Stopped,.01));
 C->TrackPhase[0]=C->TrackPhase[1]=0;C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);C->Collision->SetPhysicsAngularVelocityInRadians(FVector(0,0,.5));C->AnimateSpecialMotion(.2);TestTrue(TEXT("Turning drives left and right tracks differently"),C->TrackPhase[0]*C->TrackPhase[1]<0);
 for(int I=0;I<4;++I){TestTrue(TEXT("Roller is visible"),C->TrackRollers[I]->IsVisible());TestTrue(TEXT("Roller has mesh"),C->TrackRollers[I]->GetStaticMesh()!=nullptr);const FVector Face=C->TrackRollers[I]->GetRelativeTransform().TransformVectorNoScale(FVector::RightVector);TestTrue(TEXT("Detailed face points outwards"),Face.Y*(I<2?-1:1)>.99);}
 C->Configure(ECRVehicleKind::Klin);TestFalse(TEXT("Tracks hidden after vehicle change"),C->TrackLinks->IsVisible());for(auto R:C->TrackRollers)TestFalse(TEXT("Rollers hidden after vehicle change"),R->IsVisible());
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
