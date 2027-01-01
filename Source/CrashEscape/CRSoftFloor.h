#pragma once
#include "CRBowl.h"
#include "ProceduralMeshComponent.h"
namespace CRSoftFloor
{
inline double Z(double X,double Y)
{
    const double Inside=1.-FMath::Sqrt(FMath::Square(X/6760.)+FMath::Square(Y/5070.));
    // Flat tangent at the join and at the bottom of the circular basin.
    return -40.*FMath::SmoothStep(0.,.238,Inside)-30.*FMath::SmoothStep(0.,1.,Inside);
}
inline FVector N(double X,double Y)
{
    return FVector(Z(X-1.,Y)-Z(X+1.,Y),Z(X,Y-1.)-Z(X,Y+1.),2.).GetSafeNormal();
}
inline void Dish(ACRBowl& B)
{
    // Process the authored floor and skid marks once, before the physics tiles are built.
    if(B.ActorHasTag(TEXT("CR_LoweredFloor")))return;
    B.Tags.Add(TEXT("CR_LoweredFloor"));
    for(int Id:{0,9})
    {
        const auto* Original=B.Surface->GetProcMeshSection(Id);if(!Original)continue;
        FProcMeshSection S=*Original;
        S.SectionLocalBox.Init();
        double Low=0.,Seam=0.;
        int Count=0;
        for(auto& V:S.ProcVertexBuffer)
        {
            FVector& P=V.Position;
            P.Z+=Z(P.X,P.Y);
            V.Normal=N(P.X,P.Y);
            Low=FMath::Min(P.Z,Low);
            if(FMath::Square(P.X/6760.)+FMath::Square(P.Y/5070.)>.99999)
            {
                ++Count;Seam=FMath::Max(Seam,FMath::Abs(P.Z));
            }
            S.SectionLocalBox+=P;
        }
        B.Surface->SetProcMeshSection(Id,S);
        if(Id==0)UE_LOG(LogTemp,Display,TEXT("CR_WORKSHOP_DISH low=%.3f rim=%.6f vertices=%d"),Low,Seam,Count);
    }
}
}
