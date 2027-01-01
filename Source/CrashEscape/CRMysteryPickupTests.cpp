#include "CRMysteryPickupQA.h"
#include "CRPickups.h"
#include "CRPassBomb.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMysteryPickupTest,"CrashEscape.Gameplay.MysteryPickup",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMysteryPickupTest::RunTest(const FString&)
{
    for(int Mask=0;Mask<4;++Mask)
    {
        int Counts[19]={};const bool Monkeys=(Mask&1)!=0,Repair=(Mask&2)!=0;
        for(int Ticket=0;Ticket<CRMysteryPickup::Tickets;++Ticket)++Counts[int(CRMysteryPickup::Result(Ticket,Monkeys,Repair))];
        TestEqual(TEXT("Bomb occupies exactly 70 percent, even when rewards are filtered"),Counts[int(ECRPickupKind::PassBomb)],1050);
        for(int Kind=1;Kind<=15;++Kind)
        {
            const bool Eligible=(Kind!=int(ECRPickupKind::Banana)||Monkeys)&&(Kind!=int(ECRPickupKind::Repair)||Repair);
            TestTrue(TEXT("Every eligible normal ability has nonzero chance"),Eligible?Counts[Kind]>0:Counts[Kind]==0);
            if(Mask==3)TestTrue(TEXT("Seventeen normal rewards share the remaining 30 percent within one ticket"),Counts[Kind]>=26&&Counts[Kind]<=27);
        }
        TestTrue(TEXT("EMP participates in ordinary rewards"),Counts[int(ECRPickupKind::EMP)]>0);
        TestEqual(TEXT("No empty rewards"),Counts[0],0);
    }
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_MysteryTest")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);State->EndTime=10000;State->StartTime=-10;State->Monkeys=1;W->BeginPlay();State->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Box->SetBoxExtent(FVector(10000,10000,25));Box->SetWorldLocation(FVector(0,0,-25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetCollisionObjectType(ECC_WorldStatic);Box->RegisterComponent();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,90),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
    auto* D=W->SpawnActor<ACRDriver>(FVector(0,-260,100),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Collector enters car"),D->Enter(Car));
    auto* Orb=W->SpawnActor<ACRPowerup>(D->GetActorLocation(),FRotator::ZeroRotator,P);Orb->Kind=ECRPickupKind::PassBomb;Orb->RefreshPickup();
    for(uint8 Slot=0;Slot<ACRDriver::AbilitySlotCount;++Slot)for(int Kind=1;Kind<=18;++Kind)
    {
        const auto Expected=ECRPickupKind(Kind);Orb->ReadyAt=0;Orb->bRelocateOnReady=false;
        D->HeldAbility=Slot>0?ECRPickupKind::Rocket:ECRPickupKind::None;
        D->SecondaryAbility=Slot>1?ECRPickupKind::Shield:ECRPickupKind::None;
        D->TertiaryAbility=ECRPickupKind::None;
        D->AbilityReady=D->SecondaryAbilityReady=D->TertiaryAbilityReady=D->SharedAbilityReady=0;Car->Health=Car->MaxHealth()-10;
        TestTrue(TEXT("Question orb collected into a free slot"),Orb->Collect(D));
        TestTrue(TEXT("Selected slot preserves question mark before activation"),D->AbilityInSlot(Slot)==ECRPickupKind::PassBomb);
        TestNull(TEXT("Picking up mystery never ignites a car"),ACRPassBomb::ForCar(Car));
        TestTrue(TEXT("Question orb has sixty second respawn"),Orb->ReadyAt-D->Time()>59);
        TestFalse(TEXT("Same orb cannot collect twice"),Orb->Collect(D));
        CRSeedMysteryForQA(Expected);D->UseAbilitySlot(Slot,FVector(3000,0,90));
        auto* Bomb=ACRPassBomb::ForCar(Car);
        if(Expected==ECRPickupKind::PassBomb)
        {
            TestNotNull(TEXT("Bomb result starts fuse on activation"),Bomb);
            TestTrue(TEXT("Activated bomb consumes selected slot"),D->AbilityInSlot(Slot)==ECRPickupKind::None);
            if(Bomb){TestTrue(TEXT("Twelve-second fuse starts now"),Bomb->Remaining()>11.9);Bomb->Destroy();}
        }
        else
        {
            TestNull(TEXT("Ordinary roll does not ignite car"),Bomb);
            TestTrue(TEXT("Ordinary outcomes stay in their slot except instant repair"),D->AbilityInSlot(Slot)==(Expected==ECRPickupKind::Repair?ECRPickupKind::None:Expected));
            if(Expected==ECRPickupKind::Repair)TestEqual(TEXT("Revealed repair heals immediately"),Car->Health,Car->MaxHealth());
        }
        if(Slot>0)TestTrue(TEXT("Roll preserves primary rocket"),D->HeldAbility==ECRPickupKind::Rocket);
        if(Slot>1)TestTrue(TEXT("Tertiary roll preserves secondary shield"),D->SecondaryAbility==ECRPickupKind::Shield);
    }
    Orb->ReadyAt=0;D->SharedAbilityReady=0;D->HeldAbility=ECRPickupKind::Rocket;D->SecondaryAbility=ECRPickupKind::Shield;
    D->TertiaryAbility=ECRPickupKind::Boost;
    TestFalse(TEXT("All slots full blocks collection"),Orb->Collect(D));TestTrue(TEXT("Full inventory leaves orb available"),Orb->Available());
    D->SecondaryAbility=ECRPickupKind::None;Car->ShieldUntil=D->Time()+5;
    TestTrue(TEXT("Shield permits storing unopened question"),Orb->Collect(D));
    D->SecondaryAbilityReady=0;CRSeedMysteryForQA(ECRPickupKind::PassBomb);D->UseAbilitySlot(1,FVector::ZeroVector);
    TestTrue(TEXT("Shield blocks opening and keeps mystery hidden"),D->SecondaryAbility==ECRPickupKind::PassBomb);
    Car->ShieldUntil=0;D->UseAbilitySlot(1,FVector::ZeroVector);
    auto* Bomb=ACRPassBomb::ForCar(Car);TestNotNull(TEXT("Blocked activation did not reroll RNG"),Bomb);if(Bomb)Bomb->Destroy();
    Orb->ReadyAt=0;Orb->Kind=ECRPickupKind::Rocket;D->HeldAbility=ECRPickupKind::None;
    TestTrue(TEXT("Normal rocket directly stores known rocket"),Orb->Collect(D));TestTrue(TEXT("Normal sphere bypasses lottery"),D->HeldAbility==ECRPickupKind::Rocket);
    TestTrue(TEXT("Rocket respawn unchanged"),Orb->ReadyAt-D->Time()<11);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
