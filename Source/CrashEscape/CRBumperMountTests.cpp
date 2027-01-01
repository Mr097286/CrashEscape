#include "CRGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRFleetPanelData.h"
#include "CRGameplayExperiments.h"
#include "CRImpactLoad.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBumperMountTest,"CrashEscape.Damage.BumperMounts",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FCRBumperMountTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* State=W->SpawnActor<ACRGameState>();W->SetGameState(State);
    State->StartTime=-10.f;State->EndTime=1000.f;State->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();State->HandleBeginPlay();
    FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Mounted=0,Integral=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Id=FString::Printf(TEXT("kind=%d "),int32(Model.Kind));
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,320),FRotator::ZeroRotator,Params);
        if(!TestNotNull(Id+TEXT("spawn"),Car))continue;
        Car->Configure(Model.Kind);Car->RefreshFleetPanels(true);
        const auto* Layout=CRFleetPanels::Find(Model.Kind);
        if(!Layout)
        {
            ++Integral;
            Car->DamagePanels(Car->MaxHealth()*.25f,Car->GetActorTransform().TransformPosition(FVector(Model.Extent.X,0,0)));
            TestTrue(Id+TEXT("integral shell retains original geometry"),
                !Car->PanelComponent(0)&&!Car->PanelComponent(1)&&!Car->IsPanelDetached(0)&&!Car->IsPanelDetached(1));
            Car->Destroy();continue;
        }
        for(int32 Slot=0;Slot<2;++Slot)
        {
            auto* Mesh=Car->PanelComponent(Slot);
            if(!TestNotNull(Id+TEXT("bumper"),Mesh))continue;
            ++Mounted;
            const auto Rest=Mesh->GetRelativeTransform();
            const float HP=Car->Health;
            const auto Point=Car->GetActorTransform().TransformPosition(Car->PanelHitPoint(Slot));
            const int32 Cues=Car->TearFeedbackCount;
            auto Hit=[&](float Fraction,float Closing)
            {
                CRImpactLoad::FSample Load{Car,FVector(Slot?1.:-1.,0.,0.),FVector::ZeroVector,Closing};
                Load.LatchTransfer=0.f;
                TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
                Car->DamagePanels(Car->MaxHealth()*Fraction,Point);
                Car->AnimateDamagedPanels(0.f);
            };
            Hit(.25f,2550.f);
            TestTrue(Id+TEXT("first hard hit bends the attached bumper"),
                Mesh->IsVisible()&&!Car->IsPanelDetached(Slot)&&!Mesh->GetRelativeTransform().Equals(Rest,.01f));
            // Separate impacts by expiring the mount timer; no other damage sources in this fixture.
            Car->MountCooldown=0.f;Hit(.25f,2550.f);
            Car->MountCooldown=0.f;Hit(.08f,830.f);
            TestTrue(Id+TEXT("a light touch above accumulated threshold retains the last strap"),
                Car->PanelWear[Slot]==84&&Mesh->IsVisible()&&Car->TearFeedbackCount==Cues);
            Hit(.25f,2550.f);
            TestFalse(Id+TEXT("no detachment during the same contact"),Car->IsPanelDetached(Slot));
            Car->MountCooldown=0.f;Hit(.25f,2550.f);
            TestTrue(Id+TEXT("new heavy impact releases exactly one end"),
                Car->IsPanelDetached(Slot)&&!Mesh->IsVisible()&&!Car->IsPanelDetached(1-Slot)&&
                Car->TearFeedbackCount==Cues+1&&Car->Health==HP);
            Car->RepairAtGarage();Car->RefreshFleetPanels(true);
            TestTrue(Id+TEXT("repair resets the mount and restores its pose"),
                !Car->IsPanelDetached(Slot)&&Car->PanelWear[Slot]==0&&Mesh->IsVisible()&&
                Mesh->GetRelativeTransform().Equals(Rest,.01f)&&Car->MountCooldown==0.f);
        }
        Car->Destroy();
    }
    TestEqual(TEXT("front and rear bumper on fourteen cars"),Mounted,28);
    TestEqual(TEXT("five integral shells"),Integral,5);
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
