#pragma once
#include "CRGame.h"

// Units: centimetres, seconds and kilograms; tyre forces use Chaos kg*cm/s^2.
namespace CRTyreDynamics
{
struct FSetup { float Sag, BumpDamping, ReboundDamping, FrontDrive, SteeringRate, LoadSensitivity; };
inline FSetup Setup(ECRVehicleKind K)
{
    switch(K)
    {
    case ECRVehicleKind::Baklan: return {24,.98f,2.18f,.54f,122,.15f};
    case ECRVehicleKind::Poloz: return {24,.98f,2.18f,.54f,122,.15f};
    case ECRVehicleKind::Tesak: return {24,.97f,2.16f,.56f,122,.15f};
    case ECRVehicleKind::Forsazh: return {23,.96f,2.12f,.54f,126,.14f};
    case ECRVehicleKind::Virazh: return {22,.98f,2.15f,.43f,130,.14f};
    case ECRVehicleKind::Kometa: return {27,.93f,2.15f,.47f,112,.14f};
    case ECRVehicleKind::Bizon: return {24,.90f,2.06f,.47f,106,.14f};
    case ECRVehicleKind::Klyk: return {18.5f,.87f,2.05f,.18f,119,.14f};
    case ECRVehicleKind::Ricochet: return {19.5f,.90f,2.f,.25f,120,.14f};
    case ECRVehicleKind::Hornet: return {19,.88f,2.f,.24f,120,.14f};
    case ECRVehicleKind::MirageCar:
    case ECRVehicleKind::Vector: return {19,.87f,2.0f,.25f,120,.14f};
    case ECRVehicleKind::Barracuda: return {18,.86f,1.95f,.25f,115,.14f};
    case ECRVehicleKind::Muscle: return {18,.82f,1.85f,0,110,.14f};
    case ECRVehicleKind::Klin: return {17,.86f,2.10f,.35f,130,.12f};
    case ECRVehicleKind::Nitro: return {24,.82f,1.85f,.35f,118,.13f};
    case ECRVehicleKind::Tricycle: return {21,.86f,2.30f,0,120,.14f};
    case ECRVehicleKind::Jumper: return {30,.85f,1.85f,.5f,102,.12f};
    case ECRVehicleKind::Rocket: return {24,.90f,2.05f,.45f,98,.16f};
    case ECRVehicleKind::Magnet: return {26,.94f,2.15f,.5f,92,.16f};
    case ECRVehicleKind::Trap: return {26,.90f,2.00f,.5f,100,.14f};
    case ECRVehicleKind::Armored: return {24,.90f,2.50f,.5f,98,.15f};
    case ECRVehicleKind::Bike: return {21,.84f,1.85f,.5f,132,.12f};
    case ECRVehicleKind::Wing: return {18,.86f,2.10f,.4f,125,.12f};
    case ECRVehicleKind::Shield: return {26,.96f,2.20f,.5f,88,.16f};
    case ECRVehicleKind::Ram: return {24,.96f,2.25f,.5f,84,.16f};
    default: return {24,.88f,1.85f,.5f,90,.12f};
    }
}
inline float Steering(float CentreAngle, const FVector& Wheel, float Wheelbase)
{
    if(Wheel.X<=0||FMath::Abs(CentreAngle)<.01f)return 0;
    const float Radius=Wheelbase/FMath::Tan(FMath::DegreesToRadians(FMath::Abs(CentreAngle)));
    // Inner front wheel turns more than the outer front wheel (Ackermann).
    return FMath::Sign(CentreAngle)*FMath::RadiansToDegrees(FMath::Atan(Wheelbase/FMath::Max(Wheelbase*.5f,Radius-FMath::Sign(CentreAngle)*Wheel.Y)));
}
inline FVector CombinedForce(const FVector& Demand,float Limit)
{
    // Smooth brush-tyre saturation, preserving direction and a shared friction budget.
    const float Size=Demand.Size();if(Size<.001f||Limit<.001f)return FVector::ZeroVector;
    const float Ratio=Size/Limit;
    const float Force=Ratio<3.f?Limit*(Ratio-Ratio*Ratio/3.f+Ratio*Ratio*Ratio/27.f):Limit;
    return Demand*(Force/Size);
}
inline FVector ControlledForce(const FVector& Forward,const FVector& Side,float Drive,float Corner,float Limit)
{
    if(Limit<.001f)return FVector::ZeroVector;
    // Traction control/ABS reserve the grip required to steer BEFORE requesting
    // axle torque. All forces remain inside the same physical friction circle.
    const float E=FMath::Exp(-2.f*FMath::Abs(Corner)/(Limit*.94f));
    const float Fy=Limit*.94f*FMath::Sign(Corner)*(1.f-E)/(1.f+E);
    const float LongLimit=.94f*FMath::Sqrt(FMath::Max(0.f,Limit*Limit-Fy*Fy));
    return Side*Fy+Forward*FMath::Clamp(Drive,-LongLimit,LongLimit);
}
inline FVector BrakeForce(const FVector& Forward,const FVector& Side,float Brake,float Corner,float Limit)
{
    if(Limit<.001f)return FVector::ZeroVector;
    // ABS leaves lateral authority while guaranteeing braking at full steering.
    // The previous lateral-first allocation could consume almost all tyre grip.
    // Reserve more cornering force only when a real lateral demand exists.
    // Straight-line emergency stopping retains the full braking allocation.
    const float BrakeShare=FMath::Lerp(.86f,.74f,FMath::SmoothStep(.20f,.75f,FMath::Abs(Corner)/Limit));
    const float Fx=FMath::Clamp(Brake,-Limit*BrakeShare,Limit*BrakeShare);
    const float SideLimit=FMath::Sqrt(FMath::Max(0.f,Limit*Limit-Fx*Fx));
    return Forward*Fx+Side*FMath::Clamp(Corner,-SideLimit,SideLimit);
}
inline float COMOffset(ECRVehicleKind K)
{
    return K==ECRVehicleKind::Hover?-40.f:K==ECRVehicleKind::Ram?-30.f:K==ECRVehicleKind::Tricycle?-45.f:-18.f;
}
}
