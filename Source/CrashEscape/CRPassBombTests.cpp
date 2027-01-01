#include "CRPassBomb.h"
#include "CRPickups.h"
#include "CRMysteryPickupQA.h"
#include "CRPhaseEcho.h"
#include "CRBombShard.h"
#include "CRAbilityIconGeometry.h"
#include "CRMovingFleetData.h"
#include "CRFleetPanelData.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPassBombTest,"CrashEscape.Gameplay.PassBomb",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPassBombTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_BombTest")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Solid=[&](FVector At,FVector E){auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(E);B->SetWorldLocation(At);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->RegisterComponent();return A;};
    Solid(FVector(0,0,-25),FVector(25000,25000,25));
    auto Tick=[&](int N){for(int i=0;i<N;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};
    auto Car=[&](FVector At){auto* C=W->SpawnActor<ACRVehicle>(At,FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Armored);C->ParkOnGround();return C;};
    auto* A=Car(FVector(0,0,90));auto* B=Car(FVector(1100,0,90));auto* C=Car(FVector(2300,0,90));
    auto* D=W->SpawnActor<ACRDriver>(FVector(0,-260,100),FRotator::ZeroRotator,P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Driver enters source vehicle"),D->Enter(A));
    auto Rider=[&](ACRVehicle* Car){auto* R=W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,-260,80),FRotator::ZeroRotator,P);TestTrue(TEXT("Rival enters target vehicle"),R->Enter(Car));R->SetActorTickEnabled(false);return R;};
    ACRDriver* DB=nullptr;ACRDriver* DC=nullptr;
    D->HeldAbility=ECRPickupKind::Rocket;D->SecondaryAbility=ECRPickupKind::Shield;D->TertiaryAbility=ECRPickupKind::Boost;
    auto* Orb=W->SpawnActor<ACRPowerup>(D->GetActorLocation(),FRotator::ZeroRotator,P);Orb->Kind=ECRPickupKind::PassBomb;Orb->RefreshPickup();TestFalse(TEXT("Full inventory keeps mystery orb uncollected"),Orb->Collect(D));D->HeldAbility=D->SecondaryAbility=D->TertiaryAbility=ECRPickupKind::None;TestTrue(TEXT("Question orb can be stored"),Orb->Collect(D));CRSeedMysteryForQA(ECRPickupKind::PassBomb);D->UseAbilitySlot(0,FVector::ZeroVector);TestTrue(TEXT("Rare orb has sixty second cooldown"),Orb->ReadyAt-D->Time()>59);
    TestTrue(TEXT("Bomb result keeps inventory empty"),D->HeldAbility==ECRPickupKind::None);TestFalse(TEXT("Same orb cannot collect twice"),Orb->Collect(D));
    int Count=0;for(TActorIterator<ACRPassBomb> It(W);It;++It)++Count;
    TestEqual(TEXT("Activating question attaches exactly one bomb"),Count,1);
    auto* Bomb=ACRPassBomb::ForCar(A);TestNotNull(TEXT("Activation makes collector bomb carrier"),Bomb);
    auto* Duplicate=W->SpawnActor<ACRPowerup>(D->GetActorLocation(),FRotator::ZeroRotator,P);Duplicate->Kind=ECRPickupKind::PassBomb;
    TestTrue(TEXT("Burning car may store another unopened sphere"),Duplicate->Collect(D));D->AbilityReady=0;D->UseAbilitySlot(0,FVector::ZeroVector);TestTrue(TEXT("Burning car cannot open another mystery"),D->HeldAbility==ECRPickupKind::PassBomb);D->HeldAbility=ECRPickupKind::None;Duplicate->Destroy();
    if(Bomb)
    {
        TestTrue(TEXT("Twelve second fuse starts at activation"),Bomb->Remaining()>11&&Bomb->Remaining()<=12);const float Deadline=Bomb->ExpiresAt;
        Tick(45);FHitResult FirstContact;FirstContact.ImpactNormal=FVector(-1,0,0);FirstContact.ImpactPoint=A->GetActorLocation();
        A->PhysicsHit(A->Collision,B,B->Collision,FVector::ZeroVector,FirstContact);
        TestTrue(TEXT("An empty parked car cannot receive a fuse"),Bomb->Carrier==A&&!ACRPassBomb::ForCar(B));
        B->Collision->SetPhysicsLinearVelocity(FVector(-800,0,0));B->PhysicsHit(B->Collision,A,A->Collision,FVector::ZeroVector,FirstContact);
        TestTrue(TEXT("Even a moving empty car cannot receive a fuse"),Bomb->Carrier==A);B->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
        auto* Rejected=W->SpawnActor<ACRPassBomb>();TestFalse(TEXT("Thrown bombs cannot attach to empty cars either"),Rejected->AttachToCar(B));Rejected->Destroy();
        DB=Rider(B);DC=Rider(C);DC->bBot=true;
        A->PhysicsHit(A->Collision,B,B->Collision,FVector::ZeroVector,FirstContact);
        TestTrue(TEXT("Collector can pass trap by contact"),Bomb->Carrier==B);TestEqual(TEXT("Initial transfer retains deadline"),Bomb->ExpiresAt,Deadline);
        Tick(45);FHitResult H;H.ImpactNormal=FVector(-1,0,0);H.ImpactPoint=B->GetActorLocation();
        B->PhysicsHit(B->Collision,C,C->Collision,FVector::ZeroVector,H);
        TestTrue(TEXT("Light vehicle contact transfers through physics callback"),ACRPassBomb::ForCar(C)==Bomb&&!ACRPassBomb::ForCar(B));
        TestEqual(TEXT("Passing never resets deadline"),Bomb->ExpiresAt,Deadline);
        C->PhysicsHit(C->Collision,B,B->Collision,FVector::ZeroVector,H);TestTrue(TEXT("Second callback cannot bounce bomb straight back"),Bomb->Carrier==C);
        // Hold this synthetic contact in place while testing the debounce clock.
        // Live occupied bodies otherwise separate under collision impulses.
        B->SetActorTickEnabled(false);C->SetActorTickEnabled(false);B->Collision->SetSimulatePhysics(false);C->Collision->SetSimulatePhysics(false);
        B->SetActorLocation(C->GetActorLocation()+FVector(280,0,0),false,nullptr,ETeleportType::TeleportPhysics);Tick(50);
        TestFalse(TEXT("Standing contact cannot ping-pong after debounce"),Bomb->TryTransfer(B));
        B->SetActorLocation(FVector(6000,0,90),false,nullptr,ETeleportType::TeleportPhysics);Tick(2);TestTrue(TEXT("Separated rival becomes eligible again"),Bomb->TryTransfer(B));
        B->Collision->SetSimulatePhysics(true);C->Collision->SetSimulatePhysics(true);B->SetActorTickEnabled(true);C->SetActorTickEnabled(true);
        auto* Other=W->SpawnActor<ACRPassBomb>();TestTrue(TEXT("Independent bomb attaches"),Other->AttachToCar(C));Tick(45);TestFalse(TEXT("Two bombs never stack on one vehicle"),Bomb->TryTransfer(C));Other->Destroy();
        C->ShieldUntil=D->Time()+2;TestFalse(TEXT("Shield blocks receiving the bomb"),Bomb->TryTransfer(C));C->ShieldUntil=0;
        TestTrue(TEXT("Car still holds bomb after repairs"),(B->RepairAtGarage(),ACRPassBomb::ForCar(B)==Bomb));
        DB->ExitVehicle(false);DB->Destroy();
        TestFalse(TEXT("Abandoned burning car cannot transmit to an occupied car"),Bomb->TryTransfer(C));TestEqual(TEXT("Leaving carrier does not reset fuse"),Bomb->ExpiresAt,Deadline);
        D->ExitVehicle(false);D->SetActorLocation(B->GetActorLocation()+FVector(0,-260,80));TestTrue(TEXT("Driver can enter bomb carrier"),D->Enter(B));
        D->AbilityReady=0;D->HeldAbility=ECRPickupKind::PhaseEcho;D->UseAbility(FVector::ZeroVector);TestFalse(TEXT("Phase cannot hide installed bomb"),B->IsPhasing());TestTrue(TEXT("Blocked phase preserves charge"),D->HeldAbility==ECRPickupKind::PhaseEcho);
        B->ShieldUntil=D->Time()+20;Bomb->ExpiresAt=D->Time()+.05f;Tick(5);
        TestEqual(TEXT("Installed bomb destroys vehicle even if shield is used later"),B->Health,0.f);TestTrue(TEXT("Installed bomb kills the occupant"),D->bDead);TestEqual(TEXT("Exploding occupant has no health"),D->HumanHealth,0.f);TestNull(TEXT("Explosion clears driver vehicle ownership"),D->Vehicle.Get());TestNull(TEXT("Explosion clears vehicle seat ownership"),B->Driver.Get());TestNull(TEXT("Expired bomb removed"),ACRPassBomb::ForCar(B));
        TestTrue(TEXT("Voluntary-exit protection cannot save an exploding occupant"),D->ProtectedUntil<=D->Time());
        TestTrue(TEXT("No intact chassis remains after blast"),B->bBombShattered&&B->IsHidden()&&!B->GetActorEnableCollision());
    }
    // Failed throw hits cover, not a car hidden behind it.
    A->SetActorLocation(FVector(0,4000,90),false,nullptr,ETeleportType::TeleportPhysics);C->SetActorLocation(FVector(1400,4000,90),false,nullptr,ETeleportType::TeleportPhysics);
    if(IsValid(AI)) AI->Destroy();
    if(D->Vehicle) D->ExitVehicle(false);
    D->Destroy();
    D=W->SpawnActor<ACRDriver>(A->GetActorLocation()+FVector(0,-260,80),FRotator::ZeroRotator,P);
    AI=W->SpawnActor<AAIController>();
    if(!TestNotNull(TEXT("Fresh cover-case driver"),D)||!TestNotNull(TEXT("Fresh cover-case controller"),AI))
    {
        W->EndPlay(EEndPlayReason::Quit);
        GEngine->DestroyWorldContext(W);
        W->DestroyWorld(false);
        return false;
    }
    AI->Possess(D);
    TestTrue(TEXT("A fresh living driver enters for the cover case"),D->Enter(A));
    Solid(FVector(700,4000,220),FVector(30,450,220));ACRPassBomb::Throw(D,C->GetActorLocation());Tick(60);TestNull(TEXT("Bomb cannot pass through a wall"),ACRPassBomb::ForCar(C));
    // Every vehicle family uses the same destruction/ejection path.
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const int Kind=int(Model.Kind);
        auto* Fleet=Car(FVector(-12000,Kind*700-5000,90));Fleet->Configure(ECRVehicleKind(Kind));
        auto* FleetDriver=Rider(Fleet);
        TMap<UStaticMesh*,int32> ExpectedWheels;
        for(int32 Part=0;Part<Model.Count;++Part)if(Model.Parts[Part].Type==2)
        {
            auto* Wheel=LoadObject<UStaticMesh>(nullptr,Model.Parts[Part].Path);
            TestNotNull(FString::Printf(TEXT("Fleet %d source wheel %d loads"),Kind,Part),Wheel);
            if(Wheel)++ExpectedWheels.FindOrAdd(Wheel);
        }
        UStaticMesh* ExpectedHull=Fleet->MechanicalParts[0]->GetStaticMesh();
        if(const auto* Panels=CRFleetPanels::Find(Model.Kind);Panels&&Panels->Parts[7].Path)
            ExpectedHull=LoadObject<UStaticMesh>(nullptr,Panels->Parts[7].Path);
        TestNotNull(FString::Printf(TEXT("Fleet %d source hull/core loads"),Kind),ExpectedHull);
        UStaticMeshComponent* Body=nullptr;TInlineComponentArray<UStaticMeshComponent*> Meshes(Fleet);
        for(auto* M:Meshes)if(M->IsVisible()&&!M->bHiddenInGame&&M!=Fleet->ShieldBubble&&M->GetStaticMesh()){Body=M;break;}
        auto* Original=Body?Body->GetMaterial(0):nullptr;
        auto* F=W->SpawnActor<ACRPassBomb>();TestTrue(FString::Printf(TEXT("Fleet %d accepts bomb"),Kind),F->AttachToCar(Fleet));
        TestTrue(FString::Printf(TEXT("Fleet %d turns black"),Kind),Body&&Body->GetMaterial(0)&&Body->GetMaterial(0)->GetName()==TEXT("M_PassBombSoot"));
        F->Destroy();TestTrue(FString::Printf(TEXT("Fleet %d restores original material"),Kind),Body&&Body->GetMaterial(0)==Original);
        F=W->SpawnActor<ACRPassBomb>();F->AttachToCar(Fleet);Fleet->ShieldUntil=D->Time()+10;F->ExpiresAt=D->Time()+.01f;Tick(2);
        TestEqual(FString::Printf(TEXT("Fleet %d wrecked"),Kind),Fleet->Health,0.f);
        TestTrue(FString::Printf(TEXT("Fleet %d has no invisible collider"),Kind),Fleet->bBombShattered&&!Fleet->GetActorEnableCollision()&&!Fleet->Collision->IsSimulatingPhysics());
        int Fragments=0,Hulls=0,MatchingHulls=0;TMap<UStaticMesh*,int32> ReleasedParts;bool Left=false,Right=false,Front=false,Back=false;
        for(TActorIterator<ACRBombShard> It(W);It;++It)if(It->GetOwner()==Fleet)
        {
            ++Fragments;Hulls+=It->bCharredHull;MatchingHulls+=It->bCharredHull&&It->Asset==ExpectedHull;if(!It->bCharredHull)++ReleasedParts.FindOrAdd(It->Asset.Get());
            TestTrue(TEXT("Fragment simulates without an expiry timer"),It->Body->IsSimulatingPhysics()&&It->GetLifeSpan()==0);
            TestTrue(TEXT("Fragments cannot catapult cars or kill driver"),It->Body->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Ignore&&It->Body->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Ignore);
            const FVector V=It->GetVelocity();Left|=V.Y<-100;Right|=V.Y>100;Front|=V.X>100;Back|=V.X<-100;
        }
        TestTrue(FString::Printf(TEXT("Fleet %d releases its actual parts"),Kind),Fragments>=5);
        TestTrue(FString::Printf(TEXT("Fleet %d blast spreads in all directions"),Kind),Left&&Right&&Front&&Back);
        TestEqual(FString::Printf(TEXT("Fleet %d retains one charred original hull"),Kind),Hulls,1);
        TestTrue(FString::Printf(TEXT("Fleet %d occupant dies and seat ownership clears"),Kind),FleetDriver->bDead&&!FleetDriver->Vehicle&&!Fleet->Driver);
        TestEqual(FString::Printf(TEXT("Fleet %d charred hull retains its declared source"),Kind),MatchingHulls,1);
        for(const auto& Wheel:ExpectedWheels)
            TestEqual(FString::Printf(TEXT("Fleet %d source wheel multiplicity: "),Kind)+Wheel.Key->GetPathName(),ReleasedParts.FindRef(Wheel.Key),Wheel.Value);
        Fleet->Refresh();TestTrue(TEXT("Replicated health refresh cannot restore wreck"),Fleet->IsHidden());FleetDriver->Destroy();Fleet->Destroy();
    }
    // Stable-ID archived assemblies still accept a fuse. Their supplied parts
    // differ (hover/track models do not declare four rotating wheels), so retain
    // compatibility without imposing the active car fragment/spread capability.
    int32 Archived=0;
    for(const auto& Model:CRMovingFleet::IntegratedModels)if(!CRMovingFleet::IsSelectable(int32(Model.Kind)))
    {
        auto* Fleet=Car(FVector(-16000,int32(Model.Kind)*700-5000,90));Fleet->Configure(Model.Kind);auto* Occupant=Rider(Fleet);
        UStaticMesh* ExpectedHull=Fleet->MechanicalParts[0]->GetStaticMesh();
        if(const auto* Panels=CRFleetPanels::Find(Model.Kind);Panels&&Panels->Parts[7].Path)
        {
            // Archived hovercraft retain the supplied body when the old detachable core is absent.
            UStaticMesh* Core=LoadObject<UStaticMesh>(nullptr,Panels->Parts[7].Path);
            if(Model.Kind!=ECRVehicleKind::Hover)TestNotNull(TEXT("Archived detachable core loads"),Core);
            if(Core)ExpectedHull=Core;
        }
        TestNotNull(TEXT("Archived declared source hull/core loads"),ExpectedHull);
        TMap<UStaticMesh*,int32> ExpectedWheels;
        for(int32 Part=0;Part<Model.Count;++Part)if(Model.Parts[Part].Type==2)
        {
            auto* Wheel=LoadObject<UStaticMesh>(nullptr,Model.Parts[Part].Path);TestNotNull(TEXT("Archived declared source wheel loads"),Wheel);if(Wheel)++ExpectedWheels.FindOrAdd(Wheel);
        }
        auto* VisibleBody=Fleet->FleetPanels[7]->IsVisible()?Fleet->FleetPanels[7].Get():Fleet->MechanicalParts[0].Get();
        auto* OriginalMaterial=VisibleBody->GetMaterial(0);
        auto* Fuse=W->SpawnActor<ACRPassBomb>();TestTrue(TEXT("Archived supplied assembly accepts a fuse"),Fuse->AttachToCar(Fleet));
        TestTrue(TEXT("Archived supplied hull receives bomb soot"),VisibleBody->GetMaterial(0)&&VisibleBody->GetMaterial(0)->GetName()==TEXT("M_PassBombSoot"));
        Fuse->Destroy();TestTrue(TEXT("Archived source material is restored after fuse removal"),VisibleBody->GetMaterial(0)==OriginalMaterial);
        Fuse=W->SpawnActor<ACRPassBomb>();TestTrue(TEXT("Archived assembly accepts another fuse"),Fuse->AttachToCar(Fleet));Fuse->ExpiresAt=D->Time()+.01f;Tick(2);
        TestTrue(TEXT("Archived fuse expiry destroys its owner and clears the occupant"),Fleet->bBombShattered&&!Fleet->GetActorEnableCollision()&&Occupant->bDead&&!Occupant->Vehicle&&!Fleet->Driver);
        int32 Hulls=0,MatchingHulls=0;TMap<UStaticMesh*,int32> ActualWheels;
        for(TActorIterator<ACRBombShard> It(W);It;++It)if(It->GetOwner()==Fleet)
        {
            Hulls+=It->bCharredHull;MatchingHulls+=It->bCharredHull&&It->Asset==ExpectedHull;if(!It->bCharredHull)++ActualWheels.FindOrAdd(It->Asset.Get());
            TestTrue(TEXT("Archived source fragments remain simulated"),It->Body->IsSimulatingPhysics());
        }
        TestEqual(TEXT("Archived assembly keeps one charred source hull"),Hulls,1);TestEqual(TEXT("Archived charred hull retains its declared source"),MatchingHulls,1);
        for(const auto& Wheel:ExpectedWheels)TestEqual(TEXT("Archived source wheel multiplicity: ")+Wheel.Key->GetPathName(),ActualWheels.FindRef(Wheel.Key),Wheel.Value);
        Occupant->Destroy();Fleet->Destroy();++Archived;
    }
    AddInfo(FString::Printf(TEXT("PASSBOMB_CAPABILITIES active_models=%d archived_models=%d"),UE_ARRAY_COUNT(CRMovingFleet::ActiveModels),Archived));
    auto* End=W->SpawnActor<ACRPassBomb>();End->AttachToCar(C);const float Health=C->Health;S->bOver=true;Tick(1);TestTrue(TEXT("Round end clears live bomb"),End->IsActorBeingDestroyed());TestEqual(TEXT("Round cleanup does not explode car"),C->Health,Health);
    TArray<FVector> V;TArray<int32> T;CRAbilityIcons::Build(ECRPickupKind::PassBomb,V,T);TestTrue(TEXT("Bomb has distinct HUD and sphere icon"),V.Num()>50&&T.Num()>50);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
