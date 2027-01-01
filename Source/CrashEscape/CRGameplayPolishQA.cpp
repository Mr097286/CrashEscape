#include "CRGame.h"
#include "CRMeteorEvent.h"
#include "CRFinalZone.h"
#include "CRGameplayExperiments.h"
#include "CRBowl.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ProceduralMeshComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void CRGameplayPolishVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRGameplayPolishVisuals")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());auto* S=W->GetGameState<ACRGameState>();if(!D||!S)return;
    const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRMeteorBoss> Boss;static TWeakObjectPtr<ACameraActor> View;
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),true,false);UE_LOG(LogTemp,Display,TEXT("CR_GAMEPLAY_POLISH_SHOT %s"),Name);};
    auto Camera=[&](FVector Focus,FVector Offset){View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());};
    auto Warn=[&](uint8 Action){Boss->BossAction=0;check(Boss->StartBossAttack(Action,Car->GetActorLocation()));};
    if(Stage==0&&Now>10)
    {
        S->EndTime=Now+1000;FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if(D->Vehicle)D->ExitVehicle(false);
        Car=W->SpawnActor<ACRVehicle>(FVector(-1800,-650,110),FRotator(0,155,0),P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,60));check(D->Enter(Car.Get()));D->HeldAbility=ECRPickupKind::None;Car->ShieldUntil=Now+6;
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(60);Camera(Car->GetActorLocation()+FVector(0,0,90),FVector(650,-800,460));
        Boss=W->SpawnActor<ACRMeteorBoss>(FVector(-1000,0,220),FRotator(0,180,0),P);Boss->RiseStartedAt=Now-4;Boss->RiseFloor=FVector(-1000,0,0);Boss->Tick(0);Boss->SetActorTickEnabled(false);Boss->GetCharacterMovement()->DisableMovement();Boss->BossAction=0;
        Stage=1;At=Now;
    }
    if(!Car.IsValid())return;
    if(Stage<4)Camera(Car->GetActorLocation()+FVector(0,0,90),FVector(650,-800,460));
    if(Stage==1&&Now-At>1){Car->Damage(20,Car->GetActorLocation()+FVector(180,-150,80));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.18f){Shot(TEXT("polish-shield-wave.png"));Stage=3;At=Now;}
    if(Stage==3&&Now-At>.5f){Car->ShieldUntil=0;D->BoostUntil=Now+3;Shot(TEXT("polish-boost-timer.png"));Stage=4;At=Now;Warn(1);}
    if(Stage>=4&&Stage<=9)
    {
        Camera(FVector(-1400,-300,120),FVector(950,-1750,1500));Boss->TickBossCombat(W->GetDeltaSeconds());
        if(Stage==4&&Now-At>.55f){Shot(TEXT("polish-boss-charge.png"));Stage=5;At=Now;}
        if(Stage==5&&Now-At>2){Warn(2);Stage=6;At=Now;}
        if(Stage==6&&Now-At>.55f){Shot(TEXT("polish-boss-slam.png"));Stage=7;At=Now;}
        if(Stage==7&&Now-At>2){Warn(3);Stage=8;At=Now;}
        if(Stage==8&&Now-At>.55f){Shot(TEXT("polish-boss-throw.png"));Stage=9;At=Now;}
        if(Stage==9&&Now-At>2){S->bOvertime=true;S->FinalZoneStartedAt=Now-37;S->EndTime=Now+60;W->SpawnActor<ACRFinalZone>();Stage=10;At=Now;}
    }
    if(Stage==10){Camera(FVector(0,0,0),FVector(1200,-5500,4500));if(Now-At>1){Shot(TEXT("polish-final-zone.png"));Stage=11;At=Now;}}
    if(Stage==11&&Now-At>.5f){UE_LOG(LogTemp,Display,TEXT("CR_GAMEPLAY_POLISH_VISUALS_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>45){UE_LOG(LogTemp,Error,TEXT("CR_GAMEPLAY_POLISH_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}

void CRGameplayPolishNet(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRGameplayPolishNet")))return;
    auto* S=W->GetGameState<ACRGameState>();if(!S)return;const float Now=W->GetTimeSeconds();
    if(W->GetNetMode()!=NM_Client)
    {
        static TWeakObjectPtr<ACRMeteorBoss> Boss;static float At=0;static int Last=-1;
        if(!Boss.IsValid())
        {
            int Players=0;for(TActorIterator<ACRDriver> It(W);It;++It)Players+=It->IsPlayerControlled();if(Players<4||Now<10)return;
            S->EndTime=Now+500;Boss=W->SpawnActor<ACRMeteorBoss>(FVector(0,0,220),FRotator::ZeroRotator);Boss->RiseStartedAt=Now-4;Boss->RiseFloor=FVector::ZeroVector;Boss->SetActorTickEnabled(false);
            S->bOvertime=true;S->FinalZoneStartedAt=Now;S->EndTime=Now+100;W->SpawnActor<ACRFinalZone>();At=Now;
        }
        const int Step=FMath::Min(3,FMath::FloorToInt((Now-At)/3));
        if(Step!=Last)
        {
            Last=Step;Boss->BossAction=Step+1;Boss->BossActionStarted=Now;Boss->BossStrikeAt=Now+2.8f;Boss->BossActionEnds=Now+3;Boss->BossAim=FVector(800,0,0);Boss->BossOrigin=Boss->GetActorLocation();Boss->ForceNetUpdate();S->ForceNetUpdate();
        }
        if(Now-At>16){UE_LOG(LogTemp,Display,TEXT("CR_POLISH_NET_SERVER_OK phases=4 features=%d"),S->GameplayFeatures);FPlatformMisc::RequestExitWithStatus(false,0);}
    }
    else
    {
        static uint8 Seen=0;static bool Zone=false,Features=false,Warning=false;static float FirstRadius=0;
        Features|=S->GameplayFeatures==CRGameplay::ReadFeatures();
        for(TActorIterator<ACRMeteorBoss> It(W);It;++It)if(It->BossAction>0&&It->BossAction<=4)
        {Seen|=1<<(It->BossAction-1);Warning|=It->AttackWarning&&It->AttackWarning->GetNumSections()>0&&It->BossAim.Equals(FVector(800,0,0),2);}
        if(S->bOvertime){const float R=S->FinalZoneRadius();if(FirstRadius==0)FirstRadius=R;Zone|=R<FirstRadius-500;}
        if(Seen==15&&Zone&&Features&&Warning){UE_LOG(LogTemp,Display,TEXT("CR_POLISH_NET_CLIENT_OK boss_states=4 warning=1 features=1 shrinking_zone=1"));FPlatformMisc::RequestExitWithStatus(false,0);}
    }
    if(Now>95){UE_LOG(LogTemp,Error,TEXT("CR_POLISH_NET_FAILED timeout mode=%d"),int(W->GetNetMode()));FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
