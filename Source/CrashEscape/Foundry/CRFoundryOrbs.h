#pragma once
#include "CoreMinimal.h"

class AActor;
class UProceduralMeshComponent;

namespace CRFoundryRules { struct FPickupGrid; }
namespace CRFoundryOrbs
{
    constexpr double RadiusCM=96.;
    double Height(float Time,int32 Kind);
    // Geometry belongs to the race actor. No collision or pickup decisions
    // are made by this optional visual layer.
    struct FGlobe
    {
        TWeakObjectPtr<UProceduralMeshComponent> Base;
        TWeakObjectPtr<UProceduralMeshComponent> Ball;
        TWeakObjectPtr<UProceduralMeshComponent> Strands[2];
        FVector Origin=FVector::ZeroVector;
        int32 Kind=0,Row=0,Lane=0;
        bool bNearBase=false,bNearBall=false;
    };
    void Build(AActor& Owner,TArray<FGlobe>& Orbs);
    void Update(AActor& Owner,TArray<FGlobe>& Orbs,float Time,const CRFoundryRules::FPickupGrid& Grid,int Lap,int LastBlink);
}