#include "CRMinimap.h"
#include "CRTrioHUD.h"
#include "CRBowl.h"
#include "CRWorkshopStart.h"
#include "CRConceptBowl.h"
#include "CRConceptRoute.h"
#include "CRWindingTrack.h"
#include "EngineUtils.h"
#include "ProceduralMeshComponent.h"
#include "Rendering/DrawElements.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"

ACRGameState::ACRGameState()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickInterval=.1f;
    PrimaryActorTick.TickGroup=TG_PostPhysics;
    SetNetUpdateFrequency(10);
}

void ACRGameState::Tick(float Delta)
{
    Super::Tick(Delta);
    extern void CRMatchRosterQA(UWorld*);CRMatchRosterQA(GetWorld());
    if(HasAuthority())if(auto* PC=Cast<ACRController>(GetWorld()->GetFirstPlayerController())){extern void CRSideGripNetQA(ACRController*);CRSideGripNetQA(PC);}
    if(HasAuthority())
    {
        extern void CRMinimapNetServerQA(ACRGameState*);
        CRMinimapNetServerQA(this);
        UpdateMinimap();
        if(GetWorld()->GetTimeSeconds()>=NextRosterUpdate){NextRosterUpdate=GetWorld()->GetTimeSeconds()+.5f;UpdateMatchRoster();}
    }
}

void ACRGameState::UpdateMinimap()
{
    if(!HasAuthority()||bLobby)return;
    MinimapFrame.Time=GetWorld()->GetTimeSeconds();
    MinimapFrame.Participants.Reset();
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
    {
        if(!CRMinimap::IsParticipant(*It))continue;
        if(It->MinimapId==0){It->MinimapId=NextMinimapId++;It->ForceNetUpdate();}
        MinimapFrame.Participants.Add(CRMinimap::Sample(*It));
    }
    MinimapFrame.Participants.Sort([](const auto& A,const auto& B){return A.Id<B.Id;});
    ForceNetUpdate();
}

namespace CRMinimap
{
FVector2D Project(FVector World,FVector Center,FVector2D Size,float Range)
{
    const float Scale=(FMath::Min(Size.X,Size.Y)-16.f)/(2.f*Range);
    return Size*.5+FVector2D(World.Y-Center.Y,Center.X-World.X)*Scale;
}
FVector2D Direction(float Yaw)
{
    const float A=FMath::DegreesToRadians(Yaw);return FVector2D(FMath::Sin(A),-FMath::Cos(A));
}
FVector2D ClampMarker(FVector2D P,FVector2D Size,bool& bAtEdge)
{
    const FVector2D D=P-Size*.5,Half=Size*.5-FVector2D(17,17);
    const double Ratio=FMath::Max(FMath::Abs(D.X)/FMath::Max(1.,Half.X),FMath::Abs(D.Y)/FMath::Max(1.,Half.Y));
    bAtEdge=Ratio>1;return bAtEdge?Size*.5+D/Ratio:P;
}
bool IsParticipant(const ACRDriver* D)
{
    return IsValid(D)&&!D->IsActorBeingDestroyed()&&!D->bDead&&D->HumanHealth>0&&D->GetController()&&!D->IsA<ACRMonkey>();
}
FCRMinimapParticipant Sample(const ACRDriver* D)
{
    FCRMinimapParticipant P;P.Id=D->MinimapId;
    const AActor* Subject=IsValid(D->Vehicle)?static_cast<AActor*>(D->Vehicle.Get()):D;
    P.Position=Subject->GetActorLocation();P.Heading=FRotator::CompressAxisToShort(Subject->GetActorRotation().Yaw);P.bOnFoot=Subject==D;return P;
}
void FGeometryCache::Build(UWorld* World)
{
    Triangles.Reset();Bowls=Roads=Bridges=0;
    auto Tri=[&](FVector A,FVector B,FVector C,FLinearColor Color)
    {
        FTriangle T{A,B,C,Color,FBox2D(ForceInit)};T.Bounds+=FVector2D(A);T.Bounds+=FVector2D(B);T.Bounds+=FVector2D(C);Triangles.Add(T);
    };
    auto Quad=[&](FVector A,FVector B,FVector C,FVector D,FLinearColor Color){Tri(A,B,C,Color);Tri(A,C,D,Color);};
    const FLinearColor Asphalt(.19f,.215f,.23f),Dirt(.23f,.18f,.12f),Bridge(.22f,.34f,.38f);
    if(CRWorkshopStart::Active(World))
    {
        // The workshop is generated around the world origin. Use the same
        // ellipse parameter and gate transforms as the actual starting grid.
        constexpr int32 Steps=160;
        const FLinearColor Sand(.44f,.285f,.12f),Deck(.32f,.415f,.455f);
        auto Outer=[&](double A,double Offset)
        {
            return FVector((11600.+Offset)*FMath::Cos(A),(9600.+Offset)*FMath::Sin(A),0.);
        };
        auto Strip=[&](const FTransform& Frame,double Start,double End,double Half,FLinearColor Colour)
        {
            Quad(Frame.TransformPosition({Start,-Half,0}),Frame.TransformPosition({Start,Half,0}),
                 Frame.TransformPosition({End,Half,0}),Frame.TransformPosition({End,-Half,0}),Colour);
        };
        for(int I=0;I<Steps;++I)
        {
            const double A=2.*UE_DOUBLE_PI*I/Steps,B=2.*UE_DOUBLE_PI*(I+1)/Steps;
            const FVector P=CRWorkshopStart::Perimeter(A),Q=CRWorkshopStart::Perimeter(B);
            Tri(FVector::ZeroVector,P*.845,Q*.845,Sand);
            Quad(P*.845,P,Q,Q*.845,Asphalt);
            Quad(Outer(A,-900.),Outer(A,900.),Outer(B,900.),Outer(B,-900.),Asphalt);
        }
        Bowls=1;Roads=1;
        for(int I=0;I<CRWorkshopStart::Gates;++I)
        {
            const FTransform Gate=CRWorkshopStart::Gate(I);
            const FVector Rim=Gate.GetLocation(),D=Rim.GetSafeNormal2D();
            // The ring is elliptical. Intersect the actual inward axis
            // instead of joining points with equal parametric angles.
            const double Reach=1./FMath::Sqrt(FMath::Square(D.X/11600.)+FMath::Square(D.Y/9600.));
            Strip(Gate,Rim.Size2D()-Reach,160.,970.,Asphalt);
            ++Roads;
        }
        Strip(FTransform::Identity,11600.,16500.,3450.,Asphalt);
        for(double Angle:{252.,108.})
        {
            const FVector Rim=CRWorkshopStart::Perimeter(FMath::DegreesToRadians(Angle));
            const FTransform Frame(Rim.Rotation(),Rim);
            const double Start=Angle==252.?-1880.:-100.,End=Angle==252.?1880.:1700.;
            Strip(Frame,Start,End,550.,FLinearColor(.045f,.07f,.075f));
            Strip(Frame,Start,End,490.,Angle==252.?Bridge:Deck);
            ++Bridges;
        }
        return;
    }
    for(TActorIterator<ACRBowl> It(World);It;++It)
    {
        ++Bowls;const FTransform F=It->GetActorTransform();
        const bool Concept=CRConceptBowl::IsActive(World);
        auto Edge=[Concept](float Angle,bool Inner)
        {
            if(Concept)return CRConceptBowl::Point(Angle,Inner?CRConceptBowl::DirtEdge:1.f);
            return ACRBowl::PointOnPerimeter(Angle,Inner?ACRBowl::BankWidth:-ACRBowl::ShoulderWidth);
        };
        for(int32 I=0;I<128;++I)
        {
            const float A=I*2*PI/128,B=(I+1)*2*PI/128;
            const FVector P=F.TransformPosition(Edge(A,true)),Q=F.TransformPosition(Edge(B,true));
            Tri(F.GetLocation(),P,Q,Dirt);
            Quad(P,F.TransformPosition(Edge(A,false)),F.TransformPosition(Edge(B,false)),Q,Asphalt);
        }
    }
    // Cache the actual circuit, including its four exits; no extra scene capture.
    for(TActorIterator<ACRWindingTrack> It(World);It;++It)if(It->Road)
    {
        ++Roads;const FTransform F=It->Road->GetComponentTransform();
        // A 256-pixel map needs the road outline, not the dense deformable mesh.
        constexpr int32 Samples=256;
        for(int32 I=0;I<Samples;++I)
        {
            const float T0=float(I)/Samples,T1=float(I+1)/Samples;
            const FVector A=ACRWindingTrack::CircuitPoint(T0),B=ACRWindingTrack::CircuitPoint(T1);
            const FVector RA=ACRWindingTrack::CircuitRight(T0)*ACRWindingTrack::HalfRoadWidth,RB=ACRWindingTrack::CircuitRight(T1)*ACRWindingTrack::HalfRoadWidth;
            Quad(F.TransformPosition(A-RA),F.TransformPosition(A+RA),F.TransformPosition(B+RB),F.TransformPosition(B-RB),Asphalt);
        }
        for(int32 Gate=0;Gate<4;++Gate)
        {
            const float Angle=Gate*PI*.5f;
            const FVector Start=ACRBowl::PointOnPerimeter(Angle,300),End=ACRWindingTrack::CircuitPoint(Gate*.25f),Right(FMath::Sin(Angle),-FMath::Cos(Angle),0);
            auto Point=[&](float T){return FMath::Lerp(Start,End,T)+Right*(180.f*FMath::Sin(2*PI*T)*FMath::Sin(PI*T));};
            for(int32 I=0;I<32;++I)
            {
                const FVector A=Point(float(I)/32),B=Point(float(I+1)/32),R=Right*ACRWindingTrack::HalfRoadWidth;
                Quad(F.TransformPosition(A-R),F.TransformPosition(A+R),F.TransformPosition(B+R),F.TransformPosition(B-R),Asphalt);
            }
        }
    }
    // Route centre lines come from the editable, saved level geometry. Sampling
    // avoids copying the dense tessellation used for deformable driving surfaces.
    TArray<ACRConceptRoute*> Routes;for(TActorIterator<ACRConceptRoute> It(World);It;++It)if(It->Points.Num()>1)Routes.Add(*It);
    Routes.Sort([](const ACRConceptRoute& A,const ACRConceptRoute& B){return A.RoutePoint(A.RouteLength()*.5).Z<B.RoutePoint(B.RouteLength()*.5).Z;});
    for(const auto* R:Routes)
    {
        ++Roads;const float Length=R->RouteLength();const int32 Steps=FMath::Clamp(FMath::CeilToInt(Length/250.f),1,2048);
        bool HasBridge=false;
        const float Half=R->Width*.5f*FMath::Abs(R->GetActorScale3D().Y);
        for(int32 I=0;I<Steps;++I)
        {
            const float D0=Length*I/Steps,D1=Length*(I+1)/Steps;
            const FVector A=R->bDirt?R->DirtDrivingPoint(D0):R->RoutePoint(D0),B=R->bDirt?R->DirtDrivingPoint(D1):R->RoutePoint(D1);
            const FVector FA=R->RouteDirection(D0),FB=R->RouteDirection(D1),RA(-FA.Y,FA.X,0),RB(-FB.Y,FB.X,0);
            const FVector Mid=(A+B)*.5;const bool Raised=Mid.Z>ACRBowl::HeightAt(Mid)+180;
            HasBridge|=Raised;
            if(Raised)Quad(A-RA*(Half+120),A+RA*(Half+120),B+RB*(Half+120),B-RB*(Half+120),FLinearColor(.045f,.07f,.075f));
            Quad(A-RA*Half,A+RA*Half,B+RB*Half,B-RB*Half,R->bDirt?FLinearColor(.31f,.245f,.16f):Raised?Bridge:Asphalt);
        }
        Bridges+=HasBridge?1:0;
    }
}
}

void SCRMinimap::Construct(const FArguments& Args)
{
    Controller=Args._Controller;Subject=Args._Subject;SetCanTick(true);ForceVolatile(true);SetClipping(EWidgetClipping::ClipToBounds);
}
void SCRMinimap::Tick(const FGeometry& G,double Time,float Delta)
{
    SLeafWidget::Tick(G,Time,Delta);auto* PC=Controller.Get();auto* W=PC?PC->GetWorld():nullptr;
    auto* D=Subject.Get().Get();bHasSubject=IsValid(D)&&!D->bDead;
    if(!W)return;
    if(CachedWorld.Get()!=W){CachedWorld=W;Map.Build(W);Previous={};Current={};Markers.Reset();}
    if(bHasSubject)
    {
        const auto Self=CRMinimap::Sample(D);Center=Self.Position;SelfYaw=FRotator::DecompressAxisFromShort(Self.Heading);SelfId=Self.Id;bSelfOnFoot=Self.bOnFoot;
    }
    const auto* State=W->GetGameState<ACRGameState>();if(!State){Markers.Reset();return;}
    const float Now=W->GetTimeSeconds();
    if(State->MinimapFrame.Time!=Current.Time)
    {
        Previous=MoveTemp(Current);Current=State->MinimapFrame;Arrival=Now;
    }
    const float Interval=FMath::Clamp(Current.Time-Previous.Time,.05f,.3f),Alpha=FMath::Clamp((Now-Arrival)/Interval,0.f,1.f);
    Markers.Reset();
    // Drop stale remote data after a lost connection; never extrapolate forever.
    if(Now-Arrival>2.f)return;
    for(const auto& P:Current.Participants)
    {
        if(P.Id==SelfId||P.Id==0||SelfId==0)continue;
        FMarker M;M.Id=P.Id;M.Position=P.Position;M.Yaw=FRotator::DecompressAxisFromShort(P.Heading);M.bOnFoot=P.bOnFoot;
        if(const auto* Old=Previous.Participants.FindByPredicate([&](const auto& X){return X.Id==P.Id;});Old&&Old->bOnFoot==P.bOnFoot&&FVector::DistSquared(Old->Position,P.Position)<FMath::Square(1800.f))
        {
            M.Position=FMath::Lerp(FVector(Old->Position),FVector(P.Position),Alpha);
            const float Start=FRotator::DecompressAxisFromShort(Old->Heading);M.Yaw=Start+FMath::FindDeltaAngleDegrees(Start,M.Yaw)*Alpha;
        }
        Markers.Add(M);
    }
}

int32 SCRMinimap::OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& E,int32 L,const FWidgetStyle& Style,bool) const
{
    if(!bHasSubject)return L;
    const FVector2D Size=G.GetLocalSize();const FLinearColor Tint=Style.GetColorAndOpacityTint();
    static const FSlateRoundedBoxBrush Frame(FLinearColor::White,10.f);
    FSlateDrawElement::MakeBox(E,L,G.ToPaintGeometry(),&Frame,ESlateDrawEffect::None,FLinearColor(.018f,.025f,.027f,.93f)*Tint);
    const auto Handle=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
    TArray<FSlateVertex> Vert;TArray<SlateIndex> Indices;Vert.Reserve(18000);Indices.Reserve(18000);
    auto Vertex=[&](FVector2D P,FLinearColor C){return FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(),FVector2f(P),FVector2f(.5f,.5f),(C*Tint).ToFColor(true));};
    auto Flush=[&](int32 Layer){if(!Vert.IsEmpty())FSlateDrawElement::MakeCustomVerts(E,Layer,Handle,Vert,Indices,nullptr,0,0);Vert.Reset();Indices.Reset();};
    auto Triangle=[&](FVector2D A,FVector2D B,FVector2D C,FLinearColor Color){if(Vert.Num()>60000)Flush(L+1);const SlateIndex I=Vert.Num();Vert.Add(Vertex(A,Color));Vert.Add(Vertex(B,Color));Vert.Add(Vertex(C,Color));Indices.Append({I,SlateIndex(I+1),SlateIndex(I+2)});};
    const FBox2D View(FVector2D(Center)-FVector2D(CRMinimap::HalfRange),FVector2D(Center)+FVector2D(CRMinimap::HalfRange));
    E.PushClip(FSlateClippingZone(G.ToPaintGeometry(Size-FVector2D(12,12),FSlateLayoutTransform(FVector2D(6,6)))));
    for(const auto& T:Map.Triangles)if(T.Bounds.Intersect(View))Triangle(CRMinimap::Project(T.A,Center,Size),CRMinimap::Project(T.B,Center,Size),CRMinimap::Project(T.C,Center,Size),T.Color);
    Flush(L+1);E.PopClip();
    auto Line=[&](TArray<FVector2f> Points,FLinearColor Color,float Width,int32 Layer){FSlateDrawElement::MakeLines(E,Layer,G.ToPaintGeometry(),Points,ESlateDrawEffect::None,Color*Tint,true,Width);};
    auto Arrow=[&](FVector2D P,FVector2D D,float Radius,FLinearColor C)
    {
        const FVector2D R(-D.Y,D.X),Tip=P+D*Radius,A=P-D*Radius*.7+R*Radius*.65,B=P-D*Radius*.7-R*Radius*.65,Notch=P-D*Radius*.3;
        Triangle(Tip,A,Notch,C);Triangle(Tip,Notch,B,C);
    };
    const auto* PC=Controller.Get();
    const auto* Viewer=PC&&CRTrio::Active(PC->GetWorld())?Cast<ACRDriver>(PC->GetPawn()):nullptr;
    for(const auto& M:Markers)
    {
        bool Edge=false;const FVector2D Raw=CRMinimap::Project(M.Position,Center,Size),P=CRMinimap::ClampMarker(Raw,Size,Edge);
        const FVector2D Dir=Edge?(Raw-Size*.5).GetSafeNormal():CRMinimap::Direction(M.Yaw);
        const bool Ally=Viewer&&CRTrioHUD::Friendly(Viewer->MinimapId,M.Id);
        FLinearColor MarkerColour=Ally?CRTrioHUD::Aqua():FLinearColor(.92f,.19f,.17f);
        MarkerColour.A=Edge?.8f:1.f;
        if(M.bOnFoot&&!Edge)
        {
            for(int32 I=0;I<12;++I){const float A=I*2*PI/12,B=(I+1)*2*PI/12;Triangle(P,P+FVector2D(FMath::Cos(A),FMath::Sin(A))*4.5,P+FVector2D(FMath::Cos(B),FMath::Sin(B))*4.5,MarkerColour);}
        }
        else {Arrow(P,Dir,9.2f,FLinearColor(.02f,.025f,.03f));Arrow(P,Dir,7.f,MarkerColour);}
    }
    // Own arrow uses the live pawn, without the remote interpolation delay.
    Arrow(Size*.5,CRMinimap::Direction(SelfYaw),12,FLinearColor(.015f,.02f,.025f));
    Arrow(Size*.5,CRMinimap::Direction(SelfYaw),8.5f,FLinearColor(.97f,.97f,.91f));
    Flush(L+3);
    const FLinearColor Ink(.68f,.73f,.73f,.85f);
    Line({FVector2f(16,Size.Y-21),FVector2f(16,Size.Y-17),FVector2f(16+(Size.X-16)*5000/(2*CRMinimap::HalfRange),Size.Y-17),FVector2f(16+(Size.X-16)*5000/(2*CRMinimap::HalfRange),Size.Y-21)},Ink,1,L+4);
    auto Text=[&](FVector2D P,const TCHAR* Str,int32 FontSize){FSlateDrawElement::MakeText(E,L+4,G.ToPaintGeometry(FVector2D(60,20),FSlateLayoutTransform(P)),FText::FromString(Str),FCoreStyle::GetDefaultFontStyle("Regular",FontSize),ESlateDrawEffect::None,Ink*Tint);};
    Text(FVector2D(16,Size.Y-38),TEXT("50 м"),9);Text(FVector2D(Size.X-24,12),TEXT("N"),10);
    return L+4;
}
