#pragma once

#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"

namespace CRRearView
{
    // Poll current input so release, focus loss and simultaneous key/pad
    // use never latch the view. Steering and throttle stay in car space.
    inline bool Held(const APlayerController& Controller)
    {
        return Controller.IsInputKeyDown(EKeys::V) ||
               Controller.IsInputKeyDown(EKeys::Gamepad_RightThumbstick);
    }

    inline bool Switch(APlayerController& Controller,bool& Active,bool Requested)
    {
        if(Active==Requested)return false;
        Active=Requested;
        // A 180° cut must not reproject the old frame across the car.
        if(Controller.PlayerCameraManager)Controller.PlayerCameraManager->SetGameCameraCutThisFrame();
        return true;
    }
}
