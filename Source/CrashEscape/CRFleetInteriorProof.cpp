#include "CRGame.h"
#include "Misc/Paths.h"
#include "CRMovingFleetData.h"
#include "CRFleetPanelData.h"
#include "CRGameplayExperiments.h"
#include "CRVehicleUnderbody.h"
#include "CRPickups.h"
#include "CRTrackProp.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

void CRFleetInteriorProof(ACRController* Controller)
{
#if !UE_BUILD_SHIPPING
    struct FProof
    {
        int32 Index = 0, Captured = 0, PeakTriangles = 0, View = 0;
        bool Initialized = false, Pending = false, Finished = false;
        double Began = FPlatformTime::Seconds(), ReadyAt = 0.;
        FString Output, Shot, Records;
        TWeakObjectPtr<ACRVehicle> Car;
        TWeakObjectPtr<ACameraActor> Camera;
    };
    static FProof Proof;
    auto* World = Controller->GetWorld();
    auto* Driver = Cast<ACRDriver>(Controller->GetPawn());
    auto* State = World->GetGameState<ACRGameState>();
    if (Proof.Finished || !Driver || !State || Controller->bMenuMap || World->GetTimeSeconds() < 5.f) return;
    const bool AllWheelOff = FParse::Param(FCommandLine::Get(), TEXT("CRFleetAllWheelOffProof"));
    const int32 ViewsPerCar = AllWheelOff ? 4 : 1;
    const auto Finish = [&](bool Passed)
    {
        FFileHelper::SaveStringToFile(FString::Printf(
            TEXT("{\"passed\":%s,\"all_wheels_off\":%s,\"requires_visual_review\":true,\"expected_cars\":%d,\"captured_cars\":%d,\"views_per_car\":%d,\"expected_frames\":%d,\"captured_frames\":%d,\"peak_interior_triangles\":%d,\"cars\":[%s]}\n"),
            Passed ? TEXT("true") : TEXT("false"), AllWheelOff ? TEXT("true") : TEXT("false"),
            UE_ARRAY_COUNT(CRMovingFleet::ActiveModels), Proof.Captured / ViewsPerCar, ViewsPerCar,
            UE_ARRAY_COUNT(CRMovingFleet::ActiveModels) * ViewsPerCar, Proof.Captured, Proof.PeakTriangles, *Proof.Records), *(Proof.Output / TEXT("interior-proof.json")),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
        Proof.Finished = true;
        UE_LOG(LogTemp, Display, TEXT("CR_FLEET_INTERIOR_PROOF_%s cars=%d peak_triangles=%d"),
            Passed ? TEXT("OK") : TEXT("FAILED"), Proof.Captured, Proof.PeakTriangles);
        FPlatformMisc::RequestExitWithStatus(false, Passed ? 0 : 1);
    };
    if (FPlatformTime::Seconds() - Proof.Began > (AllWheelOff ? 420. : 180.)) { Finish(false); return; }
    if (!Proof.Initialized)
    {
        Proof.Output = AllWheelOff ? (FPaths::ProjectSavedDir() / TEXT("QA/AllWheelOffProof")) : (FPaths::ProjectSavedDir() / TEXT("QA/InteriorProof"));
        FParse::Value(FCommandLine::Get(), TEXT("CRInteriorProofOutput="), Proof.Output);
        IFileManager::Get().MakeDirectory(*Proof.Output, true);
        Controller->ConsoleCommand(TEXT("DisableAllScreenMessages"));
        State->EndTime = World->GetTimeSeconds() + 600.f;
        State->GameplayFeatures |= CRGameplay::PanelDamage;
        for (TActorIterator<ACRDriver> It(World); It; ++It)
        {
            if (It->Vehicle) It->ExitVehicle(false);
            It->SetActorTickEnabled(false); It->SetActorHiddenInGame(true); It->SetActorEnableCollision(false);
            It->SetActorLocation(FVector(-18000, -18000, 400));
        }
        for (TActorIterator<ACRVehicle> It(World); It; ++It) It->Destroy();
        for (TActorIterator<ACRPowerup> It(World); It; ++It) It->Destroy();
        for (TActorIterator<ACRTrackProp> It(World); It; ++It)
            if (It->GetActorLocation().Size2D() < 2000.f) It->Destroy();
        Proof.Camera = World->SpawnActor<ACameraActor>();
        Proof.Camera->GetCameraComponent()->SetFieldOfView(50.f);
        Proof.Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
        Proof.Initialized = true;
    }
    // Four low quarter views expose every empty arch without creating a new
    // actor between views. Screenshot coverage is separate from visual approval.
    const auto PositionView = [&]()
    {
        const auto& Model = CRMovingFleet::ActiveModels[Proof.Index];
        const FVector Focus = Proof.Car->GetActorLocation() + FVector(15, 0, 15);
        FVector Offset(Model.Extent.X * 1.15, FMath::Max(430., Model.Extent.Y * 4.8), Model.Extent.Z * .55);
        if (AllWheelOff)
        {
            const double Front = Proof.View < 2 ? 1. : -1.;
            const double Side = (Proof.View % 2) == 0 ? 1. : -1.;
            const double Scale = Proof.Car->GetActorScale3D().GetAbs().GetMax();
            Offset = FVector(Front * Model.Extent.X * 1.65, Side * FMath::Max(620., Model.Extent.Y * 5.4), Model.Extent.Z * .30) * Scale;
            Offset = Proof.Car->GetActorQuat().RotateVector(Offset);
        }
        const FVector Eye = Focus + Offset;
        Proof.Camera->SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
        Proof.Shot = Proof.Output / (AllWheelOff
            ? FString::Printf(TEXT("car-%02d-kind-%02d-view-%d.png"), Proof.Index, int32(Model.Kind), Proof.View)
            : FString::Printf(TEXT("car-%02d-kind-%02d.png"), Proof.Index, int32(Model.Kind)));
    };
    if (FScreenshotRequest::IsScreenshotRequested()) return;
    if (Proof.Pending)
    {
        if (IFileManager::Get().FileSize(*Proof.Shot) < 128) return;
        Proof.Pending = false; ++Proof.Captured; ++Proof.View;
        if (Proof.View == ViewsPerCar)
        {
            Proof.View = 0; ++Proof.Index;
            if (Proof.Car.IsValid()) Proof.Car->Destroy();
            Proof.Car.Reset();
            if (Proof.Index == UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)) { Finish(true); return; }
        }
        else
        {
            PositionView();
            Proof.ReadyAt = FPlatformTime::Seconds();
        }
    }
    if (!Proof.Car.IsValid())
    {
        const auto& Model = CRMovingFleet::ActiveModels[Proof.Index];
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Car = World->SpawnActor<ACRVehicle>(FVector(0, 0, 200), FRotator::ZeroRotator, Spawn);
        Car->Configure(Model.Kind); Car->ParkOnGround(); Car->SetDriveInput(0, 0);
        Car->Collision->SetSimulatePhysics(false); Car->SetActorEnableCollision(false); Car->SetActorTickEnabled(false);
        int32 Wheel = INDEX_NONE;
        for (int32 Part = 0; Part < Model.Count; ++Part)
            if (Model.Parts[Part].Type == 2 && Model.Parts[Part].Offset.Y > 0 &&
                (Wheel == INDEX_NONE || Model.Parts[Part].Offset.X > Model.Parts[Wheel].Offset.X)) Wheel = Part;
        uint32 MissingMask = 0; int32 MissingWheels = 0;
        for (int32 Part = 0; Part < Model.Count; ++Part)
            if (Model.Parts[Part].Type == 2 && (AllWheelOff || Part == Wheel)) { MissingMask |= 1u << Part; ++MissingWheels; }
        Car->DetachedMechanical |= MissingMask;
        Car->RefreshMechanicalParts();
        const auto* Panels = CRFleetPanels::Find(Model.Kind);
        if (!AllWheelOff && Panels && Panels->Parts[0].Path) { Car->PanelWear.Init(0, 11); Car->PanelWear[0] = 100; }
        if (!AllWheelOff) Car->RefreshFleetPanels(true);
        CRVehicleUnderbody::RefreshCritical(*Car);
        int32 Triangles = 0;
        for (const FName Tag : {CRVehicleUnderbody::Tag, CRVehicleUnderbody::InteriorTag, CRVehicleUnderbody::FrontBackingTag})
            if (auto* Mesh = Car->FindComponentByTag<UProceduralMeshComponent>(Tag))
                for (int32 Section = 0; Section < Mesh->GetNumSections(); ++Section)
                    if (const auto* Part = Mesh->GetProcMeshSection(Section); Part && Part->bSectionVisible)
                        Triangles += Part->ProcIndexBuffer.Num() / 3;
        Proof.PeakTriangles = FMath::Max(Proof.PeakTriangles, Triangles);
        if (!Proof.Records.IsEmpty()) Proof.Records += TEXT(",");
        Proof.Records += FString::Printf(TEXT("{\"kind\":%d,\"missing_wheel_part\":%d,\"missing_wheel_mask\":%u,\"missing_wheels\":%d,\"views\":%d,\"interior_triangles\":%d}"),
            int32(Model.Kind), Wheel, MissingMask, MissingWheels, ViewsPerCar, Triangles);
        Controller->SetViewTarget(Proof.Camera.Get());
        TInlineComponentArray<UStaticMeshComponent*> Components(Car);
        for (auto* Part : Components) Part->PrestreamTextures(3.f, true);
        if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
        Proof.Car = Car; Proof.ReadyAt = FPlatformTime::Seconds();
        PositionView();
        return;
    }
    if (FPlatformTime::Seconds() - Proof.ReadyAt < 1.25) return;
    Controller->SetViewTarget(Proof.Camera.Get());
    FScreenshotRequest::RequestScreenshot(Proof.Shot, false, false);
    Proof.Pending = true;
#endif
}
