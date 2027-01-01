#pragma once

#include "CoreMinimal.h"

// Exact XY polygon subtraction for road junctions. The retained vertices keep
// interpolated heights, so a junction never needs a second coplanar road layer.
namespace CRRoadGeometry
{
    struct FCutout
    {
        TArray<FVector> Vertices;
        FBox2D Bounds;
        double Winding=1;
        explicit FCutout(TArray<FVector> In):Vertices(MoveTemp(In)),Bounds(ForceInit)
        {
            double Area=0;
            for(int32 K=0;K<Vertices.Num();++K){const FVector& A=Vertices[K];const FVector& B=Vertices[(K+1)%Vertices.Num()];Bounds+=FVector2D(A);Area+=A.X*B.Y-A.Y*B.X;}
            Winding=Area>=0?1:-1;
        }
    };
    inline FBox2D Bounds(const TArray<FVector>& Polygon)
    {FBox2D Box(ForceInit);for(const FVector& P:Polygon)Box+=FVector2D(P);return Box;}
    inline bool HasArea(const TArray<FVector>& Polygon)
    {for(int32 K=1;K+1<Polygon.Num();++K)if(FVector::CrossProduct(Polygon[K]-Polygon[0],Polygon[K+1]-Polygon[0]).SizeSquared()>1.e-4)return true;return false;}
    inline TArray<FVector> HalfPlane(const TArray<FVector>& Polygon,const FVector& A,const FVector& B,double Winding,bool Inside)
    {
        TArray<FVector> Result;
        auto Distance=[&](const FVector& P){return ((B.X-A.X)*(P.Y-A.Y)-(B.Y-A.Y)*(P.X-A.X))*Winding;};
        for(int32 K=0;K<Polygon.Num();++K)
        {
            const FVector& P=Polygon[K];const FVector& Q=Polygon[(K+1)%Polygon.Num()];
            const double DP=Distance(P),DQ=Distance(Q);const bool Pin=Inside?DP>=0:DP<=0,Qin=Inside?DQ>=0:DQ<=0;
            if(Pin)Result.Add(P);
            if(Pin!=Qin&&FMath::Abs(DP-DQ)>1.e-12)Result.Add(FMath::Lerp(P,Q,DP/(DP-DQ)));
        }
        return Result;
    }
    inline TArray<TArray<FVector>> Subtract(const TArray<FVector>& Polygon,const TArray<FCutout>& Cutouts)
    {
        TArray<TArray<FVector>> Pieces;Pieces.Add(Polygon);
        const FBox2D OriginalBounds=Bounds(Polygon);
        for(const FCutout& Cut:Cutouts)
        {
            if(!OriginalBounds.Intersect(Cut.Bounds))continue;
            TArray<TArray<FVector>> Next;
            for(const TArray<FVector>& Piece:Pieces)
            {
                if(!Bounds(Piece).Intersect(Cut.Bounds)){Next.Add(Piece);continue;}
                TArray<FVector> Remaining=Piece;
                for(int32 K=0;K<Cut.Vertices.Num()&&Remaining.Num()>=3;++K)
                {
                    const FVector& A=Cut.Vertices[K];const FVector& B=Cut.Vertices[(K+1)%Cut.Vertices.Num()];
                    TArray<FVector> Outside=HalfPlane(Remaining,A,B,Cut.Winding,false);
                    if(Outside.Num()>=3&&HasArea(Outside))Next.Add(MoveTemp(Outside));
                    Remaining=HalfPlane(Remaining,A,B,Cut.Winding,true);
                }
            }
            Pieces=MoveTemp(Next);if(Pieces.IsEmpty())break;
        }
        return Pieces;
    }
}
