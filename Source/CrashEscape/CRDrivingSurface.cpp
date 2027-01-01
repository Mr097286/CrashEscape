#include "CRDrivingSurface.h"
#include "CRConceptRoute.h"
#include "CRBowl.h"
#include "CRConceptBowl.h"
#include "CRWorkshopStart.h"
#include "CRScenery.h"
#include "CRTrackProp.h"
#include "CRDestructibleProp.h"
#include "CRWindingTrack.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
namespace
{
// The circuit footprint is immutable. Each cell lists only road segments whose
// expanded bounds touch it; the final distance test stays identical at seams.
struct FCircuitFootprint
{
    static constexpr double CellSize=1600;
    TArray<FVector> Points;
    TMap<FIntPoint,TArray<uint16>> Cells;
    static FIntPoint Cell(const FVector& P){return FIntPoint(FMath::FloorToInt(P.X/CellSize),FMath::FloorToInt(P.Y/CellSize));}
    FCircuitFootprint()
    {
        for(int I=0;I<=256;++I)Points.Add(ACRWindingTrack::CircuitPoint(I/256.f)*FVector(1,1,0));
        const FVector Pad(ACRWindingTrack::HalfRoadWidth,ACRWindingTrack::HalfRoadWidth,0);
        for(int I=1;I<Points.Num();++I)
        {
            const FIntPoint Min=Cell(Points[I-1].ComponentMin(Points[I])-Pad),Max=Cell(Points[I-1].ComponentMax(Points[I])+Pad);
            for(int X=Min.X;X<=Max.X;++X)for(int Y=Min.Y;Y<=Max.Y;++Y)Cells.FindOrAdd(FIntPoint(X,Y)).Add(uint16(I));
        }
    }
    bool Contains(FVector P) const
    {
        P.Z=0;const auto* Candidates=Cells.Find(Cell(P));if(!Candidates)return false;
        for(uint16 I:*Candidates)if(FMath::PointDistToSegmentSquared(P,Points[I-1],Points[I])<FMath::Square(ACRWindingTrack::HalfRoadWidth))return true;
        return false;
    }
};
}
CRSurface::EType CRSurface::At(const FHitResult& H)
{
    const auto* A=H.GetActor();if(!A)return Asphalt;
    if(const auto* Prop=Cast<ACRTrackProp>(A);Prop&&Prop->bRubber)return Rubber;
    if(const auto* Fence=Cast<ACRDestructibleProp>(A);Fence&&Fence->bArenaRubberFence)return Rubber;
    if(A->ActorHasTag(TEXT("CR_SurfaceMud")))return Mud;
    if(A->ActorHasTag(TEXT("CR_SurfaceDirt")))return Dirt;
    if(A->ActorHasTag(TEXT("CR_SurfaceGrass")))return Grass;
    if(const auto* R=Cast<ACRConceptRoute>(A))return R->bDirt?(R->ContainsWater(H.ImpactPoint)?Mud:Dirt):Asphalt;
    if(A->IsA<ACRBowl>()&&CRWorkshopStart::Active(A->GetWorld()))
    {
        const auto P=H.ImpactPoint;
        auto Inside=[&](double X,double Y){return FMath::Square(P.X/X)+FMath::Square(P.Y/Y)<1.;};
        if(P.Z>6.)return Asphalt;
        if(Inside(6760,5070))return Dirt;
        if(Inside(9400,7400)||(!Inside(10700,8700)&&Inside(12500,10500)))return Asphalt;
        if(P.X>11000.&&P.X<16150.&&FMath::Abs(P.Y)<3570.)return Asphalt;
        for(int I=0;I<5;++I)
        {
            const auto Q=CRWorkshopStart::Gate(I).InverseTransformPosition(P);
            if(Q.X>=-3060.&&Q.X<=0.&&FMath::Abs(Q.Y)<1014.-Q.X*.067)return Asphalt;
        }
        for(double Deg:{37.,321.,166.})
        {
            const double R=FMath::DegreesToRadians(Deg);
            const FVector U(12310.*FMath::Cos(R),10310.*FMath::Sin(R),0.);
            const FVector T=FVector(-12310.*FMath::Sin(R),10310.*FMath::Cos(R),0.).GetSafeNormal();
            const auto Q=T.Rotation().UnrotateVector(P-U);
            if(FMath::Abs(Q.X)<2450.&&Q.Y> -1450.&&Q.Y<660.)return Asphalt;
        }
        return Grass;
    }
    if(A->IsA<ACRBowl>()&&CRConceptBowl::IsActive(A->GetWorld()))
    {
        const float R=CRConceptBowl::Radius(H.ImpactPoint);
        return R<CRConceptBowl::DirtEdge?Dirt:R>1?Grass:Asphalt;
    }
    if(A->IsA<ACRScenery>()||A->IsA<ACRBowl>())
    {
        // The painted circuit is a non-colliding overlay on the terrain.
        // Classify its footprint as asphalt even when a ray hits the terrain underneath.
        static const FCircuitFootprint Circuit;
        if(Circuit.Contains(H.ImpactPoint))return Asphalt;
    }
    if(A->IsA<ACRScenery>())return Grass;
    if(A->IsA<ACRBowl>())
    {
        if(ACRBowl::IsWaterAt(H.ImpactPoint))return Mud;
        const float D=ACRBowl::BoundaryDistance(H.ImpactPoint);
        if(D<-ACRBowl::BankWidth-ACRBowl::ShoulderWidth)return Dirt;
        if(D>0)return Grass;
    }
    if(H.PhysMaterial.IsValid())
    {
        switch(int(H.PhysMaterial->SurfaceType)){case 2:return Dirt;case 3:return Mud;case 4:return Rubber;default:break;}
    }
    return Asphalt;
}
CRSurface::FResponse CRSurface::Response(EType T)
{
    switch(T){case Dirt:return {1.0f,26.f,36.f};case Mud:return {.54f,15.f,105.f};case Grass:return {.94f,24.f,32.f};case Rubber:return {1.06f,24.f,38.f};default:return {1.32f,32.f,14.f};}
}
float CRSurface::BreakSpeed(float V,float M,bool Tree)
{
    const float Energy=Tree?7000.f:2200.f;
    return FMath::Sqrt(FMath::Max(V*V*.42f,V*V-2*Energy*10000/FMath::Max(1.f,M)));
}
