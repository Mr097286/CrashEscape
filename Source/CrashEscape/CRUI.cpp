#include "Misc/App.h"
#include "CRMovingFleetData.h"
#include "CRGame.h"
#include "CRTrioInvites.h"
#include "CRTrioQueue.h"
#include "CRMenuArena.h"
#include "CRWarmup.h"
#include "CRRoundReplay.h"
#include "CRMenuStyle.h"
#include "CRConceptMainMenu.h"
#include "CRConceptMenuArt.h"
#include "CRPassBomb.h"
#include "CRMinimap.h"
#include "CRPolishFX.h"
#include "CRSceneLighting.h"
#include "CRAbilityIcon.h"
#include "CRCinematicHUD.h"
#include "CRMatchHUD.h"
#include "CRTrioHUD.h"
#include "CRBossEncounter.h"
#include "CRMeteorEvent.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Brushes/SlateColorBrush.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "CRArenaFeatures.h"
#include "CRBowl.h"
#include "CRMovement.h"
#include "CRReticle.h"
#include "CRCharacters.h"
#include "CRHUDPortrait.h"
#include "Components/StaticMeshComponent.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundWave.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Base64.h"
#include "Misc/PackageName.h"
#include "Engine/World.h"
#include "UObject/Package.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/UserInterfaceSettings.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "NavigationPath.h"
#include "DrawDebugHelpers.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "InputKeyEventArgs.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
void CRStuntSmoke(ACRController* PC,float Delta);
void CRWorldSmoke(ACRController* PC,float Delta);
void CRCombatVisuals(ACRController* PC);
void CRPolishVisuals(ACRController* PC);
void CRChaosVisuals(ACRController* PC);
void CRCombatNet(UWorld* World);

ACRController::ACRController()
{
    bShowMouseCursor=true;DefaultMouseCursor=EMouseCursor::Default;
    MenuMusic=CreateDefaultSubobject<UAudioComponent>(TEXT("GarageMenuMusic"));
    MenuMusic->bAutoActivate=false;MenuMusic->bIsUISound=true;MenuMusic->bAllowSpatialization=false;
    if(FPackageName::DoesPackageExist(TEXT("/Game/Audio/Music/SW_GarageDash")))
        MenuMusic->SetSound(LoadObject<USoundWave>(nullptr,TEXT("/Game/Audio/Music/SW_GarageDash.SW_GarageDash")));
}
void ACRController::SetMusicVolume(float Value)
{
    MusicVolume=FMath::Clamp(Value,0.f,1.f);MenuMusic->SetVolumeMultiplier(MusicVolume);
    GConfig->SetFloat(TEXT("CrashEscape.Audio"),TEXT("MenuMusicVolume"),MusicVolume,GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);
}
void ACRController::BeginPlay()
{
    Super::BeginPlay(); if(!IsLocalController()) return;
    CRApplySceneLighting(GetWorld());
    PublishPlatformName();
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    bMenuMap=GetWorld()->GetMapName().Contains(TEXT("MainMenu"))||(State&&State->bLobby);
    if(!bMenuMap)ACRPolishFX::Get(GetWorld());
    GConfig->GetFloat(TEXT("CrashEscape.Camera"),TEXT("ImpactShake"),CameraShakeAmount,GGameUserSettingsIni);CameraShakeAmount=FMath::Clamp(CameraShakeAmount,0.f,1.f);
    CRPresentation::Current().Read();
    FApp::SetVolumeMultiplier(CRPresentation::Current().MasterVolume);
    FApp::SetUnfocusedVolumeMultiplier(CRPresentation::Current().BackgroundAudio?1.f:0.f);
    MusicVolume=CRPresentation::Current().MusicVolume;
    MenuMusic->SetVolumeMultiplier(MusicVolume);
    if(bMenuMap&&MenuMusic->Sound)MenuMusic->FadeIn(.8f,1.f);
    SelectedCharacter=CRCharacters::LoadSelection();
    GConfig->GetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),SelectedVehicle,GGameUserSettingsIni);
    if(SelectedVehicle==int32(ECRVehicleKind::Tricycle))SelectedVehicle=int32(ECRVehicleKind::Hornet);
    if(!CRMovingFleet::IsSelectable(SelectedVehicle))SelectedVehicle=int32(ECRVehicleKind::Muscle);
    if(GetPawn())ServerSelectCharacter(uint8(SelectedCharacter));
    GEngine->OnNetworkFailure().AddWeakLambda(this,[this](UWorld* World,UNetDriver*,ENetworkFailure::Type,const FString& Error){ if(World==GetWorld()) { Message=Error; ShowMenu(); } });
    GEngine->OnTravelFailure().AddWeakLambda(this,[this](UWorld* World,ETravelFailure::Type,const FString& Error){ if(World==GetWorld()) { Message=Error; ShowMenu(); } });
    if(bMenuMap) ShowMenu(); else ShowHUD();ApplyCameraInputMode();
}
void ACRController::EndPlay(const EEndPlayReason::Type Reason)
{
    if(auto* Replay=GetWorld()->GetSubsystem<UCRRoundReplay>())Replay->Stop(*this);
    if(HUDPortrait){HUDPortrait->Destroy();HUDPortrait=nullptr;}
    MenuMusic->Stop();
    GEngine->OnNetworkFailure().RemoveAll(this); GEngine->OnTravelFailure().RemoveAll(this);
    if(auto* Viewport=GetWorld()->GetGameViewport()) { if(Menu.IsValid()) Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef()); if(HUD.IsValid()) Viewport->RemoveViewportWidgetContent(HUD.ToSharedRef()); }
    Menu.Reset(); HUD.Reset(); if(CharacterPreview){CharacterPreview->Destroy();CharacterPreview=nullptr;} Super::EndPlay(Reason);
}
void ACRController::StartGame(bool bHost)
{
    if(ActorHasTag(TEXT("CR_Loading")))return;
    extern void CRLoadQARequest(ACRController*);CRLoadQARequest(this);
    const int32 LoadoutCar=(MenuPage==EMenuPage::Character||MenuPage==EMenuPage::Preparation||MenuPage==EMenuPage::CreateRoom)?SelectedVehicle:-1;
    if(auto* GI=GetGameInstance())if(auto* Warmup=GI->GetSubsystem<UCRWarmup>())
        Warmup->PrioritizeVehicle(SelectedVehicle);
    const auto Choice=LoadoutCar>=0?CRMenuArena::Selected(*this,bConceptMenuArena):CRMenuArena::EChoice::Bowl;
    const FName Arena(CRMenuArena::Package(Choice));
    const bool bTeamMatch=Choice==CRMenuArena::EChoice::Workshop&&CRMenuArena::TrioSelected(*this);
    const bool bQuick=bTeamMatch&&bHost&&PendingPlayMode==CRMenuArena::QuickTrio;
    Tags.Add(TEXT("CR_Loading"));HideMenu();
    Menu=SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.015f,.025f,.035f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(STextBlock).Text(FText::FromString(TEXT("CRASH ESCAPE\n\nЗагрузка арены…"))).Justification(ETextJustify::Center).Font(FCoreStyle::GetDefaultFontStyle("Bold",30)).ColorAndOpacity(FLinearColor(1,.8f,.3f))];
    if(auto* View=GetWorld()->GetGameViewport())View->AddViewportWidgetContent(Menu.ToSharedRef(),100);
    FTimerHandle Handle;GetWorldTimerManager().SetTimer(Handle,FTimerDelegate::CreateWeakLambda(this,[this,bHost,LoadoutCar,Arena,bTeamMatch,bQuick]()
    {
        Tags.Remove(TEXT("CR_Loading"));
        const FName CurrentArena(*UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName()));
        if(!bHost&&!bTeamMatch&&CurrentArena==Arena)
        {
            QueueStartingVehicle(LoadoutCar);
            if(auto* GM=GetWorld()->GetAuthGameMode<ACRGameMode>();GM&&GM->StartLocalMatchInPlace(this))
            {
                HideMenu();bMenuMap=false;bCameraReady=false;MenuMusic->FadeOut(.15f,0);ShowHUD();ApplyCameraInputMode();return;
            }
            PendingStartingVehicle=-1;
        }
        FString Options=CRMenuArena::LaunchOptions(bTeamMatch,bHost,bQuick);
        // Keep address-based derby rooms reachable when the Steam profile is enabled.
        if(bHost&&!bTeamMatch&&CRTrioQueue::Online())Options+=TEXT("?bIsLanMatch");
        if(LoadoutCar>=0)Options+=FString::Printf(TEXT("?LoadoutCar=%d"),LoadoutCar);
        if(bHost&&!bQuick)Options+=TEXT("?RoomTitle=")+FBase64::Encode(RoomTitleDraft);
        if(bHost&&!bTeamMatch&&bPublicDerby)Options+=TEXT("?PublicDerby=1");
        UGameplayStatics::OpenLevel(this,Arena,true,Options);
    }),.12f,false);
}
void ACRController::GoToMenu() { HideMenu(); UGameplayStatics::OpenLevel(this,TEXT("/Game/Maps/MainMenu"),true); }
void ACRController::ToggleMenu()
{
    if(bResultsShown||ActorHasTag(TEXT("CR_Loading")))return;
    if(bMenuMap&&bShowFleetStats){bShowFleetStats=false;return;}
    if(bMenuMap&&Menu.IsValid())
    {
        if(MenuPage==EMenuPage::Character&&PendingPlayMode==CRMenuArena::PilotGallery){PendingPlayMode=0;SetMenuPage(EMenuPage::Main);}
        else if(MenuPage==EMenuPage::Character)SetMenuPage(MatchSetupPage());
        else if(MenuPage==EMenuPage::VehicleStyle||MenuPage==EMenuPage::Preparation||
                MenuPage==EMenuPage::CreateRoom||MenuPage==EMenuPage::Connect)SetMenuPage(EMenuPage::Vehicle);
        else if(MenuPage==EMenuPage::Vehicle&&!CRMenuArena::IsStandaloneGarage(PendingPlayMode))
            SetMenuPage(PendingPlayMode==CRMenuArena::Foundry?EMenuPage::Races:
                PendingPlayMode==2&&bFoundDerby?EMenuPage::FindRoom:EMenuPage::Derby);
        else if(MenuPage==EMenuPage::FindRoom)SetMenuPage(EMenuPage::Derby);
        else if(MenuPage==EMenuPage::Derby||MenuPage==EMenuPage::Races)SetMenuPage(EMenuPage::Play);
        else if(MenuPage==EMenuPage::Abilities)SetMenuPage(EMenuPage::About);
        else if(MenuPage!=EMenuPage::Main)SetMenuPage(EMenuPage::Main);
        return;
    }
    if(bRoomMenuVisible){GoToMenu();return;}
    if(!Menu.IsValid())ShowMenu();
    else if(MatchMenuPage!=EMatchMenuPage::Actions)CloseMatchSubpage();
    else HideMenu();
}
void ACRController::HideMenu()
{
    if(!bMenuMap&&MatchMenuPage!=EMatchMenuPage::Actions)
    {
        MatchMenuPage=EMatchMenuPage::Actions;
        if(bConfirmDisplay)RevertDisplaySettings();
    }
    if(Menu.IsValid() && GetWorld()->GetGameViewport()) GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Menu.ToSharedRef());
    Menu.Reset();if(CharacterPreview){CharacterPreview->Destroy();CharacterPreview=nullptr;}bUICursor=false;ApplyCameraInputMode();
}
void ACRController::ApplyCameraInputMode()
{
    bFreeLookApplied=!bMenuMap&&!Menu.IsValid()&&!bUICursor;
    bShowMouseCursor=!bFreeLookApplied;
    if(bFreeLookApplied)
    {
        FInputModeGameOnly Mode;Mode.SetConsumeCaptureMouseDown(false);SetInputMode(Mode);
        if(auto* Viewport=GetWorld()->GetGameViewport())Viewport->SetMouseCaptureMode(EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);
    }
    else
    {
        FInputModeGameAndUI Mode;Mode.SetHideCursorDuringCapture(false);Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        if(bMenuMap&&MenuPage==EMenuPage::Main&&Menu.IsValid())Mode.SetWidgetToFocus(Menu);
        SetInputMode(Mode);
    }
}
void ACRController::CursorPressed(){if(!Menu.IsValid()){bUICursor=true;ApplyCameraInputMode();}}
void ACRController::CursorReleased(){bUICursor=false;ApplyCameraInputMode();}
void ACRController::ShowMenu()
{
    RosterReleased();
    if(!IsLocalController() || Menu.IsValid() || !GetWorld()->GetGameViewport()) return;
    Path.Empty(); PendingVehicle.Reset(); ++PathSerial;
    if(bMenuMap)
    {
        if(MenuPage==EMenuPage::Main)
        {
            if(CharacterPreview)CharacterPreview->HideModels();
            else
            {
                FTimerHandle Warmup;
                GetWorldTimerManager().SetTimer(Warmup,FTimerDelegate::CreateWeakLambda(this,[this]()
                {
                    if(!bMenuMap||CharacterPreview||!Menu.IsValid())return;
                    CharacterPreview=GetWorld()->SpawnActor<ACRCharacterPreview>(FVector(0,0,-10000),FRotator::ZeroRotator);
                    if(CharacterPreview){CharacterPreview->HideModels();CharacterPreview->WarmPreviewAssets();}
                }),.35f,false);
            }
            const TWeakObjectPtr<ACRController> Weak(this);
            Menu=CRConceptMainMenu::Build(CRConceptMenuArt::Main(),
                [Weak](){if(Weak.IsValid())Weak->SetMenuPage(EMenuPage::Play);},
                [Weak](){if(Weak.IsValid()){Weak->PendingPlayMode=3;Weak->SetMenuPage(EMenuPage::Vehicle);}},
                [Weak](){if(Weak.IsValid()){Weak->PendingPlayMode=CRMenuArena::PilotGallery;Weak->SetMenuPage(EMenuPage::Character);}},
                [Weak](){if(Weak.IsValid())Weak->SetMenuPage(EMenuPage::Settings);},
                [Weak](){if(Weak.IsValid())Weak->SetMenuPage(EMenuPage::About);},
                [Weak](){if(Weak.IsValid())Weak->ConsoleCommand(TEXT("quit"));});
        }
        else if(MenuPage==EMenuPage::Play||MenuPage==EMenuPage::Derby||MenuPage==EMenuPage::Races||
                MenuPage==EMenuPage::Preparation||MenuPage==EMenuPage::FindRoom||
                MenuPage==EMenuPage::CreateRoom||MenuPage==EMenuPage::Connect||MenuPage==EMenuPage::About)
        {
            if(CharacterPreview)CharacterPreview->HideModels();
            Menu=BuildConceptFrontPage();
        }
        else Menu=BuildGarageMenu();
        GetWorld()->GetGameViewport()->AddViewportWidgetContent(Menu.ToSharedRef(),20);
        bUICursor=false;ApplyCameraInputMode();return;
    }
    MatchMenuPage=EMatchMenuPage::Actions;
    RefreshMatchMenu();
}
void ACRController::ShowHUD()
{
    if(HUD.IsValid()||!GetWorld()->GetGameViewport())return;
    const TWeakObjectPtr<ACRController> Weak(this);
    auto Hint=[](const TCHAR* Key,TFunction<FString()> Label,TFunction<void()> Action)
    {
        return SNew(SButton).ButtonStyle(&FCoreStyle::Get().GetWidgetStyle<FButtonStyle>("NoBorder"))
            .IsFocusable(false).ContentPadding(FMargin(8,3)).OnClicked_Lambda([Action](){Action();return FReply::Handled();})
            [SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[CRCinematicHUD::Key(Key)]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,0,0)
                    [SNew(STextBlock).Font(CRPresentation::Font("Regular",11)).ColorAndOpacity(FLinearColor(.79,.84,.85)).Text_Lambda([Label](){return FText::FromString(Label());})]];
    };
    auto Hints=SNew(SHorizontalBox).Visibility_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return D&&D->bDead?EVisibility::Collapsed:EVisibility::Visible;});
    auto AddHint=[&](TSharedRef<SWidget> Widget){if(Hints->NumSlots())Hints->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(16,0)[CRCinematicHUD::Divider(18)];Hints->AddSlot().AutoWidth()[Widget];};
    AddHint(Hint(TEXT("E"),[Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return FString(D&&D->SideGrip.Car?TEXT("Спрыгнуть"):D&&D->Vehicle?TEXT("Выйти"):TEXT("Сесть"));},[Weak](){if(Weak.IsValid())Weak->InteractPressed();}));
    AddHint(Hint(TEXT("Space"),[Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return FString(D&&D->Vehicle?TEXT("Ручник"):TEXT("Усил. прыжок"));},[Weak](){if(Weak.IsValid())Weak->HandbrakePressed();}));
    AddHint(Hint(TEXT("C"),[](){return FString(TEXT("Камера"));},[Weak](){if(Weak.IsValid())Weak->CenterCamera();}));
    AddHint(Hint(TEXT("WASD"),[Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return FString(D&&D->Vehicle?TEXT("Газ / руль"):TEXT("Движение"));},[](){}));
    AddHint(SNew(SBox).Visibility_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return D&&D->Vehicle&&!D->bDead?EVisibility::Visible:EVisibility::Collapsed;})
        [Hint(TEXT("T"),[Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;const float Wait=D&&D->Vehicle?D->Vehicle->RecoveryReadyAt-D->Time():0;return Wait>0?FString::Printf(TEXT("Возврат · %.0f с"),Wait):FString(TEXT("Поставить на колёса"));},[Weak](){if(Weak.IsValid())Weak->QuickRecoveryPressed();})]);
    Hints->AddSlot().AutoWidth().Padding(12,0)[SNew(SBox).Visibility_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return D&&!D->Vehicle&&!D->bDead?EVisibility::Visible:EVisibility::Collapsed;})[Hint(TEXT("Shift"),[](){return FString(TEXT("Бег"));},[](){})]];
    Hints->AddSlot().AutoWidth().Padding(12,0)[SNew(SBox).Visibility_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return D&&D->Vehicle&&D->Vehicle->Kind==ECRVehicleKind::Wing&&!D->bDead?EVisibility::Visible:EVisibility::Collapsed;})[Hint(TEXT("F"),[](){return FString(TEXT("Крылья"));},[Weak](){if(Weak.IsValid())Weak->WingsPressed();})]];
    Hints->AddSlot().AutoWidth().Padding(12,0)[SNew(SBox).Visibility_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return D&&!D->Vehicle&&!D->bDead?EVisibility::Visible:EVisibility::Collapsed;})[Hint(TEXT("Alt"),[Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;const float Wait=D?D->FootDashReadyAt-D->Time():0;return Wait>0?FString::Printf(TEXT("Отскок %.1f с"),Wait):FString(TEXT("Отскок"));},[Weak](){if(Weak.IsValid())Weak->FootDashPressed();})]];
    AddHint(Hint(TEXT("Esc"),[](){return FString(TEXT("Меню"));},[Weak](){if(Weak.IsValid())Weak->ShowMenu();}));
    auto Driving=[Weak]()
    {
        auto* Driver=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;
        return Driver&&Driver->Vehicle&&!Driver->bDead;
    };
    auto MatchState=[Weak]()->const ACRGameState*
    {
        return Weak.IsValid()?Weak->GetWorld()->GetGameState<ACRGameState>():nullptr;
    };
    auto Counter=[](const TCHAR* Label,TFunction<FString()> Value)
    {
        return SNew(STextBlock).Font(CRPresentation::Font("Bold",17)).Justification(ETextJustify::Center).ColorAndOpacity(CRMenuStyle::Cream)
            .Text_Lambda([Label,Value](){return FText::FromString(FString(Label)+TEXT(" ")+Value());});
    };
    auto Stats=SNew(SHorizontalBox)
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[CRTrioHUD::Counter(Weak,1,Counter(TEXT("ЖИВЫХ"),[MatchState](){const auto* S=MatchState();return S?FString::FromInt(S->Alive):TEXT("—");}))]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(17,0)[CRCinematicHUD::Divider(25)]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [SNew(SBox).WidthOverride(106)[SNew(STextBlock).Justification(ETextJustify::Center).Font(CRPresentation::Font("Bold",25)).ColorAndOpacity(CRMenuStyle::Cream)
            .Text_Lambda([MatchState]()
            {
                const auto* S=MatchState();
                if(S&&S->IsStarting())return FText::AsNumber(FMath::CeilToInt(S->StartTime-S->GetServerWorldTimeSeconds()));
                const int32 Time=S?FMath::Max(0,FMath::CeilToInt(S->EndTime-S->GetServerWorldTimeSeconds())):0;
                return FText::FromString(FString::Printf(TEXT("%02d:%02d"),Time/60,Time%60));
            })]]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(17,0)[CRCinematicHUD::Divider(25)]
        +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[CRTrioHUD::Counter(Weak,2,Counter(TEXT("ОБЕЗЬЯНЫ"),[MatchState](){const auto* S=MatchState();return S?FString::FromInt(S->Monkeys):TEXT("0");}))];
    auto Boss=[Weak](){return CRMatchHUD::NearbyBoss(Weak.IsValid()?Weak->HUDSubject():nullptr);};
    auto Alert=[Weak](){return CRMatchHUD::Alert(Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr);};
    auto Layout=SNew(SOverlay)
      +SOverlay::Slot()[SNew(SCRCinematicScrim).Visibility(EVisibility::HitTestInvisible)]
      +SOverlay::Slot()[CRTrioHUD::Markers(Weak,[Weak](){return Weak.IsValid()?Weak->HUDSubject():nullptr;})]
      +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(24,24,0,0)
      [CRMenuStyle::Panel(SNew(SCRMinimap).Controller(Weak).Subject_Lambda([Weak](){return TWeakObjectPtr<ACRDriver>(Weak.IsValid()?Weak->HUDSubject():nullptr);}).Visibility(EVisibility::HitTestInvisible),FMargin(6))]
      +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
      [SNew(SCRReticle)
        .Tint_Lambda([Weak](){return Weak.IsValid()?Weak->ReticleColor:FLinearColor::White;})
        .Pulse_Lambda([Weak](){return Weak.IsValid()?Weak->ReticlePulse:0.f;})
        .Visibility_Lambda([Weak](){return Weak.IsValid()&&Weak->IsReticleVisible()?EVisibility::HitTestInvisible:EVisibility::Collapsed;})]
      +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
      [SNew(SBox).WidthOverride(440).HeightOverride(130).VAlign(VAlign_Bottom)
        .Visibility_Lambda([Weak](){return Weak.IsValid()&&Weak->IsReticleVisible()&&!Weak->ReticleHint.IsEmpty()?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
        [SNew(SVerticalBox)
          +SVerticalBox::Slot().AutoHeight()
          [SNew(STextBlock).Font(CRPresentation::Font("Regular",13)).Justification(ETextJustify::Center)
            .ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor::Black)
            .ColorAndOpacity_Lambda([Weak](){return FSlateColor(Weak.IsValid()?Weak->ReticleColor:FLinearColor::White);})
            .Text_Lambda([Weak](){return FText::FromString(Weak.IsValid()?Weak->ReticleHint:FString());})]
          +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,4,0,0)
          [SNew(SBox).WidthOverride(106).HeightOverride(4)
            .Visibility_Lambda([Weak](){return Weak.IsValid()&&Weak->ReticleTargetHealth.IsSet()?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
            [SNew(SProgressBar).Tag(FName(TEXT("CRTargetHealth"))).Style(&CRCinematicHUD::HealthBarStyle())
              .BorderPadding(FVector2D::ZeroVector).FillColorAndOpacity(FLinearColor(.75f,.12f,.21f))
              .Percent_Lambda([Weak]()->TOptional<float>{return Weak.IsValid()?Weak->ReticleTargetHealth.Get(0.f):0.f;})]]]]

      +SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(24,0,0,27)[BuildVitalsPanel(false)]
      +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0,15,0,0)[CRCinematicHUD::Plate(Stats,FMargin(29,4,29,4),22.f)]
      +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0,106,0,0)
      [SNew(SBox).WidthOverride(460).Visibility_Lambda([Boss](){return Boss()?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
        [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.025f,.015f,.02f,.65f)).Padding(12,8)
          [SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(CRPresentation::Font("Bold",12)).Justification(ETextJustify::Center).ColorAndOpacity(FLinearColor(.96f,.9f,.85f))
              .Text(FText::FromString(TEXT("БОСС")))]
            +SVerticalBox::Slot().AutoHeight().Padding(0,6,0,5)[SNew(SBox).HeightOverride(8)
              [SNew(SProgressBar).Tag(FName(TEXT("CRBossHealth"))).Style(&CRCinematicHUD::HealthBarStyle()).BorderPadding(FVector2D::ZeroVector)
                .FillColorAndOpacity(FLinearColor(.68f,.10f,.17f))
                .Percent_Lambda([Boss]()->TOptional<float>{auto* B=Boss();return B?FMath::Clamp(B->HumanHealth/CRMeteor::BossHealth,0.f,1.f):0.f;})]]
            +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font(CRPresentation::Font("Regular",10)).Justification(ETextJustify::Center).ColorAndOpacity(FLinearColor(.86f,.83f,.8f))
              .Text_Lambda([Boss](){auto* B=Boss();return FText::FromString(!B?TEXT(""):B->IsEmerging()?TEXT("Выходит из кратера — дождитесь появления"):B->IsVulnerable()?TEXT("УЯЗВИМ · Атакуйте сейчас"):TEXT("Тараньте или используйте боевые сферы"));})]]]]
      +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0,172,0,0)
      [SNew(SBox).Visibility_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return D&&ACRPassBomb::ForCar(D->Vehicle)?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
        [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.10f,.013f,.018f,.86f)).Padding(18,10)
          [SNew(STextBlock).Font(CRPresentation::Font("Bold",17)).Justification(ETextJustify::Center).ColorAndOpacity(FLinearColor(1.f,.65f,.36f))
            .Text_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;auto* B=D?ACRPassBomb::ForCar(D->Vehicle):nullptr;return FText::FromString(B?FString::Printf(TEXT("БОМБА · %.1f С\nСтолкнись с машиной, чтобы передать"),B->Remaining()):FString());})]]]
      +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(20,0,20,194)
      [SNew(SBox).WidthOverride(760).Visibility_Lambda([Alert](){return Alert().IsEmpty()?EVisibility::Collapsed:EVisibility::HitTestInvisible;})
        [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.035f,.025f,.025f,.72f)).Padding(14,9)
          [SNew(STextBlock).Font(CRPresentation::Font("Regular",15)).WrapTextAt(730).Justification(ETextJustify::Center).ColorAndOpacity(FLinearColor(1.f,.84f,.58f))
            .Text_Lambda([Alert](){return FText::FromString(Alert());})]]]
      +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0,24,24,0)[CRCinematicHUD::Plate(Hint(TEXT("Esc"),[](){return FString(TEXT("Меню"));},[Weak](){if(Weak.IsValid())Weak->ShowMenu();}),FMargin(12,1,14,1),13.f)]
      +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0,110,35,0)
      [SNew(SBox).WidthOverride(280).Visibility_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;return D&&D->bDead&&D->LastDamageReason==TEXT("Сбит машиной")?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
        [SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.065f,.013f,.021f,.78f)).Padding(20,16)
          [SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("ВЫ СБИТЫ"))).Font(CRPresentation::Font("Bold",24)).ColorAndOpacity(FLinearColor(.95f,.92f,.90f))]
            +SVerticalBox::Slot().AutoHeight().Padding(0,6)[SNew(STextBlock).Text(FText::FromString(TEXT("GAME OVER"))).Font(CRPresentation::Font("Regular",15)).ColorAndOpacity(FLinearColor(.8f,.4f,.42f))]]]]
      +SOverlay::Slot().HAlign(HAlign_Fill).VAlign(VAlign_Bottom).Padding(24,0,24,9)
      [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
        .Visibility_Lambda([Driving](){return Driving()?EVisibility::Collapsed:EVisibility::Visible;})
        [CRCinematicHUD::Plate(Hints,FMargin(15,2,17,2),12.f)]]
      +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0,0,0,23)
      [SNew(SBox).Visibility_Lambda([Driving](){return Driving()?EVisibility::Visible:EVisibility::Collapsed;})
        [CRCinematicHUD::Plate(Hint(TEXT("E"),[](){return FString(TEXT("Выйти"));},[Weak](){if(Weak.IsValid())Weak->InteractPressed();}),FMargin(12,1,14,1),13.f)]]
      +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(410,0,410,72)
      [SNew(STextBlock).Font(CRPresentation::Font("Regular",10)).ColorAndOpacity(FLinearColor(.8f,.84f,.84f)).ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor(0,0,0,.65f))
        .Text_Lambda([Weak](){auto* D=Weak.IsValid()?Weak->HUDSubject():nullptr;auto* C=D?D->Vehicle.Get():nullptr;if(!C)return FText::GetEmpty();if(C->IsTeleporting())return FText::FromString(TEXT("Тёмный горизонт · погружение"));if(C->IsEngineDisabled())return FText::FromString(FString::Printf(TEXT("ИМПУЛЬС · Двигатель отключён · %.1f с"),C->EngineDisabledUntil-D->Time()));return FText::GetEmpty();})]
      +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0,0,24,27)
      [SNew(SVerticalBox)+SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0,0,0,9)[BuildAbilitySlots()]
        +SVerticalBox::Slot().AutoHeight()[BuildVitalsPanel(true)]]
      +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(24,0,24,112)[SNew(SBox).WidthOverride(660)[SNew(STextBlock).Font(CRPresentation::Font("Regular",12)).WrapTextAt(660).Justification(ETextJustify::Center).ColorAndOpacity(FLinearColor(.8,.95,.95)).ShadowOffset(FVector2D(1,1)).ShadowColorAndOpacity(FLinearColor::Black)
        .Text_Lambda([Weak](){auto* D=Weak.IsValid()?Cast<ACRDriver>(Weak->GetPawn()):nullptr;if(!D)return FText::GetEmpty();if(D->bDead)return FText::FromString((FString(TEXT("Наблюдение: "))+(Weak->CameraDriver.IsValid()&&!Weak->CameraDriver->bDead?CRCharacters::ModelName(Weak->CameraDriver->ColorIndex):TEXT("нет выживших"))+TEXT(" · ЛКМ — следующий · ПКМ — предыдущий")));
            if(auto* S=D->GetWorld()->GetGameState<ACRGameState>();S&&S->bWaitingForHost)return FText::FromString(Weak->HasAuthority()?TEXT("Комната открыта · F5 — начать с ботами"):TEXT("Ожидаем начала раунда хозяином комнаты"));
            if(D->RecoveryStartedAt>=0)return FText::FromString(FString::Printf(TEXT("Возврат машины: %.0f%% · Держи R"),FMath::Clamp((D->Time()-D->RecoveryStartedAt)*50.f,0.f,100.f)));
            if(D->PickupNoticeUntil>D->Time())return FText::FromString(D->PickupNotice);
            if(auto* S=D->GetWorld()->GetGameState<ACRGameState>();S&&S->FinalThreeAt>0&&D->Time()-S->FinalThreeAt<5)return FText::FromString(TEXT("ФИНАЛ · Осталось трое!"));
            if(D->DamageNoticeUntil>D->Time())return FText::FromString(D->LastDamageReason);
            if(auto* S=D->GetWorld()->GetGameState<ACRGameState>();S&&S->bOvertime)return FText::FromString(Weak->NavigationHint);
            if(!D->Vehicle&&!Weak->NavigationHint.IsEmpty())return FText::FromString(Weak->NavigationHint);
            if(auto* S=D->GetWorld()->GetGameState<ACRGameState>();S&&S->Phase>=2)return FText::FromString(TEXT("ПОСЛЕДНЯЯ МИНУТА · Обезьяны стали быстрее"));
            if(D->Time()<D->ProtectedUntil)return FText::FromString(TEXT("Короткая защита · Доберись до машины"));for(TActorIterator<ACRArenaStation> It(D->GetWorld());It;++It){
            if(FVector::DistSquared2D(It->GetActorLocation(),D->GetActorLocation())<FMath::Square(800.f)){
                if(It->CooldownUntil>D->Time())return FText::FromString(FString::Printf(TEXT("%s · Готов через %.0f с"),It->Kind==ECRArenaStationKind::Repair?TEXT("Ремонт"):TEXT("Метеорит"),It->CooldownUntil-D->Time()));
                if(It->Kind==ECRArenaStationKind::Repair)return FText::FromString(It->Progress>0?FString::Printf(TEXT("Ремонт %.0f%% · Не двигайся"),It->Progress*100):FString(TEXT("Ремонт · Останови машину на площадке на 5 секунд")));
                if(auto* E=D->GetWorld()->GetSubsystem<UCRBossEncounter>();E&&E->LivingBoss())return FText::FromString(TEXT("Сначала победите босса на арене"));
                return FText::FromString(TEXT("Ударь рычаг машиной, чтобы вызвать метеорит"));}}
            if(D->Vehicle&&!D->Vehicle->IsCritical()&&D->Vehicle->Health<D->Vehicle->MaxHealth()*.25f)return FText::FromString(TEXT("Критические повреждения · Найди сферу ремонта"));return FText::GetEmpty();})]];
    Layout->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0,64,24,0)
        [CRMenuStyle::Panel(SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[CRCinematicHUD::Key(TEXT("Tab"))]
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,0,0)[SNew(STextBlock).Text(FText::FromString(TEXT("Участники"))).Font(CRPresentation::Font("Regular",11)).ColorAndOpacity(CRMenuStyle::Cream)],FMargin(10,5))];
    Layout->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(24)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            .Visibility_Lambda([Weak](){return Weak.IsValid()&&Weak->IsRosterVisible()?EVisibility::HitTestInvisible:EVisibility::Collapsed;})[BuildMatchRoster()]];
    // The viewport already applies the project's DPI curve. Compensate for it so
    // this responsive layout is scaled once, and remains legible at 720p.
    HUD=SNew(SDPIScaler).DPIScale_Lambda([Weak](){int32 X=1600,Y=1000;if(Weak.IsValid())Weak->GetViewportSize(X,Y);const float Base=GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(FIntPoint(X,Y));return CRPresentation::Current().HUDScale*FMath::Clamp(FMath::Min(float(X)/1600.f,float(Y)/900.f),.85f,1.6f)/FMath::Max(.1f,Base);})[Layout];
    GetWorld()->GetGameViewport()->AddViewportWidgetContent(HUD.ToSharedRef(),5);
}

void ACRController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::RightMouseButton,IE_Pressed,this,&ACRController::SecondaryAbilityPressed);
    InputComponent->BindKey(EKeys::MiddleMouseButton,IE_Pressed,this,&ACRController::TertiaryAbilityPressed);
    InputComponent->BindKey(EKeys::Q,IE_Pressed,this,&ACRController::TertiaryAbilityPressed);
    InputComponent->BindKey(EKeys::F5,IE_Pressed,this,&ACRController::RequestStartMatch);
    InputComponent->BindKey(EKeys::F,IE_Pressed,this,&ACRController::WingsPressed);
    InputComponent->BindKey(EKeys::LeftMouseButton,IE_Pressed,this,&ACRController::AbilityPressed);
    InputComponent->BindAction("Interact",IE_Pressed,this,&ACRController::InteractPressed);
    InputComponent->BindAction("CenterCamera",IE_Pressed,this,&ACRController::CenterCamera);
    InputComponent->BindKey(EKeys::SpaceBar,IE_Pressed,this,&ACRController::HandbrakePressed);
    InputComponent->BindKey(EKeys::SpaceBar,IE_Released,this,&ACRController::StopFootJump);
    InputComponent->BindKey(EKeys::LeftAlt,IE_Pressed,this,&ACRController::FootDashPressed);
    InputComponent->BindKey(EKeys::T,IE_Pressed,this,&ACRController::QuickRecoveryPressed);
    InputComponent->BindAction("Menu",IE_Pressed,this,&ACRController::ToggleMenu);
    InputComponent->BindKey(EKeys::Tab,IE_Pressed,this,&ACRController::RosterPressed);
    InputComponent->BindKey(EKeys::Tab,IE_Released,this,&ACRController::RosterReleased);
    // Explicit F2 binding also bypasses old user input configs that still map Tab to cursor.
    InputComponent->BindKey(EKeys::F2,IE_Pressed,this,&ACRController::CursorPressed);
    InputComponent->BindKey(EKeys::F2,IE_Released,this,&ACRController::CursorReleased);
    InputComponent->BindAxis("LookX",this,&ACRController::LookHorizontal);
    InputComponent->BindAxis("LookY",this,&ACRController::LookVertical);
    InputComponent->BindAxis("Forward",this,&ACRController::Forward); InputComponent->BindAxis("Right",this,&ACRController::Right);
    InputComponent->BindAxis("CameraZoom",this,&ACRController::ZoomCamera);
}
void ACRController::Forward(float Value)
{
    ForwardInput=Value;
}
void ACRController::Right(float Value)
{
    RightInput=Value;
}
void ACRController::InteractPressed() { if(!Menu.IsValid())if(auto* Driver=Cast<ACRDriver>(GetPawn())) { Path.Empty(); PendingVehicle.Reset(); ++PathSerial; Driver->Interact(); } }
void ACRController::AbilityPressed() { if(!bUICursor)CastClick(); }
void ACRController::SecondaryAbilityPressed()
{
    if(Menu.IsValid()||bUICursor)return;
    auto* D=Cast<ACRDriver>(GetPawn());if(!D)return;
    if(D->bDead){PreviousSpectator();return;}
    if(D->Vehicle){FHitResult Hit;FVector Target;AimTrace(Hit,Target);D->UseAbilitySlot(1,Target);}
}
void ACRController::TertiaryAbilityPressed()
{
    if(Menu.IsValid()||bUICursor)return;
    auto* Driver=Cast<ACRDriver>(GetPawn());
    if(!Driver||Driver->bDead||!Driver->Vehicle)return;
    FHitResult Hit;
    FVector Target;
    AimTrace(Hit,Target);
    Driver->UseAbilitySlot(2,Target);
}
void ACRController::CastClick()
{
    if(Menu.IsValid())return;
    auto* Driver=Cast<ACRDriver>(GetPawn()); if(!Driver)return;if(Driver->bDead){NextSpectator();return;}
    FHitResult Hit;FVector Target;AimTrace(Hit,Target);
    if(Driver->Vehicle)Driver->UseAbility(Target);
    else if(auto* Car=Cast<ACRVehicle>(Hit.GetActor());Car && Car->IsAvailable())
    {
        PendingVehicle=Car;
        FVector Approach=Driver->GetActorLocation()-Car->GetActorLocation(); Approach.Z=0; Approach.Normalize();
        Navigate(Car->GetActorLocation()+Approach*240);
    }
}
void ACRController::Navigate(FVector Goal)
{
    auto* Driver=Cast<ACRDriver>(GetPawn()); if(!Driver || Driver->bDead)return;
    auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()); if(!Nav)return;
    FNavLocation Point; if(!Nav->ProjectPointToNavigation(Goal,Point,FVector(200,200,500)))return;
    const auto* Data=Nav->GetNavDataForProps(Driver->GetNavAgentPropertiesRef(),Driver->GetActorLocation()); if(!Data)return;
    const uint32 Serial=++PathSerial; Path.Empty();
    FPathFindingQuery Query(this,*Data,Driver->GetActorLocation(),Point.Location);
    Nav->FindPathAsync(Driver->GetNavAgentPropertiesRef(),Query,FNavPathQueryDelegate::CreateWeakLambda(this,[this,Serial](uint32,ENavigationQueryResult::Type Result,FNavPathSharedPtr ResultPath){
        if(Serial!=PathSerial || Menu.IsValid() || Result!=ENavigationQueryResult::Success || !ResultPath.IsValid())return;
        for(const auto& Point:ResultPath->GetPathPoints())Path.Add(Point.Location);PathIndex=1;
    }));
    DrawDebugCircle(GetWorld(),Point.Location+FVector(0,0,10),55,20,FColor::Green,false,.6,0,3,FVector(1,0,0),FVector(0,1,0),false);
}
void ACRController::ZoomCamera(float Value){if(!Menu.IsValid())ChaseZoom=FMath::Clamp(ChaseZoom-Value*90,650.f,1500.f);}
void ACRController::CenterCamera(){if(Menu.IsValid())return;if(auto* Driver=Cast<ACRDriver>(GetPawn())){if(!Driver->Vehicle||Driver->bDead)return;ChaseYaw=Driver->GetActorRotation().Yaw;ChasePitch=-18;}}
void ACRController::HandbrakePressed(){if(Menu.IsValid())return;if(auto* D=Cast<ACRDriver>(GetPawn());D&&!D->Vehicle&&!D->bDead)D->Jump();}
void ACRController::FootDashPressed()
{
    if(Menu.IsValid()||bUICursor)return;
    if(auto* D=Cast<ACRDriver>(GetPawn()))
    {
        const FRotationMatrix Basis(FRotator(0,D->Boom->GetComponentRotation().Yaw,0));
        FVector Direction=Basis.GetUnitAxis(EAxis::X)*ForwardInput+Basis.GetUnitAxis(EAxis::Y)*RightInput;
        if(Direction.IsNearlyZero())Direction=D->GetActorForwardVector();
        Path.Empty();PendingVehicle.Reset();++PathSerial;D->StartFootDash(Direction);
    }
}
void ACRController::StopFootJump(){if(auto* Driver=Cast<ACRDriver>(GetPawn()))Driver->StopJumping();}
void ACRController::PlayerTick(float Delta)
{
    if(bConfirmDisplay&&GetWorld()->GetTimeSeconds()>DisplayConfirmDeadline)RevertDisplaySettings();
    Super::PlayerTick(Delta);if(HasAuthority())ApplyStartingVehicle();if(!IsLocalController())return;
    CRTrioInvites::Pump(*this,SelectedVehicle);
#if !UE_BUILD_SHIPPING
    if(!GIsEditor&&FParse::Param(FCommandLine::Get(),TEXT("CRTomatoProof")))
    {
        extern void CRTomatoProof(UWorld*);
        CRTomatoProof(GetWorld());
        ChaseYaw=0;ChasePitch=-12;ChaseZoom=880;
    }
#endif
#if !UE_BUILD_SHIPPING
    extern void CRRoundReplayQATick(ACRController*,const TSharedPtr<SWidget>&);
    CRRoundReplayQATick(this,Menu);
#endif
    if(const auto* Replay=GetWorld()->GetSubsystem<UCRRoundReplay>();Replay&&Replay->IsPlaying(*this))return;
    extern void CRLoadQATick(ACRController*);CRLoadQATick(this);
    UpdateNavigationHint();
    UpdateMatchCues();
    if(bMenuMap&&Menu.IsValid()&&!ActorHasTag(TEXT("CR_MenuReadyLogged"))){Tags.Add(TEXT("CR_MenuReadyLogged"));UE_LOG(LogTemp,Display,TEXT("CR_MENU_READY elapsed=%.3f preview_spawned=%d map=%s"),FPlatformTime::Seconds()-GStartTime,CharacterPreview?1:0,*GetWorld()->GetMapName());}
    CharacterMenuSmokeTick();
    NocturneSmokeTick();
    VehicleStylesQATick();
    extern void CRVehicleMenuPerformanceQA(ACRCharacterPreview*,int32,TFunctionRef<void(int32)>,TFunctionRef<void()>);
    if(bMenuMap)CRVehicleMenuPerformanceQA(CharacterPreview,SelectedVehicle,[this](int32 I){ChooseVehicle(I);},[this](){SetMenuPage(EMenuPage::Vehicle);});
    extern void CRMenuPerformanceQA(ACRCharacterPreview*,int32,TFunctionRef<void(int32)>,TFunctionRef<void()>);
    if(bMenuMap)CRMenuPerformanceQA(CharacterPreview,SelectedCharacter,[this](int32 I){ChooseCharacter(I);},[this]()
    {
        BeginCharacterSelection(0);
        SetMenuPage(EMenuPage::Character);
        if(CharacterPreview)CharacterPreview->ShowCharacter();
    });
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFleetPlaytestQA")))
    {
        extern void CRFleetPlaytestQA(ACRController*,ACRCharacterPreview*,TFunctionRef<void()>,
            TFunctionRef<void(int32)>,TFunctionRef<void()>);
        CRFleetPlaytestQA(this,CharacterPreview,[this](){BeginCharacterSelection(0);},
            [this](int32 Kind){ChooseVehicle(Kind);},
            [this](){ConfirmVehicle();StartGame(false);});
    }
#endif
    ArenaFeaturesSmokeTick();
    if(const auto* State=GetWorld()->GetGameState<ACRGameState>();State&&State->bOver&&!bResultsShown)ShowRoundResults();
    RosterSmokeTick();
    UpdateRoomMenu();
    MatchMenuQATick();
    auto* Driver=Cast<ACRDriver>(GetPawn());
    FreeLookSmokeTick(Delta);
    JumpKartSmokeTick(Delta);
    TrapPickupSmokeTick();
    FleetSmokeTick();
    MechanicalSmokeTick();
    MonkeySmokeTick();
    GameplayQASmokeTick();
    ReleaseQASmokeTick();
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRTrafficQA")))
    {
        extern void CRTrafficQATick(ACRController*,float&,float&);
        CRTrafficQATick(this,ForwardInput,RightInput);
    }
#endif
    if(Driver){UpdateMovement(Delta);UpdateCamera(Delta);if(HUDPortrait)HUDPortrait->Follow(HUDSubject());}
    MeteorQATick();
    CRStuntSmoke(this,Delta);
    CRWorldSmoke(this,Delta);
    CRCombatVisuals(this);
    extern void CRPassBombQA(ACRController*);CRPassBombQA(this);
    extern void CRDualAbilityQA(ACRController*);CRDualAbilityQA(this);
    extern void CRWorldRepairQA(ACRController*);CRWorldRepairQA(this);
    extern void CRPedestrianQA(ACRController*);CRPedestrianQA(this);
    extern void CRFootMobilityQA(ACRController*);CRFootMobilityQA(this);
    extern void CRFootSkillsQA(ACRController*);CRFootSkillsQA(this);
    extern void CRSideGripQA(ACRController*);CRSideGripQA(this);
    extern void CRRamQA(ACRController*);CRRamQA(this);
    extern void CRRamNetQA(ACRController*);CRRamNetQA(this);
    extern void CRSideGripNetQA(ACRController*);CRSideGripNetQA(this);
    extern void CRWorldRepairNetQA(ACRController*);CRWorldRepairNetQA(this);
    extern void CRFootMobilityNetQA(ACRController*);CRFootMobilityNetQA(this);
    extern void CRShieldHorizonNetQA(ACRController*);extern void CREMPNetQA(ACRController*);if(!HasAuthority()){CRShieldHorizonNetQA(this);CREMPNetQA(this);}
    extern void CRDualAbilityNetQA(ACRController*);CRDualAbilityNetQA(this);
    extern void CRRocketScarQA(ACRController*);CRRocketScarQA(this);
    extern void CRRoofRocketQA(ACRController*);CRRoofRocketQA(this);
    extern void CRImpactOrbVisuals(ACRController*);CRImpactOrbVisuals(this);
    extern void CRElectricOrbVisuals(ACRController*);CRElectricOrbVisuals(this);
    extern void CRDriveRefinementVisuals(ACRController*);CRDriveRefinementVisuals(this);
    TricycleTestTick();
    extern void CRFleetStatsQA(ACRController*,TSharedPtr<SWidget>);CRFleetStatsQA(this,Menu);
    extern void CRDestructionDriveVisuals(ACRController*);CRDestructionDriveVisuals(this);
    extern void CRCinematicHUDVisuals(ACRController*,TSharedPtr<SWidget>);CRCinematicHUDVisuals(this,HUD);
    extern void CRMinimapQA(ACRController*,TSharedPtr<SWidget>);CRMinimapQA(this,HUD);
    extern void CRPolish15QA(ACRController*);CRPolish15QA(this);
    extern void CRMatchClarityVisuals(ACRController*,TSharedPtr<SWidget>);CRMatchClarityVisuals(this,HUD);
    CRPolishVisuals(this);
    extern void CRPanelDamageVisuals(ACRController*);CRPanelDamageVisuals(this);
    extern void CRFleetPanelVisuals(ACRController*);CRFleetPanelVisuals(this);
    extern void CRGameplayPolishVisuals(ACRController*);CRGameplayPolishVisuals(this);
    CRChaosVisuals(this);
    extern void CRPhaseEchoQA(ACRController*);CRPhaseEchoQA(this);
    if(GetNetMode()==NM_Client)CRCombatNet(GetWorld());
    UpdateReticle(Delta);
#if !UE_BUILD_SHIPPING
    const float Time=GetWorld()->GetTimeSeconds();
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFlowSmoke")))
    {
        static int32 Stage=0;static TWeakObjectPtr<ACRVehicle> FlowCar;
        if(Stage==0&&bMenuMap&&Menu.IsValid()&&Time>1){Stage=1;StartGame(false);return;}
        if(Stage==1&&!bMenuMap&&Driver&&Time>3)
        {
            int32 Cars=0;ACRVehicle* Nearest=nullptr;double Best=DBL_MAX;
            for(TActorIterator<ACRVehicle> It(GetWorld());It;++It){++Cars;const double D=FVector::DistSquared2D(Driver->GetActorLocation(),It->GetActorLocation());if(It->IsAvailable()&&D<Best){Best=D;Nearest=*It;}}
            if(Nearest){Driver->SetActorLocation(Nearest->GetActorLocation()+FVector(0,-250,25));Driver->Enter(Nearest);}
            if(Cars>=20&&Driver->Vehicle){UE_LOG(LogTemp,Display,TEXT("CR_FLOW_ENTER_OK cars=%d"),Cars);Driver->UseAbility(Driver->GetActorLocation()+FVector(1000,0,0));Stage=2;}
        }
        if(Stage==2&&Time>5)
        {
            FString Output=FPaths::Combine(FPaths::ProjectDir(),TEXT("prototype-preview.png"));
            FParse::Value(FCommandLine::Get(),TEXT("CRFlowScreenshot="),Output);
            FScreenshotRequest::RequestScreenshot(Output,true,false);
            Stage=3;
        }
        if(Stage==3&&Time>7&&Driver&&Driver->Vehicle){FlowCar=Driver->Vehicle;FlowCar->Damage(1000);Stage=31;}
        if(Stage==31&&Driver&&Driver->bDead&&!Driver->Vehicle&&FlowCar.IsValid()&&FlowCar->bBombShattered&&FlowCar->Health<=0){UE_LOG(LogTemp,Display,TEXT("CR_FLOW_DESTRUCTION_OK driver_eliminated=1 vehicle_detached=1 wreck_shattered=1"));Stage=4;}
        if(Stage==4&&Time>11){GoToMenu();Stage=5;return;}
        if(Stage==5&&bMenuMap&&Menu.IsValid()&&Time>1){UE_LOG(LogTemp,Display,TEXT("CR_FLOW_OK"));FPlatformMisc::RequestExitWithStatus(false,0);}
        if(Time>22){UE_LOG(LogTemp,Error,TEXT("CR_FLOW_FAILED stage=%d"),Stage);FPlatformMisc::RequestExitWithStatus(false,1);}
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("CRNetSmoke"))&&GetNetMode()==NM_Client&&Driver)
    {
        static bool SawKartDamage=false,SawRemoteModels=false,SawPhysicsMotion=false,SawVitals=false;
        static float EnteredAt=0;static FVector PhysicsStart;
        SawVitals|=Driver->HumanHealth==80&&Driver->HeldAbility==ECRPickupKind::Shield;
        if(Driver->Vehicle)
        {
            if(!EnteredAt){EnteredAt=Time;PhysicsStart=Driver->Vehicle->GetActorLocation();InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));}
            if(Time>=EnteredAt+2)InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
            SawPhysicsMotion|=Driver->Vehicle->UsesRigidBody()&&FVector::Dist2D(PhysicsStart,Driver->Vehicle->GetActorLocation())>180;
        }
        else ForwardInput=0;
        const bool HumanNet=FParse::Param(FCommandLine::Get(),TEXT("CRHumanNetSmoke"));
        const int32 StyleA=HumanNet?6:1,StyleB=HumanNet?13:4;
        if(FParse::Param(FCommandLine::Get(),TEXT("CRCharacterNetSmoke"))&&!SawRemoteModels)
        {
            TSet<uint8> Styles;bool ModelsMatch=true;
            for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(!It->IsA<ACRMonkey>())
            {
                Styles.Add(It->ColorIndex);
                ModelsMatch&=It->GetMesh()->GetSkeletalMeshAsset()&&It->GetMesh()->GetSkeletalMeshAsset()->GetPathName().StartsWith(CRCharacters::AssetFolder(It->ColorIndex));
            }
            SawRemoteModels=ModelsMatch&&Styles.Contains(StyleA)&&Styles.Contains(StyleB);
        }
        if(Driver->Vehicle&&Driver->Vehicle->HasJumpKartModel()&&Driver->Vehicle->DetachedModules&&Driver->Vehicle->Health>0)
        {
            int32 Visible=0;for(int32 i=0;i<Driver->Vehicle->JumpKartParts.Num();++i)Visible+=Driver->Vehicle->JumpKartParts[i]->IsVisible();
            SawKartDamage|=Visible>0&&Visible<23&&Driver->Vehicle->MissingKartWheels()==1&&Driver->Vehicle->JumpKartChassis->IsVisible()&&Driver->Vehicle->JumpKartParts[1]->IsVisible()&&FMath::IsNearlyEqual(Driver->Vehicle->Speed(),2700.f*.82f,.01f);
        }
        if(Driver->Vehicle){bSmokeEntered=true;if(Driver->bSteeringControls)bSmokeSteering=true;}
        if(!bSmokeEntered&&Time>NextSmokeAction)
        {
            NextSmokeAction=Time+.5f;ACRVehicle* Closest=nullptr;double Best=DBL_MAX;
            for(TActorIterator<ACRVehicle> It(GetWorld());It;++It){double D=FVector::DistSquared2D(Driver->GetActorLocation(),It->GetActorLocation());if(It->IsAvailable()&&D<Best){Best=D;Closest=*It;}}
            if(Closest){if(Best<FMath::Square(330.f))Driver->RequestEnter(Closest);else{FVector Dir=(Driver->GetActorLocation()-Closest->GetActorLocation()).GetSafeNormal2D();Navigate(Closest->GetActorLocation()+Dir*230);}}
        }
        if(bSmokeEntered&&bSmokeSteering&&!Driver->Vehicle&&!Driver->bDead&&Driver->ProtectedUntil>Driver->Time())
        {
            if(!SawPhysicsMotion||!SawVitals){UE_LOG(LogTemp,Error,TEXT("CR_NET_PHYSICS_FAILED motion=%d vitals=%d"),SawPhysicsMotion,SawVitals);FPlatformMisc::RequestExitWithStatus(false,1);return;}
            UE_LOG(LogTemp,Display,TEXT("CR_NET_PHYSICS_OK driving, human HP and held ability replicate"));
            if(FParse::Param(FCommandLine::Get(),TEXT("CRKartNetSmoke")))
            {
                if(!SawKartDamage){UE_LOG(LogTemp,Error,TEXT("CR_KART_NET_FAILED missing replicated partial breakup"));FPlatformMisc::RequestExitWithStatus(false,1);return;}
                UE_LOG(LogTemp,Display,TEXT("CR_KART_NET_OK model, partial breakup state, wreck and ejection"));
            }
            if(FParse::Param(FCommandLine::Get(),TEXT("CRCharacterNetSmoke")))
            {
                if(Driver->ColorIndex!=CRCharacters::LoadSelection()||!SawRemoteModels)return;
                UE_LOG(LogTemp,Display,TEXT("CR_NET_STYLES_OK own=%d remote_models=%d,%d"),Driver->ColorIndex,StyleA,StyleB);
            }
            UE_LOG(LogTemp,Display,TEXT("CR_NET_CLIENT_OK enter, vehicle state, wreck, ejection and protection"));
            if(!FParse::Param(FCommandLine::Get(),TEXT("CRCombatNet")))FPlatformMisc::RequestExitWithStatus(false,0);
        }
        if(Time>32){UE_LOG(LogTemp,Error,TEXT("CR_NET_CLIENT_FAILED entered=%d steering=%d models=%d"),bSmokeEntered,bSmokeSteering,SawRemoteModels);FPlatformMisc::RequestExitWithStatus(false,1);}
    }
#endif
    if(Menu.IsValid()||!Driver||Driver->bDead){Path.Empty();return;}
    if(PendingVehicle.IsValid())
    {
        if(!PendingVehicle->IsAvailable()){PendingVehicle.Reset();Path.Empty();++PathSerial;}
        else if(FVector::DistSquared2D(Driver->GetActorLocation(),PendingVehicle->GetActorLocation())<FMath::Square(320.f))
        {Driver->RequestEnter(PendingVehicle.Get());PendingVehicle.Reset();Path.Empty();++PathSerial;}
    }
    while(Path.IsValidIndex(PathIndex)&&FVector::DistSquared2D(Driver->GetActorLocation(),Path[PathIndex])<FMath::Square(Driver->Vehicle?100.f:45.f))++PathIndex;
    if(Path.IsValidIndex(PathIndex)){FVector Direction=Path[PathIndex]-Driver->GetActorLocation();Direction.Z=0;Driver->AddMovementInput(Direction.GetSafeNormal(),1);}
}