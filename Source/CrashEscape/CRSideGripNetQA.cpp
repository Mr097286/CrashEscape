#include "CRGame.h"
#include "Components/BoxComponent.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"

void CRSideGripNetQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRSideGripNet")))return;
    auto* W=PC->GetWorld();if(PC!=W->GetFirstPlayerController())return;
    auto* S=W->GetGameState<ACRGameState>();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!S||!D)return;
    const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;
    auto Fail=[](const TCHAR* R){UE_LOG(LogTemp,Error,TEXT("CR_GRIP_NET_FAILED %s"),R);FPlatformMisc::RequestExitWithStatus(false,1);};
    if(Now>100){Fail(TEXT("timeout"));return;}
    if(W->GetNetMode()==NM_Client)
    {
        const bool Observer=FParse::Param(FCommandLine::Get(),TEXT("CRGripObserver"));
        auto Key=[&](FKey K){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Pressed,1));PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Released,0));};
        if(Stage==0){PC->ServerPlatformName(Observer?TEXT("GripObserver"):TEXT("GripRider"));Stage=1;At=Now;}
        if(Stage==1&&Now>At+3){PC->ServerPlatformName(Observer?TEXT("GripObserver"):TEXT("GripRider"));At=Now;}
        if(Observer)
        {
            if(Stage==1)for(TActorIterator<ACRDriver> I(W);I;++I)if(I->SideGrip.Car&&I->SideGrip.Car==D->Vehicle&&FVector::Dist(I->GetActorLocation(),I->SideGrip.Car->GetActorTransform().TransformPosition(I->SideGrip.Anchor))<30)
            {UE_LOG(LogTemp,Display,TEXT("CR_GRIP_NET_OBSERVER_OK visible_holder=1 follows_car=1"));Stage=2;break;}
            return;
        }
        if(Stage==1&&D->PickupNotice==TEXT("GripNetReady")&&D->ColorIndex==10)
        {
            // Wait for the initial server placement before evaluating input.
            ACRVehicle* Target=nullptr;for(TActorIterator<ACRVehicle> I(W);I;++I)if(I->Driver&&FVector::DistSquared2D(I->GetActorLocation(),FVector(-3000,1200,0))<FMath::Square(500.f)){Target=*I;break;}
            if(!Target)return;
            D->SetActorLocation(Target->GetActorLocation()+FVector(0,Target->Collision->GetUnscaledBoxExtent().Y+85,60),false,nullptr,ETeleportType::TeleportPhysics);D->GetCharacterMovement()->StopMovementImmediately();Stage=2;At=Now;
        }
        if(Stage==2&&Now>At+.7f){Key(EKeys::F);Stage=3;At=Now;}
        if(Stage==3&&D->SideGrip.Car){Stage=4;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_GRIP_NET_OWNER_ATTACHED"));}
        if(Stage==4&&Now>At+.7f){Key(EKeys::F);Stage=5;At=Now;}
        if(Stage==5&&Now>At+.35f&&!D->SideGrip.Car&&D->GetCharacterMovement()->MovementMode!=MOVE_None)
        {UE_LOG(LogTemp,Display,TEXT("CR_GRIP_NET_OWNER_RELEASED"));Stage=6;}
        if(Stage==6&&D->Vehicle&&D->Vehicle->IsCritical())
        {if(D->Vehicle->CriticalExplodesAt-D->Time()<.7f){Fail(TEXT("late critical warning"));return;}Key(EKeys::E);Stage=7;At=Now;}
        if(Stage==7&&!D->Vehicle&&Now>At+.25f){UE_LOG(LogTemp,Display,TEXT("CR_GRIP_NET_OWNER_ESCAPE_OK"));Stage=8;}
        if(Stage==8&&D->PickupNotice==TEXT("GripNetDone")){UE_LOG(LogTemp,Display,TEXT("CR_GRIP_NET_CLIENT_OK"));Stage=9;}
        return;
    }
    static TWeakObjectPtr<ACRDriver> Rider,Observer;static TWeakObjectPtr<ACRVehicle> C;
    if(Stage==0)
    {
        for(TActorIterator<ACRDriver> I(W);I;++I)if(I->IsPlayerControlled())
        {const FString N=CRMatchRoster::NameFor(*I);if(N==TEXT("GripRider"))Rider=*I;if(N==TEXT("GripObserver"))Observer=*I;}
        if(!Rider.IsValid()||!Observer.IsValid())return;
        S->StartTime=Now;S->EndTime=Now+300;
        C=W->SpawnActor<ACRVehicle>(FVector(-3000,1200,130),FRotator::ZeroRotator);C->Configure(ECRVehicleKind::Muscle);C->ParkOnGround();
        Observer->SetActorLocation(C->GetActorLocation()+FVector(0,-280,70));if(!Observer->Enter(C.Get())){Fail(TEXT("observer car entry"));return;}
        Rider->ColorIndex=10;Rider->Refresh();Rider->SetActorLocation(C->GetActorLocation()+FVector(0,C->Collision->GetUnscaledBoxExtent().Y+85,60),false,nullptr,ETeleportType::TeleportPhysics);Rider->GetCharacterMovement()->StopMovementImmediately();
        Rider->PickupNotice=TEXT("GripNetReady");Rider->PickupNoticeUntil=Now+90;Rider->ForceNetUpdate();C->ForceNetUpdate();Stage=1;At=Now;
    }
    if(Stage==1&&Rider->SideGrip.Car==C.Get())
    {C->Collision->SetPhysicsLinearVelocity(FVector(300,0,0));Rider->GripPreviousVelocity=C->GetVelocity();UE_LOG(LogTemp,Display,TEXT("CR_GRIP_NET_SERVER_ATTACHED"));Stage=2;At=Now;}
    if(Stage==2&&!Rider->SideGrip.Car&&Now>At+.3f){Stage=3;At=Now;}
    if(Stage==3&&Now>At+1.5f)
    {
        Observer->ExitVehicle(true);Observer->SetActorLocation(C->GetActorLocation()+FVector(0,-1600,140));
        C->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);C->Collision->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
        Rider->SetActorLocation(C->GetActorLocation()+FVector(0,280,70),false,nullptr,ETeleportType::TeleportPhysics);Rider->GetCharacterMovement()->StopMovementImmediately();
        if(!Rider->Enter(C.Get())){Fail(TEXT("escape fixture"));return;}
        C->Damage(100000);Stage=4;At=Now;
    }
    if(Stage==4&&C->bBombShattered)
    {
        if(Rider->Vehicle||Rider->bDead){Fail(TEXT("network escape state"));return;}
        Rider->PickupNotice=TEXT("GripNetDone");Rider->PickupNoticeUntil=Now+30;Rider->ForceNetUpdate();Stage=5;At=Now;
    }
    if(Stage==5&&Now>At+4){UE_LOG(LogTemp,Display,TEXT("CR_GRIP_NET_SERVER_OK"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=99;}
#endif
}
