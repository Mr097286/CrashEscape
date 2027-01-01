#include "CRMenuPreferences.h"
#include "CRGame.h"
#include "CRPickups.h"
#include "CRRamAbility.h"
#include "CRAbilityIcon.h"
#include "CRCinematicHUD.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Brushes/SlateColorBrush.h"

TSharedRef<SWidget> ACRController::BuildAbilitySlots()
{
    TWeakObjectPtr<ACRController> Weak=this;
    auto Rows=SNew(SVerticalBox);
    auto Slots=SNew(SHorizontalBox);
    for(uint8 Slot=0;Slot<ACRDriver::AbilitySlotCount;++Slot)
    {
        auto Subject=[Weak]()->ACRDriver*{return Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;};
        auto Kind=[Subject,Slot](){auto* D=Subject();return D?D->AbilityInSlot(Slot):ECRPickupKind::None;};
        auto Status=[Subject,Slot,Kind]()
        {
            const auto* D=Subject();
            if(!D||!D->Vehicle||Kind()==ECRPickupKind::None)return FText::GetEmpty();
            if(D->Vehicle->IsTeleporting())return FText::FromString(TEXT("ПОГРУЖЕНИЕ"));
            if(D->Vehicle->IsPhasing())return FText::FromString(FString::Printf(TEXT("ФАЗА · %.1f С"),D->Vehicle->PhaseRemaining()));
            const float Left=D->SlotReadyAt(Slot)-D->Time();
            if(Left>0)return FText::FromString(FString::Printf(TEXT("ЧЕРЕЗ %.1f С"),Left));
            return Kind()==ECRPickupKind::PassBomb?FText::FromString(TEXT("РАСКРЫТЬ")):FText::GetEmpty();
        };
        auto Label=[Kind](){return Kind()==ECRPickupKind::None?FText::GetEmpty():FText::FromString(CRPickups::Name(Kind())).ToUpper();};
        auto Column=SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
            [SNew(SBox).WidthOverride_Lambda([](){return 55*CRPresentation::Current().AbilityScale/.85f;})
                .HeightOverride_Lambda([](){return 55*CRPresentation::Current().AbilityScale/.85f;})
                [SNew(SCRAbilityIcon).Kind_Lambda(Kind)]]
            +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,3,0,0)
            [CRCinematicHUD::Plate(CRCinematicHUD::Key(ACRDriver::AbilitySlotKey(Slot)),FMargin(7,1),5.f)]
            +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(2,3,2,0)
            [SNew(STextBlock).Font(CRPresentation::Font("Bold",9)).ColorAndOpacity(CRMenuStyle::Cream)
                .WrapTextAt(90).Justification(ETextJustify::Center).Text_Lambda(Label)
                .Visibility_Lambda([Label](){return Label().IsEmpty()?EVisibility::Collapsed:EVisibility::HitTestInvisible;})]
            +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(2,2,2,0)
            [SNew(STextBlock).Font(CRPresentation::Font("Regular",9)).ColorAndOpacity(FLinearColor(.93f,.53f,.62f))
                .WrapTextAt(90).Justification(ETextJustify::Center).Text_Lambda(Status)
                .Visibility_Lambda([Status](){return Status().IsEmpty()?EVisibility::Collapsed:EVisibility::HitTestInvisible;})];
        Slots->AddSlot().FillWidth(1).VAlign(VAlign_Top).Padding(Slot?4:0,0,0,0)[Column];
    }
    Rows->AddSlot().AutoHeight()[Slots];
    Rows->AddSlot().AutoHeight().Padding(0,7,0,0)
    [SNew(STextBlock).Font(CRPresentation::Font("Regular",10)).ColorAndOpacity(FLinearColor(.65f,.82f,.85f))
        .Text_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;if(!D||!D->Vehicle)return FText::GetEmpty();FString Active;const float Now=D->Time();if(D->Vehicle->ShieldUntil>Now)Active=FString::Printf(TEXT("ЩИТ · %.1f С"),D->Vehicle->ShieldUntil-Now);if(D->BoostUntil>Now){if(!Active.IsEmpty())Active+=TEXT("   /   ");Active+=FString::Printf(TEXT("УСКОРЕНИЕ · %.1f С"),D->BoostUntil-Now);}if(auto* Ram=ACRRamAbility::ForCar(D->Vehicle);Ram&&Ram->IsArmed()){if(!Active.IsEmpty())Active+=TEXT("   /   ");Active+=FString::Printf(TEXT("ТАРАН · %.1f С"),Ram->Remaining());}return FText::FromString(Active);})];
    auto FootRows=SNew(SVerticalBox);
    static const FProgressBarStyle FootBar=FProgressBarStyle().SetBackgroundImage(FSlateColorBrush(FLinearColor(.1,.1,.12))).SetFillImage(FSlateColorBrush(FLinearColor::White));
    FootRows->AddSlot().AutoHeight().Padding(0,0,0,8)
        [SNew(STextBlock).Text(FText::FromString(TEXT("ПЕШИЕ ПРИЁМЫ"))).Font(CRPresentation::Font("Regular",9)).ColorAndOpacity(FLinearColor(.72,.74,.75))];
    for(uint8 Slot=0;Slot<2;++Slot)
    {
        auto Subject=[Weak]()->ACRDriver*{return Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;};
        auto Remaining=[Subject,Slot](){auto* D=Subject();return D?FMath::Max(0.f,(Slot?(D->HasSideGripSkill()?D->SideGripReadyAt:D->FootWaveReadyAt):D->FootDashReadyAt)-D->Time()):0.f;};
        FootRows->AddSlot().AutoHeight().Padding(0,Slot?8:0,0,0)
        [CRMenuStyle::Panel(SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [SNew(SCRAbilityIcon).Kind_Lambda([Subject,Slot](){auto* D=Subject();return Slot?(D&&D->HasSideGripSkill()?ECRPickupKind::Magnet:ECRPickupKind::Shockwave):ECRPickupKind::Jump;})]
                +SHorizontalBox::Slot().FillWidth(1).Padding(10,0,0,0).VAlign(VAlign_Center)
                [SNew(SVerticalBox)
                    +SVerticalBox::Slot().AutoHeight()
                    [SNew(STextBlock).Text_Lambda([Subject,Slot](){auto* D=Subject();return FText::FromString(Slot?(D&&D->HasSideGripSkill()?TEXT("ЗАЦЕП"):TEXT("УДАРНАЯ ВОЛНА")):TEXT("ОТСКОК"));}).Font(CRPresentation::Font("Regular",12)).ColorAndOpacity(FLinearColor(.94,.92,.88))]
                    +SVerticalBox::Slot().AutoHeight().Padding(0,3,0,4)
                    [SNew(STextBlock).Font(CRPresentation::Font("Regular",10)).ColorAndOpacity(FLinearColor(.85,.65,.7))
                        .Text_Lambda([Subject,Remaining,Slot](){auto* D=Subject();if(Slot&&D&&D->SideGrip.Car)return FText::FromString(FString::Printf(TEXT("F — СПРЫГНУТЬ · %.1f С"),FMath::Max(0.f,D->SideGrip.Until-D->Time())));if(D&&D->Time()<D->StaggerUntil)return FText::FromString(TEXT("ОГЛУШЕНИЕ"));if(Slot&&D&&D->HasSideGripSkill()&&Remaining()<=0)return FText::FromString(TEXT("F · СБОКУ ЛЮБОЙ ЦЕЛОЙ МАШИНЫ"));const float T=Remaining();return FText::FromString(T>0?FString::Printf(TEXT("%.1f С"),T):FString(TEXT("ГОТОВО")));})]
                    +SVerticalBox::Slot().AutoHeight()
                    [SNew(SBox).HeightOverride(3)[SNew(SProgressBar).Style(&FootBar).Percent_Lambda([Remaining,Slot,Subject](){auto* D=Subject();return TOptional<float>(1-FMath::Clamp(Remaining()/(Slot?(D&&D->HasSideGripSkill()?6.f:8.f):3.f),0.f,1.f));}).FillColorAndOpacity(FLinearColor(.57,.18,.29))]]
                    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0,5,0,0)[CRCinematicHUD::Key(Slot?TEXT("F"):TEXT("Alt"))]
                ]
            ,FMargin(10,6))
        ];
    }
    // Critical failure deliberately has no timer or instructional banner.
    auto Context=SNew(SVerticalBox)
        +SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return D&&D->Vehicle?EVisibility::Visible:EVisibility::Collapsed;})[Rows]]
        +SVerticalBox::Slot().AutoHeight()[SNew(SBox).Visibility_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return D&&!D->Vehicle?EVisibility::Visible:EVisibility::Collapsed;})[FootRows]];
    return SNew(SBox).WidthOverride(314).Visibility_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return D&&!D->bDead?EVisibility::HitTestInvisible:EVisibility::Collapsed;})[Context];
}
