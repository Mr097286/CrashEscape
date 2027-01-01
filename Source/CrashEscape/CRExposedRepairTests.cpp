#include "CRBowl.h"
#include "CRConceptBowl.h"
#include "CRPickups.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRExposedRepairTest,"CrashEscape.Gameplay.ExposedRepairOrb",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)

bool FCRExposedRepairTest::RunTest(const FString&)
{
    const FName ExposedTag(TEXT("CR_ExposedRepair"));
    int32 ExposedSeed=INDEX_NONE;
    for(int32 Seed=0;Seed<256;++Seed)
    {
        FMath::RandInit(Seed);
        if(FMath::RandRange(0,3)==0){ExposedSeed=Seed;break;}
    }
    if(!TestTrue(TEXT("A deterministic respawn seed selects the exposed search"),ExposedSeed!=INDEX_NONE))return false;

    for(bool Concept:{false,true})
    {
        const TCHAR* Arena=Concept?TEXT("ExposedRepair_CrashBowlConcept"):TEXT("ExposedRepair_CrashBowl");
        auto* Package=CreatePackage(Concept?TEXT("/Temp/ExposedRepair_CrashBowlConcept"):TEXT("/Temp/ExposedRepair_CrashBowl"));
        auto* World=UWorld::CreateWorld(EWorldType::Game,false,FName(Arena),Package);
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
        World->InitializeActorsForPlay(FURL());
        auto* State=World->SpawnActor<ACRGameState>();
        World->SetGameState(State);
        State->StartTime=-10;
        State->EndTime=1000;
        World->BeginPlay();
        State->HandleBeginPlay();
        auto* Bowl=World->SpawnActor<ACRBowl>();
        TestTrue(TEXT("Fixture uses the intended arena geometry"),CRConceptBowl::IsActive(World)==Concept);

        const FVector Old(-11000,0,110);
        auto* First=World->SpawnActor<ACRPowerup>(Old,FRotator::ZeroRotator);
        auto* Second=World->SpawnActor<ACRPowerup>(-Old,FRotator::ZeroRotator);
        First->Kind=Second->Kind=ECRPickupKind::Repair;
        auto Relocate=[&](ACRPowerup* Orb)
        {
            FMath::RandInit(ExposedSeed);
            return Orb->Relocate();
        };

        auto* Ceiling=World->SpawnActor<AActor>();
        auto* Plate=NewObject<UBoxComponent>(Ceiling);
        Ceiling->SetRootComponent(Plate);
        Plate->SetBoxExtent(FVector(5100,3800,20));
        Plate->SetCollisionProfileName(TEXT("BlockAll"));
        Plate->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Plate->RegisterComponent();
        Ceiling->SetActorLocation(FVector(0,0,760));
        TestTrue(TEXT("A covered centre falls back to an ordinary repair position"),
            Relocate(First)&&!First->ActorHasTag(ExposedTag));
        Ceiling->SetActorEnableCollision(false);
        Ceiling->Destroy();
        First->SetActorLocation(Old);

        if(TestTrue(TEXT("A free floor offers an exposed repair position"),Relocate(First)&&First->ActorHasTag(ExposedTag)))
        {
            const FVector Position=First->GetActorLocation();
            TestEqual(TEXT("Exposed sphere stays in the floor region"),First->SpawnZone,0);
            TestTrue(TEXT("The sphere moved away from the previous location"),FVector::Dist2D(Old,Position)>=1800);
            FHitResult Floor;
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(ExposedRepairTest),false,First);
            const bool Ground=Bowl->TraceSurface(Floor,Position,Position-FVector(0,0,240),Query);
            TestTrue(TEXT("Sphere hovers 110cm above real arena floor"),
                Ground&&FMath::IsNearlyEqual(Position.Z-Floor.ImpactPoint.Z,110.,1.));
            TestTrue(TEXT("Exposed position stays dry"),Ground&&(Concept||!ACRBowl::IsWaterAt(Floor.ImpactPoint)));

            TestTrue(TEXT("A second repair cannot become exposed while the first is available"),
                Relocate(Second)&&!Second->ActorHasTag(ExposedTag));
            First->ReadyAt=World->GetTimeSeconds()+18;
            First->bRelocateOnReady=true;
            TestTrue(TEXT("A cooling-down repair frees the exposed position role"),
                Relocate(Second)&&Second->ActorHasTag(ExposedTag));
            TestTrue(TEXT("Both pickups retain the standard repair-to-repair spacing"),
                FVector::Dist2D(First->GetActorLocation(),Second->GetActorLocation())>=2399);
            State->bOvertime=true;
            TestTrue(TEXT("Overtime prevents a new exposed repair and keeps the sphere unavailable"),
                Relocate(Second)&&!Second->ActorHasTag(ExposedTag)&&!Second->Available());
        }

        World->EndPlay(EEndPlayReason::Quit);
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
    }
    return true;
}
#endif
