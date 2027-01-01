#include "CRGame.h"
#include "CRConceptRoute.h"
#include "CRMenuArena.h"
#include "Foundry/CRFoundryProgress.h"
#include "CRPosterFoley.h"
#include "CRTrio.h"
#include "CRTrioQueue.h"
#include "ProceduralMeshComponent.h"
#include "UObject/Package.h"
#include "Misc/App.h"
#include "ShaderCompiler.h"
#include "CRCharacters.h"
#include "CRCharacterMenuStyle.h"
#include "CRCharacterPortraitArt.h"
#include "Materials/Material.h"
#include "MaterialShared.h"
#include "CRMovingFleetData.h"
#include "CRDriveProfiles.h"
#include "Misc/ConfigCacheIni.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "CRMenuStyle.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/GameUserSettings.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Misc/FileHelper.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Engine.h"
#include "ImageUtils.h"
#include "Serialization/BufferArchive.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SWindow.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "Input/HittestGrid.h"
#include "Containers/Ticker.h"
#if WITH_EDITOR
#include "Editor.h"
#endif

namespace
{
    void FinishMenuSmoke(UWorld* World, uint8 Status)
    {
#if WITH_EDITOR
        // End the play session before destroying the editor's Slate viewport.
        if (World && World->WorldType == EWorldType::PIE && GEditor)
        {
            GEditor->RequestEndPlayMap();
            FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Status](float)
            {
                FPlatformMisc::RequestExitWithStatus(false, Status);
                return false;
            }), 2.f);
            return;
        }
#endif
        FPlatformMisc::RequestExitWithStatus(false, Status);
    }
    FString WidgetText(const TSharedRef<SWidget>& Widget)
    {
        if(Widget->GetTypeAsString()==TEXT("STextBlock"))return StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString();
        FString Result;auto* Children=Widget->GetChildren();for(int32 i=0;i<Children->Num();++i)Result+=WidgetText(Children->GetChildAt(i));return Result;
    }
    TSharedPtr<SScrollBox> FindScrollBox(const TSharedRef<SWidget>& Widget)
    {
        if(Widget->GetTypeAsString()==TEXT("SScrollBox"))return StaticCastSharedRef<SScrollBox>(Widget);
        auto* Children=Widget->GetChildren();for(int32 i=0;i<Children->Num();++i)if(auto Found=FindScrollBox(Children->GetChildAt(i)))return Found;return nullptr;
    }
    FString MatchButtonText(FString S)
    {
        // UE's invariant uppercasing may leave Cyrillic letters unchanged.
        for(int32 I=0;I<S.Len();++I)
        {
            if(S[I]>=0x430&&S[I]<=0x44f)S[I]-=0x20;
            else if(S[I]==0x451)S[I]=0x401;
        }
        return S.ToUpper();
    }
    TSharedPtr<SButton> FindButton(const TSharedRef<SWidget>& Widget,const FString& Label)
    {
        if(Widget->GetTypeAsString()==TEXT("SButton")&&MatchButtonText(WidgetText(Widget)).StartsWith(MatchButtonText(Label)))return StaticCastSharedRef<SButton>(Widget);
        auto* Children=Widget->GetChildren();for(int32 i=0;i<Children->Num();++i)if(auto Found=FindButton(Children->GetChildAt(i),Label))return Found;return nullptr;
    }
    TSharedPtr<SWidget> FindTaggedWidget(const TSharedRef<SWidget>& Widget,FName Tag)
    {
        if(Widget->GetTag()==Tag)return Widget;
        auto* Children=Widget->GetChildren();for(int32 i=0;i<Children->Num();++i)if(auto Found=FindTaggedWidget(Children->GetChildAt(i),Tag))return Found;return nullptr;
    }
    TSharedPtr<SButton> FindTaggedButton(const TSharedRef<SWidget>& Widget,FName Tag)
    {
        const auto Found=FindTaggedWidget(Widget,Tag);
        return Found&&Found->GetTypeAsString()==TEXT("SButton")?StaticCastSharedPtr<SButton>(Found):nullptr;
    }
    bool MovePointerToWidget(const TSharedPtr<SWidget>& Widget,bool bClick=false)
    {
        if(!Widget)return false;
        auto& Slate=FSlateApplication::Get();
        const auto Window=Slate.FindWidgetWindow(Widget.ToSharedRef());
        const FGeometry& Geometry=Widget->GetCachedGeometry();
        const FVector2D Size(Geometry.GetLocalSize());
        if(!Window||Size.X<=0||Size.Y<=0)return false;
        const FVector2D Position=Geometry.LocalToAbsolute(Size*.5);
        const uint32 Pointer=FSlateApplication::CursorPointerIndex;
        Slate.ProcessMouseMoveEvent(FPointerEvent(Pointer,Position,Slate.GetCursorPos(),TSet<FKey>(),EKeys::Invalid,0.f,FModifierKeysState()));
        if(bClick)
        {
            const TSet<FKey> HoldingLeft={EKeys::LeftMouseButton};
            Slate.ProcessMouseButtonDownEvent(Window->GetNativeWindow(),FPointerEvent(Pointer,Position,Position,HoldingLeft,EKeys::LeftMouseButton,0.f,FModifierKeysState()));
            Slate.ProcessMouseButtonUpEvent(FPointerEvent(Pointer,Position,Position,TSet<FKey>(),EKeys::LeftMouseButton,0.f,FModifierKeysState()));
        }
        return true;
    }

    bool MoveHoverTestPointer(const TSharedPtr<SWidget>& Widget)
    {
        if(!Widget)return false;
        auto& Slate=FSlateApplication::Get();
        // Keep the offscreen hover independent of the desktop mouse position between frames.
        static const auto User=Slate.FindOrCreateVirtualUser(6);
        static FVector2D Previous=FVector2D::ZeroVector;
        const FGeometry& Geometry=Widget->GetCachedGeometry();
        const FVector2D Size(Geometry.GetLocalSize());
        if(Size.X<=0||Size.Y<=0)return false;
        const FVector2D Position=Geometry.LocalToAbsolute(Size*.5);
        Slate.ProcessMouseMoveEvent(FPointerEvent(User->GetUserIndex(),FSlateApplication::CursorPointerIndex,
            Position,Previous,TSet<FKey>(),EKeys::Invalid,0.f,FModifierKeysState()));
        Previous=Position;
        return true;
    }
}

void ACRController::CharacterMenuSmokeTick()
{
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRPosterSmoke"))&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA")))
    {
        if(!FConfigCacheIni::GetDestIniFilename(TEXT("GameUserSettings"),nullptr,*FPaths::GeneratedConfigDir()).Contains(TEXT("/QAFoundry/")))
        {FinishMenuSmoke(GetWorld(),1);return;}
        static int32 Phase=0;
        static float Due=0;
        const float Time=GetWorld()->GetTimeSeconds();
        auto Fail=[&](const TCHAR* Reason){UE_LOG(LogTemp,Error,TEXT("POSTER_SMOKE failed %d %s"),Phase,Reason);FinishMenuSmoke(GetWorld(),1);};
        if(Time>75.f){Fail(TEXT("Timeout"));return;}
        if(!bMenuMap||!Menu.IsValid()||Time<Due||Time<2.f)return;
        auto Click=[&](const TCHAR* Label){
            auto B=FindButton(Menu.ToSharedRef(),Label);
            if(!B||!B->IsEnabled()){Fail(Label);return;}
            B->SimulateClick();
        };
        auto Shot=[&](const TCHAR* Name){
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Screenshots")/FString::Printf(TEXT("Poster-%s.png"),Name),true,false);
        };
        switch(Phase)
        {
        case 0: if(!CRPosterFoley::AreAssetsReady()){Fail(TEXT("Foley assets"));return;}Shot(TEXT("Home"));break;
        case 1: Click(TEXT("ИГРАТЬ"));break;
        case 2: Shot(TEXT("Play"));break;
        case 3: Click(TEXT("Гонки"));break;
        case 4: Shot(TEXT("Circuit"));break;
        case 5: Click(TEXT("ГАРАЖ"));
            if(MenuPage!=EMenuPage::Vehicle||PendingPlayMode!=CRMenuArena::FoundryGarage||
               SelectedVehicle!=CRFoundryProgress::Selection()){Fail(TEXT("Circuit garage selection"));return;}
            ToggleMenu();break;
        case 6: Click(TEXT("ПИЛОТЫ"));break;
        case 7: if(PendingPlayMode!=CRMenuArena::PilotGallery||MenuPage!=EMenuPage::Character){Fail(TEXT("Pilot gallery"));return;}
            if(auto Card=FindTaggedButton(Menu.ToSharedRef(),TEXT("CharacterMirageSlot")))Card->SimulateClick();else{Fail(TEXT("Missing pilot"));return;}break;
        case 8: Shot(TEXT("Pilots"));break;
        case 9: ConfirmCharacter();break;
        case 10: if(MenuPage!=EMenuPage::Main){Fail(TEXT("Pilot return"));return;}Click(TEXT("ГАРАЖ"));break;
        case 11: if(!CharacterPreview||!CharacterPreview->VehicleReady())return;ChooseVehicle(25);break;
        case 12: if(!CharacterPreview||!CharacterPreview->VehicleReady()||CharacterPreview->VehicleThumbnailCount()<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels))return;Shot(TEXT("Garage"));break;
        case 13: ToggleMenu();break;
        case 14: Click(TEXT("НАСТРОЙКИ"));Click(TEXT("УПРАВЛЕНИЕ"));break;
        case 15: if(SettingsTab!=3){Fail(TEXT("Controls tab"));return;}
            Click(TEXT("Стрелки + Q W E"));
            if(SettingsDraft.RaceKeys[0]!=EKeys::Q||SettingsDraft.RaceKeys[1]!=EKeys::W){Fail(TEXT("Arrow preset"));return;}
            if(SettingsDraft.SetRaceKey(1,EKeys::Up)||!SettingsDraft.SetRaceKey(3,EKeys::F)){Fail(TEXT("Key conflict"));return;}
            SettingsDraft.Save();
            {FCRMenuPreferences Reload;Reload.Read();
             if(Reload.RaceKeys[1]!=EKeys::W||Reload.RaceKeys[3]!=EKeys::F){Fail(TEXT("Race key persistence"));return;}}
            CRPresentation::Current().Save();
            Shot(TEXT("Settings"));break;
        case 16: ToggleMenu();break;
        case 17: Click(TEXT("ОБ ИГРЕ"));break;
        case 18: Shot(TEXT("About"));break;
        case 19: ToggleMenu();break;
        case 20: if(MenuPage!=EMenuPage::Main){Fail(TEXT("Main return"));return;} Click(TEXT("ИГРАТЬ"));break;
        case 21: Click(TEXT("Дерби"));break;
        case 22: Click(TEXT("Командное дерби"));if(!CRMenuArena::TrioSelected(*this)){Fail(TEXT("Team card"));return;}
            Click(TEXT("Каждый за себя"));if(CRMenuArena::TrioSelected(*this)){Fail(TEXT("Solo card"));return;}Shot(TEXT("Derby"));break;
        case 23: Click(TEXT("С ботами"));break;
        case 24: if(!CharacterPreview||!CharacterPreview->VehicleReady())return; Click(TEXT("Продолжить"));break;
        case 25: if(MenuPage!=EMenuPage::Preparation){Fail(TEXT("Missing preparation"));return;} Click(TEXT("Горная мастерская"));break;
        case 26: Shot(TEXT("Setup"));break;
        case 27: ToggleMenu();ToggleMenu();Click(TEXT("Найти матч"));break;
        case 28: if(MenuPage!=EMenuPage::FindRoom){Fail(TEXT("Search"));return;}Shot(TEXT("Discovery"));break;
        case 29: ToggleMenu();if(MenuPage!=EMenuPage::Derby){Fail(TEXT("Search back"));return;}
            UE_LOG(LogTemp,Display,TEXT("POSTER_SMOKE success"));FinishMenuSmoke(GetWorld(),0);break;
        default: return;
        }
        ++Phase;Due=Time+(Phase==8||Phase==12?1.8f:.48f);
        return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryMenuSmoke"))&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))&&
       !FConfigCacheIni::GetDestIniFilename(TEXT("GameUserSettings"),nullptr,*FPaths::GeneratedConfigDir()).Contains(TEXT("/QAFoundry/")))
    {
        UE_LOG(LogTemp,Error,TEXT("CR_FOUNDRY_MENU_FAILED needs a QAFoundry settings file"));
        FinishMenuSmoke(GetWorld(),1);return;
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryMenuSmoke"))&&FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA")))
    {
        static int32 Step=0,Paint=0;
        static float At=0.f;
        const float Time=GetWorld()->GetTimeSeconds();
        auto Fail=[&](const TCHAR* Why){
            UE_LOG(LogTemp,Error,TEXT("CR_FOUNDRY_MENU_FAILED stage=%d reason=%s"),Step,Why);
            FinishMenuSmoke(GetWorld(),1);
        };
        if(Time>95.f){Fail(TEXT("Timeout"));return;}
        if(!bMenuMap||!Menu.IsValid()||Time<At||Time<2.5f)return;
        auto Click=[&](const TCHAR* Caption){
            auto B=FindButton(Menu.ToSharedRef(),Caption);
            if(!B||!B->IsEnabled()){Fail(Caption);return;}
            B->SimulateClick();
        };
        auto Shot=[](const FString& S){
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Screenshots")/(TEXT("MenuFoundry-")+S+TEXT(".png")),true,false);
        };
        switch(Step)
        {
        case 0: Click(TEXT("ИГРАТЬ"));break;
        case 1: Click(TEXT("Гонки"));break;
        case 2: Shot(TEXT("Mode"));break;
        case 3: {
            const bool Polar=FParse::Param(FCommandLine::Get(),TEXT("CRPortMenu"));
            const bool River=FParse::Param(FCommandLine::Get(),TEXT("CRRiverMenu"));
            auto Card=FindTaggedButton(Menu.ToSharedRef(),Polar?TEXT("RacePort"):River?TEXT("RaceRiver"):TEXT("RacePass"));
            if(!Card||!Card->IsEnabled()){Fail(TEXT("Course unavailable"));return;}
            Card->SimulateClick();
            if(bPolarRace!=Polar||bRiverRace!=River){Fail(TEXT("Wrong course"));return;}
            break;
        }
        case 4:
            if(PendingPlayMode!=CRMenuArena::Foundry||MenuPage!=EMenuPage::Vehicle){Fail(TEXT("Wrong garage"));return;}
            ChooseVehicle(25);break;
        case 5: if(!CharacterPreview||!CharacterPreview->VehicleReady()||CharacterPreview->VehicleThumbnailCount()<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels))return;
            OpenVehicleStyles();PreviewStyle(0);break;
        case 6:
            if(!CharacterPreview||!CharacterPreview->VehicleStyleReady())return;
            {static int32 WaitFrames=0;
            if(++WaitFrames<11)return;
            WaitFrames=0;}
            Shot(FString::Printf(TEXT("Paint%d"),Paint));break;
        case 7:
            if(++Paint<=8){PreviewStyle(Paint);Step=5;break;}
            SetMenuPage(EMenuPage::Vehicle);ChooseVehicle(23);break;
        case 8: if(!CharacterPreview||!CharacterPreview->VehicleReady()||CharacterPreview->VehicleThumbnailCount()<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels))return;Shot(TEXT("Tesak"));break;
        case 9: Click(TEXT("Продолжить"));break;
        case 10: if(MenuPage!=EMenuPage::Preparation){Fail(TEXT("Missing preparation"));return;}
            Shot(TEXT("Prepare"));break;
        case 11: Click(TEXT("Сменить пилота"));break;
        case 12:
        {
            if(MenuPage!=EMenuPage::Character){Fail(TEXT("Missing roster"));return;}
            auto Card=FindTaggedButton(Menu.ToSharedRef(),TEXT("CharacterMirageSlot"));
            if(!Card){Fail(TEXT("No pilot button"));return;}
            Card->SimulateClick();break;
        }
        case 13: if(FPlatformTime::Seconds()-CharacterRevealStartedAt<.25)return;Shot(TEXT("Pilot"));break;
        case 14: Click(TEXT("ВЫБРАТЬ"));break;
        case 15: Click(TEXT("НА СТАРТ"));Step=19;UE_LOG(LogTemp,Display,TEXT("CR_FOUNDRY_MENU_LAUNCH selected=%d"),SelectedVehicle);break;
        default: return;
        }
        ++Step;At=Time+(Step==8?3.2f:.49f);
        return;
    }
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRMirageMenuSmoke")))return;
    static const bool bCaptureAll=FParse::Param(FCommandLine::Get(),TEXT("CRRosterCaptureAll"));
    static const int32 MatchSelection=[]()
    {
        int32 Selection=CRCharacters::MirageSelection;
        FParse::Value(FCommandLine::Get(),TEXT("CRRosterMatchSelection="),Selection);
        return Selection;
    }();
    constexpr int32 InitialCharacter=1;
    static int32 Stage=0,SavedCharacter=-1,SavedVehicle=-1,RosterModel=0;
    static double Began=FPlatformTime::Seconds(),Transition=Began;
    if(Stage<0)return;
    const double Now=FPlatformTime::Seconds();
    const auto Finish=[&](bool bPassed,const TCHAR* Detail)
    {
        if(SavedCharacter>=0)CRCharacters::SaveSelection(SavedCharacter);
        if(SavedVehicle>=0)
        {
            GConfig->SetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),SavedVehicle,GGameUserSettingsIni);
            GConfig->Flush(false,GGameUserSettingsIni);
        }
        if(bPassed)
        {
            UE_LOG(LogTemp,Display,TEXT("CR_MIRAGE_MENU_OK %s"),Detail);
        }
        else
        {
            UE_LOG(LogTemp,Error,TEXT("CR_MIRAGE_MENU_FAILED stage=%d %s"),Stage,Detail);
        }
        Stage=-1;
        FinishMenuSmoke(GetWorld(),bPassed?0:1);
    };
    const auto Capture=[](const TCHAR* Name)
    {
        FString Dir;
        if(!FParse::Value(FCommandLine::Get(),TEXT("CRMenuQAOutput="),Dir))
            Dir=FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews/MirageCharacterMenu"));
        IFileManager::Get().MakeDirectory(*Dir,true);
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir,Name),true,false);
    };
    const auto CountTag=[](const auto& Count,const TSharedRef<SWidget>& Widget,FName Tag)->int32
    {
        int32 Result=Widget->GetTag()==Tag?1:0;
        auto* Children=Widget->GetChildren();
        for(int32 Index=0;Index<Children->Num();++Index)Result+=Count(Count,Children->GetChildAt(Index),Tag);
        return Result;
    };
    const auto IsMirageHighlighted=[&]()
    {
        if(!Menu.IsValid())return false;
        const auto Portrait=FindTaggedWidget(Menu.ToSharedRef(),TEXT("CharacterPortraitFace"));
        return Portrait.IsValid()&&StaticCastSharedPtr<CRCharacterMenuStyle::SMiragePortrait>(Portrait)->IsSelected();
    };
    const auto IsUncommitted=[&]()
    {
        int32 Stored=INDEX_NONE;
        return SelectedCharacter==InitialCharacter&&
            GConfig->GetInt(TEXT("CrashEscape.Profile"),TEXT("CharacterStyle"),Stored,GGameUserSettingsIni)&&
            Stored==InitialCharacter;
    };
    const auto SlotTag=[](int32 Selection)
    {
        return Selection==CRCharacters::MirageSelection?FName(TEXT("CharacterMirageSlot")):
            FName(*FString::Printf(TEXT("CharacterRosterSlot%d"),Selection));
    };
    const auto RosterSelectionWithoutMirage=[](int32 Index)
    {
        return CRCharacters::ModelSelection(Index<CRCharacters::ModelCount-1?Index:Index+1);
    };
    const auto ClickCard=[&](int32 Selection)
    {
        return Menu.IsValid()&&MovePointerToWidget(FindTaggedButton(Menu.ToSharedRef(),SlotTag(Selection)),true);
    };
    const auto FindRim=[&](int32 Selection)
    {
        const auto Card=FindTaggedButton(Menu.ToSharedRef(),SlotTag(Selection));
        const auto Rim=Card?FindTaggedWidget(Card.ToSharedRef(),TEXT("CharacterRosterHover")):nullptr;
        return StaticCastSharedPtr<CRCharacterMenuStyle::SRosterHover>(Rim);
    };
    const auto ValidateSelection=[&](int32 Selection)
    {
        if(MenuPage!=EMenuPage::Character||!Menu.IsValid()||!IsUncommitted()||
            (CharacterPreview&&CharacterPreview->AnyModelVisible()))return false;
        const bool bPicked=Selection!=INDEX_NONE;
        const auto Screen=Menu.ToSharedRef();
        const auto Preview=FindTaggedWidget(Screen,TEXT("CharacterIllustratedPreview"));
        const auto Name=FindTaggedWidget(Screen,TEXT("CharacterIllustratedName"));
        const auto Art=FindTaggedWidget(Screen,TEXT("CharacterIllustrationArt"));
        const auto Confirm=FindTaggedButton(Screen,TEXT("CharacterConfirm"));
        if(!Preview||!Confirm||!Art||Preview->GetVisibility().IsVisible()!=bPicked||
            Confirm->IsEnabled()!=bPicked||IsMirageHighlighted()!=(Selection==CRCharacters::MirageSelection)||
            DraftCharacterSelection!=Selection)return false;
        if(StaticCastSharedPtr<CRCharacterMenuStyle::SIllustratedPreview>(Art)->GetSelection()!=Selection)return false;
        for(int32 Model=0;Model<CRCharacters::RosterCount-1;++Model)
        {
            const int32 Candidate=RosterSelectionWithoutMirage(Model);
            const auto Card=FindTaggedButton(Screen,SlotTag(Candidate));
            const auto Portrait=Card?FindTaggedWidget(Card.ToSharedRef(),TEXT("CharacterRosterPortrait")):nullptr;
            if(!Portrait||StaticCastSharedPtr<CRCharacterMenuStyle::SRosterPortrait>(Portrait)->IsSelected()!=(Candidate==Selection))
                return false;
        }
        return !bPicked||(Name&&WidgetText(Name.ToSharedRef())==CRCharacters::ModelName(Selection));
    };
    if(Now-Began>100.){Finish(false,TEXT("Timeout"));return;}
    if(Stage==0&&bMenuMap&&Menu.IsValid())
    {
        if(!CRCharacterMenuStyle::IsRosterSelection(MatchSelection))
        {Finish(false,TEXT("CRRosterMatchSelection must name a roster selection"));return;}
        SavedCharacter=SelectedCharacter;
        SavedVehicle=SelectedVehicle;
        SelectedCharacter=InitialCharacter;
        CRCharacters::SaveSelection(SelectedCharacter);
        BeginCharacterSelection(0);
        ChooseVehicle(int32(ECRVehicleKind::Muscle));
        Stage=1;
        return;
    }
    const auto OpenPilot=[&]()
    {
        if(MenuPage!=EMenuPage::Preparation||PendingPlayMode!=0||!Menu.IsValid()||ActorHasTag(TEXT("CR_Loading")))return false;
        const auto Button=FindButton(Menu.ToSharedRef(),TEXT("Сменить пилота"));
        if(!Button||!Button->IsEnabled())return false;
        Button->SimulateClick();
        return MenuPage==EMenuPage::Character&&Menu.IsValid();
    };
    if(Stage==1&&CharacterPreview&&CharacterPreview->VehicleReady())
    {
        ConfirmVehicle();
        if(!OpenPilot()){Finish(false,TEXT("Vehicle confirmation did not offer pilot selection from preparation"));return;}
        auto Screen=Menu.ToSharedRef();
        if(CountTag(CountTag,Screen,TEXT("CharacterEmptySlot"))!=0||
            CountTag(CountTag,Screen,TEXT("CharacterPortraitFace"))!=1||
            CountTag(CountTag,Screen,TEXT("CharacterRosterPortrait"))!=CRCharacters::RosterCount-1)
        {Finish(false,TEXT("Expected only occupied slots and one Mirage portrait"));return;}
        for(int32 Model=0;Model<CRCharacters::RosterCount;++Model)
        {
            const int32 Selection=CRCharacters::ModelSelection(Model);
            const FName Tag=SlotTag(Selection);
            const auto Card=FindTaggedButton(Screen,Tag);
            if(!Card||!Card->IsEnabled()||CountTag(CountTag,Screen,Tag)!=1)
            {Finish(false,*FString::Printf(TEXT("Missing or duplicated roster button for selection %d"),Selection));return;}
        }
        Stage=2;
        Transition=Now;
        return;
    }
    if(Stage==2&&Now-Transition>.35)
    {
        if(!ValidateSelection(INDEX_NONE)){Finish(false,TEXT("Character page must start unselected with no illustration and disabled confirmation"));return;}
        const auto Screen=Menu.ToSharedRef();
        if(!MovePointerToWidget(FindTaggedWidget(Screen,TEXT("CharacterConfirm")),true)||!ValidateSelection(INDEX_NONE)||
            ActorHasTag(TEXT("CR_Loading")))
        {Finish(false,TEXT("Disabled confirmation changed selection"));return;}
        Capture(TEXT("02-character-unselected.png"));
        Transition=Now;
        Stage=bCaptureAll?20:3;
        return;
    }
    if(Stage>=20&&Stage<=26&&!FScreenshotRequest::IsScreenshotRequested())
    {
        const auto Screen=Menu.ToSharedRef();
        const auto Card=FindTaggedButton(Screen,SlotTag(CRCharacters::ModelSelection(0)));
        const auto Hover=Card?FindTaggedWidget(Card.ToSharedRef(),TEXT("CharacterRosterHover")):nullptr;
        if(!Hover){Finish(false,TEXT("Missing roster hover animation widget"));return;}
        const auto Animation=StaticCastSharedPtr<CRCharacterMenuStyle::SRosterHover>(Hover);
        if(Stage==20)
        {
            if(!MoveHoverTestPointer(Card)||!Animation->IsHoverAnimating()||!ValidateSelection(INDEX_NONE))
            {Finish(false,TEXT("Pointer entry must animate the unselected border without revealing the illustration"));return;}
        }
        else if(Stage==26)
        {
            if(!MoveHoverTestPointer(FindTaggedWidget(Screen,TEXT("CharacterBack")))||
                Animation->IsHoverAnimating()||!ValidateSelection(INDEX_NONE))
            {Finish(false,TEXT("Roster hover animation must stop on pointer exit"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_HOVER_OK enter=1 leave=1 draft_unchanged=1 samples=5"));
            Stage=3;
            Transition=Now;
            return;
        }
        else
        {
            if(Now-Transition<(Stage==21?.12:.22))return;
            if(!Animation->IsHoverAnimating()||!ValidateSelection(INDEX_NONE))
            {Finish(false,TEXT("Hover animation stopped while the pointer was still over the unselected card"));return;}
            static constexpr const TCHAR* Frames[]={TEXT("05-roster-hover-a.png"),TEXT("06-roster-hover-b.png"),
                TEXT("07-roster-hover-c.png"),TEXT("08-roster-hover-d.png"),TEXT("09-roster-hover-e.png")};
            Capture(Frames[Stage-21]);
        }
        ++Stage;
        Transition=Now;
        return;
    }
    if(Stage==3&&Now-Transition>.35)
    {
        if(!ClickCard(CRCharacters::MirageSelection))
        {Finish(false,TEXT("Missing Mirage button geometry"));return;}
        if(FadingCharacterSelection!=INDEX_NONE||!bAnimateCharacterSelection)
        {Finish(false,TEXT("First selection must reveal the incoming portrait on its own"));return;}
        Transition=Now;
        Stage=4;
        return;
    }
    if(Stage==4&&Now-Transition>.3)
    {
        if(!ValidateSelection(CRCharacters::MirageSelection))
        {
            const auto Screen=Menu.ToSharedRef();
            const auto Preview=FindTaggedWidget(Screen,TEXT("CharacterIllustratedPreview"));
            const auto Name=FindTaggedWidget(Screen,TEXT("CharacterIllustratedName"));
            const auto Confirm=FindTaggedButton(Screen,TEXT("CharacterConfirm"));
            UE_LOG(LogTemp,Error,TEXT("CR_MIRAGE_MENU_STATE draft=%d selected=%d highlight=%d left=%d confirm=%d name=%s"),
                DraftCharacterSelection,SelectedCharacter,IsMirageHighlighted(),Preview&&Preview->GetVisibility().IsVisible(),
                Confirm&&Confirm->IsEnabled(),Name?*WidgetText(Name.ToSharedRef()):TEXT("missing"));
            Finish(false,TEXT("Click must highlight the portrait and reveal the illustration without committing selection"));
            return;
        }
        if(bCaptureAll)
        {
            const auto Screen=Menu.ToSharedRef();
            const auto Selected=FindTaggedButton(Screen,SlotTag(CRCharacters::MirageSelection));
            const int32 NeighborSelection=CRCharacters::ModelSelection(0);
            const auto Neighbor=FindTaggedButton(Screen,SlotTag(NeighborSelection));
            const auto SelectedRim=FindRim(CRCharacters::MirageSelection);
            const auto NeighborRim=FindRim(NeighborSelection);
            const auto Back=FindTaggedWidget(Screen,TEXT("CharacterBack"));
            if(!SelectedRim||!NeighborRim||!MoveHoverTestPointer(Selected)||SelectedRim->IsHoverAnimating()||
                !MoveHoverTestPointer(Neighbor)||!NeighborRim->IsHoverAnimating()||!MovePointerToWidget(Back)||
                !MoveHoverTestPointer(Back)||!SelectedRim->IsSelectionAnimating()||NeighborRim->IsSelectionAnimating()||
                !ValidateSelection(CRCharacters::MirageSelection))
            {Finish(false,TEXT("Selection glow must stay active after the pointer leaves"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_ROSTER_SELECTED_RIM_OK persistent=1 neighbor_sweep=1"));
        }
        Capture(TEXT("03-character.png"));
        Stage=bCaptureAll?44:40;
        Transition=Now;
        return;
    }
    if((Stage==44||Stage==45)&&Now-Transition>.38&&!FScreenshotRequest::IsScreenshotRequested())
    {
        const auto Rim=FindRim(CRCharacters::MirageSelection);
        if(!Rim||!Rim->IsSelectionAnimating()||Rim->IsHoverAnimating())
        {Finish(false,TEXT("Selection glow stopped with the pointer away"));return;}
        Capture(Stage==44?TEXT("10-roster-selected-a.png"):TEXT("11-roster-selected-b.png"));
        Stage=Stage==44?45:40;
        Transition=Now;
        return;
    }
    if((Stage==40&&Now-Transition>.3)||(Stage==42&&!FScreenshotRequest::IsScreenshotRequested()))
    {
        if(Stage==40&&RosterModel>0)
        {
            const int32 Selection=RosterSelectionWithoutMirage(RosterModel-1);
            if(!ValidateSelection(Selection))
            {Finish(false,*FString::Printf(TEXT("Wrong illustration or draft for selection %d"),Selection));return;}
            if(bCaptureAll)
            {
                // Let the viewport finish the screenshot before changing the active card.
                Capture(*FString::Printf(TEXT("roster-%02d.png"),RosterModel-1));
                Stage=42;
                return;
            }
        }
        Stage=40;
        if(RosterModel<CRCharacters::RosterCount-1)
        {
            const int32 Selection=RosterSelectionWithoutMirage(RosterModel++);
            const int32 Previous=DraftCharacterSelection;
            if(!ClickCard(Selection))
            {Finish(false,*FString::Printf(TEXT("Missing roster button geometry for selection %d"),Selection));return;}
            if(FadingCharacterSelection!=Previous||!bAnimateCharacterSelection)
            {Finish(false,TEXT("Changing characters must fade out the previous illustration"));return;}
            const auto PreviousRim=FindRim(Previous);
            const auto CurrentRim=FindRim(Selection);
            if(!PreviousRim||!CurrentRim||PreviousRim->IsSelectionAnimating()||!CurrentRim->IsSelectionAnimating())
            {Finish(false,TEXT("Glow must follow the current choice"));return;}
            Transition=Now;
            return;
        }
        Capture(TEXT("04-character-last-roster.png"));
        Stage=41;
        Transition=Now;
        return;
    }
    if(Stage==41&&Now-Transition>.35)
    {
        const int32 Pilot=CRCharacters::ModelSelection(0);
        if(!ClickCard(CRCharacters::MirageSelection)||DraftCharacterSelection!=CRCharacters::MirageSelection||
            !ClickCard(Pilot)||DraftCharacterSelection!=Pilot||FadingCharacterSelection!=INDEX_NONE||bAnimateCharacterSelection)
        {Finish(false,TEXT("Rapid roster clicks must keep the last selection"));return;}
        Stage=5;
        Transition=Now;
        return;
    }
    if(Stage==5&&Now-Transition>.35)
    {
        if(!ValidateSelection(CRCharacters::ModelSelection(0)))
        {Finish(false,TEXT("Fast switching left the wrong illustration or selection"));return;}
        if(!MovePointerToWidget(FindTaggedButton(Menu.ToSharedRef(),TEXT("CharacterBack")),true))
        {Finish(false,TEXT("Missing back button geometry"));return;}
        if(MenuPage!=EMenuPage::Preparation||PendingPlayMode!=0||SelectedVehicle!=int32(ECRVehicleKind::Muscle)||!IsUncommitted())
        {Finish(false,TEXT("Back did not restore preparation or committed the draft character"));return;}
        ToggleMenu();
        if(MenuPage!=EMenuPage::Vehicle||SelectedVehicle!=int32(ECRVehicleKind::Muscle)||!IsUncommitted())
        {Finish(false,TEXT("Back from preparation lost the car or saved an unconfirmed character"));return;}
        Stage=6;
        return;
    }
    if(Stage==6&&CharacterPreview&&CharacterPreview->VehicleReady())
    {
        ConfirmVehicle();
        if(!OpenPilot()){Finish(false,TEXT("Could not reopen pilot selection from preparation"));return;}
        Stage=7;
        Transition=Now;
        return;
    }
    if(Stage==7&&Now-Transition>.35)
    {
        if(!ValidateSelection(INDEX_NONE)||!ClickCard(MatchSelection))
        {Finish(false,TEXT("Returning to character selection must discard the draft and allow a new click"));return;}
        Stage=8;
        Transition=Now;
        return;
    }
    if(Stage==8&&Now-Transition>.35)
    {
        if(!ValidateSelection(MatchSelection)||!MovePointerToWidget(FindTaggedButton(Menu.ToSharedRef(),TEXT("CharacterConfirm")),true)||
            SelectedCharacter!=MatchSelection||CRCharacters::LoadSelection()!=MatchSelection||
            MenuPage!=EMenuPage::Preparation||!Menu.IsValid()||PendingPlayMode!=0||
            SelectedVehicle!=int32(ECRVehicleKind::Muscle)||ActorHasTag(TEXT("CR_Loading")))
        {Finish(false,TEXT("Pilot confirmation must save the choice and return to preparation"));return;}
        const auto StartButton=FindButton(Menu.ToSharedRef(),TEXT("Начать матч"));
        if(!StartButton||!StartButton->IsEnabled()){Finish(false,TEXT("Start button unavailable"));return;}
        StartButton->SimulateClick();
        if(!ActorHasTag(TEXT("CR_Loading"))){Finish(false,TEXT("Start button did not launch match"));return;}
        Stage=9;
        return;
    }
    if(Stage==9&&!bMenuMap)
    {
        const auto* Driver=Cast<ACRDriver>(GetPawn());
        if(Driver&&Driver->Vehicle)
        {
            if(Driver->ColorIndex!=MatchSelection||Driver->Vehicle->Kind!=ECRVehicleKind::Muscle)
            {Finish(false,TEXT("Match did not spawn the confirmed character and vehicle"));return;}
            Finish(true,
                *FString::Printf(TEXT("active=%d empty=0 preview=illustrated click=1 selection=themed rapid_switch=1 committed_on_confirm=1 back_reset=1 match=%s selection_id=%d"),
                    CRCharacters::RosterCount,MatchSelection==CRCharacters::MirageSelection?TEXT("mirage"):TEXT("roster"),Driver->ColorIndex));
        }
    }
#endif
}
void ACRController::NocturneSmokeTick()
{
#if !UE_BUILD_SHIPPING
 static const FString ArenaSmoke=[]()
 {
  FString Arena;
  FParse::Value(FCommandLine::Get(),TEXT("CRMenuArenaSmoke="),Arena);
  return Arena;
 }();
 if(!ArenaSmoke.IsEmpty())
 {
  static int32 Stage=0,SavedCharacter=INDEX_NONE,SavedVehicle=INDEX_NONE;
  static const double Started=FPlatformTime::Seconds();
  const bool bOval=ArenaSmoke==TEXT("Oval");
  const bool bHostTest=ArenaSmoke==TEXT("TrioHost");
  const bool bGuestTest=ArenaSmoke==TEXT("TrioGuest");
  const bool bQuickTest=ArenaSmoke==TEXT("TrioQuick");
  const bool bTeamMatch=bQuickTest||bHostTest||bGuestTest||ArenaSmoke==TEXT("Trio");
  const bool bWorkshop=bTeamMatch||ArenaSmoke==TEXT("MountainWorkshop");
  const bool bPair=bGuestTest||(bHostTest&&FParse::Param(FCommandLine::Get(),TEXT("CRTrioExpectGuest")));
  const bool bRestart=bTeamMatch&&FParse::Param(FCommandLine::Get(),TEXT("CRTrioRematch"));
  static const FString QuickShots=[]()
  {
   FString Folder;
   FParse::Value(FCommandLine::Get(),TEXT("CRTrioMenuShots="),Folder);
   return Folder;
  }();
  static TWeakObjectPtr<UWorld> FirstRound;
  static bool bReadySent=false,bCountdown=false;
  static FString CompletedPair;
  static double PairDeadline=0.;
  const auto Finish=[&](bool bPassed,const FString& Detail)
  {
   if(SavedCharacter!=INDEX_NONE)CRCharacters::SaveSelection(SavedCharacter);
   if(SavedVehicle!=INDEX_NONE)
   {
    GConfig->SetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),SavedVehicle,GGameUserSettingsIni);
    GConfig->Flush(false,GGameUserSettingsIni);
   }
   if(bPassed){UE_LOG(LogTemp,Display,TEXT("CR_MENU_ARENA_SMOKE_OK %s"),*Detail);}
   else {UE_LOG(LogTemp,Error,TEXT("CR_MENU_ARENA_SMOKE_FAILED stage=%d %s"),Stage,*Detail);}
   Stage=-1;
   FinishMenuSmoke(GetWorld(),bPassed?0:1);
  };
  const auto Click=[&](const TCHAR* Label)
  {
   const auto Button=Menu.IsValid()?FindButton(Menu.ToSharedRef(),Label):nullptr;
   if(!Button||!Button->IsEnabled()){Finish(false,FString::Printf(TEXT("Unavailable button %s"),Label));return false;}
   Button->SimulateClick();
   return true;
  };
  if(Stage<0)return;
  if(!bOval&&!bWorkshop&&ArenaSmoke!=TEXT("CrashBowl")){Finish(false,TEXT("Unknown arena"));return;}
  if(FPlatformTime::Seconds()-Started>90.){Finish(false,TEXT("Timeout"));return;}
  if(Stage==0&&bMenuMap&&Menu.IsValid())
  {
   SavedCharacter=SelectedCharacter;
   SavedVehicle=SelectedVehicle;
   if(!Click(TEXT("ИГРАТЬ")))return;
   if(MenuPage!=EMenuPage::Play||!FindButton(Menu.ToSharedRef(),TEXT("Гонки"))||FindButton(Menu.ToSharedRef(),TEXT("С ботами")))
   {Finish(false,TEXT("Expected derby and racing categories before match actions"));return;}
   if(!Click(TEXT("Дерби")))return;
   if(MenuPage!=EMenuPage::Derby||CRMenuArena::TrioSelected(*this)||!FindButton(Menu.ToSharedRef(),TEXT("Найти матч"))||
      FindButton(Menu.ToSharedRef(),TEXT("Овал"))||FindButton(Menu.ToSharedRef(),TEXT("CrashBowl")))
   {Finish(false,TEXT("Solo derby should not expose quick teams or arena selection"));return;}
   if(bTeamMatch)
   {
    if(!Click(TEXT("Командное дерби")))return;
    if(MenuPage!=EMenuPage::Derby||!CRMenuArena::TrioSelected(*this)||!FindButton(Menu.ToSharedRef(),TEXT("Найти матч")))
    {Finish(false,TEXT("Teams must select workshop and enable quick search"));return;}
    if(!Click(TEXT("Каждый за себя")))return;
    if(CRMenuArena::TrioSelected(*this)||!FindButton(Menu.ToSharedRef(),TEXT("Найти матч")))
    {Finish(false,TEXT("Leaving teams retained quick search or trio rules"));return;}
    if(!Click(TEXT("Командное дерби")))return;
    if(!CRMenuArena::TrioSelected(*this)){Finish(false,TEXT("Could not reselect teams"));return;}
   }
   if(bQuickTest)
   {
    if(!Click(TEXT("Найти матч")))return;
    if(MenuPage!=EMenuPage::Vehicle||PendingPlayMode!=CRMenuArena::QuickTrio)
    {Finish(false,TEXT("Quick selection did not open the vehicle step"));return;}
    ToggleMenu();
    if(MenuPage!=EMenuPage::Derby||!CRMenuArena::TrioSelected(*this))
    {Finish(false,TEXT("Back lost quick selection"));return;}
    if(!QuickShots.IsEmpty())
    {
     IFileManager::Get().MakeDirectory(*QuickShots,true);
     FScreenshotRequest::RequestScreenshot(QuickShots/TEXT("play.png"),true,false);
    }
   }
   Stage=6;
  }
  const int32 ExpectedMode=bQuickTest?CRMenuArena::QuickTrio:bHostTest?1:bGuestTest?2:0;
  const EMenuPage ExpectedPage=bHostTest?EMenuPage::CreateRoom:bGuestTest?EMenuPage::Connect:EMenuPage::Preparation;
  const auto TargetArena=bWorkshop?CRMenuArena::EChoice::Workshop:bOval?CRMenuArena::EChoice::Oval:CRMenuArena::EChoice::Bowl;
  if(Stage==6)
  {
   if(bQuickTest&&FScreenshotRequest::IsScreenshotRequested())return;
   if(!Click(bQuickTest?TEXT("Найти матч"):bHostTest?TEXT("Создать комнату"):bGuestTest?TEXT("Войти по коду"):TEXT("С ботами")))return;
   if(MenuPage!=EMenuPage::Vehicle||PendingPlayMode!=ExpectedMode||CRMenuArena::TrioSelected(*this)!=bTeamMatch)
   {Finish(false,TEXT("Garage did not open in requested mode"));return;}
   ChooseVehicle(int32(ECRVehicleKind::Muscle));
   Stage=1;
   return;
  }
  if(Stage==1&&CharacterPreview&&CharacterPreview->VehicleReady())
  {
   if(!Click(TEXT("Продолжить")))return;
   if(MenuPage!=ExpectedPage||PendingPlayMode!=ExpectedMode||!Menu.IsValid()||ActorHasTag(TEXT("CR_Loading")))
   {Finish(false,TEXT("Vehicle did not lead to the requested preparation page"));return;}
   if(bTeamMatch)
   {
    if(!CRMenuArena::TrioSelected(*this)||CRMenuArena::Selected(*this,bConceptMenuArena)!=TargetArena||
       FindButton(Menu.ToSharedRef(),TEXT("Овал"))||FindButton(Menu.ToSharedRef(),TEXT("CrashBowl"))||
       FindButton(Menu.ToSharedRef(),TEXT("Каждый за себя"))||FindButton(Menu.ToSharedRef(),TEXT("Командное дерби")))
    {Finish(false,TEXT("Team preparation must keep the workshop fixed"));return;}
    if(bHostTest&&!WidgetText(Menu.ToSharedRef()).Contains(TEXT("6 мест")))
    {Finish(false,TEXT("Room did not inherit six team slots"));return;}
    if(bGuestTest)
    {
     JoinAddress=TEXT("127.0.0.1:7777");
     FParse::Value(FCommandLine::Get(),TEXT("CRTrioJoin="),JoinAddress);
    }
   }
   else
   {
    const auto Alternate=bOval?CRMenuArena::EChoice::Bowl:CRMenuArena::EChoice::Oval;
    if(!Click(CRMenuArena::Label(Alternate)))return;
    if(MenuPage!=ExpectedPage||CRMenuArena::Selected(*this,bConceptMenuArena)!=Alternate)
    {Finish(false,TEXT("Alternate arena did not select in preparation"));return;}
    if(!Click(CRMenuArena::Label(TargetArena)))return;
    if(MenuPage!=ExpectedPage||CRMenuArena::Selected(*this,bConceptMenuArena)!=TargetArena||
       CRMenuArena::TrioSelected(*this)||FindButton(Menu.ToSharedRef(),TEXT("Найти матч")))
    {Finish(false,TEXT("Solo arena switch changed mode or left preparation"));return;}
   }
   const FString Code=JoinAddress;
   if(!Click(TEXT("Сменить пилота")))return;
   if(MenuPage!=EMenuPage::Character||!Menu.IsValid()){Finish(false,TEXT("Character selection did not open"));return;}
   const auto Card=FindTaggedButton(Menu.ToSharedRef(),TEXT("CharacterMirageSlot"));
   if(!Card){Finish(false,TEXT("Missing character card"));return;}
   Card->SimulateClick();
   const auto Confirm=FindTaggedButton(Menu.ToSharedRef(),TEXT("CharacterConfirm"));
   if(!Confirm||!Confirm->IsEnabled()){Finish(false,TEXT("Character confirmation unavailable"));return;}
   Confirm->SimulateClick();
   if(MenuPage!=ExpectedPage||PendingPlayMode!=ExpectedMode||!Menu.IsValid()||ActorHasTag(TEXT("CR_Loading"))||
      SelectedCharacter!=CRCharacters::MirageSelection||SelectedVehicle!=int32(ECRVehicleKind::Muscle)||
      CRMenuArena::Selected(*this,bConceptMenuArena)!=TargetArena||CRMenuArena::TrioSelected(*this)!=bTeamMatch||
      (bGuestTest&&JoinAddress!=Code))
   {Finish(false,TEXT("Pilot confirmation changed the preparation route, arena, car or join code"));return;}
   if(!Click(bQuickTest?TEXT("Найти матч"):bHostTest?TEXT("Создать комнату"):bGuestTest?TEXT("Войти по коду"):TEXT("Начать матч")))return;
   Stage=2;
   return;
  }
  if(Stage==5)
  {
   if(FPlatformTime::Seconds()>=PairDeadline)Finish(true,CompletedPair);
   return;
  }
  if(Stage==3&&!bMenuMap)
  {
   if(!bResultsShown||!Menu.IsValid())return;
   if(bHostTest&&bPair)
   {
    const auto* Results=GetWorld()->GetGameState<ACRGameState>();
    if(Results&&Results->RestartAt-Results->GetServerWorldTimeSeconds()>16.5f)return;
   }
   Stage=4;
   if(!bGuestTest)Click(TEXT("Ещё матч"));
   return;
  }
  if((Stage==2||Stage==4)&&!bMenuMap)
  {
   if(Stage==4&&FirstRound.Get()==GetWorld())return;
   const FString Arena=UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName());
   const TCHAR* Expected=bWorkshop?TEXT("/Game/Maps/MountainWorkshop"):bOval?TEXT("/Game/Maps/CrashBowlConcept"):TEXT("/Game/Maps/CrashBowl");
   if(Arena!=Expected){Finish(false,FString::Printf(TEXT("Loaded %s instead of %s"),*Arena,Expected));return;}
   const auto* State=GetWorld()->GetGameState<ACRGameState>();
   const auto* Driver=Cast<ACRDriver>(GetPawn());
   if(!State||!Driver)return;
   if(CRTrio::Active(GetWorld())!=bTeamMatch)
   {
    if(bGuestTest&&GetWorld()->GetTimeSeconds()<5.f)return;
    Finish(false,TEXT("Replicated team format does not match the selected host mode"));return;
   }
   if(bQuickTest)
   {
    if(!State->bWaitingForHost||GetNetMode()!=NM_ListenServer)
    {Finish(false,TEXT("Quick search must enter a waiting listen room"));return;}
    if(!bRoomMenuVisible||!Menu.IsValid()||State->MatchRoster.Num()!=1)return;
    const auto Visible=[&](const TCHAR* Label)
    {
     const auto Button=FindButton(Menu.ToSharedRef(),Label);
     return Button&&Button->GetVisibility().IsVisible()&&Button->IsEnabled();
    };
    static int32 QueueStep=0;
    static float StableAt=0.f;
    const bool Active=CRTrioQueue::Searching(GetWorld());
    if(Active!=(QueueStep%2==0)){StableAt=0.f;return;}
    const float RoomTime=GetWorld()->GetTimeSeconds();
    if(StableAt==0.f){StableAt=RoomTime;return;}
    if(RoomTime<StableAt+.25f||FScreenshotRequest::IsScreenshotRequested())return;
    static int32 CapturedStep=INDEX_NONE;
    if(QueueStep<2&&CapturedStep!=QueueStep&&!QuickShots.IsEmpty())
    {
     FScreenshotRequest::RequestScreenshot(QuickShots/(Active?TEXT("search.png"):TEXT("room.png")),true,false);
     CapturedStep=QueueStep;
     return;
    }
    const bool CancelVisible=Visible(TEXT("Отменить поиск"));
    if(CRTrioQueue::Locked(GetWorld())||CancelVisible!=Active||Visible(TEXT("Найти игроков"))==Active||
       Visible(TEXT("Готов / отмена"))==Active||Visible(TEXT("Запустить матч"))==Active)
    {Finish(false,TEXT("Search, cancel and local-start controls conflict"));return;}
    if(QueueStep==3){Finish(true,TEXT("mode=TrioQuick auto=1 cancel=1 restart=1 restored=1"));return;}
    if(!Click(Active?TEXT("Отменить поиск"):TEXT("Найти игроков")))return;
    ++QueueStep;StableAt=0.f;return;
   }
   if(bTeamMatch&&(bHostTest||bGuestTest)&&State->bWaitingForHost)
   {
    if(Stage==4){Finish(false,TEXT("Rematch unexpectedly reopened lobby"));return;}
    if(!bRoomMenuVisible||!Menu.IsValid()||State->MatchRoster.Num()<(bPair?2:1))return;
    if(!bReadySent)
    {
     const auto Text=WidgetText(Menu.ToSharedRef());
     if(!Text.Contains(TEXT("3 НА 3"))||!Text.Contains(TEXT("СИНИЕ"))||!Text.Contains(TEXT("ОРАНЖЕВЫЕ"))
         ||!Text.Contains(TEXT(" / 6"))||Text.Contains(TEXT(" / 15")))
     {Finish(false,TEXT("Room roster is not the six-slot team layout"));return;}
     bReadySent=true;
     Click(TEXT("Готов / отмена"));
     return;
    }
    if(bHostTest&&!bCountdown&&State->MatchRoster.Num()&&
        !State->MatchRoster.ContainsByPredicate([](const FCRMatchParticipant& Entry){return !Entry.bReady;}))
    {
     bCountdown=true;
     Click(TEXT("Запустить матч"));
    }
    return;
   }
   if(!Driver->Vehicle)return;
   if(Stage==2&&(Driver->Vehicle->Kind!=ECRVehicleKind::Muscle||Driver->ColorIndex!=CRCharacters::MirageSelection))
   {
    if(bGuestTest&&GetWorld()->GetTimeSeconds()<15.f)return;
    Finish(false,TEXT("Match did not apply the confirmed car and character"));return;
   }
   if(bTeamMatch)
   {
    if(State->MatchRoster.Num()<CRTrio::Players)return;
    int32 Blue=0,Orange=0,BotsPresent=0;
    for(const auto& P:State->MatchRoster)
    {
     Blue+=CRTrio::TeamForId(P.Id)==1;
     Orange+=CRTrio::TeamForId(P.Id)==2;
     BotsPresent+=P.bBot;
    }
    if(Blue!=3||Orange!=3||BotsPresent!=(bPair?4:5)||CRTrio::Side(Driver)!=1||
        (bHostTest&&(!bReadySent||!bCountdown))||(bGuestTest&&!bReadySent))
    {Finish(false,FString::Printf(TEXT("Team fill mismatch blue=%d orange=%d bots=%d"),Blue,Orange,BotsPresent));return;}
    if(bRestart&&Stage==2)
    {
     if(bHostTest&&bPair&&State->GetServerWorldTimeSeconds()<State->StartTime+1.f)return;
     FirstRound=GetWorld();Stage=3;
     if(auto* GM=GetWorld()->GetAuthGameMode<ACRGameMode>())GM->FinishRound();
     return;
    }
    const FString Detail=FString::Printf(TEXT("map=%s mode=%s blue=%d orange=%d bots=%d rematch=%d"),*Arena,*ArenaSmoke,Blue,Orange,BotsPresent,int32(Stage==4));
    // Each side must remain connected while the other verifies the roster.
    // Leaving on the guest's first success frame triggers a valid bot takeover.
    if(bPair)
    {
     Stage=5;CompletedPair=Detail;
     PairDeadline=FPlatformTime::Seconds()+(bHostTest?4.8:2.5);
     return;
    }
    Finish(true,Detail);
    return;
   }
   int32 Bridges=0,MouthContacts=0;
   FCollisionQueryParams Query(SCENE_QUERY_STAT(MenuArenaBridge),true);
   for(TActorIterator<ACRConceptRoute> Route(GetWorld());Route;++Route)
   {
    if(!Route->ActorHasTag(TEXT("CR_ConceptBowlBridge")))continue;
    ++Bridges;
    for(float Distance:{2.f,Route->RouteLength()-2.f})
    {
     const FVector Forward=Route->RouteDirection(Distance);
     const FVector Right(-Forward.Y,Forward.X,0);
     for(float Lane:{-.6f,0.f,.6f})
     {
      const FVector Sample=Route->RoutePoint(Distance)+Right*(Lane*Route->Width*.5f);
      FHitResult Hit;
      MouthContacts+=Route->Road->LineTraceComponent(Hit,Sample+FVector(0,0,350),Sample-FVector(0,0,350),Query);
     }
    }
   }
   const bool bCollisionMatches=bOval?(Bridges>0&&MouthContacts==Bridges*6):Bridges==0;
   Finish(bCollisionMatches,FString::Printf(TEXT("map=%s bridges=%d mouth_contacts=%d"),*Arena,Bridges,MouthContacts));
  }
  return;
 }
 if(FParse::Param(FCommandLine::Get(),TEXT("CRMenuLightingQA")))
 {
  struct FLightingReview
  {
   int32 Stage=-1, SavedVehicle=0, SavedCharacter=0, SavedTab=0, SavedMode=0;
   bool bPrepared=false, bCapturePending=false, bFinished=false;
   double Began=FPlatformTime::Seconds(), ReadyAt=0.;
   FString Output;
   FCRMenuPreferences SavedDraft;
  };
  static FLightingReview Review;
  static constexpr const TCHAR* ShotNames[]={
   TEXT("01-main.png"),TEXT("02-play.png"),TEXT("03-settings-image.png"),
   TEXT("04-settings-graphics.png"),TEXT("05-settings-sound.png"),TEXT("06-settings-controls.png"),
   TEXT("07-settings-interface.png"),TEXT("08-about.png"),TEXT("09-garage-hornet.png"),
   TEXT("10-garage-muscle43.png"),TEXT("11-garage-mirage.png"),
   TEXT("12-characters.png"),TEXT("13-main-return.png")
  };
  if(Review.bFinished)return;
  const auto Finish=[&](bool bPassed,const TCHAR* Reason)
  {
   if(Review.Stage>=0)
   {
    SelectedVehicle=Review.SavedVehicle;SelectedCharacter=Review.SavedCharacter;
    SettingsTab=Review.SavedTab;PendingPlayMode=Review.SavedMode;SettingsDraft=Review.SavedDraft;
   }
   if(!Review.Output.IsEmpty())
   {
    FString Shots;
    for(const TCHAR* Name:ShotNames)
    {
     if(!Shots.IsEmpty())Shots+=TEXT(",");
     const FString Path=(Review.Output/Name).Replace(TEXT("\\"),TEXT("\\\\")).Replace(TEXT("\""),TEXT("\\\""));
     Shots+=FString::Printf(TEXT("\"%s\""),*Path);
    }
    FFileHelper::SaveStringToFile(FString::Printf(
     TEXT("{\"passed\":%s,\"expected_shots\":%d,\"captured_shots\":%d,\"shots\":[%s]}\n"),
     bPassed?TEXT("true"):TEXT("false"),UE_ARRAY_COUNT(ShotNames),FMath::Max(0,Review.Stage),*Shots),
     *(Review.Output/TEXT("lighting-qa.json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
   }
   UE_LOG(LogTemp,Display,TEXT("CR_MENU_LIGHTING_%s shots=%d %s"),
    bPassed?TEXT("OK"):TEXT("FAILED"),FMath::Max(0,Review.Stage),Reason);
   Review.bFinished=true;FinishMenuSmoke(GetWorld(),bPassed?0:1);
  };
  if(FPlatformTime::Seconds()-Review.Began>180.){Finish(false,TEXT("Capture timeout"));return;}
  if(Review.Stage<0)
  {
   if(!bMenuMap||!Menu.IsValid()||GetWorld()->GetTimeSeconds()<3.f)return;
   Review.SavedVehicle=SelectedVehicle;Review.SavedCharacter=SelectedCharacter;
   Review.SavedTab=SettingsTab;Review.SavedMode=PendingPlayMode;Review.SavedDraft=SettingsDraft;
   if(!FParse::Value(FCommandLine::Get(),TEXT("CRMenuLightingOutput="),Review.Output))
    Review.Output=FPaths::ProjectDir()/TEXT("Saved/QA/MenuLighting");
   IFileManager::Get().MakeDirectory(*Review.Output,true);
   ConsoleCommand(TEXT("DisableAllScreenMessages"));
   if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
   Review.Stage=0;
   return;
  }
  if(FScreenshotRequest::IsScreenshotRequested())return;
  if(Review.bCapturePending)
  {
   if(IFileManager::Get().FileSize(*(Review.Output/ShotNames[Review.Stage]))<=128)return;
   Review.bCapturePending=false;Review.bPrepared=false;Review.ReadyAt=0.;++Review.Stage;
   if(Review.Stage==UE_ARRAY_COUNT(ShotNames))Finish(true,TEXT("All menu lighting screenshots saved"));
   return;
  }
  if(!Review.bPrepared)
  {
   switch(Review.Stage)
   {
    case 0: case 12: SetMenuPage(EMenuPage::Main);break;
    case 1: SetMenuPage(EMenuPage::Play);break;
    case 2: case 3: case 4: case 5: case 6:
     SettingsTab=Review.Stage-2;SetMenuPage(EMenuPage::Settings);break;
    case 7: SetMenuPage(EMenuPage::About);break;
    case 8: case 9: case 10:
     // Preview through the normal page path without changing the saved loadout.
     SelectedVehicle=int32(Review.Stage==8?ECRVehicleKind::Hornet:
      Review.Stage==9?ECRVehicleKind::BlackOrangeMuscle43:ECRVehicleKind::MirageCar);
     PendingPlayMode=0;SetMenuPage(EMenuPage::Vehicle);break;
    case 11: SetMenuPage(EMenuPage::Character);break;
    default: Finish(false,TEXT("Invalid capture stage"));return;
   }
   Review.bPrepared=true;Review.ReadyAt=0.;return;
  }
  if(!Menu.IsValid()){Finish(false,TEXT("Menu disappeared"));return;}
  if(Review.Stage>=8&&Review.Stage<=10&&(!CharacterPreview||!CharacterPreview->VehicleReady()||
   CharacterPreview->VehicleThumbnailCount()!=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)))
  {Review.ReadyAt=0.;return;}
  const double Now=FPlatformTime::Seconds();
  if(Review.ReadyAt==0.){Review.ReadyAt=Now;return;}
  const double SettleSeconds=Review.Stage>=8&&Review.Stage<=10?1.1:.55;
  if(Now-Review.ReadyAt<SettleSeconds)return;
  FScreenshotRequest::RequestScreenshot(Review.Output/ShotNames[Review.Stage],true,false);
  Review.bCapturePending=true;
  return;
 }
 if(FParse::Param(FCommandLine::Get(),TEXT("CRMenuShowcase"))||
    FParse::Param(FCommandLine::Get(),TEXT("CRVehicleStyleShowcase")))
 {
  struct FShowcase
  {
   int32 Stage=-1, StageFrame=0, Frame=0, Item=0;
   int32 SavedVehicle=0, SavedCharacter=0, SavedTab=0, SavedMode=0;
   bool bPrepared=false, bFinished=false;
   double Began=FPlatformTime::Seconds();
   FString Output, Chapters;
  };
  static FShowcase Review;
  constexpr int32 FPS=24;
  if(Review.bFinished)return;
  const auto Finish=[&](bool bPassed,const TCHAR* Reason)
  {
   SelectedVehicle=Review.SavedVehicle;SelectedCharacter=Review.SavedCharacter;
   SettingsTab=Review.SavedTab;PendingPlayMode=Review.SavedMode;
   GConfig->SetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),SelectedVehicle,GGameUserSettingsIni);
   GConfig->Flush(false,GGameUserSettingsIni);
   if(!Review.Output.IsEmpty())
   {
    FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"fps\":24,\"frames\":%d,\"passed\":%s,\"chapters\":[%s]}"),
      Review.Frame,bPassed?TEXT("true"):TEXT("false"),*Review.Chapters),*(Review.Output/TEXT("chapters.json")),
      FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
   }
   UE_LOG(LogTemp,Display,TEXT("CR_MENU_SHOWCASE_%s frames=%d %s"),bPassed?TEXT("OK"):TEXT("FAILED"),Review.Frame,Reason);
   Review.bFinished=true;FinishMenuSmoke(GetWorld(),bPassed?0:1);
  };
  if(FPlatformTime::Seconds()-Review.Began>1800.){Finish(false,TEXT("Capture timeout"));return;}
  if(Review.Stage==-1)
  {
   if(!bMenuMap||!Menu.IsValid()||GetWorld()->GetTimeSeconds()<3.f)return;
   Review.SavedVehicle=SelectedVehicle;Review.SavedCharacter=SelectedCharacter;
   Review.SavedTab=SettingsTab;Review.SavedMode=PendingPlayMode;
   if(!FParse::Value(FCommandLine::Get(),TEXT("CRShowcaseOutput="),Review.Output))
    Review.Output=FPaths::ProjectDir()/TEXT("Saved/QA/MenuShowcase");
   IFileManager::Get().MakeDirectory(*Review.Output,true);
   FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./FPS);
   GEngine->bUseFixedFrameRate=true;GEngine->FixedFrameRate=FPS;
   ConsoleCommand(TEXT("DisableAllScreenMessages"));
   SetMenuPage(EMenuPage::Main);
   Review.Stage=FParse::Param(FCommandLine::Get(),TEXT("CRVehicleStyleShowcase"))?15:0;
   Review.StageFrame=-3;
   return;
  }
  if(FScreenshotRequest::IsScreenshotRequested())return;
  const auto Chapter=[&](const FString& Name)
  {
   if(!Review.Chapters.IsEmpty())Review.Chapters+=TEXT(",");
   FString Escaped=Name.Replace(TEXT("\\"),TEXT("\\\\")).Replace(TEXT("\""),TEXT("\\\""));
   Review.Chapters+=FString::Printf(TEXT("{\"frame\":%d,\"title\":\"%s\"}"),Review.Frame,*Escaped);
  };
  const auto Advance=[&]()
  {
   ++Review.Stage;Review.StageFrame=-3;Review.bPrepared=false;
  };
  if(Review.StageFrame<0){++Review.StageFrame;return;}
  if(!Menu.IsValid()){Finish(false,TEXT("Menu disappeared"));return;}

  if(!Review.bPrepared)
  {
   switch(Review.Stage)
   {
    case 0: Chapter(TEXT("Главное меню"));break;
    case 1: SetMenuPage(EMenuPage::Play);Chapter(TEXT("Играть"));break;
    case 2: PendingPlayMode=1;SetMenuPage(EMenuPage::CreateRoom);Chapter(TEXT("Создать комнату"));break;
    case 3: PendingPlayMode=2;SetMenuPage(EMenuPage::Connect);Chapter(TEXT("Войти по коду"));break;
    case 4: SettingsTab=0;SetMenuPage(EMenuPage::Settings);Chapter(TEXT("Настройки — изображение"));break;
    case 5: SettingsTab=1;SetMenuPage(EMenuPage::Settings);Chapter(TEXT("Настройки — графика"));break;
    case 6: SettingsTab=2;SetMenuPage(EMenuPage::Settings);Chapter(TEXT("Настройки — звук"));break;
    case 7: SettingsTab=3;SetMenuPage(EMenuPage::Settings);Chapter(TEXT("Настройки — управление"));break;
    case 8: SettingsTab=4;SetMenuPage(EMenuPage::Settings);Chapter(TEXT("Настройки — интерфейс"));break;
    case 9: SetMenuPage(EMenuPage::About);Chapter(TEXT("Об игре"));break;
    case 10: SetMenuPage(EMenuPage::Abilities);Chapter(TEXT("Способности"));break;
    case 11:
     PendingPlayMode=0;SetMenuPage(EMenuPage::Vehicle);Review.Item=0;
     ChooseVehicle(int32(CRMovingFleet::ActiveModels[0].Kind));
     Chapter(TEXT("Гараж — все машины"));break;
    case 12: SetMenuPage(EMenuPage::Character);Review.Item=0;Chapter(TEXT("Выбор персонажа"));break;
    case 13:
    {
     const int32 Model=Review.Item<CRCharacters::ModelCount?Review.Item-1:Review.Item;
     const int32 Selection=Review.Item==0?CRCharacters::MirageSelection:CRCharacters::ModelSelection(Model);
     const FName Tag=Selection==CRCharacters::MirageSelection?FName(TEXT("CharacterMirageSlot")):
      FName(*FString::Printf(TEXT("CharacterRosterSlot%d"),Selection));
     auto Button=FindTaggedButton(Menu.ToSharedRef(),Tag);
     if(!Button){Finish(false,TEXT("Missing character card"));return;}
     Button->SimulateClick();Chapter(CRCharacters::ModelName(Selection));break;
    }
    case 14: SetMenuPage(EMenuPage::Main);Chapter(TEXT("Главное меню"));break;
    case 15:
     PendingPlayMode=0;SetMenuPage(EMenuPage::Vehicle);
     ChooseVehicle(int32(ECRVehicleKind::Muscle));Chapter(TEXT("Окраска — Маслкар"));break;
    case 16: OpenVehicleStyles();Chapter(TEXT("Смена стиля автомобиля"));break;
    case 17: PreviewStyle(1);Chapter(TEXT("Предпросмотр окраски"));break;
    default: Finish(true,TEXT("Menus, nineteen vehicles and complete character roster captured"));return;
   }
   Review.bPrepared=true;Review.StageFrame=-2;return;
  }

  if(Review.Stage==11)
  {
   if(!CharacterPreview||!CharacterPreview->VehicleReady()||
      CharacterPreview->VehicleThumbnailCount()!=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels))return;
   if(Review.StageFrame==0)Chapter(CRDriveProfiles::Name(CRMovingFleet::ActiveModels[Review.Item].Kind));
   CharacterPreview->RotateVehicle(44.f/(2.75f*FPS));
   if(Review.StageFrame>=66)
   {
    ++Review.Item;Review.StageFrame=-3;
    if(Review.Item>=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)){Advance();return;}
    ChooseVehicle(int32(CRMovingFleet::ActiveModels[Review.Item].Kind));
    return;
   }
  }
  else
  {
   if(Review.Stage==15&&(!CharacterPreview||!CharacterPreview->VehicleReady()||
      CharacterPreview->VehicleThumbnailCount()!=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)))return;
   if(Review.Stage>=16&&(!CharacterPreview||!CharacterPreview->VehicleStyleReady()))return;
   const int32 Duration=Review.Stage==0?6*FPS:Review.Stage==9||Review.Stage==10?4*FPS:
    Review.Stage==13?36:Review.Stage==14?2*FPS:Review.Stage==15?FPS:3*FPS;
   if(Review.StageFrame>=Duration)
   {
    if(Review.Stage==13&&++Review.Item<CRCharacters::RosterCount)
    {Review.bPrepared=false;Review.StageFrame=-2;return;}
    Advance();return;
   }
  }

  if(Review.Stage==0)
  {
   const TCHAR* Labels[]={TEXT("ИГРАТЬ"),TEXT("ГАРАЖ"),TEXT("НАСТРОЙКИ"),TEXT("ОБ ИГРЕ")};
   const int32 Hover=FMath::Clamp(Review.StageFrame/36,0,3);
   MoveHoverTestPointer(FindButton(Menu.ToSharedRef(),Labels[Hover]));
  }
  if(Review.Stage==13)
  {
   const int32 Model=Review.Item<CRCharacters::ModelCount?Review.Item-1:Review.Item;
   const int32 Selection=Review.Item==0?CRCharacters::MirageSelection:CRCharacters::ModelSelection(Model);
   const FName Tag=Selection==CRCharacters::MirageSelection?FName(TEXT("CharacterMirageSlot")):
    FName(*FString::Printf(TEXT("CharacterRosterSlot%d"),Selection));
   MoveHoverTestPointer(FindTaggedButton(Menu.ToSharedRef(),Tag));
  }
  const FString CapturePath=Review.Output/FString::Printf(TEXT("frame-%06d.png"),Review.Frame);
  FScreenshotRequest::RequestScreenshot(CapturePath,true,false);
  ++Review.Frame;++Review.StageFrame;
  return;
 }
#endif
 if(FParse::Param(FCommandLine::Get(),TEXT("CRVectorSmoke"))){VectorSmokeTick();return;}
 if(FParse::Param(FCommandLine::Get(),TEXT("CRBarracudaSmoke"))){BarracudaSmokeTick();return;}
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRNocturneSmoke"))&&!FParse::Param(FCommandLine::Get(),TEXT("CRMenuSmoke")))return;
 // Optional audible integration probe: real mouse-enter events through Slate,
 // recorded from Unreal's master submix. Never runs during ordinary play.
 if(FParse::Param(FCommandLine::Get(),TEXT("CRMenuHoverQA"))){
  static int Step=-1;static double Begin=0;static float Volume=1,Background=0;static bool MusicWasPlaying=false;static TSharedPtr<SButton> Last;
  static double HoverEnteredAt=0.;
  static int32 HoverCapturePhase=0;
  static constexpr const TCHAR* HoverCaptureNames[]={TEXT("play"),TEXT("garage"),TEXT("settings"),TEXT("about"),TEXT("exit")};
  FString Output;FParse::Value(FCommandLine::Get(),TEXT("CRMenuQAOutput="),Output);
  const bool bCaptureHoverFrames=!Output.IsEmpty()&&FParse::Param(FCommandLine::Get(),TEXT("CRMenuVisualOnly"));
  if(Step<8){
   const double T=FPlatformTime::Seconds();
   if(Step==-1){
    if(!bMenuMap||!Menu.IsValid()||GetWorld()->GetTimeSeconds()<5)return;
    auto* Sound=Cast<USoundWave>(CRMenuStyle::HoverSound().GetResourceObject());
    if(!Sound||Sound->Duration<=0||Sound->Duration>.15f){UE_LOG(LogTemp,Error,TEXT("CR_MENU_HOVER_FAILED asset"));FinishMenuSmoke(GetWorld(),1);return;}
    Volume=FApp::GetVolumeMultiplier();Background=FApp::GetUnfocusedVolumeMultiplier();FApp::SetVolumeMultiplier(1);FApp::SetUnfocusedVolumeMultiplier(1);
    MusicWasPlaying=MenuMusic->IsPlaying();MenuMusic->Stop();
    if(bCaptureHoverFrames){
     IFileManager::Get().MakeDirectory(*Output,true);
     FScreenshotRequest::RequestScreenshot(FPaths::Combine(Output,TEXT("00-main-idle.png")),true,false);
    }
    UAudioMixerBlueprintLibrary::StartRecordingOutput(this,7);Begin=T;Step=0;return;
   }
   if(bCaptureHoverFrames&&Step>0&&Step<=UE_ARRAY_COUNT(HoverCaptureNames)&&HoverCapturePhase<2){
    const double Delay=HoverCapturePhase==0?.16:.40;
    if(T-HoverEnteredAt>=Delay){
     const FString Name=FString::Printf(TEXT("main-hover-%s-%s.png"),HoverCaptureNames[Step-1],HoverCapturePhase==0?TEXT("early"):TEXT("late"));
     FScreenshotRequest::RequestScreenshot(FPaths::Combine(Output,Name),true,false);
     ++HoverCapturePhase;return;
    }
   }
   if(Step<6&&T>Begin+.5+Step*.7){
    const TCHAR* Names[]={TEXT("ИГРАТЬ"),TEXT("ГАРАЖ"),TEXT("НАСТРОЙКИ"),TEXT("ОБ ИГРЕ"),TEXT("ВЫХОД"),TEXT("ИГРАТЬ")};
    FPointerEvent Event(0,FVector2D::ZeroVector,FVector2D::ZeroVector,TSet<FKey>(),EKeys::Invalid,0,FModifierKeysState());
    if(Last.IsValid())Last->OnMouseLeave(Event);
    Last=FindButton(Menu.ToSharedRef(),Names[Step]);
    if(!Last.IsValid()){UE_LOG(LogTemp,Error,TEXT("CR_MENU_HOVER_FAILED button"));FinishMenuSmoke(GetWorld(),1);return;}
    Last->OnMouseEnter(Last->GetCachedGeometry(),Event);
    // Remaining over the same button must not replay the sound.
    Last->OnMouseEnter(Last->GetCachedGeometry(),Event);
    HoverEnteredAt=T;HoverCapturePhase=0;
    UE_LOG(LogTemp,Display,TEXT("CR_MENU_HOVER_EVENT index=%d hovered=%d"),Step,Last->IsHovered());
    if(Step==0)FScreenshotRequest::RequestScreenshot(FPaths::Combine(Output,TEXT("00-main-hover.png")),true,false);
    ++Step;return;
   }
   if(Step==6&&T>Begin+5){
    if(Last.IsValid()){Last->OnMouseLeave(FPointerEvent());Last.Reset();}
    UAudioMixerBlueprintLibrary::StopRecordingOutput(this,EAudioRecordingExportType::WavFile,TEXT("menu-hover-unreal"),Output);
    Step=7;return;
   }
   if(Step==7&&T>Begin+6){FApp::SetVolumeMultiplier(Volume);FApp::SetUnfocusedVolumeMultiplier(Background);if(MusicWasPlaying)MenuMusic->Play();Step=8;UE_LOG(LogTemp,Display,TEXT("CR_MENU_HOVER_CAPTURED entries=6 repeated_enter=6"));}
   return;
  }
 }
 // Capture the installed van, every existing character and actual Slate animation.
 if(FParse::Param(FCommandLine::Get(),TEXT("CRVanOrbQA"))){
  static int Stage=0,CharacterIndex=0,Frame=0,OriginalCharacter=0,OriginalVehicle=0;
  static double At=0,LastFrame=0;static FString Timing;static FDelegateHandle OrbCapture;static FString OrbFramePath;
  FString Dir;FParse::Value(FCommandLine::Get(),TEXT("CRMenuQAOutput="),Dir);
  const double T=FPlatformTime::Seconds();
  auto Capture=[&](const FString& Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir,Name),true,false);};
  auto ShowModel=[&](int32 Index)
  {
   SetMenuPage(EMenuPage::Character);
   CharacterPreview->Select(Index);
   CharacterPreview->ShowCharacter();
  };
  if(Stage==0){
   if(!bMenuMap||!Menu.IsValid()||GetWorld()->GetTimeSeconds()<5)return;
   OriginalCharacter=SelectedCharacter;OriginalVehicle=SelectedVehicle;
   if(FParse::Param(FCommandLine::Get(),TEXT("CROrbOnlyQA"))){SetMenuPage(EMenuPage::Abilities);At=T;Stage=5;return;}
   SetMenuPage(EMenuPage::Vehicle);ChooseVehicle(1);At=T;Stage=1;return;
  }
  if(Stage==1&&CharacterPreview->VehicleReady()&&T>At+2){Capture(TEXT("van-windshield.png"));Stage=2;At=T;return;}
  if(Stage==2&&T>At+.5){ShowModel(CRCharacters::ModelSelection(CharacterIndex));Stage=3;At=T;return;}
  if(Stage==3&&CharacterPreview->SelectionReady()&&T>At+1.2){
   TArray<USceneCaptureComponent2D*> Captures;
   CharacterPreview->GetComponents(Captures);
   for(const auto* ModelCapture:Captures)if(ModelCapture->GetFName()==TEXT("Capture")&&ModelCapture->TextureTarget)
   {
    FBufferArchive PNG;
    if(FImageUtils::ExportRenderTarget2DAsPNG(ModelCapture->TextureTarget,PNG))
     FFileHelper::SaveArrayToFile(PNG,*FPaths::Combine(Dir,FString::Printf(TEXT("character-%02d.png"),CharacterIndex)));
    break;
   }
   UE_LOG(LogTemp,Display,TEXT("CR_CHARACTER_REVIEW model=%d name=%s"),CharacterIndex,CRCharacters::ModelName(CRCharacters::ModelSelection(CharacterIndex)));
   ++CharacterIndex;Stage=CharacterIndex<CRCharacters::ModelCount?2:4;At=T;return;
  }
  if(Stage==4&&T>At+.5){SetMenuPage(EMenuPage::Abilities);Stage=5;At=T;return;}
  if(Stage==5&&T>At+1.5){
   IFileManager::Get().MakeDirectory(*FPaths::Combine(Dir,TEXT("orb-frames")),true);
   // Read the actual Slate frame, but encode only the icon panel. Full-size PNG
   // compression stalls the game and cannot demonstrate animation smoothness.
   OrbCapture=UGameViewportClient::OnScreenshotCaptured().AddLambda([](int32 W,int32 H,const TArray<FColor>& Pixels){
    const int X=FMath::RoundToInt(W*1212.f/1600),Y=FMath::RoundToInt(H*390.f/900);
    const int CW=FMath::RoundToInt(W*300.f/1600),CH=FMath::RoundToInt(H*146.f/900);
    TArray<FColor> Crop;Crop.SetNumUninitialized(CW*CH);
    for(int Row=0;Row<CH;++Row)FMemory::Memcpy(Crop.GetData()+Row*CW,Pixels.GetData()+(Y+Row)*W+X,CW*sizeof(FColor));
    TArray64<uint8> PNG;FImageUtils::PNGCompressImageArray(CW,CH,TArrayView64<const FColor>(Crop.GetData(),Crop.Num()),PNG);FFileHelper::SaveArrayToFile(PNG,*OrbFramePath);
   });
   Stage=6;At=T;return;
  }
  if(Stage==6&&T>LastFrame+.03){
   OrbFramePath=FPaths::Combine(Dir,FString::Printf(TEXT("orb-frames/frame-%03d.png"),Frame));
   Capture(FString::Printf(TEXT("orb-frames/frame-%03d.png"),Frame));
   Timing+=FString::Printf(TEXT("%d,%.9f\n"),Frame,T-At);LastFrame=T;++Frame;
   int32 ReviewFrames=120;FParse::Value(FCommandLine::Get(),TEXT("CRIconFrames="),ReviewFrames);
   if(Frame>=FMath::Clamp(ReviewFrames,30,900)){FFileHelper::SaveStringToFile(Timing,*FPaths::Combine(Dir,TEXT("orb-timing.csv")));Stage=7;At=T;}
   return;
  }
  if(Stage==7&&T>At+.5){
   UGameViewportClient::OnScreenshotCaptured().Remove(OrbCapture);
   CRCharacters::SaveSelection(OriginalCharacter);
   GConfig->SetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),OriginalVehicle,GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);
   UE_LOG(LogTemp,Display,TEXT("CR_VAN_ORB_REVIEW_OK characters=%d animation_frames=%d"),CharacterIndex,Frame);FinishMenuSmoke(GetWorld(),0);Stage=8;
  }
  return;
 }
 static int Stage=0,Model=0,SavedCharacter=0,SavedVehicle=13;static double Started=FPlatformTime::Seconds();
 static FCRMenuPreferences SavedSettings;static int TabProbe=0;
 static TWeakPtr<SScrollBox> TestedGallery;static int32 ScrollSelection=0;
 static float At=0,Yaw=0;static TWeakObjectPtr<ACRVehicle> Burning;static bool Failed=false;
 static CRMenuArena::EChoice InitialArena=CRMenuArena::EChoice::Oval;
 static int32 SavedPilot=INDEX_NONE;
 if(Failed)return;const float Now=GetWorld()->GetTimeSeconds();
 auto Restore=[&](){CRPresentation::Current()=SavedSettings;SavedSettings.Save();SavedSettings.ApplyDisplay();FApp::SetVolumeMultiplier(SavedSettings.MasterVolume);CRCharacters::SaveSelection(SavedCharacter);GConfig->SetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),SavedVehicle,GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);};
 auto Fail=[&](const TCHAR* Why){Failed=true;Restore();UE_LOG(LogTemp,Error,TEXT("CR_NOCTURNE_FAILED stage=%d %s"),Stage,Why);FinishMenuSmoke(GetWorld(),1);};
 auto Shot=[&](const TCHAR* Name){FString Output;FParse::Value(FCommandLine::Get(),TEXT("CRMenuQAOutput="),Output);const FString Dir=Output.IsEmpty()?FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews/MenuPolish-2026-11-01")):Output;IFileManager::Get().MakeDirectory(*Dir,true);FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir,Name),true,false);};
 auto Click=[&](const TCHAR* Name){auto B=Menu.IsValid()?FindButton(Menu.ToSharedRef(),Name):nullptr;if(!B||!B->IsEnabled()){Fail(Name);return false;}B->SimulateClick();return true;};
 auto AtPage=[&](EMenuPage Page,int32 Mode){
  return MenuPage==Page&&Menu.IsValid()&&PendingPlayMode==Mode&&!ActorHasTag(TEXT("CR_Loading"))&&!GetPawn();
 };
 auto BackToDerby=[&](int32 Mode,bool Teams){
  const int32 Car=SelectedVehicle;
  ToggleMenu();
  if(!AtPage(EMenuPage::Vehicle,Mode)||SelectedVehicle!=Car){Fail(TEXT("Back did not restore the car step"));return false;}
  ToggleMenu();
  if(MenuPage!=EMenuPage::Derby||!Menu.IsValid()||CRMenuArena::TrioSelected(*this)!=Teams)
  {Fail(TEXT("Back did not restore the selected derby format"));return false;}
  return true;
 };
 auto PickPilot=[&](){
  if(!Click(TEXT("Сменить пилота")))return false;
  const auto Card=Menu.IsValid()?FindTaggedButton(Menu.ToSharedRef(),TEXT("CharacterMirageSlot")):nullptr;
  if(MenuPage!=EMenuPage::Character||!Card||!Card->IsEnabled()){Fail(TEXT("Pilot card missing from preparation"));return false;}
  Card->SimulateClick();
  return Click(TEXT("ВЫБРАТЬ"));
 };
 if(FPlatformTime::Seconds()-Started>180){Fail(TEXT("Timeout"));return;}
 if(Stage==0&&bMenuMap&&Menu.IsValid()&&Now>5)
 {SavedSettings=CRPresentation::Current();SavedCharacter=SelectedCharacter;SavedVehicle=SelectedVehicle;Shot(TEXT("01-main.png"));Yaw=CharacterPreview?CharacterPreview->VehicleYaw():0;At=Now;Stage=1;return;}
 if(Stage==1&&Now>At+1){
  if(CharacterPreview&&CharacterPreview->AnyModelVisible()){Fail(TEXT("Main menu must keep the preview hidden"));return;}
  UE_LOG(LogTemp,Display,TEXT("CR_MENU_MAIN_EMPTY_OK"));
  if(WidgetText(Menu.ToSharedRef()).Contains(TEXT("МИРАЖ"),ESearchCase::IgnoreCase)){Fail(TEXT("Main menu character badge"));return;}
  if(!Click(TEXT("ИГРАТЬ"))||MenuPage!=EMenuPage::Play){Fail(TEXT("Play route"));return;}
  Shot(TEXT("02-play.png"));Stage=19;At=Now;return;}
 if(Stage==19&&Now>At+.5f){
  if(!FindButton(Menu.ToSharedRef(),TEXT("Гонки"))||FindButton(Menu.ToSharedRef(),TEXT("С ботами"))||
     FindButton(Menu.ToSharedRef(),TEXT("Создать комнату")))
  {Fail(TEXT("Play must offer categories before match actions"));return;}
  if(!Click(TEXT("Дерби")))return;
  if(MenuPage!=EMenuPage::Derby||!Menu.IsValid()||CRMenuArena::TrioSelected(*this)||
     !FindButton(Menu.ToSharedRef(),TEXT("Каждый за себя"))||!FindButton(Menu.ToSharedRef(),TEXT("Командное дерби"))||
     !FindButton(Menu.ToSharedRef(),TEXT("Найти матч"))||FindButton(Menu.ToSharedRef(),TEXT("Овал")))
  {Fail(TEXT("Derby page has an unexpected mode or arena picker"));return;}
  InitialArena=CRMenuArena::Selected(*this,bConceptMenuArena);
  Shot(TEXT("02-derby.png"));Stage=192;At=Now;return;
 }
 if(Stage==192&&Now>At+.20f){
  if(!Click(TEXT("С ботами")))return;
  if(!AtPage(EMenuPage::Vehicle,0)){Fail(TEXT("Bots must choose the car before preparation"));return;}
  ChooseVehicle(int(CRMovingFleet::ActiveModels[0].Kind));Stage=2;At=Now;return;}
 if(Stage==2&&CharacterPreview->VehicleReady()&&Now>At+.9f){
  if(!FMath::IsNearlyEqual(CharacterPreview->VehicleYaw(),38.f,.1f)){Fail(TEXT("Garage vehicle must face the viewer, nose left"));return;}
  int32 MaterialCount=0;
  for(const auto& Part:CharacterPreview->GetVehiclePieces())
   for(int32 Slot=0;Slot<Part->GetNumMaterials();++Slot)
   {
    auto* Material=Part->GetMaterial(Slot);if(!Material)continue;
    const auto* Resource=Material->GetMaterial()->GetMaterialResource(GMaxRHIShaderPlatform);
    if(!Resource||!Resource->IsCompilationFinished()||!Resource->GetCompileErrors().IsEmpty())
    {UE_LOG(LogTemp,Error,TEXT("CR_MENU_MATERIAL_FAILED kind=%d material=%s"),SelectedVehicle,*Material->GetPathName());Fail(TEXT("Vehicle material shader failed or not ready"));return;}
    ++MaterialCount;
   }
  UE_LOG(LogTemp,Display,TEXT("CR_MENU_BASE_MATERIALS_OK kind=%d slots=%d"),SelectedVehicle,MaterialCount);
  const FVector4 Contact=CharacterPreview->VehicleFloorShadow(0);
  if(!FMath::IsFinite(Contact.X)||!FMath::IsFinite(Contact.Y)||!FMath::IsFinite(Contact.Z)||!FMath::IsFinite(Contact.W)
   ||Contact.X<0||Contact.X>1||Contact.Y<0||Contact.Y>1||Contact.Z<=0||Contact.W<=0)
  {UE_LOG(LogTemp,Error,TEXT("CR_MENU_CONTACT_FAILED kind=%d uv=%.3f,%.3f size=%.3f,%.3f"),SelectedVehicle,Contact.X,Contact.Y,Contact.Z,Contact.W);Fail(TEXT("Wheel contact projection outside preview"));return;}
  UE_LOG(LogTemp,Display,TEXT("CR_MENU_CONTACT_OK kind=%d uv=%.3f,%.3f size=%.3f,%.3f"),SelectedVehicle,Contact.X,Contact.Y,Contact.Z,Contact.W);
  const auto Clip=FindTaggedWidget(Menu.ToSharedRef(),TEXT("GarageVehicleClip"));
  const auto Image=FindTaggedWidget(Menu.ToSharedRef(),TEXT("GarageVehicleImage"));
  TArray<USceneCaptureComponent2D*> Views;CharacterPreview->GetComponents(Views);
  USceneCaptureComponent2D* View=nullptr;for(auto* Candidate:Views)if(Candidate->GetFName()==TEXT("Capture")){View=Candidate;break;}
  const auto* Fleet=CRMovingFleet::Find(ECRVehicleKind(SelectedVehicle));
  if(!Clip||!Image||!View||!View->TextureTarget||!Fleet){Fail(TEXT("Missing wheel clipping audit geometry or capture"));return;}
  const auto ClipRect=Clip->GetCachedGeometry().GetRenderBoundingRect();
  const auto& ImageGeometry=Image->GetCachedGeometry();const FVector2D ImageSize=ImageGeometry.GetLocalSize();
  const FTransform Camera=View->GetComponentTransform();const double Tan=FMath::Tan(FMath::DegreesToRadians(View->FOVAngle*.5));
  const double Aspect=double(View->TextureTarget->SizeX)/View->TextureTarget->SizeY;
  int32 WheelCount=0;double MinMargin=MAX_dbl;
  const auto& Pieces=CharacterPreview->GetVehiclePieces();
  for(int32 I=0;I<Fleet->Count;++I)
  {
   if(Fleet->Parts[I].Type!=2)continue;
   if(!Pieces.IsValidIndex(I)||!Pieces[I]||!Pieces[I]->GetStaticMesh()){Fail(TEXT("Missing wheel mesh for clipping audit"));return;}
   const FBox Bounds=Pieces[I]->GetStaticMesh()->GetBoundingBox();
   const FTransform Transform=Pieces[I]->GetComponentTransform();++WheelCount;
   // Project all eight LOCAL bounds corners. World AABBs exaggerate rotated tires,
   // while contact centers alone miss a clipped near wheel or the tire's outer edge.
   for(int32 Corner=0;Corner<8;++Corner)
   {
    const FVector Local(Corner&1?Bounds.Max.X:Bounds.Min.X,Corner&2?Bounds.Max.Y:Bounds.Min.Y,Corner&4?Bounds.Max.Z:Bounds.Min.Z);
    const FVector P=Camera.InverseTransformPosition(Transform.TransformPosition(Local));
    if(P.X<=0){Fail(TEXT("Wheel bounds behind garage camera"));return;}
    const FVector2D UV(.5+P.Y/(2.*P.X*Tan),.5-P.Z*Aspect/(2.*P.X*Tan));
    const FVector2D Absolute=ImageGeometry.LocalToAbsolute(UV*ImageSize);
    const double Margin=FMath::Min(FMath::Min(Absolute.X-ClipRect.Left,ClipRect.Right-Absolute.X),FMath::Min(Absolute.Y-ClipRect.Top,ClipRect.Bottom-Absolute.Y));
    MinMargin=FMath::Min(MinMargin,Margin);
    if(!FMath::IsFinite(Margin)||Margin< -2.)
    {
     UE_LOG(LogTemp,Error,TEXT("CR_MENU_WHEEL_CLIP_FAILED kind=%d part=%d corner=%d screen=%.2f,%.2f clip=%.2f,%.2f,%.2f,%.2f margin=%.2f"),SelectedVehicle,I,Corner,Absolute.X,Absolute.Y,ClipRect.Left,ClipRect.Top,ClipRect.Right,ClipRect.Bottom,Margin);
     Fail(TEXT("Wheel mesh bounds cut by garage preview clip"));return;
    }
   }
  }
  if(WheelCount==0){Fail(TEXT("Garage clipping audit found no wheels"));return;}
  UE_LOG(LogTemp,Display,TEXT("CR_MENU_WHEEL_CLIP_OK kind=%d wheels=%d corners=%d min_margin_px=%.2f"),SelectedVehicle,WheelCount,WheelCount*8,MinMargin);
  UE_LOG(LogTemp,Display,TEXT("CR_NOCTURNE_PREVIEW_READY kind=%d"),SelectedVehicle);Shot(*FString::Printf(TEXT("fleet-%02d.png"),SelectedVehicle));
  Stage=FParse::Param(FCommandLine::Get(),TEXT("CRMenuGlassViews"))?211:22;At=Now;return;}
 if(Stage==211&&Now>At+.25f){CharacterPreview->RotateVehicle(150.f-CharacterPreview->VehicleYaw());Stage=212;At=Now;return;}
 if(Stage==212&&Now>At+.65f){Shot(*FString::Printf(TEXT("glass-%02d-rear.png"),SelectedVehicle));Stage=213;At=Now;return;}
 if(Stage==213&&Now>At+.25f){CharacterPreview->RotateVehicle(-38.f-CharacterPreview->VehicleYaw());Stage=214;At=Now;return;}
 if(Stage==214&&Now>At+.65f){Shot(*FString::Printf(TEXT("glass-%02d-other-side.png"),SelectedVehicle));Stage=215;At=Now;return;}
 if(Stage==215&&Now>At+.3f){CharacterPreview->RotateVehicle(38.f-CharacterPreview->VehicleYaw());Stage=22;At=Now;return;}
 if(Stage==22&&Now>At+.25f){
  if(++Model<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)){ChooseVehicle(int(CRMovingFleet::ActiveModels[Model].Kind));Stage=2;At=Now;return;}
  ChooseVehicle(13);SetMenuPage(EMenuPage::Vehicle);Stage=3;At=Now;return;}
 if(Stage==3&&CharacterPreview->VehicleReady()&&CharacterPreview->VehicleThumbnailCount()==UE_ARRAY_COUNT(CRMovingFleet::ActiveModels)&&Now>At+1){
  if(!CharacterPreview->VehicleVisible()){Fail(TEXT("Selected vehicle hidden"));return;}
  Yaw=CharacterPreview->VehicleYaw();At=Now;Stage=31;return;}
 if(Stage==31&&Now>At+1){const float Turn=FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw,CharacterPreview->VehicleYaw()));if(Turn>.1f){Fail(TEXT("Garage car must stay parked without automatic rotation"));return;}UE_LOG(LogTemp,Display,TEXT("CR_MENU_FIXED_PRESENTATION_OK yaw=%.2f drift=%.2f thumbnails=%d"),Yaw,Turn,UE_ARRAY_COUNT(CRMovingFleet::ActiveModels));Shot(TEXT("02-car.png"));Stage=32;At=Now;return;}
 if(Stage==32&&Now>At+.4f){
  auto Gallery=FindScrollBox(Menu.ToSharedRef());if(!Gallery){Fail(TEXT("Missing wheel-scroll gallery"));return;}
  if(FindButton(Menu.ToSharedRef(),TEXT("›"))||FindButton(Menu.ToSharedRef(),TEXT("‹"))){Fail(TEXT("Legacy pagination arrows remain"));return;}
  TestedGallery=Gallery;ScrollSelection=SelectedVehicle;Gallery->SetAnimateWheelScrolling(false);
  const FGeometry& G=Gallery->GetCachedGeometry();const FVector2D P=G.GetAbsolutePosition()+G.GetAbsoluteSize()*.5;
  FPointerEvent Wheel(0,P,P,TSet<FKey>(),EKeys::Invalid,-100,FModifierKeysState());
  if(!Gallery->OnMouseWheel(G,Wheel).IsEventHandled()){Fail(TEXT("Gallery ignored mouse wheel"));return;}
  Stage=321;At=Now;return;}
 if(Stage==321&&Now>At+.3f){
  auto Gallery=TestedGallery.Pin();
  if(!Gallery||Gallery!=FindScrollBox(Menu.ToSharedRef())||SelectedVehicle!=ScrollSelection||Gallery->GetScrollOffsetOfEnd()<=0||!FMath::IsNearlyEqual(Gallery->GetScrollOffset(),Gallery->GetScrollOffsetOfEnd(),1.f)){Fail(TEXT("Wheel must reach last card without changing selection or rebuilding menu"));return;}
  Shot(TEXT("02-car-last-cards.png"));Stage=323;At=Now;return;}
 if(Stage==323&&Now>At+.3f){
  auto Gallery=TestedGallery.Pin();if(!Gallery){Fail(TEXT("Gallery disappeared"));return;}
  const FGeometry& G=Gallery->GetCachedGeometry();const FVector2D P=G.GetAbsolutePosition()+G.GetAbsoluteSize()*.5;
  FPointerEvent Wheel(0,P,P,TSet<FKey>(),EKeys::Invalid,100,FModifierKeysState());Gallery->OnMouseWheel(G,Wheel);
  Stage=322;At=Now;return;}
 if(Stage==322&&Now>At+.3f){
  auto Gallery=TestedGallery.Pin();
  if(!Gallery||Gallery->GetScrollOffset()>1.f||SelectedVehicle!=ScrollSelection){Fail(TEXT("Wheel must return to first card"));return;}
  const auto First=FindButton(Menu.ToSharedRef(),CRDriveProfiles::Name(CRMovingFleet::ActiveModels[0].Kind));
  const auto Second=FindButton(Menu.ToSharedRef(),CRDriveProfiles::Name(CRMovingFleet::ActiveModels[1].Kind));
  const auto Window=FSlateApplication::Get().FindWidgetWindow(Menu.ToSharedRef());
  if(!First||!Second||!Window){Fail(TEXT("Missing card/window for real corner hit test"));return;}
  auto ButtonAt=[&](FVector2D Position)->TSharedPtr<SButton>
  {
   const auto Path=Window->GetHittestGrid().GetBubblePath(Position,0.f,false);
   for(int32 I=Path.Num()-1;I>=0;--I)
    if(Path[I].Widget->GetTypeAsString()==TEXT("SButton"))return StaticCastSharedRef<SButton>(Path[I].Widget);
   return nullptr;
  };
  const auto& FirstGeometry=First->GetCachedGeometry();const auto& SecondGeometry=Second->GetCachedGeometry();
  // Use Slate's hit grid to check the visible corners and narrow gutter.
  const FVector2D UpperRight=FirstGeometry.LocalToAbsolute(FVector2D(FirstGeometry.GetLocalSize().X-12.f,16.f));
  const FVector2D LowerLeft=SecondGeometry.LocalToAbsolute(FVector2D(12.f,SecondGeometry.GetLocalSize().Y-16.f));
  const FVector2D Gap=FirstGeometry.LocalToAbsolute(FVector2D(FirstGeometry.GetLocalSize().X+8.f,16.f));
  if(ButtonAt(UpperRight)!=First||ButtonAt(LowerLeft)!=Second||ButtonAt(Gap).IsValid())
  {Fail(TEXT("Rectangular vehicle card corners or gutter do not match click targets"));return;}
  if(SelectedVehicle!=ScrollSelection){Fail(TEXT("Card hit probe changed selection"));return;}
  UE_LOG(LogTemp,Display,TEXT("CR_MENU_CARD_HIT_OK upper_right=first lower_left=second gap=none selection_preserved=1"));
  Shot(TEXT("02-car-first-cards.png"));Gallery->SetAnimateWheelScrolling(true);
  if(!Click(CRDriveProfiles::Name(CRMovingFleet::ActiveModels[0].Kind)))return;
  if(SelectedVehicle!=int32(CRMovingFleet::ActiveModels[0].Kind)){Fail(TEXT("Vehicle card selection"));return;}
  if(!Click(TEXT("Маслкар")))return;
  const FString GarageText=WidgetText(Menu.ToSharedRef());
  if(GarageText.Contains(TEXT("вращать"))||GarageText.Contains(TEXT("Колесо над машиной"))){Fail(TEXT("Obsolete inspection hint remains"));return;}
  Yaw=CharacterPreview->VehicleYaw();At=Now;Stage=33;return;}
 if(Stage==33&&Now>At+1){if(FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw,CharacterPreview->VehicleYaw()))>.1f){Fail(TEXT("Parked presentation drifted after selection"));return;}Stage=34;return;}
 if(Stage==34&&Now>At+4){if(FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw,CharacterPreview->VehicleYaw()))>.1f){Fail(TEXT("Automatic rotation resumed unexpectedly"));return;}UE_LOG(LogTemp,Display,TEXT("CR_MENU_CAROUSEL_OK wheel=1 boundaries=1 cards=%d selection_preserved=1 fixed_pose=1 hints_removed=1"),UE_ARRAY_COUNT(CRMovingFleet::ActiveModels));Stage=4;At=Now;return;}
 if(Stage==4&&Now>At+.6f&&CharacterPreview&&CharacterPreview->VehicleReady()){
  if(!Click(TEXT("Продолжить")))return;
  if(!AtPage(EMenuPage::Preparation,0)||SelectedVehicle!=13||!FindButton(Menu.ToSharedRef(),TEXT("Начать матч")))
  {Fail(TEXT("Car confirmation must open bot preparation"));return;}
  const auto Alternate=InitialArena==CRMenuArena::EChoice::Oval?CRMenuArena::EChoice::Bowl:CRMenuArena::EChoice::Oval;
  if(!Click(CRMenuArena::Label(Alternate)))return;
  if(!AtPage(EMenuPage::Preparation,0)||CRMenuArena::Selected(*this,bConceptMenuArena)!=Alternate||SelectedVehicle!=13)
  {Fail(TEXT("Arena selection must update in place without losing the car"));return;}
  Shot(TEXT("02-play-alternate-arena.png"));Stage=191;At=Now;return;
 }
 if(Stage==191&&Now>At+.25f){
  if(!Click(CRMenuArena::Label(InitialArena)))return;
  if(!AtPage(EMenuPage::Preparation,0)||CRMenuArena::Selected(*this,bConceptMenuArena)!=InitialArena||CRMenuArena::TrioSelected(*this))
  {Fail(TEXT("Preparation did not restore the original solo arena"));return;}
  UE_LOG(LogTemp,Display,TEXT("CR_MENU_PLAY_ARENA_OK toggles=2 restored=1"));
  SavedPilot=SelectedCharacter;
  if(!Click(TEXT("Сменить пилота")))return;
  if(!AtPage(EMenuPage::Character,0)){Fail(TEXT("Pilot selection not reachable from preparation"));return;}
  Stage=5;At=Now;return;
 }
 if(Stage==5&&Now>At+1.5f){
  if(CRCharacterPortraitArt::ReadyCount()!=CRCharacters::ModelCount){Fail(TEXT("Character portrait sheet missing or invalid crop"));return;}
  UE_LOG(LogTemp,Display,TEXT("CR_MENU_FACE_PORTRAITS_OK count=%d"),CRCharacterPortraitArt::ReadyCount());
  const auto Card=FindTaggedButton(Menu.ToSharedRef(),TEXT("CharacterMirageSlot"));
  if(!Card){Fail(TEXT("Missing Mirage selection button"));return;}
  Card->SimulateClick();Stage=50;At=Now;return;}
 if(Stage==50&&Now>At+.35f){
  Shot(TEXT("03-character.png"));Stage=6;At=Now;return;}
 if(Stage==6&&Now>At+.6f){
  ToggleMenu();
  if(!AtPage(EMenuPage::Preparation,0)||SelectedVehicle!=13||SelectedCharacter!=SavedPilot||
     CRMenuArena::Selected(*this,bConceptMenuArena)!=InitialArena){Fail(TEXT("Cancelling pilot selection changed the loadout"));return;}
  if(!BackToDerby(0,false))return;
  ToggleMenu();if(MenuPage!=EMenuPage::Play){Fail(TEXT("Back from Derby must return to categories"));return;}
  ToggleMenu();if(MenuPage!=EMenuPage::Main){Fail(TEXT("Back from Play must return to main"));return;}
  if(!Click(TEXT("ГАРАЖ"))||MenuPage!=EMenuPage::Vehicle||PendingPlayMode!=3){Fail(TEXT("Standalone garage"));return;}
  Stage=64;At=Now;return;}
 if(Stage==64&&CharacterPreview&&CharacterPreview->VehicleReady()&&Now>At+.2f){
  if(!Click(TEXT("Выбрать"))||MenuPage!=EMenuPage::Main){Fail(TEXT("Garage confirmation"));return;}
  if(!Click(TEXT("ИГРАТЬ"))||!Click(TEXT("Дерби"))||!Click(TEXT("Создать комнату")))return;
  if(!AtPage(EMenuPage::Vehicle,1)){Fail(TEXT("Host must choose car first"));return;}
  Stage=62;At=Now;return;}
 if(Stage==62&&Now>At+.5f&&CharacterPreview&&CharacterPreview->VehicleReady()){
  if(!Click(TEXT("Продолжить")))return;
  if(!AtPage(EMenuPage::CreateRoom,1)||!FindButton(Menu.ToSharedRef(),TEXT("Создать комнату")))
  {Fail(TEXT("Host preparation did not open"));return;}
  for(auto Arena:{CRMenuArena::EChoice::Workshop,CRMenuArena::EChoice::Bowl,CRMenuArena::EChoice::Oval,InitialArena}){
   if(!Click(CRMenuArena::Label(Arena)))return;
   if(!AtPage(EMenuPage::CreateRoom,1)||CRMenuArena::Selected(*this,bConceptMenuArena)!=Arena||
      CRMenuArena::TrioSelected(*this)||SelectedVehicle!=13){Fail(TEXT("Host arena picker changed the car or format"));return;}
  }
  const FString PreviousTitle=RoomTitleDraft;
  RoomTitleDraft=TEXT("QA Derby");
  if(!PickPilot())return;
  if(!AtPage(EMenuPage::CreateRoom,1)||RoomTitleDraft!=TEXT("QA Derby")||SelectedCharacter!=CRCharacters::MirageSelection||
     SelectedVehicle!=13||CRMenuArena::Selected(*this,bConceptMenuArena)!=InitialArena)
  {Fail(TEXT("Host lost room settings after pilot selection"));return;}
  RoomTitleDraft=PreviousTitle;
  Shot(TEXT("04-create-room.png"));Stage=621;At=Now;return;}
 if(Stage==621&&Now>At+.35f){
  if(!BackToDerby(1,false)||!Click(TEXT("Войти по коду")))return;
  if(!AtPage(EMenuPage::Vehicle,2)){Fail(TEXT("Join must choose car first"));return;}
  Stage=63;At=Now;return;}
 if(Stage==63&&Now>At+.5f&&CharacterPreview&&CharacterPreview->VehicleReady()){
  if(!Click(TEXT("Продолжить")))return;
  if(!AtPage(EMenuPage::Connect,2)||!FindButton(Menu.ToSharedRef(),TEXT("Войти по коду"))||
     FindButton(Menu.ToSharedRef(),TEXT("Овал"))||FindButton(Menu.ToSharedRef(),TEXT("CrashBowl")))
  {Fail(TEXT("Join should only request a code, not an arena"));return;}
  JoinAddress=TEXT("1ZG0001");
  if(!PickPilot())return;
  if(!AtPage(EMenuPage::Connect,2)||JoinAddress!=TEXT("1ZG0001")||SelectedVehicle!=13||SelectedCharacter!=CRCharacters::MirageSelection)
  {Fail(TEXT("Guest lost code or car on pilot change"));return;}
  Shot(TEXT("05-join-room.png"));Stage=631;At=Now;return;}
 if(Stage==631&&Now>At+.35f){
  if(!BackToDerby(2,false)||!Click(TEXT("Командное дерби"))||!Click(TEXT("Создать комнату")))return;
  if(!AtPage(EMenuPage::Vehicle,1)||!CRMenuArena::TrioSelected(*this)){Fail(TEXT("Team host lost the workshop or skipped the car"));return;}
  Stage=632;At=Now;return;}
 if(Stage==632&&CharacterPreview&&CharacterPreview->VehicleReady()){
  if(!Click(TEXT("Продолжить")))return;
  if(!AtPage(EMenuPage::CreateRoom,1)||!WidgetText(Menu.ToSharedRef()).Contains(TEXT("6 мест"))||
     !CRMenuArena::TrioSelected(*this)||FindButton(Menu.ToSharedRef(),TEXT("Каждый за себя"))||
     FindButton(Menu.ToSharedRef(),TEXT("Овал"))||FindButton(Menu.ToSharedRef(),TEXT("CrashBowl")))
  {Fail(TEXT("Team host must have six places on the fixed arena"));return;}
  if(!BackToDerby(1,true)||!Click(TEXT("Войти по коду")))return;
  if(!AtPage(EMenuPage::Vehicle,2)||!CRMenuArena::TrioSelected(*this)){Fail(TEXT("Team guest skipped vehicle step"));return;}
  Stage=634;At=Now;return;}
 if(Stage==634&&CharacterPreview&&CharacterPreview->VehicleReady()){
  if(!Click(TEXT("Продолжить")))return;
  if(!AtPage(EMenuPage::Connect,2)||FindButton(Menu.ToSharedRef(),TEXT("Каждый за себя"))||
     FindButton(Menu.ToSharedRef(),TEXT("Овал"))||FindButton(Menu.ToSharedRef(),TEXT("CrashBowl")))
  {Fail(TEXT("Guest can override the host's format or arena"));return;}
  if(!BackToDerby(2,true)||!Click(TEXT("Найти матч")))return;
  if(!AtPage(EMenuPage::Vehicle,CRMenuArena::QuickTrio)){Fail(TEXT("Team matchmaking skipped the car"));return;}
  Stage=633;At=Now;return;}
 if(Stage==633&&CharacterPreview&&CharacterPreview->VehicleReady()){
  if(!Click(TEXT("Продолжить")))return;
  if(!AtPage(EMenuPage::Preparation,CRMenuArena::QuickTrio)||!CRMenuArena::TrioSelected(*this)||
     !FindButton(Menu.ToSharedRef(),TEXT("Найти матч"))||FindButton(Menu.ToSharedRef(),TEXT("Начать матч")))
  {Fail(TEXT("Team matchmaking must confirm search on preparation"));return;}
  if(!BackToDerby(CRMenuArena::QuickTrio,true)||!Click(TEXT("Каждый за себя")))return;
  if(CRMenuArena::TrioSelected(*this)||!FindButton(Menu.ToSharedRef(),TEXT("Найти матч")))
  {Fail(TEXT("Local search missing"));return;}
  UE_LOG(LogTemp,Display,TEXT("CR_MENU_DERBY_NAV_OK solo_host=1 guest=1 team_host=1 team_guest=1 quick=1 back=1"));
  SetMenuPage(EMenuPage::Abilities);Stage=61;At=Now;return;}
 if(Stage==61&&Now>At+3.f){
  const FString T=WidgetText(Menu.ToSharedRef());
  for(const TCHAR* N:{TEXT("ЗАГАДОЧНАЯ СФЕРА"),TEXT("ЭФФЕКТ НЕИЗВЕСТЕН"),TEXT("Активируй сферу")})if(!T.Contains(N)){Fail(N);return;}
  if(T.Contains(TEXT("%"))||T.Contains(TEXT("Передай бомбу"))){Fail(TEXT("Mystery description reveals outcome or odds"));return;}
  UE_LOG(LogTemp,Display,TEXT("CR_MENU_MYSTERY_OK hidden_odds=1 hidden_outcome=1"));
  Shot(TEXT("04-abilities.png"));Stage=7;At=Now;return;}
 if(Stage==7&&Now>At+.7f){if(FParse::Param(FCommandLine::Get(),TEXT("CRMenuVisualOnly"))){Restore();UE_LOG(LogTemp,Display,TEXT("CR_MENU_VISUAL_OK"));FinishMenuSmoke(GetWorld(),0);Failed=true;return;}SetMenuPage(EMenuPage::Settings);Stage=71;At=Now;return;}
 if(Stage==71&&Now>At+.5f){
  if(CharacterPreview&&CharacterPreview->AnyModelVisible()){Fail(TEXT("Settings must have no model"));return;}
  const FString T=WidgetText(Menu.ToSharedRef());for(const TCHAR* N:{TEXT("ИЗОБРАЖЕНИЕ"),TEXT("ГРАФИКА"),TEXT("ЗВУК"),TEXT("УПРАВЛЕНИЕ"),TEXT("ИНТЕРФЕЙС"),TEXT("Масштаб интерфейса"),TEXT("ПРЕДПРОСМОТР HUD"),TEXT("ПРИМЕНИТЬ"),TEXT("ОТМЕНА")})if(!T.Contains(N)){Fail(N);return;}
  Shot(TEXT("05-settings.png"));Stage=72;At=Now;return;}
 if(Stage==72&&Now>At+.5f){
  static const TCHAR* Tabs[]={TEXT("ИЗОБРАЖЕНИЕ"),TEXT("ГРАФИКА"),TEXT("ЗВУК"),TEXT("УПРАВЛЕНИЕ")};
  if(TabProbe<4){if(!Click(Tabs[TabProbe]))return;Shot(*FString::Printf(TEXT("settings-tab-%d.png"),TabProbe++));At=Now;return;}
  if(!Click(TEXT("ИНТЕРФЕЙС")))return;
  SettingsDraft.HUDScale=.78f;SettingsDraft.Theme=1;SettingsDraft.MouseSensitivity=1.4f;
  if(!Click(TEXT("ОТМЕНА")))return;
  if(!FMath::IsNearlyEqual(CRPresentation::Current().HUDScale,SavedSettings.HUDScale)){Fail(TEXT("Cancel modified settings"));return;}
  SetMenuPage(EMenuPage::Settings);SettingsDraft.HUDScale=.82f;SettingsDraft.Theme=2;SettingsDraft.MouseSensitivity=1.3f;SettingsDraft.OrbMotion=0;
  // Preserve display settings in the automated run; do not change the user's resolution.
  if(!Click(TEXT("ПРИМЕНИТЬ")))return;
  FCRMenuPreferences Reload;Reload.Read();if(!FMath::IsNearlyEqual(Reload.HUDScale,.82f)||Reload.Theme!=2||!FMath::IsNearlyEqual(Reload.MouseSensitivity,1.3f)||Reload.OrbMotion!=0){Fail(TEXT("Settings did not persist"));return;}
  UE_LOG(LogTemp,Display,TEXT("CR_MENU_SETTINGS_OK tabs=5 cancel=1 apply=1 reload=1"));
  SettingsDraft=SavedSettings;SettingsDraft.ReadDisplay();if(!Click(TEXT("ПРИМЕНИТЬ")))return;
  // Test the real 15-second display fallback in an offscreen game window.
  const auto OldResolution=UGameUserSettings::GetGameUserSettings()->GetScreenResolution();
  SettingsDraft.Resolution=OldResolution==FIntPoint(1280,720)?FIntPoint(1600,900):FIntPoint(1280,720);SettingsDraft.WindowMode=2;
  if(!Click(TEXT("ПРИМЕНИТЬ")))return;
  if(!bConfirmDisplay||PreviousResolution!=OldResolution){Fail(TEXT("Missing display confirmation"));return;}
  Stage=73;At=Now;return;}
 if(Stage==73&&Now>At+15.5f){
  if(bConfirmDisplay||UGameUserSettings::GetGameUserSettings()->GetScreenResolution()!=PreviousResolution){Fail(TEXT("Display timeout did not restore resolution"));return;}
  UE_LOG(LogTemp,Display,TEXT("CR_MENU_DISPLAY_ROLLBACK_OK timeout_seconds=15"));Stage=8;At=Now;return;}

 if(Stage==8&&Now>At+.7f){
  SetMenuPage(EMenuPage::Main);
  if(!Click(TEXT("ИГРАТЬ"))||!Click(TEXT("Дерби"))||!Click(TEXT("С ботами")))return;
  if(!AtPage(EMenuPage::Vehicle,0)){Fail(TEXT("Bot launch skipped vehicle screen"));return;}
  Stage=9;At=Now;return;}
 if(Stage==9&&CharacterPreview&&CharacterPreview->VehicleReady()&&Now>At+.5f){
  if(!Click(TEXT("Продолжить")))return;
  if(!AtPage(EMenuPage::Preparation,0)){Fail(TEXT("Bot launch skipped preparation"));return;}
  if(!Click(CRMenuArena::Label(InitialArena))||!Click(TEXT("Сменить пилота")))return;
  const auto Card=FindTaggedButton(Menu.ToSharedRef(),TEXT("CharacterMirageSlot"));
  if(!Card){Fail(TEXT("Missing Mirage selection button"));return;}
  Card->SimulateClick();if(!Click(TEXT("ВЫБРАТЬ")))return;
  if(!AtPage(EMenuPage::Preparation,0)||SelectedCharacter!=CRCharacters::MirageSelection||
     SelectedVehicle!=13||CRMenuArena::Selected(*this,bConceptMenuArena)!=InitialArena||CRMenuArena::TrioSelected(*this))
  {Fail(TEXT("Pilot confirmation must return to the same solo setup"));return;}
  if(!Click(TEXT("Начать матч")))return;
  Stage=10;At=Now;return;}
 auto* D=Cast<ACRDriver>(GetPawn());
 if(Stage==10&&!bMenuMap&&D&&D->Vehicle){
  if(D->ColorIndex!=CRCharacters::MirageSelection||D->Vehicle->Kind!=ECRVehicleKind::Muscle){Fail(TEXT("Car/character lost during travel"));return;}
  int Bots=0;for(TActorIterator<ACRDriver> I(GetWorld());I;++I)if(I->bBot){++Bots;I->SetActorTickEnabled(false);if(I->Vehicle)I->Vehicle->SetDriveInput(0,0);}
  if(Bots!=14){Fail(TEXT("Expected 14 bots"));return;}
  UE_LOG(LogTemp,Display,TEXT("CR_NOCTURNE_MATCH_OK car=Muscle character=Mirage bots=%d"),Bots);
  if(GShaderCompilingManager)GShaderCompilingManager->FinishAllCompilation();
  Burning=D->Vehicle;D->HeldAbility=ECRPickupKind::Rocket;D->SecondaryAbility=ECRPickupKind::Shield;D->AbilityReady=D->SecondaryAbilityReady=D->SharedAbilityReady=0;
  Stage=101;At=Now;return;}
 if(Stage==101&&Now>At+4.f){
  const FString T=HUD.IsValid()?WidgetText(HUD.ToSharedRef()):FString();
  for(const TCHAR* N:{TEXT("МИРАЖ"),TEXT("МАСЛКАР"),TEXT("ЖИВЫХ"),TEXT("КМ/Ч"),TEXT("РАКЕТНЫЙ ЗАЛП"),TEXT("ЩИТ"),TEXT("ЛКМ"),TEXT("ПКМ")})if(!T.Contains(N)){Fail(N);return;}
  Shot(TEXT("06-start-in-selected-car.png"));Stage=102;At=Now;return;}
 if(Stage==102&&Now>At+.5f){D->HeldAbility=ECRPickupKind::SpringTrap;D->SecondaryAbility=ECRPickupKind::None;D->AbilityReady=D->Time()+8;D->HumanHealth=67;Burning->Health=Burning->MaxHealth()*.2f;Stage=103;At=Now;return;}
 if(Stage==103&&Now>At+1.f){const FString T=WidgetText(HUD.ToSharedRef());for(const TCHAR* N:{TEXT("ПРУЖИННАЯ ЛОВУШКА"),TEXT("ЧЕРЕЗ")})if(!T.Contains(N)){Fail(N);return;}if(T.Contains(TEXT("67 / 100"))||T.Contains(TEXT("44 / 220"))){Fail(TEXT("Numeric HP displayed"));return;}Shot(TEXT("09-hud-cooldown.png"));Stage=104;At=Now;return;}
 if(Stage==104&&Now>At+.5f){D->ExitVehicle(false);Stage=105;At=Now;return;}
 if(Stage==105&&Now>At+1.f){Shot(TEXT("10-hud-on-foot.png"));Stage=106;At=Now;return;}
 if(Stage==106&&Now>At+.5f){ShowMenu();Shot(TEXT("11-pause.png"));Stage=107;At=Now;return;}
 if(Stage==107&&Now>At+.5f){HideMenu();D->SetActorLocation(Burning->GetActorLocation()+FVector(0,0,180));if(!D->Enter(Burning.Get())){Fail(TEXT("HUD re-entry failed"));return;}D->HumanHealth=100;Burning->Health=Burning->MaxHealth();D->HeldAbility=D->SecondaryAbility=ECRPickupKind::None;D->AbilityReady=0;Stage=11;At=Now;UE_LOG(LogTemp,Display,TEXT("CR_NOCTURNE_HUD_OK health_speed_ready_cooldown_empty_foot_pause"));return;}
 if(Stage==11&&Now>At+1){Burning->Damage(100000);if(!Burning->IsCritical()||D->Vehicle!=Burning.Get()){Fail(TEXT("Fire grace missing"));return;}At=Now;Stage=12;return;}
 if(Stage==12&&Now>At+1){
  if(Burning->bBombShattered){Fail(TEXT("Explosion too early"));return;}
  const FString T=HUD.IsValid()?WidgetText(HUD.ToSharedRef()):FString();if(T.Contains(TEXT("ПОЖАР"))||T.Contains(TEXT("ВЫЙТИ ИЗ МАШИНЫ"))||T.Contains(TEXT("Найди сферу ремонта"))){Fail(TEXT("Hidden grace leaked into HUD"));return;}
  Shot(TEXT("07-fire-no-countdown.png"));Stage=13;return;}
 if(Stage==13&&Now>At+1.6f){D->Interact();if(D->Vehicle){Fail(TEXT("Cannot exit burning car"));return;}Stage=14;return;}
 if(Stage==14&&Now>At+3.3f){
  if(!Burning->bBombShattered||D->bDead){Fail(TEXT("Voluntary escape failed"));return;}UE_LOG(LogTemp,Display,TEXT("CR_NOCTURNE_ESCAPE_OK alive=1 exploded=1"));
  ACRVehicle* Other=nullptr;for(TActorIterator<ACRVehicle> I(GetWorld());I;++I)if(I->IsAvailable()){Other=*I;break;}
  if(!Other)
   for(TActorIterator<ACRDriver> I(GetWorld());I;++I)
    if(I->bBot&&I->Vehicle&&I->Vehicle->Health>0){Other=I->Vehicle;I->ExitVehicle(false);break;}
  if(!Other||!Other->IsAvailable()){Fail(TEXT("No second car"));return;}D->SetActorLocation(Other->GetActorLocation()+FVector(0,0,180));if(!D->Enter(Other)){Fail(TEXT("Second entry failed"));return;}
  Burning=Other;Other->Damage(100000);At=Now;Stage=15;return;}
 if(Stage==15&&Now>At+3.3f){
  if(!D->bDead||D->Vehicle||!Burning->bBombShattered){Fail(TEXT("Remaining occupant must die"));return;}
  UE_LOG(LogTemp,Display,TEXT("CR_NOCTURNE_OCCUPANT_OK dead=1 seat_cleared=1"));Shot(TEXT("08-wreck.png"));Stage=16;At=Now;return;}
 if(Stage==16&&Now>At+.7f){Restore();GoToMenu();Stage=17;return;}
 if(Stage==17&&bMenuMap&&(!CharacterPreview||!CharacterPreview->AnyModelVisible())&&Now>1){UE_LOG(LogTemp,Display,TEXT("CR_MENU_FULL_FLOW_OK profile_badge=0 settings_tabs=5 thumbnails=%d fleet=%d car_first=1 preparation_second=1 pilot_optional=1 rotation=1 hidden_fire=1 escape=1 occupant_death=1"),UE_ARRAY_COUNT(CRMovingFleet::ActiveModels),UE_ARRAY_COUNT(CRMovingFleet::ActiveModels));FinishMenuSmoke(GetWorld(),0);Stage=18;}
#endif
}