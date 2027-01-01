#include "CRGame.h"
#include "CRStuntRamp.h"
#include "CRPickups.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "AIController.h"
#include "Camera/CameraActor.h"

void CRStuntSmoke(ACRController* PC,float Delta)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRStuntQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;const float Now=W->GetTimeSeconds();
    static int32 Stage=0,Kind=0;static float At=0,Apex=0,Flight=0;static bool Flew=false,Shot=false;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRStuntRamp> Ramp;
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_STUNT_QA_FAILED kind=%d stage=%d %s pos=%s velocity=%s contacts=%d apex=%.0f flight=%.2f"),Kind,Stage,Why,Car.IsValid()?*Car->GetActorLocation().ToString():TEXT("none"),Car.IsValid()?*Car->GetVelocity().ToString():TEXT("none"),Car.IsValid()?Car->GroundedWheels:0,Apex,Flight);FPlatformMisc::RequestExitWithStatus(false,1);};
    if(Stage==0&&Now>3)
    {
        int32 Pickups=0;for(TActorIterator<ACRPowerup> It(W);It;++It)++Pickups;
        if(Pickups<7){Fail(TEXT("too few automatic pickups on the actual map"));return;}
        for(TActorIterator<ACRStuntRamp> It(W);It;++It)if(!It->bLanding&&It->Height>700)Ramp=*It;
        if(!Ramp.IsValid()){Fail(TEXT("high ramp missing from saved map"));return;}
        Stage=1;
    }
    if(Stage==1)
    {
        const FVector Start=Ramp->GetActorLocation()-Ramp->GetActorForwardVector()*650+FVector(0,0,95);
        D->SetActorLocation(Start+FVector(0,300,10));
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(Start,Ramp->GetActorRotation(),P);Car->Configure(ECRVehicleKind(Kind));Car->ParkOnGround();
        if(!D->Enter(Car.Get())){Fail(TEXT("cannot enter test vehicle"));return;}
        Apex=Flight=0;Flew=false;At=Now;Stage=2;
    }
    if(Stage==2&&Car.IsValid())
    {
        Car->SetDriveInput(1,0);const FVector Local=Ramp->GetActorTransform().InverseTransformPosition(Car->GetActorLocation());Apex=FMath::Max(Apex,float(Local.Z));
        static float NextLog=0;if(Now>NextLog){NextLog=Now+1;UE_LOG(LogTemp,Display,TEXT("CR_STUNT_TRACE time=%.1f kind=%d pos=%s yaw=%.1f roll=%.1f speed=%.0f wheels=%d hp=%.1f throttle=%.1f"),Now-At,Kind,*Car->GetActorLocation().ToString(),Car->GetActorRotation().Yaw,Car->GetActorRotation().Roll,Car->GetVelocity().Size(),Car->GroundedWheels,Car->Health,Car->ThrottleInput);}
        if(Car->GroundedWheels==0&&Local.X>Ramp->Length-300){Flew=true;Flight+=Delta;if(Kind==3&&!Shot&&Flight>.35f){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews/stunt-in-game.png")),true,false);Shot=true;}}
        if(Flew&&Car->GroundedWheels>0&&Local.X>Ramp->Length+300&&Now-At>5)
        {
            UE_LOG(LogTemp,Display,TEXT("CR_STUNT_MAP_PASS kind=%d apex=%.0f flight=%.2f health=%.1f/%0.1f impacts=%d pos=%s"),Kind,Apex,Flight,Car->Health,Car->MaxHealth(),Car->ImpactCount,*Car->GetActorLocation().ToString());
            if(Apex<Ramp->Height+60||Flight<.7f||Car->Health<Car->MaxHealth()*.8f||Car->GetActorUpVector().Z<.65f){Fail(TEXT("incomplete jump or unhealthy landing"));return;}
            D->ExitVehicle(false);if(D->Vehicle){Fail(TEXT("cannot exit after landing"));return;}Car->Destroy();Car.Reset();++Kind;Stage=Kind<8?1:3;At=Now;
        }
        if(Now-At>13){Fail(TEXT("ramp blocked or landing failed"));return;}
    }
    static TArray<TWeakObjectPtr<ACRDriver>> Finalists;
    if(Stage==3)
    {
        for(TActorIterator<ACRMonkey> It(W);It;++It)It->Destroy();
        for(int32 i=0;i<4;++i){auto* Person=W->SpawnActor<ACRDriver>(FVector(i*200,0,150),FRotator::ZeroRotator);W->SpawnActor<AAIController>()->Possess(Person);Finalists.Add(Person);}
        Stage=4;At=Now;
    }
    if(Stage==4&&Now-At>1)
    {
        if(W->GetGameState<ACRGameState>()->Alive!=5){Fail(TEXT("finale setup count"));return;}
        for(int32 i=0;i<2;++i){Finalists[i]->bDead=true;Finalists[i]->Refresh();}
        Stage=5;At=Now;
    }
    if(Stage==5&&Now-At>1)
    {
        if(W->GetGameState<ACRGameState>()->FinalThreeAt<=0||W->GetGameState<ACRGameState>()->Alive!=3){Fail(TEXT("final three event did not trigger"));return;}
        D->PickupNotice=TEXT("Получено: Щит · Q — использовать");D->PickupNoticeUntil=Now+2;
        for(TActorIterator<ACRPowerup> It(W);It;++It){It->SetActorLocation(D->GetActorLocation()+FVector(300,(int32(It->Kind)-4)*130,40));It->ReadyAt=0;}
        auto* Camera=W->SpawnActor<ACameraActor>();const FVector Eye=D->GetActorLocation()+FVector(-950,0,360),Target=D->GetActorLocation()+FVector(300,0,40);
        Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());PC->SetViewTarget(Camera);
        Stage=6;At=Now;
    }
    if(Stage==6&&Now-At>1){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews/pickup-icons-in-game.png")),true,false);Stage=7;At=Now;}
    if(Stage==7&&Now-At>3){UE_LOG(LogTemp,Display,TEXT("CR_STUNT_QA_OK all 8 saved-map jumps, landings, final-three transition"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>150){Fail(TEXT("timeout"));}
#endif
}
