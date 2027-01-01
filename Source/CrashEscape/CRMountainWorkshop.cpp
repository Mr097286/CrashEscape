#include "CRMountainWorkshop.h"
#include "CRWorkshopStart.h"
#include "CRWorkshopBoundary.h"
#include "CRWorkshopRack.h"
#include "CRWorkshopRails.h"
#include "CRWorkshopTimber.h"
#include "CRWorkshopCargo.h"
#include "CRBowl.h"
#include "CRYardSide.h"
#include "CRYardCrane.h"
#include "CRYardCarrier.h"
#include "CRYardBridge.h"
#include "Components/TextRenderComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "CRPaintMask.inl"
#include "CRSoftFloor.h"
#include "CRSoftSoil.inl"
#include "CRWorkshopGrass.inl"

namespace CRMountainWorkshop
{
namespace
{
constexpr double Tau=2.*UE_DOUBLE_PI;
const FColor Honey(244,166,19),Chalk(235,226,194),Blue(36,102,150),Iron(49,62,70),Red(194,47,33),Ink(34,39,46);
const TCHAR* PaintPath=TEXT("/Game/Prototype/M_Prototype.M_Prototype");

FVector Arc(double A,double Extra,double Z=0.)
{
    return FVector((8000.+Extra)*FMath::Cos(A),(6000.+Extra)*FMath::Sin(A),Z);
}
FTransform AtRim(double Angle)
{
    const FVector P=Arc(FMath::DegreesToRadians(Angle),0.);
    return FTransform(P.Rotation(),P);
}
FTransform Service(double Angle,double Offset)
{
    const double A=FMath::DegreesToRadians(Angle);
    return FTransform((Arc(A+.001,Offset)-Arc(A-.001,Offset)).Rotation(),Arc(A,Offset));
}
UMaterialInstanceDynamic* Tint(ACRBowl& Bowl,FColor C,const TCHAR* Path=nullptr)
{
    auto* Base=LoadObject<UMaterialInterface>(nullptr,Path?Path:PaintPath);
    if(!Base)return nullptr;
    auto* Mat=UMaterialInstanceDynamic::Create(Base,&Bowl);
    Mat->SetVectorParameterValue(TEXT("Color"),FLinearColor::FromSRGBColor(C));
    return Mat;
}
void Materials(ACRBowl& Bowl)
{
    auto* S=Bowl.Surface.Get();
    // Keep the map's lane quads as the source for one world-aligned paint mask.
    // Identity and collision of the asphalt (including the five links) stay unchanged.
    const bool Visual=Bowl.GetWorld()&&Bowl.GetWorld()->IsGameWorld()&&Bowl.GetNetMode()!=NM_DedicatedServer&&!IsRunningDedicatedServer();
    UTexture2D* Paint=Visual?CRPaintMask(S):nullptr;
    auto* Road=Paint?Tint(Bowl,FColor(81,84,89),TEXT("/Game/SurfaceLook/M_PreviewRoad.M_PreviewRoad")):nullptr;
    auto* Soil=Road?Tint(Bowl,FColor(199,139,79),TEXT("/Game/SurfaceLook/M_PreviewDirt.M_PreviewDirt")):nullptr;
    auto* Grass=Soil?Tint(Bowl,FColor(127,149,73),TEXT("/Game/SurfaceLook/M_PreviewGrass.M_PreviewGrass")):nullptr;
    const bool Ready=Grass&&Soil&&Road;
    if(Ready)
    {
        Road->SetTextureParameterValue(TEXT("LineMap"),Paint);
        for(auto* Mat:{Road,Grass,Soil})
        {
            Mat->SetScalarParameterValue(TEXT("Relief"),1.f);
            Mat->SetScalarParameterValue(TEXT("Finish"),1.f);
            if(Mat!=Grass)Mat->SetScalarParameterValue(TEXT("Silt"),1.f);
        }
        S->SetMaterial(0,Soil);S->SetMaterial(2,Road);S->SetMaterial(6,Grass);
    }
    else
    {
        if(Visual)UE_LOG(LogTemp,Warning,TEXT("CR_WORKSHOP_SURFACE fallback: road mask or materials unavailable"));
        S->SetMaterial(0,Tint(Bowl,FColor(199,139,79),TEXT("/Game/Environment/ConceptBowl/M_ConceptBowlDirt.M_ConceptBowlDirt")));
        S->SetMaterial(2,Tint(Bowl,FColor(81,84,89),TEXT("/Game/Environment/Selected/M_TrackAsphalt.M_TrackAsphalt")));
        S->SetMaterial(6,Tint(Bowl,FColor(127,149,73),TEXT("/Game/Environment/Selected/M_TrackGrass.M_TrackGrass")));
    }
    for(int32 Id:{7,8})S->SetMeshSectionVisible(Id,!Ready);
    S->SetMaterial(7,Tint(Bowl,Chalk));
    S->SetMaterial(8,Tint(Bowl,Honey));
    S->SetMaterial(9,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/ConceptBowl/M_ConceptTyreWear.M_ConceptTyreWear")));
    S->SetMaterial(10,S->GetMaterial(2));
    S->SetMaterial(11,Tint(Bowl,FColor(168,155,134)));
}
void Alps(ACRBowl& Bowl,bool BakeSkyline)
{
    #include "CRWorkshopAlps.inl"
}
void ClearOld(ACRBowl& Bowl)
{
    for(auto* M:{Bowl.GateMarkers.Get(),Bowl.BreakableBarrier.Get(),Bowl.ChippedBarrier.Get(),Bowl.BreachedBarrier.Get()})
        if(M)M->ClearInstances();
    TArray<UTextRenderComponent*> Signs;
    Bowl.GetComponents(Signs);
    for(auto* Sign:Signs)Sign->SetVisibility(false);
}
struct FMesh
{
    TArray<FVector> P,N;
    TArray<FVector2D> UV;
    TArray<int32> I;
    TArray<FLinearColor> C;
    int32 Add(FVector V,float Opacity=1.f)
    {
        N.Add(FVector::UpVector);UV.Add(FVector2D(V.X,V.Y)/1200.);C.Add(FLinearColor(1,1,1,Opacity));
        return P.Add(V);
    }
    void Quad(FVector A,FVector B,FVector D,FVector E)
    {
        int32 O=Add(A);Add(B);Add(D);Add(E);
        I.Append({O,O+1,O+2,O,O+2,O+3});
    }
    void Line(FVector A,FVector B,double Width)
    {
        const FVector R=FVector::CrossProduct(FVector::UpVector,B-A).GetSafeNormal()*(Width*.5);
        Quad(A-R,A+R,B+R,B-R);
    }
    void Save(ACRBowl& Bowl,int32 Slot,bool Collision)
    {
        Bowl.Surface->CreateMeshSection_LinearColor(Slot,P,I,N,UV,C,TArray<FProcMeshTangent>(),Collision,false);
    }
};
void Skid(FMesh& Track,FVector Centre,double X,double Y,double Start,double Span,float Density)
{
    for(double Gap:{-68.,68.})
    {
        const int Count=FMath::CeilToInt(FMath::Abs(Span)*FMath::Max(X,Y)/76.);
        for(int J=0;J<=Count;++J)
        {
            const double T=double(J)/Count,A=Start+Span*T;
            const double Offset=Gap+23.*FMath::Sin(A*3.+Centre.X*.003);
            const int32 V=Track.P.Num();
            for(double Side:{-1.,1.})
            {
                const double D=Offset+Side*14.;
                const float Fade=float(FMath::Clamp(FMath::Min(T,1.-T)*7.,0.,1.));
                Track.Add(Centre+FVector((X+D)*FMath::Cos(A),(Y+D)*FMath::Sin(A),1.42),Density*Fade);
                Track.UV.Last()=FVector2D(.5+.5*Side,A*16.);
            }
            if(J)Track.I.Append({V-2,V,V+1,V-2,V+1,V-1});
        }
    }
}
}

// The floor is a continuous triangulation shared by wheels and deformable ground.
// Equal sample counts on adjacent strips keep all tyre paths on the same height.
void Terrain(ACRBowl& Bowl)
{
    ClearOld(Bowl);
    FMesh Dirt,Tar,Grass,White,Ochre,Wear,Apron,Links;
    constexpr int Steps=360;
    auto Strip=[&](FMesh& Mesh,double X0,double Y0,double X1,double Y1,int Rows)
    {
        const int Base=Mesh.P.Num();
        for(int J=0;J<=Rows;++J)
        {
            const double T=double(J)/Rows,X=FMath::Lerp(X0,X1,T),Y=FMath::Lerp(Y0,Y1,T);
            for(int K=0;K<Steps;++K)
            {
                double A=K*Tau/Steps;
                Mesh.Add(FVector(X*FMath::Cos(A),Y*FMath::Sin(A),0));
                if(!J)continue;
                const int D=Base+J*Steps+K,E=Base+J*Steps+(K+1)%Steps;
                if(J>1||X0>0.)Mesh.I.Append({D-Steps,E-Steps,E});
                Mesh.I.Append({D-Steps,E,D});
            }
        }
    };
    Strip(Dirt,0,0,6760,5070,78);
    Strip(Tar,6760,5070,8000,6000,12);
    Strip(Grass,8000,6000,10700,8700,20);
    Strip(Tar,10700,8700,12500,10500,16);
    Strip(Grass,12500,10500,18800,16800,32);
    // Stand aprons between the circular roads, cut to the same radius as the asphalt.
    for(int K=0;K<Steps;++K)
    {
        const double A=K*Tau/Steps,B=(K+1)*Tau/Steps;
        auto Mark=[&](FMesh& M,double R,int Width)
        {M.Quad(Arc(A,R,2),Arc(B,R,2),Arc(B,R+Width,2),Arc(A,R+Width,2));};
        const FVector Rad=Arc((A+B)*.5,0.);
        bool Opening=false;
        for(int J=0;J<5;++J)
            if(CRWorkshopStart::Gate(J).InverseTransformPosition(Rad).Size2D()<1250.)Opening=true;
        const bool Jump=FMath::Abs(K-108)<9||FMath::Abs(K-252)<9;
        if(!Opening&&!Jump)Mark(White,-75,13);
        if(K%5!=0)
        {
            auto Edge=[&](double Angle,double S){return Arc(Angle,0.,0.)*S+FVector(0,0,1.9);};
            Ochre.Quad(Edge(A,.845),Edge(B,.845),Edge(B,.848),Edge(A,.848));
        }
        if(!Opening&&!Jump)Mark(White,2730,12);
        if(!Opening&&!Jump&&FMath::Abs(K-37)>14&&FMath::Abs(K-321)>14&&FMath::Abs(K-166)>9&&Rad.X<7250.)Mark(White,4455,13);
        if((K%4==0||K%4==1)&&!Opening)Mark(Ochre,3595,12);
        if(!Opening&&!Jump)
        {
            Apron.Quad(Arc(A,0.,.95),Arc(B,0.,.95),Arc(B,1400.,.95),Arc(A,1400.,.95));
        }
    }
    for(int J=0;J<5;++J)
    {
        auto Lane=[&](double X,double Y,double Z=2.1){return CRWorkshopStart::Gate(J).TransformPosition({X,Y,Z});};
        Links.Quad(Lane(-3060,-1220,1.45),Lane(-3060,1220,1.45),Lane(520,979,1.45),Lane(520,-979,1.45));
        for(double Side:{-1.,1.})
        {
            White.Line(Lane(-2700,Side*1070.),Lane(100,Side*911.),16.);
            for(int Dash=0;Dash<6;++Dash)
                White.Line(Lane(-2220.+Dash*375,Side*270),Lane(-2010.+Dash*375,Side*270),14.);
        }
        for(int I=-1;I<=1;++I)
        {
            for(double S:{-1.,1.})
                Ochre.Line(Lane(-650.,I*540.+S*125.),Lane(-510.,I*540.),37.);
            White.Line(Lane(-975.,I*540.-163.),Lane(-975.,I*540.+163.),23.);
        }
    }
    // A wide, continuous workshop forecourt and a return around its back.
    Links.Quad({11300,-3570,1.13},{11300,3570,1.13},{16150,3570,1.13},{16150,-3570,1.13});
    for(double Side:{-1.,1.})
    {
        auto V=[&](double X,double Y){return FVector(X,Side*Y,1.18);};
        FVector A=V(11300,3570),B=V(16150,3570),C=V(11050,5850),D=V(9830,4380);
        if(Side>0)Links.Quad(A,D,C,B);else Links.Quad(B,C,D,A);
        White.Line({12500,Side*700,2.1},{13200,Side*700,2.1},16);
    }
    for(int J:{37,321,166})
    {
        const FTransform T=Service(J,4310);
        auto V=[&](double X,double Y){return T.TransformPosition({X,Y,1.24});};
        Links.Quad(V(-2450,-1450),V(-2450,660),V(2450,660),V(2450,-1450));
    }
    FRandomStream Rand(1712);
    for(int I=0;I<19;++I)
        Skid(Wear,{Rand.FRandRange(-3550.f,3550.f),Rand.FRandRange(-2450.f,2450.f),0.},
            Rand.FRandRange(760.f,2450.f),Rand.FRandRange(700.f,2220.f),Rand.FRand()*Tau,1.5+Rand.FRand()*3.8,.22f+.19f*Rand.FRand());
    for(int I=0;I<7;++I)Skid(Wear,{0,0,1.},7250.+I*43,5310.+I*52,I*.84,1.28,.32f);
    Dirt.Save(Bowl,0,true);Tar.Save(Bowl,2,true);Grass.Save(Bowl,6,true);White.Save(Bowl,7,false);
    Ochre.Save(Bowl,8,false);Wear.Save(Bowl,9,false);Links.Save(Bowl,10,false);Apron.Save(Bowl,11,false);
    Materials(Bowl);Alps(Bowl,true);
}

namespace
{
struct FGroup
{
    UStaticMesh* Mesh=nullptr;
    FColor Colour;
    bool Solid=false;
    int Part=0;
    TArray<FTransform> Transforms;
};
struct FYard
{
    ACRBowl& Bowl;
    TMap<uint64,FGroup> Groups;
    TArray<UStaticMesh*> Models;
    explicit FYard(ACRBowl& B) : Bowl(B)
    {
        for(auto* Path:{TEXT("/Engine/BasicShapes/Cube.Cube"),TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),
             TEXT("/Game/Environment/Toy/Meshes/SM_T02_Pine.SM_T02_Pine"),
             TEXT("/Game/Environment/ConceptDirt/SM_DirtBoulder_0.SM_DirtBoulder_0"),
             TEXT("/Game/Environment/ConceptDirt/SM_DirtBoulder_1.SM_DirtBoulder_1"),
             TEXT("/Game/Environment/ConceptDirt/SM_DirtBoulder_2.SM_DirtBoulder_2"),
             TEXT("/Game/Environment/ConceptDirt/SM_DirtHollowTyre.SM_DirtHollowTyre")})
            Models.Add(LoadObject<UStaticMesh>(nullptr,Path));
    }
    void Put(int Model,const FVector& P,const FVector& Size,FColor C,bool Solid=false,FRotator Angle=FRotator::ZeroRotator)
    {
        auto* Mesh=Models[Model];
        if(!Mesh||(!Solid&&Bowl.GetNetMode()==NM_DedicatedServer))return;
        const uint64 Key=uint64(C.ToPackedRGBA())|(uint64(Model)<<32)|(uint64(Solid)<<40);
        auto& B=Groups.FindOrAdd(Key);
        B.Mesh=Mesh;B.Part=Model;B.Colour=C;B.Solid=Solid;
        const auto Bound=Mesh->GetBounds();
        const FVector Scale=Size/(2.*Bound.BoxExtent);
        B.Transforms.Emplace(Angle,P-Angle.RotateVector(Bound.Origin*Scale),Scale);
    }
    void Local(const FTransform& T,FVector P,FVector Size,FColor C,bool Solid=false,FRotator R=FRotator::ZeroRotator,int Model=0)
    {
        Put(Model,T.TransformPosition(P),Size,C,Solid,(T.GetRotation()*R.Quaternion()).Rotator());
    }
    void Rail(FVector A,FVector B,double Width,double Height,FColor C,bool Solid=false)
    {
        Put(0,(A+B)*.5,{(B-A).Size()+.75,Width,Height},C,Solid,(B-A).Rotation());
    }
    void Flush()
    {
        int32 Count=0;
        for(auto& Pair:Groups)
        {
            auto& G=Pair.Value;
            auto* P=NewObject<UInstancedStaticMeshComponent>(&Bowl);
            P->SetupAttachment(Bowl.Surface);
            P->SetMobility(EComponentMobility::Static);
            P->SetStaticMesh(G.Mesh);
            P->SetCollisionProfileName(G.Solid?TEXT("BlockAll"):TEXT("NoCollision"));
            P->SetGenerateOverlapEvents(false);P->SetCanEverAffectNavigation(false);
            if(G.Solid)P->ComponentTags.Add(TEXT("CR_PhaseSupport"));
            auto* Material=Tint(Bowl,G.Colour);
            for(int32 I=0;I<G.Mesh->GetStaticMaterials().Num();++I)
            {
                if(G.Part==2&&!G.Mesh->GetStaticMaterials()[I].MaterialSlotName.ToString().Contains(TEXT("pine")))continue;
                P->SetMaterial(I,Material);
            }
            P->AddInstances(G.Transforms,false,false,false);P->RegisterComponent();
            Count+=G.Transforms.Num();
        }
        UE_LOG(LogTemp,Display,TEXT("CR_MOUNTAIN_INSTANCES groups=%d instances=%d"),Groups.Num(),Count);
    }
    void Walls()
    {
        constexpr int N=180;
        for(int I=0;I<N;++I)
        {
            const double A=I*Tau/N,B=(I+1)*Tau/N;
            const FVector U=Arc(A,0.),V=Arc(B,0.);
            bool Clear=false;
            for(int J=0;J<5;++J)
            {
                FTransform T=CRWorkshopStart::Gate(J);
                const FVector P=T.InverseTransformPosition(U),Q=T.InverseTransformPosition(V);
                if(FMath::Abs(P.X)<1800.&&FMath::Min(FMath::Abs(P.Y),FMath::Abs(Q.Y))<990.)Clear=true;
            }
            for(double Angle:{108.,252.})
            {
                auto T=AtRim(Angle);const auto P=T.InverseTransformPosition(U),Q=T.InverseTransformPosition(V);
                if(FMath::Abs(P.X)<1450.&&FMath::Min(FMath::Abs(P.Y),FMath::Abs(Q.Y))<685.)Clear=true;
            }
            if(Clear)continue;
            const FTransform T((V-U).Rotation(),(V+U)*.5);
            const double L=(V-U).Size();
            CRWorkshopRails::Segment(Bowl,T,L+2.,(I/2)%2?Honey:Chalk);
        }
        // Three individually painted approaches at each of five piers.
        const FColor Markers[]={Red,Blue,FColor(11,138,121),FColor(208,93,26),FColor(81,93,153)};
        for(int J=0;J<5;++J)
        {
            const auto T=CRWorkshopStart::Gate(J);
            const FColor C=Markers[J];
            for(double S:{-1.,1.})
            {
                const double Y=S*1025;
                Local(T,{0,Y,62},{146,119,124},Iron,true);
                Local(T,{0,Y,229},{67,69,354},C,true);
                Local(T,{0,Y,430},{90,94,58},Chalk);
                Local(T,{0,Y,484},{116,125,66},C);
                for(double Z:{119.,161.,203.})Local(T,{0,Y,Z},{74,77,18},Honey);
                Local(T,{0,Y,601},{12,12,214},Iron);
                for(int I=0;I<6;++I)
                    for(int H=0;H<3;++H)
                        Local(T,{9.*FMath::Sin(I*1.6),Y+S*(15.+I*30.),679.-H*30.-I*3.},{6,31,31},(I+H)%2?Ink:Chalk);
                for(double X:{-1.,1.})
                {
                    Local(T,{X*38,Y,303},{13,124,149},C);
                    auto* Sign=NewObject<UTextRenderComponent>(&Bowl);
                    Sign->SetupAttachment(Bowl.Surface);
                    Sign->SetRelativeLocation(T.TransformPosition({X*46,Y,302}));
                    Sign->SetRelativeRotation((T.GetRotation().GetForwardVector()*X).Rotation());
                    Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                    Sign->SetText(FText::AsNumber(J+1));Sign->SetHorizontalAlignment(EHTA_Center);
                    Sign->SetVerticalAlignment(EVRTA_TextCenter);Sign->SetWorldSize(116);
                    Sign->SetTextRenderColor(Chalk);Sign->RegisterComponent();
                }
            }
        }
        constexpr int OuterSteps=208;
        auto Rim=[](double A){return FVector(18400.*FMath::Cos(A),15700.*FMath::Sin(A),0);};
        for(int J=0;J<OuterSteps;++J)
        {
            const FVector P=Rim(J*Tau/OuterSteps),Q=Rim((J+1)*Tau/OuterSteps);
            const FVector Z(0,0,1);
            Rail(P+Z*67,Q+Z*67,46,134,Iron,true);
            Rail(P+Z*99,Q+Z*99,49,53,J%4==0?Honey:FColor(174,184,179));
            Put(0,P+Z*81,{30,30,162},Ink);
            if(J%4==0)
            {
                Put(0,P+Z*250,{16,16,500},Iron);
                Rail(P+Z*375,Rim((J+4)*Tau/OuterSteps)+Z*375,9,10,Ink);
            }
        }
    }

    // Successive tangent plates meet along their top edge. Thin approach and
    // changing slope work with the car's own suspension; never apply an impulse.
    void Launch(FTransform T,double Width,double Length,double Height)
    {
        const double H=Width*.5;
        auto P=[&](double X,double Y,double Z){return T.TransformPosition({X,Y,Z});};
        constexpr int Segments=8;
        auto Rise=[&](double U){return Height*U*(.20+.8*U)-1.;};
        for(int J=0;J<Segments;++J)
        {
            const double A=double(J)/Segments,B=double(J+1)/Segments;
            const double X=A*Length,Y=B*Length,Z=Rise(A),W=Rise(B);
            const FTransform Plate((P(Y,0,W)-P(X,0,Z)).Rotation(),P((X+Y)/2.,0,(Z+W)/2.));
            const double L=FVector::Dist(P(X,0,Z),P(Y,0,W));
            Local(Plate,{0,0,-12},{L+.8,Width,24},Blue,true);
            for(double Side:{-1.,1.})
            {
                Local(Plate,{0,Side*(H-32.),1},{L,60,2},Honey);
                Local(Plate,{0,Side*(H-78.),1},{L,12,2},Chalk);
                Local(Plate,{0,Side*H*.49,1.},{L,117,1.6},Iron);
                if(J%2==1)Local(Plate,{0,Side*74.,3.},{34,169,3},Honey,false,FRotator(0,Side*27.,0));
                if(W>50.)
                {
                    const double D=Side*(H-40.);
                    Rail(P(Y,D,4),P(Y,D,W-22.),35,36,Iron);
                    Local(T,{Y,D,4},{88,88,10},Ink);
                    Rail(P(X,D,4),P(Y,D,W-22),20,20,Blue);
                    Rail(P(X,D,10),P(Y,D,10),25,20,Iron);
                }
            }
        }
        Local(T,{Length-22,0,(Height-24.)*.5},{35,Width-63.,Height-24.},Iron,true);
        for(double I=-H+96.;I<H-55.;I+=110.)
            Local(T,{Length-1,I,(Height-24.)*.5},{14,43,Height*.52},Honey,false,FRotator(0,0,-28));
    }
    void Ramps()
    {
        auto Out=AtRim(252.);
        // The fixed toe starts exactly at the end of the moving rocker.
        Launch(FTransform(Out.GetRotation(),Out.TransformPosition({1880,0,0})),980,760,173);
        auto In=AtRim(108.);
        Launch(FTransform((-In.GetRotation().GetForwardVector()).Rotation(),In.TransformPosition({1700,0,0})),1130,1800,410);
        // The right lane wraps round the shop. The left has a fast downhill exit over a smaller kicker.
        Launch(FTransform(FRotator::ZeroRotator,FVector(14300,-340,0)),550,670,123);
    }

    void Scenery()
    {
        FRandomStream R(4719);
        const FColor Needles[]={FColor(40,100,66),FColor(57,114,64),FColor(82,126,60),FColor(36,83,62)};
        const FColor Stone[]={FColor(119,114,112),FColor(139,134,119),FColor(114,120,125)};
        auto Tree=[&](FVector P,double H,bool Solid)
        {
            const auto Shade=Needles[R.RandRange(0,3)];
            const double Yaw=R.FRand()*360.;
            if(Solid)CRWorkshopTimber::Pine(Bowl,P,H,Shade);
            else Put(2,P+FVector(0,0,H*.5-13.),{H*.54,H*.54,H},Shade,false,FRotator(0,Yaw,0));
        };
        auto Rock=[&](FVector P,double W,bool Solid)
        {
            const int Index=R.RandRange(0,2);
            Put(Index+3,P+FVector(0,0,W*.205),{W,W*.83,W*.63},Stone[Index],false,FRotator(0,R.FRand()*360.,0));
            if(Solid)Put(0,P+FVector(0,0,W*.145),{W*.60,W*.53,W*.34},Stone[Index],true);
        };
        for(int J=0;J<415;++J)
        {
            const double A=J*2.39996323,D=R.FRandRange(630.f,3580.f);
            const FVector P((18400.+D)*FMath::Cos(A),(15700.+D)*FMath::Sin(A),0);
            Tree(P,R.FRandRange(1050.f,2350.f),false);
            if(J%4==0)Rock(P,R.FRandRange(1020.f,2420.f),false);
        }
        // Keep the turn-outs, loading pads and the long run-out of the rocker empty.
        for(int J=0;J<54;++J)
        {
            const double Deg=J*360./54,A=Deg*Tau/360.;
            if(Deg<19.||Deg>341.||FMath::Abs(Deg-252.)<16.)continue;
            const double D=R.FRandRange(7660.f,8840.f);
            const FVector Centre=Arc(A,D);
            for(int K=0;K<3;++K)
            {
                const FVector P=Centre+FVector(R.FRandRange(-565.f,565.f),R.FRandRange(-565.f,565.f),0.);
                Tree(P,R.FRandRange(680.f,1560.f),true);
            }
            Rock(Centre-Centre.GetSafeNormal2D()*490.,R.FRandRange(520.f,1250.f),true);
        }
        // Return slip through the trees on the two quieter sides.
        for(double Deg:{197.,58.,136.,282.})
        {
            const auto T=Service(Deg,5630.);
            for(int J=-2;J<=2;++J)
            {
                const FVector P=T.TransformPosition({430.*J,R.FRandRange(-125.f,125.f),0.});
                if(J%2==0)Rock(P,440.,true);else Tree(P,840.,true);
            }
        }
        // Red-framed storage skids flank the building. A recognisable pair
        // of tyre stacks at each end leads the eye to the working roller doors.
        for(double Side:{-1.,1.})
        {
            const FTransform T(FRotator(0,Side*21.,0),FVector(13620,Side*3900.,0));
            for(double Y:{-425.,425.})for(double X:{-190.,190.})
                Local(T,{X,Y,309},{30,31,618},Red,true);
            for(int Deck=0;Deck<3;++Deck)
            {
                const double Z=34.+Deck*202;
                Local(T,{0,0,Z},{414,881,29},Red,true);
                for(double Y:{-321.,-107.,107.,321.})
                    for(int K=0;K<4;++K)Local(T,{0,Y,Z+36.+K*42},{149,149,43},Ink,false,FRotator::ZeroRotator,6);
                Local(T,{-206,0,Z},{9,200,30},Chalk);
            }
            for(int I=0;I<5;++I)
            {
                const double Y=(I-2)*130.;
                const int Height=I%3+2;
                for(int H=0;H<Height;++H)Local(T,{-322,Y,20.+41.*H},{125,125,41},H==Height-1&&I%2?Red:Ink,false,FRotator::ZeroRotator,6);
                Local(T,{-322,Y,Height*19.},{70,70,Height*38.},Ink,true);
            }
        }
        // Floodlights and painted crash cushions on the outer edge only.
        for(double Deg:{22.,51.,81.,122.,151.,184.,221.,277.,304.,335.})
        {
            const auto T=Service(Deg,6520.);
            CRWorkshopTimber::Light(Bowl,T);
        }
        // Separate low chicanes on the outside of passing bays. Keep their
        // main asphalt lane, grass shortcut and the jump run-outs unobstructed.
        for(double Deg:{197.,58.,136.,282.})
        {
            const auto T=Service(Deg,5630.);
            for(int J=0;J<10;++J)
            {
                auto V=[&](double A){return T.TransformPosition({1440.*FMath::Cos(A),710.*FMath::Sin(A),0});};
                const FVector A=V(J*UE_DOUBLE_PI/10.),B=V((J+1)*UE_DOUBLE_PI/10.);
                CRWorkshopRails::Segment(Bowl,FTransform((B-A).Rotation(),(A+B)*.5),FVector::Dist(A,B)+2.,J%2?Chalk:Red,74.);
            }
        }
    }
};
}

void Begin(ACRBowl& Bowl)
{
    CRSoftFloor::Dish(Bowl);
    ClearOld(Bowl);Materials(Bowl);Alps(Bowl,false);
    if(!Bowl.Surface->IsMeshSectionVisible(7)&&!Bowl.ActorHasTag(TEXT("CR_WorkshopPlanted")))
    {
        Bowl.Tags.Add(TEXT("CR_WorkshopPlanted"));
        CRWorkshopGrass(&Bowl);
        CRWorkshopSoil(&Bowl);
        UE_LOG(LogTemp,Display,TEXT("CR_WORKSHOP_SURFACE active=1 paint=material shoulder=blended relief=1 cover=1"));
    }
    FYard Detail(Bowl);
    Detail.Walls();Detail.Ramps();Detail.Scenery();Detail.Flush();
    UWorld* W=Bowl.GetWorld();
    CRWorkshopBoundary::Install(W);
    CRWorkshopCargo::Install(W);
    if(Bowl.HasAuthority())
    {
        auto Install=[&](UClass* Type,const FTransform& Pose,const TCHAR* Name)
        {
            FActorSpawnParameters Options;Options.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            if(auto* Obj=W->SpawnActor<ACRYardBase>(Type,Pose,Options))
                UE_LOG(LogTemp,Display,TEXT("CR_MOUNTAIN_READY %s %s"),Name,*Obj->GetActorLocation().ToString());
        };
        Install(ACRYardBays::StaticClass(),FTransform(FVector(13700,0,0)),TEXT("Workshop"));
        Install(ACRYardBridge::StaticClass(),AtRim(252.),TEXT("Rocker"));
        Install(ACRYardCarrier::StaticClass(),Service(37.,4280.),TEXT("Carrier"));
        Install(ACRYardCrane::StaticClass(),Service(321.,3970.),TEXT("Crane"));
        Install(ACRWorkshopRack::StaticClass(),FTransform(FRotator(0,147,0),FVector(12390,-6040,0)),TEXT("Stacked cars"));
        Install(ACRYardTyres::StaticClass(),Service(166.,4650.),TEXT("Tyres"));
    }
    Proof(Bowl);
}
}
