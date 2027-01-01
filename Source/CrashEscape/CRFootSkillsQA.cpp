#include "CRGame.h"
#include "CRPickups.h"
#include "CRGroundDamage.h"
#include "CRBombShard.h"
#include "CRMovement.h"
#include "Components/BoxComponent.h"
#include "Camera/CameraActor.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"

void CRFootSkillsQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRFootSkillsQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0;static float At=0,BaseZ=0;static FVector BlastPoint;
    static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACameraActor> Camera;
    const float Now=W->GetTimeSeconds();
    auto Key=[&](FKey K){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Pressed,1));PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Released,0));};
    auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_FOOT_SKILLS_QA_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/FootSkillsMines-2026-10-13"),Name),true,false);};
    auto Focus=[&](FVector P,FVector Offset){if(!Camera.IsValid())Camera=W->SpawnActor<ACameraActor>();const FVector Eye=P+Offset;Camera->SetActorLocationAndRotation(Eye,(P-Eye).Rotation());PC->SetViewTarget(Camera.Get());};
    auto Depth=[&](FVector P){FHitResult H;W->LineTraceSingleByObjectType(H,P+FVector(0,0,70),P-FVector(0,0,90),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());return H.bBlockingHit?P.Z-H.ImpactPoint.Z:-1.f;};
    if(Stage==0&&Now>6)
    {
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorTickEnabled(false);
        if(auto* S=W->GetGameState<ACRGameState>()){S->EndTime=Now+500;S->StartTime=Now;}
        if(D->Vehicle)D->ExitVehicle(false);D->SetActorLocation(FVector(-2500,1200,150));D->GetCharacterMovement()->StopMovementImmediately();Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>1){Shot(TEXT("01-foot-slots.png"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.5f){BaseZ=D->GetActorLocation().Z;Key(EKeys::LeftAlt);Stage=3;At=Now;}
    if(Stage==3&&Now-At>.16f)
    {
        if(D->GetActorLocation().Z<BaseZ+25){Fail(TEXT("Alt hop vertical motion"));return;}
        Shot(TEXT("02-hop.png"));Stage=4;At=Now;
    }
    if(Stage==4&&Now-At>1.4f)
    {
        D->GetCharacterMovement()->StopMovementImmediately();Car=W->SpawnActor<ACRVehicle>(D->GetActorLocation()+FVector(330,0,0),FRotator::ZeroRotator);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        Focus(D->GetActorLocation()+FVector(150,0,-20),FVector(-600,-700,440));Stage=5;At=Now;
    }
    if(Stage==5&&Now-At>.7f){Key(EKeys::F);Stage=6;At=Now;}
    if(Stage==6&&Now-At>.1f)
    {
        if(D->FootWaveReadyAt<Now+6||Car->GetVelocity().X<25){Fail(TEXT("F wave input and displacement"));return;}
        Shot(TEXT("03-wave.png"));Stage=7;At=Now;
    }
    if(Stage==7&&Now-At>1)
    {
        Car->SetActorLocation(FVector(-1000,1700,150),false,nullptr,ETeleportType::TeleportPhysics);Car->ParkOnGround();Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
        BlastPoint=Car->GetActorLocation()-FVector(0,0,Car->WheelBottom());D->SetActorLocation(FVector(-2600,3000,150));
        Focus(BlastPoint+FVector(0,0,30),FVector(680,-750,460));Stage=8;At=Now;
    }
    if(Stage==8&&Now-At>1){Car->Damage(10000);Stage=9;At=Now;}
    if(Stage==9&&Now-At>.32f){Shot(TEXT("04-whole-car-explosion.png"));Stage=10;}
    if(Stage==10&&Now-At>5.2f)
    {
        int N=0;for(TActorIterator<ACRBombShard> It(W);It;++It)if(It->GetOwner()==Car.Get())++N;
        const float Dig=Depth(BlastPoint);UE_LOG(LogTemp,Display,TEXT("CR_FOOT_SKILLS car_fragments=%d crater_depth=%.1f"),N,Dig);
        if(N<5||Dig<20||!Car->IsHidden()){Fail(TEXT("actual map full destruction and crater"));return;}
        Shot(TEXT("05-car-crater.png"));Stage=11;At=Now;
    }
    if(Stage==11&&Now-At>.8f)
    {
        // A live mine is triggered by a real pedestrian, not a direct FX call.
        BlastPoint=FVector(-2800,-1400,0);
        FHitResult Support;W->LineTraceSingleByObjectType(Support,BlastPoint+FVector(0,0,500),BlastPoint-FVector(0,0,500),FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams());
        if(!Support.bBlockingHit){Fail(TEXT("mine terrain support"));return;}BlastPoint=Support.ImpactPoint;
        Focus(BlastPoint+FVector(0,0,50),FVector(460,-540,320));
        D->SetActorLocation(BlastPoint+FVector(80,0,105));D->GetCharacterMovement()->StopMovementImmediately();D->ProtectedUntil=0;D->HumanHealth=100;
        W->SpawnActor<ACRMine>(BlastPoint+FVector(0,0,8),FRotator::ZeroRotator);Stage=12;At=Now;
    }
    if(Stage==12&&Now-At>1.14f){Shot(TEXT("06-mine-launch.png"));Stage=13;}
    if(Stage==13&&Now-At>4.5f)
    {
        const float Dig=Depth(BlastPoint);
        UE_LOG(LogTemp,Display,TEXT("CR_FOOT_SKILLS mine_depth=%.2f hp=%.1f support_z=%.1f"),Dig,D->HumanHealth,BlastPoint.Z);
        if(Dig<18||D->HumanHealth>=100){Fail(TEXT("actual map mine crater and hit"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_FOOT_SKILLS mine_crater=%.1f pedestrian_hp=%.1f"),Dig,D->HumanHealth);
        Shot(TEXT("07-mine-crater.png"));Stage=14;At=Now;
    }
    if(Stage==14&&Now-At>.5f){UE_LOG(LogTemp,Display,TEXT("CR_FOOT_SKILLS_QA_PASSED"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=99;}
    if(Stage!=99&&Now>80){Fail(TEXT("timeout"));Stage=99;}
#endif
}
