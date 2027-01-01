#include "CRPhaseEcho.h"
#include "CRGame.h"
#include "CRDentZones.h"
#include "CRMovingFleetData.h"
#include "CRVehicleUnderbody.h"
#include "CRGameplayExperiments.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "CRPickups.h"
#include "CRAbilityIconGeometry.h"
#include "CRConceptRoute.h"
#include "CRStuntRamp.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPhaseEchoNoCPUOutline,"CrashEscape.Gameplay.PhaseEchoNoCPUOutline",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPhaseEchoNoCPUOutline::RunTest(const FString&)
{
    auto* Source=LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Vehicles/ImpactParts/Vector/PD_0.PD_0"));
    if(!TestNotNull(TEXT("Current impact panel exists"),Source))return false;
    const bool OriginalCPU=Source->bAllowCPUAccess;
    auto* Copy=DuplicateObject<UStaticMesh>(Source,GetTransientPackage());
    Copy->bAllowCPUAccess=false;
    TestFalse(TEXT("Fixture retains no CPU render geometry"),Copy->bAllowCPUAccess);
    TestTrue(TEXT("Cooked convex creases produce an outline without CPU render buffers"),UCRPhaseEcho::HasOutlineGeometry(Copy));
    TestEqual(TEXT("Fallback never changes the original asset CPU flag"),Source->bAllowCPUAccess,OriginalCPU);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPhaseEchoTest,"CrashEscape.Gameplay.PhaseEcho",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPhaseEchoTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_PhaseEcho")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;S->StartTime=-10;W->BeginPlay();S->HandleBeginPlay();
    auto Solid=[&](FVector P,FVector Extent,bool Ground){auto* A=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(A);A->SetRootComponent(B);B->SetBoxExtent(Extent);B->SetWorldLocation(P);B->SetCollisionProfileName(TEXT("BlockAll"));B->SetMobility(EComponentMobility::Static);if(Ground)B->ComponentTags.Add(TEXT("CR_PhaseSupport"));B->RegisterComponent();return B;};
    auto* Floor=Solid(FVector(0,0,-25),FVector(50000,50000,25),true);
    auto* Wall=Solid(FVector(900,2200,200),FVector(40,600,200),false);
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Car=[&](FVector At,ECRVehicleKind Kind){auto* C=W->SpawnActor<ACRVehicle>(At,FRotator::ZeroRotator,P);C->Configure(Kind);C->ParkOnGround();return C;};
    auto* Own=Car(FVector(-2200,0,100),ECRVehicleKind::Trap);auto* Rival=Car(FVector(-500,0,100),ECRVehicleKind::Wing);
    auto* D=W->SpawnActor<ACRDriver>(Own->GetActorLocation()+FVector(0,-250,70),FRotator::ZeroRotator,P);auto* PC=W->SpawnActor<APlayerController>();PC->Possess(D);TestTrue(TEXT("Driver enters"),D->Enter(Own));
    auto Tick=[&](int N,bool Drive=true){for(int I=0;I<N;++I){if(Drive)Own->SetDriveInput(1,0);++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};Tick(5,false);
    const float OwnHP=Own->Health,RivalHP=Rival->Health,Base=Own->Speed();const FVector RivalAt=Rival->GetActorLocation();
    auto* Shell=Own->FindComponentByTag<UStaticMeshComponent>(TEXT("CR_FleetShellCollision"));
    const auto CabinType=Own->CabinCollision->GetCollisionObjectType();
    const auto CabinEnabled=Own->CabinCollision->GetCollisionEnabled();
    const auto CabinResponses=Own->CabinCollision->GetCollisionResponseToChannels();
    TestNotNull(TEXT("Imported vehicle has its real collision shell"),Shell);
    auto* Orb=W->SpawnActor<ACRPowerup>(Own->GetActorLocation()+FVector(0,0,90),FRotator::ZeroRotator,P);Orb->Kind=ECRPickupKind::PhaseEcho;
    TestTrue(TEXT("New orb can be collected"),Orb->Collect(D));TestEqual(TEXT("Russian name"),D->PickupName(),FString(TEXT("Фазовое эхо")));D->AbilityReady=0;D->UseAbility(FVector::ZeroVector);
    TestTrue(TEXT("Activation consumes one sphere"),D->HeldAbility==ECRPickupKind::None&&Own->IsPhasing());
    TestTrue(TEXT("Two and a half seconds configured"),FMath::IsNearlyEqual(Own->PhaseRemaining(),2.5f,.02f));
    TestTrue(TEXT("Ground continues to block phase"),Floor->GetCollisionResponseToChannel(UCRPhaseEcho::Channel)==ECR_Block);
    TestTrue(TEXT("Solid world walls still block phase"),Wall->GetCollisionResponseToChannel(UCRPhaseEcho::Channel)==ECR_Block);
    TestTrue(TEXT("All active welded collision shapes phase"),Own->Collision->GetCollisionObjectType()==UCRPhaseEcho::Channel&&Shell&&Shell->GetCollisionObjectType()==UCRPhaseEcho::Channel&&Shell->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Ignore);
    TestTrue(TEXT("Lower contact belt also ignores cars while phased"),Own->CabinCollision->GetCollisionObjectType()==UCRPhaseEcho::Channel&&Own->CabinCollision->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Ignore);
    Own->Collision->SetPhysicsLinearVelocity(FVector(1600,0,0));Tick(60);
    TestTrue(TEXT("Smooth boost reaches thirty percent"),FMath::IsNearlyEqual(Own->Speed()/Base,1.3f,.01f));
    TestTrue(TEXT("No mid-phase exit into an obstacle"),(D->ExitVehicle(false),D->Vehicle==Own));
    Own->Damage(100,Own->GetActorLocation());TestEqual(TEXT("Phase avoids incoming damage"),Own->Health,OwnHP);
    Tick(78);TestTrue(TEXT("Still phased just before expiry"),Own->IsPhasing());
    TestTrue(TEXT("Passes through rival"),Own->GetActorLocation().X>1300);
    TestTrue(TEXT("Ground support never lost on level road"),Own->GroundedWheels>=2&&FMath::Abs(Own->GetActorLocation().Z-75)<25);
    TestEqual(TEXT("No outgoing ram damage"),Rival->Health,RivalHP);TestTrue(TEXT("Rival is not launched or pushed"),FVector::Dist(Rival->GetActorLocation(),RivalAt)<5);
    const FVector Before=Own->GetActorLocation(),Velocity=Own->GetVelocity();Tick(14);
    TestFalse(TEXT("Phase ends at two and a half seconds"),Own->IsPhasing());
    TestTrue(TEXT("Terrain shell and vehicle contact belt restore their distinct collision profiles"),Own->Collision->GetCollisionObjectType()==ECC_PhysicsBody
        &&Shell&&Shell->GetCollisionObjectType()==ECC_PhysicsBody&&Shell->GetCollisionResponseToChannel(ECC_WorldStatic)==ECR_Block
        &&Shell->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Ignore&&Own->CabinCollision->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block);
    TestTrue(TEXT("Lower contact belt restores its original collision state after phase"),Own->CabinCollision->GetCollisionObjectType()==CabinType&&Own->CabinCollision->GetCollisionEnabled()==CabinEnabled&&Own->CabinCollision->GetCollisionResponseToChannels()==CabinResponses);
    TestTrue(TEXT("Reappearance stays on driven trajectory"),Own->GetActorLocation().X>=Before.X&&FMath::Abs(Own->GetActorLocation().Z-Before.Z)<15&&FMath::Abs(Own->GetActorLocation().Y)<30);
    TestTrue(TEXT("Momentum preserved at return"),Own->GetVelocity().X>Velocity.X*.8f);TestTrue(TEXT("Normal maximum speed restored"),FMath::IsNearlyEqual(Own->Speed(),Base,.01f));
    // Expiry inside an obstacle must not create penetration or spawn overhead.
    Own->SetActorLocation(FVector(2000,2000,75),false,nullptr,ETeleportType::TeleportPhysics);Own->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Own->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
    Tick(2,false);TestTrue(TEXT("Second activation works"),Own->PhaseEcho->Activate());const FVector Safe=Own->GetActorLocation();
    Solid(FVector(2700,2000,150),FVector(150,180,150),false);TestTrue(TEXT("Obstacle does not cover previous safe position"),Own->PhaseEcho->IsClear(Own->GetActorTransform()));Own->SetActorLocation(FVector(2700,2000,75),false,nullptr,ETeleportType::TeleportPhysics);Own->PhaseEcho->EndsAt=D->Time()+.01f;Tick(2,false);
    TestFalse(TEXT("Embedded exit completes safely"),Own->IsPhasing());TestTrue(TEXT("Returns only to an actually driven clear point"),FVector::Dist(Own->GetActorLocation(),Safe)<15);TestTrue(TEXT("No remaining obstacle overlap"),Own->PhaseEcho->IsClear(Own->GetActorTransform()));
    // The real bridge and ramp surfaces, but not their guardrails, are supports.
    auto* Route=W->SpawnActor<ACRConceptRoute>();auto* Ramp=W->SpawnActor<ACRStuntRamp>();
    TestTrue(TEXT("Bridge deck supports phase"),UCRPhaseEcho::IsSupport(Route->Road));TestFalse(TEXT("Bridge rail is not a drive surface"),UCRPhaseEcho::IsSupport(Route->Guardrails));TestTrue(TEXT("Jump ramp supports phase"),UCRPhaseEcho::IsSupport(Ramp->Surface));
    Own->SetActorLocation(FVector(-1800,2200,75),false,nullptr,ETeleportType::TeleportPhysics);Tick(2,false);
    TestTrue(TEXT("Phase starts ahead of solid wall"),Own->PhaseEcho->Activate());
    TestEqual(TEXT("Bridge guardrails block phased cars"),Route->Guardrails->GetCollisionResponseToChannel(UCRPhaseEcho::Channel),ECR_Block);
    Own->Collision->SetPhysicsLinearVelocity(FVector(1800,0,0));Tick(120);
    TestTrue(TEXT("Phased car physically stops at wall"),Own->GetActorLocation().X<850&&Own->GetActorLocation().X>200);
    S->bOver=true;Tick(2,false);D->HeldAbility=ECRPickupKind::PhaseEcho;D->AbilityReady=0;D->UseAbility(FVector::ZeroVector);TestTrue(TEXT("Round-end keeps charge"),D->HeldAbility==ECRPickupKind::PhaseEcho&&!Own->IsPhasing());
    TArray<FVector> V;TArray<int32> Tri;TArray<FVector2D> UV;CRAbilityIcons::Build(ECRPickupKind::PhaseEcho,V,Tri,&UV);TestTrue(TEXT("New HUD and sphere icon exists"),Tri.Num()>0&&V.Num()==UV.Num());
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPhaseEchoDamageVisibility,"CrashEscape.Gameplay.PhaseEchoDamageVisibility",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPhaseEchoDamageVisibility::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-10.f;State->EndTime=10000.f;State->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();State->HandleBeginPlay();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FName EngineTag(TEXT("CR_EngineCompartment"));
    const auto* PhaseBody=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_PhaseBody.M_PhaseBody"));
    const auto* PhaseEdge=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Abilities/M_PhaseEdge.M_PhaseEdge"));
    int32 Cars=0,Wheels=0,Backings=0,Panels=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Id=FString::Printf(TEXT("phase kind=%d "),int32(Model.Kind));
        const FVector Origin(0,0,350);
        auto* Car=W->SpawnActor<ACRVehicle>(Origin,FRotator::ZeroRotator,Spawn);
        Car->Configure(Model.Kind);
        auto* Driver=W->SpawnActor<ACRDriver>(Origin+FVector(0,-300,30),FRotator::ZeroRotator,Spawn);
        if(!TestTrue(Id+TEXT("mechanical model and driver"),Car->HasMechanicalModel()&&Driver->Enter(Car)))
        {Driver->Destroy();Car->Destroy();continue;}
        const auto Zones=CRDentZones::ForVehicle(*Car,*Car->MechanicalParts[0]);
        FVector Hood=Zones.Hood.GetCenter();
        Hood.X=FMath::Lerp(Zones.Hood.Min.X,Zones.Hood.Max.X,.72);
        Hood.Z=FMath::Lerp(Zones.Hood.Min.Z,Zones.Hood.Max.Z,.74);
        Car->AddDent(Car->GetActorTransform().TransformPosition(Hood),35.f);
        // The doors are part of the shell, so verify their deformation as
        // well as the visibility of separately authored bumper components.
        auto* Shell=Car->MechanicalParts[0].Get();
        const FBox Bounds=Shell->GetStaticMesh()->GetBoundingBox();
        FVector Door=Bounds.GetCenter();Door.Y=Bounds.Min.Y;
        Car->AddDent(Shell->GetComponentTransform().TransformPosition(Door),16.f);
        TestTrue(Id+TEXT("separate hood and door dents"),Car->Dents.Num()>=2);
        // A missing wheel exposes the pan and the inner wheel arch. The open
        // buggy omits the pan; vehicles without wheel meshes keep their layout.
        int32 Wheel=INDEX_NONE;
        for(int32 I=0;I<Model.Count;++I)if(Model.Parts[I].Type==2){Wheel=I;break;}
        if(Wheel!=INDEX_NONE)
        {
            Car->DetachedMechanical|=1u<<Wheel;
            Car->RefreshMechanicalParts();++Wheels;
        }
        Car->RefreshFleetPanels(true);
        if(Car->PanelComponent(0))
        {
            Car->PanelWear[0]=100;
            Car->RefreshFleetPanels(true);++Panels;
        }
        Car->RefreshDents();
        CRVehicleUnderbody::RefreshCritical(*Car);
        const auto Deformation=Shell->GetCustomPrimitiveData().Data;
        auto Visible=[&](FName Tag)
        {
            auto* P=Car->FindComponentByTag<UProceduralMeshComponent>(Tag);
            return P&&P->IsVisible()&&!P->bHiddenInGame&&P->GetNumSections()>0;
        };
        TestTrue(Id+TEXT("engine visible after hood strike"),Visible(EngineTag));
        if(Wheel!=INDEX_NONE)
        {
            TestTrue(Id+TEXT("missing wheel exposes the well"),Visible(CRVehicleUnderbody::InteriorTag));
            if(Model.Kind!=ECRVehicleKind::Klin)TestTrue(Id+TEXT("floor visible after wheel loss"),Visible(CRVehicleUnderbody::Tag));
        }
        if(Visible(CRVehicleUnderbody::FrontBackingTag))++Backings;
        struct FBefore
        {
            UMeshComponent* Part;
            bool Visible,Hidden,Shadow;
            TArray<UMaterialInterface*> Materials;
        };
        TArray<FBefore> Before;
        TInlineComponentArray<UMeshComponent*> All(Car);
        for(auto* M:All)
            Before.Add(FBefore{M,M->IsVisible(),bool(M->bHiddenInGame),bool(M->CastShadow),M->GetMaterials()});
        const auto CheckPhase=[&](const FString& Stage)
        {
            const FString Label=Id+Stage;
            int32 Bodies=0,Edges=0;
            TInlineComponentArray<UMeshComponent*> Active(Car);
            for(auto* M:Active)
            {
                if(!M->IsVisible()||M->bHiddenInGame)continue;
                if(auto* S=Cast<UStaticMeshComponent>(M);S&&!S->GetStaticMesh())continue;
                const bool Outline=M->IsA<UProceduralMeshComponent>();
                if(Outline)++Edges;else ++Bodies;
                for(int32 I=0;I<M->GetNumMaterials();++I)
                {
                    const auto* MID=Cast<UMaterialInstanceDynamic>(M->GetMaterial(I));
                    TestTrue(Label+M->GetName()+TEXT(" has only phase materials"),MID&&MID->Parent==(Outline?PhaseEdge:PhaseBody));
                }
            }
            TestTrue(Label+TEXT("phase shell and single outline"),Bodies>0&&Edges==1);
            TestTrue(Label+TEXT("all opaque backing hidden"),!Visible(EngineTag)&&!Visible(CRVehicleUnderbody::Tag)
                &&!Visible(CRVehicleUnderbody::InteriorTag)&&!Visible(CRVehicleUnderbody::FrontBackingTag));
        };
        auto* Phase=Car->PhaseEcho.Get();
        if(!TestTrue(Id+TEXT("activate"),Phase->Activate())){Driver->Destroy();Car->Destroy();continue;}
        CheckPhase(TEXT("entry "));
        // Simulate a delayed replicated body refresh and a newly attached part.
        auto* Extra=NewObject<UStaticMeshComponent>(Car);
        Extra->SetupAttachment(Car->VisualRoot);Extra->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Extra->SetStaticMesh(Car->MechanicalParts[0]->GetStaticMesh());Extra->RegisterComponent();
        auto* Original=Extra->GetMaterial(0);
        auto* Detail=NewObject<UProceduralMeshComponent>(Car);
        Detail->SetupAttachment(Car->VisualRoot);Detail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Detail->RegisterComponent();Detail->SetMaterial(0,Original);
        Car->RefreshFleetPanels(true);Car->RefreshDents();
        Phase->TickComponent(1.f/60.f,LEVELTICK_All,&Phase->PrimaryComponentTick);
        CheckPhase(TEXT("late "));
        Phase->EndsAt=-1.f;
        Phase->TickComponent(1.f/60.f,LEVELTICK_All,&Phase->PrimaryComponentTick);
        TestFalse(Id+TEXT("finished"),Car->IsPhasing());
        TestTrue(Id+TEXT("late parts restored"),Extra->IsVisible()&&!Extra->bHiddenInGame&&Extra->GetMaterial(0)==Original
            &&Detail->IsVisible()&&!Detail->bHiddenInGame);
        for(const auto& Snapshot:Before)
        {
            const auto* M=Snapshot.Part;
            TestTrue(Id+M->GetName()+TEXT(" restored"),M->IsVisible()==Snapshot.Visible&&M->bHiddenInGame==Snapshot.Hidden
                &&M->CastShadow==Snapshot.Shadow&&M->GetMaterials()==Snapshot.Materials);
        }
        TestTrue(Id+TEXT("original engine visible again"),Visible(EngineTag));
        TestTrue(Id+TEXT("hood and door deformation retained"),Car->Dents.Num()>=2&&
            Deformation==Shell->GetCustomPrimitiveData().Data);
        if(Wheel!=INDEX_NONE)TestFalse(Id+TEXT("wheel not resurrected"),Car->MechanicalParts[Wheel]->IsVisible());
        // A rapid replicated re-entry must also work while old echoes fade.
        Phase->bPhased=true;Phase->OnPhaseChanged();
        CheckPhase(TEXT("replicated "));
        Car->RepairAtGarage();
        Phase->EndsAt=100.f;
        Phase->TickComponent(1.f/60.f,LEVELTICK_All,&Phase->PrimaryComponentTick);
        CheckPhase(TEXT("repaired "));
        Phase->bPhased=false;Phase->OnPhaseChanged();
        TestTrue(Id+TEXT("latest repaired state wins"),!Visible(EngineTag)&&!Visible(CRVehicleUnderbody::Tag)
            &&!Visible(CRVehicleUnderbody::InteriorTag)&&!Visible(CRVehicleUnderbody::FrontBackingTag)
            &&(Wheel==INDEX_NONE||Car->MechanicalParts[Wheel]->IsVisible()));
        Driver->Destroy();Car->Destroy();++Cars;
    }
    TestEqual(TEXT("All playable models tested"),Cars,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    TestTrue(TEXT("Includes missing wheels, bumpers and grille backing"),Wheels>0&&Panels>0&&Backings>0);
    AddInfo(FString::Printf(TEXT("PHASE_DAMAGED cars=%d missing_wheels=%d detached_panels=%d grille_backings=%d"),Cars,Wheels,Panels,Backings));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
