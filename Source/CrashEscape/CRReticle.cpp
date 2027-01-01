#include "CRReticle.h"
#include "CRTrio.h"
#include "CRGame.h"
#include "CRMatchRoster.h"
#include "Engine/World.h"

bool ACRController::IsReticleVisible() const
{
    const auto* Driver=Cast<ACRDriver>(GetPawn());
    return !bMenuMap&&!Menu.IsValid()&&!bUICursor&&Driver&&!Driver->bDead;
}

void ACRController::ClientCombatContact_Implementation(ACRVehicle* Opponent)
{
    RecentCombatOpponent=Opponent;
    CombatOpponentUntil=GetWorld()->GetTimeSeconds()+2.6f;
}

void ACRController::UpdateReticle(float Delta)
{
    ReticlePulse*=FMath::Exp(-9.f*Delta);
    ReticleHint.Reset();
    ReticleTargetHealth.Reset();
    if(!IsReticleVisible())return;
    const auto* Driver=CastChecked<ACRDriver>(GetPawn());
    if(Driver->SideGrip.Car){ReticleHint=TEXT("F — спрыгнуть · WASD — направление");return;}
    FLinearColor Desired=FLinearColor::White;
    FHitResult Hit;FVector Target;
    // Use the same camera-center ray as boarding and abilities; never trace behind an obstacle.
    AimTrace(Hit,Target);
    const auto* Car=Cast<ACRVehicle>(Hit.GetActor());
    if(!Driver->Vehicle&&Car)
    {
        if(Car->IsAvailable())
        {
            Desired=FLinearColor(.22f,1.f,.8f);
            ReticleHint=Car->DisplayName()+TEXT("\nЛКМ — подойти и сесть");
        }
        else
        {
            Desired=FLinearColor(1.f,.55f,.25f);
            ReticleHint=Car->Health>0?TEXT("Транспорт занят"):TEXT("Транспорт разбит");
        }
        if(Driver->HasSideGripSkill()&&Car->Health>0)
            ReticleHint+=TEXT("\nF — зацепиться сбоку");
    }
    if(Driver->Vehicle)
    {
        const float Now=GetWorld()->GetTimeSeconds();
        if((!Car||!Car->Driver||Car->Health<=0)&&Now<CombatOpponentUntil)
        {
            const auto* Recent=RecentCombatOpponent.Get();
            if(Recent&&FVector::DistSquared(Recent->GetActorLocation(),Driver->Vehicle->GetActorLocation())<FMath::Square(2600.f))
                Car=Recent;
        }
        if(Car&&Car!=Driver->Vehicle&&(Car->Driver||(Now<CombatOpponentUntil&&Car==RecentCombatOpponent.Get())))
        {
            ReticleHint=Car->Driver?CRMatchRoster::NameFor(Car->Driver.Get()).Left(20):Car->DisplayName();
            ReticleTargetHealth=FMath::Clamp(Car->Health/FMath::Max(1.f,Car->MaxHealth()),0.f,1.f);
        }
        else if(const auto* Person=Cast<ACRDriver>(Hit.GetActor());Person&&Person!=Driver&&!Person->bDead)
        {
            ReticleHint=CRMatchRoster::NameFor(Person).Left(20);
            ReticleTargetHealth=FMath::Clamp(Person->HumanHealth/100.f,0.f,1.f);
        }
        const float Ready=FMath::Max3(Driver->SlotReadyAt(0),Driver->SlotReadyAt(1),Driver->SlotReadyAt(2));
        const float Remaining=FMath::Max(0.f,Ready-Driver->Time());
        // Pulse on the confirmed cooldown change, including when replicated from the server.
        if(Ready>ObservedAbilityReady&&Remaining>0)ReticlePulse=1;
        if(Remaining>0)
        {
            Desired=FLinearColor(1.f,.65f,.22f);
            // The ability slot carries the countdown; keep the driving view clear.
        }
        else if(Driver->HeldAbility==ECRPickupKind::Rocket||Driver->SecondaryAbility==ECRPickupKind::Rocket||Driver->TertiaryAbility==ECRPickupKind::Rocket)
        {
            const auto* Person=Cast<ACRDriver>(Hit.GetActor());
            if((Car&&Car->Health>0&&Car->Driver&&!CRTrio::Allied(Driver,Car->Driver))
                ||(Person&&!Person->bDead&&!CRTrio::Allied(Driver,Person))||Cast<ACRBoss>(Hit.GetActor()))
                Desired=FLinearColor(1.f,.28f,.2f);
        }
    }
    if(Driver->Vehicle)
    {
        const auto* TeamCar=Cast<ACRVehicle>(Hit.GetActor());
        if(CRTrio::Allied(Driver,TeamCar?TeamCar->Driver.Get():Cast<ACRDriver>(Hit.GetActor())))
            Desired=FLinearColor(.18f,.89f,.72f);
    }
    ObservedAbilityReady=FMath::Max3(Driver->SlotReadyAt(0),Driver->SlotReadyAt(1),Driver->SlotReadyAt(2));
    ReticleColor=FMath::Lerp(ReticleColor,Desired,1.f-FMath::Exp(-18.f*Delta));
}
