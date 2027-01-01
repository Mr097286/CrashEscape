#include "CRConceptBowl.h"
#include "Algo/Find.h"
#include "CRBowl.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace CRConceptBowl
{
namespace
{
    float Smooth(float T)
    {
        T=FMath::Clamp(T,0.f,1.f);
        return T*T*(3-2*T);
    }

    float Bank(float T)
    {
        constexpr float Ease=.13f, Scale=1.f/(1-Ease);
        if(T<Ease)return .5f*T*T/Ease*Scale;
        if(T>1-Ease)return 1-Bank(1-T);
        return (T-.5f*Ease)*Scale;
    }

    FVector Normal(const FVector& P)
    {
        const FVector X(4,0,0),Y(0,4,0);
        return FVector((HeightAt(P-X)-HeightAt(P+X))/8,(HeightAt(P-Y)-HeightAt(P+Y))/8,1).GetSafeNormal();
    }

    struct FSurfaceMesh
    {
        TArray<FVector> Positions, Normals;
        TArray<FVector2D> UV;
        TArray<FLinearColor> Colors;
        TArray<FProcMeshTangent> Tangents;
        TArray<int32> Indices;

        void Add(FVector P,const FVector& N,const FLinearColor& Color=FLinearColor::White)
        {
            Positions.Add(P);
            Normals.Add(N);
            UV.Add(FVector2D(P.X,P.Y)/1200);
            Colors.Add(Color);
            Tangents.Emplace(FVector(1,0,-N.X/FMath::Max(N.Z,.01)).GetSafeNormal(),false);
        }

        void Quad(FVector A,FVector B,FVector C,FVector D,const FVector* FaceNormal=nullptr)
        {
            const int32 Index=Positions.Num();
            for(const FVector& P:{A,B,C,D})Add(P,FaceNormal?*FaceNormal:Normal(P));
            Indices.Append({Index,Index+1,Index+2,Index,Index+2,Index+3});
        }

        void Save(UProceduralMeshComponent& Mesh,int32 Section,bool Collision)
        {
            Mesh.CreateMeshSection_LinearColor(Section,Positions,Indices,Normals,UV,Colors,Tangents,Collision,false);
        }
    };

    void Ribbon(FSurfaceMesh& Mesh,float Start,float End,float Inner,float Outer,int32 Steps)
    {
        for(int32 I=0;I<Steps;++I)
        {
            const float A=FMath::Lerp(Start,End,float(I)/Steps);
            const float B=FMath::Lerp(Start,End,float(I+1)/Steps);
            const FVector Offset(0,0,2.0);
            Mesh.Quad(Point(A,Inner)+Offset,Point(B,Inner)+Offset,Point(B,Outer)+Offset,Point(A,Outer)+Offset);
        }
    }

    void TyrePair(FSurfaceMesh& Mesh,FVector2D Center,FVector2D Axes,float A,float Length,float Opacity,float HalfTread)
    {
        const int32 Steps=FMath::CeilToInt(Length*FMath::Max(Axes.X,Axes.Y)/85);
        for(float Offset:{-64.f,64.f})
        {
            auto Add=[&](float T,float Side)
            {
                const float Angle=A+Length*T;
                const FVector2D Out(FMath::Cos(Angle),FMath::Sin(Angle));
                const float Drift=32*FMath::Sin(Angle*3.0+Center.X*.001);
                const float W=HalfTread*(.85f+.15f*FMath::Sin(Angle*5));
                const FVector2D Q=Center+Out*(Axes+FVector2D(Offset+Drift+Side*W));
                const float Fade=Smooth(T/.14f)*Smooth((1-T)/.18f);
                const float Wear=.66f+.28f*FMath::Sin(Angle*23+Offset);
                FVector P(Q.X,Q.Y,0);
                P.Z=HeightAt(P)+1.7;
                Mesh.Add(P,Normal(P),FLinearColor(1,1,1,Opacity*Fade*Wear));
                Mesh.UV.Last()=FVector2D((1+Side)*.5f,Angle*17.0);
            };
            for(int32 I=0;I<=Steps;++I)
            {
                const int32 V=Mesh.Positions.Num();
                const float T=float(I)/Steps;
                Add(T,-1);
                Add(T,1);
                if(I)Mesh.Indices.Append({V-2,V,V+1,V-2,V+1,V-1});
            }
        }
    }

    FLinearColor DirtTint(const FVector& P)
    {
        // Large-scale differences in worn, compacted dirt make the shallow grades readable.
        const float R=Radius(P);
        const float Inner=1-Smooth((R-.11f)/.30f);
        const float Slope=1-Smooth(FMath::Abs(R-.43f)/.22f);
        const float LowPatch=.070f*FMath::Sin(P.X*.0011f+P.Y*.0019f)*FMath::Sin(P.Y*.0017f);
        const float Wear=1-.27f*Inner-.13f*Slope+LowPatch*(1-Smooth((R-.56f)/.13f));
        return FLinearColor(Wear,Wear,Wear,1);
    }

    void Tint(ACRBowl& Bowl,int32 Section,const TCHAR* Path,FLinearColor Color)
    {
        auto* Material=LoadObject<UMaterialInterface>(nullptr,Path);
        if(!Material&&Section==0)
            Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Environment/Selected/M_TrackDirt.M_TrackDirt"));
        if(!Material)return;
        auto* Instance=UMaterialInstanceDynamic::Create(Material,&Bowl);
        Instance->SetVectorParameterValue(TEXT("Color"),Color);
        Bowl.Surface->SetMaterial(Section,Instance);
    }
}

bool IsActive(const UWorld* World)
{
    return World&&World->GetMapName().EndsWith(TEXT("CrashBowlConcept"));
}

float Radius(const FVector& P)
{
    return float(FVector2D(P.X/HalfLength,P.Y/HalfWidth).Size());
}

float Angle(const FVector& P)
{
    return FMath::Atan2(float(P.Y/HalfWidth),float(P.X/HalfLength));
}

float HeightAt(const FVector& P)
{
    const float R=Radius(P);
    if(R>1)
    {
        const float Hills=440.f*(1+FMath::Sin(P.X*.00029+P.Y*.00020))
            +320.f*(1+FMath::Cos(P.Y*.00043-P.X*.00013));
        return RimHeight*(1-Smooth((R-1)/.15f))+Hills*Smooth((R-1.29f)/1.13f);
    }
    if(R>=DirtEdge)return RimHeight*Bank((R-DirtEdge)/(1-DirtEdge));
    const float Basin=-103*(1-Smooth((R-.15f)/.49f));
    const float Inner=-30*(1-Smooth(R/.27f));
    const float Relief=(5*FMath::Sin(float(P.X)*.0031f+float(P.Y)*.0009f)
        +4*FMath::Sin(float(P.Y)*.0037f-float(P.X)*.0013f))*(1-Smooth(R/.49f));
    return Basin+Inner+Relief;
}

FVector Point(float A,float R)
{
    FVector P(HalfLength*R*FMath::Cos(A),HalfWidth*R*FMath::Sin(A),0);
    P.Z=HeightAt(P);
    return P;
}

void ApplyMaterials(ACRBowl& Bowl)
{
    const TCHAR* Solid=TEXT("/Game/Prototype/M_Prototype.M_Prototype");
    Tint(Bowl,0,TEXT("/Game/Environment/ConceptBowl/M_ConceptBowlDirt.M_ConceptBowlDirt"),FLinearColor(.50f,.255f,.096f));
    Tint(Bowl,2,TEXT("/Game/Environment/Selected/M_TrackAsphalt.M_TrackAsphalt"),FLinearColor(.072f,.070f,.079f));
    Tint(Bowl,6,TEXT("/Game/Environment/Selected/M_TrackGrass.M_TrackGrass"),FLinearColor(.20f,.205f,.057f));
    Tint(Bowl,7,Solid,FLinearColor(.73f,.67f,.54f));
    Tint(Bowl,8,Solid,FLinearColor(.040f,.027f,.018f));
    Bowl.Surface->SetMaterial(9,LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Environment/ConceptBowl/M_ConceptTyreWear.M_ConceptTyreWear")));
}

void Build(ACRBowl& Bowl)
{
    constexpr int32 Segments=192;
    auto RingSection=[&](int32 Section,float Min,float Max,int32 Rings)
    {
        FSurfaceMesh Mesh;
        if(Min==0)Mesh.Add(Point(0,0),Normal(FVector::ZeroVector),DirtTint(FVector::ZeroVector));
        const int32 First=Min==0?1:0;
        for(int32 Ring=First;Ring<=Rings;++Ring)
        {
            const float R=FMath::Lerp(Min,Max,float(Ring)/Rings);
            for(int32 I=0;I<Segments;++I)
            {
                const FVector P=Point(2*PI*I/Segments,R);
                Mesh.Add(P,Normal(P),Section==0?DirtTint(P):FLinearColor::White);
            }
        }
        if(First)
            for(int32 I=0;I<Segments;++I)Mesh.Indices.Append({0,1+(I+1)%Segments,1+I});
        for(int32 Ring=First;Ring<Rings;++Ring)
            for(int32 I=0;I<Segments;++I)
            {
                const int32 Base=First+(Ring-First)*Segments,A=Base+I,B=Base+(I+1)%Segments;
                Mesh.Indices.Append({A,B,B+Segments,A,B+Segments,A+Segments});
            }
        Mesh.Save(*Bowl.Surface,Section,true);
    };
    RingSection(0,0,DirtEdge,64);
    RingSection(2,DirtEdge,1,28);
    RingSection(6,1,4.5f,44);

    FSurfaceMesh Lines;
    Ribbon(Lines,0,2*PI,.793f,.795f,Segments);
    Ribbon(Lines,0,2*PI,.987f,.990f,Segments);
    for(int32 I=0;I<82;++I)Ribbon(Lines,2*PI*I/82,2*PI*(I+.53f)/82,.886f,.888f,3);
    for(int32 I=0;I<15;++I)
    {
        const FVector P=Point(2*PI*I/15-PI*.5f,StartRing);
        const FVector Forward=-P.GetSafeNormal2D(),Right(-Forward.Y,Forward.X,0);
        for(const float Side:{-1.f,1.f})
        {
            const FVector A=P+Right*Side*146+FVector(0,0,2);
            Lines.Quad(A-Forward*218-Right*6,A-Forward*218+Right*6,A+Forward*218+Right*6,A+Forward*218-Right*6);
        }
    }
    Lines.Save(*Bowl.Surface,7,false);

    FSurfaceMesh Tyres;
    // Leave the painted starts clear. Short arcs overlap like several runs across the bowl.
    TyrePair(Tyres,{260,110},{1820,1170},.22f,3.5f,.16f,27);
    TyrePair(Tyres,{-910,-280},{1640,1460},2.2f,2.85f,.15f,29);
    TyrePair(Tyres,{790,-530},{2340,1510},-1.8f,2.7f,.16f,34);
    TyrePair(Tyres,{-280,-60},{3520,2350},1.4f,2.65f,.21f,34);
    TyrePair(Tyres,{-110,200},{4040,2940},-.91f,2.1f,.18f,28);
    TyrePair(Tyres,{180,-95},{4640,3300},2.8f,2.2f,.16f,24);
    TyrePair(Tyres,{-280,10},{7200,5150},-2.1f,1.82f,.35f,23);
    TyrePair(Tyres,{180,80},{7600,5400},.4f,2.6f,.27f,25);
    TyrePair(Tyres,{-130,-80},{7330,5230},2.0f,2.8f,.21f,25);
    Tyres.Save(*Bowl.Surface,9,false);
    TArray<UTextRenderComponent*> Signs;
    Bowl.GetComponents(Signs);
    for(auto* Sign:Signs)Sign->SetVisibility(false,true);
    ApplyMaterials(Bowl);
}

void RebuildWallPaint(ACRBowl& Bowl)
{
    FSurfaceMesh Paint;
    constexpr int32 Segments=192, BrandCentre=71;
    const auto IsIntact=[&Bowl](int32 S)
    {
        const int32 Group=S/4;
        if(!Bowl.BarrierDamage.IsValidIndex(Group)||Bowl.BarrierDamage[Group]==0)return true;
        const int32 Damage=Bowl.BarrierDamage[Group];
        const int32 Slot=Bowl.BarrierHitSlots.IsValidIndex(Group)?Bowl.BarrierHitSlots[Group]:1;
        const int32 Adjacent=Slot==3?2:Slot+1;
        return Damage<3&&S%4!=Slot&&(Damage<2||S%4!=Adjacent);
    };
    struct FPanel
    {
        FVector A,B,Inward;
        FVector Mark(float T,float Height) const
        {
            return FMath::Lerp(A,B,T)+Inward*(WallHalfDepth+2.f)+FVector(0,0,Height);
        }
    };
    const auto Panel=[](int32 S)
    {
        const FVector A=Point(2*PI*S/Segments,1),B=Point(2*PI*(S+1)/Segments,1);
        return FPanel{A,B,FVector::CrossProduct(FVector::UpVector,(B-A).GetSafeNormal2D())};
    };
    for(int32 S=0;S<Segments;++S)
    {
        if(S%24<10||S%24>12||FMath::Abs(S-BrandCentre)<=4||!IsIntact(S))continue;
        const FPanel Face=Panel(S);
        constexpr float Centre=WallHeight*.53f, HalfSpan=WallHeight*.31f;
        Paint.Quad(Face.Mark(.42f,Centre),Face.Mark(.78f,Centre+HalfSpan),
            Face.Mark(.58f,Centre+HalfSpan),Face.Mark(.22f,Centre),&Face.Inward);
        Paint.Quad(Face.Mark(.58f,Centre-HalfSpan),Face.Mark(.78f,Centre-HalfSpan),
            Face.Mark(.42f,Centre),Face.Mark(.22f,Centre),&Face.Inward);
    }

    // Paint the lettering on the individual planar panels so damaged groups
    // lose their own marks without leaving text floating in the opening.
    struct FGlyph { TCHAR Letter; uint8 Rows[7]; };
    constexpr FGlyph Glyphs[]={
        {TEXT('A'),{14,17,17,31,17,17,17}}, {TEXT('C'),{15,16,16,16,16,16,15}},
        {TEXT('E'),{31,16,16,30,16,16,31}}, {TEXT('H'),{17,17,17,31,17,17,17}},
        {TEXT('P'),{30,17,17,30,16,16,16}}, {TEXT('R'),{30,17,17,30,20,18,17}},
        {TEXT('S'),{15,16,16,14,1,1,30}},
    };
    const auto PaintLine=[&](const TCHAR* Word,int32 Count,float Baseline)
    {
        const float First=BrandCentre-(Count*6-1)*.105f;
        for(int32 Letter=0;Letter<Count;++Letter)
        {
            const FGlyph* Glyph=Algo::FindBy(Glyphs,Word[Letter],&FGlyph::Letter);
            if(!Glyph)continue;
            for(int32 Row=0;Row<7;++Row)
                for(int32 Column=0;Column<5;++Column)
                {
                    if((Glyph->Rows[Row]&(16>>Column))==0)continue;
                    const float Low=Baseline+(6-Row)*13.f,High=Low+13.f;
                    const float X0=First+(Letter*6+Column)*.21f+(6-Row)*.045f,X1=X0+.21f;
                    for(int32 S=FMath::FloorToInt(X0);S<=FMath::FloorToInt(X1);++S)
                    {
                        if(!IsIntact(S))continue;
                        const float Left=FMath::Max(0.f,X0-S),Right=FMath::Min(1.f,X1-S);
                        if(Right<=Left)continue;
                        const FPanel Face=Panel(S);
                        Paint.Quad(Face.Mark(Left,Low),Face.Mark(Right,Low),
                            Face.Mark(Right,High),Face.Mark(Left,High),&Face.Inward);
                    }
                }
        }
    };
    PaintLine(TEXT("CRASH"),5,142.f);
    PaintLine(TEXT("ESCAPE"),6,45.f);
    Paint.Save(*Bowl.Surface,8,false);
}
}
