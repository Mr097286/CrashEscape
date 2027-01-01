#pragma once
#include "CRBowl.h"
namespace CRSpawnLayout
{
    constexpr int32 CarCount=24;
    constexpr int32 PlayerCount=15;
    constexpr float CarRadius=4600.f;
    constexpr float PlayerRadius=5050.f;
    inline FVector Ring(float Radius,float Angle,float Height)
    {
        FVector P(Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle),0);
        P.Z=ACRBowl::HeightAt(P)+Height;return P;
    }
    constexpr float CarInset=2900.f;
    inline FVector Car(int32 Slot){return ACRBowl::PointOnPerimeter(2*PI*Slot/CarCount,CarInset)+FVector(0,0,90);}
    inline FVector Player(int32 Slot,int32 Count=PlayerCount)
    {
        // Keep the fallback start beside an actual car slot, including corners
        // where evenly spaced angles otherwise leave a long empty walk.
        const int32 CarSlot=FMath::RoundToInt(float(Slot)*CarCount/FMath::Max(1,Count));
        return ACRBowl::PointOnPerimeter(2*PI*CarSlot/CarCount,CarInset-400.f)+FVector(0,0,110);
    }
    inline FRotator FacingCentre(const FVector& P){return FVector(-P.X,-P.Y,0).Rotation();}
}
