#pragma once

#include "CoreMinimal.h"

class AActor;
class UStaticMesh;

// One static, non-colliding batch per course. Anchors are in course-local cm.
class FCRStreetLamps
{
public:
    FCRStreetLamps();
    bool Place(FVector Base,FVector Inward,double LensHeight,FVector& Lens);
    void Install(AActor* Owner,float CullDistance);

private:
    UStaticMesh* Mesh=nullptr;
    TArray<FTransform> Instances;
};
