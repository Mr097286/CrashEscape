#include "CRGame.h"
#include "CRBombShard.h"
#include "CRPhysicsMeshReady.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
UStaticMesh* Wheel13(int32 Index)
{
    return LoadObject<UStaticMesh>(nullptr,*FString::Printf(TEXT("/Game/Vehicles/BlackOrangeMuscle/ReplacementWheels13/IF_Wheel13_%d.IF_Wheel13_%d"),Index,Index));
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRReplacementWheelCollisionBounds,"CrashEscape.Physics.ReplacementWheelCollisionBounds",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRReplacementWheelCollisionBounds::RunTest(const FString&)
{
    for(int32 Index=0;Index<4;++Index)
    {
        auto* Wheel=Wheel13(Index);
        if(!TestNotNull(TEXT("Replacement wheel loads"),Wheel))continue;
        CRReadyPhysicsMesh(Wheel);
        auto* Setup=Wheel->GetBodySetup();
        if(!TestNotNull(TEXT("Wheel has a body setup"),Setup))continue;
        TestTrue(TEXT("Detached wheel has simple collision"),Setup->AggGeom.GetElementCount()>0);
        const FBox Render=Wheel->GetBoundingBox();
        const FBox Collision=Setup->AggGeom.CalcAABB(FTransform::Identity);
        AddInfo(FString::Printf(TEXT("WHEEL13_COLLISION index=%d render_min=%s render_max=%s collision_min=%s collision_max=%s shapes=%d"),Index,*Render.Min.ToString(),*Render.Max.ToString(),*Collision.Min.ToString(),*Collision.Max.ToString(),Setup->AggGeom.GetElementCount()));
        TestTrue(TEXT("Collision is generated from final centimetre render geometry"),Collision.IsValid&&Render.IsValid&&(Collision.Min-Render.Min).GetAbsMax()<1.5&&(Collision.Max-Render.Max).GetAbsMax()<1.5);
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRReplacementWheelDrop,"CrashEscape.Physics.ReplacementWheelDrop",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRReplacementWheelDrop::RunTest(const FString&)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();World->SetGameState(State);State->StartTime=-10;State->EndTime=10000;World->BeginPlay();State->HandleBeginPlay();
    auto* Floor=World->SpawnActor<AActor>();auto* Box=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(Box);Box->SetBoxExtent(FVector(20000,20000,25));Box->SetWorldLocation(FVector(0,0,-25));Box->SetCollisionProfileName(TEXT("BlockAll"));Box->SetMobility(EComponentMobility::Static);Box->RegisterComponent();
    TArray<ACRBombShard*> Pieces;
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int32 Index=0;Index<4;++Index)
    for(int32 Pose=0;Pose<3;++Pose)
    {
        auto* Wheel=Wheel13(Index);if(!TestNotNull(TEXT("Drop wheel loads"),Wheel))continue;
        const FRotator Rotation=Pose==0?FRotator::ZeroRotator:Pose==1?FRotator(0,0,90):FRotator(35,20,55);
        auto* Piece=World->SpawnActor<ACRBombShard>(FVector(Index*1200,Pose*1200,220),Rotation,Spawn);
        Piece->Asset=Wheel;Piece->Launch(FVector(50,20,30),FVector(.2,.3,.1));Pieces.Add(Piece);
    }
    for(int32 Frame=0;Frame<600;++Frame){++GFrameCounter;World->Tick(LEVELTICK_All,1.f/60);}
    for(auto* Piece:Pieces)
    {
        const FBox Bounds=Piece->Mesh->Bounds.GetBox();const FVector Velocity=Piece->GetVelocity();
        AddInfo(FString::Printf(TEXT("WHEEL13_DROP %s min_z=%.3f max_z=%.3f speed=%.3f"),*GetNameSafe(Piece->Asset),Bounds.Min.Z,Bounds.Max.Z,Velocity.Size()));
        TestTrue(TEXT("Wheel remains finite above the floor"),!Piece->GetActorLocation().ContainsNaN()&&!Velocity.ContainsNaN()&&Bounds.Max.Z>0);
        TestTrue(TEXT("Wheel rests at the visible surface rather than an oversized hull"),Bounds.Min.Z>-3&&Bounds.Min.Z<12);
        TestTrue(TEXT("Detached wheel settles after falling"),Velocity.Size()<80);
    }
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);
    return true;
}
#endif