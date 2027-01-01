#include "CRChaosAbilities.h"
#include "Components/BoxComponent.h"

// Attraction is a force on the existing chassis. The usual collision solver,
// tyre response and controls keep working until the car reaches the aperture.
void ACRRoadTrap::PullNearbyVehicle(ACRVehicle* C)
{
    const auto* S=GetWorld()->GetGameState<ACRGameState>();
    const float Now=S?S->GetServerWorldTimeSeconds():GetWorld()->GetTimeSeconds();
    if(!HasAuthority()||Kind!=ECRPickupKind::Teleport||!S||S->bLobby||S->bOver||S->bWaitingForHost||
       !IsValid(C)||!C->Collision)return;
    const FVector P=GetActorLocation(),N=GetActorUpVector(),Center=C->Collision->GetComponentLocation();
    const FVector Inward=FVector::VectorPlaneProject(P-Center,N);
    // Measure from the nearest edge of the oriented chassis, not just its pivot:
    // a nose or corner entering the rim must feel the same pull as a side panel.
    const FQuat Q=C->Collision->GetComponentQuat();
    const FVector Local=Q.UnrotateVector(Inward),E=C->Collision->GetScaledBoxExtent();
    const FVector Nearest=Center+Q.RotateVector(FVector(FMath::Clamp(Local.X,-E.X,E.X),FMath::Clamp(Local.Y,-E.Y,E.Y),0));
    const float EdgeDistance=FVector::VectorPlaneProject(Nearest-P,N).Size();
    constexpr float PullRadius=560.f,VisibleRadius=370.f;
    const bool InField=EdgeDistance<PullRadius&&FMath::Abs(FVector::DotProduct(Center-P,N))<=220;
    // The owner starts inside the fringe. Once clear of it, the car can be pulled on return.
    if(PortalDeployerInField.Get()==C)
    {
        if(!InField)PortalDeployerInField.Reset();
        return;
    }
    if(!InField||Inward.IsNearlyZero()||Now-BornAt<.35f||Now-BornAt>=18.f||
       C->Health<=0||!C->UsesRigidBody()||C->IsTeleporting()||C->IsPhasing()||!C->GroundedWheels||
       Now<C->ShieldUntil||Now<C->TeleportImmuneUntil||!C->Collision->IsSimulatingPhysics())return;
    FHitResult Hit;FCollisionQueryParams Query(SCENE_QUERY_STAT(PortalAttractionSight),false,this);Query.AddIgnoredActor(C);
    if(GetWorld()->LineTraceSingleByObjectType(Hit,P+N*70,Center,FCollisionObjectQueryParams(ECC_WorldStatic),Query))return;
    const float Strength=FMath::SmoothStep(0.f,1.f,FMath::Clamp((PullRadius-EdgeDistance)/(PullRadius-VisibleRadius),0.f,1.f));
    const FVector Direction=Inward.GetSafeNormal();
    const float RadialSpeed=FVector::DotProduct(C->Collision->GetPhysicsLinearVelocity(),Direction);
    // Keep the original footprint soft at its fringe. Both headroom and
    // force increase toward the mouth, with the same acceleration for all
    // chassis masses. An already faster pass keeps its speed and steering.
    const float TargetSpeed=FMath::Lerp(900.f,1410.f,Strength);
    const float MaxPull=FMath::Lerp(4000.f,7300.f,Strength);
    const float Acceleration=Strength*FMath::Clamp((TargetSpeed-RadialSpeed)*7.5f,0.f,MaxPull);
    if(Acceleration<=0)return;
    if(!C->bCoasting){C->bCoasting=true;C->ForceNetUpdate();}
    C->Collision->SetEnableGravity(true);C->Collision->WakeAllRigidBodies();
    C->Collision->AddForce(Direction*Acceleration,NAME_None,true);
}
