#include "CRGame.h"
#include "CRPanelDebris.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
void CRPanelDamageVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    extern void CRTrackWreckQA(ACRController*);CRTrackWreckQA(PC);
    extern void CRPhysicsFilmQA(ACRController*);CRPhysicsFilmQA(PC);
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRPanelDamageVisuals")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());auto* S=W->GetGameState<ACRGameState>();if(!D||!S)return;
    const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACameraActor> View;
    auto Hit=[&](FVector Local,float Amount=22.f){Car->Damage(Amount,Car->GetActorTransform().TransformPosition(Local));};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),true,false);UE_LOG(LogTemp,Display,TEXT("CR_PANEL_SHOT %s"),Name);};
    if(Stage==0&&Now>9)
    {
        S->EndTime=Now+1000;if(D->Vehicle)D->ExitVehicle(false);
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(FVector(-2100,-700,110),FRotator(0,165,0),P);Car->Configure(ECRVehicleKind::Jumper);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-300,70));check(D->Enter(Car.Get()));
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(48);PC->SetViewTarget(View.Get());Stage=1;At=Now;
    }
    if(!Car.IsValid())return;
    // Keep the camera on the struck front-left corner for directly comparable before/after views.
    const FVector Aim=Car->GetActorLocation()+FVector(0,0,80),Offset=Car->GetActorQuat().RotateVector(FVector(820,900,450));View->SetActorLocationAndRotation(Aim+Offset,(-Offset).Rotation());
    if(Stage==1&&Now-At>.7f){Shot(TEXT("panels-01-intact.png"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.5f){Hit(FVector(200,0,44));Stage=3;At=Now;}
    if(Stage==3&&Now-At>.4f){Shot(TEXT("panels-02-bent-bumper.png"));Stage=4;At=Now;}
    if(Stage==4&&Now-At>.5f){Hit(FVector(200,0,44));Hit(FVector(127,0,110));Hit(FVector(127,0,110));Stage=5;At=Now;}
    if(Stage==5&&Now-At>.5f){Shot(TEXT("panels-03-loose-hood-bumper.png"));Stage=6;At=Now;}
    if(Stage==6&&Now-At>.5f){Hit(FVector(200,0,44));Hit(FVector(127,0,110));Stage=7;At=Now;}
    if(Stage==7&&Now-At>.45f){Shot(TEXT("panels-04-detached.png"));Stage=8;At=Now;}
    if(Stage==8&&Now-At>.5f){Car->RepairAtGarage();Hit(FVector(123,110,75));Hit(FVector(123,110,75));Stage=9;At=Now;}
    if(Stage==9&&Now-At>.5f){Shot(TEXT("panels-05-fender-rub.png"));Stage=10;At=Now;}
    if(Stage==10&&Now-At>.5f){Car->RepairAtGarage();Hit(FVector(120,120,0),30);Hit(FVector(120,120,0),30);Stage=11;At=Now;}
    if(Stage==11&&Now-At>.5f){Shot(TEXT("panels-06-suspension.png"));Stage=12;At=Now;}
    if(Stage==12&&Now-At>.5f){Car->RepairAtGarage();Stage=13;At=Now;}
    if(Stage==13&&Now-At>.5f){Shot(TEXT("panels-07-repaired.png"));Stage=14;At=Now;}
    if(Stage==14&&Now-At>.5f){UE_LOG(LogTemp,Display,TEXT("CR_PANEL_VISUALS_OK"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=15;}
    if(Now>45){UE_LOG(LogTemp,Error,TEXT("CR_PANEL_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
