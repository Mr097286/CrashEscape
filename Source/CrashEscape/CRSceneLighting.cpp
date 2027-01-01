#include "CRSceneLighting.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"

void CRApplySceneLighting(UWorld* World)
{
    if (!World || World->GetNetMode() == NM_DedicatedServer) return;

    const FName LightingTag(TEXT("CR_StylizedSceneLighting"));
    for (TActorIterator<APostProcessVolume> It(World); It; ++It)
        if (It->ActorHasTag(LightingTag)) return;

    const FString Map = World->GetMapName();
    const bool Alpine = Map.EndsWith(TEXT("MountainWorkshop"));
    const bool Oval = Map.EndsWith(TEXT("CrashBowlConcept"));
    const bool Arena = Alpine || Oval || Map.EndsWith(TEXT("CrashBowl"));
    ADirectionalLight* Sun = nullptr;
    for (TActorIterator<ADirectionalLight> It(World); It; ++It)
    {
        auto* Light = Cast<UDirectionalLightComponent>(It->GetLightComponent());
        if (Light && Light->LightingChannels.bChannel0 &&
            (!Sun || Light->Intensity > Sun->GetLightComponent()->Intensity))
            Sun = *It;
    }

    if (Sun)
    {
        auto* Light = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
        Light->SetIntensity(3.2f);
        Light->SetLightColor(FLinearColor(1.f, .965f, .895f));
        Light->SetSpecularScale(.24f);
        Light->SetLightSourceAngle(2.8f);
        Light->SetForwardShadingPriority(2);

        if (Arena)
        {
            Light->SetLightColor(Alpine ? FLinearColor(1.f,.844f,.684f) :
                Oval ? FLinearColor(1.f,.903f,.766f) : FLinearColor(1.f,.925f,.814f));
            Light->SetIntensity(Alpine ? 3.78f : 3.62f);
            Light->SetSpecularScale(.43f);
            Light->ContactShadowLength = .024f;
            Light->ContactShadowCastingIntensity = .76f;
            Light->MarkRenderStateDirty();
        }

        // Give the shaded faces a broad fill while keeping one clear shadow direction.
        ADirectionalLight* Fill = nullptr;
        for (TActorIterator<ADirectionalLight> It(World); It; ++It)
            if (*It != Sun && It->GetLightComponent()->LightingChannels.bChannel0)
            {
                Fill = *It;
                break;
            }
        if (!Fill)
        {
            Fill = World->SpawnActor<ADirectionalLight>();
            Fill->SetActorRotation(FRotator(-38.f, Sun->GetActorRotation().Yaw + 155.f, 0));
            Fill->GetLightComponent()->SetMobility(EComponentMobility::Movable);
        }
        auto* FillLight = CastChecked<UDirectionalLightComponent>(Fill->GetLightComponent());
        FillLight->SetIntensity(Arena ? .85f : 1.f);
        FillLight->SetLightColor(FLinearColor(.85f, .92f, 1.f));
        FillLight->SetSpecularScale(.05f);
        FillLight->SetCastShadows(false);
        FillLight->SetForwardShadingPriority(0);
    }

    for (TActorIterator<ASkyLight> It(World); It; ++It)
    {
        auto* Sky = It->GetLightComponent();
        Sky->SetIntensity(1.08f);
        Sky->SetLowerHemisphereColor(FLinearColor(.075f, .085f, .10f));
        Sky->SetOcclusionContrast(.25f);
        Sky->SetOcclusionExponent(1.1f);
    }

    if (Arena && !TActorIterator<AExponentialHeightFog>(World))
    {
        if (auto* Veil = World->SpawnActor<AExponentialHeightFog>())
        {
            auto* Fog = Veil->GetComponent();
            Fog->SetMobility(EComponentMobility::Movable);
            Fog->SetFogDensity(Alpine ? .019f : .0125f);
            Fog->SetStartDistance(3900.f);
            Fog->SetFogHeightFalloff(.13f);
            Fog->SetFogInscatteringColor(Alpine ? FLinearColor(.32f,.46f,.58f) : FLinearColor(.46f,.54f,.65f));
            Fog->SetFogMaxOpacity(.44f);
        }
    }

    auto* Volume = World->SpawnActor<APostProcessVolume>();
    Volume->Tags.Add(LightingTag);
    Volume->bUnbound = true;
    Volume->Priority = 20.f;
    auto& Settings = Volume->Settings;
    Settings.bOverride_AutoExposureMethod = true;
    Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
    Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
    Settings.AutoExposureApplyPhysicalCameraExposure = false;
    Settings.bOverride_AutoExposureBias = true;
    Settings.AutoExposureBias = 1.15f;
    Settings.bOverride_ColorSaturation = true;
    Settings.ColorSaturation = FVector4(1.f, 1.f, 1.f, 1.025f);
    Settings.bOverride_ColorContrast = true;
    Settings.ColorContrast = FVector4(1.f, 1.f, 1.f, 1.035f);
    Settings.bOverride_ColorGammaShadows = true;
    Settings.ColorGammaShadows = FVector4(1.f, 1.f, 1.f, 1.06f);
    Settings.bOverride_AmbientOcclusionIntensity = true;
    Settings.AmbientOcclusionIntensity = .80f;
    Settings.bOverride_AmbientOcclusionRadius = true;
    Settings.AmbientOcclusionRadius = 65.f;
    Settings.bOverride_BloomIntensity = true;
    Settings.BloomIntensity = .10f;
    Settings.bOverride_SceneFringeIntensity = true;
    Settings.SceneFringeIntensity = 0;
    Settings.bOverride_FilmGrainIntensity = true;
    Settings.FilmGrainIntensity = 0;

    if (Arena)
    {
        Settings.ColorSaturation = FVector4(1.,1.,1.,.945);
        Settings.bOverride_AmbientOcclusionRadiusInWS = true;
        Settings.AmbientOcclusionRadiusInWS = true;
        Settings.AmbientOcclusionIntensity = 1.f;
        Settings.AmbientOcclusionRadius = 108.f;
        Settings.bOverride_AmbientOcclusionQuality = true;
        Settings.AmbientOcclusionQuality = 85.f;
        Settings.ColorGammaShadows = FVector4(.98,1.,1.02,1.05);
    }
    if (auto* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Environment/Rendering/M_StylizedLighting.M_StylizedLighting")))
    {
        if (Arena)
        {
            // Keep the illustrated contours while letting the light roll
            // across the model between the painted shadow bands.
            if (auto* Grade = UMaterialInstanceDynamic::Create(Material, Volume))
            {
                Grade->SetScalarParameterValue(TEXT("ShadingBands"), .52f);
                Grade->SetScalarParameterValue(TEXT("ContourStrength"), .48f);
                Grade->SetScalarParameterValue(TEXT("BandStops"), .45f);
                Grade->SetScalarParameterValue(TEXT("ContourWidth"), .93f);
                Material = Grade;
            }
        }
        Settings.AddBlendable(Material, 1.f);
    }
}
