#include "CRPosterFoley.h"
#include "CRMenuPreferences.h"
#include "ActiveSound.h"
#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Sound/SoundWave.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/SButton.h"

namespace CRPosterFoley
{
namespace
{
    constexpr int32 Variations = 3;
    constexpr float Dwell = .092f;
    constexpr double HoverInterval = .155;
    constexpr double AfterPress = .175;
    constexpr double PressInterval = .065;

    struct FContacts
    {
        TStrongObjectPtr<USoundWave> Hover[Variations], Click[Variations];
        FSlateSound Sample;
        int32 NextHover = 0, NextClick = 0;
        double LastHover = -1., LastClick = -1.;
        uint64 Sequence = 0;

        FContacts()
        {
            for (int32 I = 0; I < Variations; ++I)
            {
                Hover[I].Reset(LoadObject<USoundWave>(nullptr, *FString::Printf(
                    TEXT("/Game/UI/Poster/SW_PosterHover%d.SW_PosterHover%d"), I, I)));
                Click[I].Reset(LoadObject<USoundWave>(nullptr, *FString::Printf(
                    TEXT("/Game/UI/Poster/SW_PosterPress%d.SW_PosterPress%d"), I, I)));
            }
            Sample.SetResourceObject(Hover[0].Get());
        }
    };

    FContacts& Contacts()
    {
        static FContacts Bank;
        return Bank;
    }

    float EffectsGain()
    {
        // The audio device already applies FApp's master and unfocused volume.
        if (!GEngine || !FSlateApplication::IsInitialized() || FApp::GetVolumeMultiplier() <= 0.f)
            return 0.f;
        if (!FSlateApplication::Get().IsActive() && FApp::GetUnfocusedVolumeMultiplier() <= 0.f)
            return 0.f;
        return FMath::Clamp(CRPresentation::Current().EffectsVolume, 0.f, 1.f);
    }

    void PlayContact(bool bPress)
    {
        FContacts& Bank = Contacts();
        const double Now = FPlatformTime::Seconds();
        if (bPress ? Now - Bank.LastClick < PressInterval :
            (Now - Bank.LastHover < HoverInterval || Now - Bank.LastClick < AfterPress)) return;
        const float Gain = EffectsGain() * (bPress ? 1.f : .45f);
        if (Gain <= 0.f) return;
        int32& Next = bPress ? Bank.NextClick : Bank.NextHover;
        USoundWave* Wave = bPress ? Bank.Click[Next].Get() : Bank.Hover[Next].Get();
        if (!Wave) return;
        FAudioDeviceHandle Device = GEngine->GetActiveAudioDevice();
        if (!Device) return;

        // Same route as Slate's UI sounds, with a per-play gain on the voice.
        FActiveSound Voice;
        Voice.SetSound(Wave);
        Voice.bIsUISound = true;
        Voice.UserIndex = 0;
        Voice.Priority = Wave->Priority;
        Voice.VolumeMultiplier = Gain;
        Device->AddNewActiveSound(Voice);
        Next = (Next + 1) % Variations;
        if (bPress) Bank.LastClick = Now;
        else Bank.LastHover = Now;
    }

    void QueueHover(const TSharedRef<SWidget>& Widget, bool bKeyboard)
    {
        const uint64 Ticket = ++Contacts().Sequence;
        if (EffectsGain() <= 0.f || !Widget->IsEnabled() ||
            !FSlateApplication::Get().GetPressedMouseButtons().IsEmpty()) return;

        // A widget-owned timer cannot outlive its menu. A newer hover or any
        // press invalidates the ticket, even on a different screen.
        TWeakPtr<SWidget> Target = Widget;
        Widget->RegisterActiveTimer(Dwell, FWidgetActiveTimerDelegate::CreateLambda(
            [Target, Ticket, bKeyboard](double, float)
            {
                auto W = Target.Pin();
                if (!W || Contacts().Sequence != Ticket || !FSlateApplication::IsInitialized())
                    return EActiveTimerReturnType::Stop;
                // Arrow navigation may leave focus on the same parent widget.
                const bool Selected = bKeyboard ? W->HasAnyUserFocus().IsSet() : W->IsHovered();
                if (Selected && W->IsEnabled() && W->GetVisibility().IsVisible() &&
                    FSlateApplication::Get().GetPressedMouseButtons().IsEmpty() &&
                    FSlateApplication::Get().FindWidgetWindow(W.ToSharedRef()).IsValid())
                    PlayContact(false);
                return EActiveTimerReturnType::Stop;
            }));
    }
}

bool AreAssetsReady()
{
    const auto Valid = [](USoundWave* Wave, float Seconds)
    {
        return Wave && FMath::IsNearlyEqual(Wave->Duration, Seconds, .001f) &&
            Wave->GetLoadingBehavior(false) == ESoundWaveLoadingBehavior::ForceInline;
    };
    const auto& Bank = Contacts();
    for (int32 I = 0; I < Variations; ++I)
        if (!Valid(Bank.Hover[I].Get(), .059f) || !Valid(Bank.Click[I].Get(), .118f)) return false;
    return true;
}

const FSlateSound& HoverSample() { return Contacts().Sample; }
void CancelHover() { ++Contacts().Sequence; }
void Press()
{
    CancelHover();
    PlayContact(true);
}
void Navigate(const TSharedRef<SWidget>& FocusOwner) { QueueHover(FocusOwner, true); }

void BindHover(const TSharedRef<SButton>& Button, FSimpleDelegate OnEnter, FSimpleDelegate OnFocus)
{
    Contacts(); // Load the six short waveforms while constructing the first menu.
    TWeakPtr<SButton> Weak = Button;
    Button->SetOnHovered(FSimpleDelegate::CreateLambda([Weak, OnEnter]()
    {
        OnEnter.ExecuteIfBound();
        if (auto B = Weak.Pin()) QueueHover(B.ToSharedRef(), false);
    }));
    Button->SetOnFocusReceived(FSimpleDelegate::CreateLambda([Weak, OnFocus]()
    {
        OnFocus.ExecuteIfBound();
        auto B = Weak.Pin();
        if (B && B->HasAnyUserFocus().Get(EFocusCause::Cleared) == EFocusCause::Navigation)
            Navigate(B.ToSharedRef());
    }));
}
}
