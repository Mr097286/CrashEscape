#include "Algo/MinElement.h"
#include "CRGame.h"
#include "CRTrio.h"
#include "CRTrioQueue.h"
#include "CRGameplayExperiments.h"
#include "CRFinalZone.h"
#include "CRArenaFeatures.h"
#include "CRCharacters.h"
#include "CRSpawnLayout.h"
#include "CRWorkshopStart.h"
#include "CRBowl.h"
#include "AIController.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"

void ACRController::UpdateNavigationHint()
{
    const float Now=GetWorld()->GetTimeSeconds();if(Now<NextNavigationHint)return;
    NextNavigationHint=Now+.25f;NavigationHint.Reset();
    auto* D=Cast<ACRDriver>(GetPawn());const auto* S=GetWorld()->GetGameState<ACRGameState>();
    if(!D||D->bDead||!S||S->bLobby||S->bOver||S->bWaitingForHost)return;
    AActor* Target=nullptr;float Best=FLT_MAX;
    if(!D->Vehicle)
    {
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)if(It->IsAvailable())
        {const float Dist=FVector::DistSquared(D->GetActorLocation(),It->GetActorLocation());if(Dist<Best){Best=Dist;Target=*It;}}
    }
    else if(S->bOvertime)
    {
        for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(*It!=D&&!It->bDead&&!It->IsA<ACRMonkey>()&&(!It->Vehicle||!It->Vehicle->IsPhasing()))
        {const float Dist=FVector::DistSquared(D->GetActorLocation(),It->GetActorLocation());if(Dist<Best){Best=Dist;Target=*It;}}
    }
    if(!Target)return;
    FVector Eye;FRotator Camera;GetPlayerViewPoint(Eye,Camera);
    const float Angle=FMath::FindDeltaAngleDegrees(Camera.Yaw,(Target->GetActorLocation()-D->GetActorLocation()).Rotation().Yaw);
    static const TCHAR* Arrows[]={TEXT("↑"),TEXT("↗"),TEXT("→"),TEXT("↘"),TEXT("↓"),TEXT("↙"),TEXT("←"),TEXT("↖")};
    const int Index=(FMath::RoundToInt(Angle/45.f)+8)%8;
    NavigationHint=FString::Printf(TEXT("%s %s · %.0f м"),D->Vehicle?TEXT("Соперник"):TEXT("Свободная машина"),Arrows[Index],FMath::Sqrt(Best)/100.f);
}

void ACRController::SelectSpectator(int32 Direction)
{
    auto* Own=Cast<ACRDriver>(GetPawn());if(!Own||!Own->bDead)return;
    TArray<ACRDriver*> People;
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(!It->bDead&&!It->IsA<ACRMonkey>()&&*It!=Own)People.Add(*It);
    People.Sort([](const ACRDriver& A,const ACRDriver& B){return A.GetName()<B.GetName();});
    if(!People.Num()){CameraDriver.Reset();return;}
    int32 Index=People.IndexOfByKey(CameraDriver.Get());
    if(Direction&&Index!=INDEX_NONE)Index=(Index+Direction+People.Num())%People.Num();
    else
    {
        Index=0;double Best=DBL_MAX;
        for(int32 i=0;i<People.Num();++i){const double D=FVector::DistSquared(Own->GetActorLocation(),People[i]->GetActorLocation());if(D<Best){Best=D;Index=i;}}
    }
    CameraDriver=People[Index];bCameraReady=false;SetViewTarget(Own);
}
void ACRController::NextSpectator(){if(!Menu.IsValid()&&!bUICursor)SelectSpectator(1);}
void ACRController::PreviousSpectator(){if(!Menu.IsValid()&&!bUICursor)SelectSpectator(-1);}
void ACRController::RequestStartMatch_Implementation()
{
    if(GetWorld()->GetFirstPlayerController()==this)if(auto* GM=GetWorld()->GetAuthGameMode<ACRGameMode>())GM->StartRoomMatch();
}
void ACRGameMode::StartRoomMatch()
{
    if(!CRTrioQueue::CanStart(GetWorld()))return;
    auto* S=GetGameState<ACRGameState>();if(!S||!S->bWaitingForHost)return;
    S->bWaitingForHost=false;S->StartTime=GetWorld()->GetTimeSeconds()+(CRTrio::Active(GetWorld())?3.f:0.f);S->EndTime=S->StartTime+240;NextPressure=S->StartTime+45;
    SpawnMatchBots();S->ForceNetUpdate();
}
void ACRGameMode::SpawnMatchBots()
{
    const auto* State=GetGameState<ACRGameState>();
    if(!State||State->bLobby||State->bOver||Bots<=0||GetNumPlayers()==0)return;
    int32 ExistingBots=0;for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(It->bBot&&!It->IsA<ACRMonkey>())++ExistingBots;
    const int32 Count=FMath::Clamp(Bots+1-GetNumPlayers()-ExistingBots,0,14);
    TSet<ACRVehicle*> Reserved;
    for(FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)
        if(auto* PC=Cast<ACRController>(It->Get()))
        {
            PC->ApplyStartingVehicle();
            if(auto* Car=PC->FindStartingVehicle())Reserved.Add(Car);
        }
    const bool Workshop=CRWorkshopStart::Active(GetWorld());
    TArray<ACRVehicle*> StartingCars;
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
        if(It->IsAvailable()&&!Reserved.Contains(*It)&&(!Workshop||It->ActorHasTag(CRWorkshopStart::GridTag)))StartingCars.Add(*It);
    TArray<FVector> Occupied;for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(!It->IsA<ACRMonkey>())Occupied.Add(It->GetActorLocation());
    for(int32 i=0;i<Count;++i)
    {
        const bool Teams=CRTrio::Active(GetWorld());
        const int32 Seat=Teams?CRTrio::Vacant(GetWorld()):INDEX_NONE;
        if(Teams&&Seat==INDEX_NONE)break;
        FTransform Start;bool Found=false;
        for(int32 n=0;n<(Teams?1:15);++n)
        {
            const int32 Slot=Teams?CRTrio::GridSlot(Seat):(FMath::RoundToInt((i+1)*15.f/(Count+1))+n)%15;
            if(Workshop)
            {
                const FVector Centre=CRWorkshopStart::Slot(Slot).GetLocation();
                if(!StartingCars.ContainsByPredicate([&](const ACRVehicle* C){return FVector::DistSquared2D(C->GetActorLocation(),Centre)<FMath::Square(90.);}))continue;
                Start=CRWorkshopStart::Driver(Slot);
            }
            else
            {
                Start=FTransform(CRSpawnLayout::FacingCentre(CRSpawnLayout::Player(Slot)),CRSpawnLayout::Player(Slot));
                for(TActorIterator<APlayerStart> It(GetWorld());It;++It)if(It->PlayerStartTag==FName(*FString::Printf(TEXT("CR_Start_%02d"),Slot))){Start=It->GetActorTransform();break;}
            }
            bool Free=true;for(const FVector& P:Occupied)if(FVector::DistSquared2D(P,Start.GetLocation())<FMath::Square(180.f)){Free=false;break;}
            if(Free){Found=true;break;}
        }
        if(!Found)continue;
        if(auto* Bot=GetWorld()->SpawnActorDeferred<ACRDriver>(ACRDriver::StaticClass(),Start,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding))
        {
            // Set the intended model before BeginPlay: avoid loading and constructing
            // a random human model only to replace it immediately for the whole fleet.
            static const TCHAR* Names[]={TEXT("Искра"),TEXT("Турбо"),TEXT("Шатун"),TEXT("Кобра"),TEXT("Гайка"),TEXT("Буран"),TEXT("Занос"),TEXT("Рокот"),TEXT("Комета"),TEXT("Шершень"),TEXT("Поршень"),TEXT("Вихрь"),TEXT("Каскад"),TEXT("Феникс"),TEXT("Метеор")};
            if(auto* S=GetGameState<ACRGameState>()){if(Teams)CRTrio::Assign(Bot,Seat);else Bot->MinimapId=S->NextMinimapId++;Bot->ParticipantName=Names[(Bot->MinimapId-1)%UE_ARRAY_COUNT(Names)];}
            Bot->bBot=true;Bot->ColorIndex=CRCharacters::ModelSelection(i%CRCharacters::ModelCount);Bot->FinishSpawning(Start);
            if(!IsValid(Bot)||Bot->IsActorBeingDestroyed())continue;
            if(auto* AI=GetWorld()->SpawnActor<AAIController>())
            {
                AI->Possess(Bot);
                Occupied.Add(Bot->GetActorLocation());
                const auto* Nearest=Algo::MinElementBy(StartingCars,[&](const ACRVehicle* Car){
                    return FVector::DistSquared2D(Start.GetLocation(),Car->GetActorLocation());
                });
                if(Nearest)
                {
                    auto* Car=*Nearest;
                    const FVector FootStart=Bot->GetActorLocation();
                    Bot->SetActorLocation(Car->GetActorLocation()+FVector(0,0,180),false,nullptr,ETeleportType::TeleportPhysics);
                    if(Bot->Enter(Car))StartingCars.RemoveSingleSwap(Car);
                    else Bot->SetActorLocation(FootStart,false,nullptr,ETeleportType::TeleportPhysics);
                }
            }
            else Bot->Destroy();
        }
    }
}
void ACRGameMode::PostLogin(APlayerController* Player)
{
    Super::PostLogin(Player);
    // Pawn selection replaces an existing bot in place before possession.
    // Fill only at initial match start, never refill eliminated participants.
    if(auto* S=GetGameState<ACRGameState>())
    {
        if(!S->bLobby&&!S->bWaitingForHost&&!S->bOver&&PeakAlive==0&&GetWorld()->HasBegunPlay())SpawnMatchBots();
        S->UpdateMatchRoster();
    }
}

void ACRGameMode::UpdateRoundPressure()
{
    auto* S=GetGameState<ACRGameState>();if(!S||S->bOver||S->bWaitingForHost)return;
    const float Now=GetWorld()->GetTimeSeconds();
    if(S->FinalThreeAt==0&&PeakAlive>3&&S->Alive>1&&S->Alive<=3){S->FinalThreeAt=Now;S->ForceNetUpdate();}
    S->Phase=S->bOvertime||Now>=S->EndTime-60?2:Now>=S->StartTime+25?1:0;
    if(Now<NextPressure)return;NextPressure=Now+(S->Phase>=2?22.f:65.f);
    if(S->Monkeys>=6)return;
    for(TActorIterator<ACRArenaStation> It(GetWorld());It;++It)if(It->Kind==ECRArenaStationKind::Meteor&&It->ScheduleMeteor())break;
}

void ACRGameMode::CheckRoundEnd()
{
    auto* S=GetGameState<ACRGameState>();if(!S||S->bOver||S->bLobby||S->bWaitingForHost)return;
    const float Now=GetWorld()->GetTimeSeconds();
    if(CRTrio::Active(GetWorld()))
    {
        if(S->IsStarting()||PeakAlive<2)return;
        const FIntPoint Count=CRTrio::Remaining(GetWorld());
        if(!Count.X||!Count.Y){FinishRound();return;}
        if(Now>=S->EndTime&&Count.X!=Count.Y){FinishRound();return;}
    }
    else if(S->Alive==0||(PeakAlive>=2&&S->Alive==1)){FinishRound();return;}
    if(Now<S->EndTime)return;
    if(S->Alive>1&&!S->bOvertime)
    {
        const float Duration=CRGameplay::Enabled(GetWorld(),CRGameplay::FinalZone)?60.f:45.f;
        S->bOvertime=true;S->EndTime=Now+Duration;S->FinalZoneStartedAt=Now;S->Phase=2;NextPressure=Now;
        if(CRGameplay::Enabled(GetWorld(),CRGameplay::FinalZone))GetWorld()->SpawnActor<ACRFinalZone>();
        S->ForceNetUpdate();UE_LOG(LogTemp,Display,TEXT("CR_FINAL_STAGE alive=%d duration=%.0f repair=disabled"),S->Alive,Duration);
    }
    else FinishRound();
}
