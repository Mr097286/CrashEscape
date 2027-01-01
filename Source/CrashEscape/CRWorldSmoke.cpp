#include "CRGame.h"
#include "CRBowl.h"
#include "CRPickups.h"
#include "CRArenaFeatures.h"
#include "AIController.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Components/BoxComponent.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
void CRWorldShowcase(ACRController* Controller);
void CRFleetInteriorProof(ACRController* Controller);
void CRBridgeDriveProof(ACRController* Controller);
void CRToonFXQA(ACRController* Controller);
static void CRTrackRepairVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;const float Now=W->GetTimeSeconds();
    static int32 Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Ram;static TWeakObjectPtr<ACameraActor> View;
    auto Camera=[&](FVector Offset){const FVector Focus=Ram->GetActorLocation()+FVector(0,0,18);View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),false,false);};
    if(Stage==0&&Now>4)
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Ram=W->SpawnActor<ACRVehicle>(FVector(-3300,-900,95),FRotator::ZeroRotator,P);Ram->Configure(ECRVehicleKind::Ram);Ram->ParkOnGround();
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(49);PC->ConsoleCommand(TEXT("r.SetRes 1600x1000w"));
        if(D->Vehicle)D->ExitVehicle(false);D->SetActorLocation(Ram->GetActorLocation()+FVector(0,-280,20));check(D->Enter(Ram.Get()));Stage=1;At=Now;
        check(Ram->TrackLinks->GetStaticMesh()->GetBounds().BoxExtent.Y>Ram->TrackLinks->GetStaticMesh()->GetBounds().BoxExtent.X*2);
    }
    if(Stage==1){Ram->SetDriveInput(1,0);Camera(FVector(-610,-400,145));if(Now-At>.8f){Shot(TEXT("tracks-repaired-rear-moving.png"));At=Now;Stage=2;}}
    if(Stage==2){Ram->SetDriveInput(.6,.6);Camera(FVector(-570,430,125));if(Now-At>.7f){Shot(TEXT("tracks-repaired-inner-turn.png"));At=Now;Stage=3;}}
    if(Stage==3){Ram->SetDriveInput(-1,0);Camera(FVector(510,-560,190));if(Now-At>1.8f){Shot(TEXT("tracks-repaired-reverse.png"));At=Now;Stage=4;}}
    if(Stage==4){Ram->SetDriveInput(0,0);Camera(FVector(-610,-400,145));Ram->TrackLinks->SetHiddenInGame(true);if(Now-At>.7f){Shot(TEXT("tracks-repaired-backing-audit.png"));At=Now;Stage=5;}}
    if(Stage==5&&Now-At>.4f){check(Ram->TrackLinks->GetInstanceCount()==64);UE_LOG(LogTemp,Display,TEXT("CR_TRACK_REPAIR_VISUALS_OK forward reverse turn backing"));FPlatformMisc::RequestExitWithStatus(false,0);}
#endif
}
static void CRMotionVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int32 Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Ram,Wing;static TWeakObjectPtr<ACameraActor> View;
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),false,false);};
    auto Camera=[&](FVector Focus,FVector Offset){View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());};
    if(Stage==0&&Now>4)
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Ram=W->SpawnActor<ACRVehicle>(FVector(-1700,0,95),FRotator::ZeroRotator,P);Ram->Configure(ECRVehicleKind::Ram);Ram->ParkOnGround();
        Wing=W->SpawnActor<ACRVehicle>(FVector(-1700,1800,95),FRotator::ZeroRotator,P);Wing->Configure(ECRVehicleKind::Wing);Wing->ParkOnGround();
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(50);PC->SetViewTarget(View.Get());PC->ConsoleCommand(TEXT("r.SetRes 1600x1000w"));
        D->SetActorLocation(Ram->GetActorLocation()+FVector(0,-280,20));check(D->Enter(Ram.Get()));Stage=1;At=Now;
    }
    if(Stage==1)
    {
        Ram->SetDriveInput(1,0);Camera(Ram->GetActorLocation()+FVector(0,0,60),FVector(460,-950,270));
        if(Now-At>1){check(FMath::Abs(Ram->TrackPhase[0])>1);Shot(TEXT("tractor-tracks-moving-unreal.png"));Stage=2;At=Now;}
    }
    if(Stage==2)
    {
        Ram->SetDriveInput(1,0);Camera(Ram->GetActorLocation()+FVector(0,0,60),FVector(460,-950,270));
        if(Now-At>.14f){Shot(TEXT("tractor-tracks-next-frame-unreal.png"));Stage=3;At=Now;}
    }
    if(Stage==3&&Now-At>.3f)
    {
        D->ExitVehicle(false);D->SetActorLocation(Wing->GetActorLocation()+FVector(0,-280,40));check(D->Enter(Wing.Get()));Wing->SetActorLocation(FVector(-1700,1800,2200),false,nullptr,ETeleportType::TeleportPhysics);Wing->Collision->SetPhysicsLinearVelocity(FVector(1500,0,0));Stage=4;At=Now;
    }
    if(Stage==4&&Now-At>.1f){check(Wing->ToggleWings());Stage=5;At=Now;}
    if(Stage==5)
    {
        Camera(Wing->GetActorLocation()+FVector(0,0,30),FVector(620,-920,500));
        if(Now-At>.6f){check(Wing->WingBlend>.99f);Shot(TEXT("coupe-wings-flight-unreal.png"));Stage=6;At=Now;}
    }
    if(Stage==6&&Now-At>.5f)
    {
        ACRArenaStation* Bay=nullptr;for(TActorIterator<ACRArenaStation> It(W);It;++It)if(It->Kind==ECRArenaStationKind::Repair){Bay=*It;break;}check(Bay);Bay->ProjectGroundMarking();
        const FVector Focus=Bay->GetActorLocation();Camera(Focus,FVector(900,-900,650));Stage=7;At=Now;
    }
    if(Stage==7&&Now-At>1){Shot(TEXT("repair-conforms-ground-unreal.png"));Stage=8;At=Now;}
    if(Stage==8&&Now-At>.5f){Wing->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Wing->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);Wing->Collision->SetSimulatePhysics(false);Wing->SetActorLocationAndRotation(FVector(-1000,0,80),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);Wing->bWingsDeployed=false;Wing->ShieldUntil=Now+30;Camera(Wing->GetActorLocation()+FVector(0,0,65),FVector(700,-850,380));Stage=9;At=Now;}
    if(Stage==9)
    {
        Camera(Wing->GetActorLocation()+FVector(0,0,65),FVector(700,-850,380));
        if(Now-At>1){Shot(TEXT("shield-uniform-unreal.png"));Stage=10;At=Now;}
    }
    if(Stage==10&&Now-At>1){UE_LOG(LogTemp,Display,TEXT("CR_MOTION_VISUALS_OK tracks=64 wings=flight repair=projected shield=uniform"));FPlatformMisc::RequestExitWithStatus(false,0);}
#endif
}
static void CRAbilityVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();static int32 Stage=0;static float Start=0;static TWeakObjectPtr<ACRVehicle> Kart,Van;static TWeakObjectPtr<ACameraActor> View;
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),false,false);};
    if(Stage==0&&Now>4)
    {
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Kart=W->SpawnActor<ACRVehicle>(FVector(-1000,0,95),FRotator::ZeroRotator,P);Kart->Configure(ECRVehicleKind::Jumper);Kart->ParkOnGround();Kart->Collision->SetSimulatePhysics(false);Kart->ShieldUntil=Now+90;
        Van=W->SpawnActor<ACRVehicle>(FVector(-1000,1100,95),FRotator::ZeroRotator,P);Van->Configure(ECRVehicleKind::Rocket);Van->ParkOnGround();Van->Collision->SetSimulatePhysics(false);
        const FVector Focus=Kart->GetActorLocation()+FVector(0,0,70),Eye=Focus+FVector(700,-850,380);View=W->SpawnActor<ACameraActor>(Eye,(Focus-Eye).Rotation(),P);View->GetCameraComponent()->SetFieldOfView(53);PC->SetViewTarget(View.Get());Stage=1;Start=Now;
        PC->ConsoleCommand(TEXT("r.SetRes 1600x1000w"));
        PC->ConsoleCommand(TEXT("ShowFlag.HUD 0"));
    }
    if(Stage==1&&Now-Start>3)
    {
        check(Kart->ShieldBubble->GetStaticMesh()->GetFName()==TEXT("SM_ShieldHex"));Shot(TEXT("ability-shield-unreal.png"));Stage=2;Start=Now;
    }
    if(Stage==2&&Now-Start>.8f){const float HP=Kart->Health;Kart->Damage(50,Kart->GetActorLocation()+FVector(100,-180,65));check(Kart->Health==HP);Shot(TEXT("ability-shield-hit-unreal.png"));Stage=3;Start=Now;}
    if(Stage==3&&Now-Start>.8f)
    {
        Kart->ShieldUntil=0;Kart->UpdateFeedback(0);Shot(TEXT("jump-kart-restored-unreal.png"));Stage=4;Start=Now;
    }
    if(Stage==4&&Now-Start>.8f)
    {
        const FVector Focus=Van->GetActorLocation()+FVector(80,0,130),Eye=Focus+FVector(700,-950,390);View->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());Stage=5;Start=Now;
    }
    if(Stage==5&&Now-Start>2)
    {
        Shot(TEXT("ability-rocket-mounted-unreal.png"));auto* D=Cast<ACRDriver>(PC->GetPawn());check(D);if(D->Vehicle)D->ExitVehicle(false);D->SetActorLocation(Van->GetActorLocation()+FVector(0,-250,160));check(D->Enter(Van.Get()));D->HeldAbility=ECRPickupKind::Rocket;D->UseAbility(Van->GetActorLocation()+FVector(5000,0,183));
        for(TActorIterator<ACRRocket> It(W);It;++It){check(It->Visual->GetStaticMesh()->GetFName()==TEXT("SM_Rocket"));It->CustomTimeDilation=.035;}
        Stage=6;Start=Now;
    }
    if(Stage==6&&Now-Start>2.4f){Shot(TEXT("ability-rocket-launch-unreal.png"));Stage=7;Start=Now;}
    if(Stage==7&&Now-Start>.3f)
    {
        for(TActorIterator<ACRRocket> It(W);It;++It){It->SetActorLocation(Van->GetActorLocation()+FVector(650,0,70));It->Hit(nullptr,nullptr,nullptr,FVector::ZeroVector,FHitResult());break;}Stage=8;Start=Now;
    }
    if(Stage==8&&Now-Start>.04f){Shot(TEXT("ability-rocket-impact-unreal.png"));Stage=9;Start=Now;}
    if(Stage==9&&Now-Start>1){UE_LOG(LogTemp,Display,TEXT("CR_ABILITY_VISUALS_OK real hex mesh, absorbed hit, restored kart, roof launch and impact"));FPlatformMisc::RequestExitWithStatus(false,0);}
#endif
}
void CRWorldSmoke(ACRController* PC,float Delta)
{
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRBridgeDriveProof"))){CRBridgeDriveProof(PC);return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFleetInteriorProof"))||FParse::Param(FCommandLine::Get(),TEXT("CRFleetAllWheelOffProof"))){CRFleetInteriorProof(PC);return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("CRToonFXQA"))){CRToonFXQA(PC);return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("CRWorldShowcase"))){CRWorldShowcase(PC);return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("CRTrackRepairVisuals"))){CRTrackRepairVisuals(PC);return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("CRMotionVisuals"))){CRMotionVisuals(PC);return;}
    if(FParse::Param(FCommandLine::Get(),TEXT("CRAbilityVisuals"))){CRAbilityVisuals(PC);return;}
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRWorldQA")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();static int32 Stage=0;static float Start=0;static TWeakObjectPtr<ACRDriver> Bot;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRArenaStation> Bay;static int32 Outer=0,Total=0;static TWeakObjectPtr<ACameraActor> View;
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_WORLD_QA_FAILED %s bot=%s speed=%.0f hp=%.1f"),Why,Bot.IsValid()?*Bot->GetActorLocation().ToString():TEXT("none"),Car.IsValid()?Car->GetVelocity().Size2D():0,Car.IsValid()?Car->Health:0);FPlatformMisc::RequestExitWithStatus(false,1);};
    if(Stage==0&&Now>5)
    {
        for(TActorIterator<ACRPowerup> It(W);It;++It){++Total;Outer+=ACRBowl::BoundaryDistance(It->GetActorLocation())>0;}
        UE_LOG(LogTemp,Display,TEXT("CR_WORLD_ORBS total=%d outside=%d"),Total,Outer);if(Total<30||Outer<8){Fail(TEXT("pickup distribution"));return;}
        bool Found[3]={false,false,false};for(TActorIterator<ACRVehicle> It(W);It;++It){if(It->Kind==ECRVehicleKind::Nitro)Found[0]=It->HasMechanicalModel();if(It->Kind==ECRVehicleKind::Ram)Found[1]=It->HasImportedVehicleModel();if(It->Kind==ECRVehicleKind::Wing)Found[2]=It->HasMechanicalModel();}
        if(!Found[0]||!Found[1]||!Found[2]){Fail(TEXT("new fleet models"));return;}
        for(TActorIterator<ACRArenaStation> It(W);It;++It)if(It->Kind==ECRArenaStationKind::Repair&&It->GetActorLocation().X>0)Bay=*It;
        if(!Bay.IsValid()){Fail(TEXT("repair bay absent"));return;}
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        FVector V(5500,650,0);V.Z=ACRBowl::HeightAt(V)+95;
        Car=W->SpawnActor<ACRVehicle>(V,FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Nitro);Car->ParkOnGround();
        Bot=W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,-220,35),FRotator::ZeroRotator,P);W->SpawnActor<AAIController>()->Possess(Bot.Get());if(!Bot->Enter(Car.Get())){Fail(TEXT("test staging entry obstructed"));return;}Car->Health=Car->MaxHealth()*.45f;Bot->bBot=true;Start=Now;Stage=1;
    }
    if(Stage==1)
    {
        if(!Car.IsValid()||!Bot.IsValid()){Fail(TEXT("test car or driver destroyed"));return;}
        static float NextReport=0;if(Now>NextReport){NextReport=Now+5;UE_LOG(LogTemp,Display,TEXT("CR_WORLD_BOT time=%.1f pos=%s speed=%.0f hp=%.1f bay=%.2f"),Now-Start,*Car->GetActorLocation().ToString(),Car->GetVelocity().Size2D(),Car->Health,Bay->Progress);}
        if(Car->Health>Car->MaxHealth()*.95f){UE_LOG(LogTemp,Display,TEXT("CR_WORLD_REPAIR_OK seconds=%.1f pos=%s"),Now-Start,*Car->GetActorLocation().ToString());Stage=2;Start=Now;}
        else if(Now-Start>150){Fail(TEXT("bot failed to navigate out through gate and repair"));return;}
    }
    if(Stage==2&&Now-Start>2)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_WORLD_QA_OK randomized pickups, new fleet, autonomous outside repair"));
        if(!FParse::Param(FCommandLine::Get(),TEXT("CRWorldVisual"))){FPlatformMisc::RequestExitWithStatus(false,0);return;}
        Bot->bBot=false;Car->SetDriveInput(0,0);
        auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D){Fail(TEXT("visual QA player missing"));return;}
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        int32 I=0;for(auto Kind:{ECRVehicleKind::Jumper,ECRVehicleKind::Rocket,ECRVehicleKind::Nitro,ECRVehicleKind::Ram,ECRVehicleKind::Wing})
        {
            auto* C=W->SpawnActor<ACRVehicle>(FVector(-1000,(I-2)*800,120),FRotator::ZeroRotator,P);C->Configure(Kind);C->ParkOnGround();
            if(I==0){D->SetActorLocation(C->GetActorLocation()+FVector(0,-300,40));D->Enter(C);}
            if(I==1)C->ShieldUntil=Now+30;
            ++I;
        }
        const FVector Focus=D->Vehicle->GetActorLocation()+FVector(0,0,100);const FVector Eye=Focus+FVector(700,-900,320);View=W->SpawnActor<ACameraActor>(Eye,(Focus-Eye).Rotation(),P);PC->SetViewTarget(View.Get());Start=Now;Stage=3;
    }
    if(Stage==3&&Now-Start>3){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews/world-kart-panels.png")),true,false);Stage=4;Start=Now;}
    if(Stage==4&&Now-Start>1){const FVector Eye(1700,-3200,1700),Focus(-1000,0,160);View->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());Stage=5;Start=Now;}
    if(Stage==5&&Now-Start>3){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews/world-fleet-shield.png")),true,false);Stage=6;Start=Now;}
    if(Stage==6&&Now-Start>1)FPlatformMisc::RequestExitWithStatus(false,0);
#endif
}
