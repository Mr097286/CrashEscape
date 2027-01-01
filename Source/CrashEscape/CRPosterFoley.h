#pragma once

#include "CoreMinimal.h"
#include "Sound/SlateSound.h"

class SButton;
class SWidget;

namespace CRPosterFoley
{
    bool AreAssetsReady();
    const FSlateSound& HoverSample();

    // Keep the native SButton type and its visual callbacks intact.
    void BindHover(const TSharedRef<SButton>& Button, FSimpleDelegate OnEnter = {},
        FSimpleDelegate OnFocus = {});
    void Navigate(const TSharedRef<SWidget>& FocusOwner);
    void CancelHover();
    void Press();
}
