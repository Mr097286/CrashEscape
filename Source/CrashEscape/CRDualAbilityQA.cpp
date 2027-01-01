#include "CRGame.h"
#include "CRPickups.h"
#include "CRMysteryPickupQA.h"
#include "CRPassBomb.h"
#include "Camera/CameraActor.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"

void CRDualAbilityQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRDualAbilityQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACameraActor> View;
    auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_DUAL_QA_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Shot=[](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/DriveInventory-2026-10-13"),Name),true,false);};
    auto Press=[&](FKey Key){PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Pressed,1.f));};
    auto Release=[&](FKey Key){PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0.f));};
    if(Stage==0&&Now>5)
    {
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorTickEnabled(false);
        if(auto* S=W->GetGameState<ACRGameState>())S->EndTime=Now+500;
        if(D->Vehicle)D->ExitVehicle(false);
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(FVector(-2400,-1200,95),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-260,80));if(!D->Enter(Car.Get())){Fail(TEXT("enter"));return;}
        D->HeldAbility=D->SecondaryAbility=ECRPickupKind::None;D->AbilityReady=D->SecondaryAbilityReady=0;
        for(auto K:{ECRPickupKind::PassBomb,ECRPickupKind::Rocket})
        {auto* Orb=W->SpawnActor<ACRPowerup>(D->GetActorLocation(),FRotator::ZeroRotator,P);Orb->Kind=K;if(!Orb->Collect(D)){Fail(TEXT("pickup"));return;}Orb->Destroy();}
        if(ACRPassBomb::ForCar(Car.Get())){Fail(TEXT("premature mystery fuse"));return;}
        View=W->SpawnActor<ACameraActor>();const FVector Offset(-780,-1050,630);View->SetActorLocationAndRotation(Car->GetActorLocation()+Offset,(-Offset).Rotation());PC->SetViewTarget(View.Get());
        Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>1){Shot(TEXT("01-two-slots-question-rocket.png"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.4f){Press(EKeys::RightMouseButton);Stage=3;At=Now;}
    if(Stage==3&&Now-At>.15f)
    {
        Release(EKeys::RightMouseButton);
        if(D->HeldAbility!=ECRPickupKind::PassBomb||D->SecondaryAbility!=ECRPickupKind::None){Fail(TEXT("right mouse isolation"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_DUAL_QA_RMB_OK primary_question_preserved=1 secondary_fired=1"));
        CRSeedMysteryForQA(ECRPickupKind::Shield);Press(EKeys::LeftMouseButton);Stage=4;At=Now;
    }
    if(Stage==4&&Now-At>.15f)
    {
        Release(EKeys::LeftMouseButton);
        if(D->HeldAbility!=ECRPickupKind::Shield||Car->ShieldUntil>D->Time()){Fail(TEXT("left mouse reveals without auto-cast"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_DUAL_QA_LMB_OK revealed_same_slot=1 shield_not_cast=1"));Stage=5;At=Now;
    }
    if(Stage==5&&Now-At>.5f){D->StoreAbility(ECRPickupKind::Repair);Shot(TEXT("02-revealed-shield-repair.png"));Stage=6;At=Now;}
    if(Stage==6&&Now-At>.4f){Press(EKeys::LeftMouseButton);Stage=7;At=Now;}
    if(Stage==7&&Now-At>.15f)
    {
        Release(EKeys::LeftMouseButton);
        if(D->HeldAbility!=ECRPickupKind::None||D->SecondaryAbility!=ECRPickupKind::Repair||Car->ShieldUntil<=D->Time()){Fail(TEXT("left mouse casts selected only"));return;}
        Car->ShieldUntil=0;Car->Health=Car->MaxHealth()*.65f;D->StoreAbility(ECRPickupKind::PassBomb);Press(EKeys::RightMouseButton);Stage=8;At=Now;
    }
    if(Stage==8&&Now-At>.15f)
    {
        Release(EKeys::RightMouseButton);if(Car->Health<Car->MaxHealth()||D->SecondaryAbility!=ECRPickupKind::None){Fail(TEXT("manual repair"));return;}
        D->AbilityReady=0;CRSeedMysteryForQA(ECRPickupKind::PassBomb);Press(EKeys::LeftMouseButton);Stage=9;At=Now;
    }
    if(Stage==9&&Now-At>.2f)
    {
        Release(EKeys::LeftMouseButton);if(!ACRPassBomb::ForCar(Car.Get())||D->HeldAbility!=ECRPickupKind::None){Fail(TEXT("bomb on activation"));return;}
        Shot(TEXT("03-activated-mystery-fuse.png"));Stage=10;At=Now;
    }
    if(Stage==10&&Now-At>.4f){UE_LOG(LogTemp,Display,TEXT("CR_DUAL_QA_OK real_mouse_bindings=1 independent_slots=1 mystery_activation=1 repair=1"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=11;}
    if(Now>45&&Stage<11){Fail(TEXT("timeout"));Stage=11;}
#endif
}
