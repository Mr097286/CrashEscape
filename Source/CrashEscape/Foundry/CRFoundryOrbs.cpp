#include "CRFoundryOrbs.h"
#include "CRFoundryRoad.h"
#include "CRFoundryRules.h"
#include "../CRMenuPreferences.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "ProceduralMeshComponent.h"

namespace CRFoundryOrbs
{
namespace
{
    constexpr double Radius=RadiusCM,Tau=2.*UE_DOUBLE_PI;
    constexpr uint32 Paint[]={0x239fff,0xffac0d,0xff3721,0x9647ff,0x1de188,0x15dfed};
    FLinearColor SRGB(uint32 Hex)
    {
        return FLinearColor::FromSRGBColor(FColor(uint8(Hex>>16),uint8(Hex>>8),uint8(Hex)));
    }

    // Axis +X faces the camera. The cross-section, warm trim and eight clasps
    // are the original foundry-orbs.js profile converted from metres to cm.
    struct FMesh : FProcMeshSection
    {
        uint32 Add(const FVector& Position,const FLinearColor& Color,FVector2D UV=FVector2D::ZeroVector)
        {
            FProcMeshVertex& V=ProcVertexBuffer.AddDefaulted_GetRef();
            V.Position=Position;V.Color=Color.ToFColor(false);V.UV0=UV;
            SectionLocalBox+=Position;
            return uint32(ProcVertexBuffer.Num()-1);
        }
        void Bridge(uint32 A,uint32 B)
        {
            ProcIndexBuffer.Append({A,A+1,B,A+1,B+1,B});
        }
        void Strip(double R0,double H0,double R1,double H1,uint32 C0,uint32 C1,double A=0.,double Width=Tau,int32 Steps=52)
        {
            const FLinearColor Low=SRGB(C0),High=SRGB(C1);
            for(int32 I=0;I<=Steps;I++)
            {
                const double Angle=A+Width*I/Steps;
                const FVector Direction(-FMath::Cos(Angle),FMath::Sin(Angle),0);
                const uint32 V=Add(Direction*R0+FVector(0,0,H0),Low);
                Add(Direction*R1+FVector(0,0,H1),High);
                if(I)Bridge(V-2,V);
            }
        }
        void FadeRing(double R0,double R1,float Alpha0,float Alpha1,FLinearColor Color,bool Vertical,double H=0.)
        {
            constexpr int32 Steps=40;
            for(int32 I=0;I<=Steps;I++)
            {
                const double Angle=Tau*I/Steps;
                const double C=FMath::Cos(Angle),S=FMath::Sin(Angle);
                const FVector D=Vertical?FVector(0,C,S):FVector(C,S,0);
                const FVector Origin(0,0,H);
                const uint32 V=Add(Origin+D*R0,Color.CopyWithNewOpacity(Alpha0));
                Add(Origin+D*R1,Color.CopyWithNewOpacity(Alpha1));
                if(I)Bridge(V-2,V);
            }
        }
    };
    void Footing(FMesh& Base,FMesh& Far)
    {
        struct FEdge { double R,H;uint32 C; };
        constexpr FEdge Profile[]={
            {0,20.5,0x35405b},{52,20.3,0x59607c},{78,20.8,0x313347},
            {84.2,21.9,0x916045},{86.3,23.6,0xff8113},{90.7,24.4,0xffe6a3},
            {95.6,24.2,0xffeaab},{98,22.2,0xf88f17},{101,21.3,0x393042},
            {112.4,20.9,0x746e7d},{124,21,0x58526a},{127.5,22.1,0xffaa26},
            {130.6,22.1,0xd58421},{132.2,20.8,0x2d2c43},{142.6,21.2,0x494d68},
            {145.7,21.6,0x8e8290},{149,20.1,0xc0a28e},{155.5,15.1,0x626174},
            {157.2,13.2,0x292b44},{157.4,11,0x232339},{160.7,10.4,0x5f586c},
            {166,4.3,0x303049},{170.4,3.2,0x454659},{172,.4,0x191c2f},{170,-5.5,0x161b2e}
        };
        for(int32 I=1;I<UE_ARRAY_COUNT(Profile);I++)
        {
            const auto& A=Profile[I-1];const auto& B=Profile[I];
            Base.Strip(A.R,A.H,B.R,B.H,A.C,B.C);
        }
        for(int32 I=0;I<8;I++)
        {
            const double A=I*Tau/8+.39;
            Base.Strip(134,21.1,136,23.3,0x565875,0xb7a69c,A-.082,.164,4);
            Base.Strip(136,23.3,153,23.7,0xb7a69c,0x88879c,A-.082,.164,4);
            Base.Strip(153,23.7,173.5,2,0x676477,0x353853,A-.082,.164,4);
            Base.Strip(159.9,17.8,165.9,12,0x3c3942,0x171625,A-.017,.034,2);
            Base.Strip(161.1,17.6,164,14.8,0xffcb70,0xb68349,A-.011,.022,2);
            for(double Edge:{-.082,.082})
            {
                Base.Strip(136,23.2,153,23.6,0x343451,0x4c4868,A+Edge-.004,.008,1);
                Base.Strip(153,23.6,174.3,2,0x353142,0x242438,A+Edge-.004,.008,1);
            }
            Base.Strip(157.9,14.4,161.1,11,0xffbf22,0xffdd85,A+.30,.185,7);
        }
        Far.Strip(0,20,86,20,0x35405b,0x555375,0,Tau,24);
        Far.Strip(86,20,99,22,0xff8113,0xffeaab,0,Tau,24);
        Far.Strip(99,22,137,20,0x393042,0x656175,0,Tau,24);
        Far.Strip(137,20,172,-3,0x968690,0x191c2f,0,Tau,24);
    }

    // A violet U-turn arrow distinguishes the counterflow portal from random supplies.
    struct FSymbol
    {
        static float DistanceSquared(FVector2f P,FVector2f A,FVector2f B)
        {
            const auto D=B-A;
            const float T=FMath::Clamp(FVector2f::DotProduct(P-A,D)/FMath::Max(.001f,D.SizeSquared()),0.f,1.f);
            return (P-A-D*T).SizeSquared();
        }
        float Coverage(int32 K,FVector2f P)const
        {
            if(P.X<0||P.Y<0||P.X>128||P.Y>128)return 0;
            if(K==5){
                const float Eye=FMath::Abs((P-FVector2f(64,31)).Size()-11.f);
                const float Shaft=FMath::Sqrt(DistanceSquared(P,{64,42},{64,80}));
                const float Bend=P.Y>=78.f?FMath::Abs((P-FVector2f(82,78)).Size()-18.f):MAX_flt;
                const float Tip=FMath::Sqrt(FMath::Min(DistanceSquared(P,{100,80},{99,63}),DistanceSquared(P,{99,63},{86,74})));
                return 1.f-FMath::SmoothStep(4.f,6.f,FMath::Min(FMath::Min(Eye,Shaft),FMath::Min(Bend,Tip)));
            }
            if(K==4){
                const float X=FMath::Abs(P.X-64.f),Y=FMath::Abs(P.Y-64.f);
                return 1.f-FMath::SmoothStep(-1.f,1.f,FMath::Max(FMath::Min(X,Y)-12.f,FMath::Max(X,Y)-39.f));
            }
            if(K<3)
            {
                const float X=P.X-64.f,Y=P.Y-46.f;
                const float Ring=FMath::Abs(FMath::Sqrt(X*X+Y*Y)-24.f);
                const float Bend=Y<0.f||X>0.f?Ring:MAX_flt;
                const float Line=FMath::Min(DistanceSquared(P,{87,50},{64,74}),DistanceSquared(P,{64,74},{64,82}));
                const float D=FMath::Min3(Bend,FMath::Sqrt(Line),(P-FVector2f(64,103)).Size());
                return 1.f-FMath::SmoothStep(6.f,8.f,D);
            }
            // Rounded U-turn, with the tip pointing back at the driver.
            const float X=P.X-64.f,Y=P.Y-54.f;
            const float Bend=Y<0.f?FMath::Abs(FMath::Sqrt(X*X+Y*Y)-30.f):MAX_flt;
            float Nearest=Bend*Bend;
            Nearest=FMath::Min(Nearest,DistanceSquared(P,{34,54},{34,93}));
            Nearest=FMath::Min(Nearest,DistanceSquared(P,{94,54},{94,102}));
            Nearest=FMath::Min(Nearest,DistanceSquared(P,{73,82},{94,103}));
            Nearest=FMath::Min(Nearest,DistanceSquared(P,{94,103},{113,82}));
            return 1.f-FMath::SmoothStep(5.3f,6.7f,FMath::Sqrt(Nearest));
        }
    };

    // All pickups share six lens maps. Only the filaments move at runtime.
    UMaterialInterface* Lens(AActor& Owner,UMaterialInterface* Material,int32 K,const FSymbol& Symbol)
    {
        constexpr int32 Size=192;
        TArray<FColor> Data;
        Data.Reserve(Size*Size);
        const uint32 C=Paint[K];
        const FLinearColor Tint(float(uint8(C>>16))/255.f,float(uint8(C>>8))/255.f,float(uint8(C))/255.f);
        const FLinearColor Light=FMath::Lerp(Tint,FLinearColor::White,.61f);
        const float Time=K*1.72f;
        for(int32 Row=0;Row<Size;Row++)for(int32 Col=0;Col<Size;Col++)
        {
            const float X=(Col+.5f)*2.f/Size-1.f,Y=1.f-(Row+.5f)*2.f/Size;
            const float R2=FMath::Min(1.f,X*X+Y*Y),R=FMath::Sqrt(R2),Facing=FMath::Sqrt(1.f-R2);
            const float U=X*Facing*2.f,V=Y*Facing*2.f,Z=Facing*Facing*2.f-1.f;
            const float Horizon=V-.041f*FMath::Sin(13.f*U+Time*.19f)-.018f*FMath::Sin(39.f*U);
            const float Sky=FMath::SmoothStep(.06f,.14f,Horizon);
            const float Second=FMath::SmoothStep(.13f,.21f,Horizon-.126f*FMath::Sin(U*3.f+Time*.08f));
            const float Angle=FMath::Atan2(Y,X);
            FLinearColor Color=FLinearColor(.042f,.044f,.106f)+Tint*(.172f+.16f*R2+.65f*FMath::Square(FMath::Min(0.f,Y)));
            Color+=FMath::Lerp(Tint,FLinearColor(.92f,.871f,.89f),.30f)*((.086f*Sky+.07f*Second)*(.61f+U*.23f));
            Color+=Tint*(.064f*FMath::Pow(FMath::Abs(FMath::Sin(U*23.f+Z*11.f+Time*.38f)),9.f)*Sky);
            Color+=FMath::Lerp(Tint,FLinearColor(.9f,.89f,1.f),.48f)*(.42f*FMath::SmoothStep(.26f,.86f,Y)*(.56f+.19f*FMath::Sin(Time+Angle*2.f)));
            Color+=Tint*(.19f*FMath::Exp(-FMath::Abs(R-.834f)*10.f)+.52f*FMath::Square(1.f-Facing));
            Color+=Light*(.087f*FMath::Pow(FMath::Abs(FMath::Sin(29.f*Angle+Time*.68f)),18.f)*FMath::SmoothStep(.15f,.43f,R)*(1.f-FMath::SmoothStep(.65f,.81f,R)));
            Color+=Light*(.84f*FMath::Exp(-FMath::Abs(R-.972f)/.026f)+.41f*FMath::Exp(-FMath::Abs(R-.903f)/.016f)*(.51f+.49f*FMath::Sin(3.f*Angle-Time)));
            const float Logo=Symbol.Coverage(K,{64.f+X*(128.f/1.26f),64.f-Y*(128.f/1.26f)});
            Color=FMath::Lerp(Color,FLinearColor(1.f,.973f,.858f),Logo);
            const float GX=.8f*X-.6f*Y,GY=.6f*X+.8f*Y;
            auto Flare=[&](float A,float B,float W,float H){
                return FMath::Exp(-FMath::Square((GX-A)/W)-FMath::Square((GY-B)/H));
            };
            Color+=FLinearColor(1,.978f,.917f)*(1.23f*Flare(.224f,.711f,.043f,.027f)+.72f*Flare(.06f,-.829f,.132f,.043f)
                +.39f*FMath::Exp(-FMath::Square((X+.598f)/.102f)-FMath::Square((Y-.56f)/.082f)));
            Color+=Light*(.18f*Flare(.02f,.761f,.4f,.13f));
            Color.A=1.f;
            Data.Add(Color.ToFColor(false));
        }
        const TConstArrayView64<uint8> Bytes(reinterpret_cast<const uint8*>(Data.GetData()),int64(Data.Num())*sizeof(FColor));
        UTexture2D* Map=UTexture2D::CreateTransient(Size,Size,PF_B8G8R8A8,NAME_None,Bytes);
        if(!Map)return Material;
        auto* MID=UMaterialInstanceDynamic::Create(Material,&Owner);
        MID->SetTextureParameterValue(TEXT("BaseMap"),Map);
        return MID;
    }

    void Shell(FMesh& M,int32 Segments,int32 Rings)
    {
        for(int32 I=0;I<=Rings;I++)
        {
            const double Phi=UE_DOUBLE_PI*I/Rings;
            const double H=FMath::Cos(Phi),R=FMath::Sin(Phi);
            for(int32 J=0;J<=Segments;J++)
            {
                const double A=Tau*J/Segments;
                const double U=R*FMath::Sin(A),V=R*FMath::Cos(A);
                const FVector N(H,-U,V);
                const uint32 B=M.Add(Radius*N,FLinearColor::White,FVector2D(.5+.496*U,.5-.496*V));
                M.ProcVertexBuffer[B].Normal=N;
                if(I&&J)M.Bridge(B-Segments-2,B-1);
            }
        }
    }

    // Additive ribbons follow the hemisphere. One transform per strand instead
    // of rebuilding mesh sections or uploading pixels on the game thread.
    void Filament(FMesh& M,int32 K,int32 Index)
    {
        const auto Color=FMath::Lerp(SRGB(Paint[K]),FLinearColor::White,.31f);
        const double Phase=K*1.72;
        constexpr int32 Steps=144;
        for(int32 Band=0;Band<2;Band++)
        {
            for(int32 I=0;I<=Steps;I++)
            {
                const double A=Tau*I/Steps;
                const double Noise=.031*FMath::Sin(17*A+Phase)+.016*FMath::Sin(47*A-1.7*Phase)+.01*FMath::Sin(87*A+Phase);
                const double R=Index?.735+.096*FMath::Sin(4*A+1.33*Phase)-.81*Noise:.81+.052*FMath::Sin(6*A-Phase)+Noise;
                const float Pulse=Index?.3f+.3f*float(FMath::Sin(6*A-Phase)):.36f+.34f*float(FMath::Cos(7*A+Phase));
                const double HalfWidth=Band?.011:.034;
                for(double Offset:{-HalfWidth,HalfWidth})
                {
                    const double D=R+Offset;
                    M.Add((Radius+1.4)*FVector(FMath::Sqrt(1.-D*D),-FMath::Cos(A)*D,FMath::Sin(A)*D),
                          Color.CopyWithNewOpacity(Pulse*(Band?1.f:.19f)));
                }
                if(I)
                {
                    const auto B=uint32(M.ProcVertexBuffer.Num()-2);
                    M.Bridge(B-2,B);
                }
            }
        }
        // Elongated glint at the edge of the sky band.
        if(Index==0)
        {
            auto Patch=[&](double X,double Y,float Alpha)
            {
                M.Add((Radius+1.)*FVector(FMath::Sqrt(1.-X*X-Y*Y),-(.8*X+.6*Y),-.6*X+.8*Y),
                    FLinearColor(1.f,.98f,.92f,Alpha));
            };
            const uint32 Centre=M.ProcVertexBuffer.Num();Patch(.011,.759,1.f);
            for(int32 I=0;I<=24;I++)
            {
                const double A=Tau*I/24;
                Patch(.011+.182*FMath::Cos(A),.759+.064*FMath::Sin(A),0);
                if(I)M.ProcIndexBuffer.Append({Centre,Centre+I,Centre+I+1});
            }
        }
    }

    UProceduralMeshComponent* Piece(AActor& Owner,USceneComponent* Parent)
    {
        auto* M=NewObject<UProceduralMeshComponent>(&Owner,NAME_None,RF_Transient);
        M->SetupAttachment(Parent);
        M->SetMobility(EComponentMobility::Movable);
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetGenerateOverlapEvents(false);
        M->SetCanEverAffectNavigation(false);
        M->SetCastShadow(false);
        M->bAffectDistanceFieldLighting=false;M->bAffectDynamicIndirectLighting=false;
        M->SetReceivesDecals(false);
        M->SetCullDistance(21500.f);
        return M;
    }
    void Section(UProceduralMeshComponent& M,int32 Index,const FMesh& Geometry,UMaterialInterface* Material,bool Visible=true)
    {
        M.SetMaterial(Index,Material);
        M.SetProcMeshSection(Index,Geometry);
        if(!Visible)M.SetMeshSectionVisible(Index,false);
    }
    void Detail(UProceduralMeshComponent& M,bool& Previous,bool Near)
    {
        if(Near==Previous)return;
        M.SetMeshSectionVisible(0,Near);
        M.SetMeshSectionVisible(1,!Near);
        Previous=Near;
    }
}

void Build(AActor& Owner,TArray<FGlobe>& Orbs)
{
    if(!Orbs.IsEmpty()||!FApp::CanEverRender()||Owner.GetNetMode()==NM_DedicatedServer||!Owner.GetRootComponent())return;
    auto* Enamel=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Decal.M_Decal"));
    auto* Glow=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Glow.M_Glow"));
    auto* Fade=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_Fade.M_Fade"));
    if(!Enamel||!Glow||!Fade)
    {
        UE_LOG(LogTemp,Error,TEXT("CR_FOUNDRY missing lens materials"));
        return;
    }
    auto* FootMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Foundry/Scenery/M_CourseSteel.M_CourseSteel"));
    if(!FootMaterial)FootMaterial=Enamel;
    FMesh Base,FarBase,Full,Small,Shadow;
    Footing(Base,FarBase);
    Shell(Full,48,28);Shell(Small,20,14);
    Shadow.FadeRing(0,163,.91f,.74f,SRGB(0x151326),false,2.8);
    Shadow.FadeRing(163,196,.74f,.25f,SRGB(0x151326),false,2.8);
    Shadow.FadeRing(196,247,.25f,0,SRGB(0x151326),false,2.8);
    const FSymbol Symbol;
    const FCRTrack Track(Owner.GetWorld());const double L=Track.Length();
    Orbs.Reserve(3*UE_ARRAY_COUNT(CRFoundryRules::Supplies));
    for(int32 K=0;K<UE_ARRAY_COUNT(Paint);K++)
    {
        const FLinearColor Tone=SRGB(Paint[K]);
        FMesh Halo,Pool,Strands[2];
        Halo.FadeRing(89,96,.59f,.56f,Tone,true);
        Halo.FadeRing(96,108,.56f,.23f,Tone,true);
        Halo.FadeRing(108,141,.23f,.064f,Tone,true);
        Halo.FadeRing(141,196,.064f,0,Tone,true);
        Pool.FadeRing(0,30,.86f,.55f,Tone,false,23.5);
        Pool.FadeRing(30,46,.55f,.08f,Tone,false,23.5);
        Pool.FadeRing(46,64,.08f,0,Tone,false,23.5);
        Filament(Strands[0],K,0);Filament(Strands[1],K,1);
        auto* Finish=Lens(Owner,Enamel,K,Symbol);
        for(int32 Row=0;Row<(K==3?2:CRFoundryRules::Rows);Row++)
        {
            int32 Lane=0;
            if(K!=3){
                while(Lane<3&&CRFoundryRules::Globe(Row,Lane)!=K)++Lane;
                if(Lane>=3)continue;
            }
            const double D=L*(K==3?CRFoundryRules::BlinkAt(Row,Track.River,Track.Polar):CRFoundryRules::SupplyAt(Row,Track.River,Track.Polar));
            FGlobe& O=Orbs.AddDefaulted_GetRef();O.Row=Row;O.Kind=K;O.Lane=Lane;
            O.Origin=Track.Point(D,K==3?(Row?460.:-460.):(Lane-1)*500.);
            auto* Socket=Piece(Owner,Owner.GetRootComponent());
            Section(*Socket,0,Base,FootMaterial,false);Section(*Socket,1,FarBase,FootMaterial);
            Section(*Socket,2,Shadow,Fade);Section(*Socket,3,Pool,Glow);
            Socket->SetVisibility(false);Socket->RegisterComponent();
            Socket->SetWorldLocationAndRotation(O.Origin,Track.Rotation(D));
            O.Base=Socket;
            auto* Ball=Piece(Owner,Owner.GetRootComponent());
            Section(*Ball,0,Full,Finish,false);Section(*Ball,1,Small,Finish);
            Section(*Ball,2,Halo,Glow);
            Ball->SetVisibility(false);Ball->RegisterComponent();
            O.Ball=Ball;
            for(int32 J=0;J<2;J++)
            {
                auto* Ring=Piece(Owner,Ball);
                Ring->SetCullDistance(6900.f);
                Section(*Ring,0,Strands[J],Glow);
                Ring->SetVisibility(false);Ring->RegisterComponent();
                O.Strands[J]=Ring;
            }
        }
    }
}

double Height(float Time,int32 Kind)
{
    const double Clock=Time*FMath::Clamp(CRPresentation::Current().OrbMotion,0.f,1.f);
    return 160.5+8.3*FMath::Sin(Clock*2.34+Kind*.31);
}
void Update(AActor& Owner,TArray<FGlobe>& Orbs,float Time,const CRFoundryRules::FPickupGrid& Grid,int Lap,int LastBlink)
{
    if(Orbs.IsEmpty()||!Owner.GetWorld())return;
    auto* PC=Owner.GetWorld()->GetFirstPlayerController();
    if(!PC)return;
    FVector Camera;FRotator View;
    PC->GetPlayerViewPoint(Camera,View);
    const auto& Config=CRPresentation::Current();
    const double Clock=Time*FMath::Clamp(Config.OrbMotion,0.f,1.f);
    const double Scale=1.; // HUD sizing must never enlarge the in-world target.
    const double CloseBase=Config.Effects<2?4680.:8750.;
    const double CloseLens=Config.Effects<2?3300.:5100.;
    for(auto& O:Orbs)
    {
        auto* Base=O.Base.Get();auto* Ball=O.Ball.Get();
        if(!Base||!Ball)continue;
        const double D2=FVector::DistSquared(Camera,O.Origin);
        const bool Seen=D2<FMath::Square(21500.);
        if(Base->IsVisible()!=Seen)Base->SetVisibility(Seen);
        const bool Show=Seen&&(O.Kind==3?LastBlink<2*Lap+O.Row:
            Grid.Open(O.Row,O.Lane,Time));
        if(Seen)Detail(*Base,O.bNearBase,D2<FMath::Square(CloseBase));
        if(Ball->IsVisible()!=Show)
        {
            Ball->SetVisibility(Show);
            if(!Show)for(auto& Part:O.Strands)if(Part.IsValid())Part->SetVisibility(false);
        }
        if(!Show)continue;
        Detail(*Ball,O.bNearBall,D2<FMath::Square(CloseLens));
        const FVector Centre=O.Origin+FVector(0,0,Height(Time,O.Kind));
        Ball->SetWorldTransform(FTransform((Camera-Centre).Rotation(),Centre,FVector(Scale)));
        const bool Arcs=D2<FMath::Square(Config.Effects<2?3900.:6500.);
        for(int32 J=0;J<2;J++)if(auto* Ring=O.Strands[J].Get())
        {
            if(Ring->IsVisible()!=Arcs)Ring->SetVisibility(Arcs);
            if(!Arcs)continue;
            const double T=1.17*Clock;
            const double Shift=J?-T*1.33/4.:T/6.;
            Ring->SetRelativeRotation(FRotator(0,0,FMath::RadiansToDegrees(Shift)));
        }
    }
}
}