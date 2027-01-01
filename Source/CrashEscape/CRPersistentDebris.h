#pragma once
#include "Components/PrimitiveComponent.h"
namespace CRDebris
{
// Centimetres: scraps clear first; wheels/panels and major fragments last longer.
inline float Lifetime(float Radius,bool Wreck=false)
{
    return Wreck?150.f:Radius<45.f?28.f:Radius<110.f?65.f:110.f;
}
void Schedule(AActor* Actor,float Seconds);
inline void Contacts(UPrimitiveComponent* Body,bool Ready)
{
    // Let pieces separate before enabling contacts with vehicles and each other.
    Body->SetCollisionResponseToChannel(ECC_PhysicsBody,Ready?ECR_Block:ECR_Ignore);
    Body->SetCollisionResponseToChannel(ECC_GameTraceChannel1,Ready?ECR_Block:ECR_Ignore);
    Body->SetCollisionResponseToChannel(ECC_Visibility,Ready?ECR_Block:ECR_Ignore);
    Body->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
    Body->SetMaxDepenetrationVelocity(NAME_None,160);
}
}
