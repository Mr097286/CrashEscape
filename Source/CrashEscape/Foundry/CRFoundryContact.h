#pragma once
#include "CoreMinimal.h"
#include "CRFoundryRules.h"

namespace CRFoundryContact
{
    // Geometry is in the mechanism frame. Positive Y is the bypass lane.
    constexpr double PressLift=467., ArmRetraction=1120., WarningSeconds=.96;
    constexpr double WidthScale(bool River){return River?1.25:1.28;}
    constexpr double Edge(int32 Type,double Q,double Scale)
    {
        return Type==2?(122.-ArmRetraction*(1.-Q))*Scale:114.*Scale;
    }
    enum class ESignal : uint8 { Pass,Warning,Stop };
    ESignal State(const CRFoundryRules::FTrap& Trap,float Clock,double Q);

    // From/To are relative to the machine in road-local axes. Its body and
    // the car are swept over the same interval. An empty interval is a miss.
    bool Sweep(int32 Site,bool River,bool Polar,float Clock,float Dt,
        const FVector& From,const FVector& To,const FVector& Half,double& OutStroke);
}
