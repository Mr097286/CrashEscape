#pragma once

#include "CRMenuStyle.h"
#include "Brushes/SlateNoResource.h"
#include "Misc/Paths.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"

namespace CRConceptMainMenu
{
inline const FLinearColor Cream=FLinearColor::FromSRGBColor(FColor(255,248,226));
inline const FLinearColor Ink(.008f,.009f,.018f);
inline const FLinearColor Burgundy(.014f,.019f,.035f,.90f);
inline const FLinearColor BurgundyEdge(.16f,.20f,.30f,.65f);
inline const FLinearColor Amber=FLinearColor::FromSRGBColor(FColor(255,218,55));
inline const FLinearColor Gold=Amber;
inline const FLinearColor Deep(.005f,.009f,.021f,.94f);

inline FSlateFontInfo DisplayFont(int32 Size)
{
    return FSlateFontInfo(FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-BoldItalic.ttf"), Size);
}

inline void PaintPolygon(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer,
    TConstArrayView<FVector2f> Points, const FLinearColor& Top, const FLinearColor& Bottom,
    const FLinearColor& Edge = FLinearColor::Transparent, float Thickness = 1.6f)
{
    TArray<FSlateVertex> Vertices;
    TArray<SlateIndex> Indices;
    TArray<FVector2f> Outline;
    Vertices.Reserve(Points.Num());
    Indices.Reserve(3 * (Points.Num() - 2));
    const float Height = FMath::Max(1.f, static_cast<float>(Geometry.GetLocalSize().Y));
    for (const FVector2f& Point : Points)
    {
        const FColor Color = FMath::Lerp(Top, Bottom, FMath::Clamp(Point.Y / Height, 0.f, 1.f)).ToFColor(true);
        Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
            Point, FVector2f(.5f, .5f), Color));
        if (Edge.A > 0.f) Outline.Add(Point);
    }
    for (int32 Index = 1; Index + 1 < Vertices.Num(); ++Index)
        Indices.Append({0, static_cast<SlateIndex>(Index), static_cast<SlateIndex>(Index + 1)});

    const auto Resource = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
    FSlateDrawElement::MakeCustomVerts(Elements, Layer, Resource, Vertices, Indices, nullptr, 0, 0);
    if (Outline.Num() > 0)
    {
        const FVector2f Start = Outline[0];
        Outline.Add(Start);
        FSlateDrawElement::MakeLines(Elements, Layer + 1, Geometry.ToPaintGeometry(), Outline, ESlateDrawEffect::None, Edge, true, Thickness);
    }
}

inline void PaintPolygon(const FGeometry& Geometry, FSlateWindowElementList& Elements, int32 Layer,
    std::initializer_list<FVector2f> Points, const FLinearColor& Top, const FLinearColor& Bottom,
    const FLinearColor& Edge = FLinearColor::Transparent, float Thickness = 1.6f)
{
    PaintPolygon(Geometry, Elements, Layer, MakeArrayView(Points.begin(), int32(Points.size())), Top, Bottom, Edge, Thickness);
}

inline TArray<FVector2f> PanelCorners(FVector2f Size)
{
    const float Bevel=FMath::Min3(12.f,.13f*Size.Y,.06f*Size.X);
    return {{2.f+Bevel,2.f},{Size.X-2.f,2.f},{Size.X-2.f-Bevel,Size.Y-2.f},{2.f,Size.Y-2.f}};
}
}

class SCRConceptPlate : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SCRConceptPlate)
        : _Fill(CRConceptMainMenu::Burgundy), _Edge(CRConceptMainMenu::BurgundyEdge) {}
        SLATE_ATTRIBUTE(FLinearColor, Fill)
        SLATE_ATTRIBUTE(FLinearColor, Edge)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Fill = Args._Fill;
        Edge = Args._Edge;
        SetCanTick(false);
    }

    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const FVector2f Size(Geometry.GetLocalSize());
        if (Size.X <= 4.f || Size.Y <= 4.f) return Layer;
        const FLinearColor Top = Fill.Get();
        const FLinearColor Bottom(Top.R * .91f, Top.G * .90f, Top.B * .92f, Top.A);
        const auto Corners = CRConceptMainMenu::PanelCorners(Size);
        CRConceptMainMenu::PaintPolygon(Geometry, Elements, Layer, Corners, Top, Bottom, Edge.Get(), 2.f);
        return Layer + 1;
    }

private:
    TAttribute<FLinearColor> Fill;
    TAttribute<FLinearColor> Edge;
};

namespace CRConceptMainMenu
{
class SMenuPanel : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SMenuPanel) {} SLATE_END_ARGS()

    void Construct(const FArguments&) { SetCanTick(false); }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const FVector2f Size(Geometry.GetLocalSize());
        if (Size.X <= 4.f || Size.Y <= 4.f) return Layer;
        const auto Corners = PanelCorners(Size);
        PaintPolygon(Geometry, Elements, Layer, Corners, FLinearColor(.014f,.019f,.034f,.97f),
            FLinearColor(.004f,.007f,.017f,.98f), BurgundyEdge, 1.8f);
        return Layer + 1;
    }
};

class SMainMenuFace : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SMainMenuFace) : _Selected(false) {}
        SLATE_ARGUMENT(bool, Selected)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        bSelected = Args._Selected;
        SetCanTick(false);
    }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    void SetHovered(bool bValue) { bHovered = bValue; UpdateHighlight(); }
    void SetFocused(bool bValue) { bFocused = bValue; UpdateHighlight(); }

    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
    {
        const FVector2f Size(Geometry.GetLocalSize());
        if (Size.X <= 4.f || Size.Y <= 4.f) return Layer;

        const double Now = FPlatformTime::Seconds();
        const float Strength = StrengthAt(Now);
        auto Corners = PanelCorners(Size);
        const FLinearColor RestFill = bSelected ? FLinearColor(.095f,.074f,.020f,.97f) : Burgundy;
        const FLinearColor RestEdge = bSelected ? Gold.CopyWithNewOpacity(.68f) : BurgundyEdge;
        const FLinearColor Top = FMath::Lerp(RestFill, FLinearColor(.082f,.095f,.142f,.94f), Strength);
        const FLinearColor Bottom(Top.R * .70f, Top.G * .66f, Top.B * .65f, Top.A);
        const FLinearColor Rim = FMath::Lerp(RestEdge, Gold.CopyWithNewOpacity(.82f), Strength);
        PaintPolygon(Geometry, Elements, Layer, Corners, Top, Bottom, Rim, 2.f);
        if (Strength <= .001f) return Layer + 1;

        const FVector2f First = Corners[0];
        Corners.Add(First);
        TArray<float, TInlineAllocator<5>> Distances{0.f};
        for (int32 Index = 1; Index < Corners.Num(); ++Index)
            Distances.Add(Distances.Last() + (Corners[Index] - Corners[Index - 1]).Size());
        const float Perimeter = Distances.Last();
        const float Phase = FMath::Frac(.19f + float((Now - SweepStarted) / 1.75));

        TArray<FVector2f> Path;
        TArray<FLinearColor> Halo, Highlight;
        for (int32 Edge = 0; Edge + 1 < Corners.Num(); ++Edge)
        {
            const float Length = Distances[Edge + 1] - Distances[Edge];
            const int32 Steps = FMath::Max(1, FMath::CeilToInt(Length / 9.f));
            for (int32 Step = Edge == 0 ? 0 : 1; Step <= Steps; ++Step)
            {
                const float T = float(Step) / Steps;
                const float Along = (Distances[Edge] + T * Length) / Perimeter;
                const float Offset = FMath::Frac(Along - Phase + 1.5f) - .5f;
                const float Light = 1.f - FMath::SmoothStep(.02f, Offset < 0.f ? .16f : .09f, FMath::Abs(Offset));
                Path.Add(FMath::Lerp(Corners[Edge], Corners[Edge + 1], T));
                Halo.Add(Gold.CopyWithNewOpacity(Strength * (.09f + .20f * Light)));
                Highlight.Add(FLinearColor(1.f, .92f, .57f, Strength * Light));
            }
        }
        const auto PaintGeometry = Geometry.ToPaintGeometry();
        FSlateDrawElement::MakeLines(Elements, Layer + 2, PaintGeometry, Path, MoveTemp(Halo),
            ESlateDrawEffect::None, FLinearColor::White, true, 8.f);
        FSlateDrawElement::MakeLines(Elements, Layer + 3, PaintGeometry, MoveTemp(Path), MoveTemp(Highlight),
            ESlateDrawEffect::None, FLinearColor::White, true, 2.8f);
        return Layer + 3;
    }

private:
    static constexpr double FadeOutSeconds = .17;

    float StrengthAt(double Now) const
    {
        const float T = float((Now - TransitionStarted) / (bHighlighted ? .11 : FadeOutSeconds));
        return FMath::Lerp(TransitionFrom, bHighlighted ? 1.f : 0.f, FMath::SmoothStep(0.f, 1.f, T));
    }

    void UpdateHighlight()
    {
        const bool bShow = bHovered || bFocused;
        if (bShow == bHighlighted) return;

        const double Now = FPlatformTime::Seconds();
        TransitionFrom = StrengthAt(Now);
        TransitionStarted = Now;
        if (bShow && TransitionFrom <= .001f) SweepStarted = Now;
        bHighlighted = bShow;
        if (!Timer.IsValid())
            Timer = RegisterActiveTimer(0.f, FWidgetActiveTimerDelegate::CreateSP(this, &SMainMenuFace::Animate));
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    EActiveTimerReturnType Animate(double, float)
    {
        Invalidate(EInvalidateWidgetReason::Paint);
        if (bHighlighted || FPlatformTime::Seconds() - TransitionStarted < FadeOutSeconds)
            return EActiveTimerReturnType::Continue;
        Timer.Reset();
        return EActiveTimerReturnType::Stop;
    }

    TWeakPtr<FActiveTimerHandle> Timer;
    double TransitionStarted = 0.0;
    double SweepStarted = 0.0;
    float TransitionFrom = 0.f;
    bool bHovered = false;
    bool bFocused = false;
    bool bHighlighted = false;
    bool bSelected = false;
};

inline TSharedRef<SButton> MakeActionButton(TFunction<void()> Click,
    FSimpleDelegate OnEnter = {}, FSimpleDelegate OnFocus = {})
{
    static const FButtonStyle ButtonStyle = FButtonStyle()
        .SetNormal(FSlateNoResource()).SetHovered(FSlateNoResource()).SetPressed(FSlateNoResource())
        .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
    auto Button = SNew(SButton)
        .ButtonStyle(&ButtonStyle).ContentPadding(0).HAlign(HAlign_Fill).VAlign(VAlign_Fill)
        .OnPressed_Static(&CRPosterFoley::CancelHover)
        .OnClicked_Lambda([Click = MoveTemp(Click)]()
        {
            CRPosterFoley::Press();
            Click();
            return FReply::Handled();
        });
    CRPosterFoley::BindHover(Button, MoveTemp(OnEnter), MoveTemp(OnFocus));
    return Button;
}

inline void SetActionContent(const TSharedRef<SButton>& Button, const TSharedRef<SWidget>& Face,
    const FString& Label, int32 FontSize, float LabelPadding, FLinearColor TextColor)
{
    Button->SetContent(SNew(SOverlay)
        + SOverlay::Slot()[Face]
        + SOverlay::Slot().Padding(FMargin(LabelPadding, 0.f, 14.f, 0.f)).VAlign(VAlign_Center)
        [SNew(STextBlock).Text(FText::FromString(Label)).Font(DisplayFont(FontSize)).ColorAndOpacity(TextColor)]);
}

inline TSharedRef<SWidget> Action(const TCHAR* Label, TFunction<void()> Click, bool bPrimary, int32 FontSize = 45,
    float LabelPadding = 76.f)
{
    const auto Button = MakeActionButton(MoveTemp(Click));
    const TWeakPtr<SButton> WeakButton(Button);
    const auto Highlight = [WeakButton]()
    {
        const auto Pinned = WeakButton.Pin();
        return Pinned.IsValid() && (Pinned->IsHovered() || Pinned->HasKeyboardFocus());
    };
    const auto Face = SNew(SCRConceptPlate).Visibility(EVisibility::HitTestInvisible)
            .Fill_Lambda([Highlight, bPrimary]()
            {
                return bPrimary ? (Highlight() ? Cream : Gold) : (Highlight() ? FLinearColor(.070f,.090f,.144f) : Burgundy);
            })
            .Edge_Lambda([Highlight, bPrimary]() { return bPrimary || Highlight() ? Gold : BurgundyEdge; });
    SetActionContent(Button, Face, FString(Label).ToUpper(), FontSize, LabelPadding, bPrimary ? Ink : Cream);
    return Button;
}

inline TSharedRef<SWidget> AnimatedAction(const TCHAR* Label, TFunction<void()> Click, int32 FontSize,
    float LabelPadding = 76.f, bool bSelected = false)
{
    const auto Face = SNew(SMainMenuFace).Selected(bSelected).Visibility(EVisibility::HitTestInvisible);
    const auto Button = MakeActionButton(MoveTemp(Click),
        FSimpleDelegate::CreateSP(Face, &SMainMenuFace::SetHovered, true),
        FSimpleDelegate::CreateSP(Face, &SMainMenuFace::SetFocused, true));
    Button->SetOnUnhovered(FSimpleDelegate::CreateSP(Face, &SMainMenuFace::SetHovered, false));
    Button->SetOnFocusLost(FSimpleDelegate::CreateSP(Face, &SMainMenuFace::SetFocused, false));
    SetActionContent(Button, Face, Label, FontSize, LabelPadding, bSelected ? Gold : Cream);
    return Button;
}

TSharedRef<SWidget> Build(TSharedRef<SWidget> Backdrop,TFunction<void()> Play,TFunction<void()> Garage,
    TFunction<void()> Pilots,TFunction<void()> Settings,TFunction<void()> About,TFunction<void()> Exit);
}
