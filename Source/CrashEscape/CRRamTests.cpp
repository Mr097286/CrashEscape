#include "CRGame.h"
#include "CRRamAbility.h"
#include "CRMovingFleetData.h"
#include "CRPickups.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FRamWorld
{
    UWorld* W;ACRGameState* S;FActorSpawnParameters P;
    FRamWorld(){W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;Box(FVector(0,0,-25),FVector(20000,20000,25));}
    ~FRamWorld(){W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
    AActor* Box(FVector At,FVector Size){auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(Size);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->RegisterComponent();B->SetWorldLocation(At);return A;}
    ACRVehicle* Car(int K,FVector At){auto* C=W->SpawnActor<ACRVehicle>(At,FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind(K));C->ParkOnGround();return C;}
    ACRDriver* Driver(ACRVehicle* C){auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,280,60),FRotator::ZeroRotator,P);W->SpawnActor<AAIController>()->Possess(D);D->SetActorTickEnabled(false);D->Enter(C);return D;}
    void Step(int N,ACRVehicle* Drive=nullptr){for(int I=0;I<N;++I){if(Drive)Drive->SetDriveInput(1,0);++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRamFleet,"CrashEscape.Gameplay.Ram.FleetAndExpiry",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRamFleet::RunTest(const FString&)
{
    TArray<int32> Kinds;
    for(int K=0;K<14;++K)Kinds.Add(K);
    for(const auto& Model:CRMovingFleet::ActiveModels)Kinds.AddUnique(int32(Model.Kind));
    for(int32 K:Kinds)
    {
        FRamWorld T;auto* C=T.Car(K,FVector(0,0,130));auto* D=T.Driver(C);TestEqual(TEXT("Driver seated"),D->Vehicle.Get(),C);T.Step(20);
        TestTrue(TEXT("Ram activates on every vehicle"),ACRRamAbility::Activate(D));auto* R=ACRRamAbility::ForCar(C);if(!TestNotNull(TEXT("Bumper exists"),R))continue;
        TestTrue(TEXT("Bumper clears road"),R->LocalCenter.Z-R->HalfSize.Z*1.1>-C->WheelBottom()+10);
        TestTrue(TEXT("Front placement"),R->LocalCenter.X>C->Collision->GetUnscaledBoxExtent().X*.5);
        TestTrue(TEXT("Proportional width bounded for all body types"),R->HalfSize.Y>=48&&R->HalfSize.Y<=250);
        TestFalse(TEXT("Cannot stack ram on same car"),ACRRamAbility::Activate(D));
        T.Step(150);TestTrue(TEXT("Still armed at 2.5 seconds"),R->IsArmed());T.Step(32);TestFalse(TEXT("Cannot hit beyond 3 seconds"),R->IsArmed());T.Step(25);TestNull(TEXT("Visual actor cleaned up"),ACRRamAbility::ForCar(C));
        AddInfo(FString::Printf(TEXT("RAM_FLEET kind=%d passed"),K));
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRamContact,"CrashEscape.Gameplay.Ram.ContactRules",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRamContact::RunTest(const FString&)
{
    FRamWorld T;auto* A=T.Car(0,FVector(0,0,130));auto* D=T.Driver(A);auto* B=T.Car(12,FVector(1200,0,130));T.Driver(B);T.Step(15);
    TestTrue(TEXT("Activate"),ACRRamAbility::Activate(D));auto* R=ACRRamAbility::ForCar(A);if(!R)return false;
    const FVector Front=A->GetActorLocation()+FVector(300,0,0);A->Collision->SetPhysicsLinearVelocity(FVector(1500,0,0));
    TestFalse(TEXT("Slow contact preserves charge"),R->Strike(B,Front,150));
    TestFalse(TEXT("Rear cannot trigger front ram"),R->Strike(B,A->GetActorLocation()-FVector(200,0,0),1500));
    TestFalse(TEXT("Side cannot trigger ram"),R->Strike(B,A->GetActorLocation()+FVector(0,200,0),1500));
    const float HP=B->Health,Own=A->Health;TestTrue(TEXT("Front hit consumes once"),R->Strike(B,Front,1500));
    TestTrue(TEXT("Meaningful target damage"),B->Health<HP-10);TestEqual(TEXT("Source takes zero contact damage"),A->Health,Own);
    TestTrue(TEXT("Source gets feedback without a dent"),A->Dents.IsEmpty()&&A->ImpactCount==0&&A->ContactFeedbackCount>0);
    const float After=B->Health;TestFalse(TEXT("A second target cannot receive same charge"),R->Strike(B,Front,1500));TestEqual(TEXT("No duplicated damage"),B->Health,After);
    R->Destroy();T.Step(2);A->Health=A->MaxHealth();B->Health=B->MaxHealth();B->ShieldUntil=D->Time()+10;ACRRamAbility::Activate(D);R=ACRRamAbility::ForCar(A);A->Collision->SetPhysicsLinearVelocity(FVector(1500,0,0));
    TestTrue(TEXT("Shield intercepts strike"),R&&R->Strike(B,Front,1500));TestEqual(TEXT("Shield prevents enhanced hull damage"),B->Health,B->MaxHealth());
    TestEqual(TEXT("Shield does not reflect contact damage into the powered car"),A->Health,A->MaxHealth());
    TestTrue(TEXT("Intercept visibly flashes the shield"),B->ShieldFlashUntil>D->Time());
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRamSweep,"CrashEscape.Gameplay.Ram.SweepAndWall",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRamSweep::RunTest(const FString&)
{
    for(bool Wall:{false,true})
    {
        FRamWorld T;auto* A=T.Car(0,FVector(0,0,130));auto* D=T.Driver(A);auto* B=T.Car(12,FVector(1100,0,130));T.Driver(B);if(Wall)T.Box(FVector(640,0,130),FVector(20,350,180));T.Step(20);
        const float Own=A->Health,HP=B->Health;ACRRamAbility::Activate(D);A->Collision->SetPhysicsLinearVelocity(FVector(1600,0,0));T.Step(80,A);
        if(Wall)
        {
            TestTrue(TEXT("Solid wall blocks ram damage through it"),B->Health>HP-.5f);
            TestTrue(TEXT("Static obstacles retain impact cost"),A->Health<Own-.1f);
        }
        else
        {
            TestTrue(TEXT("Moving bumper catches actual target without direct Strike call"),B->Health<HP-8);
            TestTrue(TEXT("Only regular driving wear remains on the rammer"),Own-A->Health<.05f&&A->Dents.IsEmpty()&&A->ImpactCount==0);
        }
        TestTrue(TEXT("Single contact or wall consumes charge"),!ACRRamAbility::ForCar(A)||!ACRRamAbility::ForCar(A)->IsArmed());
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRTwoSlotsRam,"CrashEscape.Gameplay.Ram.TwoSlotInventory",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRTwoSlotsRam::RunTest(const FString&)
{
    FRamWorld Scene;
    auto* Car=Scene.Car(0,FVector(0,0,130));
    auto* Driver=Scene.Driver(Car);
    Scene.Step(20);
    TestTrue(TEXT("Boost occupies the first slot"),Driver->StoreAbility(ECRPickupKind::Boost));
    TestTrue(TEXT("Rocket occupies the second slot"),Driver->StoreAbility(ECRPickupKind::Rocket));
    TestTrue(TEXT("Ram occupies the third slot"),Driver->StoreAbility(ECRPickupKind::Ram));
    TestFalse(TEXT("Fourth pickup cannot overwrite any slot"),Driver->StoreAbility(ECRPickupKind::Shield));
    Driver->UseAbilitySlot(3,FVector::ZeroVector);
    TestNull(TEXT("Invalid slot cannot activate Ram"),ACRRamAbility::ForCar(Car));
    TestEqual(TEXT("Invalid index leaves the third slot intact"),Driver->TertiaryAbility,ECRPickupKind::Ram);
    Driver->UseAbilitySlot(2,FVector::ZeroVector);
    TestNotNull(TEXT("Third slot activates Ram"),ACRRamAbility::ForCar(Car));
    TestEqual(TEXT("Ram consumes the third slot"),Driver->TertiaryAbility,ECRPickupKind::None);
    Driver->UseAbilitySlot(0,FVector::ZeroVector);
    TestEqual(TEXT("Same frame activation in the other slot is rejected"),Driver->HeldAbility,ECRPickupKind::Boost);
    Scene.Step(16);
    Driver->UseAbilitySlot(0,FVector::ZeroVector);
    TestEqual(TEXT("Boost activates after shared cooldown"),Driver->HeldAbility,ECRPickupKind::None);
    TestTrue(TEXT("Boost applies to the driver"),Driver->BoostUntil>Driver->Time());

    TestTrue(TEXT("Primary can store another ram"),Driver->StoreAbility(ECRPickupKind::Ram));
    TestTrue(TEXT("Third slot can store a new sphere"),Driver->StoreAbility(ECRPickupKind::Shield));
    Scene.Step(16);
    const float Ready=Driver->SharedAbilityReady;
    Driver->UseAbilitySlot(0,FVector::ZeroVector);
    TestEqual(TEXT("Cannot waste another ram while armed"),Driver->HeldAbility,ECRPickupKind::Ram);
    TestEqual(TEXT("Failed use does not extend shared lock"),Driver->SharedAbilityReady,Ready);
    auto* Orb=Scene.W->SpawnActor<ACRPowerup>(Driver->GetActorLocation(),FRotator::ZeroRotator,Scene.P);
    Orb->Kind=ECRPickupKind::Repair;
    Orb->RefreshPickup();
    Car->Health=Car->MaxHealth()*.5f;
    TestTrue(TEXT("Instant repair works with all slots occupied"),Orb->Collect(Driver));
    TestEqual(TEXT("Instant repair restores health"),Car->Health,Car->MaxHealth());
    TestEqual(TEXT("Repair preserves primary ram"),Driver->HeldAbility,ECRPickupKind::Ram);
    TestEqual(TEXT("Repair preserves secondary rocket"),Driver->SecondaryAbility,ECRPickupKind::Rocket);
    TestEqual(TEXT("Repair preserves tertiary shield"),Driver->TertiaryAbility,ECRPickupKind::Shield);
    return true;
}
#endif
