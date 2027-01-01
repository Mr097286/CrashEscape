#pragma once

#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"

// The approved character sheets remain intact. Each button samples only its head,
// with an individual crop that excludes sheet titles and the small inset frames.
namespace CRCharacterPortraitArt
{
    struct FPortraitRegion { int32 Sheet, X, Y, Size; };
    inline const FVector2D SheetSizes[] = {{1536,1024},{1672,941},{1672,941},{1536,1024}};
    inline constexpr FPortraitRegion Regions[] = {
        {0, 106, 130, 120}, // Pilot
        {0, 469, 145, 138}, // Chef
        {0, 866, 155, 122}, // Driver
        {0, 1237, 151, 143}, // Mechanic
        {1, 100, 105, 144}, // Aviator
        {1, 530, 110, 132}, // Punk
        {1, 944, 102, 135}, // Racer
        {1, 1370, 99, 145}, // Tourist
        {2, 176, 86, 151}, // Welder
        {2, 710, 86, 128}, // Storm
        {2, 1268, 103, 123}, // Spectre
        {3, 230, 96, 133}, // Spark
        {3, 709, 94, 132}, // Nox
        {3, 1234, 89, 141}, // Mirage
    };

    struct FPortraitSet
    {
        FPortraitSet()
        {
            const TCHAR* Paths[] = {
                TEXT("/Game/UI/CharacterPortraits/T_CharacterSheet_A01.T_CharacterSheet_A01"),
                TEXT("/Game/UI/CharacterPortraits/T_CharacterSheet_A02.T_CharacterSheet_A02"),
                TEXT("/Game/UI/CharacterPortraits/T_CharacterSheet_A03.T_CharacterSheet_A03"),
                TEXT("/Game/UI/CharacterPortraits/T_CharacterSheet_A04.T_CharacterSheet_A04")
            };
            for(int32 I=0;I<UE_ARRAY_COUNT(Paths);++I)
            {
                Textures[I].Reset(LoadObject<UTexture2D>(nullptr,Paths[I]));
                if(!Textures[I].IsValid())continue;
                SheetBrushes[I].SetResourceObject(Textures[I].Get());
                SheetBrushes[I].DrawAs=ESlateBrushDrawType::Image;
                SheetBrushes[I].ImageSize=SheetSizes[I];
            }
            for(int32 I=0;I<UE_ARRAY_COUNT(Regions);++I)
            {
                const auto& Region=Regions[I];auto* Texture=Textures[Region.Sheet].Get();
                if(!Texture)continue;
                // GetSizeX/Y reports the placeholder texture during an async editor
                // build. UVs belong to the validated source sheet, independently of
                // the currently resident texture size or its compilation state.
                const FVector2D Size=SheetSizes[Region.Sheet];
                if(Size.X<Region.X+Region.Size||Size.Y<Region.Y+Region.Size)continue;
                Brushes[I].SetResourceObject(Texture);
                Brushes[I].DrawAs=ESlateBrushDrawType::Image;
                Brushes[I].ImageSize=FVector2D(Region.Size,Region.Size);
                Brushes[I].SetUVRegion(FBox2D(FVector2D(Region.X,Region.Y)/Size,FVector2D(Region.X+Region.Size,Region.Y+Region.Size)/Size));
                ++Ready;
            }
        }
        TStrongObjectPtr<UTexture2D> Textures[4];
        FSlateBrush SheetBrushes[4];
        FSlateBrush Brushes[UE_ARRAY_COUNT(Regions)];
        int32 Ready=0;
    };

    inline const FPortraitSet& Art(){static const FPortraitSet Set;return Set;}
    inline int32 ReadyCount(){return Art().Ready;}
    inline const FSlateBrush& Sheet(int32 SheetIndex){return Art().SheetBrushes[SheetIndex];}
    inline const FSlateBrush* Get(int32 PortraitIndex,const FSlateBrush* Fallback=nullptr)
    {
        const auto& Set=Art();
        return PortraitIndex>=0&&PortraitIndex<UE_ARRAY_COUNT(Regions)&&Set.Brushes[PortraitIndex].GetResourceObject()
            ? &Set.Brushes[PortraitIndex] : Fallback;
    }
}
