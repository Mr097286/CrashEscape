#include "CRGame.h"
#include "CRTrio.h"
#include "CRGameplayExperiments.h"
#include "CRCombatAbilities.h"
#include "CRArenaFeatures.h"
#include "CRPickups.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"

namespace
{
    FVector MeleePoint(const ACRDriver* Target,const FVector& From)
    {
        if(!Target->Vehicle)return Target->GetActorLocation();
        const auto* Hull=Target->Vehicle->Collision.Get();
        const FTransform T=Hull->GetComponentTransform();
        const FVector P=T.InverseTransformPosition(From),E=Hull->GetUnscaledBoxExtent();
        return T.TransformPosition(FVector(FMath::Clamp(P.X,-E.X,E.X),FMath::Clamp(P.Y,-E.Y,E.Y),FMath::Clamp(P.Z,-E.Z,E.Z)));
    }
}

void ACRDriver::ThinkAI()
{
    const bool Monkey=IsA<ACRMonkey>();
    if(!HasAuthority()||(!bBot&&!Monkey))return;
    auto* AI=Cast<AAIController>(GetController());if(!AI)return;
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(bDead||!State||State->bOver||State->bLobby||State->bWaitingForHost){AI->StopMovement();return;}
    const float Now=Time();
    if(!Monkey&&Vehicle&&Vehicle->IsCritical())
    {
        if(Now>=Vehicle->CriticalExplodesAt-(.95f+.15f*(GetUniqueID()%5))){ExitVehicle(false);NextThink=0;}
        return;
    }
    const float LaunchAt=State->StartTime+.05f*(GetUniqueID()%8);
    if(Now<LaunchAt||Now<NextThink)return;NextThink=Now+(Monkey?FMath::FRandRange(.10f,.16f):FMath::FRandRange(.3f,.5f));
    if(Now<StaggerUntil){AI->StopMovement();AttackWindupUntil=0;if(Vehicle)Vehicle->SetDriveInput(0,0);return;}
    if(AITarget.IsValid()&&(CRTrio::Allied(this,AITarget.Get())||CRCombat::Obscured(GetWorld(),GetActorLocation(),AITarget->GetActorLocation()))){AITarget.Reset();AI->StopMovement();NextTargetChoice=0;
        BotRoute.Reset();BotPathAt=0;BotGoalUntil=-1.f;BotRepositionUntil=0;BotCombatUntil=0;}
    if(!Monkey&&!Vehicle&&HasSideGripSkill()&&Now>=SideGripReadyAt)
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
            if(It->Driver&&!CRTrio::Allied(this,It->Driver)&&It->GetVelocity().Size2D()>280&&TrySideGrip(*It))return;
    auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if(Monkey&&!Vehicle&&AttackWindupUntil<=0)for(TActorIterator<ACRBananaLure> It(GetWorld());It;++It)if(It->Attract(Cast<ACRMonkey>(this)))return;
    if(AttackWindupUntil>0)
    {
        AI->StopMovement();
        if(Now<AttackWindupUntil){NextThink=Now+.04f;return;}
        auto* Target=MeleeTarget.Get();AttackWindupUntil=0;ForceNetUpdate();
        const bool Big=ActorHasTag(TEXT("CR_MeteorMonster"));
        if(Target&&!Target->bDead&&!CRTrio::Allied(this,Target)&&!CRCombat::Obscured(GetWorld(),GetActorLocation(),Target->GetActorLocation())&&FVector::Dist2D(GetActorLocation(),MeleePoint(Target,GetActorLocation()))<(Big?220:155)&&FMath::Abs(GetActorLocation().Z-MeleePoint(Target,GetActorLocation()).Z)<220)
        {
            FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(MonkeyPunch),false,this);Q.AddIgnoredActor(Target);if(Target->Vehicle)Q.AddIgnoredActor(Target->Vehicle);
            if(!GetWorld()->LineTraceSingleByChannel(Hit,GetActorLocation(),MeleePoint(Target,GetActorLocation()),ECC_Visibility,Q))
            {
                const TCHAR* Reason=TEXT("Удар обезьяны");
                if(Target->Vehicle){Target->LastDamageReason=Reason;Target->DamageNoticeUntil=Now+2;Target->Vehicle->Damage(Big?24:12);}
                else Target->Hurt(Big?40:25,Reason);
                ++AIActions;
            }
        }
        NextAIMelee=Now+.55f;return;
    }
    if(Monkey&&!Vehicle&&Now<AttackStartedAt+.65f){AI->StopMovement();return;}
    if(Vehicle){ThinkVehicleAI();NextThink=Now+.12f;return;}
    if(Vehicle&&Vehicle->Health<Vehicle->MaxHealth()*.55f)
    {
        ACRArenaStation* Bay=nullptr;float Best=FMath::Square(6500.f);
        for(TActorIterator<ACRArenaStation> It(GetWorld());It;++It)if(It->CanRepair(Vehicle)&&(!It->Repairing||It->Repairing==Vehicle))
        {const float D=FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation());if(D<Best){Best=D;Bay=*It;}}
        if(Bay)
        {
            if(Bay->ContainsCar(Vehicle)){AI->StopMovement();NextProgressCheck=Now+2;return;}
            if(AI->MoveToLocation(Bay->GetActorLocation(),120,false,true,true,false,nullptr,false)!=EPathFollowingRequestResult::Failed)return;
        }
        if(Vehicle->Health<Vehicle->MaxHealth()*.25f&&Now>NextCarSwap)
        {
            ACRVehicle* Replacement=nullptr;float Distance=FMath::Square(1400.f);
            for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)if(It->IsAvailable()&&It->Health>It->MaxHealth()*.7f)
            {const float D=FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation());if(D<Distance){Distance=D;Replacement=*It;}}
            if(Replacement){auto* Old=Vehicle.Get();ExitVehicle(false);if(!Vehicle){AvoidVehicle=Old;AvoidVehicleUntil=Now+15;BotTargetVehicle=Replacement;NextCarSwap=Now+12;AI->StopMovement();return;}}
        }
    }
    if(!Monkey&&State->bOvertime&&CRGameplay::Enabled(GetWorld(),CRGameplay::FinalZone)&&GetActorLocation().Size2D()>State->FinalZoneRadius()-250)
    {
        ACRVehicle* Nearby=nullptr;float Nearest=FMath::Square(950.f);
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)if(It->IsAvailable()){const float D=FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation());if(D<Nearest){Nearest=D;Nearby=*It;}}
        if(!Nearby){AI->MoveToLocation(GetActorLocation().GetSafeNormal2D()*FMath::Max(100.f,State->FinalZoneRadius()*.55f),80,false,true);return;}
    }
    if(Now<RecoverUntil)return;
    if(Now>NextProgressCheck)
    {
        const bool Stuck=NextProgressCheck>0&&FVector::DistSquared2D(LastAIPosition,GetActorLocation())<FMath::Square(60.f)&&(!Vehicle||AITarget.IsValid());
        LastAIPosition=GetActorLocation();NextProgressCheck=Now+2;
        if(Stuck&&Nav)
        {
            AvoidVehicle=BotTargetVehicle;AvoidVehicleUntil=Now+7;BotTargetVehicle.Reset();
            FNavLocation Detour;
            if(Nav->GetRandomReachablePointInRadius(GetActorLocation(),650,Detour))
            {
                AI->StopMovement();AI->MoveToLocation(Detour.Location,80,false,true,true,false,nullptr,true);
                RecoverUntil=Now+1.3f;++AIActions;return;
            }
        }
    }
    ACRDriver* Enemy=AITarget.Get();
    if(!Enemy||Enemy->bDead||Now>NextTargetChoice)
    {
        double Best=DBL_MAX;Enemy=nullptr;
        for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
        {
            if(*It==this||It->bDead||CRTrio::Allied(this,*It)||(Monkey&&It->IsA<ACRMonkey>())||CRCombat::Obscured(GetWorld(),GetActorLocation(),It->GetActorLocation()))continue;
            const double D=FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation());
            // Retain a chosen rival unless another target is substantially closer.
            const double Score=D*(AITarget.Get()==*It?.6:1.)*(It->Vehicle?(.7+.3*It->Vehicle->Health/It->Vehicle->MaxHealth()):.7);
            if(Score<Best){Best=Score;Enemy=*It;}
        }
        AITarget=Enemy;NextTargetChoice=Now+2;
    }
    if(!Vehicle)
    {
        // Approach the outside of the hull, never the unreachable capsule at its centre.
        if(Monkey&&Enemy&&FVector::Dist2D(GetActorLocation(),Enemy->GetActorLocation())<2400)
        {
            const FVector Point=MeleePoint(Enemy,GetActorLocation());
            const float Reach=ActorHasTag(TEXT("CR_MeteorMonster"))?185.f:120.f;
            if(FVector::Dist2D(GetActorLocation(),Point)<Reach)
            {
                AI->StopMovement();GetCharacterMovement()->StopMovementImmediately();
                SetActorRotation(FRotator(0,(Enemy->GetActorLocation()-GetActorLocation()).Rotation().Yaw,0));
                if(Now>NextAIMelee){MeleeTarget=Enemy;AttackStartedAt=Now;AttackWindupUntil=Now+.32f;NextThink=Now+.025f;WarnAttack();ForceNetUpdate();}
            }
            else
            {
                const FVector Goal=Point+(GetActorLocation()-Point).GetSafeNormal2D()*75;
                AI->MoveToLocation(Goal,35,false,true,true,false,nullptr,true);
            }
            return;
        }
        if(ActorHasTag(TEXT("CR_MeteorBoss"))&&Enemy){AI->MoveToActor(Enemy,140,false,true,true,nullptr,true);return;}
        ACRVehicle* Car=BotTargetVehicle.Get();
        if(!Car||!Car->IsAvailable())
        {
            Car=nullptr;double Best=DBL_MAX;
            for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
            {
                if(!It->IsAvailable()||(AvoidVehicle.Get()==*It&&Now<AvoidVehicleUntil))continue;
                bool Reserved=false;for(TActorIterator<ACRDriver> Other(GetWorld());Other;++Other)
                    if(*Other!=this&&!Other->bDead&&!Other->Vehicle&&Other->BotTargetVehicle.Get()==*It){Reserved=true;break;}
                if(Reserved)continue;
                const double Score=FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation())/(.4+.6*It->Health/It->MaxHealth());
                if(Score<Best){Best=Score;Car=*It;}
            }
            BotTargetVehicle=Car;
        }
        // A nearby monkey attacks immediately instead of ignoring the player for a car.
        if(Monkey&&Enemy&&FVector::Dist2D(GetActorLocation(),Enemy->GetActorLocation())<(ActorHasTag(TEXT("CR_MeteorMonster"))?270:195)&&Now>NextAIMelee)
        {
            MeleeTarget=Enemy;AttackStartedAt=Now;AttackWindupUntil=Now+.32f;AI->StopMovement();WarnAttack();ForceNetUpdate();return;
        }
        if(Car)
        {
            if(Enter(Car)){BotTargetVehicle.Reset();++AIActions;return;}
            if(AI->MoveToActor(Car,140,false,true,true,nullptr,true)==EPathFollowingRequestResult::Failed)
            {AvoidVehicle=Car;AvoidVehicleUntil=Now+7;BotTargetVehicle.Reset();}
            return;
        }
        if(Enemy)
        {
            if(Monkey)AI->MoveToActor(Enemy,110,false,true,true,nullptr,true);
            else if(Nav)
            {
                FNavLocation Safe;const FVector Away=GetActorLocation()+(GetActorLocation()-Enemy->GetActorLocation()).GetSafeNormal2D()*800;
                if(Nav->ProjectPointToNavigation(Away,Safe,FVector(350,350,600)))AI->MoveToLocation(Safe.Location,100,false,true);
            }
        }
        return;
    }
    if(!Enemy)return;
    const FVector Offset=Enemy->GetActorLocation()-GetActorLocation();const float Distance=Offset.Size2D();
    if(Monkey&&Distance<750&&GetVelocity().Size2D()<180&&Now>NextCarSwap)
    {
        auto* Old=Vehicle.Get();ExitVehicle(false);
        if(!Vehicle){AvoidVehicle=Old;AvoidVehicleUntil=Now+15;BotTargetVehicle.Reset();NextCarSwap=Now+12;AI->StopMovement();return;}
    }
    const float Lead=FMath::Clamp(Distance/2600.f,0.f,.65f);
    FVector Aim=Enemy->GetActorLocation()+Enemy->GetVelocity()*Lead;
    FHitResult Hit;FCollisionQueryParams Params(SCENE_QUERY_STAT(BotAim),false,this);Params.AddIgnoredActor(Vehicle);Params.AddIgnoredActor(Enemy);if(Enemy->Vehicle)Params.AddIgnoredActor(Enemy->Vehicle);
    const bool Clear=!GetWorld()->LineTraceSingleByChannel(Hit,GetActorLocation()+FVector(0,0,85),Aim+FVector(0,0,30),ECC_Visibility,Params);
    if(HeldAbility==ECRPickupKind::None)
    {
        ACRPowerup* Pickup=nullptr;float Best=FMath::Square(2200.f);
        for(TActorIterator<ACRPowerup> It(GetWorld());It;++It)if(It->Available())
        {const float D=FVector::DistSquared2D(GetActorLocation(),It->GetActorLocation());if(D<Best){Best=D;Pickup=*It;}}
        if(Pickup&&AI->MoveToLocation(Pickup->GetActorLocation(),100,false,true,true,false,nullptr,false)!=EPathFollowingRequestResult::Failed)return;
    }
    const auto Kind=HeldAbility==ECRPickupKind::Rocket?ECRVehicleKind::Rocket:HeldAbility==ECRPickupKind::Mine?ECRVehicleKind::Trap:HeldAbility==ECRPickupKind::Shield?ECRVehicleKind::Shield:HeldAbility==ECRPickupKind::Jump?ECRVehicleKind::Jumper:HeldAbility==ECRPickupKind::Magnet?ECRVehicleKind::Magnet:ECRVehicleKind::Nitro;
    // Ranged cars keep room to shoot; other cars pursue and ram. Damaged cars evade.
    const bool Retreat=Vehicle->Health<Vehicle->MaxHealth()*.25f&&Distance<1000;
    const bool Ranged=Kind==ECRVehicleKind::Rocket;
    FVector Goal=Aim;
    if(Retreat||(Ranged&&Distance<700))Goal=GetActorLocation()-Offset.GetSafeNormal2D()*700+GetActorRightVector()*350;
    if(Ranged&&Distance>850&&Distance<1700&&Clear&&!Retreat)AI->StopMovement();
    else AI->MoveToLocation(Goal,120,false,true,true,false,nullptr,true);
    const bool Behind=FVector::DotProduct(GetActorForwardVector(),Offset.GetSafeNormal2D())<-.25f;
    bool Fire=false;
    if(Kind==ECRVehicleKind::Rocket)Fire=Clear&&Distance>450&&Distance<3000;
    else if(Kind==ECRVehicleKind::Trap)Fire=Behind&&Distance<1100&&Enemy->GetVelocity().Size2D()>100;
    else if(Kind==ECRVehicleKind::Shield)Fire=Distance<1100;
    else if(Kind==ECRVehicleKind::Magnet)Fire=Clear&&Enemy->Vehicle&&Distance>550&&Distance<1350;
    else if(Kind==ECRVehicleKind::Jumper)Fire=Distance<650&&GetVelocity().Size2D()>250;
    else Fire=Clear&&Distance>1200&&GetVelocity().Size2D()>300;
    if(HeldAbility==ECRPickupKind::Banana)Fire=Enemy->IsA<ACRMonkey>()&&Distance<1800;
    if(Fire&&HeldAbility!=ECRPickupKind::None&&Now>=AbilityReady){const float Before=AbilityReady;UseAbility(Aim);if(AbilityReady>Before)++AIActions;}
}
