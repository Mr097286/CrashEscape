#include "CRGame.h"
#include "CRPickups.h"
#include "CRPolishFX.h"
#include "CRPanelDebris.h"
#include "CRChaosAbilities.h"
#include "CRMovingFleetData.h"
#include "CRFleetPanelData.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FFeelWorld
{
    UWorld* W;ACRGameState* S;
    FActorSpawnParameters P;
    FFeelWorld()
    {
        W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
        S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
        P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Box(FVector(0,0,-25),FVector(15000,15000,25));
    }
    AActor* Box(FVector Location,FVector Extent)
    {
        auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(Extent);B->SetWorldLocation(Location);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetMobility(EComponentMobility::Static);B->RegisterComponent();return A;
    }
    ACRDriver* Bot(FVector Location,ECRVehicleKind Kind=ECRVehicleKind::Nitro)
    {
        auto* C=W->SpawnActor<ACRVehicle>(Location,FRotator::ZeroRotator,P);C->Configure(Kind);C->ParkOnGround();
        auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-270,0),FRotator::ZeroRotator,P);W->SpawnActor<AAIController>()->Possess(D);D->Enter(C);D->SetActorTickEnabled(false);D->bBot=true;return D;
    }
    ~FFeelWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBotTacticsTest,"CrashEscape.AI.DriverStyles",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBotTacticsTest::RunTest(const FString&)
{
    FFeelWorld F;auto* A=F.Bot(FVector(0,0,100));auto* B=F.Bot(FVector(0,2000,100));auto* C=F.Bot(FVector(0,-2000,100));
    for(auto* D:{A,B,C})D->InitBotStyle();
    TestTrue(TEXT("A group receives three different persistent styles"),A->BotStyle!=B->BotStyle&&B->BotStyle!=C->BotStyle&&C->BotStyle!=A->BotStyle);
    const auto Saved=A->BotStyle;A->InitBotStyle();TestTrue(TEXT("Style does not flicker between decisions"),A->BotStyle==Saved);
    auto* E=F.Bot(FVector(1400,0,100));
    A->BotStyle=ECRBotStyle::Rammer;A->ThinkVehicleAI();
    TestTrue(TEXT("Rammer commits through the opponent"),A->BotIntent==ECRBotIntent::Pursue&&FMath::Abs(A->Vehicle->SteeringInput)<.15f&&A->Vehicle->ThrottleInput>.8f);
    A->BotStyle=ECRBotStyle::Flanker;A->ThinkVehicleAI();
    TestTrue(TEXT("Flanker chooses a different approach and steering"),A->BotIntent==ECRBotIntent::Flank&&FMath::Abs(A->BotTacticGoal.Y)>500&&FMath::Abs(A->Vehicle->SteeringInput)>.15f);
    // A damaged driver must not ignore a repair pickup to keep attacking.
    A->Vehicle->Health=A->Vehicle->MaxHealth()*.2f;
    auto* Orb=F.W->SpawnActor<ACRPowerup>(FVector(-800,450,100),FRotator::ZeroRotator,F.P);Orb->Kind=ECRPickupKind::Repair;Orb->ReadyAt=0;Orb->RefreshPickup();
    A->ThinkVehicleAI();TestTrue(TEXT("Repair orb takes precedence over an adjacent opponent"),A->BotIntent==ECRBotIntent::Repair&&FVector::Dist(A->BotTacticGoal,Orb->GetActorLocation())<1);
    Orb->ReadyAt=9999;A->ThinkVehicleAI();
    TestTrue(TEXT("Unavailable repair leads to withdrawal, not charging"),A->BotIntent==ECRBotIntent::Withdraw&&FVector::DotProduct(A->BotTacticGoal-A->Vehicle->GetActorLocation(),E->GetActorLocation()-A->GetActorLocation())<0);
    A->Vehicle->Health=A->Vehicle->MaxHealth();A->ThinkVehicleAI();TestTrue(TEXT("Repaired bot resumes combat"),A->BotIntent==ECRBotIntent::Flank||A->BotIntent==ECRBotIntent::Pursue);
    A->BotStyle=ECRBotStyle::Survivor;A->Vehicle->Health=A->Vehicle->MaxHealth()*.55f;A->ThinkVehicleAI();TestTrue(TEXT("Cautious driver backs off earlier"),A->BotIntent==ECRBotIntent::Withdraw);
    F.S->bOvertime=true;A->ThinkVehicleAI();TestTrue(TEXT("Final-stage withdrawal remains in safe circle"),A->BotTacticGoal.Size2D()<=F.S->FinalZoneRadius()*.73f);
    TestTrue(TEXT("No style grants more speed, health or mass"),FMath::IsNearlyEqual(A->Vehicle->Speed(),B->Vehicle->Speed())&&FMath::IsNearlyEqual(A->Vehicle->Collision->GetMass(),B->Vehicle->Collision->GetMass()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRContactCameraTest,"CrashEscape.Feedback.DirectionalCamera",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRContactCameraTest::RunTest(const FString&)
{
    FVector2D Reference;
    for(int FPS:{30,60,120})
    {
        FCRContactCamera C;C.Add(1,FVector(1,.6,0));float Peak=0;
        for(int I=0;I<FPS;++I){C.Step(1.f/FPS);Peak=FMath::Max(Peak,float(C.Angle.Size()));if(I==FPS/10-1){if(FPS==30)Reference=C.Angle;else TestTrue(TEXT("Jolt matches across frame rates"),C.Angle.Equals(Reference,.0001));}}
        TestTrue(TEXT("Short controlled camera movement"),Peak>.9f&&Peak<3.f&&C.Angle.Size()<.001);
        TestTrue(TEXT("Setting zero completely removes jolt"),C.Rotation(0).IsZero());
    }
    FCRContactCamera L,R;L.Add(1,FVector(0,1,0));R.Add(1,FVector(0,-1,0));L.Step(.05f);R.Step(.05f);
    TestTrue(TEXT("Opposite-side impacts produce opposite roll"),FMath::IsNearlyEqual(L.Angle.Y,-R.Angle.Y)&&L.Angle.Y>0);
    for(int I=0;I<100;++I)L.Add(10,FVector(0,1,0));L.Step(.05f);TestTrue(TEXT("Simultaneous contact cannot grow camera amplitude unbounded"),L.Angle.Size()<4);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRContactFeedbackTest,"CrashEscape.Feedback.ContactAndTear",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRContactFeedbackTest::RunTest(const FString&)
{
    FFeelWorld F;F.W->SpawnActor<APlayerController>();auto* FX=ACRPolishFX::Get(F.W);
    ACRPolishFX::Contact(F.W,FVector(0,0,100),FVector(1,0,0),FVector(0,1400,0),1,0);
    const int Once=FX->ParticleCount();TestTrue(TEXT("Impact creates a compact burst"),Once>10&&Once<40);
    TestTrue(TEXT("Contact emits visible cosmetic fragments"),FX->ContactChipCount()>0);
    for(int I=0;I<10;++I)ACRPolishFX::Contact(F.W,FVector(0,0,100),FVector(-1,0,0),FVector::ZeroVector,1,0);
    TestEqual(TEXT("Two-body repeated contacts do not double the burst"),FX->ParticleCount(),Once);
    ACRPolishFX::Contact(F.W,FVector(250,0,100),FVector(1,0,0),FVector::ZeroVector,1,1);
    TestEqual(TEXT("Rubber adds dust without metal sparks"),FX->ParticleCount()-Once,3);
    auto* D=F.Bot(FVector(900,0,100),ECRVehicleKind::Muscle);auto* C=D->Vehicle.Get();const FVector Hit=C->GetActorTransform().TransformPosition(C->PanelHitPoint(0));
    for(int I=0;I<3;++I)C->DamagePanels(C->MaxHealth()*.19f,Hit);
    TestTrue(TEXT("A real detached panel emits one tear cue"),C->IsPanelDetached(0)&&C->TearFeedbackCount==1);
    C->DamagePanels(C->MaxHealth()*.19f,Hit);TestEqual(TEXT("Already missing panel does not repeatedly tear"),C->TearFeedbackCount,1);
    C->RepairAtGarage();for(int I=0;I<3;++I)C->DamagePanels(C->MaxHealth()*.19f,Hit);TestEqual(TEXT("Repaired panel can tear again"),C->TearFeedbackCount,2);
    TestTrue(TEXT("All feedback shares bounded particle pool"),FX->ParticleCount()<=ACRPolishFX::Budget);
    for(int I=0;I<20;++I)ACRPolishFX::Contact(F.W,FVector(I*150,300,100),FVector::UpVector,FVector(700,0,0),1,0);
    TestTrue(TEXT("Contact fragments remain within 96-bit budget"),FX->ContactChipCount()<=96);
    for(int I=0;I<120;++I)FX->Tick(1.f/60);
    TestEqual(TEXT("Cosmetic fragments all expire within two seconds"),FX->ContactChipCount(),0);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBotHazards,"CrashEscape.AI.VisibleRoadHazards",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBotHazards::RunTest(const FString&)
{
    FFeelWorld F;auto* D=F.Bot(FVector(0,0,100));auto* C=D->Vehicle.Get();
    C->Collision->SetPhysicsLinearVelocity(FVector(1100,0,0));++GFrameCounter;F.W->Tick(LEVELTICK_All,1.f/60);D->DriveBotTo(FVector(3000,0,100),0,false);
    TestTrue(TEXT("Unobstructed bot keeps straight heading"),FMath::Abs(C->SteeringInput)<.05f);
    auto* Trap=F.W->SpawnActor<ACRRoadTrap>(FVector(650,0,2),FRotator::ZeroRotator,F.P);Trap->Kind=ECRPickupKind::Teleport;
    D->DriveBotTo(FVector(3000,0,100),0,false);
    TestTrue(TEXT("Bot steers around visible portal"),FMath::Abs(C->SteeringInput)>.1f);
    TestTrue(TEXT("Bot brakes before visible portal"),C->ThrottleInput<0);
    Trap->SetActorLocation(FVector(-600,0,2));D->DriveBotTo(FVector(3000,0,100),0,false);
    TestTrue(TEXT("Trap behind does not redirect bot"),FMath::Abs(C->SteeringInput)<.05f);
    C->OilUntil=10;C->Collision->SetPhysicsLinearVelocity(FVector(1100,500,0));++GFrameCounter;F.W->Tick(LEVELTICK_All,1.f/60);D->DriveBotTo(FVector(3000,0,100),0,false);
    AddInfo(FString::Printf(TEXT("BOT_OIL steer=%.3f throttle=%.3f velocity=%s until=%.2f now=%.2f"),C->SteeringInput,C->ThrottleInput,*C->Collision->GetPhysicsLinearVelocity().ToString(),C->OilUntil,D->Time()));
    TestTrue(TEXT("Oil causes measured countersteer and less throttle"),C->SteeringInput<-.1f&&C->ThrottleInput<=.4f);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRImportedPanels,"CrashEscape.IntegratedFleet.BodyPanelDamage",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRImportedPanels::RunTest(const FString&)
{
 FFeelWorld F;int Cars=0,Panels=0;
 for(const auto& Model:CRMovingFleet::IntegratedModels)
 {
  if(Model.Kind==ECRVehicleKind::Hover)continue; // Original hover body stays intact.
  if(!CRFleetPanels::Find(Model.Kind))
  {
   auto* Intact=F.W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,F.P);Intact->Configure(Model.Kind);Intact->RefreshFleetPanels(true);
   TestFalse(TEXT("No incomplete layout is activated for an intact imported body"),Intact->PanelDamageEnabled());
   TestTrue(TEXT("Body without a panel layout remains fully visible"),Intact->MechanicalParts[0]->IsVisible()&&Intact->MechanicalParts[0]->GetStaticMesh());
   Intact->Destroy();continue;
  }
  auto* C=F.W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,F.P);C->Configure(Model.Kind);C->ParkOnGround();
  C->RefreshFleetPanels(true);
  TestTrue(TEXT("An impact activates matching imported panels"),C->PanelDamageEnabled());
  TestFalse(TEXT("Whole body cannot overlap the separated parts"),C->MechanicalParts[0]->IsVisible());
  for(int Slot=0;Slot<7;++Slot)if(auto* Part=C->PanelComponent(Slot))
  {
   ++Panels;C->RepairAtGarage();
   const bool IntactBody=CRFleetPanels::HasImpactParts(Model.Kind)?C->MechanicalParts[0]->IsVisible():Part->IsVisible();
   TestTrue(TEXT("Repair restores intact body, material and mesh without keeping impact panels active"),IntactBody&&Part->GetStaticMesh()&&Part->GetMaterial(0)&&C->PanelWear[Slot]==0);
   C->RefreshFleetPanels(true);TestTrue(TEXT("A subsequent impact restores the exact visible panel"),Part->IsVisible());
   const FVector Point=C->GetActorTransform().TransformPosition(C->PanelHitPoint(Slot));
   for(int Dose=0;Dose<3;++Dose)C->DamagePanels(C->MaxHealth()*.19f,Point);
   TestTrue(FString::Printf(TEXT("kind=%d slot=%d detaches only after accumulated damage"),int(Model.Kind),Slot),C->IsPanelDetached(Slot)&&!Part->IsVisible());
  }
  ++Cars;C->Destroy();
 }
 int Applicable=0;for(const auto& Model:CRMovingFleet::IntegratedModels)if(Model.Kind!=ECRVehicleKind::Hover&&CRFleetPanels::Find(Model.Kind))++Applicable;
 TestEqual(TEXT("Every applicable imported vehicle covered"),Cars,Applicable);TestTrue(TEXT("Actual mesh panels exercised"),Panels>=20);return true;
}
#endif
