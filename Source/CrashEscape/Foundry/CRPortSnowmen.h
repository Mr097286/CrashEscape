#pragma once
#include "CoreMinimal.h"

class AActor;
class ACRVehicle;
class UProceduralMeshComponent;

namespace CRPortSnowmen
{
    struct FThrower
    {
        TWeakObjectPtr<UProceduralMeshComponent> Arm,Shot,Powder;
        TWeakObjectPtr<ACRVehicle> Target;
        FVector Shoulder=FVector::ZeroVector,Release=FVector::ZeroVector,Aim=FVector::ZeroVector;
        FVector Burst=FVector::ZeroVector,PreviousVehicle=FVector::ZeroVector;
        FQuat Frame=FQuat::Identity;
        float WindupAt=-1.f,FlightAt=-1.f,BurstAt=-1.f,ReadyAt=0.f;
        double LastFraction=0.;
    };
    struct FState
    {
        FThrower Crew[2];
        bool bBuilt=false;
    };
    void Build(AActor& Owner,FState& State);
    void Tick(AActor& Owner,FState& State,TConstArrayView<ACRVehicle*> Cars,float Time);
}
