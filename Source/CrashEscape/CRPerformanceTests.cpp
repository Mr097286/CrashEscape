#include "CRGame.h"
#include "CRPolishFX.h"
#include "CRDrivingSurface.h"
#include "CRScenery.h"
#include "CRWindingTrack.h"
#include "Engine/Engine.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRPerformanceTest,"CrashEscape.Performance.SurfaceAndFX",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRPerformanceTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_Performance")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=100000;W->SpawnActor<APlayerController>();W->BeginPlay();S->HandleBeginPlay();
    // Deferred scenery supplies the hit's actor type without constructing the forest.
    auto* Ground=W->SpawnActorDeferred<ACRScenery>(ACRScenery::StaticClass(),FTransform::Identity);
    TArray<FVector> Circuit,Points;for(int I=0;I<=256;++I)Circuit.Add(ACRWindingTrack::CircuitPoint(I/256.f)*FVector(1,1,0));
    FRandomStream R(5812);for(int I=0;I<18000;++I)Points.Add(FVector(R.FRandRange(-22000,22000),R.FRandRange(-18000,18000),0));
    for(int I=1;I<Circuit.Num();++I)
    {
        const FVector Centre=(Circuit[I-1]+Circuit[I])*.5,T=(Circuit[I]-Circuit[I-1]).GetSafeNormal(),Side(-T.Y,T.X,0);
        for(float Offset:{-800.01f,-800.f,-799.99f,0.f,799.99f,800.f,800.01f})Points.Add(Centre+Side*Offset);
    }
    for(int X=-15;X<=15;++X)for(int Y=-12;Y<=12;++Y)for(float E:{-.001f,0.f,.001f})Points.Add(FVector(X*1600.f+E,Y*1600.f+E,0));
    auto Reference=[&](const FVector& P){for(int I=1;I<Circuit.Num();++I)if(FMath::PointDistToSegmentSquared(P,Circuit[I-1],Circuit[I])<FMath::Square(ACRWindingTrack::HalfRoadWidth))return true;return false;};
    int Mismatches=0,ReferenceCount=0,ActualCount=0;TArray<bool> Expected;
    const double Start=FPlatformTime::Seconds();for(const auto& P:Points){const bool B=Reference(P);Expected.Add(B);ReferenceCount+=B;}
    const double ReferenceMs=(FPlatformTime::Seconds()-Start)*1000;
    FHitResult H(Ground,nullptr,FVector::ZeroVector,FVector::UpVector);H.ImpactPoint=Points[0];CRSurface::At(H);
    const double QueryStart=FPlatformTime::Seconds();
    for(int I=0;I<Points.Num();++I){H.ImpactPoint=Points[I];const bool B=CRSurface::At(H)==CRSurface::Asphalt;ActualCount+=B;Mismatches+=B!=Expected[I];}
    const double ActualMs=(FPlatformTime::Seconds()-QueryStart)*1000;
    TestEqual(TEXT("Surface queries match exhaustive geometry, including borders and cell seams"),Mismatches,0);
    AddInfo(FString::Printf(TEXT("SURFACE_BENCH queries=%d reference_ms=%.3f actual_ms=%.3f checksum=%d/%d"),Points.Num(),ReferenceMs,ActualMs,ReferenceCount,ActualCount));
    Ground->Destroy();
    // Identical fixed emission/tick workload, suitable for before/after CPU comparisons.
    for(int Run=0;Run<3;++Run)
    {
        auto* FX=ACRPolishFX::Get(W);const double FXStart=FPlatformTime::Seconds();
        for(int Frame=0;Frame<1800;++Frame)
        {
            for(int N=0;N<4;++N){FX->Mark(FVector(100,N*30,0),FVector(125,N*30,0),FVector::UpVector,20,1,(Frame%2)!=0);ACRPolishFX::Trail(W,FVector(100,0,30),FVector::ZeroVector,ACRPolishFX::Dust);}
            FX->Tick(1.f/60);
        }
        AddInfo(FString::Printf(TEXT("FX_BENCH run=%d frames=1800 ms=%.3f particles=%d"),Run,(FPlatformTime::Seconds()-FXStart)*1000,FX->ParticleCount()));
        TestTrue(TEXT("Sustained FX stays within budget"),FX->ParticleCount()<=ACRPolishFX::Budget);FX->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
