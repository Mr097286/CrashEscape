#pragma once

#include "CRMenuStyle.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Widgets/Images/SImage.h"

namespace CRConceptMenuArt
{
    struct FBackground
    {
        explicit FBackground(const TCHAR* Path, bool bStylized = false)
            : Texture(LoadObject<UTexture2D>(nullptr, Path))
        {
            Brush.SetResourceObject(Texture.Get());
            if (bStylized && Texture.IsValid())
            {
                auto* Base = LoadObject<UMaterialInterface>(nullptr,
                    TEXT("/Game/UI/M_ToonMenuBackdrop.M_ToonMenuBackdrop"));
                if (Base)
                {
                    Material.Reset(UMaterialInstanceDynamic::Create(Base, GetTransientPackage()));
                    Material->SetTextureParameterValue(TEXT("Backdrop"), Texture.Get());
                    const float Width = float(Texture->GetSizeX()), Height = float(Texture->GetSizeY());
                    Material->SetVectorParameterValue(TEXT("TexelSize"),
                        FLinearColor(1.f / Width, 1.f / Height, Width, Height));
                    Brush.SetResourceObject(Material.Get());
                }
            }
            Brush.ImageSize = FVector2D(1920, 1080);
            Brush.DrawAs = ESlateBrushDrawType::Image;
        }

        TStrongObjectPtr<UTexture2D> Texture;
        TStrongObjectPtr<UMaterialInstanceDynamic> Material;
        FSlateBrush Brush;
    };

    inline TSharedRef<SWidget> Show(const FBackground& Art)
    {
        if (Art.Texture.IsValid())
            return SNew(SImage).Image(&Art.Brush).Visibility(EVisibility::HitTestInvisible);
        return SNew(SCRNocturneBackdrop).Visibility(EVisibility::HitTestInvisible);
    }

    inline const FSlateBrush* PosterBrush(const TCHAR* Name)
    {
        static TMap<FString,TUniquePtr<FBackground>> Layers;
        TUniquePtr<FBackground>& Found=Layers.FindOrAdd(Name);
        if(!Found)
        {
            const FString Path=FString::Printf(TEXT("/Game/UI/Poster/T_Poster%s.T_Poster%s"),Name,Name);
            Found=MakeUnique<FBackground>(*Path);
            Found->Brush.ImageSize=FVector2D::ZeroVector;
        }
        return &Found->Brush;
    }
    inline TSharedRef<SWidget> Layer(const TCHAR* Name)
    {
        return SNew(SImage).Image(PosterBrush(Name)).Visibility(EVisibility::HitTestInvisible);
    }
    inline TSharedRef<SWidget> Main()
    {
        static const FBackground Art(TEXT("/Game/UI/Poster/T_PosterMain.T_PosterMain"));
        return Show(Art);
    }

    inline TSharedRef<SWidget> Garage()
    {
        static const FBackground Art(TEXT("/Game/UI/Poster/T_PosterGarage.T_PosterGarage"));
        return Show(Art);
    }
}
