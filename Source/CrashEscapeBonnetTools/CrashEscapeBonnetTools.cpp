#include "Modules/ModuleManager.h"
#include "Containers/Ticker.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "UObject/Package.h"
#include "../CrashEscape/CRBonnetCuts.h"

// Offline only. Run UnrealEditor-Cmd with -CRBakeBonnets -nullrhi -unattended.
// A runtime impact never reads render buffers or cuts geometry on the game thread.
namespace CRBonnetBake
{
using CRBonnetCuts::FCut;
struct FCorner
{
    uint32 Index;
    FVector Pos;
    FVector3f Weights;
};
using FPoly=TArray<FCorner,TInlineAllocator<10>>;
static constexpr uint32 NewIndex=MAX_uint32;

struct FPart
{
    FMeshDescription Mesh;
    FStaticMeshAttributes Attr;
    TArray<FPolygonGroupID> Groups;
    TArray<FVertexID> Vertices;
    const FStaticMeshLODResources* Buffer=nullptr;
    TArray<FStaticMaterial> Materials;
    FVector OutputOffset=FVector::ZeroVector;
    int32 SlotFor(const UStaticMesh& Source,int32 Slot)
    {
        const auto& M=Source.GetStaticMaterials()[Slot];
        if(Materials.IsValidIndex(Slot)&&Materials[Slot].MaterialInterface==M.MaterialInterface)return Slot;
        const int32 Existing=Materials.IndexOfByPredicate([&](const FStaticMaterial& Old){return Old.MaterialInterface==M.MaterialInterface;});
        if(Existing!=INDEX_NONE)return Existing;
        FStaticMaterial Next=M;
        Next.MaterialSlotName=Next.ImportedMaterialSlotName=FName(*FString::Printf(TEXT("Shell_%d"),Materials.Num()));
        Groups.Add(Mesh.CreatePolygonGroup());
        Attr.GetPolygonGroupMaterialSlotNames()[Groups.Last()]=Next.MaterialSlotName;
        return Materials.Add(Next);
    }
    FPart(const UStaticMesh& Source,const FStaticMeshLODResources& LOD,bool Lid):Attr(Mesh),Materials(Source.GetStaticMaterials())
    {
        Attr.Register();
        Attr.GetVertexInstanceUVs().SetNumChannels(FMath::Max(1u,LOD.VertexBuffers.StaticMeshVertexBuffer.GetNumTexCoords()));
        const int32 Size=Lid?LOD.GetNumTriangles()/7:LOD.GetNumTriangles();
        Mesh.ReserveNewTriangles(Size);
        Mesh.ReserveNewVertices(Size);
        Mesh.ReserveNewVertexInstances(Size*3);
        Mesh.ReserveNewEdges(Size*2);
        for(const auto& Material:Source.GetStaticMaterials())
        {
            const auto Id=Mesh.CreatePolygonGroup();
            Groups.Add(Id);
            Attr.GetPolygonGroupMaterialSlotNames()[Id]=Material.ImportedMaterialSlotName.IsNone()?Material.MaterialSlotName:Material.ImportedMaterialSlotName;
        }
    }

    FVertexInstanceID Corner(const FCorner& C,const uint32* Base)
    {
        FVertexID V=C.Index==NewIndex?FVertexID::Invalid:Vertices[C.Index];
        if(V==FVertexID::Invalid)
        {
            V=Mesh.CreateVertex();
            Attr.GetVertexPositions()[V]=FVector3f(C.Pos+OutputOffset);
            if(C.Index!=NewIndex)Vertices[C.Index]=V;
        }
        const auto VI=Mesh.CreateVertexInstance(V);
        const auto& B=Buffer->VertexBuffers.StaticMeshVertexBuffer;
        const auto& Colors=Buffer->VertexBuffers.ColorVertexBuffer;
        FVector3f N(0),T(0),Y(0);
        FVector4f Color(0,0,0,0);
        FVector2f UV[MAX_STATIC_TEXCOORDS]={};
        for(auto& P:UV)P=FVector2f::ZeroVector;
        for(int J=0;J<3;++J)
        {
            const float W=C.Weights[J];
            if(W==0.f)continue;
            const uint32 I=Base[J];
            N+=FVector3f(B.VertexTangentZ(I))*W;
            T+=FVector3f(B.VertexTangentX(I))*W;
            Y+=FVector3f(B.VertexTangentY(I))*W;
            const FLinearColor K=Colors.GetNumVertices()?FLinearColor::FromSRGBColor(Colors.VertexColor(I)):FLinearColor::White;
            Color+=FVector4f(K.R,K.G,K.B,K.A)*W;
            for(uint32 Channel=0;Channel<B.GetNumTexCoords();++Channel)UV[Channel]+=B.GetVertexUV(I,Channel)*W;
        }
        Attr.GetVertexInstanceNormals()[VI]=N.GetSafeNormal();
        Attr.GetVertexInstanceTangents()[VI]=T.GetSafeNormal();
        Attr.GetVertexInstanceBinormalSigns()[VI]=((N^T)|Y)<0?-1.f:1.f;
        Attr.GetVertexInstanceColors()[VI]=Color;
        auto UVs=Attr.GetVertexInstanceUVs();
        for(uint32 Channel=0;Channel<B.GetNumTexCoords();++Channel)UVs.Set(VI,Channel,UV[Channel]);
        return VI;
    }
    void Emit(const FPoly& Poly,int32 Slot,const uint32* Base)
    {
        for(int32 I=2;I<Poly.Num();++I)
        {
            if(((Poly[I-1].Pos-Poly[0].Pos)^(Poly[I].Pos-Poly[0].Pos)).SizeSquared()<1.e-10)continue;
            const FVertexInstanceID Corners[]={Corner(Poly[0],Base),Corner(Poly[I-1],Base),Corner(Poly[I],Base)};
            Mesh.CreateTriangle(Groups[Slot],MakeArrayView(Corners));
        }
    }
    bool Save(const FCut& S,const FString& Name)
    {
        if(Mesh.Triangles().Num()<10)return false;
        UPackage* Pkg=CreatePackage(*Name);
        Pkg->FullyLoad();
        UStaticMesh* Result=NewObject<UStaticMesh>(Pkg,*FPackageName::GetLongPackageAssetName(Name),RF_Public|RF_Standalone);
        for(auto& M:Materials)if(M.ImportedMaterialSlotName.IsNone())M.ImportedMaterialSlotName=M.MaterialSlotName;
        Result->SetStaticMaterials(Materials);
        auto& Settings=Result->AddSourceModel().BuildSettings;
        Settings.bRecomputeNormals=false;
        Settings.bRecomputeTangents=false;
        Settings.bGenerateLightmapUVs=false;
        Settings.bUseFullPrecisionUVs=true;
        Settings.bRemoveDegenerates=true;
        UStaticMesh::FBuildMeshDescriptionsParams Opt;
        // Lifted panels may become physical debris and phase outlines.
        Opt.bAllowCpuAccess=S.IsTrim()||Name.EndsWith(TEXT("_Bonnet"));
        Result->bAllowCPUAccess=Opt.bAllowCpuAccess;
        Opt.bUseHashAsGuid=true;
        if(!Result->BuildFromMeshDescriptions({&Mesh},Opt))return false;
        if(S.IsTrim())
        {
            Result->CreateBodySetup();
            auto* Setup=Result->GetBodySetup();
            Setup->InvalidatePhysicsData();
            const FBox Bounds=Result->GetBoundingBox();
            const FVector Size=Bounds.GetSize();
            FKBoxElem Box;
            Box.Center=Bounds.GetCenter();
            Box.X=Size.X*.93;Box.Y=Size.Y*.90;Box.Z=FMath::Max(3.,Size.Z*.72);
            Setup->AggGeom.BoxElems.Add(Box);
            Setup->CreatePhysicsMeshes();
        }
        const FString File=FPackageName::LongPackageNameToFilename(Name,FPackageName::GetAssetPackageExtension());
        FSavePackageArgs SaveArgs;
        SaveArgs.TopLevelFlags=RF_Public|RF_Standalone;
        SaveArgs.SaveFlags=SAVE_NoError;
        return UPackage::SavePackage(Pkg,Result,*File,SaveArgs);
    }
};

// Partition only triangles meeting an actual span of the traced seam.
// An infinite half-space clip would discard re-entrant corners by the
// headlights and would reduce a curved cowl to its shortest chord.
struct FOutline
{
    struct FSpan
    {
        FVector2D A,B;
        FBox2D Bounds;
        FVector2D Normal;
    };
    TArray<FSpan> Spans;
    FBox2D Bounds{ForceInit};
    const FCut& S;
    explicit FOutline(const FCut& In):S(In)
    {
        auto Edge=[this](FVector2D A,FVector2D B)
        {
            FBox2D Box(ForceInit);Box+=A;Box+=B;
            Bounds+=Box;
            Spans.Add({A,B,Box,FVector2D(A.Y-B.Y,B.X-A.X).GetSafeNormal()});
        };
        for(int32 I=1;I<S.Trace.Num();++I)
        {
            const FVector2D A=S.Trace[I-1],B=S.Trace[I];
            Edge(A,B);
            Edge({B.X,-B.Y},{A.X,-A.Y});
        }
    }

    bool Inside(FVector2D P) const
    {
        bool In=false;
        for(const auto& E:Spans)
        {
            if((E.A.Y>P.Y)==(E.B.Y>P.Y))continue;
            if(P.X<E.A.X+(P.Y-E.A.Y)*(E.B.X-E.A.X)/(E.B.Y-E.A.Y))In=!In;
        }
        return In;
    }

    template<typename FDistance>
    static void Divide(const FPoly& Poly,FDistance Signed,FPoly& Left,FPoly& Right)
    {
        FCorner A=Poly.Last();
        double DA=Signed(A.Pos);
        for(const auto& B:Poly)
        {
            const double DB=Signed(B.Pos);
            if((DB<0)!=(DA<0))
            {
                const double T=DA/(DA-DB);
                const FCorner P{NewIndex,A.Pos+(B.Pos-A.Pos)*T,A.Weights+(B.Weights-A.Weights)*float(T)};
                Left.Add(P);Right.Add(P);
            }
            (DB<0?Right:Left).Add(B);
            A=B;DA=DB;
        }
    }

    void Split(FPoly& Poly,int32 Slot,const uint32* Base,FPart& Lid,FPart& Body) const
    {
        FBox2D Box(ForceInit);
        for(const auto& C:Poly)Box+=FVector2D(C.Pos);
        if(!Bounds.Intersect(Box)){Body.Emit(Poly,Slot,Base);return;}
        {
            // Reject the grille, lower bumper and floor below the top skin.
            auto Height=[this](FVector P){return P.Z-S.Floor(P.X);};
            const double A=Height(Poly[0].Pos),B=Height(Poly[1].Pos),C=Height(Poly[2].Pos);
            if(FMath::Max3(A,B,C)<0){Body.Emit(Poly,Slot,Base);return;}
            if(FMath::Min3(A,B,C)<0)
            {
                FPoly Above,Below;
                Divide(Poly,Height,Above,Below);
                Body.Emit(Below,Slot,Base);Poly=MoveTemp(Above);
            }
        }
        TArray<FPoly,TInlineAllocator<3>> Pieces;
        Pieces.Add(MoveTemp(Poly));
        for(const FSpan& Edge:Spans)
        {
            if(!Edge.Bounds.Intersect(Box))continue;
            auto Signed=[&Edge](FVector P){return (FVector2D(P)-Edge.A)|Edge.Normal;};
            for(int32 I=Pieces.Num()-1;I>=0;--I)
            {
                bool L=false,R=false;
                for(const auto& Corner:Pieces[I])
                {
                    const double D=Signed(Corner.Pos);
                    L|=D>1.e-7;R|=D< -1.e-7;
                }
                if(!L||!R)continue;
                FPoly Left,Right;
                Divide(Pieces[I],Signed,Left,Right);
                Pieces[I]=MoveTemp(Left);Pieces.Add(MoveTemp(Right));
            }
        }
        for(const auto& Piece:Pieces)
        {
            if(Piece.Num()<3)continue;
            FVector2D Centre(0.,0.);
            for(const auto& Corner:Piece)Centre+=FVector2D(Corner.Pos);
            (Inside(Centre/Piece.Num())?Lid:Body).Emit(Piece,Slot,Base);
        }
    }
};
bool Bake(const FCut& S)
{
    UStaticMesh* Source=LoadObject<UStaticMesh>(nullptr,S.Source);
    if(!Source||!Source->GetRenderData()||Source->GetRenderData()->LODResources.IsEmpty())return false;
    const auto& L=Source->GetRenderData()->LODResources[0];
    FPart Lid(*Source,L,true),Body(*Source,L,false);
    Lid.OutputOffset=-S.Origin;
    const FOutline Outline(S);
    auto Import=[&](UStaticMesh& Donor,const FVector& Location)
    {
        const auto& Buffers=Donor.GetRenderData()->LODResources[0];
        const auto& V=Buffers.VertexBuffers.PositionVertexBuffer;
        TArray<uint32> Index;
        Buffers.IndexBuffer.GetCopy(Index);
        if(Index.IsEmpty()||!V.GetNumVertices())return false;
        for(auto* Part:{&Lid,&Body})
        {
            Part->Buffer=&Buffers;
            Part->Vertices.Init(FVertexID::Invalid,V.GetNumVertices());
        }
        for(const auto& Section:Buffers.Sections)
        {
            const int32 Slot=Lid.SlotFor(Donor,Section.MaterialIndex);
            if(Slot!=Body.SlotFor(Donor,Section.MaterialIndex))return false;
            for(uint32 I=Section.FirstIndex;I<Section.FirstIndex+3*Section.NumTriangles;I+=3)
            {
                FPoly Poly;
                const uint32* Base=Index.GetData()+I;
                for(int J=0;J<3;++J)
                {
                    FVector3f W(0);W[J]=1.f;
                    Poly.Add({Base[J],FVector(V.VertexPosition(Base[J]))+Location,W});
                }
                Outline.Split(Poly,Slot,Base,Lid,Body);
            }
        }
        return true;
    };
    if(!Import(*Source,S.Origin))return false;
    // Intakes and corners can span two donors. Join in body coordinates
    // before clipping, then return the lid to its original mount space.
    if(S.IsTrim())
    {
        UStaticMesh* Core=LoadObject<UStaticMesh>(nullptr,*S.CorePath());
        if(!Core||!Core->GetRenderData()||Core->GetRenderData()->LODResources.IsEmpty()||
            !Import(*Core,FVector::ZeroVector))return false;
    }
    UE_LOG(LogTemp,Display,TEXT("CR_BAKE_BONNET model=%d lid=%d body=%d"),S.Kind,Lid.Mesh.Triangles().Num(),Body.Mesh.Triangles().Num());
    return Lid.Save(S,S.Asset(true))&&Body.Save(S,S.Asset(false));
}
class FTools final:public IModuleInterface
{
public:
    void StartupModule() override
    {
        if(!FApp::IsUnattended()||!FParse::Param(FCommandLine::Get(),TEXT("CRBakeBonnets")))return;
        int32 Only=-1;
        FParse::Value(FCommandLine::Get(),TEXT("CRBakeKind="),Only);
        bool Failed=false;
        for(const auto& S:CRBonnetCuts::Fleet)
            if((Only<0||S.Kind==Only)&&!Bake(S))
            {
                Failed=true;
                UE_LOG(LogTemp,Error,TEXT("CR_BAKE_FAILED model=%d"),S.Kind);
            }
        // Let the editor finish constructing its main frame before requesting
        // shutdown. An exit inside StartupModule tears down partially built UI.
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Failed](float)
        {
            FPlatformMisc::RequestExitWithStatus(false,Failed?1:0);
            return false;
        }),1.0f);
    }
};
}
IMPLEMENT_MODULE(CRBonnetBake::FTools,CrashEscapeBonnetTools)
