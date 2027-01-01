#pragma once
#include "CoreMinimal.h"
#include "Styling/CoreStyle.h"
#include "InputCoreTypes.h"

// Saved presentation settings. Draft edits live on the controller until Apply.
struct FCRMenuPreferences
{
    float HUDScale=.9f, AbilityScale=.85f, TextScale=1.f, OrbMotion=.5f, Shake=.35f;
    float MasterVolume=1.f, MusicVolume=.65f, EngineVolume=1.f, EffectsVolume=1.f, MouseSensitivity=1.f, FOV=70.f;
    int32 Theme=0;
    bool VehicleAccent=true, InvertY=false, BackgroundAudio=false;
    FIntPoint Resolution=FIntPoint(1920,1080);
    int32 WindowMode=1, FPS=120, Quality=2, Textures=2, Shadows=2, Effects=2, Post=2, AA=2, Distance=2;
    float ResolutionScale=100;
    bool VSync=false;
    // The race has two inventory slots and an independent cable.
    FKey RaceKeys[4]={EKeys::One,EKeys::Two,EKeys::E,EKeys::V};
    bool RaceUses(FKey Key)const{for(const auto& K:RaceKeys)if(K==Key)return true;return false;}
    bool SetRaceKey(int Index,FKey Key);
    void Read();
    void Save() const;
    void ReadDisplay();
    void ApplyDisplay() const;
    void Clamp();
    FLinearColor Accent() const {return Theme==1?FLinearColor(.19f,.66f,.74f):Theme==2?FLinearColor(.9f,.52f,.22f):FLinearColor(.85f,.24f,.40f);}
};
namespace CRPresentation
{
    FCRMenuPreferences& Current();
    inline FSlateFontInfo Font(const FName Face,int32 Size){return FCoreStyle::GetDefaultFontStyle(Face,FMath::RoundToInt(Size*Current().TextScale));}
}
