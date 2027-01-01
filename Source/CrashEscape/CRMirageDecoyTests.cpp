#include "CRMirageDecoys.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "CRGame.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMirageDecoyTest, "CrashEscape.Gameplay.MirageDecoys",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCRMirageDecoyTest::RunTest(const FString&)
{
    auto* World = UWorld::CreateWorld(EWorldType::Game, false, FName(TEXT("CR_MirageDecoys")));
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    auto* State = World->SpawnActor<ACRGameState>();
    World->SetGameState(State);
    State->StartTime = -10.f;
    State->EndTime = 10000.f;
    World->BeginPlay();
    State->HandleBeginPlay();

    auto* Floor = World->SpawnActor<AActor>();
    auto* FloorShape = NewObject<UBoxComponent>(Floor);
    Floor->SetRootComponent(FloorShape);
    FloorShape->SetBoxExtent(FVector(10000., 10000., 25.));
    FloorShape->SetWorldLocation(FVector(0., 0., -25.));
    FloorShape->SetCollisionProfileName(TEXT("BlockAll"));
    FloorShape->SetMobility(EComponentMobility::Static);
    FloorShape->RegisterComponent();

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Car = World->SpawnActor<ACRVehicle>(FVector(0., 0., 100.), FRotator::ZeroRotator, Params);
    Car->Configure(ECRVehicleKind::MirageCar);
    Car->ParkOnGround();
    const FVector Start = Car->GetActorLocation();
    const float Health = Car->Health;
    const auto MainCollision = Car->Collision->GetCollisionEnabled();
    TestTrue(TEXT("A stationary Mirage launches its decoys"), CRMirageDecoys::Activate(Car));
    TestFalse(TEXT("A second activation cannot stack copies"), CRMirageDecoys::Activate(Car));
    TestEqual(TEXT("The original keeps its position at activation"), Car->GetActorLocation(), Start);
    TestEqual(TEXT("The original keeps its collision"), Car->Collision->GetCollisionEnabled(), MainCollision);
    TestEqual(TEXT("The original keeps its health"), Car->Health, Health);

    const auto Tick = [World](int32 Frames) {
        for (int32 Frame = 0; Frame < Frames; ++Frame)
        {
            ++GFrameCounter;
            World->Tick(LEVELTICK_All, 1.f / 60.f);
        }
    };
    Tick(36);

    TActorIterator<ACRMirageDecoys> EffectIt(World);
    if (TestTrue(TEXT("One effect actor exists"), static_cast<bool>(EffectIt)))
    {
        ACRMirageDecoys* Effect = *EffectIt;
        TestEqual(TEXT("Three routes are present"), Effect->DecoyCount(), 3);
        TestEqual(TEXT("Three copies are visible"), Effect->VisibleDecoyCount(), 3);
        ++EffectIt;
        TestFalse(TEXT("There are no additional effects"), static_cast<bool>(EffectIt));

        const FVector Left = Effect->DecoyLocation(0);
        const FVector Center = Effect->DecoyLocation(1);
        const FVector Right = Effect->DecoyLocation(2);
        TestTrue(TEXT("The copies diverge to the left, center and right"),
            Left.Y < -350. && Right.Y > 350. && Center.X > Left.X && Center.X > Right.X);
        TestTrue(TEXT("Every copy stays near the road"),
            FMath::Abs(Left.Z - Start.Z) < 25. && FMath::Abs(Center.Z - Start.Z) < 25.
            && FMath::Abs(Right.Z - Start.Z) < 25.);

        TInlineComponentArray<UStaticMeshComponent*> Copies(Effect);
        TestTrue(TEXT("The effect builds source meshes"), Copies.Num() >= 3);
        for (const UStaticMeshComponent* Mesh : Copies)
        {
            TestEqual(TEXT("A visual copy cannot collide"), Mesh->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
            TestFalse(TEXT("A visual copy cannot trigger overlaps"), Mesh->GetGenerateOverlapEvents());
        }

        FVector Lure;
        TestFalse(TEXT("Selector zero keeps the real target"), CRMirageDecoys::TryGetLurePosition(Car, 0, Lure));
        TestTrue(TEXT("A bot can pick the left copy"), CRMirageDecoys::TryGetLurePosition(Car, 1, Lure));
        TestEqual(TEXT("The bot uses the copy's current position"), Lure, Left);
    }

    Tick(100);
    TestFalse(TEXT("The copies expire"), static_cast<bool>(TActorIterator<ACRMirageDecoys>(World)));
    FVector Lure;
    TestFalse(TEXT("Bots ignore expired copies"), CRMirageDecoys::TryGetLurePosition(Car, 1, Lure));
    TestTrue(TEXT("The sphere can be activated again"), CRMirageDecoys::Activate(Car));
    World->EndPlay(EEndPlayReason::Quit);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
