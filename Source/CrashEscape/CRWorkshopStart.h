#pragma once

#include "CoreMinimal.h"
#include "Engine/World.h"

class ACRVehicle;
namespace CRWorkshopStart
{
    constexpr int32 Gates=5, Lanes=3, Starters=Gates*Lanes, Spares=16;
    constexpr double RadiusX=8000., RadiusY=6000., Spacing=540., Setback=1400.;
    constexpr double Arc=2.*UE_DOUBLE_PI/Gates;
    inline bool Active(const UWorld* W){return W&&W->GetMapName().EndsWith(TEXT("MountainWorkshop"));}
    inline FVector Perimeter(double A){return FVector(RadiusX*FMath::Cos(A),RadiusY*FMath::Sin(A),0.);}
    // All geometry and drivers use the same local +X (inward) and +Y (right).
    inline FTransform Gate(int32 Index)
    {
        const FVector P=Perimeter(Index*Arc);
        return FTransform((-P).Rotation(),P);
    }
    inline FTransform Slot(int32 Index)
    {
        FTransform T=Gate(Index/Lanes);
        T.SetLocation(T.TransformPosition(FVector(-Setback,(Index%Lanes-1)*Spacing,0.)));
        return T;
    }
    inline FTransform Driver(int32 Index)
    {
        FTransform T=Slot(Index);
        T.SetLocation(T.TransformPosition(FVector(-390.,0.,112.)));
        return T;
    }
    inline const FName GridTag(TEXT("CR_WorkshopGrid"));
    FTransform Reserve(int32 Index);
    void SpawnFleet(UWorld* W);
    bool EntryTarget(const FVector& P,FVector& Aim);
    bool Crossing(const FVector& P,const FVector& Goal,FVector& Aim);
    double Edge(const FVector& P);
    bool StartDrive(ACRVehicle& V,FVector& Aim);
    void PlanTour(const FVector& P,int32 Direction,TArray<FVector>& Waypoints,bool ReturnJump=false);
}
