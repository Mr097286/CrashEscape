#include "CRMountainUV.h"
#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace CRMountainUV
{
namespace
{
    // Rock layers dip gently across the map. All neighbouring batches share the
    // same frame, even where an angular seam in the procedural rings wraps to 0.
    void MapRock(FProcMeshSection& Section,double TileHeightMetres,double Aspect,double XYScale)
    {
        auto& Verts=Section.ProcVertexBuffer;
        auto& Indices=Section.ProcIndexBuffer;
        if(Indices.IsEmpty())return;
        const int32 Count=Verts.Num();
        const FQuat Frame=FRotator(-4.,19.,3.).Quaternion();
        const double Scale=1./(100.*TileHeightMetres);
        const auto Grid=[&](FVector P)
        {
            P.X*=XYScale;P.Y*=XYScale;
            return Frame.RotateVector(P)*Scale;
        };
        // Offset by whole tile counts only. This keeps local UVs small without
        // resetting the texture phase where independently culled batches meet.
        const FVector Centre=Grid(Section.SectionLocalBox.GetCenter());
        const FVector OriginU(FMath::RoundToDouble(Centre.X/Aspect),FMath::RoundToDouble(Centre.Y/Aspect),0.);
        const FVector OriginV(0.,FMath::RoundToDouble(Centre.Y),FMath::RoundToDouble(Centre.Z));
        TArray<FVector> Points;
        Points.Reserve(Count);
        for(const auto& Vertex:Verts)Points.Add(Grid(Vertex.Position));

        // Use the geometric face (not its smoothed lighting normal). Projecting
        // along its strongest normal component bounds anisotropy by sqrt(3).
        // Keep original vertices unless the same vertex needs a second chart.
        TArray<FIntVector> Charts;
        Charts.Init(FIntVector(INDEX_NONE,INDEX_NONE,INDEX_NONE),Count);
        Verts.Reserve(Count+Count/4);
        for(int32 I=0;I<Indices.Num();I+=3)
        {
            const FVector& A=Points[Indices[I]];
            const FVector N=((Points[Indices[I+1]]-A)^(Points[Indices[I+2]]-A)).GetAbs();
            int32 Axis=N.Z>=FMath::Max(N.X,N.Y)?2:(N.X>=N.Y?0:1);
            // Prefer a neighbour's chart when it satisfies the same bound.
            const double MinSquared=N.SizeSquared()/3.;
            const auto Shared=[&](int32 Plane)
            {
                return int32(Charts[Indices[I]][Plane]!=INDEX_NONE)+
                       int32(Charts[Indices[I+1]][Plane]!=INDEX_NONE)+
                       int32(Charts[Indices[I+2]][Plane]!=INDEX_NONE);
            };
            int32 Best=Shared(Axis);
            for(int32 Plane=0;Plane<3&&Best<3;++Plane)
            {
                if(Plane==Axis||N[Plane]*N[Plane]<MinSquared)continue;
                const int32 Match=Shared(Plane);
                if(Match>Best){Axis=Plane;Best=Match;}
            }
            for(int32 J=I;J<I+3;++J)
            {
                const int32 Src=static_cast<int32>(Indices[J]);
                FIntVector& Chart=Charts[Src];
                int32& Dest=Chart[Axis];
                if(Dest==INDEX_NONE)
                {
                    if(Chart.X==INDEX_NONE&&Chart.Y==INDEX_NONE&&Chart.Z==INDEX_NONE)Dest=Src;
                    else
                    {
                        const FProcMeshVertex Copy=Verts[Src];
                        Dest=Verts.Add(Copy);
                    }
                    const FVector& P=Points[Src];
                    const double U=Axis==0?P.Y/Aspect-OriginU.Y:P.X/Aspect-OriginU.X;
                    // Both vertical charts share V, so strata follow the same
                    // level around outcrops. Horizontal shelves use both XY axes.
                    Verts[Dest].UV0=FVector2D(U,Axis==2?P.Y-OriginV.Y:OriginV.Z-P.Z);
                }
                Indices[J]=static_cast<uint32>(Dest);
            }
        }
    }
}

void Strata(FProcMeshSection& Section,double TileHeightMetres,double XYScale)
{
    MapRock(Section,TileHeightMetres,1280./768.,XYScale); // T_Plate_9
}
void Scree(FProcMeshSection& Section,double TileHeightMetres)
{
    MapRock(Section,TileHeightMetres,1.,1.); // T_Plate_10
}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRMountainUVTest,"CrashEscape.Foundry.MountainUV",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRMountainUVTest::RunTest(const FString& Parameters)
{
    // One shared tip, two nearly vertical walls, a flat shelf and an oblique face.
    const FVector Offset(38622.,-29410.,500.);
    FProcMeshSection Sample;
    for(const FVector& Point : {FVector(0,0,0), FVector(900,0,0), FVector(0,975,0), FVector(2,1,1600)})
    {
        FProcMeshVertex& Out=Sample.ProcVertexBuffer.AddDefaulted_GetRef();
        Out.Position=Point+Offset;
        Out.Color=FColor(92,100,175);
        Sample.SectionLocalBox+=Out.Position;
    }
    Sample.ProcIndexBuffer.Append({0u,1u,3u,0u,2u,3u,0u,1u,2u,1u,2u,3u});
    for(int32 Case=0;Case<3;++Case)
    {
        const double XY=Case==0?1.28:1.;
        const bool bLayered=Case!=2;
        const double Aspect=bLayered?1280./768.:1.;
        const double Height=bLayered?13.:8.;
        const auto Apply=[&](FProcMeshSection& Batch)
        {
            if(bLayered)CRMountainUV::Strata(Batch,Height,XY);
            else CRMountainUV::Scree(Batch,Height);
        };
        FProcMeshSection Result=Sample;
        Apply(Result);
        TestEqual(TEXT("Triangle count preserved"),Result.ProcIndexBuffer.Num(),Sample.ProcIndexBuffer.Num());
        TestTrue(TEXT("Split only at UV seams"),Result.ProcVertexBuffer.Num()>4&&Result.ProcVertexBuffer.Num()<12);
        FProcMeshSection Neighbour=Sample;
        Neighbour.SectionLocalBox+=Offset+FVector(22000.,-7000.,18000.);
        Apply(Neighbour);
        auto Corner=[](const FProcMeshSection& Mesh,int32 Index)->const FProcMeshVertex&
        {
            return Mesh.ProcVertexBuffer[Mesh.ProcIndexBuffer[Index]];
        };
        for(int32 I=0;I<Sample.ProcIndexBuffer.Num();++I)
        {
            const FProcMeshVertex& V=Corner(Result,I);
            const FProcMeshVertex& Old=Corner(Sample,I);
            TestTrue(TEXT("Position, colour and normal preserved"),
                V.Position==Old.Position&&V.Color==Old.Color&&V.Normal==Old.Normal);
            const FVector2D Delta=V.UV0-Corner(Neighbour,I).UV0;
            TestTrue(TEXT("Independent bounds preserve tiling phase"),
                FMath::Abs(Delta.X-FMath::RoundToDouble(Delta.X))<1.e-6&&
                FMath::Abs(Delta.Y-FMath::RoundToDouble(Delta.Y))<1.e-6);
            const auto WorldDelta=[&](int32 K)
            {
                return (Corner(Result,I+K).Position-V.Position)*FVector(XY,XY,1.);
            };
            const auto TextureDelta=[&](int32 K)
            {
                const FVector2D D=Corner(Result,I+K).UV0-V.UV0;
                return FVector(D.X*Aspect,D.Y,0.)*(Height*100.);
            };
            if(I%3==0)
            {
                const double Area=(WorldDelta(1)^WorldDelta(2)).Size();
                const double Coverage=(TextureDelta(1)^TextureDelta(2)).Size()/Area;
                TestTrue(TEXT("No collapsed, stretched or oversized texel fields"),
                    Coverage>=.57735&&Coverage<=1.00001);
            }
        }
    }
    return true;
}
#endif
