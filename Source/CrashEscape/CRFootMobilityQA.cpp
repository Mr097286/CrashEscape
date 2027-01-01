#include "CRGame.h"
#include "CRMovement.h"
#include "CRGroundDamage.h"
#include "CRPickups.h"
#include "Camera/CameraActor.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

void CRFootMobilityQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRFootMobilityQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0;static float At=0,JumpBase=0,Peak=0,DashSpeed=0;static FVector DashStart;
    static TWeakObjectPtr<ACameraActor> Camera;static TWeakObjectPtr<ACRVehicle> Car;
    const float Now=W->GetTimeSeconds();
    auto Key=[&](FKey K,EInputEvent E){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,E,E==IE_Released?0.f:1.f));};
    auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_FOOT_MOBILITY_QA_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/FootMobilityExplosion-2026-10-13"),Name),true,false);};
    if(Stage==0&&Now>5)
    {
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorTickEnabled(false);
        if(auto* S=W->GetGameState<ACRGameState>()){S->EndTime=Now+500;S->StartTime=Now;}
        if(D->Vehicle)D->ExitVehicle(false);D->SetActorLocation(FVector(-2200,2000,150));D->GetCharacterMovement()->StopMovementImmediately();
        Key(EKeys::W,IE_Pressed);Key(EKeys::LeftShift,IE_Pressed);Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>1.3f)
    {
        if(D->GetVelocity().Size2D()<620){Fail(TEXT("Shift sprint input"));return;}
        Shot(TEXT("01-sprint.png"));Stage=11;At=Now;
    }
    if(Stage==11&&Now-At>.8f)
    {DashStart=D->GetActorLocation();Key(EKeys::LeftAlt,IE_Pressed);Key(EKeys::LeftAlt,IE_Released);Stage=2;At=Now;}
    if(Stage==2)
    {
        DashSpeed=FMath::Max(DashSpeed,float(D->GetVelocity().Size2D()));
        if(FVector::Dist2D(DashStart,D->GetActorLocation())>225&&DashSpeed>1100)
        {UE_LOG(LogTemp,Display,TEXT("CR_FOOT_MOBILITY dash_speed=%.1f"),DashSpeed);Shot(TEXT("02-dash.png"));Key(EKeys::W,IE_Released);Key(EKeys::LeftShift,IE_Released);Stage=3;At=Now;}
        else if(Now-At>1.5f){Fail(TEXT("Alt dash input"));return;}
    }
    if(Stage==3&&Now-At>.8f)
    {JumpBase=Peak=D->GetActorLocation().Z;Key(EKeys::SpaceBar,IE_Pressed);Stage=4;At=Now;}
    if(Stage==4)
    {
        Peak=FMath::Max(Peak,float(D->GetActorLocation().Z));if(Now-At>.1f)Key(EKeys::SpaceBar,IE_Released);
        if(Now-At>.46f){Shot(TEXT("03-jump.png"));Stage=5;At=Now;}
    }
    if(Stage==5&&Now-At>1.2f)
    {
        if(Peak-JumpBase<165||!D->GetCharacterMovement()->IsMovingOnGround()){Fail(TEXT("boosted jump or landing"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_FOOT_MOBILITY_QA controls=OK jump=%.1f"),Peak-JumpBase);
        const FVector P(-1000,1500,100);Car=W->SpawnActor<ACRVehicle>(P,FRotator(0,20,0));Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        D->SetActorLocation(FVector(-2200,3000,130));Camera=W->SpawnActor<ACameraActor>();const FVector Eye=P+FVector(640,-800,470);
        Camera->SetActorLocationAndRotation(Eye,(P+FVector(0,0,40)-Eye).Rotation());PC->SetViewTarget(Camera.Get());Stage=6;At=Now;
    }
    if(Stage==6&&Now-At>.8f)
    {
#if WITH_EDITOR
        // The QA spawns a brand-new vehicle/material set. Capture only after
        // editor compilation, as with an arena already opened by the player.
        if(GShaderCompilingManager&&GShaderCompilingManager->IsCompiling())return;
#endif
        Car->Damage(10000);Stage=7;At=Now;
    }
    if(Stage==7&&Now-At>.045f){Shot(TEXT("04-explosion-flash.png"));Stage=8;}
    if(Stage==8&&Now-At>.35f){Shot(TEXT("05-explosion-fragments.png"));Stage=9;}
    if(Stage==9&&Now-At>5.5f)
    {
        bool Dent=false;for(TActorIterator<ACRGroundDamage> It(W);It;++It)Dent|=!It->Dents.IsEmpty();
        if(!Dent||!Car.IsValid()||Car->Health>0||Car->GetLifeSpan()>0){Fail(TEXT("persistent wreck / crater"));return;}
        Shot(TEXT("06-explosion-after.png"));Stage=10;At=Now;
    }
    if(Stage==10&&Now-At>.5f){UE_LOG(LogTemp,Display,TEXT("CR_FOOT_MOBILITY_QA_PASSED"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=99;}
#endif
}
