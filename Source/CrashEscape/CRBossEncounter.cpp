#include "CRBossEncounter.h"
#include "CRMeteorEvent.h"
#include "CRArenaFeatures.h"
#include "CRPickups.h"
#include "Engine/World.h"
#include "EngineUtils.h"
ACRMeteorBoss* UCRBossEncounter::LivingBoss() const
{
    for(TActorIterator<ACRMeteorBoss> It(GetWorld());It;++It)if(!It->bDead&&It->HumanHealth>0)return *It;
    return nullptr;
}
bool UCRBossEncounter::IsPending() const
{
    const auto* S=GetWorld()->GetGameState<ACRGameState>();const float Now=S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    for(TActorIterator<ACRMeteorEvent> It(GetWorld());It;++It)
        if(It->ImpactTime>0&&(!It->bImpacted||Now<It->ImpactTime+CRMeteor::RiseDelay+1.f))return true;
    return false;
}
bool UCRBossEncounter::CanSchedule() const
{
    const auto* S=GetWorld()->GetGameState<ACRGameState>();
    return GetWorld()->GetNetMode()!=NM_Client&&S&&!S->bOver&&!S->bLobby&&!S->bWaitingForHost&&!S->bOvertime
        &&S->GetServerWorldTimeSeconds()>=NextEncounterAt&&!LivingBoss()&&!IsPending();
}
void UCRBossEncounter::Defeated(ACRMeteorBoss* Boss)
{
    if(!Boss||!Boss->HasAuthority()||!Boss->bDead||Resolved.Contains(Boss))return;
    Resolved.Add(Boss);const float Now=Boss->Time();NextEncounterAt=Now+VictoryPause;
    for(TActorIterator<ACRArenaStation> It(GetWorld());It;++It)if(It->Kind==ECRArenaStationKind::Meteor)
    {It->CooldownUntil=FMath::Max(It->CooldownUntil,NextEncounterAt);It->ForceNetUpdate();}
    const auto* S=GetWorld()->GetGameState<ACRGameState>();if(!S||S->bOver||S->bLobby||S->bWaitingForHost)return;
    ACRPowerup* Reward=nullptr;
    if(!S->bOvertime)
    {
        FVector P=Boss->GetActorLocation();FHitResult Ground;FCollisionQueryParams Q(SCENE_QUERY_STAT(BossRewardGround),false,Boss);
        if(GetWorld()->LineTraceSingleByObjectType(Ground,P+FVector(0,0,500),P-FVector(0,0,1500),FCollisionObjectQueryParams(ECC_WorldStatic),Q))
        {
            P=Ground.ImpactPoint+FVector(0,0,105);const FTransform T(FRotator::ZeroRotator,P);
            Reward=GetWorld()->SpawnActorDeferred<ACRPowerup>(ACRPowerup::StaticClass(),T,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
            if(Reward){Reward->Kind=ECRPickupKind::Repair;Reward->ReadyAt=Now+1;Reward->Tags.Add(TEXT("CR_BossReward"));Reward->FinishSpawning(T);Reward->SetLifeSpan(35);}
        }
    }
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(!It->bDead&&!It->IsA<ACRMonkey>()&&It->GetController())
    {
        It->PickupNotice=Reward?TEXT("БОСС ПОВЕРЖЕН · На месте победы — сфера ремонта"):TEXT("БОСС ПОВЕРЖЕН");
        It->PickupNoticeUntil=Now+5;It->ForceNetUpdate();
    }
    UE_LOG(LogTemp,Display,TEXT("CR_BOSS_DEFEATED reward=%d next_allowed=%.1f"),Reward!=nullptr,NextEncounterAt);
}
