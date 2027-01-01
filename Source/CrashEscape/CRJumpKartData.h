#pragma once
#include "CoreMinimal.h"
// Generated from the user GLB partition and verified UE import bounds.
namespace CRJumpKart
{
struct FPart { const TCHAR* Name; FVector Offset; int32 Stage; float MinZ; };
inline const FPart Parts[]={
    {TEXT("UK_Core"),FVector(0.00000f,-0.00000f,0.00000f),0,32.76317f},
    {TEXT("UK_Roof"),FVector(-56.94177f,0.47791f,187.85648f),0,-23.18561f},
    {TEXT("UK_Wheel_FL"),FVector(119.25763f,121.46610f,-17.20000f),4,-57.96677f},
    {TEXT("UK_Wheel_RL"),FVector(-125.66221f,121.46610f,-14.30000f),4,-60.87854f},
    {TEXT("UK_Wheel_FR"),FVector(119.25763f,-121.46610f,-17.20000f),4,-57.96677f},
    {TEXT("UK_Wheel_RR"),FVector(-125.66221f,-121.46610f,-14.30000f),4,-60.87854f},
    {TEXT("UK_Spring_FL"),FVector(119.28053f,108.47048f,38.15000f),0,-55.35001f},
    {TEXT("UK_Spring_RL"),FVector(-125.63801f,108.46558f,42.60000f),0,-56.89999f},
    {TEXT("UK_Spring_FR"),FVector(119.28053f,-108.52952f,38.15000f),0,-55.35001f},
    {TEXT("UK_Spring_RR"),FVector(-125.63801f,-108.53442f,42.60000f),0,-56.89999f},
    {TEXT("UK_Bumper_Front"),FVector(192.48559f,0.44094f,43.82863f),1,-24.31895f},
    {TEXT("UK_Bumper_Rear"),FVector(-193.22698f,-0.09244f,55.17753f),1,-20.62902f},
    {TEXT("UK_Mirror_L"),FVector(48.12981f,108.82039f,123.57872f),1,-17.97196f},
    {TEXT("UK_Door_L"),FVector(-2.07258f,103.42860f,73.75324f),0,-36.20629f},
    {TEXT("UK_Fender_FL"),FVector(123.83850f,90.67701f,74.64390f),0,-38.88737f},
    {TEXT("UK_Fender_RL"),FVector(-132.14132f,93.13317f,88.66570f),0,-32.94831f},
    {TEXT("UK_Mirror_R"),FVector(48.09809f,-108.64624f,121.25704f),1,-20.74808f},
    {TEXT("UK_Door_R"),FVector(0.37417f,-103.20634f,75.92152f),0,-39.26790f},
    {TEXT("UK_Fender_FR"),FVector(126.50014f,-90.86457f,72.96126f),0,-36.77539f},
    {TEXT("UK_Fender_RR"),FVector(-133.78035f,-91.36683f,86.65909f),0,-34.90678f},
    {TEXT("UK_Hood"),FVector(126.94070f,-0.69070f,110.78069f),0,-26.70239f},
    {TEXT("UK_Front_Clip"),FVector(169.82119f,0.52087f,91.82894f),0,-23.22819f},
    {TEXT("UK_Rear_Clip"),FVector(-187.20744f,-0.28616f,95.34693f),0,-37.82741f},
};
inline constexpr int32 WheelIndices[]={2,3,4,5};
static_assert(UE_ARRAY_COUNT(Parts)<=32);
}
