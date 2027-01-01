#include "CRGame.h"
#include "CRPassBomb.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"

void CRDualAbilityNetQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRDualAbilityNetQA")))return;
    auto* W=PC->GetWorld();auto* S=W->GetGameState<ACRGameState>();if(!S)return;
    const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;static TArray<TWeakObjectPtr<ACRDriver>> Players;
    if(PC->HasAuthority())
    {
        if(Stage==0&&Now>8)
        {
            Players.Reset();for(TActorIterator<ACRDriver> It(W);It;++It)if(It->IsPlayerControlled())Players.Add(*It);
            if(Players.Num()<2)return;S->EndTime=Now+300;
            for(int I=0;I<Players.Num();++I)
            {
                auto* D=Players[I].Get();if(D->Vehicle)D->ExitVehicle(false);
                FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                const FVector Base(-2400+I*1500,-1200,0);FHitResult Ground;
                W->LineTraceSingleByObjectType(Ground,Base+FVector(0,0,2000),Base-FVector(0,0,500),FCollisionObjectQueryParams(ECC_WorldStatic));
                auto* C=W->SpawnActor<ACRVehicle>(Base+FVector(0,0,95),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);
                if(Ground.bBlockingHit)C->SetActorLocation(Ground.ImpactPoint+FVector(0,0,C->WheelBottom()+6),false,nullptr,ETeleportType::TeleportPhysics);
                C->ParkOnGround();C->bAlwaysRelevant=true;
                D->SetActorLocation(C->GetActorLocation()+FVector(0,-260,80));
                if(!D->Enter(C))
                {
                    FHitResult H;FCollisionQueryParams Q;Q.AddIgnoredActor(D);Q.AddIgnoredActor(C);
                    W->LineTraceSingleByChannel(H,D->GetActorLocation(),C->GetActorLocation()+FVector(0,0,40),ECC_Visibility,Q);
                    UE_LOG(LogTemp,Error,TEXT("CR_DUAL_NET_FAILED enter index=%d dead=%d occupied=%d available=%d over=%d waiting=%d blocker=%s driver=%s car=%s"),I,D->bDead,D->Vehicle!=nullptr,C->IsAvailable(),S->bOver,S->bWaitingForHost,*GetNameSafe(H.GetActor()),*D->GetActorLocation().ToString(),*C->GetActorLocation().ToString());FPlatformMisc::RequestExitWithStatus(false,1);return;
                }
                D->HeldAbility=ECRPickupKind::PassBomb;D->SecondaryAbility=ECRPickupKind::Boost;D->AbilityReady=D->SecondaryAbilityReady=0;D->ForceNetUpdate();
            }
            Stage=1;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_DUAL_NET_SERVER_READY players=%d"),Players.Num());
        }
        if(Stage==1)
        {
            int Completed=0;
            for(auto Weak:Players)if(auto* D=Weak.Get();D&&D->Vehicle)
                Completed+=D->SecondaryAbility==ECRPickupKind::None&&D->SecondaryAbilityReady>0&&D->AbilityReady>0&&D->HeldAbility!=ECRPickupKind::PassBomb;
            if(Completed==Players.Num()){Stage=2;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_DUAL_NET_SERVER_OK slots=2 clients=%d authoritative_roll=1"),Completed);}
        }
        if(Stage==2&&Now-At>4){FPlatformMisc::RequestExitWithStatus(false,0);Stage=3;}
    }
    else
    {
        auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D||!D->Vehicle)return;
        if(Stage==0&&D->HeldAbility==ECRPickupKind::PassBomb&&D->SecondaryAbility==ECRPickupKind::Boost)
        {
            D->UseAbilitySlot(255,FVector::ZeroVector);D->UseAbilitySlot(1,FVector::ZeroVector);Stage=1;At=Now;
        }
        if(Stage==1&&D->SecondaryAbility==ECRPickupKind::None&&D->SecondaryAbilityReady>0&&D->Time()>=D->SharedAbilityReady)
        {
            if(D->HeldAbility!=ECRPickupKind::PassBomb||D->BoostUntil<=D->Time())
            {UE_LOG(LogTemp,Error,TEXT("CR_DUAL_NET_FAILED secondary altered primary"));FPlatformMisc::RequestExitWithStatus(false,1);return;}
            UE_LOG(LogTemp,Display,TEXT("CR_DUAL_NET_SECONDARY_OK primary_question=1 boost_replicated=1"));
            D->UseAbilitySlot(0,FVector::ZeroVector);Stage=2;At=Now;
        }
        if(Stage==2&&D->AbilityReady>0&&D->HeldAbility!=ECRPickupKind::PassBomb)
        {
            const bool Bomb=D->HeldAbility==ECRPickupKind::None;
            if(Bomb&&!ACRPassBomb::ForCar(D->Vehicle))return;
            UE_LOG(LogTemp,Display,TEXT("CR_DUAL_NET_CLIENT_OK second_slot=1 cooldowns=1 outcome=%d bomb=%d"),int(D->HeldAbility),Bomb);Stage=3;
        }
    }
    if(Now>55&&Stage<3){UE_LOG(LogTemp,Error,TEXT("CR_DUAL_NET_FAILED timeout stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);Stage=3;}
#endif
}
