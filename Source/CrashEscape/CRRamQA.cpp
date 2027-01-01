#include "CRGame.h"
#include "CRMirageDecoys.h"
#include "CRRamAbility.h"
#include "CRPickups.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Camera/CameraActor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"

void CRRamQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRRamQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    const float Now=W->GetTimeSeconds();static int Stage=0,Frame=0;static float At=0,NextFrame=0,Before=0;
    static TWeakObjectPtr<ACRVehicle> Car,Target;static TWeakObjectPtr<ACameraActor> Camera;static TWeakObjectPtr<ACRPowerup> Orb;
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_RAM_QA_FAILED stage=%d %s notice=%s"),Stage,Why,*D->PickupNotice);FPlatformMisc::RequestExitWithStatus(false,1);Stage=99;};
    auto Key=[&](FKey K){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Pressed,1));PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Released,0));};
    auto Shot=[&](FString Name){FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/TEXT("QA/CrimsonRam-2026-10-16/demo")/Name,true,false);};
    if(Stage==0&&Now>10)
    {
        auto* S=W->GetGameState<ACRGameState>();S->StartTime=Now;S->EndTime=Now+500;
        int Count=0;for(TActorIterator<ACRPowerup> I(W);I;++I){Count+=I->Kind==ECRPickupKind::Ram;I->SetActorTickEnabled(false);}
        UE_LOG(LogTemp,Display,TEXT("CR_RAM_SPAWN_POOL count=%d"),Count);
        for(TActorIterator<ACRDriver> I(W);I;++I)if(I->bBot)I->SetActorTickEnabled(false);
        if(D->Vehicle)D->ExitVehicle(false);D->ColorIndex=10;D->Refresh();
        Car=W->SpawnActor<ACRVehicle>(FVector(-3000,-2000,140),FRotator::ZeroRotator);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,280,60));D->GetCharacterMovement()->StopMovementImmediately();
        if(!D->Enter(Car.Get())){Fail(TEXT("enter source"));return;}
        Target=W->SpawnActor<ACRVehicle>(FVector(-2050,-2000,140),FRotator(0,180,0));Target->Configure(ECRVehicleKind::Shield);Target->ParkOnGround();Target->bHandbrake=true;
        auto* Rival=W->SpawnActor<ACRDriver>(Target->GetActorLocation()+FVector(0,280,70),FRotator::ZeroRotator);W->SpawnActor<AAIController>()->Possess(Rival);Rival->SetActorTickEnabled(false);
        if(!Rival->Enter(Target.Get())){Fail(TEXT("enter rival"));return;}
        D->HeldAbility=D->SecondaryAbility=D->TertiaryAbility=ECRPickupKind::None;
        D->AbilityReady=D->SecondaryAbilityReady=D->TertiaryAbilityReady=D->SharedAbilityReady=0;
        D->StoreAbility(ECRPickupKind::Rocket);
        D->StoreAbility(ECRPickupKind::Shield);
        Orb=W->SpawnActor<ACRPowerup>(Car->GetActorLocation()+FVector(280,-260,130),FRotator::ZeroRotator);Orb->Kind=ECRPickupKind::Ram;Orb->RefreshPickup();
        Camera=W->SpawnActor<ACameraActor>();PC->SetViewTarget(Camera.Get());Stage=1;At=Now;
    }
    if(Camera.IsValid()&&Car.IsValid())
    {
        const FVector Focus=Stage<5?Car->GetActorLocation()+FVector(90,0,55):(Car->GetActorLocation()+Target->GetActorLocation())*.5+FVector(0,0,65);
        const FVector Eye=Focus+(Stage<5?FVector(620,-650,310):FVector(200,-1100,550));
        Camera->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());
    }
    if(Stage>0&&Stage<99&&Now>=NextFrame){NextFrame=Now+.055f;Shot(FString::Printf(TEXT("frames/frame-%04d.png"),Frame++));}
    if(Stage==1&&Now>At+1)
    {
        Orb->SetActorLocation(Car->GetActorLocation());if(!Orb->Collect(D)||D->TertiaryAbility!=ECRPickupKind::Ram){Fail(TEXT("third slot pickup"));return;}
        Stage=11;At=Now;
    }
    else if(Stage==11&&Now>At+.7f){Shot(TEXT("00-three-slots.png"));NextFrame=Now+.12;Key(EKeys::MiddleMouseButton);Stage=2;At=Now;}
    else if(Stage==2&&Now>At+.4f)
    {
        auto* R=ACRRamAbility::ForCar(Car.Get());if(!R||!R->IsArmed()||D->HeldAbility!=ECRPickupKind::Rocket||D->SecondaryAbility!=ECRPickupKind::Shield||D->TertiaryAbility!=ECRPickupKind::None){Fail(TEXT("middle mouse activation"));return;}
        Shot(TEXT("01-bumper.png"));NextFrame=Now+.12;Stage=3;At=R->BornAt;
    }
    else if(Stage==3&&Now>At+3.7f)
    {
        if(ACRRamAbility::ForCar(Car.Get())){Fail(TEXT("three second expiry"));return;}
        Target->SetActorLocationAndRotation(Car->GetActorLocation()+Car->GetActorForwardVector()*950,FRotator(0,180,0),false,nullptr,ETeleportType::TeleportPhysics);Target->ParkOnGround();Target->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Target->Collision->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
        D->StoreAbility(ECRPickupKind::Ram);Key(EKeys::Q);Stage=4;At=Now;
    }
    else if(Stage==4&&Now>At+.45f)
    {
        auto* R=ACRRamAbility::ForCar(Car.Get());if(!R||!R->IsArmed()||D->HeldAbility!=ECRPickupKind::Rocket||D->SecondaryAbility!=ECRPickupKind::Shield||D->TertiaryAbility!=ECRPickupKind::None){Fail(TEXT("Q activation"));return;}
        Before=Target->Health;Car->Collision->SetPhysicsLinearVelocity(Car->GetActorForwardVector()*1650);PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1));Stage=5;At=Now;
    }
    else if(Stage==5)
    {
        Car->SetDriveInput(1,0);auto* R=ACRRamAbility::ForCar(Car.Get());
        if(R&&R->HitAt>=0){if(Target->Health>Before-5){Fail(TEXT("ram did not damage target"));return;}Shot(TEXT("02-impact.png"));NextFrame=Now+.12;UE_LOG(LogTemp,Display,TEXT("CR_RAM_IMPACT damage=%.2f target_velocity=%s"),Before-Target->Health,*Target->GetVelocity().ToString());Stage=6;At=Now;}
        else if(Now>At+2.5f){UE_LOG(LogTemp,Display,TEXT("CR_RAM_MISS source=%s target=%s forward=%s hit=%.2f hp=%.1f"),*Car->GetActorLocation().ToString(),*Target->GetActorLocation().ToString(),*Car->GetActorForwardVector().ToString(),R?R->HitAt:-2,Target->Health);Fail(TEXT("sweep missed front collision"));return;}
    }
    else if(Stage==6&&Now>At+1.5f)
    {Car->SetDriveInput(0,0);UE_LOG(LogTemp,Display,TEXT("CR_RAM_QA_OK slots=3 middle_mouse=1 Q=1 expiry=3 hit=1 frames=%d"),Frame);Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>50&&Stage<99)Fail(TEXT("timeout"));
#endif
}

void CRRamNetQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    const bool bMirage=FParse::Param(FCommandLine::Get(),TEXT("CRMirageNetQA"));
    if(!bMirage&&!FParse::Param(FCommandLine::Get(),TEXT("CRRamNetQA")))return;
    if(PC->GetNetMode()==NM_Standalone)return;
    const auto Kind=bMirage?ECRPickupKind::MirageDecoys:ECRPickupKind::Ram;
    const TCHAR* Label=bMirage?TEXT("MIRAGE"):TEXT("RAM");
    auto* W=PC->GetWorld();auto* S=W->GetGameState<ACRGameState>();if(!S)return;const float Now=W->GetTimeSeconds();
    static int Stage=0;static float At=0;static TArray<TWeakObjectPtr<ACRDriver>> Players;
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_%s_NET_FAILED stage=%d %s"),Label,Stage,Why);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);};
    auto FindEffect=[&](ACRVehicle* Vehicle)->AActor*
    {
        if(!bMirage)return ACRRamAbility::ForCar(Vehicle);
        for(TActorIterator<ACRMirageDecoys> I(W);I;++I)
            if(I->GetOwner()==Vehicle&&I->DecoyCount()==3)return *I;
        return nullptr;
    };
    if(PC->HasAuthority())
    {
        if(Stage==0&&Now>8)
        {
            Players.Reset();for(TActorIterator<ACRDriver> I(W);I;++I)if(I->IsPlayerControlled())Players.Add(*I);if(Players.Num()<2)return;
            S->StartTime=Now;S->EndTime=Now+300;
            for(TActorIterator<ACRPowerup> I(W);I;++I)I->SetActorTickEnabled(false);
            for(int I=0;I<Players.Num();++I)
            {
                auto* D=Players[I].Get();if(D->Vehicle)D->ExitVehicle(false);
                auto* C=W->SpawnActor<ACRVehicle>(FVector(-3000+I*1500,1000,140),FRotator::ZeroRotator);C->Configure(bMirage?ECRVehicleKind::MirageCar:ECRVehicleKind::Nitro);C->ParkOnGround();C->bAlwaysRelevant=true;
                D->SetActorLocation(C->GetActorLocation()+FVector(0,280,60));if(!D->Enter(C)){Fail(TEXT("entry"));return;}
                D->HeldAbility=ECRPickupKind::Rocket;D->SecondaryAbility=ECRPickupKind::Shield;D->TertiaryAbility=Kind;
                D->TertiaryAbilityReady=D->SharedAbilityReady=0;D->ForceNetUpdate();
            }
            Stage=1;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_%s_NET_SERVER_READY players=%d"),Label,Players.Num());
        }
        else if(Stage==1)
        {
            int Ready=0;for(auto D:Players)if(D.IsValid()&&D->TertiaryAbility==ECRPickupKind::None&&D->HeldAbility==ECRPickupKind::Rocket&&D->SecondaryAbility==ECRPickupKind::Shield&&FindEffect(D->Vehicle))++Ready;
            if(Ready==Players.Num()){Stage=2;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_%s_NET_SERVER_OK slots=3 clients=2 replicated=1"),Label);}
        }
        else if(Stage==2&&Now>At+7){Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);}
    }
    else
    {
        auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D||!D->Vehicle)return;
        if(Stage==0&&D->TertiaryAbility==Kind)
        {PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MiddleMouseButton,IE_Pressed,1));PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MiddleMouseButton,IE_Released,0));Stage=1;At=Now;}
        else if(Stage==1)
        {
            const auto* Effect=FindEffect(D->Vehicle);
            int Visible=0;
            if(bMirage)
            {
                for(TActorIterator<ACRMirageDecoys> I(W);I;++I)if(I->VisibleDecoyCount()==3)++Visible;
            }
            else
            {
                for(TActorIterator<ACRRamAbility> I(W);I;++I)if(I->IsArmed())++Visible;
            }
            if(Effect&&D->TertiaryAbility==ECRPickupKind::None&&D->TertiaryAbilityReady>0&&Visible==2){Stage=2;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_%s_NET_VISIBLE own_and_rival=1"),Label);}
        }
        else if(Stage==2&&Now>At+3.7f)
        {
            if(FindEffect(D->Vehicle)||D->HeldAbility!=ECRPickupKind::Rocket||D->SecondaryAbility!=ECRPickupKind::Shield||D->TertiaryAbility!=ECRPickupKind::None){Fail(TEXT("expiry or inventory"));return;}
            Stage=99;UE_LOG(LogTemp,Display,TEXT("CR_%s_NET_CLIENT_OK input=MMB expiry=1 inventory=1"),Label);
        }
    }
    if(Now>60&&Now<60.1f&&Stage==1&&PC->HasAuthority())for(auto D:Players)if(D.IsValid())UE_LOG(LogTemp,Display,TEXT("CR_%s_NET_WAIT driver=%s car=%s held=%d second=%d third=%d effect=%s"),Label,*D->GetName(),*GetNameSafe(D->Vehicle),int(D->HeldAbility),int(D->SecondaryAbility),int(D->TertiaryAbility),*GetNameSafe(FindEffect(D->Vehicle)));
    if(Now>65&&Stage!=99)Fail(TEXT("timeout"));
#endif
}
