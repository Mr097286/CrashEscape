#include "CRGame.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRObstacleTest,"CrashEscape.Physics.AuthoredObstacles",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRObstacleTest::RunTest(const FString&)
{
    auto* W=UWorld::CreateWorld(EWorldType::Game,false,FName(TEXT("CR_Obstacles")));GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(W);W->InitializeActorsForPlay(FURL());
    auto* S=W->SpawnActor<ACRGameState>();W->SetGameState(S);S->EndTime=10000;W->BeginPlay();S->HandleBeginPlay();
    auto* Floor=W->SpawnActor<AActor>();auto* B=NewObject<UBoxComponent>(Floor);Floor->SetRootComponent(B);B->SetBoxExtent(FVector(20000,20000,25));B->SetWorldLocation(FVector(0,0,-25));B->SetCollisionProfileName(TEXT("BlockAll"));B->SetCollisionObjectType(ECC_WorldStatic);B->SetMobility(EComponentMobility::Static);B->RegisterComponent();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int32 Prop=0;Prop<2;++Prop)
    {
        auto* A=W->SpawnActor<AStaticMeshActor>();auto* Mesh=A->GetStaticMeshComponent();Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,Prop?TEXT("/Game/Environment/Toy/Meshes/SM_T01_Oak.SM_T01_Oak"):TEXT("/Game/Environment/Toy/Meshes/SM_P06_Garage.SM_P06_Garage")));
        if(!TestNotNull(TEXT("Authored obstacle asset exists"),Mesh->GetStaticMesh().Get()))continue;
        Mesh->GetStaticMesh()->GetRenderData();Mesh->SetCollisionProfileName(TEXT("BlockAll"));Mesh->SetCollisionObjectType(ECC_WorldStatic);Mesh->RecreatePhysicsState();
        for(int32 Kind=0;Kind<8;++Kind)for(int32 Side=0;Side<(Prop?1:4);++Side)
        {
            const FVector Out=FRotator(0,Side*90,0).Vector(),Start=Out*1700+FVector(0,0,90);
            auto* Car=W->SpawnActor<ACRVehicle>(Start,(-Out).Rotation(),P);Car->Configure(ECRVehicleKind(Kind));Car->ParkOnGround();
            auto* D=W->SpawnActor<ACRDriver>(Start+FVector(0,0,230),(-Out).Rotation(),P);auto* AI=W->SpawnActor<AAIController>();AI->Possess(D);D->Enter(Car);
            float MaxZ=0;for(int32 F=0;F<300;++F){Car->SetDriveInput(F<180?.65f:0.f,0);++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);MaxZ=FMath::Max(MaxZ,float(Car->GetActorLocation().Z));}
            const float Distance=FVector::DotProduct(Car->GetActorLocation(),Out);
            AddInfo(FString::Printf(TEXT("OBSTACLE prop=%d kind=%d side=%d distance=%.0f maxZ=%.0f finalZ=%.0f hp=%.1f impacts=%d"),Prop,Kind,Side,Distance,MaxZ,Car->GetActorLocation().Z,Car->Health,Car->ImpactCount));
            TestTrue(TEXT("Authored collision blocks passage through solid wall or trunk"),Distance>-300);
            TestTrue(TEXT("A vertical wall cannot teleport or lift car onto roof"),MaxZ<280);
            TestTrue(TEXT("Sustained contact does not instantly destroy vehicle"),Car->Health>Car->MaxHealth()*.75f);
            D->ExitVehicle(false);TestNull(TEXT("Safe exit remains possible at obstacle"),D->Vehicle.Get());
            for(int32 F=0;F<120;++F){++GFrameCounter;W->Tick(LEVELTICK_All,1.f/60);}
            TestTrue(TEXT("Released car rests on ground near obstacle"),Car->GetActorLocation().Z<150);
            Car->Destroy();D->Destroy();AI->Destroy();
        }
        A->Destroy();
    }
    W->EndPlay(EEndPlayReason::Quit);GEngine->DestroyWorldContext(W);W->DestroyWorld(false);return true;
}
#endif
