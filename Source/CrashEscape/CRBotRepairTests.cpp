#include "CRGame.h"
#include "CRArenaFeatures.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRepairCoordination,"CrashEscape.AI.RepairCoordination",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRepairCoordination::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_RepairCoordination")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(15000,15000,25));B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->SetMobility(EComponentMobility::Static);B->RegisterComponent();
    auto Tick=[&](int32 N){for(int32 i=0;i<N;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    TArray<ACRArenaStation*> Bays;for(int32 i=0;i<4;++i){const float A=i*PI/2;Bays.Add(W->SpawnActor<ACRArenaStation>(FVector(FMath::Cos(A)*2800,FMath::Sin(A)*2800,0),FRotator::ZeroRotator,P));}
    TArray<ACRDriver*> Bots;
    for(int32 i=0;i<9;++i)
    {
        const float A=i*2*PI/9;FVector Point(FMath::Cos(A)*1400,FMath::Sin(A)*1400,90);
        auto* C=W->SpawnActor<ACRVehicle>(Point,FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Nitro);C->ParkOnGround();C->Health=C->MaxHealth()*.5f;
        auto* D=W->SpawnActor<ACRDriver>(Point+FVector(0,-280,40),FRotator::ZeroRotator,P);W->SpawnActor<AAIController>()->Possess(D);TestTrue(TEXT("Bot enters test car"),D->Enter(C));Bots.Add(D);
    }
    Tick(10);TSet<ACRArenaStation*> Goals;
    for(auto* D:Bots){D->UpdateBotRepair();if(auto* Goal=D->GetBotRepairGoal()){TestFalse(TEXT("Two approaching bots never reserve same pad"),Goals.Contains(Goal));Goals.Add(Goal);}D->Vehicle->SetDriveInput(0,0);}
    TestEqual(TEXT("Nine damaged bots distribute across four repair bays"),Goals.Num(),4);
    auto* Learner=Bots[0];auto* Failed=Learner->GetBotRepairGoal();TestNotNull(TEXT("Learner has an initial goal"),Failed);
    if(Failed)
    {
        Learner->AbandonBotRepair(true);TestEqual(TEXT("Failed approach is remembered"),Learner->RepairFailureCount(Failed),1);TestFalse(TEXT("Failed lease is released immediately"),Failed->RepairReservation.IsValid());
        Tick(60);Learner->UpdateBotRepair();TestTrue(TEXT("Learner avoids its failed pad while alternatives are reserved"),Learner->GetBotRepairGoal()==nullptr);
        ACRDriver* Other=nullptr;for(auto* D:Bots)if(D!=Learner&&D->GetBotRepairGoal()){Other=D;break;}
        auto* Alternative=Other?Other->GetBotRepairGoal():nullptr;TestNotNull(TEXT("Another repair option exists"),Alternative);
        if(Other)Other->AbandonBotRepair(false);Tick(90);Learner->UpdateBotRepair();TestTrue(TEXT("Learner switches to another available repair route"),Learner->GetBotRepairGoal()==Alternative);
        if(Alternative)
        {
            Learner->Vehicle->Health=Learner->Vehicle->MaxHealth();Learner->UpdateBotRepair();TestTrue(TEXT("Repaired bot clears its reservation"),Learner->GetBotRepairGoal()==nullptr&&!Alternative->RepairReservation.IsValid());
            TestTrue(TEXT("Repaired bot starts leaving instead of blocking the pad"),FMath::Abs(Learner->Vehicle->ThrottleInput)>.01f);
        }
    }
    for(auto* D:Bots){D->AbandonBotRepair(false);D->Vehicle->SetDriveInput(0,0);}
    auto* Pad=Bays[0];auto* Occupant=Bots[8];Occupant->Vehicle->SetActorLocation(Pad->GetActorLocation()+FVector(0,0,90),false,nullptr,ETeleportType::TeleportPhysics);
    TestFalse(TEXT("Incoming bot respects a physically occupied repair pad"),Pad->CanReserveRepair(Bots[1]));
    Occupant->Vehicle->SetActorLocation(FVector(5000,5000,90),false,nullptr,ETeleportType::TeleportPhysics);
    TestTrue(TEXT("Free pad can be reserved"),Pad->ReserveRepair(Bots[1]));TestFalse(TEXT("Concurrent claimant is rejected"),Pad->ReserveRepair(Bots[2]));
    Pad->ReservationUntil=Bots[1]->Time()-.1f;TestTrue(TEXT("Expired lease can be reclaimed"),Pad->ReserveRepair(Bots[2]));Bots[2]->bDead=true;TestTrue(TEXT("Dead owner's lease never blocks another bot"),Pad->ReserveRepair(Bots[1]));Bots[2]->bDead=false;Pad->ReleaseRepair(Bots[1]);
    // Real timeout: an immobile bot must remember the failure and relinquish the bay.
    auto* Stuck=Bots[3];Stuck->Vehicle->Collision->SetSimulatePhysics(false);Stuck->Vehicle->SetActorLocation(FVector(0,-1000,90),false,nullptr,ETeleportType::TeleportPhysics);Tick(90);Stuck->UpdateBotRepair();auto* StuckGoal=Stuck->GetBotRepairGoal();TestNotNull(TEXT("Stuck scenario starts with reserved route"),StuckGoal);
    if(StuckGoal)
    {
        const int32 Before=Stuck->RepairFailureCount(StuckGoal);
        for(int32 i=0;i<14;++i){Tick(60);Stuck->UpdateBotRepair();}
        TestTrue(TEXT("No progress for twelve seconds teaches bot to avoid route"),Stuck->RepairFailureCount(StuckGoal)>Before);
        TestTrue(TEXT("Stuck bot releases or changes its repair destination"),Stuck->GetBotRepairGoal()!=StuckGoal);
    }
    for(auto* D:Bots)D->AbandonBotRepair(false);
    Bots[0]->Vehicle->Health=Bots[0]->Vehicle->MaxHealth()*.4f;Tick(120);Bots[0]->ThinkVehicleAI();
    TestNotNull(TEXT("Normal vehicle AI actually invokes repair coordination"),Bots[0]->GetBotRepairGoal());
    S->bOvertime=true;Bots[0]->ThinkVehicleAI();
    TestNull(TEXT("Final stage cancels repair destination"),Bots[0]->GetBotRepairGoal());
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
