#include "CRVehicleUnderbody.h"
#include "CRCabin.h"
#include "CRBonnetCuts.h"
#include "CRBonnetResponse.h"
#include "CRDentZones.h"
#include "Misc/PackageName.h"
#include "CRFleetPanelData.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

#include <initializer_list>

namespace CRVehicleUnderbody
{
namespace
{
    struct FSurface
    {
        TArray<FVector> Vertices, Normals;
        TArray<int32> Indices;

        void Face(std::initializer_list<FVector> Points)
        {
            const FVector* P = Points.begin();
            const int32 Start = Vertices.Num();
            const FVector Normal = FVector::CrossProduct(P[2] - P[0], P[1] - P[0]).GetSafeNormal();
            for (const FVector& V : Points)
            {
                Vertices.Add(V);
                Normals.Add(Normal);
            }
            Indices.Append({Start, Start + 1, Start + 2});
            if (Points.size() == 4) Indices.Append({Start, Start + 2, Start + 3});
        }

        void Both(std::initializer_list<FVector> Points)
        {
            Face(Points);
            const FVector* P = Points.begin();
            if (Points.size() == 4) Face({P[3], P[2], P[1], P[0]});
            else Face({P[2], P[1], P[0]});
        }

        void Apply(UProceduralMeshComponent& Mesh, int32 Section = 0) const
        {
            Mesh.CreateMeshSection_LinearColor(Section, Vertices, Indices, Normals, {}, {}, {}, false, false);
        }

        void Append(const FSurface& Other)
        {
            const int32 Offset = Vertices.Num();
            Vertices.Append(Other.Vertices); Normals.Append(Other.Normals);
            for (int32 Index : Other.Indices) Indices.Add(Index + Offset);
        }
    };

    // A closed recessed volume, rather than a sheet across the exterior panel.
    void EndPocket(FSurface& Surface, const FBox& Opening, bool bFront)
    {
        const double X = bFront ? Opening.Min.X - 4. : Opening.Max.X + 4.;
        const double Direction = bFront ? -1. : 1.;
        const double Left = Opening.Min.Y - 2., Right = Opening.Max.Y + 2.;
        const double Bottom = Opening.Min.Z - 2., Top = Opening.Max.Z + 2.;
        const double Bevel = FMath::Min(6., (Top - Bottom) * .2);
        const FVector2D Outline[] = {
            {Left + Bevel, Bottom}, {Right - Bevel, Bottom}, {Right, Bottom + Bevel},
            {Right, Top - Bevel}, {Right - Bevel, Top}, {Left + Bevel, Top},
            {Left, Top - Bevel}, {Left, Bottom + Bevel}
        };
        const FVector Center(X, (Left + Right) * .5, (Bottom + Top) * .5);
        const FVector Recess(Direction * 10., 0, 0);
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Outline); ++Index)
        {
            const auto A = Outline[Index], B = Outline[(Index + 1) % UE_ARRAY_COUNT(Outline)];
            const FVector FrontA(X, A.X, A.Y), FrontB(X, B.X, B.Y);
            const FVector BackA = FMath::Lerp(FrontA, Center, .1) + Recess;
            const FVector BackB = FMath::Lerp(FrontB, Center, .1) + Recess;
            Surface.Both({Center, FrontA, FrontB});
            Surface.Both({FrontA, BackA, BackB, FrontB});
            Surface.Both({Center + Recess, BackB, BackA});
        }
    }

    void WheelWell(FSurface& Surface, const FBox& Bounds, const CRMovingFleet::FPart& Wheel, const FVector& Pivot)
    {
        const FVector Center = Wheel.Offset - Pivot;
        const double Side = Wheel.Offset.Y >= 0 ? 1. : -1.;
        const double InnerRadius = Wheel.Radius + 8., OuterRadius = Wheel.Radius + 2.;
        const double HalfWidth = Wheel.Radius * .53;
        const double InnerY = Center.Y - Side * (HalfWidth + 3.);
        const double OuterY = Center.Y + Side * HalfWidth * .66;
        const double Floor = Bounds.Min.Z + FMath::Clamp(Bounds.GetSize().Z * .025, 2., 5.);
        const double Top = Bounds.Max.Z - 3.;
        // The lower arc ends at the sill. It never creates a replacement black tyre.
        const double LowAngle = FMath::Asin(FMath::Clamp((Floor - Center.Z) / InnerRadius, -.85, .85));
        constexpr int32 Segments = 16;
        const FVector Fan(Center.X, InnerY, FMath::Max(Floor, Center.Z));
        const auto Point = [&](double Angle, double Y, double Radius)
        {
            return FVector(FMath::Clamp(Center.X + FMath::Cos(Angle) * Radius, Bounds.Min.X + 2., Bounds.Max.X - 2.),
                Y, FMath::Clamp(Center.Z + FMath::Sin(Angle) * Radius, Floor, Top));
        };
        for (int32 Index = 0; Index < Segments; ++Index)
        {
            const double A = FMath::Lerp(LowAngle, PI - LowAngle, double(Index) / Segments);
            const double B = FMath::Lerp(LowAngle, PI - LowAngle, double(Index + 1) / Segments);
            const FVector InnerA = Point(A, InnerY, InnerRadius), InnerB = Point(B, InnerY, InnerRadius);
            Surface.Both({Fan, InnerA, InnerB});
            Surface.Both({InnerA, Point(A, OuterY, OuterRadius), Point(B, OuterY, OuterRadius), InnerB});
        }
        const FVector A = Point(LowAngle, InnerY, InnerRadius), B = Point(PI - LowAngle, InnerY, InnerRadius);
        Surface.Both({Fan, B, A});
    }

    void ArmoredWheelWell(FSurface& Surface, const FBox& Bounds, const CRMovingFleet::FPart& Wheel, const FVector& Pivot)
    {
        const FVector Center = Wheel.Offset - Pivot;
        const double Side = Center.Y >= 0. ? 1. : -1.;
        const double Radius = Wheel.Radius + 9.;
        const double Floor = Bounds.Min.Z + FMath::Clamp(Bounds.GetSize().Z * .025, 2., 5.);
        const double Top = Bounds.Max.Z - 3.;
        const double LowAngle = FMath::Asin(FMath::Clamp((Floor - Center.Z) / Radius, -.85, .85));
        const FVector Back(Center.X, Center.Y - Side * Wheel.Radius * .94, FMath::Max(Floor, Center.Z));
        constexpr int32 Segments = 20;
        const auto Rim = [&](int32 Index)
        {
            const double T = double(Index) / Segments;
            const double Angle = FMath::Lerp(LowAngle, PI - LowAngle, T);
            // Pull the lip inside the armour at the sill and roll it toward the arch above.
            return FVector(
                FMath::Clamp(Center.X + FMath::Cos(Angle) * Radius, Bounds.Min.X + 2., Bounds.Max.X - 2.),
                Back.Y + Side * Wheel.Radius * .53 * FMath::Sin(PI * T),
                FMath::Clamp(Center.Z + FMath::Sin(Angle) * Radius, Floor, Top));
        };
        for (int32 Index = 0; Index < Segments; ++Index)
        {
            const FVector A = Rim(Index), B = Rim(Index + 1);
            const FVector MidA = FMath::Lerp(Back, A, .70), MidB = FMath::Lerp(Back, B, .70);
            const FVector InnerA(MidA.X, FMath::Lerp(Back.Y, A.Y, .22), MidA.Z);
            const FVector InnerB(MidB.X, FMath::Lerp(Back.Y, B.Y, .22), MidB.Z);
            Surface.Both({Back, InnerA, InnerB});
            Surface.Both({InnerA, A, B, InnerB});
        }
        Surface.Both({Back, Rim(Segments), Rim(0)});
    }

    void EngineBay(FSurface& Surface, const FBox& Opening, const FBox& Bounds)
    {
        const double Rear = Opening.Min.X + 5., Front = Opening.Max.X - 5.;
        const double Left = Opening.Min.Y + 5., Right = Opening.Max.Y - 5.;
        const double Low = FMath::Max(Bounds.Min.Z + 8., Opening.Min.Z - 14.);
        const double RearTop = FMath::Max(Low + 8., Opening.Max.Z - 9.);
        const double FrontTop = FMath::Max(Low + 5., Opening.Min.Z - 4.);
        const FVector A(Rear, Left, Low), B(Rear, Right, Low), C(Front, Right, Low), D(Front, Left, Low);
        const FVector E(Rear, Left, RearTop), F(Rear, Right, RearTop), G(Front, Right, FrontTop), H(Front, Left, FrontTop);
        Surface.Both({A, B, C, D});
        Surface.Both({A, E, F, B}); Surface.Both({B, F, G, C});
        Surface.Both({C, G, H, D}); Surface.Both({D, H, E, A});
        // A low faceted engine cover gives the exposed cavity volume and self shading.
        const double X0 = FMath::Lerp(Rear, Front, .2), X1 = FMath::Lerp(Rear, Front, .76);
        const double Y0 = FMath::Lerp(Left, Right, .23), Y1 = FMath::Lerp(Left, Right, .77);
        const double Z = FMath::Min(RearTop - 4., Low + FMath::Clamp(Opening.GetSize().Z * .40, 7., 20.));
        const FVector P(X0, Y0, Low), Q(X0, Y1, Low), R(X1, Y1, Low), S(X1, Y0, Low);
        const FVector T(X0 + 4., Y0 + 4., Z), U(X0 + 4., Y1 - 4., Z), V(X1 - 4., Y1 - 4., Z - 2.), W(X1 - 4., Y0 + 4., Z - 2.);
        Surface.Both({P, Q, U, T}); Surface.Both({Q, R, V, U}); Surface.Both({R, S, W, V});
        Surface.Both({S, P, T, W}); Surface.Both({T, U, V, W});
    }

    void BuildFloor(UProceduralMeshComponent& Pan, const FBox& Bounds, const CRMovingFleet::FModel& Model,
        const FBox* RearOpening, const FBox* FrontOpening)
    {
        const FVector Size = Bounds.GetSize(), Center = Bounds.GetCenter();
        const double Rear = Bounds.Min.X + 7.;
        // The underside should end inside the radiator pocket, never in the
        // missing bumper. The upper grille often projects far past this seam.
        const double Front = FrontOpening ? FMath::Clamp(FrontOpening->Min.X - 6.,
            Bounds.Min.X + Size.X * .77, Bounds.Max.X - 7.) : Bounds.Max.X - 7.;
        const double Width = Size.Y * (Model.Kind == ECRVehicleKind::Armored ? .24 : .40);
        // The Hornet's rear intakes protrude 37 cm beyond its door skin.
        // Leave the central floor inboard of the maximum compressed sill.
        const double MidWidth = Model.Kind == ECRVehicleKind::Hornet ? FMath::Min(Width,72.) : Width;
        const double Floor = Bounds.Min.Z + FMath::Clamp(Size.Z * .035, 2.5, 6.);
        const double Top = Floor + FMath::Clamp(Size.Z * .24, 23., 42.);
        const double MinRearLip = Top + FMath::Clamp(Size.Z * .06, 6., 11.);
        const double RearLip = RearOpening
            ? FMath::Clamp(RearOpening->Max.Z - 7., MinRearLip, Floor + Size.Z * .66)
            : MinRearLip;

        double RearAxle = Front, FrontAxle = Rear;
        double RearWidth = Width, FrontWidth = Width;
        for (int32 Index = 0; Index < Model.Count; ++Index)
        {
            const auto& Wheel = Model.Parts[Index];
            if (Wheel.Type != 2) continue;
            const double InnerSide = FMath::Abs(Wheel.Offset.Y) - Wheel.Radius * .53;
            const double WheelWidth = FMath::Clamp(InnerSide, Width * .47, Width);
            if (Wheel.Offset.X < Center.X)
            {
                RearAxle = FMath::Min(RearAxle, Wheel.Offset.X);
                RearWidth = FMath::Min(RearWidth, WheelWidth);
            }
            else
            {
                FrontAxle = FMath::Max(FrontAxle, Wheel.Offset.X);
                FrontWidth = FMath::Min(FrontWidth, WheelWidth);
            }
        }

        RearAxle = FMath::Clamp(RearAxle, Rear + Size.X * .13, Rear + Size.X * .40);
        FrontAxle = FMath::Clamp(FrontAxle, Front - Size.X * .40, Front - Size.X * .13);
        struct FStation { double X, Width, Floor, Top; };
        const FStation Stations[] = {
            {Rear, Width * .91, Floor + 8., RearLip - 4.},
            {Rear + Size.X * .08, Width * .96, Floor + 2., RearLip},
            {RearAxle, RearWidth, Floor + 2., Top},
            {FMath::Lerp(RearAxle, FrontAxle, .31), MidWidth, Floor, Top},
            {FMath::Lerp(RearAxle, FrontAxle, .69), MidWidth, Floor, Top},
            {FrontAxle, FrontWidth, Floor + 2., Top},
            {Front - Size.X * .08, Width * .74, Floor + 2., Top},
            {Front, Width * .60, Floor + 8., Top - 5.},
        };
        // The bevel follows the sills and narrows inboard of the tyres.
        const auto Point = [Center](const FStation& S, int32 Index)
        {
            const double W = S.Width;
            const FVector2D Section[] = {
                {-W * .86, S.Floor}, {W * .86, S.Floor},
                {W, S.Floor + 5.}, {W, S.Top - 4.}, {W * .91, S.Top},
                {-W * .91, S.Top}, {-W, S.Top - 4.}, {-W, S.Floor + 5.}
            };
            return FVector(S.X, Center.Y + Section[Index].X, Section[Index].Y);
        };
        FSurface Surface;
        constexpr int32 Corners = 8;
        for (int32 Index = 1; Index < UE_ARRAY_COUNT(Stations); ++Index)
        {
            const auto& A = Stations[Index - 1];
            const auto& B = Stations[Index];
            for (int32 Side = 0; Side < Corners; ++Side)
            {
                const int32 Next = (Side + 1) % Corners;
                Surface.Face({Point(A, Side), Point(B, Side), Point(B, Next), Point(A, Next)});
            }
        }
        // Closing both ends also blocks the low view through a missing bumper.
        for (int32 Side = 0; Side < Corners; ++Side)
        {
            const int32 Next = (Side + 1) % Corners;
            const auto& A = Stations[0];
            const auto& B = Stations[UE_ARRAY_COUNT(Stations) - 1];
            Surface.Face({FVector(A.X, Center.Y, (A.Floor + A.Top) * .5), Point(A, Side), Point(A, Next)});
            Surface.Face({FVector(B.X, Center.Y, (B.Floor + B.Top) * .5), Point(B, Next), Point(B, Side)});
        }
        Surface.Apply(Pan);
    }

    void BuildFrontBacking(UProceduralMeshComponent& Backing, const FBox& Opening)
    {
        const double FaceX = Opening.Min.X - 4.;
        const double Left = Opening.Min.Y + 1., Right = Opening.Max.Y - 1.;
        const double Bottom = Opening.Min.Z, Top = Opening.Max.Z + 7.;
        constexpr double Corner = 7.;
        const FVector2D Outline[] = {
            {Left + Corner, Bottom}, {Right - Corner, Bottom},
            {Right, Bottom + Corner}, {Right, Top - Corner},
            {Right - Corner, Top}, {Left + Corner, Top},
            {Left, Top - Corner}, {Left, Bottom + Corner}
        };
        const FVector Center(FaceX, Opening.GetCenter().Y, (Bottom + Top) * .5);
        const FVector Depth(10., 0., 0.);
        FSurface Surface;
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Outline); ++Index)
        {
            const FVector2D A = Outline[Index], B = Outline[(Index + 1) % UE_ARRAY_COUNT(Outline)];
            const FVector FrontA(FaceX, A.X, A.Y), FrontB(FaceX, B.X, B.Y);
            const FVector BackA = FMath::Lerp(FrontA, Center, .11) - Depth;
            const FVector BackB = FMath::Lerp(FrontB, Center, .11) - Depth;
            Surface.Face({Center, FrontB, FrontA});
            Surface.Face({FrontA, FrontB, BackB, BackA});
            Surface.Face({Center - Depth, BackA, BackB});
        }
        Surface.Apply(Backing);
    }

    UProceduralMeshComponent* GetOrCreateSurface(AActor& Owner, UStaticMeshComponent& Shell, FName SurfaceTag)
    {
        auto* Pan = Owner.FindComponentByTag<UProceduralMeshComponent>(SurfaceTag);
        if (!Pan)
        {
            Pan = NewObject<UProceduralMeshComponent>(&Owner);
            Owner.AddInstanceComponent(Pan);
            Pan->SetMobility(EComponentMobility::Movable);
            Pan->SetupAttachment(&Shell);
            Pan->ComponentTags.Add(SurfaceTag);
            Pan->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Pan->SetGenerateOverlapEvents(false);
            Pan->SetCanEverAffectNavigation(false);
            Pan->SetReceivesDecals(false);
            Pan->RegisterComponent();
        }
        else if (Pan->GetAttachParent() != &Shell)
        {
            Pan->AttachToComponent(&Shell, FAttachmentTransformRules::SnapToTargetIncludingScale);
        }
        return Pan;
    }

    #include "CRLiftBonnet.inl"
    #include "CREngineCompartment.inl"

    void ShowSurface(UProceduralMeshComponent& Surface, UMaterialInterface* Charcoal)
    {
        if (Charcoal) Surface.SetMaterial(0, Charcoal);
        else if (!Surface.GetMaterial(0))
        {
            if (auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Prototype/M_Prototype.M_Prototype")))
            {
                auto* Material = Surface.CreateDynamicMaterialInstance(0, Base);
                if (Material) Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(.040f, .035f, .031f));
            }
        }
        Surface.SetVisibility(true);
    }

    void ShowInterior(AActor& Owner, UStaticMeshComponent& Shell, const CRMovingFleet::FModel& Model,
        const ACRVehicle* Vehicle, UMaterialInterface* Charcoal)
    {
        auto* Interior = GetOrCreateSurface(Owner, Shell, InteriorTag);
        const UStaticMesh* Mesh = Shell.GetStaticMesh();
        const auto* Panels = CRFleetPanels::Find(Model.Kind);
        const FName SourceTag(*Mesh->GetPathName());
        const bool SeparateCore = Panels && Panels->Parts[7].Path && Mesh->GetPathName() == Panels->Parts[7].Path;
        const FVector Pivot = SeparateCore ? Panels->Parts[7].Offset : Model.Parts[0].Offset;
        const FBox Bounds = Mesh->GetBoundingBox();
        if (!Interior->ComponentHasTag(SourceTag))
        {
            FSurface WreckSurface;
            Interior->ClearAllMeshSections();
            Interior->ComponentTags.SetNum(1);
            Interior->ComponentTags.Add(SourceTag);
            if (Panels)
            {
                for (int32 Slot = 0; Slot < 3; ++Slot)
                {
                    if (!Panels->Parts[Slot].Path || (Slot == 0 && Model.Kind == ECRVehicleKind::Muscle)) continue;
                    const FBox Opening = Panels->Parts[Slot].Box.ShiftBy(-Pivot);
                    FSurface Surface;
                    if (Slot < 2) EndPocket(Surface, Opening, Slot == 0);
                    // Slot 2 is a spoiler on several cars. Leave that intentional air gap alone.
                    else if (!Vehicle && Opening.GetCenter().X > Bounds.GetCenter().X + Bounds.GetSize().X * .05 &&
                        Opening.GetSize().X > 25. && Opening.GetSize().Y > 40. &&
                        Opening.Min.Z < Bounds.Min.Z + Bounds.GetSize().Z * .65)
                        EngineBay(Surface, Opening, Bounds);
                    if (!Surface.Indices.IsEmpty())
                    {
                        if (Vehicle) Surface.Apply(*Interior, Slot);
                        else WreckSurface.Append(Surface);
                    }
                }
            }
            // Klin's wheels sit outside an open racing chassis. Do not invent body fenders there.
            if (Model.Kind != ECRVehicleKind::Klin)
            {
                int32 Wheel = 0;
                for (int32 Part = 0; Part < Model.Count && Wheel < 4; ++Part)
                    if (Model.Parts[Part].Type == 2)
                    {
                        FSurface Surface;
                        if (Model.Kind == ECRVehicleKind::Armored) ArmoredWheelWell(Surface, Bounds, Model.Parts[Part], Pivot);
                        else WheelWell(Surface, Bounds, Model.Parts[Part], Pivot);
                        if (Vehicle) Surface.Apply(*Interior, WheelSection + Wheel);
                        else WreckSurface.Append(Surface);
                        ++Wheel;
                    }
            }
            // Burnt hulls expose every cavity. Merge them to one draw section instead of eleven.
            if (!Vehicle && !WreckSurface.Indices.IsEmpty()) WreckSurface.Apply(*Interior);
        }
        if (!Interior->GetMaterial(0))
        {
            // The opaque graphite material is already cooked with the fleet; no new texture or shader is needed.
            Interior->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,
                TEXT("/Game/Vehicles/IntegratedFleet/MuscleCar/M_IF_InnerGraphite.M_IF_InnerGraphite")));
        }
        ShowSurface(*Interior, Charcoal);
        auto* Material = Interior->GetMaterial(0);
        const bool AllMissing = !Vehicle || Vehicle->Health <= 0;
        const bool Armored = Model.Kind == ECRVehicleKind::Armored;
        bool SideOpen = !Armored && Vehicle && Vehicle->MissingMechanicalWheels() > 0;
        if (!Armored && Vehicle) for (int32 Slot = 3; Slot < 7 && !SideOpen; ++Slot) SideOpen = Vehicle->IsPanelDetached(Slot);
        for (int32 Section = 0; Section < Interior->GetNumSections(); ++Section)
        {
            const bool Visible = AllMissing || (Section < WheelSection
                ? Vehicle->IsPanelDetached(Section) || SideOpen
                : SideOpen || Vehicle->IsMechanicalWheelMissing(Section - WheelSection)
                    || (Armored && Vehicle->IsPanelDetached(Section - WheelSection + 3)));
            if (auto* MeshSection = Interior->GetProcMeshSection(Section))
                if (MeshSection->bSectionVisible != Visible) Interior->SetMeshSectionVisible(Section, Visible);
            if (Material && Interior->GetMaterial(Section) != Material) Interior->SetMaterial(Section, Material);
        }
    }

    // The rear cap has only seven centimetres of clearance to the skin.
    // Retract it with the same animated contact as the paint. Keep the
    // front face fixed and leave the separate wheel well sections alone.
    void FitTailPan(UProceduralMeshComponent& Pan, const ACRVehicle& Car)
    {
        const auto* Section = Pan.GetProcMeshSection(0);
        if (!Section || !Section->SectionLocalBox.IsValid) return;
        const FBox& Bounds = Section->SectionLocalBox;
        double Shift = 0.;
        for (int32 I = 0; I < FMath::Min(Car.Dents.Num(), int32(Car.DentMotionCount)); ++I)
        {
            const auto& Mark = Car.Dents[I];
            const auto& Sheet = Car.DentMotion[I];
            if (Mark.Point.X > Bounds.Min.X + 55. || Mark.Push.X < Mark.Push.Size() * .69) continue;
            Shift = FMath::Max(Shift, Sheet.Target.X * Car.DentTravel(I) - 3.);
        }
        const double Scale = FMath::Clamp(1. - Shift / FMath::Max(Bounds.GetSize().X, 1.), .925, 1.);
        const FTransform Local(FQuat::Identity, FVector(Bounds.Max.X * (1. - Scale), 0., 0.), FVector(Scale, 1., 1.));
        if (!Pan.GetRelativeTransform().Equals(Local, .00001)) Pan.SetRelativeTransform(Local);
    }

    void ShowFloor(AActor& Owner, UStaticMeshComponent& Shell, const CRMovingFleet::FModel& Model, UMaterialInterface* Charcoal)
    {
        auto* Pan = GetOrCreateSurface(Owner, Shell, Tag);
        const UStaticMesh* Mesh = Shell.GetStaticMesh();
        const FName SourceTag(*Mesh->GetPathName());
        if (!Pan->ComponentHasTag(SourceTag))
        {
            Pan->ComponentTags.SetNum(1);
            Pan->ComponentTags.Add(SourceTag);
            const auto* Panels = CRFleetPanels::Find(Model.Kind);
            const auto* Bumper = Panels && Panels->Parts[1].Path ? &Panels->Parts[1] : nullptr;
            const bool bSeparateCore = Panels && Panels->Parts[7].Path && Mesh->GetPathName() == Panels->Parts[7].Path;
            const FVector Pivot = bSeparateCore ? Panels->Parts[7].Offset : Model.Parts[0].Offset;
            const FBox RearOpening = Bumper ? Bumper->Box.ShiftBy(-Pivot) : FBox(ForceInit);
            const auto* Nose = Panels && Panels->Parts[0].Path ? &Panels->Parts[0] : nullptr;
            const FBox FrontOpening = Nose ? Nose->Box.ShiftBy(-Pivot) : FBox(ForceInit);
            BuildFloor(*Pan, Mesh->GetBoundingBox(), Model, Bumper ? &RearOpening : nullptr,
                Nose ? &FrontOpening : nullptr);
        }

        if (const auto* Car = Cast<ACRVehicle>(&Owner)) FitTailPan(*Pan, *Car);
        ShowSurface(*Pan, Charcoal);
    }

    void ShowFrontBacking(AActor& Owner, UStaticMeshComponent& Shell, UMaterialInterface* Charcoal)
    {
        const auto* Panels = CRFleetPanels::Find(ECRVehicleKind::Muscle);
        auto* Backing = GetOrCreateSurface(Owner, Shell, FrontBackingTag);
        if (!Backing->GetProcMeshSection(0))
        {
            // The reinforcement sits inside the grille opening and stays with the metal shell.
            BuildFrontBacking(*Backing, Panels->Parts[0].Box.ShiftBy(-Panels->Parts[7].Offset));
        }
        ShowSurface(*Backing, Charcoal);
    }
}

void RefreshEngine(ACRVehicle& Vehicle)
{
    if (Vehicle.GetNetMode() == NM_DedicatedServer) return;
    UpdateEngine(Vehicle);
    if (auto* Pan = Vehicle.FindComponentByTag<UProceduralMeshComponent>(Tag); Pan && Pan->GetVisibleFlag())
        FitTailPan(*Pan, Vehicle);
}

void RefreshCritical(ACRVehicle& Vehicle)
{
    if (Vehicle.GetNetMode() == NM_DedicatedServer) return;
    CRCabin::Refresh(Vehicle);
    UpdateEngine(Vehicle);

    auto* Core = Vehicle.FleetPanels.IsValidIndex(7) ? Vehicle.FleetPanels[7].Get() : nullptr;
    if (Vehicle.Kind == ECRVehicleKind::Muscle && !Vehicle.bBombShattered && !Vehicle.IsPhasing() &&
        Core && Core->IsVisible() && Core->GetStaticMesh() && Vehicle.IsPanelDetached(0))
        ShowFrontBacking(Vehicle, *Core, nullptr);
    else if (auto* Backing = Vehicle.FindComponentByTag<UProceduralMeshComponent>(FrontBackingTag))
        Backing->SetVisibility(false);

    bool Damaged = Vehicle.Health <= 0 || Vehicle.MissingMechanicalWheels() > 0;
    for (int32 Slot = 0; Slot < 7 && !Damaged; ++Slot) Damaged = Vehicle.IsPanelDetached(Slot);
    if (Damaged && !Vehicle.bBombShattered && !Vehicle.IsPhasing() && CRMovingFleet::IsSelectable(int32(Vehicle.Kind)))
    {
        const auto* Model = CRMovingFleet::Find(Vehicle.Kind);
        auto* Shell = Core;
        if (!Shell || !Shell->GetVisibleFlag() || !Shell->GetStaticMesh())
            Shell = Vehicle.HasMechanicalModel() ? Vehicle.MechanicalParts[0].Get() : nullptr;
        if (Model && Shell && Shell->GetStaticMesh())
        {
            // The race buggy has an authored thin, open chassis. A wreck pan would
            // become a new exterior slab when only one of its exposed wheels is lost.
            if (Vehicle.Kind != ECRVehicleKind::Klin || Vehicle.Health <= 0)
                ShowFloor(Vehicle, *Shell, *Model, nullptr);
            else if (auto* Pan = Vehicle.FindComponentByTag<UProceduralMeshComponent>(Tag)) Pan->SetVisibility(false);
            ShowInterior(Vehicle, *Shell, *Model, &Vehicle, nullptr);
            return;
        }
    }
    if (auto* Pan = Vehicle.FindComponentByTag<UProceduralMeshComponent>(Tag)) Pan->SetVisibility(false);
    if (auto* Interior = Vehicle.FindComponentByTag<UProceduralMeshComponent>(InteriorTag)) Interior->SetVisibility(false);
}

void RefreshWreck(AActor& Owner, UStaticMeshComponent& Shell, UMaterialInterface* Charcoal)
{
    if (Owner.GetNetMode() == NM_DedicatedServer) return;
    const FString AssetPath = Shell.GetStaticMesh()->GetPathName();
    for (const auto& Model : CRMovingFleet::ActiveModels)
    {
        const auto* Panels = CRFleetPanels::Find(Model.Kind);
        if (AssetPath == Model.Parts[0].Path || (Panels && Panels->Parts[7].Path && AssetPath == Panels->Parts[7].Path))
        {
            CRCabin::Wreck(Shell,Model.Kind);
            ShowFloor(Owner, Shell, Model, Charcoal);
            ShowInterior(Owner, Shell, Model, nullptr, Charcoal);
            if (Model.Kind == ECRVehicleKind::Muscle && Panels && AssetPath == Panels->Parts[7].Path)
                ShowFrontBacking(Owner, Shell, Charcoal);
            return;
        }
    }
}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "CRBayProfileTests.inl"
#endif
