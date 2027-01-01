#pragma once

#include "CoreMinimal.h"

class ACRVehicle;
namespace CRImpactLoad
{
    // Physics notifications on the game thread can synchronously trigger a
    // blast and another car's damage. Scope this sample to one receiver and
    // restore the caller's load when a nested contact returns. Only the
    // permanent dent vectors and panel wear need replication.
    struct FSample
    {
        const ACRVehicle* Receiver;
        FVector Inward,Shear;
        // Actual closing speed at the contact, before the solver. A negative
        // value is reserved for authored loads with no velocity sample.
        float ClosingSpeed=-1.f;
        float RailFraction=0.f;
        // Only solver contacts know how much of the approach was actually
        // stopped. Carry that measurement through the bumper-to-hood transfer.
        float LatchTransfer=1.f;
        // Only valid inside this pair's synchronous damage callback. Allows
        // the sheet to follow the other bumper without moving the solver hit.
        const ACRVehicle* Across=nullptr;
    };
    inline thread_local const FSample* Current=nullptr;

    inline const FSample* For(const ACRVehicle& Car)
    {return Current&&Current->Receiver==&Car?Current:nullptr;}

    inline FSample Resolve(const ACRVehicle& Car,const FQuat& Orientation,
        const FVector& Inward,const FVector& RelativeVelocity)
    {
        const FVector N=Inward.GetSafeNormal();
        const double Closing=FMath::Max(0.,FVector::DotProduct(N,RelativeVelocity));
        const FVector Slide=FVector::VectorPlaneProject(RelativeVelocity,N);
        // Tangential transfer is friction-limited. Never turn a scrape into
        // a deep normal crush just because the two cars are moving quickly.
        const FVector Drag=Slide/FMath::Max(300.,Closing+Slide.Size()*.6);
        return {&Car,Orientation.UnrotateVector(N),Orientation.UnrotateVector(Drag.GetClampedToMaxSize(1.)),float(Closing)};
    }

    // At a multi-point contact the first callback can have the full relative
    // speed but almost no impulse. Use the normal change in velocity of this
    // chassis, not tangential friction or the velocity of the faster wheel.
    inline float LatchTransfer(float NormalDeltaV,float Approach)
    {
        return FMath::SmoothStep(320.f,510.f,NormalDeltaV)
            *FMath::SmoothStep(1050.f,1230.f,Approach);
    }

    // A scrape can crease paint without releasing the latch. Only compression
    // along the nose counts: a fast lateral slide adds no opening leverage.
    inline float BonnetLoad(const FSample* Sample,float Fraction)
    {
        if(!Sample||Sample->ClosingSpeed<0.f)
            return FMath::SmoothStep(.085f,.12f,Fraction);
        const float Speed=Sample->ClosingSpeed*FMath::Clamp(float(-Sample->Inward.X),0.f,1.f);
        const float Compression=FMath::SmoothStep(1550.f,1730.f,Speed)*Sample->LatchTransfer;
        const float Load=FMath::Max(Fraction,Sample->RailFraction);
        return Compression*FMath::SmoothStep(.105f,.15f,Load);
    }

    inline FVector Bend(FVector Inward,const FSample& Sample,bool bBumperCorner=false)
    {
        if(bBumperCorner)
        {
            // End-on compression buckles the free lip outward. A side-on
            // load instead drives the same corner toward the centre line.
            // Blend before projection so the outward lip cannot reject it.
            const double Side=Inward.Y>0.?1.:-1.;
            const double Across=FMath::SmoothStep(.24,.84,-Side*Sample.Inward.Y);
            const FVector SideFold(.18*Inward.X,-Side,Inward.Z);
            Inward=FMath::Lerp(Inward.GetSafeNormal(),SideFold.GetSafeNormal(),Across);
        }
        const FVector N=Inward.GetSafeNormal();
        if(FVector::DotProduct(Sample.Inward,N)<.32)return Inward;
        // The corner already accounts for the direction of compression.
        const double Crush=FMath::SmoothStep(550.,1750.,double(Sample.ClosingSpeed));
        const FVector Slide=FVector::VectorPlaneProject(Sample.Shear*(.48+.14*Crush)+Sample.Inward*(bBumperCorner?0.:.26+.12*Crush),N);
        return (N+Slide.GetClampedToMaxSize(.46)).GetSafeNormal();
    }
}
