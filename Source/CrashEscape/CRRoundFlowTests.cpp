#include "CRGame.h"
#include "CRPickups.h"
#include "CRArenaFeatures.h"
#include "AIController.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRoundFlowTest,"CrashEscape.Gameplay.RoundFinale",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRoundFlowTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_RoundFinale")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    // Deferred mode exposes the real round transitions without constructing a second arena.
    auto* GM=W->SpawnActorDeferred<ACRGameMode>(ACRGameMode::StaticClass(),FTransform::Identity);GM->PreInitializeComponents();
    auto* S=W->GetGameState<ACRGameState>();if(!TestNotNull(TEXT("Round state created"),S))return false;
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* D=W->SpawnActor<ACRDriver>(FVector(0,0,100),FRotator::ZeroRotator,P);
    auto* E=W->SpawnActor<ACRDriver>(FVector(3000,0,100),FRotator::ZeroRotator,P);
    W->SpawnActor<AAIController>()->Possess(D);W->SpawnActor<AAIController>()->Possess(E);
    auto* Car=W->SpawnActor<ACRVehicle>(FVector(5000,0,100),FRotator::ZeroRotator,P);Car->Health=Car->MaxHealth()*.5f;
    auto* Bay=W->SpawnActor<ACRArenaStation>();Bay->Kind=ECRArenaStationKind::Repair;
    auto* Orb=W->SpawnActor<ACRPowerup>();Orb->Kind=ECRPickupKind::Repair;
    S->Alive=2;S->EndTime=240;S->bWaitingForHost=true;GM->CheckRoundEnd();
    TestFalse(TEXT("Waiting room cannot end or enter final stage"),S->bOver||S->bOvertime);
    S->bWaitingForHost=false;GM->CheckRoundEnd();TestFalse(TEXT("Main round remains active before deadline"),S->bOver||S->bOvertime);
    TestTrue(TEXT("Repair station available during main round"),Bay->CanRepair(Car));
    TestTrue(TEXT("Repair orb available during main round"),Orb->Available());
    S->EndTime=0;GM->CheckRoundEnd();
    TestTrue(TEXT("Two survivors receive final stage"),S->bOvertime&&!S->bOver);
    TestTrue(TEXT("Final stage leaves sixty seconds for the closing zone"),FMath::IsNearlyEqual(S->EndTime-W->GetTimeSeconds(),60.f));
    TestFalse(TEXT("Final stage disables station"),Bay->CanRepair(Car));TestFalse(TEXT("Final stage disables repair sphere"),Orb->Available());
    const float Deadline=S->EndTime;GM->CheckRoundEnd();TestEqual(TEXT("Final deadline is not extended every tick"),S->EndTime,Deadline);
    S->EndTime=0;GM->CheckRoundEnd();TestTrue(TEXT("Multiple survivors cannot extend round forever"),S->bOver);
    TestTrue(TEXT("Tie is explained on results screen"),S->Winner.StartsWith(TEXT("НИЧЬЯ")));TestEqual(TEXT("Tie has no arbitrary portrait winner"),S->WinnerCharacter,-1);
    // A disconnected body must never turn the remaining player's victory into a tie.
    S->bOver=false;E->GetController()->UnPossess();GM->FinishRound();
    TestEqual(TEXT("Disconnected pawn cannot count as a survivor"),S->WinnerCharacter,D->ColorIndex);
    GM->Destroy();GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
