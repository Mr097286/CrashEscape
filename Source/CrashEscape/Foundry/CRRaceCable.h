#pragma once

#include "CoreMinimal.h"

class ACRVehicle;

namespace CRRaceCable
{
    struct FLink
    {
        TWeakObjectPtr<ACRVehicle> Source,Target;
        double Length=0,Age=0;
        bool bCrossed=false;
        FVector LocalA=FVector::ZeroVector,LocalB=FVector::ZeroVector;
        FVector PreviousA=FVector::ZeroVector,PreviousB=FVector::ZeroVector;
        FVector BreakPoint=FVector::ZeroVector;
        double Tension=0;
        bool bBroken=false;
    };

    enum class EState:uint8 { Taut, Slack, Broken, Crossed };
    // Both overloads return world coordinates. Use the link overload to
    // draw the exact two tow points chosen at the moment of attachment.
    FVector Anchor(const ACRVehicle& Car,bool Source);
    FVector Anchor(const FLink& Link,bool Source);
    bool Attach(FLink& Link,ACRVehicle* Source,ACRVehicle* Target);
    EState Step(FLink& Link,TConstArrayView<ACRVehicle*> Cars,float Dt,bool Reel);
}
