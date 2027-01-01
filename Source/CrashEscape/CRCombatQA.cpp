#include "CRCombatAbilities.h"
#include "CRPickups.h"
#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void CRCombatVisuals(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    extern void CRSelectedAbilitiesQA(ACRController*);CRSelectedAbilitiesQA(PC);
    extern void CROilTrailVisuals(ACRController*);CROilTrailVisuals(PC);
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRCombatVisuals")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;const float Now=W->GetTimeSeconds();
    static int32 Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Car,Rival;static TWeakObjectPtr<ACameraActor> View;static TWeakObjectPtr<ACRCombatEffect> Effect;
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),false,false);};
    auto Camera=[&](FVector Focus,FVector Offset){View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());};
    auto Use=[&](ECRPickupKind K){D->HeldAbility=K;D->AbilityReady=0;D->UseAbility(FVector(0,0,0));Effect.Reset();for(TActorIterator<ACRCombatEffect> It(W);It;++It)if(It->Kind==K)Effect=*It;check(Effect.IsValid());};
    if(Stage==0&&Now>5)
    {
        if(D->Vehicle)D->ExitVehicle(false);
        Car=W->SpawnActor<ACRVehicle>(FVector(-3400,-900,95),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        Rival=W->SpawnActor<ACRVehicle>(FVector(-2850,-340,95),FRotator::ZeroRotator,P);Rival->Configure(ECRVehicleKind::Rocket);Rival->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-300,100));check(D->Enter(Car.Get()));
        View=W->SpawnActor<ACameraActor>(FVector::ZeroVector,FRotator::ZeroRotator,P);Camera(Car->GetActorLocation()+FVector(200,150,0),FVector(1100,-1400,1050));At=Now;Stage=1;
    }
    if(Stage==1&&Now-At>1){Use(ECRPickupKind::Shockwave);At=Now;Stage=2;}
    if(Stage==2&&Effect.IsValid())Effect->BornAt=Now-.34f;
    if(Stage==2&&Now-At>.3f){Shot(TEXT("combat-shockwave-unreal.png"));At=Now;Stage=3;}
    if(Stage==3&&Now-At>.2f){Effect->Destroy();Use(ECRPickupKind::SpringTrap);Camera(Effect->GetActorLocation()+FVector(0,0,30),FVector(420,-520,350));At=Now;Stage=4;}
    if(Stage==4&&Now-At>1.2f){Shot(TEXT("combat-spring-trap-unreal.png"));At=Now;Stage=5;}
    if(Stage==5&&Now-At>.3f)
    {
        const FVector Land=Effect->GetActorLocation()+FVector(0,0,100);Rival->SetActorLocation(Land,false,nullptr,ETeleportType::TeleportPhysics);Rival->Collision->SetPhysicsLinearVelocity(FVector(700,0,0));
        check(Effect->TrySpring(Rival.Get(),Land));Camera(Land,FVector(1000,-1200,700));At=Now;Stage=6;
    }
    if(Stage==6&&Now-At>.35f){Shot(TEXT("combat-spring-launch-unreal.png"));At=Now;Stage=7;}
    if(Stage==7&&Now-At>.3f){Use(ECRPickupKind::Smoke);Camera(Car->GetActorLocation()+FVector(-100,0,90),FVector(1000,-1300,720));At=Now;Stage=8;}
    if(Stage==8&&Now-At>1.2f){check(Effect.IsValid());UE_LOG(LogTemp,Display,TEXT("CR_SMOKE_AUDIT age=%.2f pos=%s piece=%s visible=%d material=%s"),Effect->Age(),*Effect->GetActorLocation().ToString(),*Effect->Pieces[0]->GetComponentLocation().ToString(),Effect->Pieces[0]->IsVisible(),*GetNameSafe(Effect->Pieces[0]->GetMaterial(0)));Camera(Effect->GetActorLocation(),FVector(1600,-2100,900));Shot(TEXT("combat-smoke-unreal.png"));At=Now;Stage=9;}
    if(Stage==9&&Now-At>1){UE_LOG(LogTemp,Display,TEXT("CR_COMBAT_VISUALS_OK wave, visible spring platform, real launch, smoke"));FPlatformMisc::RequestExitWithStatus(false,0);}
#endif
}
void CRChaosNet(UWorld* W);
void CRCombatNet(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    extern void CRNetworkAudit(UWorld*);CRNetworkAudit(W);
    extern void CRGameplayPolishNet(UWorld*);CRGameplayPolishNet(W);
    extern void CRPanelDamageNet(UWorld*);CRPanelDamageNet(W);
    extern void CRFleetPanelNet(UWorld*);CRFleetPanelNet(W);
    extern void CRRoomTravelQA(UWorld*);CRRoomTravelQA(W);
    extern void CRMeteorNetworkQA(UWorld*);CRMeteorNetworkQA(W);
    if(FParse::Param(FCommandLine::Get(),TEXT("CRChaosNet"))){CRChaosNet(W);return;}
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRCombatNet")))return;const float Now=W->GetTimeSeconds();
    if(W->GetNetMode()!=NM_Client)
    {
        static bool Spawned=false;static TWeakObjectPtr<ACRCombatEffect> Trap;
        if(!Spawned&&Now>12)
        {
            FVector P=FVector::ZeroVector;ACRDriver* Source=nullptr;for(TActorIterator<ACRDriver> It(W);It;++It)if(It->IsPlayerControlled()){Source=*It;P=It->GetActorLocation();break;}
            for(auto K:{ECRPickupKind::Shockwave,ECRPickupKind::SpringTrap,ECRPickupKind::Smoke})
            {const FTransform T(P+FVector(500,0,500));auto* E=W->SpawnActorDeferred<ACRCombatEffect>(ACRCombatEffect::StaticClass(),T);E->Kind=K;E->BornAt=Now;E->FinishSpawning(T);if(K==ECRPickupKind::SpringTrap)Trap=E;}
            if(FParse::Param(FCommandLine::Get(),TEXT("CRPolishNet")))
            {
                FActorSpawnParameters Spawn;Spawn.Owner=Source;Spawn.Instigator=Source;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                for(int32 Side:{-1,1}){auto* Rocket=W->SpawnActor<ACRRocket>(P+FVector(450,Side*70,650),FRotator::ZeroRotator,Spawn);Rocket->Movement->Velocity=FVector(1800,0,0);}
                W->SpawnActor<ACRMine>(P+FVector(650,400,500),FRotator::ZeroRotator,Spawn);
            }
            Spawned=true;
        }
        if(Trap.IsValid()&&Now>14&&Trap->TriggeredAt<0){Trap->TriggeredAt=Now;Trap->ForceNetUpdate();}
        return;
    }
    static bool Seen[3]={false,false,false},Triggered=false,Reported=false,Volley=false,ArmedMine=false;
    if(FParse::Param(FCommandLine::Get(),TEXT("CRPolishNet")))
    {
        TArray<ACRRocket*> Rockets;for(TActorIterator<ACRRocket> It(W);It;++It)Rockets.Add(*It);
        Volley|=Rockets.Num()>=2&&Rockets[0]->GetInstigator()!=nullptr&&Rockets[0]->GetInstigator()==Rockets[1]->GetInstigator();
        for(TActorIterator<ACRMine> It(W);It;++It)ArmedMine|=It->ArmAt>0;
    }
    int32 Count=0;for(TActorIterator<ACRCombatEffect> It(W);It;++It)
    {
        const int32 K=int32(It->Kind)-int32(ECRPickupKind::Shockwave);if(K<0||K>2)continue;++Count;Seen[K]=It->GetIsReplicated()&&It->BornAt>0;
        if(K==1&&It->TriggeredAt>=0)Triggered=true;
    }
    if(!Reported&&Seen[0]&&Seen[1]&&Seen[2]&&Triggered&&Count==0)
    {
        if(FParse::Param(FCommandLine::Get(),TEXT("CRPolishNet"))&&(!Volley||!ArmedMine)){UE_LOG(LogTemp,Error,TEXT("CR_POLISH_NET_FAILED volley=%d mine=%d"),Volley,ArmedMine);FPlatformMisc::RequestExitWithStatus(false,1);return;}
        Reported=true;UE_LOG(LogTemp,Display,TEXT("CR_COMBAT_NET_OK all three effects, server timestamps, spring trigger and cleanup replicated"));UE_LOG(LogTemp,Display,TEXT("CR_POLISH_NET_OK volley=%d mine=%d"),Volley,ArmedMine);FPlatformMisc::RequestExitWithStatus(false,0);
    }
    if(!Reported&&Now>24){UE_LOG(LogTemp,Error,TEXT("CR_COMBAT_NET_FAILED %d %d %d trigger=%d count=%d"),Seen[0],Seen[1],Seen[2],Triggered,Count);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
