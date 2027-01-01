#include "CRMenuPreferences.h"
#include "CRGame.h"
#include "CRCharacters.h"
#include "CRCharacterMenuStyle.h"
#include "CRHUDPortrait.h"
#include "CRMenuStyle.h"
#include "CRCinematicHUD.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"
#include "Brushes/SlateColorBrush.h"
ACRDriver* ACRController::HUDSubject() const
{
 auto* D=Cast<ACRDriver>(GetPawn());return D&&D->bDead&&CameraDriver.IsValid()&&!CameraDriver->bDead?CameraDriver.Get():D;
}
TSharedRef<SWidget> ACRController::BuildVitalsPanel(bool Car)
{
    if(!HUDPortrait)
        HUDPortrait=GetWorld()->SpawnActor<ACRHUDPortrait>(FVector(0,0,-25000),FRotator::ZeroRotator);
    const TWeakObjectPtr<ACRController> Weak(this);
    auto Subject=[Weak](){return Weak.IsValid()?Weak->HUDSubject():nullptr;};
    auto Vehicle=[Subject](){auto* D=Subject();return D?D->Vehicle.Get():nullptr;};
    auto Speed=[Vehicle](){auto* C=Vehicle();return C?float(C->GetVelocity().Size2D())*.036f:0.f;};
    auto Fraction=[Subject,Vehicle,Car]()
    {
        const auto* D=Subject();
        const auto* C=Vehicle();
        if(Car)return C?FMath::Clamp(C->Health/FMath::Max(1.f,C->MaxHealth()),0.f,1.f):0.f;
        return D?FMath::Clamp(D->HumanHealth/100.f,0.f,1.f):0.f;
    };
    auto Accent=[Vehicle]()
    {
        const auto& Pref=CRPresentation::Current();
        const auto* C=Vehicle();
        if(!Pref.VehicleAccent||!C)return Pref.Theme?Pref.Accent():FLinearColor(.62f,.07f,.14f);
        if(C->Kind==ECRVehicleKind::Muscle)return FLinearColor(.62f,.85f,.05f);
        if(C->Kind==ECRVehicleKind::Hover)return FLinearColor(.02f,.65f,.8f);
        return C->Kind==ECRVehicleKind::Rocket?FLinearColor(.85f,.08f,.06f):Pref.Accent();
    };
    auto Title=SNew(STextBlock).Font(CRPresentation::Font("Bold",17)).ColorAndOpacity(CRMenuStyle::Cream)
        .Text_Lambda([Subject,Vehicle,Car]()
        {
            const auto* D=Subject();
            const auto* C=Vehicle();
            return FText::FromString(Car?(C?C->DisplayName():FString()):D?FString(CRCharacters::ModelName(D->ColorIndex)):FString()).ToUpper();
        });
    auto Gauge=SNew(SBox).HeightOverride(8)
        [SNew(SProgressBar)
            .Tag(Car?FName(TEXT("CRVehicleHealth")):FName(TEXT("CRDriverHealth")))
            .AccessibleText(FText::FromString(Car?TEXT("Прочность машины"):TEXT("Здоровье персонажа")))
            .Style(&CRCinematicHUD::HealthBarStyle()).BorderPadding(FVector2D::ZeroVector)
            .Percent_Lambda([Fraction]()->TOptional<float>{return Fraction();})
            .FillColorAndOpacity_Lambda([Fraction,Car]()
            {
                if(Fraction()<.25f)return FLinearColor(.96f,.15f,.19f);
                const auto& Pref=CRPresentation::Current();
                return Car?(Pref.Theme?Pref.Accent():FLinearColor(.62f,.07f,.14f)):CRMenuStyle::Health;
            })];
    auto Status=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[Title]
        +SVerticalBox::Slot().AutoHeight().Padding(0,6,0,0)[Gauge];
    if(!Car)
    {
        const auto IsMirage=[Subject]()
        {
            const auto* Driver=Subject();
            return Driver&&Driver->ColorIndex==CRCharacters::MirageSelection;
        };
        constexpr float PortraitWidth=70.f;
        const float CardHeight=PortraitWidth*CRCharacterMenuStyle::CardSize.Y/CRCharacterMenuStyle::CardSize.X;
        return SNew(SBox).WidthOverride(282)
            .Visibility_Lambda([Subject](){return Subject()?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
            [CRCinematicHUD::Plate(SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [SNew(SBox).WidthOverride(PortraitWidth).HeightOverride(76)
                    [SNew(SOverlay)
                        +SOverlay::Slot()
                        [SNew(SImage).Image(HUDPortrait?HUDPortrait->GetBrush():nullptr)
                            .Visibility_Lambda([IsMirage](){return IsMirage()?EVisibility::Collapsed:EVisibility::HitTestInvisible;})]
                        +SOverlay::Slot().VAlign(VAlign_Center)
                        [SNew(SBox).HeightOverride(CardHeight)
                            [SNew(CRCharacterMenuStyle::SMiragePortrait).Tag(TEXT("CRMirageHUDPortrait"))
                                .Visibility_Lambda([IsMirage](){return IsMirage()?EVisibility::HitTestInvisible:EVisibility::Collapsed;})]]]]
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(9,0,0,0)[Status],
                FMargin(13,2,24,2),22.f)];
    }

    auto SpeedRow=SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [SNew(SCRRaceSpeedGauge).Accent_Lambda(Accent).Fraction_Lambda([Vehicle,Speed]()
            {
                const auto* C=Vehicle();
                return C?Speed()/FMath::Max(1.f,C->Speed()*.036f):0.f;
            })]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(14,0,0,2)
        [SNew(STextBlock).Font(CRPresentation::Font("Bold",38)).ColorAndOpacity(CRMenuStyle::Cream)
            .Text_Lambda([Speed](){return FText::AsNumber(FMath::RoundToInt(Speed()));})]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(7,0,0,6)
        [SNew(STextBlock).Font(CRPresentation::Font("Bold",15)).ColorAndOpacity(CRMenuStyle::Cream).Text(FText::FromString(TEXT("КМ/Ч")))];
    return SNew(SBox).WidthOverride(330)
        .Visibility_Lambda([Vehicle](){return Vehicle()?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
        [CRCinematicHUD::Plate(SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[SpeedRow]
            +SVerticalBox::Slot().AutoHeight().Padding(0,3,0,8)
            [SNew(SBox).HeightOverride(1)[SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                .BorderBackgroundColor_Lambda([Accent](){auto C=Accent();C.A=.52f;return C;})]]
            +SVerticalBox::Slot().AutoHeight()[Status]
            +SVerticalBox::Slot().AutoHeight()
            [SNew(STextBlock).Font(CRPresentation::Font("Regular",9)).ColorAndOpacity(CRMenuStyle::Durability).AutoWrapText(true)
                .Visibility_Lambda([Vehicle](){const auto* C=Vehicle();return C&&!C->PanelDamageText().IsEmpty()?EVisibility::Visible:EVisibility::Collapsed;})
                .Text_Lambda([Vehicle](){const auto* C=Vehicle();return FText::FromString(C?C->PanelDamageText():FString());})],
            FMargin(33,8,29,13),26.f)];
}
