#include "CRGame.h"
#include "CRPickups.h"
#include "CRRoundReplay.h"
#include "AIController.h"
#include "Camera/CameraActor.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "Widgets/SWidget.h"

void CRRoundReplayQATick(ACRController* Controller,const TSharedPtr<SWidget>& Menu)
{
#if !UE_BUILD_SHIPPING
    static const bool Enabled=FParse::Param(FCommandLine::Get(),TEXT("CRRamReplaySmoke"));
    if(!Enabled||Controller->bMenuMap||!Controller->HasAuthority())return;

    auto* World=Controller->GetWorld();
    auto* Driver=Cast<ACRDriver>(Controller->GetPawn());
    auto* State=World->GetGameState<ACRGameState>();
    auto* Mode=World->GetAuthGameMode<ACRGameMode>();
    auto* Replay=World->GetSubsystem<UCRRoundReplay>();
    if(!Driver||!State||!Mode||!Replay||State->bLobby||State->bWaitingForHost||State->IsStarting())return;

    enum class EStage { Setup, LeadIn, Drive, FollowThrough, Results, Play, Watch, Restored, Done };
    static EStage Stage=EStage::Setup;
    static TWeakObjectPtr<ACRVehicle> Attacker,Victim;
    static TWeakObjectPtr<AActor> PreviousView;
    static float At=0,InitialHealth=0;
    static int32 InitialHits=0;
    static bool SawDamagedGhost=false;
    static FString ProofFolder;
    const float Now=World->GetTimeSeconds();
    const auto Fail=[&](const TCHAR* Message)
    {
        UE_LOG(LogTemp,Error,TEXT("CR_RAM_REPLAY_SMOKE_FAIL stage=%d %s"),int32(Stage),Message);
        Stage=EStage::Done;
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    const auto Shot=[&](const TCHAR* Name)
    {
        if(!ProofFolder.IsEmpty()) FScreenshotRequest::RequestScreenshot(ProofFolder/Name,true,false);
    };

    switch(Stage)
    {
    case EStage::Setup:
    {
        if(State->bOver){Fail(TEXT("round ended before fixture setup"));return;}
        FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),ProofFolder);
        if(!ProofFolder.IsEmpty()) IFileManager::Get().MakeDirectory(*ProofFolder,true);
        for(TActorIterator<ACRDriver> It(World);It;++It)
        {
            if(It->Vehicle) It->ExitVehicle(true);
            if(*It==Driver) continue;
            It->SetActorTickEnabled(false);
            It->SetActorHiddenInGame(true);
            It->SetActorEnableCollision(false);
            It->SetActorLocation(FVector(-18000,-18000,200));
        }
        for(TActorIterator<ACRVehicle> It(World);It;++It) It->Destroy();
        for(TActorIterator<ACRPowerup> It(World);It;++It) It->Destroy();
        State->EndTime=Now+60.f;

        // Use the arena-floor rear impact also exercised by the derby smoke.
        FActorSpawnParameters Parameters;
        Parameters.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Attacker=World->SpawnActor<ACRVehicle>(FVector(-3100,-1500,120),FRotator::ZeroRotator,Parameters);
        Victim=World->SpawnActor<ACRVehicle>(FVector(-1970,-1500,120),FRotator::ZeroRotator,Parameters);
        if(!Attacker.IsValid()||!Victim.IsValid()){Fail(TEXT("could not spawn the collision pair"));return;}
        Attacker->Configure(ECRVehicleKind::Muscle);
        Victim->Configure(ECRVehicleKind::Barracuda);
        Attacker->ParkOnGround();
        Victim->ParkOnGround();
        auto* Opponent=World->SpawnActor<ACRDriver>(Victim->GetActorLocation()+FVector(0,260,0),FRotator::ZeroRotator,Parameters);
        auto* AI=World->SpawnActor<AAIController>();
        if(!Opponent||!AI){Fail(TEXT("could not spawn the opponent"));return;}
        AI->Possess(Opponent);
        Opponent->bBot=true;
        Opponent->ParticipantName=TEXT("Барракуда");
        if(!Opponent->Enter(Victim.Get())){Fail(TEXT("could not seat the opponent"));return;}
        Opponent->SetActorTickEnabled(false);
        Driver->SetActorLocation(Attacker->GetActorLocation()+FVector(0,-240,0));
        if(!Driver->Enter(Attacker.Get())){Fail(TEXT("could not seat the player"));return;}
        At=Now;
        Stage=EStage::LeadIn;
        break;
    }
    case EStage::LeadIn:
        if(Now<At+1.25f)break;
        if(!Attacker.IsValid()||!Victim.IsValid()){Fail(TEXT("collision pair disappeared"));return;}
        InitialHealth=Victim->Health;
        InitialHits=Driver->RamHits;
        Attacker->bCoasting=true;
        Attacker->Collision->SetPhysicsLinearVelocity(FVector(2250,0,0));
        At=Now;
        Stage=EStage::Drive;
        break;
    case EStage::Drive:
        if(!Victim.IsValid()){Fail(TEXT("target disappeared before impact"));return;}
        if(Victim->Health<InitialHealth&&Driver->RamHits>InitialHits)
        {
            UE_LOG(LogTemp,Display,TEXT("CR_RAM_REPLAY_SMOKE_IMPACT damage=%.1f dents=%d"),InitialHealth-Victim->Health,Victim->Dents.Num());
            At=Now;
            Stage=EStage::FollowThrough;
        }
        else if(Now>At+4.f) Fail(TEXT("no real damaging ram was registered"));
        break;
    case EStage::FollowThrough:
        if(Now<At+1.55f)break;
        Mode->FinishRound();
        At=Now;
        Stage=EStage::Results;
        break;
    case EStage::Results:
        if(!Menu.IsValid()||!State->RamReplay.IsReady()||!Replay->CanPlay(*Controller))
        {
            if(Now>At+3.f) Fail(TEXT("result screen did not offer the recorded ram"));
            break;
        }
        if(State->RamReplay.FirstKind!=ECRVehicleKind::Muscle||State->RamReplay.SecondKind!=ECRVehicleKind::Barracuda
            ||State->RamReplay.SecondAfter.Dents.Num()<=State->RamReplay.SecondBefore.Dents.Num())
        {
            Fail(TEXT("recording did not preserve the pair and real damage"));
            return;
        }
        Shot(TEXT("01-round-results.png"));
        Stage=EStage::Play;
        break;
    case EStage::Play:
        PreviousView=Controller->GetViewTarget();
        Replay->Play(*Controller,Menu.ToSharedRef());
        if(!Replay->IsPlaying(*Controller)||Menu->GetVisibility()!=EVisibility::Collapsed
            ||!Cast<ACameraActor>(Controller->GetViewTarget())||Controller->GetViewTarget()==PreviousView.Get())
        {
            Fail(TEXT("replay failed to switch from results to the arena camera"));
            return;
        }
        Stage=EStage::Watch;
        At=Now;
        break;
    case EStage::Watch:
        if(Replay->IsPlaying(*Controller))
        {
            for(TActorIterator<ACRVehicle> It(World);It&&!SawDamagedGhost;++It)
            {
                if(*It==Victim.Get()||It->Kind!=ECRVehicleKind::Barracuda||It->GetActorEnableCollision()||It->Dents.IsEmpty())continue;
                SawDamagedGhost=true;
                Shot(TEXT("02-best-ram.png"));
            }
            if(Now>At+10.f)Fail(TEXT("the replay did not finish"));
            break;
        }
        if(!SawDamagedGhost||Menu->GetVisibility()!=EVisibility::Visible||Controller->GetViewTarget()!=PreviousView.Get())
        {
            Fail(TEXT("the damaged replay car or restored results were missing"));
            return;
        }
        Shot(TEXT("03-results-restored.png"));
        At=Now;
        Stage=EStage::Restored;
        break;
    case EStage::Restored:
        if(Now<At+.3f)break;
        UE_LOG(LogTemp,Display,TEXT("CR_RAM_REPLAY_SMOKE_OK frames=%d hit_ms=%d damage=1 returned=1"),
            State->RamReplay.Frames.Num(),int32(State->RamReplay.HitTimeMs));
        Stage=EStage::Done;
        FPlatformMisc::RequestExitWithStatus(false,0);
        break;
    case EStage::Done:
        break;
    }
#endif
}
