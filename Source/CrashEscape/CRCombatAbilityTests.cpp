#include "CRCombatAbilities.h"
#include "CRPickups.h"
#include "CRTrackProp.h"
#include "Components/StaticMeshComponent.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRCombatAbilities,"CrashEscape.Gameplay.CombatAbilities",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRCombatAbilities::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_CombatAbilities")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    auto Solid=[&](FVector P,FVector Size){auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(Size);B->SetWorldLocation(P);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->SetMobility(EComponentMobility::Static);B->RegisterComponent();return A;};
    Solid(FVector(0,0,-25),FVector(20000,20000,25));
    FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Tick=[&](int32 N){for(int32 i=0;i<N;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    auto Car=[&](FVector P){auto* C=W->SpawnActor<ACRVehicle>(P,FRotator::ZeroRotator,Params);C->Configure(ECRVehicleKind::Nitro);C->ParkOnGround();return C;};
    auto Effect=[&](ECRPickupKind Kind,FVector P){const FTransform T(P);auto* E=W->SpawnActorDeferred<ACRCombatEffect>(ACRCombatEffect::StaticClass(),T);E->Kind=Kind;E->BornAt=W->GetTimeSeconds();E->FinishSpawning(T);return E;};
    auto* Own=Car(FVector(0,0,90));auto* Target=Car(FVector(650,0,90));auto* Protected=Car(FVector(-650,0,90));
    auto* D=W->SpawnActor<ACRDriver>(FVector(0,-300,110),FRotator::ZeroRotator,Params);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Test driver enters car"),D->Enter(Own));Tick(60);
    auto* Monkey=W->SpawnActor<ACRMonkey>(FVector(0,650,110),FRotator::ZeroRotator,Params);Monkey->ProtectedUntil=0;
    Protected->ShieldUntil=D->Time()+8;const FVector OwnPosition=Own->GetActorLocation();
    auto* Loose=W->SpawnActorDeferred<ACRTrackProp>(ACRTrackProp::StaticClass(),FTransform(FVector(0,-650,30)));Loose->PropMesh=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Environment/ArenaRubber04/SM_ArenaRubberTyre.SM_ArenaRubberTyre"));Loose->bStartAtRest=true;Loose->FinishSpawning(FTransform(FVector(0,-650,30)));
    TestNotNull(TEXT("Wave test uses the actual arena tyre mesh"),Loose->PropMesh.Get());
    TestTrue(TEXT("Loose tyre has an active physical body before the wave"),Loose->Body->IsSimulatingPhysics());
    auto* Orb=W->SpawnActor<ACRPowerup>(D->GetActorLocation(),FRotator::ZeroRotator,Params);Orb->Kind=ECRPickupKind::Shockwave;Orb->RefreshPickup();
    TestTrue(TEXT("New ability is collected using existing orb rules"),Orb->Collect(D));TestFalse(TEXT("Collected orb has cooldown"),Orb->Available());
    D->UseAbility(FVector(1000,0,0));D->UseAbility(FVector(1000,0,0));Tick(2);
    int32 Waves=0;for(TActorIterator<ACRCombatEffect> It(W);It;++It)if(It->Kind==ECRPickupKind::Shockwave)++Waves;
    TestEqual(TEXT("Q consumes a single charge, repeat Q creates no duplicate"),Waves,1);
    TestTrue(TEXT("Distant rival waits for the travelling front"),Target->GetVelocity().Size2D()<10);
    float LoosePeakZ=-10000,LooseMinY=0; const FVector LooseStart=Loose->GetActorLocation();
    for(int i=0;i<26;++i){Tick(1);LoosePeakZ=FMath::Max(LoosePeakZ,float(Loose->GetVelocity().Z));LooseMinY=FMath::Min(LooseMinY,float(Loose->GetVelocity().Y));}
    AddInfo(FString::Printf(TEXT("WAVE_LOOSE velocity=%s start=%s end=%s peakZ=%.1f minY=%.1f mass=%.1f sim=%d"),*Loose->GetVelocity().ToString(),*LooseStart.ToString(),*Loose->GetActorLocation().ToString(),LoosePeakZ,LooseMinY,Loose->Body->GetMass(),Loose->Body->IsSimulatingPhysics()));
    TestTrue(TEXT("Wave wakes and pushes parked rival"),Target->bCoasting&&Target->GetVelocity().X>100);
    TestTrue(TEXT("Gravity burst wakes and throws loose tyres"),Loose->GetVelocity().Y<-60&&Loose->GetVelocity().Z>40);
    TestTrue(TEXT("Own car is not thrown by its wave"),FVector::Dist2D(OwnPosition,Own->GetActorLocation())<10);
    TestTrue(TEXT("Shield absorbs wave impulse"),Protected->GetVelocity().Size2D()<10);
    TestTrue(TEXT("Monkey is staggered and attack cancelled"),Monkey->StaggerUntil>Monkey->Time()&&Monkey->AttackWindupUntil==0);
    TestEqual(TEXT("Wave does not break intact cars"),Target->Health,Target->MaxHealth());
    Target->SetActorLocation(FVector(650,0,90),false,nullptr,ETeleportType::TeleportPhysics);Target->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Target->bCoasting=false;
    auto* Wall=Solid(FVector(325,0,150),FVector(15,250,150));auto* Wave=Effect(ECRPickupKind::Shockwave,Own->GetActorLocation());Wave->ApplyWave(D);Tick(42);
    TestTrue(TEXT("Wave cannot push through solid wall"),Target->GetVelocity().Size2D()<10);Wall->Destroy();
    auto* Cloud=Effect(ECRPickupKind::Smoke,FVector(0,330,140));
    TestTrue(TEXT("Smoke blocks a crossing sight ray"),Cloud->BlocksSight(FVector(-800,330,140),FVector(800,330,140)));
    TestTrue(TEXT("Smoke hides a target inside cloud"),Cloud->BlocksSight(FVector(800,330,140),FVector(0,330,140)));
    TestFalse(TEXT("Smoke does not block a ray beside cloud"),Cloud->BlocksSight(FVector(-800,1200,140),FVector(800,1200,140)));
    TestFalse(TEXT("Smoke does not block a ray above cloud"),Cloud->BlocksSight(FVector(-800,330,800),FVector(800,330,800)));
    Monkey->SetActorLocation(FVector(0,650,110));Monkey->AITarget=D;Monkey->StaggerUntil=0;Tick(20);
    TestFalse(TEXT("Monkey actually drops obscured target"),Monkey->AITarget.IsValid());
    Cloud->BornAt=D->Time()-6;TestTrue(TEXT("Dense smoke still protects at six seconds"),Cloud->BlocksSight(FVector(-1100,330,140),FVector(1100,330,140)));
    Cloud->BornAt=D->Time()-9.1f;TestFalse(TEXT("Expired smoke restores sight immediately"),Cloud->BlocksSight(FVector(-800,330,140),FVector(800,330,140)));Tick(1);TestTrue(TEXT("Expired smoke is removed"),Cloud->IsActorBeingDestroyed());
    Monkey->Destroy();Target->Destroy();Protected->Destroy();Orb->Destroy();
    Own->SetActorLocation(FVector(5000,0,90),false,nullptr,ETeleportType::TeleportPhysics);Own->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Tick(60);
    D->AbilityReady=D->SharedAbilityReady=0;D->HeldAbility=ECRPickupKind::SpringTrap;Own->GroundedWheels=0;D->UseAbility(FVector::ZeroVector);
    TestTrue(TEXT("Failed airborne deployment keeps charge"),D->HeldAbility==ECRPickupKind::SpringTrap);
    Own->GroundedWheels=4;D->UseAbility(FVector::ZeroVector);
    ACRCombatEffect* Trap=nullptr;for(TActorIterator<ACRCombatEffect> It(W);It;++It)if(It->Kind==ECRPickupKind::SpringTrap)Trap=*It;
    TestNotNull(TEXT("Grounded deployment creates spring trap"),Trap);
    if(Trap)
    {
        TestTrue(TEXT("Successful spring placement consumes charge"),D->HeldAbility==ECRPickupKind::None);
        const FVector Landing=Trap->GetActorLocation()+FVector(0,0,90);Own->SetActorLocation(Landing,false,nullptr,ETeleportType::TeleportPhysics);Own->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
        TestFalse(TEXT("Spring cannot trigger before arming"),Trap->TrySpring(Own,Landing));Trap->BornAt=D->Time()-1;
        TestTrue(TEXT("Owner can return and use armed spring"),Trap->TrySpring(Own,Landing));TestFalse(TEXT("Triggered spring cannot launch twice"),Trap->TrySpring(Own,Landing));Tick(2);
        TestTrue(TEXT("Spring produces real upward velocity"),Own->GetVelocity().Z>1080);
        TestEqual(TEXT("Spring launch does not damage vehicle"),Own->Health,Own->MaxHealth());
    }
    auto* Fast=Car(FVector(9000,0,90));auto* Swept=Effect(ECRPickupKind::SpringTrap,FVector(9000,0,2));Swept->BornAt=D->Time()-1;
    Fast->SetActorLocation(FVector(9250,0,90),false,nullptr,ETeleportType::TeleportPhysics);
    TestTrue(TEXT("Fast car crossing between frames still triggers spring"),Swept->TrySpring(Fast,FVector(8750,0,90)));
    auto* Expired=Effect(ECRPickupKind::SpringTrap,FVector(11000,0,2));Expired->BornAt=D->Time()-19;Tick(1);TestTrue(TEXT("Unused traps expire and leave no colliders"),Expired->IsActorBeingDestroyed());
    D->AbilityReady=D->SharedAbilityReady=0;D->HeldAbility=ECRPickupKind::Smoke;D->UseAbility(FVector::ZeroVector);TestTrue(TEXT("Smoke works in flight and consumes charge"),D->HeldAbility==ECRPickupKind::None);
    S->bOver=true;D->AbilityReady=D->SharedAbilityReady=0;D->HeldAbility=ECRPickupKind::Shockwave;D->UseAbility(FVector::ZeroVector);TestTrue(TEXT("No ability can fire after round end"),D->HeldAbility==ECRPickupKind::Shockwave);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
