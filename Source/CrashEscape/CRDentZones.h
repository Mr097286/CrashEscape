#pragma once

#include "CRFleetPanelData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace CRDentZones
{
struct FZones
{
    FBox Hood, FrontBumper, RearBumper;
    bool HasSeparateHood=false;
};

enum class EImpactArea : uint8 { Other, Hood, Bumper };

inline bool OnBumper(const FBox& Bumper,const FVector& Point,double End)
{
    return Bumper.ExpandBy(FVector(13,10,9)).IsInsideOrOn(Point)
        &&End*(Point.X-Bumper.GetCenter().X)>=-6.;
}

inline bool OnHood(const FBox& Hood,const FVector& Point)
{
    return Point.Z>=FMath::Lerp(Hood.Min.Z,Hood.Max.Z,.33)-4.
        &&Hood.ExpandBy(FVector(7,7,20)).IsInsideOrOn(Point);
}

inline EImpactArea ImpactAreaAt(const ACRVehicle& Car,const FZones& Zones,const FVector& Point)
{
    if((!Car.IsPanelDetached(0)&&OnBumper(Zones.FrontBumper,Point,1.))
        ||(!Car.IsPanelDetached(1)&&OnBumper(Zones.RearBumper,Point,-1.)))return EImpactArea::Bumper;
    if((!Zones.HasSeparateHood||!Car.IsPanelDetached(2))&&OnHood(Zones.Hood,Point))return EImpactArea::Hood;
    return EImpactArea::Other;
}

inline bool IsFoldedCorner(const FCRDent& Dent)
{
    // Corner dents retain the angled inward, outward-side and downward directions.
    const double Inward=FMath::Abs(Dent.Push.X),Side=FMath::Abs(Dent.Push.Y);
    return Inward>2.5&&Dent.Point.X*Dent.Push.X<0.&&Dent.Point.Y*Dent.Push.Y>0.
        &&Side>Inward*.45&&Side<Inward*.72
        &&Dent.Push.Z<-Inward*.10&&Dent.Push.Z>-Inward*.22;
}

inline FZones ForVehicle(const ACRVehicle& Car,const UStaticMeshComponent& Shell)
{
    const FTransform Relative=Shell.GetComponentTransform().GetRelativeTransform(Car.GetActorTransform());
    const FBox Body=Shell.GetStaticMesh()->GetBoundingBox().TransformBy(Relative);
    const FVector Centre=Body.GetCenter(),Extent=Body.GetExtent();
    // One-piece shells use the same local regions as the exported bonnets and bumpers.
    FZones Zones{
        FBox(Centre+Extent*FVector(.38,-.68,-.06),Centre+Extent*FVector(.94,.68,.62)),
        FBox(Centre+Extent*FVector(.77,-.96,-.87),Centre+Extent*FVector(1,.96,.12)),
        FBox(Centre+Extent*FVector(-1,-.96,-.87),Centre+Extent*FVector(-.77,.96,.12))
    };
    if(const auto* Layout=CRFleetPanels::Find(Car.Kind))
    {
        if(Layout->Parts[0].Path)Zones.FrontBumper=Layout->Parts[0].Box;
        if(Layout->Parts[1].Path)Zones.RearBumper=Layout->Parts[1].Box;
        const auto& Hood=Layout->Parts[2];
        // Some layouts use their third part for a rear wing.
        if(Hood.Path&&Hood.Box.GetCenter().X>0&&Hood.Box.GetSize().X>35&&Hood.Box.GetSize().Y>35)
        {
            Zones.Hood=Hood.Box;
            Zones.HasSeparateHood=true;
        }
    }
    return Zones;
}

// Wear is a gain for the material's broken scratch mask. The material
// clamps the result *after* distance falloff and masking, not before.
inline float Wear(const FCRDent& Dent)
{
    return FMath::Min(2.45f,float(Dent.Push.Size())*.19f);
}

// Lenses are painted into the shell. Map a crushed upper corner to one
// of four lamp areas using this vehicle's own fascia, in vehicle space.
inline uint8 LampBit(const FZones& Zones,const FCRDent& Dent)
{
    const FVector& P=Dent.Point;
    const double Depth=Dent.Push.Size();
    if(Depth<8.5||FMath::Abs(Dent.Push.Z)>Depth*.55)return 0;
    const bool Front=P.X>=0.;
    const FBox& Box=Front?Zones.FrontBumper:Zones.RearBumper;
    if(!Box.IsValid||!Box.ExpandBy(FVector(14.,10.,13.)).IsInsideOrOn(P))return 0;
    const FVector Rel=(P-Box.GetCenter())/Box.GetExtent().ComponentMax(FVector(1.));
    if(FMath::Abs(Rel.Y)<.48||Rel.Z<-.47||(Front?Rel.X:-Rel.X)<-.2)return 0;
    return uint8((Front?1:4)*(Rel.Y>0.?1:2));
}

inline uint8 DamagedLamps(const ACRVehicle& Car)
{
    if(Car.Dents.IsEmpty()||!Car.HasMechanicalModel()||!Car.MechanicalParts[0]||
        !Car.MechanicalParts[0]->GetStaticMesh())return 0;
    const FZones Zones=ForVehicle(Car,*Car.MechanicalParts[0]);
    uint8 Mask=0;
    for(const auto& D:Car.Dents)Mask|=LampBit(Zones,D);
    return Mask;
}

inline float PaintData(const FCRDent& Dent,uint8 Lamp)
{
    // See Tools/build_impact_finish.py. Low range is ordinary wear. The
    // two higher ranges move the cracked lens inboard on the correct side.
    return Wear(Dent)+(Lamp?((Lamp&5)?4.f:8.f):0.f);
}

inline float Radius(const FCRDent& Dent)
{
    const float Depth=FMath::Min(16.f,float(Dent.Push.Size()));
    // Both depth and width are in vehicle space. A parking tap should mark
    // only a small patch, while a severe hit draws in the surrounding sheet.
    // Keep sharp bonnet creases clear of the windscreen. A roof landing
    // distributes the same load over the wider cabin.
    if(Dent.Push.Z<-.9*Depth)return Dent.Point.X>70.?62.f+Depth*2.7f:74.f+Depth*3.5f;
    if(IsFoldedCorner(Dent))return 58.f+Depth*2.7f;
    if(FMath::Abs(Dent.Push.Y)>.74*Depth)return 65.f+Depth*2.7f;
    return 78.f+Depth*4.5f;
}
}
