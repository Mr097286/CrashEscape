#include "CRGame.h"
#include "CRTrio.h"
#include "CRConceptMainMenu.h"
#include "CRDriveProfiles.h"
#include "Widgets/SBoxPanel.h"

namespace
{
    const FLinearColor RosterCyan(.08f,.85f,.90f);
    const FLinearColor RosterMuted(.59f,.49f,.43f);

    TSharedRef<STextBlock> RosterLabel(const TCHAR* Value,int32 Size,FLinearColor Color=CRConceptMainMenu::Cream)
    {
        return SNew(STextBlock).Text(FText::FromString(Value)).Font(CRConceptMainMenu::DisplayFont(Size))
            .ColorAndOpacity(Color).OverflowPolicy(ETextOverflowPolicy::Ellipsis);
    }

    TSharedRef<SWidget> RosterCells(TSharedRef<SWidget> Player,TSharedRef<SWidget> Car,TSharedRef<SWidget> Ping,TSharedRef<SWidget> State)
    {
        return SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1.2f).VAlign(VAlign_Center).Padding(0,0,20,0)[Player]
            +SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(0,0,20,0)[Car]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(147)[Ping]]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(156)[State]];
    }
}

void ACRController::RosterPressed(){if(!bMenuMap&&!Menu.IsValid())bRosterHeld=true;}
void ACRController::RosterReleased(){bRosterHeld=false;}

TSharedRef<SWidget> ACRController::BuildMatchRoster()
{
    const TWeakObjectPtr<ACRController> PC(this);
    const auto State=[PC](){return PC.IsValid()?PC->GetWorld()->GetGameState<ACRGameState>():nullptr;};
    const auto Row=[State](int32 Index)->const FCRMatchParticipant&
    {
        static const FCRMatchParticipant Empty;
        const auto* Snapshot=State();
        return Snapshot&&Snapshot->MatchRoster.IsValidIndex(Index)?Snapshot->MatchRoster[Index]:Empty;
    };
    constexpr float RowInset=48.f,CellInset=28.f;
    const auto Panel=SNew(SVerticalBox);
    Panel->AddSlot().AutoHeight()
    [SNew(SBox).HeightOverride(70)
        [SNew(SOverlay)
            +SOverlay::Slot()[SNew(SCRConceptPlate).Fill(FLinearColor(.16f,.029f,.042f))]
            +SOverlay::Slot().Padding(RowInset+CellInset,0).VAlign(VAlign_Center)
            [SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                [SNew(STextBlock).Font(CRConceptMainMenu::DisplayFont(41)).ColorAndOpacity(CRConceptMainMenu::Cream)
                    .Text_Lambda([State]()
                    {
                        const auto* Snapshot=State();
                        return FText::FromString(FString::Printf(TEXT("ИГРОКИ  %d / %d"),Snapshot?Snapshot->MatchRoster.Num():0,Snapshot&&CRTrio::Active(Snapshot->GetWorld())?CRTrio::Players:CRMatchRoster::Capacity));
                    })]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[RosterLabel(TEXT("Матч продолжается"),22,CRConceptMainMenu::Gold)]]]];
    Panel->AddSlot().AutoHeight().Padding(RowInset,12,RowInset,4)
    [SNew(SBox).HeightOverride(42)
        [SNew(SOverlay)
            +SOverlay::Slot()[SNew(SCRConceptPlate).Fill(FLinearColor(.083f,.020f,.027f,.94f))]
            +SOverlay::Slot().Padding(CellInset,0)
            [RosterCells(RosterLabel(TEXT("ИГРОК"),21),RosterLabel(TEXT("МАШИНА"),21),
                RosterLabel(TEXT("ПИНГ"),21),RosterLabel(TEXT("СОСТОЯНИЕ"),19))]]];
    for(int32 I=0;I<CRMatchRoster::Capacity;++I)
    {
        const auto Own=[PC,Row,I](){const auto* Driver=PC.IsValid()?Cast<ACRDriver>(PC->GetPawn()):nullptr;return Driver&&Driver->MinimapId==Row(I).Id;};
        const auto PlayerLabel=RosterLabel(TEXT(""),20);
        PlayerLabel->SetText(TAttribute<FText>::CreateLambda([Row,Own,I]()
        {
            const auto& R=Row(I);
            return FText::FromString(R.Name+(Own()?TEXT("  ·  ВЫ"):R.bReplacement?TEXT("  ·  ЗАМЕНА"):R.bBot?TEXT("  ·  БОТ"):TEXT("")));
        }));
        PlayerLabel->SetColorAndOpacity(TAttribute<FSlateColor>::CreateLambda([Own]() {return FSlateColor(Own()?RosterCyan:CRConceptMainMenu::Cream);}));
        const auto Car=RosterLabel(TEXT(""),20);
        Car->SetText(TAttribute<FText>::CreateLambda([Row,I]()
        {
            const auto& R=Row(I);
            return FText::FromString(R.bInVehicle&&R.VehicleKind!=INDEX_NONE?CRDriveProfiles::Name(ECRVehicleKind(R.VehicleKind)):TEXT("—"));
        }));
        const auto Ping=RosterLabel(TEXT(""),20);
        Ping->SetText(TAttribute<FText>::CreateLambda([Row,I]()
        {
            const int32 Ms=Row(I).PingMilliseconds;
            return FText::FromString(Ms>=0?FString::Printf(TEXT("%d мс"),Ms):FString(TEXT("—")));
        }));
        const auto Condition=RosterLabel(TEXT(""),19,RosterMuted);
        Condition->SetText(TAttribute<FText>::CreateLambda([Row,I]()
        {
            const auto& R=Row(I);
            return FText::FromString(!R.bConnected?TEXT("Отключился"):!R.bAlive?TEXT("Выбыл"):R.bInVehicle?TEXT("В машине"):TEXT("Пешком"));
        }));
        Panel->AddSlot().AutoHeight().Padding(RowInset,0)
        [SNew(SBox).HeightOverride(39)
            .Visibility_Lambda([Row,I](){return Row(I).Id?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
            [SNew(SOverlay)
                +SOverlay::Slot()[SNew(SCRConceptPlate)
                    .Fill_Lambda([Own](){return Own()?FLinearColor(.016f,.104f,.107f,.92f):FLinearColor::Transparent;})
                    .Edge_Lambda([Own](){return Own()?RosterCyan:FLinearColor::Transparent;})]
                +SOverlay::Slot().Padding(CellInset,0)[RosterCells(PlayerLabel,Car,Ping,Condition)]
                +SOverlay::Slot().VAlign(VAlign_Bottom).Padding(CellInset,0)
                [SNew(SBox).HeightOverride(1)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                    .BorderBackgroundColor(FLinearColor(.27f,.18f,.16f,.55f)).Padding(0)]]]];
    }
    Panel->AddSlot().AutoHeight().Padding(0,14,0,17).HAlign(HAlign_Center)
    [RosterLabel(TEXT("Tab  ·  Список игроков"),15,RosterMuted)];
    return SNew(SBox).WidthOverride(1260)
    [SNew(SOverlay)
        +SOverlay::Slot()[SNew(SCRConceptPlate).Fill(FLinearColor(.019f,.013f,.016f,.97f))]
        +SOverlay::Slot()[Panel]];
}
