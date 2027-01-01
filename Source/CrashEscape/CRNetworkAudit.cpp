#include "CRGame.h"
#include "CRPhaseEcho.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "InputKeyEventArgs.h"

void CRNetworkAudit(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRNetworkAudit")))return;
    const float Now=W->GetTimeSeconds();int32 Expected=2;FParse::Value(FCommandLine::Get(),TEXT("CRNetworkPlayers="),Expected);Expected=FMath::Clamp(Expected,2,15);
    if(W->GetNetMode()!=NM_Client)
    {
        static TArray<TWeakObjectPtr<ACRVehicle>> Cars;static bool SeenPhase[15]={},SeenBrake[15]={};static float At=0;
        if(Cars.IsEmpty())
        {
            TArray<ACRDriver*> Players;for(TActorIterator<ACRDriver> It(W);It;++It)if(It->IsPlayerControlled())Players.Add(*It);
            if(Players.Num()<Expected||Now<4){if(Now>90){UE_LOG(LogTemp,Error,TEXT("CR_NETWORK_AUDIT_FAILED clients=%d expected=%d"),Players.Num(),Expected);FPlatformMisc::RequestExitWithStatus(false,1);}return;}
            FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            for(int I=0;I<Expected;++I)
            {
                auto* D=Players[I];auto* C=W->SpawnActor<ACRVehicle>(FVector(-4200+(I/4)*2000,-2500+(I%4)*1500,110),FRotator::ZeroRotator,P);C->Configure(ECRVehicleKind::Trap);C->ParkOnGround();
                D->SetActorLocation(C->GetActorLocation()+FVector(0,-250,60));
                if(!D->Enter(C)){auto* S=W->GetGameState<ACRGameState>();UE_LOG(LogTemp,Error,TEXT("CR_NETWORK_AUDIT_FAILED fixture entry %d over=%d waiting=%d lobby=%d dead=%d occupied=%d car=%s driver=%s"),I,S->bOver,S->bWaitingForHost,S->bLobby,D->bDead,D->Vehicle!=nullptr,*C->GetActorLocation().ToString(),*D->GetActorLocation().ToString());FPlatformMisc::RequestExitWithStatus(false,1);return;}
                D->HeldAbility=ECRPickupKind::PhaseEcho;D->AbilityReady=0;D->ForceNetUpdate();Cars.Add(C);
            }
            At=Now;return;
        }
        for(int I=0;I<Expected;++I)if(Cars[I].IsValid()){SeenPhase[I]|=Cars[I]->IsPhasing();SeenBrake[I]|=Cars[I]->bHandbrake;}
        if(Now-At>10)
        {
            bool Good=true;for(int I=0;I<Expected;++I)Good&=Cars[I].IsValid()&&SeenPhase[I]&&SeenBrake[I]&&!Cars[I]->IsPhasing()&&Cars[I]->Driver&&Cars[I]->Driver->bReplacementBot;
            if(Good){UE_LOG(LogTemp,Display,TEXT("CR_NETWORK_SERVER_OK clients=%d activation=1 handbrake_rpc=1 phase_expiry=1 disconnect_takeover=1"),Expected);FPlatformMisc::RequestExitWithStatus(false,0);return;}
            if(Now-At>18){UE_LOG(LogTemp,Error,TEXT("CR_NETWORK_AUDIT_FAILED phase=%d/%d brake=%d/%d drivers=%d/%d"),SeenPhase[0],SeenPhase[1],SeenBrake[0],SeenBrake[1],Cars[0]->Driver!=nullptr,Cars[1]->Driver!=nullptr);FPlatformMisc::RequestExitWithStatus(false,1);}
        }
    }
    else
    {
        auto* PC=W->GetFirstPlayerController();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;if(!D)return;
        static bool Requested=false,OwnPhase=false,OtherPhase=false,CollisionGood=true;static float RequestAt=0,NextInput=0;
        if(D->Vehicle)
        {
            auto* C=D->Vehicle.Get();
            if(!Requested&&D->HeldAbility==ECRPickupKind::PhaseEcho){D->UseAbility(FVector::ZeroVector);RequestAt=Now;Requested=true;}
            // Drive through the normal local input path; a second synthetic RPC
            // would race the controller's idle input and hide short brake presses.
            if(Requested&&Now>=NextInput){PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar,Now-RequestAt<.8f?IE_Pressed:IE_Released,1.f));PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));NextInput=Now+.08f;}
            if(C->IsPhasing())
            {
                OwnPhase=true;CollisionGood&=C->Collision->GetCollisionObjectType()==UCRPhaseEcho::Channel&&C->CabinCollision->GetCollisionObjectType()==UCRPhaseEcho::Channel&&C->PhaseRemaining()>=0&&C->PhaseRemaining()<=UCRPhaseEcho::Duration+.1f;
            }
            for(TActorIterator<ACRVehicle> It(W);It;++It)if(*It!=C&&It->IsPhasing())OtherPhase=true;
            if(OwnPhase&&!C->IsPhasing())
            {
                const bool Good=OtherPhase&&CollisionGood&&C->Collision->GetCollisionObjectType()==ECC_PhysicsBody&&C->CabinCollision->GetCollisionObjectType()==ECC_PhysicsBody;
                if(Good){UE_LOG(LogTemp,Display,TEXT("CR_NETWORK_CLIENT_OK own_and_remote_phase=1 duration=%.2f restored_collision=1"),Now-RequestAt);}
                else{UE_LOG(LogTemp,Error,TEXT("CR_NETWORK_AUDIT_FAILED remote=%d collision=%d restored=%d"),OtherPhase,CollisionGood,int(C->Collision->GetCollisionObjectType()));}
                FPlatformMisc::RequestExitWithStatus(false,Good?0:1);return;
            }
        }
        if(Now>90){UE_LOG(LogTemp,Error,TEXT("CR_NETWORK_AUDIT_FAILED client timeout requested=%d own=%d remote=%d"),Requested,OwnPhase,OtherPhase);FPlatformMisc::RequestExitWithStatus(false,1);}
    }
#endif
}
