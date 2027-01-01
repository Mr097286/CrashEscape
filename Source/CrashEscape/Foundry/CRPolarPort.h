#pragma once
#include "CoreMinimal.h"

class AActor;
namespace CRPolarPort
{
    double Length();
    FVector Point(double S,double Side=0.,double Up=0.);
    FRotator Rotation(double S);
    double Project(const FVector& P,double& Out);
    void Build(AActor* Owner);
}

