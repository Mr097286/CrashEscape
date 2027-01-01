#pragma once

#include "CRConceptMenuArt.h"
#include "CRConceptMainMenu.h"
#include "CRCharacters.h"
#include "CRCharacterPortraitArt.h"
#include "CRCharacterArtGeometry.h"
#include "CRCharacterThemes.h"
#include "CRIskraSelectionContours.h"
#include "Engine/Texture2D.h"
#include "Layout/Clipping.h"
#include "Rendering/SlateResourceHandle.h"
#include "Textures/SlateShaderResource.h"
#include "Widgets/Layout/SBorder.h"

namespace CRCharacterMenuStyle
{
// The card art is stored with its original matte. Draw just the colored frame and portrait.
inline const FVector2f CardSourceSize(709.f,528.f);
inline const FVector2f CardMin(85.f,65.f);
inline const FVector2f CardSize(582.f,439.f);
inline const FVector2f CardOutline[]={{250,66},{662,66},{589,300},{555,444},{511,503},{86,503}};
inline constexpr int32 PunkPortraitIndex=5;
inline constexpr int32 StormPortraitIndex=9;
inline constexpr int32 IskraPortraitIndex=11;
inline constexpr int32 NoxPortraitIndex=12;
inline const FVector2f ArcadePoseSourceSize(1024.f,1536.f);

inline const CRCharacterThemes::FTheme& RosterCardTheme(int32 Portrait)
{
    static const CRCharacterThemes::FTheme Iskra{
        FLinearColor::FromSRGBColor(FColor(21,28,43)),FLinearColor::FromSRGBColor(FColor(57,73,103)),
        FLinearColor::FromSRGBColor(FColor(245,230,210)),FLinearColor::FromSRGBColor(FColor(250,92,62)),
        CRCharacterThemes::EMark::Speed};
    return Portrait==IskraPortraitIndex?Iskra:CRCharacterThemes::Get(Portrait);
}

inline bool IsRosterSelection(int32 Selection)
{
    return Selection==0||(Selection>=CRCharacters::ModelSelection(1)&&Selection<CRCharacters::Count);
}

inline constexpr int32 RosterPortraitIndex(int32 Selection)
{
    return Selection==0?0:Selection-CRCharacters::ModelSelection(1)+1;
}

inline constexpr int32 LynxPortraitIndex=RosterPortraitIndex(CRCharacters::LynxSelection);
inline constexpr int32 FaraPortraitIndex=RosterPortraitIndex(CRCharacters::FaraSelection);
inline constexpr int32 VegaPortraitIndex=RosterPortraitIndex(CRCharacters::VegaSelection);

inline constexpr int32 RoundedCornerSteps=7;

inline TArray<FVector2f> RoundCorners(TConstArrayView<FVector2f> Corners,float Radius)
{
    constexpr int32 Steps=RoundedCornerSteps;
    TArray<FVector2f> Outline;
    Outline.Reserve(Corners.Num()*(Steps+1));
    for(int32 Index=0;Index<Corners.Num();++Index)
    {
        const FVector2f Corner=Corners[Index];
        const FVector2f Before=Corners[(Index+Corners.Num()-1)%Corners.Num()]-Corner;
        const FVector2f After=Corners[(Index+1)%Corners.Num()]-Corner;
        const auto A=Corner+Before.GetSafeNormal()*FMath::Min(Radius,Before.Size()*.43f);
        const auto B=Corner+After.GetSafeNormal()*FMath::Min(Radius,After.Size()*.43f);
        for(int32 Step=0;Step<=Steps;++Step)
        {
            const float T=float(Step)/Steps;
            Outline.Add(FMath::Lerp(FMath::Lerp(A,Corner,T),FMath::Lerp(Corner,B,T),T));
        }
    }
    return Outline;
}

inline TArray<FVector2f> RosterCorners(FVector2f Size,bool bMirage)
{
    if(bMirage)
    {
        TArray<FVector2f> Outline;
        for(const FVector2f& Point:CardOutline)Outline.Add((Point-CardMin)/CardSize*Size);
        return Outline;
    }
    return {Size*FVector2f(.28f,.01f),Size*FVector2f(.99f,.01f),
        Size*FVector2f(.72f,.99f),Size*FVector2f(.01f,.99f)};
}

inline TArray<FVector2f> RosterOutline(FVector2f Size,bool bMirage)
{
    return RoundCorners(RosterCorners(Size,bMirage),Size.Y*.080f);
}

class SMiragePortrait : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SMiragePortrait) : _Selected(false), _Rounded(false) {}
        SLATE_ATTRIBUTE(bool, Selected)
        SLATE_ARGUMENT(bool, Rounded)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Selected=Args._Selected;
        bRounded=Args._Rounded;
        SetCanTick(false);
    }
    bool IsSelected() const {return Selected.Get();}
    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,
        FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle&,bool) const override
    {
        static const CRConceptMenuArt::FBackground Portrait(TEXT("/Game/UI/CharacterPortraits/T_MirageCardOriginal.T_MirageCardOriginal"));
        if(!Portrait.Texture.IsValid())return Layer;
        const auto Resource=FSlateApplication::Get().GetRenderer()->GetResourceHandle(Portrait.Brush);
        const auto* Proxy=Resource.GetResourceProxy();
        if(!Proxy)return Layer;

        const FVector2f Size(Geometry.GetLocalSize());
        if(Size.X<=0.f||Size.Y<=0.f)return Layer;
        auto Outline=bRounded?RosterOutline(Size,true):RosterCorners(Size,true);
        TArray<FSlateVertex> Vertices;
        TArray<SlateIndex> Indices;
        Vertices.Reserve(Outline.Num());
        for(const FVector2f& Position:Outline)
        {
            const FVector2f Point=CardMin+Position/Size*CardSize;
            const FVector2f UV=FVector2f(Proxy->StartUV)+Point/CardSourceSize*FVector2f(Proxy->SizeUV);
            Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),Position,UV,FColor::White));
            const SlateIndex Last=Vertices.Num()-1;
            if(Last>=2)Indices.Append({0,Last-1,Last});
        }
        FSlateDrawElement::MakeCustomVerts(Elements,Layer,Resource,Vertices,Indices,nullptr,0,0);
        if(!IsSelected())return Layer;

        const FVector2f Start=Outline[0];
        Outline.Add(Start);

        const FLinearColor Frame=CRCharacterThemes::Get(RosterPortraitIndex(CRCharacters::MirageSelection)).Frame;
        const FLinearColor Glow=Frame.CopyWithNewOpacity(.24f);
        const FPaintGeometry PaintGeometry=Geometry.ToPaintGeometry();
        FSlateDrawElement::MakeLines(Elements,Layer+1,PaintGeometry,Outline,ESlateDrawEffect::None,Glow,true,9.f);
        FSlateDrawElement::MakeLines(Elements,Layer+2,PaintGeometry,Outline,ESlateDrawEffect::None,Frame,true,3.0f);
        return Layer+2;
    }

private:
    TAttribute<bool> Selected;
    bool bRounded=false;
};

inline const CRConceptMenuArt::FBackground& IllustratedArt()
{
    static const CRConceptMenuArt::FBackground Art(
        TEXT("/Game/UI/CharacterPortraits/T_MirageIllustratedPanel.T_MirageIllustratedPanel"));
    return Art;
}

struct FArtPoint
{
    FVector2f Source;
    FVector2f Position;
    float Opacity=1.f;
};

inline bool PaintArt(const FGeometry& Geometry,FSlateWindowElementList& Elements,int32 Layer,
    const FSlateBrush& Brush,FVector2f Extent,TConstArrayView<FArtPoint> Points,
    TConstArrayView<SlateIndex> Indices,float Opacity=1.f)
{
    if(!Brush.GetResourceObject())return false;
    const auto Resource=FSlateApplication::Get().GetRenderer()->GetResourceHandle(Brush);
    const auto* Proxy=Resource.GetResourceProxy();
    if(!Proxy)return false;

    TArray<FSlateVertex> Vertices;
    Vertices.Reserve(Points.Num());
    for(const FArtPoint& Point:Points)
    {
        const FVector2f UV=FVector2f(Proxy->StartUV)+Point.Source/Extent*FVector2f(Proxy->SizeUV);
        const FColor Tint=FLinearColor(1.f,1.f,1.f,Opacity*Point.Opacity).ToFColor(false);
        Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(
            Geometry.GetAccumulatedRenderTransform(),Point.Position,UV,Tint));
    }
    FSlateDrawElement::MakeCustomVerts(Elements,Layer,Resource,Vertices,TArray<SlateIndex>(Indices),nullptr,0,0);
    return true;
}

inline const CRConceptMenuArt::FBackground& IskraArtwork()
{
    static const CRConceptMenuArt::FBackground Art(
        TEXT("/Game/UI/CharacterPortraits/T_IskraOriginal.T_IskraOriginal"));
    return Art;
}

struct FArcadeRosterPose
{
    CRConceptMenuArt::FBackground Art;
    FVector2f CardCropMin, CardCropMax, CardSourceAnchor, CardAnchor;
    float CardFit;
    FVector2f BodyOrigin, BodySize;
    CRIskraSelectionContours::FContact Feet[2];
};

inline const FArcadeRosterPose* ArcadeRosterPose(int32 Portrait)
{
    if(Portrait==NoxPortraitIndex)
    {
        static const FArcadeRosterPose Pose{
            CRConceptMenuArt::FBackground(TEXT("/Game/UI/CharacterPortraits/T_NoxIllustratedArcade.T_NoxIllustratedArcade")),
            {224.f,0.f},{751.f,410.f},{475.f,15.f},{.47f,.045f},.56f/206.f,
            {227.f,10.f},{578.f,1526.f},{{{302.f,1532.f},127.f},{{678.f,1522.f},121.f}}};
        return Pose.Art.Texture.IsValid()?&Pose:nullptr;
    }
    if(Portrait==PunkPortraitIndex)
    {
        static const FArcadeRosterPose Pose{
            CRConceptMenuArt::FBackground(TEXT("/Game/UI/CharacterPortraits/T_PunkIllustratedPoseTongue.T_PunkIllustratedPoseTongue")),
            {195.f,0.f},{741.f,463.f},{527.f,9.f},{.6033f,.045f},.002150f,
            {202.f,3.f},{630.f,1526.f},{{{286.5f,1521.f},128.f},{{714.f,1520.f},185.f}}};
        return Pose.Art.Texture.IsValid()?&Pose:nullptr;
    }
    if(Portrait==StormPortraitIndex)
    {
        static const FArcadeRosterPose Pose{
            CRConceptMenuArt::FBackground(TEXT("/Game/UI/CharacterPortraits/T_StormIllustratedPoseFolded.T_StormIllustratedPoseFolded")),
            {240.f,0.f},{760.f,350.f},{491.f,15.f},{.486f,.045f},.003120f,
            {245.f,9.f},{557.f,1527.f},{{{313.5f,1528.f},120.f},{{717.f,1511.f},129.f}}};
        return Pose.Art.Texture.IsValid()?&Pose:nullptr;
    }
    if(Portrait==LynxPortraitIndex)
    {
        static const FArcadeRosterPose Pose{
            CRConceptMenuArt::FBackground(TEXT("/Game/UI/CharacterPortraits/T_LynxIllustratedPose.T_LynxIllustratedPose")),
            {325.f,4.f},{745.f,376.f},{506.5f,16.f},{.462f,.045f},.00271f,
            {226.f,10.f},{580.f,1513.f},{{{356.f,1519.f},121.f},{{727.f,1515.f},123.f}}};
        return Pose.Art.Texture.IsValid()?&Pose:nullptr;
    }
    if(Portrait==FaraPortraitIndex)
    {
        static const FArcadeRosterPose Pose{
            CRConceptMenuArt::FBackground(TEXT("/Game/UI/CharacterPortraits/T_FaraIllustratedPose.T_FaraIllustratedPose")),
            {281.f,2.f},{759.f,432.f},{473.f,17.f},{.515f,.042f},.00236f,
            {272.f,8.f},{514.f,1516.f},{{{422.5f,1504.f},92.f},{{565.5f,1521.f},112.f}}};
        return Pose.Art.Texture.IsValid()?&Pose:nullptr;
    }
    if(Portrait==VegaPortraitIndex)
    {
        static const FArcadeRosterPose Pose{
            CRConceptMenuArt::FBackground(TEXT("/Game/UI/CharacterPortraits/T_VegaIllustratedPose.T_VegaIllustratedPose")),
            {254.f,12.f},{660.f,416.f},{466.f,16.f},{.484f,.045f},.00244f,
            {228.f,13.f},{536.f,1510.f},{{{357.f,1517.f},118.f},{{648.f,1508.f},199.f}}};
        return Pose.Art.Texture.IsValid()?&Pose:nullptr;
    }
    return nullptr;
}

template<typename FProject>
inline bool PaintArcadePose(const FGeometry& Geometry,FSlateWindowElementList& Elements,int32 Layer,
    const FSlateBrush& Brush,FVector2f Min,FVector2f Max,FProject Project,float Opacity=1.f)
{
    const FVector2f TopRight(Max.X,Min.Y),BottomLeft(Min.X,Max.Y);
    const FArtPoint Points[]={{Min,Project(Min)},{TopRight,Project(TopRight)},
        {Max,Project(Max)},{BottomLeft,Project(BottomLeft)}};
    const SlateIndex Indices[]={0,1,2,0,2,3};
    return PaintArt(Geometry,Elements,Layer,Brush,ArcadePoseSourceSize,Points,Indices,Opacity);
}

template<typename FProject>
inline bool PaintIskraFigure(const FGeometry& Geometry,FSlateWindowElementList& Elements,int32 Layer,
    const CRIskraSelectionContours::FFigure& Figure,FProject Project,float Opacity=1.f)
{
    using namespace CRIskraSelectionContours;
    const auto& Art=IskraArtwork();
    if(!Art.Texture.IsValid())return false;

    TArray<FArtPoint> Points;
    Points.Reserve(Figure.Vertices.Num());
    for(const FVector2f Source:Figure.Vertices)Points.Add({Source,Project(Source)});
    TArray<SlateIndex> Triangles;
    Triangles.Reserve(Figure.Triangles.Num());
    for(const uint16 Index:Figure.Triangles)Triangles.Add(SlateIndex(Index));
    return PaintArt(Geometry,Elements,Layer,Art.Brush,SourceSize,Points,Triangles,Opacity);
}

template<typename FProject>
inline void PaintFigure(const FGeometry& Geometry,FSlateWindowElementList& Elements,int32 Layer,
    int32 Portrait,FProject Project,float Opacity=1.f)
{
    const auto& Region=CRCharacterIllustrationContours::Regions[Portrait];
    const auto& Figure=CRCharacterArtGeometry::Get(Portrait);
    TArray<FArtPoint> Points;
    Points.Reserve(Figure.Vertices.Num());
    for(const auto& Vertex:Figure.Vertices)
        Points.Add({Vertex.Source,Project(Vertex.Position),Vertex.Alpha});
    TArray<SlateIndex> Triangles;
    Triangles.Reserve(Figure.Triangles.Num());
    for(uint16 Index:Figure.Triangles)
        Triangles.Add(static_cast<SlateIndex>(Index));
    PaintArt(Geometry,Elements,Layer,CRCharacterPortraitArt::Sheet(Region.Sheet),
        FVector2f(CRCharacterPortraitArt::SheetSizes[Region.Sheet]),Points,Triangles,Opacity);
}

inline const FSlateResourceHandle& WhiteResource()
{
    static const FSlateResourceHandle Resource=FSlateApplication::Get().GetRenderer()->GetResourceHandle(
        *FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")));
    return Resource;
}

inline FSlateVertex ColorVertex(const FGeometry& Geometry,FVector2f Position,FLinearColor Color)
{
    return FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
        Position,FVector2f(.5f,.5f),Color.ToFColor(true));
}

inline void PaintSoftLight(const FGeometry& Geometry,FSlateWindowElementList& Elements,int32 Layer,
    FVector2f Center,FVector2f Radii,FLinearColor Color)
{
    constexpr int32 Segments=24;
    constexpr float RingRadius[]={0.f,.33f,.67f,1.f};
    constexpr float RingAlpha[]={1.f,.72f,.23f,0.f};
    TArray<FSlateVertex> Vertices;
    TArray<SlateIndex> Triangles;
    Vertices.Reserve(UE_ARRAY_COUNT(RingRadius)*Segments);
    Triangles.Reserve((UE_ARRAY_COUNT(RingRadius)-1)*Segments*6);
    for(int32 Ring=0;Ring<UE_ARRAY_COUNT(RingRadius);++Ring)
    {
        FLinearColor Tint=Color;
        Tint.A*=RingAlpha[Ring];
        for(int32 Step=0;Step<Segments;++Step)
        {
            const float Angle=2.f*PI*Step/Segments;
            const FVector2f Direction(FMath::Cos(Angle),FMath::Sin(Angle));
            Vertices.Add(ColorVertex(Geometry,Center+Direction*Radii*RingRadius[Ring],Tint));
            if(Ring==0)continue;
            const SlateIndex Inner=(Ring-1)*Segments+Step,Outer=Ring*Segments+Step;
            const SlateIndex NextInner=(Ring-1)*Segments+(Step+1)%Segments,NextOuter=Ring*Segments+(Step+1)%Segments;
            Triangles.Append({Inner,Outer,NextOuter,Inner,NextOuter,NextInner});
        }
    }
    FSlateDrawElement::MakeCustomVerts(Elements,Layer,WhiteResource(),Vertices,Triangles,nullptr,0,0);
}

inline void PaintShadowPolygon(const FGeometry& Geometry,FSlateWindowElementList& Elements,int32 Layer,
    TConstArrayView<FVector2f> Outline,FVector2f Scale,FVector2f Feather,float Opacity)
{
    FVector2f Center(0.f,0.f);
    for(const FVector2f Point:Outline)Center+=Point;
    Center/=float(Outline.Num());

    FVector2f Radius(1.f,1.f);
    for(const FVector2f Point:Outline)
    {
        const FVector2f Distance=Point-Center;
        Radius.X=FMath::Max(Radius.X,FMath::Abs(Distance.X));
        Radius.Y=FMath::Max(Radius.Y,FMath::Abs(Distance.Y));
    }
    const FVector2f Falloff=FVector2f(1.f,1.f)+Feather/Radius;
    const FLinearColor Tint(.009f,.006f,.010f,Opacity);
    const FLinearColor InnerTint=Tint.CopyWithNewOpacity(Opacity*.82f);
    const FLinearColor OuterTint=Tint.CopyWithNewOpacity(0.f);
    TArray<FSlateVertex> Vertices;
    TArray<SlateIndex> Indices;
    Vertices.Reserve(1+Outline.Num()*2);
    Indices.Reserve(Outline.Num()*9);
    Vertices.Add(ColorVertex(Geometry,Center*Scale,Tint));
    for(int32 Index=0;Index<Outline.Num();++Index)
    {
        const FVector2f Point=Outline[Index];
        Vertices.Add(ColorVertex(Geometry,Point*Scale,InnerTint));
        Vertices.Add(ColorVertex(Geometry,(Center+(Point-Center)*Falloff)*Scale,OuterTint));
        const SlateIndex Inner=SlateIndex(1+Index*2);
        const SlateIndex Next=SlateIndex(1+((Index+1)%Outline.Num())*2);
        Indices.Append({0,Inner,Next,Inner,SlateIndex(Inner+1),SlateIndex(Next+1),Inner,SlateIndex(Next+1),Next});
    }
    FSlateDrawElement::MakeCustomVerts(Elements,Layer,WhiteResource(),Vertices,Indices,nullptr,0,0);
}

inline void PaintFloorShadow(const FGeometry& Geometry,FSlateWindowElementList& Elements,int32 Layer,
    FVector2f Scale,FVector2f LeftSole,FVector2f RightSole,float LeftWidth,float RightWidth,float Opacity)
{
    const FVector2f Along=(RightSole-LeftSole).GetSafeNormal();
    const FVector2f Across(-Along.Y,Along.X);
    const auto CastPoint=[&](float X,float Y){return LeftSole+Along*X+Across*Y;};
    const float Left=-LeftWidth*.5f;
    const float Right=(RightSole-LeftSole).Size()+RightWidth*.5f;
    // Keep the broad cast on the floor and extend it away from the light above and to the left.
    const FVector2f Cast[]={CastPoint(Left-29.f,2.f),CastPoint(Left+33.f,-23.f),
        CastPoint(Right+36.f,-25.f),CastPoint(Right+71.f,-15.f),CastPoint(Right+39.f,1.f),
        CastPoint(Right+8.f,10.f),CastPoint(Left+14.f,10.f)};
    PaintShadowPolygon(Geometry,Elements,Layer,Cast,Scale,FVector2f(13.f,7.f),Opacity*.59f);

    const auto PaintSole=[&](FVector2f Sole,float HalfWidth)
    {
        // The dense part begins behind the outsole so no bright gap can show beneath the heel.
        const FVector2f Footprint[]={Sole+FVector2f(-HalfWidth-3.f,0.f),Sole+FVector2f(-HalfWidth+3.f,-4.f),
            Sole+FVector2f(HalfWidth,-4.f),Sole+FVector2f(HalfWidth+7.f,-1.f),
            Sole+FVector2f(HalfWidth+5.f,4.f),Sole+FVector2f(-HalfWidth+1.f,5.f)};
        PaintShadowPolygon(Geometry,Elements,Layer,Footprint,Scale,FVector2f(5.f,3.5f),Opacity*.78f);
    };
    PaintSole(LeftSole,LeftWidth*.5f);
    PaintSole(RightSole,RightWidth*.5f);
}

inline void PaintThemeMotif(const FGeometry& Geometry,FSlateWindowElementList& Elements,int32 Layer,
    FVector2f Origin,FVector2f Extent,const CRCharacterThemes::FTheme& Theme,float Opacity)
{
    const auto P=[=](float X,float Y){return Origin+Extent*FVector2f(X,Y);};
    const auto Line=[&](std::initializer_list<FVector2f> Points,float Thickness,float Alpha)
    {
        FLinearColor Color=Theme.Accent;
        Color.A=Alpha*Opacity;
        FSlateDrawElement::MakeLines(Elements,Layer,Geometry.ToPaintGeometry(),TArray<FVector2f>(Points),
            ESlateDrawEffect::None,Color,true,Thickness);
    };
    using CRCharacterThemes::EMark;
    switch(Theme.Mark)
    {
    case EMark::Speed:
        Line({P(.05f,.72f),P(.81f,.10f)},2.4f,.18f);
        Line({P(.14f,.85f),P(.85f,.27f)},1.4f,.12f);
        Line({P(.37f,.85f),P(.82f,.49f)},1.f,.09f);
        break;
    case EMark::Checkers:
        for(int32 Row=0;Row<3;++Row)
            for(int32 Column=Row%2;Column<6;Column+=2)
            {
                const float X=.14f+Column*.135f-Row*.033f,Y=.13f+Row*.13f;
                const FLinearColor Tint(Theme.Accent.R,Theme.Accent.G,Theme.Accent.B,.12f*Opacity);
                CRConceptMainMenu::PaintPolygon(Geometry,Elements,Layer,
                    {P(X,Y),P(X+.135f,Y),P(X+.102f,Y+.13f),P(X-.033f,Y+.13f)},Tint,Tint);
            }
        break;
    case EMark::Pulse:
        Line({P(.04f,.66f),P(.34f,.66f),P(.45f,.37f),P(.54f,.79f),P(.69f,.52f),P(.95f,.52f)},2.1f,.23f);
        Line({P(.1f,.79f),P(.33f,.79f)},1.f,.11f);
        break;
    case EMark::Chevron:
        Line({P(.18f,.8f),P(.63f,.41f),P(.39f,.11f)},3.f,.20f);
        Line({P(.43f,.81f),P(.88f,.42f),P(.64f,.12f)},2.f,.13f);
        break;
    case EMark::Circuit:
        Line({P(.06f,.75f),P(.28f,.75f),P(.49f,.50f),P(.87f,.50f),P(.91f,.43f)},1.8f,.22f);
        Line({P(.13f,.90f),P(.47f,.90f),P(.63f,.69f),P(.95f,.69f)},1.3f,.16f);
        Line({P(.49f,.50f),P(.49f,.30f),P(.64f,.11f)},1.2f,.11f);
        break;
    case EMark::Ray:
        Line({P(.05f,.73f),P(.93f,.17f)},2.2f,.20f);
        Line({P(.15f,.81f),P(.95f,.48f)},1.5f,.12f);
        Line({P(.19f,.56f),P(.59f,.10f)},1.2f,.10f);
        break;
    }
}

#include "CRCharacterCardTrim.inl"

class SRosterHover : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SRosterHover) : _Selection(CRCharacters::MirageSelection), _Selected(false) {}
        SLATE_ARGUMENT(int32, Selection)
        SLATE_ATTRIBUTE(bool, Selected)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Selection=Args._Selection;
        Selected=Args._Selected;
        SetCanTick(false);
    }
    void SetHovered(bool bValue)
    {
        if(bHovered==bValue)return;
        bHovered=bValue;
        if(bHovered)HoverStarted=FPlatformTime::Seconds();
        RefreshAnimation();
    }
    void RefreshSelection()
    {
        if(Selected.Get())SelectionStarted=FPlatformTime::Seconds();
        RefreshAnimation();
    }
    bool IsHoverAnimating() const {return bHovered&&!Selected.Get()&&Timer.IsValid();}
    bool IsSelectionAnimating() const {return Selected.Get()&&Timer.IsValid();}
    FVector2D ComputeDesiredSize(float) const override {return FVector2D::ZeroVector;}
    int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,
        FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle&,bool) const override
    {
        const FVector2f Size(Geometry.GetLocalSize());
        if(Size.X<=0.f||Size.Y<=0.f)return Layer;
        const bool bMirage=Selection==CRCharacters::MirageSelection;
        const auto Corners=RosterCorners(Size,bMirage);
        const auto Outline=RoundCorners(Corners,Size.Y*.08f);
        const int32 Portrait=RosterPortraitIndex(Selection);
        const auto& Theme=RosterCardTheme(Portrait);
        const int32 Count=Outline.Num();
        TArray<float,TInlineAllocator<49>> DistanceAlong{0.f};
        TArray<FVector2f,TInlineAllocator<48>> Normals;
        for(int32 Edge=0;Edge<Count;++Edge)
        {
            const auto Delta=Outline[(Edge+1)%Count]-Outline[Edge];
            DistanceAlong.Add(DistanceAlong.Last()+Delta.Size());
            Normals.Add(FVector2f(Delta.Y,-Delta.X).GetSafeNormal());
        }
        const float Perimeter=DistanceAlong.Last();
        if(Perimeter<=0.f)return Layer;
        const auto Join=[&](int32 Vertex)
        {
            const auto& Normal=Normals[Vertex];
            const auto Bisector=(Normals[(Vertex+Count-1)%Count]+Normal).GetSafeNormal();
            return Bisector/FMath::Max(.64f,FVector2f::DotProduct(Bisector,Normal));
        };
        const bool bSelected=Selected.Get();
        const bool bShowSweep=bHovered&&!bSelected;
        const double Now=FPlatformTime::Seconds();
        const double HoverTime=bShowSweep?Now-HoverStarted:0.0;
        constexpr double LapSeconds=1.3;
        const FRosterSweep Sweep{Outline,DistanceAlong,float(FMath::Frac(HoverTime/LapSeconds)),
            FMath::SmoothStep(0.f,.07f,float(HoverTime))};

        TArray<FVector2f> Rim=Outline;
        Rim.Add(Outline[0]);
        const auto PaintGeometry=Geometry.ToPaintGeometry();
        if(bSelected)
            FSlateDrawElement::MakeLines(Elements,Layer,PaintGeometry,Rim,ESlateDrawEffect::None,
                Theme.Frame.CopyWithNewOpacity(.25f),true,8.f);
        FSlateDrawElement::MakeLines(Elements,Layer+1,PaintGeometry,Rim,ESlateDrawEffect::None,
            FMath::Lerp(Theme.Dark,FLinearColor::Black,.55f),true,6.5f);
        FSlateDrawElement::MakeLines(Elements,Layer+2,PaintGeometry,MoveTemp(Rim),ESlateDrawEffect::None,
            bSelected?CRConceptMainMenu::Gold:FMath::Lerp(Theme.Mid,Theme.Frame,.52f),
            true,bSelected?3.2f:1.7f);
        PaintCardTrim(FCardTrimPainter{Geometry,Elements,Layer+3,Corners,Theme,Sweep},Portrait);
        if(!bShowSweep&&!bSelected)return Layer+6;

        const FLinearColor Highlight=bSelected?CRConceptMainMenu::Gold:FMath::Lerp(Theme.Frame*1.22f,FLinearColor::White,.14f);
        struct FGlowBand {float Offset,Alpha,Tint;};
        static constexpr FGlowBand HoverBands[]={{-9.f,0.f,0.f},{-5.f,.31f,0.f},{-2.35f,.93f,.76f},
            {0.f,1.f,1.f},{2.35f,.93f,.76f},{5.f,.31f,0.f},{9.f,0.f,0.f}};
        static constexpr FGlowBand SelectionBands[]={{-3.f,0.f,0.f},{-1.f,.25f,.55f},{1.5f,.78f,1.f},
            {3.6f,.53f,.35f},{5.9f,.26f,.08f},{8.4f,.06f,0.f},{10.f,0.f,0.f}};
        const auto GlowBands=bSelected?MakeArrayView(SelectionBands):MakeArrayView(HoverBands);
        const float SelectionTime=bSelected?float(Now-SelectionStarted):0.f;
        const float SelectionFade=FMath::SmoothStep(0.f,.22f,SelectionTime);
        TArray<FSlateVertex> Vertices;
        TArray<SlateIndex> Triangles;
        const int32 Bands=GlowBands.Num();
        for(int32 Edge=0;Edge<Count;++Edge)
        {
            const int32 Next=(Edge+1)%Count;
            const float Length=DistanceAlong[Edge+1]-DistanceAlong[Edge];
            const int32 Steps=FMath::Max(1,FMath::CeilToInt(Length/4.f));
            const auto StartJoin=Join(Edge),EndJoin=Join(Next);
            for(int32 Step=0;Step<=Steps;++Step)
            {
                if(Edge>0&&Step==0)continue;
                const float T=float(Step)/Steps;
                const float Fraction=(DistanceAlong[Edge]+T*Length)/Perimeter;
                float Intensity,Bright,Spread=1.f;
                if(bSelected)
                {
                    const float Angle=2.f*PI*Fraction;
                    const float Drift=.5f+.5f*FMath::Sin(2.f*Angle-1.72f*SelectionTime+
                        .55f*FMath::Sin(Angle+1.08f*SelectionTime));
                    const float Swirl=.5f+.5f*FMath::Sin(5.f*Angle+1.32f*SelectionTime);
                    const float Mist=FMath::SmoothStep(.16f,.83f,.76f*Drift+.24f*Swirl);
                    Intensity=SelectionFade*FMath::Lerp(.18f,.90f,Mist);
                    Bright=FMath::Lerp(.18f,.83f,Mist);
                    Spread=FMath::Lerp(.66f,1.f,Mist);
                }
                else
                {
                    const float Offset=Sweep.Offset(Fraction);
                    Intensity=Sweep.Intensity(Offset);
                    Bright=1.f-FMath::SmoothStep(.016f,.070f,FMath::Abs(Offset));
                }
                const auto Center=FMath::Lerp(Outline[Edge],Outline[Next],T);
                // Miter just at a corner, letting the straight section keep a consistent width.
                const FVector2f Normal=Step==0?StartJoin:Step==Steps?EndJoin:Normals[Edge];
                const SlateIndex First=Vertices.Num();
                for(int32 Band=0;Band<Bands;++Band)
                {
                    const auto& Glow=GlowBands[Band];
                    auto Tint=FMath::Lerp(bSelected?CRConceptMainMenu::Gold:Theme.Frame,Highlight,Bright*Glow.Tint);
                    Tint.A=Intensity*Glow.Alpha;
                    Vertices.Add(ColorVertex(Geometry,Center+Glow.Offset*Spread*Normal,Tint));
                    if(First==0||Band==0)continue;
                    const SlateIndex A=First+Band-1,B=A+1;
                    Triangles.Append({A-Bands,B-Bands,A,B-Bands,B,A});
                }
            }
        }
        FSlateDrawElement::MakeCustomVerts(Elements,Layer+7,WhiteResource(),Vertices,Triangles,nullptr,0,0);
        return Layer+7;
    }

private:
    void RefreshAnimation()
    {
        const auto Active=Timer.Pin();
        if(bHovered||Selected.Get())
        {
            if(!Active)Timer=RegisterActiveTimer(0.f,FWidgetActiveTimerDelegate::CreateSP(this,&SRosterHover::Animate));
        }
        else if(Active)
        {
            UnRegisterActiveTimer(Active.ToSharedRef());
            Timer.Reset();
        }
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    EActiveTimerReturnType Animate(double,float)
    {
        Invalidate(EInvalidateWidgetReason::Paint);
        return EActiveTimerReturnType::Continue;
    }

    TWeakPtr<FActiveTimerHandle> Timer;
    double HoverStarted=0.0;
    double SelectionStarted=0.0;
    int32 Selection=CRCharacters::MirageSelection;
    TAttribute<bool> Selected;
    bool bHovered=false;
};

class SRosterPortrait : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SRosterPortrait) : _Selection(0), _Selected(false) {}
        SLATE_ARGUMENT(int32, Selection)
        SLATE_ATTRIBUTE(bool, Selected)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Selection=Args._Selection;
        Selected=Args._Selected;
        SetCanTick(false);
    }
    bool IsSelected() const {return Selected.Get();}
    FVector2D ComputeDesiredSize(float) const override {return FVector2D::ZeroVector;}
    int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,
        FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle&,bool) const override
    {
        const int32 Portrait=RosterPortraitIndex(Selection);
        const auto& Theme=RosterCardTheme(Portrait);
        const FVector2f Size(Geometry.GetLocalSize());
        const auto Corners=RosterCorners(Size,false);
        TArray<FVector2f> Border=RosterOutline(Size,false);
        const FVector2f TL=Corners[0],TR=Corners[1],BR=Corners[2],BL=Corners[3];
        TArray<FSlateVertex> Matte;
        TArray<SlateIndex> MatteTriangles;
        Matte.Add(ColorVertex(Geometry,Size*FVector2f(.52f,.35f),FMath::Lerp(Theme.Mid,Theme.Accent,.13f)));
        for(int32 Index=0;Index<Border.Num();++Index)
        {
            const auto Point=Border[Index];
            Matte.Add(ColorVertex(Geometry,Point,FMath::Lerp(Theme.Mid,Theme.Dark,Point.Y/FMath::Max(1.f,Size.Y))));
            MatteTriangles.Append({0,SlateIndex(Index+1),SlateIndex((Index+1)%Border.Num()+1)});
        }
        FSlateDrawElement::MakeCustomVerts(Elements,Layer,WhiteResource(),Matte,MatteTriangles,nullptr,0,0);
        Elements.PushClip(FSlateClippingZone(Geometry.LocalToAbsolute(FVector2D(TL)),Geometry.LocalToAbsolute(FVector2D(TR)),
            Geometry.LocalToAbsolute(FVector2D(BL)),Geometry.LocalToAbsolute(FVector2D(BR))));
        if(Portrait==IskraPortraitIndex)
        {
            // The background panels echo the diagonal color breaks in her racing suit.
            const auto P=[Size](float X,float Y){return Size*FVector2f(X,Y);};
            CRConceptMainMenu::PaintPolygon(Geometry,Elements,Layer+2,
                {P(.53f,.04f),P(.79f,.04f),P(.46f,.94f),P(.15f,.94f)},
                Theme.Accent.CopyWithNewOpacity(.14f),Theme.Mid.CopyWithNewOpacity(.31f));
            CRConceptMainMenu::PaintPolygon(Geometry,Elements,Layer+2,
                {P(.81f,.08f),P(.99f,.08f),P(.73f,.87f),P(.56f,.87f)},
                Theme.Frame.CopyWithNewOpacity(.33f),Theme.Frame.CopyWithNewOpacity(.06f));
            // Keep both shoulders inside the tapered opening as the portrait fills the card.
            const float Fit=Size.Y*.565f/119.f;
            const FVector2f Anchor=Size*FVector2f(.473f,.052f);
            if(PaintIskraFigure(Geometry,Elements,Layer+3,CRIskraSelectionContours::Portrait,[=](FVector2f Source)
                {return Anchor+(Source-FVector2f(222.f,110.f))*Fit;}))
            {
                Elements.PopClip();
                return Layer+3;
            }
        }
        else PaintThemeMotif(Geometry,Elements,Layer+2,Size*FVector2f(.10f,.09f),Size*FVector2f(.82f,.82f),Theme,1.f);

        if(const auto* Pose=ArcadeRosterPose(Portrait))
        {
            const float Fit=Size.Y*Pose->CardFit;
            const FVector2f Anchor=Size*Pose->CardAnchor;
            const auto Project=[Anchor,Fit,Pose](FVector2f Source){return Anchor+(Source-Pose->CardSourceAnchor)*Fit;};
            if(PaintArcadePose(Geometry,Elements,Layer+3,Pose->Art.Brush,Pose->CardCropMin,Pose->CardCropMax,Project))
            {
                Elements.PopClip();
                return Layer+3;
            }
        }

        if(Portrait>=0&&Portrait<UE_ARRAY_COUNT(CRCharacterPortraitArt::Regions)&&
            Portrait<UE_ARRAY_COUNT(CRCharacterIllustrationContours::Regions))
        {
            // Use a uniform scale so the card's lean does not deform the face.
            const auto& Region=CRCharacterPortraitArt::Regions[Portrait];
            const bool bNox=Portrait==NoxPortraitIndex;
            FVector2f SourceAnchor(Region.X+Region.Size*.5f+(bNox?7.f:0.f),Region.Y);
            FVector2f CardAnchor=bNox?FVector2f(.49f,.048f):FVector2f(.53f,.035f);
            float Fit=(bNox?.64f:.96f)/Region.Size;

            // These portraits use the full silhouettes from the original sheet.
            struct FBustCrop { int32 Portrait; FVector2f HeadTop; float Height; };
            static const FBustCrop BustCrops[]={
                {0,{166.f,138.f},191.f}, // Pilot
                {1,{541.f,148.f},207.f}, // Chef
                {2,{927.f,162.f},200.f}, // Driver
                {3,{1305.f,157.f},182.f}, // Mechanic
                {7,{1445.f,106.f},187.f}, // Tourist
                {8,{251.f,93.f},186.f}, // Welder
            };
            for(const auto& Crop:BustCrops)
            {
                if(Crop.Portrait!=Portrait)continue;
                SourceAnchor=Crop.HeadTop;
                CardAnchor.Y=.052f;
                Fit=.927f/Crop.Height;
                break;
            }
            const FVector2f PortraitAnchor=Size*CardAnchor;
            const float PortraitScale=Size.Y*Fit;
            PaintFigure(Geometry,Elements,Layer+3,Portrait,[=](FVector2f Source)
            {
                return PortraitAnchor+(Source-SourceAnchor)*PortraitScale;
            });
        }
        Elements.PopClip();
        return Layer+3;
    }

private:
    int32 Selection=0;
    TAttribute<bool> Selected;
};

class SNameplateLight : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SNameplateLight) : _Selection(INDEX_NONE) {}
        SLATE_ATTRIBUTE(int32, Selection)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Selection=Args._Selection;
        SetCanTick(false);
    }
    FVector2D ComputeDesiredSize(float) const override {return FVector2D::ZeroVector;}
    int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,
        FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle& Style,bool) const override
    {
        const int32 Current=Selection.Get();
        if(!IsRosterSelection(Current))return Layer;
        const auto& Theme=CRCharacterThemes::Get(RosterPortraitIndex(Current));
        const auto Size=FVector2f(Geometry.GetLocalSize());
        const float Alpha=Style.GetColorAndOpacityTint().A;
        const auto Corners=CRConceptMainMenu::PanelCorners(Size);
        const auto Tint=[Alpha](FLinearColor Color,float Opacity){return Color.CopyWithNewOpacity(Alpha*Opacity);};
        PaintSoftLight(Geometry,Elements,Layer,Size*FVector2f(.25f,.33f),Size*FVector2f(.63f,1.40f),Tint(Theme.Frame,.29f));
        CRConceptMainMenu::PaintPolygon(Geometry,Elements,Layer+1,Corners,
            Tint(FMath::Lerp(Theme.Dark,Theme.Mid,.31f),.97f),Tint(Theme.Dark,.98f),Tint(Theme.Frame,.58f),1.7f);
        Elements.PushClip(FSlateClippingZone(Geometry.LocalToAbsolute(FVector2D(Corners[0])),
            Geometry.LocalToAbsolute(FVector2D(Corners[1])),Geometry.LocalToAbsolute(FVector2D(Corners[3])),
            Geometry.LocalToAbsolute(FVector2D(Corners[2]))));
        PaintSoftLight(Geometry,Elements,Layer+3,Size*FVector2f(.22f,.01f),Size*FVector2f(.49f,.56f),Tint(Theme.Accent,.27f));
        Elements.PopClip();
        return Layer+3;
    }

private:
    TAttribute<int32> Selection;
};

class SIllustratedPreview : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SIllustratedPreview) : _Selection(INDEX_NONE) {}
        SLATE_ATTRIBUTE(int32, Selection)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Selection=Args._Selection;
        MirageArt();
        CRCharacterPortraitArt::Art();
        IskraArtwork();
        ArcadeRosterPose(NoxPortraitIndex);
        ArcadeRosterPose(PunkPortraitIndex);
        ArcadeRosterPose(StormPortraitIndex);
        ArcadeRosterPose(LynxPortraitIndex);
        ArcadeRosterPose(FaraPortraitIndex);
        ArcadeRosterPose(VegaPortraitIndex);
        SetCanTick(false);
    }
    int32 GetSelection() const {return Selection.Get();}
    FVector2D ComputeDesiredSize(float) const override {return FVector2D::ZeroVector;}
    int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,
        FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle& Style,bool) const override
    {
        const int32 Current=GetSelection();
        if(!IsRosterSelection(Current))return Layer;
        const float Opacity=Style.GetColorAndOpacityTint().A;
        const FVector2f Scale=FVector2f(Geometry.GetLocalSize())/FVector2f(1672.f,941.f);
        if(Current!=CRCharacters::MirageSelection)
            return PaintCharacter(Geometry,Elements,Layer,Scale,RosterPortraitIndex(Current),Opacity);

        const auto Point=[Scale](float X,float Y,float Opacity=1.f)
        {
            const FVector2f Source(X,Y);
            return FArtPoint{Source,Source*Scale,Opacity};
        };
        // Follow the diagonal and blend the painted contact shadow into the floor.
        const FArtPoint Points[]={Point(0,0),Point(726,0),Point(557,820),Point(0,820),
            Point(550,847,0),Point(0,847,0)};
        const SlateIndex Indices[]={0,1,2,0,2,3,3,2,4,3,4,5};
        PaintArt(Geometry,Elements,Layer,MirageArt().Brush,FVector2f(1672.f,941.f),Points,Indices,Opacity);
        return Layer;
    }

private:
    static const CRConceptMenuArt::FBackground& MirageArt()
    {
        static const CRConceptMenuArt::FBackground Art(
            TEXT("/Game/UI/CharacterPortraits/T_MiragePanelClean.T_MiragePanelClean"));
        return Art.Texture.IsValid()?Art:IllustratedArt();
    }

    static int32 PaintCharacter(const FGeometry& Geometry,FSlateWindowElementList& Elements,int32 Layer,
        FVector2f Scale,int32 Portrait,float Opacity)
    {
        const bool bIskraArtwork=Portrait==IskraPortraitIndex&&IskraArtwork().Texture.IsValid();
        const auto* Pose=ArcadeRosterPose(Portrait);
        const auto* LegacyRegion=(Portrait>=0&&Portrait<UE_ARRAY_COUNT(CRCharacterIllustrationContours::Regions)&&
            Portrait<UE_ARRAY_COUNT(CRCharacterArtGeometry::Contacts))?&CRCharacterIllustrationContours::Regions[Portrait]:nullptr;
        if(!bIskraArtwork&&!Pose&&!LegacyRegion)return Layer;

        const auto& Theme=CRCharacterThemes::Get(Portrait);
        const auto& FullBody=CRIskraSelectionContours::FullBody;
        const auto& IskraFeet=CRIskraSelectionContours::FullBodyContacts;
        FVector2f Origin,Bounds;
        if(bIskraArtwork)
        {
            Origin=FullBody.Origin;
            Bounds=FullBody.Size;
        }
        else if(Pose)
        {
            Origin=Pose->BodyOrigin;
            Bounds=Pose->BodySize;
        }
        else
        {
            Origin=FVector2f(LegacyRegion->X,LegacyRegion->Y);
            Bounds=FVector2f(LegacyRegion->W,LegacyRegion->H);
        }
        const float Fit=FMath::Min(746.f/Bounds.Y,408.f/Bounds.X);
        float CenterX=Bounds.X*.5f;
        if(bIskraArtwork)CenterX=(IskraFeet[0].Center.X+IskraFeet[1].Center.X)*.5f-Origin.X;
        if(Pose)CenterX=(Pose->Feet[0].Center.X+Pose->Feet[1].Center.X)*.5f-Origin.X;
        const FVector2f Offset(351.f-CenterX*Fit,817.f-Bounds.Y*Fit);
        const auto Place=[=](FVector2f Source)
        {
            return Offset+(Source-Origin)*Fit;
        };
        const auto Project=[=](FVector2f Source){return Scale*Place(Source);};
        const auto Color=[Opacity](FLinearColor Tint,float Alpha)
        {
            return Tint.CopyWithNewOpacity(Alpha*Opacity);
        };
        const auto PanelVertex=[&](float X,float Y,FLinearColor Tint,float Alpha)
        {
            return ColorVertex(Geometry,Scale*FVector2f(X,Y),Color(Tint,Alpha));
        };
        const auto Panel=[&](int32 Z,const TArray<FSlateVertex>& Vertices,const TArray<SlateIndex>& Triangles)
        {
            FSlateDrawElement::MakeCustomVerts(Elements,Z,WhiteResource(),Vertices,Triangles,nullptr,0,0);
        };
        // Grade the panel from its background color into the real garage floor.
        Panel(Layer,{PanelVertex(0,0,Theme.Dark,.93f),PanelVertex(726,0,Theme.Dark,.92f),
            PanelVertex(0,440,Theme.Mid,.87f),PanelVertex(634,440,Theme.Dark,.91f),
            PanelVertex(0,652,Theme.Mid,.77f),PanelVertex(590,652,Theme.Mid,.72f),
            PanelVertex(0,770,Theme.Dark,.24f),PanelVertex(565,770,Theme.Dark,.23f),
            PanelVertex(0,855,Theme.Dark,0.f),PanelVertex(547,855,Theme.Dark,0.f)},
            {0,1,3,0,3,2,2,3,5,2,5,4,4,5,7,4,7,6,6,7,9,6,9,8});
        Panel(Layer+1,{PanelVertex(716,0,Theme.Accent,.48f),PanelVertex(726,0,Theme.Accent,.56f),
            PanelVertex(562,739,Theme.Accent,.32f),PanelVertex(571,739,Theme.Accent,.38f),
            PanelVertex(543,837,Theme.Accent,0.f),PanelVertex(550,837,Theme.Accent,0.f)},
            {0,1,3,0,3,2,2,3,5,2,5,4});
        // A soft falloff and a restrained graphic keep the source illustration readable.
        PaintSoftLight(Geometry,Elements,Layer+1,Scale*FVector2f(190,91),Scale*FVector2f(236,295),Color(Theme.Frame,.27f));
        PaintSoftLight(Geometry,Elements,Layer+1,Scale*FVector2f(264,307),Scale*FVector2f(275,377),Color(Theme.Accent,.13f));
        PaintThemeMotif(Geometry,Elements,Layer+2,Scale*FVector2f(49,224),Scale*FVector2f(529,428),Theme,Opacity);
        const auto GroundShadow=[&](const auto& Feet)
        {
            PaintFloorShadow(Geometry,Elements,Layer+3,Scale,Place(Feet[0].Center),Place(Feet[1].Center),
                Feet[0].Width*Fit,Feet[1].Width*Fit,Opacity);
        };
        if(bIskraArtwork)
        {
            GroundShadow(IskraFeet);
            PaintIskraFigure(Geometry,Elements,Layer+4,FullBody,Project,Opacity);
        }
        else if(Pose)
        {
            GroundShadow(Pose->Feet);
            PaintArcadePose(Geometry,Elements,Layer+4,Pose->Art.Brush,Origin,Origin+Bounds,Project,Opacity);
        }
        else
        {
            GroundShadow(CRCharacterArtGeometry::Contacts[Portrait]);
            PaintFigure(Geometry,Elements,Layer+4,Portrait,Project,Opacity);
        }
        return Layer+4;
    }

    TAttribute<int32> Selection;
};

class SRosterLighting : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SRosterLighting) {} SLATE_END_ARGS()
    void Construct(const FArguments&) {SetCanTick(false);}
    FVector2D ComputeDesiredSize(float) const override {return FVector2D::ZeroVector;}
    int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,
        FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle&,bool) const override
    {
        const FVector2f Size(Geometry.GetLocalSize());
        const auto Point=[&](float X,float Y,FLinearColor Color)
        {
            return FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
                FVector2f(X*Size.X,Y*Size.Y),FVector2f(.5f,.5f),Color.ToFColor(true));
        };
        const FLinearColor Clear=FLinearColor::Transparent;
        const FLinearColor Warm(.011f,.023f,.049f,.37f);
        const FLinearColor Shade(.005f,.011f,.023f,.39f);
        const TArray<FSlateVertex> Vertices={Point(0,-.12f,Clear),Point(1,-.12f,Clear),
            Point(0,.115f,Clear),Point(.12f,.115f,Warm),Point(.89f,.115f,Shade),Point(1,.115f,Clear),
            Point(0,.785f,Clear),Point(.12f,.785f,Shade),Point(.89f,.785f,Shade),Point(1,.785f,Clear),
            Point(0,1.08f,Clear),Point(1,1.08f,Clear)};
        const TArray<SlateIndex> Indices={0,1,4,0,4,3,0,3,2,1,5,4,
            2,3,7,2,7,6,3,4,8,3,8,7,4,5,9,4,9,8,
            6,7,10,7,8,11,7,11,10,8,9,11};
        const auto Resource=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
        FSlateDrawElement::MakeCustomVerts(Elements,Layer,Resource,Vertices,Indices,nullptr,0,0);
        return Layer;
    }
};

class SSlotFrame : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SSlotFrame) {} SLATE_END_ARGS()
    void Construct(const FArguments&) {SetCanTick(false);}
    FVector2D ComputeDesiredSize(float) const override {return FVector2D::ZeroVector;}
    int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,
        FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle&,bool) const override
    {
        const FVector2f Size(Geometry.GetLocalSize());
        const FVector2f Source[]={ {990,241},{1126,241},{1133,245},{1134,251},{1090,376},
            {1085,382},{1079,385},{946,385},{940,381},{940,375},{983,251} };
        FArtPoint Points[UE_ARRAY_COUNT(Source)];
        TArray<SlateIndex> Indices;
        for(int32 Index=0;Index<UE_ARRAY_COUNT(Source);++Index)
        {
            const FVector2f Position=(Source[Index]-FVector2f(940.f,241.f))/FVector2f(194.f,144.f)*Size;
            Points[Index]={Source[Index],Position};
            if(Index>=2)Indices.Append({0,SlateIndex(Index-1),SlateIndex(Index)});
        }
        if(!PaintArt(Geometry,Elements,Layer,IllustratedArt().Brush,FVector2f(1672.f,941.f),Points,Indices))
        {
            CRConceptMainMenu::PaintPolygon(Geometry,Elements,Layer,{{.26f*Size.X,1.f},{Size.X,1.f},
                {.74f*Size.X,Size.Y},{1.f,Size.Y}},FLinearColor(.16f,.048f,.061f),
                FLinearColor(.043f,.018f,.027f),CRConceptMainMenu::BurgundyEdge);
        }
        return Layer+1;
    }
};
}
