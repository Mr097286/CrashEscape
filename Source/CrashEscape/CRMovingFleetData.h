#pragma once
#include "CRGame.h"
namespace CRMovingFleet {
struct FPart { const TCHAR* Path; FVector Offset; int32 Type; float Radius; };
struct FModel { ECRVehicleKind Kind; const FPart* Parts; int32 Count; FVector Extent; FVector Contacts[4]; float Scale; };
inline const FPart TrapPickupParts[]={
    {TEXT("/Game/Vehicles/MovingFleet/TrapPickup/MF_Body.MF_Body"),FVector(-0.0f,0.0f,0.0f),0,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/TrapPickup/MF_Wheel_0.MF_Wheel_0"),FVector(-152.63999700546265f,-103.9199948310852f,-21.60000056028366f),2,53.40000f},
    {TEXT("/Game/Vehicles/MovingFleet/TrapPickup/MF_Wheel_1.MF_Wheel_1"),FVector(-152.63999700546265f,103.9199948310852f,-21.60000056028366f),2,53.40000f},
    {TEXT("/Game/Vehicles/MovingFleet/TrapPickup/MF_Wheel_2.MF_Wheel_2"),FVector(157.80000686645508f,-103.9199948310852f,-21.60000056028366f),2,53.40000f},
    {TEXT("/Game/Vehicles/MovingFleet/TrapPickup/MF_Wheel_3.MF_Wheel_3"),FVector(157.80000686645508f,103.9199948310852f,-21.60000056028366f),2,53.40000f},
    {TEXT("/Game/Vehicles/MovingFleet/TrapPickup/MF_Guard_5.MF_Guard_5"),FVector(222.00000286102295f,-88.31999897956848f,8.999999612569809f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/TrapPickup/MF_Guard_6.MF_Guard_6"),FVector(222.00000286102295f,88.31999897956848f,8.999999612569809f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/TrapPickup/MF_Guard_7.MF_Guard_7"),FVector(-222.00000286102295f,-88.31999897956848f,8.999999612569809f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/TrapPickup/MF_Guard_8.MF_Guard_8"),FVector(-222.00000286102295f,88.31999897956848f,8.999999612569809f),1,0.00000f}
};
inline const FPart ShieldTruckParts[]={
    {TEXT("/Game/Vehicles/MovingFleet/ShieldTruck/MF_Body.MF_Body"),FVector(-0.0f,0.0f,0.0f),0,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/ShieldTruck/MF_Wheel_0.MF_Wheel_0"),FVector(-169.3750023841858f,-111.12500429153442f,-24.124999344348907f),2,50.87500f},
    {TEXT("/Game/Vehicles/MovingFleet/ShieldTruck/MF_Wheel_1.MF_Wheel_1"),FVector(-169.3750023841858f,111.12500429153442f,-24.124999344348907f),2,50.87500f},
    {TEXT("/Game/Vehicles/MovingFleet/ShieldTruck/MF_Wheel_2.MF_Wheel_2"),FVector(111.50000095367432f,-111.12500429153442f,-24.124999344348907f),2,50.87500f},
    {TEXT("/Game/Vehicles/MovingFleet/ShieldTruck/MF_Wheel_3.MF_Wheel_3"),FVector(111.50000095367432f,111.12500429153442f,-24.124999344348907f),2,50.87500f},
    {TEXT("/Game/Vehicles/MovingFleet/ShieldTruck/MF_Guard_5.MF_Guard_5"),FVector(231.25f,-94.87500190734863f,12.5f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/ShieldTruck/MF_Guard_6.MF_Guard_6"),FVector(231.25f,94.87500190734863f,12.5f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/ShieldTruck/MF_Guard_7.MF_Guard_7"),FVector(-231.25f,-94.87500190734863f,12.5f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/ShieldTruck/MF_Guard_8.MF_Guard_8"),FVector(-231.25f,94.87500190734863f,12.5f),1,0.00000f}
};
inline const FPart MagnetTowParts[]={
    {TEXT("/Game/Vehicles/MovingFleet/MagnetTow/MF_Body.MF_Body"),FVector(-0.0f,0.0f,0.0f),0,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/MagnetTow/MF_Wheel_0.MF_Wheel_0"),FVector(-73.36999773979187f,-102.95000076293945f,-16.70999825000763f),2,58.29000f},
    {TEXT("/Game/Vehicles/MovingFleet/MagnetTow/MF_Wheel_1.MF_Wheel_1"),FVector(-73.36999773979187f,102.95000076293945f,-16.70999825000763f),2,58.29000f},
    {TEXT("/Game/Vehicles/MovingFleet/MagnetTow/MF_Wheel_2.MF_Wheel_2"),FVector(189.07999992370605f,-102.95000076293945f,-16.70999825000763f),2,58.29000f},
    {TEXT("/Game/Vehicles/MovingFleet/MagnetTow/MF_Wheel_3.MF_Wheel_3"),FVector(189.07999992370605f,102.95000076293945f,-16.70999825000763f),2,58.29000f},
    {TEXT("/Game/Vehicles/MovingFleet/MagnetTow/MF_Guard_5.MF_Guard_5"),FVector(217.49999523162842f,-84.0999960899353f,26.499998569488525f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/MagnetTow/MF_Guard_6.MF_Guard_6"),FVector(217.49999523162842f,84.0999960899353f,26.499998569488525f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/MagnetTow/MF_Guard_7.MF_Guard_7"),FVector(-217.49999523162842f,-84.0999960899353f,26.499998569488525f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/MagnetTow/MF_Guard_8.MF_Guard_8"),FVector(-217.49999523162842f,84.0999960899353f,26.499998569488525f),1,0.00000f}
};
inline const FPart RocketVanParts[]={
    {TEXT("/Game/Vehicles/MovingFleet/RocketVan/MF_Body.MF_Body"),FVector(-0.0f,0.0f,0.0f),0,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/RocketVan/MF_Wheel_0.MF_Wheel_0"),FVector(-106.5000057220459f,-93.00000071525574f,-25.7999986410141f),2,49.20000f},
    {TEXT("/Game/Vehicles/MovingFleet/RocketVan/MF_Wheel_1.MF_Wheel_1"),FVector(-106.5000057220459f,93.00000071525574f,-25.7999986410141f),2,49.20000f},
    {TEXT("/Game/Vehicles/MovingFleet/RocketVan/MF_Wheel_2.MF_Wheel_2"),FVector(106.2999963760376f,-93.00000071525574f,-25.7999986410141f),2,49.20000f},
    {TEXT("/Game/Vehicles/MovingFleet/RocketVan/MF_Wheel_3.MF_Wheel_3"),FVector(106.2999963760376f,93.00000071525574f,-25.7999986410141f),2,49.20000f},
    {TEXT("/Game/Vehicles/MovingFleet/RocketVan/MF_Guard_5.MF_Guard_5"),FVector(185.0000023841858f,-80.0000011920929f,-5.000000074505806f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/RocketVan/MF_Guard_6.MF_Guard_6"),FVector(185.0000023841858f,80.0000011920929f,-5.000000074505806f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/RocketVan/MF_Guard_7.MF_Guard_7"),FVector(-185.0000023841858f,-80.0000011920929f,-5.000000074505806f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/RocketVan/MF_Guard_8.MF_Guard_8"),FVector(-185.0000023841858f,80.0000011920929f,-5.000000074505806f),1,0.00000f}
};
inline const FPart FanHoverParts[]={
    {TEXT("/Game/Vehicles/MovingFleet/FanHover/MF_Body.MF_Body"),FVector(-0.0f,0.0f,0.0f),0,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/FanHover/MF_Rotor.MF_Rotor"),FVector(-173.72887134552002f,0.3979325294494629f,60.1442813873291f),3,57.54615f},
    {TEXT("/Game/Vehicles/MovingFleet/FanHover/MF_Guard_2.MF_Guard_2"),FVector(110.00000238418579f,-125.0f,-18.000000715255737f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/FanHover/MF_Guard_3.MF_Guard_3"),FVector(110.00000238418579f,125.0f,-18.000000715255737f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/FanHover/MF_Guard_4.MF_Guard_4"),FVector(-110.00000238418579f,-125.0f,-18.000000715255737f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/FanHover/MF_Guard_5.MF_Guard_5"),FVector(-110.00000238418579f,125.0f,-18.000000715255737f),1,0.00000f}
};
inline const FPart NitroBuggyParts[]={
    {TEXT("/Game/Vehicles/MovingFleet/NitroBuggy/MF_Body.MF_Body"),FVector(-0.0f,0.0f,0.0f),0,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/NitroBuggy/MF_Wheel_0.MF_Wheel_0"),FVector(-80.84999918937683f,-105.59999942779541f,-23.29999953508377f),2,51.70000f},
    {TEXT("/Game/Vehicles/MovingFleet/NitroBuggy/MF_Wheel_1.MF_Wheel_1"),FVector(-80.84999918937683f,105.59999942779541f,-23.29999953508377f),2,51.70000f},
    {TEXT("/Game/Vehicles/MovingFleet/NitroBuggy/MF_Wheel_2.MF_Wheel_2"),FVector(152.90000438690186f,-105.59999942779541f,-23.29999953508377f),2,51.70000f},
    {TEXT("/Game/Vehicles/MovingFleet/NitroBuggy/MF_Wheel_3.MF_Wheel_3"),FVector(152.90000438690186f,105.59999942779541f,-23.29999953508377f),2,51.70000f},
    {TEXT("/Game/Vehicles/MovingFleet/NitroBuggy/MF_Guard_5.MF_Guard_5"),FVector(203.50000858306885f,-91.29999876022339f,1.9999999552965164f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/NitroBuggy/MF_Guard_6.MF_Guard_6"),FVector(203.50000858306885f,91.29999876022339f,1.9999999552965164f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/NitroBuggy/MF_Guard_7.MF_Guard_7"),FVector(-203.50000858306885f,-91.29999876022339f,1.9999999552965164f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/NitroBuggy/MF_Guard_8.MF_Guard_8"),FVector(-203.50000858306885f,91.29999876022339f,1.9999999552965164f),1,0.00000f}
};
inline const FPart WingCoupeParts[]={
    {TEXT("/Game/Vehicles/MovingFleet/WingCoupe/MF_Body.MF_Body"),FVector(-0.0f,0.0f,0.0f),0,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/WingCoupe/MF_Wheel_0.MF_Wheel_0"),FVector(-124.30000305175781f,-95.70000171661377f,-31.00000023841858f),2,44.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/WingCoupe/MF_Wheel_1.MF_Wheel_1"),FVector(-124.30000305175781f,95.70000171661377f,-31.00000023841858f),2,44.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/WingCoupe/MF_Wheel_2.MF_Wheel_2"),FVector(140.79999923706055f,-95.70000171661377f,-31.00000023841858f),2,44.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/WingCoupe/MF_Wheel_3.MF_Wheel_3"),FVector(140.79999923706055f,95.70000171661377f,-31.00000023841858f),2,44.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/WingCoupe/MF_Guard_5.MF_Guard_5"),FVector(203.50000858306885f,-81.40000104904175f,1.9999999552965164f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/WingCoupe/MF_Guard_6.MF_Guard_6"),FVector(203.50000858306885f,81.40000104904175f,1.9999999552965164f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/WingCoupe/MF_Guard_7.MF_Guard_7"),FVector(-203.50000858306885f,-81.40000104904175f,1.9999999552965164f),1,0.00000f},
    {TEXT("/Game/Vehicles/MovingFleet/WingCoupe/MF_Guard_8.MF_Guard_8"),FVector(-203.50000858306885f,81.40000104904175f,1.9999999552965164f),1,0.00000f}
};
inline const FPart RedTricycleParts[]={
    {TEXT("/Game/Vehicles/RedTricycle/SM_Trike_Body.SM_Trike_Body"),FVector(0.00000f,0.00000f,0.00000f),0, 0.00000f},
    {TEXT("/Game/Vehicles/RedTricycle/SM_Trike_Wheel_FL.SM_Trike_Wheel_FL"),FVector(131.69364f,42.53142f,-42.74261f),2, 32.18420f},
    {TEXT("/Game/Vehicles/RedTricycle/SM_Trike_Wheel_FR.SM_Trike_Wheel_FR"),FVector(131.69364f,-42.53140f,-42.74261f),2, 32.17149f},
    {TEXT("/Game/Vehicles/RedTricycle/SM_Trike_Wheel_Rear.SM_Trike_Wheel_Rear"),FVector(-120.24944f,-0.00001f,-32.15246f),2, 44.62657f},
};
inline const FPart KlinParts[]={
    {TEXT("/Game/Vehicles/KlinRaceBuggy/SM_Klin_Body.SM_Klin_Body"),FVector(0.00000f,-0.00000f,0.00000f),0,0.f},
    {TEXT("/Game/Vehicles/KlinRaceBuggy/SM_Klin_Wheel_FL.SM_Klin_Wheel_FL"),FVector(114.85122f,90.72927f,-34.67302f),2,41.10826f},
    {TEXT("/Game/Vehicles/KlinRaceBuggy/SM_Klin_Wheel_FR.SM_Klin_Wheel_FR"),FVector(114.85125f,-90.72924f,-34.67302f),2,41.10826f},
    {TEXT("/Game/Vehicles/KlinRaceBuggy/SM_Klin_Wheel_RL.SM_Klin_Wheel_RL"),FVector(-141.87168f,88.08020f,-30.89643f),2,44.69065f},
    {TEXT("/Game/Vehicles/KlinRaceBuggy/SM_Klin_Wheel_RR.SM_Klin_Wheel_RR"),FVector(-141.87165f,-88.08023f,-30.89643f),2,44.69065f},
};
inline const FPart ArmoredParts[]={
    {TEXT("/Game/Vehicles/ArmoredBuggy/SM_Armored_Body.SM_Armored_Body"),FVector(0.00000f,-0.00000f,0.00000f),0,0.00000f},
    {TEXT("/Game/Vehicles/ArmoredBuggy/SM_Armored_Wheel_FL.SM_Armored_Wheel_FL"),FVector(78.65246f,116.48202f,-23.41934f),2,50.24353f},
    {TEXT("/Game/Vehicles/ArmoredBuggy/SM_Armored_Wheel_FR.SM_Armored_Wheel_FR"),FVector(78.65248f,-116.41742f,-23.41934f),2,50.20862f},
    {TEXT("/Game/Vehicles/ArmoredBuggy/SM_Armored_Wheel_RL.SM_Armored_Wheel_RL"),FVector(-97.83601f,117.17625f,-23.41934f),2,51.55896f},
    {TEXT("/Game/Vehicles/ArmoredBuggy/SM_Armored_Wheel_RR.SM_Armored_Wheel_RR"),FVector(-97.83599f,-117.06226f,-23.41934f),2,51.58066f},
};
inline const FPart MuscleParts[]={
    {TEXT("/Game/Vehicles/MuscleCar/SM_Muscle_Body.SM_Muscle_Body"),FVector(0.00000f,-0.00000f,0.00000f),0,0.00000f},
    {TEXT("/Game/Vehicles/MuscleCar/SM_Muscle_Wheel_FL.SM_Muscle_Wheel_FL"),FVector(113.54887f,98.85876f,-31.29722f),2,43.70278f},
    {TEXT("/Game/Vehicles/MuscleCar/SM_Muscle_Wheel_FR.SM_Muscle_Wheel_FR"),FVector(113.54890f,-98.80896f,-31.29722f),2,43.67553f},
    {TEXT("/Game/Vehicles/MuscleCar/SM_Muscle_Wheel_RL.SM_Muscle_Wheel_RL"),FVector(-106.17026f,102.37126f,-31.29722f),2,43.64396f},
    {TEXT("/Game/Vehicles/MuscleCar/SM_Muscle_Wheel_RR.SM_Muscle_Wheel_RR"),FVector(-106.17024f,-102.28870f,-31.29722f),2,43.68434f},
};
inline const FModel Models[]={
{ECRVehicleKind::Muscle,MuscleParts,UE_ARRAY_COUNT(MuscleParts),FVector(195.00000f,136.20269f,75.00000f),{FVector(113.54887f,98.85876f,-75.00000f),FVector(113.54890f,-98.80896f,-74.97275f),FVector(-106.17026f,102.37126f,-74.94118f),FVector(-106.17024f,-102.28870f,-74.98156f)},1.f},
{ECRVehicleKind::Armored,ArmoredParts,UE_ARRAY_COUNT(ArmoredParts),FVector(182.56f,138.44f,75.f),{FVector(78.65246f,116.48202f,-73.66287f),FVector(78.65248f,-116.41742f,-73.62796f),FVector(-97.83601f,117.17625f,-74.97830f),FVector(-97.83599f,-117.06226f,-75.00000f)},1.f},
{ECRVehicleKind::Klin,KlinParts,UE_ARRAY_COUNT(KlinParts),FVector(210.00000f,118.85550f,75.00000f),{FVector(114.85122f,90.72927f,-74.99999f),FVector(114.85125f,-90.72924f,-74.99999f),FVector(-141.87168f,88.08020f,-74.44792f),FVector(-141.87165f,-88.08023f,-74.44792f)},1.f},

{ECRVehicleKind::Tricycle,RedTricycleParts,UE_ARRAY_COUNT(RedTricycleParts),FVector(158,47,75),{FVector(131.69364f,42.53142f,-74.06728f),FVector(131.69364f,-42.53140f,-74.11685f),FVector(-120.24944f,-0.00001f,-74.99999f),FVector::ZeroVector},1.f},

{ECRVehicleKind::Trap,TrapPickupParts,UE_ARRAY_COUNT(TrapPickupParts),FVector(252.00000f,133.15200f,75.00000f),{FVector(-152.63999f,-103.92000f,-75.00000f),FVector(-152.63999f,103.92000f,-75.00000f),FVector(157.80001f,-103.92000f,-75.00000f),FVector(157.80001f,103.92000f,-75.00000f)},1.200f},
{ECRVehicleKind::Shield,ShieldTruckParts,UE_ARRAY_COUNT(ShieldTruckParts),FVector(262.50000f,142.30000f,75.00000f),{FVector(-169.37500f,-111.12500f,-75.00000f),FVector(-169.37500f,111.12500f,-75.00000f),FVector(111.50000f,-111.12500f,-75.00000f),FVector(111.50000f,111.12500f,-75.00000f)},1.250f},
{ECRVehicleKind::Magnet,MagnetTowParts,UE_ARRAY_COUNT(MagnetTowParts),FVector(304.50000f,131.54400f,75.00000f),{FVector(-73.37000f,-102.95000f,-75.00000f),FVector(-73.37000f,102.95000f,-75.00000f),FVector(189.08000f,-102.95000f,-75.00000f),FVector(189.08000f,102.95000f,-75.00000f)},1.450f},
{ECRVehicleKind::Rocket,RocketVanParts,UE_ARRAY_COUNT(RocketVanParts),FVector(210.00000f,119.68000f,75.00000f),{FVector(-106.50001f,-93.00000f,-75.00000f),FVector(-106.50001f,93.00000f,-75.00000f),FVector(106.30000f,-93.00000f,-75.00000f),FVector(106.30000f,93.00000f,-75.00000f)},1.000f},
{ECRVehicleKind::Hover,FanHoverParts,UE_ARRAY_COUNT(FanHoverParts),FVector(210.00000f,139.40000f,75.00000f),{FVector(-140.00000f,105.00000f,-75.00000f),FVector(-140.00000f,-105.00000f,-75.00000f),FVector(140.00000f,105.00000f,-75.00000f),FVector(140.00000f,-105.00000f,-75.00000f)},1.000f},
{ECRVehicleKind::Nitro,NitroBuggyParts,UE_ARRAY_COUNT(NitroBuggyParts),FVector(231.00000f,132.39600f,75.00000f),{FVector(-80.85000f,-105.60000f,-75.00000f),FVector(-80.85000f,105.60000f,-75.00000f),FVector(152.90000f,-105.60000f,-75.00000f),FVector(152.90000f,105.60000f,-75.00000f)},1.100f},
{ECRVehicleKind::Wing,WingCoupeParts,UE_ARRAY_COUNT(WingCoupeParts),FVector(231.00000f,118.03000f,75.00000f),{FVector(-124.30000f,-95.70000f,-75.00000f),FVector(-124.30000f,95.70000f,-75.00000f),FVector(140.80000f,-95.70000f,-75.00000f),FVector(140.80000f,95.70000f,-75.00000f)},1.100f},
};
#include "CRIntegratedFleet.inl"
// Playable roster is independent of archived assets and stable save/network IDs.
inline const FModel ActiveModels[]={IntegratedModels[0],IntegratedModels[3],IntegratedModels[5],IntegratedModels[13],IntegratedModels[9],IntegratedModels[11],IntegratedModels[12],IntegratedModels[14],IntegratedModels[15],IntegratedModels[16],IntegratedModels[17],IntegratedModels[18],IntegratedModels[19],IntegratedModels[20],IntegratedModels[21],IntegratedModels[22],IntegratedModels[23],IntegratedModels[24],IntegratedModels[25]};
bool IsSelectable(int32 Kind);

inline const FModel* Find(ECRVehicleKind Kind){for(const auto& M:IntegratedModels)if(M.Kind==Kind)return &M;for(const auto& M:Models)if(M.Kind==Kind)return &M;return nullptr;}
}
