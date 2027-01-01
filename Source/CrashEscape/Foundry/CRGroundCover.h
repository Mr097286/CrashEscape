#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "CRFoundryRoad.h"

class AActor;
struct FProcMeshSection;

// One set of render-only instances for an entire circuit. Distances are in cm.
class FCRGroundCover
{
public:
    enum class ECourse { Pass, River, Port };
    explicit FCRGroundCover(ECourse Course);
    void Scatter(const FProcMeshSection& Terrain,double XYScale=1.);
    bool Ledge(const FVector& P,double Height,double Phase);
    void MeadowBed(const FVector& P,double Span,double Phase,bool GrassBed);
    void Install(AActor* Owner);

private:
    FCRTrack Track;
    FRandomStream Stream;
    FRandomStream Botany{523179};
    TSet<FIntPoint> Groves;
    TArray<FTransform> Shrub[4],Bloom[8],Herbs[8];
    TArray<FVector> Daisies;
    TArray<FTransform> Grass[3],Shingle[4];
};
