#include "CRGame.h"
#include "CRMeteorEvent.h"
#include "CRBossEncounter.h"
#include "CRArenaFeatures.h"
#include "CRPickups.h"
#include "CRMatchHUD.h"
#include "CRGameplayExperiments.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AIController.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FClarityWorld
{
    UWorld* W;ACRGameState* S;
    FClarityWorld()
    {
        W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
        S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
        auto* A=W->SpawnActor<AActor>();auto* Floor=NewObject<UBoxComponent>(A);A->SetRootComponent(Floor);Floor->SetBoxExtent(FVector(25000,25000,25));Floor->SetWorldLocation(FVector(0,0,-25));Floor->SetCollisionProfileName(TEXT("BlockAll"));Floor->RegisterComponent();
    }
    ~FClarityWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
    void Tick(float T){for(int I=0;I<FMath::CeilToInt(T*60);++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBossLifecycleTest,"CrashEscape.Gameplay.BossEncounterLifecycle",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBossLifecycleTest::RunTest(const FString&)
{
    FClarityWorld T;auto* E=T.W->GetSubsystem<UCRBossEncounter>();TestNotNull(TEXT("World encounter controller exists"),E);if(!E)return false;
    auto* A=T.W->SpawnActor<ACRArenaStation>();A->Kind=ECRArenaStationKind::Meteor;A->MeteorWarningSeconds=4;
    auto* B=T.W->SpawnActor<ACRArenaStation>();B->Kind=ECRArenaStationKind::Meteor;B->MeteorWarningSeconds=4;
    TestTrue(TEXT("First meteor accepted"),A->ScheduleMeteor());TestFalse(TEXT("Another lever cannot overlap a pending fall"),B->ScheduleMeteor());
    T.Tick(8);auto* Boss=E->LivingBoss();TestNotNull(TEXT("One living boss after fall"),Boss);if(!Boss)return false;
    Boss->SetActorTickEnabled(false);Boss->GetCharacterMovement()->DisableMovement();Boss->BossAction=0;Boss->ProtectedUntil=0;
    TestEqual(TEXT("Boss has real health"),Boss->HumanHealth,CRMeteor::BossHealth);TestTrue(TEXT("Living boss has no disappearance timer"),Boss->GetLifeSpan()<=0);
    A->CooldownUntil=B->CooldownUntil=0;A->ImpactAt=0;
    TestFalse(TEXT("Original lever cannot duplicate a living boss"),A->ScheduleMeteor());TestFalse(TEXT("Other lever cannot duplicate a living boss"),B->ScheduleMeteor());
    Boss->Hurt(40,TEXT("QA rocket"));TestEqual(TEXT("Damage reduces actual boss HP"),Boss->HumanHealth,280.f);
    auto* D=T.W->SpawnActor<ACRDriver>(FVector(6000,0,140),FRotator::ZeroRotator);T.W->SpawnActor<AAIController>()->Possess(D);D->SetActorTickEnabled(false);D->GetCharacterMovement()->DisableMovement();
    Boss->ProtectedUntil=0;Boss->Hurt(1000,TEXT("QA finishing blow"));TestTrue(TEXT("Boss can be killed"),Boss->bDead&&Boss->HumanHealth==0);TestNull(TEXT("Defeated boss no longer shown as live"),E->LivingBoss());
    TestTrue(TEXT("Players receive victory feedback"),D->PickupNotice.Contains(TEXT("БОСС ПОВЕРЖЕН")));
    ACRPowerup* Reward=nullptr;int Rewards=0;for(TActorIterator<ACRPowerup> It(T.W);It;++It)if(It->ActorHasTag(TEXT("CR_BossReward"))){Reward=*It;++Rewards;}
    TestEqual(TEXT("Exactly one repair reward"),Rewards,1);const float Pause=E->ReadyAt();E->Defeated(Boss);Boss->Hurt(1000,TEXT("repeat"));TestEqual(TEXT("Repeated callbacks do not extend pause"),E->ReadyAt(),Pause);
    TestTrue(TEXT("Pause starts on death, not on meteor impact"),Pause-T.W->GetTimeSeconds()>=44.9f);TestFalse(TEXT("Cannot summon during victory pause"),B->ScheduleMeteor());
    T.Tick(1.2f);
    if(Reward)
    {
        auto* C=T.W->SpawnActor<ACRVehicle>(Reward->GetActorLocation()+FVector(0,100,0),FRotator::ZeroRotator);C->SetActorTickEnabled(false);C->Collision->SetSimulatePhysics(false);C->Health=C->MaxHealth()*.5f;C->Driver=D;D->Vehicle=C;D->SetActorLocation(Reward->GetActorLocation()+FVector(0,100,0));
        TestTrue(TEXT("Reward repair is immediate"),Reward->Collect(D));TestTrue(TEXT("Repair does not enter inventory"),D->HeldAbility==ECRPickupKind::None);TestEqual(TEXT("Reward restores car health"),C->Health,C->MaxHealth());TestTrue(TEXT("Reward is consumed, not respawned"),Reward->IsActorBeingDestroyed());TestFalse(TEXT("Reward cannot be claimed twice"),Reward->Collect(D));
    }
    T.Tick(44.1f);TestTrue(TEXT("Next encounter allowed after victory pause"),E->CanSchedule());
    T.S->bOvertime=true;TestFalse(TEXT("Finale blocks new meteors"),B->ScheduleMeteor());T.S->bOvertime=false;
    T.S->bWaitingForHost=true;TestFalse(TEXT("Waiting room blocks new meteors"),B->ScheduleMeteor());T.S->bWaitingForHost=false;
    TestTrue(TEXT("Another meteor can start in main round after victory"),B->ScheduleMeteor());
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMatchAlertTest,"CrashEscape.Gameplay.MatchAlertPriority",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMatchAlertTest::RunTest(const FString&)
{
    FClarityWorld T;auto* D=T.W->SpawnActor<ACRDriver>();D->SetActorTickEnabled(false);D->GetCharacterMovement()->DisableMovement();D->PickupNotice=TEXT("Получено: Ускорение");D->PickupNoticeUntil=100;D->DamageNoticeUntil=100;
    T.S->bOvertime=true;T.S->FinalZoneStartedAt=T.S->GetServerWorldTimeSeconds();
    TestTrue(TEXT("Pickup and hit notices cannot hide finale countdown"),CRMatchHUD::Alert(D).Contains(TEXT("СУЖЕНИЕ ЧЕРЕЗ 10")));
    const float Start=T.S->FinalZoneRadius();T.Tick(5);TestEqual(TEXT("Full opening warning before circle moves"),T.S->FinalZoneRadius(),Start);
    T.S->FinalZoneStartedAt-=50;D->SetActorLocation(FVector(5000,0,100));
    auto* Event=T.W->SpawnActor<ACRMeteorEvent>();Event->ImpactTime=T.W->GetTimeSeconds()+5;Event->SetActorTickEnabled(false);
    TestTrue(TEXT("Being outside outranks even a meteor announcement"),CRMatchHUD::Alert(D).StartsWith(TEXT("ОПАСНО")));
    D->SetActorLocation(FVector::ZeroVector);TestTrue(TEXT("Imminent meteor remains announced inside zone"),CRMatchHUD::Alert(D).StartsWith(TEXT("МЕТЕОРИТ")));Event->Destroy();
    TestTrue(TEXT("Inside final circle explains rules"),CRMatchHUD::Alert(D).Contains(TEXT("Ремонт отключён")));
    T.S->GameplayFeatures&=~CRGameplay::FinalZone;TestFalse(TEXT("Disabled zone cannot hurt distant player"),T.S->OutsideFinalZone(FVector(50000,0,0)));TestTrue(TEXT("Disabled zone has a distinct final message"),CRMatchHUD::Alert(D).Contains(TEXT("ПОСЛЕДНИЙ БОЙ")));
    T.S->bOver=true;TestTrue(TEXT("Round end clears alerts"),CRMatchHUD::Alert(D).IsEmpty());return true;
}
#endif
