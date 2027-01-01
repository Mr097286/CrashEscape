#include "CRGame.h"
#include "CRMovement.h"
#include "CRSpringArm.h"
#include "CRRearView.h"
#include "GameFramework/PlayerInput.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"

void ACRController::UpdateMovement(float Delta)
{
    auto* Driver=Cast<ACRDriver>(GetPawn());if(!Driver)return;
    if(auto* Move=Cast<UCRMovement>(Driver->GetCharacterMovement()))
        Move->bWantsSprint=!Menu.IsValid()&&!bUICursor&&!Driver->Vehicle&&!Driver->bDead&&(IsInputKeyDown(EKeys::LeftShift)||IsInputKeyDown(EKeys::RightShift));
    if(Driver->SideGrip.Car){Path.Empty();PendingVehicle.Reset();return;}
    const bool Steering=Driver->Vehicle && !Driver->bDead;
    if(Steering!=bRequestedSteering)
    {
        SteeringYaw=Driver->GetActorRotation().Yaw;bRequestedSteering=Steering;
        Driver->bSteeringControls=Steering;Driver->Refresh();Driver->SetSteeringControls(Steering);
    }
    if(Steering&&Driver->Vehicle->UsesRigidBody())
    {
        Path.Empty();PendingVehicle.Reset();
        const bool Block=Menu.IsValid()||bUICursor;
        float Wheel=RightInput;
        // The engine has already applied the configured left-stick dead zone.
        // A user mapping on Right already contributes this axis, so do not sum it twice.
        const float Stick=GetInputAnalogKeyState(EKeys::Gamepad_LeftX);
        if(!Block&&PlayerInput&&FMath::Abs(Stick)>.015f)
        {
            static const FName RightAxis(TEXT("Right"));
            const bool Mapped=PlayerInput->GetKeysForAxis(RightAxis).ContainsByPredicate(
                [](const FInputAxisKeyMapping& Entry){return Entry.Key==EKeys::Gamepad_LeftX;});
            if(!Mapped)Wheel+=Stick;
        }
        Wheel=Block?0.f:FMath::Clamp(Wheel,-1.f,1.f);
        Driver->Vehicle->SetDriveInput(Block?0:ForwardInput,Wheel);
        Driver->Vehicle->bHandbrake=!Block&&IsInputKeyDown(EKeys::SpaceBar);
        Driver->DriveVehicle(Block?0:ForwardInput,Wheel,Driver->Vehicle->bHandbrake);
        return;
    }
    if(Menu.IsValid()||bUICursor||Driver->bDead||Driver->Time()<Driver->StaggerUntil)return;
    if(FMath::Abs(ForwardInput)+FMath::Abs(RightInput)>.01f){Path.Empty();PendingVehicle.Reset();++PathSerial;}
    if(Steering)
    {
        const FVector Heading=FRotator(0,SteeringYaw,0).Vector();
        const float SignedSpeed=FVector::DotProduct(Driver->GetVelocity(),Heading);
        const float Speed=FMath::Abs(SignedSpeed);
        const float Agility=Driver->Vehicle->Kind==ECRVehicleKind::Bike?1.2f:Driver->Vehicle->Kind==ECRVehicleKind::Shield?.72f:Driver->Vehicle->Kind==ECRVehicleKind::Magnet?.82f:1.f;
        const float TurnRate=Agility*FMath::Lerp(105.f,57.f,FMath::Clamp(Speed/1800.f,0.f,1.f));
        SteeringYaw=FRotator::NormalizeAxis(SteeringYaw+RightInput*TurnRate*Delta*FMath::Clamp(Speed/250.f,0.f,1.f)*(SignedSpeed<0?-1:1));
        SetControlRotation(FRotator(0,SteeringYaw,0));
        Driver->AddMovementInput(FRotator(0,SteeringYaw,0).Vector(),ForwardInput);
    }
    else
    {
        const float Yaw=Driver->Boom->GetComponentRotation().Yaw;
        const FRotationMatrix Basis(FRotator(0,Yaw,0));
        Driver->AddMovementInput(Basis.GetUnitAxis(EAxis::X),ForwardInput);
        Driver->AddMovementInput(Basis.GetUnitAxis(EAxis::Y),RightInput);
    }
}
void ACRController::UpdateCamera(float Delta)
{
    auto* Driver=Cast<ACRDriver>(GetPawn());if(!Driver)return;
    ACRDriver* Subject=Driver;
    const bool ShowRunover=Driver->bDead&&Driver->LastDamageReason==TEXT("Сбит машиной")&&Driver->Time()<Driver->DamageNoticeUntil;
    if(Driver->bDead&&!ShowRunover)
    {
        // Stay in third person after elimination, following a surviving participant.
        if(!CameraDriver.IsValid()||CameraDriver->bDead||CameraDriver->IsA<ACRMonkey>())SelectSpectator();
        if(CameraDriver.IsValid()&&!CameraDriver->bDead)Subject=CameraDriver.Get();
    }
    const float Step=FMath::Min(Delta,.15f);
    auto Alpha=[Step](float Speed){return 1-FMath::Exp(-Speed*Step);};
    const bool Changed=!bCameraReady||CameraDriver!=Subject;
    if(Changed)
    {
        CameraDriver=Subject;ChaseFocus=Subject->GetActorLocation()+FVector(0,0,Subject->Vehicle?110:45);
        ChaseYaw=Subject->GetActorRotation().Yaw;ChasePitch=-18;SmoothSpeed=0;LookAhead=FVector::ZeroVector;bCameraReady=true;
    }
    const bool FreeLook=!Menu.IsValid()&&!bUICursor;
    if(FreeLook!=bFreeLookApplied)ApplyCameraInputMode();
    const ACRVehicle* Vehicle=Subject->Vehicle.Get();
    const FVector Velocity=Vehicle&&Vehicle->UsesRigidBody()?Vehicle->GetVelocity():Subject->GetVelocity();
    SmoothSpeed=FMath::Lerp(SmoothSpeed,float(Velocity.Size2D()),Alpha(5));
    if(Vehicle)
    {
        // The seated driver catches up in PostPhysics. Use the same chassis
        // anchor as the arm here, including all three axes during a portal.
        const FVector Centre=Vehicle->IsTeleporting()?Vehicle->PortalState.Start.GetLocation():Vehicle->GetActorLocation();
        LookAhead=FVector::ZeroVector;
        ChaseFocus=Centre+FVector(0,0,102.15f-Vehicle->WheelBottom()+110.f);
    }
    else
    {
        LookAhead=FMath::Lerp(LookAhead,(Velocity*.12).GetClampedToMaxSize2D(100),Alpha(6));LookAhead.Z=0;
        const FVector Target=Subject->GetActorLocation()+FVector(0,0,45)+LookAhead;
        ChaseFocus=FVector::DistSquared(ChaseFocus,Target)>FMath::Square(1200.f)
            ?Target:FMath::Lerp(ChaseFocus,Target,Alpha(12));
        ChaseFocus.Z=Target.Z;
    }
    // Leave room for the second half of a highway acceleration.
    const float SpeedFraction=Vehicle?
        .62f*FMath::SmoothStep(0.f,1650.f,SmoothSpeed)+.38f*FMath::SmoothStep(1350.f,4200.f,SmoothSpeed):
        FMath::Clamp(SmoothSpeed/1600.f,0.f,1.f);
    const float Distance=ChaseZoom*(Subject->Vehicle||Subject->SideGrip.Car?1.f:.6f)+SpeedFraction*120;
    auto* Boom=Driver->Boom.Get();
    if(Changed)Boom->bIsCameraFixed=false;
    if(auto* Follow=Cast<UCRSpringArm>(Boom)){Follow->FollowTarget=Subject;Follow->FollowHeight=Subject->Vehicle?110.f:45.f;}
    Boom->TargetArmLength=Changed?Distance:FMath::Lerp(Boom->TargetArmLength,Distance,Alpha(8));
    if(Changed)ContactCamera=FCRContactCamera{};
    ContactCamera.Step(Delta);
    const FRotator Jolt=ContactCamera.Rotation(Menu.IsValid()?0.f:CameraShakeAmount);
    // Rear view is a lens override only. The player's stored world-space
    // orbit survives a turn while held, and returns with no half-turn sweep.
    const FRotator Before=Boom->GetComponentRotation();
    auto* Arm=Cast<UCRSpringArm>(Boom);
    const bool Rear=Arm&&FreeLook&&!Driver->bDead&&IsValid(Vehicle)&&CRRearView::Held(*this);
    const bool Cut=Arm&&CRRearView::Switch(*this,Arm->bRearView,Rear);
    if(Cut)Boom->bIsCameraFixed=false;
    const bool Tilted=Rear&&(Vehicle->GetActorUpVector().Z<.48||Vehicle->GetActorForwardVector().SizeSquared2D()<.29);
    const double RearYaw=Rear&&!Tilted?Vehicle->GetActorRotation().Yaw+180.:
                         (Cut?ChaseYaw+180.:Before.Yaw);
    const FRotator Rotation((Rear?-14.f:ChasePitch)+Jolt.Pitch,Rear?RearYaw:ChaseYaw,Jolt.Roll);
    // Exponential damping has the same settling time at 30 and 120 FPS.
    const float Blend=Alpha(26);
    const FRotator Smoothed(Before.Pitch+FMath::FindDeltaAngleDegrees(Before.Pitch,Rotation.Pitch)*Blend,
        Before.Yaw+FMath::FindDeltaAngleDegrees(Before.Yaw,Rotation.Yaw)*Blend,Rotation.Roll);
    Boom->SetWorldRotation(Changed||Cut?Rotation:Smoothed);
    Boom->SetWorldLocation(ChaseFocus);Boom->bDoCollisionTest=true;
    const bool Boost=Subject->Vehicle&&Subject->Time()<Subject->BoostUntil;
    Driver->Camera->SetFieldOfView(FMath::Lerp(Driver->Camera->FieldOfView,CRPresentation::Current().FOV+(Vehicle?8.5f:6.f)*SpeedFraction+(Boost?5:0),Alpha(5)));
}

namespace
{
    bool RearLookLocked(const ACRController& Controller)
    {
        const auto* Driver=Cast<ACRDriver>(Controller.GetPawn());
        if(!Driver||!Driver->Vehicle||Driver->bDead)return false;
        const auto* Arm=Cast<UCRSpringArm>(Driver->Boom.Get());
        return CRRearView::Held(Controller)||(Arm&&Arm->bRearView);
    }
}

void ACRController::LookHorizontal(float Value)
{
    if(!Menu.IsValid()&&!bUICursor&&!RearLookLocked(*this))ChaseYaw=FRotator::NormalizeAxis(ChaseYaw+Value*.16f*CRPresentation::Current().MouseSensitivity);
}
void ACRController::LookVertical(float Value)
{
    if(!Menu.IsValid()&&!bUICursor&&!RearLookLocked(*this))ChasePitch=FMath::Clamp(ChasePitch+Value*.16f*CRPresentation::Current().MouseSensitivity*(CRPresentation::Current().InvertY?-1.f:1.f),-60.f,20.f);
}
bool ACRController::AimTrace(FHitResult& Hit,FVector& Target) const
{
    auto* Driver=Cast<ACRDriver>(GetPawn());if(!Driver)return false;
    FVector Start;FRotator Rotation;GetPlayerViewPoint(Start,Rotation);
    Target=Start+Rotation.Vector()*7800;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(CRAim),false,Driver);if(Driver->Vehicle)Params.AddIgnoredActor(Driver->Vehicle);
    const bool Found=GetWorld()->LineTraceSingleByChannel(Hit,Start,Target,ECC_Visibility,Params);
    if(Found)Target=Hit.ImpactPoint;
    return Found;
}
