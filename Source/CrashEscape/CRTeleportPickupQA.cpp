#include "CRGame.h"
#include "CRPickups.h"
#include "CRChaosAbilities.h"
#include "CRBowl.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

// Runs only with the explicit QA flag, on the real map and its normal spawn pool.
void CRTeleportPickupQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRTeleportPickupQA"))||!PC->HasAuthority())return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    static int Stage=0,Seed=0;static float At=0,Ready=0;static FVector Original;
    static TWeakObjectPtr<ACRPowerup> Orb;static TWeakObjectPtr<ACRVehicle> Car;
    static TWeakObjectPtr<ACameraActor> View;static TWeakObjectPtr<ACRRoadTrap> Trap;
    const float Now=W->GetTimeSeconds();
    auto Require=[&](bool Good,const TCHAR* Why){if(!Good){UE_LOG(LogTemp,Error,TEXT("CR_TELEPORT_PICKUP_QA_FAILED stage=%d seed=%d %s"),Stage,Seed,Why);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);}return Good;};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/TeleportPickup-2026-10-13"),Name),true,false);};
    auto Validate=[&]()
    {
        int Zones[3]={},Rockets[3]={},Types[int(ECRPickupKind::Tomato)+1]={};TArray<ACRPowerup*> All;
        for(TActorIterator<ACRPowerup> It(W);It;++It)
        {
            All.Add(*It);++Types[int(It->Kind)];
            if(It->Kind==ECRPickupKind::Rocket)++Rockets[FMath::Clamp(It->SpawnZone,0,2)];
            if(It->Kind!=ECRPickupKind::Teleport)continue;
            ++Zones[FMath::Clamp(It->SpawnZone,0,2)];const auto P=It->GetActorLocation();
            const float Edge=ACRBowl::BoundaryDistance(P);
            if(!Require(It->Available(),TEXT("teleport unavailable at match start")))return false;
            if(!Require(It->SpawnZone==0?Edge<=-2600:It->SpawnZone==1?(Edge>=-2450&&Edge<=-450):Edge>=350,TEXT("teleport outside assigned region")))return false;
            FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(PickupQA),false,*It);
            const bool Hit=W->LineTraceSingleByObjectType(H,P+FVector(0,0,30),P-FVector(0,0,200),FCollisionObjectQueryParams(ECC_WorldStatic),Q);
            if(!Require(Hit&&H.ImpactNormal.Z>=.8f&&FMath::Abs(P.Z-H.ImpactPoint.Z-110)<2,TEXT("teleport buried or unsupported")))return false;
            UE_LOG(LogTemp,Display,TEXT("CR_TELEPORT_LOCATION seed=%d zone=%d pos=%s"),Seed,It->SpawnZone,*P.ToString());
        }
        if(!Require(Zones[0]==2&&Zones[1]==1&&Zones[2]==1,TEXT("missing regional teleport coverage")))return false;
        if(!Require(Rockets[0]==4&&Rockets[1]==4&&Rockets[2]==4&&Types[16]==3&&Types[11]==12,TEXT("rocket/mystery/repair supply changed")))return false;
        for(int I=1;I<UE_ARRAY_COUNT(Types);++I)if(!Require(Types[I]>0,TEXT("lost another pickup kind")))return false;
        for(int I=0;I<All.Num();++I)for(int J=0;J<I;++J)
            if(!Require(FVector::Dist2D(All[I]->GetActorLocation(),All[J]->GetActorLocation())>=(All[I]->Kind==All[J]->Kind?2399.f:1249.f),TEXT("pickup spacing broken")))return false;
        UE_LOG(LogTemp,Display,TEXT("CR_TELEPORT_DISTRIBUTION_OK seed=%d count=%d regions=2/1/1"),Seed,All.Num());return true;
    };
    if(Stage==0&&Now>2)
    {
        auto* S=W->GetGameState<ACRGameState>();S->StartTime=Now;S->EndTime=Now+500;
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        if(!Validate())return;Stage=1;
    }
    if(Stage==1)
    {
        if(Seed<8)
        {
            for(TActorIterator<ACRPowerup> It(W);It;++It)It->Destroy();FMath::RandInit(7100+Seed);
            ++Seed;CRPickups::Spawn(W);if(!Validate())return;
            // Repeated respawns must retain the same regional supply and clear ground.
            for(int Repeat=0;Repeat<3;++Repeat)for(TActorIterator<ACRPowerup> It(W);It;++It)if(It->Kind==ECRPickupKind::Teleport)
                if(!Require(It->Relocate(),TEXT("teleport cannot respawn in its assigned region")))return;
            if(!Validate())return;return;
        }
        for(TActorIterator<ACRPowerup> It(W);It;++It)if(It->Kind==ECRPickupKind::Teleport&&It->SpawnZone==0){Orb=*It;break;}
        if(!Require(Orb.IsValid(),TEXT("no arena pickup for collection test")))return;
        Original=Orb->GetActorLocation();if(D->Vehicle)D->ExitVehicle(false);
        Car=W->SpawnActor<ACRVehicle>(Original+FVector(-850,0,0),FRotator::ZeroRotator);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,60));if(!Require(D->Enter(Car.Get()),TEXT("driver cannot enter test car")))return;
        D->HeldAbility=ECRPickupKind::None;D->SecondaryAbility=ECRPickupKind::None;D->AbilityReady=0;
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(55);
        const FVector Offset(-850,-1450,460);View->SetActorLocationAndRotation(Original+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());
        At=Now;Stage=2;
    }
    if(Stage==2&&Now-At>.7f)
    {
        if(!Require(Orb->Available()&&Orb->Visual->IsVisible()&&Orb->Icon->IsVisible()&&Orb->Label->IsVisible(),TEXT("sphere/icon/label hidden at driving distance")))return;
        Shot(TEXT("01-teleport-sphere.png"));Stage=3;At=Now;
    }
    if(Stage==3&&Now-At>.25f)
    {
        Car->SetActorLocation(Original+FVector(-100,0,0),false,nullptr,ETeleportType::TeleportPhysics);Car->ParkOnGround();Stage=4;At=Now;
    }
    if(Stage==4)
    {
        if(D->HeldAbility==ECRPickupKind::Teleport)
        {
            Ready=Orb->ReadyAt;if(!Require(!Orb->Available()&&Ready>Now+17,TEXT("collection cooldown missing")))return;
            PC->SetViewTarget(D);Stage=5;At=Now;
            UE_LOG(LogTemp,Display,TEXT("CR_TELEPORT_COLLECT_OK first_slot=Teleport cooldown=18"));
        }
        else if(Now-At>3){Require(false,TEXT("driving into real sphere did not collect it"));return;}
    }
    if(Stage==5&&Now-At>.5f){Shot(TEXT("02-teleport-in-slot.png"));Stage=6;At=Now;}
    if(Stage==6&&Now-At>.25f)
    {
        D->UseAbilitySlot(0,FVector::ZeroVector);
        if(!Require(D->HeldAbility==ECRPickupKind::None,TEXT("collected teleport cannot be activated")))return;
        for(TActorIterator<ACRRoadTrap> It(W);It;++It)if(It->Kind==ECRPickupKind::Teleport&&It->GetOwner()==D)Trap=*It;
        if(!Require(Trap.IsValid(),TEXT("activation did not deploy Dark Horizon")))return;
        const FVector Offset(-780,-1000,620);View->SetActorLocationAndRotation(Trap->GetActorLocation()+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());Stage=7;At=Now;
    }
    if(Stage==7&&Now-At>.7f){Shot(TEXT("03-deployed-dark-horizon.png"));UE_LOG(LogTemp,Display,TEXT("CR_TELEPORT_ACTIVATE_OK deployed=DarkHorizon"));Stage=8;}
    if(Stage==8&&Now>Ready+.4f)
    {
        if(!Require(Orb.IsValid()&&Orb->Available()&&!Orb->bRelocateOnReady&&Orb->SpawnZone==0&&ACRBowl::BoundaryDistance(Orb->GetActorLocation())<=-2600,TEXT("pickup did not return to arena after cooldown")))return;
        UE_LOG(LogTemp,Display,TEXT("CR_TELEPORT_PICKUP_QA_OK seeds=8 relocations=96 visible=1 collected=1 deployed=1 respawn=1"));Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);
    }
    if(Stage!=99&&Now>75)Require(false,TEXT("timeout"));
#endif
}
