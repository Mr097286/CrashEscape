#include "CRChaosAbilities.h"
#include "CRPickups.h"
#include "CRCombatAbilities.h"
#include "CRBowl.h"
#include "CRMonkeyAssets.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRChaosTest,"CrashEscape.Gameplay.ChaosPickups",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRChaosTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_ChaosPickups")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    auto Solid=[&](FVector P,FVector E){auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(E);B->SetWorldLocation(P);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetMobility(EComponentMobility::Static);B->RegisterComponent();return A;};
    Solid(FVector(0,0,-25),FVector(50000,50000,25));
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Tick=[&](int32 N){for(int32 i=0;i<N;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    auto Car=[&](FVector At){auto* C=W->SpawnActor<ACRVehicle>(At,FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);C->ParkOnGround();return C;};
    auto* Own=Car(FVector(-2000,0,90));auto* Rival=Car(FVector(-800,0,90));auto* D=W->SpawnActor<ACRDriver>(FVector(-2000,-280,110),FRotator::ZeroRotator,P);auto* PC=W->SpawnActor<APlayerController>();PC->Possess(D);TestTrue(TEXT("Driver enters car"),D->Enter(Own));Tick(5);
    auto Use=[&](ECRPickupKind K,FVector Aim=FVector::ZeroVector){D->HeldAbility=K;D->AbilityReady=D->SharedAbilityReady=0;D->UseAbility(Aim);return D->HeldAbility==ECRPickupKind::None;};
    auto* Repair=W->SpawnActor<ACRPowerup>(D->GetActorLocation(),FRotator::ZeroRotator,P);Repair->Kind=ECRPickupKind::Repair;D->HeldAbility=ECRPickupKind::Rocket;
    TestFalse(TEXT("Intact car leaves repair sphere for others"),Repair->Collect(D));D->SecondaryAbility=ECRPickupKind::Shield;Own->Health-=65;Own->DetachedMechanical=1;Own->DetachedModules=1;
    D->TertiaryAbility=ECRPickupKind::Boost;
    TestTrue(TEXT("Damaged car collects repair with all slots full"),Repair->Collect(D));
    TestTrue(TEXT("Repair preserves all held abilities"),D->HeldAbility==ECRPickupKind::Rocket&&D->SecondaryAbility==ECRPickupKind::Shield&&D->TertiaryAbility==ECRPickupKind::Boost);
    D->SecondaryAbility=D->TertiaryAbility=ECRPickupKind::None;
    TestEqual(TEXT("Repair restores all HP"),Own->Health,Own->MaxHealth());TestEqual(TEXT("Repair restores wheels"),Own->DetachedMechanical,0u);TestEqual(TEXT("Repair restores panels"),Own->DetachedModules,0u);TestFalse(TEXT("Repair orb enters cooldown"),Repair->Available());Repair->Destroy();
    Own->GroundedWheels=0;TestFalse(TEXT("Airborne trap deployment keeps charge"),Use(ECRPickupKind::Oil));Own->GroundedWheels=4;TestTrue(TEXT("Oil deploys behind car"),Use(ECRPickupKind::Oil));
    ACRRoadTrap* Oil=nullptr;for(TActorIterator<ACRRoadTrap> It(W);It;++It)if(It->Kind==ECRPickupKind::Oil)Oil=*It;
    TestNotNull(TEXT("Oil exists"),Oil);
    if(Oil)
    {
        TestTrue(TEXT("Oil adds no invisible collider"),Oil->Surface->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
        Rival->SetActorLocation(Oil->GetActorLocation()+FVector(0,0,90),false,nullptr,ETeleportType::TeleportPhysics);Rival->GroundedWheels=4;
        TestFalse(TEXT("Trap has arming delay"),Oil->TryAffect(Rival,Rival->GetActorLocation()));Oil->BornAt=D->Time()-1;
        Rival->ShieldUntil=D->Time()+1;TestFalse(TEXT("Shield blocks oil"),Oil->TryAffect(Rival,Rival->GetActorLocation()));Rival->ShieldUntil=0;
        TestTrue(TEXT("Oil catches crossing car"),Oil->TryAffect(Rival,Rival->GetActorLocation()));TestTrue(TEXT("Oil grip timer set"),Rival->OilUntil>D->Time());Oil->Destroy();
        auto* Dry=Car(FVector(6000,2000,90));Rival->SetActorLocation(FVector(6000,0,90),false,nullptr,ETeleportType::TeleportPhysics);
        for(auto* C:{Dry,Rival}){C->bCoasting=true;C->Collision->SetPhysicsLinearVelocity(FVector(1100,600,0));}
        Tick(12);AddInfo(FString::Printf(TEXT("OIL wet lateral=%.1f dry=%.1f"),Rival->GetVelocity().Y,Dry->GetVelocity().Y));TestTrue(TEXT("Oil physically retains more sideways slip than dry tyres"),FMath::Abs(Rival->GetVelocity().Y)>FMath::Abs(Dry->GetVelocity().Y)+70);Dry->Destroy();Tick(140);TestTrue(TEXT("Oil wears off after leaving patch"),D->Time()>Rival->OilUntil);
    }
    TestTrue(TEXT("Portal deploys"),Use(ECRPickupKind::Teleport));ACRRoadTrap* Portal=nullptr;for(TActorIterator<ACRRoadTrap> It(W);It;++It)if(It->Kind==ECRPickupKind::Teleport)Portal=*It;
    if(TestNotNull(TEXT("Portal exists"),Portal))
    {
        Portal->BornAt=D->Time()-1;Rival->SetActorLocation(Portal->GetActorLocation()+FVector(0,0,90),false,nullptr,ETeleportType::TeleportPhysics);Rival->GroundedWheels=4;const FVector Before=Rival->GetActorLocation();
        Rival->ShieldUntil=D->Time()+1;TestFalse(TEXT("Shield blocks portal"),Portal->TryAffect(Rival,Before));Rival->ShieldUntil=0;
        TestTrue(TEXT("Portal transfers entrant"),Portal->TryAffect(Rival,Before));TestTrue(TEXT("Portal starts visible descent"),Rival->IsTeleporting()&&Rival->GetActorLocation().Equals(Before,1));Tick(FMath::CeilToInt(Rival->PortalState.Seconds*60)+2);TestTrue(TEXT("Destination is distant and above ground"),Rival->GetActorLocation().Z>2400&&FVector::Dist2D(Before,Rival->GetActorLocation())>1500);
        TestFalse(TEXT("Portal only triggers once"),Portal->TryAffect(Rival,Before));TestTrue(TEXT("Teleport chain protection enabled"),Rival->TeleportImmuneUntil>D->Time());const float BeforeLanding=Rival->Health;Tick(150);TestTrue(TEXT("Teleported car falls and lands within 2.5 seconds"),Rival->GetActorLocation().Z<160&&Rival->GroundedWheels>0);TestTrue(TEXT("Teleport landing deals seven percent HP once"),FMath::IsNearlyEqual(BeforeLanding-Rival->Health,Rival->MaxHealth()*.07f,.1f));const float AfterLanding=Rival->Health;Tick(60);TestEqual(TEXT("Landing damage does not repeat"),Rival->Health,AfterLanding);
    }
    auto ResetRival=[&](){Rival->ShieldUntil=0;Rival->SetActorLocationAndRotation(FVector(-800,0,90),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);Rival->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Rival->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);Rival->bCoasting=false;Rival->ParkOnGround();Rival->RepairAtGarage();Tick(3);};
    auto ClearMonkeys=[&](){for(TActorIterator<ACRMonkey> It(W);It;++It)It->Destroy();};
    ResetRival();auto* Wall=Solid(FVector(-1400,0,250),FVector(20,450,250));TestFalse(TEXT("Monkey targeting cannot pass through a wall"),Use(ECRPickupKind::MonkeyAttack,Rival->GetActorLocation()));Wall->Destroy();
    TestTrue(TEXT("Monkey orb targets rival"),Use(ECRPickupKind::MonkeyAttack,Rival->GetActorLocation()));
    Tick(2);
    int32 Count=0;
    ACRMonkey* Mounts[2]={};
    for(TActorIterator<ACRMonkey> It(W);It;++It)
    {
        if(It->LatchedCar!=Rival)continue;
        ++Count;
        TestTrue(TEXT("Each monkey attaches to the target car"),It->GetAttachParentActor()==Rival);
        if(It->LatchSlot>=0&&It->LatchSlot<UE_ARRAY_COUNT(Mounts))Mounts[It->LatchSlot]=*It;
        TestFalse(TEXT("Latched monkey does not collide with the car or block steering"),It->GetActorEnableCollision());
        const auto* Mesh=It->GetMesh()->GetSkeletalMeshAsset();
        TestTrue(TEXT("Monkey orb uses the Monkey01 skeletal mesh"),Mesh&&Mesh->GetPathName()==CRMonkeyAssets::Mesh);
        const auto* Instance=It->GetMesh()->GetSingleNodeInstance();
        const auto* Clip=Instance?Instance->GetAnimationAsset():nullptr;
        TestTrue(TEXT("Each mounting role uses its own strike animation"),
            Clip&&Clip->GetPathName()==(It->LatchSlot?CRMonkeyAssets::RoofStrike:CRMonkeyAssets::HoodStrike));
    }
    TestEqual(TEXT("Two monkeys latch onto car"),Count,2);
    if(TestNotNull(TEXT("Hood monkey spawned"),Mounts[0])&&TestNotNull(TEXT("Roof monkey spawned"),Mounts[1]))
    {
        const FTransform Frame=Rival->GetActorTransform();
        const FVector Hood=Frame.InverseTransformPosition(Mounts[0]->GetActorLocation());
        const FVector Roof=Frame.InverseTransformPosition(Mounts[1]->GetActorLocation());
        TestTrue(TEXT("The hood monkey is ahead and the roof monkey is higher"),Hood.X>Roof.X+45&&Roof.Z>Hood.Z+8);
    }
    const float HP=Rival->Health;
    Tick(60);
    const float AfterFirstSlaps=Rival->Health;
    TestTrue(TEXT("First strikes deal actual damage"),AfterFirstSlaps<HP);
    Tick(54);
    const float AfterSecondSlaps=Rival->Health;
    TestTrue(TEXT("Second strikes deal actual damage"),AfterSecondSlaps<AfterFirstSlaps);
    Tick(60);
    TestEqual(TEXT("A hold after the second slaps stops dealing damage"),Rival->Health,AfterSecondSlaps);
    TestTrue(TEXT("Both monkeys still cling after striking"),CRChaos::HasMonkey(Rival));
    Rival->ShieldUntil=D->Time()+3;Tick(2);TestFalse(TEXT("Shield releases every monkey"),CRChaos::HasMonkey(Rival));ClearMonkeys();ResetRival();
    TestTrue(TEXT("A second monkey attack works"),Use(ECRPickupKind::MonkeyAttack,Rival->GetActorLocation()));const FTransform SmokeAt(Rival->GetActorLocation());auto* Smoke=W->SpawnActorDeferred<ACRCombatEffect>(ACRCombatEffect::StaticClass(),SmokeAt);Smoke->Kind=ECRPickupKind::Smoke;Smoke->BornAt=D->Time();Smoke->FinishSpawning(SmokeAt);Tick(2);TestFalse(TEXT("Smoke releases every monkey"),CRChaos::HasMonkey(Rival));Smoke->Destroy();ClearMonkeys();ResetRival();
    TestTrue(TEXT("Monkey jump setup"),Use(ECRPickupKind::MonkeyAttack,Rival->GetActorLocation()));Rival->SetActorLocation(Rival->GetActorLocation()+FVector(0,0,1200),false,nullptr,ETeleportType::TeleportPhysics);Rival->bCoasting=true;Tick(30);TestFalse(TEXT("Airborne jump shakes monkeys off"),CRChaos::HasMonkey(Rival));ClearMonkeys();ResetRival();
    TestTrue(TEXT("Monkey impact setup"),Use(ECRPickupKind::MonkeyAttack,Rival->GetActorLocation()));CRChaos::ShakeMonkeys(Rival);TestFalse(TEXT("Collision shake releases monkeys"),CRChaos::HasMonkey(Rival));ClearMonkeys();ResetRival();
    TestTrue(TEXT("Monkey maneuver setup"),Use(ECRPickupKind::MonkeyAttack,Rival->GetActorLocation()));
    const auto DriveManeuver=[&](double Forward,double Side,double Yaw,int32 Frames)
    {
        Rival->bCoasting=true;
        Rival->Collision->SetEnableGravity(true);
        for(int32 Frame=0;Frame<Frames;++Frame)
        {
            Rival->Collision->SetPhysicsLinearVelocity(Rival->GetActorForwardVector()*Forward+Rival->GetActorRightVector()*Side);
            Rival->Collision->SetPhysicsAngularVelocityInRadians(Rival->GetActorUpVector()*Yaw);
            Tick(1);
        }
    };
    DriveManeuver(110,230,1.7,14);
    TestTrue(TEXT("Spinning slowly does not shake monkeys off"),CRChaos::HasMonkey(Rival));
    DriveManeuver(1180,0,.1,14);
    TestTrue(TEXT("High speed in a straight line does not shake monkeys off"),CRChaos::HasMonkey(Rival));
    DriveManeuver(1180,350,1.7,14);
    TestFalse(TEXT("A sustained sharp turn at speed releases both monkeys"),CRChaos::HasMonkey(Rival));
    ClearMonkeys();
    auto* MineCar=Car(FVector(6000,6000,90));const float MineHP=MineCar->Health;auto* Mine=W->SpawnActor<ACRMine>(FVector(5900,6000,8),FRotator::ZeroRotator,P);Mine->ArmAt=D->Time()-.1f;Tick(2);
    TestTrue(TEXT("Mine damages parked car and destroys itself"),MineCar->Health<MineHP&&Mine->IsActorBeingDestroyed());TestTrue(TEXT("Mine wakes and throws parked car"),MineCar->bCoasting&&MineCar->GetVelocity().Z>650&&MineCar->GetVelocity().X>150);
    float Peak=MineCar->GetActorLocation().Z;for(int32 i=0;i<80;++i){Tick(1);Peak=FMath::Max(Peak,float(MineCar->GetActorLocation().Z));}AddInfo(FString::Printf(TEXT("Mine peak world Z=%.2f"),Peak));TestTrue(TEXT("Mine throws car at least two metres upwards"),Peak>270);TestEqual(TEXT("Mine removes 75 HP"),MineHP-MineCar->Health,75.f);
    auto* Guarded=Car(FVector(9000,6000,90));Guarded->ShieldUntil=D->Time()+5;auto* Mine2=W->SpawnActor<ACRMine>(FVector(8900,6000,8),FRotator::ZeroRotator,P);Mine2->ArmAt=D->Time()-.1f;Tick(2);TestEqual(TEXT("Shield prevents mine damage"),Guarded->Health,Guarded->MaxHealth());TestTrue(TEXT("Shield prevents mine launch"),Guarded->GetVelocity().Size()<20);
    auto* Bowl=W->SpawnActor<ACRBowl>();FTransform Placement;
    for(const FVector XY:{FVector(6200,2000,0),FVector(7000,2000,0),FVector(7600,2000,0),FVector(-7000,-2000,0)})
    {
        const FVector Ground(XY.X,XY.Y,ACRBowl::HeightAt(XY));auto* SlopeCar=Car(Ground+FVector(0,0,130));
        SlopeCar->SetActorRotation(FRotationMatrix::MakeFromZX(ACRBowl::NormalAt(XY),FVector::ForwardVector).Rotator(),ETeleportType::TeleportPhysics);
        TestTrue(TEXT("Road traps deploy on curved banks and shoulders"),CRChaos::FindRoadPlacement(SlopeCar,nullptr,Placement));SlopeCar->Destroy();
    }
    auto* Ledge=Solid(FVector(20000,0,1500),FVector(400,400,25));auto* LedgeCar=Car(FVector(20300,0,1630));
    TestFalse(TEXT("Portal cannot bridge a tall ledge"),CRChaos::FindRoadPlacement(LedgeCar,nullptr,Placement));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
