#pragma once
#include "CoreMinimal.h"

namespace CRBonnetCuts
{
// Coordinates are measured in centimetres on the unbent vehicle. Trace follows
// the right-hand panel gap from the cowl centre, around the lamps to the
// front centre. The intake stays on the lid, the adjacent fenders stay fixed.
// For detachable donors the asset origin is the original panel pivot.
struct FCut
{
    int32 Kind;
    const TCHAR* Source;
    double Rear,Front,RearWidth,FrontWidth,RearZ,FrontZ;
    TArray<FVector2D> Trace;
    FVector Origin=FVector::ZeroVector;
    bool IsTrim() const {return !Origin.IsZero();}
    FString CorePath() const {return FString(Source).Replace(TEXT("PD_2.PD_2"),TEXT("PD_Core.PD_Core"));}
    double Floor(double X) const
    {
        switch(Kind)
        {
            case 1:return 77.;
            case 12:return 36.;
            case 13:return 37.;
            default:return Skin(X)-5.;
        }
    }
    double Along(double X) const {return (X-Rear)/(Front-Rear);}
    double Skin(double X) const {return FMath::Lerp(RearZ,FrontZ,Along(X));}
    FString Asset(bool Lid) const
    {
        return FString::Printf(TEXT("/Game/Vehicles/LiftPanels/SM_%02d_%s"),Kind,Lid?TEXT("Bonnet"):TEXT("Body"));
    }
};
inline const FCut Fleet[]={
    {11, TEXT("/Game/Vehicles/OriginalMotion/KlinRaceBuggy/PD_Core.PD_Core"), 85, 205, 40, 19, 1, -37,
        {{86,0},{86,18},{85,36},{88,40},{104,41},{130,35},{160,29},{186,24},{201,20},{205,18},{206,10},{206,0}}},
    {16, TEXT("/Game/Vehicles/ImpactParts/Hornet/PD_7.PD_7"), 99, 214, 54, 40, 46, 13,
        {{99,0},{99,34},{98.5,50},{100,53},{127,51},{157,48},{181,45},{201,41},{214,39},{215,28},{215,0}}},
    {14, TEXT("/Game/Vehicles/ImpactParts/Barracuda/PD_7.PD_7"), 99, 239, 57, 72, 43, 20,
        {{100,0},{99,18},{97,38},{96,56.5},{136,58},{184,60},{216,61},{217,73},{235,74},{238,70},{239,40},{240,0}}},
    {15, TEXT("/Game/Vehicles/ImpactParts/Vector/PD_7.PD_7"), 106, 222, 55, 52, 39, -6,
        {{106,0},{106,45},{105.5,55},{128,54.5},{163,53.5},{184,52.5},{211,52},{222,51},{222,28},{222,0}}},
    {17, TEXT("/Game/Vehicles/ImpactParts/Ricochet/PD_7.PD_7"), 84, 199, 52, 55, 56, 41,
        {{85,0},{84,30},{84,51.5},{108,53},{139,54},{174,54.5},{199,55},{200,30},{200,0}}},
    {18, TEXT("/Game/Vehicles/ImpactParts/Klyk/PD_7.PD_7"), 56, 220, 49, 42, 45, 17,
        {{58,0},{57,22},{55,49.5},{90,49},{128,47.5},{170,46},{198,44},{213,42.5},{216,25},{219,10},{220,0}}},
    {19, TEXT("/Game/Vehicles/ImpactParts/Bizon/PD_7.PD_7"), 112, 189, 53, 47, 42, 34,
        {{112,0},{111.5,29},{111,52.5},{136,52},{161,51.5},{182,49},{188,46},{189,37},{189,0}}},
    {20, TEXT("/Game/Vehicles/ImpactParts/Kometa/PD_7.PD_7"), 76, 228, 58, 60, 44, 15,
        {{76,0},{76,32},{75,57.5},{102,58},{152,59},{181,60},{212,60},{214,48},{217,34},{222,19},{229,0}}},
    {21, TEXT("/Game/Vehicles/ImpactParts/Virazh/PD_7.PD_7"), 116, 219, 72, 35, 25, -10,
        {{116,0},{115,15},{112,30},{106,45},{100,56},{88,75},{109,72},{125,60},{146,57},{172,49},{192,42},{211,37},{218,36},{219,26},{219,0}}},
    {22, TEXT("/Game/Vehicles/ImpactParts/Forsazh/PD_7.PD_7"), 79, 199, 69, 72, 41, 18,
        {{79,0},{79,32},{78,57},{77,69},{113,70},{159,71},{198,72},{199,58},{199,34},{200,0}}},
    {23, TEXT("/Game/Vehicles/ImpactParts/Tesak/PD_7.PD_7"), 83, 217, 31, 32, 12, -7,
        {{83,0},{83,30},{90,32},{115,32},{159,31},{186,31},{205,32},{214,32},{216,18},{216,0}}},
    {24, TEXT("/Game/Vehicles/Poloz/SM_Poloz_Body.SM_Poloz_Body"), 109, 212, 67, 65, 37, 29,
        {{109,0},{108,30},{107,53},{105.5,66},{118,67},{154,66},{180,65.5},{205,65},{211,64},{212,28},{212,0}}},
    {25, TEXT("/Game/Vehicles/Baklan/SM_Baklan_Body.SM_Baklan_Body"), 106, 221, 65, 65, 40, 32,
        {{106,0},{106,42},{106,65},{125,65},{165,65.5},{204,65.5},{219,64},{220,44},{221,0}}},
    {26, TEXT("/Game/Vehicles/BlackOrangeMuscle/IF_Body_ReadyForNewWheels.IF_Body_ReadyForNewWheels"), 66, 220, 68, 70, 12, 0,
        {{66,0},{65,24},{63,45},{58,59},{53,67},{98,68},{140,69},{180,70},{216,70},{218,48},{220,24},{222,0}}},
    {27, TEXT("/Game/Vehicles/BlackOrangeMuscle43/Sedan/IF_Body_Repaired.IF_Body_Repaired"), 108, 222, 77, 42, 23, -7,
        {{108,0},{106,23},{102,45},{95,63},{87,78},{118,73},{152,61},{178,51},{197,45},{210,40},{220,39},{223,16},{223,0}}},
    {28, TEXT("/Game/Vehicles/Mirage/IF_Body.IF_Body"), 63, 219, 65, 31, 36, 9,
        {{63,0},{62,21},{60,37},{57,53},{55,64},{76,62},{109,58},{130,54},{160,48},{185,41},{202,35},{214,31},{217,17},{219,0}}},
    {12, TEXT("/Game/Vehicles/OriginalMotion/ArmoredBuggy/PD_2.PD_2"), 111, 184, 39, 39, 79, 44,
        {{111,0},{111,25},{105,37},{108,44},{126,43},{133,39},{178,39},{184,26},{184,0}}, FVector(129.916798,2.545313,53.961758)},
    {13, TEXT("/Game/Vehicles/OriginalMotion/MuscleCar/PD_2.PD_2"), 80, 203, 89, 89, 44, 41,
        {{80,0},{81,37},{82,61},{81,74},{77,88},{109,89},{157,89},{201,89},{204,74},{204,0}}, FVector(139.704171,1.149362,50.829783)},
    {1, TEXT("/Game/Vehicles/OriginalMotion/RocketVan/PD_2.PD_2"), 150, 212, 49, 51, 80, 54,
        {{154,0},{153,24},{151,40},{150,48},{168,49},{190,51},{205,51},{210,46},{212,25},{212,0}}, FVector(153.458747,-2.785169,50.599922)},
};
inline const FCut* Find(int32 Kind)
{
    for(const FCut& Cut:Fleet)if(Cut.Kind==Kind&&!Cut.IsTrim())return &Cut;
    return nullptr;
}
inline const FCut* FindTrim(int32 Kind)
{
    for(const FCut& Cut:Fleet)if(Cut.Kind==Kind&&Cut.IsTrim())return &Cut;
    return nullptr;
}
}
