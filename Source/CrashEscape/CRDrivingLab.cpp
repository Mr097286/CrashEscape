#include "CRDrivingLab.h"
#include "CRGame.h"
#include "CRGameplayExperiments.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Sound/SoundWave.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

static void LabQA(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRLabQA")))return;
    const float Now=W->GetTimeSeconds();if(Now<8)return;
    static int Stage=0;static float At=0;static TWeakObjectPtr<ACameraActor> View;static TWeakObjectPtr<ACRVehicle> Car;
    auto* PC=W->GetFirstPlayerController();auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;
    if(!D){if(Now>35)FPlatformMisc::RequestExitWithStatus(false,1);return;}
    if(Stage==0)
    {
        int Count=0;for(TActorIterator<ACRVehicle> It(W);It;++It){++Count;if(It->Kind==ECRVehicleKind::Jumper)Car=*It;}
        if(Car.IsValid())D->SetActorLocation(Car->GetActorLocation()+FVector(-260,0,35));
        if(Count!=14||!Car.IsValid()||!D->Enter(Car.Get())){UE_LOG(LogTemp,Error,TEXT("CR_LAB_QA roster/entry failed"));FPlatformMisc::RequestExitWithStatus(false,1);return;}
        for(const TCHAR* Name:{TEXT("SW_BodyRattle"),TEXT("SW_SkirtCreak"),TEXT("SW_ScrapeMetal")})
            if(!LoadObject<USoundWave>(nullptr,*FString::Printf(TEXT("/Game/Audio/FX/%s.%s"),Name,Name))){FPlatformMisc::RequestExitWithStatus(false,1);return;}
        Car->DamagePanels(30,Car->GetActorTransform().TransformPosition(Car->PanelHitPoint(0)));
        Car->SetActorLocationAndRotation(FVector(-400,-6800,100),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
        Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(65);PC->SetViewTarget(View.Get());
        const FVector Eye(-18500,-24000,26500),Aim(0,0,0);View->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());At=Now;Stage=1;
    }
    if(Stage==1&&Now-At>2)
    {
        if(Car->PanelWear[0]!=0||Car->Health!=Car->MaxHealth()){UE_LOG(LogTemp,Error,TEXT("CR_LAB_QA service failed"));FPlatformMisc::RequestExitWithStatus(false,1);return;}
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/TEXT("Previews/driving-lab-overview.png"),false,false);At=Now;Stage=2;
    }
    else if(Stage==2&&Now-At>1)
    {
        const FVector Eye(-8500,-11200,4000),Aim(-5000,-6500,80);View->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());At=Now;Stage=3;
    }
    else if(Stage==3&&Now-At>1){FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/TEXT("Previews/driving-lab-garage.png"),false,false);At=Now;Stage=4;}
    else if(Stage==4&&Now-At>1){UE_LOG(LogTemp,Display,TEXT("CR_LAB_QA_OK cars=14 entry=1 repair=1 audio=3"));FPlatformMisc::RequestExitWithStatus(false,0);}
#endif
}

ACRDrivingLabMode::ACRDrivingLabMode()
{
    PrimaryActorTick.bCanEverTick=true;DefaultPawnClass=ACRDriver::StaticClass();
    PlayerControllerClass=ACRController::StaticClass();GameStateClass=ACRGameState::StaticClass();
}
void ACRDrivingLabMode::BeginPlay()
{
    Super::BeginPlay();auto* S=GetGameState<ACRGameState>();
    S->bLobby=false;S->bOver=false;S->StartTime=GetWorld()->GetTimeSeconds();S->EndTime=S->StartTime+86400;S->GameplayFeatures=CRGameplay::ReadFeatures();
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    for(int K=0;K<=int(ECRVehicleKind::Muscle);++K)
    {
        auto* C=GetWorld()->SpawnActor<ACRVehicle>(FVector(-7500+(K%7)*800,-7200+(K/7)*1100,100),FRotator(0,90,0),P);
        if(C){C->Configure(ECRVehicleKind(K));C->ParkOnGround();}
    }
    UE_LOG(LogTemp,Display,TEXT("CR_DRIVING_LAB_READY cars=14"));
}
void ACRDrivingLabMode::Tick(float Delta)
{
    Super::Tick(Delta);const float Now=GetWorld()->GetTimeSeconds();
    LabQA(GetWorld());
    if(Now<NextService)return;NextService=Now+.5f;
    auto* S=GetGameState<ACRGameState>();S->Alive=0;
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(It->GetController()&&!It->bDead)++S->Alive;
    for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
    {
        const FVector P=It->GetActorLocation();
        const bool Damaged=It->Health<It->MaxHealth()||!It->Dents.IsEmpty()||It->PanelWear.ContainsByPredicate([](uint8 Wear){return Wear>0;});
        if(Damaged&&P.X>-1300&&P.X<500&&P.Y>-7900&&P.Y<-5800&&It->GetVelocity().Size2D()<100&&It->Health>0)
            It->RepairAtGarage();
    }
}
