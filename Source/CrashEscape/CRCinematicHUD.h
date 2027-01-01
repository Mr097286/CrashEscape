#include "CRMenuPreferences.h"
#include "CRMenuStyle.h"
#pragma once
#include "Widgets/SLeafWidget.h"
#include "Rendering/DrawElements.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"

// Feather the screen edges without putting opaque cards over the race.
class SCRCinematicScrim : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SCRCinematicScrim) {} SLATE_END_ARGS()
    void Construct(const FArguments&) { SetCanTick(false); }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& E,int32 L,const FWidgetStyle&,bool) const override
    {
        const FVector2f S(G.GetLocalSize());
        TArray<FSlateGradientStop> Stops;
        Stops.Emplace(FVector2f(0,0),FLinearColor(.008,.014,.019,.58));
        Stops.Emplace(FVector2f(0,130),FLinearColor(.008,.014,.019,0));
        Stops.Emplace(FVector2f(0,S.Y-260),FLinearColor(.008,.014,.019,0));
        Stops.Emplace(FVector2f(0,S.Y-120),FLinearColor(.008,.014,.019,.22));
        Stops.Emplace(FVector2f(0,S.Y),FLinearColor(.008,.014,.019,.62));
        // Slate names the orientation of the stops, not the direction of the fade.
        FSlateDrawElement::MakeGradient(E,L,G.ToPaintGeometry(),Stops,Orient_Horizontal);
        return L;
    }
};

class SCRRacePlate : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SCRRacePlate) : _Slant(17.f) {}
        SLATE_ARGUMENT(float,Slant)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args) { Slant=Args._Slant;SetCanTick(false); }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& E,int32 L,const FWidgetStyle& Style,bool) const override
    {
        const FVector2f Size(G.GetLocalSize());
        const float Cut=FMath::Min(Slant,Size.X*.25f);
        const FLinearColor Color=FLinearColor(.026f,.016f,.023f,.80f)*Style.GetColorAndOpacityTint();
        const FVector2f Corners[]={{Cut,0},{Size.X,0},{Size.X-Cut,Size.Y},{0,Size.Y}};
        TArray<FSlateVertex> Vertices;
        Vertices.Reserve(4);
        for(const FVector2f Point:Corners)
            Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(),Point,FVector2f(.5f,.5f),Color.ToFColor(true)));
        static const TArray<SlateIndex> Indices={0,1,2,0,2,3};
        const auto Handle=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
        FSlateDrawElement::MakeCustomVerts(E,L,Handle,Vertices,Indices,nullptr,0,0);
        return L;
    }

private:
    float Slant=17.f;
};

class SCRRaceSpeedGauge : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SCRRaceSpeedGauge) : _Fraction(0.f),_Accent(FLinearColor(.62f,.07f,.14f)) {}
        SLATE_ATTRIBUTE(float,Fraction)
        SLATE_ATTRIBUTE(FLinearColor,Accent)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args) { Fraction=Args._Fraction;Accent=Args._Accent;SetCanTick(false);ForceVolatile(true); }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D(111,54); }

    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& E,int32 L,const FWidgetStyle& Style,bool) const override
    {
        const FVector2f Size(G.GetLocalSize());
        const FVector2f Center(Size.X*.5f,Size.Y-4.f);
        const float Radius=FMath::Min(Size.X*.47f,Size.Y*.90f);
        const auto ArcPoint=[Center](float Progress,float Distance)
        {
            const float Angle=FMath::DegreesToRadians(180.f+160.f*Progress);
            return Center+FVector2f(FMath::Cos(Angle),FMath::Sin(Angle))*Distance;
        };
        const FLinearColor Tint=Style.GetColorAndOpacityTint();
        const FLinearColor Mark=FLinearColor(.87f,.82f,.79f)*Tint;
        const auto Geometry=G.ToPaintGeometry();
        TArray<FVector2f> Arc;
        TArray<FVector2f> Redline;
        Arc.Reserve(25);
        Redline.Reserve(6);
        for(int32 I=0;I<=24;++I)
        {
            const FVector2f Point=ArcPoint(I/24.f,Radius);
            Arc.Add(Point);
            if(I>=19)Redline.Add(Point);
        }
        FSlateDrawElement::MakeLines(E,L,Geometry,Arc,ESlateDrawEffect::None,Mark,true,3.f);
        FSlateDrawElement::MakeLines(E,L+1,Geometry,Redline,ESlateDrawEffect::None,Accent.Get()*Tint,true,3.f);
        for(int32 I=0;I<=8;++I)
        {
            const float P=I/8.f;
            const TArray<FVector2f> Tick={ArcPoint(P,Radius-1),ArcPoint(P,Radius-(I%2?6.f:10.f))};
            FSlateDrawElement::MakeLines(E,L+1,Geometry,Tick,ESlateDrawEffect::None,Mark,true,I%2?1.f:2.f);
        }
        const TArray<FVector2f> Needle={Center,ArcPoint(FMath::Clamp(Fraction.Get(),0.f,1.f),Radius-14.f)};
        FSlateDrawElement::MakeLines(E,L+2,Geometry,Needle,ESlateDrawEffect::None,Mark,true,4.f);
        return L+2;
    }

private:
    TAttribute<float> Fraction;
    TAttribute<FLinearColor> Accent;
};

namespace CRCinematicHUD
{
inline const FProgressBarStyle& HealthBarStyle()
{
    static const FProgressBarStyle Style=FProgressBarStyle()
        .SetBackgroundImage(FSlateColorBrush(FLinearColor(.28f,.24f,.26f,.70f)))
        .SetFillImage(FSlateColorBrush(FLinearColor::White));
    return Style;
}

inline TSharedRef<SWidget> Plate(TSharedRef<SWidget> Content,FMargin Padding,float Slant=17.f)
{
    return SNew(SOverlay)
        +SOverlay::Slot()[SNew(SCRRacePlate).Slant(Slant).Visibility(EVisibility::HitTestInvisible)]
        +SOverlay::Slot().Padding(Padding)[Content];
}
inline TSharedRef<SWidget> Key(const TCHAR* Label)
{
    static const FSlateRoundedBoxBrush Outline(FLinearColor(.012,.018,.023,.15),1.f,FLinearColor(.78,.83,.85,.65),1.f);
    return SNew(SBorder).BorderImage(&Outline).Padding(FMargin(6,1))
        [SNew(STextBlock).Text(FText::FromString(Label)).Font(CRPresentation::Font("Regular",11)).ColorAndOpacity(FLinearColor(.88,.92,.92))];
}
inline TSharedRef<SWidget> Divider(float Height)
{
    return SNew(SBox).WidthOverride(1).HeightOverride(Height)
        [SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.72,.79,.8,.5))];
}
}
