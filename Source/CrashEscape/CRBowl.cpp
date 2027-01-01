#include "CRBowl.h"
#include "CRWorkshopStart.h"
#include "CRMountainWorkshop.h"
#include "CRConceptBowl.h"
#include "CRSavedGeometry.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float GateClearance=600.f;
    constexpr float GateBeamHeight=135.f;
    constexpr float GateBeamCentre=GateClearance+GateBeamHeight*.5f;
    constexpr float GatePostHeight=GateClearance+GateBeamHeight+20.f;
    // Each pond has a level water surface and a shallow, driveable physical basin.
    struct FPuddle { FVector2D Centre,Size; float Depth,Level,Yaw; };
    const FPuddle Puddles[]={
        {{-3500,-1700},{1150,680},55,-95,-12},
        {{1400,1450},{1050,600},48,-75,18},
        {{4200,-1900},{850,540},42,-85,-25},
        {{-4700,350},{720,470},38,-55,30},
        {{-1100,850},{700,470},40,15,-20},
        {{300,-2250},{650,400},35,-45,15},
        {{4450,2300},{660,430},32,-20,-35},
        {{-4300,2050},{650,420},36,-35,12}
    };
    float WaterEdge(float A){return 1.f+.085f*FMath::Sin(3*A+.7f)+.055f*FMath::Sin(5*A-1.f)+.025f*FMath::Cos(7*A);}
    float SmoothStep(float T) { return T*T*(3-2*T); }
    float Mound(const FVector& P,float X,float Y,float RX,float RY,float Height)
    {
        const float Q=FMath::Max(0.f,1-float(FMath::Square((P.X-X)/RX)+FMath::Square((P.Y-Y)/RY)));
        return Height*Q*Q*Q;
    }
    FVector2D PuddleUV(const FPuddle& B,const FVector& P)
    {
        const float A=FMath::DegreesToRadians(B.Yaw),C=FMath::Cos(A),S=FMath::Sin(A);
        const FVector2D D(P.X-B.Centre.X,P.Y-B.Centre.Y);
        return FVector2D((D.X*C+D.Y*S)/B.Size.X,(-D.X*S+D.Y*C)/B.Size.Y);
    }
    FVector PuddlePoint(const FPuddle& B,float Angle,float Radius)
    {
        const float A=FMath::DegreesToRadians(B.Yaw),X=B.Size.X*Radius*WaterEdge(Angle)*FMath::Cos(Angle),Y=B.Size.Y*Radius*WaterEdge(Angle)*FMath::Sin(Angle);
        return FVector(B.Centre.X+X*FMath::Cos(A)-Y*FMath::Sin(A),B.Centre.Y+X*FMath::Sin(A)+Y*FMath::Cos(A),B.Level);
    }
    float WaterRadius(const FPuddle& B,float Angle)
    {
        // Locate the actual shoreline after neighbouring hollows and ramp pads
        // have blended together; an ellipse would float above parts of the bank.
        float Low=0,High=1.8f;
        for(float R=.08f;R<=1.8f;R+=.08f)if(ACRBowl::HeightAt(PuddlePoint(B,Angle,R))>=B.Level){High=R;break;}else Low=R;
        for(int i=0;i<14;++i){const float R=(Low+High)*.5f;if(ACRBowl::HeightAt(PuddlePoint(B,Angle,R))<B.Level)Low=R;else High=R;}
        return (Low+High)*.5f;
    }
    float PadWeight(const FVector& P,FVector2D Min,FVector2D Max)
    {
        const float DX=FMath::Max3(float(Min.X-P.X),0.f,float(P.X-Max.X));
        const float DY=FMath::Max3(float(Min.Y-P.Y),0.f,float(P.Y-Max.Y));
        return 1-SmoothStep(FMath::Clamp(FMath::Sqrt(DX*DX+DY*DY)/850.f,0.f,1.f));
    }
}

float ACRBowl::BoundaryDistance(const FVector& P)
{
    // Signed distance to a rounded rectangle: negative inside the arena.
    const FVector2D Q(FMath::Abs(P.X)-(HalfLength-CornerRadius),FMath::Abs(P.Y)-(HalfWidth-CornerRadius));
    return FVector2D(FMath::Max(Q.X,0.),FMath::Max(Q.Y,0.)).Size()+FMath::Min(FMath::Max(Q.X,Q.Y),0.)-CornerRadius;
}
float ACRBowl::HeightAt(const FVector& Position)
{
    const float Distance=BoundaryDistance(Position);
    if(Distance>0)return RimHeight*(1-SmoothStep(FMath::Clamp(Distance/1800.f,0.f,1.f)));
    const float T=FMath::Clamp((Distance+BankWidth+ShoulderWidth)/BankWidth,0.f,1.f);
    float Detail=Mound(Position,-2600,300,2300,1900,380)
        +Mound(Position,2550,-150,2200,1850,420)
        +Mound(Position,-100,-1350,1700,1600,245)
        +Mound(Position,0,50,3200,2800,-55);
    // Flat foundations retain the authored jump takeoffs and landing ramp.
    Detail*=1-PadWeight(Position,FVector2D(-2900,-3650),FVector2D(-700,-2400));
    Detail*=1-PadWeight(Position,FVector2D(-3350,2300),FVector2D(2250,3450));
    for(const auto& Puddle:Puddles)
    {
        const FVector2D Q=PuddleUV(Puddle,Position);
        const float Radius=Q.Size()/WaterEdge(FMath::Atan2(Q.Y,Q.X));
        if(Radius<3.8f)
        {
            const float Bed=Puddle.Level+12-(Puddle.Depth+12)*FMath::Square(FMath::Max(0.f,1-Radius*Radius));
            Detail=FMath::Lerp(Bed,Detail,SmoothStep(FMath::Clamp((Radius-1)/2.8f,0.f,1.f)));
        }
    }
    Detail*=1-PadWeight(Position,FVector2D(-2900,-3650),FVector2D(-700,-2400));
    Detail*=1-PadWeight(Position,FVector2D(-3350,2300),FVector2D(2250,3450));
    const float Fade=SmoothStep(FMath::Clamp((-Distance-2100)/900.f,0.f,1.f));
    return RimHeight*SmoothStep(T)+Detail*Fade;
}
int32 ACRBowl::PuddleCount(){return UE_ARRAY_COUNT(Puddles);}
FVector ACRBowl::PuddleCentre(int32 Index){const auto& B=Puddles[FMath::Clamp(Index,0,PuddleCount()-1)];return FVector(B.Centre.X,B.Centre.Y,B.Level);}
bool ACRBowl::IsWaterAt(const FVector& P)
{
    static const TArray<float> Contours=[](){TArray<float> R;for(const auto& B:Puddles)for(int S=0;S<128;++S)R.Add(WaterRadius(B,S*2*PI/128));return R;}();
    for(int i=0;i<PuddleCount();++i)
    {
        const auto& B=Puddles[i];if(FMath::Abs(P.Z-B.Level)>110)continue;
        const FVector2D Q=PuddleUV(B,P);const float A=FMath::Atan2(Q.Y,Q.X),F=FMath::Fmod(A/(2*PI)+1.f,1.f)*128;
        const int S=FMath::FloorToInt(F)%128;const float R=FMath::Lerp(Contours[i*128+S],Contours[i*128+(S+1)%128],F-S)*WaterEdge(A);
        if(Q.SizeSquared()<R*R&&HeightAt(P)<B.Level+.5f)return true;
    }
    return false;
}
FVector ACRBowl::NormalAt(const FVector& Position)
{
    constexpr float Step=3.f;
    const float DX=(HeightAt(Position+FVector(Step,0,0))-HeightAt(Position-FVector(Step,0,0)))/(2*Step);
    const float DY=(HeightAt(Position+FVector(0,Step,0))-HeightAt(Position-FVector(0,Step,0)))/(2*Step);
    return FVector(-DX,-DY,1).GetSafeNormal();
}
FVector ACRBowl::PointOnPerimeter(float Angle,float Inset)
{
    const FVector Ray(FMath::Cos(Angle),FMath::Sin(Angle),0);
    float Low=0,High=HalfLength+HalfWidth+FMath::Max(0.f,-Inset);
    for(int32 i=0;i<24;++i)
    {
        const float Mid=(Low+High)*.5f;
        if(BoundaryDistance(Ray*Mid)<-Inset) Low=Mid; else High=Mid;
    }
    FVector P=Ray*((Low+High)*.5f);P.Z=HeightAt(P);return P;
}
FVector ACRBowl::ClampToArena(const FVector& Position,float Margin)
{
    FVector P=Position;
    const float Distance=BoundaryDistance(P)+Margin;
    if(Distance>0)
    {
        const FVector2D Q(FMath::Abs(P.X)-(HalfLength-CornerRadius),FMath::Abs(P.Y)-(HalfWidth-CornerRadius));
        FVector Direction(FMath::Max(Q.X,0.)*FMath::Sign(P.X),FMath::Max(Q.Y,0.)*FMath::Sign(P.Y),0);
        if(Direction.IsNearlyZero()) Direction=Q.X>Q.Y?FVector(FMath::Sign(P.X),0,0):FVector(0,FMath::Sign(P.Y),0);
        P-=Direction.GetSafeNormal2D()*Distance;
    }
    return P;
}
ACRBowl::ACRBowl()
{
    bReplicates=true;bAlwaysRelevant=true;NetUpdateFrequency=5;
    Surface=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("BowlSurface"));SetRootComponent(Surface);
    MeteorScorch=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("MeteorScorch"));MeteorScorch->SetupAttachment(Surface);MeteorScorch->SetCollisionEnabled(ECollisionEnabled::NoCollision);MeteorScorch->SetCanEverAffectNavigation(false);MeteorScorch->SetCastShadow(false);
    Surface->SetMobility(EComponentMobility::Static);
    Surface->bUseComplexAsSimpleCollision=true;Surface->bUseAsyncCooking=false;
    Surface->SetCollisionObjectType(ECC_WorldStatic);
    Surface->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Surface->SetCollisionResponseToAllChannels(ECR_Block);
    Surface->SetCanEverAffectNavigation(true);Surface->SetGenerateOverlapEvents(false);
    GateMarkers=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GateMarkers"));GateMarkers->SetupAttachment(Surface);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    BreakableBarrier=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BreakableBarrier"));BreakableBarrier->SetupAttachment(Surface);BreakableBarrier->SetStaticMesh(Cube.Object);BreakableBarrier->SetCollisionProfileName(TEXT("BlockAll"));BreakableBarrier->SetMobility(EComponentMobility::Static);BreakableBarrier->SetCanEverAffectNavigation(true);
    ChippedBarrier=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ChippedBarrier"));
    BreachedBarrier=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BreachedBarrier"));
    for(auto* C:{ChippedBarrier.Get(),BreachedBarrier.Get()}){C->SetupAttachment(Surface);C->SetCollisionProfileName(TEXT("BlockAll"));C->SetMobility(EComponentMobility::Static);C->SetCanEverAffectNavigation(true);}
    GateMarkers->SetStaticMesh(Cube.Object);GateMarkers->SetCollisionEnabled(ECollisionEnabled::NoCollision);GateMarkers->SetCanEverAffectNavigation(false);
    for(int32 Gate=0;Gate<4;++Gate)for(int32 Side:{-1,1})
    {
        auto* Sign=CreateDefaultSubobject<UTextRenderComponent>(*FString::Printf(TEXT("GateSign%d_%d"),Gate,Side));Sign->SetupAttachment(Surface);
        const float Angle=Gate*PI*.5f;const FVector Out(FMath::Cos(Angle),FMath::Sin(Angle),0);
        const FVector Centre=Out*(Gate%2?HalfWidth:HalfLength)+FVector(0,0,RimHeight+GateBeamCentre);
        Sign->SetRelativeLocation(Centre+Out*(Side*22));Sign->SetRelativeRotation((Out*Side).Rotation());
        Sign->SetText(FText::FromString(Side>0?TEXT("ARENA"):TEXT("EXIT")));Sign->SetHorizontalAlignment(EHTA_Center);Sign->SetVerticalAlignment(EVRTA_TextCenter);
        Sign->SetWorldSize(95);Sign->SetTextRenderColor(FColor::White);Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
}
void ACRBowl::OnConstruction(const FTransform& Transform) { Super::OnConstruction(Transform);if(!CRReuseSavedGeometry(this,Surface))BuildSurface(); }
void ACRBowl::BeginPlay()
{
    Super::BeginPlay();
    if(CRWorkshopStart::Active(GetWorld()))
    {
        if(!Surface->GetProcMeshSection(0)||!Surface->GetProcMeshSection(11))BuildSurface();
        CRMountainWorkshop::Begin(*this);
    }
    else if(!Surface->GetProcMeshSection(0))BuildSurface();
    else if(CRConceptBowl::IsActive(GetWorld()))
    {
        CRConceptBowl::ApplyMaterials(*this);
        TArray<UTextRenderComponent*> Signs;
        GetComponents(Signs);
        for(auto* Sign:Signs)Sign->SetVisibility(false);
        RebuildBarriers();
    }
    else {ApplyMaterials();Surface->ClearMeshSection(1);RebuildBarriers();}
    InitializeCraterCollision();
    if(!MeteorCraters.IsEmpty())RebuildMeteorCraters();
    UE_LOG(LogTemp,Display,TEXT("CR_DERBY_READY rolling_centre=1 shallow_basins=%d"),PuddleCount());
}
void ACRBowl::BuildSurface()
{
    for(auto Tile:CraterCollisionTiles)if(IsValid(Tile))Tile->DestroyComponent();
    CraterCollisionTiles.Reset();CraterTiles.Reset();
    MeteorOriginalFloor.Reset();MeteorOriginalNormals.Reset();
    constexpr int32 Segments=256,Rings=144,FlatRings=112;
    Surface->ClearAllMeshSections();
    GateMarkers->ClearInstances();
    // Reapply to saved level instances as well: signs and paint are decorative.
    GateMarkers->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    if(CRWorkshopStart::Active(GetWorld()))
    {
        CRMountainWorkshop::Terrain(*this);
        return;
    }
    if(CRConceptBowl::IsActive(GetWorld()))
    {
        CRConceptBowl::Build(*this);
        RebuildBarriers();
        return;
    }
    TArray<FVector> Boundary,FlatBoundary,Vertices,Normals;TArray<FVector2D> UV;TArray<int32> Indices,BankIndices,MudIndices;
    for(int32 S=0;S<Segments;++S)
    {
        Boundary.Add(PointOnPerimeter(2*PI*S/Segments));
        FlatBoundary.Add(PointOnPerimeter(2*PI*S/Segments,BankWidth+ShoulderWidth));
    }
    auto AddPoint=[&](FVector P){Vertices.Add(P);Normals.Add(NormalAt(P));UV.Add(FVector2D(P.X,P.Y)/1200);};
    auto Reset=[&](){Vertices.Reset();Normals.Reset();UV.Reset();Indices.Reset();};
    auto Section=[&](int32 Index,bool Collision){Surface->CreateMeshSection(Index,Vertices,Indices,Normals,UV,TArray<FColor>(),TArray<FProcMeshTangent>(),Collision);};
    AddPoint(FVector(0,0,HeightAt(FVector::ZeroVector)));
    for(int32 Ring=1;Ring<=Rings;++Ring)
        for(int32 S=0;S<Segments;++S)
        {
            FVector P=Ring<=FlatRings?FlatBoundary[S]*(float(Ring)/FlatRings):FMath::Lerp(FlatBoundary[S],Boundary[S],float(Ring-FlatRings)/(Rings-FlatRings));
            P.Z=HeightAt(P);AddPoint(P);
        }
    // Clockwise winding is required for upward collision normals in UE's procedural mesh.
    for(int32 S=0;S<Segments;++S) Indices.Append({0,1+(S+1)%Segments,1+S});
    for(int32 Ring=0;Ring<Rings-1;++Ring)
        for(int32 S=0;S<Segments;++S)
        {
            const int32 A=1+Ring*Segments+S,B=1+Ring*Segments+(S+1)%Segments,C=A+Segments,D=B+Segments;
            auto& Target=Ring>=FlatRings-1?BankIndices:Indices;
            Target.Append({A,D,C,A,B,D});
        }
    Section(0,true);
    // Share the exact same surface tessellation: material borders cannot flicker or cross the floor.
    Indices=MoveTemp(BankIndices);Section(2,true);
    Indices=MoveTemp(MudIndices);Section(3,true);

    // Four open gateways lead onto a driveable apron. The forest fence contains the play area.
    for(int32 Part=1;Part<2;++Part)
    {
        Reset();
        for(int32 S=0;S<Segments;++S)
        {
            const FVector Mid=(Boundary[S]+Boundary[(S+1)%Segments])*.5;
            if(!Part && (FMath::Abs(Mid.X)<850 || FMath::Abs(Mid.Y)<850))continue;
            const FVector A=Part?PointOnPerimeter(2*PI*S/Segments,-OuterApron):Boundary[S];
            const FVector B=Part?PointOnPerimeter(2*PI*(S+1)/Segments,-OuterApron):Boundary[(S+1)%Segments];
            const FVector N=FVector::CrossProduct(FVector::UpVector,B-A).GetSafeNormal();
            const FVector In=N*18,Up(0,0,Part?400.f:130.f);
            auto Face=[&](FVector P,FVector Q,FVector R,FVector T,FVector Normal)
            {
                const int32 Start=Vertices.Num();Vertices.Append({P,Q,R,T});Normals.Append({Normal,Normal,Normal,Normal});
                UV.Append({FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1)});Indices.Append({Start,Start+1,Start+2,Start,Start+2,Start+3});
            };
            // Closed walls have visible faces on both sides, with collision at those same faces.
            Face(A+In,B+In,B+In+Up,A+In+Up,N);
            Face(A-In+Up,B-In+Up,B-In,A-In,-N);
            Face(A+In+Up,B+In+Up,B-In+Up,A-In+Up,FVector::UpVector);
            Face(A+In,A+In+Up,A-In+Up,A-In,-(B-A).GetSafeNormal());
            Face(B-In,B-In+Up,B+In+Up,B+In,(B-A).GetSafeNormal());
        }
        Section(Part?5:1,true);
    }
    Surface->SetMeshSectionVisible(5,true);
    for(int32 Gate=0;Gate<4;++Gate)
    {
        const float Angle=Gate*PI*.5f;const FVector Out(FMath::Cos(Angle),FMath::Sin(Angle),0),Across(-Out.Y,Out.X,0);
        FVector Centre=Out*(Gate%2?HalfWidth:HalfLength);Centre.Z=RimHeight;
        for(int32 Side:{-1,1})
        {
            GateMarkers->AddInstance(FTransform(Out.Rotation(),Centre+Across*(Side*930)+FVector(0,0,GatePostHeight*.5f),FVector(.65,.65,GatePostHeight/100.f)));
            if(auto* Sign=Cast<UTextRenderComponent>(GetDefaultSubobjectByName(*FString::Printf(TEXT("GateSign%d_%d"),Gate,Side))))
            {
                Sign->SetRelativeLocation(Centre+FVector(0,0,GateBeamCentre)+Out*(Side*22));
                Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            }
        }
        GateMarkers->AddInstance(FTransform(Across.Rotation(),Centre+FVector(0,0,GateBeamCentre),FVector(19,.35,GateBeamHeight/100.f)));
        // Bright guide stripes extend down both approaches to each gateway.
        for(int32 Step=-6;Step<=6;++Step)for(int32 Side:{-1,1})
        {
            FVector P=Centre+Out*(Step*180)+Across*(Side*660);P.Z=HeightAt(P)+2;
            GateMarkers->AddInstance(FTransform(FRotationMatrix::MakeFromZX(NormalAt(P),Out).Rotator(),P,FVector(1.25,.28,.025)));
        }
    }

    Reset();
    constexpr int32 ApronRings=32;
    for(int32 Ring=0;Ring<=ApronRings;++Ring)
        for(int32 S=0;S<Segments;++S)AddPoint(PointOnPerimeter(2*PI*S/Segments,-OuterApron*Ring/ApronRings));
    for(int32 Ring=0;Ring<ApronRings;++Ring)
        for(int32 S=0;S<Segments;++S)
        {
            const int32 A=Ring*Segments+S,B=Ring*Segments+(S+1)%Segments,C=A+Segments,D=B+Segments;
            Indices.Append({A,D,C,A,B,D});
        }
    Section(6,true);

    // Sample the same triangles that are rendered/collide. The analytic height
    // can differ by a few centimetres between vertices, exposing jagged patches
    // through a separately tessellated wet-shore overlay.
    const auto& FloorVertices=Surface->GetProcMeshSection(0)->ProcVertexBuffer;
    auto RenderedFloor=[&](const FVector& P)
    {
        const float Angle=FMath::Fmod(FMath::Atan2(P.Y,P.X)/(2*PI)+1.f,1.f)*Segments;
        const int S=FMath::FloorToInt(Angle)%Segments,Next=(S+1)%Segments;
        const FVector A=FlatBoundary[S],B=FlatBoundary[Next];const double Det=A.X*B.Y-A.Y*B.X;
        const double U=(P.X*B.Y-P.Y*B.X)/Det,V=(A.X*P.Y-A.Y*P.X)/Det;
        const int Ring=FMath::Clamp(FMath::FloorToInt((U+V)*FlatRings),0,FlatRings-1);
        auto Vertex=[&](int R,int I){return FloorVertices[R==0?0:1+(R-1)*Segments+I].Position;};
        auto Weights=[&](FVector X,FVector Y,FVector Z){const double D=(Y.Y-Z.Y)*(X.X-Z.X)+(Z.X-Y.X)*(X.Y-Z.Y);const double W0=((Y.Y-Z.Y)*(P.X-Z.X)+(Z.X-Y.X)*(P.Y-Z.Y))/D,W1=((Z.Y-X.Y)*(P.X-Z.X)+(X.X-Z.X)*(P.Y-Z.Y))/D;return FVector(W0,W1,1-W0-W1);};
        FVector X=Vertex(Ring,S),Y=Vertex(Ring+1,Next),Z=Vertex(Ring+1,S);FVector W=Weights(X,Y,Z);
        if(W.GetMin()<-.00001&&Ring>0){Y=Vertex(Ring,Next);Z=Vertex(Ring+1,Next);W=Weights(X,Y,Z);}
        return float(X.Z*W.X+Y.Z*W.Y+Z.Z*W.Z);
    };
    auto VisibleWaterRadius=[&](const FPuddle& B,float Angle)
    {
        float Low=0,High=1.8f;
        for(float R=.08f;R<=1.8f;R+=.08f)if(RenderedFloor(PuddlePoint(B,Angle,R))>=B.Level){High=R;break;}else Low=R;
        for(int i=0;i<14;++i){const float R=(Low+High)*.5f;if(RenderedFloor(PuddlePoint(B,Angle,R))<B.Level)Low=R;else High=R;}
        return (Low+High)*.5f;
    };
    Reset();
    for(const auto& Puddle:Puddles)
    {
        const int32 Start=Vertices.Num();
        AddPoint(FVector(Puddle.Centre.X,Puddle.Centre.Y,Puddle.Level));
        for(int32 S=0;S<128;++S)
        {
            const float Angle=2*PI*S/128;
            AddPoint(PuddlePoint(Puddle,Angle,VisibleWaterRadius(Puddle,Angle)));
        }
        for(int32 S=0;S<128;++S) Indices.Append({Start,Start+1+(S+1)%128,Start+1+S});
    }
    for(auto& Normal:Normals)Normal=FVector::UpVector;
    Section(4,false);
    // The wet bank reuses the floor triangles exactly: no floating ring and no
    // mismatched triangles poking through a separately tessellated overlay.
    Reset();
    TArray<FColor> ShoreColors;
    TArray<float> ShoreRadii;
    for(const auto& B:Puddles)for(int S=0;S<128;++S)ShoreRadii.Add(VisibleWaterRadius(B,S*2*PI/128));
    for(const auto& GroundVertex:FloorVertices)
    {
        FVector P=GroundVertex.Position;float Opacity=0;
        for(int i=0;i<PuddleCount();++i)
        {
            const FVector2D Q=PuddleUV(Puddles[i],P);const float A=FMath::Atan2(Q.Y,Q.X),Radius=Q.Size()/WaterEdge(A),F=FMath::Fmod(A/(2*PI)+1.f,1.f)*128;
            const int S=FMath::FloorToInt(F)%128;const float Edge=FMath::Lerp(ShoreRadii[i*128+S],ShoreRadii[i*128+(S+1)%128],F-S);
            Opacity=FMath::Max(Opacity,1-SmoothStep(FMath::Clamp((Radius-Edge)/.22f,0.f,1.f)));
        }
        P.Z+=.35f;Vertices.Add(P);Normals.Add(GroundVertex.Normal);UV.Add(GroundVertex.UV0);ShoreColors.Add(FColor(255,255,255,uint8(170*Opacity)));
    }
    const auto& FloorIndices=Surface->GetProcMeshSection(0)->ProcIndexBuffer;
    for(int i=0;i<FloorIndices.Num();i+=3)if(ShoreColors[FloorIndices[i]].A||ShoreColors[FloorIndices[i+1]].A||ShoreColors[FloorIndices[i+2]].A)Indices.Append({int32(FloorIndices[i]),int32(FloorIndices[i+1]),int32(FloorIndices[i+2])});
    Surface->CreateMeshSection(3,Vertices,Indices,Normals,UV,ShoreColors,TArray<FProcMeshTangent>(),false);
    ApplyMaterials();RebuildBarriers();
}
void ACRBowl::ApplyMaterials()
{
    auto* Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_Prototype.M_Prototype"));
    if(!Base)return;
    auto* Water=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Selected/M_ConceptShallowWater.M_ConceptShallowWater"));
    const FLinearColor Colors[]={FLinearColor(.24f,.14f,.065f),FLinearColor(.8f,.64f,.3f),FLinearColor(.075f,.082f,.09f),FLinearColor(.075f,.06f,.045f),FLinearColor(.055f,.23f,.29f),FLinearColor(.17f,.23f,.21f),FLinearColor(.12f,.2f,.075f)};
    for(int32 i=0;i<7;++i)
    {
        const TCHAR* SurfaceType=i==0||i==3?TEXT("Dirt"):i==6?TEXT("Grass"):TEXT("Asphalt");
        auto* Terrain=LoadObject<UMaterialInterface>(nullptr,*FString::Printf(TEXT("/Game/Environment/Selected/M_Track%s.M_Track%s"),SurfaceType,SurfaceType));
        auto* Shore=i==3?LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_PuddleShore.M_PuddleShore")):nullptr;
        auto* Boundary=i==5?LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Prototype/M_BarrierCore.M_BarrierCore")):nullptr;
        auto* Material=UMaterialInstanceDynamic::Create(Boundary?Boundary:Shore?Shore:i==4&&Water?Water:i==1?Base:Terrain?Terrain:Base,this);
        Material->SetVectorParameterValue(TEXT("Color"),Colors[i]);Surface->SetMaterial(i,Material);
    }
    auto* Marker=UMaterialInstanceDynamic::Create(Base,this);Marker->SetVectorParameterValue(TEXT("Color"),FLinearColor(.04f,.65f,.7f));GateMarkers->SetMaterial(0,Marker);
}
