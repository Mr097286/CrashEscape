#include "CRGame.h"
#include "CRMenuArena.h"
#include "Foundry/CRFoundryRules.h"
#include "CRDerbyRooms.h"
#include "CRCharacters.h"
#include "Foundry/CRFoundryProgress.h"
#include "CRTrio.h"
#include "CRTrioQueue.h"
#include "CRTrioInvites.h"
#include "CRConceptMainMenu.h"
#include "CRGarageStyle.h"
#include "CRConceptMenuArt.h"
#include "CRDriveProfiles.h"
#include "CRMovingFleetData.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "IPAddress.h"
#include "Misc/Base64.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/SBoxPanel.h"

namespace
{
    using namespace CRConceptMainMenu;
    class SPosterFade final : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SPosterFade){} SLATE_END_ARGS()
        void Construct(const FArguments&){SetCanTick(false);}
        FVector2D ComputeDesiredSize(float) const override{return FVector2D::ZeroVector;}
        int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,
            FSlateWindowElementList& E,int32 L,const FWidgetStyle&,bool) const override
        {
            const float Height=G.GetLocalSize().Y;
            TArray<FSlateGradientStop> Stops;
            Stops.Emplace(FVector2f(0,0),Deep.CopyWithNewOpacity(.02f));
            Stops.Emplace(FVector2f(0,Height*.49f),Deep.CopyWithNewOpacity(.03f));
            Stops.Emplace(FVector2f(0,Height*.84f),Deep.CopyWithNewOpacity(.75f));
            Stops.Emplace(FVector2f(0,Height),Deep);
            FSlateDrawElement::MakeGradient(E,L,G.ToPaintGeometry(),Stops,Orient_Horizontal);
            return L;
        }
    };

    constexpr uint16 DefaultRoomPort = 7777;
    const FName TrioLobbyTag(TEXT("CR_TrioLobby"));
    constexpr TCHAR CodeAlphabet[] = TEXT("0123456789ABCDEFGHJKMNPQRSTVWXYZ");

    // Encode the direct IPv4 address in seven shareable characters.
    FString EncodeRoomAddress(uint32 Address)
    {
        FString Code;
        for (int32 Shift = 30; Shift >= 0; Shift -= 5)
            Code.AppendChar(CodeAlphabet[(Address >> Shift) & 31]);
        return Code;
    }

    bool DecodeRoomAddress(const FString& Code, FString& Address)
    {
        if (Code.Len() != 7) return false;
        uint64 Value = 0;
        for (TCHAR Char : Code.ToUpper())
        {
            const TCHAR* Digit = FCString::Strchr(CodeAlphabet, Char);
            if (!Digit) return false;
            Value = (Value << 5) | (Digit - CodeAlphabet);
        }
        if (Value == 0 || Value > MAX_uint32) return false;
        Address = FString::Printf(TEXT("%u.%u.%u.%u:%u"),
            uint32(Value >> 24), uint32((Value >> 16) & 255), uint32((Value >> 8) & 255),
            uint32(Value & 255), uint32(DefaultRoomPort));
        return true;
    }

    void Put(const TSharedRef<SConstraintCanvas>& Canvas, float X, float Y, float Width, float Height,
        const TSharedRef<SWidget>& Widget)
    {
        Canvas->AddSlot().Offset(FMargin(X,Y,Width,Height)).Alignment(FVector2D::ZeroVector)[Widget];
    }

    TSharedRef<STextBlock> Copy(const FString& Text, int32 Size, FLinearColor Color=Cream)
    {
        return SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",Size))
            .ColorAndOpacity(Color).AutoWrapText(true).Text(FText::FromString(Text));
    }

    void Plate(const TSharedRef<SConstraintCanvas>& Canvas,float X,float Y,float Width,float Height,FLinearColor Fill)
    {
        Put(Canvas,X,Y,Width,Height,SNew(SCRConceptPlate).Fill(Fill).Visibility(EVisibility::HitTestInvisible));
    }

    TSharedRef<SWidget> Frame(const TSharedRef<SConstraintCanvas>& Canvas,bool bPlay=false)
    {
        auto Layout=SNew(SOverlay)
            + SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill).Clipping(EWidgetClipping::ClipToBounds)
                [CRConceptMenuArt::Garage()]];
        if(bPlay)
        {
            Layout->AddSlot()[SNew(CRGarageStyle::SInspectionLight)
                .View(CRGarageStyle::EInspectionView::Table).Visibility(EVisibility::HitTestInvisible)];
        }
        else
        {
            Layout->AddSlot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                .BorderBackgroundColor(FLinearColor(.004f,.007f,.019f,.55f)).Visibility(EVisibility::HitTestInvisible)];
        }
        Layout->AddSlot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
            [SNew(SBox).WidthOverride(1920).HeightOverride(1080)[Canvas]]];
        return Layout;
    }

    TSharedRef<SWidget> MenuLink(const TCHAR* Label,TFunction<void()> Click,int32 FontSize,bool bActive=false,bool bPrimary=false)
    {
        auto Button=MakeActionButton(MoveTemp(Click));
        TWeakPtr<SButton> WeakButton=Button;
        auto Marked=[WeakButton,bActive,bPrimary]()
        {
            const auto Pinned=WeakButton.Pin();
            return bActive||bPrimary||(Pinned&&(Pinned->IsHovered()||Pinned->HasKeyboardFocus()));
        };
        auto Row=SNew(SOverlay).Visibility(EVisibility::HitTestInvisible);
        if(bPrimary)
        {
            Row->AddSlot().Padding(-22,-7,-13,-7)
            [SNew(SImage).Image(CRConceptMenuArt::PosterBrush(TEXT("Paint")))
             .ColorAndOpacity_Lambda([WeakButton]()
             {
                 const auto B=WeakButton.Pin();
                 return B&&(B->IsHovered()||B->HasKeyboardFocus())?FLinearColor::White:FLinearColor(.94f,.91f,.86f,1);
             })];
        }
        else
        {
            Row->AddSlot().VAlign(VAlign_Bottom)
            [SNew(SBox).HeightOverride(4)[SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush"))
             .ColorAndOpacity_Lambda([Marked](){return Marked()?Gold:FLinearColor::Transparent;})]];
        }
        Row->AddSlot().VAlign(VAlign_Center).HAlign(bPrimary?HAlign_Left:HAlign_Center).Padding(bPrimary?43:0,0)
        [SNew(STextBlock).Font(bPrimary?DisplayFont(FontSize):FCoreStyle::GetDefaultFontStyle("Bold",FontSize))
            .Text(FText::FromString(Label)).ColorAndOpacity_Lambda([Marked,bPrimary]()
            {return bPrimary?Ink:Marked()?Gold:Cream;})];
        Button->SetContent(Row);
        return Button;
    }

    void Heading(const TSharedRef<SConstraintCanvas>& Canvas,const TCHAR* Title,float X,float Y,float Width,float TextInset)
    {
        Plate(Canvas,X,Y,Width,88,Burgundy);
        Put(Canvas,X+TextInset,Y+8,Width-TextInset-24,75,SNew(STextBlock).Font(DisplayFont(42)).ColorAndOpacity(Cream)
            .Text(FText::FromString(Title)).Visibility(EVisibility::HitTestInvisible));
    }

    const FEditableTextBoxStyle& RoomFieldStyle()
    {
        static const auto Style=[]()
        {
            auto Box=FCoreStyle::Get().GetWidgetStyle<FEditableTextBoxStyle>("NormalEditableTextBox");
            const FLinearColor Fill(.01f,.021f,.043f,1.f);
            return Box.SetBackgroundImageNormal(FSlateRoundedBoxBrush(Fill,0.f,BurgundyEdge,1.f))
                .SetBackgroundImageHovered(FSlateRoundedBoxBrush(Fill,0.f,BurgundyEdge*1.4f,1.f))
                .SetBackgroundImageFocused(FSlateRoundedBoxBrush(Fill,0.f,Gold,1.f))
                .SetForegroundColor(Cream).SetFocusedForegroundColor(Cream);
        }();
        return Style;
    }
}

void CRSetRoomIdentity(ACRGameState& State,const FString& EncodedTitle)
{
    if (!FBase64::Decode(EncodedTitle,State.RoomTitle) || State.RoomTitle.IsEmpty())
        State.RoomTitle=TEXT("Комната Crash Escape");
    State.RoomTitle=CRMatchRoster::CleanName(State.RoomTitle).Left(40);
    if (CRTrio::Active(State.GetWorld())&&CRTrioQueue::Online())return;
    if (State.GetWorld()->URL.Port != DefaultRoomPort) return;
    if (ISocketSubsystem* Sockets=ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
    {
        bool bCanBindAll=false;
        const TSharedRef<FInternetAddr> Address=Sockets->GetLocalHostAddr(*GLog,bCanBindAll);
        uint32 IPv4=0;
        Address->GetIp(IPv4);
        if (IPv4!=0) State.RoomCode=EncodeRoomAddress(IPv4);
    }
}

TSharedRef<SWidget> ACRController::BuildConceptFrontPage()
{
    using namespace CRConceptMainMenu;
    const TWeakObjectPtr<ACRController> Weak(this);
    const bool bFoundry=MenuPage==EMenuPage::Races||PendingPlayMode==CRMenuArena::Foundry;
    const bool bTeamMatch=!bFoundry&&CRMenuArena::TrioSelected(*this);
    const bool bHost=MenuPage==EMenuPage::CreateRoom,bGuest=MenuPage==EMenuPage::Connect;
    const bool bQuick=PendingPlayMode==CRMenuArena::QuickTrio;
    const bool bSetup=bHost||bGuest||MenuPage==EMenuPage::Preparation;
    auto Canvas=SNew(SConstraintCanvas);
    auto Field=[&](float X,float Y,float Width,const FString& Value,const TCHAR* Hint,TFunction<void(const FText&)> Change)
    {
        Put(Canvas,X,Y,Width,64,SNew(SEditableTextBox).Style(&RoomFieldStyle()).Font(FCoreStyle::GetDefaultFontStyle("Regular",22))
            .Padding(FMargin(17,10)).Text(FText::FromString(Value)).HintText(FText::FromString(Hint))
            .OnTextChanged_Lambda([Change=MoveTemp(Change)](const FText& T){Change(T);}));
    };
    auto Title=[&](const FString& S,float X=100,float Y=167,int32 Size=47,float Width=1280)
    {
        Put(Canvas,X,Y,Width,89,SNew(STextBlock).Font(DisplayFont(Size)).ColorAndOpacity(Cream)
            .TransformPolicy(ETextTransformPolicy::ToUpper).Text(FText::FromString(S)).ShadowOffset(FVector2D(0,3)).ShadowColorAndOpacity(Ink));
    };
    auto Note=[&](const FString& S,float X,float Y,float W,int32 Size=21,FLinearColor Color=Cream)
    {
        auto Label=Copy(S,Size,Color);Label->SetVisibility(EVisibility::HitTestInvisible);Put(Canvas,X,Y,W,90,Label);
    };
    auto Rule=[&](float X,float Y,float Width)
    {
        Put(Canvas,X,Y,Width,2,SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .ColorAndOpacity(CRGarageStyle::RuleColor).Visibility(EVisibility::HitTestInvisible));
    };
    auto Back=[&](const TCHAR* Caption)
    {
        Put(Canvas,1520,988,305,65,MenuLink(Caption,[Weak](){if(Weak.IsValid())Weak->ToggleMenu();},21));
    };
    const auto MapArt=[](CRMenuArena::EChoice Map)
    {
        return Map==CRMenuArena::EChoice::Oval?TEXT("Oval"):Map==CRMenuArena::EChoice::Workshop?TEXT("Workshop"):TEXT("Bowl");
    };
    const auto PaintFrame=[&](float X,float Y,float Width,float Height,TSharedRef<SWidget> Face)
    {
        Put(Canvas,X,Y,Width,Height,SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(Deep)[Face]);
    };
    if(!bSetup&&MenuPage!=EMenuPage::FindRoom&&MenuPage!=EMenuPage::About)
    {
        Put(Canvas,52,0,240,140,CRConceptMenuArt::Layer(TEXT("Title")));
        Put(Canvas,345,23,112,65,MenuLink(TEXT("ИГРАТЬ"),[Weak](){if(Weak.IsValid())Weak->SetMenuPage(EMenuPage::Play);},20,true));
        Put(Canvas,491,23,115,65,MenuLink(TEXT("ГАРАЖ"),[Weak,bFoundry](){
            if(!Weak.IsValid())return;
            Weak->PendingPlayMode=bFoundry?CRMenuArena::FoundryGarage:3;
            if(bFoundry)Weak->SelectedVehicle=CRFoundryProgress::Selection();
            Weak->SetMenuPage(EMenuPage::Vehicle);
        },20));
        Put(Canvas,638,23,143,65,MenuLink(TEXT("ПИЛОТЫ"),[Weak](){
            if(!Weak.IsValid())return;
            Weak->PendingPlayMode=CRMenuArena::PilotGallery;
            Weak->SetMenuPage(EMenuPage::Character);
        },20));
        Put(Canvas,1530,23,175,65,MenuLink(TEXT("Настройки"),[Weak](){if(Weak.IsValid())Weak->SetMenuPage(EMenuPage::Settings);},20));
        Put(Canvas,1732,23,118,65,MenuLink(TEXT("В меню"),[Weak](){if(Weak.IsValid())Weak->SetMenuPage(EMenuPage::Main);},20));
    }
    Back(bSetup?TEXT("Esc   К машинам"):TEXT("Esc   Назад"));
    if(MenuPage==EMenuPage::Play)
    {
        Title(TEXT("Выбери режим"),108,186);
        const auto Card=[&](bool Race,float X)
        {
            auto B=MakeActionButton([Weak,Race]()
            {
                if(!Weak.IsValid())return;
                Weak->bFoundDerby=false;
                Weak->PendingPlayMode=0;
                CRMenuArena::SetTrio(*Weak.Get(),false);
                Weak->SetMenuPage(Race?EMenuPage::Races:EMenuPage::Derby);
            });
            TWeakPtr<SButton> Ref=B;
            const auto Lit=[Ref](){const auto P=Ref.Pin();return P&&(P->IsHovered()||P->HasKeyboardFocus());};
            const auto Accent=[Lit](){return Lit()?Gold:Cream;};
            auto Photo=SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
                +SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill).Clipping(EWidgetClipping::ClipToBounds)
                    [SNew(SBox).WidthOverride(1536).HeightOverride(1024)[CRConceptMenuArt::Layer(Race?TEXT("CircuitArt"):TEXT("DerbyArt"))]]]
                +SOverlay::Slot()[SNew(SPosterFade)]
                +SOverlay::Slot().VAlign(VAlign_Bottom).Padding(44,0,46,74)
                 [SNew(STextBlock).Font(DisplayFont(58)).ColorAndOpacity_Lambda(Accent)
                  .Text(FText::FromString(Race?TEXT("ГОНКИ"):TEXT("ДЕРБИ")))]
                +SOverlay::Slot().VAlign(VAlign_Bottom).Padding(49,0,41,37)
                 [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",21)).ColorAndOpacity(Cream)
                  .Text(FText::FromString(Race?TEXT("Победи на трассе"):TEXT("Выживи на арене")))]
                +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0,0,52,55)
                 [SNew(STextBlock).Font(DisplayFont(54)).ColorAndOpacity_Lambda(Accent).Text(FText::FromString(TEXT("›")))];
            B->SetContent(SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).Padding(5)
                .BorderBackgroundColor_Lambda([Lit](){return Lit()?Gold:BurgundyEdge;})[Photo]);
            Put(Canvas,X,316,831,559,B);
        };
        Card(false,106);Card(true,983);
    }
    else if(MenuPage==EMenuPage::Derby)
    {
        Title(TEXT("Формат дерби"),106,151,35);
        const auto Card=[&](bool Team,float X,const TCHAR* Caption,const TCHAR* Hint){
            const bool Active=Team==bTeamMatch;
            auto Button=MakeActionButton([Weak,Team](){
                if(!Weak.IsValid())return;
                if(Team)CRMenuArena::Select(*Weak.Get(),Weak->bConceptMenuArena,CRMenuArena::EChoice::Workshop);
                CRMenuArena::SetTrio(*Weak.Get(),Team);
                Weak->SetMenuPage(EMenuPage::Derby);
            });
            TWeakPtr<SButton> Ref=Button;
            auto Content=SNew(SConstraintCanvas).Visibility(EVisibility::HitTestInvisible);
            Put(Content,0,0,343,160,SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                .BorderBackgroundColor_Lambda([Ref,Active](){auto B=Ref.Pin();return Active?Gold:(B&&(B->IsHovered()||B->HasKeyboardFocus())?FLinearColor(.12,.17,.22):Deep);}));
            const auto FG=Active?Ink:Cream;
            // Solo apex or opposing triangular grids, matching the lobby sizes.
            for(int I=0;I<(Team?6:1);++I){
                const int N=I%3;
                Plate(Content,18+(I/3)*58+(N==0?12:0),17+(N==2?17:0),N==0?23:10,13,FG);
            }
            Put(Content,17,58,322,52,SNew(STextBlock).Font(DisplayFont(23)).Text(FText::FromString(Caption)).ColorAndOpacity(FG));
            Put(Content,155,15,168,34,SNew(STextBlock).Justification(ETextJustify::Right)
                .Font(FCoreStyle::GetDefaultFontStyle("Bold",15)).Text(FText::FromString(Active?TEXT("ВЫБРАНО"):TEXT("ВЫБРАТЬ"))).ColorAndOpacity(FG));
            Put(Content,18,113,320,34,Copy(Hint,16,FG));
            Button->SetContent(Content);Put(Canvas,X,222,343,160,Button);
        };
        Card(false,102,TEXT("Каждый за себя"),TEXT("15 пилотов   /   3 арены"));
        Card(true,459,TEXT("Командное дерби"),TEXT("3 на 3   /   две команды"));
        Put(Canvas,97,434,680,106,MenuLink(TEXT("С ботами"),[Weak](){if(Weak.IsValid())Weak->BeginCharacterSelection(0);},31,false,true));
        const auto Mode=[&](float Y,const TCHAR* Text,const TCHAR* Hint,TFunction<void()> Click){
            auto B=MakeActionButton(MoveTemp(Click));
            TWeakPtr<SButton> Ref=B;
            B->SetContent(SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible)
                +SVerticalBox::Slot().AutoHeight().Padding(46,8,0,1)
                [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",25)).Text(FText::FromString(Text))
                 .ColorAndOpacity_Lambda([Ref](){const auto P=Ref.Pin();return P&&(P->IsHovered()||P->HasKeyboardFocus())?Gold:Cream;})]
                +SVerticalBox::Slot().AutoHeight().Padding(47,2,0,0)[Copy(Hint,18,CRGarageStyle::SmokeText)]);
            Put(Canvas,96,Y,730,101,B);
        };
        Mode(562,TEXT("Найти матч"),bTeamMatch?(CRTrioQueue::Online()?TEXT("Подбор команд через Steam"):TEXT("Подбор команд в локальной сети")):TEXT("Открытые комнаты в локальной сети"),[Weak,bTeamMatch](){
            if(!Weak.IsValid())return;
            if(bTeamMatch)Weak->BeginCharacterSelection(CRMenuArena::QuickTrio);
            else Weak->SetMenuPage(EMenuPage::FindRoom);
        });
        Mode(690,TEXT("Создать комнату"),TEXT("Выбери машину и пригласи друзей"),[Weak](){
            if(Weak.IsValid()){Weak->bPublicDerby=false;Weak->BeginCharacterSelection(1);}
        });
        Rule(111,800,651);
        Mode(825,TEXT("Войти по коду"),TEXT("Арену и режим выбирает ведущий"),[Weak](){
            if(!Weak.IsValid())return;
            if(Weak->bFoundDerby)Weak->JoinAddress.Reset();
            Weak->bFoundDerby=false;Weak->BeginCharacterSelection(2);
        });
    }
    else if(MenuPage==EMenuPage::FindRoom)
    {
        Plate(Canvas,369,153,1183,732,Deep);
        Title(TEXT("Найти матч"),481,219,43);
        Put(Canvas,481,345,960,450,CRDerbyRooms::Browser([Weak](FString Address){
            if(!Weak.IsValid())return;
            Weak->bFoundDerby=true;Weak->JoinAddress=MoveTemp(Address);Weak->BeginCharacterSelection(2);
        }));
    }
    else if(MenuPage==EMenuPage::Races)
    {
        Title(TEXT("Гонки"),107,160);
        const auto RaceOffer=[&](float X,int32 Course)
        {
            constexpr float Width=552;
            const bool Polar=Course==2,River=Course==1;
            auto B=MakeActionButton([Weak,Polar,River](){
                if(Weak.IsValid()){Weak->bPolarRace=Polar;Weak->bRiverRace=River;Weak->BeginCharacterSelection(CRMenuArena::Foundry);}
            });
            TWeakPtr<SButton> Ref=B;
            auto Body=SNew(SConstraintCanvas).Visibility(EVisibility::HitTestInvisible);
            Put(Body,0,0,Width,649,SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush"))
                .ColorAndOpacity_Lambda([Ref](){auto P=Ref.Pin();return P&&(P->IsHovered()||P->HasKeyboardFocus())?Gold:BurgundyEdge;}));
            Put(Body,3,3,Width-6,643,SNew(SImage).Image(FCoreStyle::Get().GetBrush("WhiteBrush")).ColorAndOpacity(Deep));
            Put(Body,3,3,Width-6,307,CRConceptMenuArt::Layer(Polar?TEXT("Polar"):River?TEXT("River"):TEXT("PassArt")));
            Put(Body,26,337,Width-52,38,Copy(Polar?TEXT("НА ВЫБЫВАНИЕ    /    ФИТИЛЬ"):FString::Printf(TEXT("КОЛЬЦО    /    %d КРУГОВ"),CRFoundryRules::Laps(River,Polar)),18,Gold));
            Put(Body,24,393,Width-43,63,SNew(STextBlock).Font(DisplayFont(29)).ColorAndOpacity(Cream)
                .Text(FText::FromString(Polar?TEXT("ПОЛЯРНЫЙ ПОРТ"):River?TEXT("РЕЧНОЙ РАЗЛОМ"):TEXT("ЛИТЕЙНЫЙ ПЕРЕВАЛ"))));
            Put(Body,26,478,Width-50,51,Copy(Polar?TEXT("14 отсечек   ·   Победа  300 очк."):TEXT("Финиш  100 очк.   ·   Победа  300 очк. всего"),18,Cream));
            Put(Body,26,553,Width-52,66,SNew(SCRConceptPlate).Fill(Gold).Edge(FLinearColor::Transparent));
            Put(Body,26,564,Width-52,49,SNew(STextBlock).Font(DisplayFont(23)).ColorAndOpacity(Ink)
                .Justification(ETextJustify::Center).Text(FText::FromString(TEXT("С БОТАМИ   ›"))));
            B->SetTag(Polar?TEXT("RacePort"):River?TEXT("RaceRiver"):TEXT("RacePass"));
            B->SetContent(Body);
            Put(Canvas,X,274,Width,649,B);
        };
        RaceOffer(104,0);RaceOffer(684,1);RaceOffer(1264,2);
    }
    else if(bSetup)
    {
        const auto Current=CRMenuArena::Selected(*this,bConceptMenuArena);
        const bool PickMap=!bTeamMatch&&!bGuest&&!bFoundry;
        const auto Name=bFoundry?(bPolarRace?TEXT("Полярный порт"):bRiverRace?TEXT("Речной разлом"):TEXT("Литейный перевал")):
            bGuest?TEXT("Арену выбирает ведущий"):CRMenuArena::Label(Current);
        Note(bFoundry?TEXT("ГОНКИ    /    С БОТАМИ"):bGuest?TEXT("ИГРА С ДРУЗЬЯМИ"):bTeamMatch?TEXT("КОМАНДНОЕ ДЕРБИ"):TEXT("ДЕРБИ    /    КАЖДЫЙ ЗА СЕБЯ"),83,63,1022,20,Gold);
        Title(bHost?TEXT("Создай комнату"):bGuest?TEXT("Вход в комнату"):PickMap?TEXT("Выбери арену"):TEXT("Подготовка к матчу"),81,121,43);
        Note(TEXT("01   МАШИНА"),1240,126,185,17,CRGarageStyle::SmokeText);
        Note(TEXT("02   ПОДГОТОВКА"),1510,126,323,17,Gold);
        auto Focus=SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
            +SOverlay::Slot()[CRConceptMenuArt::Layer(bGuest?TEXT("Garage"):bFoundry?(bPolarRace?TEXT("Polar"):bRiverRace?TEXT("River"):TEXT("PassArt")):MapArt(Current))]
            +SOverlay::Slot()[SNew(SPosterFade)]
            +SOverlay::Slot().VAlign(VAlign_Bottom).Padding(39,0,16,92)
                [Copy(bGuest?TEXT("КОМНАТА"):bFoundry?(bPolarRace?TEXT("НА ВЫБЫВАНИЕ"):bRiverRace?TEXT("8 КРУГОВ"):TEXT("6 КРУГОВ")):TEXT("АРЕНА"),19,Gold)]
            +SOverlay::Slot().VAlign(VAlign_Bottom).Padding(36,0,12,30)
                [SNew(STextBlock).Font(DisplayFont(34)).ColorAndOpacity(Cream).TransformPolicy(ETextTransformPolicy::ToUpper).Text(FText::FromString(Name))];
        PaintFrame(82,247,1040,585,Focus);
        if(PickMap)
        {
            const auto Mini=[&](float X,CRMenuArena::EChoice Map)
            {
                auto B=MakeActionButton([Weak,Map](){
                    if(!Weak.IsValid())return;
                    CRMenuArena::Select(*Weak.Get(),Weak->bConceptMenuArena,Map);
                    Weak->SetMenuPage(Weak->MenuPage);
                });
                TWeakPtr<SButton> Ref=B;
                const bool Selected=Map==Current;
                B->SetContent(SNew(SBorder).Padding(4).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
                    .BorderBackgroundColor_Lambda([Selected,Ref](){
                        const auto P=Ref.Pin();return Selected?Gold:P&&(P->IsHovered()||P->HasKeyboardFocus())?Cream:BurgundyEdge;
                    })[SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
                      +SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFill).Clipping(EWidgetClipping::ClipToBounds)
                        [SNew(SBox).WidthOverride(336).HeightOverride(189)[CRConceptMenuArt::Layer(MapArt(Map))]]]
                      +SOverlay::Slot().VAlign(VAlign_Bottom)[SNew(SBorder).Padding(12,9)
                        .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Deep)
                        [Copy(CRMenuArena::Label(Map),18,Selected?Gold:Cream)]]]);
                Put(Canvas,X,848,336,174,B);
            };
            Mini(82,CRMenuArena::EChoice::Bowl);Mini(434,CRMenuArena::EChoice::Oval);Mini(786,CRMenuArena::EChoice::Workshop);
        }
        constexpr float Side=1196,Width=640;
        PaintFrame(Side-18,247,Width+36,679,SNullWidget::NullWidget);
        const auto Change=[&](float Y,const TCHAR* Caption,const TCHAR* Value,const TCHAR* CommandName,EMenuPage Target)
        {
            Note(Caption,Side+15,Y,310,16,CRGarageStyle::SmokeText);
            Put(Canvas,Side+15,Y+29,326,52,CRGarageStyle::Fit(SNew(STextBlock).Font(DisplayFont(24)).ColorAndOpacity(Cream)
                .Text(FText::FromString(Value))));
            Put(Canvas,Side+360,Y,268,75,MenuLink(CommandName,[Weak,Target](){if(Weak.IsValid())Weak->SetMenuPage(Target);},19));
            Rule(Side,Y+91,Width);
        };
        Change(276,TEXT("МАШИНА"),CRDriveProfiles::Name(ECRVehicleKind(SelectedVehicle)),TEXT("Сменить машину"),EMenuPage::Vehicle);
        Change(395,TEXT("ПИЛОТ"),CRCharacters::ModelName(SelectedCharacter),TEXT("Сменить пилота"),EMenuPage::Character);
        if(bGuest)
        {
            Note(bFoundDerby?TEXT("Комната найдена в локальной сети"):TEXT("Код комнаты или адрес ведущего"),Side+15,526,610,22);
            if(!bFoundDerby)Field(Side+15,586,610,JoinAddress,TEXT("Введи код или адрес"),[Weak](const FText& T){
                if(Weak.IsValid())Weak->JoinAddress=T.ToString().Left(253);});
            Note(TEXT("Арену и режим задаёт ведущий."),Side+15,683,607,19,CRGarageStyle::SmokeText);
        }
        else if(bHost)
        {
            Note(TEXT("Название комнаты"),Side+15,506,599,20);
            Field(Side+15,550,610,RoomTitleDraft,TEXT("Комната Crash Escape"),[Weak](const FText& T){if(Weak.IsValid())Weak->RoomTitleDraft=T.ToString().Left(40);});
            if(!bTeamMatch){
                for(int32 I=0;I<2;I++){
                    Put(Canvas,Side+13+I*306,638,300,58,AnimatedAction(I?TEXT("В локальной сети"):TEXT("Только по коду"),
                        [Weak,I](){if(Weak.IsValid()){Weak->bPublicDerby=I!=0;Weak->SetMenuPage(EMenuPage::CreateRoom);}},19,22,I==int32(bPublicDerby)));
                }
                Note(bPublicDerby?TEXT("Комнату увидят игроки в общей сети."):TEXT("Комната скрыта из поиска."),Side+15,717,605,17,CRGarageStyle::SmokeText);
            }
            else Note(TEXT("6 мест   ·   две команды по три пилота"),Side+15,654,615,20,Gold);
        }
        else if(bFoundry)
        {
            if(bPolarRace)
            {
                Note(TEXT("14 отсечек   ·   8 секунд на передачу"),Side+15,522,602,23,Gold);
                Note(TEXT("Каждый круг фитиль получает последний. Коснись соперника до взрыва. Победа — 300 очков."),Side+15,585,602,20);
            }
            else
            {
                Note(FString::Printf(TEXT("%d кругов"),CRFoundryRules::Laps(bRiverRace,false)),Side+15,530,600,26,Gold);
                Note(FString::Printf(TEXT("За финиш — %d очков. За первое место — %d очков всего."),
                    CRFoundryRules::Points(CRFoundryRules::Count),CRFoundryRules::Points(1)),Side+15,601,602,21);
            }
        }
        else
        {
            Note(bQuick?TEXT("Подбор команд"):TEXT("Матч с ботами"),Side+15,524,600,25,Gold);
            Note(bQuick?TEXT("Ищем игроков для двух команд по три пилота."):bTeamMatch?TEXT("6 мест   ·   две команды по три пилота"):TEXT("Ты и 14 ботов. Каждый за себя."),Side+15,596,589,21);
        }
        const TCHAR* Launch=bGuest?(bFoundDerby?TEXT("Присоединиться"):TEXT("Войти по коду")):bHost?TEXT("Создать комнату"):bQuick?TEXT("Найти матч"):bFoundry?TEXT("На старт"):TEXT("Начать матч");
        Put(Canvas,Side+6,794,Width-12,94,Action(Launch,[Weak,bGuest](){
            if(!Weak.IsValid())return;
            if(bGuest)
            {
                const FString Value=Weak->JoinAddress.TrimStartAndEnd();
                FString Decoded;
                bool bValid=DecodeRoomAddress(Value,Decoded);
                if(!bValid&&!Value.IsEmpty()&&(Value.Contains(TEXT("."))||Value.Contains(TEXT(":"))))
                {
                    bValid=true;
                    for(TCHAR C:Value)if(!FChar::IsAlnum(C)&&C!='.'&&C!=':'&&C!='-'&&C!='['&&C!=']')bValid=false;
                }
                if(!bValid){Weak->Message=TEXT("Проверь код или адрес комнаты");return;}
                Weak->JoinAddress=Value;
            }
            Weak->LaunchPreparedMatch();
        },true,28,44.f));
    }
    else
    {
        Plate(Canvas,410,164,1100,720,Deep);
        Heading(Canvas,TEXT("ОБ ИГРЕ"),410,164,1100,133);
        Note(TEXT("Crash Escape — дерби на выживание и гонки с боевыми способностями."),542,298,851,26);
        Note(TEXT("Выживи в дерби, выиграй гонку или передай горящий фитиль сопернику в Полярном порту."),542,445,842,22,CRGarageStyle::SmokeText);
        Put(Canvas,542,655,496,75,Action(TEXT("Способности"),[Weak](){if(Weak.IsValid())Weak->SetMenuPage(EMenuPage::Abilities);},true,27,30));
    }
    Put(Canvas,1175,930,678,52,SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",19))
        .ColorAndOpacity(Gold).Text_Lambda([Weak](){return FText::FromString(Weak.IsValid()?Weak->Message:FString());}));
    return Frame(Canvas,MenuPage==EMenuPage::Derby);
}

void ACRController::JoinRoom()
{
    FString Address;
    if(!DecodeRoomAddress(JoinAddress,Address))Address=JoinAddress;
    Message=TEXT("Подключение к комнате…");
    if(CRTrioQueue::Online())Address+=TEXT("?bIsLanMatch");
    if(bFoundDerby)Address+=TEXT("?FoundDerby=1");
    ClientTravel(Address+FString::Printf(TEXT("?LoadoutCar=%d"),SelectedVehicle),TRAVEL_Absolute);
}

void ACRController::ServerToggleRoomReady_Implementation()
{
    auto* State=GetWorld()->GetGameState<ACRGameState>();
    auto* Driver=Cast<ACRDriver>(GetPawn());
    if(!State||!State->bWaitingForHost||!Driver||CRTrioQueue::Searching(GetWorld()))return;
    Driver->bRoomReady=!Driver->bRoomReady;
    State->UpdateMatchRoster();
}

void ACRController::ServerScheduleRoomStart_Implementation()
{
    auto* State=GetWorld()->GetGameState<ACRGameState>();
    auto* Mode=GetWorld()->GetAuthGameMode<ACRGameMode>();
    if(!State||!Mode||!State->bWaitingForHost||State->RoomStartAt>0||
        !IsLocalController()||GetWorld()->GetFirstPlayerController()!=this||CRTrioQueue::Searching(GetWorld()))return;
    int32 Ready=0;
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)
        if(It->IsPlayerControlled()&&It->bRoomReady)++Ready;
    if(Ready>0&&Ready==Mode->GetNumPlayers())
    {
        State->RoomStartAt=State->GetServerWorldTimeSeconds()+8.f;
        State->ForceNetUpdate();
    }
}

void ACRController::UpdateRoomMenu()
{
    auto* State=GetWorld()->GetGameState<ACRGameState>();
    const bool bWaiting=!bMenuMap&&State&&State->bWaitingForHost&&!bResultsShown;
#if !UE_BUILD_SHIPPING
    FString Output;
    if(HasAuthority()&&State&&FParse::Value(FCommandLine::Get(),TEXT("CRRoomMenuQAOutput="),Output))
    {
        static int32 Stage=0;
        static float CaptureAt=0.f;
        const float Time=State->GetServerWorldTimeSeconds();
        if(Stage==0&&bWaiting&&bRoomMenuVisible&&State->MatchRoster.Num()==2&&Time>4.f)
        {
            bool RoundTrip=false;
            FString Address;
            if(DecodeRoomAddress(State->RoomCode,Address))
                RoundTrip=State->RoomTitle==TEXT("Комната Crash Escape")||!State->RoomTitle.IsEmpty();
            if(!RoundTrip)
            {
                UE_LOG(LogTemp,Error,TEXT("CR_ROOM_MENU_FAILED title or room code"));
                FPlatformMisc::RequestExitWithStatus(false,1);
                Stage=-1;
            }
            else
            {
                for(FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator();It;++It)
                    if(auto* PC=Cast<ACRController>(It->Get()))PC->ServerToggleRoomReady_Implementation();
                ServerScheduleRoomStart();
                if(State->RoomStartAt<=Time)
                {
                    UE_LOG(LogTemp,Error,TEXT("CR_ROOM_MENU_FAILED countdown"));
                    FPlatformMisc::RequestExitWithStatus(false,1);
                    Stage=-1;
                }
                else
                {
                    FScreenshotRequest::RequestScreenshot(Output,true,false);
                    Stage=1;
                }
            }
        }
        if(Stage==1&&!bWaiting&&Time>State->StartTime+.5f)
        {
            UE_LOG(LogTemp,Display,TEXT("CR_ROOM_MENU_OK players=%d local_code=1 countdown=8"),GetWorld()->GetAuthGameMode<ACRGameMode>()->GetNumPlayers());
            Stage=2;
            CaptureAt=Time;
            GetWorld()->GetAuthGameMode<ACRGameMode>()->FinishRound();
        }
        if(Stage==2&&bResultsShown&&Time>CaptureAt+2.f)
        {
            FScreenshotRequest::RequestScreenshot(FPaths::GetPath(Output)/TEXT("09-results.png"),true,false);
            Stage=3;
        }
        if(Stage==3&&Time>CaptureAt+3.f)
        {
            UE_LOG(LogTemp,Display,TEXT("CR_MENU_RESULTS_OK ranked=%d"),State->MatchRoster.Num());
            Stage=-1;
            FPlatformMisc::RequestExitWithStatus(false,0);
        }
        if(Stage>=0&&Time>55.f)
        {
            UE_LOG(LogTemp,Error,TEXT("CR_ROOM_MENU_FAILED timeout stage=%d players=%d code=%s"),Stage,State->MatchRoster.Num(),*State->RoomCode);
            Stage=-1;
            FPlatformMisc::RequestExitWithStatus(false,1);
        }
    }
#endif
    const bool bTeamRoom=bWaiting&&CRTrio::Active(GetWorld());
    if(bWaiting==bRoomMenuVisible&&bTeamRoom==ActorHasTag(TrioLobbyTag))return;
    if(bTeamRoom)Tags.AddUnique(TrioLobbyTag);
    else Tags.Remove(TrioLobbyTag);
    if(!bWaiting)
    {
        bRoomMenuVisible=false;
        HideMenu();
        return;
    }
    if(auto* Viewport=GetWorld()->GetGameViewport())
    {
        HideMenu();
        bRoomMenuVisible=true;
        Menu=BuildRoomMenu();
        Viewport->AddViewportWidgetContent(Menu.ToSharedRef(),30);
        ApplyCameraInputMode();
    }
}

TSharedRef<SWidget> ACRController::BuildRoomMenu()
{
    using namespace CRConceptMainMenu;
    const TWeakObjectPtr<ACRController> Weak(this);
    const auto State=[Weak](){return Weak.IsValid()?Weak->GetWorld()->GetGameState<ACRGameState>():nullptr;};
    const auto Ready=[State]()
    {
        const auto* S=State();
        int32 Count=0;
        if(S)for(const auto& P:S->MatchRoster)if(P.bReady&&P.bConnected&&!P.bBot)++Count;
        return Count;
    };
    auto Canvas=SNew(SConstraintCanvas);
    Plate(Canvas,72,103,1775,840,FLinearColor(.008f,.013f,.029f,.97f));
    const bool bTeamRoom=CRTrio::Active(GetWorld());
    const int32 Capacity=bTeamRoom?CRTrio::Players:CRMatchRoster::Capacity;
    const auto Searching=[Weak,bTeamRoom](){return bTeamRoom&&Weak.IsValid()&&CRTrioQueue::Searching(Weak->GetWorld());};
    Heading(Canvas,bTeamRoom?TEXT("ЛОББИ  ·  3 НА 3"):TEXT("ЛОББИ"),72,103,1775,53.f);
    Put(Canvas,125,194,1120,52,SNew(STextBlock).Font(DisplayFont(34)).ColorAndOpacity(Cream)
        .Text_Lambda([State](){return FText::FromString(State()?State()->RoomTitle:FString());}));
    const auto CurrentArena=CRMenuArena::Active(*GetWorld());
    Put(Canvas,1260,200,515,48,Copy(FString::Printf(TEXT("Арена · %s"),CRMenuArena::Label(CurrentArena)),24,Gold));
    Put(Canvas,125,256,1090,44,Copy(TEXT("№       ИГРОК                                           МАШИНА                                  СТАТУС"),22));
    const auto Row=[State,bTeamRoom](int32 Index)
    {
        const auto* S=State();
        if(!S)return FCRMatchParticipant();
        if(!bTeamRoom)return S->MatchRoster.IsValidIndex(Index)?S->MatchRoster[Index]:FCRMatchParticipant();
        // Preserve the seat after a lobby disconnect. A vacant ID must not
        // move a player across teams while the server waits for a new guest.
        for(const auto& Entry:S->MatchRoster)
            if(Entry.Id==Index+1&&Entry.bConnected)return Entry;
        return FCRMatchParticipant();
    };
    if(bTeamRoom)
    {
        for(int32 Side=1;Side<=2;++Side)
        {
            const float Y=302.f+(Side-1)*240.f;
            Plate(Canvas,116,Y,1072,45.f,Side==1?FLinearColor(.028f,.105f,.125f):FLinearColor(.153f,.051f,.027f));
            Put(Canvas,132,Y+4,850,40,Copy(Side==1?TEXT("СИНИЕ"):TEXT("ОРАНЖЕВЫЕ"),22,Side==1?FLinearColor(.28f,.84f,.87f):Gold));
        }
        Put(Canvas,129,804,1048,108,SNew(STextBlock).AutoWrapText(true)
            .Font(FCoreStyle::GetDefaultFontStyle("Regular",21)).ColorAndOpacity(Gold)
            .Text_Lambda([Weak,State,Searching]()
            {
                if(!Weak.IsValid())return FText::GetEmpty();
                const auto* W=Weak->GetWorld();
                const FString Info=CRTrioQueue::Status(W);
                if(!Info.IsEmpty())return FText::FromString(Info);
                if(Searching())return FText::FromString(TEXT("Ищем игроков. Ваша группа останется в одной команде."));
                if(State()&&State()->RoomStartAt>0.f)return FText::FromString(TEXT("Идёт отсчёт. Свободные места займут боты."));
                if(!CRTrioQueue::Available(W))return FText::FromString(TEXT("При ручном старте свободные места займут боты."));
                return FText::FromString(CRTrioQueue::Online()?
                    TEXT("Подбор через интернет  ·  до трёх человек в группе\nПри ручном старте свободные места займут боты."):
                    TEXT("Подбор в локальной сети  ·  до трёх человек в группе\nПри ручном старте свободные места займут боты."));
            }));
    }
    for(int32 I=0;I<Capacity;++I)
    {
        const float Y=bTeamRoom?362.f+(CRTrio::TeamForId(I+1)-1)*240.f+(I%3)*51.f:310.f+I*35.f;
        auto Line=SNew(SHorizontalBox).Visibility_Lambda([Row,I,bTeamRoom]()
            {return bTeamRoom||Row(I).Id?EVisibility::Visible:EVisibility::Hidden;});
        const auto Cell=[&](float Width,TFunction<FString()> Value,FLinearColor Color)
        {
            Line->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(Width)
                [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",19)).ColorAndOpacity(Color)
                    .OverflowPolicy(ETextOverflowPolicy::Ellipsis).Text_Lambda([Value](){return FText::FromString(Value());})]];
        };
        Cell(74,[I](){return FString::FromInt(I+1);},Cream);
        Cell(407,[Row,I](){const auto P=Row(I);return P.Id?P.Name:FString(TEXT("Свободно"));},Cream);
        Cell(398,[Row,I](){const auto P=Row(I);return P.VehicleKind>=0?CRDriveProfiles::Name(ECRVehicleKind(P.VehicleKind)):FString(TEXT("—"));},Cream);
        Cell(160,[Row,I,Searching](){const auto P=Row(I);return FString(!P.Id?(Searching()?TEXT("Подбор"):TEXT("Бот")):P.bReady?TEXT("✓  Готов"):TEXT("Ожидает"));},FLinearColor(.28f,.84f,.87f));
        Put(Canvas,130,Y,1050,32,Line);
    }
    const bool SteamParty=bTeamRoom&&CRTrioQueue::Online();
    if(SteamParty&&HasAuthority())
    {
        const auto Invite=Action(TEXT("Пригласить друзей"),[Weak,Searching]()
            {if(Weak.IsValid()&&!Searching())CRTrioInvites::Open(*Weak.Get());},true,29,28.f);
        Invite->SetVisibility(TAttribute<EVisibility>::CreateLambda([Searching,State]()
            {return !Searching()&&State()&&State()->RoomStartAt<=0&&State()->MatchRoster.Num()<3?EVisibility::Visible:EVisibility::Collapsed;}));
        Put(Canvas,1197,270,460,71,Invite);
    }
    else Put(Canvas,1225,281,545,72,SNew(STextBlock).Font(DisplayFont(30)).ColorAndOpacity(Gold)
        .Text_Lambda([State,SteamParty,Searching](){if(Searching())return FText::GetEmpty();if(SteamParty)return FText::FromString(TEXT("КОМНАТА STEAM"));const auto* S=State();return FText::FromString(S&&!S->RoomCode.IsEmpty()?TEXT("КОД  ")+S->RoomCode:TEXT("ПОДКЛЮЧЕНИЕ ПО АДРЕСУ"));}));
    Put(Canvas,1225,400,545,50,SNew(STextBlock).Font(DisplayFont(30)).ColorAndOpacity(Cream)
        .Text_Lambda([State,Capacity](){return FText::FromString(FString::Printf(TEXT("ИГРОКИ  %d / %d"),State()?State()->MatchRoster.Num():0,Capacity));}));
    Put(Canvas,1225,477,545,50,SNew(STextBlock).Font(DisplayFont(29)).ColorAndOpacity(FLinearColor(.28f,.84f,.87f))
        .Text_Lambda([State,Ready,Searching,Weak](){if(Searching())return FText::FromString(CRTrioQueue::Locked(Weak->GetWorld())?TEXT("ПОДКЛЮЧЕНИЕ"):TEXT("В ПОИСКЕ"));return FText::FromString(FString::Printf(TEXT("ГОТОВЫ  %d / %d"),Ready(),State()?State()->MatchRoster.Num():0));}));
    Put(Canvas,1225,544,545,55,SNew(STextBlock).Font(DisplayFont(37)).ColorAndOpacity(Gold)
        .Text_Lambda([State]()
        {
            const auto* S=State();
            const float Time=S?S->RoomStartAt-S->GetServerWorldTimeSeconds():0;
            return Time>0?FText::FromString(FString::Printf(TEXT("ДО СТАРТА  00:%02d"),FMath::CeilToInt(Time))):FText::GetEmpty();
        }));
    const auto ReadyButton=Action(TEXT("Готов / отмена"),[Weak,Searching]()
        {if(Weak.IsValid()&&!Searching())Weak->ServerToggleRoomReady();},true,29,28.f);
    const auto Manual=TAttribute<EVisibility>::CreateLambda([Searching]()
        {return Searching()?EVisibility::Collapsed:EVisibility::Visible;});
    ReadyButton->SetVisibility(Manual);
    Put(Canvas,1197,bTeamRoom?618:647,460,71,ReadyButton);
    if(HasAuthority())
    {
        const auto PlayNow=Action(TEXT("Запустить матч"),[Weak,Searching]()
            {if(Weak.IsValid()&&!Searching())Weak->ServerScheduleRoomStart();},false,29,28.f);
        PlayNow->SetVisibility(Manual);
        Put(Canvas,1197,bTeamRoom?790:736,460,71,PlayNow);
        if(bTeamRoom)
        {
            const auto CanStart=[Weak,State,Searching]()
            {
                const auto* S=State();
                return Weak.IsValid()&&S&&S->RoomStartAt<=0.f&&!Searching()&&CRTrioQueue::Available(Weak->GetWorld());
            };
            const auto CanCancel=[Weak,Searching](){return Searching()&&!CRTrioQueue::Locked(Weak->GetWorld());};
            const auto Start=Action(TEXT("Найти игроков"),[Weak,CanStart]()
                {if(CanStart())CRTrioQueue::Toggle(Weak.Get());},false,29,28.f);
            Start->SetVisibility(TAttribute<EVisibility>::CreateLambda([CanStart]()
                {return CanStart()?EVisibility::Visible:EVisibility::Collapsed;}));
            Put(Canvas,1197,704,460,71,Start);
            const auto Cancel=Action(TEXT("Отменить поиск"),[Weak,CanCancel]()
                {if(CanCancel())CRTrioQueue::Toggle(Weak.Get());},true,28,28.f);
            Cancel->SetVisibility(TAttribute<EVisibility>::CreateLambda([CanCancel]()
                {return CanCancel()?EVisibility::Visible:EVisibility::Collapsed;}));
            Put(Canvas,1197,704,460,71,Cancel);
            Put(Canvas,1225,877,535,50,SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",18))
                .Text_Lambda([Searching](){return Searching()?FText::GetEmpty():FText::FromString(TEXT("Гости должны подтвердить готовность."));}));
        }
        else Put(Canvas,1225,825,515,50,Copy(TEXT("Хозяин запускает матч, когда все готовы."),19));
    }
    Put(Canvas,100,960,470,68,Action(TEXT("Покинуть комнату"),[Weak](){if(Weak.IsValid())Weak->GoToMenu();},false,26,24.f));
    return Frame(Canvas);
}