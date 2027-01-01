#include "CRTrio.h"
#include "CRGame.h"
#include "CRGameplayExperiments.h"
#include "CRWorkshopStart.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"

namespace CRTrio
{
static_assert((CRGameplay::All&ModeBit)==0,"Reserve a unique flag for the team match");
bool Requested(const FString& Map,const FString& Options)
{
    return Map.EndsWith(TEXT("MountainWorkshop"))&&UGameplayStatics::GetIntOption(Options,TEXT("Trio"),0)==1;
}

bool Active(const UWorld* W)
{
    const auto* S=W?W->GetGameState<ACRGameState>():nullptr;
    return S&&(S->GameplayFeatures&ModeBit)!=0&&CRWorkshopStart::Active(W);
}
int32 Side(const ACRDriver* D)
{
    return IsValid(D)&&Active(D->GetWorld())&&!D->IsA<ACRMonkey>()?TeamForId(D->MinimapId):0;
}
bool Allied(const ACRDriver* A,const ACRDriver* B)
{
    if(!A||!B||A==B||A->GetWorld()!=B->GetWorld())return false;
    const int32 T=Side(A);
    return T!=0&&T==Side(B);
}
int32 Vacant(const UWorld* W)
{
    if(!Active(W))return INDEX_NONE;
    uint32 Taken=0;
    for(TActorIterator<ACRDriver> It(W);It;++It)
        if(!It->IsActorBeingDestroyed()&&!It->IsA<ACRMonkey>()&&TeamForId(It->MinimapId))Taken|=1u<<It->MinimapId;
    for(int32 I=1;I<=Players;++I)if(!(Taken&(1u<<I)))return I;
    return INDEX_NONE;
}
void Assign(ACRDriver* D,int32 Id)
{
    if(!D||!D->HasAuthority()||!TeamForId(Id)||!Active(D->GetWorld()))return;
    D->MinimapId=Id;
    auto* S=D->GetWorld()->GetGameState<ACRGameState>();
    S->NextMinimapId=FMath::Max(S->NextMinimapId,Id+1);
    D->ForceNetUpdate();
}
FIntPoint Remaining(UWorld* W)
{
    FIntPoint Count(0,0);
    for(TActorIterator<ACRDriver> It(W);It;++It)
    {
        if(It->bDead||It->HumanHealth<=0||!It->GetController()||It->IsActorBeingDestroyed()||It->IsA<ACRMonkey>())continue;
        if(TeamForId(It->MinimapId)==1)++Count.X;
        if(TeamForId(It->MinimapId)==2)++Count.Y;
    }
    return Count;
}
void Score(ACRGameState& S)
{
    const FIntPoint Live=Remaining(S.GetWorld());
    const int32 Winner=Live.X==Live.Y?0:Live.X>Live.Y?1:2;
    S.WinnerCharacter=-1;
    S.Winner=FString::Printf(TEXT("%s   %d : %d"),Winner==1?TEXT("ПОБЕДА СИНИХ"):Winner==2?TEXT("ПОБЕДА ОРАНЖЕВЫХ"):TEXT("НИЧЬЯ"),Live.X,Live.Y);
    for(auto& Row:S.MatchRoster)
        Row.Place=!Winner||Winner==TeamForId(Row.Id)?1:2;
    S.MatchRoster.StableSort([](const FCRMatchParticipant& A,const FCRMatchParticipant& B){return A.Place<B.Place;});
    UE_LOG(LogTemp,Display,TEXT("CR_TRIO_END blue=%d orange=%d team=%d"),Live.X,Live.Y,Winner);
}
}
#if !UE_BUILD_SHIPPING
#include "TimerManager.h"
#include "UnrealClient.h"
#include "HAL/FileManager.h"
#include "GameFramework/GameSession.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
namespace CRTrio
{
struct FCheck : TSharedFromThis<FCheck>
{
    TWeakObjectPtr<UWorld> World;
    int Stage=0,Wait=0,Rows=0;
    void Queue()
    {
        if(auto* W=World.Get())W->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Self=AsShared()](){ Self->Run(); }));
    }
    void Stop(bool OK)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_TRIO_AUDIT ok=%d stage=%d"),int(OK),Stage);
        FPlatformMisc::RequestExitWithStatus(false,OK?0:1);
    }
    void Run()
    {
        auto* W=World.Get();if(!W)return;
        auto* GM=W->GetAuthGameMode<ACRGameMode>();
        auto* S=W->GetGameState<ACRGameState>();
        if(!GM||!S||!Active(W)||++Wait>550){Stop(false);return;}
        if(Stage==0&&S->bWaitingForHost)
        {
            if(GM->GetNumPlayers()<1){Queue();return;}
            GM->StartRoomMatch();
        }
        const auto Live=Remaining(W);
        if(Stage==0)
        {
            if(Live.X+Live.Y<6){Queue();return;}
            S->UpdateMatchRoster();
            int32 Cars=0,Allies=0,Opponents=0,Lanes=0;
            TSet<int32> Ids;
            for(TActorIterator<ACRDriver> It(W);It;++It)
            {
                if(!Side(*It))continue;
                Ids.Add(It->MinimapId);
                if(It->Vehicle)
                {
                    ++Cars;
                    const auto Start=CRWorkshopStart::Slot(GridSlot(It->MinimapId));
                    if(FVector::Dist2D(Start.GetLocation(),It->Vehicle->GetActorLocation())<115.)++Lanes;
                }
                for(TActorIterator<ACRDriver> J(W);J;++J)if(Side(*J)&&*J!=*It)
                    Allied(*It,*J)?++Allies:++Opponents;
            }
            UE_LOG(LogTemp,Display,TEXT("CR_TRIO_GRID cars=%d lanes=%d sides=%d/%d roster=%d allies=%d opponents=%d"),
                Cars,Lanes,Live.X,Live.Y,S->MatchRoster.Num(),Allies,Opponents);
            if(Cars!=6||Ids.Num()!=6||Lanes!=6||Live.X!=3||Live.Y!=3||Allies!=12||Opponents!=18||
               S->MatchRoster.Num()!=6||Vacant(W)!=INDEX_NONE){Stop(false);return;}
            Stage=1;
        }
        else if(Stage==1)
        {
            if(S->IsStarting()||W->GetTimeSeconds()<S->StartTime+.35f){Queue();return;}
            // Isolate last-team-standing from individual winner scoring.
            for(TActorIterator<ACRDriver> It(W);It;++It)if(Side(*It)==2&&It->MinimapId!=4)It->bDead=true;
            Stage=2;
        }
        else if(Stage==2)
        {
            if(S->bOver||Live!=FIntPoint(3,1)){Stop(false);return;}
            for(TActorIterator<ACRDriver> It(W);It;++It)if(Side(*It)==2)It->bDead=true;
            Stage=3;
        }
        else if(Stage==3&&S->bOver)
        {
            for(const auto& Row:S->MatchRoster)if(Row.Place==TeamForId(Row.Id))++Rows;
            Stop(Rows==6&&Live==FIntPoint(3,0)&&S->Winner.Contains(TEXT("СИНИХ")));return;
        }
        Queue();
    }
};
}
#endif
#if !UE_BUILD_SHIPPING
namespace CRTrio
{
struct FRoundWatch : TSharedFromThis<FRoundWatch>
{
    struct FDrive
    {
        TWeakObjectPtr<ACRVehicle> LastCar;
        FVector Last=FVector::ZeroVector;
        double Distance=0.,Wait=0.,Worst=0.;
        int32 Recoveries=0;
    };
    TMap<int32,FDrive> Travel;
    FString Capture;
    TWeakObjectPtr<UWorld> World;
    int32 Shot=0;
    bool Measure=false;
    void Queue()
    {
        if(auto* W=World.Get())W->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Self=AsShared()](){ Self->Run(); }));
    }
    void Run()
    {
        auto* W=World.Get();if(!W)return;
        auto* S=W->GetGameState<ACRGameState>();if(!S||S->bWaitingForHost){Queue();return;}
        const double Time=S->GetServerWorldTimeSeconds()-S->StartTime;
        if(!Capture.IsEmpty()&&Shot<3&&!FScreenshotRequest::IsScreenshotRequested()&&Time>=(-1.6+Shot*1.72))
        {
            if(auto* PC=W->GetFirstPlayerController())if(!Shot)PC->ConsoleCommand(TEXT("DisableAllScreenMessages"));
            FScreenshotRequest::RequestScreenshot(Capture/FString::Printf(TEXT("team%d.png"),Shot++),true,false);
        }
        if(Time<0.){Queue();return;}
        if(!Measure&&Shot>=3&&!FScreenshotRequest::IsScreenshotRequested()){FPlatformMisc::RequestExit(false);return;}
        for(TActorIterator<ACRDriver> It(W);It;++It)
        {
            if(!It->bBot||It->bDead||It->IsA<ACRMonkey>())continue;
            auto& R=Travel.FindOrAdd(It->MinimapId);
            auto* V=It->Vehicle.Get();
            if(!V||V->Health<=0||V->IsTeleporting()||V->IsEngineDisabled())
            {R.LastCar.Reset();R.Wait=0.;continue;}
            const auto P=V->GetActorLocation();
            if(R.LastCar==V)
            {
                const double Delta=FVector::Dist2D(P,R.Last);
                if(Delta<500.)R.Distance+=Delta;
                if(V->GetVelocity().Size2D()<95.)
                {
                    R.Wait+=W->GetDeltaSeconds();
                    R.Worst=FMath::Max(R.Worst,R.Wait);
                }
                else
                {
                    if(R.Wait>.65)++R.Recoveries;
                    R.Wait=0.;
                }
            }
            R.LastCar=V;R.Last=P;
        }
        if(Time<42.&&!S->bOver){Queue();return;}
        int32 Moving=0;
        for(const auto& Pair:Travel)
        {
            const auto& R=Pair.Value;
            Moving+=R.Distance>1000.;
            UE_LOG(LogTemp,Display,TEXT("CR_BOT_RUN id=%d metres=%.1f longest_slow_s=%.2f recoveries=%d"),Pair.Key,R.Distance*.01,R.Worst,R.Recoveries);
        }
        const int32 Count=Active(W)?5:14;
        UE_LOG(LogTemp,Display,TEXT("CR_BOT_ROUND team=%d bots=%d moving=%d seconds=%.2f"),int(Active(W)),Travel.Num(),Moving,Time);
        FPlatformMisc::RequestExitWithStatus(false,Moving==Count?0:1);
    }
};
}
#endif
void CRTrio::Probe(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    if(!GIsEditor&&W&&W->GetNetMode()!=NM_Client&&FParse::Param(FCommandLine::Get(),TEXT("CRTrioAudit")))
    {
        auto Check=MakeShared<FCheck>();Check->World=W;Check->Queue();
    }
    else if(!GIsEditor&&W&&W->GetNetMode()==NM_Standalone&&CRWorkshopStart::Active(W))
    {
        FString Folder;
        const bool Measure=FParse::Param(FCommandLine::Get(),TEXT("CRBotRun"));
        if(FParse::Value(FCommandLine::Get(),TEXT("CRTrioPicture="),Folder)||Measure)
        {
            auto Watch=MakeShared<FRoundWatch>();Watch->World=W;Watch->Measure=Measure;Watch->Capture=Folder;
            if(!Folder.IsEmpty())IFileManager::Get().MakeDirectory(*Folder,true);
            Watch->Queue();
        }
    }
#endif
}
