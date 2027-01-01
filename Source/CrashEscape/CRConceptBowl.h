#pragma once

#include "CoreMinimal.h"

class ACRBowl;
class UWorld;

namespace CRConceptBowl
{
    inline constexpr float HalfLength=8400.f, HalfWidth=6000.f;
    inline constexpr float DirtEdge=.79f, RimHeight=550.f;
    inline constexpr float StartRing=.717f;
    inline constexpr float WallHeight=260.f, WallHalfDepth=25.f;
    bool IsActive(const UWorld* World);
    float Radius(const FVector& Point);
    float Angle(const FVector& Point);
    float HeightAt(const FVector& Point);
    FVector Point(float Angle,float Radius);
    void Build(ACRBowl& Bowl);
    void ApplyMaterials(ACRBowl& Bowl);
    void RebuildWallPaint(ACRBowl& Bowl);
}
