#include "CRScenery.h"
#include "CRBowl.h"
#include "CRSpawnLayout.h"
#include "Engine/OverlapResult.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "GameFramework/GameStateBase.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRToySceneryTest,"CrashEscape.Environment.ToyScenery",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRToySceneryTest::RunTest(const FString&)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_ToySceneryTest")));
    auto& Context=GEngine->CreateNewWorldContext(EWorldType::Game);Context.SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<AGameStateBase>();World->SetGameState(State);
    auto* Scenery=World->SpawnActor<ACRScenery>();
    World->BeginPlay();State->HandleBeginPlay();
    for(int32 Frame=0;Frame<4;++Frame){++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);}
    int32 Trees=0;
    for(int32 i=0;i<6;++i)
    {
        auto* Group=Scenery->ToyTrees[i].Get();
        TestTrue(TEXT("Tree mesh loaded"),Group->GetStaticMesh()!=nullptr);TestTrue(TEXT("Every tree variant placed"),Group->GetInstanceCount()>0);
        TestTrue(TEXT("Prop mesh loaded"),Scenery->ToyProps[i]->GetStaticMesh()!=nullptr);TestTrue(TEXT("Every prop placed"),Scenery->ToyProps[i]->GetInstanceCount()>0);
        TestEqual(TEXT("Far forest has no unnecessary collision"),Scenery->DistantTrees[i]->GetCollisionEnabled(),ECollisionEnabled::NoCollision);
        TestEqual(TEXT("Stable ambush tree ID"),Scenery->TreeIndexForHit(Group,0),i*10000);
        FTransform T;if(Group->GetInstanceTransform(0,T,true))
        {
            // Low trunk cross-section, below all foliage. Tests the actual imported UCX.
            const FVector A=T.TransformPosition(FVector(0,-300,95)),B=T.TransformPosition(FVector(0,300,95));FHitResult Hit;
            const bool Blocked=World->LineTraceSingleByChannel(Hit,A,B,ECC_Pawn);
            AddInfo(FString::Printf(TEXT("Tree %d trunk trace %s -> %s hit=%d"),i,*A.ToString(),*B.ToString(),Blocked));
            TestTrue(FString::Printf(TEXT("Tree %d visible trunk stops a collision trace"),i),Blocked);
            if(Blocked)TestTrue(TEXT("Real tree hit identifies ambush source"),Scenery->TreeIndexForHit(Hit.GetComponent(),Hit.Item)>=0);
        }
        Trees+=Group->GetInstanceCount()+Scenery->DistantTrees[i]->GetInstanceCount();
    }
    TestTrue(TEXT("Forest fills the surrounding area"),Trees>300);
    for(int32 Slot=0;Slot<24;++Slot)
    {
        FVector P=CRSpawnLayout::Car(Slot);P.Z=ACRBowl::HeightAt(P)+140;
        TArray<FOverlapResult> Hits;
        const bool Blocked = World->OverlapMultiByChannel(Hits,P,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeSphere(350));
        if (Blocked) for (const auto& Hit : Hits) if (Hit.bBlockingHit)
            AddInfo(FString::Printf(TEXT("SCENERY_SPAWN_BLOCK slot=%d position=%s actor=%s component=%s item=%d"),
                Slot,*P.ToString(),*GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()),Hit.ItemIndex));
        TestFalse(TEXT("Vehicle spawn is clear"),Blocked);
    }
    for(int32 Slot=0;Slot<15;++Slot)
    {
        const FVector P=CRSpawnLayout::Player(Slot);
        TestFalse(TEXT("Player ring has no scenery inside walking capsules"),World->OverlapBlockingTestByChannel(P,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(45,88)));
        float Nearest=FLT_MAX;for(int32 Car=0;Car<24;++Car)Nearest=FMath::Min(Nearest,float(FVector::Dist2D(P,CRSpawnLayout::Car(Car))));
        TestTrue(TEXT("Every player starts within eight metres of a car"),Nearest<800);
    }
    for(int32 Gate=0;Gate<4;++Gate)
    {
        FVector Out=FRotator(0,Gate*90,0).Vector(),P=Out*(Gate%2?6000:8000);P.Z=650;
        FHitResult Hit;TestFalse(TEXT("Gateway has no new obstructions"),World->SweepSingleByChannel(Hit,P-Out*900,P+Out*1400,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeSphere(220)));
    }
    World->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(World);World->DestroyWorld(false);return true;
}
#endif
