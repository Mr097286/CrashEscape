#include "CRGame.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void CRMatchSoak(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRMatchSoak"))||W->GetNetMode()==NM_Client)return;
    static TWeakObjectPtr<UWorld> Current;static int Round=0,Frames=0,PeakCars=0,PeakMonkeys=0,Hitches=0;
    static double Last=0,MaxFrame=0;static bool Reported=false;static float FirstAction=-1;
    const double Real=FPlatformTime::Seconds();const float Now=W->GetTimeSeconds();
    if(Current.Get()!=W){Current=W;Frames=PeakCars=PeakMonkeys=Hitches=0;Last=Real;MaxFrame=0;Reported=false;FirstAction=-1;++Round;UE_LOG(LogTemp,Display,TEXT("CR_SOAK_START round=%d"),Round);}
    const double Dt=Real-Last;Last=Real;if(Now>2){++Frames;MaxFrame=FMath::Max(MaxFrame,Dt);Hitches+=Dt>.1;}
    auto* S=W->GetGameState<ACRGameState>();if(!S)return;
    int Occupied=0,Actions=0,Uses=0,Humans=0,Rams=0;float TotalHealth=0,CombatSeconds=0;
    for(TActorIterator<ACRDriver> It(W);It;++It)if(!It->IsA<ACRMonkey>())
    {++Humans;Occupied+=It->Vehicle!=nullptr;Actions+=It->AIActions;Uses+=It->VehiclesUsed;TotalHealth+=It->HumanHealth;Rams+=It->RamHits;CombatSeconds+=It->AICombatTime;}
    PeakCars=FMath::Max(PeakCars,Occupied);PeakMonkeys=FMath::Max(PeakMonkeys,S->Monkeys);
    if(FirstAction<0&&Actions>0)FirstAction=Now;
    if(!Reported&&S->bOver)
    {
        Reported=true;
        UE_LOG(LogTemp,Display,TEXT("CR_SOAK_COMBAT round=%d ram_hits=%d pursuit_seconds=%.1f features=%d"),Round,Rams,CombatSeconds,S->GameplayFeatures);
        UE_LOG(LogTemp,Display,TEXT("CR_SOAK_ROUND round=%d seconds=%.2f participants=%d survivors=%d overtime=%d peak_cars=%d peak_monkeys=%d actions=%d vehicle_uses=%d first_action=%.2f health=%.1f max_frame_ms=%.2f hitches100=%d frames=%d result=%s"),Round,Now-S->StartTime,Humans,S->Alive,S->bOvertime,PeakCars,PeakMonkeys,Actions,Uses,FirstAction,TotalHealth,MaxFrame*1000,Hitches,Frames,*S->Winner);
        if(PeakCars<2||Actions<2){UE_LOG(LogTemp,Error,TEXT("CR_SOAK_FAILED no meaningful bot play"));FPlatformMisc::RequestExitWithStatus(false,1);return;}
        if(Round>=10){UE_LOG(LogTemp,Display,TEXT("CR_SOAK_OK rounds=10"));FPlatformMisc::RequestExitWithStatus(false,0);return;}
        S->RestartAt=Now+1; // Only shorten the results screen, never gameplay.
    }
    if(Now-S->StartTime>310){UE_LOG(LogTemp,Error,TEXT("CR_SOAK_FAILED round timeout"));FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
