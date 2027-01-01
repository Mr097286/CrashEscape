#include "CRMeteorEvent.h"
#include "CRGroundDamage.h"
#include "CRBowl.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

bool ACRBowl::TraceSurface(FHitResult& Hit,const FVector& Start,const FVector& End,const FCollisionQueryParams& Params) const
{
    bool Found=Surface->LineTraceComponent(Hit,Start,End,Params);float Best=Found?Hit.Distance:FLT_MAX;
    for(auto Tile:CraterCollisionTiles)
    {
        FHitResult H;if(Tile->LineTraceComponent(H,Start,End,Params)&&H.Distance<Best){Hit=H;Best=H.Distance;Found=true;}
    }
    return Found;
}

void ACRBowl::InitializeCraterCollision()
{
    if(!CraterCollisionTiles.IsEmpty())return;
    auto* Floor=Surface->GetProcMeshSection(0);if(!Floor||Floor->ProcIndexBuffer.IsEmpty())return;
    TRACE_CPUPROFILER_EVENT_SCOPE(CR_PrepareCraterCollision);
    // Visible terrain and collision use the same small patches. Include banks
    // and the outer apron so their first explosion cannot rebuild a whole ring.
    TArray<TMap<int32,int32>> Remaps;
    for(int SourceSection:{0,2,6})
    {
    Floor=Surface->GetProcMeshSection(SourceSection);if(!Floor)continue;
    TMap<FIntPoint,int32> Cells;const float CellSize=SourceSection==6?3000.f:1500.f;
    for(int K=0;K<Floor->ProcIndexBuffer.Num();K+=3)
    {
        const FVector Centre=(Floor->ProcVertexBuffer[Floor->ProcIndexBuffer[K]].Position+Floor->ProcVertexBuffer[Floor->ProcIndexBuffer[K+1]].Position+Floor->ProcVertexBuffer[Floor->ProcIndexBuffer[K+2]].Position)/3;
        const FIntPoint Cell(FMath::FloorToInt(Centre.X/CellSize),FMath::FloorToInt(Centre.Y/CellSize));
        int32* Found=Cells.Find(Cell);int32 Tile;
        if(Found)Tile=*Found;else{Tile=CraterTiles.AddDefaulted();CraterTiles[Tile].SourceSection=SourceSection;Remaps.AddDefaulted();Cells.Add(Cell,Tile);}
        for(int J=0;J<3;++J)
        {
            const int32 Global=Floor->ProcIndexBuffer[K+J];auto* Local=Remaps[Tile].Find(Global);
            if(Local)CraterTiles[Tile].Indices.Add(*Local);
            else{const int32 Id=CraterTiles[Tile].SourceVertices.Add(Global);Remaps[Tile].Add(Global,Id);CraterTiles[Tile].Indices.Add(Id);}
        }
    }
    }
    for(const auto& Data:CraterTiles)
    {
        Floor=Surface->GetProcMeshSection(Data.SourceSection);
        auto* Tile=NewObject<UProceduralMeshComponent>(this);Tile->SetupAttachment(Surface);Tile->SetVisibility(true);Tile->SetHiddenInGame(false);Tile->SetCastShadow(false);
        Tile->SetCanEverAffectNavigation(false);Tile->SetCollisionProfileName(TEXT("BlockAll"));Tile->ComponentTags.Add(TEXT("CR_PhaseSupport"));Tile->RegisterComponent();
        FProcMeshSection Patch;Patch.bEnableCollision=true;Patch.SectionLocalBox.Init();
        for(int Id:Data.SourceVertices){Patch.ProcVertexBuffer.Add(Floor->ProcVertexBuffer[Id]);Patch.SectionLocalBox+=Floor->ProcVertexBuffer[Id].Position;}
        for(int Id:Data.Indices)Patch.ProcIndexBuffer.Add(Id);
        Tile->SetMaterial(0,Surface->GetMaterial(Data.SourceSection));Tile->SetProcMeshSection(0,Patch);CraterCollisionTiles.Add(Tile);
    }
    for(int SourceSection:{0,2,6})if(auto* Original=Surface->GetProcMeshSection(SourceSection))
    {FProcMeshSection Visual=*Original;Visual.bEnableCollision=false;Visual.bSectionVisible=false;Surface->SetProcMeshSection(SourceSection,Visual);}
}

float CRMeteor::CraterOffset(const FVector& P,const FVector& C)
{
    // Almost all arena vertices are outside every crater. Avoid trigonometry
    // and square roots for those vertices, including normal derivative probes.
    if(FVector::DistSquared2D(P,C)>=FMath::Square(Radius*1.061f))return 0;
    const float A=FMath::Atan2(P.Y-C.Y,P.X-C.X);
    const float Edge=1.f+.035f*FMath::Sin(5*A)+.025f*FMath::Cos(9*A);
    const float R=FVector::Dist2D(P,C)/(Radius*Edge);
    if(R>=1)return 0;
    const float Basin=-Depth*FMath::Square(FMath::Max(0.f,1-FMath::Square(R/.82f)));
    const float Lip=R>.58f?64.f*FMath::Square(FMath::Sin(PI*FMath::Clamp((R-.58f)/.42f,0.f,1.f))):0;
    return Basin+Lip;
}

bool ACRBowl::AddMeteorCrater(const FVector& WorldPoint)
{
    if(!HasAuthority())return false;
    const FVector P=GetActorTransform().InverseTransformPosition(WorldPoint);
    if(BoundaryDistance(P)>-3400)return false;
    for(const FVector& C:MeteorCraters)if(FVector::DistSquared2D(C,P)<FMath::Square(CRMeteor::Radius*1.8f))return false;
    if(MeteorCraters.Num()>=8)return false;
    MeteorCraters.Add(P);RebuildMeteorCraters();ForceNetUpdate();return true;
}

void ACRBowl::RebuildMeteorCraters()
{
    TRACE_CPUPROFILER_EVENT_SCOPE(CR_RebuildMeteorCrater);
    const double Started=FPlatformTime::Seconds();
    ACRGroundDamage::RestoreBeforeTerrainRebuild(this);
    InitializeCraterCollision();
    auto* Section=Surface->GetProcMeshSection(0);if(!Section)return;
    // Keep the saved, authored terrain as the base; repeated impacts never stack deformation.
    if(MeteorOriginalFloor.Num()!=Section->ProcVertexBuffer.Num())
    {
        MeteorOriginalFloor.Reset();MeteorOriginalNormals.Reset();for(const auto& V:Section->ProcVertexBuffer){MeteorOriginalFloor.Add(V.Position);MeteorOriginalNormals.Add(V.Normal);}
    }
    TArray<FVector> V=MeteorOriginalFloor,N;TArray<FVector2D> UV;TArray<int32> I;TArray<FProcMeshTangent> T;
    auto Offset=[&](const FVector& P){float D=0;for(const FVector& C:MeteorCraters)D+=CRMeteor::CraterOffset(P,C);return D;};
    for(int32 K=0;K<V.Num();++K)
    {
        const FVector P=V[K],Base=MeteorOriginalNormals[K];V[K].Z+=Offset(P);UV.Add(Section->ProcVertexBuffer[K].UV0);
        // Local derivatives avoid the generic tangent builder's quadratic coincident-vertex search.
        const float DX=(Offset(P+FVector(3,0,0))-Offset(P-FVector(3,0,0)))/6;
        const float DY=(Offset(P+FVector(0,3,0))-Offset(P-FVector(0,3,0)))/6;
        const FVector Normal=FVector(Base.X/FMath::Max(.01,Base.Z)-DX,Base.Y/FMath::Max(.01,Base.Z)-DY,1).GetSafeNormal();
        N.Add(Normal);T.Add(FProcMeshTangent(FVector(1,0,-Normal.X/FMath::Max(.01,Normal.Z)).GetSafeNormal(),false));
    }
    for(uint32 Index:Section->ProcIndexBuffer)I.Add(int32(Index));
    Surface->UpdateMeshSection_LinearColor(0,V,N,UV,TArray<FLinearColor>(),T);
    int32 UpdatedTiles=0;
    for(int K=0;K<CraterTiles.Num();++K)
    {
        const auto& Data=CraterTiles[K];if(Data.SourceSection!=0)continue;auto* Tile=CraterCollisionTiles[K].Get();const auto* Old=Tile->GetProcMeshSection(0);
        bool Changed=false;for(int J=0;J<Data.SourceVertices.Num();++J)if(!Old->ProcVertexBuffer[J].Position.Equals(V[Data.SourceVertices[J]],.001f)){Changed=true;break;}
        if(!Changed)continue;
        TArray<FVector> P,Normals;TArray<FVector2D> PatchUV;TArray<FColor> PatchColor;TArray<FProcMeshTangent> PatchTangents;
        for(int Id:Data.SourceVertices){P.Add(V[Id]);Normals.Add(N[Id]);PatchUV.Add(UV[Id]);PatchColor.Add(Section->ProcVertexBuffer[Id].Color);PatchTangents.Add(T[Id]);}
        // Recreate only changed physics patches: no asynchronous interval with
        // an invisible old floor, no decimation, and no seam approximation.
        Tile->CreateMeshSection(0,P,Data.Indices,Normals,PatchUV,PatchColor,PatchTangents,true);++UpdatedTiles;
    }
    UE_LOG(LogTemp,Display,TEXT("CR_CRATER_PATCHES changed=%d total=%d"),UpdatedTiles,CraterTiles.Num());
    if(GetNetMode()==NM_DedicatedServer)
    {
        ACRGroundDamage::ReapplyAfterTerrainRebuild(this);
        UE_LOG(LogTemp,Display,TEXT("CR_METEOR_CRATER count=%d floor_vertices=%d server_collision_only=1 update_ms=%.2f"),MeteorCraters.Num(),V.Num(),(FPlatformTime::Seconds()-Started)*1000);
        return;
    }
    // A feathered scorch follows the actual crater triangles, never a flat disk across the hole.
    TArray<FVector> S,SN;TArray<FVector2D> SU;TArray<FLinearColor> C;TArray<int32> SI;
    TArray<float> VertexAlpha;VertexAlpha.Init(0.f,V.Num());
    for(int32 Id=0;Id<V.Num();++Id)for(const FVector& Centre:MeteorCraters)
    {
        const float DistanceSq=FVector::DistSquared2D(V[Id],Centre);
        if(DistanceSq<FMath::Square(CRMeteor::Radius*1.08f))VertexAlpha[Id]=FMath::Max(VertexAlpha[Id],FMath::Clamp((1.08f-FMath::Sqrt(DistanceSq)/CRMeteor::Radius)*4.f,0.f,.94f));
    }
    for(int32 K=0;K<I.Num();K+=3)
    {
        const float Alpha[3]={VertexAlpha[I[K]],VertexAlpha[I[K+1]],VertexAlpha[I[K+2]]};
        if(Alpha[0]+Alpha[1]+Alpha[2]<=0)continue;
        const int32 First=S.Num();
        for(int32 J=0;J<3;++J){const int32 Id=I[K+J];S.Add(V[Id]+N[Id]*1.1f);SN.Add(N[Id]);SU.Add(UV[Id]);C.Add(FLinearColor(.065f,.042f,.023f,Alpha[J]));SI.Add(First+J);}
    }
    MeteorScorch->CreateMeshSection_LinearColor(0,S,SI,SN,SU,C,TArray<FProcMeshTangent>(),false);
    MeteorScorch->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/Meteor/M_MeteorScorch.M_MeteorScorch")));
    ACRGroundDamage::ReapplyAfterTerrainRebuild(this);
    UE_LOG(LogTemp,Display,TEXT("CR_METEOR_CRATER count=%d floor_vertices=%d scorch_triangles=%d update_ms=%.2f"),MeteorCraters.Num(),V.Num(),SI.Num()/3,(FPlatformTime::Seconds()-Started)*1000);
}
