#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "PhysicsEngine/BodyInstance.h"

// Post-solve, horizontal contact only. The normal points from A towards B.
// Speeds in cm/s, masses in kg. Passive response never replaces the solver's
// compression, tangential friction, vertical motion or yaw.
namespace CRPairSeparation
{
    // A pile-up can reach the next bumper within the same solver step.
    // DeltaA and DeltaB are the changes in centre velocity along A -> B.
    // A two-body impulse changes them in opposite directions. A relay needs
    // both moving together AND a normal impulse delivered to the receiver.
    // Only reconstruct sheet-metal load. Chaos already moved both cars.
    inline double RelaySpeed(double MA,double MB,double DeltaA,double DeltaB,double NormalImpulse)
    {
        if(!(MA>0.&&MB>0.&&NormalImpulse>0.)||!FMath::IsFinite(DeltaA)||!FMath::IsFinite(DeltaB)||
            !FMath::IsFinite(NormalImpulse)||DeltaA*DeltaB<=0.)return 0.;
        const bool FromA=DeltaA>0.;
        const double CarrierMass=FromA?MA:MB;
        const double ReceiverMass=FromA?MB:MA;
        const double Carried=FromA?DeltaA:-DeltaB;
        const double Received=FromA?DeltaB:-DeltaA;
        // Limit by both the solver's impulse and the receiver's measured
        // change. Residual travel cannot be inferred from spin or sliding.
        const double J=FMath::Min(NormalImpulse,Received*ReceiverMass);
        return J/CarrierMass+FMath::Min(Carried,J/ReceiverMass);
    }

    inline double TargetSpeed(double Approach,double SideSlip,double FrontA,double FrontB)
    {
        if(Approach<=0.)return 0.;
        const double Square=Approach*Approach;
        const double Incidence=Square/(Square+SideSlip*SideSlip);
        const double NoseA=FMath::SmoothStep(.25,.95,FrontA);
        const double NoseB=FMath::SmoothStep(.25,.95,FrontB);
        const double Tail=FMath::Max(NoseA*FMath::Max(0.,-FrontB),NoseB*FMath::Max(0.,-FrontA));
        const double Restitution=.21+.075*NoseA*NoseB-.045*Tail;
        const double Response=FMath::Lerp(.045,Restitution,Incidence)*FMath::SmoothStep(600.,1650.,Approach);
        return FMath::Min(835.,Approach*Response);
    }

    // Include the complete contact lever, in the body's principal frame.
    inline double Mobility(const UBoxComponent& Body,const FVector& Lever,const FVector& Axis)
    {
        const FQuat Frame=Body.GetComponentQuat()*Body.BodyInstance.GetMassSpaceLocal().GetRotation();
        const FVector Inertia=Body.GetInertiaTensor().ComponentMax(FVector(1.));
        const FVector W=Frame.UnrotateVector(FVector::CrossProduct(Lever,Axis));
        return 1./FMath::Max(1.,double(Body.GetMass()))+FVector::DotProduct(W,W/Inertia);
    }

    inline double Apply(UBoxComponent& A,UBoxComponent& B,const FVector& Toward,const FVector& Hit,
        const FVector& Relative,double NormalImpulse,double PoweredSpeed=0.)
    {
        if(!A.IsSimulatingPhysics()||!B.IsSimulatingPhysics()||Toward.IsNearlyZero()||
            Toward.ContainsNaN()||Hit.ContainsNaN()||Relative.ContainsNaN())return 0.;
        const double Approach=FVector::DotProduct(Relative,Toward);
        if(Approach<=0.)return 0.;
        const FVector Side(-Toward.Y,Toward.X,0.);
        const double FrontA=A.GetForwardVector()|Toward;
        const double FrontB=B.GetForwardVector()|-Toward;
        const FVector CA=A.GetCenterOfMass(),CB=B.GetCenterOfMass();
        // A broad flat box manifold often reports a single outside corner.
        // Match the shared centreline on square hits. A corner or side ram
        // still acts toward the actual struck axle and can rotate the victim.
        const double Squareness=FMath::SmoothStep(.58,.98,FMath::Abs(FrontA*FrontB));
        const double Offset=FMath::Clamp(FVector::DotProduct(Hit-(CA+CB)*.5,Side),-135.,135.);
        const FVector Line=(CA+CB)*.5+Side*(Offset*FMath::Lerp(.82,.09,Squareness));
        FVector RA=Side*FVector::DotProduct(Line-CA,Side);
        FVector RB=Side*FVector::DotProduct(Line-CB,Side);
        // A nose hitting a door or an exposed sill has a vertical lever.
        // Centre-height restitution erased it even on an overturned car.
        // Use the common vertical overlap of the two welded bodies. Blend
        // down a manifold's extreme corner on broad, nearly square faces.
        // The powered bumper can fire in empty space, before physical contact.
        const double Across=FMath::Max(FMath::Abs(A.GetRightVector()|Toward),FMath::Abs(B.GetRightVector()|Toward));
        const bool Tipped=FMath::Min(A.GetUpVector().Z,B.GetUpVector().Z)<.55;
        const double SideLoad=FMath::SmoothStep(.38,.86,Across)*
            FMath::SmoothStep(Tipped?850.:2350.,Tipped?1750.:3900.,Approach);
        if(PoweredSpeed<=0.&&SideLoad>0.)
        {
            const FBox BoundsA=A.BodyInstance.GetBodyBounds(),BoundsB=B.BodyInstance.GetBodyBounds();
            const double Low=FMath::Max(BoundsA.Min.Z,BoundsB.Min.Z);
            const double High=FMath::Min(BoundsA.Max.Z,BoundsB.Max.Z);
            if(High>Low)
            {
                const double Z=FMath::Lerp((Low+High)*.5,FMath::Clamp(Hit.Z,Low,High),.72);
                RA.Z=SideLoad*(Z-CA.Z);
                RB.Z=SideLoad*(Z-CB.Z);
            }
        }
        const FVector VA=A.GetPhysicsLinearVelocityAtPoint(CA+RA);
        const FVector VB=B.GetPhysicsLinearVelocityAtPoint(CB+RB);
        const double Solved=FVector::DotProduct(VA-VB,Toward);
        if(!FMath::IsFinite(Solved))return 0.;
        const bool Powered=PoweredSpeed>0.;
        double Extra=0.;
        if(Powered)
        {
            // The projected bumper may catch a car before physical contact.
            // Transfer its remaining approach once, plus the charged release.
            Extra=PoweredSpeed+FMath::Min(Solved,FMath::Min(Approach,6000.));
        }
        else
        {
            const double Removed=Approach-Solved;
            if(Removed<40.||NormalImpulse<=0.)return 0.;
            const double Desired=TargetSpeed(Approach,Relative|Side,FrontA,FrontB);
            Extra=FMath::Min(Desired+FMath::Min(0.,Solved),Removed*.34);
            // Square bumper contacts use a near-centre line of action so
            // an arbitrary manifold corner does not force yaw. If the
            // solver has already spun that corner clear, measuring only
            // at the recentred lever would add a second rebound.
            if(Extra>0.&&Squareness>.65&&!Tipped)
            {
                const FVector AtHit=A.GetPhysicsLinearVelocityAtPoint(Hit)-B.GetPhysicsLinearVelocityAtPoint(Hit);
                const double SolvedAtHit=AtHit|Toward;
                if(!FMath::IsFinite(SolvedAtHit))return 0.;
                Extra=FMath::Min(Extra,Desired+SolvedAtHit);
            }
        }
        if(Extra<1.)return 0.;
        double J=Extra/(Mobility(A,RA,Toward)+Mobility(B,RB,Toward));
        if(!Powered)J=FMath::Min(J,NormalImpulse*.42);
        if(!FMath::IsFinite(J)||J<=0.)return 0.;
        // The ordinary road cap clips a high-energy roll in its first
        // quarter-turn. Allow the impulse to spin the supported panel only
        // if its line of action actually has a roll arm. No scripted spin.
        if(SideLoad>0.&& !Powered)
        {
            auto AllowRoll=[&](UBoxComponent& Body,const FVector& R)
            {
                const double Arm=FMath::Abs(FVector::CrossProduct(R,Toward)|Body.GetForwardVector());
                if((Tipped||SideLoad>.80)&&Arm>13.&&J*Arm>FMath::Max(1.f,Body.GetMass())*3200.)
                    Body.SetPhysicsMaxAngularVelocityInDegrees(440.f);
            };
            AllowRoll(A,RA);
            AllowRoll(B,RB);
        }
        const FVector Push=Toward*J;
        A.AddImpulseAtLocation(-Push,CA+RA);
        B.AddImpulseAtLocation( Push,CB+RB);
        return J;
    }
}
