#include "CRPolarPort.h"
#include "CRScannedRock.h"
#include "CRNorwaySpruce.h"
#include "CRGroundCover.h"
#include "CRStreetLamps.h"
#include "CRRaceTyreRail.h"
#include "CRMountainUV.h"
#include "CRFoundryRules.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif
#include "Components/PointLightComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Math/RandomStream.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace CRPolarPort
{
namespace
{
    struct FSample{double X,Y,Z,FX,FY;};
    #include "CRPolarPort.inl"
    constexpr int32 N=UE_ARRAY_COUNT(Route);
    constexpr double Step=LengthCM/N;
    FVector Centre(int32 I){const auto& A=Route[I%N];return {A.X,A.Y,A.Z};}
    FVector Right(int32 I){const auto& A=Route[I%N];return {-A.FY,A.FX,0.};}
}

double Length(){return LengthCM;}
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
    for(int32 I=0;I<N;I+=16)
    {
        const double D=FVector::DistSquared2D(P,Centre(I));
        if(D<Best){Best=D;Guess=I;}
    }
    Best=MAX_dbl;double Along=0;Out=0;
    for(int32 K=Guess-10;K<=Guess+10;++K)
    {
        const int32 I=(K+N)%N;
        const FVector E=Centre(I+1)-Centre(I),D=P-Centre(I);
        const double Alpha=FMath::Clamp((D.X*E.X+D.Y*E.Y)/FMath::Max(E.SizeSquared2D(),1.),0.,1.);
        const FVector Offset=D-Alpha*E;
        const double Error=Offset.SizeSquared2D();
        if(Error<Best)
        {
            Best=Error;Along=(I+Alpha)*Step;
            Out=Offset.Dot(FMath::Lerp(Right(I),Right(I+1),Alpha));
        }
    }
    return Along>=LengthCM?0:Along;
}


namespace
{
    // Geometry recipes below are in metres. Only the buffer writer changes units.
    using V=FVector;
    const V X(1,0,0),Y(0,1,0),Z(0,0,1);
    constexpr double Tau=6.283185307179586;
    V At(double T,double L=0.,double H=0.){return Point(T*LengthCM,100.*L,100.*H)*.01;}
    double Sat(double A){return FMath::Clamp(A,0.,1.);}
    double Smooth(double A,double B,double Q){const double T=Sat((Q-A)/(B-A));return T*T*(3.-2.*T);}
    FColor Dye(uint32 Hex,double Ramp=1.,double Alpha=1.)
    {
        const FColor RGB(uint8(Hex>>16),uint8(Hex>>8),uint8(Hex));
        FLinearColor Col=FLinearColor::FromSRGBColor(RGB)*float(Ramp);
        Col.A=float(Alpha);
        return Col.ToFColor(false);
    }
    FColor Mix(FColor A,FColor B,double U)
    {
        const double T=Sat(U);
        auto Blend=[T](uint8 C,uint8 D){return uint8(C+(D-C)*T+.5);};
        return {Blend(A.R,B.R),Blend(A.G,B.G),Blend(A.B,B.B),Blend(A.A,B.A)};
    }
    struct FBatch : FProcMeshSection
    {
        uint32 Add(const V& P,const V& Normal,FColor Color,double U=0.,double W=0.)
        {
            FProcMeshVertex& Out=ProcVertexBuffer.AddDefaulted_GetRef();
            Out.Position=P*100.;Out.Normal=Normal;
            Out.UV0=FVector2D(U,W);Out.Color=Color;
            Out.Tangent=FProcMeshTangent(((FMath::Abs(Normal.Z)<.9?Z:Y)^Normal).GetSafeNormal(),false);
            SectionLocalBox+=Out.Position;
            return uint32(ProcVertexBuffer.Num()-1);
        }
        void Link(uint32 A,uint32 B,uint32 C,uint32 D,bool Reverse=false)
        {
            if(Reverse)ProcIndexBuffer.Append({A,B,C,A,C,D});
            else ProcIndexBuffer.Append({A,C,B,A,D,C});
        }
        void Quad(V A,V B,V C,V D,FColor Col,double U=1.,double W=1.)
        {
            const V Normal=((B-A)^(D-A)).GetSafeNormal(1.e-12,Z);
            const uint32 I=Add(A,Normal,Col);
            Add(B,Normal,Col,U,0);Add(C,Normal,Col,U,W);Add(D,Normal,Col,0,W);
            Link(I,I+1,I+2,I+3);
        }
        void Face(V P,V RightAxis,V UpAxis,FColor Col)
        {
            Quad(P-RightAxis+UpAxis,P+RightAxis+UpAxis,P+RightAxis-UpAxis,P-RightAxis-UpAxis,Col);
        }
        void Box(V P,V A,V B,V C,FColor Color)
        {
            // Half axes. Keep all faces closed even when seen from a lower road.
            if(((A^B)|C)<0.)A=-A;
            Face(P-A,B,C,Color);Face(P+A,-B,C,Color);
            Face(P+B,A,C,Color);Face(P-B,-A,C,Color);
            Face(P+C,A,-B,Color);Face(P-C,A,B,Color);
        }
        void Beam(V A,V B,double Width,double Depth,FColor Col)
        {
            const V Axis=(B-A).GetSafeNormal();
            const V S=((FMath::Abs(Axis.Z)<.98?Z:Y)^Axis).GetSafeNormal();
            Box((A+B)*.5,(B-A)*.5,S*(Width*.5),(Axis^S)*(Depth*.5),Col);
        }
        void Ring(int32 Segments,uint32 I,bool Flip=false)
        {
            const uint32 J=I-Segments-1;
            Link(J-1,J,I,I-1,Flip);
        }
    };
    struct FSite
    {
        AActor* Owner;
        FRandomStream Seed{188741};
        int32 Count=0,Triangles=0;
        TMap<FString,UMaterialInterface*> Palette;
        FCRNorwaySpruce Forest;
        FCRGroundCover GroundCover{FCRGroundCover::ECourse::Port};
        explicit FSite(AActor* In):Owner(In),Forest(In,true){}
        double Rand(double A,double B){return A+(B-A)*Seed.GetFraction();}
        UMaterialInterface* Material(const TCHAR* Kind,int32 Plate)
        {
            const FString ID=FString::Printf(TEXT("%s_%d"),Kind,Plate);
            if(UMaterialInterface** Hit=Palette.Find(ID))return *Hit;
            const TCHAR* Finish=Kind;
            if(FCString::Strcmp(Kind,TEXT("Surface"))==0)Finish=TEXT("CourseSurface");
            else if(FCString::Strcmp(Kind,TEXT("CircuitSteel"))==0)Finish=Plate==25?TEXT("CourseConcrete"):TEXT("CourseSteel");
            const FString Path=FString::Printf(TEXT("/Game/Foundry/Scenery/M_%s.M_%s"),Finish,Finish);
            auto* Base=LoadObject<UMaterialInterface>(nullptr,*Path);
            if(!Base)return nullptr;
            UMaterialInterface* Result=Base;
            if(Plate>0)
            {
                const FString Tex=FString::Printf(TEXT("/Game/Foundry/Scenery/T_Plate_%d.T_Plate_%d"),Plate,Plate);
                if(UTexture2D* T=LoadObject<UTexture2D>(nullptr,*Tex))
                {
                    auto* MID=UMaterialInstanceDynamic::Create(Base,Owner);
                    MID->SetTextureParameterValue(TEXT("BaseMap"),T);Result=MID;
                }
            }
            Palette.Add(ID,Result);
            return Result;
        }
        UProceduralMeshComponent* Submit(FBatch& B,const TCHAR* Kind=TEXT("Surface"),int32 Plate=0,float CullMetres=0.f,bool Shadow=false,bool Move=false)
        {
            if(!B.ProcIndexBuffer.Num())return nullptr;
            auto* Mat=Material(Kind,Plate);
            if(!Mat&&(!FCString::Strcmp(Kind,TEXT("CircuitRock"))||!FCString::Strcmp(Kind,TEXT("CircuitSnow"))))
                Mat=Material(TEXT("Surface"),Plate);
            if(!Mat)return nullptr;
            Triangles+=B.ProcIndexBuffer.Num()/3;
            const FName ID(*FString::Printf(TEXT("PP_%s_%03d"),Kind,Count++));
            auto* M=NewObject<UProceduralMeshComponent>(Owner,ID,RF_Transient);
            M->SetMobility(Move?EComponentMobility::Movable:Owner->GetRootComponent()->Mobility.GetValue());
            M->SetupAttachment(Owner->GetRootComponent());
            M->SetCollisionProfileName(TEXT("NoCollision"));
            M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            M->SetGenerateOverlapEvents(false);M->SetCanEverAffectNavigation(false);
            M->SetCastShadow(Shadow);
            M->bAffectDistanceFieldLighting=false;M->bAffectDynamicIndirectLighting=false;
            M->SetReceivesDecals(false);
            if(FCString::Strcmp(Kind,TEXT("Glow"))==0)M->SetTranslucentSortPriority(2);
            else if(FCString::Strcmp(Kind,TEXT("Cascade"))==0)M->SetTranslucentSortPriority(1);
            if(CullMetres>0.f)M->SetCullDistance(CullMetres*100.f);
            M->SetMaterial(0,Mat);M->SetProcMeshSection(0,B);M->RegisterComponent();
            return M;
        }
        void Lamp(const V& P,float Radius,float Power)
        {
            auto* L=NewObject<UPointLightComponent>(Owner,NAME_None,RF_Transient);
            L->SetMobility(EComponentMobility::Movable);L->SetupAttachment(Owner->GetRootComponent());
            L->SetRelativeLocation(P*100.);L->SetUseInverseSquaredFalloff(false);
            L->SetIntensity(Power);L->SetLightFalloffExponent(2.f);
            L->SetAttenuationRadius(Radius*100.f);L->SetLightColor(FLinearColor(1.f,.475f,.145f));
            L->SetSpecularScale(.62f);L->SetCastShadows(false);L->RegisterComponent();
        }
    };
    const FColor Hot=Dye(0xffdb8b),Honey=Dye(0xff9535),Steel=Dye(0x677988),Iron=Dye(0x344354),Dark=Dye(0x202e3f),Stone=Dye(0x92979e);
    void Flare(FBatch& B,V P,V R,double Size,double Strength=.45)
    {
        B.Face(P,R*(Size*.80),Z*(Size*.80),Dye(0xff9842,1.,Strength*.84));
    }

    const FColor Snow=Dye(0xe4f0ff),BlueSnow=Dye(0xa6bdd7),Slate=Dye(0x465b77),Gold=Dye(0xffad29),Rust=Dye(0xd35223);
    void Drum(FBatch& B,V C,V W,V D,V H,FColor Ink,int32 Faces=14)
    {
        const V Nrm=H.GetSafeNormal();
        for(int32 I=0;I<Faces;++I)
        {
            const double A=Tau*I/Faces,Beta=Tau*(I+1)/Faces;
            const V P=W*FMath::Cos(A)+D*FMath::Sin(A),Q=W*FMath::Cos(Beta)+D*FMath::Sin(Beta);
            B.Quad(C+P,C+Q,C+Q+H,C+P+H,Ink);
            const uint32 K=B.Add(C+H,Nrm,Ink);
            B.Add(C+P+H,Nrm,Ink);B.Add(C+Q+H,Nrm,Ink);
            B.ProcIndexBuffer.Append({K,K+2,K+1});
        }
    }
    void LampPair(FBatch& Pole,FBatch& Core,FBatch& Halo,V P,V R,double Size)
    {
        const V A=Z^R;
        Pole.Box(P,Z*(.155*Size),A*(.23*Size),R*(.91*Size),Iron);
        for(double Mirror:{-1.,1.})
        {
            const V L=P+R*(.44*Mirror*Size)-Z*(.165*Size);
            Core.Box(L,A*(.242*Size),R*(.32*Size),Z*(.135*Size),Hot);
            Flare(Halo,L,R,1.62*Size,.465);
            Flare(Halo,L,A,1.58*Size,.355);
        }
    }


    #include "CRPolarSummits.inl"

    void Night(FSite& S)
    {
        FBatch Sky,Rays,Stars,Range;
        // A below-horizon rose strip, a small waxing moon and two pleated
        // auroral veils. The emissive mesh has no per-frame CPU animation.
        constexpr int32 M=256;
        constexpr double Elev[]={-.32,.01,.067,.129,.19,.25,.32,.5,.75,1.14,1.57075};
        constexpr uint32 Hue[]={0x416380,0x7197b1,0x97bece,0x6799b3,0x3e7796,0x226382,0x145677,0x114461,0x103452,0x0d293e,0x11223a};
        for(int32 J=0;J<UE_ARRAY_COUNT(Elev);++J)for(int32 I=0;I<=M;++I)
        {
            const double A=Tau*I/M,E=Elev[J];
            const V D(FMath::Cos(A)*FMath::Cos(E),FMath::Sin(A)*FMath::Cos(E),FMath::Sin(E));
            const double Dawn=FMath::Pow(Sat(.5+.5*FMath::Cos(A-.39)),4.);
            const FColor C=Mix(Dye(Hue[J]),Dye(0xffbf93),(.18+.64*Dawn)*(1.-Smooth(.037,.195,E)));
            const uint32 K=Sky.Add(D*3900.,-D,C);
            if(J&&I)Sky.Ring(M,K);
        }
        for(int32 Curtain=0;Curtain<2;++Curtain)
        {
            const double Shift=Curtain*1.36;
            constexpr int32 Q=1024;
            for(int32 I=0;I<=Q;++I)
            {
                const double A=Tau*I/Q,B=A+Shift;
                const double Base=.141+.082*FMath::Sin(3.*B)+.023*FMath::Sin(7.*B+.3)+.011*FMath::Cos(12.*B)+.097*Curtain;
                const double Ruffle=FMath::Sin(B*35.+FMath::Cos(B*18.)*2.)+.5*FMath::Cos(B*71.);
                const double Fringe=FMath::Sin(B*119.)+.55*FMath::Sin(B*307.);
                const double Grade=Sat(.50+.42*FMath::Cos(B*4.+.72)+.14*Ruffle+.08*Fringe);
                const V D(FMath::Cos(A),FMath::Sin(A),0.);
                constexpr double T[]={-.027,-.004,.0,.012,.046,.09,.16,.28};
                constexpr double Gain[]={.0,.22,.71,.67,.40,.19,.078,.0};
                for(int32 J=0;J<UE_ARRAY_COUNT(T);++J)
                {
                    const double H=T[J],R=1760.+Curtain*300.+62.*Ruffle;
                    const V P=D*R+Z*(R*(Base+.008*Ruffle+.002*Fringe+H*(1.+.22*Fringe)))+X*(H*430.);
                    const FColor Colour=Mix(Dye(0x12d8cf),Dye(Curtain?0x8446cf:0x2050d0),Smooth(-.013,.16,H)+.17*Curtain);
                    FColor HueAlpha=Colour;
                    HueAlpha.A=uint8(255.*Gain[J]*Grade*(Curtain?.135:.26));
                    const uint32 K=Rays.Add(P,-D,HueAlpha);
                    if(I&&J)Rays.Ring(7,K);
                }
            }
        }
        for(int32 I=0;I<900;++I)
        {
            const double A=S.Rand(0,Tau),E=S.Rand(.12,1.42),Size=S.Rand(.77,3.54);
            const V D(FMath::Cos(A),FMath::Sin(A),0.);
            Stars.Face((D*FMath::Cos(E)+Z*FMath::Sin(E))*3000.,(Z^D)*Size,Z*Size,Dye(0xc8e5ff,1.,S.Rand(.18,.95)));
        }
        const V Moon=V(1.,-.43,.221).GetSafeNormal()*1680.,MR=(Z^Moon).GetSafeNormal();
        Stars.Face(Moon,MR*92.,Z*92.,Dye(0x89bfff,1.,.32));
        for(int32 I=0;I<32;++I)
        {
            const double A=Tau*I/32.,B=Tau*(I+1)/32.;
            const uint32 K=Sky.Add(Moon,-X,Dye(0xe5faff));
            for(double T:{A,B})Sky.Add(Moon+(MR*FMath::Cos(T)+Z*FMath::Sin(T))*19.,-X,Dye(0xa8daff));
            Sky.ProcIndexBuffer.Append({K,K+2,K+1});
        }
        // Breaks in the close skyline reveal a pair of receding blue
        // mountain chains behind the six individual glacier basins.
        for(int32 J=0;J<2;++J)
        {
            const double R=1490.-J*486.;
            const FColor Top=Dye(J==0?0xa9cbe9:(J==1?0x7b9ac6:0x607fa6));
            const FColor Foot=Dye(J==0?0x203e6e:(J==1?0x132c51:0x0f213a));
            for(int32 I=0;I<=768;++I)
            {
                const double A=Tau*I/768.,B=A+J*1.72;
                const V D(FMath::Cos(A),FMath::Sin(A),0.);
                const double ValleyAngle=B+.051*FMath::Sin(5.*B+J)+.013*FMath::Sin(12.*B+.5*J);
                const double Crest=FMath::Abs(FMath::Sin((3.+J)*ValleyAngle-.3))+.42*FMath::Abs(FMath::Sin(11.*ValleyAngle+.4))+.19*FMath::Abs(FMath::Sin(24.*B))+.052*FMath::Sin(107.*B)+.023*FMath::Sin(223.*B);
                const double Saddle=.051*FMath::Abs(FMath::Sin(44.*ValleyAngle-.82))+.024*FMath::Cos(132.*B);
                const double Shoulder=.081*FMath::Cos(20.*B+1.68*FMath::Sin(7.*B))+.038*FMath::Cos(58.*B-.55)+.014*FMath::Cos(139.*B);
                const double CrestForm=1.23-.51*Crest-Saddle+Shoulder;
                const double Cornice=Smooth(.88,1.08,CrestForm);
                const double Crag=.024*FMath::Cos(64.*B+.64*FMath::Sin(11.*B))+.023*FMath::Sin(28.*B-.83*J);
                const double Height=(.165-.035*J)*R*FMath::Max(.16,CrestForm-Cornice*.084+Crag);
                // The distant silhouettes depend on azimuth, not on the
                // number of vertical rows. Use the triangles at road level.
                constexpr int32 Layers=13;
                for(int32 K=0;K<=Layers;++K)
                {
                    const double F=double(K)/Layers;
                    // Keep the summit above its own gullies. Oblique bands
                    // run down to the sea like wind-scoured snow channels.
                    const double Fold=B+.051*(1.-F)*FMath::Cos(8.*B+J);
                    const double Rib=FMath::Cos(33.*Fold+1.4*F)+.37*FMath::Sin(71.*Fold+F*3.);
                    const double FaceSlope=FMath::Cos(53.*Fold-1.6*F)+.47*FMath::Cos(129.*Fold+3.1*F);
                    const double Shelf=FMath::Cos(19.*F+5.*FMath::Sin(9.*B)+.9*FaceSlope);
                    // Build narrow fluted rock faces along the hanging valleys.
                    // Dark rock breaks through the snow in bands with an
                    // irregular sawtooth upper edge, never at the apex.
                    const double Joint=Fold+.0042*FMath::Cos(12.*F+9.*B);
                    const double Line=.48*FMath::Cos(57.*Joint)+.325*FMath::Sin(113.*Joint+J)
                        +.175*FMath::Cos(243.*Joint+.8*F);
                    const double Ramp=Smooth(.24,.54,F)*(1.-Smooth(.78,.96,F));
                    const double FaceDepth=Ramp*Smooth(-.32,.68,Line+.29*Rib);
                    const double Terrace=F+.026*FMath::Sin(11.*Fold)+.084*Line;
                    const double Folded=Smooth(.28,.55,Terrace)*(1.-Smooth(.756,.85,Terrace));
                    const double Cut=.078*FMath::Cos(12.*B+1.41*F)+.045*Rib+.014*FaceSlope
                        +.008*Shelf-.056*FaceDepth-.016*Ramp*Line;
                    const double Spur=.15*Rib+.064*FaceSlope+.035*Shelf;
                    const V P=D*(R*(.80+.20*F+Cut))+
                        Z*((F+F*(1.-F)*Spur+.031*FaceDepth+.026*Line*F)*Height-16.*(1.-F));
                    const double Slopes=FMath::Sin(33.*Fold+1.4*F)+.32*FMath::Cos(119.*Fold-3.*F);
                    const double Chute=Smooth(-.48,.61,.56*FaceSlope-.61*Rib-.37*Shelf);
                    const double Frost=Smooth(.31,.77,F-.14*Slopes-.054*J+.074*FMath::Cos(177.*Fold-9.*F));
                    const double Shade=.116+.17*Slopes+.069*Rib+.085*Shelf
                        +Frost*(.37+.19*Rib+.49*Chute)+.195*Chute*Smooth(.17,.56,F);
                    // Fractured bands run down from the ridge line. A broken
                    // snowline exposes steeper faces of the same formation.
                    const double SnowLip=Smooth(.19,.62,F-.049*Shelf-.072*FaceSlope);
                    const double Spine=Smooth(.1,.74,.46*Rib+.49*Slopes-.27*Shelf-.078*FMath::Sin(216.*Fold+F*10.));
                    const double RockFace=FMath::Clamp(.32+.45*Spine+.14*Rib,.0,1.);
                    const FColor Wind=Mix(Foot,Top,Shade*.81+.061*SnowLip);
                    const FColor Cliffs=Mix(Dye(0x1e3048),Dye(0x647792),RockFace);
                    const double Faces=Smooth(-.24,.44,Line+.27*Rib+.13*FaceSlope);
                    const FColor Flutes=Mix(Dye(0x152338),Dye(0x516684),.41+Line-.21*Rib);
                    const FColor FaceInk=Mix(Wind,Cliffs,SnowLip*(1.-Spine)*Smooth(.09,.49,F)*.81);
                    const uint32 Vtx=Range.Add(P,-D,Mix(FaceInk,Flutes,Folded*Faces));
                    if(I&&K)Range.Ring(Layers,Vtx);
                }
            }
        }
        S.Submit(Sky,TEXT("Decal"));S.Submit(Rays,TEXT("Glow"));S.Submit(Stars,TEXT("Glow"),32);
        PolarAlpine::Peaks(Range);
        CRMountainUV::Scree(Range,54.);
        S.Submit(Range,TEXT("CourseRidge"));
    }


    #include "CRPolarDetail.inl"

    // Periodic ridges sampled in azimuth, with snow deposited mainly on
    // shelves, a lighter upper limit and blue, deeply furrowed granite below.
    V Coast(int32 I,int32 J)
    {
        const double A=Tau*I/1024.,H=J/24.;
        const double Branch=H+.066*FMath::Sin(17.*A);
        const double Spur=.11*FMath::Sin(13.*A-.7)+.09*FMath::Sin(21.*A)+.19*FMath::Cos(4.*A);
        const double Angle=A+.039*H*FMath::Sin(19.*A)+.04*H;
        const double Run=327.+H*121.+Spur*79.+12.*FMath::Sin(47.*Angle+H*.7)
            +4.1*FMath::Cos(135.*Angle)+2.2*FMath::Cos(291.*Angle+8.*H);
        const double Surge=1.-FMath::Abs(FMath::Sin(A*6.+.23));
        const double Channel=A+.018*(1.-H)*FMath::Cos(18.*A);
        const double Rib=6.8*FMath::Cos(42.*Channel)+3.5*FMath::Sin(91.*Channel+.86)+1.4*FMath::Sin(223.*Channel);
        // Broad hanging valleys under a line of hard, broken spurs. Short
        // folds fan out towards the shore and become snow-filled gullies.
        const double SpurBand=FMath::Cos(17.*Channel-1.6*H)+.46*FMath::Cos(38.*Channel+.68);
        const double Shelf=FMath::Sin(18.*H+4.31*FMath::Cos(8.*Channel)+SpurBand);
        const double Peak=25.+88.*Surge+Spur*49.+15.*FMath::Cos(21.*A-.24)+1.2*Rib+6.6*SpurBand;
        const double Radius=FMath::Max(281.,Run+Rib*.83-6.3*SpurBand+3.26*Shelf);
        const double Wash=FMath::Sin(34.*H+4.*FMath::Sin(12.*A))+1.21*FMath::Sin(196.*A+Branch*8.);
        const V C(FMath::Cos(A),FMath::Sin(A),0.);
        return C*Radius+Z*(-4.+(FMath::Max(16.,Peak)*(1.-.61*Smooth(.936,.992,FMath::Cos(A+1.919)))+5.)*H+Wash*.72+
                           H*(1.-H)*(28.*SpurBand+11.*Shelf));
    }
    void Coastline(FSite& S)
    {
        for(int32 Part=0;Part<8;++Part)
        {
            FBatch Granite,Haze,Snowline,Seracs;
            PolarDetail::FStand Pines(&S.Forest);
            PolarDetail::Inlets(Granite,Snowline,Part);
            PolarDetail::Foothills(Snowline,Pines,Part);
            // Continuous submerged foothills behind the shelves. Where a
            // ridge folds back on itself, a low waterline camera should see
            // dark stone between the spurs rather than the horizon.
            V LastRidge=V::ZeroVector,LastFoot=V::ZeroVector;
            for(int32 I=0;I<=128;++I)
            {
                const int32 Index=Part*128+I;
                const double A=Tau*Index/1024.;
                const V Ridge=Coast(Index,7);
                const V Foot=V(FMath::Cos(A),FMath::Sin(A),0.)*(Coast(Index,0).Size2D()+3.)-Z*10.;
                if(I){
                    Granite.Quad(LastFoot,LastRidge,Ridge,Foot,Dye(0x243b59));
                }
                LastRidge=Ridge;LastFoot=Foot;
            }
            for(int32 I=0;I<=128;++I)
            {
                const int32 Index=Part*128+I;
                const double A=Tau*Index/1024.;
                for(int32 J=0;J<25;++J)
                {
                    const V P=Coast(Index,J);
                    const V Tangent=Coast(Index+1,J)-Coast(Index-1,J);
                    const V Up=Coast(Index,J+1)-Coast(Index,J-1);
                    const V Normal=(Up^Tangent).GetSafeNormal(1.e-8,Z);
                    const double Dust=.19*FMath::Cos(A*127.+J*.45)+.27*FMath::Sin(A*43.-J*.26);
                    const double Frost=Smooth(.025,.73,Normal.Z-.43+J*.024+Dust);
                    const FColor Col=Mix(Dye(0x304163),Dye(0xc8e0f9),Frost);
                    const uint32 K=Granite.Add(P,Normal,Col);
                    if(I&&J)Granite.Ring(24,K);
                    if(I==128||J<4||P.Z<3.7||Normal.Z<.14||S.Rand(0,1.)>.159)continue;
                    const double Height=S.Rand(6.,19.);
                    if((Index*19+J*37)%9>4||J>18)continue;
                    PolarDetail::ForestPine(Pines,P-Z*1.1,Height,Index*1.32+J*7.56);
                }
                if(I%13==0)
                {
                    const V P=Coast(Index,3);
                    Haze.Face(P*.935+Z*S.Rand(2.,11.),(Z^P).GetSafeNormal()*S.Rand(22.,71.),Z*S.Rand(2.,6.),Dye(0x7595c2,1.,S.Rand(.034,.091)));
                }
            }
            // The higher ledges form groups along the grain of each ridge.
            // Independent analytic sampling keeps decoration out of the
            // random stream used by subsequent port scenery.
            for(int32 I=3;I<128;I+=8)
            {
                const int32 Index=Part*128+I;
                const double Seed=Index*3.661;
                const int32 Row=9+int32(5.1+5.*FMath::Cos(Seed));
                const V Spine=Coast(Index,Row);
                if(Spine.Z<18.)continue;
                const V Out=-Spine.GetSafeNormal2D();
                const V Along=Z^Out;
                const double Size=.79+.254*FMath::Sin(Seed);
                const double Width=(9.35+Spine.Z*.089)*Size;
                const double Relief=(7.+.412*Spine.Z)*(.925+.178*FMath::Sin(Seed*1.93));
                PolarDetail::SpurWall(Granite,Snowline,Spine-Z*(Relief*.51),Out,Width,Relief,Seed);
                if(I%3!=0)
                    PolarDetail::SpurWall(Granite,Snowline,Spine+Along*(Width*.96)+Out*(Width*.38)-Z*(Relief*.62),
                                          Out,Width*.48,Relief*.79,Seed+1.94);
            }
            PolarAlpine::Cirques(Granite,Snowline,Seracs,Part);
            S.Submit(Seracs,TEXT("CircuitFloe"),0);
            CRMountainUV::Strata(Granite,19.);
            CRMountainUV::Scree(Snowline,7.);
            S.Submit(Granite,TEXT("CircuitRock"),9);
            S.Submit(Snowline,TEXT("CircuitSnow"),0);
            Pines.SubmitTo(S,548.f);
            S.Submit(Haze,TEXT("Fade"),8);
        }
    }


    // Faceted calving fronts meet the reflective fjord at a blue waterline.
    #include "CRPolarShoreArt.inl"

    void Floe(FBatch& B,FSite& S,V P,double Width,double Depth,double H,int32 M)
    {
        const double Angle=S.Rand(0,Tau);
        const double Phase=S.Rand(-.35,.35)*17.1;
        // Preserve the shared layout stream. Each rejected silhouette used
        // to consume M individual radii before the next decoration.
        for(int I=0;I<M;++I)S.Rand(.84,1.08);
        if(!PolarShoreArt::Offshore(P,1.16*FMath::Max(Width,Depth)))return;
        PolarShoreArt::Pan(B,P,Width,Depth,H,M,Angle,Phase);
    }
    void Sea(FSite& S)
    {
        FBatch Waves,Ice;
        for(int32 I=0;I<=80;++I)
        {
            const double A=I*14.-560.;
            for(int32 J=0;J<=80;++J)
            {
                const double B=J*14.-560.;
                const uint32 K=Waves.Add(V(B,A,.03*FMath::Sin(B*.3-A*.2)),Z,FColor::White,B-760.,A*.74+20.);
                if(I&&J)Waves.Ring(80,K,true);
            }
        }
        // Match the material swell envelope without altering the water level
        // used for physics. The deck, jump and breakable ice stay separate.
        Waves.SectionLocalBox=Waves.SectionLocalBox.ExpandBy(FVector(0,0,10.));
        // Drift ice is clear of the hull and the ramp entry.
        for(int32 I=0;I<540;++I)
        {
            const double T=S.Rand(.0,1.),Width=S.Rand(.7,4.6);
            const int32 Sign=I%3?-1:1;
            const V Q=At(T,Sign*S.Rand(18.,Sign<0?150.:55.));
            if(Q.Y<-144.&&Q.Y> -196.&&Q.X> -12.&&Q.X<178.)continue;
            if(Sign>0&&T>.138&&T<.31)continue;
            if(Sign>0&&Q.Y<54.&&Q.X< -150.)continue;
            const V P(Q.X,Q.Y,0);
            Floe(Ice,S,P,Width,Width*S.Rand(.38,.93),S.Rand(.18,.92),6);
        }
        // Preserve the deterministic layout stream. Highlights now belong
        // to the wave shader, without a second full-screen plane or sprites.
        for(int32 I=0;I<480*5;++I)S.Seed.GetFraction();
        PolarShoreArt::Wake(Ice);
        S.Submit(Waves,TEXT("CircuitHarbour"));S.Submit(Ice,TEXT("CircuitFloe"),0,430.f);
    }

    #include "CRIcebreaker.inl"

    void IceField(FSite& S)
    {
        FBatch Chips[3],Foam[3];
        for(int32 I=0;I<285;++I)
        {
            const double T=S.Rand(.143,.304);
            const int32 Group=I%3;
            const double W=S.Rand(.31,I<128?2.13:3.98);
            const double H=S.Rand(.14,.81),Side=S.Rand(38.6+W*1.35,I<128?51.:76.);
            const V P=At(T,Side);
            const V C(P.X,P.Y,0.);
            const V F=Rotation(T*LengthCM).Vector().GetSafeNormal2D(),R=Z^F;
            Floe(Chips[Group],S,C,W,W*S.Rand(.58,1.14),H,11);
            const V Tide=F*(2.1*W);
            Foam[Group].Face(C+Z*.107,Tide,R*(W*1.94),Dye(0x21a0d4,1.,S.Rand(.2,.48)));
            for(int32 J=0;J<6;++J)
            {
                const double A=S.Rand(0,Tau);
                const V D=V(FMath::Cos(A),FMath::Sin(A),0.);
                const V Q=C+D*(W*S.Rand(1.05,1.23))+Z*.11;
                Foam[Group].Face(Q,(Z^D)*S.Rand(.11,.72),D*S.Rand(.05,.17),Dye(0xa7fbff,1.,S.Rand(.37,.84)));
            }
        }
        // Three independently moving groups, one shared low-frequency timer.
        // None of these meshes have physical collision on the landing strip.
        TArray<TWeakObjectPtr<UProceduralMeshComponent>> Floes;
        for(int32 Group=0;Group<3;++Group)
        {
            Floes.Add(S.Submit(Chips[Group],TEXT("CircuitFloe"),10,270.f,false,true));
            Floes.Add(S.Submit(Foam[Group],TEXT("RiverSpindrift"),0,260.f,false,true));
        }
        // Discard the old glint draws without moving seeded scenery.
        for(int32 I=0;I<17*41*5+3*490*5;++I)S.Seed.GetFraction();
        if(UWorld* W=S.Owner->GetWorld())
        {
            FTimerHandle Timer;
            W->GetTimerManager().SetTimer(Timer,FTimerDelegate::CreateWeakLambda(S.Owner,[Floes,W]()
            {
                const double Clock=W->GetTimeSeconds();
                for(int32 I=0;I<Floes.Num();++I)
                {
                    if(auto* M=Floes[I].Get())
                    {
                        const double T=Clock*.55+(I/2)*1.63;
                        M->SetRelativeLocation(V(12.*FMath::Sin(T*.67),28.*FMath::Cos(T),4.4*FMath::Sin(T*2.7)));
                    }
                }
            }),.089f,true);
        }
    }


    void IceShore(FSite& S)
    {
        FBatch Rind,Rocks,Caps;
        PolarShoreArt::Shelf(Rind,Caps);
        FCRScannedRock IceWall(FCRScannedRock::EType::Ice);
        FCRScannedRock ShelfRock(FCRScannedRock::EType::Basalt);
        FCRScannedRock ShelfSnow(FCRScannedRock::EType::Drift);
        PolarDetail::FStand Firs(&S.Forest);
        // The breakable cells occupy 12.26 to 36.8 m. Follow the main quay
        // face closely on the inside. Higher ledges are entirely offshore.
        for(int32 I=0;I<15;++I)
        {
            const double T=.192+I*.00554;
            const V F=Rotation(T*LengthCM).Vector().GetSafeNormal2D(),R=Z^F;
            const double Seed=1.77+I*4.181;
            const double W=.53+.42*FMath::Sin(Seed);
            const V RightEdge=At(T,43.32+2.67*W);
            const V Shelf=V(RightEdge.X,RightEdge.Y,0.);
            // The tide shelf extends continuously along the island.
            // Its isolated pans are separated from the breakable cells.
            if(T<.261)
            {
                const V Divider=At(T,12.427);
                const V Root=V(Divider.X,Divider.Y,1.071);
                PolarDetail::GlacierLip(Rind,Root,F,R,4.21,.244,.44+.69*W,Seed+2.);
            }
            if(I==0||I%3==2)continue;
            const double Size=.86+.36*W;
            const V Bank=Shelf+R*(5.+2.*W);
            PolarShoreArt::Granite(Rocks,Caps,Bank,F,8.35,6.53,4.12*Size,Seed);
            const V Front=Bank-R*4.77+F*(2.67*FMath::Sin(Seed));
            // The tide shelf is outside the breakable surface. The actual
            // keel is submerged; avoid stacking ice boxes on the water.
            if(!IceWall.Add((Front-R*.81-Z*.73)*100.,-F,
                {784.+318.*W,352.+68.*W,326.+170.*W},12.*FMath::Cos(Seed)))
                PolarShoreArt::Granite(Rocks,Caps,Front,F,3.44+1.36*W,2.24+W,
                                       2.82+1.58*W,Seed+.624);
            if(I%3==0)
            {
                // Tumbled granite and a second bank of snow, behind the
                // breakable route. Stagger the crown to break up the skyline.
                PolarShoreArt::Granite(Rocks,Caps,Bank+R*9.67,F,7.38*Size,6.21,6.7+4.8*W,Seed+.273);
                PolarShoreArt::Granite(Rocks,Caps,Bank+R*4.2+F*3.1,F,5.31,4.76,6.41*Size,Seed+.71);
                PolarShoreArt::Granite(Rocks,Caps,Bank+R*2.7-F*4.5,F,4.49,4.44,4.8*Size,Seed+1.05);
                for(int32 K=0;K<5;++K)
                {
                    const V P=Bank-R*(5.2+.63*FMath::Cos(Seed+K))+F*(K*3.01-6.02);
                    const double Radius=1.73+.77*FMath::Cos(K*4.02+Seed);
                    PolarDetail::Outcrop(Rocks,Caps,P,F,Radius*1.38,Radius,Radius*1.15,Seed+K*1.23,false);
                }
                PolarDetail::Spruce(Firs,Bank-Z*.39+Z*(3.25*Size),5.41+4.1*W,Seed);
                // Two clusters above the roots of the existing boulders.
                // Keep all crowns behind the lip of the breakable route.
                for(int32 J=0;J<6;++J)
                {
                    const double Phase=Seed+J*2.398;
                    const V Shoulder=Bank+(J<3?R*4.2+F*3.1:R*2.7-F*4.5);
                    const V Base=Shoulder+F*(2.14*FMath::Cos(Phase))+R*(1.73*FMath::Sin(Phase))
                        +Z*((J<3?4.92:3.58)*Size);
                    const double TreeHeight=6.4+2.72*FMath::Sin(Phase*1.43);
                    if(J==1)PolarDetail::Spruce(Firs,Base,TreeHeight,Phase);
                    else PolarDetail::ForestPine(Firs,Base,TreeHeight,Phase);
                }
            }
            if(I%2==1)
            {
                const V Outer=At(T,-36.);
                const V Toe=V(Outer.X,Outer.Y,0.);
                if(ShelfRock.Add((Toe-Z*2.)*100.,F,{2110.,1530.,190.+834.*Size},9.*FMath::Sin(Seed)))
                    ShelfSnow.Add((Toe+Z*(5.72*Size))*100.,F,{1890.,1270.,315.*Size},4.*W);
                else PolarShoreArt::Granite(Rocks,Caps,Toe,F,11.4,8.4,9.*Size,Seed+4.1);
                PolarDetail::SpurWall(Rocks,Caps,Toe-R*12.,R,9.84,11.+8.5*W,Seed+2.);
                PolarDetail::Outcrop(Rocks,Caps,Toe+F*7.-R*5.,F,10.,8.,8.64*Size,Seed+1.,false);
                PolarDetail::ForestPine(Firs,Toe+F*7.-R*5.+Z*(7.16*Size),6.53+2.64*W,Seed+3.1);
                PolarDetail::Spruce(Firs,Toe+Z*(8.1*Size),8.+4.*W,Seed+3.);
                for(int32 J=0;J<9;++J)
                {
                    const double Phase=Seed*5.2+J*2.34;
                    const V Root=Toe+F*(5.17+FMath::Cos(Phase)*4.76)-R*(4.75+FMath::Sin(Phase)*3.11)
                        +Z*(5.61*Size);
                    PolarDetail::ForestPine(Firs,Root,8.52+3.46*FMath::Sin(3.47*Phase),Phase);
                }
                for(int32 J=0;J<4;++J)
                {
                    const V Root=Toe+F*(J*3.1-4.9)+R*(4.+.91*J)+Z*(4.38*Size);
                    PolarDetail::Spruce(Firs,Root,9.+4.*FMath::Sin(J*.91+Seed),Seed+J*1.52);
                }
            }
        }
        IceWall.Install(S.Owner);ShelfRock.Install(S.Owner);ShelfSnow.Install(S.Owner);
        CRMountainUV::Strata(Rocks,9.);CRMountainUV::Scree(Caps,5.);
        S.Submit(Rind,TEXT("CircuitFloe"),0,285.f);
        S.Submit(Rocks,TEXT("CircuitRock"),9,395.f);
        S.Submit(Caps,TEXT("CircuitSnow"),0,395.f);
        Firs.SubmitTo(S,292.f);
    }

    // Dockside slewing crane. Local coordinates are in metres, F along the
    // quay and -R towards the harbour. The line falls from the actual sheave
    // at the end of a raked lattice jib onto the travelling hook block.
    void LoadingCrane(FSite& S,V Base,V F,double Size)
    {
        FBatch Frame,Cables,Windows,Glow,Stripe;
        const V R=Z^F;
        const FColor Yellow=Dye(0xe89425),Edge=Dye(0xffc448),Crimson=Dye(0xba3726),Gear=Dye(0x263346);
        auto K=[&](double A,double B,double H){return Base+(F*A+R*B+Z*H)*Size;};
        auto Girder=[&](V A,V B,double Width){Frame.Beam(A,B,Width*Size,Width*Size,Yellow);};
        auto Line=[&](V A,V B){Cables.Beam(A,B,.15*Size,.15*Size,Gear);};
        auto Block=[&](V P,double A,double B,double H,FColor Tone,double Radius){
            PolarDetail::Rounded(Frame,P,F*(A*Size),R*(B*Size),Z*(H*Size),Radius*Size,Tone);};
        auto Reel=[&](V P,double Radius,double Half){
            const double W=Half*Size,D=Radius*Size;
            PolarDetail::Post(Frame,P-F*W,P+F*W,D,D,Gear);
            for(double Side:{-1.,1.})
            {
                const V A=F*Side,Q=P+A*(W-.15*D);
                Drum(Frame,Q,R*(1.12*D),Z*(1.12*D*Side),A*(D*.234),Yellow,16);
                Drum(Frame,Q+A*(D*.23),R*(.842*D),Z*(.842*D*Side),A*(D*.137),Slate,14);
                Drum(Frame,Q+A*(D*.36),R*(.41*D),Z*(.41*D*Side),A*(D*.23),Edge,10);
                Drum(Frame,Q+A*(D*.58),R*(.22*D),Z*(.22*D*Side),A*(D*.084),Iron,8);
            }
        };
        // Powered bogies and tapered legs, seated on a pair of steel rails.
        for(double Side:{-1.,1.})
        {
            Frame.Beam(K(-13.,Side*6.28,.116),K(13.,Side*6.28,.116),.526*Size,.254*Size,Iron);
            for(double End:{-1.,1.})
            {
                const V P=K(Side*7.9,End*6.28,1.77);
                Block(P,3.54,1.77,1.014,Gear,.54);
                Block(P+Z*(.89*Size),3.29,1.73,.348,Edge,.471);
                Block(P+Z*(1.263*Size),3.337,1.776,.14,Snow,.477);
                PolarDetail::Casting(Frame,P+R*(End*1.806*Size)+Z*(.283*Size),F*(3.46*Size),Z*(1.182*Size),
                    R*(.17*Size),.74*Size,Yellow);
                for(double D:{-1.,1.})
                {
                    const V Hub=P+F*(D*1.92*Size)+R*(1.938*End*Size)-Z*(.37*Size);
                    Drum(Frame,Hub,F*(1.16*Size),Z*(-1.16*End*Size),R*(End*.184*Size),Gear,16);
                    Drum(Frame,Hub+R*(End*.173*Size),F*(.866*Size),Z*(-.866*End*Size),R*(End*.132*Size),Steel,14);
                    Drum(Frame,Hub+R*(End*.291*Size),F*(.661*Size),Z*(-.661*End*Size),R*(End*.096*Size),Yellow,14);
                    Drum(Frame,Hub+R*(End*.381*Size),F*(.283*Size),Z*(-.283*End*Size),R*(End*.103*Size),Gear,10);
                }
                const V Stop=P+F*(Side*3.59*Size)-Z*(Size*.429);
                PolarDetail::Rounded(Frame,Stop,R*(1.88*Size),Z*(1.12*Size),F*(.285*Size),.223*Size,Stone);
                Stripe.Face(Stop+F*(Side*.294*Size),R*(1.61*Size),Z*(.82*Size),FColor::White);
                const V Top=K(Side*5.87,End*4.28,13.07);
                Frame.Beam(P,Top,2.966*Size,2.939*Size,Yellow);
                Frame.Beam(P+(Top-P)*.16,P+(Top-P)*.224,3.257*Size,3.233*Size,Crimson);
                Frame.Beam(P+(Top-P)*.881,Top,3.34*Size,3.33*Size,Gear);
                for(double Rail:{-1.,1.})
                {
                    const V Trim=R*(End*1.506*Size)+F*(Rail*1.422*Size);
                    Girder(P+(Top-P)*.227+Trim,P+(Top-P)*.884+Trim,.206);
                    for(double Lift:{.266,.833})
                    {
                        const V Pin=P+(Top-P)*Lift+Trim;
                        Drum(Cables,Pin,F*(.125*Size),Z*(-End*.125*Size),R*(End*.145*Size),Iron,6);
                    }
                }
                Girder(K(6.52*Side,5.17*End,8.35),K(2.82*Side,1.97*End,12.86),.84);
            }
            Girder(K(6.09*Side,5.34,11.91),K(6.09*Side,-5.34,11.91),1.81);
            Girder(K(6.09,4.76*Side,11.91),K(-6.09,4.76*Side,11.91),1.81);
            const V Deck=K(Side*8.46,0.,13.366);
            for(double Height:{.81,1.67})
                Girder(Deck-R*(6.37*Size)+Z*(Height*Size),Deck+R*(6.37*Size)+Z*(Height*Size),.132);
            for(int32 I=-3;I<=3;++I)
                Girder(Deck+R*(I*2.08*Size),Deck+R*(I*2.08*Size)+Z*(1.67*Size),.096);
            for(double End:{-1.,1.})
            {
                const V Lamp=K(Side*7.16,End*6.39,11.88);
                LampPair(Frame,Windows,Glow,Lamp,F,Size*.851);
            }
        }
        // Access stair hangs along the outside leg. Treads, guardrails
        // and both stringers share the landing's two endpoints.
        for(double Side:{-1.,1.})
        {
            const V Foot=K(Side*10.01,-7.21,3.007);
            const V Head=K(Side*10.01,4.76,13.53);
            const V Rise=Head-Foot;
            Block(Foot-R*(.838*Size),1.482,1.064,.153,Iron,.241);
            Block(Head-F*(Side*.736*Size)+R*(.76*Size),2.01,1.066,.153,Yellow,.18);
            for(double EdgeSign:{-1.,1.})
            {
                const V TrackOffset=F*(EdgeSign*1.172*Size);
                const V Start=Foot+TrackOffset,End=Head+TrackOffset;
                Girder(Start,End,.275);
                for(double Ht:{.908,1.69})
                {
                    const V Raise=Z*(Ht*Size);
                    Girder(Start+Raise,End+Raise,.11);
                    Girder(End+Raise,End+Raise+R*(1.65*Size),.11);
                    Girder(Start+Raise,Start+Raise-R*(1.691*Size),.11);
                }
                for(int32 I=0;I<=6;++I)
                {
                    const V Upright=Start+Rise*(I/6.);
                    Girder(Upright,Upright+Z*(1.69*Size),.102);
                }
                for(const V& RailEnd:{Start-R*(1.691*Size),End+R*(1.65*Size)})
                    Girder(RailEnd,RailEnd+Z*(1.69*Size),.122);
            }
            for(int32 I=1;I<19;++I)
            {
                const V Tread=Foot+Rise*(I/19.);
                Cables.Box(Tread,F*(1.164*Size),R*(.329*Size),Z*(.069*Size),Stone);
                Cables.Box(Tread-R*(.33*Size),F*(1.18*Size),R*(.047*Size),Z*(.085*Size),Edge);
            }
            for(double Offset:{-1.,1.})
            {
                const V P=K(Offset*2.9,6.52*Side,11.882);
                LampPair(Frame,Windows,Glow,P,F,Size*.821);
                Frame.Beam(P,P+Z*(.719*Size),Size*.202,Size*.256,Gear);
            }
        }
        Block(K(0,0,12.96),8.83,6.83,.572,Yellow,.872);
        for(double End:{-1.,1.})
        {
            for(double Height:{14.1,14.95})Girder(K(-8.33,End*6.32,Height),K(8.33,End*6.32,Height),.098);
            for(int32 I=-3;I<=3;++I)
                Girder(K(I*2.31,End*6.32,13.44),K(I*2.31,End*6.32,14.95),.12);
        }
        Drum(Frame,K(0,0,13.51),F*(5.4*Size),R*(5.4*Size),Z*(1.47*Size),Gear,20);
        Drum(Frame,K(0,0,14.1),F*(5.55*Size),R*(5.55*Size),Z*(.227*Size),Steel,20);
        Block(K(0,2.38,15.77),6.02,9.23,.846,Yellow,.64);
        // Counterweight and exposed cable winch behind the glasshouse.
        Block(K(0,7.88,18.05),5.87,3.55,1.56,Crimson,.71);
        Block(K(0,7.88,19.587),5.9,3.6,.18,Steel,.69);
        Reel(K(0.,6.08,22.26),2.56,4.85);
        for(int32 I=-7;I<=7;++I)
        {
            const V A=K(.551*I,6.08,22.26);
            PolarDetail::Post(Cables,A,A+F*(.174*Size),2.628*Size,2.628*Size,Steel);
        }
        for(double Side:{-1.,1.})
        {
            Girder(K(Side*4.15,5.98,18.14),K(Side*4.15,5.98,22.57),.715);
            Girder(K(Side*3.37,3.14,16.2),K(Side*2.72,1.66,35.18),.939);
            Girder(K(Side*3.37,-2.14,16.2),K(Side*2.72,1.66,35.18),.843);
            for(int32 I=0;I<5;++I)
            {
                const double T=I*.2;
                const V A=K(Side*(3.37-.65*T),FMath::Lerp(I%2?3.14:-2.14,1.66,T),16.2+18.98*T);
                const V B=K(Side*(3.37-.65*(T+.2)),FMath::Lerp(I%2?-2.14:3.14,1.66,T+.2),16.2+18.98*(T+.2));
                Girder(A,B,.372);
                Girder(A,A-F*(2.*Side*(3.37-.65*T)*Size),.304);
            }
            Line(K(Side*2.54,1.71,35.47),K(Side*1.52,-53.68,44.97));
            Line(K(Side*2.56,1.71,35.12),K(Side*2.31,-34.53,39.19));
            // Service platform and upper sheave cap.
            Block(K(Side*2.67,1.64,35.98),1.122,1.31,.284,Snow,.55);
            Block(K(Side*5.91,7.36,20.042),.804,3.87,.184,Snow,.32);
        }
        Reel(K(0.,1.66,34.99),1.03,3.21);
        // Angled cabin projects in front of the side platform. Smoky glass
        // uses the same metal batch, with warm reflections along the lintel.
        PolarDetail::Casting(Frame,K(0,-6.37,17.4),F*(3.98*Size),Z*(1.106*Size),R*(3.18*Size),.604*Size,Yellow);
        PolarDetail::Rounded(Frame,K(0,-6.85,18.43),F*(3.983*Size),R*(3.338*Size),Z*(.141*Size),.487*Size,Gear);
        Block(K(0,-6.64,20.355),3.73,3.147,1.96,Gear,.424);
        PolarDetail::Casting(Frame,K(0,-6.95,22.51),F*(4.098*Size),R*(3.71*Size),Z*(.324*Size),.654*Size,Yellow);
        Block(K(0,-6.95,22.924),4.226,3.84,.182,Snow,.521);
        for(double Mirror:{-1.,1.})
        {
            const V Front=K(4.67*Mirror,-10.66,16.702);
            Girder(Front,Front+Z*(Size*1.41),.132);
            for(double Level:{.767,1.422})
                Girder(Front+Z*(Size*Level),K(0.,-10.66,16.702+Level),.105);
            Block(K(Mirror*3.508,-6.553,23.068),.745,3.23,.177,Snow,.525);
        }
        Block(K(0.,-10.172,16.66),4.778,.612,.154,Iron,.33);
        const V GlassUp=(Z*1.611-R*.263)*Size;
        for(int32 I=-1;I<=1;++I)
        {
            const V Pane=K(2.253*I,-10.124,20.357);
            PolarDetail::Pane(Windows,Pane,F*(1.037*Size),GlassUp,Dye(0xffac54,.521),Dye(0x233d58));
            Frame.Face(Pane-GlassUp*.767-R*(.046*Size),F*(1.041*Size),GlassUp*.15,Yellow);
        }
        for(double Side:{-1.,1.})
        {
            const V DeckSide=K(Side*4.144,-6.84,16.684);
            Frame.Box(DeckSide,F*(.632*Size),R*(3.897*Size),Z*(.133*Size),Iron);
            for(double Ht:{.771,1.416})
                Girder(DeckSide+F*(Side*.523*Size)+Z*(Ht*Size)-R*(3.81*Size),
                       DeckSide+F*(Side*.523*Size)+Z*(Ht*Size)+R*(3.81*Size),.107);
            for(int32 I=-2;I<=2;++I)
            {
                const V P=DeckSide+F*(Side*.523*Size)+R*(1.901*I*Size);
                Girder(P,P+Z*(1.429*Size),.096);
            }
            for(double Rail:{1.13,3.47})Girder(K(Side*Rail,-9.821,18.37),K(Side*Rail,-10.49,22.28),.138);
            for(int32 I=-1;I<=1;++I)
            {
                const V Pane=K(3.766*Side,-6.68+I*1.78,20.35);
                PolarDetail::Pane(Windows,Pane,R*(.807*Side*Size),Z*(1.604*Size),Dye(0xffad5b,.474),Dye(0x273652));
                Frame.Face(Pane-Z*(1.118*Size)+F*(Side*.02*Size),R*(.801*Size),Z*(.295*Size),Gear);
            }
            Frame.Quad(K(Side*3.48,-9.826,18.35),K(Side*3.48,-10.486,22.26),
                       K(Side*3.74,-9.167,22.29),K(Side*3.74,-9.167,18.34),Gold);
        }
        // Tapered open truss above the cabin. The load stays clear of the
        // main route. The return strand travels over the upper pulley.
        auto Jib=[&](double Side,double U,double Level)
        {
            return K(Side*(3.46-1.446*U),.33-54.33*U,21.786+20.245*U+(4.5-1.77*U)*Level);
        };
        for(double Side:{-1.,1.})
        {
            for(double Height:{0.,1.})Girder(Jib(Side,0.,Height),Jib(Side,1.,Height),.636);
            for(int32 I=0;I<16;++I)
            {
                const double U=I/16.;
                Girder(Jib(Side,U,I%2),Jib(Side,U+.0625,1-I%2),.317);
                if(I%2==0&&Side>0.)Girder(Jib(Side,U,0.),Jib(-Side,U,0.),.277);
            }
            Line(K(1.47*Side,6.39,24.82),K(1.47*Side,1.8,35.82));
            Line(K(1.47*Side,1.8,35.82),K(1.47*Side,-54.,45.33));
            for(double Offset:{-1.,1.})
                Line(K(1.44*Side,-54.+Offset*1.91,43.66),K(.97*Side,-54.+Offset*1.13,16.48));
            for(int32 J=0;J<6;++J)
            {
                const double U=.077+J*.164;
                const V A=Jib(Side,U,1.)+Z*(.353*Size);
                const V B=Jib(Side,U+.094+.032*FMath::Cos(1.6*J),1.)+Z*(.336*Size);
                Frame.Beam(A,B,.693*Size,.194*Size,Snow);
            }
        }
        Reel(K(0.,-54.,43.25),2.061,2.748);
        PolarDetail::Casting(Frame,K(0.,-54.,15.21),R*(1.925*Size),Z*(1.693*Size),F*(1.621*Size),.467*Size,Yellow);
        PolarDetail::Post(Frame,K(0.,-54.,13.39),K(0.,-54.,13.79),.812*Size,.921*Size,Steel);
        for(double Side:{-1.,1.})
        {
            Stripe.Face(K(Side*1.633,-54.,15.21),R*(1.53*Size),Z*(1.596*Size),FColor::White);
            Stripe.Face(K(0.,-54.+Side*1.942,15.21),F*(1.23*Size),Z*(1.59*Size),FColor::White);
        }
        PolarDetail::Post(Frame,K(0.,-54.,12.816),K(0.,-54.,13.592),.597*Size,.522*Size,Gear);
        V Hook[17];
        Hook[0]=K(0.,-54.,13.175);
        for(int32 I=1;I<=16;++I)
        {
            const double A=(I-1)*.321;
            Hook[I]=K(0.,-54.-1.284*FMath::Sin(A),11.665+1.314*FMath::Cos(A));
        }
        PolarDetail::Tube(Frame,Hook,F,.398*Size,Crimson,14);
        Cables.Beam(Hook[1]+R*(.339*Size),Hook[16]+Z*(.107*Size),.133*Size,.202*Size,Steel);
        PolarDetail::Post(Frame,Hook[16],Hook[16]+Z*(.712*Size)-R*(.32*Size),.376*Size,.044*Size,Crimson);
        S.Submit(Frame,TEXT("CircuitSteel"),0,0,true);S.Submit(Cables,TEXT("CircuitSteel"),0,342.f);
        S.Submit(Windows,TEXT("CircuitGlass"),0,339.f);S.Submit(Stripe,TEXT("Surface"),26,292.f);
        S.Submit(Glow,TEXT("Glow"),32,231.f);
    }
    void Terminal(FSite& S)
    {
        FBatch Dock,Freight,Corrugated,Roof,Glass,Glow,Fixtures,SnowCap;
        // Stevedore yard on the inside of the starting straight. A lower
        // working apron reaches the bollards on the seaward side.
        Dock.Box(V(1.,-61.,.9),X*126.,Y*41.,Z*5.,Iron);
        Dock.Box(V(22.,-125.,.9),X*113.,Y*3.,Z*5.05,Slate);
        Dock.Box(V(-123.,1.,.9),X*48.,Y*51.,Z*5.,Iron);
        // Equipment is placed only on exposed faces of the two aprons.
        // Leave the raised subgrade, the race deck and the slip lane clear.
        FCRScannedRock Spools(FCRScannedRock::EType::Spool),Pallets(FCRScannedRock::EType::Pallet),Drums(FCRScannedRock::EType::Drum);
        auto ApronEdge=[&](V A,V B,int32 Bays){
            const V Along=(B-A).GetSafeNormal();
            const V Out=Along^Z;
            const double Width=(B-A).Size()/Bays;
            const V Lip=A+Z*5.9;
            Dock.Beam(Lip+Out*.04-Z*.41,Lip+(B-A)+Out*.04-Z*.41,.75,.73,Stone);
            Dock.Beam(A+Z*.16+Out*.07,B+Z*.16+Out*.07,.42,.49,Dye(0x243849));
            for(int32 I=0;I<Bays;I++){
                const V P=Lip+Along*(Width*(I+.5));
                const bool Ladder=I%7==2;
                const V Pad=P+Out*.22-Z*3.1;
                Dock.Box(Pad,Along*(.495*Width),Out*.15,Z*2.52,I%3?Slate:Dye(0x526581));
                Dock.Box(P+Out*.31-Z*.15,Along*(.495*Width),Out*.27,Z*.15,Steel);
                Dock.Box(P+Out*.34-Z*5.14,Along*(.495*Width),Out*.065,Z*.34,Dye(0x293f4b));
                if(!Ladder&&I%5==1){
                    const V Foot=(P-Out*2.15)*100.;
                    Pallets.Add(Foot,Along,{139.,97.,19.},-4.);
                    Spools.Add(Foot+Z*18.,Along,{107.,80.,107.},9.);
                    Drums.Add(Foot+Along*134.,Along,{61.,61.,105.},13.*I);
                }
                if(!Ladder){
                    const V Foot=Pad+Out*.153;
                    PolarDetail::Rounded(Fixtures,Foot,Along*.69,Z*2.37,Out*.21,.19,Iron);
                    for(double Side:{-1.,1.}){
                        PolarDetail::Rounded(Fixtures,Foot+Out*.289+Along*(Side*.288),Along*.16,Z*2.11,Out*.188,.09,Dark);
                    }
                    Dock.Box(Foot+Out*.49+Z*1.63,Along*.51,Out*.042,Z*.134,Gold);
                    if(I%3==0){
                        const V Bollard=P-Out*1.13;
                        PolarDetail::Rounded(Fixtures,Bollard+Z*.104,Along*.8,Out*.61,Z*.118,.16,Steel);
                        for(double Sign:{-1.,1.}){
                            const V K=Bollard+Along*(Sign*.385);
                            Drum(Fixtures,K+Z*.22,X*.266,Y*.266,Z*.62,Gold,12);
                            Drum(Fixtures,K+Z*.84,X*.326,Y*.326,Z*.113,Iron,12);
                            Drum(Roof,K+Z*.95,X*.301,Y*.301,Z*.061,Snow,12);
                        }
                    }
                }else{
                    const V Top=P+Out*.834;
                    for(double Sign:{-1.,1.}){
                        const V Q=Top+Along*(Sign*.522);
                        const V Bend[]={Q-Z*5.87,Q+Z*.79,Q+Z*.99-Out*.106,Q+Z*1.07-Out*.319,
                            Q+Z*1.07-Out*.88,Q+Z*.986-Out*1.05,Q+Z*.79-Out*1.176,Q-Out*1.176};
                        PolarDetail::Tube(Fixtures,Bend,Along,.083,Gold,7);
                        for(double H:{-1.6,-4.31})Fixtures.Beam(Q+Z*H,Q+Z*H-Out*.55,.122,.11,Steel);
                    }
                    for(int32 StepIndex=1;StepIndex<15;++StepIndex)
                        Fixtures.Beam(Top-Z*(.406*StepIndex)-Along*.52,Top-Z*(.406*StepIndex)+Along*.52,.094,.1,Gold);
                }
            }
        };
        ApronEdge(V(127.,-20.,0.),V(-74.,-20.,0.),24);
        ApronEdge(V(127.,-101.,0.),V(127.,-20.,0.),10);
        ApronEdge(V(-75.,-19.,0.),V(-75.,52.,0.),8);
        Pallets.Install(S.Owner,16500.f);Spools.Install(S.Owner,16500.f);Drums.Install(S.Owner,16500.f);
        LoadingCrane(S,V(9.,-80.,5.9),X,1.);
        LoadingCrane(S,V(88.,-73.,5.9),X,.88);
        LoadingCrane(S,V(-135.,-23.,5.9),Y,.84);
        const uint32 Paint[]={0x05799a,0xc3362a,0x356fa5,0xb74a32,0xc97f2e,0x008283,0x953644};
        for(int32 I=0;I<12;++I)
        {
            const double A=-106.+I*18.6;
            if((A> -11.&&A<26.)||(A>67.&&A<103.))continue;
            for(int32 Stack=0;Stack<4;++Stack)
            {
                const int32 Count=1+((I*7+Stack*12+I*Stack)%3);
                for(int32 J=0;J<Count;++J)
                {
                    const V C(A,-88.+Stack*4.74,7.57+J*3.34);
                    const FColor Ink=Dye(Paint[(I+J*3+Stack*2)%7]);
                    Freight.Box(C,X*7.57,Y*1.92,Z*1.65,Ink);
                    Corrugated.Face(C-Y*1.948,X*7.25,Z*1.46,Ink);
                    for(double Sign:{-1.,1.})
                    {
                        Freight.Beam(C+Y*(1.93*Sign)-X*7.43-Z*1.62,C+Y*(1.93*Sign)-X*7.43+Z*1.62,.135,.14,Steel);
                        Freight.Beam(C+Y*(1.42*Sign)-X*7.65-Z*1.52,C+Y*(1.42*Sign)-X*7.65+Z*1.52,.083,.086,Stone);
                        Freight.Beam(C-X*7.65+Y*(1.72*Sign)+Z*1.56,C-X*7.65-Y*(1.72*Sign)+Z*1.56,.082,.08,Iron);
                    }
                    if(Stack==0||J>=1)
                    {
                        // Folded edge rails, corner castings and white
                        // serial plates on the road-facing containers.
                        for(double End:{-1.,1.})
                        {
                            const V Edge=C-Y*1.985+Z*(End*1.49);
                            Freight.Box(Edge,X*7.5,Y*.081,Z*.084,Iron);
                            for(double Side:{-1.,1.})
                                Freight.Box(Edge+X*(Side*7.36),X*.216,Y*.102,Z*.178,Steel);
                        }
                        for(int32 Rib=-8;Rib<=8;++Rib)
                            Freight.Box(C-Y*1.979+X*(Rib*.80),X*.061,Y*.071,Z*1.36,Mix(Iron,Ink,.76));
                        const V Plate=C-Y*2.076+X*5.71+Z*.68;
                        Freight.Box(Plate,X*.98,Y*.045,Z*.34,BlueSnow);
                        for(int32 Bar=0;Bar<6;++Bar)
                            Freight.Box(Plate+X*(-.74+Bar*.29)-Y*.051,X*(Bar%2?.089:.046),Y*.024,Z*.214,Slate);
                    }
                    if(J==Count-1)Roof.Box(C+Z*1.68,X*7.62,Y*1.94,Z*.093,Snow);
                }
            }
        }
        auto Shed=[&](V Base,V F,double Len,double Width,double H)
        {
            const V R=Z^F;
            const double Half=Width+.79,Rise=Width*.714;
            // The bay doors open onto a recessed, lit loading floor. Retain
            // solid end walls around the aperture and a deep rear wall.
            Dock.Box(Base+Z*(H*.5),F*(Len-6.82),R*Width,Z*(H*.5),Slate);
            for(double Side:{-1.,1.})
            {
                Dock.Box(Base+R*(Side*(Width-.324))+Z*(H*.5),F*Len,R*.324,Z*(H*.5),Slate);
                const V BayEnd=Base+F*(Side*Len);
                for(double Jamb:{-1.,1.})
                    Dock.Box(BayEnd+R*(Jamb*.723*Width)-F*(Side*3.42)+Z*(H*.5),
                             F*3.42,R*(Width*.277),Z*(H*.5),Slate);
                Dock.Box(BayEnd-F*(Side*3.42)+Z*(H*.857),F*3.42,R*(Width*.451),Z*(H*.143),Iron);
            }
            const V Crest=Base+Z*(H+Rise);
            // The metal shell and the overhanging snow crown share their
            // profile. The lip thickens between the ribs and at the gutters.
            constexpr int32 Arcs=20;
            const int32 Bays=FMath::Max(5,FMath::RoundToInt(Len*.24));
            auto Vault=[&](double Run,int32 I,double Offset)
            {
                const double A=Tau*.5*I/Arcs;
                return Base+F*Run-R*((Half+Offset)*FMath::Cos(A))+Z*(H+(Rise+Offset)*FMath::Sin(A));
            };
            // Curved lead-coloured roof backed by overlapping metal ribs,
            // with a windblown blanket above the bare lower quarter.
            for(int32 I=0;I<Arcs;++I)
            {
                const FColor Ink=I%2?Dye(0x424e65):Dye(0x4a5870);
                Dock.Quad(Vault(-Len-.78,I,.0),Vault(-Len-.78,I+1,.0),
                          Vault(Len+.78,I+1,.0),Vault(Len+.78,I,.0),Ink);
            }
            for(int32 J=0;J<=Bays*4;++J)
            {
                const double Run=(Len+.78)*(J/(2.*Bays)-1.);
                const double Slip=.265+.019*FMath::Cos(.38*Run)+.016*FMath::Sin(1.37*Run);
                const double Lip=.78+.133*FMath::Cos(.31*Run)+.079*FMath::Sin(.82*Run);
                const bool Rim=J==0||J==Bays*4;
                for(int32 I=0;I<=Arcs;++I)
                {
                    const double U=double(I)/Arcs;
                    const double Q=FMath::Min(U,1.-U);
                    const double Angle=Tau*.5*U;
                    const double Drift=Smooth(FMath::Max(.151,Slip-.096),Slip+.098,Q);
                    const double Depth=Rim?.597:(.106+Lip*Drift);
                    const V P=Vault(Run,I,Depth);
                    const V Normal=(Z*(Half*FMath::Sin(Angle))-R*(Rise*FMath::Cos(Angle))).GetSafeNormal();
                    const uint32 K=SnowCap.Add(P,Normal,Mix(BlueSnow,Snow,.62+.45*FMath::Sin(Angle)));
                    if(I&&J&&I>=4&&I<=17)SnowCap.Ring(Arcs,K,true);
                }
                for(int32 I:{3,17})
                {
                    const V P=Vault(Run,I,Rim?.597:.106);
                    if(J)
                    {
                        const double PrevRun=Run-(Len+.78)/(Bays*2.);
                        const V Prev=Vault(PrevRun,I,J==1?.597:.106);
                        const V EndP=Vault(Run,I,.306)-Z*(.53+.253*FMath::Cos(Run*1.16));
                        const V EndQ=Vault(PrevRun,I,.306)-Z*(.53+.253*FMath::Cos(PrevRun*1.16));
                        Roof.Quad(P,Prev,EndQ,EndP,BlueSnow);
                        Roof.Quad(EndP,EndQ,EndQ+R*(I==3?.984:-.984),EndP+R*(I==3?.984:-.984),BlueSnow);
                    }
                }
            }
            for(int32 J=-Bays;J<=Bays;++J)
            {
                const double D=J*Len/Bays;
                for(double EdgeSign:{-1.,1.})
                {
                    V Profile[6];
                    for(int32 I=0;I<6;++I)Profile[I]=Vault(D,EdgeSign>0?I:Arcs-I,.034);
                    PolarDetail::Tube(Dock,Profile,F,.119,Iron,6);
                }
            }
            for(int32 Stack=-1;Stack<=1;++Stack)
            {
                const V Outlet=Crest+F*(Stack*Len*.61);
                Drum(Fixtures,Outlet-Z*.86,F*1.12,R*1.12,Z*2.6,Steel,10);
                Drum(Fixtures,Outlet+Z*1.61,F*1.24,R*1.24,Z*.286,Dark,10);
                Drum(Fixtures,Outlet+Z*1.92,F*1.39,R*1.39,Z*.268,Iron,10);
                PolarDetail::Post(Roof,Outlet+Z*2.176,Outlet+Z*2.49,1.42,.823,Snow);
                Drum(Roof,Outlet+Z*2.473,F*.842,R*.842,Z*.05,Snow,10);
            }
            for(double Sign:{-1.,1.})
            {
                const V Outside=R*Sign,End=F*Sign;
                const V Wall=Base+Outside*Width;
                const V Facade=Base+End*Len;
                const V Eave=Wall+Z*H+Outside*.79;
                Dock.Beam(Eave-F*(Len+.86),Eave+F*(Len+.86),.84,.77,Iron);
                Roof.Box(Eave+Outside*.43+Z*.13,F*(Len+.784),R*.18,Z*.265,BlueSnow);
                // Closed half-ellipse with contrasting structural ribs,
                // reveal and fascia. Keep the snow edge visible from below.
                V Rib[Arcs+1];
                for(int32 I=0;I<=Arcs;++I)
                {
                    Rib[I]=Vault(Sign*(Len+.89),I,-.19);
                    if(!I)continue;
                    const int32 A=Sign>0.?I:I-1,B=Sign>0.?I-1:I;
                    const V P=Vault(Sign*Len,A,0.),Q=Vault(Sign*Len,B,0.);
                    const uint32 Fan=Dock.Add(Facade+Z*H,End,Iron);
                    Dock.Add(P,End,Slate);Dock.Add(Q,End,Slate);
                    Dock.ProcIndexBuffer.Append({Fan,Fan+2,Fan+1});
                    Dock.Quad(Q,P,P+End*.839,Q+End*.839,Iron);
                    const V Sill=Vault(Sign*(Len+.78),A,.597),Lintel=Vault(Sign*(Len+.78),B,.597);
                    Roof.Quad(Sill,Lintel,Q+End*.78,P+End*.78,BlueSnow);
                }
                PolarDetail::Tube(Dock,Rib,F,.337,Steel,8);
                for(double WingSide:{-1.,1.})
                    Corrugated.Face(Facade+End*.021+R*(WingSide*.723*Width)+Z*(H*.5),
                                    R*(Width*.269),Z*(H*.485),Dye(0x4981a6));
                Dock.Box(Facade+End*.171+Z*H,F*.319,R*Half,Z*.307,Iron);
                // Blue standing seams run up the gable. The taller
                // opening below has a warm truss-lit interior.
                for(int32 I=-16;I<=16;++I)
                {
                    const double U=I/17.;
                    const double Head=Rise*FMath::Sqrt(1.-U*U);
                    const V Foot=Facade+End*.186+R*(Width*U)+Z*H;
                    Dock.Box(Foot+Z*(Head*.489),R*(Width*.0297),F*.106,Z*(Head*.49),Dye(0x346281));
                    Dock.Box(Foot+Z*(Head*.479)+End*.135,R*.052,F*.065,Z*(Head*.477),Dye(0x6387a6));
                    const V Lip=Foot+Z*Head+End*.899;
                    const double Drip=.34+1.794*FMath::Square(FMath::Cos(1.73*I+.552*Len));
                    PolarDetail::Post(Roof,Lip-Z*Drip,Lip+Z*.46,.018,.173,BlueSnow);
                    Drum(Roof,Lip+Z*.236,F*.36,R*.612,Z*.217,Snow,7);
                }
                const V Bay=Facade+End*.46+Z*(H+.456*Rise);
                Flare(Glow,Bay+End*.921,R,5.25,.236);
                const V Door=Facade+End*.161+Z*(H*.861);
                const V Walk=Facade+End*1.14+Z*(H*.807);
                Dock.Box(Walk,R*(Width*.518),F*1.12,Z*.16,Iron);
                Roof.Box(Walk+Z*.227,R*(Width*.522),F*1.14,Z*.145,Snow);
                for(int32 I=-8;I<=8;++I)
                {
                    const V Lip=Walk+R*(I*.992)+End*1.061;
                    PolarDetail::Post(Roof,Lip-Z*(.59+.478*FMath::Cos(2.42*I)),Lip+Z*.263,.014,.134,BlueSnow);
                }
                for(double Side:{-1.,1.})
                {
                    const V Chimney=Base+F*(Sign*Len*.637)+R*(Side*Width*.307)+Z*(H+Rise*.63);
                    Drum(Fixtures,Chimney,F*.64,R*.64,Z*(Rise*.48+1.6),Steel,14);
                    Drum(Fixtures,Chimney+Z*(Rise*.48+1.5),F*.82,R*.82,Z*.31,Iron,14);
                    Drum(Roof,Chimney+Z*(Rise*.48+1.793),F*.81,R*.81,Z*.119,Snow,14);
                }
                Corrugated.Face(Door,R*(Width*.449),Z*(H*.137),Dye(0x386883));
                for(int32 Slat=0;Slat<=7;++Slat)
                    Fixtures.Face(Door+End*.036+Z*(H*(Slat*.031-.109)),R*(Width*.442),Z*.052,Iron);
                for(int32 Strut=-3;Strut<=3;++Strut)
                {
                    const V Hinge=Facade-End*1.07+Z*(H*.713)+R*(Strut*Width*.12);
                    Fixtures.Beam(Hinge,Hinge+R*(Width*.12)-Z*(H*.096),.146,.167,Steel);
                    Fixtures.Beam(Hinge,Hinge-R*(Width*.12)-Z*(H*.096),.146,.167,Steel);
                }
                const V Back=Facade-End*6.71;
                Dock.Face(Back+Z*(H*.31),R*(Width*.451),Z*(H*.31),Dye(0x594337));
                Dock.Box(Facade-End*1.46+Z*.057,R*(Width*.455),F*5.61,Z*.066,Steel);
                for(double Side:{-1.,1.})
                {
                    const V L=Facade-End*1.85+R*(Width*.241*Side)+Z*(H*.612);
                    LampPair(Fixtures,Glass,Glow,L,R,1.116);
                    Fixtures.Beam(L,L+Z*(H*.2),.198,.214,Iron);
                    Glow.Face(L-Z*(H*.612)+Z*.144,F*4.52,R*2.7,Dye(0xffaa40,1.,.51));
                    for(int32 Pack=0;Pack<2;++Pack)
                    {
                        const V Cargo=Back+End*1.42+R*(Side*(Width*.31-Pack*2.36))+Z*.995;
                        Fixtures.Box(Cargo,F*1.046,R*1.1,Z*.932,Pack?Iron:Dye(0x906039));
                        Fixtures.Box(Cargo+Z*.86,F*1.083,R*1.12,Z*.104,Stone);
                    }
                }
                for(double Jamb:{-1.,1.})
                {
                    const V Pillar=Facade+End*.29+R*(Width*.46*Jamb);
                    Dock.Box(Pillar+Z*(H*.4),F*.32,R*.373,Z*(H*.4),Iron);
                    Dock.Box(Pillar+Z*1.37,F*.366,R*.426,Z*1.37,Gold);
                    for(double Mark:{.63,1.44,2.25})
                        Dock.Box(Pillar+Z*Mark,F*.39,R*.43,Z*.145,Dark);
                    const V Wing=Facade+End*.183+R*(Width*.728*Jamb);
                    Dock.Box(Wing+Z*1.67,F*.145,R*(Width*.239),Z*1.67,Dye(0x30546c));
                    Dock.Box(Wing+Z*.426,F*.24,R*(Width*.241),Z*.423,Stone);
                    const V Brace=Facade+End*.621+R*(Width*.914*Jamb);
                    const V Shoulder=Brace-Z*.32-R*(1.16*Jamb);
                    Dock.Beam(Shoulder+R*(1.96*Jamb),Shoulder+Z*(H+.73)-R*(1.04*Jamb),.97,.882,Iron);
                    for(double Lift:{.0,H*.453})for(double Diagonal:{-1.,1.})
                        Dock.Beam(Wing+End*.324+Z*(Lift+2.01)+R*(Diagonal*Width*.181),
                                  Wing+End*.324+Z*(Lift+H*.61)-R*(Diagonal*Width*.181),.296,.313,Iron);
                    const V BasePad=Wing+End*1.41;
                    PolarDetail::Rounded(Fixtures,BasePad+Z*.339,F*1.928,R*(Width*.244),Z*.346,.23,Stone);
                    for(double Pin:{-1.,1.})
                    {
                        const V Shoe=BasePad+R*(Pin*Width*.158);
                        PolarDetail::Post(Fixtures,Shoe+Z*.641,Shoe+Z*3.644,1.076,.705,Stone);
                        Drum(Fixtures,Shoe+Z*3.64,F*.726,R*.726,Z*.204,BlueSnow,8);
                    }
                    const V Moor=BasePad+End*1.11;
                    Drum(Fixtures,Moor+Z*.652,F*.71,R*.71,Z*.246,Iron,12);
                    Drum(Fixtures,Moor+Z*.874,F*.421,R*.421,Z*1.041,Gold,12);
                    Drum(Fixtures,Moor+Z*1.902,F*.739,R*.739,Z*.274,Gold,12);
                    Drum(Roof,Moor+Z*2.166,F*.688,R*.688,Z*.1,Snow,12);
                    PolarDetail::Outcrop(Roof,Roof,BasePad+R*(Jamb*1.221)+Z*.661,R,1.37,.982,.662,Jamb*4.,true);
                }
                Dock.Box(Facade+End*.763+Z*(H*.79),F*.853,R*(Width*.532),Z*.239,Iron);
                Roof.Box(Facade+End*.763+Z*(H*.79+.291),F*.912,R*(Width*.538),Z*.146,Snow);
                const V Pendant=Facade+End*1.37+Z*(H+.449*Rise);
                Fixtures.Beam(Pendant+Z*.64,Pendant+Z*(.132*Rise)-End*1.232,.139,.153,Iron);
                PolarDetail::Post(Fixtures,Pendant,Pendant+Z*.731,1.179,.341,Iron);
                Drum(Glass,Pendant+Z*.028,R*.867,F*.867,-Z*.104,Hot,16);
                Flare(Glow,Pendant-Z*.22,R,2.77,.572);
                for(double Mirror:{-1.,1.})
                {
                    const V Crate=Facade+End*4.116+R*(Width*.774*Mirror);
                    PolarDetail::Rounded(Freight,Crate+Z*1.03,F*1.138,R*1.14,Z*1.025,.105,Dye(0x916343));
                    for(double Brace:{-1.,1.})
                    {
                        Freight.Beam(Crate+End*1.171+R*(Brace*1.01),Crate+End*1.171-R*(Brace*1.01)+Z*2.046,
                                     .131,.133,Dye(0xc39560));
                        Freight.Beam(Crate+R*(Brace*.782)+End*1.152,Crate+R*(Brace*.782)+End*1.152+Z*2.046,
                                     .113,.14,Iron);
                    }
                    Roof.Box(Crate+Z*2.072,F*1.119,R*1.132,Z*.107,Snow);
                }
                for(int32 I=-4;I<=4;++I)
                    Fixtures.Face(Facade+End*3.677+Z*.141+R*(I*Width*.096),
                                  F*.284+R*.269,R*(Width*.033),Gold);
                const double Pitch=2.*Len/Bays;
                Dock.Box(Wall+Outside*.147+Z*1.46,F*Len,R*.122,Z*1.46,Dye(0x30546c));
                Dock.Box(Wall+Outside*.235+Z*.36,F*Len,R*.154,Z*.36,Stone);
                for(int32 I=0;I<Bays*3;++I)
                {
                    const V Lip=Eave+F*(Pitch*(I+.31)/3.-Len)+Outside*.688;
                    const double Drip=1.14+.892*FMath::Cos(I*6.743);
                    PolarDetail::Post(Roof,Lip-Z*Drip,Lip+Z*.176,.012,.124,Snow);
                }
                for(int32 I=0;I<=Bays;++I)
                {
                    const V Leg=Wall+F*(Pitch*I-Len)+Outside*.38;
                    Fixtures.Beam(Leg+Outside*.945,Leg+Z*H,FMath::Max(.339,Pitch*.059),.634,Steel);
                    PolarDetail::Post(Fixtures,Leg+Outside*.881,Leg+Outside*.821+Z*1.939,.682,.51,Stone);
                    if(I%3==0)PolarDetail::Outcrop(Roof,Roof,Leg+Outside*.582,F,2.54,.998,.911,7.63*I,true);
                    Fixtures.Box(Leg+Z*.81,F*.37,R*.513,Z*.81,Iron);
                    Fixtures.Beam(Leg+Z*(H-2.67),Leg+Z*H+Outside*.87,.233,.251,Iron);
                    if(I==Bays)break;
                    const V P=Leg+F*(Pitch*.5)-Outside*.307;
                    Corrugated.Face(P+Z*(H*.56),F*(Pitch*.48),Z*(H*.423),Dye(0x518dae));
                    for(int32 Vertical=-3;Vertical<=3;++Vertical)
                        Dock.Box(P+F*(Vertical*.127*Pitch)+Z*((H-2.21)*.5)+Outside*.076,
                                 F*.054,R*.063,Z*((H-2.21)*.5),Dye(0x4c7995));
                    const V Window=P+Outside*.115+Z*(H-3.1);
                    Fixtures.Box(Window,F*(Pitch*.456),R*.096,Z*1.64,Iron);
                    const FColor Warm=I%5==1?Dye(0x7fa8bd):I%3==0?Dye(0xffbc6d):FColor::White;
                    for(int32 Row=0;Row<2;++Row)for(int32 Col=-1;Col<=1;++Col)
                        PolarDetail::Pane(Glass,Window+Outside*.11+F*(Pitch*Col*.29)+Z*(Row*1.48-.74),
                                          F*(-Sign*Pitch*.133),Z*.686,Mix(Warm,Dye(0xffb762),.86),Dye(0xbe652c,.46));
                    const V Lintel=Window+Outside*.11-Z*1.692;
                    Fixtures.Box(Lintel,F*(Pitch*.46),R*.271,Z*.119,Steel);
                    Roof.Box(Lintel+Z*.145,F*(Pitch*.45),R*.291,Z*.082,BlueSnow);
                    if(I%5!=1)Flare(Glow,Window+Outside*.26,F,3.8,.14);
                    if(I%2==0)LampPair(Fixtures,Glass,Glow,P+Outside*.38+Z*5.82,F,.812);
                }
            }
        };
        Shed(V(58.,-43.,5.9),X,54.,17.,15.);
        Shed(V(-60.,-42.,5.9),X,42.,16.,12.);
        Shed(V(-145.,24.,5.9),X,21.,17.,13.);
        S.Submit(Dock,TEXT("CourseConcrete"),0,0,true);
        S.Submit(Freight,TEXT("CircuitSteel"),0,380.f,true);
        CRMountainUV::Scree(Roof,5.);
        S.Submit(Corrugated,TEXT("CircuitSteel"),23,380.f);S.Submit(Roof,TEXT("CircuitSnow"));
        CRMountainUV::Scree(SnowCap,5.);S.Submit(SnowCap,TEXT("CircuitSnow"));
        S.Submit(Fixtures,TEXT("CircuitSteel"));S.Submit(Glass,TEXT("CircuitGlass"));
        S.Submit(Glow,TEXT("Glow"),32);
    }


    void Quays(FSite& S)
    {
        const bool Scanned=S.Owner->ActorHasTag(CRRaceTyreRail::ScanTag);
        FCRStreetLamps Street;
        for(int32 Part=0;Part<12;++Part)
        {
            FBatch Wall,Rail,Reflect,Ice,Glow,Hardware;
            for(int32 I=0;I<40;++I)for(int32 Sign:{-1,1})
            {
                const int32 Index=Part*40+I;
                // The ice rail starts exactly at the outer edge of the
                // road. Match its first and last samples on both joins.
                auto QuayT=[](int32 Station){return Station/480.;};
                const double A=QuayT(Index),B=QuayT(Index+1),T=(A+B)*.5;
                const bool Jump=Sign>0&&Index>=54&&Index<158;
                const bool Slope=Sign<0&&B>.473&&A<.519;
                const V P=At(A,12.26*Sign),Q=At(B,12.26*Sign);
                const V F=(Q-P).GetSafeNormal2D(),R=(Z^F).GetSafeNormal()*double(Sign);
                const double Bend=Sign*((F^Rotation((T+.009)*LengthCM).Vector()).Z);
                const V RA=(P-At(A)).GetSafeNormal2D(),RB=(Q-At(B)).GetSafeNormal2D();
                auto Strip=[&](FBatch& Batch,V L,V U,FColor Colour)
                {
                    // Offset in the two local cross-sections to keep adjacent
                    // segments welded visually through the hairpins.
                    const V AL=P+RA*(R|L)+Z*L.Z,BL=Q+RB*(R|L)+Z*L.Z;
                    const V AU=P+RA*(R|U)+Z*U.Z,BU=Q+RB*(R|U)+Z*U.Z;
                    if(Sign>0)Batch.Quad(AL,BL,BU,AU,Colour);else Batch.Quad(BL,AL,AU,BU,Colour);
                };
                // Face both waterfronts outwards, including the low view
                // across the docks from the ice. Position the toe underwater.
                if(Sign>0)Wall.Quad(P,Q,V(Q.X,Q.Y,-3.),V(P.X,P.Y,-3.),Slate,2.4,1.1);
                else Wall.Quad(Q,P,V(P.X,P.Y,-3.),V(Q.X,Q.Y,-3.),Slate,2.4,1.1);
                // The 17 cm asphalt overhang ends inside the kerb.
                // Keep paint above the highest sampled road vertex on bends.
                if(Jump)continue;
                Strip(Rail,R*.245-Z*.16,R*.245+Z*.046,Iron);
                // Raised apron and inset rubber rub strip, matching the
                // industrial quay fenders. No collider on the visual rail.
                // The race kerb owns the raised slabs. Keep the line inboard
                // of their chamfer instead of painting through the blocks.
                Strip(Rail,-R*1.14+Z*.042,-R*.962+Z*.042,Snow);
                Strip(Rail,-R*.203-Z*.062,-R*.203+Z*.079,Iron);
                Strip(Rail,-R*.203+Z*.079,-R*.153+Z*.19,Steel);
                Strip(Rail,-R*.153+Z*.19,-R*.086+Z*.242,BlueSnow);
                Strip(Rail,-R*.086+Z*.242,R*.234+Z*.242,Stone);
                Strip(Rail,R*.234+Z*.242,R*.245+Z*.046,Slate);
                if(!Scanned&&!CRRaceTyreRail::Bay(CRRaceTyreRail::ETrack::Port,Index,Sign))
                {
                // Folded galvanised W-beam, two slightly rolled lobes and
                // a recessed dark web for the amber reflectors.
                Strip(Rail,R*.17+Z*.42,-R*.051+Z*.459,Slate);
                Strip(Rail,-R*.051+Z*.459,-R*.113+Z*.516,Iron);
                Strip(Rail,-R*.113+Z*.516,-R*.113+Z*.581,Steel);
                Strip(Rail,-R*.113+Z*.581,-R*.052+Z*.641,BlueSnow);
                Strip(Rail,-R*.052+Z*.641,R*.011+Z*.685,Stone);
                Strip(Rail,R*.011+Z*.685,R*.011+Z*.779,Dye(0x293f5a));
                Strip(Rail,R*.011+Z*.779,-R*.097+Z*.866,Slate);
                Strip(Rail,-R*.097+Z*.866,-R*.121+Z*.925,Steel);
                Strip(Rail,-R*.121+Z*.925,-R*.102+Z*.982,BlueSnow);
                Strip(Rail,-R*.102+Z*.982,-R*.055+Z*1.028,Stone);
                Strip(Rail,-R*.055+Z*1.028,R*.17+Z*1.028,BlueSnow);
                Strip(Rail,R*.17+Z*1.028,R*.17+Z*.42,Iron);
                // The flange is below the lower rail, the clamp wraps its
                // centre. Its fasteners belong to the short-range batch.
                PolarDetail::Post(Rail,P+RA*.104+Z*.246,P+RA*.104+Z*.51,.126,.094,Iron);
                Rail.Box(P+RA*.093+Z*.277,F*.175,RA*.135,Z*.037,Steel);
                const V Clamp=P-RA*.079+Z*.726;
                Rail.Box(Clamp,F*.17,RA*.034,Z*.202,Slate);
                for(double Height:{.556,.898})
                {
                    Hardware.Face(P-RA*.119+Z*Height,F*.132,Z*.027,Steel);
                    for(double Side:{-.098,.098})
                        Hardware.Face(P+F*Side-RA*.139+Z*Height,F*.019,Z*.019,BlueSnow);
                }
                if(!Slope){
                    const double Dust=.018+.046*FMath::Square(FMath::Sin(A*Tau*36.+Sign));
                    const double Next=.018+.046*FMath::Square(FMath::Sin(B*Tau*36.+Sign));
                    const V A0=P+RA*.045+Z*(1.027+Dust),B0=Q+RB*.045+Z*(1.027+Next);
                    const V A1=P-RA*.056+Z*1.029,B1=Q-RB*.056+Z*1.029;
                    const V A2=P+RA*.175+Z*1.029,B2=Q+RB*.175+Z*1.029;
                    if(Sign>0){Ice.Quad(A1,B1,B0,A0,BlueSnow);Ice.Quad(A0,B0,B2,A2,Snow);}
                    else{Ice.Quad(B1,A1,A0,B0,BlueSnow);Ice.Quad(B0,A0,A2,B2,Snow);}
                }
                if(Index%2==0)
                {
                    Hardware.Face(Clamp-RA*.039,F*.156,Z*.102,Iron);
                    Reflect.Box(P-RA*.14+Z*.73,F*.126,RA*.022,Z*.064,Hot);
                    Flare(Glow,P-R*.154+Z*.73,R,.61,.74);
                    Flare(Glow,P-R*.156+Z*.73,F,.65,.52);
                }
                }
                if(Slope)continue;
                Strip(Wall,-Z*.046,R*2.88-Z*.127,BlueSnow);
                Strip(Wall,R*2.88-Z*.127,R*3.04-Z*.264,BlueSnow);
                Strip(Wall,R*3.04-Z*.264,R*3.04-Z*.91,Steel);
                Strip(Wall,R*3.04-Z*.91,R*2.86-Z*1.042,Slate);
                Strip(Wall,R*2.86-Z*1.042,-Z*1.12,Iron);
                if(Index%4==0)
                {
                    const V Pier=P+RA*1.79;
                    // Pile cap lies under the fascia. The old rectangular
                    // piers protruded through the walkway by half a metre.
                    PolarDetail::Post(Rail,Pier-Z*(P.Z+1.6),Pier-Z*.81,.80,.62,Slate);
                    PolarDetail::Post(Rail,Pier-Z*1.96,Pier-Z*.953,.629,1.096,Steel);
                    Rail.Beam(P+RA*.11-Z*3.41,P+RA*2.82-Z*.86,.34,.36,Steel);
                    PolarDetail::Post(Rail,Pier-Z*(P.Z-.063),Pier-Z*(P.Z-.42),.826,.817,Iron);
                }
                const V H=P+RA*1.8;
                if(Index%7==0)
                {
                    const bool OnBank=Sign<0&&T>.35&&T<.63;
                    const double Mount=OnBank?1.87:.66;
                    V Lens;
                    if(Street.Place((H+Z*Mount)*100.,-RA,659.-Mount*100.,Lens))
                    {
                        PolarDetail::Post(Rail,H-Z*.38,H+Z*Mount,.356,.309,Stone);
                        Flare(Glow,Lens*.01,F,1.35,.42);
                        Flare(Glow,Lens*.01,RA,1.25,.36);
                    }
                    else PolarDetail::QuayLight(Rail,Reflect,Glow,Hardware,H,F,RA,OnBank);
                    Glow.Face(P-R*1.4+Z*.066,F*5.2,R*1.4,Dye(0xff9f54,1.,.21));
                    for(int32 J=0;J<10;++J)
                    {
                        const V K=P-R*S.Rand(.84,1.96)+F*S.Rand(-2.,2.)+Z*.071;
                        Glow.Face(K,F*S.Rand(.61,2.7),R*S.Rand(.014,.075),Dye(0xffbb60,1.,S.Rand(.19,.44)));
                    }
                }
                if(Index%5==1&&Bend<-.091)
                {
                    // Give the turn sign its own sightline. When both posts
                    // share a station, put the board one bay upstream and
                    // closer to the rail, still behind the colliding face.
                    const int32 Back=Index%7==0?1:0;
                    const double Site=QuayT(Index-Back);
                    const V K=At(Site,Sign*(Back?13.35:13.52))+Z*2.15;
                    PolarDetail::Chevron(Rail,Reflect,Hardware,K,F,RA);
                }
                // Share the crest with the neighbouring section. The quay
                // snow used to leave an open triangular end at every post.
                auto Drift=[&](double U,V CentreLine,V Out){
                    const double Height=.255+.093*FMath::Cos(Tau*27.*U)+.037*FMath::Cos(Tau*103.*U);
                    return CentreLine+Out*1.12+Z*Height;
                };
                const V D0=Drift(A,P,RA),D1=Drift(B,Q,RB);
                const V In0=P+RA*.245-Z*.072,In1=Q+RB*.245-Z*.072;
                const V Out0=P+RA*2.85-Z*.127,Out1=Q+RB*2.85-Z*.127;
                // Close the exposed snow and steel section at an opening.
                if(Sign>0&&(Index==53||Index==158))
                {
                    const V Start=Index==53?Q:P,Axis=Index==53?RB:RA;
                    const V Apex=Index==53?D1:D0;
                    const V From=Start+Axis*.245-Z*.072,To=Start+Axis*2.85-Z*.127;
                    Ice.Quad(From,Apex,To,Start+Axis*1.07-Z*.12,BlueSnow);
                    Wall.Quad(Start-Z*.046,Start+Axis*2.88-Z*.127,Start+Axis*2.86-Z*1.042,Start-Z*1.12,Slate);
                    Wall.Quad(Start+Axis*2.88-Z*.127,Start+Axis*3.04-Z*.264,
                              Start+Axis*3.04-Z*.91,Start+Axis*2.86-Z*1.042,Steel);
                }
                if(Sign>0){Ice.Quad(In0,In1,D1,D0,Snow);Ice.Quad(D0,D1,Out1,Out0,BlueSnow);}
                else{Ice.Quad(In1,In0,D0,D1,Snow);Ice.Quad(D1,D0,Out0,Out1,BlueSnow);}
            }
            S.Submit(Wall,TEXT("CircuitSteel"),25);S.Submit(Rail,TEXT("CircuitSteel"),0,375.f,true);
            S.Submit(Reflect,TEXT("Decal"),0,390.f);S.Submit(Glow,TEXT("Glow"),32,360.f);
            S.Submit(Ice,TEXT("CircuitFloe"),0,275.f);
            S.Submit(Hardware,TEXT("CircuitSteel"),0,122.f);
        }
        Street.Install(S.Owner,37500.f);
    }

    void SnowBank(FSite& S)
    {
        FBatch Bank,Cliff,Glaze;
        FCRScannedRock Vein(FCRScannedRock::EType::Basalt);
        FCRScannedRock Drift(FCRScannedRock::EType::Drift);
        PolarDetail::FStand Trees(&S.Forest),Crowns(&S.Forest);
        V PreviousToe=V::ZeroVector,PreviousSpine=V::ZeroVector;
        V PreviousRock=V::ZeroVector,PreviousSill=V::ZeroVector;
        // The run-out surface is below the descending snow at the avalanche
        // station. Port buildings and lampposts stay clear of that chute.
        constexpr int32 Along=416,Across=38;
        for(int32 I=0;I<=Along;++I)
        {
            const double T=.32+.345*I/Along;
            const double Clear=Smooth(.451,.482,T)*(1.-Smooth(.511,.54,T));
            const double Edge=Smooth(.32,.357,T)*(1.-Smooth(.61,.665,T));
            const V R=(At(T)-At(T,-1.)).GetSafeNormal();
            const V F=R^Z;
            for(int32 J=0;J<=Across;++J)
            {
                const double D=12.35+J*(72./Across);
                const double Jig=FMath::Sin(T*420.+D*.09)+.53*FMath::Cos(T*620.+D*.16);
                const double Base=.684*(D-12.35);
                const double Grade=.705+.114*FMath::Sin(T*155.)+.118*FMath::Cos(T*82.);
                const double Ripples=.96*FMath::Cos(T*283.+D*.086)+.43*FMath::Sin(T*525.-D*.121)
                    +.13*FMath::Sin(T*1024.+D*.17);
                const double Rough=(D-12.35)*Grade+Smooth(12.35,29.,D)*(Ripples+1.62*Jig);
                // The chute uses the same slope as the snow front through
                // its full travel. Above it, recede before adjacent ridges
                // fold together and form a triangular cut visible from ice.
                const double Gullies=FMath::Sin(T*541.+D*.023)+.36*FMath::Cos(T*862.-.14*D);
                const double Shoulder=Smooth(43.,65.,D);
                const double Flank=Smooth(.011,.026,FMath::Abs(T-.496));
                const double SnowLevel=FMath::Lerp(Rough,Base,Clear)
                    +(1.2*Gullies+.51*Jig)*Smooth(13.,31.,D)*FMath::Max(Flank*Clear,Shoulder);
                const double Crest=Smooth(.410,.467,T)*(1.-Smooth(.56,.622,T));
                const double Height=FMath::Lerp(SnowLevel,16.+Gullies*1.53,Crest*Smooth(56.+1.8*Jig,87.,D));
                V P=At(T,-D,Height);
                P.Z=FMath::Lerp(-9.,P.Z,Edge);
                const FColor Colour=Mix(Dye(0x819fc3),Dye(0xf4f8ff),.59+.14*Jig+.13*Gullies+.067*Ripples);
                const uint32 K=Bank.Add(P,Z,Colour);
                if(J&&I)Bank.Ring(Across,K,true);
                // Stitch the submerged skirt to the actual snow vertices.
                if(J==0)
                {
                    const V Rock(P.X,P.Y,-11.);
                    if(I){
                        Cliff.Quad(PreviousToe,P,Rock,PreviousRock,Dye(0x374963));
                    }
                    PreviousToe=P;PreviousRock=Rock;
                }
                else if(J==Across)
                {
                    // This side of the massif is visible from the bend at
                    // both ends. Tuck a sloped, darker buttress into the sea.
                    const V Sill=V(P.X,P.Y,-11.)-R*(4.+.72*Jig);
                    if(I){
                        Cliff.Quad(P,PreviousSpine,PreviousSill,Sill,Slate);
                    }
                    PreviousSpine=P;PreviousSill=Sill;
                }
                // Retain a clear corridor around the avalanche beacons and
                // the entire descent. Scatter ledges in clusters between them.
                if(Flank>.49&&Edge>.34&&P.Z>1.8)
                {
                    const double Seed=I*2.354+J*5.869;
                    const double W=.5+.5*FMath::Sin(Seed+Gullies);
                    // The exposed rock is broader than it is tall and
                    // rooted within the snow. Small talus follows the
                    // downhill grade rather than hanging from the face.
                    if((J==3||J==7||J==14||J==23)&&I%9==(J%9)&&W>.29)
                    {
                        const double Size=(J==3?2.1:J==7?4.65:6.75)*(.60+.5*W);
                        const V Root=P-Z*(.36*Size);
                        if(Vein.Add((Root-Z*(.56*Size))*100.,-F,
                            {Size*261.,Size*151.,Size*(121.+28.*W)},14.*FMath::Sin(Seed)))
                            Drift.Add((Root+Z*(.16*Size))*100.,-F,{Size*210.,Size*127.,Size*48.},5.*W,-21.);
                        else PolarDetail::Outcrop(Cliff,Glaze,Root,F,Size*1.43,Size*.80,Size*(.74+.28*W),Seed,false);
                    }
                    if((J==2||J==5||J==11)&&I%4==(J%4)&&W>.51)
                    {
                        const double Size=.23+.85*W;
                        PolarDetail::Outcrop(Cliff,Glaze,P-Z*(.28*Size),F,Size*1.34,Size*.76,Size*.86,Seed,false);
                    }
                    if(J>2&&J<=19&&((I*7+J*17)%31==0)&&W>.29)
                    {
                        const double Size=(J<5?4.4:7.)*(.44+W);
                        PolarDetail::Spruce(Crowns,P-Z*(.081*Size),Size,Seed);
                    }
                }
                // A few groves flank the snow slide. Keep every tree
                // outside its full descent, warning lights and runoff.
                if(J>=7&&J<=29&&Edge>.61&&FMath::Abs(T-.496)>.032&&P.Z>4.5)
                {
                    const double Seed=I*5.677+J*2.293;
                    const double Copse=.49+.242*FMath::Cos(132.*T+J*.194)+.234*FMath::Sin(237.*T-J*.419);
                    const double Scatter=FMath::Sin(Seed+1.236*FMath::Cos(I+.673*J))*.5+.5;
                    if((I*7+J*17)%31!=0&&(I*11+J*3)%7==J%5&&Scatter<Copse*.59)
                    {
                        const double Size=(6.3+6.6*Copse)*(.73+.281*FMath::Sin(Seed*1.41));
                        if(J<12&&Scatter<.109&&I%3==0)PolarDetail::Spruce(Crowns,P-Z*(Size*.138),Size,Seed);
                        else if(J<17)PolarDetail::ForestPine(Trees,P-Z*(Size*.158),Size,Seed);
                        else PolarDetail::Timber(Trees,P-Z*(Size*.131),Size,Seed);
                    }
                }
                if(J>19&&J<35&&P.Z>5.&&Edge>.62&&S.Rand(0,1.)<.09)
                {
                    const V H=P-Z*4.;
                    const double Size=S.Rand(6.,19.);
                    if((I+J*37)%3==0)PolarDetail::ForestPine(Trees,H+Z*2.,Size,I*4.21+J);
                }
            }
        }
        // Derive the lighting from the actual snow surface before splitting
        // UV charts. Keep the crest normals facing up over the far shoulder.
        auto Sample=[&](int32 I,int32 J)->const V&{
            return Bank.ProcVertexBuffer[FMath::Clamp(I,0,Along)*(Across+1)+FMath::Clamp(J,0,Across)].Position;
        };
        for(int32 I=0;I<=Along;++I)for(int32 J=0;J<=Across;++J)
        {
            auto& Vertex=Bank.ProcVertexBuffer[I*(Across+1)+J];
            const V AlongSlope=Sample(I,J+1)-Sample(I,J-1);
            const V SideSlope=Sample(I+1,J)-Sample(I-1,J);
            V Face=(AlongSlope^SideSlope).GetSafeNormal(1.e-10,Z);
            if(Face.Z<0.)Face=-Face;
            Vertex.Normal=(Face+Z*.16).GetSafeNormal();
            Vertex.Tangent=FProcMeshTangent((Vertex.Normal^AlongSlope).GetSafeNormal(1.e-10,X),false);
        }
        Vein.Install(S.Owner);Drift.Install(S.Owner);
        S.GroundCover.Scatter(Bank);
        CRMountainUV::Scree(Bank,8.);
        CRMountainUV::Scree(Glaze,6.);
        CRMountainUV::Strata(Cliff,11.);
        S.Submit(Bank,TEXT("CircuitSnow"),0,0,true);S.Submit(Cliff,TEXT("CircuitRock"),9);
        S.Submit(Glaze,TEXT("CircuitSnow"),0,0,true);
        Crowns.SubmitTo(S,230.f,true);
        Trees.SubmitTo(S,335.f);
    }

    void StartingGate(FSite& S)
    {
        FBatch Gate,Bulbs,Light,Stripe;
        const V C=At(0.);
        // The dock gantry carries red-and-white markers and signal sets.
        // Leave the entire centre transparent above the start markings.
        for(double Side:{-1.,1.})
        {
            const V D=C+X*(Side*1.04);
            // Snow collects on the truss, especially above the two columns.
            const V BeamTop=D+Z*10.126;
            Gate.Beam(BeamTop-Y*13.556,BeamTop+Y*13.556,.582,.617,Iron);
            for(int32 I=-7;I<=7;++I)
            {
                const V P=BeamTop+Y*(1.79*I)+Z*.331;
                const double Lift=.111+.071*FMath::Cos(2.07*I);
                Gate.Box(P,Y*.912,X*.31,Z*Lift,Snow);
            }
            for(double Sign:{-1.,1.})
            {
                const V Foot=D+Y*(Sign*13.556);
                const V Out=X*Side,Inner=-Y*Sign;
                Gate.Beam(Foot+Z*.831,Foot+Z*10.13,.732,1.411,Iron);
                const V Panel=Foot+Out*.463+Z*4.44;
                Gate.Box(Panel,Y*.814,X*.149,Z*3.194,BlueSnow);
                for(int32 I=-1;I<=1;++I)
                {
                    const V P=Panel+Out*.157+Z*(I*1.899);
                    const V Diagonal=(Y*.81+Z*(.692*Side))*Side;
                    Gate.Quad(P-Diagonal-Z*.487,P+Diagonal-Z*.487,P+Diagonal+Z*.487,
                              P-Diagonal+Z*.487,Dye(0xcf302b));
                }
                for(double Level:{1.207,7.752,10.171})
                {
                    Gate.Box(Foot+Z*Level,X*.643,Y*.988,Z*.183,Iron);
                    Gate.Box(Foot+Z*(Level+.219),X*.644,Y*.986,Z*.087,Snow);
                }
                for(double EdgeSign:{-1.,1.})
                {
                    const V RailPost=Foot+Out*.537+Y*(EdgeSign*.846);
                    PolarDetail::Post(Gate,RailPost+Z*1.05,RailPost+Z*10.091,.089,.092,Dark);
                    for(double Height:{1.57,3.966,6.765,9.33})
                        Drum(Gate,RailPost+Z*Height,Y*.077,Z*(Side*.077),Out*.138,Steel,6);
                }
                const V Footing=Foot+Z*8.01;
                Gate.Beam(Footing+Out*.424-Y*.777,Footing+Out*.424+Y*.758+Z*1.938,.183,.194,Steel);
                Gate.Beam(Footing+Out*.424+Y*.777,Footing+Out*.424-Y*.758+Z*1.938,.183,.194,Steel);
                const V Post=Foot+Z*10.092;
                Gate.Beam(Post,Post+Z*1.49,.136,.145,Iron);
                Gate.Beam(Post+Z*1.49,Post+Z*1.49+Inner*.941,.133,.141,Iron);
                const V Tip=Post+Z*1.187+Inner*.938;
                PolarDetail::Post(Gate,Tip,Tip+Z*.349,.404,.131,Steel);
                Drum(Bulbs,Tip,Y*.337,X*.328,-Z*.086,Hot,10);
                Flare(Light,Tip-Z*.113,Y,1.637,.723);
            }
            PolarDetail::Post(Gate,D-Y*13.264+Z*7.996,D+Y*13.264+Z*7.996,.286,.286,Steel);
            for(int32 I=0;I<10;++I)
            {
                const V A=D+Y*((I-5)*2.12)+Z*(I%2?7.996:10.126);
                const V B=D+Y*((I-4)*2.12)+Z*(I%2?10.126:7.996);
                PolarDetail::Post(Gate,A,B,.132,.132,Iron);
                PolarDetail::Post(Gate,A+Z*(I%2?2.13:-2.13),B+Z*(I%2?-2.13:2.13),.088,.088,Steel);
                if(I%2==1)PolarDetail::Post(Gate,A,A+Z*2.13,.094,.094,Steel);
                const V Hinge=A+X*(Side*.096);
                Drum(Gate,Hinge,Y*.178,Z*(Side*.178),X*(Side*.237),Slate,8);
                Drum(Gate,Hinge+X*(Side*.219),Y*.083,Z*(Side*.083),X*(Side*.063),Stone,6);
            }
        }
        for(double Sign:{-1.,1.})
        {
            const V B=C+Y*(Sign*13.556);
            PolarDetail::Casting(Gate,B-Z*.091,X*1.812,Y*1.15,Z*1.11,.351,Stone);
            PolarDetail::Rounded(Gate,B+Z*1.059,X*1.738,Y*1.086,Z*.096,.214,Iron);
            for(double Height:{1.23,6.43})
                Gate.Beam(B-X*1.04+Z*Height,B+X*1.04+Z*Height,.35,.305,Rust);
            for(double Side:{-1.,1.})
            {
                const V A=B+X*(Side*1.04);
                Gate.Beam(A+Z*2.18,A-X*(Side*2.08)+Z*6.37,.187,.178,Slate);
                const V Box=C+X*(Side*1.04)+Y*(Sign*5.871)+Z*7.181;
                PolarDetail::Casting(Gate,Box,Y*2.023,Z*.799,X*.41,.335,Iron);
                Gate.Box(Box+Z*.831,Y*1.812,X*.388,Z*.118,Snow);
                const V Cable[]={Box+Y*1.641+Z*.74,Box+Y*2.312+Z*.521,Box+Y*2.791+Z*.473,Box+Y*3.116+Z*.831};
                PolarDetail::Tube(Gate,Cable,X,.055,Dark);
                PolarDetail::Casting(Gate,Box+X*(Side*.389),Y*1.937,Z*.693,X*.103,.288,Dark);
                for(int32 I=-1;I<=1;++I)
                {
                    const V Hub=Box+X*(Side*.486)+Y*(1.217*I);
                    Drum(Gate,Hub,Y*.536,Z*(Side*.536),X*(Side*.179),Steel,20);
                    Drum(Gate,Hub+X*(Side*.163),Y*.478,Z*(Side*.478),X*(Side*.105),Iron,20);
                    Drum(Bulbs,Hub+X*(Side*.253),Y*.408,Z*(Side*.408),X*(Side*.052),Dye(0xda2217),20);
                    Drum(Bulbs,Hub+X*(Side*.303),Y*.309,Z*(Side*.309),X*(Side*.026),Dye(0xff4a17),16);
                    Flare(Light,Hub+X*(Side*.365),Y,1.27,.342);
                }
            }
            S.Lamp(B+Z*6.-Y*Sign*3.,12.f,2.25f);
        }
        for(int32 I=-5;I<=5;++I)
            Gate.Beam(C-X*1.04+Y*(I*2.)+Z*10.126,C+X*1.04+Y*(I*2.)+Z*10.126,.15,.19,Iron);
        for(int32 I=0;I<48;++I)for(int32 J=0;J<3;++J)
        {
            const V K=C+Y*((I-23.5)*.465)+X*((J-1)*.465)+Z*.04;
            Stripe.Face(K,X*.2325,-Y*.2325,(I+J)%2?Dark:Dye(0xe9ebea));
        }
        // The paint follows the staggered grid rather than a regular template.
        for(int32 I=0;I<CRFoundryRules::Count;++I)
        {
            const double T=CRFoundryRules::GridDistance(I)/LengthCM;
            const V P=At(T,CRFoundryRules::GridOffset(I)*.01,.036);
            const FColor Ink=I==CRFoundryRules::Human?Dye(0xffbf55):Dye(0xd0d5d9);
            Stripe.Face(P+X*2.7,X*.075,-Y*1.50,Ink);
            for(double Side:{-1.,1.})
            {
                Stripe.Face(P+Y*Side*1.435+X*1.8,X*.9,-Y*.065,Ink);
                Stripe.Face(P+Y*Side*1.435-X*2.29,X*.41,-Y*.065,Ink);
                Stripe.Face(P+Y*Side*1.15-X*2.7,X*.065,-Y*.35,Ink);
            }
        }
        S.Submit(Gate,TEXT("CircuitSteel"),0,0,true);
        S.Submit(Bulbs,TEXT("Decal"));S.Submit(Light,TEXT("Glow"),32);
        S.Submit(Stripe,TEXT("CircuitPaint"));
    }


}
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPolarStandCheck,"CrashEscape.Foundry.PolarStand",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPolarStandCheck::RunTest(const FString&)
{
    auto Valid=[](const FBatch& B)
    {
        if(B.ProcIndexBuffer.IsEmpty()||B.ProcIndexBuffer.Num()%3)return false;
        for(uint32 K:B.ProcIndexBuffer)if(K>=uint32(B.ProcVertexBuffer.Num()))return false;
        for(const auto& P:B.ProcVertexBuffer)
            if(P.Position.ContainsNaN()||P.UV0.ContainsNaN()||P.Normal.ContainsNaN()||
               FMath::Abs(P.Normal.SizeSquared()-1.)>.005||P.UV0.X<0.||P.UV0.X>1.||P.UV0.Y<0.||P.UV0.Y>1.)return false;
        return true;
    };
    for(int32 I=0;I<12;++I)
    {
        PolarDetail::FStand Near,Far;
        const double Seed=I*1.173;
        const V Base=At(.745,-25.);
        PolarDetail::Conifer(Near,Base,11.,Seed);
        PolarDetail::Conifer(Far,V(387.,0.,27.),11.,Seed);
        TestTrue(TEXT("Roadside spruce has wood and needle sections"),Valid(Near)&&Valid(Near.Wood));
        TestTrue(TEXT("Near canopy and trunk are one tree high"),Near.Wood.SectionLocalBox.Min.Z<Base.Z*100.&&Near.SectionLocalBox.Max.Z>Base.Z*100.+920.);
        TestTrue(TEXT("Detail budget per roadside tree"),Near.ProcIndexBuffer.Num()+Near.Wood.ProcIndexBuffer.Num()<8700);
        TestTrue(TEXT("Distant crowns retain depth with cheap sections"),Valid(Far)&&Far.ProcIndexBuffer.Num()==36&&Far.Wood.ProcIndexBuffer.IsEmpty());
    }
    return true;
}
#endif
void Build(AActor* Owner)
{
    if(!IsValid(Owner)||!Owner->GetRootComponent()||Owner->GetNetMode()==NM_DedicatedServer||IsRunningCommandlet())return;
    FSite S(Owner);
    Night(S);
    Coastline(S);
    Sea(S);
    IceField(S);
    IceShore(S);
    Quays(S);
    SnowBank(S);
    Terminal(S);
    Icebreaker(S);
    PolarDetail::ScenicGroves(S);
    S.Forest.Install();
    S.GroundCover.Install(Owner);
    StartingGate(S);
    UE_LOG(LogTemp,Display,TEXT("Polar Port: %d landscape batches, %d triangles, %d materials"),S.Count,S.Triangles,S.Palette.Num());
}
}
