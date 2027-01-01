#include "CRGame.h"
#include "CRBowl.h"
#include "CRBotLearning.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#if !UE_BUILD_SHIPPING
#include "CRArenaClearanceQA.inl"
#endif

void CRBotRoadQA(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRArenaClearanceQA"))){CRArenaClearance::Tick(W);return;}
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRBotRoadQA"))||W->GetNetMode()==NM_Client)return;
    static TWeakObjectPtr<UWorld> Current;static TSet<TWeakObjectPtr<ACRDriver>> Outside,Returned;
    static float Next=0;static int Peak=0;static FString CSV;
    const float Now=W->GetTimeSeconds();auto* S=W->GetGameState<ACRGameState>();if(!S||S->bWaitingForHost||S->bLobby)return;
    if(Current!=W){Current=W;Outside.Reset();Returned.Reset();Next=0;Peak=0;CSV=TEXT("seconds,bot,kind,x,y,z,speed,boundary,touring,tours,stucks\n");}
    if(Now<Next)return;Next=Now+1;
    int Occupied=0,Tours=0,Stucks=0;
    for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot&&!It->IsA<ACRMonkey>())
    {
        Tours+=It->BotToursCompleted;Stucks+=It->BotStuckEvents;
        if(!It->Vehicle)continue;++Occupied;const FVector P=It->Vehicle->GetActorLocation();const float Boundary=ACRBowl::BoundaryDistance(P);
        if(Boundary>1800)Outside.Add(*It);
        if(Boundary<-1000&&Outside.Contains(*It))Returned.Add(*It);
        CSV+=FString::Printf(TEXT("%.1f,%s,%d,%.0f,%.0f,%.0f,%.0f,%.0f,%d,%d,%d\n"),Now,*It->GetName(),int(It->Vehicle->Kind),P.X,P.Y,P.Z,It->GetVelocity().Size2D(),Boundary,It->IsBotTouring(),It->BotToursCompleted,It->BotStuckEvents);
    }
    Peak=FMath::Max(Peak,Occupied);
    if(int(Now)%15==0)UE_LOG(LogTemp,Display,TEXT("CR_BOT_ROAD_PROGRESS time=%.0f occupied=%d visited_outer=%d tours=%d stucks=%d"),Now,Occupied,Outside.Num(),Tours,Stucks);
    if(Now>125||S->bOver)
    {
        if(auto* Memory=W->GetSubsystem<UCRBotLearning>())Memory->Flush();
        FString Out=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("AI/road-qa.csv"));FParse::Value(FCommandLine::Get(),TEXT("CRBotRoadCSV="),Out);
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Out),true);FFileHelper::SaveStringToFile(CSV,*Out);
        const bool OK=Peak>=6&&Outside.Num()>=4&&Returned.Num()>=2&&Tours>=2;
        UE_LOG(LogTemp,Display,TEXT("CR_BOT_ROAD_RESULT success=%d time=%.1f peak=%d visited_outer=%d returned=%d tours=%d stucks=%d"),OK,Now,Peak,Outside.Num(),Returned.Num(),Tours,Stucks);
        FPlatformMisc::RequestExitWithStatus(false,OK?0:1);
    }
#endif
}
