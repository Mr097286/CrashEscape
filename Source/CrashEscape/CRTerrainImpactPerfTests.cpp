#include "CRBowl.h"
#include "CRGame.h"
#include "CRGroundDamage.h"
#include "CRWindingTrack.h"
#include "Engine/Engine.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRTerrainImpactPerfTest,"CrashEscape.Performance.TerrainImpacts",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRTerrainImpactPerfTest::RunTest(const FString&)
{
    auto* World=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_TerrainImpactPerf")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State=World->SpawnActor<ACRGameState>();
    World->SetGameState(State);
    State->EndTime=10000;
    World->BeginPlay();
    State->HandleBeginPlay();

    auto* Bowl=World->SpawnActor<ACRBowl>();
    Bowl->InitializeCraterCollision();
    auto* Circuit=World->SpawnActor<ACRWindingTrack>();
    TestTrue(TEXT("Circuit has visual asphalt and markings"),Circuit->Road->GetNumSections()==2);
    const FCollisionObjectQueryParams StaticObjects(ECC_WorldStatic);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(TerrainImpactBenchmark),true);
    auto GroundAt=[&](const FVector& Point)
    {
        FHitResult Hit;
        World->LineTraceSingleByObjectType(Hit,Point+FVector(0,0,150),Point-FVector(0,0,150),StaticObjects,Query);
        return Hit;
    };
    constexpr int32 ImpactCount=36;
    TArray<FVector> GroundPoints;
    TArray<double> Samples;
    double First=0,Last=0,Total=0;
    for(int32 Index=0;Index<ImpactCount;++Index)
    {
        const float Progress=(Index+.3f)/ImpactCount;
        FVector Point=ACRWindingTrack::CircuitPoint(Progress);
        if(Index%3==1)Point+=ACRWindingTrack::CircuitRight(Progress)*1350;
        Point.Z=ACRBowl::HeightAt(Point);
        const FHitResult Hit=GroundAt(Point);
        if(!TestTrue(TEXT("Sample finds the supporting bowl tile"),Hit.bBlockingHit&&Hit.GetActor()==Bowl))continue;
        const double Start=FPlatformTime::Seconds();
        const bool bAccepted=ACRGroundDamage::Impact(World,Hit,205);
        const double Ms=(FPlatformTime::Seconds()-Start)*1000.;
        if(!TestTrue(TEXT("Distinct point accepts a crater"),bAccepted))continue;
        if(Samples.IsEmpty())First=Ms;
        Last=Ms;
        Total+=Ms;
        Samples.Add(Ms);
        GroundPoints.Add(Hit.ImpactPoint);
    }
    TestEqual(TEXT("Measured all terrain contacts"),Samples.Num(),ImpactCount);
    int32 Preserved=0;
    for(const FVector& Point:GroundPoints)
    {
        const FHitResult Hit=GroundAt(Point);
        Preserved+=Hit.GetActor()==Bowl&&Hit.ImpactPoint.Z<Point.Z-16.;
    }
    TestEqual(TEXT("Earlier impacts retain solid depressed ground after later hits"),Preserved,ImpactCount);
    Samples.Sort();
    if(!Samples.IsEmpty())
    {
        const double P95=Samples[FMath::CeilToInt(.95f*Samples.Num())-1];
        AddInfo(FString::Printf(TEXT("TERRAIN_BENCH impacts=%d total_ms=%.2f first_ms=%.2f last_ms=%.2f p95_ms=%.2f max_ms=%.2f preserved=%d"),
            Samples.Num(),Total,First,Last,P95,Samples.Last(),Preserved));
    }
    World->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
