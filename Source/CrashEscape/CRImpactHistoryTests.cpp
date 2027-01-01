#include "CRGame.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "CRGameplayExperiments.h"
#include "CRMovingFleetData.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRImpactHistory,"CrashEscape.Damage.ImpactHistory",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRImpactHistory::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);
    W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);
    S->StartTime=-10.f;S->EndTime=10000.f;S->GameplayFeatures=CRGameplay::All;
    W->BeginPlay();S->HandleBeginPlay();
    constexpr int Cap=8;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        const auto Kind=Model.Kind;
        auto* Car=W->SpawnActor<ACRVehicle>();
        Car->Configure(Kind);
        const auto T=Car->GetActorTransform();
        const float HP=Car->Health;
        for(double Y:{-105.,105.})
            for(double X:{-166.,-55.,55.,166.})
                Car->AddDent(T.TransformPosition(FVector(X,Y,-6.)),12.f);
        AddInfo(FString::Printf(TEXT("model=%d impacts=8 saved=%d"),int(Kind),Car->Dents.Num()));
        TestEqual(TEXT("Independent contacts"),Car->Dents.Num(),Cap);
        TestTrue(TEXT("Material channel count"),Car->DentMotionCount<=4);
        TestEqual(TEXT("No extra damage from cosmetic animation"),Car->Health,HP);
        Car->AddDent(T.TransformPosition(FVector(166.,105.,-6.)),14.f);
        TestEqual(TEXT("Nearby strike merges"),Car->Dents.Num(),Cap);
        Car->AddDent(T.TransformPosition(FVector(0,0,85)),41.f);
        TestEqual(TEXT("Ninth hit keeps the bounded history"),Car->Dents.Num(),Cap);
        TestTrue(TEXT("No mesh overflow"),Car->DentMotionCount<=4);
        Car->RepairAtGarage();
        TestTrue(TEXT("Repair clears traces"),Car->Dents.IsEmpty()&&Car->DentMotionCount==0);
        Car->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
