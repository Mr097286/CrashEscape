#pragma once

#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace CRMenuArena
{
    enum class EChoice : uint8 { Oval, Bowl, Workshop };
    // Distinct from the three normal matchmaking flows and garage-only mode.
    inline constexpr int32 QuickTrio=4;
    inline constexpr int32 Foundry=5;
    inline constexpr int32 FoundryGarage=6;
    inline constexpr int32 PilotGallery=7;
    inline constexpr bool IsCircuit(int32 Mode){return Mode==Foundry||Mode==FoundryGarage;}
    inline constexpr bool IsStandaloneGarage(int32 Mode){return Mode==3||Mode==FoundryGarage;}
    // This tag lives only on the controller making the local menu selection.
    // The host's map, not a local menu choice, determines the arena on join.
    inline const FName WorkshopTag(TEXT("CR_MountainWorkshop"));
    inline const FName TrioTag(TEXT("CR_MenuTrio"));

    inline bool TrioSelected(const AActor& Controller)
    {
        return Controller.ActorHasTag(WorkshopTag)&&Controller.ActorHasTag(TrioTag);
    }

    inline void SetTrio(AActor& Controller,bool bEnabled)
    {
        if(bEnabled&&Controller.ActorHasTag(WorkshopTag))Controller.Tags.AddUnique(TrioTag);
        else Controller.Tags.Remove(TrioTag);
    }

    inline FString LaunchOptions(bool bTrio,bool bHost,bool bQuick=false)
    {
        if(bQuick&&bTrio&&bHost)return TEXT("Trio=1?Bots=5?Match=1?listen?Room=1?Quick=1");
        if(bTrio)return bHost?TEXT("Trio=1?Bots=5?Match=1?listen?Room=1"):TEXT("Trio=1?Bots=5?Match=1");
        return bHost?TEXT("listen?Bots=14?Match=1?Room=1"):TEXT("Bots=14?Match=1");
    }

    inline EChoice Selected(const AActor& Controller,bool bOval)
    {
        if(Controller.ActorHasTag(WorkshopTag))return EChoice::Workshop;
        return bOval?EChoice::Oval:EChoice::Bowl;
    }

    inline void Select(AActor& Controller,bool& bOval,EChoice Value)
    {
        bOval=Value==EChoice::Oval;
        if(Value==EChoice::Workshop)Controller.Tags.AddUnique(WorkshopTag);
        else
        {
            Controller.Tags.Remove(WorkshopTag);
            SetTrio(Controller,false);
        }
    }

    inline EChoice Active(const UWorld& World)
    {
        const FString Name=World.GetMapName();
        if(Name.EndsWith(TEXT("MountainWorkshop")))return EChoice::Workshop;
        if(Name.EndsWith(TEXT("CrashBowlConcept")))return EChoice::Oval;
        return EChoice::Bowl;
    }

    inline const TCHAR* Package(EChoice Value)
    {
        switch(Value)
        {
        case EChoice::Workshop:return TEXT("/Game/Maps/MountainWorkshop");
        case EChoice::Oval:return TEXT("/Game/Maps/CrashBowlConcept");
        default:return TEXT("/Game/Maps/CrashBowl");
        }
    }

    inline const TCHAR* Label(EChoice Value)
    {
        switch(Value)
        {
        case EChoice::Workshop:return TEXT("Горная мастерская");
        case EChoice::Oval:return TEXT("Овал");
        default:return TEXT("CrashBowl");
        }
    }
}
