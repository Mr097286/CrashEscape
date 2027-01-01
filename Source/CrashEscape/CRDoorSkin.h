#pragma once
#include "CRGame.h"

// Dimensions from the painted side in local centimetres, not the mirror
// or wheel arch bounds. On open cars HandleZ is the upper rail return.
namespace CRDoor
{
struct FDoorSkin
{
    double Width,Height,Rear,Front,HandleZ,BeltZ,SillZ;
};
inline FDoorSkin DoorSkin(ECRVehicleKind Kind)
{
    using K=ECRVehicleKind;
    switch(Kind)
    {
    case K::Hornet:   return { 95.,2.,-42.,59.,21.,40.,-21.};
    case K::Ricochet: return {109.,2.,-47.,56.,42.,56.,-25.};
    case K::Muscle:   return {117.,2.,-39.,48.,30.,49.,-25.};
    case K::Armored: return {134.,3.,-43.,25.,14.,48.,-26.};
    case K::Klin: return {49.,-15.,-35.,44.,-9.,4.,-35.};
    case K::Rocket: return {100.,54.,-57.,69.,75.,95.,24.};
    case K::Barracuda: return {107.,2.,-44.,74.,19.,38.,-27.};
    case K::Vector: return {115.,2.,-43.,50.,26.,43.,-33.};
    case K::Klyk: return {98.,2.,-46.,48.,23.,39.,-35.};
    case K::Bizon: return {101.,2.,-28.,72.,27.,36.,-45.};
    case K::Kometa: return {110.,2.,-45.,65.,19.,41.,-32.};
    case K::Virazh: return {97.,2.,-33.,65.,9.,21.,-28.};
    case K::Forsazh: return {109.,2.,-47.,63.,19.,36.,-42.};
    case K::Tesak: return {86.,-17.,-47.,55.,-6.,7.,-53.};
    case K::Poloz: return {86.,2.,-13.,82.,21.,36.,-32.};
    case K::Baklan: return {77.,2.,-48.,18.,26.,41.,-22.};
    case K::BlackOrangeMuscle: return {95.,-12.,-52.,58.,4.,13.,-45.};
    case K::BlackOrangeMuscle43: return {98.,-9.,-21.,65.,11.,22.,-47.};
    case K::MirageCar: return {90.,-6.,-68.,58.,22.,34.,-43.};
    default: return {};
    }
}
void UpdateFlex(ACRVehicle& Car,float Delta,const FVector& PriorVelocity);
}
