#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "CRBowl.h"
#include "ProceduralMeshComponent.h"
#include "Engine/Engine.h"
#include "AIController.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRollingTerrainTest,"CrashEscape.Gameplay.RollingTerrain",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRollingTerrainTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_RollingTerrain")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();auto* Bowl=W->SpawnActor<ACRBowl>();
    auto Tick=[&](int N){for(int i=0;i<N;++i){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}};Tick(2);
    int Missing=0,Count=0;float MinZ=FLT_MAX,MaxZ=-FLT_MAX,MaxSlope=0,MaxError=0;
    for(float X=-5300;X<=5300;X+=125)for(float Y=-3300;Y<=3300;Y+=125)
    {
        FVector P(X,Y,0);FHitResult H;++Count;
        if(!W->LineTraceSingleByChannel(H,P+FVector(0,0,1000),P-FVector(0,0,500),ECC_Visibility)){++Missing;continue;}
        MaxError=FMath::Max(MaxError,float(FMath::Abs(H.ImpactPoint.Z-ACRBowl::HeightAt(P))));MinZ=FMath::Min(MinZ,float(H.ImpactPoint.Z));MaxZ=FMath::Max(MaxZ,float(H.ImpactPoint.Z));MaxSlope=FMath::Max(MaxSlope,FMath::RadiansToDegrees(FMath::Acos(float(H.ImpactNormal.Z))));
    }
    AddInfo(FString::Printf(TEXT("Terrain samples=%d missing=%d height=%.1f..%.1fcm slope=%.2fdeg mesh_error=%.2fcm"),Count,Missing,MinZ,MaxZ,MaxSlope,MaxError));
    TestEqual(TEXT("Continuous solid terrain"),Missing,0);TestTrue(TEXT("Collision follows visible terrain within five centimetres"),MaxError<5);TestTrue(TEXT("Hills near three metres and lowlands below minus one metre"),MaxZ>275&&MinZ<-120);TestTrue(TEXT("Driveable slopes below 29 degrees"),MaxSlope<29);
    TestEqual(TEXT("Eight basins instead of three"),ACRBowl::PuddleCount(),8);TestFalse(TEXT("Water does not create an invisible collider"),Bowl->Surface->GetProcMeshSection(4)->bEnableCollision);
    float ShoreError=0;const auto* Water=Bowl->Surface->GetProcMeshSection(4);
    for(int i=0;i<Water->ProcVertexBuffer.Num();++i)if(i%129!=0){const FVector P=Water->ProcVertexBuffer[i].Position;FHitResult H;if(W->LineTraceSingleByChannel(H,P+FVector(0,0,20),P-FVector(0,0,20),ECC_Visibility))ShoreError=FMath::Max(ShoreError,float(FMath::Abs(P.Z-H.ImpactPoint.Z)));else ShoreError=100;}
    AddInfo(FString::Printf(TEXT("Water shoreline error %.3fcm"),ShoreError));TestTrue(TEXT("All eight water outlines meet the ground"),ShoreError<1);
    for(int i=0;i<ACRBowl::PuddleCount();++i)
    {
        const FVector P=ACRBowl::PuddleCentre(i);FHitResult H;W->LineTraceSingleByChannel(H,P+FVector(0,0,80),P-FVector(0,0,200),ECC_Visibility);
        TestTrue(TEXT("Each pond sits above its physical bottom"),P.Z-H.ImpactPoint.Z>25&&P.Z-H.ImpactPoint.Z<60);
        TestTrue(TEXT("Water detection follows the basin elevation"),ACRBowl::IsWaterAt(P));TestFalse(TEXT("Air above pond is dry"),ACRBowl::IsWaterAt(P+FVector(0,0,200)));
    }
    // Separate straight runs test real suspension across two crests and two flooded depressions.
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(const auto& Model:CRMovingFleet::ActiveModels)for(int Route=0;Route<3;++Route)
    {
        const auto Kind=Model.Kind;
        const float Y=Route==0?300:Route==1?-1700:1450;FVector Start(-5200,Y,0);Start.Z=ACRBowl::HeightAt(Start)+100;
        auto* Car=W->SpawnActor<ACRVehicle>(Start,FRotator::ZeroRotator,Spawn);Car->Configure(Kind);Car->ParkOnGround();auto* D=W->SpawnActor<ACRDriver>(Start+FVector(0,-300,60),FRotator::ZeroRotator,Spawn);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);TestTrue(TEXT("Enter car on rolling terrain"),D->Enter(Car));
        int Frames=0,Grounded=0;float MinUp=1,MaxGap=0;
        while(Car->GetActorLocation().X<5100&&Frames++<2200)
        {
            Car->DriveToward(FVector(5700,Y,0)-Car->GetActorLocation());Car->SetDriveInput(Car->GetVelocity().Size2D()>1300?-.25f:.65f,Car->SteeringInput);Tick(1);
            const FVector P=Car->GetActorLocation();Grounded+=Car->GroundedWheels>=2;MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));MaxGap=FMath::Max(MaxGap,float(P.Z-ACRBowl::HeightAt(P)));
        }
        AddInfo(FString::Printf(TEXT("Terrain drive kind=%d route=%d frames=%d x=%.0f up=%.2f gap=%.0f grounded=%d health=%.1f/%.1f"),int(Kind),Route,Frames,Car->GetActorLocation().X,MinUp,MaxGap,Grounded,Car->Health,Car->MaxHealth()));
        TestTrue(TEXT("Car crosses hills and valleys"),Car->GetActorLocation().X>=5100);TestTrue(TEXT("No spontaneous rollovers or moon launches"),MinUp>.65f&&MaxGap<210);TestTrue(TEXT("Most of traverse stays in contact"),Grounded>Frames*.75f);TestTrue(TEXT("Terrain does not break the car"),Car->Health>Car->MaxHealth()*.96f);
        D->Destroy();Car->Destroy();AI->Destroy();Tick(2);
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
