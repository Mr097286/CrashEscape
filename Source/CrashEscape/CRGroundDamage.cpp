#include "CRGroundDamage.h"
#include "CRBowl.h"
#include "CRWindingTrack.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace
{
ACRGroundDamage* Find(UWorld* W)
{for(TActorIterator<ACRGroundDamage> It(W);It;++It)return *It;return nullptr;}
bool Terrain(UProceduralMeshComponent* M)
{
    if(!M)return false;
    // The full race deck is a single physics mesh. Re-cooking it for every
    // explosion stalls the race and can leave lips at adjoining ramp sections.
    // The ice tiles own their separate crack / collapse / refreeze lifecycle.
    if(M->GetOwner()&&M->GetOwner()->ActorHasTag(TEXT("CR_CircuitDeck")))return false;
    if(auto* B=Cast<ACRBowl>(M->GetOwner()))return M==B->Surface||B->CraterCollisionTiles.Contains(M);
    return M->GetCollisionObjectType()==ECC_WorldStatic&&M->IsCollisionEnabled();
}
FProcMeshVertex Mid(const FProcMeshVertex& A,const FProcMeshVertex& B)
{
    FProcMeshVertex V=A;V.Position=(A.Position+B.Position)*.5;V.Normal=(A.Normal+B.Normal).GetSafeNormal();
    V.UV0=(A.UV0+B.UV0)*.5;V.UV1=(A.UV1+B.UV1)*.5;V.UV2=(A.UV2+B.UV2)*.5;V.UV3=(A.UV3+B.UV3)*.5;
    V.Color=FMath::Lerp(FLinearColor(A.Color),FLinearColor(B.Color),.5f).ToFColor(true);
    V.Tangent.TangentX=(A.Tangent.TangentX+B.Tangent.TangentX).GetSafeNormal();return V;
}
bool SameDent(const FCRGroundDent& A,const FCRGroundDent& B)
{return A.Point==B.Point&&A.Normal==B.Normal&&A.Radius==B.Radius&&A.Depth==B.Depth;}

float Offset(const FVector& P,const FCRGroundDent& D)
{
    const FVector V=P-D.Point;const float H=FVector::DotProduct(V,D.Normal);
    if(FMath::Abs(H)>48)return 0;
    const FVector Plane=FVector::VectorPlaneProject(V,D.Normal);
    const double PlaneDistanceSquared=Plane.SizeSquared();
    if(PlaneDistanceSquared>=FMath::Square(D.Radius*1.054f))return 0;
    const float Angle=FMath::Atan2(Plane.Y,Plane.X);
    const float Edge=1.f+.035f*FMath::Sin(Angle*5)+.018f*FMath::Cos(Angle*9);
    const float R=FMath::Sqrt(PlaneDistanceSquared)/(D.Radius*Edge);
    if(R>=1)return 0;
    // Shallow smooth basin and a small broken lip. No through-holes in bridge decks.
    const float Basin=-D.Depth*FMath::Square(FMath::Max(0.f,1-FMath::Square(R/.88f)));
    const float Lip=R>.65f?(D.Radius>190?8.f:5.f)*FMath::Square(FMath::Sin(PI*(R-.65f)/.35f)):0;
    return Basin+Lip;
}
bool Refine(FProcMeshSection& S,const FTransform& T,const FCRGroundDent& D,float EdgeFraction)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(CR_TerrainSectionRefine);
    bool Touched=false;
    const float NearRadius=D.Radius*1.12f;
    const FVector Range(NearRadius);
    const FBox ImpactBox(D.Point-Range,D.Point+Range);
    const float NearRadiusSquared=FMath::Square(NearRadius);
    const float MaxEdgeSquared=FMath::Square(D.Radius*EdgeFraction);
    TArray<uint32> Indices;Indices.Reserve(S.ProcIndexBuffer.Num()+2000);TMap<uint64,uint32> Middles;
    auto Split=[&](uint32 A,uint32 B)
    {
        const uint64 Key=(uint64(FMath::Min(A,B))<<32)|FMath::Max(A,B);
        if(auto* Id=Middles.Find(Key))return *Id;
        const auto V=Mid(S.ProcVertexBuffer[A],S.ProcVertexBuffer[B]);const uint32 Id=S.ProcVertexBuffer.Add(V);Middles.Add(Key,Id);return Id;
    };
    TFunction<void(uint32,uint32,uint32,int)> Triangle;
    Triangle=[&](uint32 A,uint32 B,uint32 C,int Level)
    {
        const FVector P=T.TransformPosition(S.ProcVertexBuffer[A].Position),Q=T.TransformPosition(S.ProcVertexBuffer[B].Position),R=T.TransformPosition(S.ProcVertexBuffer[C].Position);
        if(!ImpactBox.Intersect(FBox(P.ComponentMin(Q).ComponentMin(R),P.ComponentMax(Q).ComponentMax(R))))
        {
            Indices.Append({A,B,C});
            return;
        }
        const FVector Near=FMath::ClosestPointOnTriangleToPoint(D.Point,P,Q,R);
        const FVector N=T.TransformVectorNoScale(S.ProcVertexBuffer[A].Normal+S.ProcVertexBuffer[B].Normal+S.ProcVertexBuffer[C].Normal).GetSafeNormal();
        const float Edge=FMath::Max3(FVector::DistSquared(P,Q),FVector::DistSquared(Q,R),FVector::DistSquared(R,P));
        const bool NearImpact=FVector::DotProduct(N,D.Normal)>.4f&&FMath::Abs(FVector::DotProduct(Near-D.Point,D.Normal))<48&&FVector::DistSquared(Near,D.Point)<NearRadiusSquared;
        Touched|=NearImpact;
        if(Level<12&&NearImpact&&Edge>MaxEdgeSquared)
        {
            const uint32 AB=Split(A,B),BC=Split(B,C),CA=Split(C,A);
            Triangle(A,AB,CA,Level+1);Triangle(AB,B,BC,Level+1);Triangle(CA,BC,C,Level+1);Triangle(AB,BC,CA,Level+1);return;
        }
        Indices.Append({A,B,C});
    };
    for(int I=0;I<S.ProcIndexBuffer.Num();I+=3)Triangle(S.ProcIndexBuffer[I],S.ProcIndexBuffer[I+1],S.ProcIndexBuffer[I+2],0);
    if(Middles.IsEmpty())return Touched;
    // Stitch a refined edge into its less-refined neighbour before deformation.
    // Otherwise a midpoint bent into the pit could open a hairline T-junction.
    TArray<uint32> Conforming;Conforming.Reserve(Indices.Num());
    auto Middle=[&](uint32 A,uint32 B)->const uint32*{return Middles.Find((uint64(FMath::Min(A,B))<<32)|FMath::Max(A,B));};
    TFunction<void(uint32,uint32,uint32)> Stitch;
    Stitch=[&](uint32 A,uint32 B,uint32 C)
    {
        if(const auto* AB=Middle(A,B)){Stitch(A,*AB,C);Stitch(*AB,B,C);}
        else if(const auto* BC=Middle(B,C)){Stitch(B,*BC,A);Stitch(*BC,C,A);}
        else if(const auto* CA=Middle(C,A)){Stitch(C,*CA,B);Stitch(*CA,A,B);}
        else Conforming.Append({A,B,C});
    };
    for(int I=0;I<Indices.Num();I+=3)Stitch(Indices[I],Indices[I+1],Indices[I+2]);
    S.ProcIndexBuffer=MoveTemp(Conforming);
    return Touched;
}
}
ACRGroundDamage::ACRGroundDamage()
{
    bReplicates=true;bAlwaysRelevant=true;NetUpdateFrequency=2;PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickInterval=.25f;
}
void ACRGroundDamage::BeginPlay(){Super::BeginPlay();Rebuild();}
void ACRGroundDamage::Tick(float Delta){Super::Tick(Delta);Rebuild();}
bool ACRGroundDamage::Impact(UWorld* W,const FHitResult& H,float Radius)
{
    if(!W||W->GetNetMode()==NM_Client||!H.bBlockingHit||H.ImpactNormal.Z<.4||!Terrain(Cast<UProceduralMeshComponent>(H.GetComponent())))return false;
    auto* Manager=Find(W);if(!Manager)Manager=W->SpawnActor<ACRGroundDamage>();if(!Manager)return false;
    Radius=FMath::Clamp(Radius,40.f,550.f);
    const float Depth=Radius>330&&H.GetActor()->IsA<ACRBowl>()?58.f:Radius>190?34.f:Radius>120?26.f:22.f;
    for(auto& D:Manager->Dents)if(D.Receiver==H.GetActor()&&FVector::DistSquared2D(D.Point,H.ImpactPoint)<FMath::Square(FMath::Min(Radius,D.Radius)*.65f)&&FMath::Abs(FVector::DotProduct(D.Point-H.ImpactPoint,D.Normal))<70)
    {
        if(Radius>D.Radius){D.Radius=Radius;D.Depth=FMath::Max(D.Depth,Depth);Manager->Rebuild();Manager->ForceNetUpdate();}
        return true;
    }
    // Bound mesh complexity without restoring older holes beneath cars.
    if(Manager->Dents.Num()>=128)return false;
    FCRGroundDent D;D.Receiver=H.GetActor();D.Point=H.ImpactPoint;D.Normal=H.ImpactNormal.GetSafeNormal();D.Radius=Radius;D.Depth=Depth;
    Manager->Dents.Add(D);Manager->Rebuild();Manager->ForceNetUpdate();return true;
}
void ACRGroundDamage::Rebuild()
{
    if(!HasActorBegunPlay())return;
    TRACE_CPUPROFILER_EVENT_SCOPE(CR_TerrainRebuild);
    const double Start=FPlatformTime::Seconds();bool Pending=false;int Changed=0;TSet<AActor*> Receivers;
    for(const auto& D:Dents)if(D.Receiver)Receivers.Add(D.Receiver);else Pending=true;
    for(auto* A:Receivers)
    {
        if(auto* Bowl=Cast<ACRBowl>(A))Bowl->InitializeCraterCollision();
        TInlineComponentArray<UProceduralMeshComponent*> Meshes(A);
        // The perimeter asphalt and its lane markings are decorative. Its supporting
        // grass tiles cook first, then both visual layers follow that same surface.
        auto* Support=Cast<ACRBowl>(A);
        if(Support)for(TActorIterator<ACRWindingTrack> It(GetWorld());It;++It)
            if(It->Road&&It->Road->GetNumSections()>0)Meshes.Add(It->Road);
        for(auto* M:Meshes)
        {
            const bool Circuit=Support&&M->GetOwner()->IsA<ACRWindingTrack>();
            if(!Circuit&&!Terrain(M))continue;
            bool Nearby=false;for(const auto& D:Dents)if(D.Receiver==A&&M->Bounds.GetBox().ExpandBy(D.Radius+50).IsInsideOrOn(D.Point)){Nearby=true;break;}
            if(!Nearby)continue;
            int LastUpdated=INDEX_NONE;bool CollisionChanged=false,BoundsChanged=false;
            for(int Index=0;Index<M->GetNumSections();++Index)
            {
                if(auto* B=Cast<ACRBowl>(A);B&&M==B->Surface&&(Index==0||Index==2||Index==6)&&!B->CraterCollisionTiles.IsEmpty())continue;
                auto* Section=M->GetProcMeshSection(Index);if(!Section||Section->ProcIndexBuffer.IsEmpty())continue;
                auto* Base=Bases.FindByPredicate([&](const FBaseSection& B){return B.Mesh==M&&B.Index==Index;});
                const FTransform T=M->GetComponentTransform();
                const auto WorldBox=(Base?Base->Section:*Section).SectionLocalBox.TransformBy(T);
                TArray<FCRGroundDent> Relevant;
                for(const auto& D:Dents)if(D.Receiver==A&&WorldBox.ExpandBy(D.Radius+50).IsInsideOrOn(D.Point))Relevant.Add(D);
                if(Relevant.IsEmpty()&&!Base)continue;
                int32 MatchingDents=0;
                const bool bSameTransform=Base&&Base->AppliedTransform.Equals(T);
                if(bSameTransform)
                {
                    const int32 DentsToMatch=FMath::Min(Base->Applied.Num(),Relevant.Num());
                    while(MatchingDents<DentsToMatch&&SameDent(Base->Applied[MatchingDents],Relevant[MatchingDents]))++MatchingDents;
                    if(MatchingDents==Relevant.Num()&&MatchingDents==Base->Applied.Num())continue;
                }
                // The full circuit is only two mesh sections. Reuse their undeformed
                // topology for append-only edits and retain old aligned vertices
                // outside the new crater's support.
                const bool bAppendToCircuit=Circuit&&bSameTransform&&MatchingDents==Base->Applied.Num()&&
                    !Base->RefinedCircuit.ProcVertexBuffer.IsEmpty();
                FProcMeshSection Edited=bAppendToCircuit?Base->RefinedCircuit:Base?Base->Section:*Section;
                const int32 FirstChangedDent=bAppendToCircuit?MatchingDents:0;
                bool ActualTouch=false;
                for(int32 DentIndex=FirstChangedDent;DentIndex<Relevant.Num();++DentIndex)
                    ActualTouch|=Refine(Edited,T,Relevant[DentIndex],Circuit?.105f:.34f);
                if(!ActualTouch&&!Base)continue;
                if(!Base){FBaseSection B;B.Mesh=M;B.Index=Index;B.Section=*Section;Base=&Bases.Add_GetRef(MoveTemp(B));}
                if(Circuit)Base->RefinedCircuit=Edited;
                Base->Applied=Relevant;
                Base->AppliedTransform=T;
                struct FInfluence {FVector X,Y;double ReachSquared;};
                TArray<FInfluence,TInlineAllocator<16>> Influences;
                for(const auto& Dent:Relevant)
                {
                    const FVector X=FVector::VectorPlaneProject(FVector::ForwardVector,Dent.Normal).GetSafeNormal();
                    Influences.Add({X,FVector::CrossProduct(Dent.Normal,X),FMath::Square(Dent.Radius+50.)});
                }
                struct FAlignmentTile {UProceduralMeshComponent* Mesh;FBox Bounds;};
                TArray<FAlignmentTile,TInlineAllocator<16>> AlignmentTiles;
                TArray<FBox,TInlineAllocator<16>> ChangedTileBounds;
                if(Circuit)
                {
                    for(auto Tile:Support->CraterCollisionTiles)
                    {
                        if(!Tile)continue;
                        const FBox Bounds=Tile->Bounds.GetBox().ExpandBy(FVector(2,2,90));
                        bool bUsedByDent=false,bChangedByDent=false;
                        for(int32 DentIndex=0;DentIndex<Relevant.Num();++DentIndex)
                        {
                            const auto& Dent=Relevant[DentIndex];
                            if(Bounds.ComputeSquaredDistanceToPoint(Dent.Point)>Influences[DentIndex].ReachSquared)continue;
                            bUsedByDent=true;
                            if(DentIndex>=FirstChangedDent){bChangedByDent=true;break;}
                        }
                        if(bUsedByDent)AlignmentTiles.Add({Tile.Get(),Bounds});
                        if(bChangedByDent)ChangedTileBounds.Add(Bounds);
                    }
                }
                const float MaxDeformation=Support?62.f:38.f;
                const FCollisionQueryParams Q(SCENE_QUERY_STAT(CircuitDentSurface),true);
                Edited.SectionLocalBox.Init();
                {
                    TRACE_CPUPROFILER_EVENT_SCOPE(CR_TerrainSectionDeform);
                    for(int32 VertexIndex=0;VertexIndex<Edited.ProcVertexBuffer.Num();++VertexIndex)
                    {
                        auto& V=Edited.ProcVertexBuffer[VertexIndex];
                        const FVector P=T.TransformPosition(V.Position);
                        if(bAppendToCircuit&&Section->ProcVertexBuffer.IsValidIndex(VertexIndex))
                        {
                            bool bAffected=ChangedTileBounds.ContainsByPredicate([&P](const FBox& Bounds)
                            {return Bounds.IsInsideOrOn(P);});
                            for(int32 DentIndex=FirstChangedDent;!bAffected&&DentIndex<Relevant.Num();++DentIndex)
                                if(FVector::DistSquared(P,Relevant[DentIndex].Point)<Influences[DentIndex].ReachSquared){bAffected=true;break;}
                            if(!bAffected)
                            {
                                V=Section->ProcVertexBuffer[VertexIndex];
                                Edited.SectionLocalBox+=V.Position;
                                continue;
                            }
                        }
                        const FVector N=T.TransformVectorNoScale(V.Normal).GetSafeNormal();
                        FVector Move=FVector::ZeroVector,Gradient=FVector::ZeroVector;
                        for(int32 DentIndex=0;DentIndex<Relevant.Num();++DentIndex)
                        {
                            const auto& D=Relevant[DentIndex];
                            const auto& Influence=Influences[DentIndex];
                            if(FVector::DistSquared(P,D.Point)>=Influence.ReachSquared||FVector::DotProduct(N,D.Normal)<=.4)continue;
                            Move+=D.Normal*Offset(P,D);
                            const FVector& X=Influence.X;
                            const FVector& Y=Influence.Y;
                            Gradient+=X*((Offset(P+X*2,D)-Offset(P-X*2,D))*.25)+Y*((Offset(P+Y*2,D)-Offset(P-Y*2,D))*.25);
                        }
                        Move=Move.GetClampedToMaxSize(MaxDeformation);
                        V.Position=T.InverseTransformPosition(P+Move);
                        if(Circuit&&!Move.IsNearlyZero())
                        {
                            // The visual road follows the same physical triangles as its tyres.
                            for(const auto& Tile:AlignmentTiles)
                            {
                                if(!Tile.Bounds.IsInsideOrOn(P))continue;
                                FHitResult Ground;
                                if(Tile.Mesh->LineTraceComponent(Ground,P+FVector(0,0,42),P-FVector(0,0,90),Q)&&Ground.ImpactNormal.Z>.4f)
                                {
                                    FVector Aligned=P;
                                    Aligned.Z=Ground.ImpactPoint.Z+(Index==0?1.5f:2.f);
                                    V.Position=T.InverseTransformPosition(Aligned);
                                    break;
                                }
                            }
                        }
                        V.Normal=T.InverseTransformVectorNoScale((N-Gradient).GetSafeNormal());
                        V.Tangent.TangentX=FVector::VectorPlaneProject(V.Tangent.TangentX,V.Normal).GetSafeNormal();
                        Edited.SectionLocalBox+=V.Position;
                    }
                }
                CollisionChanged|=Edited.bEnableCollision;
                const FBox Bounds=Edited.SectionLocalBox.TransformBy(T);
                BoundsChanged|=!M->Bounds.GetBox().IsInsideOrOn(Bounds.Min)||!M->Bounds.GetBox().IsInsideOrOn(Bounds.Max);
                *Section=MoveTemp(Edited);LastUpdated=Index;++Changed;
            }
            // Batch sections into one physics cook. Visual-only arena edits fit
            // inside its existing bounds and need no recook of the distant banks.
            if(LastUpdated!=INDEX_NONE)
            {
                if(CollisionChanged||BoundsChanged)
                {
                    TRACE_CPUPROFILER_EVENT_SCOPE(CR_TerrainCollisionCook);
                    const FProcMeshSection Last=*M->GetProcMeshSection(LastUpdated);
                    M->SetProcMeshSection(LastUpdated,Last);
                }
                else M->MarkRenderStateDirty();
            }
        }
    }
    // Retry unresolved network actor references, but do no per-frame terrain work.
    SetActorTickEnabled(Pending);
    if(!Dents.IsEmpty())UE_LOG(LogTemp,Display,TEXT("CR_ROCKET_TERRAIN dents=%d sections=%d changed=%d ms=%.2f"),Dents.Num(),Bases.Num(),Changed,(FPlatformTime::Seconds()-Start)*1000);
}
void ACRGroundDamage::RestoreBeforeTerrainRebuild(AActor* A)
{
    if(auto* M=Find(A->GetWorld()))for(int I=M->Bases.Num()-1;I>=0;--I)if(M->Bases[I].Mesh.IsValid()&&M->Bases[I].Mesh->GetOwner()==A)
    {M->Bases[I].Mesh->SetProcMeshSection(M->Bases[I].Index,M->Bases[I].Section);M->Bases.RemoveAt(I);}
}
void ACRGroundDamage::ReapplyAfterTerrainRebuild(AActor* A){if(auto* M=Find(A->GetWorld()))M->Rebuild();}
void ACRGroundDamage::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{Super::GetLifetimeReplicatedProps(OutLifetimeProps);DOREPLIFETIME(ACRGroundDamage,Dents);}
