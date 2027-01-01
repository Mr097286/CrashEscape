#include "CRGame.h"
#include "CRArenaFeatures.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "EngineUtils.h"
ACRArenaStation* ACRDriver::GetBotRepairGoal() const { return BotRepair.Get(); }

bool ACRArenaStation::CanReserveRepair(const ACRDriver* D) const
{
    if(!D||D->bDead||!D->Vehicle||!CanRepair(D->Vehicle))return false;
    if(Repairing&&Repairing!=D->Vehicle)return false;
    if(auto* Claimant=RepairReservation.Get();Claimant&&Claimant!=D&&!Claimant->bDead&&Claimant->Vehicle&&Claimant->Vehicle->Health>0&&D->Time()<ReservationUntil)return false;
    // A player's parked car always takes physical priority over an incoming bot.
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)if(*It!=D->Vehicle&&ContainsCar(*It))return false;
    return true;
}
bool ACRArenaStation::ReserveRepair(ACRDriver* D)
{
    if(!HasAuthority()||!CanReserveRepair(D))return false;
    RepairReservation=D;ReservationUntil=D->Time()+6;return true;
}
void ACRArenaStation::ReleaseRepair(ACRDriver* D)
{if(HasAuthority()&&RepairReservation.Get()==D){RepairReservation.Reset();ReservationUntil=0;}}
int32 ACRDriver::RepairFailureCount(ACRArenaStation* Bay) const
{const auto* M=RepairExperience.Find(Bay);return M?M->Failures:0;}
void ACRDriver::AbandonBotRepair(bool Failed)
{
    if(auto* Bay=BotRepair.Get())
    {
        if(Failed)
        {
            auto& M=RepairExperience.FindOrAdd(Bay);M.Failures=FMath::Min(M.Failures+1,6);M.LastFailure=Time();M.AvoidUntil=Time()+FMath::Min(60.f,12.f+M.Failures*8.f);
            UE_LOG(LogTemp,Display,TEXT("CR_BOT_REPAIR_LEARN bot=%s bay=%s failures=%d avoid=%.0fs"),*GetName(),*Bay->GetName(),M.Failures,M.AvoidUntil-Time());
        }
        Bay->ReleaseRepair(this);
    }
    // Changing a repair target does not erase a driving stall in progress.
    BotRepair.Reset();BotPathAt=0;bRepairApproachReached=false;BotRepairSearchAt=Time()+.8f;
    BotGoalUntil=0;
}
bool ACRDriver::UpdateBotRepair()
{
    if(!HasAuthority()||!Vehicle||bDead){AbandonBotRepair(false);return false;}
    const float Now=Time();const FVector P=Vehicle->GetActorLocation();
    if(Now<BotRepairExitUntil&&FVector::Dist2D(P,BotRepairExit)>180){DriveBotTo(BotRepairExit,160);return true;}
    auto* Bay=BotRepair.Get();
    if(Bay)
    {
        if(Vehicle->Health>=Vehicle->MaxHealth()-.2f&&!Vehicle->DetachedMechanical&&!Vehicle->DetachedModules)
        {
            // A completed repair reduces the learned penalty. Clear the pad before choosing combat again.
            auto& M=RepairExperience.FindOrAdd(Bay);M.Failures=FMath::Max(0,M.Failures-1);M.AvoidUntil=0;
            FVector Exit=(BotRepairApproach-Bay->GetActorLocation()).GetSafeNormal2D();if(Exit.IsNearlyZero())Exit=-Bay->GetActorLocation().GetSafeNormal2D();
            BotRepairExit=Bay->GetActorLocation()+Exit*1150;BotRepairExitUntil=Now+4;
            AbandonBotRepair(false);DriveBotTo(BotRepairExit,160);return true;
        }
        if(!Bay->ReserveRepair(this)){AbandonBotRepair(false);Bay=nullptr;}
    }
    if(!Bay&&Vehicle->Health<Vehicle->MaxHealth()*.72f&&Now>=BotRepairSearchAt)
    {
        BotRepairSearchAt=Now+1.2f;float Best=FLT_MAX;FVector BestApproach;
        auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
        const bool HasNav=Nav&&Nav->GetDefaultNavDataInstance(FNavigationSystem::DontCreate);
        for(TActorIterator<ACRArenaStation> It(GetWorld());It;++It)
        {
            if(!It->CanReserveRepair(this))continue;
            const auto* Memory=RepairExperience.Find(*It);if(Memory&&Now<Memory->AvoidUntil)continue;
            float Cost=FVector::Dist2D(P,It->GetActorLocation());
            FVector Approach=It->GetActorLocation();float ApproachCost=FLT_MAX;bool Found=false;
            for(int32 Side=0;Side<4;++Side)
            {
                const FVector Axis=FRotator(0,It->GetActorRotation().Yaw+90*Side,0).Vector();FVector A=It->GetActorLocation()+Axis*650;
                FCollisionQueryParams Q(SCENE_QUERY_STAT(RepairApproach),false,Vehicle);Q.AddIgnoredActor(this);Q.AddIgnoredActor(*It);FHitResult Hit;
                if(GetWorld()->SweepSingleByObjectType(Hit,A+FVector(0,0,100),It->GetActorLocation()+FVector(0,0,100),FQuat::Identity,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionShape::MakeSphere(75),Q)&&Hit.ImpactNormal.Z<.65f)continue;
                float Route=FVector::Dist2D(P,A);
                if(HasNav)
                {
                    FNavLocation Projected;if(!Nav->ProjectPointToNavigation(A,Projected,FVector(180,180,400)))continue;A=Projected.Location;
                }
                if(Route<ApproachCost){ApproachCost=Route;Approach=A;Found=true;}
            }
            if(!Found)continue;Cost=ApproachCost+650;
            if(HasNav)
            {
                auto* Path=UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(),P,Approach,this);
                if(!Path||!Path->IsValid()||Path->IsPartial())continue;Cost=Path->GetPathLength()+650;
            }
            if(Memory)Cost+=Memory->Failures*1700.f*FMath::Exp(-(Now-Memory->LastFailure)/90.f);
            for(TActorIterator<ACRVehicle> Other(GetWorld());Other;++Other)if(*Other!=Vehicle&&FVector::Dist2D(Other->GetActorLocation(),It->GetActorLocation())<1100)Cost+=1800;
            if(Cost<Best){Best=Cost;Bay=*It;BestApproach=Approach;}
        }
        if(Bay&&Bay->ReserveRepair(this))
        {
            BotRepair=Bay;BotRepairApproach=BestApproach;bRepairApproachReached=Bay->ContainsCar(Vehicle);
            BotRepairBestDistance=FVector::Dist2D(P,BotRepairApproach);BotRepairProgressAt=Now;BotPathAt=0;
        }
        else Bay=nullptr;
    }
    if(!Bay)return false;
    if(Bay->ContainsCar(Vehicle))
    {
        Vehicle->SetDriveInput(0,0);if(auto* AI=Cast<AAIController>(GetController()))AI->StopMovement();BotCheckAt=Now+2;
        if(Bay->Progress>0)BotRepairProgressAt=Now;
        else if(Now-BotRepairProgressAt>12){AbandonBotRepair(true);return false;}
        return true;
    }
    if(!bRepairApproachReached&&FVector::Dist2D(P,BotRepairApproach)<300){bRepairApproachReached=true;BotRepairProgressAt=Now;BotRepairBestDistance=FLT_MAX;}
    const FVector Goal=bRepairApproachReached?Bay->GetActorLocation():BotRepairApproach;
    const float Distance=FVector::Dist2D(P,Goal);
    if(Distance<BotRepairBestDistance-100){BotRepairBestDistance=Distance;BotRepairProgressAt=Now;}
    if(Now-BotRepairProgressAt>12){AbandonBotRepair(true);return false;}
    DriveBotTo(Goal,bRepairApproachReached?110:230);return true;
}
