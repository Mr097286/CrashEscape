#pragma once
#include "CRAbilityIconGeometry.h"
#include "CRMenuPreferences.h"
#include "Widgets/SLeafWidget.h"
#include "Rendering/DrawElements.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Materials/MaterialInterface.h"
#include "UObject/StrongObjectPtr.h"

class SCRAbilityIcon : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SCRAbilityIcon) {} SLATE_ATTRIBUTE(ECRPickupKind, Kind) SLATE_ATTRIBUTE(float, Motion) SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Kind=Args._Kind;
        Motion=Args._Motion;
        PreviousPaint=FSlateApplication::Get().GetCurrentTime();
        SetCanTick(false);
        ForceVolatile(true);
    }
    virtual FVector2D ComputeDesiredSize(float) const override{return FVector2D(58,64)*CRPresentation::Current().AbilityScale;}
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,
        FSlateWindowElementList& E,int32 L,const FWidgetStyle& Style,bool) const override;
private:
    // Integrate changes to the draft animation setting without phase jumps.
    mutable double PreviousPaint=0.,Elapsed=0.;
    TAttribute<ECRPickupKind> Kind;
    TAttribute<float> Motion;
};
