#include "CRGame.h"
#include "CRRunoverFX.h"
#include "CRRocketScar.h"
#include "CRBombShard.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRImmediateWreck,"CrashEscape.Damage.ImmediateOccupiedWreck",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRImmediateWreck::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
 auto* Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(20000,20000,25));B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->RegisterComponent();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 for(int K=0;K<3;++K){
 auto* C=W->SpawnActor<ACRVehicle>(FVector(K*2500,0,100),FRotator::ZeroRotator,P);C->Configure(K==0?ECRVehicleKind::Ram:K==1?ECRVehicleKind::Klin:ECRVehicleKind::Tricycle);C->ParkOnGround();
 auto* D=W->SpawnActor<ACRDriver>(FVector(K*2500,-300,100),FRotator::ZeroRotator,P);auto* PC=W->SpawnActor<APlayerController>();PC->Possess(D);TestTrue(TEXT("Driver enters"),D->Enter(C));
 C->Damage(10000,{},false,0,true);
 TestTrue(TEXT("Expired bomb detonates immediately"),C->bBombShattered&&C->CriticalExplodesAt==0);
 TestTrue(TEXT("Occupant dies, seat ownership clears"),D->bDead&&!D->Vehicle&&!C->Driver);
 int Marks=0,Scars=0;for(TActorIterator<ACRRunoverFX> It(W);It;++It)if(It->Victim==D){++Marks;TestTrue(TEXT("Radial blood mark reaches ground"),It->bRadial&&It->Stamps.Num()>0);}
 for(TActorIterator<ACRRocketScar> It(W);It;++It)if(FVector::Dist2D(It->GetActorLocation(),C->GetActorLocation())<500){++Scars;TestTrue(TEXT("Vehicle scorch is five to six metres across"),It->Radius>=249.95f&&It->Radius<=300.05f);}
 TestEqual(TEXT("One blood event per occupant"),Marks,1);TestEqual(TEXT("One ground scar"),Scars,1);
 int Before=0;for(TActorIterator<ACRBombShard> It(W);It;++It)++Before;C->ShatterFromBomb();int After=0;for(TActorIterator<ACRBombShard> It(W);It;++It)++After;TestEqual(TEXT("Repeated destruction does not duplicate debris"),After,Before);
 }
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
