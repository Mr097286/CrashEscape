#include "CRPassBomb.h"
#include "CRPickups.h"
#include "CRMysteryPickupQA.h"
#include "CRBombShard.h"
#include "Camera/CameraActor.h"
#include "Components/BoxComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "EngineUtils.h"
#include "UnrealClient.h"
void CRBombNetQA(ACRController* PC);
void CRPassBombQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    CRBombNetQA(PC);
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRPassBombQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;const float Now=W->GetTimeSeconds();
    static int Stage=0;static float At=0,Deadline=0;static TWeakObjectPtr<ACRVehicle> A,B;static TWeakObjectPtr<ACRPassBomb> Bomb;static TWeakObjectPtr<ACameraActor> View;static TWeakObjectPtr<ACRPowerup> Orb;
    static TWeakObjectPtr<ACRDriver> Rival;
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/MysteryBomb-2026-10-12"),Name),true,false);};
    auto Fail=[&](const TCHAR* Message){UE_LOG(LogTemp,Error,TEXT("CR_PASS_BOMB_QA_FAILED %s"),Message);FPlatformMisc::RequestExitWithStatus(false,1);};
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if(Stage==0&&Now>4)
    {
        int Count=0;for(TActorIterator<ACRPowerup> It(W);It;++It)if(It->Kind==ECRPickupKind::PassBomb)++Count;
        if(Count!=3){Fail(TEXT("expected three bomb orbs"));return;}UE_LOG(LogTemp,Display,TEXT("CR_PASS_BOMB_QA_ORBS count=%d"),Count);
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        if(D->Vehicle)D->ExitVehicle(false);
        A=W->SpawnActor<ACRVehicle>(FVector(-2400,-1200,95),FRotator::ZeroRotator,P);A->Configure(ECRVehicleKind::Trap);A->ParkOnGround();
        B=W->SpawnActor<ACRVehicle>(FVector(-2400,0,95),FRotator::ZeroRotator,P);B->Configure(ECRVehicleKind::Rocket);B->ParkOnGround();
        D->SetActorLocation(A->GetActorLocation()+FVector(0,-260,80));if(!D->Enter(A.Get())){Fail(TEXT("enter"));return;}
        D->HeldAbility=D->SecondaryAbility=ECRPickupKind::None;
        Orb=W->SpawnActor<ACRPowerup>(A->GetActorLocation()+FVector(420,-100,35),FRotator::ZeroRotator,P);Orb->Kind=ECRPickupKind::PassBomb;Orb->RefreshPickup();
        View=W->SpawnActor<ACameraActor>();const FVector Focus=A->GetActorLocation()+FVector(0,150,110),Offset(680,-1000,580);View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>1.3f){Shot(TEXT("01-question-sphere.png"));Stage=11;At=Now;}
    if(Stage==11&&Now-At>.3f)
    {
        Orb->SetActorLocation(D->GetActorLocation());if(!Orb->Collect(D)){Fail(TEXT("stored pickup"));return;}D->AbilityReady=0;CRSeedMysteryForQA(ECRPickupKind::PassBomb);D->UseAbilitySlot(0,FVector::ZeroVector);
        Bomb=ACRPassBomb::ForCar(A.Get());if(!Bomb.IsValid()||D->HeldAbility!=ECRPickupKind::None){Fail(TEXT("inventory changed"));return;}
        Deadline=Bomb->ExpiresAt;UE_LOG(LogTemp,Display,TEXT("CR_PASS_BOMB_QA_PICKUP bomb_result=1 slot_empty=1"));Stage=12;At=Now;
    }
    if(Stage==12&&Now-At>1){Shot(TEXT("02-black-car-fuse.png"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.3f)
    {
        // Actual moving rigid bodies exercise contact delivery outside synthetic tests.
        B->SetActorLocationAndRotation(A->GetActorLocation()+FVector(750,0,0),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);B->bCoasting=true;B->Collision->SetEnableGravity(true);B->Collision->SetPhysicsLinearVelocity(FVector(-1100,0,0));Stage=21;At=Now;
    }
    if(Stage==21&&Now-At>1.1f)
    {
        if(!Bomb.IsValid()||Bomb->Carrier!=A){Fail(TEXT("empty vehicle received bomb"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_PASS_BOMB_QA_EMPTY_IGNORED moving_empty=1"));
        A->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
        B->SetActorLocationAndRotation(A->GetActorLocation()+FVector(750,0,0),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
        Rival=W->SpawnActor<ACRDriver>(B->GetActorLocation()+FVector(0,-260,80),FRotator::ZeroRotator,P);Rival->bBot=true;Rival->SetActorTickEnabled(false);
        if(!Rival->Enter(B.Get())){Fail(TEXT("rival enter"));return;}
        B->Collision->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);B->Collision->SetPhysicsLinearVelocity(FVector(-1100,0,0));Stage=3;At=Now;
    }
    if(Stage==3&&Bomb.IsValid()&&Bomb->Carrier==B)
    {if(Bomb->ExpiresAt!=Deadline){Fail(TEXT("deadline changed"));return;}UE_LOG(LogTemp,Display,TEXT("CR_PASS_BOMB_QA_CONTACT same_deadline=1 remaining=%.2f"),Bomb->Remaining());Stage=4;At=Now;}
    if(Stage==3&&Now-At>4){UE_LOG(LogTemp,Display,TEXT("CR_BOMB_QA_CONTACT_DEBUG A=%s B=%s BV=%s AH=%.0f BH=%.0f bomb=%s"),*A->GetActorLocation().ToString(),*B->GetActorLocation().ToString(),*B->GetVelocity().ToString(),A->Health,B->Health,Bomb.IsValid()&&Bomb->Carrier?*Bomb->Carrier->GetName():TEXT("none"));Fail(TEXT("physical contact transfer timeout"));return;}
    if(Stage==4&&Now-At>.4f)
    {
        if(Rival.IsValid()){Rival->ExitVehicle(false);Rival->Destroy();}
        D->ExitVehicle(false);A->SetActorLocation(A->GetActorLocation()+FVector(-2400,0,0),false,nullptr,ETeleportType::TeleportPhysics);
        B->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);B->Collision->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
        D->SetActorLocation(B->GetActorLocation()+FVector(0,-260,80));if(!D->Enter(B.Get())){Fail(TEXT("enter carrier"));return;}
        const FVector Focus=B->GetActorLocation()+FVector(0,130,240),Offset(1000,-1300,780);
        View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());Stage=5;At=Now;
    }
    if(Stage==5&&B->Health<=0)
    {
        if(D->bDead||D->Vehicle||!B->bBombShattered||B->GetActorEnableCollision()){Fail(TEXT("wreck/ejection state"));return;}
        int Count=0;for(TActorIterator<ACRBombShard> It(W);It;++It)if(It->GetOwner()==B.Get())++Count;
        if(Count<12){Fail(TEXT("missing pieces"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_PASS_BOMB_QA_BURST pieces=%d driver_alive=1 driver_ejected=1 chassis_removed=1"),Count);Stage=6;At=Now;
    }
    if(Stage==6&&Now-At>.08f){Shot(TEXT("03-explosion.png"));Stage=7;}
    if(Stage==7&&Now-At>.52f){Shot(TEXT("04-fragments-driver.png"));Stage=8;}
    if(Stage==8&&Now-At>1.25f){Shot(TEXT("05-fragments-landing.png"));Stage=9;}
    if(Stage==9&&Now-At>9)
    {
        int Left=0;for(TActorIterator<ACRBombShard> It(W);It;++It)++Left;
        if(Left){Fail(TEXT("fragments not cleaned"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_PASS_BOMB_QA_OK count=3 instant_pickup=1 physics_transfer=1 deadline_preserved=1 full_burst=1 driver_alive=1 cleanup=1"));FPlatformMisc::RequestExitWithStatus(false,0);
    }
    if(Now>40)Fail(TEXT("timeout"));
#endif
}

void CRBombNetQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRBombNetQA")))return;
    auto* W=PC->GetWorld();auto* State=W->GetGameState<ACRGameState>();if(!State)return;
    const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;
    static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRDriver> Rider;
    if(PC->HasAuthority())
    {
        if(Stage==0)
        {
            int Players=0;for(TActorIterator<ACRDriver> It(W);It;++It)if(It->IsPlayerControlled()){++Players;Rider=*It;}
            if(Players<2||Now<8)return;State->EndTime=Now+500;
            FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            if(Rider->Vehicle)Rider->ExitVehicle(false);
            Car=W->SpawnActor<ACRVehicle>(FVector(-2400,-1200,95),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();Car->bAlwaysRelevant=true;
            Rider->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,80));
            if(!Rider->Enter(Car.Get())){UE_LOG(LogTemp,Error,TEXT("CR_BOMB_NET_ENTER_FAILED"));FPlatformMisc::RequestExitWithStatus(false,1);return;}
            auto* Orb=W->SpawnActor<ACRPowerup>(Rider->GetActorLocation(),FRotator::ZeroRotator,P);Orb->Kind=ECRPickupKind::PassBomb;
            Rider->HeldAbility=Rider->SecondaryAbility=ECRPickupKind::None;if(!Orb->Collect(Rider.Get())){UE_LOG(LogTemp,Error,TEXT("CR_BOMB_NET_PICKUP_FAILED"));FPlatformMisc::RequestExitWithStatus(false,1);return;}Rider->AbilityReady=0;CRSeedMysteryForQA(ECRPickupKind::PassBomb);Rider->UseAbilitySlot(0,FVector::ZeroVector);
            Stage=1;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_BOMB_NET_PICKED"));
        }
        if(Stage==1&&Car->bBombShattered){Stage=2;At=Now;}
        if(Stage==2&&Now-At>6)
        {
            const bool OK=Rider.IsValid()&&!Rider->bDead&&!Rider->Vehicle&&Car->IsHidden()&&!Car->GetActorEnableCollision();
            UE_LOG(LogTemp,Display,TEXT("CR_BOMB_NET_SERVER_RESULT ok=%d"),OK);Stage=3;FPlatformMisc::RequestExitWithStatus(false,OK?0:1);
        }
    }
    else
    {
        if(Stage==0)for(TActorIterator<ACRPassBomb> It(W);It;++It)if(It->Carrier&&It->Carrier->Driver)
        {Car=It->Carrier;Rider=Car->Driver;Stage=1;UE_LOG(LogTemp,Display,TEXT("CR_BOMB_NET_CLIENT_PICKED"));break;}
        if(Stage==1&&Car.IsValid()&&Car->bBombShattered&&Car->IsHidden()&&!Car->GetActorEnableCollision())
        {
            int Shards=0;for(TActorIterator<ACRBombShard> It(W);It;++It)if(It->Asset&&It->Body->IsSimulatingPhysics())++Shards;
            if(Shards>=12&&Rider.IsValid()&&!Rider->bDead&&!Rider->Vehicle)
            {UE_LOG(LogTemp,Display,TEXT("CR_BOMB_NET_CLIENT_OK pieces=%d wreck_hidden=1 ejected=1 alive=1"),Shards);Stage=2;}
        }
        // Stay connected through the server's check so logout does not remove its rider.
        if(Stage==2&&(!Car.IsValid()||Now>45)){FPlatformMisc::RequestExitWithStatus(false,0);Stage=3;}
    }
    if(Now>70){UE_LOG(LogTemp,Error,TEXT("CR_BOMB_NET_TIMEOUT stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
