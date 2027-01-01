#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "CRWorkshopStart.h"
#include "EngineUtils.h"

bool CRMovingFleet::IsSelectable(int32 Kind)
{
    for(const FModel& Model:ActiveModels)
        if(int32(Model.Kind)==Kind)return true;
    return false;
}

void ACRController::QueueStartingVehicle(int32 Kind)
{
    if(Kind==int32(ECRVehicleKind::Tricycle))Kind=int32(ECRVehicleKind::Hornet);
    if(HasAuthority())PendingStartingVehicle=CRMovingFleet::IsSelectable(Kind)?Kind:int32(ECRVehicleKind::Muscle);
}
void ACRController::ApplyStartingVehicle()
{
    if(PendingStartingVehicle<0)return;
    auto* D=Cast<ACRDriver>(GetPawn());auto* S=GetWorld()->GetGameState<ACRGameState>();
    if(!D||!S||S->bLobby||S->bWaitingForHost)return;
    // A player joining an ongoing match inherits an existing participant.
    if(D->Vehicle||D->bDead||S->bOver||GetWorld()->GetTimeSeconds()-S->StartTime>10.f){PendingStartingVehicle=-1;return;}
    auto* Car=FindStartingVehicle();
    if(!Car)return;
    if(int(Car->Kind)!=PendingStartingVehicle){Car->Configure(ECRVehicleKind(PendingStartingVehicle));Car->ParkOnGround();}
    const FVector Previous=D->GetActorLocation();
    D->SetActorLocation(Car->GetActorLocation()+FVector(0,0,180),false,nullptr,ETeleportType::TeleportPhysics);
    if(D->Enter(Car)){UE_LOG(LogTemp,Display,TEXT("CR_STARTING_VEHICLE kind=%d"),PendingStartingVehicle);PendingStartingVehicle=-1;}
    else D->SetActorLocation(Previous,false,nullptr,ETeleportType::TeleportPhysics);
}

ACRVehicle* ACRController::FindStartingVehicle() const
{
    if(PendingStartingVehicle<0)return nullptr;
    const bool Workshop=CRWorkshopStart::Active(GetWorld());
    ACRVehicle* Car=nullptr;double Best=DBL_MAX;
    for(TActorIterator<ACRVehicle> I(GetWorld());I;++I)if(I->IsAvailable())
    {
        // Configure the chosen model on this player's grid position. Never
        // teleport a player to a matching spare behind the workshop.
        if(Workshop&&!I->ActorHasTag(CRWorkshopStart::GridTag))continue;
        const double Score=FVector::DistSquared2D(GetPawn()?GetPawn()->GetActorLocation():GetFocalLocation(),I->GetActorLocation())+(Workshop||int(I->Kind)==PendingStartingVehicle?0:1.e12);
        if(Score<Best){Best=Score;Car=*I;}
    }
    return Car;
}
