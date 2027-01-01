#pragma once
#include "CoreMinimal.h"

// Identical signed stations to CRRaceTyres::Layout, measured in the
// native visual rows. No changes to the collision strip or tyre placement.
namespace CRRaceTyreRail
{
// Only skip the native rails after the course has installed the kit.
// Null-RHI and builds without the pack retain the previous fallback.
inline const FName ScanTag(TEXT("CR_QuixelMainRails"));
inline bool PitOrTunnel(double T){return T<.066||T>.966||(T>.625&&T<.706);}
enum class ETrack : uint8 { Pass, Rift, Port };
inline bool Bay(ETrack Track,int32 Row,int32 Sign)
{
    constexpr double Sites[][7]={
        {.045,-.182,-.397,-.578,-.724,.806,-.888},
        {.045,-.119,-.323,-.369,.494,-.661,-.861},
        {.045,-.203,-.382,-.425,.538,-.665,-.809}};
    const int32 Count=Track==ETrack::Pass?2060:Track==ETrack::Rift?800:480;
    const int32 Half=Track==ETrack::Pass?10:Track==ETrack::Rift?3:4;
    for(double Site:Sites[int32(Track)])if(Site*Sign>0.)
    {
        const int32 Centre=FMath::RoundToInt(FMath::Abs(Site)*Count);
        if(Row>=Centre-Half&&Row<Centre+Half)return true;
    }
    return false;
}
}
