#pragma once
#include "CoreMinimal.h"

// Authored composition for the foreground dirt island: four individual hills,
// an alternating low driving corridor, and three different recessed pools.
namespace CRDirtRouteShape
{
    inline float Lane(float D,float Length)
    {
        const float T=D/FMath::Max(Length,1.f);
        const float X[]={0,.10f,.22f,.32f,.43f,.50f,.61f,.72f,.82f,.90f,1};
        const float Y[]={0,0,470,470,-470,-470,470,470,-420,-420,0};
        for(int I=1;I<11;++I)if(T<=X[I])return FMath::Lerp(Y[I-1],Y[I],FMath::SmoothStep(X[I-1],X[I],T));
        return 0;
    }
    inline float PoolAlong(int I,float L){const float T[]={.17f,.54f,.73f};return T[I]*L;}
    inline float PoolAcross(int I){const float A[]={-140,-100,-200};return A[I];}
    inline float PoolLevel(int I){const float H[]={48,52,48};return H[I];}
    inline float PoolRadius(float D,float A,int I,float L)
    {
        const float RX[]={1100,1450,900},RY[]={600,620,600};
        const float X=(D-PoolAlong(I,L))/RX[I],Y=(A-PoolAcross(I))/RY[I];
        const float Angle=FMath::Atan2(Y,X);
        const float Edge=1+.12f*FMath::Sin(3*Angle+I*1.7f)+.07f*FMath::Cos(5*Angle-I);
        return FMath::Sqrt(X*X+Y*Y)/Edge;
    }
    inline float Height(float D,float A,float L)
    {
        const float X[]={.28f,.46f,.67f,.89f},Y[]={-410,520,-500,500},H[]={470,430,510,420},R[]={1250,1150,1400,1050};
        float Z=65+8*FMath::Sin(D/560+A/320)+6*FMath::Sin(D/270-A/240);
        for(int I=0;I<4;++I)
        {
            const float Q=FMath::Square((D-X[I]*L)/R[I])+FMath::Square((A-Y[I])/720);
            Z+=H[I]*FMath::Exp(-Q*1.7f);
        }
        // Low corridor winds around the hill summits, with gentle rolling grades.
        const float Corridor=1-FMath::SmoothStep(230.f,470.f,FMath::Abs(A-Lane(D,L)));
        Z=FMath::Lerp(Z,62+32*FMath::Square(FMath::Sin(D/1700)),Corridor*.92f);
        for(int I=0;I<3;++I)
        {
            const float Q=PoolRadius(D,A,I,L),B=1-FMath::SmoothStep(0.f,1.f,Q);
            Z=FMath::Lerp(Z,7.f,B);
        }
        return Z*FMath::SmoothStep(0.f,1000.f,FMath::Min(D,L-D));
    }
    inline bool Wet(float D,float A,float L)
    {for(int I=0;I<3;++I)if(PoolRadius(D,A,I,L)<1&&Height(D,A,L)<PoolLevel(I))return true;return false;}
}
