#pragma once
#include "CRGame.h"
#include "CRBonnetCuts.h"
#include "CRDentZones.h"

namespace CRBonnetResponse
{
// Only the sixteen traced bodies use this bit. Their slot 2 can still be
// an independent spoiler. DetachedModules is replicated and reset on repair.
inline constexpr uint32 CutDetached=1u<<30;
inline constexpr int32 DebrisModule=-2;
inline FVector ProxyScale(const FBox& Bounds)
{
    const FVector Size=Bounds.GetSize();
    return FVector(FMath::Max(12.,Size.X*.92),FMath::Max(10.,Size.Y*.89),FMath::Clamp(Size.Z*.70,5.,34.))/100.;
}
inline bool Lost(const ACRVehicle& Car)
{
    return (Car.DetachedModules&CutDetached)!=0&&CRBonnetCuts::Find(int32(Car.Kind));
}
inline void Refit(ACRVehicle& Car)
{
    Car.DetachedModules&=~CutDetached;
    if(!Car.HasMechanicalModel()||!Car.MechanicalParts[0]||!Car.MechanicalParts[0]->GetStaticMesh())return;
    const auto Zones=CRDentZones::ForVehicle(Car,*Car.MechanicalParts[0]);
    // Do not undo a bumper, fender, door or roof hit when fitting a new panel.
    Car.Dents.RemoveAll([&](const FCRDent& D){
        return D.Push.Z<0.&&-D.Push.Z>FMath::Max(FMath::Abs(D.Push.X),FMath::Abs(D.Push.Y))
            &&CRDentZones::OnHood(Zones.Hood,D.Point);
    });
}

struct FOpening
{
    double Torque=0.,Twist=0.,Slip=0.;
    int32 Index=INDEX_NONE;
};

inline FOpening Opening(const ACRVehicle& Car,const FBox& Hood)
{
    FOpening Best;
    for(int32 I=0;I<Car.Dents.Num();++I)
    {
        const FCRDent& D=Car.Dents[I];
        if(!CRDentZones::OnHood(Hood,D.Point))continue;
        const double Depth=-D.Push.Z,Axial=-D.Push.X/FMath::Max(1.,Depth);
        const double Reach=(D.Point.X-Hood.Min.X)/FMath::Max(1.,Hood.GetSize().X);
        // Only permanent front compression operates the latch. A scrape, a
        // landing, a rail dent or the animated rebound carries no such load.
        if(Depth<5.5||Reach<.53||Axial<.12||Axial>.80)continue;
        const double Side=FMath::Clamp((D.Point.Y-Hood.GetCenter().Y)/FMath::Max(1.,Hood.GetExtent().Y),-1.,1.);
        const double Lever=FMath::SmoothStep(.14,.72,Axial);
        const double Strain=FMath::SmoothStep(5.5,16.,Depth);
        const double Force=Strain*(.77+.23*Lever)*(1.-.24*FMath::Abs(Side));
        if(Force<.055||Force<=Best.Torque)continue;
        const double Slip=FMath::Clamp(D.Push.Y/Depth,-.5,.5);
        Best={Force,FMath::Clamp(-1.32*Side-Slip*.8,-1.,1.),Slip,I};
    }
    return Best;
}
}
