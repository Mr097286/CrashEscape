#pragma once
#include "CRGame.h"

// Uniform assembly size: body, wheels, attachment points and collision inherit it.
// Keep source mesh/UV coordinates unchanged, including cosmetic paint masks.
namespace CRVehicleSize
{
 inline float Scale(int32 Kind)
 {
  const auto Vehicle=ECRVehicleKind(Kind);
  if(Vehicle==ECRVehicleKind::Rocket)return 1.16f;
  if(Vehicle==ECRVehicleKind::MirageCar)return 1.26f;
  if(Vehicle==ECRVehicleKind::BlackOrangeMuscle||Vehicle==ECRVehicleKind::BlackOrangeMuscle43)return 1.20f;
  if(Vehicle>=ECRVehicleKind::Muscle&&Vehicle<=ECRVehicleKind::Baklan)return 1.20f;
  return 1.f;
 }
 inline bool Enlarged(int32 Kind){return Scale(Kind)>1.f;}
}
