#include "CREMPWave.h"
#include "CRGame.h"
#include "CRPickups.h"
#include "CRGroundDamage.h"
#include "CRChaosAbilities.h"
#include "CRRocketScar.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "UnrealClient.h"
#include "ProceduralMeshComponent.h"
#include "HAL/FileManager.h"

void CREMPQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CREMPQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0,Frame=0;static float At=0,Born=0;static FVector Ground,CraterP,MineP;static float MineZ=0;
    static TWeakObjectPtr<ACRVehicle> C,Enemy,Wreck;static TWeakObjectPtr<ACRMine> Mine;static TWeakObjectPtr<ACameraActor> Camera;
    const float Now=W->GetTimeSeconds();
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_EMP_QA_FAILED stage=%d %s"),Stage,Why);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Focus=[&](FVector P,FVector Offset){if(!Camera.IsValid())Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(58);Camera->SetActorLocationAndRotation(P+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera.Get());};
    auto Shot=[&](const FString& Name){
        for(TActorIterator<ACREMPWave> It(W);It;++It){auto* M=It->Energy.Get();auto* Section=M->GetProcMeshSection(0);
            UE_LOG(LogTemp,Display,TEXT("CR_EMP_VISUAL age=%.3f at=%s bounds=%s hidden=%d visible=%d mat=%s vertices=%d alpha=%d"),It->Age(),*It->GetActorLocation().ToString(),*M->Bounds.ToString(),It->IsHidden(),M->IsVisible(),*GetNameSafe(M->GetMaterial(0)),Section?Section->ProcVertexBuffer.Num():0,Section?Section->ProcVertexBuffer[0].Color.A:0);}
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/ImpulsePhysics-2026-10-13"),Name),false,false);};
    auto Trace=[&](FVector P){FHitResult H;W->LineTraceSingleByObjectType(H,P+FVector(0,0,250),P-FVector(0,0,350),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());return H;};
    auto Car=[&](FVector P,ECRVehicleKind K){auto* V=W->SpawnActor<ACRVehicle>(P+FVector(0,0,150),FRotator::ZeroRotator);V->Configure(K);V->ParkOnGround();return V;};
    if(Stage==0&&Now>5)
    {
        FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./60);GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=60;
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        auto* S=W->GetGameState<ACRGameState>();S->StartTime=Now;S->EndTime=Now+300;
        if(D->Vehicle)D->ExitVehicle(false);Ground=Trace(FVector(-3800,1800,0)).ImpactPoint;
        C=Car(Ground,ECRVehicleKind::Trap);Enemy=Car(Ground+FVector(750,100,0),ECRVehicleKind::Jumper);
        D->SetActorLocation(C->GetActorLocation()+FVector(0,-260,0));D->Enter(C.Get());
        if(D->Vehicle!=C){Fail(TEXT("enter source car"));return;}
        D->HeldAbility=ECRPickupKind::EMP;D->AbilityReady=0;Focus(Ground+FVector(180,0,100),FVector(-1500,-1750,1200));Stage=1;At=Now;IFileManager::Get().MakeDirectory(*FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/ImpulsePhysics-2026-10-13/emp-video")),true);
    }
    if(Stage==1&&Now-At>2)
    {
        D->UseAbilitySlot(0,FVector::ZeroVector);if(D->HeldAbility!=ECRPickupKind::None){Fail(TEXT("ability was not used"));return;}
        Born=Now;Stage=2;
    }
    if(Stage>=2&&Stage<=5)
    {
        const float Age=Now-Born;
        if(Stage==2&&Age>=.065f){Shot(TEXT("emp-01-emerge.png"));Stage=3;}
        else if(Stage==3&&Age>=.15f){Shot(TEXT("emp-02-expand.png"));Stage=4;}
        else if(Stage==4&&Age>=.255f){Shot(TEXT("emp-03-contact.png"));Stage=5;}
        else if(Stage==5&&Age>=.80f)
        {
            if(!Enemy->IsEngineDisabled()||C->IsEngineDisabled()){Fail(TEXT("wave does not disable target selectively"));return;}
            Shot(TEXT("emp-04-dissipate.png"));Stage=6;At=Now;
        }
    }
    if(Stage==6&&Now-Born>3.0f)
    {
        if(Enemy->IsEngineDisabled()){Fail(TEXT("engine never recovered"));return;}
        CraterP=Trace(Ground+FVector(2400,0,0)).ImpactPoint;Wreck=Car(CraterP,ECRVehicleKind::Armored);Stage=7;At=Now;
    }
    if(Stage==7&&Now-At>.5f){Wreck->Damage(100000);Focus(CraterP,FVector(800,-1000,850));Stage=8;At=Now;}
    if(Stage==8&&Now-At>5.5f)
    {
        const auto H=Trace(CraterP);const float Depth=CraterP.Z-H.ImpactPoint.Z;
        if(!H.bBlockingHit||Depth<30){Fail(TEXT("vehicle crater has no physical depth"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_EMP_QA_VEHICLE_CRATER depth=%.1f"),Depth);Shot(TEXT("vehicle-large-crater.png"));Stage=9;At=Now;
    }
    if(Stage==9&&Now-At>.3f)
    {
        MineP=Trace(Ground+FVector(0,2000,0)).ImpactPoint;MineZ=MineP.Z;
        Mine=W->SpawnActor<ACRMine>(MineP+FVector(0,0,3),FRotator::ZeroRotator);Car(MineP+FVector(80,0,0),ECRVehicleKind::Rocket);
        Focus(MineP,FVector(680,-850,650));Stage=10;At=Now;
    }
    if(Stage==10&&Now-At>6)
    {
        const auto H=Trace(MineP);const float Depth=MineZ-H.ImpactPoint.Z;
        if(Mine.IsValid()&&!Mine->IsActorBeingDestroyed()){Fail(TEXT("mine never exploded"));return;}
        if(!H.bBlockingHit||Depth<18||Depth>38){Fail(TEXT("small mine crater missing"));return;}
        Shot(TEXT("mine-small-crater.png"));UE_LOG(LogTemp,Display,TEXT("CR_EMP_QA_OK shutdown=2s propagation=.7s fade=1.2s mine_depth=%.1f"),Depth);Stage=11;At=Now;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("CREMPVideoQA"))&&Stage>=2&&Stage<=6)
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/ImpulsePhysics-2026-10-13/emp-video"),FString::Printf(TEXT("frame-%04d.png"),Frame++)),false,false);
    if(Stage==11&&Now-At>.3f)
    {
        CraterP=Trace(Ground+FVector(0,-1500,0)).ImpactPoint;MineZ=CraterP.Z;
        auto* R=W->SpawnActor<ACRRocket>(CraterP+FVector(0,0,600),FRotator(-90,0,0));R->Movement->Velocity=FVector(0,0,-4200);
        Focus(CraterP,FVector(500,-650,520));Stage=12;At=Now;
    }
    if(Stage==12&&Now-At>4)
    {
        const auto H=Trace(CraterP);if(!H.bBlockingHit||MineZ-H.ImpactPoint.Z<25){Fail(TEXT("rocket crater missing physical depth"));return;}
        Shot(TEXT("rocket-crater.png"));Stage=13;At=Now;
    }
    if(Stage==13&&Now-At>.3f)
    {
        Wreck=Car(CraterP+FVector(-500,0,0),ECRVehicleKind::Muscle);Wreck->bCoasting=true;Wreck->Collision->SetPhysicsLinearVelocity(FVector(750,0,0));
        Focus(CraterP,FVector(480,-640,360));Stage=14;At=Now;
    }
    if(Stage==14&&Now-At>.55f){Shot(TEXT("wheels-over-crater.png"));Stage=15;At=Now;}
    if(Stage==15&&Now-At>.3f)
    {
        const FVector P=Trace(Ground+FVector(-1400,0,0)).ImpactPoint;
        auto* Portal=W->SpawnActor<ACRRoadTrap>(P+FVector(0,0,3),FRotator::ZeroRotator);Portal->BornAt=Now;
        Car(P+FVector(620,0,0),ECRVehicleKind::Trap);Focus(P+FVector(200,0,50),FVector(900,-1100,950));Stage=16;At=Now;
    }
    if(Stage==16&&Now-At>1){Shot(TEXT("portal-expanded.png"));Stage=17;At=Now;}
    if(Stage==17&&Now-At>.3f){UE_LOG(LogTemp,Display,TEXT("CR_WAVE_REFINEMENT_QA_OK"));Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Stage!=99&&Now>45)Fail(TEXT("timeout"));
#endif
}

void CREMPNetQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CREMPNetQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Own,Target;
    static bool SeenWave=false,SeenDisabled=false,SeenRecovered=false,SeenCrater=false;
    const float Now=W->GetTimeSeconds();
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_EMP_NET_FAILED %s"),Why);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);};
    if(PC->HasAuthority())
    {
        if(Stage==0&&Now>8)
        {
            auto* S=W->GetGameState<ACRGameState>();S->StartTime=Now;S->EndTime=Now+200;
            if(D->Vehicle)D->ExitVehicle(false);
            Own=W->SpawnActor<ACRVehicle>(FVector(-3800,1800,150),FRotator::ZeroRotator);Own->Configure(ECRVehicleKind::Trap);Own->ParkOnGround();Own->bAlwaysRelevant=true;
            Target=W->SpawnActor<ACRVehicle>(FVector(-3050,1800,150),FRotator::ZeroRotator);Target->Configure(ECRVehicleKind::Jumper);Target->ParkOnGround();Target->bAlwaysRelevant=true;
            D->SetActorLocation(Own->GetActorLocation()+FVector(0,-260,0));D->Enter(Own.Get());
            if(D->Vehicle!=Own){Fail(TEXT("source enter"));return;}Stage=1;At=Now;
        }
        if(Stage==1&&Now-At>3)
        {
            D->HeldAbility=ECRPickupKind::EMP;D->AbilityReady=0;D->UseAbilitySlot(0,FVector::ZeroVector);Stage=2;At=Now;
        }
        if(Stage==2&&Now-At>.85f)
        {
            if(!Target->IsEngineDisabled()||Own->IsEngineDisabled()){Fail(TEXT("server shutdown"));return;}Stage=3;
        }
        if(Stage==3&&Now-At>3)
        {
            if(Target->IsEngineDisabled()){Fail(TEXT("server recovery"));return;}
            auto* C=W->SpawnActor<ACRVehicle>(FVector(-1400,1800,180),FRotator::ZeroRotator);C->Configure(ECRVehicleKind::Armored);C->ParkOnGround();C->Damage(100000);Stage=4;At=Now;
        }
        if(Stage==4&&Now-At>6){UE_LOG(LogTemp,Display,TEXT("CR_EMP_NET_SERVER_OK"));Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);}
    }
    else
    {
        for(TActorIterator<ACREMPWave> It(W);It;++It)
        {
            if(It->Source)Own=It->Source;
            if(It->Age()<ACREMPWave::Duration&&It->Energy->IsVisible()&&It->Energy->GetNumSections()>0)SeenWave=true;
        }
        for(TActorIterator<ACRVehicle> It(W);It;++It)if(It->IsEngineDisabled()){SeenDisabled=true;Target=*It;}
        if(Own.IsValid()&&Own->IsEngineDisabled()){Fail(TEXT("source disabled on client"));return;}
        SeenRecovered|=SeenDisabled&&Target.IsValid()&&!Target->IsEngineDisabled();
        for(TActorIterator<ACRGroundDamage> It(W);It;++It)for(const auto& Dent:It->Dents)if(Dent.Radius>330)
        {
            FHitResult H;W->LineTraceSingleByObjectType(H,Dent.Point+FVector(0,0,80),Dent.Point-FVector(0,0,100),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());
            SeenCrater|=H.bBlockingHit&&Dent.Point.Z-H.ImpactPoint.Z>30;
        }
        if(Stage!=99&&SeenWave&&SeenDisabled&&SeenRecovered&&SeenCrater){UE_LOG(LogTemp,Display,TEXT("CR_EMP_NET_CLIENT_OK wave=1 shutdown=1 recovery=1 physical_crater=1"));Stage=99;}
    }
    if(Stage!=99&&Now>55)Fail(TEXT("timeout or missing replicated effect/state/crater"));
#endif
}
