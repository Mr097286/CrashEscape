#include "CRGame.h"
#include "CRMenuArena.h"
#include "Foundry/CRFoundryBalance.h"
#include "Foundry/CRFoundryProgress.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "CRCharacters.h"
#include "CRDriveProfiles.h"
#include "CRVehicleStyles.h"
#include "CRMovingFleetData.h"
#include "CRAbilityIcon.h"
#include "CRMenuStyle.h"
#include "CRConceptMenuArt.h"
#include "CRCharacterMenuStyle.h"
#include "CRGarageStyle.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Types/ISlateMetaData.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
using namespace CRMenuStyle;

namespace
{
constexpr double CharacterRevealSeconds=.17;

int32 SavedDerbyChoice()
{
 int32 Previous=int32(ECRVehicleKind::Muscle);
 if(GConfig)GConfig->GetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),Previous,GGameUserSettingsIni);
 if(Previous==int32(ECRVehicleKind::Tricycle))Previous=int32(ECRVehicleKind::Hornet);
 return CRMovingFleet::IsSelectable(Previous)?Previous:int32(ECRVehicleKind::Muscle);
}

// The menu owns the scroll targets. No stale card pointers survive a page change.
struct FCRVehicleStripMeta final : ISlateMetaData
{
 SLATE_METADATA_TYPE(FCRVehicleStripMeta,ISlateMetaData)
 TWeakPtr<SScrollBox> Scroll;
 TMap<int32,TWeakPtr<SWidget>> Cards;

 void Reveal(int32 Kind,bool bOpening=false) const
 {
  const auto Box=Scroll.Pin();
  const auto* Target=Cards.Find(Kind);
  if(!Box||!Target)return;
  // Do not move a visible row under the pointer. The carousel centres its active card.
  const bool bCentre=bOpening||Box->GetOrientation()==Orient_Horizontal;
  Box->ScrollDescendantIntoView(Target->Pin(),!bOpening,
   bCentre?EDescendantScrollDestination::Center:EDescendantScrollDestination::IntoView,2.f);
 }
};

struct FGarageComparison
{
 TArray<TSharedPtr<int32>> Options;
 TSharedPtr<int32> Draft;
 TOptional<int32> Applied;
};

float GarageRating(ECRVehicleKind Kind,int32 Stat,bool bCircuit)
{
 const auto& Profile=CRDriveProfiles::Get(Kind);
 if(bCircuit)
 {
  const auto Tune=CRFoundryBalance::Tune(int32(Kind));
  const float CircuitRatings[]={Tune.Top/165.f,CRDriveProfiles::Rating(Profile.Launch*Tune.Pull,950.f,1700.f)/10.f,
   CRDriveProfiles::Rating(Profile.Agility*CRDriveProfiles::Handling(Kind).Lateral*Tune.Tyre*.65f+Profile.SteeringResponse/(30.f*Tune.Rack)*.35f,.65f,1.22f)/10.f,Profile.Durability/300.f};
  return CircuitRatings[Stat];
 }
 const float Ratings[]={Profile.MaxKmh/165.f,CRDriveProfiles::AccelerationRating(Kind)/10.f,
  CRDriveProfiles::HandlingRating(Kind)/10.f,Profile.Durability/300.f};
 return Ratings[Stat];
}

const TCHAR* GarageTrait(ECRVehicleKind Kind)
{
 switch(Kind)
 {
  case ECRVehicleKind::Armored: return TEXT("Тяжёлая машина для таранов.");
  case ECRVehicleKind::Klin: return TEXT("Лёгкое шасси и резкие повороты.");
  case ECRVehicleKind::Muscle: return TEXT("Быстро разгоняется, держит удар.");
  case ECRVehicleKind::Rocket: return TEXT("Мощная защита, спокойный разгон.");
  case ECRVehicleKind::Barracuda: return TEXT("Высокая скорость на прямой.");
  case ECRVehicleKind::Vector: return TEXT("Резвый старт и точное руление.");
  case ECRVehicleKind::Hornet: return TEXT("Быстро меняет траекторию.");
  case ECRVehicleKind::Ricochet: return TEXT("Манёвренное раллийное купе.");
  case ECRVehicleKind::Klyk: return TEXT("Разгон и прочность для контакта.");
  case ECRVehicleKind::Bizon: return TEXT("Тяжёлый кузов и высокий запас прочности.");
  case ECRVehicleKind::Kometa: return TEXT("Одна из самых быстрых машин.");
  case ECRVehicleKind::Virazh: return TEXT("Скоростное купе для резких поворотов.");
  case ECRVehicleKind::Forsazh: return TEXT("Сильный разгон на выходе из поворота.");
  case ECRVehicleKind::Tesak: return TEXT("Подвижный пикап с крепким кузовом.");
  case ECRVehicleKind::Poloz: return TEXT("Устойчивый пикап с плавным рулением.");
  case ECRVehicleKind::Baklan: return TEXT("Тяжёлый пикап для плотной борьбы.");
  case ECRVehicleKind::MirageCar: return TEXT("Спортивное купе с быстрым разгоном и точным рулением.");
  default: return TEXT("Сбалансированная машина.");
 }
}
}
void ACRController::SetMenuPage(EMenuPage Page)
{
 if(!bMenuMap)
 {
  if(Page==EMenuPage::Settings)OpenMatchSettings();
  return;
 }
 if(CRMenuArena::IsCircuit(PendingPlayMode)&&Page!=EMenuPage::Vehicle&&Page!=EMenuPage::VehicleStyle&&Page!=EMenuPage::Character&&Page!=EMenuPage::Preparation)
 {
  PendingPlayMode=0;
  SelectedVehicle=SavedDerbyChoice();
 }
 // Previewing a finish never commits a choice.
 if(Page!=EMenuPage::VehicleStyle){PreviewVehicleStyle=0;if(CharacterPreview)CharacterPreview->SetVehicleStyle(0);}
 if(Page==EMenuPage::Vehicle&&MenuPage!=EMenuPage::Vehicle){for(int I=0;I<UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);++I)if(int(CRMovingFleet::ActiveModels[I].Kind)==SelectedVehicle)VehicleGalleryStart=FMath::Clamp(I-2,0,FMath::Max(0,int(UE_ARRAY_COUNT(CRMovingFleet::ActiveModels))-4));}
 if(Page==EMenuPage::Settings&&MenuPage!=EMenuPage::Settings){SettingsDraft=CRPresentation::Current();SettingsDraft.ReadDisplay();}
 if(Page==EMenuPage::Character&&MenuPage!=EMenuPage::Character)
 {
  DraftCharacterSelection=INDEX_NONE;
  FadingCharacterSelection=INDEX_NONE;
  CharacterRevealStartedAt=0.0;
  bAnimateCharacterSelection=false;
 }
 if(MenuPage==EMenuPage::Settings&&Page!=EMenuPage::Settings&&bConfirmDisplay)RevertDisplaySettings();
 if(Menu.IsValid()&&GetWorld()->GetGameViewport())GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Menu.ToSharedRef());
 Menu.Reset();MenuPage=Page;Message.Empty();ShowMenu();
}
void ACRController::BeginCharacterSelection(int32 PlayMode)
{
 if(PlayMode==CRMenuArena::QuickTrio&&!CRMenuArena::TrioSelected(*this))return;
 if(PlayMode==CRMenuArena::Foundry)
 {
  PendingPlayMode=PlayMode;
  SelectedVehicle=CRFoundryProgress::Selection();
 }
 else PendingPlayMode=PlayMode==CRMenuArena::QuickTrio?PlayMode:FMath::Clamp(PlayMode,0,2);
 SetMenuPage(EMenuPage::Vehicle);
}
void ACRController::ChooseVehicle(int32 Kind)
{
 if(!bMenuMap||!CRMovingFleet::IsSelectable(Kind))return;
 const bool bCircuit=CRMenuArena::IsCircuit(PendingPlayMode);
 SelectedVehicle=Kind;
 if(!bCircuit)GConfig->SetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),Kind,GGameUserSettingsIni);
 if(MenuPage==EMenuPage::VehicleStyle){SetMenuPage(EMenuPage::Vehicle);return;}
 if(CharacterPreview&&MenuPage==EMenuPage::Vehicle)
 {
  if(Menu.IsValid())if(auto View=Menu->GetMetaData<FCRVehicleStripMeta>())View->Reveal(Kind);
  CharacterPreview->ShowVehicle(uint8(Kind));
  if(bCircuit)CharacterPreview->SetVehicleStyle(CRFoundryProgress::Style(Kind));
 }
}
void ACRController::ConfirmVehicle()
{
 if(MenuPage!=EMenuPage::Vehicle||!CharacterPreview||!CharacterPreview->VehicleReady())return;
 if(CRMenuArena::IsCircuit(PendingPlayMode))
 {
  if(!CRFoundryProgress::Unlocked(SelectedVehicle))
  {
   if(CRFoundryProgress::Purchase(SelectedVehicle))SetMenuPage(EMenuPage::Vehicle);
   return;
  }
  CRFoundryProgress::SaveSelection(SelectedVehicle);
 }
 else GConfig->Flush(false,GGameUserSettingsIni);
 SetMenuPage(CRMenuArena::IsStandaloneGarage(PendingPlayMode)?EMenuPage::Main:MatchSetupPage());
}
void ACRController::ConfirmCharacter()
{
 if(!bMenuMap||MenuPage!=EMenuPage::Character||!CRCharacterMenuStyle::IsRosterSelection(DraftCharacterSelection))return;
 if(ActorHasTag(TEXT("CR_Loading")))return;
 if(PendingPlayMode==CRMenuArena::Foundry&&!CRFoundryProgress::Unlocked(SelectedVehicle))return;
 SelectedCharacter=DraftCharacterSelection;
 CRCharacters::SaveSelection(SelectedCharacter);
 if(PendingPlayMode==CRMenuArena::PilotGallery)
 {
  PendingPlayMode=0;
  SetMenuPage(EMenuPage::Main);
  return;
 }
 SetMenuPage(MatchSetupPage());
}
ACRController::EMenuPage ACRController::MatchSetupPage() const
{
 return PendingPlayMode==1?EMenuPage::CreateRoom:PendingPlayMode==2?EMenuPage::Connect:EMenuPage::Preparation;
}
void ACRController::LaunchPreparedMatch()
{
 if(!bMenuMap||MenuPage!=MatchSetupPage()||ActorHasTag(TEXT("CR_Loading"))||
    !CRMovingFleet::IsSelectable(SelectedVehicle)||PendingPlayMode==CRMenuArena::PilotGallery||
    CRMenuArena::IsStandaloneGarage(PendingPlayMode))return;
 if(PendingPlayMode==CRMenuArena::QuickTrio&&!CRMenuArena::TrioSelected(*this))return;
 if(PendingPlayMode==CRMenuArena::Foundry)
 {
  if(!CRFoundryProgress::Unlocked(SelectedVehicle))return;
  Tags.AddUnique(TEXT("CR_Loading"));
  HideMenu();
  Menu=SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
   .BorderBackgroundColor(CRGarageStyle::PanelBottom).HAlign(HAlign_Center).VAlign(VAlign_Center)
   [SNew(STextBlock).Text(FText::FromString(bPolarRace?TEXT("ПОЛЯРНЫЙ ПОРТ\n\nПодготовка заезда…"):bRiverRace?TEXT("РЕЧНОЙ РАЗЛОМ\n\nПодготовка заезда…"):TEXT("ЛИТЕЙНЫЙ ПЕРЕВАЛ\n\nПодготовка заезда…")))
    .Justification(ETextJustify::Center).Font(CRConceptMainMenu::DisplayFont(32)).ColorAndOpacity(CRConceptMainMenu::Gold)];
  if(auto* View=GetWorld()->GetGameViewport())View->AddViewportWidgetContent(Menu.ToSharedRef(),100);
  const FString Options=FString::Printf(TEXT("Match=1?Bots=14?Vehicle=%d?River=%d?Polar=%d?game=/Script/CrashEscape.CRFoundryGameMode"),SelectedVehicle,int32(bRiverRace),int32(bPolarRace));
  FTimerHandle Handle;
  GetWorldTimerManager().SetTimer(Handle,FTimerDelegate::CreateWeakLambda(this,[this,Options]()
  {
   Tags.Remove(TEXT("CR_Loading"));
   HideMenu();
   UGameplayStatics::OpenLevel(this,TEXT("/Game/Maps/FoundryPass"),true,Options);
  }),.12f,false);
  return;
 }
 if(PendingPlayMode==2)JoinRoom();
 else StartGame(PendingPlayMode==1||PendingPlayMode==CRMenuArena::QuickTrio);
}
TSharedRef<SWidget> ACRController::BuildCharacterPanel()
{
 using namespace CRCharacterMenuStyle;
 const TWeakObjectPtr<ACRController> W(this);
 auto Board=SNew(SConstraintCanvas).Visibility(EVisibility::SelfHitTestInvisible);
 const TWeakPtr<SConstraintCanvas> WeakBoard(Board);
 const auto SelectedHighlight=MakeShared<TWeakPtr<SRosterHover>>();
 Board->AddSlot().Anchors(FAnchors(0.f,0.f,1.f,1.f)).Offset(FMargin(0))
  [SNew(SRosterLighting).Visibility(EVisibility::HitTestInvisible)];

 constexpr int32 Columns=5;
 constexpr float CardWidth=178.f;
 constexpr float CardHeight=CardWidth*159.f/222.f;
 constexpr float ColumnStep=209.f;
 constexpr float RowStep=173.f;
 for(int32 SlotIndex=0;SlotIndex<CRCharacters::RosterCount;++SlotIndex)
  {
   const int32 Row=SlotIndex/Columns;
   const int32 Column=SlotIndex%Columns;
   const float X=121.f-9.f*Row+ColumnStep*Column;
   const float Y=25.f+RowStep*Row;
   auto Slot=Board->AddSlot();
   Slot.Offset(FMargin(X,Y,CardWidth,CardHeight)).Alignment(FVector2D::ZeroVector);

   // Mirage leads the grid; the other drivers keep their roster order.
   const int32 ModelIndex=SlotIndex<CRCharacters::ModelCount?SlotIndex-1:SlotIndex;
   const int32 Selection=SlotIndex==0?CRCharacters::MirageSelection:CRCharacters::ModelSelection(ModelIndex);
   const FText Name=FText::FromString(CRCharacters::ModelName(Selection));
   const auto IsSelected=[W,Selection](){return W.IsValid()&&W->DraftCharacterSelection==Selection;};
   const bool bMirage=Selection==CRCharacters::MirageSelection;
   const auto Portrait=bMirage
    ? StaticCastSharedRef<SWidget>(SNew(SMiragePortrait).Tag(TEXT("CharacterPortraitFace"))
        .Visibility(EVisibility::HitTestInvisible).Rounded(true).Selected_Lambda(IsSelected))
    : StaticCastSharedRef<SWidget>(SNew(SRosterPortrait).Tag(TEXT("CharacterRosterPortrait"))
        .Visibility(EVisibility::HitTestInvisible).Selection(Selection).Selected_Lambda(IsSelected));
   const auto Hover=SNew(SRosterHover).Tag(TEXT("CharacterRosterHover"))
    .Visibility(EVisibility::HitTestInvisible).Selection(Selection).Selected_Lambda(IsSelected);
   const FName SlotTag=bMirage?FName(TEXT("CharacterMirageSlot")):FName(*FString::Printf(TEXT("CharacterRosterSlot%d"),Selection));
   auto Card=SNew(SButton).Tag(SlotTag).ButtonStyle(&CRGarageStyle::BareButton())
    .ContentPadding(0).HAlign(HAlign_Fill).VAlign(VAlign_Fill)
    .OnHovered_Lambda([Hover](){Hover->SetHovered(true);})
    .OnUnhovered_Lambda([Hover](){Hover->SetHovered(false);})
    .OnClicked_Lambda([W,WeakBoard,Selection,Hover,SelectedHighlight]()
    {
     if(W.IsValid()&&W->DraftCharacterSelection!=Selection)
     {
      const double Now=FPlatformTime::Seconds();
      const bool bRapidChange=W->DraftCharacterSelection!=INDEX_NONE&&
          Now-W->CharacterRevealStartedAt<CharacterRevealSeconds;
      W->FadingCharacterSelection=bRapidChange?INDEX_NONE:W->DraftCharacterSelection;
      W->bAnimateCharacterSelection=!bRapidChange;
      W->CharacterRevealStartedAt=Now;
      W->DraftCharacterSelection=Selection;
      if(const auto Previous=SelectedHighlight->Pin())Previous->RefreshSelection();
      *SelectedHighlight=Hover;
      Hover->RefreshSelection();
      if(const auto Roster=WeakBoard.Pin())Roster->Invalidate(EInvalidateWidgetReason::Paint);
     }
     return FReply::Handled();
    })[SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
     +SOverlay::Slot()[Portrait]+SOverlay::Slot()[Hover]];
#if WITH_ACCESSIBILITY
   Card->SetAccessibleBehavior(EAccessibleBehavior::Custom,Name);
#endif
   Slot[Card];
   Board->AddSlot().Offset(FMargin(X,Y+CardHeight+3,CardWidth,29)).Alignment(FVector2D::ZeroVector)
    [SNew(SScaleBox).Visibility(EVisibility::HitTestInvisible).HAlign(HAlign_Center)
     .Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
     [SNew(STextBlock).Text(Name).Font(FCoreStyle::GetDefaultFontStyle("Bold",16))
      .ShadowOffset(FVector2D(0,2)).ShadowColorAndOpacity(FLinearColor::Black)
      .ColorAndOpacity_Lambda([IsSelected](){return FSlateColor(IsSelected()?CRGarageStyle::GoldEdge:CRConceptMainMenu::Cream);})]];
  }
 return Board;
}
TSharedRef<SWidget> ACRController::BuildGarageMenu()
{
 if(!CRMovingFleet::IsSelectable(SelectedVehicle))SelectedVehicle=int(ECRVehicleKind::Muscle);
 const bool bCircuit=CRMenuArena::IsCircuit(PendingPlayMode);
 const bool StylePage=MenuPage==EMenuPage::VehicleStyle;
 const bool CarPage=MenuPage==EMenuPage::Vehicle||StylePage,HumanPage=MenuPage==EMenuPage::Character;
 if(!CharacterPreview)
 {
  // Give Slate one frame to present before starting background garage I/O.
  if(CarPage)
  {
   CharacterPreview=GetWorld()->SpawnActor<ACRCharacterPreview>(FVector(0,0,-10000),FRotator::ZeroRotator);
   if(CharacterPreview)CharacterPreview->WarmPreviewAssets();
  }

 }
 if(CharacterPreview)
 {
  if(CarPage)
  {
   CharacterPreview->RequestVehicleThumbnails();
   CharacterPreview->ShowVehicle(uint8(SelectedVehicle));
   if(StylePage)CharacterPreview->PrepareVehicleStyles();
   else CharacterPreview->SetVehicleStyle(bCircuit?CRFoundryProgress::Style(SelectedVehicle):0);
  }
  else CharacterPreview->HideModels();
 }
 const TWeakObjectPtr<ACRController> W(this);auto C=SNew(SConstraintCanvas).Clipping(EWidgetClipping::ClipToBounds);
 auto Place=[&](float X,float Y,float Width,float Height,TSharedRef<SWidget> V){C->AddSlot().Offset(FMargin(X,Y,Width,Height)).Alignment(FVector2D::ZeroVector)[V];};
 auto Plate=[&](float X,float Y,float Width,float Height,FLinearColor Color){Place(X,Y,Width,Height,SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Color).Visibility(EVisibility::HitTestInvisible));};
 if(CarPage||HumanPage)Place(0,0,1920,1080,CRConceptMenuArt::Garage());
 else Place(0,0,1920,1080,CRConceptMenuArt::Main());
 if(!CarPage&&!HumanPage)Plate(0,0,1920,1080,FLinearColor(.012f,.007f,.012f,.73f));
 TSharedPtr<FCRVehicleStripMeta> VehicleStrip;
 const bool bStandalone=CRMenuArena::IsStandaloneGarage(PendingPlayMode);
 constexpr float CarX=656.f,CarY=101.f;
 if(CarPage||HumanPage)
  Place(0,0,1920,1080,SNew(CRGarageStyle::SInspectionLight)
   .View(HumanPage?CRGarageStyle::EInspectionView::Pilots:CRGarageStyle::EInspectionView::Table)
   .Visibility(EVisibility::HitTestInvisible));
 if(CarPage)
 {
  // Project contacts through the same camera/image placement as the car below.
  // A fixed ellipse made taller and shorter vehicles appear suspended above it.
  for(int32 Wheel=-1;Wheel<6;++Wheel)
   C->AddSlot().Offset_Lambda([W,Wheel]()
   {
    const FVector4 S=W.IsValid()&&W->CharacterPreview?W->CharacterPreview->VehicleFloorShadow(Wheel):FVector4(0,0,0,0);
    const FVector2D Size(S.Z*2130,S.W*1198),Center(CarX-427+S.X*2130,CarY-273+S.Y*1198);
    return FMargin(Center.X-Size.X*.5,Center.Y-Size.Y*.5,Size.X,Size.Y);
   }).Alignment(FVector2D::ZeroVector)
   [SNew(CRGarageStyle::SContactShadow).Visibility(EVisibility::HitTestInvisible)];
 }
 if(CarPage)
 {
  // Present the car on the garage floor at a fixed, shared camera angle.
  // The paint row uses the free space above the same fixed crop.
  Place(CarX,CarY,1264,648,SNew(SBox).Tag(TEXT("GarageVehicleClip")).Clipping(EWidgetClipping::ClipToBounds)
   .Visibility(EVisibility::HitTestInvisible)
   [SNew(SConstraintCanvas).Visibility(EVisibility::HitTestInvisible)
    +SConstraintCanvas::Slot().Offset(FMargin(-427,-273,2130,1198)).Alignment(FVector2D::ZeroVector)
    [SNew(SImage).Tag(TEXT("GarageVehicleImage")).Image(CharacterPreview?CharacterPreview->GetBrush():nullptr)
     .ColorAndOpacity_Lambda([W,bCircuit](){return FSlateColor(bCircuit&&W.IsValid()&&!CRFoundryProgress::Unlocked(W->SelectedVehicle)?FLinearColor::Black:FLinearColor::White);})
     .Visibility_Lambda([W](){return W.IsValid()&&W->CharacterPreview&&W->CharacterPreview->VehicleReady()?EVisibility::HitTestInvisible:EVisibility::Hidden;})]]);
 }
 if(CarPage)
 {
  Place(CarX+490,CarY+305,360,36,SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",18))
   .ColorAndOpacity(CRConceptMainMenu::Cream).Text(FText::FromString(TEXT("Загрузка модели…")))
   .Visibility_Lambda([W](){return W.IsValid()&&W->CharacterPreview&&W->CharacterPreview->VehicleReady()
    ?EVisibility::Hidden:EVisibility::HitTestInvisible;}));
 }
 if(CarPage)
 {
  using namespace CRGarageStyle;
  const auto NameOf=[](int32 Kind){return CRDriveProfiles::Name(ECRVehicleKind(Kind));};
  const auto Speed=[bCircuit](int32 Kind){return FMath::RoundToInt(bCircuit?CRFoundryBalance::Kmh(Kind):CRDriveProfiles::Get(ECRVehicleKind(Kind)).MaxKmh);};
  const auto HealthOf=[](int32 Kind){return FMath::RoundToInt(CRDriveProfiles::Get(ECRVehicleKind(Kind)).Durability);};
  const auto Locked=[W,bCircuit](){return bCircuit&&W.IsValid()&&!CRFoundryProgress::Unlocked(W->SelectedVehicle);};
  const auto SelectedText=[W,Locked,NameOf](){
   return FText::FromString(W.IsValid()&&!Locked()?NameOf(W->SelectedVehicle):TEXT("Машина закрыта"));};
  const int32 Total=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);
  TArray<int32> GalleryOrder;
  const auto Compare=MakeShared<FGarageComparison>();
  const int32 DefaultCompare=SelectedVehicle==int32(ECRVehicleKind::Klin)?int32(ECRVehicleKind::Muscle):int32(ECRVehicleKind::Klin);
  for(int32 I=0;I<Total;++I)
  {
   GalleryOrder.Add(I);
   const int32 Kind=int32(CRMovingFleet::ActiveModels[I].Kind);
   if(bCircuit&&!CRFoundryProgress::Unlocked(Kind))continue;
   Compare->Options.Add(MakeShared<int32>(Kind));
   if(Kind==DefaultCompare){Compare->Draft=Compare->Options.Last();Compare->Applied=Kind;}
  }
  if(bCircuit)GalleryOrder.StableSort([](int32 A,int32 B)
  {
   const auto Weight=[](int32 I)
   {
    const int32 K=int32(CRMovingFleet::ActiveModels[I].Kind);
    return CRFoundryProgress::Unlocked(K)?0:CRFoundryProgress::Price(K);
   };
   return Weight(A)<Weight(B);
  });

  // Vehicle selection shares one table in the garage and in match preparation.
  auto Gallery=SNew(SScrollBox).Orientation(Orient_Vertical)
    .AnimateWheelScrolling(true).ConsumeMouseWheel(EConsumeMouseWheel::Always)
    .WheelScrollMultiplier(2.f).AllowOverscroll(EAllowOverscroll::No)
    .ScrollBarThickness(FVector2D(6,6)).ScrollBarVisibility(EVisibility::Visible)
    .ScrollBarPadding(FMargin(4,2));
  VehicleStrip=MakeShared<FCRVehicleStripMeta>();
  VehicleStrip->Scroll=Gallery;
  int32 Ordinal=0;
  for(int32 Index:GalleryOrder)
  {
   ++Ordinal;
   const auto& Vehicle=CRMovingFleet::ActiveModels[Index];
   const int32 Kind=int32(Vehicle.Kind);
   const bool bLocked=bCircuit&&!CRFoundryProgress::Unlocked(Kind);
   const FString CardTitle=bLocked?FString::Printf(TEXT("Закрыто   ·   %d очк."),CRFoundryProgress::Price(Kind)):FString(NameOf(Kind));
   const FSlateBrush* PreviewBrush=CharacterPreview?CharacterPreview->GetVehicleBrush(Index):nullptr;
   auto CardButton=SNew(SButton).ButtonStyle(&BareButton()).ContentPadding(0).HAlign(HAlign_Fill).VAlign(VAlign_Fill)
    .ToolTipText(FText::FromString(CardTitle))
    .OnClicked_Lambda([W,Kind](){if(W.IsValid())W->ChooseVehicle(Kind);return FReply::Handled();})
    [SNew(STextBlock).Text(FText::FromString(CardTitle)).Visibility(EVisibility::Hidden)];
#if WITH_ACCESSIBILITY
   CardButton->SetAccessibleBehavior(EAccessibleBehavior::Custom,FText::FromString(CardTitle));
#endif
   const TWeakPtr<SButton> WeakButton(CardButton);
   const auto Selected=[W,Kind](){return W.IsValid()&&W->SelectedVehicle==Kind;};
   auto Surface=SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
    +SOverlay::Slot()[SNew(SCardSurface).Band(0.f)
     .Selected_Lambda(Selected)
     .Hovered_Lambda([WeakButton](){const auto B=WeakButton.Pin();return B.IsValid()&&(B->IsHovered()||B->HasKeyboardFocus());})
     .Visibility(EVisibility::HitTestInvisible)];
   const auto Ready=[W,Index](){return W.IsValid()&&W->CharacterPreview&&W->CharacterPreview->VehicleThumbnailReady(Index);};
   const auto Thumbnail=SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
    +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
     [SNew(STextBlock).Text(FText::FromString(TEXT("•  •  •"))).Font(FCoreStyle::GetDefaultFontStyle("Bold",12))
      .ColorAndOpacity_Lambda([Selected](){return FSlateColor(Selected()?HighlightInk:SmokeText);})
      .Visibility_Lambda([Ready](){return Ready()?EVisibility::Collapsed:EVisibility::HitTestInvisible;})]
    +SOverlay::Slot()[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
     .Visibility_Lambda([Ready](){return Ready()?EVisibility::HitTestInvisible:EVisibility::Hidden;})
     [SNew(SImage).Image(PreviewBrush).ColorAndOpacity(bLocked?FLinearColor::Black:FLinearColor::White)]];
   {
    auto Row=SNew(SConstraintCanvas).Visibility(EVisibility::HitTestInvisible);
    const auto Cell=[&](float X,float Width,const FString& Value,int32 Size,EHorizontalAlignment Align=HAlign_Left)
    {
     Row->AddSlot().Offset(FMargin(X,4,Width,50)).Alignment(FVector2D::ZeroVector)
      [Fit(SNew(STextBlock).Text(FText::FromString(Value)).Font(FCoreStyle::GetDefaultFontStyle("Bold",Size))
       .ColorAndOpacity_Lambda([Selected,bLocked](){return FSlateColor(Selected()?HighlightInk:bLocked?SmokeText:CRConceptMainMenu::Cream);}),Align)];
    };
    Cell(17,32,FString::Printf(TEXT("%02d"),Ordinal),14);
    Row->AddSlot().Offset(FMargin(51,1,87,56)).Alignment(FVector2D::ZeroVector)[Thumbnail];
    Cell(147,232,bLocked?FString(TEXT("Закрыто")):FString(NameOf(Kind)),18);
    if(bLocked)Cell(391,169,FString::Printf(TEXT("%d очк."),CRFoundryProgress::Price(Kind)),17,HAlign_Right);
    else
    {
     Cell(385,74,FString::FromInt(Speed(Kind)),18,HAlign_Right);
     Cell(468,92,FString::FromInt(HealthOf(Kind)),18,HAlign_Right);
    }
    Surface->AddSlot()[Row];
   }
   Surface->AddSlot().Padding(FMargin(2.f,2.f,3.f,3.f))[CardButton];
   auto Card=SNew(SBox).Visibility(EVisibility::SelfHitTestInvisible).WidthOverride(586.f)
    .HeightOverride(59.f)[Surface];
   Gallery->AddSlot()[Card];
   VehicleStrip->Cards.Add(Kind,TWeakPtr<SWidget>(Card));
  }
  if(bStandalone)
  {
   Place(62,23,313,72,Heading(TEXT("Гараж")));
   Place(358,45,290,38,Fit(Label(*FString::Printf(TEXT("%d из %d"),Compare->Options.Num(),Total),19,GoldEdge),HAlign_Right));
   const auto GarageTab=[&](float X,float Width,const TCHAR* Caption,bool bRace)
   {
    Place(X,108,Width,54,Action(FText::FromString(Caption),[W,bRace]()
    {
     if(!W.IsValid()||!CRMenuArena::IsStandaloneGarage(W->PendingPlayMode)||(W->MenuPage!=EMenuPage::Vehicle&&W->MenuPage!=EMenuPage::VehicleStyle)||
        CRMenuArena::IsCircuit(W->PendingPlayMode)==bRace)return;
     W->PendingPlayMode=bRace?CRMenuArena::FoundryGarage:3;
     W->SelectedVehicle=bRace?CRFoundryProgress::Selection():SavedDerbyChoice();
     W->SetMenuPage(EMenuPage::Vehicle);
    },bRace==bCircuit,20));
   };
   GarageTab(60,212,TEXT("Дерби"),false);
   GarageTab(280,212,TEXT("Гонки"),true);
  }
  else
  {
   const TCHAR* ModeText=bCircuit?(bPolarRace?TEXT("Полярный порт    /    Фитиль"):bRiverRace?TEXT("Речной разлом    /    8 кругов"):TEXT("Литейный перевал    /    6 кругов")):
     PendingPlayMode==2?TEXT("Вход в комнату"):PendingPlayMode==1?TEXT("Создание комнаты"):
     PendingPlayMode==CRMenuArena::QuickTrio?TEXT("Командное дерби    /    Поиск игры"):
     CRMenuArena::TrioSelected(*this)?TEXT("Командное дерби    /    С ботами"):TEXT("Дерби    /    С ботами");
   Place(62,23,580,40,Fit(Label(ModeText,18,GoldEdge)));
   Place(61,74,580,74,Heading(TEXT("Выбери машину")));
  }
  Place(78,182,54,29,Label(TEXT("№"),15,SmokeText));
  Place(207,182,184,29,Label(TEXT("Модель"),15,SmokeText));
  Place(435,182,80,29,Fit(Label(TEXT("км/ч"),15,SmokeText),HAlign_Right));
  Place(532,182,100,29,Fit(Label(TEXT("Прочность"),15,SmokeText),HAlign_Right));
  Plate(64,217,574,1,RuleColor);
  Place(60,222,606,726,Gallery);
  VehicleStrip->Reveal(SelectedVehicle,true);

  constexpr float NameX=722.f,NameY=738.f;
  constexpr float StatX=722.f,StatY=822.f,BarWidth=245.f,Column=287.f;
  Place(NameX,NameY,655.f,73,Fit(SNew(STextBlock)
   .Font(CRConceptMainMenu::DisplayFont(41)).ColorAndOpacity(CRConceptMainMenu::Cream)
   .ShadowOffset(FVector2D(0,4)).ShadowColorAndOpacity(FLinearColor(0,0,0,.7f))
   .TransformPolicy(ETextTransformPolicy::ToUpper).Text_Lambda(SelectedText)));
  Plate(NameX,NameY+77,1130.f,1,RuleColor);

  // The same instant comparison is available in both layouts.
  for(int32 I=0;I<4;++I)
  {
   const float X=StatX+(I%2)*Column,Y=StatY+(I/2)*69.f;
   const int32 Metric=I==1?3:I==2?1:I==3?2:0;
   const TCHAR* Captions[]={TEXT("Макс. скорость"),TEXT("Прочность"),TEXT("Разгон"),TEXT("Управляемость")};
   Place(X,Y,BarWidth,25,Fit(Label(Captions[I],14,SmokeText)));
   Place(X,Y+23,BarWidth,33,Fit(SNew(STextBlock).ColorAndOpacity(CRConceptMainMenu::Cream)
    .Font(FCoreStyle::GetDefaultFontStyle("Bold",20)).Text_Lambda([W,Metric,bCircuit,Speed,HealthOf]()
    {
     if(!W.IsValid())return FText::GetEmpty();
     const int32 K=W->SelectedVehicle;
     if(Metric==0)return FText::FromString(FString::Printf(TEXT("%d км/ч"),Speed(K)));
     if(Metric==3)return FText::FromString(FString::Printf(TEXT("%d очк."),HealthOf(K)));
     return FText::FromString(FString::Printf(TEXT("%d / 10"),FMath::RoundToInt(10.f*GarageRating(ECRVehicleKind(K),Metric,bCircuit))));
    })));
   Place(X,Y+56,BarWidth,5,SNew(SStatBar)
    .Fraction_Lambda([W,Metric,bCircuit](){return W.IsValid()?GarageRating(ECRVehicleKind(W->SelectedVehicle),Metric,bCircuit):0.f;})
    .Comparison_Lambda([W,Compare,Metric,bCircuit](){
     return W.IsValid()&&Compare->Applied.IsSet()&&Compare->Applied.GetValue()!=W->SelectedVehicle?
      GarageRating(ECRVehicleKind(Compare->Applied.GetValue()),Metric,bCircuit):-1.f;
    }));
  }
  constexpr float PickerX=1352.f,PickerY=866.f,PickerWidth=291.f;
  Place(PickerX,PickerY-36,PickerWidth+193,29,Fit(SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",16)).ColorAndOpacity(SmokeText)
   .Text_Lambda([W,Compare,NameOf]()
   {
    if(!W.IsValid()||!Compare->Applied.IsSet()||Compare->Applied.GetValue()==W->SelectedVehicle)return FText::FromString(TEXT("Сравнить с другой машиной"));
    return FText::FromString(FString::Printf(TEXT("Белая отметка   /   %s"),NameOf(Compare->Applied.GetValue())));
   })));
  Place(PickerX,PickerY,PickerWidth,50,SNew(SComboBox<TSharedPtr<int32>>)
   .OptionsSource(&Compare->Options).InitiallySelectedItem(Compare->Draft).MaxListHeight(433.f)
   .ButtonStyle(&CRMenuStyle::Outline()).ContentPadding(FMargin(12,5))
   .OnGenerateWidget_Lambda([NameOf](TSharedPtr<int32> Item){return Text(Item.IsValid()?NameOf(*Item):TEXT(""),17,CRConceptMainMenu::Cream);})
   .OnSelectionChanged_Lambda([Compare](TSharedPtr<int32> Item,ESelectInfo::Type){if(Item.IsValid())Compare->Draft=Item;})
   [Fit(SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",17)).ColorAndOpacity(CRConceptMainMenu::Cream)
     .Text_Lambda([Compare,NameOf](){return Compare->Draft.IsValid()?FText::FromString(NameOf(*Compare->Draft)):FText::GetEmpty();}))]);
  Place(PickerX+PickerWidth+10,PickerY,202.f,50,Action(FText::FromString(TEXT("Сравнить")),
   [Compare](){if(Compare->Draft.IsValid())Compare->Applied=*Compare->Draft;},false,17,
   TAttribute<bool>::CreateLambda([W,Compare,Locked](){return W.IsValid()&&!Locked()&&Compare->Draft.IsValid()&&*Compare->Draft!=W->SelectedVehicle;})));
  Place(1400,759,453,41,Fit(SNew(STextBlock).ColorAndOpacity(SmokeText)
   .Font(FCoreStyle::GetDefaultFontStyle("Regular",17)).Text_Lambda([W,Locked](){
    return W.IsValid()&&!Locked()?FText::FromString(GarageTrait(ECRVehicleKind(W->SelectedVehicle))):FText::GetEmpty();
   }),HAlign_Right));
  if(bCircuit)
  {
   // Hide the comparison and its hit targets until the purchase is complete.
   Place(705,NameY+80,1166,148,
    SNew(SBorder).Padding(FMargin(24,16)).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
    .BorderBackgroundColor(FLinearColor(.005f,.009f,.023f))
    .Visibility_Lambda([Locked](){return Locked()?EVisibility::Visible:EVisibility::Collapsed;})
    [SNew(SVerticalBox)
     +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,12)[SNew(STextBlock).ColorAndOpacity(GoldEdge).Font(CRConceptMainMenu::DisplayFont(27))
      .Text_Lambda([W](){return W.IsValid()?FText::FromString(FString::Printf(TEXT("Стоимость   %d очк."),CRFoundryProgress::Price(W->SelectedVehicle))):FText::GetEmpty();})]
     +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).ColorAndOpacity(CRConceptMainMenu::Cream).AutoWrapText(true).Font(FCoreStyle::GetDefaultFontStyle("Regular",18))
      .Text_Lambda([W](){
       if(!W.IsValid())return FText::GetEmpty();
       const int32 Need=CRFoundryProgress::Price(W->SelectedVehicle)-CRFoundryProgress::Balance();
       return FText::FromString(Need>0?FString::Printf(TEXT("Не хватает %d очк. Финишируй в любой гонке, чтобы заработать очки."),Need):FString(TEXT("Очков достаточно. Открой машину для гонок.")));
      })]]);
  }
  // Styles never displace the camera, vehicle table, or comparison controls.
  Place(1608,25,250,65,SNew(SBox)
   .Visibility_Lambda([W,Locked](){return W.IsValid()&&!Locked()&&CRVehicleStyles::Supports(W->SelectedVehicle)?EVisibility::Visible:EVisibility::Collapsed;})
   [Action(FText::FromString(TEXT("Окраски")), [W,StylePage](){
     if(!W.IsValid())return;
     if(StylePage)W->SetMenuPage(EMenuPage::Vehicle);else W->OpenVehicleStyles();
    },StylePage,22,TAttribute<bool>::CreateLambda([W](){return W.IsValid()&&W->CharacterPreview&&W->CharacterPreview->VehicleReady();}))]);
  if(!bStandalone&&!StylePage)
  {
   Place(742,43,207,36,Label(TEXT("01   Машина"),18,GoldEdge));
   Plate(922,58,50,2,RuleColor);
   Place(997,43,248,36,Label(TEXT("02   Подготовка"),18,SmokeText));
  }
  if(bCircuit&&!StylePage)Place(1276,40,305,41,Fit(Label(*FString::Printf(TEXT("Баланс   %d очк."),CRFoundryProgress::Balance()),18,GoldEdge),HAlign_Right));
  Plate(0,966,1920,114,PanelBottom);
  Plate(61,966,1798,1,RuleColor);
  Place(61,988,269,68,Action(FText::FromString(StylePage?TEXT("Esc  Свернуть"):TEXT("Esc  Назад")),
   [W](){if(W.IsValid())W->ToggleMenu();},false,21));
  if(StylePage)Place(0,0,1920,1080,BuildVehicleStylesPanel());
  else
   Place(374,1002,936,41,Fit(Label(bCircuit?TEXT("Макс. скорость указана без ускорения"):
    bStandalone?TEXT("Выбор для дерби"):TEXT("Далее    /    Подготовка"),16,SmokeText)));
  Place(1418,986,440,72,Action(TAttribute<FText>::CreateLambda([W,bCircuit,bStandalone]()
   {
    if(!bCircuit||!W.IsValid()||CRFoundryProgress::Unlocked(W->SelectedVehicle))
     return FText::FromString(bStandalone?TEXT("Выбрать"):TEXT("Продолжить"));
    return FText::FromString(FString::Printf(TEXT("Открыть за %d очк."),CRFoundryProgress::Price(W->SelectedVehicle)));
   }), [W,StylePage](){
    if(!W.IsValid())return;
    if(StylePage)W->SetMenuPage(EMenuPage::Vehicle);
    W->ConfirmVehicle();
   },true,25,
   TAttribute<bool>::CreateLambda([W,bCircuit,StylePage](){
    if(!W.IsValid()||!W->CharacterPreview||!W->CharacterPreview->VehicleReady())return false;
    if(StylePage&&W->PreviewVehicleStyle!=(bCircuit?CRFoundryProgress::Style(W->SelectedVehicle):0))return false;
    return !bCircuit||CRFoundryProgress::Unlocked(W->SelectedVehicle)||CRFoundryProgress::Balance()>=CRFoundryProgress::Price(W->SelectedVehicle);
   })));
 }else if(HumanPage){
  const auto HasSelection=[W](){return W.IsValid()&&W->DraftCharacterSelection!=INDEX_NONE;};
  const auto PreviewSelection=[W](){return W.IsValid()?W->DraftCharacterSelection:INDEX_NONE;};
  const auto Progress=[W]()
  {
   if(!W.IsValid()||!W->bAnimateCharacterSelection)return 1.f;
   return FMath::Clamp(float((FPlatformTime::Seconds()-W->CharacterRevealStartedAt)/CharacterRevealSeconds),0.f,1.f);
  };
  const auto Fade=[Progress](){return FMath::SmoothStep(0.f,1.f,Progress());};
  const auto OutgoingSelection=[W,Progress]()
  {
   return W.IsValid()&&Progress()<1.f?W->FadingCharacterSelection:INDEX_NONE;
  };
  const auto PreviewLayer=[](TAttribute<int32> Selection,TAttribute<float> Opacity,bool bCurrent)
  {
   const auto Art=SNew(CRCharacterMenuStyle::SIllustratedPreview).Selection(Selection);
   const auto Name=SNew(STextBlock).Font(CRConceptMainMenu::DisplayFont(29))
      .ColorAndOpacity(CRConceptMainMenu::Cream).TransformPolicy(ETextTransformPolicy::ToUpper)
      .Text_Lambda([Selection]()
      {
       const int32 Index=Selection.Get();
       return Index==INDEX_NONE?FText::GetEmpty():FText::FromString(CRCharacters::ModelName(Index));
      });
   if(bCurrent)
   {
    Art->SetTag(TEXT("CharacterIllustrationArt"));
    Name->SetTag(TEXT("CharacterIllustratedName"));
   }
   return SNew(SBorder).Tag(bCurrent?TEXT("CharacterIncomingPreview"):TEXT("CharacterOutgoingPreview"))
    .Padding(0).BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
    .Visibility_Lambda([Selection](){return Selection.Get()!=INDEX_NONE?EVisibility::HitTestInvisible:EVisibility::Hidden;})
    .ColorAndOpacity_Lambda([Opacity](){return FLinearColor(1.f,1.f,1.f,Opacity.Get());})
    [SNew(SConstraintCanvas).Visibility(EVisibility::HitTestInvisible)
     +SConstraintCanvas::Slot().Anchors(FAnchors(0.f,0.f,1.f,1.f)).Offset(FMargin(0))[Art]
     +SConstraintCanvas::Slot().Offset(FMargin(53,51,237,56)).Alignment(FVector2D::ZeroVector)
     [SNew(SOverlay)
      +SOverlay::Slot()[SNew(CRCharacterMenuStyle::SNameplateLight).Selection(Selection)]
      +SOverlay::Slot().Padding(FMargin(24,2,24,4)).HAlign(HAlign_Center).VAlign(VAlign_Center)[Name]]];
  };
  Place(0,0,1920,1080,SNew(SOverlay).Tag(TEXT("CharacterIllustratedPreview"))
   .Visibility_Lambda([HasSelection](){return HasSelection()?EVisibility::HitTestInvisible:EVisibility::Hidden;})
   .RenderTransform_Lambda([W,Progress]()
   {
    const float Slide=W.IsValid()&&W->FadingCharacterSelection==INDEX_NONE?
        FMath::InterpEaseOut(-24.f,0.f,Progress(),3.f):0.f;
    return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FVector2D(Slide,0.f)));
   })
   +SOverlay::Slot()[PreviewLayer(TAttribute<int32>::CreateLambda(OutgoingSelection),
     TAttribute<float>::CreateLambda([Fade](){return 1.f-Fade();}),false)]
   +SOverlay::Slot()[PreviewLayer(TAttribute<int32>::CreateLambda(PreviewSelection),
     TAttribute<float>::CreateLambda(Fade),true)]);
  const bool bPilotGallery=PendingPlayMode==CRMenuArena::PilotGallery;
  Plate(0,966,1920,114,CRGarageStyle::PanelBottom);
  Plate(61,966,1798,1,CRGarageStyle::RuleColor);
  Place(842,52,800,37,CRGarageStyle::Label(bPilotGallery?TEXT("Состав"):TEXT("02    /    Подготовка"),17,CRGarageStyle::GoldEdge));
  Place(840,92,945,84,CRGarageStyle::Heading(bPilotGallery?TEXT("Пилоты"):TEXT("Выбор пилота")));
  Place(842,186,930,40,CRGarageStyle::Fit(CRGarageStyle::Label(TEXT("Нажми на портрет, чтобы увидеть пилота в полный рост"),16,CRGarageStyle::SmokeText)));
  Place(706,227,1174,725,BuildCharacterPanel());
  const auto Back=CRGarageStyle::Action(FText::FromString(TEXT("НАЗАД")),[W](){if(W.IsValid())W->ToggleMenu();},false,23);
  Back->SetTag(TEXT("CharacterBack"));
  Place(61,988,269,68,Back);
  const FString Context=bPilotGallery?
    FString::Printf(TEXT("Сейчас выбран    /    %s"),CRCharacters::ModelName(SelectedCharacter)):
    FString::Printf(TEXT("%s    /    %s"),CRDriveProfiles::Name(ECRVehicleKind(SelectedVehicle)),bCircuit?(bPolarRace?TEXT("Полярный порт    /    Фитиль"):bRiverRace?TEXT("Речной разлом    /    8 кругов"):TEXT("Литейный перевал    /    6 кругов")):
      PendingPlayMode==2?TEXT("Вход в комнату"):PendingPlayMode==1?TEXT("Создание комнаты"):PendingPlayMode==CRMenuArena::QuickTrio?TEXT("Поиск игры"):TEXT("С ботами"));
  Place(374,1002,945,41,CRGarageStyle::Fit(CRGarageStyle::Label(*Context,18,CRGarageStyle::SmokeText)));
  const auto Confirm=CRGarageStyle::Action(FText::FromString(TEXT("ВЫБРАТЬ")),[W](){if(W.IsValid())W->ConfirmCharacter();},
   true,25,TAttribute<bool>::CreateLambda(HasSelection));
  Confirm->SetTag(TEXT("CharacterConfirm"));
  Place(1418,986,440,72,Confirm);
 }else if(MenuPage==EMenuPage::Settings){
  Place(220,58,1480,924,SNew(CRConceptMainMenu::SMenuPanel).Visibility(EVisibility::HitTestInvisible));
  Place(276,101,1320,61,SNew(STextBlock).Font(CRConceptMainMenu::DisplayFont(47)).ColorAndOpacity(CRConceptMainMenu::Cream)
   .Text(FText::FromString(TEXT("НАСТРОЙКИ"))));
  Place(276,185,1368,677,BuildSettingsPanel());
  Place(276,895,240,58,CRConceptMainMenu::AnimatedAction(TEXT("ОТМЕНА"),[W](){if(W.IsValid()){W->SettingsDraft=CRPresentation::Current();W->SetMenuPage(EMenuPage::Main);}},24,22.f));
  if(!bConfirmDisplay){
   Place(1124,895,235,58,CRConceptMainMenu::AnimatedAction(TEXT("СБРОСИТЬ"),[W](){if(W.IsValid()){const auto R=W->SettingsDraft.Resolution;const int M=W->SettingsDraft.WindowMode;W->SettingsDraft=FCRMenuPreferences();W->SettingsDraft.Resolution=R;W->SettingsDraft.WindowMode=M;W->SetMenuPage(EMenuPage::Settings);}},24,22.f));
   Place(1371,895,273,58,CRConceptMainMenu::AnimatedAction(TEXT("ПРИМЕНИТЬ"),[W](){if(W.IsValid())W->ApplyMenuSettings();},24,22.f,true));
  }
  Place(540,907,565,49,SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",18)).ColorAndOpacity(CRConceptMainMenu::Gold).AutoWrapText(true)
   .Text_Lambda([W](){return FText::FromString(W.IsValid()?W->Message:FString());}));
 }else if(MenuPage==EMenuPage::Abilities){
  Place(45,947,340,62,CRConceptMainMenu::Action(TEXT("Esc  Назад"),[W](){if(W.IsValid())W->SetMenuPage(EMenuPage::About);},false,24));
  Place(450,220,1100,60,Text(TEXT("С П О С О Б Н О С Т И"),30));Place(450,290,1300,45,Text(TEXT("Подбирай сферы на арене. Три ячейки: ЛКМ, ПКМ, СКМ или Q."),20,Muted));
  static const TCHAR* N[]={TEXT("Ускорение"),TEXT("Щит"),TEXT("Банан"),TEXT("Ракеты"),TEXT("Мина"),TEXT("Прыжок"),TEXT("Магнит"),TEXT("Ударная волна"),TEXT("Пружинная ловушка"),TEXT("Дым"),TEXT("Ремонт"),TEXT("Телепорт"),TEXT("Обезьяны"),TEXT("Масло"),TEXT("Фазовый сдвиг"),TEXT("Загадочная сфера"),TEXT("Импульс"),TEXT("Багровый носорог"),TEXT("Мираж"),TEXT("Помидор")};
  static_assert(UE_ARRAY_COUNT(N)==int(ECRPickupKind::Tomato));
  for(int I=0;I<UE_ARRAY_COUNT(N);++I){
   const bool Mystery=ECRPickupKind(I+1)==ECRPickupKind::PassBomb;
   float X=450+(I%2)*460,Y=350+(I/2)*64;
   if(Mystery){Plate(X-8,Y-2,445,60,FLinearColor(.085,.014,.035));Plate(X-8,Y-2,3,60,Rose);}
   Place(X,Y,52,52,SNew(SCRAbilityIcon).Kind(ECRPickupKind(I+1)));
   Place(X+68,Y+14,365,43,Text(N[I],21,Mystery?Cream:Muted));
  }
  Plate(1390,350,450,568,Line);Plate(1391,351,448,566,FLinearColor(.021,.008,.015));
  Place(1420,375,390,36,Text(TEXT("ЗАГАДОЧНАЯ СФЕРА"),24));
  Place(1545,424,130,130,SNew(SCRAbilityIcon).Kind(ECRPickupKind::PassBomb));
  Place(1420,590,390,42,Text(TEXT("ЭФФЕКТ НЕИЗВЕСТЕН"),24,Rose));
  Place(1420,660,390,110,SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",22)).ColorAndOpacity(Cream).WrapTextAt(390).Text(FText::FromString(TEXT("Активируй сферу, чтобы узнать,\nчто внутри."))));
  Plate(1420,805,390,1,Line);
  Place(1420,838,390,40,Text(TEXT("Рискнёшь?"),20,Muted));
 }
 auto GarageRoot=SNew(SOverlay)+SOverlay::Slot()[SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.006,.004,.007))]
  +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(1920).HeightOverride(1080)[C]]];
 if(VehicleStrip)GarageRoot->AddMetadata(VehicleStrip.ToSharedRef());
 return GarageRoot;
}