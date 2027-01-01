#include "CRGame.h"
#include "CRConceptMainMenu.h"
#include "CRConceptMenuArt.h"
#include "CRMenuStyle.h"
#include "CRAbilityIcon.h"
#include "CRCharacters.h"
#include "Components/AudioComponent.h"
#include "GameFramework/GameUserSettings.h"
#include "Misc/App.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SInputKeySelector.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Notifications/SProgressBar.h"

void ACRController::ApplyMenuSettings()
{
 SettingsDraft.Clamp();auto* S=UGameUserSettings::GetGameUserSettings();
 if(S&&(S->GetScreenResolution()!=SettingsDraft.Resolution||int32(S->GetFullscreenMode())!=SettingsDraft.WindowMode)){
  PreviousResolution=S->GetScreenResolution();PreviousWindowMode=int32(S->GetFullscreenMode());bConfirmDisplay=true;DisplayConfirmDeadline=GetWorld()->GetTimeSeconds()+15;
 }
 CRPresentation::Current()=SettingsDraft;SettingsDraft.Save();SettingsDraft.ApplyDisplay();
 SetMusicVolume(SettingsDraft.MusicVolume);SetCameraShakeAmount(SettingsDraft.Shake);
 FApp::SetVolumeMultiplier(SettingsDraft.MasterVolume);FApp::SetUnfocusedVolumeMultiplier(SettingsDraft.BackgroundAudio?1.f:0.f);
 SetMenuPage(EMenuPage::Settings);Message=bConfirmDisplay?TEXT("Сохранить новый режим экрана? Через 15 секунд прежний режим восстановится."):TEXT("Настройки сохранены");
}
void ACRController::RevertDisplaySettings()
{
 if(!bConfirmDisplay)return;bConfirmDisplay=false;
 if(auto* S=UGameUserSettings::GetGameUserSettings()){S->SetScreenResolution(PreviousResolution);S->SetFullscreenMode(EWindowMode::ConvertIntToWindowMode(PreviousWindowMode));S->ApplySettings(false);S->ConfirmVideoMode();S->SaveSettings();}
 SettingsDraft.ReadDisplay();CRPresentation::Current().ReadDisplay();
 if((bMenuMap&&MenuPage==EMenuPage::Settings)||(!bMenuMap&&MatchMenuPage==EMatchMenuPage::Settings))
 {
  SetMenuPage(EMenuPage::Settings);
  Message=TEXT("Прежний режим экрана восстановлен");
 }
}
TSharedRef<SWidget> ACRController::BuildSettingsPanel()
{
 using CRMenuStyle::Text;
 const TWeakObjectPtr<ACRController> W(this);
 auto C=SNew(SConstraintCanvas);
 // Keep these treatments local. The in-game HUD has its own user-selected theme.
 const FLinearColor Gold=FLinearColor::FromSRGBColor(FColor(255,218,55));
 const FLinearColor Ivory=CRConceptMainMenu::Cream;
 const FLinearColor Muted(.56f,.65f,.79f);
 const FLinearColor Line(.18f,.23f,.33f,.52f);
 const FLinearColor Ink(.005f,.009f,.023f,.91f);
 constexpr float RowWidth=824.f,ControlX=424.f,ControlWidth=382.f,ControlHeight=46.f,ControlInset=14.f;
 constexpr float PreviewX=848.f,PreviewWidth=520.f,PreviewInset=28.f,PreviewContent=PreviewWidth-2.f*PreviewInset;
 int32 Layer=0;
 auto Place=[&](float X,float Y,float Width,float Height,TSharedRef<SWidget> V)
 {
  C->AddSlot().Offset(FMargin(X,Y,Width,Height)).Alignment(FVector2D::ZeroVector).ZOrder(Layer++)[V];
 };
 auto Plate=[&](float X,float Y,float Width,float Height,FLinearColor Color)
 {
  Place(X,Y,Width,Height,SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
   .BorderBackgroundColor(Color).Visibility(EVisibility::HitTestInvisible));
 };
 auto Rule=[&](float X,float Y,float Width){Plate(X,Y,Width,1,Line);};
 auto Title=[&](const TCHAR* Value,int32 Size)
 {
  return SNew(STextBlock).Text(FText::FromString(Value)).Font(FCoreStyle::GetDefaultFontStyle("Bold",Size)).ColorAndOpacity(Ivory);
 };
 static const TCHAR* Tabs[]={TEXT("ИЗОБРАЖЕНИЕ"),TEXT("ГРАФИКА"),TEXT("ЗВУК"),TEXT("УПРАВЛЕНИЕ"),TEXT("ИНТЕРФЕЙС")};
 static constexpr float Widths[]={320.f,250.f,185.f,302.f,287.f};
 float TabX=0;
 Rule(0,61,PreviewX+PreviewWidth);
 for(int T=0;T<UE_ARRAY_COUNT(Tabs);++T)
 {
  const bool Active=T==SettingsTab;
  auto Tab=CRConceptMainMenu::MakeActionButton([W,T]()
  {
   if(!W.IsValid())return;
   W->SettingsTab=T;
   W->SetMenuPage(EMenuPage::Settings);
  });
  const TWeakPtr<SButton> Handle=Tab;
  auto Focused=[Handle](){const auto B=Handle.Pin();return B.IsValid()&&(B->IsHovered()||B->HasKeyboardFocus());};
  Tab->SetContent(SNew(SOverlay)
   +SOverlay::Slot()[SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
    .BorderBackgroundColor_Lambda([Active,Focused](){
     return Focused()?FLinearColor(.046f,.064f,.113f):Active?FLinearColor(.026f,.036f,.067f):FLinearColor(.010f,.016f,.038f,.74f);
    })]
   +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0,0,0,3)
    [SNew(STextBlock).Text(FText::FromString(Tabs[T])).Font(FCoreStyle::GetDefaultFontStyle("Bold",21))
     .ColorAndOpacity_Lambda([Active,Focused,Gold,Ivory,Muted](){return Active?Gold:Focused()?Ivory:Muted;})]);
  Place(TabX,0,Widths[T],61,Tab);
  if(Active)Plate(TabX,57,Widths[T],5,Gold);
  TabX+=Widths[T]+6.f;
 }
 int Row=0;
 auto Label=[&](const TCHAR* Name)
 {
  const float Y=88+Row++*74;
  Rule(0,Y+72,RowWidth);
  Place(14,Y+20,ControlX-27.f,36,Title(Name,19));
  return Y;
 };
 static const FButtonStyle FieldStyle=FButtonStyle(CRMenuStyle::Flat())
  .SetNormal(FSlateRoundedBoxBrush(FLinearColor(.009f,.015f,.034f),0.f,FLinearColor(.064f,.087f,.142f),1.5f))
  .SetHovered(FSlateRoundedBoxBrush(FLinearColor(.029f,.042f,.08f),0.f,Gold,1.5f))
  .SetPressed(FSlateRoundedBoxBrush(FLinearColor(.05f,.062f,.085f),0.f,Gold,2.f));
 static const FProgressBarStyle Meter=FProgressBarStyle()
  .SetBackgroundImage(FSlateColorBrush(FLinearColor(.072f,.095f,.156f)))
  .SetFillImage(FSlateColorBrush(FLinearColor::White));
 static const FSliderStyle Rail=[]()
 {
  auto V=CRMenuStyle::SliderStyle();
  FSlateColorBrush Thumb(FLinearColor::White);
  Thumb.ImageSize=FVector2D(13,28);
  V.SetNormalThumbImage(Thumb).SetHoveredThumbImage(Thumb);
  return V;
 }();
 auto Slider=[&](const TCHAR* Name,float FCRMenuPreferences::*Field,float Min,float Max,bool Percent=true)
 {
  const float Y=Label(Name);
  auto Value=[W,Field](){return W.IsValid()?W->SettingsDraft.*Field:0.f;};
  constexpr float Width=ControlWidth-91.f;
  // Match the bar to the native thumb centres at both end stops.
  Place(ControlX+6.5f,Y+33,Width-13.f,6,SNew(SProgressBar).Style(&Meter).Visibility(EVisibility::HitTestInvisible)
   .BorderPadding(FVector2D::ZeroVector).FillColorAndOpacity(Gold)
   .Percent_Lambda([Value,Min,Max](){return TOptional<float>((Value()-Min)/(Max-Min));}));
  Place(ControlX,Y+11,Width,50,SNew(SSlider).Style(&Rail).IndentHandle(false)
   .MinValue(Min).MaxValue(Max).StepSize(Percent?.01f:Field==&FCRMenuPreferences::FOV?1.f:.05f)
   .SliderBarColor(FLinearColor::Transparent).SliderHandleColor(Ivory)
   .Value_Lambda(Value).OnValueChanged_Lambda([W,Field](float V){if(W.IsValid())W->SettingsDraft.*Field=V;}));
  Place(ControlX+Width,Y+20,91,36,SNew(STextBlock).Justification(ETextJustify::Right)
   .Font(FCoreStyle::GetDefaultFontStyle("Bold",19)).ColorAndOpacity(Gold)
   .Text_Lambda([Value,Field,Percent](){
    if(Percent)return FText::FromString(FString::Printf(TEXT("%.0f%%"),Value()*100.f));
    if(Field==&FCRMenuPreferences::FOV)return FText::FromString(FString::Printf(TEXT("%.0f°"),Value()));
    return FText::FromString(FString::Printf(TEXT("%.2f×"),Value()).Replace(TEXT("."),TEXT(",")));
   }));
 };
 constexpr float DropdownInset=4.f;
 static const FComboButtonStyle ChoiceStyle=FComboButtonStyle(FAppStyle::Get().GetWidgetStyle<FComboButtonStyle>("ComboButton"))
  .SetButtonStyle(FieldStyle)
  .SetMenuBorderBrush(FSlateRoundedBoxBrush(FLinearColor(.006f,.01f,.026f),0.f,Line,1.f))
  .SetMenuBorderPadding(FMargin(DropdownInset))
  .SetDownArrowPadding(FMargin(8.f,0.f,0.f,0.f))
  .SetDownArrowAlignment(VAlign_Center)
  .SetShadowOffset(FVector2D::ZeroVector);
 auto Combo=[&](const TCHAR* Name,TArray<FString> Names,TFunction<int()> Get,TFunction<void(int)> Set)
 {
  const float Y=Label(Name);
  Place(ControlX,Y+13,ControlWidth,ControlHeight,SNew(SComboButton).ComboButtonStyle(&ChoiceStyle)
   .ContentPadding(FMargin(ControlInset,0.f)).ForegroundColor(Ivory)
   .ButtonContent()[SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",18)).ColorAndOpacity(Ivory)
    .Text_Lambda([Names,Get](){int I=Get();return FText::FromString(Names.IsValidIndex(I)?Names[I]:TEXT("Свои"));})]
   .OnGetMenuContent_Lambda([Names,Get,Set]() -> TSharedRef<SWidget>
   {
    const int32 Selected=Get();
    auto Options=SNew(SVerticalBox);
    for(int32 Index=0;Index<Names.Num();++Index)
     Options->AddSlot().AutoHeight().Padding(0,0,0,2)[SNew(SBox).HeightOverride(40)
      [CRConceptMainMenu::AnimatedAction(*Names[Index],[Set,Index](){FSlateApplication::Get().DismissAllMenus();Set(Index);},18,14.f,Index==Selected)]];
    return SNew(SBox).WidthOverride(ControlWidth-2.f*DropdownInset)[Options];
   }));
 };
 auto Toggle=[&](const TCHAR* Name,bool FCRMenuPreferences::*Field)
 {
  const float Y=Label(Name);
  const auto Enabled=[W,Field](){return W.IsValid()&&W->SettingsDraft.*Field;};
  static const FSlateRoundedBoxBrush Pill(FLinearColor::White,16.f);
  static const FSlateRoundedBoxBrush Dot(FLinearColor::White,12.f);
  const auto Action=CRConceptMainMenu::MakeActionButton([W,Field,Enabled](){if(W.IsValid())W->SettingsDraft.*Field=!Enabled();});
  const TWeakPtr<SButton> Handle=Action;
  Action->SetContent(SNew(SOverlay)
   +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0,0,86,0)
    [SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",18))
     .ColorAndOpacity_Lambda([Enabled,Gold,Muted](){return Enabled()?Gold:Muted;})
     .Text_Lambda([Enabled](){return FText::FromString(Enabled()?TEXT("Вкл."):TEXT("Выкл."));})]
   +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center)
    [SNew(SBox).WidthOverride(68).HeightOverride(33)
     [SNew(SBorder).BorderImage(&Pill).Padding(5,0)
      .BorderBackgroundColor_Lambda([Enabled,Gold,Handle](){
       const auto B=Handle.Pin();const bool Focus=B.IsValid()&&(B->IsHovered()||B->HasKeyboardFocus());
       return Enabled()?(Focus?FLinearColor(1.f,.84f,.26f):Gold):(Focus?FLinearColor(.21f,.31f,.48f):FLinearColor(.09f,.12f,.19f));
      })[SNew(SHorizontalBox)
       +SHorizontalBox::Slot().FillWidth(1)[SNew(SSpacer).Visibility_Lambda([Enabled](){return Enabled()?EVisibility::Visible:EVisibility::Collapsed;})]
       +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [SNew(SBox).WidthOverride(23).HeightOverride(23)[SNew(SBorder).Padding(0).BorderImage(&Dot)
         .BorderBackgroundColor_Lambda([Enabled,Ink,Ivory](){return Enabled()?Ink:Ivory;})]]
       +SHorizontalBox::Slot().FillWidth(1)[SNew(SSpacer).Visibility_Lambda([Enabled](){return Enabled()?EVisibility::Collapsed:EVisibility::Visible;})]
      ]]]);
  Place(ControlX,Y+11,ControlWidth,50,Action);
 };
 auto IntChoice=[&](const TCHAR* Name,int FCRMenuPreferences::*Field,TArray<FString> Names){Combo(Name,Names,[W,Field](){return W.IsValid()?W->SettingsDraft.*Field:0;},[W,Field](int V){if(W.IsValid()){W->SettingsDraft.*Field=V;if(W->SettingsTab==1)W->SettingsDraft.Quality=-1;}});};
 if(SettingsTab==0){
  TArray<FIntPoint> Sizes={FIntPoint(1280,720),FIntPoint(1600,900),FIntPoint(1920,1080),FIntPoint(2560,1440),FIntPoint(3840,2160)};
  if(!Sizes.Contains(SettingsDraft.Resolution))Sizes.Add(SettingsDraft.Resolution);
  TArray<FString> SizeNames;for(const auto& Size:Sizes)SizeNames.Add(FString::Printf(TEXT("%d × %d"),Size.X,Size.Y));
  Combo(TEXT("Разрешение"),SizeNames,[W,Sizes](){return W.IsValid()?Sizes.IndexOfByKey(W->SettingsDraft.Resolution):-1;},[W,Sizes](int V){if(W.IsValid())W->SettingsDraft.Resolution=Sizes[V];});
  IntChoice(TEXT("Режим экрана"),&FCRMenuPreferences::WindowMode,{TEXT("Полный экран"),TEXT("Без рамки"),TEXT("В окне")});Toggle(TEXT("Вертикальная синхронизация"),&FCRMenuPreferences::VSync);
  TArray<int32> Caps={0,30,60,90,120,144,165,240};
  if(SettingsDraft.FPS>0)Caps.AddUnique(SettingsDraft.FPS);
  Caps.Sort();
  TArray<FString> CapNames;
  for(int32 Limit:Caps)CapNames.Add(Limit?FString::Printf(TEXT("%d FPS"),Limit):FString(TEXT("Без ограничения")));
  Combo(TEXT("Ограничение кадров"),CapNames,[W,Caps](){return W.IsValid()?Caps.IndexOfByKey(W->SettingsDraft.FPS):0;},
   [W,Caps](int V){if(W.IsValid()&&Caps.IsValidIndex(V))W->SettingsDraft.FPS=Caps[V];});
  Slider(TEXT("Поле зрения"),&FCRMenuPreferences::FOV,60,95,false);
 }else if(SettingsTab==1){
  const TArray<FString> Q={TEXT("Низкое"),TEXT("Среднее"),TEXT("Высокое"),TEXT("Ультра")};
  Combo(TEXT("Общее качество"),Q,[W](){return W.IsValid()?W->SettingsDraft.Quality:-1;},[W](int V){if(W.IsValid()){auto& D=W->SettingsDraft;D.Quality=D.Textures=D.Shadows=D.Effects=D.Post=D.AA=D.Distance=V;W->SetMenuPage(EMenuPage::Settings);}});
  IntChoice(TEXT("Текстуры"),&FCRMenuPreferences::Textures,Q);IntChoice(TEXT("Тени"),&FCRMenuPreferences::Shadows,Q);IntChoice(TEXT("Эффекты"),&FCRMenuPreferences::Effects,Q);IntChoice(TEXT("Постобработка"),&FCRMenuPreferences::Post,Q);IntChoice(TEXT("Сглаживание"),&FCRMenuPreferences::AA,Q);IntChoice(TEXT("Дальность прорисовки"),&FCRMenuPreferences::Distance,Q);
 }else if(SettingsTab==2){Slider(TEXT("Общая громкость"),&FCRMenuPreferences::MasterVolume,0,1);Slider(TEXT("Музыка меню"),&FCRMenuPreferences::MusicVolume,0,1);Slider(TEXT("Двигатель"),&FCRMenuPreferences::EngineVolume,0,1);Slider(TEXT("Эффекты"),&FCRMenuPreferences::EffectsVolume,0,1);Toggle(TEXT("Звук в фоне"),&FCRMenuPreferences::BackgroundAudio);
 }else if(SettingsTab==3){Slider(TEXT("Чувствительность мыши"),&FCRMenuPreferences::MouseSensitivity,.25f,3.f,false);Toggle(TEXT("Инверсия по вертикали"),&FCRMenuPreferences::InvertY);Slider(TEXT("Тряска камеры"),&FCRMenuPreferences::Shake,0,1);
 }else{
  Slider(TEXT("Масштаб интерфейса"),&FCRMenuPreferences::HUDScale,.7f,1.2f);
  Combo(TEXT("Размер сфер"),{TEXT("Компактный"),TEXT("Средний"),TEXT("Крупный")},[W](){return !W.IsValid()?1:W->SettingsDraft.AbilityScale<.9?0:W->SettingsDraft.AbilityScale<1.1?1:2;},[W](int I){if(W.IsValid())W->SettingsDraft.AbilityScale=I==0?.85f:I==1?1.f:1.2f;});
  IntChoice(TEXT("Тема игрового HUD"),&FCRMenuPreferences::Theme,{TEXT("Ноктюрн"),TEXT("Графит / бирюза"),TEXT("Медь")});Toggle(TEXT("Акцент машины"),&FCRMenuPreferences::VehicleAccent);
  Combo(TEXT("Анимация сфер"),{TEXT("Без анимации"),TEXT("Умеренная"),TEXT("Активная")},[W](){return W.IsValid()?FMath::RoundToInt(W->SettingsDraft.OrbMotion*2):0;},[W](int I){if(W.IsValid())W->SettingsDraft.OrbMotion=I*.5f;});
  Slider(TEXT("Тряска при ударах"),&FCRMenuPreferences::Shake,0,1);
  Combo(TEXT("Размер текста"),{TEXT("Небольшой"),TEXT("Средний"),TEXT("Крупный")},[W](){return !W.IsValid()?1:W->SettingsDraft.TextScale<.95?0:W->SettingsDraft.TextScale<1.1?1:2;},[W](int I){if(W.IsValid())W->SettingsDraft.TextScale=I==0?.9f:I==1?1.f:1.2f;});
 }
 const float PreviewLeft=PreviewX+PreviewInset;
 Plate(PreviewX,88,PreviewWidth,516,FLinearColor(.011f,.016f,.034f,.95f));
 Plate(PreviewX,88,PreviewWidth,4,Gold);
 const TCHAR* Headings[]={TEXT("Экран"),TEXT("Качество графики"),TEXT("Итоговая громкость"),TEXT("Управление в дерби"),TEXT("ПРЕДПРОСМОТР HUD")};
 Place(PreviewLeft,106,PreviewContent,40,Title(Headings[SettingsTab],23));
 if(SettingsTab==4)
 {
 auto Abilities=SNew(SHorizontalBox);
 const ECRPickupKind Kinds[]={ECRPickupKind::Boost,ECRPickupKind::Teleport,ECRPickupKind::Shield};
 for(int32 Index=0;Index<UE_ARRAY_COUNT(Kinds);++Index)
  Abilities->AddSlot().FillWidth(1.f)
   [SNew(SVerticalBox)
    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
     [SNew(SBox).WidthOverride_Lambda([W](){return 70*(W.IsValid()?W->SettingsDraft.AbilityScale:1.f);})
       .HeightOverride_Lambda([W](){return 70*(W.IsValid()?W->SettingsDraft.AbilityScale:1.f);})
       [SNew(SCRAbilityIcon).Kind(Kinds[Index]).Motion_Lambda([W](){return W.IsValid()?W->SettingsDraft.OrbMotion:0.f;})]]
    +SVerticalBox::Slot().AutoHeight().Padding(0,6,0,0).HAlign(HAlign_Center)
     [SNew(STextBlock).Text(FText::FromString(ACRDriver::AbilitySlotKey(Index))).Font(FCoreStyle::GetDefaultFontStyle("Bold",16)).ColorAndOpacity(Ivory)]];
 Place(PreviewLeft,164,PreviewContent,425,SNew(SVerticalBox).Clipping(EWidgetClipping::ClipToBounds)
  +SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(340)[SNew(SOverlay)
   +SOverlay::Slot()[CRConceptMenuArt::Garage()]
   +SOverlay::Slot()[SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
    .BorderBackgroundColor(FLinearColor(.004f,.007f,.019f,.74f)).Visibility(EVisibility::HitTestInvisible)]
   +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(346).RenderTransformPivot(FVector2D(.5,.5)).RenderTransform_Lambda([W](){return FSlateRenderTransform(FScale2D(W.IsValid()?W->SettingsDraft.HUDScale:1.f));})[SNew(SVerticalBox)
    +SVerticalBox::Slot().AutoHeight()[Text(TEXT("ЗДОРОВЬЕ"),18,FLinearColor(.1f,.8f,.82f))]
    +SVerticalBox::Slot().AutoHeight().Padding(0,12,0,28)[SNew(SBox).HeightOverride(7)[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.06f,.75f,.8f))]]
    +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Font_Lambda([W](){return FCoreStyle::GetDefaultFontStyle("Regular",FMath::RoundToInt(18*(W.IsValid()?W->SettingsDraft.TextScale:1.f)));}).ColorAndOpacity(CRMenuStyle::Durability).Text(FText::FromString(TEXT("ПРОЧНОСТЬ")))]
    +SVerticalBox::Slot().AutoHeight().Padding(0,12,0,30)[SNew(SBox).HeightOverride(7)[SNew(SProgressBar).Style(&Meter).BorderPadding(FVector2D::ZeroVector).Percent(.78f)
      .FillColorAndOpacity_Lambda([W](){return W.IsValid()&&W->SettingsDraft.Theme!=0?W->SettingsDraft.Accent():FLinearColor(.62f,.07f,.14f);})]]
    +SVerticalBox::Slot().AutoHeight()[Abilities]
   ]]]]
  +SVerticalBox::Slot().AutoHeight().Padding(0,12,0,0)[Text(TEXT("Масштаб и размер сфер меняются в предпросмотре сразу."),17,Muted)]
 );
 }
 else if(SettingsTab==3)
 {
  static const TCHAR* Shortcuts[][2]={
   {TEXT("W / S"),TEXT("Газ / тормоз")},{TEXT("A / D"),TEXT("Поворот")},
   {TEXT("Пробел"),TEXT("Ручник")},{TEXT("C"),TEXT("Центр камеры")},
   {TEXT("V / RS / R3"),TEXT("Взгляд назад")},
   {TEXT("E"),TEXT("Сесть / выйти")},{TEXT("T"),TEXT("На колёса")},
   {TEXT("ЛКМ / ПКМ / Q"),TEXT("Способности")},{TEXT("Tab"),TEXT("Участники")}};
  for(int32 I=0;I<UE_ARRAY_COUNT(Shortcuts);++I)
  {
   const float Y=157+I*49;
   Place(PreviewLeft,Y+4,252,36,Text(Shortcuts[I][1],19,Ivory));
   Place(PreviewLeft+274,Y,PreviewContent-274,38,SNew(SBorder).Padding(9,0)
    .HAlign(HAlign_Center).VAlign(VAlign_Center).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
    .BorderBackgroundColor(Ink)
    [SNew(STextBlock).Text(FText::FromString(Shortcuts[I][0])).Font(FCoreStyle::GetDefaultFontStyle("Bold",17)).ColorAndOpacity(Gold)]);
   if(I+1<UE_ARRAY_COUNT(Shortcuts))Rule(PreviewLeft,Y+43,PreviewContent);
  }
  Place(14,326,380,42,Title(TEXT("Гонки  /  Клавиши"),22));
  for(int I=0;I<2;++I){
    auto Scheme=CRConceptMainMenu::MakeActionButton([W,I](){
       if(!W.IsValid())return;
       auto& D=W->SettingsDraft;
       D.RaceKeys[0]=I?EKeys::Q:EKeys::One;D.RaceKeys[1]=I?EKeys::W:EKeys::Two;
       D.RaceKeys[2]=EKeys::E;D.RaceKeys[3]=EKeys::V;
    });
    Scheme->SetContent(SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
       .BorderBackgroundColor_Lambda([W,I,Ink](){return W.IsValid()&&W->SettingsDraft.RaceUses(EKeys::W)==bool(I)?FLinearColor(.14,.18,.23):Ink;})
       .HAlign(HAlign_Center).VAlign(VAlign_Center)[Text(I?TEXT("Стрелки + Q W E"):TEXT("WASD + 1 2 E"),17,Gold)]);
    Place(403+I*204,321,197,47,Scheme);
  }
  const TCHAR* Skills[]={TEXT("Первая сфера"),TEXT("Вторая сфера"),TEXT("Крюк"),TEXT("Взгляд назад")};
  static const FTextBlockStyle KeysStyle=FTextBlockStyle(FCoreStyle::Get().GetWidgetStyle<FTextBlockStyle>("NormalText"))
    .SetFont(FCoreStyle::GetDefaultFontStyle("Bold",19)).SetColorAndOpacity(Gold);
  for(int I=0;I<4;++I){
    const float X=14+(I%2)*404,Y=385+(I/2)*61;
    Place(X,Y+9,224,40,Text(Skills[I],19,Ivory));
    Place(X+225,Y,150,46,SNew(SInputKeySelector).ButtonStyle(&FieldStyle).TextStyle(&KeysStyle)
        .AllowModifierKeys(false).AllowGamepadKeys(false).EscapeCancelsSelection(true)
        .KeySelectionText(FText::FromString(TEXT("Нажми…")))
        .SelectedKey_Lambda([W,I](){return FInputChord(W.IsValid()?W->SettingsDraft.RaceKeys[I]:EKeys::Invalid);})
        .OnKeySelected_Lambda([W,I](const FInputChord& K){
            if(!W.IsValid())return;
            if(!W->SettingsDraft.SetRaceKey(I,K.Key))W->Message=TEXT("Клавиша занята. Выбери другую.");
            else W->Message=TEXT("");
        }));
  }
  Place(14,510,795,39,Text(TEXT("Стрелки всегда управляют машиной. J / L — обзор по сторонам."),17,Ivory));
  Place(14,551,802,47,Text(TEXT("Нажми на клавишу и задай новую. Занятые кнопки меняются местами."),16,Muted));
 }
 else if(SettingsTab==2)
 {
  // Preview effective multipliers without changing the saved mixer on Cancel.
  auto Channel=[&](float Y,const TCHAR* Caption,float FCRMenuPreferences::*Field)
  {
   auto Level=[W,Field](){
    if(!W.IsValid())return 0.f;
    const auto& Draft=W->SettingsDraft;
    return FMath::Clamp(Draft.MasterVolume*(Draft.*Field),0.f,1.f);
   };
   Place(PreviewLeft,Y,PreviewContent-91,36,Title(Caption,19));
   Place(PreviewLeft+PreviewContent-91,Y,91,36,SNew(STextBlock).Justification(ETextJustify::Right)
    .Font(FCoreStyle::GetDefaultFontStyle("Bold",19)).ColorAndOpacity(Gold)
    .Text_Lambda([Level](){return FText::FromString(FString::Printf(TEXT("%.0f%%"),100.f*Level()));}));
   Place(PreviewLeft,Y+43,PreviewContent,8,SNew(SProgressBar).Style(&Meter).BorderPadding(FVector2D::ZeroVector)
    .FillColorAndOpacity(Gold).Percent_Lambda([Level](){return TOptional<float>(Level());}));
  };
  Channel(180,TEXT("Музыка меню"),&FCRMenuPreferences::MusicVolume);
  Channel(268,TEXT("Двигатель"),&FCRMenuPreferences::EngineVolume);
  Channel(356,TEXT("Эффекты"),&FCRMenuPreferences::EffectsVolume);
  Rule(PreviewLeft,447,PreviewContent);
  Place(PreviewLeft,472,PreviewContent,118,Text(TEXT("Здесь общая громкость уже учтена. Чтобы сохранить новые уровни, нажмите «Применить»."),18,Muted));
 }
 else
 {
  Place(PreviewLeft,164,PreviewContent,PreviewContent*9.f/16.f,CRConceptMenuArt::Garage());
  Plate(PreviewLeft+12,368,286,45,Ink);
  Place(PreviewLeft+24,375,266,38,SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",18)).ColorAndOpacity(Ivory)
   .Text_Lambda([W](){
    if(!W.IsValid())return FText::GetEmpty();
    const auto& D=W->SettingsDraft;
    return FText::FromString(FString::Printf(TEXT("%d × %d   /   %.0f°"),D.Resolution.X,D.Resolution.Y,D.FOV));
   }));
  Place(PreviewLeft,449,PreviewContent,39,SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",20)).ColorAndOpacity(Gold)
   .Text_Lambda([W](){
    if(!W.IsValid())return FText::GetEmpty();
    const auto& D=W->SettingsDraft;
    if(W->SettingsTab==0)return FText::FromString(D.FPS?FString::Printf(TEXT("До %d FPS"),D.FPS):FString(TEXT("Без ограничения FPS")));
    static const TCHAR* Presets[]={TEXT("Низкое"),TEXT("Среднее"),TEXT("Высокое"),TEXT("Ультра")};
    return FText::FromString(D.Quality>=0&&D.Quality<4?Presets[D.Quality]:TEXT("Свои настройки"));
   }));
  Place(PreviewLeft,502,PreviewContent,92,Text(SettingsTab==0?
   TEXT("Новый режим экрана нужно подтвердить в течение 15 секунд."):
   TEXT("Если игра замедляется, попробуйте снизить качество теней и эффектов."),18,Muted));
 }
 Rule(0,614,PreviewX+PreviewWidth);
 if(bConfirmDisplay)
 {
  Place(0,625,RowWidth,52,CRConceptMainMenu::AnimatedAction(TEXT("Сохранить режим экрана"),[W](){if(W.IsValid()){W->bConfirmDisplay=false;auto* S=UGameUserSettings::GetGameUserSettings();S->ConfirmVideoMode();S->SaveSettings();W->SetMenuPage(EMenuPage::Settings);}},22,20.f,true));
  Place(PreviewX,625,PreviewWidth,52,CRConceptMainMenu::AnimatedAction(TEXT("Вернуть прежний режим"),[W](){if(W.IsValid())W->RevertDisplaySettings();},22,20.f));
 }
 return C;
}