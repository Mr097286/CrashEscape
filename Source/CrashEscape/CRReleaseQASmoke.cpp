#include "CRGame.h"
#include "CRPickups.h"
#include "CRHUDPortrait.h"
#include "CRCharacters.h"
#include "CRBowl.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "EngineUtils.h"
#include "AIController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
void ACRController::ReleaseQASmokeTick()
{
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRRoomQA")))
    {
        const float Now=GetWorld()->GetTimeSeconds();static bool Started=false;
        if(Now<3)return;
        auto* S=GetWorld()->GetGameState<ACRGameState>();
        if(!Started)
        {
            if(!S||!S->bWaitingForHost){UE_LOG(LogTemp,Error,TEXT("CR_ROOM_QA_FAILED waiting"));FPlatformMisc::RequestExitWithStatus(false,1);return;}
            RequestStartMatch();Started=true;return;
        }
        if(Now<5)return;
        int32 People=0;for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(!It->IsA<ACRMonkey>())++People;
        if(!S->bWaitingForHost&&People==10&&S->EndTime>Now+235){UE_LOG(LogTemp,Display,TEXT("CR_ROOM_QA_OK host starts room with nine bots"));FPlatformMisc::RequestExitWithStatus(false,0);}
        else{UE_LOG(LogTemp,Error,TEXT("CR_ROOM_QA_FAILED people=%d"),People);FPlatformMisc::RequestExitWithStatus(false,1);}return;
    }
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRReleaseQA")))return;
    static int32 Stage=0;static float Due=0,Initial=0;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRDriver> A,B;
    const float Now=GetWorld()->GetTimeSeconds();auto* D=Cast<ACRDriver>(GetPawn());if(!D||Now<3||Now<Due)return;
    auto Require=[&](bool Good,const TCHAR* Text){if(!Good){UE_LOG(LogTemp,Error,TEXT("CR_RELEASE_QA_FAILED stage=%d %s"),Stage,Text);FPlatformMisc::RequestExitWithStatus(false,1);}return Good;};
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if(Stage==0)
    {
        for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(*It!=D)It->Destroy();
        if(D->Vehicle)D->ExitVehicle(false);
        Car=GetWorld()->SpawnActor<ACRVehicle>(FVector(-4200,-1200,110),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Rocket);Car->ParkOnGround();D->SetActorLocation(Car->GetActorLocation()+FVector(0,-250,60));
        if(!Require(D->Enter(Car.Get()),TEXT("enter rocket van")))return;
        Initial=Car->Health;D->HeldAbility=ECRPickupKind::Rocket;D->UseAbility(D->GetActorLocation()+FVector(5000,0,0));
        ACRRocket* R=nullptr;for(TActorIterator<ACRRocket> It(GetWorld());It;++It)R=*It;
        if(!Require(R&&R->LaunchVehicle==Car.Get(),TEXT("rocket remembers launch vehicle")))return;
        R->SetActorLocation(Car->GetActorLocation()+FVector(70,0,70));R->Hit(nullptr,nullptr,nullptr,FVector::ZeroVector,FHitResult());
        if(!Require(FMath::IsNearlyEqual(Car->Health,Initial),TEXT("near muzzle explosion must not damage shooter")))return;
        if(!Require(D->HeldAbility==ECRPickupKind::None,TEXT("one use consumes pickup")))return;
        auto* Orb=GetWorld()->SpawnActor<ACRPowerup>(D->GetActorLocation()+FVector(0,0,20),FRotator::ZeroRotator,P);Orb->Kind=ECRPickupKind::Shield;
        if(!Require(Orb->Collect(D)&&!Orb->Collect(D),TEXT("one slot / one claim")))return;
        D->AbilityReady=0;D->UseAbility(D->GetActorLocation());Car->Damage(20);
        if(!Require(FMath::IsNearlyEqual(Car->Health,Initial,.01f),TEXT("shield works on rocket vehicle")))return;
        Car->ShieldUntil=0;Car->Health=Car->MaxHealth();Car->ImpactCount=0;
        Stage=1;Due=Now+.2f;
    }
    else if(Stage==1)
    {
        static int32 Impacts=0;Car->Damage(90,Car->GetActorLocation(),true);++Impacts;
        if(Impacts<5){Due=Now+1.3f;return;}
        // Current collision balance caps one hit at 8.5% HP, hence five
        // separated heavy hits leave 57.5%, with minor driving wear allowed.
        const float Expected=Car->MaxHealth()-5.f*FMath::Min(45.f,Car->MaxHealth()*.085f);
        UE_LOG(LogTemp,Display,TEXT("CR_RELEASE_DURABILITY health=%.2f expected=%.2f missing_wheels=%d"),Car->Health,Expected,Car->MissingMechanicalWheels());
        if(!Require(FMath::IsNearlyEqual(Car->Health,Expected,1.5f)&&Car->MissingMechanicalWheels()==0,TEXT("five heavy impacts apply current damage cap without losing wheels")))return;
        D->ExitVehicle(false);if(!Require(!D->Vehicle,TEXT("exit to foot")))return;
        D->ProtectedUntil=0;D->Hurt(25,TEXT("QA удар"));
        if(!Require(D->HumanHealth==75&&!D->bDead,TEXT("human survives first hit")))return;
        Stage=2;Due=Now+.8;
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/TEXT("Previews/release-health-foot.png"),true,false);
    }
    else if(Stage==2)
    {
        const FVector O=D->GetActorLocation();A=GetWorld()->SpawnActor<ACRDriver>(O+FVector(800,0,0),FRotator::ZeroRotator,P);B=GetWorld()->SpawnActor<ACRDriver>(O+FVector(2400,0,0),FRotator::ZeroRotator,P);
        GetWorld()->SpawnActor<AAIController>()->Possess(A.Get());GetWorld()->SpawnActor<AAIController>()->Possess(B.Get());
        D->ProtectedUntil=0;D->Hurt(100,TEXT("QA последний удар"));SelectSpectator();
        if(!Require(CameraDriver.Get()==A.Get(),TEXT("nearest survivor selected")))return;
        NextSpectator();if(!Require(CameraDriver.Get()==B.Get(),TEXT("left click cycles to next")))return;
        PreviousSpectator();if(!Require(CameraDriver.Get()==A.Get(),TEXT("right click returns")))return;
        Stage=3;Due=Now+1;
    }
    else if(Stage==3)
    {
        if(!Require(FVector::Dist(D->Camera->GetComponentLocation(),A->GetActorLocation())>300,TEXT("spectator camera outside target")))return;
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/TEXT("Previews/release-spectator.png"),true,false);
        auto* Extra=GetWorld()->SpawnActor<ACRDriver>(B->GetActorLocation()+FVector(3500,0,0),FRotator::ZeroRotator,P);GetWorld()->SpawnActor<AAIController>()->Possess(Extra);
        A->ProtectedUntil=0;A->Kill();Stage=4;Due=Now+.5f;
    }
    else if(Stage==4)
    {
        if(!Require(CameraDriver.Get()==B.Get(),TEXT("dead spectated target automatically replaced")))return;
        B->SetActorLocation(Car->GetActorLocation()+FVector(0,-250,100));B->Enter(Car.Get());B->ColorIndex=0;B->Refresh();Stage=5;Due=Now+1;
    }
    else if(Stage==5)
    {
        static int32 Portrait=0;
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/FString::Printf(TEXT("Previews/hud-character-%02d.png"),Portrait),true,false);
        ++Portrait;Stage=Portrait<CRCharacters::ModelCount?6:7;Due=Now+.3f;
    }
    else if(Stage==6)
    {
        B->ColorIndex=B->ColorIndex<6?6:B->ColorIndex+1;B->Refresh();Stage=5;Due=Now+.7f;
    }
    else if(Stage==7)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_RELEASE_QA_OK rocket self immunity, single-slot pickups, universal shield, durability, human HP, nearest spectator, cycling, target death"));FPlatformMisc::RequestExitWithStatus(false,0);
    }
    if(Now>65){UE_LOG(LogTemp,Error,TEXT("CR_RELEASE_QA_TIMEOUT"));FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
