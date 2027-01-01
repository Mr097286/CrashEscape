#include "CRCombatAbilities.h"
#include "CRDriveProfiles.h"
#include "Components/BoxComponent.h"

bool ACRCombatEffect::TrySpring(ACRVehicle* C,const FVector& Previous)
{
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(!HasAuthority()||Kind!=ECRPickupKind::SpringTrap||TriggeredAt>=0||Age()<.35f||Age()>=18||!State||State->bOver||State->bLobby||State->bWaitingForHost||!C||C->Health<=0||C->IsPhasing()||C->IsTeleporting()||!C->UsesRigidBody())return false;
    const FVector Up=GetActorUpVector(),Velocity=C->GetVelocity();
    if(FVector::DotProduct(C->GetActorUpVector(),Up)<.3f||FVector::DotProduct(Velocity,Up)>450)return false;
    const FTransform Frame=GetActorTransform();const FVector Travel=C->GetActorLocation()-Previous;
    // Sweep real tyre contact patches through the plate, including between frames.
    // Chassis overlap alone must not trigger a plate beside or below the tyres.
    const FBox Plate(FVector(-153,-143,-42),FVector(153,143,82));
    const float ContactWindow=28.f/FMath::Max(28.f,float(Travel.Size()));
    float First=2;FVector Starts[4],Ends[4];float Entries[4]={};bool Valid[4]={};
    for(int W=0;W<C->WheelCount();++W)
    {
        if(C->Kind!=ECRVehicleKind::Hover&&(C->HasJumpKartModel()?(C->DetachedModules&(1u<<(W+2)))!=0:C->IsMechanicalWheelMissing(W)))continue;
        const FVector Foot=C->GetActorTransform().TransformPosition(C->PhysicsContact(W));
        Starts[W]=Frame.InverseTransformPosition(Foot-Travel);Ends[W]=Frame.InverseTransformPosition(Foot);
        const FVector Delta=Ends[W]-Starts[W];float Enter=0,Leave=1+ContactWindow;bool Hit=true;
        for(int Axis=0;Axis<3;++Axis)
        {
            if(FMath::Abs(Delta[Axis])<.001){if(Starts[W][Axis]<Plate.Min[Axis]||Starts[W][Axis]>Plate.Max[Axis])Hit=false;continue;}
            float A=(Plate.Min[Axis]-Starts[W][Axis])/Delta[Axis],B=(Plate.Max[Axis]-Starts[W][Axis])/Delta[Axis];if(A>B)Swap(A,B);
            Enter=FMath::Max(Enter,A);Leave=FMath::Min(Leave,B);if(Enter>Leave)Hit=false;
        }
        if(Hit){Entries[W]=Enter;Valid[W]=true;if(Enter<=1)First=FMath::Min(First,Enter);}
    }
    if(First>1)return false;
    // The first axle/corner loads the spring. Close contacts share the impulse;
    // tyres arriving much later do not cancel the off-centre hit.
    FVector LocalContact=FVector::ZeroVector;int Contacts=0;
    // Share contacts within 28 cm, including arrivals just beyond this frame.
    // First still requires a real contact inside the current sweep.
    for(int W=0;W<C->WheelCount();++W)if(Valid[W]&&Entries[W]<=First+ContactWindow)
    {LocalContact+=FMath::Lerp(Starts[W],Ends[W],First);++Contacts;}
    if(!Contacts)return false;LocalContact/=Contacts;
    LocalContact.X=FMath::Clamp(LocalContact.X,-135.,135.);LocalContact.Y=FMath::Clamp(LocalContact.Y,-125.,125.);
    LocalContact.Z=30;
    const FVector Contact=Frame.TransformPosition(LocalContact);
    FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(SpringContactCover),false,this);Q.AddIgnoredActor(C);if(C->Driver)Q.AddIgnoredActor(C->Driver);
    if(GetWorld()->LineTraceSingleByObjectType(Hit,GetActorLocation()+Up*60,C->GetActorLocation(),FCollisionObjectQueryParams(ECC_WorldStatic),Q))return false;
    TriggeredAt=State->GetServerWorldTimeSeconds();ForceNetUpdate();
    if(TriggeredAt<C->ShieldUntil){C->ShieldImpact(Contact);return true;}

    const float Speed=FVector::VectorPlaneProject(Velocity,Up).Size();
    const float Fast=FMath::SmoothStep(350.f,2200.f,Speed),Mass=C->Collision->GetMass();
    const float Launch=FMath::Clamp(1540.f*FMath::Pow(1100.f/FMath::Max(1.f,Mass),.10f),1460.f,1650.f);
    const FVector DeltaV=Up*FMath::Max(0.f,Launch-FVector::DotProduct(Velocity,Up));
    // Account for where the chassis was when the swept contact occurred.
    const FVector CarAtHit=FMath::Lerp(Previous,C->GetActorLocation(),First);
    const FVector Lever=Contact-(C->Collision->GetCenterOfMass()+CarAtHit-C->GetActorLocation());
    const FQuat MassRotation=C->GetActorQuat()*C->Collision->BodyInstance.GetMassSpaceLocal().GetRotation();
    const FVector Inertia=C->Collision->GetInertiaTensor().ComponentMax(FVector(1));
    const FVector FullSpin=MassRotation.UnrotateVector(FVector::CrossProduct(Lever,DeltaV*Mass))/Inertia;
    // Suspension spreads most of the load into the chassis; the remainder
    // acts at the tyre patch. Cap added spin, never overwrite existing rotation.
    const float Coupling=FMath::Min(.10f+.18f*Fast,FMath::Lerp(.55f,3.6f,Fast)/FMath::Max(.001f,float(FullSpin.Size())));
    C->bCoasting=true;C->Collision->SetEnableGravity(true);C->Collision->WakeAllRigidBodies();
    C->Collision->AddImpulse(DeltaV*(1-Coupling),NAME_None,true);
    C->Collision->AddImpulseAtLocation(DeltaV*(Mass*Coupling),C->Collision->GetCenterOfMass()+Lever);
    // Small plate friction also produces yaw on glancing / sideways entries.
    const FVector Slip=FVector::VectorPlaneProject(C->Collision->GetPhysicsLinearVelocityAtPoint(C->Collision->GetCenterOfMass()+Lever),Up);
    C->Collision->AddImpulseAtLocation(-Slip.GetClampedToMaxSize(140.f)*(.12f*Mass),C->Collision->GetCenterOfMass()+Lever);
    C->SpringFlightUntil=TriggeredAt+3.f;C->ForceNetUpdate();
    return true;
}


