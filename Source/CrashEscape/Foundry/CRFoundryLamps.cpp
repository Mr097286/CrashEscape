#include "CRFoundryLamps.h"
#include "../CRGame.h"
#include "../CRBonnetResponse.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"

namespace CRFoundryLamps
{
namespace
{
    constexpr double Angle=.52;
    constexpr double Half=16.2;
    constexpr double Duration=.63;
    constexpr int32 LensSection=2;
    const FName LampTag(TEXT("CR_TesakHinge"));

    UProceduralMeshComponent* Find(USceneComponent& Parent)
    {
        for(USceneComponent* Child:Parent.GetAttachChildren())
            if(Child&&Child->ComponentHasTag(LampTag))return Cast<UProceduralMeshComponent>(Child);
        return nullptr;
    }

    struct FPart
    {
        TArray<FVector> P,N;
        TArray<FVector2D> UV;
        TArray<FColor> Colors;
        TArray<int32> Indices;
        TArray<FProcMeshTangent> T;

        int32 Vertex(FVector Position,FVector Normal,FColor Color,FVector2D Coord=FVector2D::ZeroVector)
        {
            N.Add(Normal);UV.Add(Coord);Colors.Add(Color);
            const FVector Along=FMath::Abs(Normal.Y)>.9?FVector(1,0,0):FVector(0,-1,0);
            T.Emplace(Along,false);
            return P.Add(Position);
        }
        void Quad(int32 A,int32 B,int32 C,int32 D)
        {
            Indices.Append({A,B,C,A,C,D});
        }
        void Metal(FVector A,FVector B,FVector C,FVector Out,uint32 RGB)
        {
            FVector Normal=((C-A)^(B-A)).GetSafeNormal();
            if(Normal.Dot(Out)<0){Swap(B,C);Normal*=-1.;}
            const FColor Color=FLinearColor::FromSRGBColor(FColor(uint8(RGB>>16),uint8(RGB>>8),uint8(RGB))).ToFColor(false);
            const int32 I=Vertex(A,Normal,Color);
            Vertex(B,Normal,Color);Vertex(C,Normal,Color);
            Indices.Append({I,I+1,I+2});
        }
        void Install(UProceduralMeshComponent& M,int32 Section,UMaterialInterface* Material)
        {
            M.CreateMeshSection(Section,P,Indices,N,UV,Colors,T,false);
            M.SetMaterial(Section,Material);
        }
    };

    // Ribbed glass over an inset reflector. Vertex light is updated only in
    // the final quarter of the stroke. No extra light sources or translucent cards.
    FColor LensColor(double U,double V,double Heat)
    {
        const double Radius=FMath::Sqrt(U*U+V*V);
        const double Ribs=.5+.5*FMath::Cos(34.*U);
        const float Silver=float((.19+.09*FMath::Cos(11.*V)+.07*Ribs+.14*FMath::SmoothStep(.1,.6,Radius))
                          *(.4+.6*FMath::SmoothStep(.17,.41,Radius)));
        const auto Reflector=FLinearColor(.69f,.8f,.93f)*Silver;
        const auto Beam=FMath::Lerp(FLinearColor(1.f,.51f,.15f),FLinearColor(1.38f,1.18f,.79f),
                          float(1.-FMath::SmoothStep(.15,1.2,Radius)))*float(.9+.1*Ribs);
        auto C=FMath::Lerp(Reflector,Beam,float(Heat))*(1.f/1.35f);
        C.A=1.f;return C.ToFColor(false);
    }

    void Build(UProceduralMeshComponent& M,UMaterialInterface* Finish)
    {
        FPart Top,Housing,Glass;
        const double Sn=FMath::Sin(Angle),Cs=FMath::Cos(Angle);
        const FVector Out(Cs,0,-Sn);
        for(double Sign:{-1.,1.})
        {
            const double Centre=49.1*Sign;
            auto Cover=[&](double Side,double D){return FVector(39.3*D,Centre+Side,-7.7*D+5.1*D*(1.-D));};
            auto Face=[&](double Side,double H,double Depth=0.){
                return FVector(39.3-H*Sn+Depth*Cs,Centre+Side,-7.7-H*Cs-Depth*Sn);
            };
            // Same two UV islands as the original Tesak hood. FBX V is
            // inverted by the Unreal importer. Each cover retains its livery.
            constexpr int32 Ribs=6;
            for(int32 I=0;I<=Ribs;I++)
            {
                const double D=double(I)/Ribs;
                const FVector Normal=FVector(2.6+10.2*D,0,39.3).GetSafeNormal();
                const int32 J=Top.P.Num();
                for(double Y:{-Half,Half})
                {
                    Top.Vertex(Cover(Y,D),Normal,FColor::White,FVector2D((Sign>0?.509:.411)-Y*.00143,(Sign>0?.92:.056)+.054*D));
                    if(I)Housing.Metal(Cover(Y,double(I-1)/Ribs),Cover(Y,D),Face(Y,23.),FVector(0,Y,0),0x29303c);
                }
                if(I)Top.Quad(J-2,J-1,J+1,J);
            }
            // Closed side cheeks extend below the bonnet throughout travel.
            for(double Y:{-Half,Half})
                Housing.Metal(Face(Y,23.),Cover(Y,0),Cover(Y,0)-FVector(0,0,3.),FVector(0,Y,0),0x171924);
            auto Strip=[&](double H1,double H2,double Z,uint32 RGB){
                const auto A=Face(-Half,H1,Z),B=Face(Half,H1,Z),C=Face(Half,H2,Z),D=Face(-Half,H2,Z);
                Housing.Metal(A,B,C,Out,RGB);Housing.Metal(A,C,D,Out,RGB);
            };
            Strip(0.,23.,0.,0x151925);
            Strip(.9,1.8,.1,0x58616c);
            struct FRim { double W,H,R,Depth; };
            constexpr FRim Rim[]={{15.1,8.,1.6,.1},{14.4,7.4,1.3,.8},{13.6,6.7,1.2,.8},{13.1,6.1,1.,.4}};
            constexpr uint32 Paint[]={0x596370,0x151923,0x8e9ba8};
            auto Edge=[&](int32 K,int32 J){
                const auto& R=Rim[K];
                const int32 Corner=J/5;
                const double A=.5*PI*(Corner+.25*(J%5));
                return Face((Corner==0||Corner==3?R.W-R.R:R.R-R.W)+R.R*FMath::Cos(A),
                            10.1+(Corner<2?R.H-R.R:R.R-R.H)+R.R*FMath::Sin(A),R.Depth);
            };
            for(int32 K=0;K<3;K++)for(int32 J=0;J<20;J++)
            {
                const int32 Next=(J+1)%20;
                const FVector A=Edge(K,J),B=Edge(K,Next),C=Edge(K+1,Next),D=Edge(K+1,J);
                Housing.Metal(A,B,C,Out,Paint[K]);Housing.Metal(A,C,D,Out,Paint[K]);
            }
            constexpr int32 W=44,H=14;
            for(int32 Row=0;Row<=H;Row++)
            {
                const double V=2.*Row/H-1.;
                const double Height=V*6.1;
                const double Radius=FMath::Max(0.,FMath::Abs(Height)-5.1);
                const double Width=12.1+FMath::Sqrt(FMath::Max(0.,1.-Radius*Radius));
                for(int32 Col=0;Col<=W;Col++)
                {
                    const double U=2.*Col/W-1.;
                    const int32 J=Glass.Vertex(Face(U*Width,10.1+Height,.4),Out,LensColor(U,V,0.),FVector2D(U,V));
                    if(Row&&Col)Glass.Quad(J-W-2,J-W-1,J,J-1);
                }
            }
        }
        auto* Metal=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CircuitSteel.M_CircuitSteel"));
        auto* Light=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Decal.M_Decal"));
        Top.Install(M,0,Finish);Housing.Install(M,1,Metal);Glass.Install(M,LensSection,Light);
    }

    UProceduralMeshComponent* Install(USceneComponent& Parent,UStaticMeshComponent& Body,USceneCaptureComponent2D* Capture)
    {
        if(auto* Existing=Find(Parent))
        {
            if(Existing->GetMaterial(0)!=Body.GetMaterial(0))Existing->SetMaterial(0,Body.GetMaterial(0));
            return Existing;
        }
        auto* Owner=Parent.GetOwner();
        auto* M=NewObject<UProceduralMeshComponent>(Owner);
        Owner->AddInstanceComponent(M);M->ComponentTags.Add(LampTag);
        M->SetupAttachment(&Parent);
        M->SetRelativeLocation(FVector(162.2,0,3.8));
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetGenerateOverlapEvents(false);M->SetCanEverAffectNavigation(false);
        M->SetReceivesDecals(false);M->SetVisibility(false);
        if(Capture)M->SetLightingChannels(false,true,false);
        else M->SetCullDistance(10500.f);
        Build(*M,Body.GetMaterial(0));
        M->RegisterComponent();
        if(Capture)Capture->ShowOnlyComponent(M);
        return M;
    }

    double Current(const UProceduralMeshComponent& M)
    {
        return FMath::Clamp(FMath::DegreesToRadians(M.GetRelativeRotation().Pitch)/Angle,0.,1.);
    }
    void Pose(UProceduralMeshComponent& M,double Raised)
    {
        const double Old=Current(M);
        M.SetVisibility(Raised>.001);
        if(FMath::IsNearlyEqual(Raised,Old,1.e-7))return;
        // The transform origin is exactly the aft seam, independent of pitch.
        M.SetRelativeRotation(FRotator(FMath::RadiansToDegrees(Angle*Raised),0.,0.));
        if(FMath::Max(Old,Raised)<=.74)return;
        const double Heat=FMath::SmoothStep(.74,1.,Raised);
        const FProcMeshSection* Section=M.GetProcMeshSection(LensSection);
        if(!Section)return;
        TArray<FVector> P;
        TArray<FColor> Colors;
        P.Reserve(Section->ProcVertexBuffer.Num());Colors.Reserve(Section->ProcVertexBuffer.Num());
        for(const auto& V:Section->ProcVertexBuffer)
        {
            P.Add(V.Position);Colors.Add(LensColor(V.UV0.X,V.UV0.Y,Heat));
        }
        M.UpdateMeshSection(LensSection,P,TArray<FVector>(),TArray<FVector2D>(),Colors,TArray<FProcMeshTangent>());
    }
}

void ResetPreview(UStaticMeshComponent& Stand)
{
    if(auto* M=Find(Stand))Pose(*M,0.);
}

bool Preview(UStaticMeshComponent& Stand,UStaticMeshComponent& Body,USceneCaptureComponent2D& Capture,float Delta)
{
    if(!FApp::CanEverRender()||!Body.IsVisible()||!Body.GetStaticMesh())return false;
    auto* M=Install(Stand,Body,&Capture);
    const double Raised=Current(*M);
    if(Raised>=1.-1.e-7)return false;
    // Invert cubic smoothstep so the pose itself is the animation state.
    // Preview capture pauses, livery swaps and low frame rates retain the phase.
    const double Phase=.5-FMath::Sin(FMath::Asin(1.-2.*Raised)/3.);
    Pose(*M,FMath::SmoothStep(0.,1.,Phase+FMath::Min(.08,double(Delta))/Duration));
    return true;
}

void Race(ACRVehicle& Vehicle)
{
    if(!FApp::CanEverRender()||Vehicle.GetNetMode()==NM_DedicatedServer||!Vehicle.HasMechanicalModel())return;
    auto* M=Install(*Vehicle.VisualRoot,*Vehicle.MechanicalParts[0],nullptr);
    if(Vehicle.Health<=0.f||Vehicle.bBombShattered||Vehicle.IsPhasing()||CRBonnetResponse::Lost(Vehicle)){
        Pose(*M,0.);return;
    }
    const double Clock=Vehicle.GetGameTimeSinceCreation();
    const double Open=FMath::SmoothStep(.24,.24+Duration,Clock);
    Pose(*M,Open);
    const FTransform Hinge(FRotator(FMath::RadiansToDegrees(Open*Angle),0,0),FVector(162.2,0,3.8));
    auto* Lid=Vehicle.FindComponentByTag<UStaticMeshComponent>(TEXT("CR_LiftBonnet"));
    if(Lid&&Lid->IsVisible()&&!Lid->bHiddenInGame)
        M->SetRelativeTransform(Hinge*Lid->GetComponentTransform().GetRelativeTransform(Vehicle.VisualRoot->GetComponentTransform()));
    else M->SetRelativeTransform(Hinge);
}
}
