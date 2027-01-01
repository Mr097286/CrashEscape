#pragma once
#include "CRGame.h"

// Per-vehicle balance shared by the physical drivetrain and garage statistics.
// Acceleration is in cm/s^2; mass is in kg. Abilities/damage remain separate.
struct FCRDriveProfile
{
    float Mass, Launch, ShiftSeconds, Agility, SteeringResponse, Brake, MaxKmh, Durability;
    float GearLimit[6];
};
namespace CRDriveProfiles
{
inline int TuningIndex(ECRVehicleKind Kind)
{
    if(Kind==ECRVehicleKind::MirageCar)
        return int(ECRVehicleKind::Vector);
    if(Kind==ECRVehicleKind::BlackOrangeMuscle||Kind==ECRVehicleKind::BlackOrangeMuscle43)
        return int(ECRVehicleKind::Muscle);
    return FMath::Min(int(Kind),int(ECRVehicleKind::Baklan));
}

// Separate throttle take-up, engine inertia and torque shape from the speed
// governor. Heavy drivetrains pull at low revs; racing engines respond faster.
struct FEngine { float ThrottleRate, FlywheelResponse, PeakRev, LowTorque, HighTorque, HighSpeedPull, CoastDrag; };
inline const FEngine& Engine(ECRVehicleKind Kind)
{
    static constexpr FEngine Profiles[]={
        {5.4f,11.f,.62f,.83f,.96f,1720.f,.065f}, // Nitro
        {4.f,8.f,.55f,.82f,.90f,1600.f,.075f},   // Rocket
        {3.2f,6.2f,.44f,.91f,.87f,1490.f,.095f}, // Trap
        {5.f,10.f,.57f,.87f,.94f,1640.f,.070f},  // Jumper
        {6.5f,13.f,.70f,.80f,.98f,1780.f,.060f}, // Bike
        {3.6f,7.f,.48f,.90f,.90f,1580.f,.060f},  // Hover
        {2.8f,5.2f,.38f,.97f,.84f,1390.f,.105f}, // Shield
        {3.f,5.8f,.41f,.94f,.85f,1440.f,.100f},  // Magnet
        {2.6f,4.8f,.36f,.96f,.90f,1600.f,.110f}, // Ram
        {5.8f,12.f,.66f,.82f,.98f,1790.f,.060f}, // Wing
        {6.f,12.f,.65f,.83f,.97f,1740.f,.060f},  // Tricycle
        {6.2f,12.5f,.68f,.81f,.99f,1820.f,.058f},// Klin
        {3.8f,7.f,.46f,.93f,.90f,1580.f,.090f},  // Armored
        {5.6f,9.8f,.44f,1.04f,.90f,1650.f,.083f},  // Muscle
        {4.25f,8.8f,.66f,.79f,1.04f,2020.f,.072f}, // Barracuda
        {5.8f,11.f,.60f,.90f,.98f,1790.f,.068f}, // Vector
        {5.6f,10.8f,.56f,.92f,.97f,1780.f,.072f}, // Hornet
        {5.4f,10.5f,.60f,.93f,.97f,1800.f,.074f}, // Ricochet
        {5.5f,10.8f,.55f,.96f,.95f,1760.f,.073f}, // Klyk
        {4.9f,9.5f,.54f,1.07f,.91f,1620.f,.076f}, // Bizon
        {5.2f,10.7f,.51f,1.14f,1.f,1480.f,.072f}, // Kometa
        {5.7f,10.9f,.49f,1.15f,1.02f,1540.f,.070f}, // Virazh GT
        {5.6f,10.5f,.51f,1.14f,.99f,1500.f,.074f}, // Forsazh
        {5.2f,10.f,.50f,1.08f,.96f,1650.f,.074f}, // Tesak
        {5.1f,10.f,.50f,1.10f,.95f,1630.f,.076f}, // Poloz
        {4.9f,9.7f,.49f,1.12f,.94f,1610.f,.078f}, // Baklan
    };
    static_assert(UE_ARRAY_COUNT(Profiles)==int(ECRVehicleKind::Baklan)+1);
    return Profiles[TuningIndex(Kind)];
}
// Lateral tyre response and yaw assistance are separate from engine power.
// A hovercraft retains lateral momentum; heavier bodies take longer to turn.
struct FHandling { float Lateral, Rear, Yaw, HandbrakeGrip, Recovery, EnginePitch; };
inline const FHandling& Handling(ECRVehicleKind Kind)
{
    static constexpr FHandling Profiles[]={
        {1.00f,.98f,18.f,0.70f,.48f,1.05f}, // Nitro
        {1.04f,1.f,15.f,0.78f,.46f,.92f}, // Rocket
        {1.03f,1.04f,14.f,0.80f,.44f,.86f}, // Trap
        {1.02f,1.f,18.f,0.76f,.48f,1.08f}, // Jumper
        {.98f,1.02f,19.f,0.82f,.62f,1.24f}, // Bike
        {.91f,1.02f,12.f,0.72f,.62f,.86f}, // Hover
        {1.12f,1.06f,11.f,0.88f,.38f,.78f}, // Shield
        {1.09f,1.04f,12.f,0.84f,.42f,.83f}, // Magnet
        {1.14f,1.07f,10.f,0.90f,.36f,.72f}, // Ram
        {1.02f,.98f,17.f,0.74f,.50f,1.10f}, // Wing
        {.96f,.94f,14.f,0.80f,.58f,1.16f}, // Tricycle
        {1.09f,1.02f,19.f,0.76f,.48f,1.12f}, // Klin
        {1.08f,1.06f,14.f,0.86f,.42f,.88f}, // Armored
        {1.09f,1.10f,15.5f,.78f,.44f,.87f}, // Muscle
        {1.10f,1.04f,19.f,.63f,.48f,.98f}, // Barracuda
        {1.10f,1.02f,19.f,.76f,.50f,1.07f}, // Vector
        {1.08f,1.03f,18.f,.74f,.51f,1.04f}, // Hornet
        {1.08f,1.04f,18.5f,.73f,.52f,1.06f}, // Ricochet
        {1.08f,.97f,18.f,.70f,.50f,.96f}, // Klyk
        {1.05f,1.04f,16.f,.74f,.52f,.97f}, // Bizon
        {1.10f,1.09f,16.f,.77f,.54f,1.01f}, // Kometa
        {1.14f,1.12f,17.f,.76f,.54f,1.05f}, // Virazh GT
        {1.12f,1.10f,16.f,.77f,.54f,1.04f}, // Forsazh
        {1.10f,1.07f,17.f,.75f,.52f,.95f}, // Tesak
        {1.10f,1.08f,16.5f,.76f,.52f,.93f}, // Poloz
        {1.10f,1.09f,16.f,.78f,.52f,.90f}, // Baklan
    };
    static_assert(UE_ARRAY_COUNT(Profiles)==int(ECRVehicleKind::Baklan)+1);
    return Profiles[TuningIndex(Kind)];
}
// Compounds affect the friction budget, not merely steering response. Racing
// tyres stop/turn harder; the hovercraft deliberately retains some lateral glide.
inline float TyreGrip(ECRVehicleKind Kind)
{
    static constexpr float Grip[]={1.16f,1.08f,1.08f,1.12f,1.20f,.98f,1.06f,1.08f,1.06f,1.18f,1.18f,1.22f,1.14f,1.18f,1.20f,1.22f,1.21f,1.20f,1.19f,1.13f,1.18f,1.21f,1.20f,1.19f,1.19f,1.18f};
    static_assert(UE_ARRAY_COUNT(Grip)==int(ECRVehicleKind::Baklan)+1);
    return Grip[TuningIndex(Kind)];
}
inline const FCRDriveProfile& Get(ECRVehicleKind Kind)
{
    static const FCRDriveProfile Profiles[]={
        { 900,1450,.17f,1.08f,25,2650,132,160,{0,.22f,.39f,.60f,.81f,1.10f}}, // Nitro
        {1490,1190,.25f, .91f,20,2300,107,255,{0,.23f,.40f,.61f,.82f,1.10f}}, // Rocket
        {1350,1080,.29f, .94f,19,2000, 94,200,{0,.25f,.43f,.64f,.83f,1.10f}}, // Trap
        { 800,1320,.20f,1.10f,26,2450,110,160,{0,.21f,.38f,.59f,.80f,1.10f}}, // Jumper
        { 350,1650,.13f,1.25f,32,2900,138,110,{0,.19f,.36f,.57f,.79f,1.10f}}, // Bike
        {1100,1230,.21f,1.02f,18,1800,110,175,{0,.24f,.42f,.63f,.83f,1.10f}}, // Hover
        {1700, 990,.34f, .82f,15,1950, 80,340,{0,.27f,.45f,.66f,.85f,1.10f}}, // Shield
        {1450,1040,.31f, .88f,19,2050, 86,250,{0,.26f,.44f,.65f,.84f,1.10f}}, // Magnet
        {1850, 950,.37f, .78f,14,1850, 92,360,{0,.28f,.46f,.67f,.85f,1.10f}}, // Ram: enough speed for existing ramp gaps
        {1000,1420,.18f,1.12f,27,2800,144,150,{0,.22f,.40f,.61f,.82f,1.10f}}, // Wing
        { 650,1530,.15f,1.18f,29,2700,130,135,{0,.20f,.37f,.58f,.80f,1.10f}}, // Tricycle
        { 780,1620,.16f,1.21f,31,2950,148,150,{0,.20f,.38f,.60f,.81f,1.10f}}, // Klin
        {1450,1220,.23f, .93f,22,2400,105,285,{0,.22f,.40f,.61f,.82f,1.10f}}, // Armored: AWD, short wheelbase
        {1340,1600,.17f,1.02f,24,2550,134,220,{0,.22f,.41f,.62f,.82f,1.10f}}, // Muscle
        {1030,1250,.22f,1.14f,29,2760,154,215,{0,.23f,.42f,.63f,.83f,1.10f}}, // Barracuda
        {975,1560,.16f,1.17f,29,2850,146,182,{0,.21f,.39f,.60f,.81f,1.10f}}, // Vector
        {1000,1550,.17f,1.16f,29,2780,142,192,{0,.21f,.39f,.60f,.81f,1.10f}}, // Hornet
        {1085,1510,.17f,1.18f,29,2810,145,199,{0,.21f,.39f,.60f,.81f,1.10f}}, // Ricochet
        {1170,1500,.18f,1.07f,25,2710,141,220,{0,.21f,.39f,.60f,.81f,1.10f}}, // Klyk
        {1510,1280,.23f,.96f,22,2480,118,257,{0,.21f,.40f,.60f,.81f,1.10f}}, // Bizon
        {1190,1480,.18f,1.09f,26,2790,155,211,{0,.22f,.40f,.60f,.81f,1.10f}}, // Kometa
        {1020,1570,.16f,1.19f,30,2920,153,187,{0,.22f,.40f,.61f,.81f,1.10f}}, // Virazh GT
        {1100,1620,.17f,1.12f,27,2820,146,201,{0,.22f,.40f,.60f,.81f,1.10f}}, // Forsazh
        {1270,1510,.19f,1.06f,25,2650,138,224,{0,.22f,.40f,.60f,.81f,1.10f}}, // Tesak
        {1360,1450,.20f,1.03f,24,2660,134,238,{0,.22f,.40f,.60f,.81f,1.10f}}, // Poloz
        {1450,1390,.21f,1.01f,24,2630,130,250,{0,.22f,.40f,.60f,.81f,1.10f}}, // Baklan
    };
    static_assert(UE_ARRAY_COUNT(Profiles)==int(ECRVehicleKind::Baklan)+1);
    return Profiles[TuningIndex(Kind)];
}
inline const TCHAR* Name(ECRVehicleKind Kind)
{
    if(Kind==ECRVehicleKind::BlackOrangeMuscle)return TEXT("Маслкар Оникс");
    if(Kind==ECRVehicleKind::BlackOrangeMuscle43)return TEXT("Маслкар №43");
    if(Kind==ECRVehicleKind::MirageCar)return TEXT("Мираж");
    static const TCHAR* Names[]={TEXT("Нитро-багги"),TEXT("Ракетный фургон"),TEXT("Пикап-минёр"),TEXT("Прыгающий внедорожник"),TEXT("Мотоцикл"),TEXT("Аэролодка"),TEXT("Бронетранспортёр"),TEXT("Эвакуатор-магнит"),TEXT("Бульдозер-таран"),TEXT("Спортивное купе"),TEXT("Трицикл"),TEXT("Klin Race Buggy"),TEXT("Бронежук"),TEXT("Маслкар"),TEXT("Барракуда"),TEXT("Вектор"),TEXT("Хорнет"),TEXT("Рикошет"),TEXT("Клык"),TEXT("Бизон"),TEXT("Комета"),TEXT("Вираж GT"),TEXT("Форсаж"),TEXT("Тесак"),TEXT("Полоз"),TEXT("Баклан")};
    static_assert(UE_ARRAY_COUNT(Names)==int(ECRVehicleKind::Baklan)+1);
    return Names[FMath::Clamp(int(Kind),0,int(UE_ARRAY_COUNT(Names))-1)];
}
inline int32 Rating(float Value,float Low,float High){return FMath::Clamp(FMath::RoundToInt(FMath::Lerp(1.f,10.f,FMath::Clamp((Value-Low)/(High-Low),0.f,1.f))),1,10);}
inline int32 AccelerationRating(ECRVehicleKind K){return Rating(Get(K).Launch,900,1700);}
inline int32 BrakeRating(ECRVehicleKind K){return Rating(Get(K).Brake,1550,2900);}
inline int32 HandlingRating(ECRVehicleKind K){return Rating(Get(K).Agility*Handling(K).Lateral*.65f+Get(K).SteeringResponse/30.f*.35f,.65f,1.2f);}
}
