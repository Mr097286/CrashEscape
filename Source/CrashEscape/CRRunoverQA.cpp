#include "CRRunoverFX.h"
#include "CRGame.h"
#include "CRBowl.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void CRRunoverVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    extern void CRPhysicsAudioQA(ACRController*);CRPhysicsAudioQA(PC);
    extern void CRRunoverGallery(ACRController*);CRRunoverGallery(PC);
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRRunoverQA")))return;
    static int Stage=0;static float At=0;static TWeakObjectPtr<ACameraActor> Camera;
    static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRDriver> Victim;static TWeakObjectPtr<ACRRunoverFX> Event;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();
    auto Shot=[&](const TCHAR* Name,bool UI=false){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),UI,false);};
    auto View=[&](FVector P,FVector Offset){Camera->SetActorLocationAndRotation(P+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());};
    if(Stage==0&&Now>6)
    {
        if(auto* GM=W->GetAuthGameMode())GM->SetActorTickEnabled(false);
        if(auto* S=W->GetGameState<ACRGameState>()){S->bOver=S->bLobby=S->bWaitingForHost=false;S->EndTime=Now+1000;}
        for(TActorIterator<ACRDriver> It(W);It;++It){It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);}
        Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(55);
        for(int I=0;I<16;++I)
        {
            FVector P(-1000+(I%4)*480,-2100+(I/4)*530,0);P.Z=ACRBowl::HeightAt(P)+5;
            ACRRunoverFX::Spawn(W,P,FVector(1000,0,0),nullptr,nullptr,I);
        }
        View(FVector(-250,-1250,0),FVector(1550,-1500,2300));At=Now;Stage=1;
    }
    if(Stage==1&&Now-At>1){Shot(TEXT("runover-16-ground-variants.png"));At=Now;Stage=2;}
    if(Stage==2&&Now-At>.3f)
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(FVector(-200,650,90),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        Victim=W->SpawnActor<ACRDriver>(FVector(260,650,100),FRotator(0,180,0),P);PC->Possess(Victim.Get());Victim->ColorIndex=9;Victim->Refresh();Victim->SetActorTickEnabled(false);
        View(FVector(390,650,90),FVector(940,-1150,630));At=Now;Stage=3;
    }
    if(Stage==3&&Now-At>.7f){Shot(TEXT("runover-character-before.png"));At=Now;Stage=30;}
    if(Stage==30&&Now-At>.3f)
    {
        Car->bCoasting=true;Car->Collision->SetPhysicsLinearVelocity(FVector(1100,0,0));
        // The live chassis sweep performs the collision; no direct test-only kill here.
        At=Now;Stage=4;
    }
    if(Stage==4&&Victim.IsValid()&&Victim->bDead)
    {
        for(TActorIterator<ACRRunoverFX> It(W);It;++It)if(It->Victim==Victim.Get())Event=*It;
        At=Now;Stage=5;
    }
    if(Stage==5&&Now-At>.20f){check(Event.IsValid()&&Event->EchoVisible());Shot(TEXT("runover-character-impact.png"),true);At=Now;Stage=6;}
    if(Stage==6&&Now-At>.49f){check(Event->EchoVisible());Shot(TEXT("runover-character-fading.png"),true);At=Now;Stage=60;}
    if(Stage==60&&Now-At>.21f)
    {
        check(!Event->EchoVisible()&&!Victim->GetMesh()->IsVisible());check(Event->Stamps.Num()>0);
        Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->bCoasting=false;Shot(TEXT("runover-character-gone-trail-remains.png"),true);At=Now;Stage=7;
    }
    if(Stage==7&&Now-At>1)
    {
        Victim->DamageNoticeUntil=Now+10; // Keep the QA camera while inspecting ground effects.
        FVector P(200,-750,0);P.Z=ACRBowl::HeightAt(P);
        Car->SetActorLocation(P+FVector(0,0,90),false,nullptr,ETeleportType::TeleportPhysics);Car->ParkOnGround();
        // Controlled wheel travel demonstrates the tread variants independently of the shuffled live impact.
        auto* Tracks=ACRRunoverFX::Spawn(W,P,FVector(900,0,0),Car.Get(),nullptr,2);
        for(int I=0;I<12;++I){Car->SetActorLocation(Car->GetActorLocation()+FVector(32,0,0),false,nullptr,ETeleportType::TeleportPhysics);Tracks->SampleTyres();}
        check(Tracks->Stamps.Num()>1);Car->SetActorHiddenInGame(true);
        View(P+FVector(170,0,0),FVector(450,-570,1000));At=Now;Stage=8;
    }
    if(Stage==8){PC->SetViewTarget(Camera.Get());if(Now-At>.7f){Shot(TEXT("runover-tyre-transfer.png"));At=Now;Stage=9;}}
    if(Stage==9&&Now-At>.5f){UE_LOG(LogTemp,Display,TEXT("CR_RUNOVER_VISUAL_OK character disappeared; ground marks remain; tyre transfer; all16styles"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=10;}
    if(Now>35){UE_LOG(LogTemp,Error,TEXT("CR_RUNOVER_VISUAL_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
