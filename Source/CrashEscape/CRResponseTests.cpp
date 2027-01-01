#include "AIController.h"
#include "CRGame.h"
#include "CRBotLearning.h"
#include "CRCombatAbilities.h"
#include "CRChaosAbilities.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Components/BoxComponent.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBotExperienceTest,"CrashEscape.AI.PersistentOutcomeLearning",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBotExperienceTest::RunTest(const FString&)
{
    auto* A=NewObject<UCRBotLearning>();A->AddToRoot();auto* B=NewObject<UCRBotLearning>();B->AddToRoot();
    for(int I=0;I<12;++I){A->Observe(TEXT("car0/gate0"),0);A->Observe(TEXT("car0/gate1"),1);}
    TestTrue(TEXT("Repeated failed trips cost more than successful alternatives"),A->Cost(TEXT("car0/gate0"))>A->Cost(TEXT("car0/gate1"))*1.5f);
    const FString File=FPaths::Combine(FPaths::ProjectIntermediateDir(),TEXT("BotLearningQA"),FGuid::NewGuid().ToString()+TEXT(".tsv"));
    TestTrue(TEXT("Learned outcomes save"),A->SaveProfile(File));TestTrue(TEXT("Next run loads outcomes"),B->LoadProfile(File));
    TestEqual(TEXT("Experience survives restart"),B->Samples(TEXT("car0/gate0")),12);
    TestTrue(TEXT("Loaded experience actually changes route ranking"),B->Cost(TEXT("car0/gate0"))>B->Cost(TEXT("car0/gate1")));
    for(int I=0;I<20;++I)B->Observe(TEXT("car0/gate0"),1);
    TestTrue(TEXT("Successful retries can relearn a formerly blocked route"),B->Cost(TEXT("car0/gate0"))<1.f);
    FFileHelper::SaveStringToFile(TEXT("CR_BOT_EXPERIENCE_V1\ninvalid\tnan\t-4\n"),*(File+TEXT(".bad")));
    TestFalse(TEXT("Corrupt save rejected"),B->LoadProfile(File+TEXT(".bad")));TestEqual(TEXT("Bad data does not erase existing learning"),B->Samples(TEXT("car0/gate0")),32);
    A->RemoveFromRoot();B->RemoveFromRoot();return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPassiveRollTest,"CrashEscape.Physics.PassiveRolloverAndNudges",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPassiveRollTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(10000,10000,25));B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->RegisterComponent();
    auto Tick=[&](int Count){for(int I=0;I<Count;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int K=0;K<=13;++K)
    {
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,650),FRotator(0,0,85),P);C->Configure(ECRVehicleKind(K));C->bCoasting=false;
        const float Z=C->GetActorLocation().Z;Tick(30);
        TestTrue(TEXT("Undriven tilted car falls with gravity instead of parking in midair"),C->bCoasting&&C->Collision->IsGravityEnabled()&&C->GetActorLocation().Z<Z-90);
        Tick(90);
        // Falling may already have righted the vehicle. Reproduce the screenshot
        // pose explicitly instead of mistakenly testing an upright parked car.
        C->SetActorLocationAndRotation(FVector(0,0,C->Collision->GetScaledBoxExtent().Y+10),FRotator(0,0,92),false,nullptr,ETeleportType::TeleportPhysics);
        C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);C->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        const FQuat Before=C->GetActorQuat();float Angle=0;
        C->Collision->AddImpulseAtLocation(FVector(0,240,0)*C->Collision->GetMass(),C->GetActorLocation()+FVector(0,0,140));
        for(int I=0;I<40;++I){Tick(1);Angle=FMath::Max(Angle,float(FMath::RadiansToDegrees(Before.AngularDistance(C->GetActorQuat()))));}
        AddInfo(FString::Printf(TEXT("ROLLOVER kind=%d rotation_after_push=%.1f"),K,Angle));
        TestTrue(TEXT("Side contact can rotate a tipped car"),Angle>3);C->Destroy();
        C=W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind(K));C->ParkOnGround();Tick(2);
        const FVector Start=C->GetActorLocation();C->Collision->AddImpulse(FVector(40,0,0)*C->Collision->GetMass());Tick(30);
        AddInfo(FString::Printf(TEXT("NUDGE kind=%d coast=%d travel=%.2f"),K,C->bCoasting,FVector::Dist2D(C->GetActorLocation(),Start)));
        TestTrue(TEXT("A slow nudge releases parking instead of erasing momentum"),C->bCoasting&&FVector::Dist2D(C->GetActorLocation(),Start)>1);C->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRInstantAbilityTest,"CrashEscape.Gameplay.AbilityResponse",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRInstantAbilityTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* C=W->SpawnActor<ACRVehicle>();auto* D=W->SpawnActor<ACRDriver>();D->Vehicle=C;C->Driver=D;
    D->HeldAbility=ECRPickupKind::Shield;D->UseAbility(FVector(1000,0,0));
    TestTrue(TEXT("Shield protects on the same server call"),C->ShieldUntil>D->Time()&&D->HeldAbility==ECRPickupKind::None);
    const float Until=C->ShieldUntil;D->UseAbility(FVector(1000,0,0));TestEqual(TEXT("Repeated input cannot duplicate spent charge"),C->ShieldUntil,Until);
    TestTrue(TEXT("Individual charge delay is at most 120ms"),D->AbilityReady-D->Time()<=.121f);
    D->AbilityReady=D->SharedAbilityReady=0;D->HeldAbility=ECRPickupKind::Boost;D->UseAbility(FVector(1000,0,0));TestTrue(TEXT("Boost starts immediately"),D->BoostUntil>D->Time());
    D->AbilityReady=D->SharedAbilityReady=0;D->HeldAbility=ECRPickupKind::Shockwave;D->UseAbility(FVector(1000,0,0));TestEqual(TEXT("Wave has no cast timer"),D->HeldAbility,ECRPickupKind::None);
    S->bOver=true;D->AbilityReady=D->SharedAbilityReady=0;D->HeldAbility=ECRPickupKind::Shield;D->UseAbility(FVector(1000,0,0));TestEqual(TEXT("Round-end guard retained"),D->HeldAbility,ECRPickupKind::Shield);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRHandbrakeFeel,"CrashEscape.Control.SpaceBrakeResponse",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRHandbrakeFeel::RunTest(const FString&)
{
 auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
 auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
 auto* Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(20000,20000,25));B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->RegisterComponent();
 FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
 for(int FPS:{30,60,120})for(auto Kind:{ECRVehicleKind::Klin,ECRVehicleKind::Tricycle,ECRVehicleKind::Rocket,ECRVehicleKind::Armored,ECRVehicleKind::Ram})
 {
  auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,P);C->Configure(Kind);C->ParkOnGround();
  auto* D=W->SpawnActor<ACRDriver>(FVector(0,-280,120),FRotator::ZeroRotator,P);W->SpawnActor<AAIController>()->Possess(D);TestTrue(TEXT("Enter brake test car"),D->Enter(C));
  auto Tick=[&](){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/FPS);};for(int i=0;i<FPS;++i)Tick();
  C->Collision->SetPhysicsLinearVelocity(FVector(1250,0,0));C->CurrentGear=3;const FVector Start=C->GetActorLocation();float SpeedOne=0,MinUp=1;
  for(int i=0;i<FPS*2;++i){C->SetDriveInput(1,0);C->bHandbrake=true;Tick();if(i==FPS-1)SpeedOne=C->GetVelocity().Size2D();MinUp=FMath::Min(MinUp,float(C->GetActorUpVector().Z));}
  AddInfo(FString::Printf(TEXT("SPACE_BRAKE kind=%d fps=%d speed1=%.1f speed2=%.1f distance=%.1f up=%.3f"),int(Kind),FPS,SpeedOne,C->GetVelocity().Size2D(),FVector::Dist2D(Start,C->GetActorLocation()),MinUp));
  TestTrue(TEXT("Space brakes even with throttle held"),SpeedOne<650&&C->GetVelocity().Size2D()<80);TestTrue(TEXT("Braking keeps the body upright"),MinUp>.8f);TestTrue(TEXT("Braking does not inflict impact damage"),C->ImpactCount==0);
  C->bHandbrake=false;C->AddDent(C->GetActorTransform().TransformPosition(FVector(120,30,20)),30);
  const double Depth=C->Dents.IsEmpty()?0.:C->Dents.Last().Push.Size();
  TestTrue(TEXT("Medium impact makes a visible bounded dent"),Depth>=5.&&Depth<=(Kind==ECRVehicleKind::Armored?8.01:12.01));
  for(int i=0;i<8;++i)C->AddDent(C->GetActorTransform().TransformPosition(FVector(120,30,20)),70);
  for(const auto& Dent:C->Dents)TestTrue(TEXT("Repeated impacts cannot tear the body with unbounded deformation"),Dent.Push.Size()<=(Kind==ECRVehicleKind::Armored?8.01:12.01)&&!Dent.Push.ContainsNaN());
  C->RepairAtGarage();TestEqual(TEXT("Repair clears deformation"),C->Dents.Num(),0);D->Destroy();C->Destroy();
 }
 W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
