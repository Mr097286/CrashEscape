#include "CRGame.h"
#include "CRArenaFeatures.h"
#include "CRMonkeyAssets.h"
#include "CRTrackProp.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void ACRController::GameplayQASmokeTick()
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRGameplayQA"))||bMenuMap)return;
    auto* D=Cast<ACRDriver>(GetPawn());if(!D)return;
    static int32 Stage=0;static float At=0,PeakSteer=0,PeakDrop=0,Health=0;
    struct FHandPose { FVector Left,Right; };
    static TArray<FHandPose> Poses;
    static float StrikeAt=-100.f;
    static double LeftTravel=0.,RightTravel=0.;
    static bool TookSwingShot=false;static TWeakObjectPtr<ACRVehicle> Car;static TWeakObjectPtr<ACRMonkey> Monkey;
    static TWeakObjectPtr<ACRDriver> Victim;
    const float Now=GetWorld()->GetTimeSeconds();
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_GAMEPLAY_QA_FAILED stage=%d %s"),Stage,Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Key=[&](FKey K,EInputEvent E){InputKey(FInputKeyEventArgs::CreateSimulated(K,E,E==IE_Released?0.f:1.f));};
    auto Shot=[](const TCHAR* Name)
    {
        FString Dir;
        FParse::Value(FCommandLine::Get(),TEXT("CRGameplayOutput="),Dir);
        if(Dir.IsEmpty())Dir=FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"));
        IFileManager::Get().MakeDirectory(*Dir,true);
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir,Name),true,false);
    };
    FActorSpawnParameters Spawn;Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if(Stage==0&&Now>2)
    {
        for(TActorIterator<AStaticMeshActor> It(GetWorld());It;++It)It->Destroy();
        for(TActorIterator<ACRArenaStation> It(GetWorld());It;++It)It->Destroy();
        for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)It->Destroy();
        // This fixed melee fixture predates the loose-tyre dressing at the
        // arena centre. Keep its pedestrian entry/attack corridor unobstructed.
        for(TActorIterator<ACRTrackProp> It(GetWorld());It;++It)if(It->GetActorLocation().Size2D()<1000)It->Destroy();
        auto* State=GetWorld()->GetGameState<ACRGameState>();State->EndTime=Now+3600;
        Car=GetWorld()->SpawnActor<ACRVehicle>(FVector(-2200,0,90),FRotator::ZeroRotator,Spawn);Car->Configure(ECRVehicleKind::Jumper);Car->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-310,35));
        if(!D->Enter(Car.Get())){Fail(TEXT("Entry"));return;}
        D->ProtectedUntil=0;ChaseYaw=160;ChasePitch=-12;bCameraReady=false;
        if(Car->Collision->GetCollisionResponseToChannel(ECC_Camera)!=ECR_Ignore){Fail(TEXT("Own hull blocks camera"));return;}
        Key(EKeys::W,IE_Pressed);At=Now;Stage=1;
    }
    if(Stage==1&&Now>At+1.6f)
    {
        if(D->GetVelocity().Size2D()<950){Fail(TEXT("Car failed to accelerate"));return;}
        Key(EKeys::D,IE_Pressed);Stage=2;At=Now;
    }
    if(Stage==2)
    {
        PeakSteer=FMath::Max(PeakSteer,FMath::Abs(Car->FrontSteerAngle));
        if(Now>At+.5f)
        {
            if(PeakSteer<3){Fail(TEXT("Front wheels did not steer"));return;}
            Key(EKeys::D,IE_Released);Key(EKeys::W,IE_Released);D->HeldAbility=ECRPickupKind::Jump;D->UseAbility(D->GetActorLocation());
            Stage=3;At=Now;
        }
    }
    if(Stage==3)
    {
        if(Now>At+.15f&&Car->GroundedWheels==0)
        {
            PeakDrop=FMath::Max(PeakDrop,-Car->WheelTravel[0]);
            const float Distance=FVector::Dist(D->Camera->GetComponentLocation(),Car->VisualRoot->GetComponentLocation());
            if(Distance<350){Fail(TEXT("Jump camera entered vehicle"));return;}
            if(FMath::Abs(D->Boom->GetComponentLocation().Z-(D->GetActorLocation().Z+110))>60){UE_LOG(LogTemp,Error,TEXT("CR_QA_CAMERA pivot=%.1f target=%.1f vz=%.1f delta=%.4f"),D->Boom->GetComponentLocation().Z,D->GetActorLocation().Z+110,D->GetVelocity().Z,GetWorld()->GetDeltaSeconds());Fail(TEXT("Vertical camera lag"));return;}
        }
        if(Now>At+.5f&&Now<At+.6f)Shot(TEXT("qa-jump-suspension.png"));
        if(Now>At+3&&Car->GroundedWheels>0)
        {
            if(PeakDrop<6){Fail(TEXT("No independent wheel droop"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_GAMEPLAY_QA_JUMP_OK steer=%.1f droop=%.1f camera_clear=1 landed=1"),PeakSteer,PeakDrop);
            D->ExitVehicle(false);Car->Destroy();D->GetCharacterMovement()->StopMovementImmediately();
            Car=GetWorld()->SpawnActor<ACRVehicle>(FVector(0,0,90),FRotator::ZeroRotator,Spawn);Car->Configure(ECRVehicleKind::Rocket);Car->ParkOnGround();
            D->SetActorLocation(Car->GetActorLocation()+FVector(0,-310,35));if(!D->Enter(Car.Get()))
            {
                FHitResult H;FCollisionQueryParams Q(SCENE_QUERY_STAT(QAVanEntry),false,D);Q.AddIgnoredActor(Car.Get());
                GetWorld()->LineTraceSingleByChannel(H,D->GetActorLocation(),Car->GetActorLocation()+FVector(0,0,40),ECC_Visibility,Q);
                UE_LOG(LogTemp,Error,TEXT("CR_QA_ENTRY_DETAILS seated=%d valid_previous=%d over=%d origin=%s car=%s blocker=%s"),D->Vehicle!=nullptr,IsValid(D->Vehicle),GetWorld()->GetGameState<ACRGameState>()->bOver,*D->GetActorLocation().ToString(),*Car->GetActorLocation().ToString(),*GetNameSafe(H.GetActor()));
                Fail(TEXT("Van entry"));return;
            }
            D->GetCharacterMovement()->StopMovementImmediately();
            // Start inside the normal 120 cm melee reach, measured from the
            // hull surface as in ThinkAI. No navigation or forced attack.
            const auto* Hull=Car->Collision.Get();
            // Stay clear of the front bumper and wheel assemblies. The centre
            // of the driver's side has an unobstructed path to the box.
            FVector Start=Hull->GetComponentLocation()-Hull->GetRightVector()*(Hull->GetScaledBoxExtent().Y+75.);
            Start.Z=Car->GetActorLocation().Z+16.;
            Monkey=GetWorld()->SpawnActor<ACRMonkey>(Start,FRotator(0,180,0),Spawn);
            if(!Monkey.IsValid()||!Monkey->GetMesh()->DoesSocketExist(TEXT("hand_L"))||
                !Monkey->GetMesh()->DoesSocketExist(TEXT("hand_R"))){Fail(TEXT("Missing monkey hand bones"));return;}
            if(!Monkey->GetController())Monkey->SpawnDefaultController();
            Monkey->AITarget=D;Health=Car->Health;
            ChaseYaw=80;ChasePitch=-10;ChaseZoom=850;bCameraReady=true;Stage=4;At=Now;
        }
    }
    if(Stage==4)
    {
        if(Monkey->Vehicle){Fail(TEXT("Nearby monkey ignored target and stole car"));return;}
        auto* Anim=Monkey->GetMesh()->GetSingleNodeInstance();
        if(Anim&&Anim->GetCurrentAsset()&&Anim->GetCurrentAsset()->GetPathName()==CRMonkeyAssets::Swipe)
        {
            // Compare poses from one swipe only. Actor travel and rotation,
            // spawn pose and the switch from idle cannot count as a swing.
            if(StrikeAt!=Monkey->AttackStartedAt)
            {
                StrikeAt=Monkey->AttackStartedAt;
                Poses.Reset();LeftTravel=RightTravel=0.;
            }
            else
            {
                const FHandPose Pose{
                    Monkey->GetMesh()->GetSocketTransform(TEXT("hand_L"),RTS_Actor).GetLocation(),
                    Monkey->GetMesh()->GetSocketTransform(TEXT("hand_R"),RTS_Actor).GetLocation()};
                for(const FHandPose& Previous:Poses)
                {
                    LeftTravel=FMath::Max(LeftTravel,FVector::Dist(Previous.Left,Pose.Left));
                    RightTravel=FMath::Max(RightTravel,FVector::Dist(Previous.Right,Pose.Right));
                }
                Poses.Add(Pose);
                if(!TookSwingShot&&Now-StrikeAt>.17f&&FMath::Max(LeftTravel,RightTravel)>30.)
                {
                    Shot(TEXT("qa-monkey-windup.png"));TookSwingShot=true;
                    return; // Capture the active swipe before replacing the van.
                }
            }
        }
        if(Car->Health<Health-5&&FMath::Max(LeftTravel,RightTravel)>30.)
        {
            UE_LOG(LogTemp,Display,TEXT("CR_GAMEPLAY_QA_MONKEY_OK surface_distance_attack=1 animated_swipe=1 poses=%d left_cm=%.1f right_cm=%.1f damage=%.1f"),Poses.Num(),LeftTravel,RightTravel,Health-Car->Health);
            D->ExitVehicle(false);D->SetActorLocation(FVector(-6000,0,110));Car->Destroy();Monkey->Destroy();
            Victim=GetWorld()->SpawnActor<ACRDriver>(FVector(0,0,105),FRotator::ZeroRotator,Spawn);Victim->ProtectedUntil=0;
            Monkey=GetWorld()->SpawnActor<ACRMonkey>(FVector(105,0,105),FRotator(0,180,0),Spawn);Monkey->AITarget=Victim.Get();
            Stage=5;At=Now;
        }
        else if(Now>At+8)
        {
            UE_LOG(LogTemp,Error,TEXT("CR_QA_SWIPE_DETAILS clip=%s strike=%.2f poses=%d left_cm=%.1f right_cm=%.1f damage=%.1f"),*GetNameSafe(Anim?Anim->GetCurrentAsset():nullptr),Monkey->AttackStartedAt,Poses.Num(),LeftTravel,RightTravel,Health-Car->Health);
            UE_LOG(LogTemp,Error,TEXT("CR_QA_RANGE controller=%s target=%s car=%s driver=%s monkey=%s dead=%d over=%d"),
                *GetNameSafe(Monkey->GetController()),*GetNameSafe(Monkey->AITarget.Get()),*Car->GetActorLocation().ToString(),
                *D->GetActorLocation().ToString(),*Monkey->GetActorLocation().ToString(),Monkey->bDead,GetWorld()->GetGameState<ACRGameState>()->bOver);
            Fail(TEXT("Monkey never completed animated hit against van"));return;
        }
    }
    if(Stage==5&&Victim->bDead)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_GAMEPLAY_QA_OK acceleration; steering; wheel droop; jump camera; landing; vehicle melee; foot melee"));
        FPlatformMisc::RequestExitWithStatus(false,0);Stage=6;
    }
    if(Now>45)Fail(TEXT("Timeout"));
#endif
}
