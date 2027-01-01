#include "CRFoundryRoad.h"
#include "CRRiverCourse.h"
#include "CRTrackFork.h"
#include "CRPolarPort.h"
#include "CRFoundryRoadside.h"
#include "Engine/World.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Actor.h"

#include "CRKerb.inl"

namespace CRFoundryRoad
{
    namespace
    {
        struct FSample{double X,Y,Z,FX,FY;};
        #include "CRFoundryRoute.inl"
        constexpr int32 N=UE_ARRAY_COUNT(Route);
        constexpr double Step=LengthCM*CRFoundryRoadside::PlanScale/N;
        FVector Centre(int32 I){const auto& A=Route[I%N];return {A.X*CRFoundryRoadside::PlanScale,A.Y*CRFoundryRoadside::PlanScale,A.Z};}
        FVector Right(int32 I){const auto& A=Route[I%N];return {-A.FY,A.FX,0};}
        UProceduralMeshComponent* Strip(AActor* Owner,const TCHAR* Label)
        {
            auto* Mesh=NewObject<UProceduralMeshComponent>(Owner,FName(Label));
            Mesh->SetMobility(EComponentMobility::Static);
            Mesh->SetupAttachment(Owner->GetRootComponent());
            Mesh->SetCollisionProfileName(TEXT("BlockAll"));
            Mesh->SetCollisionObjectType(ECC_WorldStatic);
            Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Mesh->SetCanEverAffectNavigation(false);Mesh->bUseComplexAsSimpleCollision=true;
            Mesh->bUseAsyncCooking=false;Mesh->SetCastShadow(false);
            Mesh->RegisterComponent();
            return Mesh;
        }
    }
    double Length(){return LengthCM*CRFoundryRoadside::PlanScale;}
    FVector World(double X,double Y,double Z){return {-Z*100.,X*100.,Y*100.};}
    FVector Point(double S,double Side,double Up)
    {
        const double U=S/Step;
        const int32 K=FMath::FloorToInt(U),I=(K%N+N)%N;
        return FMath::Lerp(Centre(I),Centre(I+1),U-K)+FMath::Lerp(Right(I),Right(I+1),U-K)*Side+FVector(0,0,Up);
    }
    FRotator Rotation(double S){return (Point(S+Step*3)-Point(S-Step*3)).Rotation();}
    double Project(const FVector& P,double& Out)
    {
        double Best=MAX_dbl;int32 Guess=0;
        for(int32 I=0;I<N;I+=10)
        {
            const double D=FVector::DistSquared2D(P,Centre(I));
            if(D<Best){Best=D;Guess=I;}
        }
        Best=MAX_dbl;double Along=0;Out=0;
        for(int32 K=Guess-11;K<=Guess+11;++K)
        {
            int32 I=(K+N)%N;
            const FVector E=Centre(I+1)-Centre(I),D=P-Centre(I);
            const double Alpha=FMath::Clamp((D.X*E.X+D.Y*E.Y)/FMath::Max(E.SizeSquared2D(),1.),0.,1.);
            const FVector Offset=D-Alpha*E;
            if(Offset.SizeSquared2D()<Best){
                Best=Offset.SizeSquared2D();Along=(I+Alpha)*Step;
                Out=Offset.Dot(FMath::Lerp(Right(I),Right(I+1),Alpha));
            }
        }
        return Along>=Length()?0:Along;
    }
    // The FPM scene was authored at the old width. Clear only the verges
    // next to the elevated lane and the new riverside vista, never the deck.
    void OpenBypass(FProcMeshSection& Section,const FString& Kind)
    {
        if(Kind==TEXT("Sky")||Kind==TEXT("River"))return;
        const double Scale=CRFoundryRoadside::PlanScale;
        const FVector Min(-8800,-18200,-3000), Max(22000,14900,14200);
        const FBox Bounds(Min,Max);
        if(!Bounds.Intersect(Section.SectionLocalBox))return;
        TArray<bool> Trim;
        Trim.Init(false,Section.ProcVertexBuffer.Num());

        const double L=Length();
        for(int32 I=0;I<Trim.Num();++I)
        {
            auto& Vertex=Section.ProcVertexBuffer[I];
            FVector P=Vertex.Position;
            if(!Bounds.IsInside(P))continue;
            P.X*=Scale;P.Y*=Scale;
            double Side=0;
            const double D=Project(P,Side);
            const double T=D/L;
            const double Z=P.Z-Point(D).Z;
            // The FP01 pipe rack was moved as one assembly before bending the valley.
            if(int32(Vertex.UV3.X)&2)continue;
            // The fourth vessel starts at .538, where the fork is already
            // under 15 m wide. Only the original right rail needs removal there.
            const double Outer=T>.537?1440.:3290.;
            const bool Branch=T>.393&&T<.543&&Side>1100.&&Side<Outer&&Z> -72.;
            const bool River=T>.423&&T<.501&&Side< -1325.&&Side> -5550.&&Z> -525.;
            // The road-side lip of the old direction signs extended past
            // the cut and left a few slivers suspended above the guardrail.
            const bool Sign=T>.422&&T<.432&&Side< -1237.&&Side> -1490.&&Z>132.;
            Trim[I]=Branch||River||Sign;
        }
        auto& Indices=Section.ProcIndexBuffer;
        int32 Out=0;
        for(int32 I=0;I+2<Indices.Num();I+=3)
        {
            if(Trim[Indices[I]]||Trim[Indices[I+1]]||Trim[Indices[I+2]])continue;
            for(int32 J=0;J<3;++J)Indices[Out++]=Indices[I+J];
        }
        Indices.SetNum(Out,EAllowShrinking::No);
    }
    void Build(AActor* Owner){FCRTrack(false).Build(Owner);}
}
FCRTrack::FCRTrack(const UWorld* W):River(W&&FCString::Atoi(W->URL.GetOption(TEXT("River="),TEXT("0")))==1),Polar(W&&FCString::Atoi(W->URL.GetOption(TEXT("Polar="),TEXT("0")))==1){if(Polar)River=false;}
double FCRTrack::Length()const{return Polar?CRPolarPort::Length():River?CRRiverCourse::Length():CRFoundryRoad::Length();}
FVector FCRTrack::Point(double S,double Side,double Up)const{return Polar?CRPolarPort::Point(S,Side,Up):River?CRRiverCourse::Point(S,Side,Up):CRFoundryRoad::Point(S,Side,Up);}
FRotator FCRTrack::Rotation(double S)const{return Polar?CRPolarPort::Rotation(S):River?CRRiverCourse::Rotation(S):CRFoundryRoad::Rotation(S);}
double FCRTrack::Project(const FVector& P,double& Out)const{return Polar?CRPolarPort::Project(P,Out):River?CRRiverCourse::Project(P,Out):CRFoundryRoad::Project(P,Out);}
double FCRTrack::Branch(double T,double& A)const
{
    T-=FMath::FloorToDouble(T);
    if(Polar){A=(T-.144)/.16;return A>=0.&&A<=1.?1.:0.;}
    const bool Other=River&&T>.5;
    const auto Fork=CRTrackFork::Path(River,Other?1:0,1.);
    A=(T-Fork.Start)/Fork.Span;
    return A<0.||A>1.?0.:Fork.Sign;
}
bool FCRTrack::InBranch(double T,double Side)const
{
    const double Sign=CRTrackFork::Opening(Polar,River,T,Length());
    if(!Sign||Side*Sign<=1200.)return false;
    if(!River)return Side*Sign<(Polar?3850.:2730.);
    const auto Fork=CRTrackFork::Path(true,T>.5?1:0,Length());
    const double Lateral=Side*Sign-CRTrackFork::Separation(T*Length()-Fork.Start,Fork.Span);
    return Lateral>990.&&Lateral<2720.;
}
void FCRTrack::Build(AActor* Owner)const
{
    using CRFoundryRoad::Strip;
    Owner->Tags.AddUnique(TEXT("CR_CircuitDeck"));
    auto* Deck=Strip(Owner,TEXT("FoundryRoad"));
    auto* Rail=Strip(Owner,TEXT("FoundryRail"));
    TArray<FVector> P,Normals,Edges;
    TArray<FVector2D> UV;
    TArray<FProcMeshTangent> Tangents;
    TArray<int32> Triangles,Walls;
    const int32 Rows=River?3072:2060;
    const double Step=Length()/Rows,Radius=River?1200.:1226.;
    const int32 RepeatCount=FMath::RoundToInt(Length()/2925.);
    constexpr int32 TileHeight=2048;
    int32 TileOrigin=0;
    // The upper collision edge follows the continuous rail, not the posts
    // or the optional lamps. A jumping car must clear what it can see.
    const double RailHeight=River?110.6:Polar?102.8:104.;
    auto Wall=[&](FVector A,FVector B)
    {
        const int32 Q=Edges.Num();
        Edges.Append({A-FVector(0,0,50),A+FVector(0,0,RailHeight),B-FVector(0,0,50),B+FVector(0,0,RailHeight)});
        Walls.Append({Q,Q+1,Q+2,Q+1,Q+3,Q+2});
    };
    for(int32 I=0;I<=Rows;++I)
    {
        const double S=I*Step;
        const FVector Axis=Point(S),Across=(Point(S,100)-Axis).GetSafeNormal();
        const FVector Forward=(Point(S+Step*3)-Point(S-Step*3)).GetSafeNormal();
        const FVector Normal=(Forward^Across).GetSafeNormal();
        const int32 Row=(I*RepeatCount*TileHeight+Rows/2)/Rows;
        // Preserve the main stripes except where a shoulder opens. Fold
        // only the two outer UV strips back into unpainted asphalt there.
        const double SignAt=CRTrackFork::Opening(Polar,River,double(I)/Rows,Length());
        const auto Spur=CRTrackFork::Path(River,I>Rows/2?1:0,Length());
        const bool Entry=Polar?(S<.164*Length()||S>=.287*Length()):
            (S-Spur.Start<5000.||S-Spur.Start>Spur.Span-6040.);
        auto AddRow=[&](){
            for(double AcrossUV:{0.,.079,.921,1.})
            {
                P.Add(Axis+Across*((2.*AcrossUV-1.)*(Radius+17.)));
                Normals.Add(Normal);Tangents.Emplace(Across,false);
                const bool Mask=Entry&&(AcrossUV==0.?SignAt<0.:AcrossUV==1.&&SignAt>0.);
                UV.Emplace(Mask?(SignAt>0.?.842:.158):AcrossUV,1.-double(Row-TileOrigin)/TileHeight);
            }
        };
        AddRow();
        if(I==Rows)break;
        if(Row-TileOrigin>=TileHeight){TileOrigin+=TileHeight;AddRow();}
        for(int Side:{-1,1})
        {
            const double Sign=CRTrackFork::Opening(Polar,River,(I+.5)/Rows,Length());
            if(Sign==Side)continue;
            FVector A=Point(S,Side*Radius),B=Point(S+Step,Side*Radius);
            if(Side>0)Wall(A,B);else Wall(B,A);
        }
        for(int32 J=P.Num()-4;J<P.Num()-1;++J)
            Triangles.Append({J,J+1,J+4,J+1,J+5,J+4});
    }
    Deck->CreateMeshSection(0,P,Triangles,Normals,UV,TArray<FColor>(),Tangents,true);
    auto* Asphalt=(River||Polar)?LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_RiftAsphalt.M_RiftAsphalt")):nullptr;
    if(!Asphalt)Asphalt=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Road.M_Road"));
    if(!Asphalt)Asphalt=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Selected/M_TrackAsphalt.M_TrackAsphalt"));
    if(Asphalt)Deck->SetMaterial(0,Asphalt);
    Rail->CreateMeshSection(0,Edges,Walls,TArray<FVector>(),TArray<FVector2D>(),TArray<FColor>(),TArray<FProcMeshTangent>(),true);
    Rail->SetVisibility(false);Rail->SetHiddenInGame(true);
    Rail->SetCollisionResponseToChannel(ECC_Camera,ECR_Ignore);
    CRKerb::Build(Owner,*this,Rows,Radius);
    if(!Polar)CRTrackFork::Build(*this,Owner,Asphalt);
}