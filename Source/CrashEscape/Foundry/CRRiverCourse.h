#pragma once
#include "CoreMinimal.h"

class AActor;
namespace CRRiverCourse
{
    double Length();
    double WaterHeightCM(const FVector& Position);
    FVector Point(double DistanceCM,double OffsetRightCM=0.,double UpCM=0.);
    FRotator Rotation(double DistanceCM);
    double Project(const FVector& Position,double& OutRightCM);
    // Visuals only. The shared road builder provides deck and collision.
    void Build(AActor* Owner);
}

