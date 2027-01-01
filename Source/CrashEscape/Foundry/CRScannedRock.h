#pragma once
#include "CoreMinimal.h"
class AActor;
class UStaticMesh;

// One batch per geological formation. Positions and dimensions are cm,
// with the anchor at the centre of the base of the source scan.
struct FCRScannedRock
{
    enum class EType { Sandstone, Basalt, Ice, Drift, Spool, Pallet, Drum };
    explicit FCRScannedRock(EType Kind);
    bool Add(FVector Foot,FVector Axis,FVector Size,double Twist=0.,double Bank=0.);
    void Install(AActor* Owner,float Range=45000.f);
private:
    UStaticMesh* Mesh=nullptr;
    TArray<FTransform> Instances;
};
