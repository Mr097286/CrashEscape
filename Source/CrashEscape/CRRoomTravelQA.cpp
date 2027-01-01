#include "CRGame.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void CRRoomTravelQA(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRRoomTravelQA")))return;
    static TWeakObjectPtr<UWorld> Current;static int Round=0,Stage=0;static float At=0;
    const float Now=W->GetTimeSeconds();auto* S=W->GetGameState<ACRGameState>();if(!S)return;
    if(Current.Get()!=W){Current=W;++Round;Stage=0;At=Now;}
    if(W->GetNetMode()==NM_Client)
    {
        if(Round>=2&&Now-At>3&&!S->bWaitingForHost&&W->GetFirstPlayerController()->GetPawn())
        {UE_LOG(LogTemp,Display,TEXT("CR_ROOM_TRAVEL_CLIENT_OK round=%d"),Round);FPlatformMisc::RequestExitWithStatus(false,0);}
        return;
    }
    int Players=0,Bots=0;for(TActorIterator<ACRDriver> It(W);It;++It)if(!It->IsA<ACRMonkey>()&&It->GetController()){Players+=It->IsPlayerControlled();Bots+=It->bBot;}
    if(Round==1&&Stage==0&&Players>=2)
    {W->GetAuthGameMode<ACRGameMode>()->StartRoomMatch();Stage=1;At=Now;}
    if(Round==1&&Stage==1&&Now-At>3)
    {
        if(Players!=2||Bots!=8||S->bWaitingForHost){UE_LOG(LogTemp,Error,TEXT("CR_ROOM_TRAVEL_FAILED first players=%d bots=%d waiting=%d"),Players,Bots,S->bWaitingForHost);FPlatformMisc::RequestExitWithStatus(false,1);return;}
        UE_LOG(LogTemp,Display,TEXT("CR_ROOM_TRAVEL_FIRST_OK players=2 bots=8"));S->bOver=true;S->RestartAt=Now+.3f;Stage=2;
    }
    if(Round==2&&Stage==0&&Players==2)
    {
        if(Bots!=8||S->bWaitingForHost){UE_LOG(LogTemp,Error,TEXT("CR_ROOM_TRAVEL_FAILED second players=%d bots=%d waiting=%d"),Players,Bots,S->bWaitingForHost);FPlatformMisc::RequestExitWithStatus(false,1);return;}
        Stage=1;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_ROOM_TRAVEL_SECOND_OK players=2 bots=8 autostart=1"));
    }
    if(Round==2&&Stage==1&&Now-At>8){UE_LOG(LogTemp,Display,TEXT("CR_ROOM_TRAVEL_SERVER_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>90){UE_LOG(LogTemp,Error,TEXT("CR_ROOM_TRAVEL_FAILED timeout round=%d players=%d bots=%d"),Round,Players,Bots);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
