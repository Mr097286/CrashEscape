#include "CRGame.h"
#include "CRChaosAbilities.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/AudioComponent.h"
#include "CRPolishFX.h"
#include "CRArenaFeatures.h"

void ACRVehicle::OnRep_ReplicatedMovement()
{
    // The replicated timestamp drives the descent. A physics packet must not
    // move the observer back to the road or restart simulation mid-capture.
    if(IsTeleporting())return;
    Super::OnRep_ReplicatedMovement();
}
bool ACRVehicle::StartPortalTransit(FVector Center,FVector Normal,FVector Destination)
{
    if(!HasAuthority()||IsTeleporting()||IsPhasing()||Health<=0||!UsesRigidBody())return false;
    const auto* S=GetWorld()->GetGameState<ACRGameState>();if(!S||S->bOver||S->bLobby)return false;
    PortalState.Start=GetActorTransform();PortalState.Center=Center;PortalState.Normal=Normal.GetSafeNormal();
    PortalState.Destination=Destination;PortalState.Velocity=GetVelocity().GetClampedToMaxSize(6500);
    PortalState.Seconds=FCRPortalState::TimeForSpeed(FVector::VectorPlaneProject(PortalState.Velocity,PortalState.Normal).Size());
    PortalState.Started=S->GetServerWorldTimeSeconds();PortalState.Active=true;PortalState.Completed=false;
    PortalState.Depth=FMath::Max(320.f,float(VisibleVehicleBounds().Max.Z+WheelBottom()+100));
    TeleportImmuneUntil=PortalState.Started+PortalState.Seconds+5;TeleportDropExpires=0;
    CRChaos::ShakeMonkeys(this);SetDriveInput(0,0);GroundedWheels=0;ApplyPortalState();ForceNetUpdate();
    if(Driver){Driver->SetRecoveryHeld(false);Driver->PickupNotice=TEXT("Тёмный горизонт — погружение");Driver->PickupNoticeUntil=PortalState.Started+PortalState.Seconds;Driver->ForceNetUpdate();}
    return true;
}
void ACRVehicle::ApplyPortalState()
{
    if(PortalState.Active)
    {
        if(!bPortalFrozen)
        {
            PortalSavedCollision=uint8(bRigidBodyReady?Collision->GetCollisionEnabled():ECollisionEnabled::QueryAndPhysics);PortalSavedCabin=uint8(bRigidBodyReady?CabinCollision->GetCollisionEnabled():ECollisionEnabled::QueryAndPhysics);
            // ReplicatedMovement may already have disabled client simulation
            // before this RepNotify arrives. Captured rigid cars always restore it.
            bPortalSavedSim=true;bPortalFrozen=true;
            const auto* S=GetWorld()->GetGameState<ACRGameState>();
            if(S&&S->GetServerWorldTimeSeconds()-PortalState.Started<.25f)ACRFeedback::Sound(GetWorld(),PortalState.Center,TEXT("/Game/Audio/FX/SW_PortalEnter.SW_PortalEnter"),.7f);
            Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
            Collision->SetSimulatePhysics(false);Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);CabinCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            if(EngineAudio)EngineAudio->Stop();if(TyreAudio)TyreAudio->Stop();
        }
        // Initial replication may run before BeginPlay initializes the rigid body.
        if(Collision->IsSimulatingPhysics())Collision->SetSimulatePhysics(false);
        if(Collision->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if(CabinCollision->GetCollisionEnabled()!=ECollisionEnabled::NoCollision)CabinCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if(auto* Shell=FindComponentByTag<UStaticMeshComponent>(TEXT("CR_FleetShellCollision")))Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        return;
    }
    if(!bPortalFrozen)return; // A late join must not rewind an already released car.
    bPortalFrozen=false;
    FTransform End=PortalState.Start;
    if(PortalState.Completed){End.SetLocation(PortalState.Destination);End.SetRotation(FRotator(0,PortalState.Start.Rotator().Yaw,0).Quaternion());}
    SetActorTransform(End,false,nullptr,ETeleportType::TeleportPhysics);
    if(bBombShattered){RefreshBombWreck();return;}
    Collision->SetCollisionEnabled(ECollisionEnabled::Type(PortalSavedCollision));CabinCollision->SetCollisionEnabled(ECollisionEnabled::Type(PortalSavedCabin));
    Collision->SetSimulatePhysics(bPortalSavedSim);
    if(auto* Shell=FindComponentByTag<UStaticMeshComponent>(TEXT("CR_FleetShellCollision")))
    {Shell->SetCollisionEnabled(ECollisionEnabled::Type(PortalSavedCollision));if(bPortalSavedSim&&!Shell->IsWelded())Shell->WeldTo(Collision);}
    const FVector ExitDrift=CRChaos::PortalExitVelocity(PortalState.Velocity);
    if(bPortalSavedSim){CabinCollision->WeldTo(Collision);EnableRigidBody();Collision->SetEnableGravity(true);Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);Collision->SetPhysicsLinearVelocity(PortalState.Completed?ExitDrift:FVector::ZeroVector);Collision->WakeAllRigidBodies();}
    if(PortalState.Completed)ACRFeedback::Sound(GetWorld(),PortalState.Destination,TEXT("/Game/Audio/FX/SW_PortalExit.SW_PortalExit"),.6f);
    bCoasting=true;GroundedWheels=0;
    if(HasAuthority()&&PortalState.Completed){TeleportDropExpires=GetWorld()->GetTimeSeconds()+8;TeleportFallSpeed=0;bTeleportAirborne=false;}
    if(Driver){Driver->SetActorLocation(GetActorLocation()+FVector(0,0,102.15f-WheelBottom()),false,nullptr,ETeleportType::TeleportPhysics);Driver->ForceNetUpdate();}
}
void ACRVehicle::CancelPortalTransit()
{
    if(!HasAuthority()||!IsTeleporting())return;
    PortalState.Active=false;PortalState.Completed=false;ApplyPortalState();ForceNetUpdate();
}
void ACRVehicle::UpdatePortalTransit()
{
    if(!IsTeleporting())return;ApplyPortalState();
    const auto* S=GetWorld()->GetGameState<ACRGameState>();
    if(HasAuthority()&&(!S||S->bOver||Health<=0)){CancelPortalTransit();return;}
    const float Now=S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    const float A=FMath::Clamp((Now-PortalState.Started)/PortalState.Seconds,0.f,1.f);
    const FVector P=PortalState.PositionAt(Now-PortalState.Started);
    const FVector Travel=FVector::VectorPlaneProject(PortalState.Velocity,PortalState.Normal).GetSafeNormal();
    const FVector TiltAxis=Travel.IsNearlyZero()?PortalState.Start.GetRotation().GetRightVector():FVector::CrossProduct(PortalState.Normal,Travel).GetSafeNormal();
    const FQuat Tilt(TiltAxis,FMath::DegreesToRadians(20.f*FMath::Sin(A*PI)));
    SetActorLocationAndRotation(P,Tilt*PortalState.Start.GetRotation(),false,nullptr,ETeleportType::TeleportPhysics);
    if(HasAuthority()&&A>=1)
    {
        PortalState.Active=false;PortalState.Completed=true;ApplyPortalState();ForceNetUpdate();
        if(Driver){Driver->PickupNotice=TEXT("Телепорт! Приготовься к приземлению");Driver->PickupNoticeUntil=Now+2;Driver->ForceNetUpdate();}
    }
}

