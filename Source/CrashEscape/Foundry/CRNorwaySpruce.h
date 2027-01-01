#pragma once

#include "CoreMinimal.h"

class AActor;
class UInstancedSkinnedMeshComponent;

// Per-course construction batch. All positions, heights and distances in cm.
// No global placement state and no extra actors or per-tree animation ticks.
class FCRNorwaySpruce
{
public:
    explicit FCRNorwaySpruce(AActor* Owner,bool Snow,bool River=false);
    bool Plant(const FVector& Root,double Height,double Seed,double Distance);
    bool Broadleaf(const FVector& Root,double Height,double Seed,double Distance);
    void Install();

private:
    struct FVariant
    {
        UInstancedSkinnedMeshComponent* Component=nullptr;
        double Height=0.;
        TArray<FTransform> Instances;
    };
    bool Winter=false,IsRift=false;
    FVariant Trees[8];
};
