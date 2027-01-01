#pragma once

#include "CoreMinimal.h"

class AActor;
class ACRVehicle;
class UProceduralMeshComponent;

namespace CRPolarSlide
{
    constexpr double SwitchFraction=.418;
    constexpr double ChuteFraction=.496;
    constexpr double SwitchSide=-840.;

    struct FTrail
    {
        TWeakObjectPtr<ACRVehicle> Car;
        FVector Previous=FVector::ZeroVector;
        float At=-1.f;
        int32 LastSlide=0;
    };
    struct FState
    {
        TArray<FTrail> Trails;
        TWeakObjectPtr<UProceduralMeshComponent> Plate,Ready,Armed,Beacon;
        TWeakObjectPtr<UProceduralMeshComponent> Snow[3],Stones,Spray;
        float ArmTime=-1.f,ReleaseTime=-1.f,ReadyAt=0.f;
        int32 Serial=0;
        float NoticeUntil=0.f;
        FString Notice;
        bool bBuilt=false;
#if !UE_BUILD_SHIPPING
        bool bInspectPose=false;
#endif
    };

    /** Current positions and race clock, called once after the field advances. */
    void Build(AActor& Owner,FState& State);
    FString Tick(AActor& Owner,FState& State,TConstArrayView<ACRVehicle*> Cars,ACRVehicle* Human,float Time);
}
