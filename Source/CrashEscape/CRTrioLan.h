#pragma once

#include "CoreMinimal.h"

namespace CRTrioLan
{
    struct FMatch
    {
        FString Host;
        FString Key;
        int32 First=0;
        bool Own=false;
    };

    // Owner is the listen server of a single group. Only explicitly queued
    // rooms open a socket. Poll on the game thread while the room is alive.
    class FPool
    {
    public:
        FPool();
        ~FPool();
        FPool(const FPool&)=delete;
        FPool& operator=(const FPool&)=delete;
        bool Open(int32 Size,int32 GamePort);
        void Close();
        void Tick();
        int32 Found() const;
        bool Ready(FMatch& Out) const;
    private:
        struct FState;
        TUniquePtr<FState> State;
    };
}
