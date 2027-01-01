#include "CRGame.h"
#include "CRConceptMainMenu.h"
#include "CRMenuStyle.h"
#include "Engine/GameViewportClient.h"
#include "Kismet/GameplayStatics.h"
#include "Layout/Children.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"

namespace
{
    const FLinearColor MatchPanel(.020f,.014f,.017f,.92f);
    const FLinearColor MatchBorder(.42f,.12f,.17f);
    const FLinearColor MatchHeader(.125f,.031f,.047f);
    const FLinearColor MatchCream(.98f,.88f,.73f);
    const FLinearColor MatchGold(.98f,.65f,.23f);

    TSharedRef<STextBlock> MatchTitle(const TCHAR* Text, int32 FontSize)
    {
        return SNew(STextBlock)
            .Text(FText::FromString(Text))
            .Font(CRConceptMainMenu::DisplayFont(FontSize))
            .ColorAndOpacity(MatchCream);
    }

    TSharedRef<SWidget> KeyCap(const TCHAR* Key)
    {
        static const FSlateRoundedBoxBrush Frame(FLinearColor(.045f,.033f,.030f),0.f,FLinearColor(.49f,.43f,.37f),1.25f);
        return SNew(SBox).MinDesiredWidth(38)
        [
            SNew(SBorder).BorderImage(&Frame).Padding(FMargin(7,2)).HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(STextBlock).Text(FText::FromString(Key)).Font(FCoreStyle::GetDefaultFontStyle("Bold",16)).ColorAndOpacity(MatchCream)
            ]
        ];
    }

    TSharedRef<SWidget> ControlRow(std::initializer_list<const TCHAR*> Keys, const TCHAR* Label)
    {
        auto Caps=SNew(SHorizontalBox);
        for(const TCHAR* Key:Keys)
            Caps->AddSlot().AutoWidth().Padding(0,0,5,0)[KeyCap(Key)];
        return SNew(SVerticalBox)
            +SVerticalBox::Slot().FillHeight(1)
            [
                SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                    SNew(SBox).WidthOverride(179)[Caps]
                ]
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
                [
                    SNew(STextBlock).Text(FText::FromString(FString(TEXT("—  "))+Label))
                        .Font(FCoreStyle::GetDefaultFontStyle("Regular",19)).ColorAndOpacity(MatchCream)
                ]
            ]
            +SVerticalBox::Slot().AutoHeight()
            [
                SNew(SBox).HeightOverride(1)
                [
                    SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                        .BorderBackgroundColor(FLinearColor(.28f,.18f,.17f,.48f))
                ]
            ];
    }

    TSharedRef<SWidget> MatchControls(bool bDriving, bool bExpanded)
    {
        auto Rows=SNew(SVerticalBox);
        auto Add=[&](std::initializer_list<const TCHAR*> Keys,const TCHAR* Label)
        {
            Rows->AddSlot().FillHeight(1)[ControlRow(Keys,Label)];
        };
        if(bDriving)
        {
            Add({TEXT("W"),TEXT("S")},TEXT("Газ / тормоз"));
            Add({TEXT("A"),TEXT("D")},TEXT("Поворот"));
            Add({TEXT("Пробел")},TEXT("Ручник"));
            Add({TEXT("C")},TEXT("Центр камеры"));
            Add({TEXT("V"),TEXT("RS / R3")},TEXT("Вид назад (держ.)"));
            Add({TEXT("E")},TEXT("Выйти"));
            Add({TEXT("T")},TEXT("Поставить на колёса"));
            Add({TEXT("ЛКМ"),TEXT("ПКМ"),TEXT("Q")},TEXT("Способности"));
        }
        else
        {
            Add({TEXT("WASD")},TEXT("Движение"));
            Add({TEXT("Shift")},TEXT("Бег"));
            Add({TEXT("Пробел")},TEXT("Прыжок"));
            Add({TEXT("E")},TEXT("Сесть в машину"));
            Add({TEXT("Alt")},TEXT("Отскок"));
            Add({TEXT("F")},TEXT("Пеший приём"));
            Add({TEXT("ЛКМ")},TEXT("Подойти к машине"));
        }
        if(bExpanded)
        {
            Add({TEXT("Колесо")},TEXT("Дистанция камеры"));
            Add({TEXT("Tab")},TEXT("Участники"));
        }
        return Rows;
    }

#if !UE_BUILD_SHIPPING
    bool HasMatchMenuLabel(const TSharedRef<SWidget>& Widget,const TCHAR* Label)
    {
        if(Widget->GetTypeAsString()==TEXT("STextBlock"))
            return StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString().Equals(Label,ESearchCase::IgnoreCase);
        FChildren* Children=Widget->GetChildren();
        for(int32 Index=0;Index<Children->Num();++Index)
            if(HasMatchMenuLabel(Children->GetChildAt(Index),Label))return true;
        return false;
    }

    TSharedPtr<SButton> FindMatchMenuButton(const TSharedRef<SWidget>& Widget,const TCHAR* Label)
    {
        if(Widget->GetTypeAsString()==TEXT("SButton")&&HasMatchMenuLabel(Widget,Label))
            return StaticCastSharedRef<SButton>(Widget);
        FChildren* Children=Widget->GetChildren();
        for(int32 Index=0;Index<Children->Num();++Index)
            if(auto Found=FindMatchMenuButton(Children->GetChildAt(Index),Label))return Found;
        return nullptr;
    }
#endif
}

void ACRController::RefreshMatchMenu()
{
    UGameViewportClient* Viewport=GetWorld()->GetGameViewport();
    if(!Viewport)return;
    if(Menu.IsValid())Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
    Menu=BuildMatchMenu();
    Viewport->AddViewportWidgetContent(Menu.ToSharedRef(),20);
    bUICursor=false;
    ApplyCameraInputMode();
}

void ACRController::OpenMatchSettings()
{
    if(MatchMenuPage!=EMatchMenuPage::Settings)
    {
        SettingsDraft=CRPresentation::Current();
        SettingsDraft.ReadDisplay();
    }
    MatchMenuPage=EMatchMenuPage::Settings;
    Message.Empty();
    RefreshMatchMenu();
}

void ACRController::CloseMatchSubpage()
{
    MatchMenuPage=EMatchMenuPage::Actions;
    if(bConfirmDisplay)RevertDisplaySettings();
    Message.Empty();
    RefreshMatchMenu();
}

TSharedRef<SWidget> ACRController::BuildMatchMenu()
{
    const TWeakObjectPtr<ACRController> Weak(this);
    const bool bSettings=MatchMenuPage==EMatchMenuPage::Settings;
    const bool bRoster=MatchMenuPage==EMatchMenuPage::Roster;
    const bool bConfirmLeave=MatchMenuPage==EMatchMenuPage::Leave;
    const bool bExpandedControls=MatchMenuPage==EMatchMenuPage::Controls;
    auto Canvas=SNew(SConstraintCanvas);
    int32 Layer=0;
    auto Place=[&](float X,float Y,float Width,float Height,TSharedRef<SWidget> Widget)
    {
        Canvas->AddSlot().Offset(FMargin(X,Y,Width,Height)).Alignment(FVector2D::ZeroVector).ZOrder(Layer++)[Widget];
    };
    auto Panel=[&](float X,float Y,float Width,float Height,FLinearColor Fill)
    {
        Place(X,Y,Width,Height,SNew(SCRConceptPlate).Fill(Fill).Edge(MatchBorder).Visibility(EVisibility::HitTestInvisible));
    };
    auto Action=[&](float X,float Y,float Width,float Height,const TCHAR* Label,TFunction<void()> Click,bool bPrimary=false,int32 FontSize=34)
    {
        Place(X,Y,Width,Height,CRConceptMainMenu::Action(Label,MoveTemp(Click),bPrimary,FontSize));
    };
    auto Status=[&](float X,float Y,float Width)
    {
        Place(X,Y,Width,40,SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",19)).ColorAndOpacity(MatchGold)
            .Text_Lambda([Weak](){return FText::FromString(Weak.IsValid()?Weak->Message:FString());}));
    };

    if(bSettings)
    {
        using CRConceptMainMenu::AnimatedAction;
        Place(220,72,1480,908,SNew(CRConceptMainMenu::SMenuPanel).Visibility(EVisibility::HitTestInvisible));
        Place(276,106,1320,57,MatchTitle(TEXT("НАСТРОЙКИ"),45));
        Place(276,185,1368,677,BuildSettingsPanel());
        Place(276,895,210,58,AnimatedAction(TEXT("НАЗАД"),[Weak](){if(Weak.IsValid())Weak->ToggleMenu();},24,22.f));
        Status(510,908,595);
        if(!bConfirmDisplay)
        {
            Place(1124,895,235,58,AnimatedAction(TEXT("СБРОСИТЬ"),[Weak]()
            {
                if(!Weak.IsValid())return;
                const FIntPoint Resolution=Weak->SettingsDraft.Resolution;
                const int32 WindowMode=Weak->SettingsDraft.WindowMode;
                Weak->SettingsDraft=FCRMenuPreferences();
                Weak->SettingsDraft.Resolution=Resolution;
                Weak->SettingsDraft.WindowMode=WindowMode;
                Weak->OpenMatchSettings();
            },24,22.f));
            Place(1371,895,273,58,AnimatedAction(TEXT("ПРИМЕНИТЬ"),[Weak](){if(Weak.IsValid())Weak->ApplyMenuSettings();},24,22.f,true));
        }
    }
    else if(bRoster)
    {
        Place(380,118,1160,823,SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[BuildMatchRoster()]);
    }
    else
    {
        auto MatchActions=Canvas;
        if(bConfirmLeave)
        {
            MatchActions=SNew(SConstraintCanvas);
            Place(0,0,1920,1080,SNew(SBox).Visibility(EVisibility::HitTestInvisible)[MatchActions]);
            Swap(Canvas,MatchActions);
        }
        constexpr float ActionsX=145.f,ActionsWidth=736.f,ActionsInset=58.f;
        constexpr float ButtonX=ActionsX+ActionsInset,ButtonWidth=ActionsWidth-2.f*ActionsInset;
        constexpr float ButtonHeight=74.f,ButtonStep=89.f,FirstButtonY=374.f;
        Panel(ActionsX,230,ActionsWidth,600,MatchPanel);
        Panel(ActionsX,230,ActionsWidth,74,MatchHeader);
        Place(ButtonX,237,ButtonWidth,61,MatchTitle(TEXT("МЕНЮ МАТЧА"),51));
        Place(ButtonX,320,ButtonWidth,41,SNew(STextBlock).Text(FText::FromString(TEXT("Матч продолжается")))
            .Font(CRConceptMainMenu::DisplayFont(25)).ColorAndOpacity(MatchGold));
        Action(ButtonX,FirstButtonY,ButtonWidth,ButtonHeight,TEXT("ПРОДОЛЖИТЬ"),[Weak](){if(Weak.IsValid())Weak->HideMenu();},!bExpandedControls);
        Action(ButtonX,FirstButtonY+ButtonStep,ButtonWidth,ButtonHeight,TEXT("НАСТРОЙКИ"),[Weak](){if(Weak.IsValid())Weak->OpenMatchSettings();});
        Action(ButtonX,FirstButtonY+2.f*ButtonStep,ButtonWidth,ButtonHeight,TEXT("УПРАВЛЕНИЕ"),[Weak]()
        {
            if(!Weak.IsValid())return;
            Weak->MatchMenuPage=Weak->MatchMenuPage==EMatchMenuPage::Controls?EMatchMenuPage::Actions:EMatchMenuPage::Controls;
            Weak->RefreshMatchMenu();
        },bExpandedControls);
        Action(ButtonX,FirstButtonY+3.f*ButtonStep,ButtonWidth,ButtonHeight,TEXT("ИГРОКИ"),[Weak]()
        {
            if(!Weak.IsValid())return;
            Weak->MatchMenuPage=EMatchMenuPage::Roster;
            Weak->RefreshMatchMenu();
        });
        Action(ButtonX,FirstButtonY+4.f*ButtonStep,ButtonWidth,ButtonHeight,TEXT("ПОКИНУТЬ МАТЧ"),[Weak]()
        {
            if(!Weak.IsValid())return;
            Weak->MatchMenuPage=EMatchMenuPage::Leave;
            Weak->RefreshMatchMenu();
        });
        Status(ButtonX,839,ButtonWidth);

        constexpr float ControlsX=1100.f,ControlsWidth=539.f,ControlsInset=60.f;
        constexpr float ControlsContent=ControlsWidth-2.f*ControlsInset;
        const float ControlsHeight=bExpandedControls?524.f:490.f;
        Panel(ControlsX,270,ControlsWidth,ControlsHeight,MatchPanel);
        Panel(ControlsX,270,ControlsWidth,60,MatchHeader);
        auto IsDriving=[Weak]()
        {
            const auto* Driver=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;
            return Driver&&Driver->Vehicle;
        };
        Place(ControlsX+ControlsInset,279,ControlsContent,45,SNew(STextBlock).Font(CRConceptMainMenu::DisplayFont(34)).ColorAndOpacity(MatchCream)
            .Text_Lambda([IsDriving](){return FText::FromString(IsDriving()?TEXT("ЗА РУЛЁМ"):TEXT("ПЕШКОМ"));}));
        const float RowHeight=ControlsHeight-100.f;
        Place(ControlsX+ControlsInset,347,ControlsContent,RowHeight,SNew(SOverlay)
            +SOverlay::Slot()[SNew(SBox).Visibility_Lambda([IsDriving](){return IsDriving()?EVisibility::Visible:EVisibility::Collapsed;})[MatchControls(true,bExpandedControls)]]
            +SOverlay::Slot()[SNew(SBox).Visibility_Lambda([IsDriving](){return IsDriving()?EVisibility::Collapsed:EVisibility::Visible;})[MatchControls(false,bExpandedControls)]]);

        if(bConfirmLeave)
        {
            Swap(Canvas,MatchActions);
            Place(0,0,1920,1080,SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                .BorderBackgroundColor(FLinearColor(.004f,.003f,.004f,.54f)));
            constexpr float DialogX=448.f,DialogWidth=1024.f,DialogInset=72.f,DialogGap=20.f;
            constexpr float DialogContent=DialogWidth-2.f*DialogInset,DialogButton=(DialogContent-DialogGap)*.5f;
            Panel(DialogX,347,DialogWidth,390,MatchPanel);
            Panel(DialogX,347,DialogWidth,96,MatchHeader);
            const auto LeaveTitle=MatchTitle(TEXT("ПОКИНУТЬ МАТЧ?"),51);
            LeaveTitle->SetJustification(ETextJustify::Center);
            Place(DialogX+DialogInset,364,DialogContent,67,LeaveTitle);
            Place(DialogX+DialogInset,483,DialogContent,70,SNew(STextBlock).Text(FText::FromString(TEXT("Вы вернётесь в главное меню.")))
                .Font(CRConceptMainMenu::DisplayFont(36)).ColorAndOpacity(MatchCream).Justification(ETextJustify::Center));
            Action(DialogX+DialogInset,591,DialogButton,90,TEXT("ОСТАТЬСЯ"),[Weak](){if(Weak.IsValid())Weak->CloseMatchSubpage();},true,41);
            Action(DialogX+DialogInset+DialogButton+DialogGap,591,DialogButton,90,TEXT("ПОКИНУТЬ"),[Weak](){if(Weak.IsValid())Weak->GoToMenu();},false,41);
        }
    }

    if(!bSettings)Place(819,985,282,53,SNew(SButton).ButtonStyle(&CRMenuStyle::Outline()).ContentPadding(0)
        .OnClicked_Lambda([Weak](){if(Weak.IsValid())Weak->ToggleMenu();return FReply::Handled();})
        .HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[KeyCap(TEXT("Esc"))]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12,0,0,0)[MatchTitle(TEXT("—  Назад"),23)]]);
    return SNew(SOverlay)
        +SOverlay::Slot()
        [
            SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                .BorderBackgroundColor(FLinearColor(.006f,.003f,.007f,.31f))
        ]
        +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
            [
                SNew(SBox).WidthOverride(1920).HeightOverride(1080)[Canvas]
            ]
        ];
}

void ACRController::MatchMenuQATick()
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRMatchMenuQA")))return;
    static int32 Stage=0;
    static float At=0.f;
    static float OpenServerTime=0.f;
    const float Now=GetWorld()->GetTimeSeconds();
    const ACRGameState* State=GetWorld()->GetGameState<ACRGameState>();
    auto Fail=[&](const TCHAR* Reason)
    {
        UE_LOG(LogTemp,Error,TEXT("CR_MATCH_MENU_FAIL stage=%d %s"),Stage,Reason);
        FPlatformMisc::RequestExitWithStatus(false,1);
        Stage=-1;
    };
    auto Click=[&](const TCHAR* Label)
    {
        const auto Button=Menu.IsValid()?FindMatchMenuButton(Menu.ToSharedRef(),Label):nullptr;
        if(!Button.IsValid()){Fail(Label);return false;}
        Button->SimulateClick();
        return true;
    };
    if(Stage==0&&!bMenuMap&&HUD.IsValid()&&State&&State->EndTime>State->GetServerWorldTimeSeconds()&&Now>5.f)
    {
        ConsoleCommand(TEXT("DisableAllScreenMessages"));
        if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
        ToggleMenu();
        if(!Menu.IsValid()||UGameplayStatics::IsGamePaused(this)||!bShowMouseCursor)
        {
            Fail(TEXT("Could not open a live match overlay"));
            return;
        }
        Stage=1;
        At=Now;
        OpenServerTime=State->GetServerWorldTimeSeconds();
    }
    if(Stage==1&&Now>At+.6f)
    {
        if(!State||State->GetServerWorldTimeSeconds()<=OpenServerTime+.4f||!HUD.IsValid())
        {
            Fail(TEXT("Match timer or HUD stopped while the overlay was open"));
            return;
        }
        FString Output=FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),TEXT("arena-match-menu.png"));
        FParse::Value(FCommandLine::Get(),TEXT("CRMatchMenuQAOutput="),Output);
        FScreenshotRequest::RequestScreenshot(Output,true,false);
        Stage=2;
        At=Now;
    }
    if(Stage==2&&Now>At+.4f)
    {
        if(!Click(TEXT("УПРАВЛЕНИЕ")))return;
        if(MatchMenuPage!=EMatchMenuPage::Controls){Fail(TEXT("Controls did not open"));return;}
        ToggleMenu();
        if(MatchMenuPage!=EMatchMenuPage::Actions||!Menu.IsValid()){Fail(TEXT("Escape did not return to match actions"));return;}
        if(!Click(TEXT("НАСТРОЙКИ")))return;
        if(MatchMenuPage!=EMatchMenuPage::Settings){Fail(TEXT("Settings did not open"));return;}
        if(!Click(TEXT("ЗВУК")))return;
        if(SettingsTab!=2||MatchMenuPage!=EMatchMenuPage::Settings){Fail(TEXT("Settings tab did not switch"));return;}
        ToggleMenu();
        if(MatchMenuPage!=EMatchMenuPage::Actions||!Menu.IsValid()){Fail(TEXT("Escape did not close settings"));return;}
        if(!Click(TEXT("ИГРОКИ")))return;
        if(MatchMenuPage!=EMatchMenuPage::Roster){Fail(TEXT("Players did not open"));return;}
        ToggleMenu();
        if(MatchMenuPage!=EMatchMenuPage::Actions||!Menu.IsValid()){Fail(TEXT("Escape did not close players"));return;}
        if(!Click(TEXT("ПОКИНУТЬ МАТЧ")))return;
        if(MatchMenuPage!=EMatchMenuPage::Leave){Fail(TEXT("Leave confirmation did not open"));return;}
        if(!Click(TEXT("ОСТАТЬСЯ")))return;
        if(MatchMenuPage!=EMatchMenuPage::Actions||!Menu.IsValid()){Fail(TEXT("Cancel did not return to the match menu"));return;}
        if(!Click(TEXT("ПРОДОЛЖИТЬ")))return;
        if(Menu.IsValid()||!HUD.IsValid()||bShowMouseCursor){Fail(TEXT("Resume did not restore game input and HUD"));return;}
        ToggleMenu();
        if(!Click(TEXT("ПОКИНУТЬ МАТЧ")))return;
        Stage=3;
        Click(TEXT("ПОКИНУТЬ"));
    }
    if(Stage==3&&bMenuMap&&Menu.IsValid())
    {
        UE_LOG(LogTemp,Display,TEXT("CR_MATCH_MENU_OK live timer, controls, players, settings tab, escape, resume, leave confirm and cancel"));
        Stage=-1;
        FPlatformMisc::RequestExitWithStatus(false,0);
    }
    if(Stage>=0&&Now>35.f)Fail(TEXT("Timed out"));
#endif
}
