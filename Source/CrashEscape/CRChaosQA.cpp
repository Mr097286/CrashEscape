#include "CRChaosAbilities.h"
#include "CRPickups.h"
#include "CRPolishFX.h"
#include "CRArenaFeatures.h"
#include "CRBowl.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
void CRCombatWorldVisuals(ACRController* PC);
void CRMonkeyAttackProof(ACRController* PC);
void CRMirageOrbProof(ACRController* PC);

void CRChaosVisuals(ACRController* PC)
{
    CRCombatWorldVisuals(PC);
    CRMonkeyAttackProof(PC);
    CRMirageOrbProof(PC);
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRChaosVisuals")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;const float Now=W->GetTimeSeconds();
    static int32 Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Car,Rival;static TWeakObjectPtr<ACameraActor> View;static TWeakObjectPtr<ACRRoadTrap> Trap;
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Camera=[&](FVector Focus,FVector Offset){View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),false,false);UE_LOG(LogTemp,Display,TEXT("CR_CHAOS_SHOT %s"),Name);};
    auto Use=[&](ECRPickupKind K,FVector Aim=FVector::ZeroVector){D->HeldAbility=K;D->AbilityReady=0;D->UseAbility(Aim);check(D->HeldAbility==ECRPickupKind::None);};
    if(Stage==0&&Now>7)
    {
        int32 Types[int32(ECRPickupKind::Tomato)+1]={},Pads=0;for(TActorIterator<ACRPowerup> It(W);It;++It)++Types[int32(It->Kind)];for(int32 i=1;i<UE_ARRAY_COUNT(Types);++i)check(Types[i]>0);
        for(TActorIterator<ACRArenaStation> It(W);It;++It)Pads+=It->Kind==ECRArenaStationKind::Repair;check(Pads==0);
        if(D->Vehicle)D->ExitVehicle(false);
        Car=W->SpawnActor<ACRVehicle>(FVector(-3500,-1000,95),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        Rival=W->SpawnActor<ACRVehicle>(FVector(-2250,-1000,95),FRotator::ZeroRotator,P);Rival->Configure(ECRVehicleKind::Rocket);Rival->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,60));check(D->Enter(Car.Get()));View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(60);
        PC->ConsoleCommand(TEXT("r.SetRes 1600x1000w"));At=Now;Stage=1;
    }
    if(Stage==1&&Now-At>.4f)
    {
        Use(ECRPickupKind::Oil);for(TActorIterator<ACRRoadTrap> It(W);It;++It)if(It->Kind==ECRPickupKind::Oil)Trap=*It;check(Trap.IsValid());
        int32 i=0;for(auto K:{ECRPickupKind::Repair,ECRPickupKind::Teleport,ECRPickupKind::MonkeyAttack,ECRPickupKind::Oil}){auto* O=W->SpawnActor<ACRPowerup>(Trap->GetActorLocation()+FVector(-220,(-1.5f+i++)*220,145),FRotator::ZeroRotator,P);O->Kind=K;O->RefreshPickup();}
        Camera(Trap->GetActorLocation()+FVector(170,0,35),FVector(-880,-1030,650));At=Now;Stage=2;
    }
    if(Stage==2&&Now-At>.7f){Shot(TEXT("chaos-oil-and-pickups.png"));At=Now;Stage=3;}
    if(Stage==3&&Now-At>.3f){Trap->Destroy();Use(ECRPickupKind::Teleport);for(TActorIterator<ACRRoadTrap> It(W);It;++It)if(It->Kind==ECRPickupKind::Teleport)Trap=*It;check(Trap.IsValid());At=Now;Stage=4;}
    if(Stage==4&&Now-At>1.2f){Camera(Trap->GetActorLocation(),FVector(-650,-800,650));Shot(TEXT("chaos-teleport-trap.png"));At=Now;Stage=5;}
    if(Stage==5&&Now-At>.3f){Rival->SetActorLocation(Trap->GetActorLocation()+FVector(0,0,100),false,nullptr,ETeleportType::TeleportPhysics);Rival->GroundedWheels=4;check(Trap->TryAffect(Rival.Get(),Rival->GetActorLocation()));At=Now;Stage=6;}
    if(Stage==6){Camera(Rival->GetActorLocation(),FVector(950,-1150,550));if(Now-At>.24f){Shot(TEXT("chaos-teleport-fall.png"));At=Now;Stage=7;}}
    if(Stage==7&&Now-At>1.8f){Rival->SetActorLocationAndRotation(FVector(-2250,-1000,95),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);Rival->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Rival->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);Rival->bCoasting=false;Rival->ParkOnGround();At=Now;Stage=8;}
    if(Stage==8&&Now-At>.3f){Use(ECRPickupKind::MonkeyAttack,Rival->GetActorLocation());Camera(Rival->GetActorLocation()+FVector(0,0,130),FVector(700,-850,400));At=Now;Stage=9;}
    if(Stage==9&&Now-At>.8f){check(CRChaos::HasMonkey(Rival.Get()));check(Rival->Health<Rival->MaxHealth());Shot(TEXT("chaos-monkeys-on-car.png"));At=Now;Stage=10;}
    if(Stage==10&&Now-At>.4f){CRChaos::ShakeMonkeys(Rival.Get());Car->SetActorLocationAndRotation(FVector(600,5500,590),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);Car->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);Car->ParkOnGround();Car->Collision->SetPhysicsLinearVelocity(FVector(2200,-650,0));Car->SetDriveInput(-1,0);At=Now;Stage=11;}
    if(Stage==11){Car->SetDriveInput(-1,0);Camera(Car->GetActorLocation()+FVector(-180,0,-50),FVector(-420,-530,620));if(Now-At>.4f){auto* FX=ACRPolishFX::Get(W);check(FX->FXLayers[ACRPolishFX::Skid]->GetInstanceCount()>0);const FVector Marks=Car->GetActorLocation();Car->SetActorLocation(Marks+FVector(530,0,0),false,nullptr,ETeleportType::TeleportPhysics);Camera(Marks-FVector(120,0,30),FVector(-370,-600,670));At=Now;Stage=14;}}
    if(Stage==14&&Now-At>.06f){Shot(TEXT("chaos-tyre-tread.png"));At=Now;Stage=12;}
    if(Stage==12&&Now-At>.5f){Camera(FVector(0,0,100),FVector(-8000,-9000,8000));Shot(TEXT("chaos-track-materials.png"));At=Now;Stage=13;}
    if(Stage==13&&Now-At>.5f){UE_LOG(LogTemp,Display,TEXT("CR_CHAOS_VISUALS_OK 14 orb types, no repair pads, oil, teleport fall, real monkey damage, actual braking tread"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>40){UE_LOG(LogTemp,Error,TEXT("CR_CHAOS_VISUALS_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}

void CRChaosNet(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    const float Now=W->GetTimeSeconds();
    if(W->GetNetMode()!=NM_Client)
    {
        static int32 Stage=0;static TWeakObjectPtr<ACRVehicle> Target;
        if(Stage==0&&Now>11)
        {
            FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Target=W->SpawnActor<ACRVehicle>(FVector(-3000,0,95),FRotator::ZeroRotator,P);Target->bAlwaysRelevant=true;Target->Configure(ECRVehicleKind::Trap);Target->ParkOnGround();Target->Health-=40;Target->AddDent(Target->GetActorLocation()+FVector(180,60,45),35);Target->OilUntil=Now+10;for(TActorIterator<ACRBowl> It(W);It;++It){const FVector H=ACRBowl::PointOnPerimeter(.66f)+FVector(0,0,65);It->HitBarrier(H,2200,Target.Get());It->HitBarrier(H,2200,W->GetGameState());}
            for(int32 i=0;i<2;++i){const FTransform T(FVector(-3000,-1300-i*800,15));auto* E=W->SpawnActorDeferred<ACRRoadTrap>(ACRRoadTrap::StaticClass(),T);E->Kind=i?ECRPickupKind::Teleport:ECRPickupKind::Oil;E->BornAt=Now;E->bAlwaysRelevant=true;E->FinishSpawning(T);auto* M=W->SpawnActor<ACRMonkey>(FVector(-3000,0,300),FRotator::ZeroRotator,P);M->bAlwaysRelevant=true;M->Latch(Target.Get(),i);}
            if(FParse::Param(FCommandLine::Get(),TEXT("CROilTrailNet")))
            {
                for(TActorIterator<ACRRoadTrap> It(W);It;++It)if(It->Kind==ECRPickupKind::Oil)
                {
                    It->OilSource=Target.Get();It->OilStopAt=Now;
                    for(int J=0;J<7;++J){FCROilSample Sample;const FVector Center=It->GetActorLocation()+FVector(J*90,J*J*4,0);Sample.Center=Center;Sample.Left=Center-FVector(0,135,0);Sample.Right=Center+FVector(0,135,0);It->OilSamples.Add(Sample);}
                    It->ForceNetUpdate();
                }
            }
            Stage=1;
        }
        if(Stage==1&&Now>13){Target->ShieldUntil=Now+5;CRChaos::ShakeMonkeys(Target.Get());Target->RepairAtGarage();Target->RepairPickupCue();Stage=2;}
        if(Stage==2&&Now>17){for(TActorIterator<ACRRoadTrap> It(W);It;++It)It->Destroy();Stage=3;}return;
    }
    static bool SeenOil=false,SeenPortal=false,SeenLatch=false,SeenRepair=false,SeenRelease=false,SeenDent=false,SeenWall=false;static TWeakObjectPtr<ACRVehicle> Target;
    for(TActorIterator<ACRBowl> It(W);It;++It)SeenWall|=It->BarrierDamage.Contains(3);
    int32 Traps=0,Monkeys=0;for(TActorIterator<ACRRoadTrap> It(W);It;++It){++Traps;SeenOil|=It->Kind==ECRPickupKind::Oil&&It->BornAt>0;SeenPortal|=It->Kind==ECRPickupKind::Teleport&&It->BornAt>0;}
    if(FParse::Param(FCommandLine::Get(),TEXT("CROilTrailNet")))
    {
        static bool SawTrail=false;
        for(TActorIterator<ACRRoadTrap> It(W);It;++It)SawTrail|=It->OilSamples.Num()==7&&IsValid(It->OilSource)&&FVector::Dist(It->OilSamples[0].Center,It->OilSamples.Last().Center)>500;
        SeenOil=SawTrail;
    }
    for(TActorIterator<ACRMonkey> It(W);It;++It)if(It->LatchedCar&&It->GetAttachParentActor()==It->LatchedCar){++Monkeys;Target=It->LatchedCar;}
    if(Monkeys==2&&Target.IsValid()){SeenLatch|=Target->OilUntil>Now&&Target->Health<Target->MaxHealth();SeenDent|=!Target->Dents.IsEmpty();}
    if(SeenLatch&&Target.IsValid()){SeenRepair|=Target->Health==Target->MaxHealth()&&Target->Dents.IsEmpty();SeenRelease|=!CRChaos::HasMonkey(Target.Get());}
    if(SeenOil&&SeenPortal&&SeenLatch&&SeenRepair&&SeenRelease&&SeenDent&&SeenWall&&Traps==0){UE_LOG(LogTemp,Display,TEXT("CR_CHAOS_NET_OK traps, oil timer, two attached monkeys, repair HP/dents, broken barrier, shield detachment and cleanup replicated"));FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>25){UE_LOG(LogTemp,Error,TEXT("CR_CHAOS_NET_FAILED oil=%d portal=%d latch=%d repair=%d release=%d traps=%d"),SeenOil,SeenPortal,SeenLatch,SeenRepair,SeenRelease,Traps);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
