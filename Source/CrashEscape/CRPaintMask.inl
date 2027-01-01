#pragma once
#include "Engine/Texture2D.h"
#include "ProceduralMeshComponent.h"

// The existing paint quads are the source of truth. World XY to UV:
// (P.xy - float2(1000,0)) / 28672 + .5. R = chalk, G = ochre.
// The material decodes the signed distance as (sample.rg - .5) * 26 cm.
static UTexture2D* CRPaintMask(UProceduralMeshComponent* Surface)
{
    if(!Surface)return nullptr;
    constexpr int32 Size=4096;
    constexpr double Pixel=7.,Range=13.;
    const FVector2D Origin(1000.-Size*Pixel*.5,-Size*Pixel*.5);
    TArray<FColor> Pixels;
    Pixels.Init(FColor::Black,Size*Size);
    const auto Key=[](const FVector2D& A,const FVector2D& B)
    {
        // Millimetre precision also joins the last arc to the first at 2 pi.
        return FIntPoint(FMath::RoundToInt((A.X+B.X)*5.),FMath::RoundToInt((A.Y+B.Y)*5.));
    };
    for(int32 Slot:{7,8})
    {
        const auto* Section=Surface->GetProcMeshSection(Slot);
        if(!Section||Section->ProcVertexBuffer.IsEmpty()||Section->ProcVertexBuffer.Num()%4)return nullptr;
        const auto& V=Section->ProcVertexBuffer;
        TMap<FIntPoint,int32> Edges;
        for(int32 I=0;I<V.Num();I+=4)
            for(int32 J=0;J<4;++J)
                ++Edges.FindOrAdd(Key(FVector2D(V[I+J].Position),FVector2D(V[I+(J+1)%4].Position)));

        for(int32 I=0;I<V.Num();I+=4)
        {
            FVector2D Q[4],Normals[4];
            FVector2D Centre=FVector2D::ZeroVector;
            for(int32 J=0;J<4;++J)
            {
                Q[J]=FVector2D(V[I+J].Position);
                Centre+=Q[J]*.25;
            }
            // Extend only matched end caps by one texel. Keep all free ends
            // intact so the unpainted gaps between dashes remain visible.
            for(int32 J=0;J<4;++J)
            {
                const int32 Next=(J+1)%4;
                if(Edges.FindRef(Key(Q[J],Q[Next]))<2)continue;
                Q[J]+=(Q[J]-Q[(J+3)%4]).GetSafeNormal()*Pixel;
                Q[Next]+=(Q[Next]-Q[(J+2)%4]).GetSafeNormal()*Pixel;
            }
            FBox2D Bounds(ForceInit);
            for(int32 J=0;J<4;++J)
            {
                Bounds+=Q[J];
                const FVector2D D=Q[(J+1)%4]-Q[J];
                Normals[J]=FVector2D(-D.Y,D.X).GetSafeNormal();
                if(FVector2D::DotProduct(Centre-Q[J],Normals[J])<0.)Normals[J]*=-1.;
            }
            const FVector2D MinUV=(Bounds.Min-Origin-FVector2D(Range,Range))/Pixel;
            const FVector2D MaxUV=(Bounds.Max-Origin+FVector2D(Range,Range))/Pixel;
            const int32 LastX=FMath::Min(Size-1,FMath::FloorToInt(MaxUV.X));
            const int32 LastY=FMath::Min(Size-1,FMath::FloorToInt(MaxUV.Y));
            for(int32 Y=FMath::Max(0,FMath::FloorToInt(MinUV.Y));Y<=LastY;++Y)
            for(int32 X=FMath::Max(0,FMath::FloorToInt(MinUV.X));X<=LastX;++X)
            {
                const FVector2D P=Origin+FVector2D(X+.5,Y+.5)*Pixel;
                double Dist=Range;
                for(int32 J=0;J<4&&Dist>-Range;++J)
                    Dist=FMath::Min(Dist,FVector2D::DotProduct(P-Q[J],Normals[J]));
                if(Dist<=-Range)continue;
                if(Dist<0.)
                {
                    // Euclidean distance beyond a corner, not a square cap.
                    double Best=Range*Range;
                    for(int32 J=0;J<4;++J)
                    {
                        const FVector2D D=Q[(J+1)%4]-Q[J],Offset=P-Q[J];
                        const double T=FMath::Clamp(FVector2D::DotProduct(Offset,D)/FMath::Max(1.e-8,D.SizeSquared()),0.,1.);
                        Best=FMath::Min(Best,(Offset-D*T).SizeSquared());
                    }
                    Dist=-FMath::Sqrt(Best);
                }
                FColor& C=Pixels[Y*Size+X];
                uint8& Channel=(Slot==7)?C.R:C.G;
                const float Value=float(.5+Dist/(2.*Range));
                Channel=FMath::Max(Channel,FLinearColor(Value,0.f,0.f,1.f).ToFColorSRGB().R);
            }
        }
    }
    const TConstArrayView64<uint8> Bytes(reinterpret_cast<const uint8*>(Pixels.GetData()),int64(Pixels.Num())*sizeof(FColor));
    UTexture2D* Texture=UTexture2D::CreateTransient(Size,Size,PF_B8G8R8A8,NAME_None,Bytes);
    if(!Texture)return nullptr;
    Texture->SRGB=true;
    Texture->Filter=TF_Bilinear;
    Texture->AddressX=TA_Clamp;
    Texture->AddressY=TA_Clamp;
    Texture->NeverStream=true;
    Texture->UpdateResource();
    return Texture;
}