#include "CRGame.h"
#include "CRCombatAbilities.h"
#include "CRGameplayExperiments.h"
#include "CRPickups.h"
#include "CRDriveProfiles.h"
#include "CRDestructibleProp.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDualAbilityTest,"CrashEscape.Gameplay.DualAbilitySlots",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDualAbilityTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_DualAbilityTest")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,100),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);
    auto* D=W->SpawnActor<ACRDriver>(FVector(0,-260,100),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Enter test car"),D->Enter(C));
    TestFalse(TEXT("None cannot fill inventory"),D->StoreAbility(ECRPickupKind::None));
    TestFalse(TEXT("Invalid enum cannot fill inventory"),D->StoreAbility(ECRPickupKind(255)));
    TestTrue(TEXT("First pickup enters primary"),D->StoreAbility(ECRPickupKind::Boost));
    TestTrue(TEXT("Second pickup enters secondary"),D->StoreAbility(ECRPickupKind::Shield));
    TestEqual(TEXT("Third slot is the next free slot"),D->FreeAbilitySlot(),2);
    TestTrue(TEXT("Third pickup enters tertiary"),D->StoreAbility(ECRPickupKind::Repair));
    TestEqual(TEXT("All slots occupied"),D->FreeAbilitySlot(),INDEX_NONE);
    TestFalse(TEXT("Fourth pickup cannot overwrite any slot"),D->StoreAbility(ECRPickupKind::Rocket));
    D->UseAbilitySlot(3,FVector::ZeroVector);D->UseAbilitySlot(255,FVector::ZeroVector);
    TestTrue(TEXT("Invalid client slot leaves inventory intact"),D->HeldAbility==ECRPickupKind::Boost&&D->SecondaryAbility==ECRPickupKind::Shield&&D->TertiaryAbility==ECRPickupKind::Repair);
    C->Health=C->MaxHealth()*.5f;
    D->AbilityReady=D->SecondaryAbilityReady=D->Time()+10;
    D->UseAbilitySlot(2,FVector::ZeroVector);
    TestTrue(TEXT("Tertiary activates despite primary and secondary cooldown"),C->Health==C->MaxHealth()&&D->TertiaryAbility==ECRPickupKind::None&&D->TertiaryAbilityReady>D->Time());
    TestTrue(TEXT("Tertiary does not consume other charges"),D->HeldAbility==ECRPickupKind::Boost&&D->SecondaryAbility==ECRPickupKind::Shield);
    TestEqual(TEXT("Spent third slot is available for another pickup"),D->FreeAbilitySlot(),2);
    D->SharedAbilityReady=D->SecondaryAbilityReady=0;
    D->AbilityReady=D->Time()+5;D->UseAbilitySlot(1,FVector::ZeroVector);
    TestTrue(TEXT("Secondary activates despite primary cooldown"),D->SecondaryAbility==ECRPickupKind::None&&C->ShieldUntil>D->Time());
    TestTrue(TEXT("Secondary does not consume primary"),D->HeldAbility==ECRPickupKind::Boost);
    D->SharedAbilityReady=0;D->AbilityReady=0;D->SecondaryAbilityReady=D->Time()+10;D->UseAbilitySlot(0,FVector::ZeroVector);
    TestTrue(TEXT("Primary activates despite secondary cooldown"),D->HeldAbility==ECRPickupKind::None&&D->BoostUntil>D->Time());
    D->StoreAbility(ECRPickupKind::Rocket);D->StoreAbility(ECRPickupKind::Repair);
    D->SharedAbilityReady=0;C->Health=C->MaxHealth()*.5f;D->SecondaryAbilityReady=0;D->UseAbilitySlot(1,FVector::ZeroVector);
    TestEqual(TEXT("Manual repair restores health"),C->Health,C->MaxHealth());
    TestTrue(TEXT("Repair consumes only its own slot"),D->SecondaryAbility==ECRPickupKind::None&&D->HeldAbility==ECRPickupKind::Rocket);
    D->StoreAbility(ECRPickupKind::Jump);D->SharedAbilityReady=0;D->SecondaryAbilityReady=0;C->GroundedWheels=0;D->UseAbilitySlot(1,FVector::ZeroVector);
    TestTrue(TEXT("Failed jump leaves charge"),D->SecondaryAbility==ECRPickupKind::Jump);
    D->bDead=true;D->UseAbilitySlot(0,FVector(1000,0,100));TestTrue(TEXT("Dead player cannot fire stored rocket"),D->HeldAbility==ECRPickupKind::Rocket);D->bDead=false;
    D->SecondaryAbility=ECRPickupKind::Repair;C->Health=C->MaxHealth()*.4f;
    TestTrue(TEXT("Bot can decide to use secondary repair without enemy"),CRCombat::ShouldBotUse(D,nullptr,ECRPickupKind::Repair));
    D->HeldAbility=ECRPickupKind::None;C->GroundedWheels=4;D->SetActorTickEnabled(false);D->ThinkVehicleAI();
    TestTrue(TEXT("Bot actually consumes secondary repair with no target"),D->SecondaryAbility==ECRPickupKind::None&&C->Health==C->MaxHealth());
    D->HeldAbility=ECRPickupKind::Shield;D->AbilityReady=0;D->Vehicle=nullptr;C->Driver=nullptr;D->UseAbilitySlot(0,FVector::ZeroVector);
    TestTrue(TEXT("On-foot activation preserves inventory"),D->HeldAbility==ECRPickupKind::Shield);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDriveInventoryPhysicsTest,"CrashEscape.Physics.KickdownAndMaterialMass",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDriveInventoryPhysicsTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_KickdownTest")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* C=W->SpawnActor<ACRVehicle>();
    for(int Kind=0;Kind<14;++Kind)
    {
        C->Configure(ECRVehicleKind(Kind));C->CurrentGear=4;C->GroundedWheels=4;C->ThrottleInput=1;
        C->UpdateTransmission(1.f/60,C->Speed(),true);C->CurrentGear=5;
        C->UpdateTransmission(1.f/60,300,true);
        TestEqual(FString::Printf(TEXT("Fleet %d downshifts after abrupt slowdown without waiting several shifts"),Kind),int(C->CurrentGear),1);
        C->CurrentGear=5;C->GroundedWheels=0;C->UpdateTransmission(1.f/60,300,true);
        TestEqual(TEXT("Airborne slowdown cannot trigger kickdown"),int(C->CurrentGear),5);
        C->GroundedWheels=4;C->CurrentGear=-1;C->UpdateTransmission(1.f/60,-500,true);
        TestEqual(TEXT("Rolling reverse still brakes before engaging forward"),int(C->CurrentGear),-1);
    }
    C->Collision->SetMassOverrideInKg(NAME_None,450,true);
    auto* Light=W->SpawnActor<ACRDestructibleProp>();Light->Kind=ECRPropKind::Tree;
    TestFalse(TEXT("Light vehicle does not fell a tree at marginal speed"),Light->ReceiveImpact(560,FVector::ZeroVector,C));
    C->Collision->SetMassOverrideInKg(NAME_None,1800,true);
    auto* Heavy=W->SpawnActor<ACRDestructibleProp>();Heavy->Kind=ECRPropKind::Tree;
    TestTrue(TEXT("Heavier vehicle breaks same tree at same speed"),Heavy->ReceiveImpact(560,FVector::ZeroVector,C));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRInterceptTest,"CrashEscape.AI.ProjectileIntercept",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRInterceptTest::RunTest(const FString&)
{
    const FVector Origin=FVector::ZeroVector,Target(2400,0,0),Velocity(0,1100,0);
    const FVector Aim=CRCombat::InterceptAim(Origin,FVector::ZeroVector,Target,Velocity);
    const double Flight=Aim.Size()/4200;
    TestTrue(TEXT("Intercept reaches lateral target at projectile arrival"),(Aim-(Target+Velocity*Flight)).Size()<.01);
    TestTrue(TEXT("Equal shooter and target velocity cancels lead"),CRCombat::InterceptAim(Origin,Velocity,Target,Velocity).Equals(Target,.01));
    TestTrue(TEXT("Stationary target needs no lead"),CRCombat::InterceptAim(Origin,FVector::ZeroVector,Target,FVector::ZeroVector).Equals(Target,.01));
    TestFalse(TEXT("Uncatchable target produces finite bounded aim"),CRCombat::InterceptAim(Origin,FVector::ZeroVector,Target,FVector(5000,0,0)).ContainsNaN());
    return true;
}
#endif
