#include "CRBonnetCuts.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "CRPhysicsMeshReady.h"
#include "Algo/Partition.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "StaticMeshResources.h"

namespace CRBonnetContourTest
{
// Compare the built, indexed LODs in the common donor space. Offline clipping
// can change ordering, duplicate seam vertices and subdivide any source face.
constexpr double PositionTolerance=.003; // centimetres, includes float32 welding
constexpr double UVTolerance=.001;       // one texel at 1K, per channel

struct FTriangle
{
    uint32 Index[3];
    int32 Slot;
    FName Material;
    FVector P[3];
    FVector Normal,Center;
    double Area;
};

template<typename Visitor>
bool ReadLOD(UStaticMesh& Mesh,const FVector& Origin,Visitor Visit)
{
    CRReadyPhysicsMesh(&Mesh);
    auto* Data=Mesh.GetRenderData();
    if(!Data||Data->LODResources.IsEmpty())return false;
    auto& LOD=Data->LODResources[0];
    const auto& Position=LOD.VertexBuffers.PositionVertexBuffer;
    auto& UV=LOD.VertexBuffers.StaticMeshVertexBuffer;
    if(!Position.GetVertexData()||Position.GetNumVertices()!=UV.GetNumVertices()||
        !UV.GetNumTexCoords()||!UV.GetTexCoordData())return false;
    const auto Indices=LOD.IndexBuffer.GetArrayView();
    if(Indices.Num()<3||Indices.Num()%3)return false;
    for(uint32 I=0;I<Position.GetNumVertices();++I)
    {
        if(Position.VertexPosition(I).ContainsNaN())return false;
        for(uint32 J=0;J<UV.GetNumTexCoords();++J)
            if(UV.GetVertexUV(I,J).ContainsNaN())return false;
    }
    int32 Total=0;
    for(const auto& Section:LOD.Sections)
    {
        if(!Section.NumTriangles)continue;
        if(!Mesh.GetStaticMaterials().IsValidIndex(Section.MaterialIndex)||
           !Mesh.GetMaterial(Section.MaterialIndex)||
           uint64(Section.FirstIndex)+3ull*Section.NumTriangles>uint64(Indices.Num()))return false;
        const FName Material(*Mesh.GetMaterial(Section.MaterialIndex)->GetPathName());
        for(uint32 I=0;I<Section.NumTriangles;++I)
        {
            FTriangle T;
            T.Slot=Section.MaterialIndex;
            T.Material=Material;
            for(int32 J=0;J<3;++J)
            {
                const uint32 V=Indices[Section.FirstIndex+3*I+J];
                if(V>=Position.GetNumVertices())return false;
                T.Index[J]=V;T.P[J]=FVector(Position.VertexPosition(V))+Origin;
            }
            ++Total;
            T.Normal=(T.P[1]-T.P[0])^(T.P[2]-T.P[0]);
            T.Area=T.Normal.Size()*.5;
            if(T.Area<1.e-8)continue;
            T.Center=(T.P[0]+T.P[1]+T.P[2])/3.;
            Visit(T,UV);
        }
    }
    return Total==Indices.Num()/3;
}

struct FDonorFace
{
    FTriangle Triangle;
    const FStaticMeshVertexBuffer* UV;
    double Used=0.;
    FVector FirstMoment=FVector::ZeroVector;
};
struct FNode
{
    FBox Box{ForceInit};
    int32 Begin,End,Left=INDEX_NONE,Right=INDEX_NONE;
};
struct FMatch
{
    int32 Face=INDEX_NONE;
    double Score=DBL_MAX;
    double UVError=0.;
    bool SlotMatches=false;
};

struct FSurface
{
    TArray<FDonorFace> Faces;
    TArray<FNode> Nodes;
    bool DualDonor=false;
    uint32 UVChannels=0;
    double Area=0.,OffSurface=0.,WrongUV=0.,WrongSlot=0.,PeakUV=0.;
    int32 FragmentCount=0;

    // Median fallback bounds recursion on unevenly tessellated models. No
    // dependency on shared triangle IDs, vertex indices or the cutter itself.
    int32 Build(int32 Begin,int32 End,int32 Depth=0)
    {
        const int32 ID=Nodes.AddDefaulted();
        FNode& N=Nodes[ID];N.Begin=Begin;N.End=End;
        FBox Centers(ForceInit);
        for(int32 I=Begin;I<End;++I)
        {
            const auto& T=Faces[I].Triangle;
            for(const auto& P:T.P)N.Box+=P;
            Centers+=T.Center;
        }
        N.Box=N.Box.ExpandBy(PositionTolerance);
        if(End-Begin>8)
        {
            const FVector Size=Centers.GetSize();
            const int32 Axis=Size.X>=Size.Y&&Size.X>=Size.Z?0:Size.Y>=Size.Z?1:2;
            const double Split=Centers.GetCenter()[Axis];
            int32 Mid=Begin+Algo::Partition(Faces.GetData()+Begin,End-Begin,[=](const FDonorFace& F)
            {return F.Triangle.Center[Axis]<Split;});
            if(Mid==Begin||Mid==End||Depth>=28)Mid=Begin+(End-Begin)/2;
            const int32 Left=Build(Begin,Mid,Depth+1);
            const int32 Right=Build(Mid,End,Depth+1);
            Nodes[ID].Left=Left;Nodes[ID].Right=Right;
        }
        return ID;
    }

    void Find(int32 ID,const FTriangle& Piece,const FStaticMeshVertexBuffer& Tex,FMatch& Best) const
    {
        const auto& N=Nodes[ID];
        if(!N.Box.IsInsideOrOn(Piece.Center))return;
        if(N.Left!=INDEX_NONE)
        {
            Find(N.Left,Piece,Tex,Best);Find(N.Right,Piece,Tex,Best);
            return;
        }
        for(int32 I=N.Begin;I<N.End;++I)
        {
            const auto& F=Faces[I];
            const auto& S=F.Triangle;
            const auto* UV=F.UV;
            if((S.Normal|Piece.Normal)<=0.)continue; // reversed winding
            const FVector AB=S.P[1]-S.P[0],AC=S.P[2]-S.P[0];
            const FVector Inv=S.Normal/S.Normal.SizeSquared();
            // A combined mesh may pad the donor with fewer UV channels.
            // Every channel that actually existed on this face is required.
            const bool MissingUV=Tex.GetNumTexCoords()<UV->GetNumTexCoords()||
                (!DualDonor&&Tex.GetNumTexCoords()!=UV->GetNumTexCoords());
            double Error=0.,UVError=MissingUV?1.:0.;
            for(int32 J=0;J<3;++J)
            {
                const FVector AP=Piece.P[J]-S.P[0];
                const double B=((AP^AC)|Inv),C=((AB^AP)|Inv);
                FVector Weight(FMath::Max(0.,1.-B-C),FMath::Max(0.,B),FMath::Max(0.,C));
                Weight/=Weight.X+Weight.Y+Weight.Z;
                // Clamped reconstruction rejects coplanar vertices outside
                // the donor, not merely points off its infinite plane.
                Error=FMath::Max(Error,(AP-AB*Weight.Y-AC*Weight.Z).SizeSquared());
                if(Error>PositionTolerance*PositionTolerance)break;
                for(uint32 Channel=0;!MissingUV&&Channel<UV->GetNumTexCoords();++Channel)
                {
                    FVector2D Expected=FVector2D::ZeroVector;
                    for(int32 K=0;K<3;++K)
                        Expected+=FVector2D(UV->GetVertexUV(S.Index[K],Channel))*Weight[K];
                    const FVector2D Delta=Expected-FVector2D(Tex.GetVertexUV(Piece.Index[J],Channel));
                    UVError=FMath::Max3(UVError,FMath::Abs(Delta.X),FMath::Abs(Delta.Y));
                }
            }
            if(Error>PositionTolerance*PositionTolerance)continue;
            // Coincident original faces may legitimately have different paint
            // islands or slots. Prefer a matching donor with unconsumed area.
            // PD_2 and PD_Core may both call different materials slot 0, or
            // use different slot names for the very same material asset.
            const bool SameSlot=S.Material==Piece.Material&&(DualDonor||S.Slot==Piece.Slot);
            const double Overflow=FMath::Max(0.,F.Used+Piece.Area-S.Area)/S.Area;
            const double Score=(SameSlot?0.:1000.)+(UVError>UVTolerance?100.:0.)+
                FMath::Min(10.,Overflow)+Error+UVError;
            if(Score<Best.Score)Best={I,Score,UVError,SameSlot};
        }
    }

    void Account(const FTriangle& T,const FStaticMeshVertexBuffer& Tex)
    {
        FMatch Match;
        Find(0,T,Tex,Match);
        if(Match.Face==INDEX_NONE){OffSurface+=T.Area;return;}
        FDonorFace& F=Faces[Match.Face];
        F.Used+=T.Area;
        F.FirstMoment+=(T.Center-F.Triangle.Center)*T.Area;
        if(!Match.SlotMatches)WrongSlot+=T.Area;
        if(Match.UVError>UVTolerance)WrongUV+=T.Area;
        PeakUV=FMath::Max(PeakUV,Match.UVError);
        ++FragmentCount;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRBonnetContourTest,"CrashEscape.Damage.BonnetContour",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRBonnetContourTest::RunTest(const FString&)
{
    using namespace CRBonnetContourTest;
    TSet<int32> Models;
    for(const auto& Cut:CRBonnetCuts::Fleet)
    {
        const FString Id=FString::Printf(TEXT("BONNET_CONTOUR kind=%d "),Cut.Kind);
        auto* Source=LoadObject<UStaticMesh>(nullptr,Cut.Source);
        if(!TestNotNull(Id+TEXT("donor body"),Source))continue;
        // The original detachable panel and the new lid use the moving
        // panel's pivot. The core and new fixed body are already in car space.
        FSurface Surface;
        Surface.DualDonor=Cut.IsTrim();
        const auto Collect=[&](const FTriangle& T,const FStaticMeshVertexBuffer& UV)
        {
            Surface.Faces.Add(FDonorFace{T,&UV});
            Surface.Area+=T.Area;
            Surface.UVChannels=FMath::Max(Surface.UVChannels,UV.GetNumTexCoords());
        };
        const bool SourceOK=ReadLOD(*Source,Cut.Origin,Collect);
        if(!TestTrue(Id+TEXT("readable donor LOD0 with finite positions, UVs and sections"),
            SourceOK&&Surface.Faces.Num()>100&&Surface.Area>1000.))continue;
        if(Cut.IsTrim())
        {
            auto* Core=LoadObject<UStaticMesh>(nullptr,*Cut.CorePath());
            if(!TestNotNull(Id+TEXT("second donor PD_Core"),Core))continue;
            const int32 LidCount=Surface.Faces.Num();
            const double LidArea=Surface.Area;
            if(!TestTrue(Id+TEXT("independent readable core in vehicle space"),
                Core!=Source&&ReadLOD(*Core,FVector::ZeroVector,Collect)&&
                Surface.Faces.Num()>LidCount+100&&Surface.Area>LidArea+1000.))continue;
            AddInfo(Id+FString::Printf(TEXT("donor_panel=%d donor_core=%d panel_cm2=%.4f core_cm2=%.4f"),
                LidCount,Surface.Faces.Num()-LidCount,LidArea,Surface.Area-LidArea));
        }
        Surface.Build(0,Surface.Faces.Num());
        double Areas[2]={};
        TSet<FVector3f> LidVertices,Shared;
        bool Complete=true;
        for(bool Lid:{true,false})
        {
            const FString Path=Cut.Asset(Lid);
            auto* Mesh=LoadObject<UStaticMesh>(nullptr,*(Path+TEXT(".")+FPackageName::GetShortName(Path)));
            const FString Name=Id+(Lid?TEXT("bonnet "):TEXT("remainder "));
            if(!TestNotNull(Name+TEXT("asset"),Mesh)){Complete=false;break;}
            if(!Cut.IsTrim())
            {
                const auto& Slots=Mesh->GetStaticMaterials();
                const auto& Expected=Source->GetStaticMaterials();
                bool Materials=Slots.Num()==Expected.Num();
                for(int32 I=0;Materials&&I<Slots.Num();++I)
                    Materials=Slots[I].MaterialInterface==Expected[I].MaterialInterface&&
                        Slots[I].MaterialSlotName==Expected[I].MaterialSlotName;
                TestTrue(Name+TEXT("exact donor materials in original slots"),Materials);
            }
            const bool OK=ReadLOD(*Mesh,Lid?Cut.Origin:FVector::ZeroVector,[&](const FTriangle& T,const FStaticMeshVertexBuffer& UV)
            {
                Areas[Lid?1:0]+=T.Area;
                for(const auto& P:T.P)
                {
                    // The two local origins round differently through float32.
                    // Snap only this shared-vertex count, never the area or UV test.
                    const FVector3f V(Cut.IsTrim()?P.GridSnap(PositionTolerance):P);
                    if(Lid)LidVertices.Add(V);
                    else if(LidVertices.Contains(V))Shared.Add(V);
                }
                Surface.Account(T,UV);
            });
            if(!TestTrue(Name+TEXT("valid indexed LOD0"),OK)){Complete=false;break;}
        }
        if(!Complete)continue;
        // A missing face and its duplicate elsewhere have equal total area.
        // Check the budget on each original triangle independently. Its first
        // spatial moment also detects displaced subdivisions of the same area.
        double Gaps=0.,Overlap=0.,Shift=0.;
        for(const auto& F:Surface.Faces)
        {
            const auto& S=F.Triangle;
            Gaps+=FMath::Max(0.,S.Area-F.Used);
            Overlap+=FMath::Max(0.,F.Used-S.Area);
            const double Radius=FMath::Max3(1.,(S.P[0]-S.Center).Size(),(S.P[1]-S.Center).Size());
            Shift+=F.FirstMoment.Size()/FMath::Max(Radius,(S.P[2]-S.Center).Size());
        }
        const double Tolerance=.05+Surface.Area*2.e-6; // square centimetres
        AddInfo(Id+FString::Printf(TEXT("source=%d matched=%d uv=%u area_cm2=%.4f lid=%.4f body=%.4f shared=%d gap=%.6f double=%.6f shifted=%.6f outside=%.6f wrong_uv=%.6f max_duv=%.7f wrong_slot=%.6f tolerance=%.6f"),
            Surface.Faces.Num(),Surface.FragmentCount,Surface.UVChannels,Surface.Area,
            Areas[1],Areas[0],Shared.Num(),Gaps,Overlap,Shift,Surface.OffSurface,Surface.WrongUV,Surface.PeakUV,Surface.WrongSlot,Tolerance));
        TestTrue(Id+TEXT("distinct bonnet with shared seam"),Areas[1]>100.&&Areas[0]>Areas[1]&&Shared.Num()>=8);
        TestTrue(Id+TEXT("total oriented surface area retained"),FMath::Abs(Areas[0]+Areas[1]-Surface.Area)<=Tolerance);
        TestTrue(Id+TEXT("no displaced or reversed fragments"),Surface.OffSurface<=Tolerance);
        TestTrue(Id+TEXT("no missing or duplicate patches"),Gaps<=Tolerance&&Overlap<=Tolerance&&Shift<=Tolerance);
        TestTrue(Id+TEXT("continuous interpolated paint UVs"),Surface.WrongUV<=Tolerance);
        TestTrue(Id+TEXT("fragment sections preserve material bindings"),Surface.WrongSlot==0.);
        Models.Add(Cut.Kind);
    }
    TestEqual(TEXT("All nineteen traced panel seams"),Models.Num(),19);
    return true;
}
#endif
