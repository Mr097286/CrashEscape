#include "CRGame.h"
#include "CRPickups.h"
#include "AIController.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Engine/Engine.h"
#include "UnrealClient.h"

void CRHitsBotsQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    extern void CRFleetCombatQA(ACRController*);CRFleetCombatQA(PC);
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRHitsBotsQA")))return;
    auto* W=PC->GetWorld();auto* Player=Cast<ACRDriver>(PC->GetPawn());const float Now=W->GetTimeSeconds();if(!Player||Now<5)return;
    static TWeakObjectPtr<ACRDriver> Bot,Enemy;static TWeakObjectPtr<ACRPowerup> Repair;static TWeakObjectPtr<ACameraActor> Camera;
    static int Case=0,Frame=0,Shot=0,Flanks=0,Repairs=0,Hits=0;static float At=0,Travel=0;static FVector Last;
    if(!Camera.IsValid())
    {
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
        if(Player->Vehicle)Player->ExitVehicle(false);Player->ProtectedUntil=Now+500;Player->SetActorLocation(FVector(-6500,-6500,150));Player->SetActorHiddenInGame(true);
        // Keep two spectators alive between isolated scenarios, so the normal
        // last-survivor rule cannot end the match while replacing the test cars.
        auto* Observer=W->SpawnActor<ACRDriver>(FVector(-12000,-12000,200),FRotator::ZeroRotator);
        W->SpawnActor<AAIController>()->Possess(Observer);
        Observer->SetActorTickEnabled(false);Observer->SetActorHiddenInGame(true);Observer->SetActorEnableCollision(false);Observer->ProtectedUntil=Now+500;
        Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(65);PC->SetViewTarget(Camera.Get());
        if(auto* S=W->GetGameState<ACRGameState>()){S->StartTime=Now-3;S->EndTime=Now+500;}
    }
    if(!Bot.IsValid())
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto Spawn=[&](FVector Pos,ECRVehicleKind Kind)
        {
            auto* C=W->SpawnActor<ACRVehicle>(Pos,FRotator::ZeroRotator,P);C->Configure(Kind);C->ParkOnGround();
            auto* D=W->SpawnActor<ACRDriver>(C->GetActorLocation()+FVector(0,-270,0),FRotator::ZeroRotator,P);W->SpawnActor<AAIController>()->Possess(D);
            if(!D->Enter(C)){UE_LOG(LogTemp,Error,TEXT("CR_HITS_BOTS_QA setup could not enter car"));FPlatformMisc::RequestExitWithStatus(false,1);}return D;
        };
        Bot=Spawn(FVector(-2600,1200,120),ECRVehicleKind::Muscle);Enemy=Spawn(FVector(-400,1200,120),ECRVehicleKind::Trap);
        Bot->bBot=true;Bot->BotStyle=ECRBotStyle(Case);Bot->bBotStyleAssigned=true;Enemy->SetActorTickEnabled(false);
        if(Case==2)
        {
            Bot->Vehicle->Health=Bot->Vehicle->MaxHealth()*.35f;
            Repair=W->SpawnActor<ACRPowerup>(FVector(-3100,2100,100),FRotator::ZeroRotator,P);Repair->Kind=ECRPickupKind::Repair;Repair->RefreshPickup();
        }
        At=Now;Frame=Flanks=Repairs=Hits=0;Travel=0;Last=Bot->GetActorLocation();
        const FVector Aim(-1500,1500,80),Offset(-1550,-2300,1800);Camera->SetActorLocationAndRotation(Aim+Offset,(-Offset).Rotation());
    }
    const FVector Position=Bot->GetActorLocation();Travel+=FVector::Dist2D(Last,Position);Last=Position;
    Flanks+=Bot->BotIntent==ECRBotIntent::Flank;Repairs+=Bot->BotIntent==ECRBotIntent::Repair;
    if(Bot->Vehicle)Hits=Bot->Vehicle->ContactFeedbackCount;
    if(Frame%3==0)FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/HitsBots-2026-10-15/review"),FString::Printf(TEXT("frame-%04d.png"),Shot++)),false,false);++Frame;
    if(Now-At>8)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_HITS_BOTS_CASE style=%d travel=%.1f flank_frames=%d repair_frames=%d hits=%d"),Case,Travel,Flanks,Repairs,Hits);
        const bool OK=Travel>500&&(Case!=1||Flanks>0)&&(Case!=2||Repairs>0);
        if(!OK){UE_LOG(LogTemp,Error,TEXT("CR_HITS_BOTS_QA failed driving scenario"));FPlatformMisc::RequestExitWithStatus(false,1);return;}
        for(auto D:{Bot,Enemy})if(D.IsValid()){if(D->Vehicle)D->Vehicle->Destroy();if(auto* AI=D->GetController())AI->Destroy();D->Destroy();}
        Bot.Reset();Enemy.Reset();if(Repair.IsValid())Repair->Destroy();Repair.Reset();
        if(++Case==3){UE_LOG(LogTemp,Display,TEXT("CR_HITS_BOTS_QA_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}
    }
#endif
}
