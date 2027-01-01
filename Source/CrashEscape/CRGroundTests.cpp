#include "CRGame.h"
#include "CRBowl.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRGroundContactTest,"CrashEscape.Gameplay.GroundAndWalls",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRGroundContactTest::RunTest(const FString&)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_GroundTest")));
    auto& Context=GEngine->CreateNewWorldContext(EWorldType::Game);Context.SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());World->BeginPlay();auto* Bowl=World->SpawnActor<ACRBowl>();
    TestTrue(TEXT("Outer collision boundary is visible"),Bowl->Surface->GetProcMeshSection(5)->bSectionVisible);
    // Compare actual rendered geometry: the tall van must fit with room to spare.
    auto* Van=World->SpawnActor<ACRVehicle>(FVector(8000,0,600),FRotator::ZeroRotator);
    Van->Configure(ECRVehicleKind::Rocket);Van->ParkOnGround();
    double VanTop=0;
    for(const auto& Part:Van->Parts)
        if(Part->IsVisible())VanTop=FMath::Max(VanTop,Part->Bounds.GetBox().Max.Z);
    int32 Beams=0;
    for(int32 Instance=0;Instance<Bowl->GateMarkers->GetInstanceCount();++Instance)
    {
        FTransform Transform;Bowl->GateMarkers->GetInstanceTransform(Instance,Transform,true);
        if(Transform.GetScale3D().X<10)continue;
        ++Beams;
        const FBox Bounds=Bowl->GateMarkers->GetStaticMesh()->GetBoundingBox().TransformBy(Transform);
        TestTrue(TEXT("Each overhead beam clears the tall van by at least a metre"),Bounds.Min.Z>VanTop+100);
    }
    TestEqual(TEXT("All four gateways have overhead signs"),Beams,4);
    TestEqual(TEXT("Gate decoration cannot cause vehicle impacts"),Bowl->GateMarkers->GetCollisionEnabled(),ECollisionEnabled::NoCollision);
    Van->Destroy();
    for(int32 Kind=0;Kind<5;++Kind)
    {
        auto* Car=World->SpawnActor<ACRVehicle>(FVector(0,0,90),FRotator::ZeroRotator);Car->Configure(ECRVehicleKind(Kind));Car->ParkOnGround();
        for(int32 Wheel:{8,9,10,11})
        {
            auto* Part=Car->Parts[Wheel].Get();if(!Part->IsVisible())continue;
            FVector Bottom=Part->GetComponentTransform().TransformPosition(FVector(0,0,Part->GetStaticMesh()->GetBoundingBox().Min.Z));
            const float Gap=Bottom.Z-ACRBowl::HeightAt(Bottom);AddInfo(FString::Printf(TEXT("PARKED_WHEEL kind=%d wheel=%d gap=%.3f"),Kind,Wheel,Gap));
            TestTrue(*FString::Printf(TEXT("Vehicle %d wheel %d follows terrain"),Kind,Wheel),FMath::Abs(Gap)<2);
        }
        Car->Destroy();
    }
    for(int32 Sign:{-1,1})
    {
        FHitResult Hit;
        TestTrue(TEXT("Rim wall blocks both approach directions"),World->LineTraceSingleByChannel(Hit,FVector(8000+Sign*120,1800,560),FVector(8000-Sign*120,1800,560),ECC_Visibility));
        TestTrue(TEXT("Wall collision matches the visible face"),FMath::IsNearlyEqual(float(Hit.ImpactPoint.X),8000.f+Sign*18.f,1.f));
        TestFalse(TEXT("Gateway is open in both directions"),World->LineTraceSingleByChannel(Hit,FVector(8000+Sign*120,0,560),FVector(8000-Sign*120,0,560),ECC_Visibility));
    }
    World->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(World);World->DestroyWorld(false);return true;
}
#endif
