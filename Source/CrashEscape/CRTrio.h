#pragma once
#include "CoreMinimal.h"
class UWorld;
class ACRDriver;
class ACRGameState;

namespace CRTrio
{
    // Reserved high bit of the replicated round settings. Individual gameplay
    // experiments occupy the lower seven. Selection is server-owned.
    constexpr uint8 ModeBit=0x80;
    constexpr int Players=6;
    bool Requested(const FString& Map,const FString& Options);
    bool Active(const UWorld* W);
    inline int32 TeamForId(int32 Id){return Id<=0||Id>Players?0:Id<=3?1:2;}
    inline int32 GridSlot(int32 Id){return Id<=3?Id-1:Id+2;}
    int32 Side(const ACRDriver* D);
    bool Allied(const ACRDriver* A,const ACRDriver* B);
    int32 Vacant(const UWorld* W);
    void Assign(ACRDriver* D,int32 Id);
    FIntPoint Remaining(UWorld* W);
    void Score(ACRGameState& State);
    void Probe(UWorld* W);
}
