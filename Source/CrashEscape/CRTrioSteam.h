#pragma once
#include "CoreMinimal.h"

namespace CRTrioLan { struct FMatch; }
namespace CRTrioSteam
{
    // One representative of an existing lobby submits the whole party.
    // Initiate and tick on the game thread only.
    class FPool
    {
    public:
        FPool();
        ~FPool();
        FPool(const FPool&)=delete;
        FPool& operator=(const FPool&)=delete;
        static bool Configured();
        bool Open(int32 Size,int32 GamePort);
        void Close();
        void Tick();
        int32 Found() const;
        bool Ready(CRTrioLan::FMatch& Out) const;
        bool Offline() const;
    private:
        struct FState;
        TUniquePtr<FState> State;
    };
}
