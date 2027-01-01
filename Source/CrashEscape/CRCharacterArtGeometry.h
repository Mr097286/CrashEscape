#pragma once

#include "CoreMinimal.h"
#include "CRCharacterIllustrationContours.h"

namespace CRCharacterArtGeometry
{
struct FArtVertex
{
    FVector2f Source;
    FVector2f Position;
    float Alpha;
};

struct FFigure
{
    TArray<FArtVertex> Vertices;
    TArray<uint16> Triangles;
};

struct FContact
{
    FVector2f Center;
    float Width;
};

// Contact centers and span across the bottom of each sole in source sheet pixels.
// Their different depths follow the perspective in the silhouette regions.
inline const FContact Contacts[][2]={
    {{{85.5f,908},66},{{240,897},121}},      // Pilot
    {{{464.5f,908},74},{{643.5f,896},136}},  // Chef
    {{{842.5f,909},76},{{1024,895},143}},    // Driver
    {{{1227,907},69},{{1408,894},121}},      // Mechanic
    {{{92.5f,835},58},{{246,820},115}},      // Aviator
    {{{498.5f,837},58},{{643.5f,823},112}},  // Punk
    {{{910.5f,838},62},{{1059,826},115}},    // Racer
    {{{1339,836},61},{{1509.5f,823},82}},    // Tourist
    {{{145,834},61},{{315.5f,820},112}},     // Welder
    {{{661,834},63},{{826,820},123}},        // Storm
    {{{1210,835},61},{{1376,819},109}},      // Spectre
    {{{173.5f,909},58},{{338,895},123}},     // Spark
    {{{679,909},63},{{848,895},127}},        // Nox
};
static_assert(UE_ARRAY_COUNT(Contacts)==UE_ARRAY_COUNT(CRCharacterIllustrationContours::Regions));

namespace Private
{
struct FEdge
{
    uint16 Start=0;
    uint16 End=0;
    int32 Uses=0;
};

inline float SignedArea(const FFigure& Figure,uint16 A,uint16 B,uint16 C)
{
    const FVector2f AB=Figure.Vertices[B].Position-Figure.Vertices[A].Position;
    const FVector2f AC=Figure.Vertices[C].Position-Figure.Vertices[A].Position;
    return AB.X*AC.Y-AB.Y*AC.X;
}

inline FFigure Prepare(int32 PortraitIndex)
{
    using namespace CRCharacterIllustrationContours;
    const FRegion& Region=Regions[PortraitIndex];
    const int32 VertexCount=Region.VertexCount;
    const int32 IndexCount=Region.IndexCount;
    FFigure Figure;
    Figure.Vertices.Reserve(VertexCount*2);
    for(const FPixelPoint& Pixel:MakeArrayView(Vertices+Region.FirstVertex,VertexCount))
    {
        const FVector2f Point(Pixel.X,Pixel.Y);
        Figure.Vertices.Add({Point,Point,1.f});
    }

    const auto Original=MakeArrayView(Indices+Region.FirstIndex,IndexCount);
    Figure.Triangles.Append(Original.GetData(),IndexCount);
    if(VertexCount>MAX_uint16/2)return Figure;

    TMap<uint32,FEdge> Edges;
    Edges.Reserve(IndexCount);
    for(int32 I=0;I<IndexCount;I+=3)
    {
        for(int32 Corner=0;Corner<3;++Corner)
        {
            const uint16 A=Original[I+Corner],B=Original[I+(Corner+1)%3];
            const uint32 Key=(uint32(FMath::Min(A,B))<<16)|uint32(FMath::Max(A,B));
            FEdge& Edge=Edges.FindOrAdd(Key);
            if(Edge.Uses++==0)
            {
                Edge.Start=A;
                Edge.End=B;
            }
        }
    }

    TArray<FVector2f> Inward;
    Inward.Init(FVector2f(0,0),VertexCount);
    TArray<FEdge> Boundary;
    Boundary.Reserve(VertexCount);
    for(const auto& Pair:Edges)
    {
        const FEdge& Edge=Pair.Value;
        if(Edge.Uses!=1)continue;
        Boundary.Add(Edge);
        const FVector2f Direction=(Figure.Vertices[Edge.End].Position-Figure.Vertices[Edge.Start].Position).GetSafeNormal();
        // Interior lies to the left of the directed edge in sheet coordinates.
        const FVector2f Normal(-Direction.Y,Direction.X);
        Inward[Edge.Start]+=Normal;
        Inward[Edge.End]+=Normal;
    }

    constexpr float FeatherPixels=.9f;
    for(int32 I=0;I<VertexCount;++I)
    {
        Inward[I]=Inward[I].GetSafeNormal()*FeatherPixels;
        Figure.Vertices[I].Position+=Inward[I];
        // Use the interior sample even at the outer transparent edge so interpolation
        // never pulls the pale printed backdrop into the fade.
        Figure.Vertices[I].Source+=Inward[I];
    }

    // Some original earcut triangles are narrower than the feather. Keep their
    // original vertex positions wherever moving them would reverse the winding.
    bool bRecheck;
    do
    {
        bRecheck=false;
        for(int32 I=0;I<IndexCount;I+=3)
        {
            if(SignedArea(Figure,Original[I],Original[I+1],Original[I+2])>0.f)continue;
            for(int32 Corner=0;Corner<3;++Corner)
            {
                const uint16 Id=Original[I+Corner];
                const auto& Pixel=Vertices[Region.FirstVertex+Id];
                const FVector2f OriginalPosition(Pixel.X,Pixel.Y);
                auto& Position=Figure.Vertices[Id].Position;
                if(Position==OriginalPosition)continue;
                Position=OriginalPosition;
                bRecheck=true;
            }
        }
    } while(bRecheck);

    TArray<int32> Outer;
    Outer.Init(INDEX_NONE,VertexCount);
    for(const FEdge& Edge:Boundary)
    {
        for(const uint16 Id:{Edge.Start,Edge.End})
        {
            if(Outer[Id]!=INDEX_NONE)continue;
            const auto& Pixel=Vertices[Region.FirstVertex+Id];
            const FArtVertex OuterVertex{Figure.Vertices[Id].Source,FVector2f(Pixel.X,Pixel.Y),0.f};
            Outer[Id]=Figure.Vertices.Add(OuterVertex);
        }
    }

    Figure.Triangles.Reserve(IndexCount+Boundary.Num()*6);
    const auto AddFeatherTriangle=[&Figure](uint16 A,uint16 B,uint16 C)
    {
        if(SignedArea(Figure,A,B,C)<=0.f)return;
        Figure.Triangles.Add(A);
        Figure.Triangles.Add(B);
        Figure.Triangles.Add(C);
    };
    for(const FEdge& Edge:Boundary)
    {
        const uint16 A=Edge.Start,B=Edge.End;
        const uint16 OuterA=static_cast<uint16>(Outer[A]),OuterB=static_cast<uint16>(Outer[B]);
        AddFeatherTriangle(OuterA,OuterB,B);
        AddFeatherTriangle(OuterA,B,A);
    }
    return Figure;
}
}

inline const FFigure& Get(int32 PortraitIndex)
{
    struct FCache
    {
        FFigure Figures[UE_ARRAY_COUNT(CRCharacterIllustrationContours::Regions)];
        FFigure Empty;

        FCache()
        {
            for(int32 Index=0;Index<UE_ARRAY_COUNT(Figures);++Index)
                Figures[Index]=Private::Prepare(Index);
        }
    };
    static const FCache Cache;
    if(PortraitIndex<0||PortraitIndex>=UE_ARRAY_COUNT(Cache.Figures))return Cache.Empty;
    return Cache.Figures[PortraitIndex];
}
}
