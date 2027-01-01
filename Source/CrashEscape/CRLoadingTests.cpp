#include "CRSavedGeometry.h"
#include "CRConceptRoute.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRSavedGeometryTest,"CrashEscape.Loading.SavedGeometry",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRSavedGeometryTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* Route=W->SpawnActor<ACRConceptRoute>();auto* Mesh=Route->Road.Get();
    auto* Section=Mesh->GetProcMeshSection(0);
    if(TestTrue(TEXT("New route generates its geometry"),Section&&Section->ProcVertexBuffer.Num()>0))
    {
        TestFalse(TEXT("Fresh runtime spawns cannot use the saved-data shortcut"),CRReuseSavedGeometry(Route,Mesh));
        const FVector Generated=Section->ProcVertexBuffer[0].Position;
        const FVector Saved=Generated+FVector(0,0,12);Section->ProcVertexBuffer[0].Position=Saved;
        Route->SetFlags(RF_WasLoaded);Route->OnConstruction(Route->GetActorTransform());
        TestTrue(TEXT("Startup construction preserves saved road geometry"),Mesh->GetProcMeshSection(0)->ProcVertexBuffer[0].Position.Equals(Saved));
        W->WorldType=EWorldType::Editor;Route->OnConstruction(Route->GetActorTransform());
        TestTrue(TEXT("Editor construction still rebuilds editable geometry"),Mesh->GetProcMeshSection(0)->ProcVertexBuffer[0].Position.Equals(Generated));
        W->WorldType=EWorldType::Game;Mesh->ClearAllMeshSections();
        TestFalse(TEXT("Missing saved data falls back to generation"),CRReuseSavedGeometry(Route,Mesh));
        Route->OnConstruction(Route->GetActorTransform());
        TestNotNull(TEXT("Fallback reconstructs an empty road"),Mesh->GetProcMeshSection(0));
        Route->ClearFlags(RF_WasLoaded);
    }
    GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
