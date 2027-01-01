#include "CRMenuPreferences.h"
#include "Misc/ConfigCacheIni.h"
#include "GameFramework/GameUserSettings.h"
FCRMenuPreferences& CRPresentation::Current(){static FCRMenuPreferences P;return P;}
bool FCRMenuPreferences::SetRaceKey(int Index,FKey Key)
{
 if(Index<0||Index>=4||!Key.IsValid()||Key.IsGamepadKey()||Key.IsMouseButton()||Key.IsModifierKey()||Key.IsAxis1D()||Key.IsAxis2D()||Key.IsAxis3D())return false;
 for(auto Reserved:{EKeys::Escape,EKeys::P,EKeys::Enter,EKeys::M,EKeys::T,EKeys::C,EKeys::SpaceBar,
                    EKeys::Up,EKeys::Down,EKeys::Right,EKeys::Left,EKeys::J,EKeys::L,EKeys::Tab,EKeys::Tilde})
    if(Key==Reserved)return false;
 for(int I=0;I<4;++I)if(RaceKeys[I]==Key){Swap(RaceKeys[I],RaceKeys[Index]);return true;}
 RaceKeys[Index]=Key;
 return true;
}
void FCRMenuPreferences::Clamp()
{
 HUDScale=FMath::Clamp(HUDScale,.7f,1.2f);AbilityScale=FMath::Clamp(AbilityScale,.7f,1.2f);TextScale=FMath::Clamp(TextScale,.85f,1.2f);
 OrbMotion=FMath::Clamp(OrbMotion,0.f,1.f);Shake=FMath::Clamp(Shake,0.f,1.f);Theme=FMath::Clamp(Theme,0,2);
 MasterVolume=FMath::Clamp(MasterVolume,0.f,1.f);EngineVolume=FMath::Clamp(EngineVolume,0.f,1.f);EffectsVolume=FMath::Clamp(EffectsVolume,0.f,1.f);MusicVolume=FMath::Clamp(MusicVolume,0.f,1.f);
 MouseSensitivity=FMath::Clamp(MouseSensitivity,.25f,3.f);FOV=FMath::Clamp(FOV,60.f,95.f);
}
void FCRMenuPreferences::Read()
{
 const TCHAR* S=TEXT("CrashEscape.Presentation");
 const FCRMenuPreferences Defaults;
 for(int I=0;I<4;++I)RaceKeys[I]=Defaults.RaceKeys[I];
 for(int I=0;I<4;++I){
    FString Name;
    if(GConfig->GetString(S,*FString::Printf(TEXT("RaceKey%d"),I),Name,GGameUserSettingsIni))
       SetRaceKey(I,FKey(FName(*Name)));
 }
 #define CF(N) GConfig->GetFloat(S,TEXT(#N),N,GGameUserSettingsIni)
 #define CB(N) GConfig->GetBool(S,TEXT(#N),N,GGameUserSettingsIni)
 CF(HUDScale);CF(AbilityScale);CF(TextScale);CF(OrbMotion);CF(MasterVolume);CF(EngineVolume);CF(EffectsVolume);CF(MouseSensitivity);CF(FOV);
 CB(VehicleAccent);CB(InvertY);CB(BackgroundAudio);GConfig->GetInt(S,TEXT("Theme"),Theme,GGameUserSettingsIni);
 #undef CF
 #undef CB
 GConfig->GetFloat(TEXT("CrashEscape.Audio"),TEXT("MenuMusicVolume"),MusicVolume,GGameUserSettingsIni);
 GConfig->GetFloat(TEXT("CrashEscape.Camera"),TEXT("ImpactShake"),Shake,GGameUserSettingsIni);
 Clamp();ReadDisplay();
}
void FCRMenuPreferences::Save() const
{
 const TCHAR* S=TEXT("CrashEscape.Presentation");
 for(int I=0;I<4;++I)GConfig->SetString(S,*FString::Printf(TEXT("RaceKey%d"),I),*RaceKeys[I].ToString(),GGameUserSettingsIni);
 #define CF(N) GConfig->SetFloat(S,TEXT(#N),N,GGameUserSettingsIni)
 #define CB(N) GConfig->SetBool(S,TEXT(#N),N,GGameUserSettingsIni)
 CF(HUDScale);CF(AbilityScale);CF(TextScale);CF(OrbMotion);CF(MasterVolume);CF(EngineVolume);CF(EffectsVolume);CF(MouseSensitivity);CF(FOV);
 CB(VehicleAccent);CB(InvertY);CB(BackgroundAudio);GConfig->SetInt(S,TEXT("Theme"),Theme,GGameUserSettingsIni);
 #undef CF
 #undef CB
 GConfig->SetFloat(TEXT("CrashEscape.Audio"),TEXT("MenuMusicVolume"),MusicVolume,GGameUserSettingsIni);
 GConfig->SetFloat(TEXT("CrashEscape.Camera"),TEXT("ImpactShake"),Shake,GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);
}
void FCRMenuPreferences::ReadDisplay()
{
 if(auto* S=UGameUserSettings::GetGameUserSettings()){
 Resolution=S->GetScreenResolution();WindowMode=int32(S->GetFullscreenMode());FPS=FMath::RoundToInt(S->GetFrameRateLimit());VSync=S->IsVSyncEnabled();
 Quality=S->GetOverallScalabilityLevel();Textures=S->GetTextureQuality();Shadows=S->GetShadowQuality();Effects=S->GetVisualEffectQuality();Post=S->GetPostProcessingQuality();AA=S->GetAntiAliasingQuality();Distance=S->GetViewDistanceQuality();
 ResolutionScale=S->GetResolutionScaleNormalized()*100;float Norm,Min,Max;S->GetResolutionScaleInformationEx(Norm,ResolutionScale,Min,Max);
 }
}
void FCRMenuPreferences::ApplyDisplay() const
{
 if(auto* S=UGameUserSettings::GetGameUserSettings()){
 S->SetScreenResolution(Resolution);S->SetFullscreenMode(EWindowMode::ConvertIntToWindowMode(WindowMode));S->SetFrameRateLimit(FPS);S->SetVSyncEnabled(VSync);
 if(Quality>=0)S->SetOverallScalabilityLevel(Quality);
 S->SetTextureQuality(Textures);S->SetShadowQuality(Shadows);S->SetVisualEffectQuality(Effects);S->SetPostProcessingQuality(Post);S->SetAntiAliasingQuality(AA);S->SetViewDistanceQuality(Distance);
 S->SetResolutionScaleValueEx(ResolutionScale);S->ApplySettings(false);
 }
}
