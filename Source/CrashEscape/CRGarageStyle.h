#pragma once

#include "CRConceptMainMenu.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace CRGarageStyle
{
inline const FLinearColor GoldEdge=FLinearColor::FromSRGBColor(FColor(255,218,55));
inline const FLinearColor SmokeText=FLinearColor::FromSRGBColor(FColor(192,207,225));
inline const FLinearColor RuleColor(.24f,.32f,.46f,.48f);
inline const FLinearColor PanelBottom(.003f,.006f,.018f,.96f);
inline const FLinearColor HighlightInk(.004f,.008f,.018f);

// Feather the photograph into the reading areas. The 3D car is composited afterwards.
enum class EInspectionView { Table, Strip, Pilots };
class SInspectionLight final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SInspectionLight) : _View(EInspectionView::Table) {}
        SLATE_ARGUMENT(EInspectionView, View)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args) { View=Args._View;SetCanTick(false); }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920,1080); }
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,
        FSlateWindowElementList& E,int32 L,const FWidgetStyle&,bool) const override
    {
        const FVector2f Size(G.GetLocalSize());
        const bool Table=View==EInspectionView::Table;
        const bool Portrait=View==EInspectionView::Pilots;
        const auto Tint=[](float A){return FLinearColor(.003f,.006f,.019f,A);};
        TArray<FSlateGradientStop> Stops;
        const auto Side=[&](float X,float A){Stops.Emplace(FVector2f(Size.X*X,0),Tint(A));};
        if(Table){Side(0,.96f);Side(.31f,.90f);Side(.38f,.46f);Side(.50f,0);Side(1,0);}
        else if(Portrait){Side(0,.12f);Side(.30f,.39f);Side(.45f,.85f);Side(1,.94f);}
        else {Side(0,0);Side(.48f,0);Side(.58f,.33f);Side(.66f,.89f);Side(1,.97f);}
        FSlateDrawElement::MakeGradient(E,L,G.ToPaintGeometry(),Stops,Orient_Vertical);
        Stops.Reset();
        const auto Edge=[&](float Y,float A){Stops.Emplace(FVector2f(0,Size.Y*Y),Tint(A));};
        Edge(0,.94f);Edge(.10f,.66f);Edge(.26f,.04f);Edge(.52f,0);
        Edge(.67f,Table?.27f:.15f);Edge(.755f,Portrait?.12f:.91f);Edge(.90f,.98f);Edge(1,1);
        FSlateDrawElement::MakeGradient(E,L+1,G.ToPaintGeometry(),Stops,Orient_Horizontal);
        return L+1;
    }
private:
    EInspectionView View=EInspectionView::Table;
};

// Body, trim and rim use the same swatches as the live cosmetic material.
class SFinishSample final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SFinishSample) : _Body(FLinearColor::White),_Accent(FLinearColor::White),_Trim(FLinearColor::White),_Rim(FLinearColor::White) {}
        SLATE_ARGUMENT(FLinearColor, Body)
        SLATE_ARGUMENT(FLinearColor, Accent)
        SLATE_ARGUMENT(FLinearColor, Trim)
        SLATE_ARGUMENT(FLinearColor, Rim)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Bars[0]=Args._Body;Bars[1]=Args._Accent;Bars[2]=Args._Trim;Bars[3]=Args._Rim;
        SetCanTick(false);
    }
    FVector2D ComputeDesiredSize(float) const override {return FVector2D(100,31);}
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,
        FSlateWindowElementList& E,int32 L,const FWidgetStyle&,bool) const override
    {
        const FVector2f S(G.GetLocalSize());
        const float Slant=S.Y*.23f,W=S.X-Slant;
        constexpr float Stop[]={0.f,.44f,.69f,.86f,1.f};
        for(int32 I=0;I<4;++I)
        {
            const float X0=Stop[I]*W,X1=Stop[I+1]*W;
            CRConceptMainMenu::PaintPolygon(G,E,L,{{X0+Slant,0},{X1+Slant,0},{X1,S.Y},{X0,S.Y}},Bars[I],Bars[I]);
        }
        return L;
    }
private:
    FLinearColor Bars[4];
};

class SStatBar : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SStatBar) : _Fraction(0.f), _Comparison(-1.f) {}
        SLATE_ATTRIBUTE(float, Fraction)
        SLATE_ATTRIBUTE(float, Comparison)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args) { Fraction = Args._Fraction; Comparison = Args._Comparison; SetCanTick(false); }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const FVector2f Size(Geometry.GetLocalSize());
        const float FillWidth = Size.X * FMath::Clamp(Fraction.Get(), 0.f, 1.f);
        const FLinearColor Empty(.11f, .16f, .24f, .84f);
        CRConceptMainMenu::PaintPolygon(Geometry, Elements, Layer,
            {{0.f, 0.f}, {Size.X, 0.f}, {Size.X, Size.Y}, {0.f, Size.Y}}, Empty, Empty);
        if (FillWidth > 0.f)
            CRConceptMainMenu::PaintPolygon(Geometry, Elements, Layer + 1,
                {{0.f, 0.f}, {FillWidth, 0.f}, {FillWidth, Size.Y}, {0.f, Size.Y}},
                GoldEdge, GoldEdge);
        const float Compare = Comparison.Get();
        if (Compare >= 0.f)
        {
            const float X = FMath::Lerp(2.f, Size.X - 2.f, FMath::Clamp(Compare, 0.f, 1.f));
            const TArray<FVector2f> Marker = {{X, -4.f}, {X, Size.Y + 4.f}};
            FSlateDrawElement::MakeLines(Elements, Layer + 2, Geometry.ToPaintGeometry(), Marker,
                ESlateDrawEffect::None, CRConceptMainMenu::Cream, true, 3.f);
        }
        return Layer + 2;
    }

private:
    TAttribute<float> Fraction;
    TAttribute<float> Comparison;
};

class SCardSurface : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SCardSurface) : _Selected(false), _Hovered(false), _Band(42.f) {}
        SLATE_ATTRIBUTE(bool, Selected)
        SLATE_ATTRIBUTE(bool, Hovered)
        SLATE_ARGUMENT(float, Band)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Selected = Args._Selected;
        Hovered = Args._Hovered;
        Band = Args._Band;
        SetCanTick(false);
    }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
    {
        using namespace CRConceptMainMenu;
        const FVector2f Size(Geometry.GetLocalSize());
        const float Right = Size.X - 3.f;
        const float Bottom = Size.Y - 3.f;
        const bool Active = Selected.Get();
        const bool Focus = Hovered.Get();
        if(Band==0.f)
        {
            if(Active||Focus)
            {
                const FLinearColor Color=Active?GoldEdge:FLinearColor(.090f,.128f,.185f,.83f);
                PaintPolygon(Geometry,Elements,Layer,{{9.f,1.f},{Right,1.f},{Right-9.f,Bottom},{1.f,Bottom}},Color,Color);
            }
            else PaintPolygon(Geometry,Elements,Layer,{{9.f,Bottom},{Right-9.f,Bottom},{Right-9.f,Bottom+1},{9.f,Bottom+1}},
                RuleColor,RuleColor);
            return Layer;
        }
        // Keep the full rectangular hit target of the scrollable fleet cards.
        PaintPolygon(Geometry, Elements, Layer, {{2.f,2.f},{Right,2.f},{Right,Bottom},{2.f,Bottom}},
            Focus ? FLinearColor(.061f,.087f,.12f,.83f) : FLinearColor(.016f,.025f,.045f,.32f),
            Active ? FLinearColor(.18f,.128f,.022f,.92f) : FLinearColor(.019f,.029f,.054f,.93f));
        if(Active||Focus)
        {
            const FLinearColor Accent=Active?GoldEdge:SmokeText;
            const float EdgeY=Bottom-(Active?4.f:2.f);
            PaintPolygon(Geometry,Elements,Layer+1,{{2,EdgeY},{Right,EdgeY},{Right,Bottom},{2,Bottom}},Accent,Accent);
            if(Active)
            {
                const float X=Size.X*.5f;
                PaintPolygon(Geometry,Elements,Layer+1,{{X-8,EdgeY},{X,EdgeY-6},{X+8,EdgeY}},Accent,Accent);
            }
        }
        return Layer+1;
    }

private:
    TAttribute<bool> Selected, Hovered;
    float Band = 42.f;
};

class SContactShadow : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SContactShadow) {} SLATE_END_ARGS()
    void Construct(const FArguments&) { SetCanTick(false); }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const FVector2f Center = FVector2f(Geometry.GetLocalSize()) * .5f;
        const auto Resource = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
        const FTransform2D RenderTransform = Geometry.GetAccumulatedRenderTransform();
        TArray<FSlateVertex> Vertices;
        TArray<SlateIndex> Indices;
        constexpr int32 Segments = 48;
        constexpr float Radii[] = {0.f, .22f, .46f, .72f, 1.f};
        constexpr uint8 Opacity[] = {217, 189, 132, 56, 0};
        Vertices.Reserve(UE_ARRAY_COUNT(Radii) * Segments);
        Indices.Reserve((UE_ARRAY_COUNT(Radii) - 1) * Segments * 6);
        for (int32 Ring = 0; Ring < UE_ARRAY_COUNT(Radii); ++Ring)
        {
            for (int32 Index = 0; Index < Segments; ++Index)
            {
                const float Angle = Index * (2.f * PI / Segments);
                const float X = Center.X * FMath::Cos(Angle) * Radii[Ring];
                const float Y = Center.Y * FMath::Sin(Angle) * Radii[Ring] + X * .07f;
                Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(RenderTransform,
                    Center + FVector2f(X, Y), FVector2f(.5f, .5f), FColor(8, 6, 7, Opacity[Ring])));
                if (Ring == 0) continue;
                const SlateIndex Inner = (Ring - 1) * Segments + Index;
                const SlateIndex InnerNext = (Ring - 1) * Segments + (Index + 1) % Segments;
                const SlateIndex Outer = Ring * Segments + Index;
                const SlateIndex OuterNext = Ring * Segments + (Index + 1) % Segments;
                Indices.Append({Inner, Outer, OuterNext, Inner, OuterNext, InnerNext});
            }
        }
        FSlateDrawElement::MakeCustomVerts(Elements, Layer, Resource, Vertices, Indices, nullptr, 0, 0);
        return Layer;
    }
};

class SPreviewInput : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SPreviewInput) {}
        SLATE_DEFAULT_SLOT(FArguments, Content)
        SLATE_ARGUMENT(TFunction<void(float)>, Drag)
        SLATE_ARGUMENT(TFunction<void(float)>, Scroll)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Drag = Args._Drag;
        Scroll = Args._Scroll;
        ChildSlot[Args._Content.Widget];
    }

    FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event) override
    {
        if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
        return FReply::Handled().CaptureMouse(AsShared());
    }

    FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event) override
    {
        if (!HasMouseCapture() || Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
        return FReply::Handled().ReleaseMouseCapture();
    }

    FReply OnMouseMove(const FGeometry&, const FPointerEvent& Event) override
    {
        if (!HasMouseCapture()) return FReply::Unhandled();
        Drag(Event.GetCursorDelta().X);
        return FReply::Handled();
    }

    FReply OnMouseWheel(const FGeometry&, const FPointerEvent& Event) override
    {
        Scroll(Event.GetWheelDelta());
        return FReply::Handled();
    }

private:
    TFunction<void(float)> Drag;
    TFunction<void(float)> Scroll;
};
inline const FButtonStyle& BareButton()
{
    static const FButtonStyle Style = FButtonStyle()
        .SetNormal(FSlateNoResource()).SetHovered(FSlateNoResource()).SetPressed(FSlateNoResource())
        .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
    return Style;
}

inline TSharedRef<STextBlock> Label(const TCHAR* Text, int32 Size, FLinearColor Color = CRConceptMainMenu::Cream)
{
    return SNew(STextBlock).Text(FText::FromString(Text)).Font(CRConceptMainMenu::DisplayFont(Size))
        .TransformPolicy(ETextTransformPolicy::ToUpper).ColorAndOpacity(Color);
}

inline TSharedRef<SWidget> Fit(TSharedRef<SWidget> Widget,EHorizontalAlignment Align=HAlign_Left)
{
    return SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
        .HAlign(Align).VAlign(VAlign_Center)[Widget];
}

class SActionStripe final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SActionStripe) : _Primary(false),_Highlight(false) {}
        SLATE_ARGUMENT(bool, Primary)
        SLATE_ATTRIBUTE(bool, Highlight)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        bPrimary=Args._Primary;Highlight=Args._Highlight;SetCanTick(false);
    }
    FVector2D ComputeDesiredSize(float) const override {return FVector2D::ZeroVector;}
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,
        FSlateWindowElementList& E,int32 L,const FWidgetStyle&,bool bEnabled) const override
    {
        const FVector2f Size(G.GetLocalSize());
        const float W=Size.X-2.f,H=Size.Y-2.f,Lean=FMath::Min(15.f,H*.18f);
        const bool bHot=bEnabled&&Highlight.Get();
        const FLinearColor Surface=bPrimary?
            (bEnabled?(bHot?CRConceptMainMenu::Cream:GoldEdge):FLinearColor(.20f,.23f,.27f)):
            (bHot?FLinearColor(.063f,.098f,.155f):FLinearColor(.015f,.025f,.046f,.92f));
        const FLinearColor Border=bPrimary?FLinearColor::Transparent:bHot?GoldEdge:RuleColor;
        CRConceptMainMenu::PaintPolygon(G,E,L,{{Lean,1},{W,1},{W-Lean,H},{1,H}},Surface,Surface,Border);
        return L+1;
    }
private:
    bool bPrimary=false;
    TAttribute<bool> Highlight;
};

inline TSharedRef<SWidget> Action(TAttribute<FText> Text, TFunction<void()> OnClick, bool bGold,
    int32 Size, TAttribute<bool> Enabled = true)
{
    auto Button = SNew(SButton).ButtonStyle(&BareButton()).ContentPadding(0)
        .HAlign(HAlign_Fill).VAlign(VAlign_Fill).IsEnabled(Enabled)
        .OnPressed_Static(&CRPosterFoley::CancelHover)
        .OnClicked_Lambda([OnClick = MoveTemp(OnClick)]()
        {
            CRPosterFoley::Press();
            OnClick();
            return FReply::Handled();
        });
    CRPosterFoley::BindHover(Button);
    const TWeakPtr<SButton> WeakButton(Button);
    const auto Hovered = [WeakButton]()
    {
        const auto Pinned = WeakButton.Pin();
        return Pinned.IsValid() && (Pinned->IsHovered() || Pinned->HasKeyboardFocus());
    };
    Button->SetContent(SNew(SOverlay)
        + SOverlay::Slot()[SNew(SActionStripe).Primary(bGold).Highlight_Lambda(Hovered)]
        + SOverlay::Slot().Padding(FMargin(18,3))
        [Fit(SNew(STextBlock).Text(Text).Font(CRConceptMainMenu::DisplayFont(Size))
            .TransformPolicy(ETextTransformPolicy::ToUpper)
            .ColorAndOpacity(bGold?HighlightInk:CRConceptMainMenu::Cream),HAlign_Center)]);
    return Button;
}

inline TSharedRef<SWidget> Heading(const TCHAR* Text)
{
    return Fit(SNew(STextBlock).Text(FText::FromString(Text)).Font(CRConceptMainMenu::DisplayFont(45))
        .ColorAndOpacity(CRConceptMainMenu::Cream).TransformPolicy(ETextTransformPolicy::ToUpper)
        .ShadowOffset(FVector2D(0,5)).ShadowColorAndOpacity(FLinearColor(0,0,0,.68f)));
}
}
