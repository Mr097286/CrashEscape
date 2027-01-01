#pragma once
#include "CoreMinimal.h"
namespace CRSurface
{
    enum EType:uint8 {Asphalt,Dirt,Mud,Grass,Rubber};
    struct FResponse {float Grip,SideGrip,Rolling;};
    EType At(const FHitResult& Hit);
    FResponse Response(EType Type);
    // Energy spent breaking a light obstacle; never create forward energy.
    float BreakSpeed(float Speed,float Mass,bool Tree);
}
