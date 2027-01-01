#pragma once

#include "Widgets/SLeafWidget.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"

// Geometry, rather than a font glyph, keeps the aim point exactly at screen center.
class SCRReticle : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SCRReticle) {}
        SLATE_ATTRIBUTE(FLinearColor, Tint)
        SLATE_ATTRIBUTE(float, Pulse)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Tint=Args._Tint; Pulse=Args._Pulse;
        SetCanTick(false);
        ForceVolatile(true);
    }

    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(64,64); }
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,
        FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle& Style,bool) const override
    {
        static const FSlateRoundedBoxBrush Round(FLinearColor::White);
        const FVector2f Center=FVector2f(Geometry.GetLocalSize())*.5f;
        const FLinearColor Color=Tint.Get(FLinearColor::White)*Style.GetColorAndOpacityTint();
        const FLinearColor Outline=FLinearColor(.005f,.009f,.016f,.9f)*Style.GetColorAndOpacityTint();
        auto Box=[&](FVector2f Offset,FVector2f Size,FLinearColor Fill,int32 Z)
        {
            FSlateDrawElement::MakeBox(Elements,Z,Geometry.ToPaintGeometry(Size,FSlateLayoutTransform(Center+Offset-Size*.5f)),
                &Round,ESlateDrawEffect::None,Fill);
        };
        const float Gap=10.f+4.f*Pulse.Get(0.f);
        for(const FVector2f Direction : {FVector2f(1,0),FVector2f(-1,0),FVector2f(0,1),FVector2f(0,-1)})
        {
            const FVector2f Size=Direction.X!=0?FVector2f(6,2):FVector2f(2,6);
            Box(Direction*Gap,Size+FVector2f(3,3),Outline,Layer);
            Box(Direction*Gap,Size,Color,Layer+1);
        }
        Box(FVector2f::ZeroVector,FVector2f(7,7),Outline,Layer);
        Box(FVector2f::ZeroVector,FVector2f(4,4),Color,Layer+1);
        return Layer+1;
    }
private:
    TAttribute<FLinearColor> Tint;
    TAttribute<float> Pulse;
};
