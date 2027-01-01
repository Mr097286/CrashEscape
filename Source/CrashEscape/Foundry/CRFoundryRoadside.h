#pragma once

class AActor;
class UProceduralMeshComponent;
struct FCRTrack;
class UMaterialInterface;

namespace CRFoundryRoadside
{
    constexpr double PlanScale=1.28;
    /** Render-only service details and lightweight breakaways, never part of the driving surface. */
    void Build(AActor* Owner,UMaterialInterface* Material);
    UProceduralMeshComponent* BuildSignal(AActor* Owner,const FCRTrack& Track,int Site);
}
