#include "CRGame.h"
#include "CRBowl.h"
#include "CRConceptBowl.h"
#include "CRConceptRoute.h"
#include "CRMovingFleetData.h"
#include "CRPickups.h"
#include "CRTrackProp.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

void CRWorldShowcase(ACRController* Controller)
{
#if !UE_BUILD_SHIPPING
    constexpr int32 FramesPerSecond = 24;
    constexpr int32 TotalFrames = 52 * FramesPerSecond;
    static int32 Frame = 0;
    static int32 Warmup = 2 * FramesPerSecond;
    static bool Initialized = false;
    static bool Finished = false;
    static FString Output;
    static TWeakObjectPtr<ACameraActor> Camera;
    static TWeakObjectPtr<ACRVehicle> Hero;
    static TArray<TWeakObjectPtr<ACRConceptRoute>> Routes;
    auto* World = Controller->GetWorld();
    auto* Driver = Cast<ACRDriver>(Controller->GetPawn());
    auto* State = World->GetGameState<ACRGameState>();
    if (Finished || !Driver || !State || Controller->bMenuMap || World->GetTimeSeconds() < 5.f) return;

    if (!Initialized)
    {
        Output = FPaths::ProjectSavedDir() / TEXT("QA/StylizedLighting/WorldShowcase");
        FParse::Value(FCommandLine::Get(), TEXT("CRShowcaseOutput="), Output);
        IFileManager::Get().MakeDirectory(*Output, true);
        FApp::SetUseFixedTimeStep(true);
        FApp::SetFixedDeltaTime(1. / FramesPerSecond);
        GEngine->bUseFixedFrameRate = true;
        GEngine->FixedFrameRate = FramesPerSecond;
        Controller->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));
        Controller->ConsoleCommand(TEXT("r.ScreenPercentage 100"));
        State->EndTime = World->GetTimeSeconds() + 600.f;

        for (TActorIterator<ACRDriver> It(World); It; ++It)
        {
            if (It->Vehicle) It->ExitVehicle(false);
            It->SetActorTickEnabled(false);
            It->SetActorHiddenInGame(true);
            It->SetActorEnableCollision(false);
            It->SetActorLocation(FVector(-18000, -18000, 400));
        }
        for (TActorIterator<ACRVehicle> It(World); It; ++It) It->Destroy();
        for (TActorIterator<ACRPowerup> It(World); It; ++It) It->Destroy();
        for (TActorIterator<ACRTrackProp> It(World); It; ++It)
        {
            const FVector Position = It->GetActorLocation();
            if (FMath::Abs(Position.X) < 3800 && FMath::Abs(Position.Y) < 2500) It->Destroy();
        }

        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(CRMovingFleet::ActiveModels); ++Index)
        {
            constexpr int32 Columns = 7;
            const int32 Row = Index / Columns;
            const int32 RowCount = FMath::Min(Columns, int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)) - Row * Columns);
            const FVector Position((Index % Columns - (RowCount - 1) * .5f) * 870.f, (Row - 1) * 1400.f, 180.f);
            auto* Car = World->SpawnActor<ACRVehicle>(Position, FRotator(0, -90, 0), Spawn);
            Car->Configure(CRMovingFleet::ActiveModels[Index].Kind);
            Car->ParkOnGround();
            Car->SetDriveInput(0, 0);
            Car->Collision->SetSimulatePhysics(false);
            Car->SetActorEnableCollision(false);
            Car->SetActorTickEnabled(false);
            for (const auto& Part : Car->MechanicalParts)
                if (Part) Part->PrestreamTextures(4.f, true);
            if (Car->Kind == ECRVehicleKind::MirageCar) Hero = Car;
        }
        for (TActorIterator<ACRConceptRoute> It(World); It; ++It)
            if (It->Points.Num() > 1 && It->RouteLength() > 1000.f) Routes.Add(*It);
        Routes.Sort([](const auto& A, const auto& B) { return A->Zone < B->Zone; });

        Camera = World->SpawnActor<ACameraActor>();
        Camera->GetCameraComponent()->SetFieldOfView(55.f);
        Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
        if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
        Initialized = true;
        UE_LOG(LogTemp, Display, TEXT("CR_WORLD_SHOWCASE_BEGIN cars=%d routes=%d fps=%d"),
            UE_ARRAY_COUNT(CRMovingFleet::ActiveModels), Routes.Num(), FramesPerSecond);
    }

    const float Time = float(Frame) / FramesPerSecond;
    FVector Focus, Eye;
    float FieldOfView = 55.f;
    if (Time < 8.f)
    {
        const float Progress = Time / 8.f;
        Focus = FVector(0, 0, 110);
        Eye = FMath::Lerp(FVector(4800, -6500, 3500), FVector(3000, -6200, 3100), Progress);
        FieldOfView = 57.f;
    }
    else if (Time < 15.f && Hero.IsValid())
    {
        const float Angle = FMath::Lerp(-.72f, -.15f, (Time - 8.f) / 7.f);
        Focus = Hero->GetActorLocation() + FVector(0, 0, 10);
        Eye = Focus + FVector(FMath::Cos(Angle) * 1250.f, FMath::Sin(Angle) * 1250.f, 400);
        FieldOfView = 44.f;
    }
    else if (Time < 23.f)
    {
        const float Progress = (Time - 15.f) / 8.f;
        Focus = FMath::Lerp(FVector(7000, -6900, 280), FVector(5400, -7700, 330), Progress);
        Eye = Focus + FVector(4000, -3500, 3500);
    }
    else if (Time < 44.f && !Routes.IsEmpty())
    {
        const int32 Shot = FMath::Min(2, int32((Time - 23.f) / 7.f));
        const int32 RouteIndex = FMath::RoundToInt((Routes.Num() - 1) * (Shot / 2.f));
        auto* Route = Routes[RouteIndex].Get();
        const float Progress = FMath::Fmod(Time - 23.f, 7.f) / 7.f;
        const float StartFraction = Routes.Num() == 1 ? .06f + Shot * .30f : .27f;
        const float EndFraction = Routes.Num() == 1 ? StartFraction + .24f : .68f;
        const float Distance = Route->RouteLength() * FMath::Lerp(StartFraction, EndFraction, Progress);
        Focus = Route->RoutePoint(Distance) + FVector(0, 0, 90);
        const FVector Forward = Route->RouteDirection(Distance).GetSafeNormal2D();
        const FVector Right(-Forward.Y, Forward.X, 0);
        Eye = Focus - Forward * 2100.f + Right * 1600.f + FVector(0, 0, 1150);
    }
    else
    {
        const float Progress = FMath::Clamp((Time - 44.f) / 8.f, 0.f, 1.f);
        const float Angle = FMath::Lerp(-.75f, -.48f, Progress);
        Focus = FVector(0, 0, 220);
        Eye = FVector(FMath::Cos(Angle) * 13500.f, FMath::Sin(Angle) * 13500.f, 7300);
        FieldOfView = 62.f;
    }
    Camera->GetCameraComponent()->SetFieldOfView(FieldOfView);
    Camera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
    Controller->SetViewTarget(Camera.Get());

    if (Warmup > 0)
    {
        --Warmup;
        return;
    }
    if (Frame < TotalFrames)
    {
        FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("frame-%06d.png"), Frame), false, false);
        ++Frame;
        return;
    }
    Finished = true;
    FFileHelper::SaveStringToFile(FString::Printf(
        TEXT("{\"fps\":%d,\"frames\":%d,\"duration_seconds\":52,\"cars\":%d,\"routes\":%d,\"complete\":true}\n"),
        FramesPerSecond, Frame, UE_ARRAY_COUNT(CRMovingFleet::ActiveModels), Routes.Num()), *(Output / TEXT("recording.json")));
    UE_LOG(LogTemp, Display, TEXT("CR_WORLD_SHOWCASE_OK frames=%d cars=%d"), Frame, UE_ARRAY_COUNT(CRMovingFleet::ActiveModels));
    FPlatformMisc::RequestExitWithStatus(false, 0);
#endif
}
