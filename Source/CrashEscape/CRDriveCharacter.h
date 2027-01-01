#pragma once
#include "CRGame.h"

// Dynamic response around the established mass, gearing, engine curve and
// tyre budget. Indexed by actual body, including variants sharing a drivetrain.
namespace CRDriveCharacter
{
struct FTune
{
    float Spool,Launch,Mid,Brake,Drag; // pedal rate, torque curve, service brake, lift-off
    float Rack,Arc,Curve,Rear;         // response time, corner budget, input shaping, rear corner stiffness
    float Front=-1.f;                  // optional front share for variant drivelines
};

inline FTune For(ECRVehicleKind Kind)
{
    using K=ECRVehicleKind;
    switch(Kind)
    {
        //                    spool launch mid  brake drag  rack   arc  curve  rear
        case K::Klin:       return {1.17f,1.08f,1.02f,1.13f,1.08f, .82f,1.00f,.04f,1.02f}; // light, direct
        case K::Armored:    return { .91f,1.04f, .98f,1.07f,1.14f,1.09f,.95f,.14f,1.06f}; // short AWD
        case K::Rocket:     return { .92f,1.01f,1.01f,1.02f,1.15f,1.17f,.91f,.20f,1.07f}; // tall van
        case K::Muscle:     return {1.03f,1.06f, .98f,1.05f,1.07f,1.04f,.99f,.10f,.98f}; // rear drive
        case K::Barracuda:  return { .96f, .96f,1.09f,1.09f, .87f, .96f,.96f,.14f,1.03f}; // long pull
        case K::Vector:     return {1.10f,1.01f,1.04f,1.11f, .94f, .86f,.99f,.06f,1.04f};
        case K::Hornet:     return {1.15f,1.09f, .96f,1.09f,1.11f, .85f,.97f,.08f, .99f}; // sprint
        case K::Ricochet:   return { .92f, .95f,1.08f,1.06f, .91f, .92f,1.00f,.03f, .97f}; // rotates sooner
        case K::Klyk:       return {1.07f,1.05f, .97f,1.04f,1.06f,1.02f,.95f,.09f, .98f};
        case K::Bizon:      return { .84f,1.02f, .95f,1.02f,1.22f,1.20f,.90f,.22f,1.08f}; // settled at speed
        case K::Kometa:     return { .94f, .94f,1.10f,1.08f, .85f, .93f,.97f,.11f,1.04f};
        case K::Virazh:     return {1.12f,1.02f,1.03f,1.14f, .98f, .81f,1.00f,.05f,1.03f};
        case K::Forsazh:    return {1.16f,1.10f, .97f,1.10f,1.08f, .93f,.95f,.12f,1.00f};
        case K::Tesak:      return {1.04f,1.06f, .96f,1.08f,1.12f,1.01f,.97f,.11f,1.02f};
        case K::Poloz:      return { .95f, .99f,1.03f,1.05f, .95f,1.08f,.94f,.16f,1.05f};
        case K::Baklan:     return { .87f, .96f,1.06f,1.03f,1.18f,1.16f,.92f,.19f,1.08f};
        case K::BlackOrangeMuscle:   return { .86f,1.01f,1.05f,1.03f,1.20f,1.17f,.89f,.19f,1.07f,.15f};
        case K::BlackOrangeMuscle43: return {1.14f,1.09f,1.02f,1.12f,1.03f, .90f,.99f,.07f,1.00f,.31f};
        case K::MirageCar:  return { .88f, .96f,1.07f,1.06f, .84f,1.05f,.96f,.15f,1.06f,.34f};
        default:            return {1.f,1.f,1.f,1.f,1.f,1.f,1.f,0.f,1.f};
    }
}

// Shape the useful range only. Leave reverse, hill starts and terminal
// speed under their original limits. All torque still goes via the tyres.
inline float TorqueScale(const FTune& Tune,float Speed,float Ceiling,float Slope)
{
    const float MidRange=FMath::SmoothStep(400.f,1380.f,Speed);
    const float Cruise=FMath::SmoothStep(.52f*Ceiling,.79f*Ceiling,Speed);
    const float Grade=FMath::SmoothStep(.045f,.18f,FMath::Abs(Slope));
    return FMath::Lerp(FMath::Lerp(Tune.Launch,Tune.Mid,MidRange),1.f,FMath::Max(Cruise,Grade));
}
}
