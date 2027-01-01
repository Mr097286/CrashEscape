#include "CRGame.h"
#include "CRBombShard.h"
#include "CRGroundDamage.h"
#include "CRMovingFleetData.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FGripWorld
{
    UWorld* W;ACRGameState* S;
    FGripWorld()
    {
        W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
        W->InitializeActorsForPlay(FURL());S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=1000;
        W->BeginPlay();S->HandleBeginPlay();
        auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Floor->AddInstanceComponent(Box);
        Box->SetBoxExtent(FVector(30000,30000,50));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetCollisionObjectType(ECC_WorldStatic);Box->RegisterComponent();Box->SetWorldLocation(FVector(0,0,-50));
    }
    ~FGripWorld(){W->bIsTearingDown=true;W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);}
    void Step(int N){for(int I=0;I<N;++I){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}}
    ACRDriver* Person(FVector P,uint8 Style=10)
    {
        FActorSpawnParameters A;A.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* D=W->SpawnActor<ACRDriver>(P,FRotator::ZeroRotator,A);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);D->ColorIndex=Style;D->Refresh();return D;
    }
    ACRVehicle* Car(FVector P,ECRVehicleKind K=ECRVehicleKind::Muscle)
    {auto* C=W->SpawnActor<ACRVehicle>(P,FRotator::ZeroRotator);C->Configure(K);C->ParkOnGround();return C;}
    void AtSide(ACRDriver* D,ACRVehicle* C,int Side=1){D->SetActorLocation(C->GetActorLocation()+FVector(0,Side*(C->Collision->GetUnscaledBoxExtent().Y+85),60),false,nullptr,ETeleportType::TeleportPhysics);}
};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSideGripRules,"CrashEscape.Gameplay.SideGrip.RulesAndRelease",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSideGripRules::RunTest(const FString&)
{
    FGripWorld T;auto* C=T.Car(FVector(1000,0,120));auto* Rider=T.Person(FVector(1000,-280,120),7);TestTrue(TEXT("Driver enters"),Rider->Enter(C));
    auto* D=T.Person(FVector(1000,280,140));T.AtSide(D,C);
    D->ColorIndex=8;TestFalse(TEXT("Other characters keep their skill"),D->TrySideGrip(C));D->ColorIndex=10;
    D->SetActorLocation(C->GetActorLocation()+FVector(300,0,60));TestFalse(TEXT("No front bumper grab"),D->TrySideGrip(C));
    T.AtSide(D,C);TestTrue(TEXT("Punk can grab occupied side"),D->TrySideGrip(C));
    TestTrue(TEXT("Movement disabled only while holding"),D->GetCharacterMovement()->MovementMode==MOVE_None);
    TestFalse(TEXT("Holding cannot start dash"),D->CanFootDash());TestFalse(TEXT("Holding cannot enter car"),D->Enter(C));
    const float HP=D->HumanHealth;C->Collision->SetPhysicsLinearVelocity(FVector(500,0,0));D->ReceiveCarImpact(C,D->GetActorLocation());TestEqual(TEXT("Own handhold cannot run over holder"),D->HumanHealth,HP);
    D->GripPreviousVelocity=C->GetVelocity();T.Step(15);
    TestTrue(TEXT("Follows moving vehicle side"),D->SideGrip.Car==C&&FVector::Dist(D->GetActorLocation(),C->GetActorTransform().TransformPosition(D->SideGrip.Anchor))<3);
    D->UseSideGrip(FVector(0,1,0));T.Step(2);
    TestNull(TEXT("Second F releases"),D->SideGrip.Car.Get());TestTrue(TEXT("Release has outward and upward velocity"),D->GetVelocity().Y>250&&D->GetVelocity().Z>200);
    TestTrue(TEXT("Capsule collision restored"),D->GetCapsuleComponent()->GetCollisionEnabled()!=ECollisionEnabled::NoCollision);
    TestTrue(TEXT("Six second cooldown"),D->SideGripReadyAt>D->Time()+5.5f);T.AtSide(D,C);TestFalse(TEXT("No immediate regrab"),D->TrySideGrip(C));
    D->SideGripReadyAt=0;T.AtSide(D,C);C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);TestTrue(TEXT("Regrab setup"),D->TrySideGrip(C));
    T.Step(126);TestNull(TEXT("Two second limit releases"),D->SideGrip.Car.Get());TestTrue(TEXT("Timeout restores falling/walking"),D->GetCharacterMovement()->MovementMode!=MOVE_None);
    D->SideGripReadyAt=0;D->StaggerUntil=0;T.AtSide(D,C);TestTrue(TEXT("Impact setup"),D->TrySideGrip(C));
    C->Collision->SetPhysicsLinearVelocity(FVector(800,0,0));D->UpdateSideGrip(.016f);TestNull(TEXT("Hard hit shakes off"),D->SideGrip.Car.Get());
    D->SideGripReadyAt=0;T.AtSide(D,C);C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);TestTrue(TEXT("Death setup"),D->TrySideGrip(C));
    D->ProtectedUntil=0;D->Hurt(1000,TEXT("Test"));TestTrue(TEXT("Holder stays vulnerable to outside damage"),D->bDead&&!D->SideGrip.Car);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSideGripCover,"CrashEscape.Gameplay.SideGrip.ObstaclesAndFleet",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSideGripCover::RunTest(const FString&)
{
    FGripWorld T;
    for(const auto& ActiveModel:CRMovingFleet::ActiveModels)
    {
        const int K=int(ActiveModel.Kind);auto* C=T.Car(FVector(K*1600,0,130),ActiveModel.Kind);auto* R=T.Person(C->GetActorLocation()+FVector(0,-280,60),7);R->Enter(C);
        auto* D=T.Person(C->GetActorLocation()+FVector(0,280,60));T.AtSide(D,C);
        const bool Held=D->TrySideGrip(C);TestTrue(*FString::Printf(TEXT("Fleet kind %d accepts side grip"),K),Held);
        if(Held){C->ShatterFromBomb();TestNull(TEXT("Destroying carrier releases holder"),D->SideGrip.Car.Get());TestFalse(TEXT("No frozen movement after blast"),D->GetCharacterMovement()->MovementMode==MOVE_None);}
        D->Destroy();R->Destroy();
    }
    auto* C=T.Car(FVector(0,3000,130));auto* R=T.Person(FVector(0,2720,140),7);R->Enter(C);auto* D=T.Person(FVector(0,3300,150));T.AtSide(D,C);
    auto* Wall=T.W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Wall);Wall->SetRootComponent(B);Wall->AddInstanceComponent(B);B->SetBoxExtent(FVector(250,8,200));B->SetCollisionProfileName(TEXT("BlockAll"));B->RegisterComponent();B->SetWorldLocation((D->GetActorLocation()+C->GetActorLocation())*.5+FVector(0,30,0));
    B->SetWorldLocation(C->GetActorLocation()+FVector(0,C->Collision->GetUnscaledBoxExtent().Y+55,50));
    TestFalse(TEXT("Wall blocks reaching car"),D->TrySideGrip(C));Wall->Destroy();
    R->ExitVehicle(true);R->SetActorLocation(FVector(0,1000,140));TestTrue(TEXT("Empty vehicles can also be grabbed"),D->TrySideGrip(C));D->ReleaseSideGrip();
    D->ProtectedUntil=0;D->SetActorLocation(C->GetActorLocation()+FVector(280,0,0));C->Collision->SetPhysicsLinearVelocity(FVector(700,0,0));D->ReceiveCarImpact(C,D->GetActorLocation());TestTrue(TEXT("Unattached frontal runover remains fatal"),D->bDead);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSideGripAccess,"CrashEscape.Gameplay.SideGrip.OwnExitAndTargets",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSideGripAccess::RunTest(const FString&)
{
    FGripWorld T;
    auto* C=T.Car(FVector(1000,0,130));auto* D=T.Person(C->GetActorLocation()+FVector(0,280,60));
    TestTrue(TEXT("Enter own car"),D->Enter(C));T.Step(15);
    D->Interact();TestNull(TEXT("E exits normally"),D->Vehicle.Get());
    // Deliberately do not move the player to the old idealized fixture position.
    const FVector ExitPosition=D->GetActorLocation();D->UseSideGrip(FVector::ZeroVector);
    TestTrue(*FString::Printf(TEXT("F grabs own empty car after E, at %s (%s)"),*ExitPosition.ToString(),*D->PickupNotice),D->SideGrip.Car==C);
    TestNull(TEXT("Grabbing is distinct from entering the driver seat"),C->Driver.Get());
    D->UseSideGrip(FVector(0,1,0));D->UseSideGrip(FVector::ZeroVector);
    TestTrue(TEXT("Cooldown is explained on screen"),!D->SideGrip.Car&&D->PickupNotice.Contains(TEXT("перезарядка")));
    D->Destroy();C->Destroy();

    // The visible side of a compact car extends past its short belly collider.
    for(int Side:{-1,1})
    {
        C=T.Car(FVector(1000,Side*4000,130));auto* Owner=T.Person(C->GetActorLocation()+FVector(0,-Side*280,60),7);Owner->Enter(C);
        D=T.Person(C->GetActorLocation()+FVector(C->Collision->GetUnscaledBoxExtent().X*.85,Side*(C->Collision->GetUnscaledBoxExtent().Y+85),60));
        D->UseSideGrip(FVector::ZeroVector);
        TestTrue(*FString::Printf(TEXT("Occupied door outside former narrow zone, side %d (%s)"),Side,*D->PickupNotice),D->SideGrip.Car==C);
        D->Destroy();Owner->Destroy();C->Destroy();
    }

    // Keep the fixture outside the enlarged muscle hull and its capsule clearance. Keep the
    // character's 32 cm capsule outside it, while this invalid target is nearer.
    D=T.Person(FVector(0,10000,150));auto* Front=T.Car(FVector(320,10000,130));auto* SideCar=T.Car(FVector(0,9665,130));
    TestTrue(TEXT("Front target is nearer than the valid side target"),FVector::DistSquared(D->GetActorLocation(),Front->GetActorLocation())<FVector::DistSquared(D->GetActorLocation(),SideCar->GetActorLocation()));
    D->UseSideGrip(FVector::ZeroVector);
    TestTrue(*FString::Printf(TEXT("An invalid nearer front bumper cannot hide a reachable side (%s)"),*D->PickupNotice),D->SideGrip.Car==SideCar);
    D->Destroy();Front->Destroy();SideCar->Destroy();
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSideGripEmptyFleet,"CrashEscape.Gameplay.SideGrip.EmptyFleet",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSideGripEmptyFleet::RunTest(const FString&)
{
    FGripWorld T;
    for(const auto& ActiveModel:CRMovingFleet::ActiveModels)
    {
        const int K=int(ActiveModel.Kind);auto* C=T.Car(FVector(K*1600,0,130),ActiveModel.Kind);auto* D=T.Person(C->GetActorLocation()+FVector(0,280,60));T.AtSide(D,C);
        D->UseSideGrip(FVector::ZeroVector);
        TestTrue(*FString::Printf(TEXT("Empty fleet kind %d can be grabbed (%s)"),K,*D->PickupNotice),D->SideGrip.Car==C);
        D->Destroy();C->Destroy();
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSideGripAfterWreck,"CrashEscape.Gameplay.SideGrip.AfterWreck",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSideGripAfterWreck::RunTest(const FString&)
{
    for(bool Occupied:{false,true})
    {
        FGripWorld T;auto* Own=T.Car(FVector(1000,0,130));auto* D=T.Person(Own->GetActorLocation()+FVector(0,280,60));
        TestTrue(TEXT("Player drives before breakdown"),D->Enter(Own));Own->Damage(100000);
        T.Step(30);D->Interact();
        TestNull(TEXT("Player exits during the burning warning"),D->Vehicle.Get());T.Step(155);
        TestTrue(TEXT("Escaping before destruction leaves a living player"),Own->bBombShattered&&!D->Vehicle&&!D->bDead);
        for(int I=0;I<240&&!D->GetCharacterMovement()->IsMovingOnGround();++I)T.Step(1);
        TestTrue(TEXT("Ejected player lands naturally"),D->GetCharacterMovement()->IsMovingOnGround()&&!D->bDead);
        // Keep the real post-explosion player position, health and skill cooldown.
        auto* Target=T.Car(D->GetActorLocation()+FVector(0,-260,40));
        if(Occupied){auto* Rider=T.Person(Target->GetActorLocation()+FVector(0,-280,80),7);TestTrue(TEXT("Other driver enters rescue car"),Rider->Enter(Target));}
        D->UseSideGrip(FVector::ZeroVector);
        TestTrue(*FString::Printf(TEXT("F after wreck grabs %s car (%s)"),Occupied?TEXT("occupied"):TEXT("empty"),*D->PickupNotice),D->SideGrip.Car==Target);
        if(D->SideGrip.Car==Target)
        {
            Target->Collision->SetPhysicsLinearVelocity(FVector(300,0,0));D->GripPreviousVelocity=Target->GetVelocity();T.Step(15);
            TestTrue(TEXT("Post-wreck holder follows moving car"),D->SideGrip.Car==Target);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRCriticalRules,"CrashEscape.Gameplay.CriticalVehicle.ExitOrEject",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRCriticalRules::RunTest(const FString&)
{
    FGripWorld T;
    int32 Index=0;
    for(const auto& ActiveModel:CRMovingFleet::ActiveModels)
    {
        const int K=int(ActiveModel.Kind);
        // Every exit needs a supporting surface inside the test floor.
        const FVector Position((Index%4)*2400-3600,(Index/4)*2400-3600,130);
        ++Index;
        auto* C=T.Car(Position,ActiveModel.Kind);auto* D=T.Person(C->GetActorLocation()+FVector(0,-280,60),7);TestTrue(TEXT("Entry"),D->Enter(C));
        C->Damage(100000);const float At=C->CriticalExplodesAt;
        TestTrue(TEXT("Lethal damage first ignites, retaining driver"),C->IsCritical()&&!C->bBombShattered&&D->Vehicle==C);
        TestTrue(TEXT("Hidden three second escape window"),FMath::Abs(At-D->Time()-3.f)<.01f);
        C->Damage(100000);C->RepairAtGarage();TestTrue(TEXT("Repeated damage/repair cannot reset timer"),C->CriticalExplodesAt==At&&C->Health==0);
        TestFalse(TEXT("Wreck in progress cannot be entered"),C->IsAvailable());
        T.Step(40);TestFalse(TEXT("No explosion before deadline"),C->bBombShattered);
        if(K%2==0){D->Interact();TestNull(TEXT("E exits during warning"),D->Vehicle.Get());}
        T.Step(144);TestTrue(TEXT("Explosion happens after warning"),C->bBombShattered&&C->bWreckBlastApplied);
        TestNull(TEXT("Seat is released"),D->Vehicle.Get());
        if(K%2)TestTrue(TEXT("Occupant remaining inside dies"),D->bDead);
        else TestTrue(TEXT("Voluntary exit survives"),!D->bDead&&D->HumanHealth==100);
        int32 Hulls=0;
        TSet<UStaticMesh*> ShardAssets;
        for(TActorIterator<ACRBombShard> I(T.W);I;++I)if(I->GetOwner()==C)
        {
            if(I->bCharredHull)++Hulls;
            else ShardAssets.Add(I->Asset);
        }
        TestEqual(FString::Printf(TEXT("kind=%d retains one charred hull"),K),Hulls,1);
        for(int32 Part=0;Part<ActiveModel.Count;++Part)if(ActiveModel.Parts[Part].Type==2)
            TestTrue(FString::Printf(TEXT("kind=%d scatters its original wheel %d"),K,Part),
                ShardAssets.Contains(C->MechanicalParts[Part]->GetStaticMesh()));
        D->Destroy();
    }
    auto* Bomb=T.Car(FVector(0,4000,130));Bomb->Damage(100000,{},false,0,true);TestTrue(TEXT("Fuse expiry retains immediate detonation"),Bomb->bBombShattered&&!Bomb->IsCritical());
    return true;
}
#endif


