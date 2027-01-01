#pragma once
#include "CoreMinimal.h"

enum class ECRBotStyle : uint8 { Rammer, Flanker, Survivor };
enum class ECRBotIntent : uint8 { Travel, Pursue, Flank, Withdraw, Repair, Regroup };

// Local camera response only: a short directional jolt with a damped return.
// Exact oscillator integration keeps the response consistent at 30/60/120 fps.
struct FCRContactCamera
{
    FVector2D Angle=FVector2D::ZeroVector,Velocity=FVector2D::ZeroVector;
    void Add(float Strength,const FVector& LocalFrom)
    {
        if(!FMath::IsFinite(Strength)||LocalFrom.ContainsNaN())return;
        const float S=FMath::Clamp(Strength,0.f,1.5f);
        Velocity=(Velocity+FVector2D(-LocalFrom.X,LocalFrom.Y*.8f)*S*75).GetClampedToMaxSize(105);
    }
    void Step(float Delta)
    {
        const float Dt=FMath::Clamp(Delta,0.f,.25f),Decay=FMath::Exp(-12*Dt),C=FMath::Cos(24*Dt),S=FMath::Sin(24*Dt);
        const FVector2D B=(Velocity+Angle*12)/24,Next=Angle*C+B*S;
        Velocity=(Next*-12+Angle*(-24*S)+B*(24*C))*Decay;Angle=Next*Decay;
    }
    FRotator Rotation(float Amount) const
    {const float A=FMath::Clamp(Amount,0.f,1.f);return FRotator(Angle.X*A,0,Angle.Y*A);}
};
