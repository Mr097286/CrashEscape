#include "CRMirageDecoys.h"

#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

namespace
{
constexpr float RouteStep = .125f;
constexpr float RevealDelay = .18f;
constexpr int32 MinimumSamples = 4;
constexpr int32 RouteSteps = static_cast<int32>(ACRMirageDecoys::Duration / RouteStep);
TMap<TWeakObjectPtr<const ACRVehicle>, TWeakObjectPtr<ACRMirageDecoys>> ActiveEffects;

bool FindRoad(UWorld& World, const FVector& Position, float BottomOffset, const FCollisionQueryParams& Params,
              FHitResult& Hit)
{
    return World.LineTraceSingleByObjectType(Hit, Position + FVector(0., 0., 30.),
        Position - FVector(0., 0., BottomOffset + 170.), FCollisionObjectQueryParams(ECC_WorldStatic), Params)
        && Hit.ImpactNormal.Z > .55;
}

FCRMirageRoute PlanRoute(ACRVehicle& Vehicle, const FVector& Forward, float Turn, float Speed)
{
    UWorld& World = *Vehicle.GetWorld();
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(MirageDecoyRoute), false, &Vehicle);
    const FVector Extent = Vehicle.Collision->GetScaledBoxExtent();
    const FCollisionShape Clearance = FCollisionShape::MakeBox(FVector(Extent.X * .66, Extent.Y * .72, 18.));
    const float Bottom = Vehicle.WheelBottom() * FMath::Abs(Vehicle.GetActorScale3D().Z);
    const FVector Start = Vehicle.GetActorLocation();
    FVector Current = Start;
    FVector Up = Vehicle.GetActorUpVector();
    float VerticalSpeed = FMath::Clamp(static_cast<float>(Vehicle.GetVelocity().Z), -1200.f, 1200.f);
    FHitResult Floor;
    const bool bFoundStartFloor = FindRoad(World, Current, Bottom, Params, Floor);
    const float StartGroundGap = bFoundStartFloor ? Start.Z - Floor.ImpactPoint.Z : Bottom;
    const bool bNearFloor = bFoundStartFloor && FMath::Abs(StartGroundGap - Bottom) < 70.f;
    const float FlatGap = bNearFloor
        ? FMath::Clamp(StartGroundGap * static_cast<float>(Floor.ImpactNormal.Z), Bottom * .65f, Bottom * 1.35f)
        : Bottom;
    bool bGrounded = bNearFloor && (Vehicle.GroundedWheels > 0 || FMath::Abs(VerticalSpeed) < 140.f);

    FCRMirageRoute Route;
    Route.Samples.Reserve(RouteSteps + 1);
    Route.Samples.Add({Current, Up});
    for (int32 Step = 1; Step <= RouteSteps; ++Step)
    {
        const float Elapsed = Step * RouteStep;
        const float TurnProgress = FMath::Lerp(.55f, 1.f, FMath::SmoothStep(0.f, .40f, Elapsed));
        const FVector Direction = Forward.RotateAngleAxis(Turn * TurnProgress, FVector::UpVector);
        FVector Next = Current + Direction * Speed * RouteStep;
        const bool bFoundFloor = FindRoad(World, Next, Bottom, Params, Floor);
        const double ChassisHeight = bFoundFloor
            ? Floor.ImpactPoint.Z + FlatGap / Floor.ImpactNormal.Z
            : 0.;
        if (!bGrounded)
        {
            Next.Z += (VerticalSpeed + .5f * World.GetGravityZ() * RouteStep) * RouteStep;
            VerticalSpeed += World.GetGravityZ() * RouteStep;
        }
        if (bFoundFloor && (bGrounded || (VerticalSpeed <= 0.f && Next.Z <= ChassisHeight)))
        {
            Next.Z = ChassisHeight;
            Up = Floor.ImpactNormal;
            bGrounded = true;
            VerticalSpeed = 0.f;
        }
        else if (!bFoundFloor)
        {
            bGrounded = false;
        }

        FHitResult Wall;
        const FVector SweepLift(0., 0., FMath::Max(30., Extent.Z * .65));
        if (World.SweepSingleByObjectType(Wall, Current + SweepLift, Next + SweepLift,
                Direction.ToOrientationQuat(), FCollisionObjectQueryParams(ECC_WorldStatic), Clearance, Params)
            && Wall.ImpactNormal.Z < .55)
        {
            break;
        }

        Current = Next;
        Route.Samples.Add({Current, Up});
    }
    return Route;
}
}

ACRMirageDecoys::ACRMirageDecoys()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("DecoyRoot")));
    bReplicates = true;
    SetReplicateMovement(false);
    PrimaryActorTick.bCanEverTick = true;
}

void ACRMirageDecoys::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ACRMirageDecoys, SourceCar, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ACRMirageDecoys, Routes, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ACRMirageDecoys, StartedAt, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ACRMirageDecoys, CopyScale, COND_InitialOnly);
    DOREPLIFETIME_CONDITION(ACRMirageDecoys, StartRotation, COND_InitialOnly);
}

float ACRMirageDecoys::Clock() const
{
    const UWorld* World = GetWorld();
    const AGameStateBase* State = World->GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
}

bool ACRMirageDecoys::Initialize(ACRVehicle* Vehicle)
{
    const FVector Velocity = Vehicle->GetVelocity();
    FVector Forward = Vehicle->GetActorForwardVector().GetSafeNormal2D();
    if (Velocity.SizeSquared2D() > FMath::Square(420.f))
    {
        Forward = Velocity.GetSafeNormal2D();
    }
    if (Forward.IsNearlyZero())
    {
        Forward = FVector::ForwardVector;
    }

    const float Speed = FMath::Clamp(static_cast<float>(Velocity.Size2D()), 1300.f, 2450.f);
    constexpr float Turns[][5] = {
        {-59.f, -85.f, -118.f, -147.f, -175.f},
        {16.f, -20.f, 38.f, 108.f, 145.f},
        {65.f, 91.f, 122.f, 152.f, 178.f},
    };
    constexpr float SpeedFactors[] = {.95f, 1.18f, 1.f};
    TArray<float, TInlineAllocator<3>> ChosenTurns;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Turns); ++Index)
    {
        for (float Turn : Turns[Index])
        {
            if (ChosenTurns.ContainsByPredicate([Turn](float Other) {
                return FMath::Abs(FMath::FindDeltaAngleDegrees(Turn, Other)) < 30.f;
            }))
            {
                continue;
            }
            FCRMirageRoute Route = PlanRoute(*Vehicle, Forward, Turn, Speed * SpeedFactors[Index]);
            if (Route.Samples.Num() >= MinimumSamples)
            {
                Routes.Add(MoveTemp(Route));
                ChosenTurns.Add(Turn);
                break;
            }
        }
    }
    if (Routes.Num() != UE_ARRAY_COUNT(Turns))
    {
        return false;
    }
    SourceCar = Vehicle;
    CopyScale = Vehicle->GetActorScale3D();
    StartRotation = Vehicle->GetActorRotation();
    StartedAt = Clock();
    ActiveEffects.Add(Vehicle, this);
    return true;
}

void ACRMirageDecoys::BuildVisuals()
{
    TInlineComponentArray<UStaticMeshComponent*> SourceMeshes(SourceCar.Get());
    SourceMeshes.RemoveAll([this](const UStaticMeshComponent* Part) {
        return !Part->GetStaticMesh() || !Part->IsVisible() || Part->bHiddenInGame
            || Part == SourceCar->ShieldBubble || !Part->IsAttachedTo(SourceCar->VisualRoot);
    });
    if (SourceMeshes.IsEmpty())
    {
        return;
    }

    const CRMovingFleet::FModel* Model = CRMovingFleet::Find(SourceCar->Kind);
    for (int32 Index = 0; Index < Routes.Num(); ++Index)
    {
        USceneComponent* Branch = NewObject<USceneComponent>(this);
        Branch->SetupAttachment(GetRootComponent());
        Branch->SetVisibility(false);
        Branch->RegisterComponent();
        Branches.Add(Branch);
        for (UStaticMeshComponent* Part : SourceMeshes)
        {
            UStaticMeshComponent* Copy;
            if (const auto* Instances = Cast<UInstancedStaticMeshComponent>(Part))
            {
                auto* InstanceCopy = NewObject<UInstancedStaticMeshComponent>(this);
                InstanceCopy->SetStaticMesh(Part->GetStaticMesh());
                for (int32 InstanceIndex = 0; InstanceIndex < Instances->GetInstanceCount(); ++InstanceIndex)
                {
                    FTransform Local;
                    if (Instances->GetInstanceTransform(InstanceIndex, Local))
                    {
                        InstanceCopy->AddInstance(Local);
                    }
                }
                Copy = InstanceCopy;
            }
            else
            {
                Copy = NewObject<UStaticMeshComponent>(this);
                Copy->SetStaticMesh(Part->GetStaticMesh());
            }
            Copy->SetupAttachment(Branch);
            Copy->SetRelativeTransform(Part->GetComponentTransform().GetRelativeTransform(SourceCar->GetActorTransform()));
            Copy->SetVisibility(false);
            Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Copy->SetGenerateOverlapEvents(false);
            Copy->SetCanEverAffectNavigation(false);
            Copy->SetCastShadow(Part->CastShadow);
            for (int32 Material = 0; Material < Part->GetNumMaterials(); ++Material)
            {
                Copy->SetMaterial(Material, Part->GetMaterial(Material));
            }
            const TArray<float>& PrimitiveData = Part->GetCustomPrimitiveData().Data;
            for (int32 DataIndex = 0; DataIndex < PrimitiveData.Num(); ++DataIndex)
            {
                Copy->SetCustomPrimitiveDataFloat(DataIndex, PrimitiveData[DataIndex]);
            }
            Copy->RegisterComponent();

            const int32 PartIndex = SourceCar->MechanicalParts.IndexOfByKey(Part);
            if (Model && PartIndex >= 0 && PartIndex < Model->Count && Model->Parts[PartIndex].Type == 2
                && Model->Parts[PartIndex].Radius > UE_SMALL_NUMBER)
            {
                const float Radius = FMath::Max(1.f, Model->Parts[PartIndex].Radius * static_cast<float>(FMath::Abs(CopyScale.Z)));
                Wheels.Add({Copy, Copy->GetRelativeRotation().Quaternion(), Radius, Index});
            }
        }
    }
}

bool ACRMirageDecoys::SampleRoute(int32 Index, float Elapsed, FVector& Position, FQuat& Rotation, float& Distance) const
{
    if (!Routes.IsValidIndex(Index) || Elapsed < RevealDelay || Elapsed >= Duration)
    {
        return false;
    }
    const TArray<FCRMirageRouteSample>& Samples = Routes[Index].Samples;
    const int32 StepIndex = FMath::FloorToInt(Elapsed / RouteStep);
    if (!Samples.IsValidIndex(StepIndex + 1))
    {
        return false;
    }
    const FCRMirageRouteSample& From = Samples[StepIndex];
    const FCRMirageRouteSample& To = Samples[StepIndex + 1];
    const float Alpha = Elapsed / RouteStep - StepIndex;
    const FVector Heading = (To.Position - From.Position).GetSafeNormal2D();
    const FVector Up = FMath::Lerp(FVector(From.Up), FVector(To.Up), Alpha).GetSafeNormal();
    Position = FMath::Lerp(FVector(From.Position), FVector(To.Position), Alpha);
    Rotation = FQuat::Slerp(StartRotation.Quaternion(), FRotationMatrix::MakeFromZX(Up, Heading).ToQuat(),
        FMath::SmoothStep(0.f, .43f, Elapsed));
    Distance = FVector::Dist2D(From.Position, To.Position) * (Elapsed / RouteStep);
    return true;
}

void ACRMirageDecoys::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Routes.IsEmpty())
    {
        return;
    }
    const float Elapsed = Age();
    if (HasAuthority() && (!IsValid(SourceCar) || Elapsed >= Duration))
    {
        Destroy();
        return;
    }
    if (GetNetMode() == NM_DedicatedServer || !IsValid(SourceCar))
    {
        return;
    }
    if (Branches.IsEmpty() && Elapsed < Duration)
    {
        BuildVisuals();
    }
    for (int32 Index = 0; Index < Branches.Num(); ++Index)
    {
        FVector Position;
        FQuat Rotation;
        float Distance;
        USceneComponent* Branch = Branches[Index];
        const bool bVisible = SampleRoute(Index, Elapsed, Position, Rotation, Distance);
        if (bVisible)
        {
            Branch->SetWorldTransform(FTransform(Rotation, Position, CopyScale));
            for (const FWheelVisual& Wheel : Wheels)
            {
                if (Wheel.Branch == Index && Wheel.Mesh.IsValid())
                {
                    Wheel.Mesh->SetRelativeRotation(Wheel.RestRotation * FQuat(FVector::RightVector, Distance / Wheel.Radius));
                }
            }
        }
        if (Branch->IsVisible() != bVisible)
        {
            Branch->SetVisibility(bVisible, true);
        }
    }
}

void ACRMirageDecoys::EndPlay(const EEndPlayReason::Type Reason)
{
    if (HasAuthority() && SourceCar)
    {
        const auto* Entry = ActiveEffects.Find(SourceCar.Get());
        if (Entry && Entry->Get() == this)
        {
            ActiveEffects.Remove(SourceCar.Get());
        }
    }
    Super::EndPlay(Reason);
}

int32 ACRMirageDecoys::VisibleDecoyCount() const
{
    int32 Count = 0;
    for (const USceneComponent* Branch : Branches)
    {
        Count += Branch->IsVisible();
    }
    return Count;
}

FVector ACRMirageDecoys::DecoyLocation(int32 Index) const
{
    FVector Position = GetActorLocation();
    TryGetRoutePosition(Index, Position);
    return Position;
}

bool ACRMirageDecoys::TryGetRoutePosition(int32 Index, FVector& Position) const
{
    FQuat Rotation;
    float Distance;
    return SampleRoute(Index, Age(), Position, Rotation, Distance);
}

bool CRMirageDecoys::Activate(ACRVehicle* Vehicle)
{
    if (!IsValid(Vehicle) || !Vehicle->HasAuthority() || !Vehicle->Collision || Vehicle->Health <= 0
        || Vehicle->IsPhasing() || Vehicle->IsTeleporting())
    {
        return false;
    }
    if (const auto* Previous = ActiveEffects.Find(Vehicle); Previous && Previous->IsValid())
    {
        return false;
    }

    UWorld* World = Vehicle->GetWorld();
    const FTransform LaunchTransform(Vehicle->GetActorRotation(), Vehicle->GetActorLocation());
    auto* Effect = World->SpawnActorDeferred<ACRMirageDecoys>(ACRMirageDecoys::StaticClass(),
        LaunchTransform, Vehicle, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Effect)
    {
        return false;
    }
    if (!Effect->Initialize(Vehicle))
    {
        Effect->Destroy();
        return false;
    }
    Effect->FinishSpawning(LaunchTransform);
    Effect->ForceNetUpdate();
    return true;
}

bool CRMirageDecoys::TryGetLurePosition(const ACRVehicle* Source, uint32 Selector, FVector& Position)
{
    const uint32 Choice = Selector % 4;
    if (!Source || Choice == 0)
    {
        return false;
    }
    const auto* Effect = ActiveEffects.Find(Source);
    return Effect && Effect->IsValid() && Effect->Get()->TryGetRoutePosition(Choice - 1, Position);
}
