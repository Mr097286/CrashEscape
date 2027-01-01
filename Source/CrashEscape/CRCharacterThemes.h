#pragma once

#include "CoreMinimal.h"

namespace CRCharacterThemes
{
    enum class EMark : uint8
    {
        Speed,
        Checkers,
        Pulse,
        Chevron,
        Circuit,
        Ray
    };

    struct FTheme
    {
        FLinearColor Dark;
        FLinearColor Mid;
        FLinearColor Accent;
        FLinearColor Frame;
        EMark Mark;
    };

    inline const FTheme& Get(int32 PortraitIndex)
    {
        const auto MakeTheme=[](uint32 Dark,uint32 Mid,uint32 Accent,uint32 Frame,EMark Mark)
        {
            const auto Linear=[](uint32 RGB)
            {
                return FLinearColor::FromSRGBColor(FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB)));
            };
            return FTheme{Linear(Dark),Linear(Mid),Linear(Accent),Linear(Frame),Mark};
        };

        // In portrait-catalog order, with colors sampled or adapted from each costume.
        static const FTheme Themes[]={
            MakeTheme(0x142B2E,0x296062,0x78BEAE,0x48D4BA,EMark::Speed),    // Pilot
            MakeTheme(0x301D1E,0x733C37,0xD7876A,0xF1795E,EMark::Ray),      // Chef
            MakeTheme(0x302331,0x68513C,0xD6A873,0xDFAD70,EMark::Chevron),  // Driver
            MakeTheme(0x34251B,0x834A2E,0xE58E50,0xFC9A43,EMark::Circuit),  // Mechanic
            MakeTheme(0x1C2B36,0x31586C,0x80BBD5,0x63BDE8,EMark::Ray),      // Aviator
            MakeTheme(0x2D1C3A,0x673C79,0xC390D7,0xD975F1,EMark::Pulse),    // Punk
            MakeTheme(0x222528,0x4D555D,0xBAC4CF,0xDFE9F4,EMark::Checkers), // Racer
            MakeTheme(0x302C1F,0x69653A,0xC2BB75,0xB9CE62,EMark::Ray),      // Tourist
            MakeTheme(0x301C2F,0x692E59,0xDF8EAF,0xF268AB,EMark::Circuit),  // Welder
            MakeTheme(0x1B203B,0x3A4A7A,0xA5ABE8,0x8799FC,EMark::Pulse),    // Storm
            MakeTheme(0x19283A,0x3B576D,0x71CCCE,0x4BDBED,EMark::Chevron),  // Spectre
            MakeTheme(0x331A22,0x843442,0xFAC495,0xFB554B,EMark::Speed),    // Spark
            MakeTheme(0x1F2033,0x48415E,0xA598C4,0xAC93EA,EMark::Circuit),  // Nox
            MakeTheme(0x361C2D,0x693641,0xCE887D,0xC53A60,EMark::Ray),      // Mirage
            MakeTheme(0x18282B,0x365154,0xE3AE82,0xDE854F,EMark::Chevron), // Lynx
            MakeTheme(0x182C26,0x396249,0xDEDEAA,0xBBD958,EMark::Circuit), // Fara
            MakeTheme(0x202238,0x41496F,0xEADBB6,0xE9B951,EMark::Ray)      // Vega
        };

        constexpr int32 MiragePortraitIndex=13;
        return Themes[(PortraitIndex>=0&&PortraitIndex<UE_ARRAY_COUNT(Themes))?PortraitIndex:MiragePortraitIndex];
    }
}
