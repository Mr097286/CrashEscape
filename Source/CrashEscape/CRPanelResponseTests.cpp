#include "CRGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRPanelResponse.h"
#include "CRFleetPanelData.h"
#include "CRMovingFleetData.h"
#include "CRPanelDebris.h"
#include "CRGameplayExperiments.h"
#include "CRPhaseEcho.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDelayedMountsTest,"CrashEscape.Damage.DelayedMounts",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FCRDelayedMountsTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-10.f;S->EndTime=10000.f;S->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();S->HandleBeginPlay();
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    int32 Cars=0,Tyres=0,Mounts=0,Lids=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const FString Id=FString::Printf(TEXT("MOUNTS kind=%d "),int32(Model.Kind));
        auto* Car=W->SpawnActor<ACRVehicle>(FVector(0,0,350),FRotator::ZeroRotator,Spawn);
        if(!TestNotNull(Id+TEXT("spawn"),Car))continue;
        Car->Configure(Model.Kind);Car->RefreshFleetPanels(true);
        if(!TestTrue(Id+TEXT("physical model"),Car->HasMechanicalModel()&&Car->UsesRigidBody()))
        {Car->Destroy();continue;}
        ++Cars;
        const float HP=Car->Health;
        auto Drive=[&]()
        {
            Car->bCoasting=true;Car->GroundedWheels=4;Car->ShieldUntil=0.f;
            Car->Collision->SetPhysicsLinearVelocity(FVector(1600,0,0));
            Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
            for(float& V:Car->WheelTravel)V=0.f;
            Car->FrontSteerAngle=0.f;
        };
        Drive();
        int32 Axle=INDEX_NONE,Slot=-1;
        for(int32 I=0;I<Model.Count;++I)
        {
            const auto& Part=Model.Parts[I];
            if(Part.Type!=2)continue;
            ++Slot;
            if(Part.Offset.X<=0.)continue;
            Axle=Slot;
            auto* Wheel=Car->MechanicalParts[I].Get();
            const FTransform Rest=Wheel->GetRelativeTransform();
            Wheel->SetRelativeTransform(FTransform(FRotator::ZeroRotator,Part.Offset));
            auto& D=Car->Dents.AddDefaulted_GetRef();
            D.Point=Part.Offset+FVector(0,0,Part.Radius+11.);
            D.Push=FVector(0,0,-10.);
            const auto Rub=[&](){return CRPanelResponse::FrontTyreRub(*Car).Wheel;};
            TestEqual(Id+TEXT("neutral wheel clears bent metal"),Rub(),INDEX_NONE);
            Car->WheelTravel[Slot]=5.f;
            Wheel->SetRelativeLocation(Part.Offset+FVector(0,0,5));
            TestEqual(Id+TEXT("contact on compressed wheel only"),Rub(),Slot);
            Car->ShieldUntil=100.f;
            TestEqual(Id+TEXT("shield suppresses rub"),Rub(),INDEX_NONE);Car->ShieldUntil=0.f;
            Car->PhaseEcho->bPhased=true;
            TestEqual(Id+TEXT("phase suppresses rub"),Rub(),INDEX_NONE);Car->PhaseEcho->bPhased=false;
            Car->DetachedMechanical=1u<<I;
            TestEqual(Id+TEXT("no missing wheel feedback"),Rub(),INDEX_NONE);Car->DetachedMechanical=0;
            D.Push.Z=10.;
            TestEqual(Id+TEXT("outward crease cannot rub"),Rub(),INDEX_NONE);
            Car->Dents.Reset();Car->WheelTravel[Slot]=0.f;
            Wheel->SetRelativeTransform(Rest);
            ++Tyres;
        }
        TestEqual(Id+TEXT("no handling or health penalty"),Car->Health,HP);
        TestEqual(Id+TEXT("no steering input"),Car->FrontSteerAngle,0.f);
        const auto* Layout=CRFleetPanels::Find(Model.Kind);
        if(!Layout||!Layout->Parts[0].Path||Axle==INDEX_NONE)
        {Car->Destroy();continue;}
        if(!TestNotNull(Id+TEXT("authored bumper"),Car->PanelComponent(0)))
        {Car->Destroy();continue;}
        ++Mounts;
        const float Dt=1.f/60.f;
        const auto Bump=[&](float Travel)
        {
            Car->WheelTravel[Axle]=0.f;
            Car->AnimateDamagedPanels(Dt);
            Car->WheelTravel[Axle]=Travel*(1.f-FMath::Exp(-14.f*Dt));
            Car->AnimateDamagedPanels(Dt);
        };
        Car->PanelWear.Init(0,11);
        Car->PanelWear[0]=71;
        Bump(12.f);
        TestEqual(Id+TEXT("sound mounts survive step"),Car->PanelWear[0],uint8(71));
        Car->PanelWear[0]=77;Car->ShieldUntil=100.f;
        Bump(12.f);Car->ShieldUntil=0.f;
        Car->PhaseEcho->bPhased=true;
        Bump(12.f);Car->PhaseEcho->bPhased=false;
        Car->GroundedWheels=0;Bump(12.f);Car->GroundedWheels=4;
        Car->LastHitTime=W->GetTimeSeconds();Bump(12.f);Car->LastHitTime=-100.f;
        Bump(6.f);
        TestEqual(Id+TEXT("shield, phase, air, immediate hit and minor road steps protected"),Car->PanelWear[0],uint8(77));
        const int32 Cues=Car->TearFeedbackCount;
        const UStaticMesh* Asset=Car->PanelComponent(0)->GetStaticMesh().Get();
        Bump(12.f);Bump(12.f);
        TestTrue(Id+TEXT("loose bumper survives normal bumps"),!Car->IsPanelDetached(0)&&
            Car->TearFeedbackCount==Cues&&Car->Health==HP);
        Car->PanelWear[0]=83;
        Bump(12.f);
        TestFalse(Id+TEXT("last strap survives an ordinary bump"),Car->IsPanelDetached(0));
        Bump(16.f);Bump(16.f);
        TestTrue(Id+TEXT("one delayed failure, no HP charge"),Car->IsPanelDetached(0)&&
            Car->TearFeedbackCount==Cues+1&&Car->Health==HP);
        int32 Released=0;
        for(TActorIterator<ACRPanelDebris> It(W);It;++It)
            if(It->GetOwner()==Car&&It->PanelMesh.Get()==Asset&&It->Mesh->IsSimulatingPhysics())++Released;
        TestEqual(Id+TEXT("single detached physical piece"),Released,1);
        Car->RepairAtGarage();Car->RefreshFleetPanels(true);
        TestTrue(Id+TEXT("repair resets mount sampling"),!Car->IsPanelDetached(0)&&
            !Car->bMountSampleValid&&Car->MountCooldown==0.f&&Car->PanelWear[0]==0);
        Drive();
        Car->PanelWear[0]=77;Car->FrontSteerAngle=15.f;
        Car->AnimateDamagedPanels(Dt);
        Car->Collision->SetPhysicsAngularVelocityInRadians(FVector(0,0,1.4));
        Car->AnimateDamagedPanels(Dt);
        TestTrue(Id+TEXT("steering alone cannot release the bumper"),!Car->IsPanelDetached(0)&&
            Car->PanelWear[0]==77&&Car->TearFeedbackCount==Cues+1&&Car->Health==HP);
        if(Layout->Parts[2].Path&&Car->PanelHitPoint(2).X>0.)
        {
            ++Lids;
            Car->RepairAtGarage();Car->RefreshFleetPanels(true);Drive();
            Car->PanelWear[2]=81;
            Bump(12.f);
            TestFalse(Id+TEXT("wear without compression cannot tear lid"),Car->IsPanelDetached(2));
            auto& Fold=Car->Dents.AddDefaulted_GetRef();
            Fold.Point=Car->PanelHitPoint(2);Fold.Push=FVector(-4,0,-8);
            Car->PanelWear[2]=55;
            Bump(12.f);
            TestFalse(Id+TEXT("single damaged latch still retained"),Car->IsPanelDetached(2));
            Car->PanelWear[2]=81;
            Bump(12.f);
            TestTrue(Id+TEXT("previously crushed lid can tear on sharp bump"),
                Car->IsPanelDetached(2)&&Car->Health==HP);
        }
        Car->Destroy();
    }
    TestEqual(TEXT("All playable cars"),Cars,19);
    TestEqual(TEXT("Both front wheels per model"),Tyres,Cars*2);
    TestTrue(TEXT("Detachable models covered"),Mounts>=14);
    TestEqual(TEXT("All separate bonnet mounts"),Lids,3);
    AddInfo(FString::Printf(TEXT("MOUNTS cars=%d tyres=%d detachable=%d"),Cars,Tyres,Mounts));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);
    return true;
}
#endif
