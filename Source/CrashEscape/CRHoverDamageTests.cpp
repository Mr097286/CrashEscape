#include "CRGame.h"
#include "CRGameplayExperiments.h"
#include "CRMovingFleetData.h"
#include "Engine/StaticMesh.h"
#include "CRPanelDebris.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRHoverDamageTest,"CrashEscape.Gameplay.ArchivedHoverAppearance",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRHoverDamageTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=1000;W->BeginPlay();S->HandleBeginPlay();
    S->GameplayFeatures|=CRGameplay::PanelDamage;
    auto* C=W->SpawnActor<ACRVehicle>();C->Configure(ECRVehicleKind::Hover);
    const auto* Model=CRMovingFleet::Find(ECRVehicleKind::Hover);
    TestFalse(TEXT("Archived hover is excluded from the playable roster"),CRMovingFleet::IsSelectable(int32(ECRVehicleKind::Hover)));
    TestTrue(TEXT("Archived hover loads the supplied mechanical assembly"),Model&&C->HasMechanicalModel());
    TestFalse(TEXT("Integrated supplied hover has no generated skirt/guard damage capability"),C->PanelDamageEnabled());
    UStaticMesh* Body=C->MechanicalParts[0]->GetStaticMesh();
    if(Model)for(int32 Part=0;Part<Model->Count;++Part)
    {
        UStaticMesh* Mesh=C->MechanicalParts[Part]->GetStaticMesh();
        if(TestNotNull(TEXT("Supplied hover part loads"),Mesh))TestEqual(TEXT("Supplied hover part identity is retained"),Mesh->GetPathName(),FString(Model->Parts[Part].Path));
        TestTrue(TEXT("Supplied hover part remains visible"),C->MechanicalParts[Part]->IsVisible());
        TestTrue(TEXT("Supplied hover part scale and pivot are retained"),C->MechanicalParts[Part]->GetRelativeScale3D().Equals(FVector::OneVector,.001)&&C->MechanicalParts[Part]->GetRelativeLocation().Equals(Model->Parts[Part].Offset,.01));
    }
    for(int32 Slot=0;Slot<7;++Slot)for(int32 Hit=0;Hit<5;++Hit)
        C->DamagePanels(C->MaxHealth()*.14f,C->GetActorTransform().TransformPosition(C->PanelHitPoint(Slot)));
    TestFalse(TEXT("Panel requests cannot enable obsolete generated hover geometry"),C->PanelDamageEnabled());
    TestFalse(TEXT("Unsupported panel requests leave no fabricated wear"),C->PanelWear.ContainsByPredicate([](uint8 Wear){return Wear!=0;}));
    for(const auto& Panel:C->FleetPanels)TestFalse(TEXT("Generated skirt and fan guard stay hidden"),Panel->IsVisible());
    for(int32 Contact=0;Contact<C->WheelCount();++Contact)
    {
        TestEqual(TEXT("Unsupported skirt wear cannot damage hover support"),C->SuspensionDamage(Contact),0.f);
        TestEqual(TEXT("Hover does not acquire tyre rubbing"),C->FenderDrag(Contact),0.f);
    }
    TestEqual(TEXT("Unsupported guard loss cannot amplify damage"),C->PanelDamageMultiplier(C->GetActorLocation()+FVector(-170,0,80)),1.f);
    TestTrue(TEXT("Unsupported skirt damage has no fabricated HUD warning"),C->PanelDamageText().IsEmpty());
    int32 Fragments=0;for(TActorIterator<ACRPanelDebris> It(W);It;++It)++Fragments;
    TestEqual(TEXT("Unsupported skirt hits do not shed fabricated fragments"),Fragments,0);
    if(Model)for(int32 Part=0;Part<Model->Count;++Part)if(Model->Parts[Part].Type==3)
    {
        auto* Driver=W->SpawnActor<ACRDriver>();C->Driver=Driver;C->AnimateMechanicalParts(.1f);
        TestTrue(TEXT("Supplied fan still rotates around its longitudinal shaft"),FMath::Abs(C->MechanicalParts[Part]->GetRelativeRotation().Roll)>1&&FMath::Abs(C->MechanicalParts[Part]->GetRelativeRotation().Pitch)<.01);
        C->Driver=nullptr;Driver->Destroy();
    }
    C->RepairAtGarage();
    TestTrue(TEXT("Repair retains supplied hover hull and rotor"),C->MechanicalParts[0]->GetStaticMesh()==Body&&C->MechanicalParts[0]->IsVisible()&&C->DetachedMechanical==0);
    TestFalse(TEXT("Repair cannot reintroduce generated hover panels"),C->PanelDamageEnabled());
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
