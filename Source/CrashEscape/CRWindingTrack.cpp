#include "CRWindingTrack.h"
#include "CRSavedGeometry.h"
#include "CRGroundDamage.h"
#include "CRBowl.h"
#include "CRConceptRoute.h"
#include "CRRoadGeometry.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
FVector ACRWindingTrack::CircuitPoint(float Progress)
{
    const float A=Progress*2*PI;
    return ACRBowl::PointOnPerimeter(A,-(4400.f+650.f*FMath::Sin(3*A)+400.f*FMath::Sin(5*A+.4f)));
}
FVector ACRWindingTrack::CircuitRight(float Progress)
{
    const FVector Forward=(CircuitPoint(Progress+.0003f)-CircuitPoint(Progress-.0003f)).GetSafeNormal2D();
    return FVector(Forward.Y,-Forward.X,0);
}
ACRWindingTrack::ACRWindingTrack()
{
    Road=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("WindingCircuit"));SetRootComponent(Road);
    Road->SetMobility(EComponentMobility::Static);Road->SetCollisionEnabled(ECollisionEnabled::NoCollision);Road->SetCanEverAffectNavigation(false);Road->SetCastShadow(false);
}
void ACRWindingTrack::OnConstruction(const FTransform& T){Super::OnConstruction(T);if(!CRReuseSavedGeometry(this,Road))Rebuild();}
void ACRWindingTrack::BeginPlay(){Super::BeginPlay();if(!Road->GetProcMeshSection(0))Rebuild();}
void ACRWindingTrack::Rebuild()
{
    if(HasActorBegunPlay())ACRGroundDamage::RestoreBeforeTerrainRebuild(this);
    Road->ClearAllMeshSections();
    TArray<FVector> V,N,PaintV,PaintN;TArray<FVector2D> UV,PaintUV;TArray<int32> I,PaintI;
    const FProcMeshSection* Apron=nullptr;
    if(GetWorld())for(TActorIterator<ACRBowl> It(GetWorld());It;++It){Apron=It->Surface->GetProcMeshSection(6);break;}
    auto FloorZ=[&](const FVector& P)
    {
        const float H=ACRBowl::HeightAt(P),D=ACRBowl::BoundaryDistance(P);
        if(!Apron||D<0||D>2200)return H;
        const int S0=FMath::FloorToInt((FMath::Atan2(P.Y,P.X)+2*PI)/(2*PI)*256)%256;
        const int R0=FMath::Clamp(FMath::FloorToInt(D/ACRBowl::OuterApron*32),0,31);
        auto Cross=[](FVector A,FVector B){return A.X*B.Y-A.Y*B.X;};
        for(int R=FMath::Max(0,R0-1);R<=FMath::Min(31,R0+1);++R)for(int DS=-1;DS<=1;++DS)for(int K=0;K<2;++K)
        {
            const int S=(S0+DS+256)%256,I0=(R*256+S)*6+K*3;
            const FVector A=Apron->ProcVertexBuffer[Apron->ProcIndexBuffer[I0]].Position,B=Apron->ProcVertexBuffer[Apron->ProcIndexBuffer[I0+1]].Position,C=Apron->ProcVertexBuffer[Apron->ProcIndexBuffer[I0+2]].Position;
            const double Den=Cross(B-A,C-A);if(FMath::Abs(Den)<.001)continue;
            const double U=Cross(P-A,C-A)/Den,W=Cross(B-A,P-A)/Den;
            if(U>=-.00001&&W>=-.00001&&U+W<=1.00001)return float(A.Z+(B.Z-A.Z)*U+(C.Z-A.Z)*W);
        }return H;
    };
    auto Strip=[&](const FVector& A,const FVector& B,const FVector& RA,const FVector& RB,float HalfWidth,bool Paint)
    {
        auto& Vert=Paint?PaintV:V;auto& Norm=Paint?PaintN:N;auto& Tex=Paint?PaintUV:UV;auto& Ind=Paint?PaintI:I;const int32 Base=Vert.Num();
        for(FVector P:{A-RA*HalfWidth,A+RA*HalfWidth,B- RB*HalfWidth,B+RB*HalfWidth})
        {P.Z=FloorZ(P)+(Paint?1.7f:1.2f);Vert.Add(P);Norm.Add(ACRBowl::NormalAt(P));Tex.Add(FVector2D(P.X,P.Y)/200);}
        Ind.Append({Base,Base+2,Base+3,Base,Base+3,Base+1});
    };
    constexpr int32 Steps=768;
    for(int32 S=0;S<Steps;++S)
    {
        const float T=float(S)/Steps,U=float(S+1)/Steps;const FVector A=CircuitPoint(T),B=CircuitPoint(U),RA=CircuitRight(T),RB=CircuitRight(U);
        Strip(A,B,RA,RB,HalfRoadWidth,false);
        // Leave the four junctions free of edge markings.
        if(FMath::Abs(A.X)>1100&&FMath::Abs(A.Y)>1100)
        {
            for(float Side:{-1.f,1.f})Strip(A+RA*(Side*755),B+RB*(Side*755),RA,RB,6,true);
            if(S%12<5)Strip(A,B,RA,RB,5,true);
        }
    }
    // Four smooth connections use the existing gateways and the actual bowl height.
    for(int32 Gate=0;Gate<4;++Gate)
    {
        const float A=Gate*PI*.5f;const FVector Start=ACRBowl::PointOnPerimeter(A,300),End=CircuitPoint(Gate*.25f);
        const FVector Right(FMath::Sin(A),-FMath::Cos(A),0);
        auto Point=[&](float T){return FMath::Lerp(Start,End,T)+Right*(180*FMath::Sin(2*PI*T)*FMath::Sin(PI*T));};
        // Match the physical apron rings exactly; an independently tessellated
        // overlay would dip below the bank between samples and show grass stripes.
        TArray<float> Cuts;for(int32 S=0;S<=80;++S)Cuts.Add(S/80.f);
        const float Distance=FVector::Dist2D(Start,End);
        for(int32 R=0;R<=32;++R){const float T=(300+R*ACRBowl::OuterApron/32)/Distance;if(T>0&&T<1)Cuts.Add(T);}
        Cuts.Sort();
        for(int32 S=0;S<Cuts.Num()-1;++S)
        {
            const float T=Cuts[S],U=Cuts[S+1];const FVector P=Point(T),Q=Point(U);
            Strip(P,Q,Right,Right,800,false);
            if(T>.1f&&T<.78f)for(float Side:{-1.f,1.f})Strip(P+Right*(Side*755),Q+Right*(Side*755),Right,Right,6,true);
        }
    }
    // A branch meets the edge of this pavement. Do not draw the main road's
    // shoulder line through the open mouth of that branch.
    TArray<CRRoadGeometry::FCutout> Junctions;
    if(GetWorld())for(TActorIterator<ACRConceptRoute> It(GetWorld());It;++It)if(!It->bDirt)
        for(int32 K=0;K+1<It->Points.Num();++K)
        {
            auto Edge=[&](int32 J,float S){const FVector F=(It->Points[FMath::Min(J+1,It->Points.Num()-1)]-It->Points[FMath::Max(0,J-1)]).GetSafeNormal2D();return It->GetActorTransform().TransformPosition(It->Points[J]+FVector(-F.Y,F.X,0)*(It->Width*.5f*S));};
            TArray<FVector> Quad{Edge(K,-1),Edge(K,1),Edge(K+1,1),Edge(K+1,-1)};
            if(!Quad.ContainsByPredicate([](const FVector& P){return P.Z>ACRBowl::HeightAt(P)+12;}))Junctions.Emplace(MoveTemp(Quad));
        }
    if(!Junctions.IsEmpty())
    {
        TArray<FVector> Vert,Norm;TArray<FVector2D> Tex;TArray<int32> Ind;
        for(int32 K=0;K+2<PaintI.Num();K+=3)
            for(const auto& Polygon:CRRoadGeometry::Subtract({PaintV[PaintI[K]],PaintV[PaintI[K+1]],PaintV[PaintI[K+2]]},Junctions))
                for(int32 J=1;J+1<Polygon.Num();++J)
                {
                    if(FVector::CrossProduct(Polygon[J]-Polygon[0],Polygon[J+1]-Polygon[0]).SizeSquared()<1.e-4)continue;
                    const int32 Base=Vert.Num();for(const FVector& P:{Polygon[0],Polygon[J],Polygon[J+1]}){Vert.Add(P);Norm.Add(ACRBowl::NormalAt(P));Tex.Add(FVector2D(P.X,P.Y)/200);}
                    Ind.Append({Base,Base+1,Base+2});
                }
        PaintV=MoveTemp(Vert);PaintN=MoveTemp(Norm);PaintUV=MoveTemp(Tex);PaintI=MoveTemp(Ind);
    }
    Road->CreateMeshSection(0,V,I,N,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
    Road->CreateMeshSection(1,PaintV,PaintI,PaintN,PaintUV,TArray<FColor>(),TArray<FProcMeshTangent>(),false);
    if(auto* Asphalt=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Selected/M_TrackAsphalt.M_TrackAsphalt")))Road->SetMaterial(0,Asphalt);
    if(auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"))){auto* M=UMaterialInstanceDynamic::Create(Base,this);M->SetVectorParameterValue(TEXT("Color"),FLinearColor(.8f,.75f,.54f));Road->SetMaterial(1,M);}
    if(HasActorBegunPlay())ACRGroundDamage::ReapplyAfterTerrainRebuild(this);
}
