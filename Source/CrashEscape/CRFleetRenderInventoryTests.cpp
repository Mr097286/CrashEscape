#include "CRMovingFleetData.h"
#include "Misc/Paths.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "HAL/FileManager.h"

#if WITH_DEV_AUTOMATION_TESTS
// Inventory is evidence for an explicit asset/renderer budget. It does not
// certify GPU performance or turn an unresolved LOD policy into a passing one.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetRenderInventory,"CrashEscape.Diagnostics.FleetRenderInventory",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRFleetRenderInventory::RunTest(const FString&)
{
    int32 Cars=0,Parts=0;FString Rows;TSet<UStaticMesh*> UniqueMeshes;TSet<UMaterialInterface*> UniqueMaterials;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        int64 BaseTriangles=0;int32 BaseSections=0,ModelParts=0;
        for(int32 Part=0;Part<Model.Count;++Part)
        {
            auto* Mesh=LoadObject<UStaticMesh>(nullptr,Model.Parts[Part].Path);
            if(!TestNotNull(FString::Printf(TEXT("kind=%d part=%d declared mesh"),int32(Model.Kind),Part),Mesh))continue;
            UniqueMeshes.Add(Mesh);++Parts;++ModelParts;
            const auto* Render=Mesh->GetRenderData();
            if(!TestTrue(TEXT("native render LOD resources are available"),Render&&Render->LODResources.Num()>0))continue;
            for(const auto& Slot:Mesh->GetStaticMaterials())if(Slot.MaterialInterface)UniqueMaterials.Add(Slot.MaterialInterface.Get());
            for(int32 LOD=0;LOD<Render->LODResources.Num();++LOD)
            {
                const auto& Data=Render->LODResources[LOD];
                const int32 Triangles=Data.GetNumTriangles(),Vertices=Data.GetNumVertices(),Sections=Data.Sections.Num();
                if(LOD==0){BaseTriangles+=Triangles;BaseSections+=Sections;}
                TestTrue(TEXT("declared render part contains triangles"),Triangles>0);
                AddInfo(FString::Printf(TEXT("FLEET_RENDER_PART kind=%d part=%d type=%d mesh=%s lod=%d lod_count=%d triangles=%d vertices=%d sections=%d material_slots=%d nanite_enabled=%d"),
                    int32(Model.Kind),Part,int32(Model.Parts[Part].Type),*Mesh->GetPathName(),LOD,Render->LODResources.Num(),Triangles,Vertices,Sections,Mesh->GetStaticMaterials().Num(),Mesh->IsNaniteEnabled()));
                if(!Rows.IsEmpty())Rows+=TEXT(",");
                Rows+=FString::Printf(TEXT("{\"kind\":%d,\"part\":%d,\"type\":%d,\"mesh\":\"%s\",\"lod\":%d,\"lod_count\":%d,\"triangles\":%d,\"vertices\":%d,\"sections\":%d,\"material_slots\":%d,\"nanite_enabled\":%s}"),
                    int32(Model.Kind),Part,int32(Model.Parts[Part].Type),*Mesh->GetPathName(),LOD,Render->LODResources.Num(),Triangles,Vertices,Sections,Mesh->GetStaticMaterials().Num(),Mesh->IsNaniteEnabled()?TEXT("true"):TEXT("false"));
            }
        }
        AddInfo(FString::Printf(TEXT("FLEET_RENDER_MODEL kind=%d parts=%d lod0_triangles=%lld lod0_section_submissions=%d"),int32(Model.Kind),ModelParts,BaseTriangles,BaseSections));++Cars;
    }
    FString Output=(FPaths::ProjectSavedDir() / TEXT("QA/NativeRenderInventory"));
    FParse::Value(FCommandLine::Get(),TEXT("CRRenderInventoryOutput="),Output);IFileManager::Get().MakeDirectory(*Output,true);
    const FString JSON=FString::Printf(TEXT("{\"inventory_only\":true,\"actual_renderer_draw_calls_measured\":false,\"cars\":%d,\"parts\":%d,\"unique_meshes\":%d,\"unique_materials\":%d,\"rows\":[%s]}\n"),Cars,Parts,UniqueMeshes.Num(),UniqueMaterials.Num(),*Rows);
    TestTrue(TEXT("render inventory report saved"),FFileHelper::SaveStringToFile(JSON,*(Output/TEXT("fleet-render-inventory.json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
    TestEqual(TEXT("every active model inventoried"),Cars,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    return true;
}
#endif
