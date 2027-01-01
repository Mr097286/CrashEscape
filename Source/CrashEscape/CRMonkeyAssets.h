#pragma once

#include "CoreMinimal.h"

namespace CRMonkeyAssets
{
    inline constexpr const TCHAR* Mesh = TEXT("/Game/Characters/Monkey01/SK_Monkey01.SK_Monkey01");
    inline constexpr const TCHAR* Idle = TEXT("/Game/Characters/Monkey01/A_Monkey01_Idle.A_Monkey01_Idle");
    inline constexpr const TCHAR* Run = TEXT("/Game/Characters/Monkey01/A_Monkey01_Run.A_Monkey01_Run");
    inline constexpr const TCHAR* Fall = TEXT("/Game/Characters/Monkey01/A_Monkey01_Fall.A_Monkey01_Fall");
    inline constexpr const TCHAR* Swipe = TEXT("/Game/Characters/Monkey01/A_Monkey01_Swipe.A_Monkey01_Swipe");
    inline constexpr const TCHAR* HoodStrike = TEXT("/Game/Characters/Monkey01/A_Monkey01_HoodStrike.A_Monkey01_HoodStrike");
    inline constexpr const TCHAR* RoofStrike = TEXT("/Game/Characters/Monkey01/A_Monkey01_RoofStrike.A_Monkey01_RoofStrike");
    inline constexpr const TCHAR* Chatter = TEXT("/Game/Audio/FX/SW_MonkeyChatter.SW_MonkeyChatter");
    inline constexpr float MeshYaw = 0.f;
    inline constexpr double GroundHeight = 175.;
    inline constexpr double AppearanceScale = 1.90;
    inline constexpr double SphereMeshHeight = 118. * AppearanceScale;
}
