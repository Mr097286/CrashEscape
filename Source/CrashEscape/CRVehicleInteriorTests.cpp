#include "CRGame.h"
#include "CRVehicleUnderbody.h"
#include "CRMovingFleetData.h"
#include "CRFleetPanelData.h"
#include "CRDentZones.h"
#include "CRGameplayExperiments.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "ProceduralMeshComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace
{
struct FInteriorTestWorld
{
    UWorld* World;
    FActorSpawnParameters Spawn;
    FInteriorTestWorld()
    {
        World = UWorld::CreateWorld(EWorldType::Game, false);
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
        World->InitializeActorsForPlay(FURL());
        auto* State = World->SpawnActor<ACRGameState>();
        World->SetGameState(State); State->StartTime = -10; State->EndTime = 10000;
        State->GameplayFeatures |= CRGameplay::PanelDamage;
        World->BeginPlay(); State->HandleBeginPlay();
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    }
    ~FInteriorTestWorld()
    {
        World->EndPlay(EEndPlayReason::Quit);
        GEngine->DestroyWorldContext(World); World->DestroyWorld(false);
    }
};

bool BlocksSegment(const FProcMeshSection* Section, const FVector& A, const FVector& B)
{
    if (!Section || !Section->bSectionVisible) return false;
    for (int32 Index = 0; Index + 2 < Section->ProcIndexBuffer.Num(); Index += 3)
    {
        FVector Hit, Normal;
        if (FMath::SegmentTriangleIntersection(A, B,
            Section->ProcVertexBuffer[Section->ProcIndexBuffer[Index]].Position,
            Section->ProcVertexBuffer[Section->ProcIndexBuffer[Index + 1]].Position,
            Section->ProcVertexBuffer[Section->ProcIndexBuffer[Index + 2]].Position, Hit, Normal)) return true;
    }
    return false;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetInteriors, "CrashEscape.Damage.FleetInteriorCoverage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCRFleetInteriors::RunTest(const FString&)
{
    FInteriorTestWorld F;
    int32 Cars = 0, WheelWells = 0, PanelBackings = 0;
    for (const auto& Model : CRMovingFleet::ActiveModels)
    {
        auto* Car = F.World->SpawnActor<ACRVehicle>(FVector(0, 0, 250), FRotator::ZeroRotator, F.Spawn);
        Car->Configure(Model.Kind);
        Car->Health = Car->MaxHealth();
        const UStaticMesh* BodyAsset = Car->MechanicalParts[0]->GetStaticMesh();
        const FVector CollisionSize = Car->Collision->GetUnscaledBoxExtent();
        CRVehicleUnderbody::RefreshCritical(*Car);
        auto* Interior = Car->FindComponentByTag<UProceduralMeshComponent>(CRVehicleUnderbody::InteriorTag);
        TestTrue(TEXT("Undamaged exterior has no visible replacement interior"), !Interior || !Interior->IsVisible());
        int32 FirstWheel = INDEX_NONE;
        for (int32 Part = 0; Part < Model.Count; ++Part) if (Model.Parts[Part].Type == 2) { FirstWheel = Part; break; }
        if (FirstWheel != INDEX_NONE)
        {
            Car->DetachedMechanical |= 1u << FirstWheel;
            Car->RefreshMechanicalParts();
            CRVehicleUnderbody::RefreshCritical(*Car);
            Interior = Car->FindComponentByTag<UProceduralMeshComponent>(CRVehicleUnderbody::InteriorTag);
            if (TestNotNull(TEXT("Wheel loss reveals a cached opaque interior"), Interior))
            {
                TestTrue(TEXT("Interior never adds gameplay collision"), Interior->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
                if (Model.Kind != ECRVehicleKind::Klin)
                {
                    const auto* Well = Interior->GetProcMeshSection(CRVehicleUnderbody::WheelSection);
                    const FVector BodyPoint = Model.Parts[FirstWheel].Offset + FVector(0, 0, Model.Parts[FirstWheel].Radius * .4);
                    const FVector Point = Interior->GetComponentTransform().InverseTransformPosition(
                        Car->VisualRoot->GetComponentTransform().TransformPosition(BodyPoint));
                    TestTrue(TEXT("A missing wheel cannot reveal scenery through its opposite wheel well"),
                        BlocksSegment(Well, Point + FVector(0, Model.Extent.Y * 3., 0), Point - FVector(0, Model.Extent.Y * 3., 0)));
                    TestTrue(TEXT("Wheel-well material remains opaque"), Interior->GetMaterial(CRVehicleUnderbody::WheelSection) &&
                        Interior->GetMaterial(CRVehicleUnderbody::WheelSection)->GetBlendMode() == BLEND_Opaque);
                    if (Model.Kind == ECRVehicleKind::Armored)
                    {
                        for (int32 Slot = 0; Slot < Interior->GetNumSections(); ++Slot)
                        {
                            const auto* Part = Interior->GetProcMeshSection(Slot);
                            if (Slot != CRVehicleUnderbody::WheelSection && Part)
                                TestFalse(TEXT("Removing an Armored front wheel leaves the other wheel and body panels covered"), Part->bSectionVisible);
                        }
                        const auto& Wheel = Model.Parts[FirstWheel];
                        const FTransform& Frame = Interior->GetComponentTransform();
                        const FVector Hub = Frame.InverseTransformPosition(Car->WheelJoints[0]->GetComponentLocation());
                        TestTrue(TEXT("The missing wheel exposes its original hub, suspension links and brake"),
                            Car->WheelJoints[0]->IsVisible() && Car->WheelJoints[1]->IsVisible() &&
                            Car->WheelJoints[2]->IsVisible() && Car->WheelBrakes[0]->IsVisible());
                        constexpr double Side = 1.;
                        TestFalse(TEXT("Armored liner sits behind the exposed hub"),
                            BlocksSegment(Well, Hub + FVector(0, Side * Model.Extent.Y, 0), Hub));
                        for (double Offset : {-1., 1.})
                        {
                            const FVector Sample = Frame.InverseTransformPosition(Car->VisualRoot->GetComponentTransform().TransformPosition(
                                Wheel.Offset + FVector(Offset * Wheel.Radius * .28, -Wheel.Radius * .8, Wheel.Radius * .35)));
                            TestTrue(TEXT("Armored liner blocks an oblique view across the wheel well"),
                                BlocksSegment(Well, Sample + FVector(27. * Offset, Model.Extent.Y, 23.),
                                    Sample - FVector(27. * Offset, Model.Extent.Y, 23.)));
                        }
                    }
                    ++WheelWells;
                }
                const auto* Section = Interior->GetProcMeshSection(CRVehicleUnderbody::WheelSection);
                const void* Buffer = Section ? Section->ProcVertexBuffer.GetData() : nullptr;
                int32 Triangles = 0;
                for (int32 Index = 0; Index < Interior->GetNumSections(); ++Index)
                {
                    const auto* Part = Interior->GetProcMeshSection(Index);
                    if (!Part) continue;
                    Triangles += Part->ProcIndexBuffer.Num() / 3;
                    for (const auto& Vertex : Part->ProcVertexBuffer)
                        if (Vertex.Position.ContainsNaN()) { AddError(TEXT("Non-finite interior vertex")); break; }
                }
                TestTrue(TEXT("Complete damage interior stays below two thousand triangles"), Triangles < 2000);
                for (int32 Refresh = 0; Refresh < 100; ++Refresh) CRVehicleUnderbody::RefreshCritical(*Car);
                TestTrue(TEXT("Repeated damage refresh reuses its component"),
                    Interior == Car->FindComponentByTag<UProceduralMeshComponent>(CRVehicleUnderbody::InteriorTag));
                Section = Interior->GetProcMeshSection(CRVehicleUnderbody::WheelSection);
                TestTrue(TEXT("Repeated refresh does not rebuild vertex buffers"), !Section || Buffer == Section->ProcVertexBuffer.GetData());
            }
            auto* Floor = Car->FindComponentByTag<UProceduralMeshComponent>(CRVehicleUnderbody::Tag);
            if (Model.Kind == ECRVehicleKind::Klin)
                TestTrue(TEXT("The live open-wheel racer retains its original thin chassis"), !Floor || !Floor->IsVisible());
            else TestTrue(TEXT("The lower chassis is also closed before the car becomes critical"), Floor && Floor->IsVisible());
            Car->DetachedMechanical = 0; Car->RefreshMechanicalParts(); CRVehicleUnderbody::RefreshCritical(*Car);
            TestTrue(TEXT("Repair returns to authored appearance"), !Interior || !Interior->IsVisible());
        }
        const auto* Panels = CRFleetPanels::Find(Model.Kind);
        if (Panels && Panels->Parts[3].Path && Model.Kind != ECRVehicleKind::Klin)
        {
            Car->PanelWear.Init(0, 11); Car->PanelWear[3] = 100;
            Car->RefreshFleetPanels(true); CRVehicleUnderbody::RefreshCritical(*Car);
            Interior = Car->FindComponentByTag<UProceduralMeshComponent>(CRVehicleUnderbody::InteriorTag);
            const auto* Well = Interior ? Interior->GetProcMeshSection(CRVehicleUnderbody::WheelSection) : nullptr;
            TestTrue(TEXT("A detached fender reveals its wheel well while the wheel stays attached"),
                Well && Well->bSectionVisible && !Car->IsMechanicalWheelMissing(0));
            Car->PanelWear.Init(0, 11); Car->RefreshFleetPanels(true); CRVehicleUnderbody::RefreshCritical(*Car);
        }
        if (Panels && Panels->Parts[0].Path && Model.Kind != ECRVehicleKind::Muscle)
        {
            Car->PanelWear.Init(0, 11); Car->PanelWear[0] = 100;
            Car->RefreshFleetPanels(true); CRVehicleUnderbody::RefreshCritical(*Car);
            Interior = Car->FindComponentByTag<UProceduralMeshComponent>(CRVehicleUnderbody::InteriorTag);
            const auto* Section = Interior ? Interior->GetProcMeshSection(0) : nullptr;
            const FVector Center = Panels->Parts[0].Box.GetCenter();
            const FVector Point = Interior ? Interior->GetComponentTransform().InverseTransformPosition(
                Car->VisualRoot->GetComponentTransform().TransformPosition(Center)) : Center;
            TestTrue(TEXT("A detached bumper reveals a recessed closed front instead of scenery"),
                BlocksSegment(Section, Point + FVector(Model.Extent.X, 0, 0), Point - FVector(Model.Extent.X, 0, 0)));
            ++PanelBackings;
        }
        TestTrue(TEXT("Repair geometry preserves original outer body asset"), BodyAsset == Car->MechanicalParts[0]->GetStaticMesh());
        TestTrue(TEXT("Repair geometry leaves collision dimensions unchanged"), CollisionSize.Equals(Car->Collision->GetUnscaledBoxExtent(), .001));
        Car->Destroy(); ++Cars;
    }
    AddInfo(FString::Printf(TEXT("FLEET_INTERIORS cars=%d closed_wheel_wells=%d recessed_fronts=%d"), Cars, WheelWells, PanelBackings));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCREngineCompartment, "CrashEscape.Damage.EngineCompartment",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCREngineCompartment::RunTest(const FString&)
{
    FInteriorTestWorld F;
    const FName BayTag(TEXT("CR_EngineCompartment"));
    int32 Cars = 0, SeparateHoods = 0, MaxTriangles = 0;
    for (const auto& Model : CRMovingFleet::ActiveModels)
    {
        const FString Label = FString::Printf(TEXT("kind=%d "), int32(Model.Kind));
        // The layout is in vehicle space, while each procedural mesh uses its parent's local space.
        auto* Car = F.World->SpawnActor<ACRVehicle>(FVector(173, -310, 285), FRotator(0, 37, 0), F.Spawn);
        if (!TestNotNull(Label + TEXT("test vehicle"), Car)) continue;
        Car->Configure(Model.Kind);
        Car->Health = Car->MaxHealth();
        if (!TestTrue(Label + TEXT("body available"), Car->HasMechanicalModel() &&
            Car->MechanicalParts[0] && Car->MechanicalParts[0]->GetStaticMesh()))
        {
            Car->Destroy();
            continue;
        }
        const auto Zones = CRDentZones::ForVehicle(*Car, *Car->MechanicalParts[0]);
        const FVector CollisionSize = Car->Collision->GetUnscaledBoxExtent();
        const auto FindBay = [&]() { return Car->FindComponentByTag<UProceduralMeshComponent>(BayTag); };
        const auto Hidden = [&]() { const auto* Bay = FindBay(); return !Bay || !Bay->IsVisible(); };
        CRVehicleUnderbody::RefreshCritical(*Car);
        TestTrue(Label + TEXT("undamaged body hides the compartment"), Hidden());

        const auto CheckBay = [&](const FString& Stage)
        {
            auto* Bay = FindBay();
            const FString Prefix = Label + Stage + TEXT(" ");
            if (!TestTrue(Prefix + TEXT("registered visible compartment"),
                Bay && Bay->IsRegistered() && Bay->IsVisible())) return;
            TestTrue(Prefix + TEXT("cosmetic mesh has no gameplay collision"),
                Bay->GetCollisionEnabled() == ECollisionEnabled::NoCollision && !Bay->GetGenerateOverlapEvents());
            TestTrue(Prefix + TEXT("unchanged chassis dimensions"),
                CollisionSize.Equals(Car->Collision->GetUnscaledBoxExtent(), .001));
            int32 VisibleSections = 0, Triangles = 0;
            TArray<const void*> Buffers;
            TArray<int32> Visible;
            for (int32 Index = 0; Index < Bay->GetNumSections(); ++Index)
            {
                const auto* Part = Bay->GetProcMeshSection(Index);
                if (!Part) continue;
                Triangles += Part->ProcIndexBuffer.Num() / 3;
                TestFalse(Prefix + TEXT("no section collision"), Part->bEnableCollision);
                if (!Part->bSectionVisible || Part->ProcIndexBuffer.IsEmpty()) continue;
                const auto* Material = Bay->GetMaterial(Index);
                TestTrue(Prefix + TEXT("opaque material"), Material && Material->GetBlendMode() == BLEND_Opaque);
                bool Valid = Part->ProcIndexBuffer.Num() % 3 == 0;
                for (uint32 VertexIndex : Part->ProcIndexBuffer)
                    if (VertexIndex >= uint32(Part->ProcVertexBuffer.Num())) { Valid = false; break; }
                for (const auto& Vertex : Part->ProcVertexBuffer)
                    if (Vertex.Position.ContainsNaN()) { Valid = false; break; }
                if (!TestTrue(Prefix + TEXT("finite and correctly indexed geometry"), Valid)) continue;
                Visible.Add(Index);
                Buffers.Add(Part->ProcVertexBuffer.GetData());
                ++VisibleSections;
            }
            MaxTriangles = FMath::Max(MaxTriangles, Triangles);
            TestTrue(Prefix + TEXT("at least three populated visible sections"), VisibleSections >= 3);
            TestTrue(Prefix + TEXT("fewer than 1300 triangles"), Triangles > 0 && Triangles < 1300);

            // Probe the compartment alone. Neither the closed bonnet nor the guard
            // beneath the chassis may conceal a missing floor in this check.
            const FTransform Local = Car->GetActorTransform().GetRelativeTransform(Bay->GetComponentTransform());
            for (double Side : {-.32, 0., .32})
            {
                FVector Point = Zones.Hood.GetCenter();
                Point.Y += Side * Zones.Hood.GetExtent().Y;
                const FVector Start = Local.TransformPosition(FVector(Point.X, Point.Y, Zones.Hood.Max.Z + 10.));
                const FVector End = Local.TransformPosition(FVector(Point.X, Point.Y, Zones.Hood.Min.Z - 160.));
                bool Closed = false;
                for (int32 Index : Visible)
                {
                    if (BlocksSegment(Bay->GetProcMeshSection(Index), Start, End)) { Closed = true; break; }
                }
                TestTrue(Prefix + FString::Printf(TEXT("view through hood blocked at side %.2f"), Side), Closed);
            }
            for (int32 Repeat = 0; Repeat < 5; ++Repeat) CRVehicleUnderbody::RefreshCritical(*Car);
            if (!TestTrue(Prefix + TEXT("refresh reuses the visible component"), FindBay() == Bay && Bay->IsVisible()))
                return;
            for (int32 I = 0; I < Visible.Num(); ++I)
            {
                const auto* Part = Bay->GetProcMeshSection(Visible[I]);
                TestTrue(Prefix + TEXT("refresh reuses populated vertex buffers"),
                    Part && Buffers[I] == Part->ProcVertexBuffer.GetData());
            }
        };
        FVector Hit = Zones.Hood.GetCenter();
        Hit.X = FMath::Lerp(Zones.Hood.Min.X, Zones.Hood.Max.X, .72);
        Hit.Z = FMath::Lerp(Zones.Hood.Min.Z, Zones.Hood.Max.Z, .74);
        Car->AddDent(Car->GetActorTransform().TransformPosition(Hit), 35.f);
        CRVehicleUnderbody::RefreshCritical(*Car);
        TestTrue(Label + TEXT("localized hood dent recorded"), !Car->Dents.IsEmpty() &&
            CRDentZones::OnHood(Zones.Hood, Car->Dents[0].Point));
        CheckBay(TEXT("dented"));
        Car->RepairAtGarage();
        TestTrue(Label + TEXT("repair hides dented compartment"), Hidden());
        if (Zones.HasSeparateHood)
        {
            ++SeparateHoods;
            Car->PanelWear.Init(0, 11);
            for (int32 Wear : {65, 100})
            {
                Car->PanelWear[2] = uint8(Wear);
                Car->RefreshFleetPanels(true);
                TestTrue(Label + TEXT("hood detachment matches wear"), Car->IsPanelDetached(2) == (Wear == 100));
                CheckBay(Wear == 65 ? TEXT("raised") : TEXT("detached"));
            }
            Car->RepairAtGarage();
            TestTrue(Label + TEXT("repair restores hood and conceals compartment"),
                !Car->IsPanelDetached(2) && Hidden());
        }
        ++Cars;
        Car->Destroy();
    }
    TestEqual(TEXT("All playable cars checked"), Cars, int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    TestTrue(TEXT("At least 19 playable cars checked"), Cars >= 19);
    TestEqual(TEXT("Separate bonnets checked in both wear states"), SeparateHoods, 3);
    AddInfo(FString::Printf(TEXT("ENGINE_COMPARTMENTS cars=%d separate_hoods=%d max_triangles=%d"),
        Cars, SeparateHoods, MaxTriangles));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRFleetUpperBodyContact, "CrashEscape.Physics.FleetUpperBodyContact",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCRFleetUpperBodyContact::RunTest(const FString&)
{
    FInteriorTestWorld F;int32 Cars=0,Queries=0;
    for(const auto& Model:CRMovingFleet::ActiveModels)
    {
        auto* Car=F.World->SpawnActor<ACRVehicle>(FVector(0,0,250),FRotator::ZeroRotator,F.Spawn);
        Car->Configure(Model.Kind);
        const UStaticMesh* Body=Car->MechanicalParts[0]->GetStaticMesh();
        if(!TestNotNull(TEXT("Supplied body is available for contact coverage"),Body)){Car->Destroy();continue;}
        auto* Belt=Car->CabinCollision.Get();
        auto* Shell=Car->FindComponentByTag<UStaticMeshComponent>(TEXT("CR_FleetShellCollision"));
        TestTrue(TEXT("Upper contact shape blocks cars while leaving the terrain collision separate"),
            Belt&&Belt->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Block
            &&Belt->GetCollisionResponseToChannel(ECC_WorldStatic)==ECR_Ignore);
        TestTrue(TEXT("Detailed sloping shell still ignores other cars"),Shell&&Shell->GetCollisionResponseToChannel(ECC_PhysicsBody)==ECR_Ignore);
        if(!Belt){Car->Destroy();continue;}
        const auto Bounds=Body->GetBounds();const FTransform Frame=Car->MechanicalParts[0]->GetComponentTransform();
        const float Upper=Bounds.Origin.Z+Bounds.BoxExtent.Z*.70f;
        // Query a real upper-body approach from both the nose and the flank.
        // The previous low band missed these even while lower belts touched.
        for(int Axis:{0,1})
        {
            FVector A=Bounds.Origin,B=Bounds.Origin;A.Z=B.Z=Upper;
            A[Axis]-=Bounds.BoxExtent[Axis]+30;B[Axis]+=Bounds.BoxExtent[Axis]+30;
            FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(FleetUpperBodyContact),false);
            const bool Blocked=F.World->LineTraceSingleByChannel(Hit,Frame.TransformPosition(A),Frame.TransformPosition(B),ECC_PhysicsBody,Params);
            TestTrue(*FString::Printf(TEXT("kind=%d upper body blocks a physical %s approach"),int(Model.Kind),Axis?TEXT("side"):TEXT("front")),Blocked);
            if(Blocked)TestTrue(TEXT("Contact face remains vertical rather than a sloping launch ramp"),
                FMath::Abs(FVector::DotProduct(Hit.ImpactNormal,Car->GetActorUpVector()))<.05f);
            ++Queries;
        }
        AddInfo(FString::Printf(TEXT("FLEET_UPPER_CONTACT kind=%d center=%s half=%s upper=%.2f scale=%.2f"),
            int(Model.Kind),*Belt->GetRelativeLocation().ToString(),*Belt->GetUnscaledBoxExtent().ToString(),Upper,Car->GetActorScale3D().X));
        Car->Destroy();++Cars;
    }
    TestEqual(TEXT("All playable bodies covered"),Cars,int32(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)));
    AddInfo(FString::Printf(TEXT("FLEET_UPPER_CONTACT_QUERIES %d"),Queries));return true;
}

#endif
