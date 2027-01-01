#include "CRConceptMainMenu.h"
#include "CRConceptMenuArt.h"
#include "Foundry/CRFoundryProgress.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"

namespace CRConceptMainMenu
{
namespace
{
    // One selection is shared by the mouse, arrow keys and gamepad.
    class SPosterHome final : public SCompoundWidget
    {
    public:
        SLATE_BEGIN_ARGS(SPosterHome) {}
        SLATE_END_ARGS()
        bool SupportsKeyboardFocus() const override { return true; }
        void Construct(const FArguments&,TSharedRef<SWidget> Backdrop,TArray<TFunction<void()>> Commands)
        {
            static const TCHAR* Names[]={TEXT("ИГРАТЬ"),TEXT("ГАРАЖ"),TEXT("ПИЛОТЫ"),TEXT("НАСТРОЙКИ"),TEXT("ОБ ИГРЕ"),TEXT("ВЫХОД")};
            auto Canvas=SNew(SConstraintCanvas);
            auto Place=[&](float X,float Y,float W,float H,TSharedRef<SWidget> Widget)
            {
                Canvas->AddSlot().Offset(FMargin(X,Y,W,H)).Alignment(FVector2D::ZeroVector)[Widget];
            };
            Place(0,0,570,900,CRConceptMenuArt::Layer(TEXT("Rail")));
            Place(0,0,530,311,CRConceptMenuArt::Layer(TEXT("Title")));
            TWeakPtr<SPosterHome> Self=SharedThis(this);
            Actions=MoveTemp(Commands);
            for(int32 I=0;I<UE_ARRAY_COUNT(Names);++I)
            {
                auto Select=FSimpleDelegate::CreateLambda([Self,I](){if(auto W=Self.Pin())W->SetChoice(I);});
                auto Button=MakeActionButton(Actions[I],Select,Select);
                Buttons.Add(Button);
                auto Active=[Self,I](){auto W=Self.Pin();return W&&W->Choice==I;};
                auto TextFont=DisplayFont(I==5?19:25);
                TextFont.LetterSpacing=32;
                Button->SetContent(SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
                  +SOverlay::Slot().Padding(0,-8)[SNew(SImage).Image(CRConceptMenuArt::PosterBrush(TEXT("Paint")))
                    .ColorAndOpacity_Lambda([Active](){return Active()?FLinearColor::White:FLinearColor::Transparent;})]
                  +SOverlay::Slot().VAlign(VAlign_Center).Padding(60,0,12,0)
                  [SNew(STextBlock).Text(FText::FromString(Names[I])).Font(TextFont)
                    .ColorAndOpacity_Lambda([Active](){return Active()?Ink:Cream;})
                    .ShadowOffset(FVector2D(0,2)).ShadowColorAndOpacity_Lambda([Active](){return Active()?FLinearColor::Transparent:FLinearColor(.006f,.003f,.01f,.75f);})]);
                // Keep the entire highlighted mark clickable, without overlapping adjacent rows.
                Place(47,316.f+I*75.f+(I==5?8.f:0.f),432,71,Button);
            }
            const auto Balance=CRFoundryProgress::Balance();
            FSlateFontInfo Caption=FCoreStyle::GetDefaultFontStyle("Bold",12);
            Caption.LetterSpacing=115;
            auto Wallet=SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
              +SOverlay::Slot()[SNew(SCRConceptPlate).Fill(FLinearColor(.004f,.007f,.017f,.86f)).Edge(FLinearColor::Transparent)]
              +SOverlay::Slot().VAlign(VAlign_Center).HAlign(HAlign_Center).Padding(25,11)
              [SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [SNew(STextBlock).Text(FText::FromString(TEXT("БАЛАНС"))).Font(Caption).ColorAndOpacity(Cream)]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16,0,0,0)
                [SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%d очк."),Balance))).Font(DisplayFont(19)).ColorAndOpacity(Gold)]];
            ChildSlot[SNew(SOverlay)
                +SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill).Clipping(EWidgetClipping::ClipToBounds)
                    [SNew(SBox).WidthOverride(1600).HeightOverride(900)[Backdrop]]]
                +SOverlay::Slot()[CRConceptMenuArt::Layer(TEXT("Shade"))]
                +SOverlay::Slot()
                    [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).HAlign(HAlign_Left)
                        [SNew(SBox).WidthOverride(1100).HeightOverride(900)[Canvas]]]
                +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0,0,29,25)
                    [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)[Wallet]]];
        }
        FReply OnPreviewKeyDown(const FGeometry& G,const FKeyEvent& K) override
        {
            const FKey Key=K.GetKey();
            if(Key==EKeys::Down||Key==EKeys::Gamepad_DPad_Down||Key==EKeys::Up||Key==EKeys::Gamepad_DPad_Up)
            {
                const int32 D=Key==EKeys::Down||Key==EKeys::Gamepad_DPad_Down?1:-1;
                SetChoice((Choice+D+Buttons.Num())%Buttons.Num());
                CRPosterFoley::Navigate(SharedThis(this));
                return FReply::Handled().SetUserFocus(SharedThis(this),EFocusCause::Navigation);
            }
            if(Key==EKeys::Enter||Key==EKeys::Gamepad_FaceButton_Bottom)
            {
                if(!K.IsRepeat()&&Buttons.IsValidIndex(Choice)&&Buttons[Choice]->IsEnabled())
                {
                    // SimulateClick is editor/development only.
                    CRPosterFoley::Press();
                    Actions[Choice]();
                }
                return FReply::Handled();
            }
            return SCompoundWidget::OnPreviewKeyDown(G,K);
        }
    private:
        void SetChoice(int32 Index)
        {
            if(Choice==Index)return;
            Choice=Index;
            Invalidate(EInvalidateWidgetReason::Paint);
        }
        int32 Choice=0;
        TArray<TSharedRef<SButton>> Buttons;
        TArray<TFunction<void()>> Actions;
    };
}

TSharedRef<SWidget> Build(TSharedRef<SWidget> Backdrop,TFunction<void()> Play,TFunction<void()> Garage,
    TFunction<void()> Pilots,TFunction<void()> Settings,TFunction<void()> About,TFunction<void()> Exit)
{
    TArray<TFunction<void()>> Commands;
    Commands.Add(MoveTemp(Play));Commands.Add(MoveTemp(Garage));Commands.Add(MoveTemp(Pilots));
    Commands.Add(MoveTemp(Settings));Commands.Add(MoveTemp(About));Commands.Add(MoveTemp(Exit));
    return SNew(SPosterHome,Backdrop,MoveTemp(Commands));
}
}

