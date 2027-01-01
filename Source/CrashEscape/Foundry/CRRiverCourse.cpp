#include "CRRiverCourse.h"
#include "CRScannedRock.h"
#include "WaterBodyRiverActor.h"
#include "WaterBodyRiverComponent.h"
#include "WaterSplineComponent.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "Misc/ScopeExit.h"
#include "Engine/World.h"
#include "CRNorwaySpruce.h"
#include "CRGroundCover.h"
#include "CRStreetLamps.h"
#include "CRRaceTyreRail.h"
#include "CRMountainUV.h"
#include "CRTrackFork.h"
#include "CRFoundryRoadside.h"
#include "CRFoundryRules.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif
#include "Components/PointLightComponent.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

namespace CRRiverCourse
{
namespace
{
    struct FSample{double X,Y,Z,FX,FY;};
    #include "CRRiverCourse.inl"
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
        FCRNorwaySpruce* Forest=nullptr;
        FCRGroundCover* Understory=nullptr;
        bool PlantSpruce(V P,double H,double Seed)
        {
            if(!Forest||H<3.05)return false;
            double Offset=0.;
            const double Station=CRRiverCourse::Project(P*100.,Offset);
            return Forest->Plant(P*100.,H*100.,Seed,FVector::Dist2D(P*100.,CRRiverCourse::Point(Station)));
        }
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
        // A clipped octagonal section with closed ends. The radius is the
        // physical width of a chamfer, even on a long and narrow housing.
        void Chamfer(V P,V A,V B,V Axis,double Radius,FColor Tint,FColor Rim)
        {
            if(((A^B)|Axis)<0.)A=-A;
            const V U=A.GetSafeNormal()*FMath::Min(Radius,.82*A.Size());
            const V W=B.GetSafeNormal()*FMath::Min(Radius,.82*B.Size());
            const V Profile[]={-A-B+U,A-B-U,A-B+W,A+B-W,A+B-U,-A+B+U,-A+B-W,-A-B+W};
            for(int32 I=0;I<8;++I)
            {
                const V Start=P+Profile[I],End=P+Profile[(I+1)%8];
                Quad(Start-Axis,End-Axis,End+Axis,Start+Axis,I%2?Rim:Tint);
            }
            const V Nrm=Axis.GetSafeNormal();
            for(int32 Sign:{-1,1})
            {
                const uint32 Start=ProcVertexBuffer.Num();
                for(int32 I=0;I<8;++I)
                    Add(P+Profile[Sign>0?I:7-I]+Axis*double(Sign),Nrm*double(Sign),Tint);
                for(uint32 J=1;J<7;++J)ProcIndexBuffer.Append({Start,Start+J+1,Start+J});
            }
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
        bool UseNativeReach=false;
        TMap<FString,UMaterialInterface*> Palette;
        FCRNorwaySpruce Forest;
        FCRGroundCover GroundCover{FCRGroundCover::ECourse::River};
        explicit FSite(AActor* In):Owner(In),Forest(In,false,true){}
        double Rand(double A,double B){return A+(B-A)*Seed.GetFraction();}
        UMaterialInterface* Material(const TCHAR* Kind,int32 Plate)
        {
            const FString ID=FString::Printf(TEXT("%s_%d"),Kind,Plate);
            if(UMaterialInterface** Hit=Palette.Find(ID))return *Hit;
            const TCHAR* Finish=Kind;
            // Plate 8 is the river foam layer. Other glow slots belong to lamps and signs.
            if(Plate==8&&FCString::Strcmp(Kind,TEXT("Glow"))==0)Finish=TEXT("RiverSpindrift");
            if(FCString::Strcmp(Kind,TEXT("Surface"))==0)Finish=TEXT("CourseSurface");
            else if(FCString::Strcmp(Kind,TEXT("CircuitSteel"))==0)Finish=TEXT("CourseSteel");
            else if(Plate==27&&FCString::Strcmp(Kind,TEXT("Decal"))==0)Finish=TEXT("CircuitGlass");
            const FString Path=FString::Printf(TEXT("/Game/Foundry/Scenery/M_%s.M_%s"),Finish,Finish);
            auto* Base=LoadObject<UMaterialInterface>(nullptr,*Path);
            if(!Base&&FCString::Strcmp(Finish,TEXT("RiverSpindrift"))==0)Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Glow.M_Glow"));
            if(!Base&&FCString::Strcmp(Kind,TEXT("GateFlow"))==0)Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Cascade.M_Cascade"));
            if(!Base&&(Plate==10||FCString::Strcmp(Kind,TEXT("CourseConcrete"))==0))Base=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSurface.M_CourseSurface"));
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
        void Submit(FBatch& B,const TCHAR* Kind=TEXT("Surface"),int32 Plate=0,float CullMetres=0.f,bool Shadow=false)
        {
            if(!B.ProcIndexBuffer.Num())return;
            auto* Mat=Material(Kind,Plate);
            if(!Mat)return;
            Triangles+=B.ProcIndexBuffer.Num()/3;
            const FName ID(*FString::Printf(TEXT("RR_%s_%03d"),Kind,Count++));
            auto* M=NewObject<UProceduralMeshComponent>(Owner,ID,RF_Transient);
            M->SetMobility(Owner->GetRootComponent()->Mobility);
            M->SetupAttachment(Owner->GetRootComponent());
            M->SetCollisionProfileName(TEXT("NoCollision"));
            M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            M->SetGenerateOverlapEvents(false);M->SetCanEverAffectNavigation(false);
            M->SetCastShadow(Shadow);
            M->bAffectDistanceFieldLighting=false;M->bAffectDynamicIndirectLighting=false;
            M->SetReceivesDecals(false);
            if(FCString::Strcmp(Kind,TEXT("Glow"))==0)M->SetTranslucentSortPriority(2);
            else if(FCString::Strcmp(Kind,TEXT("Cascade"))==0||FCString::Strcmp(Kind,TEXT("GateFlow"))==0)M->SetTranslucentSortPriority(1);
            if(CullMetres>0.f)M->SetCullDistance(CullMetres*100.f);
            M->SetMaterial(0,Mat);M->SetProcMeshSection(0,B);M->RegisterComponent();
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
    // Profiles are expressed in the local metre frame. The endpoints of
    // adjacent bands share a complete ring including its UV seam.
    struct FCourseRing
    {
        V Centre,U,W;
        FColor Tint;
        double Vcoord;
    };
    void Loft(FBatch& B,const FCourseRing* Profiles,int32 Count,int32 Sides,bool Caps=true,double Squareness=0.)
    {
        const uint32 Start=B.ProcVertexBuffer.Num();
        for(int32 I=0;I<Count;++I)
        {
            const auto& A=Profiles[I];
            const auto& Prev=Profiles[FMath::Max(I-1,0)];
            const auto& Next=Profiles[FMath::Min(I+1,Count-1)];
            for(int32 J=0;J<=Sides;++J)
            {
                const double Phi=Tau*(J%Sides)/Sides;
                const double C=FMath::Cos(Phi),S=FMath::Sin(Phi);
                const double K=1.+Squareness*C*C*S*S;
                const V P=A.Centre+(A.U*C+A.W*S)*K;
                const V Across=(A.W*C-A.U*S)*K+(A.U*C+A.W*S)*(2.*Squareness*C*S*(C*C-S*S));
                const V Up=Next.Centre-Prev.Centre+((Next.U-Prev.U)*C+(Next.W-Prev.W)*S)*K;
                const V Normal=(Across^Up).GetSafeNormal(1.e-10,Z);
                const uint32 Vertex=B.Add(P,Normal,A.Tint,double(J)*2./Sides,A.Vcoord);
                if(I&&J)B.Ring(Sides,Vertex);
            }
        }
        if(!Caps)return;
        for(int32 End=0;End<2;++End)
        {
            const uint32 Root=Start+(End?Count-1:0)*(Sides+1);
            for(int32 J=1;J<Sides-1;++J)
            {
                const uint32 K=Root+J;
                if(End)B.ProcIndexBuffer.Append({Root,K+1,K});
                else B.ProcIndexBuffer.Append({Root,K,K+1});
            }
        }
    }
    void Pipe(FBatch& Batch,V A,V B,double Radius,FColor Colour,int32 Sides=8)
    {
        const V Forward=(B-A).GetSafeNormal();
        const V U=((FMath::Abs(Forward.Z)>.91?X:Z)^Forward).GetSafeNormal()*Radius;
        const V W=Forward^U;
        const FCourseRing Section[]={{A,U,W,Colour,0.},{B,U,W,Colour,1.}};
        Loft(Batch,Section,2,Sides);
    }
    // A round ninety degree elbow, from tangent A into tangent B.
    void BendPipe(FBatch& Batch,V Origin,V A,V B,double Sweep,double Radius,FColor Col,int32 Steps=5)
    {
        const V Side=(A^B).GetSafeNormal();
        FCourseRing Profile[9];
        Steps=FMath::Clamp(Steps,2,8);
        for(int32 I=0;I<=Steps;++I)
        {
            const double Phi=(Tau*.25)*I/Steps;
            const double C=FMath::Cos(Phi),S=FMath::Sin(Phi);
            const V P=Origin+Sweep*(A*S+B*(1.-C));
            Profile[I]={P,Side*Radius,((A*C+B*S)^Side)*Radius,Col,double(I)/Steps};
        }
        Loft(Batch,Profile,Steps+1,8);
    }
    const FColor SafetyGold=Dye(0xf4af31),Oxide=Dye(0xb74331),Grout=Dye(0x887b71);

    void Fir(FBatch& B,V P,double H,double Angle,double Brightness=1.)
    {
        if(B.PlantSpruce(P,H,Angle))return;
        // Vary the shape of the crown independently of the stand's spacing.
        const double Phase=P.X*.77+P.Y*.43+Angle;
        const double Stand=.5+.5*FMath::Sin(P.X*.084+P.Y*.056+FMath::Cos(P.Y*.114));
        const double Width=H*(.305+.067*Stand+.072*FMath::Cos(Phase)+.032*FMath::Sin(Phase*3.3));
        const V Axis(FMath::Cos(Angle),FMath::Sin(Angle),0.);
        const V Lean=Axis*(H*.067*FMath::Sin(Phase*3.));
        // Mesh foliage at the water's edge has three bent radial blades,
        // never the rectangular edge of a cropped conifer billboard.
        const double Light=FMath::Clamp(Brightness*.942,.40,1.08);
        const FColor Tip=Mix(Dye(0xb08986,Light),Dye(0x8293ae,Light),Stand);
        const FColor Ink=Mix(Tip,Dye(0x4b5565),.64);
        const int32 Pattern=FMath::FloorToInt32(FMath::Abs(Phase)*3.11);
        const int32 Count=H>7.5?3:2;
        for(int32 I=0;I<Count;++I)
        {
            const double Phi=Angle+I*3.14159265/Count;
            const V D=V(FMath::Cos(Phi),FMath::Sin(Phi),0.),W=Z^D;
            const double WidthM=Width*(.886+.108*FMath::Cos(Phase+I*1.58));
            const V Foot=P-Z*(H*.073);
            const V Top=Foot+Lean+Z*(H*(.817+.14*Stand+.099*FMath::Sin(Phase*2.9+I)));
            const int32 Art=(Pattern+I)%4;
            for(int32 K=-1;K<=1;++K)
            {
                const double U=(Art+.50+.48*K)*.25;
                const V Nrm=(D*(K*.66)+W*.42+Z*.85).GetSafeNormal();
                const V Offset=D*(K*WidthM)+W*(K==0?WidthM*.18:-WidthM*.26);
                B.Add(Foot+Offset,Nrm,Ink,U,.494);
                const uint32 Last=B.Add(Top+Offset,Nrm,Tip,U,.004);
                if(K>-1)B.Link(Last-3,Last-1,Last,Last-2);
            }
        }
    }


    // A continuous dome and three independent, non-mirrored mountain ridges.
    // The highest ridge catches the last snow light and the near ridge has a
    // serrated pine line. Everything has real parallax relative to the player.
    void Skyline(FSite& S)
    {
        FBatch Sky,Hills,Haze,Forest;
        FRandomStream Timberline(652178);
        constexpr int32 M=160;
        constexpr double Elev[]={-.32,-.02,.077,.102,.136,.185,.25,.42,.76,1.14,1.569};
        constexpr uint32 Shades[]={0x534969,0xb57476,0xffa077,0xf57f78,0x755a90,0x3a5186,0x20396a,0x142558,0x0d2151,0x091738,0x071130};
        for(int32 J=0;J<UE_ARRAY_COUNT(Elev);++J)
        {
            const double E=Elev[J];
            for(int32 I=0;I<=M;++I)
            {
                const double A=Tau*I/M;
                const V D=V(FMath::Cos(A)*FMath::Cos(E),FMath::Sin(A)*FMath::Cos(E),FMath::Sin(E));
                const double Warm=FMath::Pow(Sat(.5+.5*FMath::Cos(A-.64)),2.);
                const FColor Col=Mix(Dye(Shades[J]),Dye(0x385386),(.7-.7*Warm)*(1.-Smooth(.10,.36,E)));
                const uint32 K=Sky.Add(D*7800.,-D,Col);
                if(J&&I)Sky.Ring(M,K);
            }
        }
        // Cap the tiny hole at the zenith.
        Sky.Face(Z*7799.,X*27.,Y*27.,Dye(0x071130));
        for(int32 Cloud=0;Cloud<95;++Cloud)
        {
            const double A=S.Rand(0,Tau),Height=S.Rand(490.,2110.);
            const V D(FMath::Cos(A),FMath::Sin(A),0);
            Haze.Face(D*5200.+Z*Height,(Z^D)*S.Rand(290.,1160.),Z*S.Rand(19.,163.),Dye(Height<930.?0xda8985:0x6888ba,1.,S.Rand(.06,.23)));
        }
        for(int32 Band=0;Band<3;++Band)
        {
            // The crest keeps its angular resolution. Lower flanks need
            // fewer rows because nearer terrain masks the bottom half.
            const int32 Q=Band==0?538:Band==1?592:720;
            const int32 Rows=Band==0?7:Band==1?9:10;
            const double Radius=Band==0?3300.:(Band==1?1780.:1080.);
            const FColor Deep=Dye(Band==0?0x30497b:(Band==1?0x1d3865:0x152942));
            const FColor Peak=Dye(Band==0?0x5472a1:(Band==1?0x345384:0x273c5d));
            const int32 RidgeStart=Hills.ProcVertexBuffer.Num();
            for(int32 I=0;I<=Q;++I)
            {
                const double A=Tau*I/Q,B=A+Band*1.72;
                const V D(FMath::Cos(A),FMath::Sin(A),0);
                // Warp the azimuth, not the vertex locations, to keep the
                // mountain strips stitched at the full turn. Different
                // frequencies and elevations give each ridge its own peaks.
                const double W=B+.043*FMath::Sin(7.*B+.8)+.016*FMath::Sin(15.*B+Band*2.7);
                const double Shoulder=.32*FMath::Cos((4.+Band)*W-.83)+.19*FMath::Cos((9.+Band*2.)*W+1.6);
                const double Spine=.52-FMath::Abs(FMath::Sin(8.*W+1.64*FMath::Sin(3.*B)+.36*Band));
                const double Spur=.11*FMath::Sin(26.*W+.94)+.067*FMath::Sin(53.*W-1.6)
                    +.031*FMath::Sin(107.*B+.31)+.015*FMath::Cos(211.*B-.81)+.008*FMath::Sin(323.*B);
                const double Ridge=.46+Shoulder+.34*Spine+Spur;
                const double Rise=.5*(Ridge+FMath::Sqrt(Ridge*Ridge+.026));
                const double Talweg=FMath::Abs(FMath::Cos(12.*W+.9*FMath::Sin(5.*A)));
                const double Arete=Sat(1.-1.19*Talweg)*(.59+.41*FMath::Cos(34.*B));
                // A stepped divide with asymmetrical horns and hanging valleys.
                // Keep all terms periodic, especially across the start line.
                const double Divide=7.*A+1.36*FMath::Sin(3.*A+1.2*Band)+Band*2.08;
                const double Rake=FMath::Abs(FMath::Sin(Divide));
                const double Horn=FMath::Square(Sat(1.-1.9*Rake));
                // Leave the wooded near ridge rooted at its original elevations.
                // More distant layers have long rock shoulders, a high saddle
                // between adjacent peaks and shorter hanging valleys. Their
                // slopes meet continuously across the azimuth wrap.
                const double HornRise=Horn*(.057+.026*FMath::Sin(A*12.+.8*Band));
                const double Notch=.022*FMath::Abs(FMath::Cos(23.*A+2.7*Divide));
                const double NearRise=.053+.149*Rise+.025*Arete+
                    (HornRise-Notch+.017*FMath::Cos(19.*W))*.4;
                const double Waterparting=Divide+.34*FMath::Sin(11.*A+Band);
                const double Backbone=.5+.5*FMath::Cos(2.*Waterparting);
                const double SpurTop=1.-FMath::Abs(FMath::Sin(Waterparting-.37));
                const double Plateau=.5+.5*FMath::Sin(3.*B+1.6*FMath::Cos(5.*A));
                const double Fissure=.012*FMath::Abs(FMath::Cos(31.*W+2.*Divide))
                    +.009*Smooth(.37,.84,FMath::Sin(71.*A+.92*FMath::Cos(21.*B)));
                const double FarRise=.079+.097*Rise+.015*Arete+.037*Plateau+
                    (.03+.032*Plateau)*Backbone+.034*SpurTop-Fissure+.009*FMath::Cos(19.*W);
                const double Height=(Band==2?NearRise:FarRise)*(1.-Band*.168)*Radius;
                const double Facet=Sat(.44+.25*FMath::Sin(22.*W)+.28*FMath::Cos(33.*W+2.*B)+.13*FMath::Cos(97.*B));
                for(int32 J=0;J<=Rows;++J)
                {
                    const double F=1.-FMath::Pow(1.-double(J)/Rows,1.53);
                    const double Valley=FMath::Sin(62.*W+3.1*F+FMath::Sin(35.*B))+.49*FMath::Cos(139.*A-7.*F)+.28*FMath::Cos(211.*A+F*4.);
                    const double Erosion=FMath::Sin(35.*A+4.*F+.8*Valley);
                    const double RidgeLine=FMath::Abs(FMath::Sin(57.*A-3.*F+1.1*Erosion));
                    const double FoldShade=Sat(.38+.27*FMath::Cos(61.*W+3.*F)+.18*Valley+.36*(.58-RidgeLine));
                    const double Rib=FMath::Abs(FMath::Sin(33.*W+2.*F+1.17*FMath::Cos(11.*W)));
                    const double Fold=(Valley*.72+1.32*(.54-Rib))*F*(1.-F);
                    const V P=D*(Radius*(.65+.35*F+.04*FMath::Sin(18*B+F*2.4)+.065*Fold))
                        +Z*((F+.14*Fold+F*(1.-F)*(.09*Erosion-.15*RidgeLine))*Height-71.*(1.-F));
                    // Incised gullies converge towards the crest. Narrow rock
                    // ribs remain visible between the snow-filled channels.
                    const double Cut=FMath::Abs(FMath::Sin(39.*W+2.*Erosion+F*.9));
                    const double Scree=Smooth(.1,.45,F)*(1.-Smooth(.78,.97,F));
                    FColor C=Mix(Deep,Peak,F*(.11+.28*Facet+.83*FoldShade)+Fold*.48);
                    C=Mix(C,Dye(0x243546),Sat(Rib*.51-.13)*F);
                    C=Mix(C,Dye(0x233555),Scree*(1.-Smooth(.06,.68,Cut))*.63);
                    if(Band<2)
                    {
                        const double Frost=Smooth(.58,.91,F+.23*(Ridge-.64)-.18*Band+.105*Valley)*Smooth(.37,.74,Ridge);
                        const double SnowLine=Smooth(.61,.86,F+.09*Valley-.18*RidgeLine+.05*Erosion);
                        const double Chute=Smooth(.37,.84,Cut+.16*Valley);
                        const double Tongue=Smooth(.59,.91,F+.17*FoldShade-.29*Rib+.19*Backbone);
                        const double Ice=Sat(Frost*SnowLine*(.21+.84*FoldShade)*(.36+.64*Chute)+.54*Tongue*Sat(.58*SpurTop+.31*Plateau));
                        C=Mix(C,Dye(0xc0d0e0),Ice);
                    }
                    // Low shoulders carry forest well below the snowfields.
                    // Root each silhouette in the true mesh vertex so no
                    // part of the tree line floats in a hanging valley.
                    if(Band>0&&J>0&&J<Rows&&I<Q&&P.Z>-.5)
                    {
                        const double Belt=Sat(.62+.26*FMath::Sin(17.*A+F*3.1)
                             +.21*FMath::Cos(73.*A-7.6*F)+.17*Valley-.27*Horn);
                        const double Limit=Band==2?135.:179.;
                        const double Cover=Belt*(1.-Smooth(Limit*.42,Limit,P.Z));
                        C=Mix(C,Band==2?Dye(0x284747):Dye(0x3c5768),Cover*.85);
                        if(Cover>.19&&Timberline.GetFraction()<Cover*1.52)
                        {
                            const V Axis=Z^D;
                            const double H=(Band==2?23.:32.)*(.54+.53*Cover+.39*Timberline.GetFraction());
                            const FColor Leaf=Mix(Dye(0x314e63),Dye(0x739674),Belt*Timberline.GetFraction());
                            Forest.Face(P+Z*(H*.32),Axis*(H*.395),Z*(H*.51),Leaf);
                            if(Cover>.46)
                            {
                                const V Foot=P+Axis*(H*.27)-D*(H*.07);
                                const double H2=H*(.51+.35*Timberline.GetFraction());
                                Forest.Face(Foot+Z*(H2*.24),Axis*(H2*.42),Z*(H2*.57),Dye(0x496a68));
                            }
                        }
                    }
                    const uint32 K=Hills.Add(P,-D,C);
                    if(I&&J)Hills.Ring(Rows,K);
                }
                if(Band==2)
                {
                    const V P=D*(Radius*(1.+.04*FMath::Sin(18*B+2.4)))+Z*(Height-10.);
                    const double R=S.Rand(10.,28.);
                    const double Stand=FMath::Cos(23.*A+FMath::Sin(13.*A));
                    if(Stand<-.79||I%7==0||Height>147.+26.*Stand)continue;
                    const V Axis=Z^D;
                    Forest.Face(P+Z*(R*.327),Axis*(R*(.37+.117*Stand)),Z*(R*.47),Dye(0x405681));
                    if(Stand>-.28)
                    {
                        const V Root=P-Axis*(4.4+2.*Stand);
                        const double H=R*(.43+.31*FMath::Sin(I*1.31));
                        Forest.Face(Root+Z*(H*.34),Axis*(H*.39),Z*(H*.55),Dye(0x324967));
                    }
                }
            }
            // Orient each facet to its two neighbours, wrapping the final
            // column. A radial lighting normal flattened all three ranges.
            const int32 Pitch=Rows+1;
            auto Sample=[&](int32 I,int32 J){return Hills.ProcVertexBuffer[RidgeStart+((I+Q)%Q)*Pitch+J].Position;};
            for(int32 I=0;I<=Q;++I)for(int32 J=1;J<=Rows;++J)
            {
                auto& Vertex=Hills.ProcVertexBuffer[RidgeStart+I*Pitch+J];
                const V Along=Sample(I+1,J)-Sample(I-1,J);
                const V Slope=Sample(I,FMath::Min(J+1,Rows))-Sample(I,J-1);
                const V Plane=(Slope^Along).GetSafeNormal(1.e-9,Vertex.Normal);
                Vertex.Normal=(Vertex.Normal*.39+Plane*.75).GetSafeNormal(1.e-9,Vertex.Normal);
                Vertex.Tangent=FProcMeshTangent(((FMath::Abs(Vertex.Normal.Z)<.9?Z:Y)^Vertex.Normal).GetSafeNormal(),false);
            }
        }
        CRMountainUV::Scree(Hills,112.);
        S.Submit(Sky,TEXT("RiftSky"));S.Submit(Hills,TEXT("CourseRidge"));
        S.Submit(Haze,TEXT("Fade"),8);S.Submit(Forest,TEXT("CircuitLeaves"),16);
    }


    bool Fork(double T,int32 Sign)
    {
        return CRTrackFork::Opening(false,true,T,LengthCM)==Sign;
    }
    bool Span(double T)
    {
        return T<.048||T>.949||(T>.459&&T<.545)||(T>.148&&T<.32)||(T>.668&&T<.84);
    }
    void RoadLantern(FBatch& Fittings,FBatch& Steelwork,FBatch& Reflect,V L,V R)
    {
        const V Forward=Z^R;
        const FColor Blue=Dye(0x273342),Chrome=Dye(0x9ea5a8);
        // A pressed shoe steps down to the tapered mast. Every pair of
        // contrasting rings shares one group with the other fittings.
        const FCourseRing Socket[]={
            {L,R*.255,Forward*.255,Grout,0.},
            {L+Z*.38,R*.192,Forward*.192,Stone,.38},
            {L+Z*.39,R*.178,Forward*.178,Iron,.39},
            {L+Z*.49,R*.175,Forward*.175,Blue,.49},
            {L+Z*.50,R*.121,Forward*.121,Blue,.5},
            {L+Z*1.10,R*.113,Forward*.113,Blue,1.1},
            {L+Z*1.13,R*.138,Forward*.138,Chrome,1.13},
            {L+Z*1.22,R*.138,Forward*.138,Steel,1.22}};
        Loft(Fittings,Socket,UE_ARRAY_COUNT(Socket),5,false);
        const FCourseRing Mast[]={
            {L+Z*.19,R*.112,Forward*.112,Blue,.19},
            {L+Z*2.85,R*.088,Forward*.088,Blue,2.85},
            {L+Z*5.31,R*.067,Forward*.067,Steel,5.31}};
        Loft(Steelwork,Mast,UE_ARRAY_COUNT(Mast),7,false);
        // Two painted bands share the shaft. Omit the faces sealed by it.
        for(double Level:{2.32,2.56})
        {
            const FCourseRing Tape[]={{L+Z*Level,R*.102,Forward*.102,SafetyGold,0.},
                                      {L+Z*(Level+.11),R*.101,Forward*.101,SafetyGold,1.}};
            Loft(Fittings,Tape,2,6,false);
        }
        BendPipe(Steelwork,L+Z*5.3,Z,-R,.676,.068,Steel,4);
        Pipe(Fittings,L+Z*5.976-R*.61,L+Z*5.976-R*.807,.095,Chrome,5);
        const V K=L-R*1.112+Z*5.93;
        const FCourseRing Hood[]={
            {K-Z*.061,R*.521,Forward*.263,Blue,0.},
            {K,R*.52,Forward*.273,Iron,.2},
            {K+Z*.137,R*.394,Forward*.186,Steel,.54},
            {K+Z*.18,R*.24,Forward*.096,Chrome,1.}};
        Loft(Steelwork,Hood,UE_ARRAY_COUNT(Hood),8);
        const FCourseRing Lens[]={
            {K-Z*.145,R*.28,Forward*.12,Hot,0.},
            {K-Z*.114,R*.395,Forward*.19,Hot,.43},
            {K-Z*.054,R*.429,Forward*.201,Hot,1.}};
        Loft(Reflect,Lens,UE_ARRAY_COUNT(Lens),8);
    }

    // Rolled metal edge, dark face, and a rounded pair of short mounting arms.
    void GuidePlate(FBatch& Metal,FBatch& Detail,FBatch& Paint,V H,V In,V Across,double Direction)
    {
        const V Axis=Across*Direction;
        constexpr int32 Count=16;
        const uint32 Body=Metal.ProcVertexBuffer.Num();
        for(int Layer=0;Layer<4;++Layer)
        {
            constexpr double Lift[]={.089,.042,-.067,-.104};
            constexpr double Radius[]={.132,.191,.19,.143};
            for(int J=0;J<Count;++J)
            {
                const double Phi=Tau*.25*(J/4+(J%4)/3.);
                const V D=Axis*FMath::Cos(Phi)+Z*FMath::Sin(Phi);
                const V C=H+In*Lift[Layer]+Axis*(J/4==0||J/4==3?.975:-.975)+Z*(J<8?.485:-.485);
                const V Normal=(D+In*(Layer==3?-1.1:Layer==0?1.:0.)).GetSafeNormal();
                Metal.Add(C+D*Radius[Layer],Normal,Layer==2?Stone:Steel);
            }
        }
        for(uint32 J=0;J<Count;++J)
        {
            const uint32 A=Body+J,B=Body+(J+1)%Count;
            for(int Layer=0;Layer<3;++Layer)
            {
                const uint32 I=Layer*Count;
                Metal.Link(A+I,B+I,B+I+Count,A+I+Count,true);
            }
            if(J>0&&J<Count-1)
            {
                const uint32 Front=Body+3*Count;
                Metal.ProcIndexBuffer.Append({Body,B,A});
                const uint32 K=Metal.ProcVertexBuffer.Num();
                for(uint32 L:{Front,Front+J,Front+J+1})
                {
                    const V P=Metal.ProcVertexBuffer[L].Position*.01;
                    Metal.Add(P,-In,Dye(0x1e2b3a));
                }
                Metal.ProcIndexBuffer.Append({K,K+1,K+2});
            }
        }
        for(double Side:{-1.,1.})
        {
            const V Mount=H+Across*(Side*.565);
            const V Socket=Mount+In*.127-Z*1.97;
            if(Side>0.)
            {
                const V Seat=Socket-Across*.974;
                Metal.Beam(Socket,Seat,.19,.156,Steel);
                Metal.Beam(Socket-Z*.053,Seat-Z*.69,.131,.15,Iron);
            }
            Pipe(Metal,Socket,Socket+Z*1.66,.08,Iron,6);
            Pipe(Detail,Socket+Z*.88,Socket+Z*1.01,.087,SafetyGold,5);
            for(double Edge:{-1.,1.})
            {
                const V Bolt=H+Across*(Side*.947)+Z*(Edge*.45)-In*.11;
                Detail.Face(Bolt-In*.025,Axis*.037,Z*.037,Stone);
            }
        }
        Pipe(Metal,H+Z*.661,H+Z*.741,.173,Iron,8);
        Pipe(Paint,H+Z*.737,H+Z*.924,.117,Honey,8);
        Pipe(Metal,H+Z*.92,H+Z*.96,.116,Steel,8);
    }

    // A solid-looking but purely visual rail. Posts and beacons are grouped
    // locally to cull long stretches when the next curve hides them.
    void Railing(FSite& S)
    {
        const bool Scanned=S.Owner->ActorHasTag(CRRaceTyreRail::ScanTag);
        FCRStreetLamps Street;
        for(int32 Part=0;Part<20;++Part)
        {
            FBatch Edge,Steelwork,Reflect,Glow,Fittings;
            for(int32 Sign:{-1,1})
            {
                for(int32 I=0;I<40;++I)
                {
                    const int32 Index=Part*40+I;
                    const double A=Index/800.,B=(Index+1)/800.,C=(A+B)*.5;
                    const V P=At(A,12.12*Sign),Q=At(B,12.12*Sign);
                    const V F=(Q-P).GetSafeNormal(),R=(Z^F).GetSafeNormal()*double(Sign);
                    const double Bend=Sign*((F^Rotation((C+.005)*LengthCM).Vector()).Z);
                    const bool Open=Fork(C,Sign);
                    const bool Curve=FMath::Abs(Bend)>.061;
                    // Offset each endpoint along its own cross section. A single
                    // chord normal leaves visible slots in the beam at bends.
                    const V RA=(P-At(A)).GetSafeNormal2D(),RB=(Q-At(B)).GetSafeNormal2D();
                    auto Strip=[&](V W,V U,FColor Color){
                        const V AW=P+RA*(R|W)+Z*W.Z,AU=P+RA*(R|U)+Z*U.Z;
                        const V BW=Q+RB*(R|W)+Z*W.Z,BU=Q+RB*(R|U)+Z*U.Z;
                        if(Sign>0)Edge.Quad(AW,BW,BU,AU,Color);
                        else Edge.Quad(BW,AW,AU,BU,Color);
                    };
                    // Exterior fascia needs the opposite winding from the inward
                    // crash beam. Keep the soffit closed in views across the water.
                    Strip(-Z*.78+R*.42,-Z*1.30-R*.16,Iron);
                    Strip(-Z*.07+R*.42,-Z*.78+R*.42,Steel);
                    Strip(-Z*.03-R*.22,-Z*.07+R*.42,Stone);
                    Strip(-Z*1.30-R*.16,-Z*.03-R*.22,Iron);
                    if(Open)continue;
                    const bool Bridge=Span(C);
                    // A continuous edge line, with a separate rain channel and
                    // short painted rumble shoulders on the sharper bends.
                    const FColor Zinc=Dye(0xb8c5cb),Line=Dye(0xe4e1d5);
                    Strip(-R*.84+Z*.032,-R*.66+Z*.032,Line);
                    Strip(-R*.59+Z*.024,-R*.22+Z*.024,Curve?(Index%2?Oxide:Line):Dye(0x464956));
                    Strip(-R*.22+Z*.024,-R*.205+Z*.073,Steel);
                    Strip(-R*.205+Z*.073,-R*.195+Z*.134,Iron);
                    Strip(-R*.195+Z*.134,-R*.149+Z*.18,Stone);
                    Strip(-R*.149+Z*.18,R*.36+Z*.18,Dye(0x818893));
                    Strip(R*.36+Z*.18,R*.42+Z*.105,Stone);
                    Strip(R*.42+Z*.105,R*.42-Z*.07,Steel);
                    const bool HasScan=Scanned||CRRaceTyreRail::Bay(CRRaceTyreRail::ETrack::Rift,Index,Sign);
                    if(!HasScan)
                    {
                    // Galvanised double corrugation with folded lips. Front
                    // face at 12 m matches the collision plane. Keep the
                    // lower opening clear for views of the spillway.
                    Strip(R*.06+Z*.51,-R*.115+Z*.56,Dark);
                    Strip(-R*.115+Z*.56,-R*.115+Z*.66,Steel);
                    Strip(-R*.115+Z*.66,-R*.045+Z*.782,Zinc);
                    Strip(-R*.045+Z*.782,-R*.045+Z*.858,Dye(0x788791));
                    Strip(-R*.045+Z*.858,-R*.115+Z*.984,Steel);
                    Strip(-R*.115+Z*.984,-R*.115+Z*1.069,Stone);
                    Strip(-R*.115+Z*1.069,-R*.07+Z*1.106,Zinc);
                    Strip(-R*.07+Z*1.106,R*.13+Z*1.106,Steel);
                    Strip(R*.13+Z*1.106,R*.13+Z*.51,Iron);
                    Strip(R*.13+Z*.51,R*.06+Z*.51,Steel);
                    // A rolled return closes each exposed end on both approaches.
                    const auto Terminal=[&](V AtEnd,V Outwards)
                    {
                        Steelwork.Chamfer(AtEnd+Outwards*.024+Z*.81,Outwards*.151,Z*.314,F*.091,.058,Steel,Zinc);
                        Reflect.Box(AtEnd+Outwards*.024+Z*.826,Outwards*.158,Z*.085,F*.097,Honey);
                        Steelwork.Box(AtEnd+Outwards*.112+Z*.37,F*.105,Outwards*.113,Z*.201,Iron);
                        Steelwork.Box(AtEnd+Outwards*.075+Z*.08,F*.094,Outwards*.275,Z*.10,Stone);
                    };
                    if(Fork(A-.000625,Sign))Terminal(P,RA);
                    if(Fork(B+.000625,Sign))Terminal(Q,RB);
                    }
                    if(Bridge)
                    {
                        // A low safety return in ochre follows the bridge lip
                        // beyond the rolled steel, leaving the view open.
                        Strip(R*.30+Z*.344,R*.30+Z*.414,SafetyGold);
                        Strip(R*.30+Z*.414,R*.385+Z*.421,Honey);
                        Strip(R*.385+Z*.421,R*.385+Z*.344,Oxide);
                        Fittings.Face(P+R*.215+Z*.365,-F*(.096*Sign),Z*.19,SafetyGold);
                        // Slender outer handrail seen against the steel fascia
                        // from the dam. Below the driver's eye on the bridge.
                        Strip(R*.34+Z*1.22,R*.34+Z*1.294,SafetyGold);
                        Strip(R*.34+Z*1.294,R*.42+Z*1.294,Dye(0xffcd6c));
                        Strip(R*.42+Z*1.294,R*.42+Z*1.22,Dye(0xc78621));
                        Steelwork.Box(P+RA*.373+Z*.625,F*.053,RA*.057,Z*.667,SafetyGold);
                        Steelwork.Box(P+RA*.431-Z*.099,F*.155,RA*.023,Z*.117,Dye(0xcf8d21));
                        if(!Span(B+.000625)||Fork(B+.000625,Sign))
                            Steelwork.Box(Q+RB*.373+Z*.625,F*.053,RB*.057,Z*.667,SafetyGold);
                    }
                    if(!HasScan)
                    {
                    // Folded post head. Flat-backed reflector tabs used to stick
                    // out past the steel at oblique angles. Seat the reflector
                    // in the corrugation, with a folded wing on each side.
                    // The upper post and lower plate are hidden inside the
                    // beam and curb. Four faces carry the visible web.
                    const V Web=P+R*.119+Z*.438;
                    for(double Side:{-1.,1.})
                    {
                        Steelwork.Face(Web+F*(Side*.095),R*(-Side*Sign*.118),Z*.203,Iron);
                        Steelwork.Face(Web+R*(Side*.118),F*(Side*Sign*.095),Z*.203,Iron);
                    }
                    // Footplate tucked under the steel webs, with a pair of
                    // anchor heads on the outward flange at the kerb.
                    const V Shoe=P+R*.093+Z*.218;
                    // Chamfered precast foundation under the shoe. This
                    // stays behind the live steel crash face at 12 metres.
                    Steelwork.Chamfer(Shoe-Z*.028,F*.264,R*.203,Z*.113,.049,Dye(0x9b938a),Stone);
                    Steelwork.Box(Shoe+Z*.095,F*.217,R*.171,Z*.023,Iron);
                    Steelwork.Face(Shoe+Z*.044,F*.204,-R*(Sign*.177),Steel);
                    Steelwork.Face(Shoe-R*.177,-F*(Sign*.204),Z*.044,Iron);
                    for(double EdgeSide:{-1.,1.})
                        Steelwork.Face(Shoe+F*(EdgeSide*.204),R*(-EdgeSide*Sign*.177),Z*.044,Steel);
                    for(double Side:{-1.,1.})
                    {
                        const V Bolt=P+F*(Side*.15)-R*.024+Z*.343;
                        Fittings.Face(Bolt,F*.034,-R*(.034*Sign),Zinc);
                    }
                    const V Flange=P-R*.134+Z*.816;
                    Steelwork.Face(Flange,-F*(.098*Sign),Z*.25,Dye(0x435262));
                    for(double Side:{-1.,1.})
                    {
                        const V Lip=Flange+F*(Side*.098);
                        const V Fold=Flange+F*(Side*.157)+R*.064;
                        Steelwork.Quad(Lip+Z*.25*Side*Sign,Lip-Z*.25*Side*Sign,
                                       Fold-Z*.25*Side*Sign,Fold+Z*.25*Side*Sign,Steel);
                    }
                    for(double H:{.637,1.003})
                        {
                            const V Stud=P-R*.143+Z*H;
                            Pipe(Fittings,Stud+R*.015,Stud-R*.011,.034,Zinc,6);
                            Pipe(Fittings,Stud-R*.011,Stud-R*.024,.022,Iron,6);
                        }
                    }
                    if(Index%5==1){
                        const V Centre=P+F*.68-R*.403+Z*.043;
                        Fittings.Face(Centre+Z*.04,F*.431,-R*(.149*Sign),Dark);
                        for(int J=-3;J<=3;++J)
                            Fittings.Face(Centre+F*(.108*J)+Z*.048,F*.023,-R*(.14*Sign),Steel);
                    }
                    if(!HasScan)
                    {
                    const V Lit=P-R*.155+Z*.83;
                    // Only the road-facing reflector lens is exposed.
                    Fittings.Face(Lit-R*.005,-F*(.143*Sign),Z*.079,Iron);
                    Reflect.Face(Lit-R*.017,-F*(.117*Sign),Z*.060,Honey);
                    if(Index%2==0)
                    {
                        Flare(Glow,Lit-R*.03,F,.31,.26);
                        Flare(Glow,Lit-R*.06,R,.26,.23);
                        Glow.Face(P-R*.83+Z*.053,F*.52,R*.91,Dye(0xff8f37,1.,.18));
                    }
                    }
                    if(Index%4==0&&Bend<-.064)
                    {
                        // The bend is away from this rail, so the pair points
                        // towards the racing line when seen from upstream.
                        // A shallow turn towards the incoming lane shows the
                        // chevrons from further away. Above the deck the board
                        // is cradled between two ribs on a galvanised steel post.
                        const V H=P+R*.64+Z*2.15;
                        const V In=(F*.972+R*.234).GetSafeNormal2D();
                        const V Across=(Z^In)*double(Sign);
                        GuidePlate(Steelwork,Fittings,Reflect,H,In,Across,Sign);
                        for(double Side:{-1.,1.})
                        {
                            const V Lip=H+In*.097+Z*(Side*.354);
                            Steelwork.Box(Lip,Across*.96,In*.043,Z*.052,Zinc);
                            Steelwork.Box(H+Across*(Side*1.136),In*.058,Across*.012,Z*.061,Honey);
                        }
                        for(double D:{-.45,.45})
                        {
                            const V K=H+Across*D-In*.118;
                            for(double VSign:{-1.,1.})
                            {
                                const V L=K+Z*(VSign*.45)+Across*.288;
                                const V W=Across*.245;
                                Reflect.Quad(K-W,L-W,L,K,Honey);
                            }
                        }
                    }
                    bool NearMachine=false;
                    for(const auto& Trap:CRFoundryRules::RiverTraps)
                        NearMachine|=FMath::Abs(C-Trap.Position)<.0038;
                    if(Index%6==0&&!NearMachine)
                    {
                        const V L=P+R*.34;
                        V Lens;
                        if(Street.Place((L+Z*.23)*100.,-R,562.,Lens))
                        {
                            // Extend the narrow curb under the mounting foot.
                            Steelwork.Box(L+Z*.127,F*.253,R*.245,Z*.103,Stone);
                            Lens*=.01;
                        }
                        else
                        {
                            RoadLantern(Fittings,Steelwork,Reflect,L,R);
                            Lens=L+Z*5.85-R*1.1;
                        }
                        Flare(Glow,Lens,R,1.48,.33);
                        Flare(Glow,Lens,F,1.48,.33);
                        Glow.Face(L-R*2.1+Z*.074,F*6.3,R*1.97,Dye(0xff9935,1.,.115));
                        // Narrow broken highlights extend the lamp in the wet
                        // shoulder. Align each streak with the local grade.
                        for(int32 J=0;J<6;++J)
                        {
                            const V K=L-R*(1.72+.13*J)+F*S.Rand(-2.,2.)+Z*.07;
                            Glow.Face(K,F*S.Rand(.75,2.77),R*S.Rand(.019,.084),Dye(0xffca76,1.,S.Rand(.2,.41)));
                        }
                    }
                }
            }
            S.Submit(Edge,TEXT("CircuitPaint"),0,820.f);
            S.Submit(Steelwork,TEXT("CircuitSteel"),0,470.f,true);
            S.Submit(Fittings,TEXT("CircuitSteel"),0,151.f);
            S.Submit(Reflect,TEXT("Decal"),0,465.f);
            S.Submit(Glow,TEXT("Glow"),32,470.f);
        }
        Street.Install(S.Owner,47000.f);
    }


    double WaterLevel(double A,double B);
    // A cast-in-place pier with a wet base, flaring capital and paired
    // elastomer bridge bearings. The short approach to the upper basin
    // uses the same profile compressed to the actual deck-to-water depth.
    void BridgePier(FBatch& Masonry,FBatch& Frames,V P,V F,V D,double Water,double DeckBottom,bool Close)
    {
        const double H=P.Z-DeckBottom-Water;
        const double Pad=FMath::Min(.88,H*.15);
        const double Base=FMath::Min(1.48,H*.25);
        const double Clear=H-Pad-Base;
        const double Bulge=FMath::Min(5.5,Clear*.6);
        const double Foot=Water+Base;
        const double Shoulder=Foot+Clear-Bulge;
        const double Cap=Foot+Clear;
        const V Origin(P.X,P.Y,0.);
        const V Transverse=Z^F;
        const FColor Pale=Dye(0xd0bfaa),Ash=Dye(0xb7afa2),Damp=Dye(0x64654c);
        FCourseRing Layers[31];
        int32 Count=0;
        auto Profile=[&](double Height,double A,double B,FColor C)
        {
            Layers[Count++]={Origin+Z*Height,F*A,Transverse*B,C,(Height-Water)*.21};
        };
        Profile(Water-1.6,2.52,3.10,Damp);
        Profile(Water+.19*Base,2.52,3.10,Damp);
        Profile(Water+.53*Base,2.44,3.03,Ash);
        Profile(Water+.58*Base,2.37,2.94,Pale);
        Profile(Water+.59*Base,2.15,2.66,Grout);
        Profile(Water+.95*Base,2.13,2.62,Ash);
        Profile(Foot,2.03,2.56,Pale);
        Profile(Foot+.015,1.71,2.23,Ash);
        Profile(Foot+.24*(Shoulder-Foot),1.57,2.03,Ash);
        if(Close&&Shoulder-Foot>5.){
            for(double T:{.36,.62,.88}){
                const double Lift=Foot+T*(Shoulder-Foot);
                const double W=FMath::Lerp(1.57,1.31,(T-.24)/.76),B=FMath::Lerp(2.03,1.74,(T-.24)/.76);
                Profile(Lift-.065,W,B,Pale);
                Profile(Lift,W-.023,B-.023,Grout);
                Profile(Lift+.052,W,B,Pale);
            }
        }
        // A bell-shaped capital beneath the twin seats. All four faces
        // spread towards the crosshead, including the end seen from shore.
        Profile(Shoulder,1.31,1.74,Pale);
        Profile(Shoulder+Bulge*.23,1.36,1.79,Ash);
        Profile(Shoulder+Bulge*.42,1.45,1.94,Ash);
        Profile(Shoulder+Bulge*.54,1.59,2.24,Ash);
        Profile(Shoulder+Bulge*.64,1.82,2.79,Pale);
        Profile(Shoulder+Bulge*.72,2.14,3.54,Pale);
        Profile(Shoulder+Bulge*.757,2.24,3.75,Ash);
        Profile(Shoulder+Bulge*.807,2.29,3.79,Pale);
        Profile(Cap-.10,2.29,3.79,Pale);
        Profile(Cap,2.21,3.71,Ash);
        Loft(Masonry,Layers,Count,Close?16:12,true,.89);
        for(double Side:{-1.,1.})
        {
            const V Bearing=Origin+Z*Cap+D*(Side*2.15);
            Frames.Box(Bearing+Z*(Pad*.12),F*1.23,D*1.16,Z*(Pad*.13),Steel);
            Pipe(Frames,Bearing+Z*(Pad*.23),Bearing+Z*(Pad*.79),.78,Dark,Close?10:6);
            Frames.Box(Bearing+Z*(Pad*.89),F*1.19,D*1.08,Z*(Pad*.13),Iron);
            if(Close)
            {
                Pipe(Frames,Bearing+Z*(Pad*.422),Bearing+Z*(Pad*.5),.812,Steel,10);
                Pipe(Frames,Bearing+Z*(Pad*.644),Bearing+Z*(Pad*.70),.812,Steel,10);
                for(double Corner:{-1.,1.})
                {
                    const V Stud=Bearing+F*(Corner*.985)+D*.836;
                    Pipe(Frames,Stud+Z*(Pad*.21),Stud+Z*(Pad*.439),.104,Iron,6);
                }
            }
        }
    }

    void Viaduct(FSite& S)
    {
        FBatch Frames,Gleam,Glow,Masonry;
        constexpr int32 M=180;
        const FColor Girder=Dye(0x395460),Seam=Dye(0x91a6a4);
        for(int32 I=0;I<M;++I)
        {
            const double T=double(I)/M,Nt=double(I+1)/M;
            if(!Span(T))continue;
            const V P=At(T),R=(At(T,1.)-P).GetSafeNormal2D(),F=R^Z;
            const bool Close=T<.048||T>.949||(T>.459&&T<.545);
            const bool DeepSpan=Close||T>.668;
            const bool Support=I%2==0||!Span(T-1./M)||!Span(Nt);
            // Join the lower flanges with a continuous soffit. The asphalt
            // itself is one-sided and would otherwise vanish from the lake.
            const V DeckA=At(T,-12.1,-.82),DeckB=At(T,12.1,-.82);
            const V DeckC=At(Nt,12.1,-.82),DeckD=At(Nt,-12.1,-.82);
            Frames.Quad(DeckA,DeckB,DeckC,DeckD,Iron);
            // The truss chord stays above both water surfaces on approach.
            // The high river trusses have a deeper double bottom flange
            // and carry each bearing directly under the web node.
            const double Socket=DeepSpan?5.39:3.38;
            if(Support)
                Frames.Chamfer(P-Z*(Socket-.25),F*1.28,Z*.25,R*12.23,.117,Girder,Steel);
            for(double Sign:{-1.,1.})
            {
                const V D=R*Sign;
                const V A=P+D*8.46;
                if(Support)
                    BridgePier(Masonry,Frames,A,F,D,WaterLevel(A.X,A.Y),Socket,Close);
                // Open lattice side girders. Interpolate each panel from the
                // road curve, avoiding chord offsets on a tight bend.
                for(int32 J=0;J<2;++J)
                {
                    const V Here=At(T+(Nt-T)*.5*J,11.67*Sign),There=At(T+(Nt-T)*.5*(J+1),11.67*Sign);
                    // Continuous curved bottom chord between bents, with
                    // a gusset plate and deep joint above each bearing.
                    auto ChordDrop=[DeepSpan](int Node)
                    {
                        const int Phase=Node%4;
                        if(DeepSpan)return Phase==0?5.14:Phase==2?4.47:4.66;
                        return Phase==0?3.14:Phase==2?2.36:2.55;
                    };
                    const V Foot=Here-Z*ChordDrop(I*2+J),Next=There-Z*ChordDrop(I*2+J+1);
                    const V Top=Here-Z*.88,End=There-Z*.88;
                    if(DeepSpan)
                    {
                        const V Mid=(Top+End)*.5;
                        const V Knee=(Foot+Next)*.5;
                        Frames.Beam(Foot-Z*.201,Next-Z*.201,.716,.129,Steel);
                        Frames.Beam(Top-Z*.35,End-Z*.35,.635,.171,Steel);
                        Frames.Beam(Top+D*.155,Knee+D*.155,.303,.247,Steel);
                        Frames.Beam(Knee+D*.155,End+D*.155,.303,.247,Steel);
                        Frames.Beam(Foot-D*.14,Mid-D*.14,.249,.212,Iron);
                        Frames.Beam(Mid-D*.14,Next-D*.14,.249,.212,Iron);
                        Frames.Box(Knee+D*.32,F*.51,D*.102,Z*.323,Iron);
                        Frames.Box(Top+D*.37-Z*.423,F*.642,D*.146,Z*.454,Steel);
                        for(double Bolt:{-1.,1.})
                        {
                            Gleam.Face(Knee+D*.429+F*(Bolt*.26),F*.067*Sign,Z*.067,Seam);
                            Gleam.Face(Top+D*.531+F*(Bolt*.42)-Z*.614,F*.076*Sign,Z*.076,Seam);
                        }
                    }
                    Frames.Beam(Top,End,.58,.36,Girder);
                    Frames.Beam(Foot,Next,.49,.29,Girder);
                    Frames.Beam(Top,Foot,.32,.28,Steel);
                    if(!DeepSpan)
                    {
                        Frames.Beam(Top,Next,.21,.23,Iron);
                        Frames.Beam(Foot,End,.21,.23,Steel);
                    }
                    const bool BearingNode=Support&&J==0;
                    if(BearingNode)
                    {
                        Frames.Chamfer(Foot+D*.49,F*.743,Z*.45,D*.105,.146,DeepSpan?Steel:Oxide,Iron);
                        Frames.Beam(Foot+D*.44,Top+D*.44,.205,.28,Steel);
                        for(double Bolt:{-1.,1.})for(double Web:{-1.,1.})
                            Gleam.Face(Foot+D*.607+F*(Bolt*.498)+Z*(Web*.248),F*.072*Sign,Z*.072,Seam);
                    }
                    else Frames.Box(Foot+D*.19,F*.44,D*.092,Z*.31,Girder);
                    if(Close)
                    {
                        const V Mid=FMath::Lerp(Top,(Foot+Next)*.5,.51)+D*.314;
                        Frames.Box(Mid,F*.28,D*.083,Z*.22,Iron);
                        Gleam.Face(Mid+D*.096,F*.071*Sign,Z*.066,Seam);
                        if(!BearingNode)for(double Bolt:{-1.,1.})
                            Gleam.Face(Foot+D*.294+F*(Bolt*.23),F*.063*Sign,Z*.061,Seam);
                    }
                }
                const V L=P+D*11.92-Z*1.89;
                Frames.Box(L-D*.12,F*.598,D*.153,Z*.222,Iron);
                Gleam.Face(L+D*.044,F*(.48*Sign),Z*.102,Hot);
                Flare(Glow,L+D*.02,F,1.98,.39);
            }
            if(Support)
            {
                Frames.Beam(P-R*11.67-Z*(Socket-.55),P+R*11.67-Z*.92,.28,.31,Iron);
                Frames.Beam(P+R*11.67-Z*(Socket-.55),P-R*11.67-Z*.92,.28,.31,Iron);
            }
        }
        S.Submit(Masonry,TEXT("CourseConcrete"),0,780.f,true);
        S.Submit(Frames,TEXT("CircuitSteel"),0,0,true);
        S.Submit(Gleam,TEXT("Decal"));S.Submit(Glow,TEXT("Glow"),32);
    }

    void StartingGate(FSite& S)
    {
        FBatch Gate,Bulbs,Light,Stripe,Stonework;
        const V C=At(0.);
        const FColor Frame=Dye(0x606673),Edge=Dye(0x98969b),Paint=Dye(0xc9432f);
        // Keep the entire footing outside the continuous steel rails.
        // Tapered board-formed bases carry both the uprights and the braces.
        for(double Sign:{-1.,1.})
        {
            const V B=C+Y*(Sign*14.37);
            const FColor Cast=Dye(0xcdb393);
            const FCourseRing Socket[]={
                {B-Z*1.14,X*2.15,Y*1.89,Grout,0.},
                {B+Z*.38,X*2.15,Y*1.89,Grout,.11},
                {B+Z*.45,X*2.09,Y*1.84,Cast,.12},
                {B+Z*2.48,X*1.93,Y*1.72,Cast,.46},
                {B+Z*2.51,X*1.93,Y*1.72,Paint,.47},
                {B+Z*3.35,X*1.86,Y*1.66,Paint,.63},
                {B+Z*3.38,X*1.86,Y*1.66,Cast,.64},
                {B+Z*4.85,X*1.72,Y*1.54,Cast,.94},
                {B+Z*4.96,X*1.63,Y*1.45,Stone,1.}};
            Loft(Stonework,Socket,UE_ARRAY_COUNT(Socket),16,true,1.13);
            Gate.Chamfer(B+Z*5.03,X*1.63,Y*1.41,Z*.114,.19,Steel,Iron);
            for(double Side:{-1.,1.})
            {
                const V Foot=B+X*(Side*1.17);
                const V Outer=Foot+Y*(.94*Sign),Inner=Foot-Y*(.94*Sign);
                for(double Offset:{-.94,.94})
                {
                    const V Leg=Foot+Y*(Offset*Sign);
                    Gate.Box(Leg+Z*5.23,X*.279,Y*.291,Z*.11,Iron);
                    Gate.Box(Leg+Z*6.86,X*.164,Y*.147,Z*1.64,Frame);
                    Gate.Box(Leg+X*(Side*.162)+Z*6.86,X*.038,Y*.197,Z*1.64,Edge);
                    for(double D:{-1.,1.})
                    {
                        const V Stud=Leg+X*(Side*.219)+Y*(D*.212);
                        Pipe(Gate,Stud+Z*5.32,Stud+Z*5.441,.062,Steel,6);
                    }
                }
                for(int J=0;J<3;++J)
                {
                    const V A=(J%2?Outer:Inner)+Z*(5.34+1.04*J);
                    const V Q=(J%2?Inner:Outer)+Z*(6.38+1.04*J);
                    Gate.Beam(A,Q,.19,.18,Steel);
                    if(Side>0.)Gate.Beam(A-X*(2.34*Side),A,.154,.14,Iron);
                }
                Gate.Beam(Inner+Z*5.36,Inner-Y*(Sign*1.99)+Z*6.82,.262,.256,Frame);
                for(double Level:{5.36,6.83,8.48})
                {
                    Gate.Beam(Outer+Z*Level,Inner+Z*Level,.192,.172,Frame);
                    const V Knee=Inner+Z*Level+X*(Side*.192);
                    Gate.Chamfer(Knee,Y*.263,Z*.224,X*.047,.061,Iron,Steel);
                    for(double Y0:{-.137,.137})
                        Pipe(Gate,Knee+Y*Y0,Knee+Y*Y0+X*(Side*.098),.054,Edge,6);
                }
            }
            // Recessed red optical lenses face both approaches.
            const V Panel=C+Y*(Sign*5.69)+Z*6.105;
            Gate.Chamfer(Panel,Y*2.121,Z*.655,X*1.31,.137,Iron,Steel);
            for(double Face:{-1.,1.})
            {
                const V Front=Panel+X*(Face*1.305);
                Gate.Chamfer(Front,Y*2.034,Z*.553,X*.06,.097,Dark,Frame);
                for(int J=-1;J<=1;++J)
                {
                    const V A=Front+Y*(1.304*J);
                    const V F=X*Face;
                    Pipe(Gate,A+F*.042,A+F*.268,.512,Steel,14);
                    Pipe(Gate,A+F*.178,A+F*.301,.464,Dark,14);
                    Pipe(Bulbs,A+F*.30,A+F*.343,.398,Dye(0xec1c19),14);
                    Pipe(Bulbs,A+F*.34,A+F*.371,.251,Dye(0xff4432),12);
                    Bulbs.Face(A+F*.377+Z*.136+Y*.098,Y*.069,Z*.067,Dye(0xffbe7d));
                    Light.Face(A+F*.39,Y*.749,Z*.768,Dye(0xff3021,1.,.51));
                }
            }
            S.Lamp(B+Z*6.-Y*Sign*3.,12.f,2.25f);
        }
        // Laced steel crosshead with an exposed bolted plate at every node.
        for(double Side:{-1.,1.})
        {
            const V Line=C+X*(Side*1.17);
            for(double H:{6.83,8.48})
            {
                Gate.Box(Line+Z*H,Y*13.53,X*.162,Z*.156,Frame);
                Gate.Box(Line+Z*(H+.153),Y*13.56,X*.217,Z*.044,Edge);
            }
            for(int I=0;I<19;++I)
            {
                const V Node=Line+Y*((I-9)*1.49)+Z*(I%2?8.48:6.83);
                const V Face=Node+X*(Side*.201);
                if(I<18)Gate.Beam(Node,Node+Y*1.49+Z*(I%2?-1.65:1.65),.23,.218,Frame);
                if(Side>0.)Gate.Beam(Node,Node-X*2.34,.19,.168,Iron);
                Gate.Chamfer(Face,Y*.297,Z*.208,X*.053,.081,Steel,Edge);
                for(double Bolt:{-1.,1.})
                    Pipe(Gate,Face+Y*(Bolt*.16),Face+Y*(Bolt*.16)+X*(Side*.103),.068,Edge,6);
            }
        }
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
        S.Submit(Stonework,TEXT("CourseConcrete"),0,0,true);
        S.Submit(Gate,TEXT("CircuitSteel"),0,0,true);
        S.Submit(Bulbs,TEXT("Decal"));S.Submit(Light,TEXT("Glow"),32);
        S.Submit(Stripe,TEXT("CircuitPaint"));
    }


    // The spillway basin broadens towards the gorge. Choose the water texture
    // coordinates in metres, so the existing animated river shader still sees
    // fine wavelets and the nearest banks receive a pale line of white water.
    void Curtain(FSite& S,FBatch& Falls,FBatch& Spray,FBatch& Foam,V P,V R,V Out,double Width,double Drop)
    {
        constexpr int32 M=18;
        for(int32 I=0;I<=18;++I)
        {
            const double T=I/18.;
            for(int32 J=0;J<=M;++J)
            {
                const double U=double(J)/M;
                const double Phase=P.X*.54+P.Y*.19;
                const double Braid=FMath::Sin(U*32.+Phase+.72*T)+.61*FMath::Sin(U*46.-T*3.7);
                const V Start=P+R*((U-.5)*Width*(1.+.085*T*T)+.11*T*Braid);
                const double Jitter=(.13+.34*T)*Braid;
                // Fast jets throw further. A distinct integer UV island per sill
                  // decorrelates the animated ribbons without a wrap at the foot.
                  const double Throw=.48+.066*FMath::Sin(Phase*1.35);
                  const V Q=Start+Out*(Drop*(Throw*T+.08*T*T)+Jitter)-Z*(Drop*(.12*T+.88*T*T));
                const V Jet=(Out*T+Z*(1.-T)+R*(.16*Braid)).GetSafeNormal();
                const uint32 K=Falls.Add(Q,Jet,Mix(Dye(0xafd6f2),FColor::White,.76+Braid*.19),U,1.+FMath::Abs(FMath::FloorToInt(Phase))%17+.998*T);
                if(I&&J)Falls.Ring(M,K);
            }
        }
        const V Base=P+Out*((.56+.066*FMath::Sin((P.X*.54+P.Y*.19)*1.35))*Drop)-Z*Drop;
        for(int32 I=0;I<25;++I)
        {
            const double Size=S.Rand(.06,.29)*Width;
            const V K=Base+R*S.Rand(-Width*.51,Width*.51)+Out*S.Rand(-2.,Width*.27);
            Spray.Face(K+Z*(Size*.32),R*Size,Z*(Size*.71),Dye(0xc5eafa,1.,S.Rand(.11,.33)));
            Foam.Face(K+Z*.29,R*(Size*1.72),Out*Size,Dye(0xbbf0f3,1.,S.Rand(.16,.44)));
        }
    }
    // At the spillway the road is 40 m above the lower river. Keep a
    // separate, level pool behind a rock sill instead of bending the sea.
    constexpr double PoolZ=30.5,PoolSouth=-165.;
    double WestBank(double Y0){return 263.-72.*Smooth(-76.,121.,Y0);}
    double WaterLevel(double A,double B)
    {
        return A>=WestBank(B)&&A<=540.&&B>=PoolSouth&&B<=201.+(A-301.)*.25?PoolZ:0.;
    }
    // Both sides are visible in a hairpin, under a bridge or on a reverse
    // camera. Keep the two windings separate for the rock normal mapping.
    void RockWall(FBatch& B,V P,V Q,double Bed,FColor Color)
    {
        if(P.Z<=Bed&&Q.Z<=Bed)return;
        const V L(P.X,P.Y,Bed),R(Q.X,Q.Y,Bed);
        B.Quad(P,Q,R,L,Color);
        B.Quad(Q,P,L,R,Color);
    }
    // Build just the western reach from Water's river spline, in course coordinates.
    // Use its tessellated banks and currents on our runtime terrain. There is no
    // landscape, editable WaterZone or cooked water tiles in this race.
    bool NativeReach(FSite& S)
    {
        if(!FApp::CanEverRender()||FParse::Param(FCommandLine::Get(),TEXT("CRStandardReach")))return false;
        UWorld* World=S.Owner->GetWorld();
        if(!World||!S.Material(TEXT("RiftNativeReach"),0)||!S.Material(TEXT("RiftReachBed"),0))return false;
        FActorSpawnParameters Spawn;
        Spawn.ObjectFlags=RF_Transient;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Spawn.Owner=S.Owner;
        auto* Source=World->SpawnActor<AWaterBodyRiver>(FVector::ZeroVector,FRotator::ZeroRotator,Spawn);
        if(!Source)return false;
        ON_SCOPE_EXIT { Source->Destroy(); };
        Source->SetActorEnableCollision(false);
        auto* Body=Cast<UWaterBodyRiverComponent>(Source->GetWaterBodyComponent());
        auto* Line=Source->GetWaterSpline();
        if(!Body||!Line||!Body->GetWaterSplineMetadata())return false;
        Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Body->SetCanEverAffectNavigation(false);
        // Northbound current through the bend. X, Y, breadth, depth, speed (metres).
        struct FStation { double A,B,Span,Depth,Speed; };
        constexpr FStation Stations[]={
            {-462,-380,235,6.,.67},{-466,-190,210,6.,.84},{-466,-146,210,5.,.97},{-473,-108,202,4.,1.24},
            {-480,-70,195,3.8,1.58},{-477,-44,204,3.2,1.88},{-467,-18,203,2.4,2.42},
            {-452,10,205,2.2,2.59},{-451,44,217,3.1,1.76},{-457,79,224,4.8,1.35},
            {-466,125,218,5.3,.91},{-466,175,218,6.,.78},{-463,370,229,6.,.64}};
        Line->ClearSplinePoints(false);
        for(const auto& K:Stations)
            Line->AddSplinePoint(V(K.A*100.,K.B*100.,0.),ESplineCoordinateSpace::Local,false);
        Line->UpdateSpline();
        constexpr int Count=UE_ARRAY_COUNT(Stations);
        const auto* Meta=Body->GetWaterSplineMetadata();
        if(Meta->Depth.Points.Num()!=Count||Meta->RiverWidth.Points.Num()!=Count||Meta->WaterVelocityScalar.Points.Num()!=Count)
            return false;
        for(int I=0;I<Count;++I){
            Body->SetRiverWidthAtSplineInputKey(I,Stations[I].Span*100.);
            Body->SetRiverDepthAtSplineInputKey(I,Stations[I].Depth*100.);
            Body->SetWaterVelocityAtSplineInputKey(I,Stations[I].Speed*100.);
        }
        UE::Geometry::FDynamicMesh3 Mesh;
        Mesh.EnableAttributes();
        Mesh.Attributes()->EnablePrimaryColors();
        if(!static_cast<UWaterBodyComponent*>(Body)->GenerateWaterBodyMesh(Mesh,nullptr)||Mesh.TriangleCount()<2)return false;
        // The native spline mesh is very wide. Sample the flow along its axis,
        // keeping a conforming border with the downstream procedural lake.
        TArray<V> Samples;
        // The plugin emits pairs of bank vertices. Fall back to the original
        // flow if a different tessellator cannot supply monotonic stations.
        if((Mesh.VertexCount()&1)!=0||Mesh.MaxVertexID()!=Mesh.VertexCount())return false;
        for(int I=0;I<Mesh.VertexCount();I+=2)
        {
            const V Mid=(Mesh.GetVertex(I)+Mesh.GetVertex(I+1))*.005;
            if(Mid.ContainsNaN()||(!Samples.IsEmpty()&&Samples.Last().Y>=Mid.Y))return false;
            Samples.Add(Mid);
        }
        if(Samples.Num()<2)return false;
        FBatch Surface;
        constexpr int Across=62,Rows=112;
        for(int I=0;I<=Rows;++I)
        {
            const double F=2.*I/Rows-1.;
            const double Y0=F*(153.+172.*F*F);
            int Next=1;
            while(Next+1<Samples.Num()&&Samples[Next].Y<Y0)++Next;
            const V A=Samples[Next-1],B=Samples[Next];
            const V Axis=FMath::Lerp(A,B,Sat((Y0-A.Y)/FMath::Max(.01,B.Y-A.Y)));
            const float Key=Line->FindInputKeyClosestToWorldLocation(Axis*100.);
            const V Velocity=Body->GetWaterVelocityVectorAtSplineInputKey(Key)*.01;
            const double Width=Body->GetRiverWidthAtSplineInputKey(Key)*.01;
            for(int J=0;J<=Across;++J)
            {
                // Concentrate geometry in the near reach and keep a continuous far apron.
                const double U=J/double(Across)*2.-1.;
                const double X0=-469.+U*(85.+(U>0.?31.:61.)*U*U);
                // Bend the outer seam downstream of the gravel bed, where the flow joins the lake.
                const double Mouth=FMath::Abs(Y0)+Smooth(282.,309.,FMath::Abs(Y0))*(9.*FMath::Sin(.061*X0)+5.7*FMath::Cos(.117*X0));
                const double Border=Smooth(-615.,-587.,X0)*(1.-Smooth(-375.,-353.,X0))*(1.-Smooth(286.,317.,Mouth));
                const double Gradient=Smooth(.08,.51,FMath::Abs(X0-Axis.X)/Width);
                const double H=FMath::Lerp(-1.,.026+.011*FMath::Sin(.39*X0+.26*Y0),Border);
                double Fast=Velocity.Size2D()*(1.-.67*Gradient);
                const uint32 K=Surface.Add(V(X0,Y0,H),Z,FColor::White,Fast,FMath::Atan2(Velocity.Y,Velocity.X));
                if(I&&J)Surface.Ring(Across,K,false);
            }
        }
        UE_LOG(LogTemp,Display,TEXT("ReachTest WaterBodyRiver stations=%d sections=%d tris=%d"),Count,Samples.Num(),Surface.ProcIndexBuffer.Num()/3);
        Surface.SectionLocalBox=Surface.SectionLocalBox.ExpandBy(FVector(0,0,13.));
        S.Submit(Surface,TEXT("RiftNativeReach"));
        return true;
    }
    void Water(FSite& S)
    {
        S.UseNativeReach=NativeReach(S);
        FBatch River,Bed;
        // Reuse the lake's exact submerged perimeter. Formerly a second,
        // animated lake was being shaded through the water in every frame.
        constexpr int BedLast=26,BedStart=35,BedEnd=97;
        // These strips are below every deck, including the overflow channels.
        // Set the UV seams in the horizontal flows away from the driving line.
        constexpr int32 M=172,Rows=132;
        for(int32 I=0;I<=Rows;++I)
        {
            const double Dy=1200.*I/Rows-600.;
            for(int32 J=0;J<=M;++J)
            {
                const double Dx=1080.*J/M-540.;
                const double Height=.067*FMath::Sin(Dx*.65+Dy*.15)*FMath::Cos(.44*Dy);
                const bool InBed=S.UseNativeReach&&J<=BedLast&&I>=BedStart&&I<=BedEnd;
                const double ShelfRise=Smooth(-386.,-374.,Dx);
                const V P(Dx,Dy,InBed?(-4.1+.75*FMath::Sin(.061*Dx+.027*Dy)+.32*FMath::Cos(.127*Dy)+1.2*ShelfRise):Height);
                const uint32 K=River.Add(P,Z,FColor::White,Dx,Dy);
                if(InBed)
                {
                    const uint32 B=Bed.Add(P,Z,FColor::White,Dx*.168,Dy*.168);
                    if(I>BedStart&&J)Bed.Ring(BedLast,B,false);
                }
                if(I&&J&&(!InBed||I==BedStart))River.Ring(M,K,true);
            }
        }
        // The near grid ends at 540 x 600 m while the first ridge
        // starts 660-745 m from the centre. Extend all four boundaries
        // with sparse strips down to the mountain foot, keeping the
        // exact shoreline vertices and the same world-space UVs.
        auto Horizon=[&](int First,int Stride,int Count){
            for(int I=0;I<=Count;++I){
                const V P=River.ProcVertexBuffer[First+Stride*I].Position*.01;
                const V Q(P.X*2.35,P.Y*2.35,-.28);
                River.Add(P,Z,FColor::White,P.X,P.Y);
                const uint32 K=River.Add(Q,Z,FColor::White,Q.X,Q.Y);
                if(I)River.Ring(1,K,true);
            }
        };
        Horizon(0,1,M);
        Horizon(M,M+1,Rows);
        Horizon((Rows+1)*(M+1)-1,-1,M);
        Horizon(Rows*(M+1),-(M+1),Rows);
        constexpr int32 Across=56;
        for(int I=0;I<=80;++I)
        {
            const double T=I/80.;
            for(int J=0;J<=Across;++J)
            {
                const double Left=WestBank(FMath::Lerp(PoolSouth,173.5,T));
                const double A=FMath::Lerp(Left,540.,J/double(Across));
                const double B=FMath::Lerp(PoolSouth,201.+(A-301.)*.25,T);
                const uint32 K=River.Add({A,B,PoolZ+.052*FMath::Sin(.39*A+.27*B)},Z,FColor::White,A,B);
                if(I&&J)River.Ring(Across,K,true);
            }
        }
        S.Submit(River,TEXT("RiftLake"));
        if(S.UseNativeReach)S.Submit(Bed,TEXT("RiftReachBed"));
    }

    // Slanted strata, a bevel at the crown and continuously varying normals
    // retain plane changes without a visibly faceted silhouette at road level.
    void Crag(FBatch& B,V C,V Size,double Angle,double Seed,FColor Tint,int32 M)
    {
        const V R(FMath::Cos(Angle),FMath::Sin(Angle),0);
        const V D=Z^R;
        // Fractured shelves share a sloping bedding plane, with bevels at the lips.
        constexpr double Steps[]={-.58,.16,.32,.38,.61,.66,.85,.96,1.};
        constexpr double Scale[]={1.16,1.03,.96,.81,.79,.64,.58,.35,.002};
        // Asymmetric mineral fractures, with the local strike rotating
        // continuously along the island rather than at regular intervals.
        const double Key=Seed+FMath::Sin(C.X*.29+C.Y*.407)*2.1;
        const double Split=FMath::Cos(Key*2.73);
        const double CutAngle=Key*.71;
        const double Tilt=FMath::Sin(Key+1.6);
        // Distant boulders and submerged rubble use just the main planes.
        // Retain every bevel only on the large shore and dam faces.
        constexpr int32 Sparse[]={0,1,4,8};
        const bool Detailed=M>=13;
        const int32 Rings=Detailed?UE_ARRAY_COUNT(Steps):UE_ARRAY_COUNT(Sparse);
        const int32 First=B.ProcVertexBuffer.Num();
        for(int32 Row=0;Row<Rings;++Row)
        {
            const int32 I=Detailed?Row:Sparse[Row];
            const double H=Steps[I];
            for(int32 J=0;J<=M;++J)
            {
                const double A=J==M?0.:Tau*J/M;
                const double Jag=.19*FMath::Sin(A*3.+H*.72+Key)+.077*FMath::Sin(A*5.-H*1.7+Seed*2.);
                const double Slot=FMath::Square(Sat(1.-FMath::Abs(FMath::Sin(2.*A+CutAngle-.4*H))*3.52));
                const double Chip=.5+.5*FMath::Sin(A*7.+Seed*3.1+H*.55);
                const double Plane=FMath::Max(.72,FMath::Max(FMath::Abs(FMath::Cos(A-CutAngle)),FMath::Abs(FMath::Sin(A-CutAngle))));
                const double Dist=Scale[I]*(.832+.123/Plane+Jag*.78-.089*Chip-.16*Slot);
                const double Fault=(I>0&&I<8)?(.19*Jag-.106*Chip+.086*Split*H):0.;
                const double Az=FMath::Cos(A),Bz=FMath::Sin(A);
                const double Incline=.35*Tilt;
                const double Slope=.27*FMath::Cos(Key+.13);
                const bool Ledge=I==2||I==4||I==6;
                V P=C+R*((Az*Dist+H*Incline)*Size.X)+D*((Bz*Dist+H*Slope)*Size.Y)
                    +Z*((H+Fault+Scale[I]*(.19*Jag+.54*(Az*Slope-Bz*Incline)-.045*Chip-.09*Slot))*Size.Z);
                // The old final ring had a 0.2% radius, even on flat
                // sedimentary rocks. Cut an oblique bench INSIDE the
                // preceding outline, leaving the waterline and base intact.
                if(I==8&&C.Z+.23*Size.Z>1.)
                {
                    const V Shoulder=B.ProcVertexBuffer[First+(Row-1)*(M+1)+J].Position*.01;
                    const double Lip=.73+.11*Split+.095*Jag-.26*Slot-.12*Chip;
                    const V Edge=C+R*(Incline*Size.X)+D*(Slope*Size.Y)+Z*Size.Z;
                    const V Target=FMath::Lerp(Edge,Shoulder,Lip);
                    const double Recess=(.036+.049*Chip+.056*Slot+.09*Jag-.067*(Az*Slope-Bz*Incline))*Size.Z;
                    P=V(Target.X,Target.Y,FMath::Max(Shoulder.Z+.02,Edge.Z-Recess));
                }
                const V Normal=(R*(Az+.33*Jag)+D*(Bz-.40*Jag)+Z*(I==8?3.5:I==7?.72:Ledge?.84:.19)).GetSafeNormal();
                const FColor Mineral=Mix(Tint,Dye(0x9d8c77),Sat(.21+.32*Split));
                const FColor Bedding=Mix(Dye(0x233541),Mineral,.48+.37*H+Jag*.68+(Ledge?.17:-.045)-.24*Slot);
                const double Moss=Sat(.48+.4*FMath::Sin(A*4.+Seed)+.21*FMath::Cos(A*7.-Seed));
                const FColor Color=Mix(Bedding,Dye(0x777f58),Moss*(I>=7?.55:Ledge?.25:.05));
                const uint32 K=B.Add(P,Normal,Color);
                if(I&&J)B.Ring(M,K);
            }
        }
        // A decoration high on a shelf has no guaranteed overlap with the
        // triangles below its overhang. Drop its exact footprint down to
        // the submerged bed. Never enlarge it towards a road or a jump.
        const uint32 Crown=First+(Rings-1)*(M+1);
        const uint32 Cap=B.Add(C+R*(.35*Tilt*Size.X)+D*(.27*FMath::Cos(Key+.13)*Size.Y)
                            +Z*Size.Z,Z,Tint);
        for(int32 J=0;J<M;++J)
        {
            const uint32 K=Crown+J;
            B.ProcIndexBuffer.Append({Cap,K+1,K});
        }
        if(C.Z<=0.)return;
        const FColor Foot=Mix(Dye(0x1d2b37),Tint,.29);
        const uint32 Bottom=B.Add({C.X,C.Y,-4.},-Z,Foot);
        for(int32 J=0;J<=M;++J)
        {
            const auto& Src=B.ProcVertexBuffer[First+J];
            const V P=Src.Position*.01;
            const V Outward=Src.Normal.GetSafeNormal2D();
            const uint32 L=B.Add({P.X,P.Y,FMath::Min(-4.,P.Z-.3)},Outward,Foot);
            if(!J)continue;
            const uint32 K=First+J;
            B.Link(L-1,L,K,K-1);
            B.ProcIndexBuffer.Append({Bottom,L-1,L});
        }
    }


    // Continuous bank down to the water. Three stepped shelves curve around
    // both bridge abutments instead of ending in a cut plane over the river.
    V Shelf(double T,double U)
    {
        const double B=FMath::Min(FMath::Min(T,1.-T),FMath::Abs(T-.502));
        const double Bridge=1.-Smooth(.019,.063,B);
        const double Spare=Smooth(.659,.681,T)*(1.-Smooth(.82,.84,T));
        const double Start=13.7+Spare*57.5;
        const double Top=.38+.25*FMath::Sin(T*83.)+.34*FMath::Sin(T*32.-.23)+.09*FMath::Sin(T*267.);
        const double Jag=FMath::Sin(T*352.+U*.015)+.4*FMath::Sin(T*650.+U*.02);
        const double Flute=FMath::Cos(135.*T+.10*U)+.53*FMath::Sin(594.*T-.074*U);
        // Three erosion terraces. Their long bedding lines run across gullies.
        // Narrow erosional cuts are confined to the crest, away from the deck.
        const double Fault=FMath::Sin(T*84.+.9*FMath::Sin(T*161.));
        const double Skew=1.+.14*Fault+.06*FMath::Sin(251.*T);
        const double Depth=U*Skew;
        const double Bench=Smooth(2.4,4.5,Depth)-Smooth(5.2,6.6,Depth)
                         +.95*(Smooth(7.,8.7,Depth)-Smooth(10.3,12.7,Depth));
        const double Rib=Smooth(4.,24.,U)*(1.-Smooth(34.,68.,U));
        const double Fissure=FMath::Square(Sat(.17+.85*FMath::Sin(T*798.+.28*U+Fault*1.3)));
        const double Rough=Smooth(.1,2.1,U)*(1.-Smooth(13.,31.,U));
        const double Run=U*(1.+.066*Jag)+2.4*Flute*Rib-.84*Bench
            +Rough*(1.72*Fissure+.37*FMath::Sin(T*1450.-U*.93));
        const double Grade=FMath::Max(.067,.37+.23*Top+.041*Jag);
        const double Rise=3.+21.*Sat(Top+.17)+1.4*Jag;
        const double Cut=Rise*(.24*Smooth(.3,3.8,Depth)+.38*Smooth(5.5,7.8,Depth)+.38*Smooth(10.,14.,Depth));
        const double Channels=FMath::Square(Sat(.52+.55*FMath::Sin(170.*T-U*.039+1.47*Fault)));
        const double Crest=FMath::Abs(FMath::Sin(75.*T+.018*U+.85*Fault));
        const double Apex=Smooth(15.,58.,U)*(1.-Smooth(113.,160.,U));
        const double Erosion=(.73*FMath::Cos(T*972.+U*.23)+1.5*Fault)*Smooth(1.,9.,U)
                           +Apex*(11.7*(1.-Crest)-14.8*Channels+3.1*Flute);
        const double Height=Grade*U+Cut+Erosion-1.-Smooth(53.,164.,U)*U*.217
            -Rough*(2.3*Fissure+.61*FMath::Sin(T*718.+U*1.6));
        V P=At(T,-Start-Run,Height);
        // A sloping shingle bank instead of a sheer vertical skirt along the separate viaduct.
        const double Shore=Smooth(.666,.679,T)*(1.-Smooth(.823,.834,T));
        P.Z=FMath::Lerp(P.Z,-3.+.54*Jag,Shore*(1.-Smooth(0.,45.,U)));
        const double Gully=FMath::Sin(T*193.+2.14*Fault+.051*U);
        const double BenchRock=FMath::Cos(T*507.-.074*U+.82*Gully);
        P.Z+=Shore*Smooth(5.,27.,U)*Flute*3.1;
        P.Z+=Shore*Smooth(22.,44.,U)*(1.-Smooth(89.,151.,U))
             *(4.2*BenchRock-8.6*Smooth(.55,.99,Gully)+2.4*FMath::Sin(T*786.+.24*U));
        P.Z=FMath::Lerp(P.Z,-12.,Bridge);
        // Beyond the north viaduct the outer normals converge. Sink the
        // shelf before the convergence, with a different beach on each spur.
        const double Cove=1.-Smooth(.038,.088,FMath::Abs(T-.5));
        const double Retreat=55.+6.*FMath::Sin(205.*T)+4.*Jag;
        const double Outer=(1.-Smooth(.091,.126,FMath::Abs(T-.5)))*Smooth(97.+7.*Jag,159.,U);
        P.Z=FMath::Lerp(P.Z,-9.+Jag,FMath::Max(Outer,Cove*Smooth(Retreat,Retreat+66.,U)));
        return P;
    }
    // Bedrock exposed by the road cut. Worn faces taper towards the top.
    // The cleft on the exposed flank moves diagonally through the bedding.
    // The buried ring closes the foot without widening it into the road.
    void Outcrop(FBatch& B,V P,V Along,double Radius,double Depth,double H,double Seed,FColor Tint)
    {
        const V Across=Z^Along;
        const int32 M=Radius>8.?9:8;
        const double Dip=FMath::Cos(Seed*.81);
        const double Split=.36+.14*FMath::Sin(Seed*3.34);
        const double Taper=.5+.5*FMath::Cos(Seed*2.7);
        const double Heights[]={0.,.04,Split,Split+.043,.73+.084*Taper,.908};
        const double Scales[]={1.,1.,.96,.625+.127*Taper,.71+.13*Taper,.53+.21*Taper};
        const uint32 Start=B.ProcVertexBuffer.Num();
        for(int32 I=0;I<6;++I)
        {
            const double F=Heights[I];
            for(int32 J=0;J<=M;++J)
            {
                const double A=Tau*(J%M)/M+.11*Dip+.28*F*FMath::Sin(Seed);
                const double Ax=FMath::Cos(A),Ay=FMath::Sin(A);
                const double Break=.135*FMath::Sin(3.*A+Seed+.83*F)+.13*FMath::Cos(A*5.-Seed+F*.85);
                const double Crack=FMath::Square(Sat((Ay-.32)*1.6))*Sat(1.-FMath::Abs(Ax-Dip*(F-.52))*3.);
                const double Factor=Scales[I]*(.932+Break-.25*Crack);
                // The two layers rest on one bedding plane. The upper
                // course is wider near its lip and retreats into the hill.
                const double L=Ax*Factor+.22*F*Dip;
                const double R=Ay*Factor-.093*F;
                const double Top=F+.135*Dip*L+.094*R+.137*Break-.052*Crack;
                const V Q=P+Along*(L*Radius)+Across*(R*Depth);
                const V Normal=(Along*(Ax*.48+Break)+Across*Ay+Z*(I==2?.85:I==5?1.84:.16)).GetSafeNormal();
                const double Light=F*.74+.2+Break*.49-.25*Crack+(I==2?.27:I==3?-.281:0.);
                const FColor Bedding=Mix(Dye(0x202c3b),Tint,Light);
                const double Lichen=(I==5?.83:I==2?.49:.065)*Sat(.58+.62*FMath::Sin(Seed+3.*A));
                const FColor Col=Mix(Bedding,Dye(0x989655),Lichen);
                const uint32 K=B.Add(V(Q.X,Q.Y,I==0?FMath::Min(-5.,P.Z-H*.55):P.Z+H*Top),Normal,Col);
                if(I&&J)B.Ring(M,K);
            }
        }
        // Follow the break lines with the lighting as well as the silhouette.
        // Bias each normal toward one neighbouring plane to preserve fractures.
        for(int32 I=1;I<6;++I)
        {
            for(int32 J=0;J<M;++J)
            {
                const uint32 K=Start+I*(M+1)+J;
                auto& Vertex=B.ProcVertexBuffer[K];
                const V Next=B.ProcVertexBuffer[K+1].Position-Vertex.Position;
                const V Up=Vertex.Position-B.ProcVertexBuffer[K-M-1].Position;
                const V FaceNormal=(Next^Up).GetSafeNormal();
                const V Nrm=(Vertex.Normal*.49+FaceNormal*.71).GetSafeNormal(1.e-9,Vertex.Normal);
                Vertex.Normal=Nrm;
                Vertex.Tangent=FProcMeshTangent(((FMath::Abs(Nrm.Z)<.9?Z:Y)^Nrm).GetSafeNormal(),false);
                if(J==0)
                {
                    B.ProcVertexBuffer[K+M].Normal=Nrm;
                    B.ProcVertexBuffer[K+M].Tangent=Vertex.Tangent;
                }
            }
        }
        const uint32 Cap=B.Add(P+Z*H+Along*(.27*Dip*Radius)-Across*(Depth*.083),Z,Tint);
        for(int32 J=0;J<M;++J)
        {
            const uint32 A=Start+5*(M+1)+J;
            B.ProcIndexBuffer.Append({Cap,A+1,A});
        }
    }

    // One bank of angular scree costs eighteen triangles per fragment.
    // The bottom edge always bites into its parent shelf or into the water.
    void Shale(FBatch& B,V P,V Along,double W,double D,double H,double Phase,FColor Color)
    {
        const V Across=Z^Along;
        const double Dip=.21*FMath::Sin(Phase*1.6);
        const uint32 Start=B.ProcVertexBuffer.Num();
        for(int J=0;J<6;++J)
        {
            const double A=Tau*J/6.+Phase;
            const double U=FMath::Cos(A),R=FMath::Sin(A);
            const double Flake=.86+.14*FMath::Cos(Phase+3.*A);
            const V Side=Along*(W*U)+Across*(D*R);
            const V Nrm=(Along*U+Across*R).GetSafeNormal();
            const V Rim=P+Side*(Flake*.76)+Z*(H*(.58+U*Dip+.13*R));
            B.Add(P+Side*Flake-Z*FMath::Max(1.02,H*.74),Nrm,Mix(Dye(0x1c2832),Color,.17));
            B.Add(Rim,(Nrm+Z*.46).GetSafeNormal(),Mix(Dye(0x314253),Color,.69+.26*U));
        }
        const uint32 Peak=B.Add(P+Z*H+Along*(W*Dip),Z,Color);
        for(int J=0;J<6;++J)
        {
            const uint32 A=Start+2*J,Q=Start+2*((J+1)%6);
            B.Link(A,Q,Q+1,A+1);
            B.ProcIndexBuffer.Append({Peak,Q+1,A+1});
        }
    }

    // Young branches keep their separate taper and point down into the
    // crotch. Overlap both lengths slightly to avoid an open elbow.
    void Limb(FBatch& Wood,V Root,V Tip,double BaseWidth,double TipWidth,FColor Bark)
    {
        const V Direction=(Tip-Root).GetSafeNormal();
        const V Side=((FMath::Abs(Direction.X)<.8?X:Y)^Direction).GetSafeNormal();
        const V Across=Direction^Side;
        const FColor Shadow=Mix(Dye(0x291e1a),Bark,.43);
        const uint32 First=Wood.ProcVertexBuffer.Num();
        for(int I=0;I<3;++I)
        {
            const V Normal=Side*FMath::Cos(Tau*I/3.)+Across*FMath::Sin(Tau*I/3.);
            Wood.Add(Root+Normal*BaseWidth-Direction*(.58*BaseWidth),Normal,Shadow,I/3.,0.);
            Wood.Add(Tip+Normal*TipWidth+Direction*(.4*TipWidth),Normal,Bark,I/3.,1.);
        }
        for(int I=0;I<3;++I)
        {
            const uint32 A=First+2*I,B=First+2*((I+1)%3);
            Wood.Link(A,B,B+1,A+1);
        }
    }

    // One tuft is two raked sprays attached to a real branch. The texture's
    // base is tucked into the wood, and only the broken tip outlines the sky.
    void Sprig(FBatch& Leaves,V Centre,V Width,V Rise,FColor Shade,FColor Tip)
    {
        const V Normal=(Rise^Width).GetSafeNormal(1.e-9,Z);
        const uint32 K=Leaves.Add(Centre+Rise-Width,Normal,Tip,0,0);
        Leaves.Add(Centre+Rise+Width,Normal,Tip,1,0);
        Leaves.Add(Centre-Rise+Width,Normal,Shade,1,1);
        Leaves.Add(Centre-Rise-Width,Normal,Shade,0,1);
        Leaves.Link(K,K+1,K+2,K+3);
    }

    // A convex leaf mass with a lifted centre and two lowered, swept tips.
    // Keep the original UV island intact. Arc normals run round the crown
    // instead of lighting the entire broad side as one rectangular sheet.
    void Plume(FBatch& Leaves,V Centre,V Width,V Rise,V Bow,FColor Shade,FColor Tip)
    {
        const V Out=(Rise^Width).GetSafeNormal(1.e-9,Z);
        const V Tangent=Width.GetSafeNormal();
        const V Lift=Rise.GetSafeNormal();
        const uint32 Start=Leaves.ProcVertexBuffer.Num();
        for(int J=-1;J<=1;++J)
        {
            const V Mid=Centre+Width*J+(J?(-Bow*.39-Rise*.11):Bow*.58);
            const V Nrm=Out+Tangent*(J*.62);
            const double U=.5+.5*J;
            Leaves.Add(Mid+Rise*(J?.88:1.04),(Nrm+Lift*.79).GetSafeNormal(1.e-9,Z),
                       J?Mix(Tip,Shade,.14):Tip,U,0.);
            Leaves.Add(Mid-Rise,(Nrm-Lift*.11).GetSafeNormal(1.e-9,Z),Shade,U,1.);
        }
        Leaves.Link(Start,Start+2,Start+3,Start+1);
        Leaves.Link(Start+2,Start+4,Start+5,Start+3);
    }

    // Silhouettes facing the high lane need a continuous profile from the
    // flared root to the leader. A compact trunk shares each ring across
    // the two bends; the wind is largely parallel to the adjacent road.
    void BankTree(FBatch& Pines,FBatch& Leaves,FBatch& Wood,V P,V Down,double H,double Seed,bool Alder,bool Close=false)
    {
        if(!Alder&&Pines.PlantSpruce(P,H,Seed))return;
        if(Alder&&Pines.Forest)
        {
            double Side=0.;
            const double Station=CRRiverCourse::Project(P*100.,Side);
            if(Pines.Forest->Broadleaf(P*100.,H*100.,Seed,V::Dist2D(P*100.,CRRiverCourse::Point(Station))))return;
        }
        Down=Down.GetSafeNormal2D(1.e-9,Y);
        const V Along=Z^Down;
        const double Bend=FMath::Sin(Seed*2.7+.13*P.X);
        const double Lean=Bend<0.?-1.:1.;
        const V Wind=(Along*Lean+Down*(.12+.27*FMath::Abs(Bend))).GetSafeNormal2D();
        const V Cross=Z^Wind;
        const V Heel=P-Z*(.22*H);
        const V Root=P+Wind*(.022*H);
        const V Joint=P+(Z*.18+Wind*(Alder?.068:.024)-Cross*(.038*Bend))*H;
        const V Fork=P+(Z*(Alder?.31:.37)+Wind*(Alder?.156:.062))*H;
        const V BendPoint=Fork+(Z*.19+Wind*(Alder?.047:.039)+Cross*(.049*Bend))*H;
        const V Top=P+(Z*(Alder?.755:.945)+Wind*(Alder?.29:.105))*H;
        const FColor Bark=Alder?Dye(0x786052):Dye(0x674932);
        const FColor Inner=Mix(Bark,Dye(0x2b221d),.47);
        const double Girth=(Alder?.053:.035)*H;
        const V U=Wind*Girth,V0=Cross*Girth;
        const FCourseRing Trunk[]={
            {Heel,U*1.38,V0*1.25,Inner,0.},{Root,U*1.28,V0*1.20,Bark,.18},
            {Joint,U*.95,V0*.82,Bark,.34},{Fork,U*.81,V0*.72,Inner,.53},
            {BendPoint,U*.57,V0*.54,Bark,.71},{Top,U*.15,V0*.14,Inner,1.}};
        Loft(Wood,Trunk,UE_ARRAY_COUNT(Trunk),Close?5:3,false);
        if(Close)
        {
            const V Foot=Root+(Z*.093-Wind*.017)*H;
            for(double Side:{-1.,1.})
                Limb(Wood,Foot,Root+(Cross*(.143*Side)-Wind*.083-Z*.071)*H,
                     Girth*.71,Girth*.19,Bark);
        }
        if(Alder)
        {
            const FColor Light=Mix(Dye(0x83a878),Dye(0xf0af57),.48+.49*FMath::Cos(Seed*5.));
            const FColor DarkLeaf=Mix(Dye(0x334638),Light,.21);
            // A low counterbranch balances the long windward sweep. Each
            // primary fork has separate secondary ends with staggered pads.
            for(int32 I=0;I<4;++I)
            {
                const double Angle=I==0?3.29+.22*Bend:I==1?.19+.41*Bend:I==2?1.46:-1.64;
                const V D=Wind*FMath::Cos(Angle)+Cross*FMath::Sin(Angle);
                const V Across=Z^D;
                const V Origin=I==0?Fork:I==1?FMath::Lerp(Fork,BendPoint,.48):BendPoint;
                const double Extent=I==0?.358:I==1?.356:.174+.044*Bend;
                const double Sway=FMath::Sin(Seed*3.48+I*1.73);
                const V Elbow=Origin+(D*(.49*Extent)+Z*(.132+.038*Sway)+Across*(.042*Bend))*H;
                const V Branch=Origin+(D*Extent+Z*(.193+.064*Sway))*H;
                const double Span=(.181+.037*FMath::Sin(Seed+I*2.63))*H;
                const V Crown=Branch+Z*(Span*.36);
                if(Close||I<2)
                {
                    Limb(Wood,Origin,Elbow,H*(.029-.003*I),H*.019,Bark);
                    Limb(Wood,Elbow,Branch,H*.019,H*.008,Bark);
                }
                else Limb(Wood,Origin,Branch,H*.018,H*.007,Bark);
                const FColor Sun=Mix(Light,DarkLeaf,.15-.13*Sway);
                Plume(Leaves,Crown,Across*(Span*1.32),(Z+D*.21)*(Span*.88),D*(Span*.57),DarkLeaf,Sun);
                Sprig(Leaves,Crown,D*(Span*1.36),(Z-Across*.32)*(Span*.85),DarkLeaf,Sun);
                Sprig(Leaves,Crown+Z*(.33*Span),Across*(Span*1.21),D*(Span*1.37)+Z*(Span*.39),DarkLeaf,Sun);
                if(I<(Close?3:1))
                {
                    const V Bud=Elbow+(Across*(Sway<0.?-.122:.124)+D*.062+Z*.168)*H;
                    Limb(Wood,Elbow,Bud,H*.014,H*.005,Bark);
                    Plume(Leaves,Bud+Z*(Span*.195),D*Span,(Z+Across*.34)*(.71*Span),
                          Across*(.43*Span),DarkLeaf,Light);
                    Sprig(Leaves,Bud+Z*(Span*.167),Across*Span,(Z-D*.27)*(.74*Span),DarkLeaf,Sun);
                }
            }
            Plume(Leaves,Top,Wind*(H*.234),Z*(H*.163),Cross*(H*.086),DarkLeaf,Light);
            Sprig(Leaves,Top,Cross*(H*.193),(Z+Wind*.34)*(H*.153),DarkLeaf,Light);
            return;
        }
        const FColor Tips=Mix(Dye(0x6a9787),Dye(0xc5bd86),.47+.43*FMath::Sin(Seed));
        const FColor Deep=Dye(0x354754);
        // Long, downward-swept branches open out below short rising tips.
        // Needle sprays split at the elbow with gaps between the whorls.
        const int Count=Close?15:11;
        for(int32 I=0;I<Count;++I)
        {
            const double T=double(I)/Count;
            const double Angle=Seed+I*2.39996+.19*FMath::Sin(I*1.33);
            const V D=Down*FMath::Cos(Angle)+Along*FMath::Sin(Angle);
            const V Fan=Z^D;
            const double Reach=H*(.264-.16*T)*(.87+.16*(Wind|D)+.17*FMath::Sin(Angle*1.3));
            const V Shoulder=T<.33?FMath::Lerp(Fork,BendPoint,T/.33):FMath::Lerp(BendPoint,Top,(T-.33)/.67);
            const V Tip=Shoulder+(D-Z*(.44-.58*T))*Reach;
            const V Elbow=FMath::Lerp(Shoulder,Tip,.55)+Z*(Reach*.176);
            if(I<(Close?4:2))
            {
                Limb(Wood,Shoulder,Elbow,H*.014,H*.009,Bark);
                Limb(Wood,Elbow,Tip,H*.009,H*.003,Bark);
            }
            const int Cards=Close||I<5?2:1;
            for(int Card=0;Card<Cards;++Card)
            {
                const double Hand=Card?1.:-1.;
                const int32 Art=I%4;
                for(int32 J=0;J<4;++J){
                    const double LimbU=J/3.;
                    const V Nrm=(Z*.7+Fan*Hand*.61+D*.41).GetSafeNormal();
                    const V Position=FMath::Lerp(Shoulder,Tip,LimbU)+(Z*.118+Fan*(Hand*.22))*(Reach*FMath::Sin(LimbU*PI));
                    const double SX=.5*(Art%2)+.007+.486*LimbU;
                    const double SY=.50+(Art/2)*.25;
                    const V Sweep=(Z*.415-Fan*(Hand*.216))*Reach;
                    Pines.Add(Position+Sweep*.45,Nrm,Mix(Dye(0xaf9984),Tips,.26),SX,SY+.003);
                    const uint32 Last=Pines.Add(Position-Sweep,Nrm,Mix(Dye(0x737886),Deep,.48),SX,SY+.247);
                    if(J)Pines.Link(Last-3,Last-1,Last,Last-2);
                }
            }
        }
        // This is the crown of the fallback, not a separate tree site.
        {
            TGuardValue<FCRNorwaySpruce*> KeepCrown(Pines.Forest,nullptr);
            Fir(Pines,Top-Z*(H*.264),H*.403,Seed,.92);
        }
    }

    // Broadleaf clumps root in the split faces. Fold the outer cards around
    // a shaded centre so they read as low spreading bushes, not more firs.
    void Brush(FBatch& Foliage,V P,V Along,double Size,double Phase)
    {
        const V Front=Z^Along;
        if(Foliage.Understory&&Foliage.Understory->Ledge(100.*P,108.*Size,Phase))return;
        const double Hue=.5+.5*FMath::Cos(Phase*2.7);
        const FColor Leaf=Mix(Dye(0x77995d),Dye(0xe4b459),Hue);
        const FColor Shade=Mix(Dye(0x345054),Leaf,.27);
        for(int32 I=-1;I<=1;++I)
        {
            const V Root=P+Along*(I*.61*Size)-Z*(.27*Size);
            const V W=(Along+Front*(I*.92+.34*FMath::Sin(Phase)))*(.74*Size);
            const V High=Root+Z*(Size*(I?.99:1.41))+W*(I*.34);
            if(!I&&Size>1.82)
            {
                Plume(Foliage,(High+Root)*.5,W,(High-Root)*.5,Front*(Size*.53),Shade,Leaf);
                continue;
            }
            const V Nrm=(Z^W).GetSafeNormal();
            const uint32 K=Foliage.Add(High-W,Nrm,Leaf,0,0);
            Foliage.Add(High+W,Nrm,Leaf,1,0);
            Foliage.Add(Root+W,Nrm,Shade,1,1);
            Foliage.Add(Root-W,Nrm,Shade,0,1);
            Foliage.Link(K,K+1,K+2,K+3);
        }
    }

    void Cliffs(FSite& S)
    {
        FCRScannedRock Bedrock(FCRScannedRock::EType::Basalt);
        for(int32 Tile=0;Tile<16;++Tile)
        {
            FBatch Rock,Ground,Trees,Shrubs,Strata,Wood,Talus;
            Trees.Forest=&S.Forest;
            Shrubs.Understory=&S.GroundCover;
            // Keep the entire cosmetic pass independent of the shared placement stream.
            FRandomStream Loose(48131+Tile*1837);
            FRandomStream Canopy(376523+Tile*7703);
            FRandomStream ShelfStream(167331+Tile*1709);
            FRandomStream Thicket(197049+Tile*251);
            auto Place=[&](double A,double B){return A+(B-A)*ShelfStream.GetFraction();};
            // Sparse alder groups occupy wet benches. On steep faces let
            // the exposed stone carry the silhouette until the next ledge.
            auto Plant=[&](V Base,V Along,double Height,double Phase,bool Damp,bool Close=false)
            {
                const double PickTree=Canopy.GetFraction();
                const bool Alder=PickTree<(Damp?.69:.38);
                BankTree(Trees,Shrubs,Wood,Base,Z^Along,Height*(Alder?.87:1.),Phase,Alder,Close);
            };
            auto Pick=[&](double A,double B){return A+(B-A)*Loose.GetFraction();};
            constexpr double Run[]={0.,1.4,2.6,3.5,4.35,5.3,6.6,7.4,8.4,9.3,10.4,11.8,13.,15.,18.,24.,32.,42.,51.,62.,73.,83.,98.,118.,141.,163.};
            constexpr int32 M=UE_ARRAY_COUNT(Run)-1;
            for(int32 I=0;I<=64;++I)
            {
                const int32 J=Tile*64+I;
                const double T=J/1024.,Nt=(J+1)/1024.;
                for(int32 A=0;A<=M;++A)
                {
                    const V P=Shelf(T,Run[A]);
                    const V D=Shelf(Nt,Run[A])-P;
                    const V R=P-Shelf(T,Run[A]+.5);
                    const V Normal=(D^R).GetSafeNormal(1.e-9,Z);
                    const double Patch=.5+.24*FMath::Sin(356.*T+Run[A]*.47)+.22*FMath::Sin(192.*T-Run[A]*.13);
                    const double Seam=FMath::Sin(.92*P.Z-.08*P.X-.04*P.Y+.55*FMath::Cos(T*234.));
                    const double Light=.19+.56*Patch+.2*Seam+.15*Normal.Z;
                    const FColor Slate=Mix(Dye(0x343b4f),Dye(0x9b948b),Light);
                    const FColor Lichen=Mix(Dye(0x25394b),Dye(0x648061),Patch);
                    const double Moss=Smooth(.38,.93,Normal.Z)*Sat(Patch*1.21);
                    const FColor Face=Mix(Slate,Lichen,Sat(Smooth(12.,30.,Run[A])+.84*Moss));
                    FColor Col=Mix(Dye(0x243041),Face,.5+.5*Smooth(.55,3.8,Run[A]));
                    // A broken woodland follows the benches, not the road.
                    // Trees lean down the fall line. Leave vertical ribs,
                    // water and the view towards the upper gates uncovered.
                    if(A>=13&&P.Z>2.5&&Normal.Z>.185)
                    {
                        const double U=Run[A];
                        const double Field=FMath::Sin(T*128.+.056*U)+.58*FMath::Cos(T*227.+.122*U)
                                            +.38*FMath::Sin(T*512.-.054*U);
                        const double Density=Sat(.62+.33*Field+.38*Patch)
                               *Smooth(.18,.61,Normal.Z)*(1.-Smooth(108.,158.,P.Z));
                        const bool Gates=P.X>184.&&P.X<433.&&P.Y>121.&&P.Y<259.;
                        const double Inlet=Smooth(.66,.684,T)*(1.-Smooth(.81,.839,T));
                        const double Runoff=U<25.?.26:.425+.29*Inlet;
                        if(!Gates&&Density>.08)
                        {
                            Col=Mix(Col,Mix(Dye(0x2a463b),Dye(0x617445),Patch),Density*.73);
                            if(I<64&&Thicket.GetFraction()<Runoff*Density)
                            {
                                const double Turn=Thicket.GetFraction()*Tau;
                                const double H=(U<25.?13.:22.)*(.53+.35*Density+.48*Thicket.GetFraction());
                                const double Warm=.52+.36*FMath::Sin(T*163.+U*.088);
                                const V Stem=P-Z*FMath::Min(2.1,H*.13);
                                Fir(Trees,Stem,H,Turn,.74+.45*Warm);
                                // Offset the shorter neighbour along the
                                // actual slope edge, not in the XY plane.
                                if(Density>.55&&Thicket.GetFraction()<.67)
                                {
                                    const V Child=Stem+D*(.45+.53*Thicket.GetFraction());
                                    Fir(Trees,Child,H*(.46+.29*Thicket.GetFraction()),Turn+1.6,.69+.26*Warm);
                                }
                                if(Density>.61&&U<74.&&Thicket.GetFraction()<.107)
                                {
                                    const V Downslope=(Normal+R.GetSafeNormal2D()*.42).GetSafeNormal2D();
                                    BankTree(Trees,Shrubs,Wood,P+D*.91,Downslope,H*.63,Turn+3.1,Warm>.57);
                                }
                            }
                        }
                    }
                    const uint32 K=Strata.Add(P,Normal,Col);
                    if(I&&A)Strata.Ring(M,K);
                }
                if(I==64)continue;
                const V K=At(T);
                const double Height=Shelf(T,0.).Z-K.Z;
                // The deck shoulder and the rock face are independent.
                // A bridge viewer can see underneath the opposite shoulder.
                RockWall(Ground,Shelf(T,0.),Shelf(Nt,0.),-16.,Dye(0x3e4d60));
                if(Height> -8.&&!(T>.674&&T<.826))
                    Ground.Quad(Shelf(T,0.),Shelf(Nt,0.),At(Nt,-11.80,-.43),At(T,-11.80,-.43),Dye(0x544e54));
                // No underside visible below either end of the upper plate.
                const V U=Shelf(T,163.),W=Shelf(Nt,163.);
                RockWall(Ground,U,W,-18.,Dye(0x344358));
                if(Height> -8.||(T>.674&&T<.824))
                {
                    const double Spread=Smooth(.659,.681,T)*(1.-Smooth(.82,.84,T));
                    // Long fractures turn parallel to the road. Vary their span
                    // and let some benches run out in low rubble instead of a
                    // continuous fence of equal pointed boulders.
                    const V Along=(At(Nt)-K).GetSafeNormal2D();
                    const double Rift=.5+.5*FMath::Sin(T*161.+2.1*FMath::Sin(T*293.));
                    const double Noise=.5+.5*FMath::Cos(T*1749.);
                    if(Spread<.02&&Height> -2.)
                    {
                        // Fines lie nearest the asphalt, large flakes collect in
                        // the gullies. No decorative stone crosses the guardrail.
                        const double Fan=.5+.5*FMath::Sin(T*325.+3.7*Rift);
                        const FColor Slate=Mix(Dye(0x676978),Dye(0x989182),Noise);
                        const int32 Pieces=1+int32(Fan*3.);
                        for(int32 Piece=0;Piece<Pieces;++Piece)
                        {
                            const double Q=Pick(.08,1.);
                            const double Scale=.17+.83*Q*Q;
                            const double Foot=13.89+.99*Scale+Pick(.0,.57);
                            const V Bed=At(T,-Foot,Height+.34+.36*Scale)+Along*Pick(-2.2,2.2);
                            const double Chip=Pick(.53,1.21);
                            const FColor FaceTint=Mix(Dye(0x454954),Slate,Pick(.13,1.));
                            Shale(Talus,Bed,Along,Scale*Pick(.73,1.84),Scale*Pick(.6,1.04),
                                Scale*(.45+Chip+.73*Fan),Pick(0.,Tau),FaceTint);
                        }
                        if(Pick(0.,1.)<.27+.33*Fan)
                        {
                            const double Reach=Pick(1.25,2.48);
                            const V Bed=At(T,-14.5,Height+.16)+Along*Pick(-1.32,1.32);
                            Brush(Shrubs,Bed,Along,Reach*.77,T*713.+Pick(.42,.95));
                            for(int32 Stem=0;Stem<3;++Stem)
                            {
                                const V StemBase=Bed+Along*Pick(-1.44,1.44);
                                Fir(Trees,StemBase,Reach*Pick(.38,.85),Pick(0.,Tau),Pick(.39,.98));
                            }
                        }
                        if(J%3==0)
                        {
                            const V ShelfBase=At(T,-17.35-.8*Rift,-.95)+Along*Pick(-1.95,1.95);
                            const double H=2.1+Rift*7.7+Noise*1.5;
                            const int32 FirstStone=Rock.ProcVertexBuffer.Num();
                            Outcrop(Rock,ShelfBase,Along,4.35+3.3*Noise,1.94,H,T*394.,Slate);
                            const int32 StoneStride=(Rock.ProcVertexBuffer.Num()-FirstStone-1)/6;
                            // Plants grow from the actual exposed bedding seam.
                            // Anchor in the triangle strip, even on a tilted rock.
                            if(Fan>.26&&H>3.1)
                            {
                                for(int32 Root=1;Root<=3;++Root)
                                {
                                    const V PointA=Rock.ProcVertexBuffer[FirstStone+StoneStride*2+Root].Position*.01;
                                    const V PointB=Rock.ProcVertexBuffer[FirstStone+StoneStride*3+Root].Position*.01;
                                    const V Node=FMath::Lerp(PointA,PointB,.23);
                                    const double Blossom=.5+.5*FMath::Sin(T*718.+Root*2.15);
                                    const FColor Leaf=Mix(Dye(0x70834a),Dye(0xcf993b),Blossom);
                                    const V SoilFace=Z^Along;
                                    const V Fall=SoilFace*.11-Z*(.22+.65*Blossom);
                                    Sprig(Shrubs,Node+Fall*.78,Along*(.36+.44*Fan),-Fall,Dye(0x455536),Leaf);
                                    Sprig(Shrubs,Node+Z*.31,Along*(.62+Fan*.46),Z*(.53+.25*Blossom)+SoilFace*.22,
                                          Dye(0x435234),Blossom>.85?Dye(0xcb533a):Leaf);
                                    Sprig(Shrubs,Node+Z*.35,SoilFace*.47,Z*.713+Along*.29,Dye(0x5b6933),Leaf);
                                }
                            }
                            if(Noise>.38)
                            {
                                const V Lip=At(T,-20.4,H*.46);
                                // The lower bedding strip carries live plant anchors.
                                // Replace only the exposed upper buttress, behind the rail.
                                if(!Bedrock.Add((Lip-Z*2.5)*100.,Along,
                                    {940.+580.*Rift,550.+104.*Noise,H*54.+573.},(Noise-.7)*26.,5.*Rift))
                                    Outcrop(Rock,Lip,Along,4.7+2.9*Rift,2.38,H*.54+3.,T*573.,Dye(0x858185));
                            }
                            if(Rift<.65)Plant(ShelfBase+Z*(H*.83),Along,4.7+Noise*5.2,T*255.,Fan>.61,true);
                            else Brush(Shrubs,ShelfBase+Z*(H*.87),Along,1.52+Noise*1.12,T*710.);
                            // On exposed noses only the sheltered side carries
                            // a young pine. Let the lip shade the lower scrub.
                            if(Fan>.43&&Rift>.24&&Noise>.25)
                            {
                                const V Crown=Rock.ProcVertexBuffer[FirstStone+StoneStride*5+2].Position*.01;
                                const V Back=Rock.ProcVertexBuffer[FirstStone+StoneStride*5+3].Position*.01;
                                const V Bud=FMath::Lerp(Back,Crown,.57);
                                Brush(Shrubs,Bud-Z*.78,Along,1.81+1.24*Noise,J*.23);
                                if(J%4==0)
                                    BankTree(Trees,Shrubs,Wood,Bud-Z*.33,Z^Along,3.8+3.51*Fan,J*1.83,false,true);
                                else Fir(Trees,Bud-Z*.51,3.8+3.51*Fan,J*1.83,.78+Noise*.29);
                            }
                            // Loosen the foot of the largest walls with splintered
                            // stone fans, making contact shadows visible over the rail.
                            if(Fan>.22)
                            {
                                const V Shoulder=At(T,-16.22,-.43);
                                Shale(Talus,Shoulder,Along,Pick(1.9,3.4),1.3,1.94+2.41*Fan,T*394.,Slate);
                                Shale(Talus,Shoulder+Along*1.89,Along,1.32,1.05,1.4+Fan,T*231.,Dye(0x777683));
                                Fir(Trees,Shoulder-Along*1.94+Z*.19,2.24*Fan+1.,T*135.,.68);
                            }
                        }
                    }
                    if(Place(0,1.)<.44)
                    {
                        const V P=Shelf(T,Place(13.,20.));
                        const double H=Place(4.,14.);
                        Crag(Rock,P-Z*(H*.48),V(Place(4.,7.),Place(4.,7.),H),Place(0,Tau),I*.43,Dye(0x777e8d),6);
                    }
                    for(int32 R=0;R<4;++R)
                    {
                        const double D2=Place(15.,151.);
                        const V P=Shelf(T,D2);
                        if(P.Z>6.)
                        {
                            const V Across=Shelf(T,D2+.9)-P;
                            const V UpHill=Shelf(T+.00031,D2)-P;
                            const V LandNormal=(Across^UpHill).GetSafeNormal(1.e-9,Z);
                            const double Pitch=FMath::Abs(LandNormal.Z);
                            const double Field=.49+.35*FMath::Sin(T*81.+.083*D2+.57*Rift)
                                                 +.21*FMath::Cos(T*289.-D2*.067);
                            const double HeightTree=Place(13.,31.);
                            const double Heading=Place(0.,Tau),Value=Place(.60,1.22);
                            const double Chance=Canopy.GetFraction();
                            if(Pitch>.46&&Field>.48&&Chance>.69&&D2<47.)
                                Plant(P-Z*.86,Along,HeightTree*.82,Heading,Field>.75);
                            else if(Pitch>.25&&Field>.11)
                            {
                                const double SizeTree=HeightTree*(.67+.34*Field);
                                Fir(Trees,P-Z*2.4,SizeTree,Heading,Value);
                            }
                            // Saplings form pockets on the sheltered hillsides.
                            // The shared layout stream is left untouched.
                            const double Grove=FMath::Sin(168.*T+D2*.11)+.54*FMath::Sin(D2*.37-T*276.);
                            if(Grove>.66&&D2<99.&&Pitch>.39)
                            {
                                const V Anchor=Shelf(T,D2+3.1);
                                if(Anchor.Z>5.&&D2<57.)
                                    Brush(Shrubs,Anchor-Z*1.1,Along,3.8+3.*Grove,T*214.+R);
                                else if(Anchor.Z>5.)
                                    Fir(Trees,Anchor-Z*2.4,7.+5.*Grove,T*214.+R,.77+Grove*.16);
                            }
                        }
                    }
                    if(Place(0,1.)<.63)
                    {
                        const V P=Spread>.02?Shelf(T,5.)-Z*.7:At(T,-18.3,-1.7);
                        // Keep the stone dimensions independent of the canopy stream.
                        const V Size(Place(1.2,2.16),Place(.8,2.),Place(1.3,4.3));
                        const double Azimuth=Place(0,Tau);
                        if(Spread>.02)
                            Crag(Rock,P,Size,Azimuth,I*.31,Dye(0x8b8492),6);
                        else
                            Shale(Rock,P,Along,Size.X,Size.Y,Size.Z,Azimuth,Dye(0x8b8492));
                        Fir(Trees,P+Z*1.2,Place(1.1,2.7),Place(0,Tau),.6);
                    }
                }
                if(T>.137&&T<.319&&J%4==0)
                {
                    const double K0=FMath::Square(FMath::Sin(T*124.+FMath::Cos(T*247.)));
                    const V P=At(T,-21.6-2.8*K0,-1.7);
                    const V Along=(At(Nt)-K).GetSafeNormal2D();
                    Outcrop(Rock,P,Along,6.+2.*K0,4.1,5.7+11.*K0,T*81.,Dye(0x867c77));
                    if(K0>.42)Plant(P+Z*(4.7+K0*10.6),Along,7.+K0*6.,T*18.,true,true);
                    if(K0>.14)
                    {
                        const V Peak=Rock.ProcVertexBuffer.Last().Position*.01;
                        const V Cleft=Rock.ProcVertexBuffer[Rock.ProcVertexBuffer.Num()-5].Position*.01;
                        Brush(Shrubs,Cleft-Z*.42,Along,2.1+K0*1.91,T*54.);
                        const V TreeBase=FMath::Lerp(Cleft,Peak,.52)-Z*.68;
                        if(J%12==0)
                            BankTree(Trees,Shrubs,Wood,TreeBase,Z^Along,9.+K0*5.7,T*134.,false,true);
                        else Fir(Trees,TreeBase,9.6+K0*6.3,T*134.,.79);
                        if(K0>.55)Fir(Trees,Cleft-Z*.33,8.2,T*39.,1.02);
                    }
                }
                if(!Span(T))
                {
                    // Long engineering cuts turn into broken stone banking.
                    // Keep the entire footprint below the deck, with identical
                    // end vertices on consecutive strips and a submerged toe.
                    auto CourseBed=[](double Slope,double Level)
                    {
                        const double Flutes=.5+.5*FMath::Cos(Slope*421.+Level*2.7+FMath::Sin(82.*Slope));
                        const double Rise=At(Slope).Z;
                        const double Side=12.+Level*(8.7+Flutes*5.3);
                        return At(Slope,Side,FMath::Lerp(-.87,-Rise-3.,Level));
                    };
                    constexpr double Layers[]={0.,.26,.51,.73,1.};
                    for(int32 Layer=0;Layer<4;++Layer)
                    {
                        const double U0=Layers[Layer],U1=Layers[Layer+1];
                        const FColor BedTint=Mix(Dye(0x313e53),Dye(0x626372),1.-U1);
                        Ground.Quad(CourseBed(T,U0),CourseBed(Nt,U0),CourseBed(Nt,U1),CourseBed(T,U1),BedTint);
                    }
                    auto BankEnd=[&](double Where,bool Reverse)
                    {
                        const V Base=At(Where,11.50,-At(Where).Z-4.);
                        for(int32 Layer=0;Layer<4;++Layer)
                        {
                            const V Start=CourseBed(Where,Layers[Layer]),End=CourseBed(Where,Layers[Layer+1]);
                            const V Line=Reverse?End:Start,Other=Reverse?Start:End;
                            const V Nrm=((Line-Base)^(Other-Base)).GetSafeNormal(1.e-9,Z);
                            const uint32 Anchor=Ground.Add(Base,Nrm,Dye(0x324359));
                            Ground.Add(Line,Nrm,Dye(0x535766));Ground.Add(Other,Nrm,Dye(0x535766));
                            Ground.ProcIndexBuffer.Append({Anchor,Anchor+2,Anchor+1});
                        }
                    };
                    if(Span(T-1./1024.))BankEnd(T,false);
                    if(Span(Nt))BankEnd(Nt,true);
                    if(I%3==0)
                    {
                        const V P=At(T,Place(21.,29.),-K.Z-1.);
                        // Recess the near bank opposite the wooded headland.
                        // Leave the rapids visible through the gaps between skerries.
                        const double Recess=Smooth(.876,.885,T)*(1.-Smooth(.914,.922,T));
                        const double Depth=1.-Recess*(.54+.15*FMath::Cos(T*330.));
                        Crag(Rock,P,V(9.,8.,K.Z*Place(.54,.91)*Depth),Place(0,Tau),I*.37,Dye(0x747b8c),7);
                    }
                }
            }
            // Exposed bedrock along both sides of the inlet. Use the same
            // shelf samples as the shore so tall pines stay rooted on land.
            for(int32 I=0;I<64;I+=3)
            {
                const double T=(Tile*64+I+.5)/1024.;
                const double Delta=FMath::Abs(T-.5);
                if(Delta<.019||Delta>.052)continue;
                for(int32 Layer=0;Layer<4;++Layer)
                {
                    const double Seed=1385.*T+Layer*1.72;
                    const double W=.5+.5*FMath::Cos(Seed);
                    const V P=Shelf(T,18.+Layer*16.+W*4.);
                    const double H=7.+W*9.;
                    Crag(Rock,P-Z*(.45*H),V(6.+W*2.,7.,H),T*73.,Seed,Dye(0x7d8490),Layer>=2?8:13);
                    if(P.Z>8.&&W>.25)Plant(P-Z*2.,(At(T+.0003)-At(T)).GetSafeNormal2D(),12.+W*7.,Seed,Layer<2);
                }
            }
            // Break up the long shoreline face with a band of partially submerged outcrops.
            for(int32 I=0;I<64;I+=4)
            {
                const double T=(Tile*64+I+.5)/1024.;
                if(T<.671||T>.837)continue;
                // The west point replaces the isolated upright rock heads
                // with a continuous cut and a wooded crown at these stations.
                if(T>.760&&T<.795)continue;
                const double W=.5+.5*FMath::Cos(T*791.);
                const V Foot=Shelf(T,1.3+W*3.);
                Crag(Rock,Foot,V(5.2+W*2.,4.8,7.+12.*W),T*15.,I*.17,Dye(0x8794a2),13);
                if(W>.46)Crag(Rock,Foot-Z*.6+X*3.,V(4.5,4.,6.+W*3.),T*31.,I*.64,Dye(0x687686),9);
                // Sink the rock ribs into the incline so their bases never float off the bank.
                const V Along=(At(T+.0003)-At(T)).GetSafeNormal2D();
                if(T>.686&&T<.813)
                {
                    // Short eroded ribs break up the grass face over the
                    // secondary route. Bury each root in its actual ledge.
                    const V Ridge=Shelf(T,30.+8.*W);
                    Outcrop(Rock,Ridge-Z*5.4,Along,8.5+W*4.,6.,11.+W*8.,T*373.,Dye(0x6a6d71));
                    Plant(Ridge+Along*2.4+Z*(2.5+W*5.7),Along,11.+W*7.,T*398.,false,true);
                    Brush(Shrubs,Ridge-Along*2.3+Z*(3.92+W*6.),Along,2.95+W,T*231.);
                    if(W>.28)
                    {
                        const V Apron=Shelf(T,40.+W*8.);
                        const double Split=10.4+W*3.2;
                        Outcrop(Rock,Apron-Z*5.7,Along,9.+W*4.4,5.4,Split,T*242.,Dye(0x6a7280));
                        Shale(Rock,Apron+Along*6.-Z*1.3,Along,4.2,2.1,4.19,T*64.,Dye(0x6d7278));
                        Plant(Apron+Z*(Split-7.9),Along,12.2+W*5.4,T*781.,false);
                    }
                    const V Bank=Shelf(T,11.);
                    if(!Bedrock.Add((Bank-Z*3.1)*100.,Along,{1830.+835.*W,1040.,1220.+680.*W},18.*W-9.))
                        Outcrop(Rock,Bank,Along,9.+5.*W,4.2,9.+7.*W,T*153.,Dye(0x817d76));
                    Plant(Bank+Z*(7.1+W*6.1),Along,9.+7.*W,T*71.,true,true);
                    Brush(Shrubs,Bank+Along*2.7+Z*(7.7+W*6.),Along,3.8+W,T*24.);
                    // Vary the width of the gravel apron where the abrupt
                    // cliffs meet the inlet under the west viaduct.
                    for(int32 Chip=0;Chip<9;++Chip)
                    {
                        const V Bed=Foot+(Z^Along)*Pick(2.,6.1)+Along*Pick(-7.,7.);
                        const double Scale=Pick(.53,2.4);
                        Shale(Rock,V(Bed.X,Bed.Y,-.33),Along,1.54*Scale,.9*Scale,Scale,
                              Pick(0.,Tau),Mix(Dye(0x465269),Dye(0x93929a),W));
                    }
                }
                const V Rib=Shelf(T,13.+4.*W)-Z*(10.+8.*W);
                Crag(Rock,Rib,V(12.+W*4.,11.,19.+16.*W),T*53.,I*.63,Dye(0x596275),15);
                if(T>.80||T<.70)
                {
                    const V P=At(T,-36.-W*6.,-At(T).Z-2.);
                    Crag(Rock,P,V(11.,9.,21.+13.*W),T*35.,I*.31,Dye(0x5c6678),16);
                    if(W>.32)
                    {
                        const V Peak=Rock.ProcVertexBuffer.Last().Position*.01;
                        const V Root=FMath::Lerp(P+Z*(17.+12.*W),Peak,.54);
                        BankTree(Trees,Shrubs,Wood,Root,Z^Along,13.+W*6.,T*37.,false,true);
                    }
                }
            }
            // The outside of the north viaduct used to look directly onto a
            // uniform strip of open water. Stagger two wooded points and three
            // low skerries between it and the distant ridge. Use the existing
            // shoreline batches, keeping clear of the viaduct and its piers.
            if(Tile==8)
            {
                auto Spur=[&](V CentrePoint,double Radius,double Reach,double Height,double Phase)
                {
                    constexpr int32 Around=32,Rows=6;
                    auto ShorePoint=[&](double A,double K)
                    {
                        const double Cuts=.10*FMath::Cos(3.*A+Phase)+.055*FMath::Sin(7.*A-1.6*Phase)+.035*FMath::Sin(15.*A);
                        const double RadiusFactor=K*(1.+Cuts);
                        const double Peak=(1.-Smooth(.09,.98,K))*(1.+Cuts*K+.14*K*FMath::Sin(A*4.+Phase));
                        return CentrePoint+V(RadiusFactor*Radius*FMath::Cos(A),
                            RadiusFactor*Reach*FMath::Sin(A),Height*Peak-2.45);
                    };
                    const uint32 Initial=Rock.ProcVertexBuffer.Num();
                    for(int32 N0=0;N0<=Around;++N0)
                    {
                        const double A=Tau*(N0%Around)/Around;
                        for(int32 J=0;J<=Rows;++J)
                        {
                            const double K=.0002+.9998*double(J)/Rows;
                            const V P=ShorePoint(A,K);
                            const V U=ShorePoint(A,K+.025)-P;
                            const V W=ShorePoint(A+.027,K)-P;
                            const V Normal=(U^W).GetSafeNormal(1.e-10,Z);
                            const FColor Tint=Mix(Dye(0x485269),Dye(0x354f48),Smooth(.2,.8,Normal.Z));
                            const uint32 Vtx=Rock.Add(P,Normal,Tint);
                            if(N0&&J)Rock.Ring(Rows,Vtx,true);
                        }
                    }
                    const uint32 CentreVertex=Rock.Add(CentrePoint+Z*(Height-2.45),Z,Dye(0x354f48));
                    for(int32 J=0;J<Around;++J)
                    {
                        const uint32 Left=Initial+J*(Rows+1);
                        Rock.ProcIndexBuffer.Append({CentreVertex,Left+Rows+1,Left});
                        const double A=Tau*J/Around;
                        const V Rim=ShorePoint(A,.89);
                        const V Along=(ShorePoint(A+.04,.89)-Rim).GetSafeNormal2D();
                        const double H=2.8+1.6*FMath::Cos(J*4.1+Phase);
                        Shale(Rock,Rim-Z*.77,Along,3.8,2.4,H,A*16.,Dye(0x5b6b7a));
                        if(Height>16.)
                        {
                            for(int32 Layer=0;Layer<4;++Layer)
                            {
                                const double LeafAngle=A+.051*Layer+.042*FMath::Cos(J*19.);
                                const double Depth=.13+.194*Layer+.109*FMath::Sin(J*2.7+Layer);
                                Fir(Trees,ShorePoint(LeafAngle,Depth)-Z*1.9,10.8+4.9*FMath::Sin(LeafAngle*20.8+Layer),LeafAngle*7.7,.74);
                            }
                        }
                    }
                };
                Spur({75.,468.,0.},68.,34.,24.,.34);
                Spur({-144.,521.,0.},79.,44.,37.,2.21);
                Spur({-39.,428.,0.},31.,16.,7.1,1.08);
                Spur({-88.,403.,0.},15.,9.,5.2,.64);
                Spur({-2.,499.,0.},24.,12.,6.5,2.55);
            }
            S.GroundCover.Scatter(Strata);
            S.GroundCover.Scatter(Ground);
            CRMountainUV::Scree(Strata,11.);
            CRMountainUV::Scree(Ground);
            CRMountainUV::Scree(Rock);
            S.Submit(Strata,TEXT("CircuitRock"),10,0,true);
            S.Submit(Ground,TEXT("CircuitRock"),10);
            // Trees planted on these rocks remain visible from the far shore.
            S.Submit(Rock,TEXT("CircuitRock"),10,840.f,true);
            S.Submit(Trees,TEXT("RiverNeedles"),0,840.f);
            S.Submit(Shrubs,TEXT("CircuitLeaves"),11,358.f);
            S.Submit(Wood,TEXT("CircuitTimber"),0,358.f);
            CRMountainUV::Scree(Talus,4.6);
            S.Submit(Talus,TEXT("CircuitRock"),10,190.f,true);
        }
        Bedrock.Install(S.Owner,54000.f);
    }


    // Retaining bays follow individual survey stations, including the apron
    // and cap. Place only on cuts with no branch or trigger behind the rail.
    void RetainingWalls(FSite& S)
    {
        FBatch Casting,Hardware;
        for(double Start:{.099,.213,.318,.347,.552,.606,.862})
        {
            constexpr int32 Bays=8;
            auto Place=[&](double I,double Height,double Toe=0.)
            {
                return At(Start+I*885./LengthCM,-14.76-Toe-.151*Height,Height);
            };
            for(int32 I=0;I<Bays;++I)
            {
                const double High=5.1+.59*FMath::Sin(73.*Start);
                const V A=Place(I,High),B=Place(I+1.,High);
                const V F=(B-A).GetSafeNormal2D(),D=Z^F;
                const V Base=Place(I,-1.34);
                const V Next=Place(I+1.,-1.34);
                Casting.Quad(A,B,Next,Base,Dye(I%3==0?0xc0ad9d:0xc2b7a7),1.79,1.35);
                Casting.Quad(Base,Next,Next-D*2.7,Base-D*2.7,Grout);
                Casting.Quad(B,A,A-D*2.7,B-D*2.7,Stone,1.55,.47);
                Casting.Quad(Next-D*2.7,Base-D*2.7,A-D*2.7,B-D*2.7,Grout);
                if(I==0)Casting.Quad(A,Base,Base-D*2.7,A-D*2.7,Stone);
                if(I==Bays-1)Casting.Quad(B,B-D*2.7,Next-D*2.7,Next,Stone);
                Hardware.Beam(A+D*.06,B+D*.06,.36,.22,Grout);
                for(double Level:{1.86,3.54})
                    Hardware.Beam(Place(I,Level,-.031),Place(I+1.,Level,-.031),.055,.052,Grout);
                for(double Level:{.66,1.26})
                    Pipe(Hardware,A+Z*Level,B+Z*Level,.049,SafetyGold,5);
                for(int J=0;J<3;++J)
                {
                    const V Foot=FMath::Lerp(A,B,J/3.);
                    Hardware.Beam(Foot,Foot+Z*1.285,.092,.091,SafetyGold);
                }
                for(double U:{.3,.7})
                {
                    const V Port=Place(I+U,.837,-.075);
                    Pipe(Hardware,Port-D*.11,Port+D*.13,.291,Steel,10);
                    Pipe(Hardware,Port+D*.127,Port+D*.144,.211,Dark,10);
                }
                if(I==Bays-1)Hardware.Beam(B,B+Z*1.285,.092,.092,SafetyGold);
                const V Bottom=Base+D*.57;
                const V Top=A+D*.122;
                const FCourseRing Buttress[]={
                    {Bottom,F*.69,D*.94,Grout,0.},{Bottom+Z*1.68,F*.69,D*.94,Stone,.49},
                    {Bottom+Z*1.75,F*.67,D*.87,Grout,.51},
                    {Top-Z*.68,F*.45,D*.36,Stone,1.56},{Top-Z*.53,F*.41,D*.31,Stone,1.6}};
                Loft(Casting,Buttress,UE_ARRAY_COUNT(Buttress),8,true,.63);
                Hardware.Beam(Base+Z*1.44+D*.11,Next+Z*1.44+D*.11,.41,.42,Iron);
                for(int Slot=0;Slot<11;++Slot)
                {
                    const V P=FMath::Lerp(Base,Next,.12+.076*Slot)+D*.324+Z*1.46;
                    Hardware.Face(P,F*.21,Z*.105,Dark);
                }
            }
        }
        S.Submit(Casting,TEXT("CourseConcrete"),0,393.f,true);
        S.Submit(Hardware,TEXT("CircuitSteel"),0,238.f);
    }

    void BasinShore(FSite& S)
    {
        FBatch Rim,Rocks,Trees,Wake,Deciduous,Wood;
        Trees.Forest=&S.Forest;
        for(int Edge=0;Edge<3;++Edge)
        {
            const int Count=Edge==0?49:Edge==1?43:23;
            auto Border=[Edge,Count](int J){
                const double T=double(J)/Count;
                const double B=FMath::Lerp(PoolSouth,173.5,T);
                if(Edge==0)return V(WestBank(B),B,0.);
                if(Edge==1)return V(FMath::Lerp(263.,540.,T),PoolSouth,0.);
                const double A=FMath::Lerp(401.,540.,T);
                return V(A,201.+(A-301.)*.25,0.);
            };
            for(int I=0;I<Count;++I)
            {
                const V P=Border(I),Q=Border(I+1),Mid=(P+Q)*.5;
                const V Tangent=(Q-P).GetSafeNormal(),Into=Edge==0?X:Edge==1?Y:-Y;
                const double Height=PoolZ+1.15;
                Rim.Quad(P-Z*2.,Q-Z*2.,Q+Z*Height,P+Z*Height,Dye(0x465269));
                Rim.Quad(Q-Z*2.,P-Z*2.,P+Z*Height,Q+Z*Height,Dye(0x465269));
                const double A=I*1.728+Edge*2.;
                // Keep the sill underneath both bridge decks. The higher
                // ridges only occur on the opposite side of the channel.
                const bool Bridge=(Edge==1&&Mid.X>348.)||(Edge==2&&Mid.X>409.);
                const double H=Bridge?31.3:40.+7.*FMath::Sin(A)+6.*FMath::Cos(.18*A);
                Crag(Rocks,Mid-Z*2.,V(11.,10.,H),A,A*.7,Dye(0x667781),14);
                if(!Bridge&&H>40.)
                {
                    BankTree(Trees,Deciduous,Wood,Mid+Z*(H-7.),Into,
                             10.+3.*FMath::Cos(A),A,FMath::Sin(1.7*A)>.16);
                    // Follow the lee ledge between exposed inlet boulders.
                    // Exclude the view cone at the four dam gates.
                    if(Edge==0&&Mid.Y<87.&&FMath::Sin(I*.88)>.1)
                    {
                        const V Root=Mid+Z*(H-6.2);
                        Fir(Trees,Root-Tangent*2.15,10.8+3.92*FMath::Cos(A),A,.84);
                        Brush(Deciduous,Root+Tangent*1.66,Into,3.2,A*.71);
                    }
                }
                const V Foot=Mid+Into*(5.6+FMath::Sin(A))+Z*(PoolZ-.65);
                Crag(Rocks,Foot,V(5.5,4.,2.+FMath::Cos(A)),A*.3,-A,Dye(0x738a99),9);
                const double Swell=FMath::Cos(A*3.8);
                Wake.Face(Foot+Into*4.4+Z*.8,Tangent*(3.28+1.6*Swell),Into*1.3,Dye(0x90d6f1,1.,.36+.14*Swell));
                if(!Bridge)
                {
                    for(int32 Chip=0;Chip<5;++Chip)
                    {
                        const double Phase=A*8.3+Chip*2.84;
                        const V Tide=Foot+Into*(3.67+2.7*FMath::Sin(Phase))+Tangent*(2.5*FMath::Cos(Phase*.82));
                        const double Scale=1.44+.79*FMath::Sin(Phase*1.2);
                        Shale(Rocks,Tide,Tangent,1.49*Scale,Scale,Scale,Phase,Dye(0x687988));
                    }
                }
            }
        }
        // Cap the east end of the perched basin against the outside cliff.
        RockWall(Rim,V(540.,PoolSouth,PoolZ+.12),V(540.,260.75,PoolZ+.12),-2.,Dye(0x455b70));
        CRMountainUV::Strata(Rim,15.);CRMountainUV::Scree(Rocks,9.);
        S.Submit(Rim,TEXT("CircuitRock"),10);S.Submit(Rocks,TEXT("CircuitRock"),10);
        S.Submit(Trees,TEXT("RiverNeedles"),0,720.f);S.Submit(Wake,TEXT("Glow"),8,550.f);
        S.Submit(Deciduous,TEXT("CircuitLeaves"),11,598.f);S.Submit(Wood,TEXT("CircuitTimber"),0,598.f);
    }

    void Dam(FSite& S)
    {
        FBatch Stonework,Frames,Lamps,Windows,Glow,Concrete,Rock,Trees,Falls,Spray,Foam;
        Trees.Forest=&S.Forest;
        const V C(301.,201.,0.);
        const V D=V(.25,-1.,0.).GetSafeNormal(),R=Z^D;
        auto AtDam=[&](double A,double B,double H){return C+R*A+D*B+Z*H;};
        auto Light=[&](V A,double Radius)
        {
            Lamps.Box(A,R*(Radius*.18),D*(Radius*.15),Z*(Radius*.12),Hot);
            Flare(Glow,A+D*(Radius*.16),R,Radius*1.6,.68);
            Flare(Glow,A,D,Radius*1.3,.52);
        };
        // Folded outlet pipes on the service towers rise above the wet
        // stepped spillway. The return elbows disappear into the head house.
        for(double Side:{-1.,1.})
        {
            const double Axis=Side*66.18;
            const V Foot=AtDam(Axis,19.1,PoolZ-1.3);
            const V Upper=AtDam(Axis,19.1,60.3);
            Pipe(Frames,Foot,Upper,.82,Steel,16);
            for(double Level:{34.5,40.5,46.5,52.5,58.5})
            {
                const V Collar=AtDam(Axis,19.1,Level);
                Pipe(Frames,Collar-Z*.29,Collar+Z*.29,.97,Level==52.5?Oxide:Iron,16);
                Frames.Beam(Collar-D*.88,AtDam(Axis,(66.-Level)*26./70.,Level),.31,.38,Steel);
            }
            BendPipe(Frames,Upper,Z,-D,2.24,.82,Steel,8);
            const V End=Upper+Z*2.24-D*2.24;
            Pipe(Frames,End,End-D*6.92,.82,Steel,16);
            Pipe(Frames,End-D*5.31,End-D*4.83,1.01,Oxide,16);
        }
        // The high road sees the ends and the upstream face from below.
        // Close the sloping wedge before adding service floors, pier caps
        // and the pipework that connects the formerly blank concrete mass.
        for(double Side:{-1.,1.})
        {
            const double End=Side*126.;
            const V Toe=AtDam(End,26.,-4.),Heel=AtDam(End,-8.,-4.);
            const V Eave=AtDam(End,0.,66.),Tail=AtDam(End,-8.,66.);
            if(Side>0.)Concrete.Quad(Toe,Heel,Tail,Eave,Dye(0x919ba7),2.8,5.6);
            else Concrete.Quad(Heel,Toe,Eave,Tail,Dye(0x919ba7),2.8,5.6);
            Frames.Beam(Toe,Eave,.69,.74,Steel);
            const V EndPillar=AtDam(End,-4.5,31.);
            Stonework.Chamfer(EndPillar,D*5.,R*1.24,Z*35.4,.74,Dye(0x727d89),Stone);
            Frames.Chamfer(EndPillar+Z*35.43,D*5.61,R*1.43,Z*.57,.66,Iron,Steel);
            for(double Level:{24.,36.,48.,60.})
            {
                const double Reach=(66.-Level)*26./70.;
                const V Bay=AtDam(End+Side*.71,Reach*.5-4.,Level);
                const double SpanHalf=4.+Reach*.5;
                Frames.Box(Bay,D*SpanHalf,R*.81,Z*.34,Steel);
                Frames.Box(Bay+R*Side*.8+Z*1.36,D*SpanHalf,R*.089,Z*.11,Dye(0xe4ac5e));
                for(int32 I=-2;I<=2;++I)
                    Frames.Box(Bay+R*Side*.8+Z*.73+D*(SpanHalf*I*.478),D*.078,R*.074,Z*.68,Iron);
            }
            // Buttresses sit in real rock on the two shore returns.
            for(int32 I=0;I<5;++I)
            {
                const double Height=39.+I*4.2+5.4*FMath::Sin(3.43*I+Side);
                const V Base=AtDam(End+Side*(4.+.91*I),15.-(Side>0.?6.4:8.7)*I,-2.);
                Crag(Rock,Base,V(8.,9.2,Height),I*2.35,I*1.11,Dye(0x646e7f),13);
                Fir(Trees,Base+Z*(Height*.82),10.+I*1.6,I*1.38);
            }
        }
        // Battered gravity dam, four independently shaded overspill bays.
        for(int32 I=-7;I<7;++I)
        {
            const double A=I*18.,B=A+18.;
            // The formwork repeats at real scale. Darker lower courses trace
            // the high-water mark, with the dry lift joints above the pool.
            auto SlopePoint=[&](double X0,double H0){return AtDam(X0,(66.-H0)*26./70.,H0);};
            for(int32 Lift=0;Lift<10;++Lift)
            {
                const double H0=-4.+Lift*7.,H1=H0+7.;
                const double Tone=.83+.11*FMath::Cos(I*6.92+Lift*2.7);
                const FColor Panel=Mix(Dye(0x444f65),Dye(0xa6a7af,Tone),Smooth(22.,38.,H1));
                Concrete.Quad(SlopePoint(A,H0),SlopePoint(B,H0),SlopePoint(B,H1),SlopePoint(A,H1),Panel,2.4,1.);
            }
            Stonework.Box(AtDam(A+9.,-4.,32.),R*9.,D*4.,Z*34.,Stone);
            // Upstream reinforcement is seen coming off the right branch.
            const V Rear=AtDam(A+9.,-8.06,32.);
            Concrete.Quad(Rear+R*9.-Z*34.,Rear-R*9.-Z*34.,Rear-R*9.+Z*34.,Rear+R*9.+Z*34.,
                          Dye(I%2?0x8c929c:0x858d98),1.2,5.8);
            const V Buttress=Rear-R*8.46;
            Stonework.Chamfer(Buttress-D*.78,R*.89,D*1.53,Z*34.,.35,Steel,Stone);
            Stonework.Beam(Buttress-D*6.-Z*32.,Buttress-D*1.04+Z*27.8,2.77,3.54,Stone);
            for(double Level:{43.,57.})
            {
                const V Walk=AtDam(A+9.,-9.83,Level);
                Frames.Box(Walk,R*9.,D*1.92,Z*.33,Iron);
                Frames.Box(Walk-D*1.88+Z*1.44,R*9.,D*.118,Z*.114,Dye(0xd29446));
                for(int32 Leg=-2;Leg<=2;++Leg)
                {
                    const V Post=Walk+R*(Leg*3.69)-D*1.81;
                    Frames.Beam(Post,Post+Z*1.48,.119,.119,Steel);
                    Frames.Beam(Post-Z*.16,Post+D*3.57-Z*3.24,.27,.25,Steel);
                }
            }
            Frames.Box(Rear+Z*30.4-D*.17,R*7.11,D*.34,Z*1.79,Iron);
            Windows.Face(Rear+Z*30.4-D*.55,-R*6.79,Z*1.43,Dye(0xb9c9de,.73));
            for(int32 Mullion=-2;Mullion<=2;++Mullion)
                Frames.Box(Rear+R*(2.64*Mullion)+Z*30.4-D*.62,R*.093,D*.12,Z*1.62,Steel);
            if(FMath::Abs(A+9.)>52.)
            {
                // Inset service galleries and stepped concrete pilasters.
                const V Foot=AtDam(A,13.3,PoolZ-.65),Crown=AtDam(A,.35,65.6);
                Stonework.Beam(Foot,Crown,1.56,1.8,Dye(0x89929f));
                Frames.Beam(Foot+D*.96,Crown+D*.96,.24,.28,Dark);
                for(double Level:{37.5,49.5,61.5})
                {
                    const V ShelfEdge=AtDam(A+9.,(66.-Level)*26./70.+.62,Level);
                    Frames.Box(ShelfEdge,R*8.94,D*.87,Z*.22,Iron);
                    Frames.Box(ShelfEdge+D*.81+Z*1.25,R*8.94,D*.11,Z*.09,Dye(0xc49357));
                    for(int32 J=-2;J<=2;++J)
                    {
                        const V Post=ShelfEdge+R*(J*3.48)+D*.81;
                        Frames.Beam(Post,Post+Z*1.3,.105,.115,Steel);
                    }
                }
            }
            Frames.Box(AtDam(A+9.,.2,64.7),R*9.,D*.6,Z*.26,Steel);
            Stonework.Box(AtDam(A+9.,-4.,66.4),R*9.,D*5.7,Z*.53,Stone);
            Frames.Beam(AtDam(A,1.44,68.2),AtDam(B,1.44,68.2),.12,.13,Iron);
            for(int32 K=0;K<6;++K)Frames.Beam(AtDam(A+3.*K,1.44,66.94),AtDam(A+3.*K,1.44,68.2),.095,.095,Iron);
            Frames.Beam(AtDam(A+9.,.3,66.8),AtDam(A+9.,.3,72.7),.16,.16,Iron);
            Light(AtDam(A+9.,.5,72.7),1.85);
            if(FMath::Abs(A+9.)>52.){
                for(int J=0;J<4;++J){
                    const double H=19.+J*12.;
                    const V Beam=AtDam(A+9.,(66.-H)*26./70.+.6,H);
                    Frames.Box(Beam,R*8.92,D*.61,Z*.44,Iron);
                    Light(Beam+D*.88+Z*.55,1.08);
                }
            }
        }
        for(int32 I=-2;I<=2;++I)
        {
            const double A=I*24.;
            Stonework.Beam(AtDam(A,24.,-4.),AtDam(A,3.8,61.5),4.4,6.1,Stone);
            Stonework.Chamfer(AtDam(A,4.,59.),R*2.7,D*4.4,Z*6.7,.74,Stone,Dye(0xa6a7ae));
            Frames.Box(AtDam(A,4.,65.53),R*2.91,D*4.63,Z*.51,Steel);
            // The ogee noses stand forward of the falling water over its full
            // trajectory. The inclined crest and base dip into the wall.
            // Ring heights, including the painted band, follow the batter.
            const FColor DryCast=Dye(0xcbbdaa),WetCast=Dye(0x887d68);
            auto Barrel=[&](double Level)
            {
                return AtDam(A,9.12+(54.-Level)*.48,Level);
            };
            FCourseRing Apron[17];
            int32 Rings=0;
            auto Nose=[&](double H0,double Radius,FColor Tone)
            {
                const double Reach=4.26*Radius;
                Apron[Rings++]={Barrel(H0),(D+Z*.237)*Reach,R*(4.17*Radius),Tone,(H0-30.)*.175};
            };
            Nose(PoolZ-3.,1.16,Dye(0x484939));
            Nose(PoolZ-.66,1.14,Dye(0x424d34));
            Nose(PoolZ+.21,1.11,Dye(0x687040));
            Nose(PoolZ+1.3,1.086,Dye(0x888052));
            Nose(PoolZ+3.1,1.07,WetCast);
            Nose(PoolZ+5.25,1.061,DryCast);
            Nose(47.06,1.042,DryCast);
            Nose(47.10,1.042,Dye(0xae3425));Nose(49.92,1.034,Dye(0xd04229));
            Nose(49.96,1.034,DryCast);
            Nose(50.9,1.01,Dye(0xcfc2af));
            Nose(52.14,1.004,DryCast);
            Nose(52.58,.98,Dye(0xe4d6bb));
            Nose(52.93,.918,Dye(0xdacdb9));
            Nose(53.18,.79,DryCast);
            Nose(53.28,.642,Stone);
            Loft(Concrete,Apron,Rings,16,true,.867);
            // Galvanised risers pass through sockets on the rounded shoulders.
            // Keep the entire front open to show the continuous red marker.
            const double Offset=I>0?-1.:1.;
            const V Stand=AtDam(A+Offset*.67,10.96,53.35);
            const V Neck=Stand+Z*3.12;
            const FColor Zinc=Dye(0xafb4b6);
            Pipe(Frames,Stand-Z*.51,Neck,.335,Zinc,12);
            Pipe(Frames,Stand-Z*.24,Stand+Z*.39,.56,Iron,12);
            Pipe(Frames,Stand+Z*.29,Stand+Z*.5,.575,Steel,12);
            Pipe(Frames,Neck-Z*.42,Neck-Z*.21,.418,Steel,12);
            BendPipe(Frames,Neck,Z,-D,1.28,.336,Zinc,7);
            const V Outlet=Neck+(Z-D)*1.28;
            Pipe(Frames,Outlet,Outlet-D*1.63,.336,Zinc,12);
            Pipe(Frames,Outlet-D*.91,Outlet-D*1.34,.548,Iron,12);
            Pipe(Frames,Outlet-D*.81,Outlet-D*.97,.57,Steel,12);
            // Dressed pier fronts sit 3 cm proud of the previous plain cap.
            // Carry the shadow lines across the service landing.
            const V Front=AtDam(A,8.43,58.98);
            Concrete.Quad(Front-R*1.94-Z*6.53,Front+R*1.94-Z*6.53,
                          Front+R*1.94+Z*6.53,Front-R*1.94+Z*6.53,Dye(0xc0c2c2),.74,2.47);
            for(double Level:{-3.85,-.54,2.48})
                Frames.Face(Front+D*.025+Z*Level,R*1.96,Z*.034,Dye(0x71777a));
            for(double Side:{-1.,1.})
                Frames.Box(Front+R*(Side*1.84),R*.085,D*.095,Z*6.34,Steel);
            // Access ladder goes up the dry wall and ends on the gallery.
            if(I==-2||I==2)
            {
                const V Base=AtDam(A-Offset*1.43,9.03,53.18);
                for(double Edge:{-1.,1.})
                {
                    const V Foot=Base+R*(Edge*.536);
                    Pipe(Frames,Foot,Foot+Z*14.77,.079,SafetyGold,6);
                    for(double Lift:{.9,6.7,11.4,13.54})
                        Frames.Beam(Foot+Z*Lift,Foot+Z*Lift-D*.99,.129,.143,Iron);
                }
                for(int Rung=0;Rung<25;++Rung)
                {
                    const V Tread=Base+Z*(.48+.552*Rung);
                    Frames.Beam(Tread-R*.55,Tread+R*.55,.11,.115,SafetyGold);
                }
            }
            Frames.Chamfer(AtDam(A,8.6,61.93),R*1.11,D*.52,Z*.62,.18,Iron,Steel);
            Lamps.Face(AtDam(A,9.2,61.96),R*.83,Z*.27,Hot);
            Light(AtDam(A,9.26,62.),2.43);
            S.Lamp(AtDam(A,12.,58.),17.f,2.4f);
            // Tall independent head-gate winches break the skyline and carry
            // the suspended access bridge directly over each falling sheet.
            const V Deck=AtDam(A,4.,67.);
            Frames.Box(Deck,R*2.85,D*4.4,Z*.35,Dark);
            for(double Side:{-1.,1.})
            {
                const V Leg=Deck+R*(Side*1.86);
                Frames.Beam(Leg+D*3.,Leg+D*1.9+Z*8.7,.49,.59,Dye(0xdd9645));
                Frames.Beam(Leg-D*2.8,Leg-D*1.8+Z*8.7,.49,.59,Dye(0xba6a34));
                Frames.Beam(Leg+D*3.,Leg-D*1.8+Z*8.7,.28,.3,Steel);
                Frames.Beam(Leg-D*2.8,Leg+D*1.9+Z*8.7,.28,.3,Steel);
            }
            Frames.Chamfer(Deck+Z*8.9,R*2.74,D*2.61,Z*.62,.43,Iron,Steel);
            Frames.Box(Deck+Z*9.68,R*2.35,D*2.,Z*.41,Dye(0xe5a34d));
            // The crest houses the cable winches, each drum has independent
            // end plates and is seated on the gate frame. The two central
            // spans share one continuous gantry, leaving the skyline clear.
            const V Axle=Deck+D*.45+Z*5.26;
            Pipe(Frames,Axle-R*2.39,Axle+R*2.39,.38,Steel,12);
            for(double End:{-1.,1.}){
                const V Flange=Axle+R*End*1.52;
                Pipe(Frames,Flange-R*.185,Flange+R*.185,1.63,Oxide,16);
                Pipe(Frames,Flange-R*.2,Flange+R*.2,.75,Dark,12);
                const V Base=Deck+R*(End*1.77)+D*.45;
                Frames.Chamfer(Base+Z*2.13,R*.345,D*1.25,Z*1.94,.18,Steel,Iron);
                Frames.Beam(Base+Z*3.6,Flange+Z*.22,.47,.45,Oxide);
            }
            for(int32 Coil=0;Coil<9;++Coil){
                const V K=Axle+R*(Coil*.303-1.21);
                Pipe(Frames,K-R*.155,K+R*.155,1.22,Coil%2?Grout:Iron,14);
            }
            // Short arched operators' cabins terminate both access walks.
            if(I==-2||I==2){
                const V Sill=Deck+Z*9.97;
                Frames.Chamfer(Sill-Z*.15,R*3.89,D*3.81,Z*.28,.29,Steel,Iron);
                for(double Side:{-1.,1.})
                {
                    const V Balcony=Sill+D*(3.74*Side);
                    Frames.Box(Balcony-D*(.96*Side)+Z*.38,R*3.04,D*.105,Z*.24,Oxide);
                    for(double Lift:{.83,1.52})
                        Pipe(Frames,Balcony+Z*Lift-R*3.68,Balcony+Z*Lift+R*3.68,.09,SafetyGold,6);
                    for(int32 Pane=-2;Pane<=2;++Pane)
                    {
                        const V Post=Balcony+R*(Pane*1.794);
                        Frames.Beam(Post,Post+Z*1.53,.1,.11,SafetyGold);
                        if(FMath::Abs(Pane)==2)
                            Frames.Beam(Post-Z*.31,Deck+R*(Pane*.89)+D*(2.06*Side)+Z*6.32,.315,.295,Steel);
                    }
                }
                Frames.Chamfer(Sill+Z*1.95,R*3.18,D*2.68,Z*2.04,.38,Iron,Steel);
                for(double Face:{-1.,1.})for(int Pane=-1;Pane<2;++Pane){
                    const V P=Sill+D*2.72*Face+Z*2.06+R*Pane*1.86;
                    Windows.Face(P,R*(Face*.833),Z*1.25,Dye(Pane==1?0x97a8b7:0xffcb76));
                }
                for(double Face:{-1.,1.})for(int Pane:{-1,1})
                    Windows.Face(Sill+R*(3.22*Face)+D*(Pane*.998)+Z*2.06,D*(Face*.88),Z*1.25,Dye(0xffc971));
                for(int Arc=0;Arc<10;++Arc){
                    auto Roof=[&](int K,double W){
                        const double Angle=K*Tau/20.;
                        return Sill+R*W+D*(3.11*FMath::Cos(Angle))+Z*(3.93+1.63*FMath::Sin(Angle));
                    };
                    Frames.Quad(Roof(Arc,-3.5),Roof(Arc,3.5),Roof(Arc+1,3.5),Roof(Arc+1,-3.5),Steel);
                    for(double Face:{-1.,1.}){
                        const V P=Roof(Arc,Face*3.46),Q=Roof(Arc+1,Face*3.46);
                        Frames.Beam(P,Q,.16,.17,Iron);
                        Frames.Quad(P,Q,Q-Z*((Q-Sill).Z-3.78),P-Z*((P-Sill).Z-3.78),Steel);
                    }
                }
            }
            Light(Deck+Z*9.+D*2.67,1.42);
            if(I==2)continue;
            Frames.Box(Deck+R*12.+D*2.65,R*9.5,D*1.47,Z*.24,Steel);
            for(double Level:{.95,1.82})
                Pipe(Frames,Deck+D*4.49+Z*Level,Deck+D*4.49+R*24.+Z*Level,.105,SafetyGold,6);
            for(int32 J=0;J<=8;++J)
            {
                const V Post=Deck+D*4.49+R*(3.*J);
                Frames.Beam(Post,Post+Z*1.88,.14,.14,SafetyGold);
            }
            for(double Arm:{3.,21.})
            {
                const V Socket=Deck+R*Arm+D*2.7;
                Frames.Beam(Socket,Socket+Z*6.92+R*(Arm<12.?-1.:1.),.14,.16,Dark);
            }
            for(int32 Panel=0;Panel<6;++Panel)
            {
                const V Strut=Deck+R*(Panel*4.)+D*4.2;
                Frames.Beam(Strut,Strut+R*4.+Z*1.81,.18,.18,Dye(0xc98040));
                Frames.Beam(Strut+Z*1.81,Strut+R*4.,.14,.14,Dye(0xc98040));
            }
            Frames.Box(Deck+R*12.+D*4.2+Z*1.81,R*12.,D*.16,Z*.12,Steel);
            Frames.Box(AtDam(A+12.,3.,59.5),R*9.65,D*2.1,Z*5.4,Iron);
            // Folded plate gate with horizontal box girders, lateral
            // rollers and an illuminated service walk under the hoists.
            const V CrownRail=AtDam(A+12.,6.82,62.34);
            Frames.Box(CrownRail,R*9.68,D*1.86,Z*.285,Steel);
            Frames.Box(CrownRail+D*1.84,R*9.57,D*.19,Z*.32,Iron);
            for(double Level:{1.08,1.85})
                Pipe(Frames,CrownRail+D*1.89+Z*Level-R*9.48,CrownRail+D*1.89+Z*Level+R*9.48,.085,SafetyGold,6);
            for(int32 J=-4;J<=4;++J)
            {
                const V Stanchion=CrownRail+D*1.89+R*(J*2.35);
                Frames.Beam(Stanchion,Stanchion+Z*1.89,.119,.122,SafetyGold);
            }
            for(int32 K=-2;K<=2;++K)
            {
                const V Rib=AtDam(A+12.+K*3.37,5.32,58.46);
                Frames.Box(Rib,R*.149,D*.38,Z*3.98,Steel);
                Frames.Box(Rib+D*.357,R*.272,D*.078,Z*3.98,Dye(0x68737c));
            }
            for(double Level:{55.18,58.61,61.57})
            {
                const V Girder=AtDam(A+12.,5.95,Level);
                Frames.Box(Girder,R*9.43,D*.395,Z*.318,Dye(0x737f86));
                Frames.Box(Girder-Z*.318,R*9.43,D*.519,Z*.092,Iron);
            }
            for(double Edge:{-1.,1.})
            {
                const V Runner=AtDam(A+12.+Edge*8.62,6.37,58.29);
                Frames.Box(Runner,R*.35,D*.491,Z*4.11,Dark);
                Frames.Box(Runner+D*.49,R*.47,D*.107,Z*4.12,Steel);
                for(double Level:{-2.31,.61,3.54})
                    Frames.Chamfer(Runner+Z*Level+D*.56,R*.49,Z*.43,D*.19,.12,Iron,Steel);
                const V Bracket=CrownRail+R*(Edge*5.45);
                Frames.Beam(Bracket+D*1.79,Bracket-D*1.41-Z*2.31,.29,.315,Steel);
                Frames.Chamfer(Bracket+Z*3.68,D*1.12,R*1.87,Z*.27,.26,Iron,Steel);
                Lamps.Box(Bracket+Z*3.35,R*1.32,D*1.04,Z*.16,Hot);
                Flare(Glow,Bracket+Z*3.29+D*1.16,R,5.23,.42);
            }
            const double LiftZ=I==-2?54.7:I==-1?51.6:I==0?54.19:52.98;
            const double Drop=LiftZ-PoolZ+.24;
            Frames.Box(AtDam(A+12.,4.18,(LiftZ+54.7)*.5),R*9.68,D*1.14,Z*((54.7-LiftZ)*.5+.32),Iron);
            Frames.Box(AtDam(A+12.,5.45,LiftZ+.19),R*9.74,D*.29,Z*.21,Steel);
            Curtain(S,Falls,Spray,Foam,AtDam(A+12.,5.52,LiftZ),R,D,21.68,Drop);
            for(double Edge:{-1.,1.})
            {
                // Broad tide-stained footings at the plunge basin.
                const V Toe=AtDam(A+12.+Edge*9.96,15.2,PoolZ);
                const V Knuckle=Toe+R*(Edge*2.04)+D*4.74;
                const FCourseRing Footing[]={
                    {Knuckle-Z*1.65,D*4.48,R*4.55,Dye(0x35463c),0.},
                    {Knuckle+Z*.25,D*4.35,R*4.48,Dye(0x58613a),.39},
                    {Knuckle+Z*.71,D*4.26,R*4.39,Dye(0x797955),.57},
                    {Knuckle+Z*.99,D*4.08,R*4.28,Dye(0x989272),.71}};
                // Neighbouring curtains meet at a single shoe.
                if(Edge>0.||I==-2)Loft(Concrete,Footing,UE_ARRAY_COUNT(Footing),14,true,.56);
                for(int32 Splash=0;Splash<6;++Splash)
                {
                    const V Curl=Toe+D*(5.+2.*Splash)-R*(Edge*1.6)+Z*.17;
                    const double Wave=1.+.4*FMath::Cos(Splash*5.2+A);
                    Foam.Face(Curl,R*(2.25*Wave),D*2.21,Dye(0xbde9f7,1.,.51-Splash*.06));
                    Spray.Face(Curl+Z*Wave,R*3.,Z*(2.3*Wave),Dye(0xabcddd,1.,.12-Splash*.018));
                }
            }
            // A broken trail of warm light across the churning plunge pool.
            for(int Strip=0;Strip<32;++Strip)
            {
                const double T=Strip/32.,J=FMath::Sin(Strip*5.61+A);
                const V P=AtDam(A+12.+J*(1.+T*3.),21.+T*44.,PoolZ+.103);
                Foam.Face(P,R*(2.5+J*1.6),D*(.39+.22*J),Dye(0xffbf6a,1.,.64*(1.-T)));
            }
            Glow.Face(AtDam(A+12.,10.4,52.),R*13.,Z*11.,Dye(0xffbf6a,1.,.51));
        }
        for(double H:{-1.,1.})
        {
            const double A=H*62.;
            Stonework.Box(AtDam(A,3.,30.),R*5.3,D*7.,Z*38.,Steel);
            for(double Side:{-1.,1.})
            {
                const V Bay=AtDam(A+Side*5.34,3.,48.5);
                Concrete.Face(Bay,D*(6.83*Side),Z*18.,Dye(0x8d99a6));
                for(double Level:{-10.5,2.,14.})
                {
                    const V Sill=Bay+R*(Side*.14)+Z*Level;
                    Frames.Box(Sill,R*.28,D*6.83,Z*.24,Iron);
                    Frames.Box(Sill+Z*1.92,R*.12,D*5.86,Z*1.45,Dark);
                    Windows.Face(Sill+Z*1.94+R*(Side*.15),D*(5.64*Side),Z*1.21,Dye(0xb9c6d9,.62));
                    for(int32 Mullion=-1;Mullion<=1;++Mullion)
                        Frames.Box(Sill+Z*1.94+D*(Mullion*2.78)+R*(Side*.18),R*.11,D*.093,Z*1.39,Steel);
                }
            }
            Concrete.Quad(AtDam(A-5.3,26.8,0),AtDam(A+5.3,26.8,0),AtDam(A+5.3,10.05,67.),AtDam(A-5.3,10.05,67.),Dye(0x9ca5c5));
            for(double Edge:{A-5.3,A+5.3})
            {
                Frames.Beam(AtDam(Edge,26.8,0),AtDam(Edge,10.05,67.),.62,.65,Steel);
                Frames.Beam(AtDam(Edge,10.05,65.8),AtDam(Edge,10.05,69.2),.34,.42,Stone);
            }
            Light(AtDam(A,12.6,64.),3.93);
            Stonework.Chamfer(AtDam(A,4.,67.8),R*5.84,D*7.77,Z*.89,.82,Steel,Stone);
            Stonework.Chamfer(AtDam(A,3.,72.),R*4.42,D*5.65,Z*4.,.42,Iron,Steel);
            Windows.Face(AtDam(A,8.7,72.),R*3.96,Z*2.27,FColor::White);
            Windows.Face(AtDam(A+H*4.45,3.,72.),D*4.9,Z*2.27,FColor::White);
            Stonework.Chamfer(AtDam(A,3.,76.25),R*5.28,D*6.83,Z*.43,.71,Steel,Stone);
            for(int32 J=-2;J<=2;++J)
                Frames.Box(AtDam(A+J*1.8,8.85,72.),R*.1,D*.14,Z*2.42,Iron);
            for(double Level:{38.,48.,58.})
            {
                const V Walk=AtDam(A,26.8-Level*.25,Level);
                for(double DeckZ:{1.19,2.13})
                    Frames.Beam(Walk+D*1.72-R*5.61+Z*DeckZ,Walk+D*1.72+R*5.61+Z*DeckZ,.21,.23,SafetyGold);
                for(int Bay=-2;Bay<=2;++Bay)
                {
                    const V Plinth=Walk+R*(Bay*2.74)+D*1.69;
                    Frames.Beam(Plinth-Z*.22,Plinth+Z*2.15,.21,.213,SafetyGold);
                    Frames.Beam(Plinth-Z*.16,Plinth-D*2.67-Z*2.68,.342,.303,Steel);
                    Frames.Box(Plinth-Z*.196,D*.316,R*.352,Z*.34,Iron);
                }
                Frames.Box(Walk,R*5.6,D*1.32,Z*.31,Iron);
                Frames.Box(Walk+D*1.3+Z*1.12,R*5.6,D*.11,Z*.1,Steel);
                for(int32 Rail=-2;Rail<=2;++Rail)
                    Frames.Box(Walk+D*1.28+R*(2.72*Rail)+Z*.63,R*.07,D*.07,Z*.59,Iron);
            }
            // Vertical service mains and their flanged bends enter the
            // pump house beside the inspection galleries, clear of the gates.
            for(double Duct:{-1.,1.})
            {
                const V Bottom=AtDam(A+Duct*3.48,18.86,36.42);
                const V Top=AtDam(A+Duct*3.48,12.41,64.68);
                Pipe(Frames,Bottom,Top,.413,Steel,10);
                for(int Ring=0;Ring<6;++Ring)
                {
                    const V Hub=FMath::Lerp(Bottom,Top,.03+Ring*.184);
                    Pipe(Frames,Hub-Z*.18,Hub+Z*.18,.561,Iron,10);
                    Frames.Beam(Hub,Hub-D*1.73,.266,.246,Steel);
                }
                BendPipe(Frames,Top,Z,-D,1.63,.414,Steel,6);
                Pipe(Frames,Top+(Z-D)*1.63,Top+Z*1.63-D*3.,.417,Steel,10);
            }
            Frames.Beam(AtDam(A,3.,76.),AtDam(A,3.,81.),.14,.14,Dark);
            Light(AtDam(A,3.,81.04),1.19);
            for(int32 J=0;J<10;++J)
            {
                const double XX=H*(H>0.?91.+J*1.62:104.+J*5.);
                const V P=AtDam(XX,S.Rand(-16.,22.),-3.);
                const double Height=S.Rand(36.,63.)+FMath::Abs(XX)*.14;
                Crag(Rock,P,V(17.,18.,Height),J*1.49,J*.37,Dye(0x766f84),14);
                for(int32 K=0;K<6;++K)
                    Fir(Trees,P+V(S.Rand(-5.,5.),S.Rand(-5.,5.),Height*.91),S.Rand(10.,19.),S.Rand(0,Tau));
            }
        }
        // Portal crane, maintenance gantry and lower turbine hall.
        const V Portal=AtDam(12.,3.,85.);
        for(double End:{-1.,1.})
        {
            const V Base=Portal+R*(End*12.)-Z*18.;
            for(double Corner:{-1.,1.})
            {
                const V Leg=Base+D*(Corner*3.21);
                Frames.Box(Leg+Z*9.,D*.275,R*.374,Z*9.24,Iron);
                Frames.Box(Leg+Z*.38,D*.69,R*.67,Z*.41,Steel);
                for(int Bay=0;Bay<3;Bay++)
                {
                    const V Node=Leg+Z*(Bay*5.84);
                    Frames.Beam(Node,Node-D*(Corner*6.42)+Z*5.84,.387,.36,Steel);
                    Frames.Box(Node+Z*5.84,D*.49,R*.47,Z*.51,Iron);
                }
                Frames.Beam(Leg+Z*13.4,Leg-R*(End*4.68)+Z*17.82,.319,.342,Steel);
            }
        }
        Frames.Box(Portal,R*14.77,D*4.37,Z*.43,Iron);
        for(double Side:{-1.,1.})
        {
            const V Balcony=Portal+D*(Side*4.35);
            for(double H:{1.06,1.94})
                Frames.Beam(Balcony-R*14.72+Z*H,Balcony+R*14.72+Z*H,.17,.176,SafetyGold);
            for(int J=-5;J<=5;++J)
                Frames.Beam(Balcony+R*(J*2.916),Balcony+R*(J*2.916)+Z*1.96,.14,.132,SafetyGold);
        }
        const V Cab=Portal+R*6.8+Z*3.04;
        Frames.Chamfer(Cab,R*5.03,D*3.12,Z*2.58,.35,Steel,Iron);
        Frames.Box(Cab+Z*2.68,R*5.51,D*3.66,Z*.231,Dark);
        for(int Window=-1;Window<=1;++Window)
            Windows.Face(Cab+R*(Window*3.11)+D*3.16+Z*.23,R*1.29,Z*1.61,FColor::White);
        const V Hoist=Portal-R*1.2-Z*1.17;
        Frames.Box(Hoist,R*2.02,D*1.34,Z*.81,Iron);
        for(double Side:{-1.,1.})
            Pipe(Frames,Hoist+R*Side,Hoist-Z*6.43+R*(Side*.28),.103,Iron,6);
        Frames.Chamfer(Hoist-Z*6.58,R*.79,D*.81,Z*.826,.32,SafetyGold,Iron);
        const V Hook=Hoist-Z*7.32;
        Pipe(Frames,Hook,Hook-Z*.64,.135,Steel,7);
        BendPipe(Frames,Hook-Z*.64,-Z,R,.52,.148,Iron);
        BendPipe(Frames,Hook-Z*1.16+R*.52,R,Z,.52,.148,Steel);
        const V Hall=AtDam(-76.,31.,PoolZ+15.);
        Stonework.Chamfer(Hall,R*27.,D*10.,Z*18.,.92,Steel,Stone);
        Frames.Chamfer(Hall+Z*18.,R*28.,D*11.,Z*.62,1.08,Iron,Steel);
        // The narrow end elevation is directly in view next to the sluice.
        // Match the gallery, clerestory and submerged screens on the long wall.
        const V EndWall=Hall+R*27.06;
        Concrete.Quad(EndWall-D*9.02+Z*17.64,EndWall+D*9.02+Z*17.64,
                      EndWall+D*9.02-Z*17.64,EndWall-D*9.02-Z*17.64,Dye(0x8797a2),2.,4.);
        for(int32 Bay=-1;Bay<=1;++Bay)
        {
            const V P=EndWall+D*(5.83*Bay);
            Frames.Box(P-Z*8.46,R*.39,D*2.55,Z*8.91,Iron);
            Concrete.Face(P+R*.43-Z*8.39,D*2.38,Z*8.66,Dye(0x748595));
            for(int32 Bar=-2;Bar<=2;++Bar)
                Frames.Box(P+R*.51+D*(Bar*.97)-Z*8.66,R*.25,D*.115,Z*8.95,Steel);
            Frames.Box(P+Z*5.13,R*.22,D*2.64,Z*5.22,Dark);
            Windows.Face(P+R*.26+Z*5.23,D*2.37,Z*4.85,Dye(0xf6c288,.67));
            Frames.Box(P+R*.31+Z*5.16,R*.118,D*.112,Z*5.13,Iron);
            Frames.Box(P+R*.31+Z*5.16,R*.118,D*2.46,Z*.138,Iron);
            Windows.Face(P+R*.13+Z*13.58,D*2.22,Z*1.52,Dye(0xa6c8ff,.51));
            Light(P+R*.42+Z*16.63,1.29);
        }
        for(int32 Pier=0;Pier<4;++Pier)
            Frames.Box(EndWall+D*((Pier-1.5)*5.83),R*.42,D*.19,Z*17.73,Iron);
        Frames.Box(EndWall+Z*10.54,R*.54,D*9.93,Z*.23,Iron);
        Frames.Box(EndWall-Z*.28,R*1.53,D*10.66,Z*.38,Steel);
        for(int32 J=-4;J<=4;++J)
        {
            const V Post=EndWall+R*1.42+D*(J*2.59);
            Frames.Beam(Post,Post+Z*1.25,.12,.12,Dark);
            if(J%2==0)Frames.Beam(Post-Z*.61,Post-R*1.51-Z*2.83,.23,.22,Iron);
        }
        Frames.Box(EndWall+R*1.42+Z*1.25,R*.065,D*10.45,Z*.07,Dye(0xcd9a4d));
        // Trussed roof lanterns above the turbine hall, visible from the ramp.
        for(int32 Bay=-2;Bay<=2;++Bay)
        {
            const V Roof=Hall+Z*18.6+R*(Bay*10.4);
            Stonework.Box(Roof+Z*1.51,R*4.92,D*5.1,Z*1.52,Iron);
            Windows.Face(Roof+Z*1.5+D*5.16,R*4.48,Z*1.03,Dye(0xfac281,.76));
            Frames.Beam(Roof-D*5.6+Z*3.1,Roof+D*5.62+Z*3.1,10.36,.41,Steel);
            for(double Side:{-1.,1.})
            {
                const V Foot=Roof+R*(Side*4.82);
                Frames.Beam(Foot+D*8.,Foot+D*5.+Z*2.98,.37,.45,Steel);
            }
        }
        for(int32 I=-3;I<=3;++I)
        {
            const V P=Hall+R*(I*7.42)+D*10.08;
            Stonework.Box(P-Z*9.,R*3.48,D*.92,Z*8.83,Iron);
            Frames.Box(P-Z*.28,R*3.71,D*2.15,Z*.38,Steel);
            Frames.Box(P+Z*10.78,R*3.71,D*.49,Z*.23,Iron);
            Concrete.Face(P+D*.97-Z*7.85,R*3.34,Z*6.79,Dye(0x8a9cac));
            for(double Side:{-1.,1.})
            {
                const V O=P+R*Side*3.62;
                Frames.Box(O,D*.32,R*.13,Z*17.84,Dark);
                Frames.Beam(O+D*1.93-Z*1.03,O+D*1.93+Z*1.29,.108,.108,SafetyGold);
            }
            for(double H:{.63,1.29})Frames.Beam(P-R*3.71+D*1.93+Z*H,P+R*3.71+D*1.93+Z*H,.12,.12,SafetyGold);
            Light(P+D*1.08-Z*.68,2.4);
            Windows.Face(P+Z*5.2,R*3.38,Z*5.15,FColor::White);
            Frames.Box(P+D*.15+Z*5.2,R*.15,D*.21,Z*5.2,Dark);
            Frames.Box(P+D*.15+Z*5.2,R*3.46,D*.22,Z*.14,Dark);
            for(int32 Bar=-2;Bar<=2;++Bar)
                Frames.Box(P+D*1.1+R*(Bar*1.38)-Z*8.,R*.18,D*.28,Z*6.9,Steel);
            Windows.Face(P+Z*13.7,R*2.94,Z*1.51,Dye(0xa6c8ff,.54));
            Light(P+Z*16.8,1.51);
        }
        S.Submit(Stonework,TEXT("CourseConcrete"),0,0,true);
        S.Submit(Concrete,TEXT("CourseConcrete"));
        CRMountainUV::Scree(Rock,10.);
        S.Submit(Rock,TEXT("CircuitRock"),10);S.Submit(Trees,TEXT("RiverNeedles"),0);
        S.Submit(Frames,TEXT("CircuitSteel"),0,780.f,true);S.Submit(Windows,TEXT("Decal"),27,790.f);
        S.Submit(Lamps,TEXT("Decal"),0,780.f);S.Submit(Glow,TEXT("Glow"),32,780.f);
        S.Submit(Falls,TEXT("GateFlow"));S.Submit(Spray,TEXT("Fade"),8);
        S.Submit(Foam,TEXT("Glow"),8);
    }


    // The west flank of each island slopes into a broken scree beach. Its
    // exposed east face is steeper. Hard cliff noses direct the channel past
    // the two elevated sections instead of filling the infield with flat water.
    void Headland(FSite& S,V C,V Size,double Angle,double Phase)
    {
        FBatch Granite,Rock,Pines,Wake,Mist,Deciduous,Wood;
        Pines.Forest=&S.Forest;
        FRandomStream IslandStream(40193+FMath::RoundToInt(Phase*12001.));
        FRandomStream IslandGrove(13684+FMath::RoundToInt(Phase*21521.));
        auto Place=[&](double A,double B){return A+(B-A)*IslandStream.GetFraction();};
        const V R(FMath::Cos(Angle),FMath::Sin(Angle),0);
        const V D=Z^R;
        constexpr int32 M=70;
        auto Rim=[&](double A,double K)
        {
            const double Ruffle=1.+.037*FMath::Sin(6.*A+Phase)+.08*FMath::Cos(4.*A+Phase)+.025*FMath::Sin(15.*A);
            const double Height=1.-Smooth(.24,.997,K);
            const double Shoulder=.75+.21*FMath::Cos(3.*A+Phase)*K+.06*FMath::Sin(14.*A-Phase)*K;
            return C+(R*(Size.X*FMath::Cos(A))+D*(Size.Y*FMath::Sin(A)))*(K*Ruffle)
                    +Z*(Size.Z*Height*Shoulder-1.6);
        };
        for(int32 I=0;I<=M;++I)
        {
            const double A=Tau*I/M;
            for(int32 J=0;J<=12;++J)
            {
                const double K=.001+J*.084;
                const V P=Rim(A,K);
                const V Normal=((Rim(A,K+.01)-P)^(Rim(A+.01,K)-P)).GetSafeNormal(1.e-10,Z);
                const double Lee=Sat(.58+.37*FMath::Sin(5.*A+K*4.2+Phase)
                      +.25*FMath::Cos(9.*A-K*8.6)+.19*FMath::Sin(.095*(P.X+P.Y)));
                const double Cover=Smooth(.23,.71,Normal.Z)*Smooth(.13,.37,K)*(1.-Smooth(.77,.94,K))*Lee;
                const FColor Base=Mix(Dye(0x394857),Dye(0x787581),.8*(1.-K)+.09*FMath::Cos(18.*A));
                const uint32 Vtx=Granite.Add(P,Normal,Mix(Base,Dye(0x41593f),Cover*.95));
                if(I<M&&P.Z>3.&&Cover>.18&&IslandGrove.GetFraction()<Cover*.94)
                {
                    const V Stem=P-Z*1.41;
                    const double H=7.8+7.7*Cover+IslandGrove.GetFraction()*7.8;
                    Fir(Pines,Stem,H,A+K*12.,.89+Lee*.29);
                    if(Cover>.54)
                    {
                        const V Neighbour=Rim(A+.041,K+.035)-Z*1.29;
                        Fir(Pines,Neighbour,H*.685,A*3.1,.84);
                    }
                }
                if(I&&J)Granite.Ring(12,Vtx,true);
            }
            if(I==M)continue;
            const V P=Rim(A,.95);
            const V W(P.X,P.Y,-.83);
            if(I%2==0)Crag(Rock,W,V(Place(3.,7.),Place(2.,7.),Place(2.,8.)),A,A*6.,Dye(0x687686),6);
            if(I%3!=0)
            {
                const V Tide=Rim(A,1.004);
                const V Edge=(Rim(A+.02,1.004)-Tide).GetSafeNormal2D();
                const double Scale=1.55+.97*FMath::Cos(23.*A+Phase);
                Shale(Rock,V(Tide.X,Tide.Y,-.38),Edge,Scale*1.49,Scale,Scale,Phase+I,Dye(0x677579));
            }
            for(int32 J=0;J<3;++J)
            {
                const V Q=Rim(A+Place(-.04,.04),Place(.14,.81));
                const double HeightTree=Place(7.,20.),Value=Place(.74,1.28);
                const V Fall=(Q-C).GetSafeNormal2D();
                if(J==1&&I%6==0)
                    BankTree(Pines,Deciduous,Wood,Q-Z*1.64,Fall,HeightTree,A+J,I%12==0,Size.Y<65.);
                else if(J==2&&Size.Y<65.&&I%6==3)
                    BankTree(Pines,Deciduous,Wood,Q-Z*1.18,Fall,HeightTree*.79,A+Phase,I%12==3);
                else if(FMath::Cos(6.*A+Phase*.6)+FMath::Cos(.12*Q.Z+Phase)>.04)
                    Fir(Pines,Q-Z*1.1,HeightTree,A+J,Value);
                else if(J==0)Brush(Deciduous,Q-Z*.89,Z^Fall,4.+Value,A);
            }
            const double SizeWave=Place(.81,3.8);
            Wake.Face(W+Z*.95,X*SizeWave,Y*(.6*SizeWave),Dye(0xbdebee,1.,Place(.15,.55)));
            if(I%5==1)
            {
                const V Q=Rim(A,.65);
                Crag(Rock,Q-Z*11.,V(9.,10.,Place(12.,27.)),A,-A,Dye(0x8c8390),10);
            }
            if(I%7==0)
            {
                const V Q=Rim(A,1.01);
                // The south cut now occupies the island's old waterline.
                // Its tall mist cards intersect the exposed terraces, leaving
                // a straight blue edge. Use only the scene fog in this inlet.
                if(Q.X>-337.&&Q.X<-253.&&Q.Y<-184.)
                {
                    // Preserve the three placement samples for the next rim sector.
                    for(int32 Draw=0;Draw<3;++Draw)(void)IslandStream.GetFraction();
                    continue;
                }
                Mist.Face(Q+Z*Place(6.,15.),(Z^(Q-C).GetSafeNormal2D())*Place(27.,48.),Z*Place(4.,12.),Dye(0x8ca4d3,1.,.165));
            }
        }
        CRMountainUV::Scree(Granite,13.);
        CRMountainUV::Scree(Rock,9.);
        S.Submit(Granite,TEXT("CircuitRock"),10);S.Submit(Rock,TEXT("CircuitRock"),10,720.f);
        S.Submit(Pines,TEXT("RiverNeedles"),0,720.f);
        S.Submit(Deciduous,TEXT("CircuitLeaves"),11,462.f);S.Submit(Wood,TEXT("CircuitTimber"),0,462.f);
        S.Submit(Wake,TEXT("Glow"),8,550.f);S.Submit(Mist,TEXT("Fade"),8);
    }

    // Stacked side chutes spill over ledges at the two west-bank apexes.
    // The lip and impact point are small volumes so the spray has depth
    // even when passing a waterfall at a grazing angle.
    void Cataract(FSite& S,V Base,V Flow,double Scale)
    {
        FBatch Rock,Pines,Falls,Spray,Wake;
        Pines.Forest=&S.Forest;
        const V D=Flow.GetSafeNormal2D(),R=Z^D;
        for(int32 Row=0;Row<3;++Row)
        {
            const double Height=Scale*(72.-24.*Row),Width=Scale*(11.+Row*4.);
            const V K=Base+Z*Height+D*((Row-2)*17.*Scale);
            for(int32 I=-4;I<=4;++I)
            {
                const double HW=Height*S.Rand(1.01,1.38);
                const double H=FMath::Abs(I)<2?Height-.58:HW;
                const V P=K-Z*(Height+2.)+R*(I*Width*.41)-D*(5.6*Scale);
                const V B(Width*(FMath::Abs(I)>=2?.67:.42),Scale*(FMath::Abs(I)>=2?12.:8.),H+2.);
                Crag(Rock,P,B,0.,Row+I,Dye(0x767589),14);
                if(FMath::Abs(I)>=3)
                {
                    const V BaseRock=P+D*(7.2*Scale);
                    Outcrop(Rock,BaseRock,R,Width*.42,4.2*Scale,HW*.84,Row*7.+I*1.49,Dye(0x807d79));
                }
                if(FMath::Abs(I)>=2)
                    Fir(Pines,P+Z*(HW*.917),S.Rand(8.,21.),Row+I);
            }
            const V Lip=K-D*(4.*Scale);
            Curtain(S,Falls,Spray,Wake,Lip,R,D,Width,24.38*Scale);
            if(Row<2)
            {
                const V Q=Lip+D*(15.*Scale)-Z*(23.94*Scale);
                Wake.Face(Q,R*(Width*.82),D*(Scale*6.),Dye(0xc7e4f6,1.,.81));
            }
        }
        CRMountainUV::Scree(Rock,10.);
        S.Submit(Rock,TEXT("CircuitRock"),10,0,true);S.Submit(Pines,TEXT("RiverNeedles"),0);
        S.Submit(Falls,TEXT("Cascade"));S.Submit(Spray,TEXT("Fade"),8);
        S.Submit(Wake,TEXT("Glow"),8);
    }
    #include "CRRiverBankArt.inl"

    void Infield(FSite& S)
    {
        // The lowered north crossing now cuts into the old headland. Retire
        // the toe into the inlet and leave a continuous channel at the pier.
        Headland(S,V(-195.,-10.,0),V(102.,181.,87.),-.3,2.4);
        Headland(S,V(132.,-51.,0),V(120.,174.,110.),.37,.96);
        Headland(S,V(-287.,-141.,0),V(51.,60.,34.),-.44,.32);
        Headland(S,V(-246.,164.,0),V(59.,39.,63.),.41,2.39);
        Headland(S,V(206.,-184.,0),V(66.,46.,26.),-.19,.28);
        Headland(S,V(68.,148.,0),V(65.,36.,43.),.35,1.95);
        Cataract(S,V(-324.,101.,0.),V(-1.,.52,0),.95);
        Cataract(S,V(-330.,-160.,0.),V(-.96,.21,0),.63);
        Cataract(S,V(206.,-96.,0.),V(.89,-.42,0),.83);
    }


}

double WaterHeightCM(const FVector& Position)
{
    return 100.*WaterLevel(Position.X*.01,Position.Y*.01);
}

void Build(AActor* Owner)
{
    if(!IsValid(Owner)||!Owner->GetRootComponent()||Owner->GetNetMode()==NM_DedicatedServer||IsRunningCommandlet())return;
    FSite S(Owner);
    Skyline(S);
    Water(S);
    BasinShore(S);
    Cliffs(S);
    RetainingWalls(S);
    Infield(S);
    RiverBankArt::Build(S,{true,.753,.801});
    RiverBankArt::Build(S,{false,.876,.922});
    Dam(S);
    Viaduct(S);
    Railing(S);
    StartingGate(S);
    S.Forest.Install();
    S.GroundCover.Install(Owner);
    CRFoundryRoadside::Build(Owner,S.Material(TEXT("Surface"),0));
    UE_LOG(LogTemp,Display,TEXT("River Rift: %d landscape batches, %d triangles, %d materials"),S.Count,S.Triangles,S.Palette.Num());
}
}


#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRRiverGeometryTest,"CrashEscape.Foundry.RiverCourse",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRRiverGeometryTest::RunTest(const FString& Parameters)
{
    using namespace CRRiverCourse;
    constexpr int32 Stations=3072;
    const double L=Length(),Pitch=L/Stations;
    TestTrue(TEXT("River loop within the target distance"),L>=270000.&&L<=300000.);
    TestTrue(TEXT("Start/finish seam"),Point(0.).Equals(Point(L),.01));
    TestTrue(TEXT("Negative stations wrap onto the grid"),Point(-3400.).Equals(Point(L-3400.),.01));
    double LateralError=0.,StationError=0.,MaxGrade=0.,JumpGrade=0.,MaxTurn=0.,WorstLength=0.;
    double Clearance=MAX_dbl;
    for(int32 I=0;I<Stations;++I)
    {
        const double S=Pitch*I,T=double(I)/Stations;
        // Check the main deck and the entire reachable width of either
        // branch, using the base elevation even on elevated sections.
        for(int Side=Fork(T,-1)?-57:-13;Side<=(Fork(T,1)?57:13);Side+=1)
        {
            const auto P=At(T,Side);
            Clearance=FMath::Min(Clearance,P.Z-WaterLevel(P.X,P.Y)-.07);
        }
        const FVector Delta=Point(S+Pitch)-Point(S);
        const double Grade=FMath::Abs(Delta.Z)/Pitch;
        MaxGrade=FMath::Max(MaxGrade,Grade);
        WorstLength=FMath::Max(WorstLength,FMath::Abs(Delta.Size()-Pitch));
        const auto Direction=[](double D){return Rotation(D).Vector().GetSafeNormal2D();};
        MaxTurn=FMath::Max(MaxTurn,(Direction(S+Pitch)-Direction(S)).Size()/Pitch);
        if((T>=.20&&T<=.23)||(T>=.70&&T<=.73))JumpGrade=FMath::Max(JumpGrade,Grade);
        for(double Side:{-3200.,-1200.,0.,1200.,3200.})
        {
            double Found=0.;
            const double Along=Project(Point(S,Side,220.),Found);
            LateralError=FMath::Max(LateralError,FMath::Abs(Found-Side));
            StationError=FMath::Max(StationError,FMath::Abs(CRFoundryRules::Shortest(S-Along,L)));
        }
    }
    TestTrue(TEXT("Uniform sampling within one millimetre"),WorstLength<.1);
    TestTrue(TEXT("All road decks clear the spillway basin"),Clearance>5.);
    FBatch Bank;
    for(int32 I=0;I<1024;++I)
    {
        const auto A=Shelf(I/1024.,0.),B=Shelf((I+1)/1024.,0.);
        RockWall(Bank,A,B,-16.,Dye(0x465269));
    }
    TestEqual(TEXT("Shelf at every station closed on both faces"),Bank.ProcIndexBuffer.Num(),1024*12);
    for(int32 Sides:{8,15})
    {
        FBatch SampleRock;
        Crag(SampleRock,V(115.,81.,55.),V(5.,7.,8.),.23,1.34,Dye(0x768799),Sides);
        const int32 Count=SampleRock.ProcVertexBuffer.Num();
        bool Joined=true;
        for(int32 J=0;J<=Sides;++J)
        {
            const V Top=SampleRock.ProcVertexBuffer[J].Position;
            const V Bottom=SampleRock.ProcVertexBuffer[Count-1-Sides+J].Position;
            Joined&=Bottom.Z<=-399.&&V::DistSquared2D(Top,Bottom)<1.e-6;
        }
        TestTrue(TEXT("Every rock foot submerges without widening the footprint"),Joined);
    }
    TestTrue(TEXT("Lateral projection within two millimetres"),LateralError<.2);
    TestTrue(TEXT("No crossovers within the playable corridor"),StationError<22.);
    TestTrue(TEXT("Gradient within nine percent"),MaxGrade<.09);
    TestTrue(TEXT("Level takeoff zones"),JumpGrade<.001);
    TestTrue(TEXT("No corner tighter than 85 metres"),MaxTurn<1./8500.);
    return true;
}
#endif
