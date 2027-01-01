#include "CRMatchHUD.h"
#include "CRGame.h"
#include "CRMeteorEvent.h"
#include "CRBossEncounter.h"
#include "CRFinaleRules.h"
#include "EngineUtils.h"
FString CRMatchHUD::Alert(const ACRDriver* D)
{
    if(!D||D->bDead)return {};
    const auto* S=D->GetWorld()->GetGameState<ACRGameState>();if(!S||S->bOver||S->bLobby||S->bWaitingForHost)return {};
    const float Now=S->GetServerWorldTimeSeconds();const bool Zone=S->bOvertime&&S->FinalZoneRadius()<FLT_MAX;
    if(Zone&&S->OutsideFinalZone(D->GetActorLocation()))return TEXT("ОПАСНО · ВЫ ВНЕ КРУГА\nВозвращайтесь к центру — за границей теряется прочность");
    for(TActorIterator<ACRMeteorEvent> It(D->GetWorld());It;++It)if(It->ImpactTime>Now)
        return FString::Printf(TEXT("МЕТЕОРИТ · УДАР ЧЕРЕЗ %.0f С\nПокиньте отмеченный участок — из кратера выйдет босс"),FMath::CeilToFloat(It->ImpactTime-Now));
    if(S->bOvertime)
    {
        if(Zone)
        {
            const float Before=CRFinale::WarningSeconds-(Now-S->FinalZoneStartedAt);
            if(Before>0)return FString::Printf(TEXT("ФИНАЛ · СУЖЕНИЕ ЧЕРЕЗ %.0f С\nВозвращайтесь на арену · Держитесь внутри круга"),FMath::CeilToFloat(Before));
            return TEXT("ФИНАЛ · ДЕРЖИТЕСЬ ВНУТРИ КРУГА\nЗа границей теряется прочность · Ремонт отключён");
        }
        return TEXT("ФИНАЛ · ПОСЛЕДНИЙ БОЙ\nРемонт отключён · Найдите оставшихся соперников");
    }
    if(S->EndTime-Now<=10&&S->Alive>1)return FString::Printf(TEXT("ДО ФИНАЛА %.0f С\nПодготовьтесь к последнему бою"),FMath::Max(0.f,FMath::CeilToFloat(S->EndTime-Now)));
    return {};
}
ACRMeteorBoss* CRMatchHUD::NearbyBoss(const ACRDriver* D)
{
    if(!D)return nullptr;
    const auto* S=D->GetWorld()->GetGameState<ACRGameState>();if(!S||S->bOver||S->bLobby||S->bWaitingForHost)return nullptr;
    auto* E=D->GetWorld()->GetSubsystem<UCRBossEncounter>();auto* Boss=E?E->LivingBoss():nullptr;
    return Boss&&FVector::DistSquared2D(D->GetActorLocation(),Boss->GetActorLocation())<FMath::Square(8000.f)?Boss:nullptr;
}
