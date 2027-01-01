#include "CRGame.h"
#include "CRGameplayExperiments.h"
#include "CRMeteorEvent.h"
#include "CRBowl.h"
#include "CRFinalZone.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProceduralMeshComponent.h"
#include "AIController.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FPolishWorld
{
    UWorld* W;ACRGameState* S;
    FPolishWorld()
    {
        W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
        S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->bLobby=false;S->bWaitingForHost=false;S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    }
    ~FPolishWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
    void Tick(float Seconds){for(int K=0;K<FMath::CeilToInt(Seconds*60);++K){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}}
    ACRDriver* Driver(FVector P)
    {
        FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* D=W->SpawnActor<ACRDriver>(P,FRotator::ZeroRotator,Spawn);D->bBot=false;D->SetActorTickEnabled(false);D->GetCharacterMovement()->DisableMovement();D->ProtectedUntil=0;
        W->SpawnActor<AAIController>()->Possess(D);D->GetCharacterMovement()->DisableMovement();return D;
    }
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBossCombatTest,"CrashEscape.Gameplay.BossTelegraphedCombat",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBossCombatTest::RunTest(const FString&)
{
    FPolishWorld T;auto* Boss=T.W->SpawnActor<ACRMeteorBoss>(FVector(0,0,200),FRotator::ZeroRotator);Boss->RiseStartedAt=-10;Boss->RiseFloor=FVector(0,0,0);Boss->SetActorTickEnabled(false);Boss->GetCharacterMovement()->DisableMovement();
    auto* D=T.Driver(FVector(450,0,200));const float HP=D->HumanHealth;
    TestTrue(TEXT("Slam can start"),Boss->StartBossAttack(2,D->GetActorLocation()));TestFalse(TEXT("Cannot overlap attacks"),Boss->StartBossAttack(1,D->GetActorLocation()));
    TestTrue(TEXT("Slam warning is responsive but dodgeable"),Boss->BossStrikeAt-Boss->Time()>=.45f&&Boss->BossStrikeAt-Boss->Time()<=.55f);
    T.Tick(.3f);Boss->TickBossCombat(.3f);TestEqual(TEXT("Windup deals no damage"),D->HumanHealth,HP);
    TestNotNull(TEXT("Ground warning exists"),Boss->AttackWarning.Get());if(Boss->AttackWarning)TestEqual(TEXT("Warning has no collision"),Boss->AttackWarning->GetCollisionEnabled(),ECollisionEnabled::NoCollision);
    T.Tick(.3f);Boss->TickBossCombat(.3f);TestTrue(TEXT("Slam damages after warning"),D->HumanHealth<HP);const float Hit=D->HumanHealth;
    Boss->TickBossCombat(.016f);TestEqual(TEXT("Same attack hits once"),D->HumanHealth,Hit);
    T.Tick(.2f);Boss->TickBossCombat(.2f);TestTrue(TEXT("Recovery is vulnerable"),Boss->IsVulnerable());
    Boss->ProtectedUntil=0;const float BossHP=Boss->HumanHealth;Boss->Hurt(10,TEXT("QA"));TestTrue(TEXT("Recovery increases damage by 45 percent"),FMath::IsNearlyEqual(BossHP-Boss->HumanHealth,14.5f,.01f));
    T.Tick(.75f);Boss->TickBossCombat(.75f);TestEqual(TEXT("Recovery ends promptly"),Boss->BossAction,uint8(0));
    T.S->GameplayFeatures&=~CRGameplay::BossAttacks;TestFalse(TEXT("Disabled boss attacks cannot start"),Boss->StartBossAttack(1,D->GetActorLocation()));T.S->GameplayFeatures=CRGameplay::All;
    // A real blocking wall must stop splash damage, not just the boss's pathfinding.
    auto* Wall=T.W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Wall);Wall->SetRootComponent(Box);Box->SetBoxExtent(FVector(40,400,300));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->RegisterComponent();Wall->SetActorLocation(FVector(220,0,200));
    D->ProtectedUntil=0;TestTrue(TEXT("Second slam starts"),Boss->StartBossAttack(2,D->GetActorLocation()));T.Tick(1.1f);Boss->TickBossCombat(1.1f);TestEqual(TEXT("Static wall blocks ground hit"),D->HumanHealth,Hit);Wall->Destroy();
    Boss->BossAction=0;D->ProtectedUntil=0;D->SetActorLocation(FVector(1500,0,200));
    TestTrue(TEXT("Rock throw starts"),Boss->StartBossAttack(3,D->GetActorLocation()));T.Tick(.3f);Boss->TickBossCombat(.3f);int Rocks=0;for(TActorIterator<ACRBossRock> It(T.W);It;++It)++Rocks;TestEqual(TEXT("No rock before windup"),Rocks,0);
    T.Tick(.4f);Boss->TickBossCombat(.4f);ACRBossRock* Rock=nullptr;for(TActorIterator<ACRBossRock> It(T.W);It;++It)Rock=*It;
    TestNotNull(TEXT("Ballistic rock spawned"),Rock);if(Rock){TestTrue(TEXT("Rock has forward momentum"),Rock->FlightVelocity.X>500);Rock->Strike(D->GetActorLocation());const float AfterRock=D->HumanHealth;TestTrue(TEXT("Rock impact hurts"),AfterRock<Hit);D->ProtectedUntil=0;Rock->Strike(D->GetActorLocation());TestEqual(TEXT("Rock cannot damage twice"),D->HumanHealth,AfterRock);}
    Boss->BossAction=0;D->SetActorLocation(FVector(3000,0,200));TestTrue(TEXT("Charge starts"),Boss->StartBossAttack(1,D->GetActorLocation()));const FVector Locked=Boss->BossAim;D->SetActorLocation(FVector(0,3000,200));Boss->ThinkAI();TestTrue(TEXT("Charge aim stays committed during warning"),Boss->BossAim.Equals(Locked));
    auto* Floor=T.W->SpawnActor<AActor>();auto* Ground=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Ground);Ground->SetBoxExtent(FVector(6000,6000,25));Ground->SetCollisionProfileName(TEXT("BlockAll"));Ground->RegisterComponent();Floor->SetActorLocation(FVector(0,0,-25));
    D->ProtectedUntil=D->Time()+100;T.W->SpawnActor<AAIController>()->Possess(Boss);
    Boss->BossAction=0;Boss->RiseStartedAt=.01f;Boss->SetActorLocation(FVector(0,0,240));Boss->SetActorTickEnabled(true);Boss->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    T.Tick(.3f);const FVector ChargeStart=Boss->GetActorLocation();TestTrue(TEXT("Physical charge starts"),Boss->StartBossAttack(1,ChargeStart+FVector(2000,0,0)));
    T.Tick(.25f);TestTrue(TEXT("Boss stays still during windup"),FVector::Dist2D(ChargeStart,Boss->GetActorLocation())<60);
    T.Tick(1.2f);AddInfo(FString::Printf(TEXT("BOSS_CHARGE start=%s end=%s velocity=%s action=%d speed=%.1f mode=%d"),*ChargeStart.ToString(),*Boss->GetActorLocation().ToString(),*Boss->GetVelocity().ToString(),Boss->BossAction,Boss->GetCharacterMovement()->GetMaxSpeed(),int(Boss->GetCharacterMovement()->MovementMode)));TestTrue(TEXT("Charge actually moves across physical ground"),Boss->GetActorLocation().X-ChargeStart.X>650);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFeatureStateTest,"CrashEscape.Gameplay.FeatureRolesAndAbilityHUD",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFeatureStateTest::RunTest(const FString&)
{
    FPolishWorld T;auto* D=T.Driver(FVector(0,0,300));auto* Car=T.W->SpawnActor<ACRVehicle>();Car->SetActorTickEnabled(false);Car->Collision->SetSimulatePhysics(false);D->Vehicle=Car;Car->Driver=D;D->HeldAbility=ECRPickupKind::None;
    Car->ShieldUntil=D->Time()+2;D->BoostUntil=D->Time()+5;
    TestEqual(TEXT("Shield icon wins while shield active"),D->AbilityForHUD(),ECRPickupKind::Shield);TestTrue(TEXT("Timer belongs to displayed ability"),FMath::IsNearlyEqual(D->ActiveAbilityRemaining(),2.f,.01f));
    Car->ShieldUntil=0;TestEqual(TEXT("Boost remains visible after use"),D->AbilityForHUD(),ECRPickupKind::Boost);TestTrue(TEXT("Boost timer correct"),D->ActiveAbilityRemaining()>4.9f);
    D->HeldAbility=ECRPickupKind::Rocket;TestEqual(TEXT("New pickup takes the slot"),D->AbilityForHUD(),ECRPickupKind::Rocket);TestEqual(TEXT("Held pickup has no old boost timer"),D->ActiveAbilityRemaining(),0.f);
    const auto Offroad=CRGameplay::SurfaceResponse(T.W,ECRVehicleKind::Armored,CRSurface::Mud),Road=CRGameplay::SurfaceResponse(T.W,ECRVehicleKind::Muscle,CRSurface::Mud);
    TestTrue(TEXT("Offroad gains grip in mud"),Offroad.Grip>Road.Grip&&Offroad.Rolling<Road.Rolling);TestTrue(TEXT("Heavy ram has impact advantage"),CRGameplay::RamMultiplier(T.W,ECRVehicleKind::Ram)>CRGameplay::RamMultiplier(T.W,ECRVehicleKind::Tricycle));
    T.S->GameplayFeatures=0;D->HeldAbility=ECRPickupKind::None;TestEqual(TEXT("Ability feedback can be disabled"),D->AbilityForHUD(),ECRPickupKind::None);
    const auto Disabled=CRGameplay::SurfaceResponse(T.W,ECRVehicleKind::Armored,CRSurface::Mud);TestEqual(TEXT("Disabled roles restore base grip"),Disabled.Grip,CRSurface::Response(CRSurface::Mud).Grip);
    T.S->bOvertime=true;TestFalse(TEXT("Disabled final zone never excludes player"),T.S->OutsideFinalZone(FVector(50000,0,0)));T.S->GameplayFeatures=CRGameplay::All;T.S->FinalZoneStartedAt=T.S->GetServerWorldTimeSeconds();
    TestTrue(TEXT("Opening zone contains arena"),T.S->FinalZoneRadius()>21000);T.S->FinalZoneStartedAt-=50;TestTrue(TEXT("Final radius leaves 32 metres for manoeuvres"),FMath::IsNearlyEqual(T.S->FinalZoneRadius(),3200.f,1.f));TestFalse(TEXT("Centre remains safe"),T.S->OutsideFinalZone(FVector(0,0,0)));TestTrue(TEXT("Outer player excluded"),T.S->OutsideFinalZone(FVector(4000,0,0)));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRCraterPatchTest,"CrashEscape.Gameplay.CraterCollisionPatches",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRCraterPatchTest::RunTest(const FString&)
{
    FPolishWorld T;auto* Bowl=T.W->SpawnActor<ACRBowl>();Bowl->InitializeCraterCollision();TestTrue(TEXT("Arena collision is partitioned"),Bowl->CraterCollisionTiles.Num()>4);
    const auto* Visual=Bowl->Surface->GetProcMeshSection(0);TestFalse(TEXT("Visual floor cannot retain invisible old collider"),Visual->bEnableCollision);
    int32 Triangles=0;for(auto Tile:Bowl->CraterCollisionTiles){Triangles+=Tile->GetProcMeshSection(0)->ProcIndexBuffer.Num()/3;TestTrue(TEXT("Patch preserves phase ground support"),Tile->ComponentHasTag(TEXT("CR_PhaseSupport")));}
    int32 OriginalTriangles=0;for(int Section:{0,2,6}){const auto* S=Bowl->Surface->GetProcMeshSection(Section);OriginalTriangles+=S->ProcIndexBuffer.Num()/3;TestFalse(TEXT("No undeformed surface covers patches"),S->bSectionVisible);}
    TestEqual(TEXT("No triangles lost or duplicated by partition"),Triangles,OriginalTriangles);
    FCollisionQueryParams Q;auto Height=[&](FVector P){FHitResult H;const bool Hit=Bowl->TraceSurface(H,P+FVector(0,0,1500),P-FVector(0,0,1500),Q);TestTrue(TEXT("Physical floor trace succeeds"),Hit);return H.ImpactPoint.Z;};
    const FVector A(0,0,0),B(3000,0,0),Far(-3000,0,0);const double AZ=Height(A),BZ=Height(B),FZ=Height(Far);
    TestTrue(TEXT("Crater on patch seam accepted"),Bowl->AddMeteorCrater(A));TestTrue(TEXT("Centre collision deforms immediately"),Height(A)<AZ-200);TestTrue(TEXT("Distant patch unchanged"),FMath::Abs(Height(Far)-FZ)<.01);
    TestTrue(TEXT("Second crater accepted"),Bowl->AddMeteorCrater(B));TestTrue(TEXT("Second collision deforms"),Height(B)<BZ-200);TestTrue(TEXT("First crater persists"),Height(A)<AZ-200);
    for(int X=-60;X<=60;X+=20){const double Z=Height(FVector(X,0,0));TestTrue(TEXT("No collision hole at patch seam"),Z>AZ-CRMeteor::Depth-10&&Z<AZ-180);}
    return true;
}
#endif
