#include "CRGame.h"
#include "CRTrackProp.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#include "StaticMeshResources.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRLoosePropAudit,"CrashEscape.Physics.LoosePropVariants",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRLoosePropAudit::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false);GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Box->SetBoxExtent(FVector(20000,20000,10));Box->SetWorldLocation(FVector(0,0,-10));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetMobility(EComponentMobility::Static);Box->RegisterComponent();
    const TCHAR* Names[]={TEXT("T01_Road"),TEXT("T02_Rally"),TEXT("T03_Offroad"),TEXT("T04_Industrial"),TEXT("T05_Worn"),TEXT("T06_Arena"),TEXT("K01_Classic"),TEXT("K02_Compact"),TEXT("K03_Industrial"),TEXT("K04_Reinforced"),TEXT("K05_Plastic"),TEXT("K06_Retro")};
    int32 ExecutedCases=0,MissingCases=0;
    for(int Kind=0;Kind<12;++Kind)for(int Pose=0;Pose<3;++Pose)
    {
        const FString MeshPath=FString::Printf(TEXT("/Game/Environment/TrackProps/Meshes/SM_%s.SM_%s"),Names[Kind],Names[Kind]);
        const FString Label=FString::Printf(TEXT("mesh=%s pose=%d "),*MeshPath,Pose);
        auto* Mesh=LoadObject<UStaticMesh>(nullptr,*MeshPath);
        if(!TestNotNull(Label+TEXT("Every loose-prop mesh exists"),Mesh)){++MissingCases;continue;}
        ++ExecutedCases;
        const FTransform T(FRotator(Pose==1?90:Pose==2?35:0,20,Pose==2?25:0),FVector(0,0,230),FVector(1.5));
        auto* Prop=W->SpawnActorDeferred<ACRTrackProp>(ACRTrackProp::StaticClass(),T,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        Prop->PropMesh=Mesh;Prop->bRubber=Kind<6;Prop->MassKg=Kind<6?40:22;Prop->FinishSpawning(T);
        float MaxZ=Prop->Body->Bounds.Origin.Z,PeakSpeed=0;
        for(int F=0;F<300;++F){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);MaxZ=FMath::Max(MaxZ,float(Prop->Body->Bounds.Origin.Z));PeakSpeed=FMath::Max(PeakSpeed,float(Prop->GetVelocity().Size()));}
        const auto Bounds=Prop->Body->Bounds;
        // A rotated tyre's AABB corners can be below ground while every actual
        // vertex is above it. Inspect the visible geometry, not empty box corners.
        float Bottom=FLT_MAX;int VertexCount=0;
        // This editor test only needs positions. Converting the whole static
        // mesh to a procedural mesh needlessly copies normals, tangents and UVs
        // and assumes CPU access has been enabled in packaged builds.
        if(const auto* Render=Mesh->GetRenderData();Render&&Render->LODResources.IsValidIndex(0))
        {
            const auto& VB=Render->LODResources[0].VertexBuffers.PositionVertexBuffer;
            const FTransform Skin=Prop->Skin->GetComponentTransform();
            if(VB.GetVertexData())for(uint32 I=0;I<VB.GetNumVertices();++I)
            {
                Bottom=FMath::Min(Bottom,float(Skin.TransformPosition(FVector(VB.VertexPosition(I))).Z));
                ++VertexCount;
            }
        }
        AddInfo(FString::Printf(TEXT("LOOSE_PROP mesh=%s pose=%d centre=%.1f bottom=%.1f speed=%.2f spin=%.2f peak=%.1f"),Names[Kind],Pose,Bounds.Origin.Z,Bottom,Prop->GetVelocity().Size(),Prop->Body->GetPhysicsAngularVelocityInDegrees().Size(),PeakSpeed));
        TestTrue(Label+TEXT("Tyre/canister has a live rigid collision body"),Prop->Body->IsSimulatingPhysics());
        TestTrue(Label+TEXT("Small props cannot fall through a thin road"),VertexCount>0&&Bounds.Origin.Z>0&&Bounds.Origin.Z<180&&Bottom>-4);
        TestTrue(Label+TEXT("Dropping a prop cannot create unbounded rebound energy"),MaxZ<500&&PeakSpeed<1700);
        TestTrue(Label+TEXT("Resting props settle without persistent jitter"),Prop->GetVelocity().Size()<30&&Prop->Body->GetPhysicsAngularVelocityInDegrees().Size()<60);
        TestTrue(Label+TEXT("Scaled props retain configured mass"),FMath::IsNearlyEqual(Prop->Body->GetMass(),Prop->MassKg,.1f));
        Prop->Destroy();
    }
    AddInfo(FString::Printf(TEXT("LOOSE_PROP_CASES required=%d executed=%d missing=%d"),int32(UE_ARRAY_COUNT(Names))*3,ExecutedCases,MissingCases));
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
