#include "CRConceptRoute.h"
#include "CRConceptBowl.h"
#include "CRSavedGeometry.h"
#include "CRBowl.h"
#include "CRWindingTrack.h"
#include "CRRoadGeometry.h"
#include "CRDirtRouteShape.h"
#include "Algo/BinarySearch.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif
#include "EngineUtils.h"
#include "ProceduralMeshComponent.h"
#include "KismetProceduralMeshLibrary.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/StaticMeshComponent.h"

namespace
{
    struct FTreadPath
    {
        FVector Last=FVector::ZeroVector;
        TArray<double> Arc;
        void Add(const FVector& Point)
        {
            const double D=Arc.IsEmpty()?0.:Arc.Last()+FVector::Dist(Last,Point);
            Last=Point;Arc.Add(D);
        }

        // Interpolate a clipped vertex by its route station. Phase is tied to
        // physical travel of each tyre, including winding and climbing.
        double Travel(TConstArrayView<float> Stations,float D)const
        {
            const int32 B=FMath::Clamp(int32(Algo::LowerBound(Stations,D)),1,Arc.Num()-1);
            const double T=FMath::Clamp(double(D-Stations[B-1])/FMath::Max(.001f,Stations[B]-Stations[B-1]),0.,1.);
            return FMath::Lerp(Arc[B-1],Arc[B],T);
        }
    };

    // M_DirtWheelTracks repeats every 24 cm along each tyre trace. The
    // middle route is shorter than its winding tracks between the pools.
    // Leave the island's gameplay mask (section 0) in route coordinates.
    void MapDirtTreads(ACRConceptRoute& Route)
    {
        if(Route.Zone!=6||!Route.bDirt||Route.Points.Num()<2)return;
        auto* Ruts=Route.Road->GetProcMeshSection(5);
        if(!Ruts||Ruts->ProcVertexBuffer.IsEmpty())return;
        const auto& Points=Route.Points;
        const FTransform& Frame=Route.GetActorTransform();
        const float Length=Route.RouteLength();
        if(Length<1.f)return;
        TArray<float> Stations;
        FTreadPath Tracks[2];
        float D=0.f;
        for(int32 I=0;I<Points.Num();I++)
        {
            if(I)D+=FVector::Dist(Points[I-1],Points[I]);
            Stations.Add(D);
            const FVector F=(Points[FMath::Min(I+1,Points.Num()-1)]-Points[FMath::Max(I-1,0)]).GetSafeNormal2D();
            for(int32 Side=0;Side<2;Side++)
            {
                const float Lateral=CRDirtRouteShape::Lane(D,Length)+(Side?120.f:-120.f);
                FVector P=Frame.TransformPosition(Points[I]+FVector(-F.Y,F.X,0.)*Lateral);
                P.Z=ACRBowl::HeightAt(P)+CRDirtRouteShape::Height(D,Lateral,Length);
                Tracks[Side].Add(P);
            }
        }
        for(auto& Vertex:Ruts->ProcVertexBuffer)
        {
            const FVector World=Frame.TransformPosition(Vertex.Position);
            const float Along=Route.NearestDistance(World);
            const FVector F=Route.RouteDirection(Along).GetSafeNormal2D();
            const double Across=((World-Route.RoutePoint(Along))|FVector(-F.Y,F.X,0.))-CRDirtRouteShape::Lane(Along,Length);
            const double Span=FMath::Clamp((Across-(Across<0.?-120.:120.))/46.+.5,0.,1.);
            Vertex.UV0={Tracks[Across<0.?0:1].Travel(Stations,Along)/24.,Span};
        }
        // Only UVs changed, so avoid rebuilding the road's cooked collision.
        Route.Road->MarkRenderStateDirty();
    }

    struct FRouteMesh
    {
        TArray<FVector> V; TArray<int32> I; TArray<FVector2D> UV;
        void Tri(FVector A,FVector B,FVector C)
        {
            const int N=V.Num();V.Append({A,B,C});I.Append({N,N+1,N+2});
            for(auto P:{A,B,C})UV.Add(FVector2D(P.X,P.Y)/300.f);
        }
        void Quad(FVector A,FVector B,FVector C,FVector D){Tri(A,B,C);Tri(A,C,D);}
        void Outward(FVector A,FVector B,FVector C,FVector D,FVector Out)
        {if(FVector::DotProduct(FVector::CrossProduct(B-A,C-A),Out)>0)Quad(D,C,B,A);else Quad(A,B,C,D);}
        void Prism(const TArray<FVector>& P,bool StartCap=true,bool EndCap=true,bool BottomFace=true)
        {
            FVector Centre=FVector::ZeroVector;for(const FVector& Vertex:P)Centre+=Vertex/8;
            const int F[6][4]={{0,1,5,4},{1,2,6,5},{2,3,7,6},{3,0,4,7},{0,3,2,1},{4,5,6,7}};
            for(int i=0;i<6;++i){if((i==0&&!BottomFace)||(i==4&&!StartCap)||(i==5&&!EndCap))continue;const FVector A=P[F[i][0]],B=P[F[i][1]],C=P[F[i][2]],D=P[F[i][3]];Outward(A,B,C,D,(A+B+C+D)*.25-Centre);}
        }
        void TrimJunctions(const TArray<CRRoadGeometry::FCutout>& Cutouts,const FTransform& Transform,bool Always=false)
        {
            FRouteMesh Result;
            for(int32 K=0;K+2<I.Num();K+=3)
            {
                TArray<FVector> Polygon{Transform.TransformPosition(V[I[K]]),Transform.TransformPosition(V[I[K+1]]),Transform.TransformPosition(V[I[K+2]])};
                const bool AtGround=Polygon.ContainsByPredicate([](const FVector& P){return P.Z>ACRBowl::HeightAt(P)+220;})==false;
                if(!AtGround&&!Always){Result.Tri(V[I[K]],V[I[K+1]],V[I[K+2]]);continue;}
                for(const TArray<FVector>& Piece:CRRoadGeometry::Subtract(Polygon,Cutouts))for(int32 J=1;J+1<Piece.Num();++J)
                    Result.Tri(Transform.InverseTransformPosition(Piece[0]),Transform.InverseTransformPosition(Piece[J]),Transform.InverseTransformPosition(Piece[J+1]));
            }
            *this=MoveTemp(Result);
        }
        void Commit(UProceduralMeshComponent* C,int Section,bool Collision,bool TopSurface=false,bool FlatFaces=false)
        {
            // Weld the road grid before cooking; adjacent strips must share edges.
            if(!FlatFaces){TMap<FIntVector,int32> Weld;TArray<FVector> Vert;TArray<FVector2D> Tex;
            for(int32& Index:I){const FVector P=V[Index];const FIntVector Key(FMath::RoundToInt(P.X*100),FMath::RoundToInt(P.Y*100),FMath::RoundToInt(P.Z*100));if(const int32* Found=Weld.Find(Key))Index=*Found;else{const int32 New=Vert.Add(P);Tex.Add(UV[Index]);Weld.Add(Key,New);Index=New;}}
            V=MoveTemp(Vert);UV=MoveTemp(Tex);}
            // Tapered rails can collapse at ground level; omit their zero-area faces.
            TArray<int32> Valid;Valid.Reserve(I.Num());
            for(int32 K=0;K+2<I.Num();K+=3){const int32 A=I[K],B=I[K+1],D=I[K+2];const FVector Cross=FVector::CrossProduct(V[B]-V[A],V[D]-V[A]);if(A!=B&&B!=D&&A!=D&&Cross.SizeSquared()>1.e-4&&(!TopSurface||FMath::Abs(Cross.Z)>.011))Valid.Append({A,B,D});}
            I=MoveTemp(Valid);
            TArray<FVector> N;TArray<FProcMeshTangent> T;
            UKismetProceduralMeshLibrary::CalculateTangentsForMesh(V,I,UV,N,T);
            // Kismet smooths coincident vertices even when they have distinct indices.
            // Rail end caps need hard normals or every panel looks pinched at its joint.
            if(FlatFaces)for(int32 K=0;K+2<I.Num();K+=3)
            {const int A=I[K],B=I[K+1],D=I[K+2];const FVector Normal=FVector::CrossProduct(V[D]-V[A],V[B]-V[A]).GetSafeNormal();N[A]=N[B]=N[D]=Normal;}
            C->CreateMeshSection(Section,V,I,N,UV,TArray<FColor>(),T,Collision);
        }
    };
    UMaterialInstanceDynamic* Colour(AActor* A,FLinearColor C)
    {
        auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
        auto* M=UMaterialInstanceDynamic::Create(Base,A);M->SetVectorParameterValue(TEXT("Color"),C);return M;
    }
}
ACRConceptOilBarrel::ACRConceptOilBarrel()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    Kind=ECRPropKind::OilBarrel;IntactMesh=Cylinder.Object;
    MetalRings=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BarrelRibsAndLid"));
    MetalRings->SetupAttachment(Mesh);MetalRings->SetStaticMesh(Cylinder.Object);MetalRings->SetCollisionEnabled(ECollisionEnabled::NoCollision);MetalRings->SetCanEverAffectNavigation(false);
}
void ACRConceptOilBarrel::OnConstruction(const FTransform& T)
{
    Super::OnConstruction(T);MetalRings->ClearInstances();
    for(float Z:{-48.f,-25.f,25.f,48.f})MetalRings->AddInstance(FTransform(FRotator::ZeroRotator,FVector(0,0,Z),FVector(1.065f,1.065f,.035f)));
    MetalRings->AddInstance(FTransform(FRotator::ZeroRotator,FVector(22,0,51),FVector(.18f,.18f,.04f)));
    Mesh->SetMaterial(0,Colour(this,FLinearColor(.65f,.32f,.028f)));MetalRings->SetMaterial(0,Colour(this,FLinearColor(.13f,.105f,.06f)));
}
ACRConceptRoute::ACRConceptRoute()
{
    bReplicates=true;bAlwaysRelevant=true;SetNetUpdateFrequency(2.f);
    Road=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("VisibleRoadAndCollision"));SetRootComponent(Road);
    Road->SetMobility(EComponentMobility::Static);Road->SetCollisionProfileName(TEXT("BlockAll"));
    Road->bUseComplexAsSimpleCollision=true;Road->bUseAsyncCooking=false;Road->SetCanEverAffectNavigation(true);
    Guardrails=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("BreakableGuardrails"));Guardrails->SetupAttachment(Road);
    Guardrails->SetMobility(EComponentMobility::Movable);Guardrails->SetCollisionProfileName(TEXT("BlockAll"));
    Guardrails->bUseComplexAsSimpleCollision=true;Guardrails->bUseAsyncCooking=false;Guardrails->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Piers=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ConcreteSupports"));
    BlueRails=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BlueGuardrails"));
    YellowRails=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("YellowRailCaps"));
    for(auto* C:{Piers.Get(),BlueRails.Get(),YellowRails.Get()})
    {C->SetupAttachment(Road);C->SetMobility(EComponentMobility::Static);C->SetStaticMesh(Cube.Object);C->SetCollisionProfileName(TEXT("BlockAll"));C->SetCanEverAffectNavigation(true);}
    Points={{0,0,2},{2000,0,2}};
}
void ACRConceptRoute::OnConstruction(const FTransform& T){Super::OnConstruction(T);if(!CRReuseSavedGeometry(this,Road))Rebuild();}
void ACRConceptRoute::BeginPlay()
{
    Super::BeginPlay();
    if(!Road->GetProcMeshSection(0)||(bRails&&!bDirt&&Guardrails->GetNumSections()==0))Rebuild();
    else if(GetNetMode()!=NM_DedicatedServer)MapDirtTreads(*this);
    ApplyRailDamage();
}
float ACRConceptRoute::RouteLength() const
{float D=0;for(int i=1;i<Points.Num();++i)D+=FVector::Dist(Points[i-1],Points[i]);return D;}
FVector ACRConceptRoute::RoutePoint(float Distance) const
{
    if(Points.IsEmpty())return GetActorLocation();
    float D=FMath::Max(0.f,Distance);
    for(int i=1;i<Points.Num();++i){const float L=FVector::Dist(Points[i-1],Points[i]);if(D<=L)return GetActorTransform().TransformPosition(FMath::Lerp(Points[i-1],Points[i],D/FMath::Max(L,.01f)));D-=L;}
    return GetActorTransform().TransformPosition(Points.Last());
}
FVector ACRConceptRoute::RouteDirection(float Distance) const
{return (RoutePoint(Distance+25)-RoutePoint(Distance-25)).GetSafeNormal();}
FVector ACRConceptRoute::DirtDrivingPoint(float D) const
{
    FVector P=RoutePoint(D);if(Zone!=6)return P;
    const FVector F=RouteDirection(D);const float A=CRDirtRouteShape::Lane(D,RouteLength());
    P+=FVector(-F.Y,F.X,0)*A;P.Z=ACRBowl::HeightAt(P)+.8f+CRDirtRouteShape::Height(D,A,RouteLength());return P;
}
float ACRConceptRoute::NearestDistance(const FVector& WorldPoint) const
{
    const FVector P=GetActorTransform().InverseTransformPosition(WorldPoint);float Best=FLT_MAX,Along=0,Result=0;
    for(int i=1;i<Points.Num();++i)
    {
        const FVector A=Points[i-1],B=Points[i],FlatA(A.X,A.Y,0),FlatB(B.X,B.Y,0);
        const FVector Closest=FMath::ClosestPointOnSegment(FVector(P.X,P.Y,0),FlatA,FlatB);
        const float D=FVector::DistSquared2D(Closest,P),L=FVector::Dist(A,B);
        if(D<Best){Best=D;Result=Along+L*FVector::Dist2D(A,Closest)/FMath::Max(.01f,float(FVector::Dist2D(A,B)));}Along+=L;
    }return Result;
}
float ACRConceptRoute::DirtOffset(float Across) const
{
    const float U=FMath::Abs(Across);return (Zone==6?1.6f:1.f)*(65*U*U+80*FMath::Exp(-FMath::Square((U-.93f)/.22f)));
}
bool ACRConceptRoute::ContainsWater(const FVector& P) const
{
    if(!bDirt)return false;const float D=NearestDistance(P);const FVector C=RoutePoint(D);
    if(Zone==6){const FVector F=RouteDirection(D);return CRDirtRouteShape::Wet(D,FVector::DotProduct(P-C,FVector(-F.Y,F.X,0)),RouteLength())&&FMath::Abs(P.Z-ACRBowl::HeightAt(P)-35)<110;}
    const float Across=FVector::Dist2D(P,C)/(Width*.5f);
    for(float W:WaterDistances){const float Level=RoutePoint(W).Z+(Zone==6?-8:32);if(Zone==6){if(FMath::Square((D-W)/1200)+FMath::Square((Across*Width*.5f)/850)<.25f&&FMath::Abs(P.Z-Level)<110)return true;}else if(FMath::Abs(D-W)<850&&Across<1&&FMath::Abs(P.Z-Level)<110&&C.Z+DirtOffset(Across)<Level)return true;}return false;
}
void ACRConceptRoute::Rebuild()
{
    Road->ClearAllMeshSections();Road->ClearCollisionConvexMeshes();Piers->ClearInstances();BlueRails->ClearInstances();YellowRails->ClearInstances();
    Guardrails->ClearAllMeshSections();TMap<int32,FRouteMesh> RailPanels,CapPanels;
    if(Points.Num()<2)return;
    Width=FMath::Clamp(Width,650.f,3000.f);FRouteMesh Top,Sides,Paint,Water,Grass,Ruts,Rails,Caps,Tunnel;
    const bool SolidWedge=bJump&&Zone>=3&&Zone<=5;
    const bool ConceptBridge=ActorHasTag(TEXT("CR_ConceptBowlBridge"));
    const FTransform Transform=GetActorTransform();
    TArray<FVector> OriginalRoad;
    if(!ConceptBridge)for(int i=0;i<768;++i)OriginalRoad.Add(ACRWindingTrack::CircuitPoint(i/768.f));
    if(bDirt)OriginalRoad.Append(AdjacentRoadPoints);
    TArray<ACRConceptRoute*> FeederRoads;
    if(Zone==6&&GetWorld())for(TActorIterator<ACRConceptRoute> It(GetWorld());It;++It)if(It->Zone==5&&!It->bJump)FeederRoads.Add(*It);
    TArray<float> Dist;Dist.Add(0);for(int i=1;i<Points.Num();++i)Dist.Add(Dist.Last()+FVector::Dist(Points[i-1],Points[i]));
    auto Ground=[&](FVector P)
    {
        FVector W=Transform.TransformPosition(P);
        W.Z=(ConceptBridge?CRConceptBowl::HeightAt(W):ACRBowl::HeightAt(W))+.8f;
        return Transform.InverseTransformPosition(W).Z;
    };
    TArray<FVector> CrossSections;
    TArray<float> CrossSectionWidths;
    CrossSectionWidths.Init(Width,Points.Num());
    for(int32 I=0;I<Points.Num();++I){const FVector F=(Points[FMath::Min(I+1,Points.Num()-1)]-Points[FMath::Max(0,I-1)]).GetSafeNormal2D();CrossSections.Add(FVector(-F.Y,F.X,0));}
    bool JoinedStart=false,JoinedEnd=false;
    // Both pieces share exactly the same end cross-section, including rail corners.
    if(!bDirt&&GetWorld())for(int32 End:{0,Points.Num()-1})
    {
        const FVector Joint=Transform.TransformPosition(Points[End]);if(Joint.Z<ACRBowl::HeightAt(Joint)+100)continue;
        const FVector Away=Transform.TransformVectorNoScale(Points[End==0?1:End-1]-Points[End]).GetSafeNormal2D();
        for(TActorIterator<ACRConceptRoute> It(GetWorld());It;++It)
        {
            if(*It==this||It->bDirt||It->Points.Num()<2)continue;
            const bool bBridgeTakeoff=!ConceptBridge&&!It->ActorHasTag(TEXT("CR_ConceptBowlBridge"))&&
                ((Zone==1&&It->Zone==2&&It->bJump)||(Zone==2&&bJump&&It->Zone==1));
            if(!bBridgeTakeoff&&!FMath::IsNearlyEqual(It->Width,Width,.01f))continue;
            for(int32 OtherEnd:{0,It->Points.Num()-1})if(FVector::DistSquared(Joint,It->GetActorTransform().TransformPosition(It->Points[OtherEnd]))<.01)
            {
                const FVector OtherAway=It->GetActorTransform().TransformVectorNoScale(It->Points[OtherEnd==0?1:OtherEnd-1]-It->Points[OtherEnd]).GetSafeNormal2D();
                const FVector Forward=(End==0?Away-OtherAway:OtherAway-Away).GetSafeNormal2D();
                const FVector Shared=Transform.InverseTransformVectorNoScale(FVector(-Forward.Y,Forward.X,0));
                for(int32 J=0;J<Points.Num();++J)
                {
                    const float Distance=FMath::Abs(Dist[J]-Dist[End]);if(Distance>900)continue;
                    const float Blend=FMath::SmoothStep(0.f,1.f,1-Distance/900);
                    CrossSections[J]=FMath::Lerp(CrossSections[J],Shared,Blend).GetSafeNormal2D();
                    // The wider takeoff grows from the bridge's edge after the seam.
                    // Both surfaces and the slab walls use this same cross-section.
                    if(bBridgeTakeoff)CrossSectionWidths[J]=FMath::Lerp(Width,FMath::Min(Width,It->Width),Blend);
                }
                if(End==0)JoinedStart=true;else JoinedEnd=true;
            }
        }
    }
    auto Side=[&](int i){return CrossSections[i];};
    auto At=[&](int i,float U){
        const float ShoulderTaper=Zone==6?.43f+.57f*FMath::Clamp(FMath::Min(Dist[i],Dist.Last()-Dist[i])/4500.f,0.f,1.f):1.f;
        const float Variable=ShoulderTaper*(Zone==0?FMath::Sqrt(FMath::Max(.0025f,FMath::Sin(PI*Dist[i]/Dist.Last()))):bDirt?1.05f+.13f*FMath::Sin(Dist[i]/740)+.09f*FMath::Sin(Dist[i]/310):1.f);
        FVector P=Points[i]+Side(i)*(CrossSectionWidths[i]*.5f*U*Variable);
        if(ConceptBridge)
        {
            // Follow the asphalt's crossfall where the ramp meets the existing bank.
            // Flatten the deck sideways only after it has risen above that bank.
            const float DistanceFromMouth=FMath::Min(Dist[i],Dist.Last()-Dist[i]);
            const float Floor=Ground(P);
            const float Crossfall=Floor-Ground(Points[i]);
            P.Z=FMath::Max(double(Floor),P.Z+Crossfall*(1-FMath::SmoothStep(150.f,4600.f,DistanceFromMouth)));
        }
        else if(!bDirt&&P.Z<Ground(P)+650)
        {
            // Low bridge approaches meet the old asphalt at its actual edge.
            // Blend down before trimming instead of leaving a raised sheet over it.
            const FVector World=Transform.TransformPosition(P);double Nearest=DBL_MAX;
            for(int K=0;K<768;++K)Nearest=FMath::Min(Nearest,FVector::DistSquared2D(World,FMath::ClosestPointOnSegment(World,OriginalRoad[K],OriginalRoad[(K+1)%768])));
            const float HorizontalBlend=FMath::SmoothStep(800.f,1500.f,float(FMath::Sqrt(Nearest)));
            // The old 220 cm cutoff produced a vertical step in the road and rail.
            const float HeightBlend=FMath::SmoothStep(160.f,650.f,float(P.Z-Ground(P)));
            const float Blend=1-(1-HorizontalBlend)*(1-HeightBlend);
            P.Z=FMath::Lerp(Ground(P)+.4f,P.Z,Blend);
        }
        if(bDirt&&Zone==6)
        {
            const float Bed=CRDirtRouteShape::Height(Dist[i],U*Width*.5f*Variable,Dist.Last());
            const FVector World=Transform.TransformPosition(P);double Nearest=DBL_MAX;
            for(const FVector& Q:OriginalRoad)Nearest=FMath::Min(Nearest,FVector::DistSquared2D(World,Q));
            for(const auto* Feeder:FeederRoads){const float Edge=FVector::Dist2D(World,Feeder->RoutePoint(Feeder->NearestDistance(World)))-Feeder->Width*.5f;Nearest=FMath::Min(Nearest,FMath::Square(FMath::Max(0.,Edge+800)));}
            const float T=FMath::Clamp((FMath::Sqrt(Nearest)-800.)/200.,0.,1.);
            const float Bank=1-FMath::SmoothStep(1.45f,2.1f,FMath::Abs(U));
                        float RaisedBed=FMath::Lerp(.6f,Bed,Bank)*T*T*(3-2*T);
            // A physical dry lip encloses each pool before the road shoulder.
            // Without it the blend-to-asphalt creates a second flooded valley.
            const float RoadDistance=float(FMath::Sqrt(Nearest))+45*FMath::Sin(World.X*.006)+30*FMath::Sin(World.Y*.009);
            const float DryLip=FMath::SmoothStep(850.f,1040.f,RoadDistance)*(1-FMath::SmoothStep(1100.f,1600.f,RoadDistance));
            for(int Pool=0;Pool<3;++Pool)if(CRDirtRouteShape::PoolRadius(Dist[i],U*Width*.5f*Variable,Pool,Dist.Last())<1.25f)
                RaisedBed=FMath::Max(RaisedBed,(CRDirtRouteShape::PoolLevel(Pool)+40)*DryLip);
            P.Z=Ground(P)+RaisedBed;return P;
        }
        if(bDirt){const float Fade=FMath::Clamp(Dist[i]/650.f,0.f,1.f)*FMath::Clamp((Dist.Last()-Dist[i])/650.f,0.f,1.f);
            if(FMath::Abs(U)>1.05f)P.Z=FMath::Lerp(P.Z+DirtOffset(1.f)*Fade,Ground(P),FMath::Clamp((FMath::Abs(U)-1.05f)/1.05f,0.f,1.f));
            else P.Z+=DirtOffset(U)*Fade;
            // The new island's banks must meet the existing asphalt at grade.
            // Apply this to the physical mesh as well as its visible surface.
            if(!OriginalRoad.IsEmpty())
            {
                const FVector World=Transform.TransformPosition(P);double Nearest=DBL_MAX;
                for(const FVector& Q:OriginalRoad)Nearest=FMath::Min(Nearest,FVector::DistSquared2D(World,Q));
                const float T=FMath::Clamp((FMath::Sqrt(Nearest)-900.)/350.,0.,1.);
                P.Z=FMath::Lerp(Ground(P),P.Z,T*T*(3-2*T));
            }
            if(Zone==0){const float EdgeFade=FMath::SmoothStep(0.f,950.f,FMath::Min(Dist[i],Dist.Last()-Dist[i]));P.Z=FMath::Lerp(Ground(P),P.Z,EdgeFade);}
        }return P;
    };
    auto Bottom=[&](FVector P,int32 Section=INDEX_NONE)
    {
        if(ConceptBridge)
        {
            const float Floor=Ground(P);
            const float Lower=FMath::Max(Floor-1.f,float(P.Z)-DeckThickness);
            // At a ground junction the closed slab narrows to a zero-thickness
            // edge. An embedded vertical cap otherwise catches low rear shells
            // while their tyres are crossing the shared terrain/bridge seam.
            const float FromMouth=Section==INDEX_NONE?150.f:FMath::Min(Dist[Section],Dist.Last()-Dist[Section]);
            P.Z=FMath::Lerp(float(P.Z),Lower,FMath::SmoothStep(0.f,150.f,FromMouth));
        }
        else P.Z=SolidWedge?Ground(P)-2:P.Z-DeckThickness;
        return P;
    };
    TArray<float> Cuts=bDirt?TArray<float>{-2.1f,-1.6f,-1.3f,-1.05f,-.8f,-.5f,-.25f,0,.25f,.5f,.8f,1.05f,1.3f,1.6f,2.1f}:TArray<float>{-1,0,1};
    // Match the curved bank across each entry too. Two broad triangles left
    // a transverse ridge even when their centre met the asphalt exactly.
    if(ConceptBridge)Cuts={-1.f,-.75f,-.5f,-.25f,0.f,.25f,.5f,.75f,1.f};
    if(Zone==6){Cuts.Reset();for(int I=0;I<=56;++I)Cuts.Add(-2.1f+I*.075f);}
    // Clip water to exactly the same triangles as its physical bed. No floating ellipse edges.
    auto WetTri=[&](FVector A,FVector B,FVector C,float Level,int Pool=-1)
    {
        TArray<FVector> Input{A,B,C},Out;
        for(int k=0;k<3;++k){const FVector P=Input[k],Q=Input[(k+1)%3];const bool Pin=P.Z<Level,Qin=Q.Z<Level;if(Pin)Out.Add(P);if(Pin!=Qin)Out.Add(FMath::Lerp(P,Q,(Level-P.Z)/(Q.Z-P.Z)));}
        if(Zone!=6&&!OriginalRoad.IsEmpty()&&Out.Num()>2)
        {
            auto RoadClearance=[&](const FVector& P){double D=DBL_MAX;const FVector World=Transform.TransformPosition(P);for(const FVector& Q:OriginalRoad)D=FMath::Min(D,FVector::DistSquared2D(World,Q));return FMath::Sqrt(D)-1250.;};
            Input=Out;Out.Reset();
            for(int k=0;k<Input.Num();++k)
            {
                const FVector P=Input[k],Q=Input[(k+1)%Input.Num()];const double From=RoadClearance(P),To=RoadClearance(Q);
                if(From>=0)Out.Add(P);if((From>=0)!=(To>=0))Out.Add(FMath::Lerp(P,Q,From/(From-To)));
            }
        }
        if(Zone==6&&Pool>=0)
        {
            auto Clip=[&](auto Clearance)
            {
                Input=Out;Out.Reset();
                for(int K=0;K<Input.Num();++K){const FVector P=Input[K],Q=Input[(K+1)%Input.Num()];const float A=Clearance(P),B=Clearance(Q);if(A>=0)Out.Add(P);if((A>=0)!=(B>=0))Out.Add(FMath::Lerp(P,Q,A/(A-B)));}
            };
            Clip([&](FVector P){const FVector W=Transform.TransformPosition(P);const float D=NearestDistance(W);const FVector F=RouteDirection(D);const float Across=FVector::DotProduct(W-RoutePoint(D),FVector(-F.Y,F.X,0));return 1.f-CRDirtRouteShape::PoolRadius(D,Across,Pool,Dist.Last());});
            Clip([&](FVector P){const FVector W=Transform.TransformPosition(P);double D=DBL_MAX;for(const FVector& Q:OriginalRoad)D=FMath::Min(D,FVector::DistSquared2D(W,Q));return float(FMath::Sqrt(D))-1120.f+45*FMath::Sin(W.X*.006)+30*FMath::Sin(W.Y*.009);});
            Clip([&](FVector P){const FVector W=Transform.TransformPosition(P);double Clear=DBL_MAX;for(TActorIterator<ACRConceptRoute> It(GetWorld());It;++It)if(*It!=this&&!It->bDirt){const FVector Q=It->RoutePoint(It->NearestDistance(W));if(Q.Z<Level+100)Clear=FMath::Min(Clear,FVector::Dist2D(W,Q)-It->Width*.5-230);}return float(Clear);});
        }
        for(auto& P:Out)P.Z=Level+.35f;
        for(int k=1;k+1<Out.Num();++k)Water.Tri(Out[0],Out[k],Out[k+1]);
    };
    for(int i=0;i<Points.Num()-1;++i)
    {
        for(int c=0;c<Cuts.Num()-1;++c)
        {
            const FVector A=At(i,Cuts[c]),B=At(i,Cuts[c+1]),C=At(i+1,Cuts[c+1]),D=At(i+1,Cuts[c]);
            if(bDirt&&Zone!=6&&FMath::Abs((Cuts[c]+Cuts[c+1])*.5f)>1.3f)Grass.Quad(A,B,C,D);else Top.Quad(A,B,C,D);
            if(Zone==6)
            {
                const float Along=(Dist[i]+Dist[i+1])*.5f;const FVector Mid=Transform.TransformPosition((A+B+C+D)*.25f),F=RouteDirection(Along);
                const float Across=FVector::DotProduct(Mid-RoutePoint(Along),FVector(-F.Y,F.X,0));
                for(int Pool=0;Pool<3;++Pool)if(CRDirtRouteShape::PoolRadius(Along,Across,Pool,Dist.Last())<1.15f)
                {const float Level=Ground((A+B+C+D)*.25f)+CRDirtRouteShape::PoolLevel(Pool);WetTri(A,B,C,Level,Pool);WetTri(A,C,D,Level,Pool);}
            }
            if(bDirt&&Zone!=6&&FMath::Abs(Cuts[c])<1.1f&&FMath::Abs(Cuts[c+1])<1.1f)
                for(float W:WaterDistances)if(FMath::Abs((Dist[i]+Dist[i+1])*.5f-W)<(Zone==0?1600:850))
                {
                    if(Zone==0&&(FMath::Abs((Cuts[c]+Cuts[c+1])*.5f)>.8f||Dist[i]<950||Dist[i+1]>Dist.Last()-950))continue;
                    // Only the enclosed basin contains water; the shallow blend
                    // down to neighbouring asphalt is a dry shoulder.
                    const FVector Mid=Transform.TransformPosition((A+B+C+D)*.25f),Centre=RoutePoint(W),F=RouteDirection(W),Right(-F.Y,F.X,0);
                    const float Across=FVector::DotProduct(Mid-Centre,Right)-100*FMath::Sin(W/1700);
                    if(Zone==6&&FMath::Square(((Dist[i]+Dist[i+1])*.5f-W)/1200)+FMath::Square(Across/850)>.45f)continue;
                    const float Level=Transform.InverseTransformPosition(RoutePoint(W)+FVector(0,0,Zone==6?-8:32)).Z;WetTri(A,B,C,Level);WetTri(A,C,D,Level);
                }
        }
        if(bDirt)
        {
            if(Zone==6)
            {
                auto TrackAt=[&](int J,float Across){const float V=(.43f+.57f*FMath::Clamp(FMath::Min(Dist[J],Dist.Last()-Dist[J])/4500.f,0.f,1.f))*(1.05f+.13f*FMath::Sin(Dist[J]/740)+.09f*FMath::Sin(Dist[J]/310));return At(J,(CRDirtRouteShape::Lane(Dist[J],Dist.Last())+Across)/(Width*.5f*V));};
                for(float S:{-120.f,120.f})
                {
                    const FVector A=TrackAt(i,S-23),B=TrackAt(i,S+23),C=TrackAt(i+1,S+23),D=TrackAt(i+1,S-23);
                    bool Underwater=false;const FVector Mid=(A+B+C+D)*.25f;
                    for(int Pool=0;Pool<3;++Pool)if(Mid.Z<Ground(Mid)+CRDirtRouteShape::PoolLevel(Pool)+3&&CRDirtRouteShape::PoolRadius((Dist[i]+Dist[i+1])*.5f,CRDirtRouteShape::Lane((Dist[i]+Dist[i+1])*.5f,Dist.Last())+S,Pool,Dist.Last())<1.1f)Underwater=true;
                    if(!Underwater&&A.Z-Ground(A)>8&&B.Z-Ground(B)>8&&C.Z-Ground(C)>8&&D.Z-Ground(D)>8)
                        Ruts.Quad(A+FVector(0,0,1),B+FVector(0,0,1),C+FVector(0,0,1),D+FVector(0,0,1));
                }
            }
            continue;
        }
        for(float S:{-1.f,1.f})
        {
            const FVector A=At(i,S),B=At(i+1,S);
            Sides.Outward(Bottom(A,i),A,B,Bottom(B,i+1),Side(i)*S);
            const FVector A0=At(i,S*.965f)+FVector(0,0,1),B0=At(i+1,S*.965f)+FVector(0,0,1);
            const FVector A1=At(i,S*.935f)+FVector(0,0,1),B1=At(i+1,S*.935f)+FVector(0,0,1);
            if(S>0)Paint.Quad(A1,A0,B0,B1);else Paint.Quad(A0,A1,B1,B0);
        }
        const float ArrowDistance=1600+FMath::RoundToFloat(((Dist[i]+Dist[i+1])*.5f-1600)/2400.f)*2400;
        const bool UnderArrow=ArrowDistance>=1600&&ArrowDistance<Dist.Last()-180&&FMath::Abs((Dist[i]+Dist[i+1])*.5f-ArrowDistance)<360;
        if(!bJump&&!UnderArrow&&int(Dist[i]/250)%5<2)
            Paint.Quad(At(i,-.007f)+FVector(0,0,1),At(i,.007f)+FVector(0,0,1),At(i+1,.007f)+FVector(0,0,1),At(i+1,-.007f)+FVector(0,0,1));
        const FVector Mid=(Points[i]+Points[i+1])*.5f;const float Clearance=Mid.Z-Ground(Mid);
        if(bRails&&!bDirt)
        {
            for(float S:{-1.f,1.f})
            {
                TArray<FVector> Blue,Yellow;
                for(int J:{i,i+1})
                {
                    const FVector Edge=At(J,S);const float T=FMath::Clamp((Edge.Z-Ground(Edge)-15)/135.f,0.f,1.f),H=88*T*T*(3-2*T);
                    const FVector In=Edge-Side(J)*S*28,Out=Edge+Side(J)*S*12;
                    Blue.Append({In,Out,Out+FVector(0,0,H),In+FVector(0,0,H)});
                    Yellow.Append({In+FVector(0,0,H),Out+FVector(0,0,H),Out+FVector(0,0,H+5*T),In+FVector(0,0,H+5*T)});
                }
                if(FMath::Max(Blue[2].Z-Blue[1].Z,Blue[6].Z-Blue[5].Z)>.5f)
                {
                    const int32 Panel=int32(((Dist[i]+Dist[i+1])*.5f)/500.f)*2+(S>0?1:0);
                    if(!BrokenRailPanels.Contains(Panel))
                    {
                        const bool Start=i==0||int32(((Dist[i-1]+Dist[i])*.5f)/500.f)!=Panel/2;
                        const bool End=i==Points.Num()-2||int32(((Dist[i+1]+Dist[i+2])*.5f)/500.f)!=Panel/2;
                        RailPanels.FindOrAdd(Panel).Prism(Blue,Start,End,false);CapPanels.FindOrAdd(Panel).Prism(Yellow,Start,End,false);
                    }
                }
            }
        }
        if(TunnelFrom>=0&&Dist[i+1]>=TunnelFrom&&Dist[i]<=TunnelTo&&Clearance>700)
        {
            // Keep the original east/west gateway open through both tunnel walls.
            const FVector WorldMid=Transform.TransformPosition(Mid);
            if(FMath::Abs(WorldMid.Y)>1000)for(float S:{-1.f,1.f})
            {
                TArray<FVector> V;
                for(int J:{i,i+1}){const FVector Edge=At(J,S*.94f),In=Edge-Side(J)*S*35,Out=Edge+Side(J)*S*35;const float Floor=Ground(Edge)-5,Ceiling=Edge.Z-DeckThickness+4;V.Append({FVector(In.X,In.Y,Floor),FVector(Out.X,Out.Y,Floor),FVector(Out.X,Out.Y,Ceiling),FVector(In.X,In.Y,Ceiling)});}
                Tunnel.Prism(V);
            }
        }
    }
    if(!bDirt)
    {
        // The bank is curved across the width. Match its sampled enclosure
        // to the nine-cut driving surface, including both ground junctions.
        // Keep the solid enclosure on that same cross-section at both mouths.
        const int E=Points.Num()-1;
        if(ConceptBridge)
        {
            for(int c=0;c<Cuts.Num()-1;++c)
            {
                const float A=Cuts[c],B=Cuts[c+1];
                for(int i=0;i<Points.Num()-1;++i)Sides.Quad(Bottom(At(i,A),i),Bottom(At(i+1,A),i+1),Bottom(At(i+1,B),i+1),Bottom(At(i,B),i));
                if(!JoinedStart)Sides.Quad(At(0,A),Bottom(At(0,A),0),Bottom(At(0,B),0),At(0,B));
                if(!JoinedEnd)Sides.Quad(At(E,A),At(E,B),Bottom(At(E,B),E),Bottom(At(E,A),E));
            }
        }
        else
        {
            // Other road profiles retain their original solid enclosure.
            for(int i=0;i<Points.Num()-1;++i)Sides.Quad(Bottom(At(i,-1)),Bottom(At(i+1,-1)),Bottom(At(i+1,1)),Bottom(At(i,1)));
            if(!JoinedStart)Sides.Quad(At(0,-1),Bottom(At(0,-1)),Bottom(At(0,1)),At(0,1));
            if(!JoinedEnd)Sides.Quad(At(E,-1),At(E,1),Bottom(At(E,1)),Bottom(At(E,-1)));
        }
        if(bSupports&&!SolidWedge)for(float D=1100;D<Dist.Last()-700;D+=2400)
        {
            if(D>=NoSupportFrom&&D<=NoSupportTo)continue;
            const FVector C=Transform.InverseTransformPosition(RoutePoint(D)),F=Transform.InverseTransformVectorNoScale(RouteDirection(D)).GetSafeNormal2D(),R(-F.Y,F.X,0);
            if(ConceptBridge)
            {
                const FVector World=Transform.TransformPosition(C);
                // Keep all columns clear of the continuous lower oval.
                if(CRConceptBowl::Radius(World)<1.045f)continue;
                const float CentreFloor=Ground(C);
                float Floor=CentreFloor;
                for(float Along:{-180.f,180.f})
                    for(float Across:{-215.f,215.f})
                        Floor=FMath::Min(Floor,Ground(C+F*Along+R*Across));
                Floor-=4.f;
                const float H=C.Z-Floor-DeckThickness;
                if(C.Z-CentreFloor-DeckThickness<230)continue;
                Piers->AddInstance(FTransform(F.Rotation(),FVector(C.X,C.Y,Floor+H*.5f),FVector(2.4,3.1,H/100)));
                Piers->AddInstance(FTransform(F.Rotation(),FVector(C.X,C.Y,Floor+24),FVector(3.8,4.5,.5)));
                Piers->AddInstance(FTransform(F.Rotation(),FVector(C.X,C.Y,C.Z-DeckThickness-22),FVector(3.5,8,.45)));
                continue;
            }
            for(float S:{-1.f,1.f})
            {
                const FVector P=C+R*(S*Width*.43f);const float Floor=Ground(P),H=P.Z-Floor-DeckThickness;if(H<230)continue;
                const FVector World=Transform.TransformPosition(P);bool OnRoad=false;
                for(int K=0;K<768&&!OnRoad;++K)OnRoad=FVector::Dist2D(World,ACRWindingTrack::CircuitPoint(K/768.f))<1100;
                if(OnRoad)continue;
                Piers->AddInstance(FTransform(F.Rotation(),FVector(P.X,P.Y,Floor+H*.5f),FVector(2.2,2.2,H/100)));
                Piers->AddInstance(FTransform(F.Rotation(),FVector(P.X,P.Y,Floor+25),FVector(3.5,3.5,.5)));
            }
        }
    }
        // Project subdivided paint onto the actual deck: a tangent-plane decal
        // intersects a curved launch face and produces visibly chopped arrows.
        auto ProjectPaint=[&](FVector P)
        {
            auto Cross2=[](const FVector& A,const FVector& B){return A.X*B.Y-A.Y*B.X;};
            for(int i=0;i+2<Top.V.Num();i+=3)
            {
                const FVector A=Top.V[i],B=Top.V[i+1],C=Top.V[i+2];
                if(P.X<FMath::Min3(A.X,B.X,C.X)-.01||P.X>FMath::Max3(A.X,B.X,C.X)+.01||P.Y<FMath::Min3(A.Y,B.Y,C.Y)-.01||P.Y>FMath::Max3(A.Y,B.Y,C.Y)+.01)continue;
                const double Den=Cross2(B-A,C-A);if(FMath::Abs(Den)<.001)continue;
                const double U=Cross2(P-A,C-A)/Den,V=Cross2(B-A,P-A)/Den;
                if(U>=-.0001&&V>=-.0001&&U+V<=1.0001){P.Z=A.Z+(B.Z-A.Z)*U+(C.Z-A.Z)*V+2;return P;}
            }return P;
        };
        auto ArrowQuad=[&](FVector A,FVector B,FVector C,FVector D)
        {
            auto Point=[&](float U,float V){return ProjectPaint(FMath::Lerp(FMath::Lerp(A,B,U),FMath::Lerp(D,C,U),V));};
            for(int X=0;X<6;++X)for(int Y=0;Y<6;++Y)Paint.Quad(Point(X/6.f,Y/6.f),Point((X+1)/6.f,Y/6.f),Point((X+1)/6.f,(Y+1)/6.f),Point(X/6.f,(Y+1)/6.f));
        };
        // Large painted chevrons on jump decks, with zero collision.
        if(Zone==6)for(float T:{.12f,.38f,.65f,.94f})
        {
            const float D=T*Dist.Last();const FVector C=Transform.InverseTransformPosition(DirtDrivingPoint(D)),F=Transform.InverseTransformVectorNoScale((DirtDrivingPoint(D+40)-DirtDrivingPoint(D-40)).GetSafeNormal2D()),R(-F.Y,F.X,0);
            ArrowQuad(C+F*50,C+F*100,C-R*100,C-R*100-F*50);ArrowQuad(C+R*100-F*50,C+R*100,C+F*100,C+F*50);
        }
        for(float D=bJump?Dist.Last()*.35f:1600;Zone>0&&Zone!=6&&D<Dist.Last()-180;D+=bJump?600:2400)
        {
            if(bDirt&&WaterDistances.ContainsByPredicate([&](float W){return FMath::Abs(W-D)<700;}))continue;
            const FVector C=Transform.InverseTransformPosition(RoutePoint(D))+FVector(0,0,1.5f),F=Transform.InverseTransformVectorNoScale(RouteDirection(D)).GetSafeNormal(),R=FVector::CrossProduct(FVector::UpVector,F).GetSafeNormal();
            ArrowQuad(C+F*80,C+F*180,C-R*180,C-R*180-F*100);
            ArrowQuad(C+R*180-F*100,C+R*180,C+F*180,C+F*80);
        }
    if(!ConceptBridge)
    {
        TArray<CRRoadGeometry::FCutout> Cutouts;
        for(int32 K=0;K<768;++K)
        {
            const FVector A=ACRWindingTrack::CircuitPoint(K/768.f),B=ACRWindingTrack::CircuitPoint((K+1)/768.f),RA=ACRWindingTrack::CircuitRight(K/768.f)*800,RB=ACRWindingTrack::CircuitRight((K+1)/768.f)*800;
            Cutouts.Emplace(TArray<FVector>{A-RA,A+RA,B+RB,B-RB});
        }
        // The foreground ground-level road owns its junctions with bridge approaches.
        if(Zone==6)for(const auto* Feeder:FeederRoads)for(int32 K=0;K+1<Feeder->Points.Num();++K)
        {
            auto Edge=[&](int32 J,float S){const FVector F=(Feeder->Points[FMath::Min(J+1,Feeder->Points.Num()-1)]-Feeder->Points[FMath::Max(0,J-1)]).GetSafeNormal2D();return Feeder->GetActorTransform().TransformPosition(Feeder->Points[J]+FVector(-F.Y,F.X,0)*(Feeder->Width*.5f*S));};
            Cutouts.Emplace(TArray<FVector>{Edge(K,-1),Edge(K,1),Edge(K+1,1),Edge(K+1,-1)});
        }
        if(Zone!=7&&GetWorld())for(TActorIterator<ACRConceptRoute> It(GetWorld());It;++It)if(*It!=this&&It->Zone==7)
            for(int32 K=0;K+1<It->Points.Num();++K)
            {
                auto Edge=[&](int32 J,float S){const FVector F=(It->Points[FMath::Min(J+1,It->Points.Num()-1)]-It->Points[FMath::Max(0,J-1)]).GetSafeNormal2D();return It->GetActorTransform().TransformPosition(It->Points[J]+FVector(-F.Y,F.X,0)*(It->Width*.5f*S));};
                Cutouts.Emplace(TArray<FVector>{Edge(K,-1),Edge(K,1),Edge(K+1,1),Edge(K+1,-1)});
            }
        for(auto* Mesh:{&Top,&Sides,&Paint,&Rails,&Caps,&Grass,&Water,&Ruts})Mesh->TrimJunctions(Cutouts,Transform,bDirt);
        for(auto& Pair:RailPanels)Pair.Value.TrimJunctions(Cutouts,Transform);
        for(auto& Pair:CapPanels)Pair.Value.TrimJunctions(Cutouts,Transform);
        if(Zone==7&&GetWorld())
        {
            TArray<CRRoadGeometry::FCutout> Mouths;
            for(TActorIterator<ACRConceptRoute> It(GetWorld());It;++It)if(*It!=this&&!It->bDirt)
                for(int32 K=0;K+1<It->Points.Num();++K)
                {
                    auto Edge=[&](int32 J,float S){const FVector F=(It->Points[FMath::Min(J+1,It->Points.Num()-1)]-It->Points[FMath::Max(0,J-1)]).GetSafeNormal2D();return It->GetActorTransform().TransformPosition(It->Points[J]+FVector(-F.Y,F.X,0)*(It->Width*.5f*S));};
                    TArray<FVector> Quad{Edge(K,-1),Edge(K,1),Edge(K+1,1),Edge(K+1,-1)};
                    if(!Quad.ContainsByPredicate([](const FVector& P){return P.Z>ACRBowl::HeightAt(P)+12;}))Mouths.Emplace(MoveTemp(Quad));
                }
            Paint.TrimJunctions(Mouths,Transform);
        }
    }
    if(Zone==6)for(int K=0;K<Top.V.Num();++K){const FVector W=Transform.TransformPosition(Top.V[K]);const float D=NearestDistance(W);const FVector F=RouteDirection(D);Top.UV[K]=FVector2D(D/Dist.Last(),FVector::DotProduct(W-RoutePoint(D),FVector(-F.Y,F.X,0))/1000);}
    // Elevated spans have independent collision sections. Destroying a support
    // removes only its local span, including the road paint and underside.
    TMap<int32,FRouteMesh> Spans;
    if(!bDirt&&bSupports)for(int32 Layer=0;Layer<3;++Layer)
    {
        FRouteMesh* Input=Layer==0?&Top:Layer==1?&Sides:&Paint;FRouteMesh GroundMesh;
        for(int32 K=0;K+2<Input->I.Num();K+=3)
        {
            const FVector A=Input->V[Input->I[K]],B=Input->V[Input->I[K+1]],C=Input->V[Input->I[K+2]],Centre=(A+B+C)/3;
            if(Centre.Z<=Ground(Centre)+260){GroundMesh.Tri(A,B,C);continue;}
            struct FV {FVector P;float D;};
            const TArray<FV> Triangle={{A,NearestDistance(Transform.TransformPosition(A))},{B,NearestDistance(Transform.TransformPosition(B))},{C,NearestDistance(Transform.TransformPosition(C))}};
            const float Min=FMath::Min3(Triangle[0].D,Triangle[1].D,Triangle[2].D),Max=FMath::Max3(Triangle[0].D,Triangle[1].D,Triangle[2].D);
            for(int Chunk=FMath::FloorToInt(Min/800);Chunk<=FMath::FloorToInt(Max/800);++Chunk)
            {
                TArray<FV> Poly=Triangle;
                for(int Edge=0;Edge<2&&!Poly.IsEmpty();++Edge)
                {
                    const float Boundary=(Chunk+Edge)*800.f;TArray<FV> Clipped;
                    for(int J=0;J<Poly.Num();++J)
                    {
                        const auto& V=Poly[J];const auto& Next=Poly[(J+1)%Poly.Num()];const bool Inside=Edge?V.D<=Boundary:V.D>=Boundary,NextInside=Edge?Next.D<=Boundary:Next.D>=Boundary;
                        if(Inside)Clipped.Add(V);
                        if(Inside!=NextInside){const float Alpha=(Boundary-V.D)/(Next.D-V.D);Clipped.Add({FMath::Lerp(V.P,Next.P,Alpha),Boundary});}
                    }
                    Poly=MoveTemp(Clipped);
                }
                auto& Dest=Spans.FindOrAdd(200+Chunk*3+Layer);for(int J=1;J+1<Poly.Num();++J)Dest.Tri(Poly[0].P,Poly[J].P,Poly[J+1].P);
            }
        }
        *Input=MoveTemp(GroundMesh);
    }
    Top.Commit(Road,0,true,true);Sides.Commit(Road,1,true);Paint.Commit(Road,2,false);Water.Commit(Road,3,false);Grass.Commit(Road,4,true);Ruts.Commit(Road,5,false);Tunnel.Commit(Road,8,true);
    if(GetNetMode()!=NM_DedicatedServer)MapDirtTreads(*this);
    auto* GroundMat=LoadObject<UMaterialInterface>(nullptr,Zone==0?TEXT("/Game/Environment/Selected/MI_TrackGrass.MI_TrackGrass"):bDirt?TEXT("/Game/Environment/Selected/M_TrackDirt.M_TrackDirt"):TEXT("/Game/Environment/Selected/M_TrackAsphalt.M_TrackAsphalt"));
    Road->SetMaterial(0,GroundMat);Road->SetMaterial(1,Colour(this,FLinearColor(.02f,.19f,.43f)));Road->SetMaterial(2,Colour(this,bDirt?FLinearColor(.72f,.68f,.56f):(Zone==7||(Zone==5&&!bJump))?FLinearColor(.82f,.84f,.82f):FLinearColor(1,.68f,.04f)));
    if(Zone==6)Road->SetMaterial(0,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Selected/M_ConceptDirtIslandV3.M_ConceptDirtIslandV3")));
    Road->SetMaterial(3,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Selected/M_ConceptShallowWater.M_ConceptShallowWater")));
    Road->SetMaterial(4,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Selected/MI_TrackGrass.MI_TrackGrass")));
    Road->SetMaterial(5,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Selected/M_DirtWheelTracks.M_DirtWheelTracks")));
    Road->SetMaterial(6,Road->GetMaterial(1));Road->SetMaterial(7,Road->GetMaterial(2));Road->SetMaterial(8,Road->GetMaterial(1));
    auto ConceptMaterial=[&](const TCHAR* Name,FLinearColor Fallback)->UMaterialInterface*
    {
        const FString Path=FString::Printf(TEXT("/Game/Environment/ConceptBowl/%s.%s"),Name,Name);
        if(auto* Material=LoadObject<UMaterialInterface>(nullptr,*Path))return Material;
        return Colour(this,Fallback);
    };
    if(ConceptBridge)
    {
        Road->SetMaterial(0,ConceptMaterial(TEXT("MI_ConceptBridgeDeck"),FLinearColor(.08f,.16f,.32f)));
        Road->SetMaterial(1,ConceptMaterial(TEXT("MI_ConceptBridgeBlue"),FLinearColor(.018f,.14f,.37f)));
        Road->SetMaterial(2,ConceptMaterial(TEXT("MI_ConceptBridgePaint"),FLinearColor(.85f,.82f,.70f)));
        Piers->SetMaterial(0,ConceptMaterial(TEXT("MI_ConceptBridgeConcrete"),FLinearColor(.39f,.35f,.30f)));
    }
    else Piers->SetMaterial(0,Road->GetMaterial(1));
    for(auto& Pair:Spans){const int32 Layer=(Pair.Key-200)%3;Pair.Value.Commit(Road,Pair.Key,Layer!=2,Layer==0);Road->SetMaterial(Pair.Key,Road->GetMaterial(Layer));}
    BlueRails->SetMaterial(0,Road->GetMaterial(1));YellowRails->SetMaterial(0,Road->GetMaterial(2));
    for(auto& Pair:RailPanels){Pair.Value.Commit(Guardrails,Pair.Key*2,true,false,true);Guardrails->SetMaterial(Pair.Key*2,Road->GetMaterial(1));}
    auto* RailCap=ConceptBridge?ConceptMaterial(TEXT("MI_ConceptBridgeRail"),FLinearColor(.9f,.49f,.025f)):Road->GetMaterial(2);
    for(auto& Pair:CapPanels){Pair.Value.Commit(Guardrails,Pair.Key*2+1,false,false,true);Guardrails->SetMaterial(Pair.Key*2+1,RailCap);}
}


#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRDerbyTreadUVTest,"CrashEscape.Gameplay.DerbyTreadUV",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRDerbyTreadUVTest::RunTest(const FString& Parameters)
{
    const float Stations[]={0.f,96.f,192.f};
    FTreadPath Straight,Turn;
    for(const FVector& P:{FVector(0,0,0),FVector(96,72,0),FVector(192,72,72)})
    {
        Straight.Add({P.X,0,0});
        Turn.Add(P);
    }
    TestTrue(TEXT("Flat track retains four tread repeats per 96 cm"),
        FMath::IsNearlyEqual(Straight.Travel(Stations,96.f)/24.,4.,.001));
    TestTrue(TEXT("Bent and climbing tracks each follow their own 3D length"),
        FMath::IsNearlyEqual(Turn.Travel(Stations,192.f)/24.,10.,.001));
    TestTrue(TEXT("Clipping a track at a junction retains its phase"),
        FMath::IsNearlyEqual(Turn.Travel(Stations,144.f)/24.,7.5,.001));
    return true;
}
#endif