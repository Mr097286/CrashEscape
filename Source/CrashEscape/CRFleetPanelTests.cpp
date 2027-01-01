#include "CRGame.h"
#include "CRFleetPanelData.h"
#include "CRMovingFleetData.h"
#include "CRGameplayExperiments.h"
#include "CRPanelDebris.h"
#include "CRPhaseEcho.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "AIController.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetPanelsTest,"CrashEscape.Gameplay.FleetDetachablePanels",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFleetPanelsTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=1000;S->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();S->HandleBeginPlay();
    auto* Ground=W->SpawnActor<AActor>();auto* Floor=NewObject<UBoxComponent>(Ground);Ground->SetRootComponent(Floor);Floor->SetBoxExtent(FVector(50000,50000,25));Floor->SetWorldLocation(FVector(0,0,-25));Floor->SetCollisionProfileName(TEXT("BlockAll"));Floor->SetMobility(EComponentMobility::Static);Floor->RegisterComponent();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(const auto& Model:CRMovingFleet::IntegratedModels)
    {
        auto* C=W->SpawnActor<ACRVehicle>(FVector(0,0,110),FRotator::ZeroRotator,P);C->Configure(Model.Kind);C->ParkOnGround();const int Kind=int(Model.Kind);
        // The supplied hover hull intentionally keeps its original appearance.
        if(Model.Kind==ECRVehicleKind::Hover){TestFalse(TEXT("Unmodified hover has no generated body panels"),C->PanelDamageEnabled());C->Destroy();continue;}
        if(!CRFleetPanels::Find(Model.Kind))
        {
            TestFalse(TEXT("A model without a panel layout cannot activate incomplete panels"),C->PanelDamageEnabled());
            TestTrue(TEXT("Its supplied complete body remains visible"),C->MechanicalParts[0]->IsVisible()&&C->MechanicalParts[0]->GetStaticMesh());
            for(int Slot=0;Slot<7;++Slot)TestNull(TEXT("No fabricated panel component is exposed"),C->PanelComponent(Slot));
            C->Destroy();continue;
        }
        C->RefreshFleetPanels(true);
        TestTrue(*FString::Printf(TEXT("Model %d has enabled complete panel assets"),Kind),C->PanelDamageEnabled());
        int Panels=0,FirstPanel=INDEX_NONE;
        for(int Slot=0;Slot<7;++Slot)if(auto* Part=C->PanelComponent(Slot))
        {
            ++Panels;if(FirstPanel==INDEX_NONE)FirstPanel=Slot;C->RepairAtGarage();C->RefreshFleetPanels(true);const FVector Hit=C->GetActorTransform().TransformPosition(C->PanelHitPoint(Slot));
            TestEqual(TEXT("Panel centre resolves to its own hit zone"),C->PanelSlotAt(C->PanelHitPoint(Slot)),Slot);
            TestTrue(*FString::Printf(TEXT("Kind %d slot %d undamaged panel is visible with material"),Kind,Slot),Part->IsVisible()&&Part->GetStaticMesh()&&Part->GetMaterial(0));
            if(C->Kind!=ECRVehicleKind::Bike)
            {
                UStaticMesh* Mesh=Part->GetStaticMesh();const bool Outline=UCRPhaseEcho::HasOutlineGeometry(Mesh);
                TestTrue(*FString::Printf(TEXT("Kind %d slot %d has actual phase outline geometry"),Kind,Slot),Outline);
                if(!Outline&&Mesh&&Mesh->GetBodySetup())AddInfo(FString::Printf(TEXT("PHASE_OUTLINE_MISSING mesh=%s cpu=%d boxes=%d convex=%d sphere=%d capsule=%d"),*Mesh->GetPathName(),Mesh->bAllowCPUAccess,Mesh->GetBodySetup()->AggGeom.BoxElems.Num(),Mesh->GetBodySetup()->AggGeom.ConvexElems.Num(),Mesh->GetBodySetup()->AggGeom.SphereElems.Num(),Mesh->GetBodySetup()->AggGeom.SphylElems.Num()));
            }
            C->DamagePanels(C->MaxHealth()*.14f,Hit);
            TestTrue(TEXT("One hit bends without tearing"),C->PanelWear[Slot]>=15&&!C->IsPanelDetached(Slot));
            C->DamagePanels(C->MaxHealth()*.14f,Hit);TestTrue(TEXT("Two hits leave an attached loose panel"),C->PanelWear[Slot]>=40&&!C->IsPanelDetached(Slot));
            for(int HitCount=0;HitCount<6&&!C->IsPanelDetached(Slot);++HitCount)C->DamagePanels(C->MaxHealth()*.14f,Hit);TestTrue(TEXT("Repeated localized impacts detach the real panel"),C->IsPanelDetached(Slot)&&!Part->IsVisible());
            if(Slot<2)TestTrue(TEXT("Losing end protection increases matching hit damage"),C->PanelDamageMultiplier(Hit)>1.1f);
            C->RepairAtGarage();
            const bool BodyVisible=Part->IsVisible()||(CRFleetPanels::HasImpactParts(Model.Kind)&&C->MechanicalParts[0]->IsVisible());
            TestTrue(TEXT("Repair restores the exact part and clears wear"),BodyVisible&&!C->IsPanelDetached(Slot)&&C->PanelWear[Slot]==0);
        }
        if(!TestTrue(TEXT("Each supplied wheeled/tracked model has detachable bodywork"),Panels>=1))
        {
            C->Destroy();
            continue;
        }
        for(int Wheel=0;Wheel<C->WheelCount();++Wheel)
        {
            C->RepairAtGarage();const FVector Hit=C->GetActorTransform().TransformPosition(C->PhysicsContact(Wheel)+FVector(0,0,25));
            C->DamagePanels(C->MaxHealth()*.14f,Hit);C->DamagePanels(C->MaxHealth()*.14f,Hit);
            for(int Other=0;Other<C->WheelCount();++Other)TestTrue(*FString::Printf(TEXT("Kind %d hit wheel %d wear wheel %d follows measured ordering (%.3f)"),Kind,Wheel,Other,C->SuspensionDamage(Other)),Other==Wheel?C->SuspensionDamage(Other)>.4f:C->SuspensionDamage(Other)==0);
        }
        C->RepairAtGarage();const FVector Front=C->GetActorTransform().TransformPosition(C->PanelHitPoint(FirstPanel));
        C->ShieldUntil=W->GetTimeSeconds()+10;C->Damage(25,Front);TestEqual(TEXT("Shield protects bodywork"),int(C->PanelWear[FirstPanel]),0);C->ShieldUntil=0;
        C->Damage(10,Front,false,4);TestEqual(TEXT("Zone health drain leaves bodywork intact"),int(C->PanelWear[FirstPanel]),0);
        S->GameplayFeatures&=~CRGameplay::PanelDamage;S->RefreshGameplayFeatures();
        C->DamagePanels(40,Front);TestTrue(TEXT("Disabled option removes all consequences and prevents new wear"),!C->PanelDamageEnabled()&&C->PanelWear[FirstPanel]==0&&C->PanelDamageMultiplier(Front)==1);
        for(auto Part:C->FleetPanels)TestFalse(TEXT("Disabled option hides generated panels"),Part->IsVisible());
        if(C->HasMechanicalModel())TestTrue(TEXT("Original intact body restored by disabling"),C->MechanicalParts[0]->IsVisible());
        if(C->Kind==ECRVehicleKind::Ram)TestTrue(TEXT("Original tracked body restored"),C->MechanicalParts[0]->IsVisible());
        S->GameplayFeatures|=CRGameplay::PanelDamage;S->RefreshGameplayFeatures();C->RefreshFleetPanels(true);auto* RestoredFront=C->PanelComponent(FirstPanel);TestTrue(TEXT("Option can be enabled again"),C->PanelDamageEnabled()&&RestoredFront&&RestoredFront->IsVisible());
        C->RepairAtGarage();const FVector Corner=C->GetActorTransform().TransformPosition(C->PhysicsContact(0)+FVector(0,0,25));C->DamagePanels(C->MaxHealth()*.14f,Corner);C->DamagePanels(C->MaxHealth()*.14f,Corner);
        auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-300,60),FRotator::ZeroRotator,P);W->SpawnActor<AAIController>()->Possess(D);TestTrue(TEXT("Damaged vehicle can still be entered"),D->Enter(C));D->SetSteeringControls(true);
        const FVector Start=C->GetActorLocation();
        for(int I=0;I<180;++I){D->AddMovementInput(FVector::ForwardVector,1,true);++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}
        const FVector Travel=C->GetActorLocation()-Start;
        TestTrue(TEXT("Damaged vehicle still accelerates without being launched"),Travel.X>400&&FMath::Abs(Travel.Z)<140&&C->GetActorUpVector().Z>.65);
        UE_LOG(LogTemp,Display,TEXT("CR_FLEET_PANEL_TEST kind=%d panels=%d wheels=%d travel=%s up=%.3f"),Kind,Panels,C->WheelCount(),*Travel.ToString(),C->GetActorUpVector().Z);
        D->Destroy();C->Destroy();for(TActorIterator<ACRPanelDebris> It(W);It;++It)It->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
