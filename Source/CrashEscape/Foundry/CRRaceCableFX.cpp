#include "CRRaceCableFX.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace CRRaceCableFX
{
namespace Detail
{
constexpr int32 Sides=8;
constexpr int32 Bays=8;
constexpr int32 Steps=8;
constexpr int32 Rings=Bays*Steps+1;
constexpr int32 VertexCount=Rings*Sides;
constexpr double Flight=.14;
constexpr double Cull=14500.;

FLinearColor Shade(uint32 Paint)
{
    return FLinearColor::FromSRGBColor(FColor(uint8(Paint>>16),uint8(Paint>>8),uint8(Paint)));
}

UProceduralMeshComponent* Piece(AActor& Owner,UMaterialInterface* Material)
{
    auto* P=NewObject<UProceduralMeshComponent>(&Owner,NAME_None,RF_Transient);
    P->SetMobility(EComponentMobility::Movable);
    P->SetupAttachment(Owner.GetRootComponent());
    P->SetAbsolute(true,true,true);
    P->SetCollisionProfileName(TEXT("NoCollision"));
    P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    P->SetGenerateOverlapEvents(false);
    P->SetCanEverAffectNavigation(false);
    P->SetCastShadow(false);
    P->bAffectDistanceFieldLighting=false;
    P->bAffectDynamicIndirectLighting=false;
    P->SetReceivesDecals(false);
    P->SetCullDistance(float(Cull));
    P->SetMaterial(0,Material);
    return P;
}

// Local +X is the shot direction. Position 0 is the target's tow socket,
// not the centre of the model. The shank and all barbs stay on the near side.
struct FHead : FProcMeshSection
{
    uint32 Add(FVector P,FVector N,FColor Tint)
    {
        const uint32 I=ProcVertexBuffer.AddDefaulted();
        auto& V=ProcVertexBuffer[I];
        V.Position=P;
        V.Normal=N;
        V.Color=Tint;
        const FVector Basis=FMath::Abs(N.Z)<.8?FVector::UpVector:FVector::RightVector;
        V.Tangent=FProcMeshTangent((Basis^N).GetSafeNormal(),false);
        SectionLocalBox+=P;
        return I;
    }
    void Face(FVector A,FVector B,FVector C,FVector D,FVector Out,uint32 Paint)
    {
        FVector N=((C-A)^(B-A)).GetSafeNormal();
        if(N.Dot(Out)<0.){Swap(B,D);N=-N;}
        const FColor Tint=Shade(Paint).ToFColor(false);
        const uint32 I=Add(A,N,Tint);
        Add(B,N,Tint);Add(C,N,Tint);Add(D,N,Tint);
        ProcIndexBuffer.Append({I,I+1,I+2,I,I+2,I+3});
    }
    void Band(double X,double A,double Y,double B,uint32 Paint)
    {
        const auto Tint=Shade(Paint);
        constexpr int32 N=12;
        for(int32 I=0;I<=N;I++)
        {
            const double T=2.*UE_DOUBLE_PI*I/N;
            const FVector Radial(0.,FMath::Cos(T),FMath::Sin(T));
            const FVector Normal=(FVector(A-B,0,0)+Radial*(Y-X)).GetSafeNormal();
            const auto C=(Tint*float(.87+.11*Radial.Z+.23*FMath::Square(Radial.Y))).ToFColor(false);
            const uint32 V=Add(FVector(X,0,0)+A*Radial,Normal,C);
            Add(FVector(Y,0,0)+B*Radial,Normal,C);
            if(I)ProcIndexBuffer.Append({V-2,V-1,V,V,V-1,V+1});
        }
    }
    FHead()
    {
        bEnableCollision=false;
        // Crimp, twin compression rings, brass lock, forged shaft and point.
        struct FRim { double X,R;uint32 Paint; };
        constexpr FRim Rim[]={
            {-59.,3.,0x162137},{-56.,7.,0xa8bfce},{-54.,7.,0x394659},
            {-53.,9.,0xb7c9cf},{-49.,9.,0x71899c},{-48.,7.,0x324359},
            {-46.,7.,0x142137},{-45.,9.,0xdfe9ed},{-42.,9.,0x7488a1},
            {-41.,10.,0xffd065},{-34.,10.,0xff871a},{-32.,7.,0xb5621a},
            {-28.,7.,0x334a60},{-27.,10.,0xc3d0db},{-24.,10.,0x7d8f9c},
            {-22.,6.,0x354357},{-14.,6.,0x718594},{-13.,9.,0x95afb9},
            {-8.,9.,0x52667c},{5.,.04,0xc0cfd2}
        };
        for(int32 I=1;I<UE_ARRAY_COUNT(Rim);++I)
            Band(Rim[I-1].X,Rim[I-1].R,Rim[I].X,Rim[I].R,Rim[I].Paint);

        // Three backswept flukes with a dark root, angled cutting edge
        // and a brighter bevel. Their silhouettes remain readable in chase view.
        for(int32 K=0;K<3;++K)
        {
            const double T=2.*UE_DOUBLE_PI*K/3.;
            const FVector U(0.,FMath::Sin(T),FMath::Cos(T)),V(0.,FMath::Cos(T),-FMath::Sin(T));
            auto At=[&](double X,double R,double D){return FVector(X,0,0)+R*U+D*V;};
            for(double S:{-1.,1.})
            {
                Face(At(-24,4,2.4*S),At(-9,6,2.4*S),At(-31,18,1.3*S),At(-27,12,2.4*S),V*S,0x354d65);
                Face(At(-9,6,2.4*S),At(-5,5,0),At(-33,20,0),At(-31,18,1.3*S),V*S,0xe0edf2);
                Face(At(-24,4,2.4*S),At(-27,12,2.4*S),At(-27,12,0),At(-24,4,0),-FVector::ForwardVector,0x223145);
                Face(At(-27,12,2.4*S),At(-31,18,1.3*S),At(-33,20,0),At(-27,12,0),-FVector::ForwardVector,0x829aa6);
            }
        }
    }
};

struct FPath
{
    FVector Start,Span,Curve;
    FVector Tip;
    FQuat Aim;
    double Scale;
    FVector At(double T)const{return Start+Span*T+Curve*(4.*T*(1.-T));}
    FVector Tangent(double T)const{return (Span+Curve*(4.-8.*T)).GetSafeNormal();}
};

FPath Solve(FVisual& V,FVector A,FVector B,double Length,double Age,bool Taut)
{
    const FVector Chord=B-A;
    const double Distance=Chord.Size();
    const double Launch=FMath::Clamp(Age/Flight,0.,1.);
    const double Reach=Launch*(1.12-.12*Launch);
    const double Settle=FMath::SmoothStep(.095,.23,Age);
    const double Arc=4.*Reach*(1.-Reach)*FMath::Min(48.,Distance*.042);
    const FVector Tip=A+Chord*Reach+FVector(0,0,Arc);
    const FVector Axis=(Tip-A).GetSafeNormal(UE_SMALL_NUMBER,Chord/Distance);
    // Shallow catenary approximation. Limit vertical excursion at bumper
    // height; slack beyond this is paid sideways instead of through the deck.
    const double Slack=Taut?0.:FMath::Max(0.,Length-Distance);
    const double Sag=FMath::Sqrt(.375*FMath::Min(300.,Slack)*Distance);
    const double Goal=FMath::Min(Distance*.105,FMath::Min(42.,Sag)+(Taut?1.:2.))*Settle;
    const double Dt=Age-V.LastAge;
    const double Alpha=V.LastAge<0.||Dt<0.?1.:1.-FMath::Exp(-38.*Dt);
    V.Drop=FMath::Lerp(V.Drop,Goal,Alpha);
    const double Bow=FMath::Clamp((Sag-42.)*.28,0.,FMath::Min(78.,Distance*.11));
    V.Bow=FMath::Lerp(V.Bow,Bow*Settle,Alpha);
    V.Load=FMath::Lerp(V.Load,Taut?1.:0.,Alpha);
    V.LastAge=Age;

    const FVector Right=(FVector::UpVector^Axis).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
    const FVector Down=Right^Axis;
    const double Ring=Age>Flight?FMath::Sin(39.*(Age-Flight))*FMath::Exp(-10.*(Age-Flight)):0.;
    const double Scale=FMath::Min(1.,(Tip-A).Size()/102.);
    const FVector Curve=(Down*(V.Drop+5.*Ring)+Right*(V.Bow+2.7*Ring))*Scale;
    const FVector Heading=(Tip-A-Curve*4.).GetSafeNormal(UE_SMALL_NUMBER,Axis);
    return {A,Tip-A-Heading*(57.*Scale),Curve,Tip,Heading.ToOrientationQuat(),Scale};
}

// Fixed topology. The stripe shoulders are separate rings rather than a
// painted gradient. Reuse indices and all per-shot scratch memory.
void Indices(TArray<int32>& Out)
{
    Out.Reserve((Rings-1)*Sides*6);
    for(int32 J=1;J<Rings;++J)
        for(int32 I=0;I<Sides;++I)
        {
            const int32 A=(J-1)*Sides+I,B=(J-1)*Sides+(I+1)%Sides;
            Out.Append({A,A+Sides,B,B,A+Sides,B+Sides});
        }
}

void Fill(FVisual& V,const FPath& Curve)
{
    V.Positions.SetNumUninitialized(VertexCount);
    V.Normals.SetNumUninitialized(VertexCount);
    V.Colors.SetNumUninitialized(VertexCount);
    constexpr double Stop[Steps]={0.,.20,.388,.411,.455,.561,.585,.78};
    constexpr double Profile[Steps]={1.,1.,1.,1.24,1.31,1.31,1.,1.};
    const FLinearColor Safety=FMath::Lerp(Shade(0xffcc37),Shade(0xff6826),float(V.Load));
    const FLinearColor Jacket=FMath::Lerp(Shade(0x465269),Shade(0x76482a),float(V.Load));
    const FLinearColor Tracer=Shade(0xfaf0c6);
    // Smooth frame along the line, including during a roll or vertical shot.
    FVector Across=(FVector::UpVector^Curve.Span).GetSafeNormal(UE_SMALL_NUMBER,FVector::RightVector);
    for(int32 J=0;J<Rings;J++)
    {
        const int32 K=J%Steps;
        const double T=(J/Steps+Stop[K])/Bays;
        const FVector Centre=Curve.At(T)-Curve.Start;
        const FVector Axis=Curve.Tangent(T);
        const FVector Up=(Axis^Across).GetSafeNormal();
        Across=Up^Axis;
        const FLinearColor Dye=K==3?Tracer:(K==4||K==5)?Safety:Jacket;
        for(int32 I=0;I<Sides;++I)
        {
            constexpr double Cs=0.7071067811865475;
            constexpr double Coeff[]={1.,Cs,0.,-Cs,-1.,-Cs,0.,Cs};
            const FVector N=Across*Coeff[I]+Up*Coeff[(I+6)%Sides];
            const int32 Index=J*Sides+I;
            // Alternating lay catches light like dark braided steel, with
            // a bright highlight running along each outer strand.
            const float Strand=(I+J/2)%3==0?.79f:1.f;
            const float Bright=K>=3&&K<=5?1.f:Strand*float(.81+.28*N.Z);
            auto Base=Dye*Bright;
            if(K<3||K>5)
            {
                if(I==1||I==3)Base+=FLinearColor(.24f,.28f,.36f);
                if(I==0||I==4)Base*=.32f;
            }
            Base.A=1.f;
            V.Positions[Index]=Centre+N*(Profile[K]*5.6*FMath::Clamp(Curve.Scale,.36,1.));
            V.Normals[Index]=N;
            V.Colors[Index]=Base.ToFColor(false);
        }
    }
}
}

void Hide(FVisual& Visual)
{
    for(auto* M:{Visual.Line.Get(),Visual.Head.Get()})
        if(M&&M->IsVisible())M->SetVisibility(false);
    Visual.LastAge=-1.;
    Visual.Drop=Visual.Bow=Visual.Load=0.;
}

void Draw(AActor& Owner,FVisual& Visual,FVector Start,FVector End,double RestLength,double Age,bool Taut)
{
    using namespace Detail;
    auto* World=Owner.GetWorld();
    if(!World||!Owner.GetRootComponent()||!FApp::CanEverRender()||Owner.GetNetMode()==NM_DedicatedServer||
       Age<=0.||!FMath::IsFinite(Age)||!FMath::IsFinite(RestLength)||Start.ContainsNaN()||End.ContainsNaN()||
       FVector::DistSquared(Start,End)<1.)
    {
        Hide(Visual);
        return;
    }
    if(auto* Controller=World->GetFirstPlayerController())
    {
        FVector Camera;
        FRotator Rotation;
        Controller->GetPlayerViewPoint(Camera,Rotation);
        if(FMath::PointDistToSegmentSquared(Camera,Start,End)>Cull*Cull)
        {
            Hide(Visual);
            return;
        }
    }
    const auto Path=Solve(Visual,Start,End,RestLength,Age,Taut);
    if(Path.Scale<.03){Hide(Visual);return;}
    Fill(Visual,Path);

    auto* Line=Visual.Line.Get();
    auto* Head=Visual.Head.Get();
    if(!Line)
    {
        auto* Finish=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Decal.M_Decal"));
        if(!Finish){Hide(Visual);return;}
        Line=Piece(Owner,Finish);
        TArray<int32> Triangles;
        Indices(Triangles);
        Line->CreateMeshSection(0,Visual.Positions,Triangles,Visual.Normals,TArray<FVector2D>(),
                                Visual.Colors,TArray<FProcMeshTangent>(),false);
        Line->RegisterComponent();
        Visual.Line=Line;
    }
    else
    {
        Line->UpdateMeshSection(0,Visual.Positions,Visual.Normals,TArray<FVector2D>(),Visual.Colors,TArray<FProcMeshTangent>());
    }
    if(!Head)
    {
        auto* Metal=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Surface.M_Surface"));
        Head=Piece(Owner,Metal?Metal:Line->GetMaterial(0));
        const FHead Model;
        Head->SetProcMeshSection(0,Model);
        Head->RegisterComponent();
        Visual.Head=Head;
    }
    Line->SetWorldLocation(Start);
    Head->SetWorldTransform(FTransform(Path.Aim,Path.Tip,FVector(Path.Scale)));
    if(!Line->IsVisible())Line->SetVisibility(true);
    if(!Head->IsVisible())Head->SetVisibility(true);
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShotShapeTest,"CrashEscape.Foundry.CableVisual",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FShotShapeTest::RunTest(const FString& Parameters)
{
    using namespace Detail;
    FVisual V;
    const FVector A(12100,35000,621),B=A+FVector(1540,12,20);
    const auto Air=Solve(V,A,B,1620.,.062,false);
    TestTrue(TEXT("Tip in flight"),Air.Tip.X>A.X&&Air.Tip.X<B.X);
    const auto Loose=Solve(V,A,B,1620.,.6,false);
    TestTrue(TEXT("Pinned at both sockets"),Loose.At(0.).Equals(A)&&Loose.Tip.Equals(B));
    TestTrue(TEXT("Rear ferrule meets rope"),(Loose.At(1.)+Loose.Aim.GetAxisX()*57.).Equals(B));
    TestTrue(TEXT("Slack cable sags"),Loose.At(.5).Z<(Loose.At(0.).Z+Loose.At(1.).Z)*.5);
    const auto Tight=Solve(V,A,B,1399.,1.1,true);
    TestTrue(TEXT("Cable straightens under load"),Tight.Curve.Size()<2.);
    TArray<int32> Ind;
    Indices(Ind);
    bool Valid=true;
    for(int32 I:Ind)Valid&=I>=0&&I<VertexCount;
    TestTrue(TEXT("Stable index range"),Valid&&Ind.Num()==6*(Rings-1)*Sides);
    for(auto Tip:{B,A+FVector(37,0,0),A+FVector(0,0,440),A+FVector(0,0,-440)})
    {
        const auto Line=Solve(V,A,Tip,1800.,.48,false);
        Fill(V,Line);
        for(int32 I=0;I<VertexCount;I++)
            Valid&=!V.Positions[I].ContainsNaN()&&V.Normals[I].IsNormalized();
    }
    TestTrue(TEXT("No singular frame through a roll"),Valid);
    const FHead Head;
    TestFalse(TEXT("Head does not collide"),Head.bEnableCollision);
    Hide(V);
    TestTrue(TEXT("Ready for next shot"),V.LastAge<0.&&V.Drop==0.);
    return true;
}
#endif
}
