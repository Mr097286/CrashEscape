#include "CRSpringArm.h"
#include "GameFramework/Actor.h"
#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "Engine/World.h"
void UCRSpringArm::UpdateDesiredArmLocation(bool bTrace,bool bLocationLag,bool bRotationLag,float DeltaTime)
{
    auto* Driver=Cast<ACRDriver>(FollowTarget.Get());
    const auto* Car=Driver?Driver->Vehicle.Get():nullptr;
    if(!IsValid(Car))
    {
        if(FollowTarget.IsValid())
        {
            FVector P=GetComponentLocation();
            P.Z=FollowTarget->GetActorLocation().Z+FollowHeight;
            SetWorldLocation(P);
        }
        Super::UpdateDesiredArmLocation(bTrace,bLocationLag,bRotationLag,DeltaTime);
        return;
    }

    // Physics can move the car after PlayerTick, particularly on launch and
    // landing. Keep the orbit world-up even if the body pitches or rolls.
    const FVector Centre=Car->IsTeleporting()?Car->PortalState.Start.GetLocation():Car->GetActorLocation();
    SetWorldLocation(Centre+FVector(0,0,102.15f-Car->WheelBottom()+FollowHeight));
    if(!bTrace||TargetArmLength<=0.f||!GetWorld())
    {
        Super::UpdateDesiredArmLocation(false,bLocationLag,bRotationLag,DeltaTime);
        return;
    }

    FCollisionQueryParams Params(SCENE_QUERY_STAT(CRChaseCamera),false,GetOwner());
    Params.AddIgnoredActor(Driver);
    Params.AddIgnoredActor(Car);
    const auto Sphere=FCollisionShape::MakeSphere(FMath::Max(1.f,ProbeSize));
    const auto Sweep=[&](const FVector& From,const FVector& To,FHitResult& Hit)
    {
        if(!GetWorld()->SweepSingleByChannel(Hit,From,To,FQuat::Identity,ProbeChannel,Sphere,Params))return To;
        if(Hit.bStartPenetrating)return From;
        return From+(To-From).GetSafeNormal()*FMath::Max(0.,double(Hit.Distance)-2.);
    };

    // Under a low deck the normal pivot can be inside or above the concrete.
    // Start the sight line on the car's side of the obstruction.
    FHitResult Overhead,Block;
    const FVector Pivot=Sweep(Centre,GetComponentLocation()+TargetOffset,Overhead);
    const FRotator Orbit=GetTargetRotation();
    const FVector Offset=-Orbit.Vector()*TargetArmLength+FRotationMatrix(Orbit).TransformVector(SocketOffset);
    UnfixedCameraPosition=GetComponentLocation()+TargetOffset+Offset;
    // At full upward mouse input the end of a long boom can otherwise
    // pass under the chassis while airborne or crossing a banked turn.
    // Preserve azimuth and horizontal distance and re-aim at the pivot.
    FVector Goal=Pivot+Offset;
    Goal.Z=FMath::Max(Goal.Z,FMath::Min(Pivot.Z,Centre.Z+64.));
    FVector Eye=Sweep(Pivot,Goal,Block);
    const auto* Model=CRMovingFleet::Find(Car->Kind);
    const double Guard=FMath::Max(355.,(Model?Model->Extent.Size():260.)*Car->GetActorScale3D().GetAbsMax()+46.);
    const double GuardSq=FMath::Square(Guard);
    if(Block.bBlockingHit&&FVector::DistSquared(Eye,Centre)<GuardSq)
    {
        // A straight spring arm can retract into the bonnet. First follow
        // the blocking plane, then try the same azimuth at a safer elevation.
        // Every candidate is swept from the pivot, never extended through a wall.
        const auto Try=[&](const FVector& Candidate)
        {
            FHitResult Hit;
            const FVector Checked=Sweep(Pivot,Candidate,Hit);
            if(FVector::DistSquared(Checked,Centre)>FVector::DistSquared(Eye,Centre))Eye=Checked;
            return FVector::DistSquared(Eye,Centre)>=GuardSq;
        };
        const FVector Tangent=FVector::VectorPlaneProject(Pivot+Offset-Eye,Block.ImpactNormal);
        if(!Try(Eye+Tangent))
        {
            const FVector Back=-FRotator(0,Orbit.Yaw,0).Vector();
            const double Reach=FMath::Min(double(TargetArmLength),Guard*1.35);
            const bool Ceiling=Block.ImpactNormal.Z<-.5;
            const auto Flat=[&](){return Try(Pivot+Back*Reach);};
            const auto High=[&](){return Try(Pivot+(Back*.42+FVector::UpVector*.90)*Reach);};
            if(!(Ceiling?(Flat()||High()):(High()||Flat())))
                Try(Pivot+(Back*.10+FVector::UpVector*.99)*Reach);
        }
    }

    // Allow immediate compression. Ease back out after crossing the bridge
    // edge, accepting an interpolated view only if it is still unobstructed.
    if(bIsCameraFixed&&DeltaTime>0.f&&FVector::DistSquared(PreviousArmOrigin,Pivot)<FMath::Square(900.))
    {
        const FVector Previous=GetComponentTransform().TransformPosition(RelativeSocketLocation);
        if(FVector::DistSquared(Previous,Centre)>=GuardSq&&
           FVector::DistSquared(Previous,Pivot)<=FVector::DistSquared(Eye,Pivot)+1.)
        {
            const FVector Blend=FMath::Lerp(Previous,Eye,1.-FMath::Exp(-11.*DeltaTime));
            FHitResult Check;
            if(FVector::DistSquared(Blend,Centre)>=GuardSq&&FVector::DistSquared(Blend,Eye)>1.&&
               Sweep(Pivot,Blend,Check).Equals(Blend,.1))Eye=Blend;
        }
    }
    bIsCameraFixed=!Eye.Equals(UnfixedCameraPosition,.1);
    PreviousArmOrigin=PreviousDesiredLoc=Pivot;
    PreviousDesiredRot=Orbit;
    FRotator View=Orbit;
    if(bIsCameraFixed&&!Eye.Equals(Pivot,1.))
    {
        View=(Pivot-Eye).Rotation();
        View.Roll=Orbit.Roll;
    }
    const FTransform Local=FTransform(View,Eye).GetRelativeTransform(GetComponentTransform());
    RelativeSocketLocation=Local.GetLocation();
    RelativeSocketRotation=Local.GetRotation();
    UpdateChildTransforms();
}
