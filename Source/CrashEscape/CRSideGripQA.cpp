#include "CRGame.h"
#include "CRPickups.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Camera/CameraActor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"

// A continuous gameplay check: destruction -> automatic ejection -> F on a
// different driver's car. Never repositions or heals the player after the blast.
static void CRSideGripRescueQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    const float Now=W->GetTimeSeconds();
    static int Stage=0,Frame=0;static float At=0,NextFrame=0;
    static TWeakObjectPtr<ACRVehicle> Own,Target;static TWeakObjectPtr<ACRDriver> Rider;static TWeakObjectPtr<ACameraActor> Camera;
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_GRIP_RESCUE_FAILED stage=%d %s notice=%s"),Stage,Why,*D->PickupNotice);FPlatformMisc::RequestExitWithStatus(false,1);Stage=99;};
    auto Key=[&](){PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F,IE_Pressed,1));PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F,IE_Released,0));};
    auto Shot=[&](FString Name){FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/TEXT("QA/SideGripAccess-2026-10-15/rescue")/Name,true,false);};
    if(Stage==0&&Now>5)
    {
        auto* S=W->GetGameState<ACRGameState>();S->StartTime=Now;S->EndTime=Now+500;
        for(TActorIterator<ACRDriver> I(W);I;++I)if(I->bBot)I->SetActorTickEnabled(false);
        for(TActorIterator<ACRPowerup> I(W);I;++I)I->SetActorTickEnabled(false);
        D->ColorIndex=10;D->Refresh();
        Own=W->SpawnActor<ACRVehicle>(FVector(-3000,1200,130),FRotator::ZeroRotator);Own->Configure(ECRVehicleKind::Muscle);Own->ParkOnGround();
        D->SetActorLocation(Own->GetActorLocation()+FVector(0,280,60));D->GetCharacterMovement()->StopMovementImmediately();
        if(!D->Enter(Own.Get())){Fail(TEXT("initial entry"));return;}
        Rider=W->SpawnActor<ACRDriver>(FVector(-3000,-1000,150),FRotator::ZeroRotator);auto* AI=W->SpawnActor<AAIController>();AI->Possess(Rider.Get());Rider->ColorIndex=7;Rider->Refresh();
        Camera=W->SpawnActor<ACameraActor>();PC->SetViewTarget(Camera.Get());Stage=1;At=Now;
    }
    if(Camera.IsValid())
    {
        const FVector Focus=Stage<4?(Own->GetActorLocation()+D->GetActorLocation())*.5+FVector(0,0,80):Target->GetActorLocation()+FVector(0,70,65);
        const FVector Eye=Focus+(Stage<4?FVector(600,750,400):FVector(340,470,200));
        Camera->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());
    }
    if(Stage>0&&Stage<99&&Now>=NextFrame){NextFrame=Now+.06f;Shot(FString::Printf(TEXT("frames/frame-%04d.png"),Frame++));}
    if(Stage==1&&Now>At+.5f){Own->Damage(100000);Stage=2;At=Now;}
    else if(Stage==2&&Own->bBombShattered)
    {
        if(D->bDead||D->Vehicle){Fail(TEXT("automatic ejection"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_GRIP_RESCUE_EJECTED health=%.1f"),D->HumanHealth);Stage=3;At=Now;
    }
    else if(Stage==3&&D->GetCharacterMovement()->IsMovingOnGround())
    {
        if(D->bDead){Fail(TEXT("landing alive"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_GRIP_RESCUE_LANDED position=%s health=%.1f"),*D->GetActorLocation().ToString(),D->HumanHealth);
        Target=W->SpawnActor<ACRVehicle>(D->GetActorLocation()+FVector(0,-260,40),FRotator::ZeroRotator);Target->Configure(ECRVehicleKind::Nitro);Target->ParkOnGround();
        Rider->SetActorLocation(Target->GetActorLocation()+FVector(0,-280,80));
        if(!Rider->Enter(Target.Get())){Fail(TEXT("other driver entry"));return;}
        Stage=4;At=Now;
    }
    else if(Stage==4&&Now>At+.6f){Key();Stage=5;At=Now;}
    else if(Stage==5&&Now>At+.25f)
    {
        if(D->SideGrip.Car!=Target.Get()||Target->Driver!=Rider.Get()){Fail(TEXT("F after wreck"));return;}
        Target->Collision->SetPhysicsLinearVelocity(FVector(400,0,0));D->GripPreviousVelocity=Target->GetVelocity();Stage=6;At=Now;
        UE_LOG(LogTemp,Display,TEXT("CR_GRIP_RESCUE_ATTACHED occupied=1"));
    }
    else if(Stage==6&&Now>At+.65f)
    {
        if(D->SideGrip.Car!=Target.Get()){Fail(TEXT("moving carrier"));return;}
        Shot(TEXT("01-after-wreck-grip.png"));NextFrame=Now+.12f;Stage=7;At=Now;
    }
    else if(Stage==7&&Now>At+.25f){Key();Stage=8;At=Now;}
    else if(Stage==8&&Now>At+.2f)
    {
        if(D->SideGrip.Car||D->GetVelocity().Z<80){Fail(TEXT("F releases"));return;}Stage=9;At=Now;
    }
    else if(Stage==9&&Now>At+1.2f)
    {UE_LOG(LogTemp,Display,TEXT("CR_GRIP_RESCUE_OK auto_eject=1 no_manual_exit=1 no_player_reposition=1 input_F=1 occupied=1 moving=1 jump_off=1 frames=%d"),Frame);Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);}
    if(Now>55&&Stage<99)Fail(TEXT("timeout"));
#endif
}

void CRSideGripQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRSideGripQA")))return;
    if(FParse::Param(FCommandLine::Get(),TEXT("CRGripRescue"))){CRSideGripRescueQA(PC);return;}
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    const float Now=W->GetTimeSeconds();
    static int Stage=0,Frame=0;static float At=0,NextFrame=0;
    static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRDriver> Driver;static TWeakObjectPtr<ACameraActor> Camera;
    auto Fail=[](const TCHAR* Reason){UE_LOG(LogTemp,Error,TEXT("CR_GRIP_QA_FAILED %s"),Reason);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Key=[&](FKey K){PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Pressed,1));PC->InputKey(FInputKeyEventArgs::CreateSimulated(K,IE_Released,0));};
    const bool Left=FParse::Param(FCommandLine::Get(),TEXT("CRGripLeft"));const float Side=Left?-1.f:1.f;
    const bool Demo=FParse::Param(FCommandLine::Get(),TEXT("CRGripDemo"));
    const bool Own=FParse::Param(FCommandLine::Get(),TEXT("CRGripOwn"));
    int Kind=int(ECRVehicleKind::Muscle);FParse::Value(FCommandLine::Get(),TEXT("CRGripKind="),Kind);Kind=FMath::Clamp(Kind,0,13);
    auto Shot=[&](FString Name){FScreenshotRequest::RequestScreenshot(FPaths::ProjectDir()/(Own?TEXT("QA/SideGripAccess-2026-10-15"):TEXT("QA/SideGripPose-2026-10-15"))/FString::Printf(TEXT("%s%s-%d"),Demo?TEXT("demo-"):TEXT(""),Left?TEXT("left"):TEXT("right"),Kind)/Name,true,false);};
    if(Stage==0&&Now>5)
    {
        auto* S=W->GetGameState<ACRGameState>();S->StartTime=Now;S->EndTime=Now+500;
        for(TActorIterator<ACRDriver> I(W);I;++I)if(I->bBot)I->SetActorTickEnabled(false);
        for(TActorIterator<ACRPowerup> I(W);I;++I)I->SetActorTickEnabled(false);
        D->ColorIndex=10;D->Refresh();D->ProtectedUntil=0;
        Car=W->SpawnActor<ACRVehicle>(FVector(-3000,1200,130),FRotator::ZeroRotator);Car->Configure(ECRVehicleKind(Kind));Car->ParkOnGround();
        Driver=W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,-270,80),FRotator::ZeroRotator);auto* AI=W->SpawnActor<AAIController>();AI->Possess(Driver.Get());Driver->ColorIndex=7;Driver->Refresh();
        if(!Own&&!Driver->Enter(Car.Get())){Fail(TEXT("driver fixture"));return;}
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,Side*(Car->Collision->GetUnscaledBoxExtent().Y+85),60));D->GetCharacterMovement()->StopMovementImmediately();
        if(Own&&!D->Enter(Car.Get())){Fail(TEXT("own car entry"));return;}
        Camera=W->SpawnActor<ACameraActor>();PC->SetViewTarget(Camera.Get());
        if(auto* Mesh=D->GetMesh()->GetSkeletalMeshAsset())for(const auto& Bone:Mesh->GetRefSkeleton().GetRawRefBoneInfo())UE_LOG(LogTemp,Display,TEXT("CR_GRIP_BONE %s"),*Bone.Name.ToString());
        Stage=1;At=Now;
    }
    if(Car.IsValid()&&Camera.IsValid())
    {
        const FVector Target=Car->GetActorLocation()+FVector(0,Side*65,45),Eye=Target+FVector(330,Side*410,200);
        Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
    }
    if(((Stage>=(Demo?1:2)&&Stage<(Demo?7:99))||(Demo&&(Stage==19||Stage==20)))&&Now>=NextFrame)
    {
        NextFrame=Now+(Stage<6?.035f:.1f);Shot(FString::Printf(TEXT("frames/frame-%04d.png"),Frame++));
    }
    if(Stage==1&&Own&&Now>At+1)
    {Key(EKeys::F);Stage=19;At=Now;}
    else if(Stage==19&&Now>At+.35f)
    {
        if(D->Vehicle!=Car.Get()||!D->PickupNotice.Contains(TEXT("выйди"))){Fail(TEXT("in-car F explanation"));return;}
        Key(EKeys::E);
        Stage=20;At=Now;
    }
    else if((Stage==1&&!Own&&Now>At+1)||(Stage==20&&Now>At+.6f))
    {
        if(Own)
        {
            if(D->Vehicle||Car->Driver){Fail(TEXT("own car E exit"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_GRIP_OWN_EXIT position=%s"),*D->GetActorLocation().ToString());
        }
        Key(EKeys::F);Stage=2;At=Now;
    }
    else if(Stage==2&&Now>At+.25f)
    {
        if(D->SideGrip.Car!=Car.Get()){Fail(TEXT("F failed to grab"));return;}
        Car->Collision->SetPhysicsLinearVelocity(FVector(400,0,0));D->GripPreviousVelocity=Car->GetVelocity();
        UE_LOG(LogTemp,Display,TEXT("CR_GRIP_QA_ATTACHED own_exit=%d occupied=%d offset=%s"),Own,Car->Driver?1:0,*D->SideGrip.Anchor.ToString());Stage=3;At=Now;
    }
    else if(Stage==3&&Now>At+.5f)
    {
        if(D->SideGrip.Car!=Car.Get()){Fail(TEXT("grip lost during normal drive"));return;}
        if(D->SideGripPose)for(const TCHAR* Bone:{TEXT("pelvis"),TEXT("head"),TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("hand_l"),TEXT("hand_r"),TEXT("thigh_l"),TEXT("calf_l"),TEXT("foot_l"),TEXT("foot_r")})
            UE_LOG(LogTemp,Display,TEXT("CR_GRIP_POSE %s %s"),Bone,*Car->GetActorTransform().InverseTransformPosition(D->SideGripPose->GetBoneLocationByName(FName(Bone),EBoneSpaces::WorldSpace)).ToString());
        Shot(TEXT("01-side-grip.png"));NextFrame=Now+.2f;Stage=4;At=Now;
    }
    else if(Stage==4&&Now>At+.35f){Key(EKeys::F);Stage=5;At=Now;}
    else if(Stage==5&&Now>At+.18f)
    {
        if(D->SideGrip.Car||D->GetVelocity().Z<80){Fail(TEXT("F jump off"));return;}
        Shot(TEXT("02-jump-off.png"));NextFrame=Now+.2f;Stage=6;At=Now;
    }
    else if(Stage==6&&Now>At+1.8f)
    {
        Driver->ExitVehicle(true);Driver->SetActorLocation(Car->GetActorLocation()+FVector(0,-1200,150));Driver->SetActorTickEnabled(false);
        Car->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Car->Collision->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,280,60));D->GetCharacterMovement()->StopMovementImmediately();
        if(!D->Enter(Car.Get())){Fail(TEXT("enter escape-test car"));return;}
        PC->SetViewTarget(D);Car->Damage(100000);Stage=7;At=Now;
    }
    else if(Stage==7&&Now>At+.65f)
    {
        if(!Car->IsCritical()||D->Vehicle!=Car.Get()){Fail(TEXT("warning phase"));return;}
        Shot(TEXT("03-fire-warning.png"));NextFrame=Now+.2f;Key(EKeys::E);Stage=8;At=Now;
    }
    else if(Stage==8&&Now>At+.25f)
    {
        if(D->Vehicle){Fail(TEXT("E did not exit burning car"));return;}
        Shot(TEXT("04-manual-escape.png"));NextFrame=Now+.2f;PC->SetViewTarget(Camera.Get());Stage=9;At=Now;
    }
    else if(Stage==9&&Now>At+2)
    {
        if(!Car->bBombShattered||D->bDead){Fail(TEXT("escape explosion"));return;}
        Car=W->SpawnActor<ACRVehicle>(FVector(-3000,2800,130),FRotator::ZeroRotator);Car->Configure(ECRVehicleKind::Nitro);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,280,60));D->GetCharacterMovement()->StopMovementImmediately();D->ProtectedUntil=0;
        if(!D->Enter(Car.Get())){Fail(TEXT("auto-ejection car"));return;}
        Car->Damage(100000);Stage=10;At=Now;
    }
    else if(Stage==10&&Car->bBombShattered){Stage=12;At=Now;}
    else if(Stage==12&&Now>At+.22f)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_GRIP_EJECTION shattered=%d seated=%d dead=%d velocity=%s position=%s"),Car->bBombShattered,D->Vehicle?1:0,D->bDead,*D->GetVelocity().ToString(),*D->GetActorLocation().ToString());
        if(!Car->bBombShattered||D->Vehicle||D->bDead||D->GetVelocity().Z<100){Fail(TEXT("automatic ejection"));return;}
        Shot(TEXT("05-auto-ejection.png"));NextFrame=Now+.2f;Stage=11;At=Now;
    }
    else if(Stage==11&&Now>At+2)
    {UE_LOG(LogTemp,Display,TEXT("CR_GRIP_QA_OK input_F=1 side_ride=1 jump_off=1 input_E=1 warning=1 auto_eject=1 frames=%d"),Frame);FPlatformMisc::RequestExitWithStatus(false,0);Stage=99;}
    if(Now>65&&Stage<99){Fail(TEXT("timeout"));Stage=99;}
#endif
}
