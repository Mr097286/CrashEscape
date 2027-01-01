#include "CRGame.h"
#include "CRArenaFeatures.h"
#include "CRBowl.h"
#include "CRMovingFleetData.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "AIController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void ACRController::ArenaFeaturesSmokeTick()
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRFeatureSmoke"))||bMenuMap)return;
    static int32 Stage=-1;static float At=0;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRArenaStation> Bay,Lever;
    const float Now=GetWorld()->GetTimeSeconds();auto* D=Cast<ACRDriver>(GetPawn());if(!D)return;
    auto Fail=[&](const TCHAR* S){UE_LOG(LogTemp,Error,TEXT("CR_FEATURE_FAILED stage=%d %s"),Stage,S);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Shot=[&](const TCHAR* Name){if(!FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),true,false);};
    if(Stage==-1&&Now>4){Shot(TEXT("compact-hud-on-foot.png"));Stage=0;At=Now;}
    if(Stage==0&&Now>At+.5f)
    {
        int32 Bots=0;for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(It->bBot){++Bots;It->bBot=false;It->GetCharacterMovement()->StopMovementImmediately();if(auto* AI=Cast<AAIController>(It->GetController()))AI->StopMovement();}
        if(Bots!=9||!HUD.IsValid()||Menu.IsValid()){Fail(TEXT("Expected compact HUD and nine bots"));return;}
        GetWorld()->GetGameState<ACRGameState>()->EndTime=Now+500;
        for(TActorIterator<ACRArenaStation> It(GetWorld());It;++It)if(It->Kind==ECRArenaStationKind::Repair)Bay=*It;else Lever=*It;
        if(!Bay.IsValid()||!Lever.IsValid()){Fail(TEXT("Saved repair bay or meteor lever missing"));return;}
        // Isolated test car on the authored repair apron; other cars stay untouched.
        Car=GetWorld()->SpawnActor<ACRVehicle>(Bay->GetActorLocation()+FVector(0,0,90),Bay->GetActorRotation());Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-250,40));if(!D->Enter(Car.Get())){Fail(TEXT("Enter test pickup"));return;}
        for(int32 i=0;i<3;++i)Car->Damage(10);
        if(Car->DetachedMechanical||Car->MissingMechanicalWheels()){Fail(TEXT("Early hits must preserve exterior"));return;}
        for(int32 i=5;i<9;++i)if(Car->MechanicalParts[i]->IsVisible()){Fail(TEXT("External dummy guards still visible"));return;}
        Car->Damage(Car->MaxHealth()*.18f);Car->Damage(Car->MaxHealth()*.18f);Car->Damage(Car->MaxHealth()*.18f);if(Car->MissingMechanicalWheels()!=1){Fail(TEXT("Substantial accumulated damage must release one wheel"));return;}
        ChaseYaw=Car->GetActorRotation().Yaw+140;ChasePitch=-18;ChaseZoom=1250;bCameraReady=true;
        Shot(TEXT("compact-hud-damage.png"));Stage=1;At=Now;
    }
    if(Stage==1)
    {
        static float NextReport=0;if(Now>NextReport){NextReport=Now+1;UE_LOG(LogTemp,Display,TEXT("CR_REPAIR_STATUS health=%.1f speed=%.1f grounded=%d contains=%d progress=%.2f lastHit=%.1f cooldown=%.1f"),Car->Health,Car->GetVelocity().Size2D(),Car->GroundedWheels,Bay->ContainsCar(Car.Get()),Bay->Progress,Now-Car->LastHitTime,Bay->CooldownUntil);}
        D->GetCharacterMovement()->StopMovementImmediately();
        if(Now>At+8)
        {
            if(Car->Health<Car->MaxHealth()-.1f||Car->DetachedMechanical||Bay->CooldownUntil<=Now){Fail(TEXT("Station failed to restore car or begin cooldown"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_FEATURE_REPAIR_OK full health, wheels restored, cooldown"));
            Shot(TEXT("repair-station.png"));Stage=2;At=Now;
        }
    }
    if(Stage==2&&Now>At+1)
    {
        // Approach the actual solid lever at speed; trigger must come from collision.
        FVector P=Lever->GetActorLocation()-Lever->GetActorForwardVector()*1150;P.Z=ACRBowl::HeightAt(P)+110;
        Car->SetActorLocationAndRotation(P,Lever->GetActorRotation(),false,nullptr,ETeleportType::TeleportPhysics);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);D->SetActorLocation(P,false,nullptr,ETeleportType::TeleportPhysics);D->SetActorRotation(Lever->GetActorRotation());SteeringYaw=D->GetActorRotation().Yaw;ChaseYaw=SteeringYaw;ChasePitch=-22;bCameraReady=false;
        Stage=3;At=Now;
    }
    if(Stage==3)
    {
        D->AddMovementInput(Lever->GetActorForwardVector(),1,true);
        if(Lever->ImpactAt>Now){D->GetCharacterMovement()->StopMovementImmediately();Shot(TEXT("meteor-warning.png"));Stage=4;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_FEATURE_LEVER_OK actual collision activated countdown"));}
        else if(Now>At+5){Fail(TEXT("Actual lever collision did not trigger meteor"));return;}
    }
    if(Stage==4&&Now>At+7)
    {
        int32 Monsters=0;for(TActorIterator<ACRMonkey> It(GetWorld());It;++It)Monsters+=It->ActorHasTag(TEXT("CR_MeteorMonster"));
        if(Monsters!=1||Lever->ImpactAt>0||Lever->CooldownUntil<=Now||Lever->TriggerMeteor(D)){Fail(TEXT("Meteor spawn/cooldown incorrect"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_FEATURE_METEOR_OK one monster after warning, repeat blocked"));
        Shot(TEXT("meteor-monster.png"));Stage=5;At=Now;
    }
    if(Stage==5&&Now>At+2)
    {
        for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(*It!=D&&!It->IsA<ACRMonkey>()){It->bDead=true;It->Refresh();}
        auto* Mode=GetWorld()->GetAuthGameMode<ACRGameMode>();Mode->FinishRound();Stage=6;At=Now;
    }
    if(Stage==6&&Now>At+2)
    {
        if(!bResultsShown||!Menu.IsValid()||GetWorld()->GetGameState<ACRGameState>()->WinnerCharacter!=D->ColorIndex){Fail(TEXT("Missing round results/winner"));return;}
        Shot(TEXT("round-results.png"));Stage=7;At=Now;
    }
    if(Stage==7&&Now>At+1){UE_LOG(LogTemp,Display,TEXT("CR_FEATURE_OK compact HUD, staged debris, garage, lever, meteor, results"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=8;}
    if(Now>50&&Stage<8)Fail(TEXT("Timeout"));
#endif
}

