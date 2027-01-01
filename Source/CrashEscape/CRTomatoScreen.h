#pragma once

class UWorld;

namespace CRTomatoScreen
{
    // Call on the locally affected player's world after a confirmed hit.
    void Splash(UWorld* W);
}
