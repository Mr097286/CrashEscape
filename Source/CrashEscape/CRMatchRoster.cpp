#include "CRMatchRoster.h"
#include "CRDerbyRooms.h"
#include "CRGame.h"
#include "CRTrio.h"
#include "CRTrioQueue.h"
#include "AIController.h"
#include "EngineUtils.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"

FString CRMatchRoster::CleanName(const FString& Input)
{
    FString Name;
    // Plain text only; preserve Unicode, spaces and Steam nick punctuation.
    for(TCHAR C:Input)
        if(C>=32&&C!=127&&C!=0x2028&&C!=0x2029&&!(C>=0x202A&&C<=0x202E)&&!(C>=0x2066&&C<=0x2069))Name.AppendChar(C);
    Name=Name.TrimStartAndEnd().Left(64);
    if(Name.Len()&&Name[Name.Len()-1]>=0xD800&&Name[Name.Len()-1]<=0xDBFF)Name.LeftChopInline(1);
    return Name;
}
FString CRMatchRoster::NameFor(const ACRDriver* D)
{
    if(!D)return TEXT("—");
    if(!D->bBot)if(const auto* PS=D->GetPlayerState())
        if(const FString N=CleanName(PS->GetPlayerName());!N.IsEmpty())return N;
    return D->ParticipantName.IsEmpty()?FString::Printf(TEXT("Игрок %02d"),D->MinimapId):D->ParticipantName;
}
void ACRGameState::UpdateMatchRoster()
{
    if(!HasAuthority()||bLobby||bOver)return;
    MatchRoster.Reset();
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
    {
        auto* D=*It;if(D->IsA<ACRMonkey>()||D->IsActorBeingDestroyed()||(!D->GetController()&&D->ParticipantName.IsEmpty()))continue;
        if(!D->MinimapId){D->MinimapId=NextMinimapId++;D->ForceNetUpdate();}
        D->ParticipantName=CRMatchRoster::NameFor(D);
        const auto* PS=D->GetPlayerState();
        if(PS&&PS->GetUniqueId().IsValid())D->ParticipantAccountId=PS->GetUniqueId()->ToString();
        auto& R=MatchRoster.AddDefaulted_GetRef();R.Id=D->MinimapId;R.Name=D->ParticipantName;
        R.bBot=D->bBot;R.bReplacement=D->bReplacementBot;R.bConnected=D->GetController()!=nullptr;R.bReady=D->bRoomReady;
        R.bAlive=!D->bDead&&D->HumanHealth>0;R.bInVehicle=IsValid(D->Vehicle);
        R.VehicleKind=R.bInVehicle?int32(D->Vehicle->Kind):D->LastDrivenVehicleKind;
        if(bWaitingForHost)if(const auto* PC=Cast<ACRController>(D->GetController());PC&&PC->PendingStartingVehicle>=0)
            R.VehicleKind=PC->PendingStartingVehicle;
        if(!R.bBot&&R.bConnected&&PS)R.PingMilliseconds=FMath::RoundToInt(PS->GetPingInMilliseconds());
    }
    MatchRoster.Sort([](const auto& A,const auto& B){return A.Id<B.Id;});
    ForceNetUpdate();
}
FString ACRGameMode::InitNewPlayer(APlayerController* PC,const FUniqueNetIdRepl& Id,const FString& Options,const FString& Portal)
{
    FString Error=Super::InitNewPlayer(PC,Id,Options,Portal);
    if(Error.IsEmpty())Error=CRTrioQueue::Validate(GetWorld(),Options,PC);
    if(Error.IsEmpty()&&UGameplayStatics::HasOption(Options,TEXT("FoundDerby")))Error=CRDerbyRooms::Validate(GetWorld());
    if(Error.IsEmpty())if(auto* C=Cast<ACRController>(PC))if(UGameplayStatics::HasOption(Options,TEXT("LoadoutCar")))
        C->QueueStartingVehicle(UGameplayStatics::GetIntOption(Options,TEXT("LoadoutCar"),-1));
    // UE's standard login pipeline takes the platform (Steam) nickname from
    // ULocalPlayer. Restore names longer than the engine's default 20 chars.
    if(Error.IsEmpty()&&PC&&PC->PlayerState)
    {
        FString Name=CRMatchRoster::CleanName(UGameplayStatics::ParseOption(Options,TEXT("Name")));
        if(Id.IsValid()&&Id->GetType()==FName(TEXT("NULL"))&&Name==CRMatchRoster::CleanName(Id->ToString()))Name.Reset();
        if(Name.IsEmpty())Name=FString::Printf(TEXT("Игрок %02d"),PC->PlayerState->GetPlayerId());
        ChangeName(PC,Name,false);
    }
    return Error;
}
void ACRController::PublishPlatformName()
{
    if(!IsLocalController())return;
    if(const auto* Local=GetLocalPlayer())
    {
        const auto Id=Local->GetPreferredUniqueNetId();
        // Null's nickname is a computer name plus GUID, not a public nickname.
        if(!Id.IsValid()||Id->GetType()==FName(TEXT("NULL")))return;
        if(const FString Name=CRMatchRoster::CleanName(Local->GetNickname());!Name.IsEmpty())ServerPlatformName(Name);
    }
}
void ACRController::ServerPlatformName_Implementation(const FString& Input)
{
    const float Now=GetWorld()->GetTimeSeconds();if(Now<NextNameChangeAt||!PlayerState)return;
    const FString Name=CRMatchRoster::CleanName(Input);if(Name.IsEmpty())return;
    NextNameChangeAt=Now+2;
    // This owning-controller RPC is display text, never an account/auth key.
    PlayerState->SetPlayerName(Name);PlayerState->ForceNetUpdate();
    if(auto* S=GetWorld()->GetGameState<ACRGameState>())S->UpdateMatchRoster();
}
bool ACRGameMode::HandOffDisconnectedPlayer(AController* PC)
{
    auto* W=GetWorld();auto* S=GetGameState<ACRGameState>();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;
    if(!HasAuthority()||!PC||!PC->IsA<APlayerController>()||!D||D->IsA<ACRMonkey>()||!S||S->bLobby||S->bWaitingForHost||S->bOver||
        W->bIsTearingDown||W->IsInSeamlessTravel()||!W->NextURL.IsEmpty())return false;
    // Snapshot identity before UnPossess clears the old PlayerState. Keep the
    // exact pawn, vehicle, rigid-body velocity, damage, inventory and cooldowns.
    D->ParticipantName=CRMatchRoster::NameFor(D);
    if(const auto* PS=PC->PlayerState.Get();PS&&PS->GetUniqueId().IsValid())D->ParticipantAccountId=PS->GetUniqueId()->ToString();
    auto* AI=W->SpawnActor<AAIController>();if(!AI)return false;
    PC->UnPossess();D->bBot=true;D->bReplacementBot=true;D->SetRecoveryHeld(false);
    if(D->Vehicle){D->Vehicle->bHandbrake=false;D->Vehicle->SetDriveInput(0,0);D->Vehicle->ForceNetUpdate();}
    AI->Possess(D);D->InitBotStyle();D->ForceNetUpdate();S->UpdateMatchRoster();
    UE_LOG(LogTemp,Display,TEXT("CR_PARTICIPANT_TAKEOVER id=%d vehicle=%d alive=%d hp=%.1f"),D->MinimapId,D->Vehicle!=nullptr,!D->bDead,D->HumanHealth);
    return true;
}
void ACRController::Destroyed()
{
    // APlayerController::PawnLeavingGame otherwise destroys the pawn before
    // GameMode::Logout runs. Hand it off before calling that engine path.
    if(HasAuthority())if(auto* GM=GetWorld()->GetAuthGameMode<ACRGameMode>())GM->HandOffDisconnectedPlayer(this);
    Super::Destroyed();
}
void ACRGameMode::Logout(AController* Exiting)
{
    HandOffDisconnectedPlayer(Exiting);Super::Logout(Exiting);
    if(auto* S=GetGameState<ACRGameState>())S->UpdateMatchRoster();
}
ACRDriver* ACRGameMode::ClaimMatchBot(AController* PC)
{
    const auto* S=GetGameState<ACRGameState>();if(!S||S->bLobby||S->bWaitingForHost||S->bOver||!PC)return nullptr;
    const auto* PS=PC->PlayerState.Get();
    const FString Account=PS&&PS->GetUniqueId().IsValid()?PS->GetUniqueId()->ToString():FString();
    const bool Trio=CRTrio::Active(GetWorld());
    ACRDriver* Chosen=nullptr;int Best=-1;
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
    {
        auto* D=*It;if(!D->bBot||D->IsA<ACRMonkey>()||D->IsActorBeingDestroyed())continue;
        // Matching platform IDs reclaim their own participant even if dead.
        // Other arrivals prefer an original bot and cannot respawn eliminated slots.
        const int Score=!Account.IsEmpty()&&D->ParticipantAccountId==Account?100:(!D->bDead?10:0)+(!D->bReplacementBot?2:0)+(Trio&&CRTrio::TeamForId(D->MinimapId)==1?1:0);
        if(Score>Best){Chosen=D;Best=Score;}
    }
    if(!Chosen)return nullptr;
    if(auto* AI=Chosen->GetController()){AI->UnPossess();AI->Destroy();}
    Chosen->AbandonBotRepair(false);Chosen->bBot=false;Chosen->bReplacementBot=false;
    Chosen->ParticipantName=PS?CRMatchRoster::CleanName(PS->GetPlayerName()):FString();Chosen->ParticipantAccountId=Account;
    if(Chosen->Vehicle){Chosen->Vehicle->SetDriveInput(0,0);Chosen->Vehicle->bHandbrake=false;}
    Chosen->ForceNetUpdate();return Chosen;
}
