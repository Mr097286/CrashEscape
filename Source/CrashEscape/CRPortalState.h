#pragma once
#include "CoreMinimal.h"
#include "CRPortalState.generated.h"

// One replicated snapshot lets late/relevant observers reconstruct the same descent.
USTRUCT()
struct FCRPortalState
{
    GENERATED_BODY()
    UPROPERTY() bool Active=false;
    UPROPERTY() bool Completed=false;
    UPROPERTY() float Started=0;
    UPROPERTY() float Depth=400;
    UPROPERTY() float Seconds=.68f;
    UPROPERTY() FTransform Start;
    UPROPERTY() FVector Center=FVector::ZeroVector;
    UPROPERTY() FVector Normal=FVector::UpVector;
    UPROPERTY() FVector Destination=FVector::ZeroVector;
    UPROPERTY() FVector Velocity=FVector::ZeroVector;
    static constexpr float Duration=.68f;
    static float TimeForSpeed(float Speed){return FMath::Lerp(Duration,.42f,FMath::Clamp(Speed/3200.f,0.f,1.f));}
    FVector PositionAt(float Age) const
    {
        const float T=FMath::Clamp(Age,0.f,Seconds),A=FMath::Clamp(T/Seconds,0.f,1.f);
        const FVector Origin=Start.GetLocation(),V=FVector::VectorPlaneProject(Velocity,Normal);
        // Integrate the incoming velocity before bending down into the aperture.
        // Unlike a centre lerp this starts with the car's actual travel direction.
        const float Tau=FMath::Clamp(150.f/FMath::Max(1.f,float(V.Size())),.025f,.14f);
        const FVector Drift=V*(Tau*(1-FMath::Exp(-T/Tau)));
        const FVector Pull=FVector::VectorPlaneProject(Center-Origin,Normal);
        const float Bend=A*A*(3-2*A);
        return Origin+Drift+(Pull-Drift)*Bend*.96f-Normal*(Depth*FMath::Pow(A,1.35f));
    }
};
