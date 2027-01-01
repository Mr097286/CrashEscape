#include "CRGame.h"
#include "CRPickups.h"
#include "CRGroundDamage.h"
#include "CRConceptRoute.h"
#include "CRBombShard.h"
#include "CRPanelDebris.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Camera/CameraActor.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void CRWorldRepairQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRWorldRepairQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0;static float At=0;static FHitResult Original;static FVector Forward,Right,Start;static TWeakObjectPtr<ACameraActor> View;
    static TWeakObjectPtr<ACRVehicle> Car,Wreck;static TWeakObjectPtr<ACRPanelDebris> Piece;static TWeakObjectPtr<ACRRocket> Rocket;static float MinUp=1,MaxTravel=0;
    const float Now=W->GetTimeSeconds();const bool Before=FParse::Param(FCommandLine::Get(),TEXT("CRLightingBefore"));
    auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_WORLD_REPAIR_QA_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/RepairWreckCrater-2026-10-13"),(Before?FString(TEXT("before-")):FString())+Name),true,false);};
    auto Trace=[&](FVector P,FVector N){FHitResult H;W->LineTraceSingleByObjectType(H,P+N*85,P-N*85,FCollisionObjectQueryParams(ECC_WorldStatic),FCollisionQueryParams(SCENE_QUERY_STAT(WorldDentQA),true));return H;};
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if(Stage==0&&Now>5)
    {
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorTickEnabled(false);
        if(auto* S=W->GetGameState<ACRGameState>()){S->EndTime=Now+500;S->StartTime=Now;}
        View=W->SpawnActor<ACameraActor>();const FVector Camera(-8500,-10900,5600);View->SetActorLocationAndRotation(Camera,(FVector(0,0,300)-Camera).Rotation());PC->SetViewTarget(View.Get());Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>1){Shot(TEXT("01-arena-lighting.png"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.5)
    {
        if(Before){FPlatformMisc::RequestExitWithStatus(false,0);Stage=99;return;}
        for(TActorIterator<ACRConceptRoute> It(W);It;++It)if(It->Zone==1)
        {
            for(float T=.08f;T<.85f;T+=.03f)
            {
                const float Dist=It->RouteLength()*T;const FVector F=It->RouteDirection(Dist),P=It->RoutePoint(Dist);
                if(F.Z<.055f||F.Z>.3f||P.Z<350)continue;
                Forward=F;Right=FVector::CrossProduct(FVector::UpVector,F).GetSafeNormal();Original=Trace(P-Right*180,FVector::UpVector);
                if(Original.GetActor()==*It)break;
            }
            if(Original.bBlockingHit)break;
        }
        if(!Original.bBlockingHit){Fail(TEXT("bridge selection"));return;}
        if(D->Vehicle)D->ExitVehicle(false);
        Start=Original.ImpactPoint-Forward*850-Right*110;
        Car=W->SpawnActor<ACRVehicle>(Start+FVector(0,0,110),Forward.Rotation(),Spawn);Car->Configure(ECRVehicleKind::Muscle);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()-Right*270+FVector(0,0,60));if(!D->Enter(Car.Get())){Fail(TEXT("enter car"));return;}
        D->HeldAbility=ECRPickupKind::Rocket;D->SecondaryAbility=ECRPickupKind::Shield;D->TertiaryAbility=ECRPickupKind::Boost;Car->Health=Car->MaxHealth()*.5f;
        auto* Repair=W->SpawnActor<ACRPowerup>(D->GetActorLocation(),FRotator::ZeroRotator,Spawn);Repair->Kind=ECRPickupKind::Repair;
        if(!Repair->Collect(D)||Car->Health!=Car->MaxHealth()||D->HeldAbility!=ECRPickupKind::Rocket||D->SecondaryAbility!=ECRPickupKind::Shield||D->TertiaryAbility!=ECRPickupKind::Boost){Fail(TEXT("instant repair full slots"));return;}Repair->Destroy();
        const FVector Camera=Original.ImpactPoint-Forward*880-Right*850+FVector(0,0,650);View->SetActorLocationAndRotation(Camera,(Original.ImpactPoint-Forward*280-Camera).Rotation());PC->SetViewTarget(View.Get());
        Rocket=W->SpawnActor<ACRRocket>(Original.ImpactPoint+Original.ImpactNormal*380,(-Original.ImpactNormal).Rotation(),Spawn);Rocket->Movement->Velocity=-Original.ImpactNormal*4200;
        Stage=3;At=Now;
    }
    if(Stage==3&&Now-At>3)
    {
        const auto Hit=Trace(Original.ImpactPoint,Original.ImpactNormal);const float Depth=FVector::DotProduct(Original.ImpactPoint-Hit.ImpactPoint,Original.ImpactNormal);
        if(!Hit.bBlockingHit||Depth<17||Depth>28){Fail(TEXT("actual rocket must lower bridge collision"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_WORLD_REPAIR_ROCKET depth_cm=%.2f point=%s normal=%s"),Depth,*Original.ImpactPoint.ToString(),*Original.ImpactNormal.ToString());
        Shot(TEXT("02-rocket-pit-bridge.png"));Stage=4;At=Now;
    }
    if(Stage==4)
    {
        D->SetSteeringControls(true);Car->SetDriveInput(.7f,0);
        MinUp=FMath::Min(MinUp,float(Car->GetActorUpVector().Z));for(float Travel:Car->WheelTravel)MaxTravel=FMath::Max(MaxTravel,FMath::Abs(Travel));
        if(FVector::DotProduct(Car->GetActorLocation()-Start,Forward)>1500||Now-At>5)
        {
            const float Along=FVector::DotProduct(Car->GetActorLocation()-Start,Forward);
            UE_LOG(LogTemp,Display,TEXT("CR_WORLD_REPAIR_DRIVE along_cm=%.1f min_up=%.3f suspension_cm=%.1f"),Along,MinUp,MaxTravel);
            if(Along<1400||MinUp<.65f||Car->GetActorLocation().Z<Original.ImpactPoint.Z-700){Fail(TEXT("driving across crater"));return;}
            D->SetSteeringControls(false);D->ExitVehicle(false);Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->SetActorTickEnabled(false);
            Wreck=W->SpawnActor<ACRVehicle>(FVector(-1800,-3500,130),FRotator::ZeroRotator,Spawn);Wreck->Configure(ECRVehicleKind::Trap);Wreck->ParkOnGround();Wreck->Damage(100000);
            Piece=W->SpawnActor<ACRPanelDebris>(FVector(-1550,-3300,110),FRotator::ZeroRotator,Spawn);Piece->Launch(10,FVector(80,0,0));
            View->SetActorLocationAndRotation(FVector(-2600,-4450,680),(FVector(-1700,-3400,40)-FVector(-2600,-4450,680)).Rotation());PC->SetViewTarget(View.Get());Stage=5;At=Now;
        }
    }
    if(Stage==5&&Now-At>11)
    {
        if(!Wreck.IsValid()||Wreck->Health>0||Wreck->GetLifeSpan()>0||!Piece.IsValid()||Piece->Mesh->GetCollisionResponseToChannel(ECC_PhysicsBody)!=ECR_Block){Fail(TEXT("persistent physical wreck"));return;}
        Shot(TEXT("03-persistent-wreck-and-parts.png"));UE_LOG(LogTemp,Display,TEXT("CR_WORLD_REPAIR_QA_OK repair_full_slots=1 physical_bridge_crater=1 drivable=1 wreck_persistent=1"));Stage=6;At=Now;
    }
    if(Stage==6&&Now-At>.4){FPlatformMisc::RequestExitWithStatus(false,0);Stage=99;}
    if(Now>70&&Stage<99){Fail(TEXT("timeout"));Stage=99;}
#endif
}
