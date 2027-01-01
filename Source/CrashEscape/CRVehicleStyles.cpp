#include "CRVehicleStyles.h"
#include "CRGame.h"
#include "CRDriveProfiles.h"
#include "CRMenuArena.h"
#include "Foundry/CRFoundryProgress.h"
#include "CRCharacters.h"
#include "CRGarageStyle.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"
#include "MaterialShared.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
using namespace CRMenuStyle;

void ACRCharacterPreview::PrepareVehicleStyles()
{
 if(CosmeticLoad||!CRVehicleStyles::Supports(RequestedVehicle))return;
 const int32 Kind=RequestedVehicle;
 const FSoftObjectPath Path(CRVehicleStyles::MaterialPath(Kind));
 CosmeticLoad=UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,FStreamableDelegate::CreateWeakLambda(this,[this,Path,Kind]()
 {
  if(RequestedVehicle!=Kind)return;
  CosmeticMaterial=Cast<UMaterialInterface>(Path.ResolveObject());
  WarmStyleTextures();
 }));
}

void ACRCharacterPreview::SetVehicleStyle(int32 ID)
{
 VehicleStyle=CRVehicleStyles::Supports(RequestedVehicle)&&CRVehicleStyles::IsValid(RequestedVehicle,ID)?ID:0;
 if(VehicleStyle)PrepareVehicleStyles();
 TryApplyVehicleStyle();
}
void ACRCharacterPreview::WarmStyleTextures()
{
 StyleResidencyTime=6.f;
 if(!CosmeticMaterial||CosmeticMaterial->IsCompiling()){StyleResidencyTime=.1f;return;}
 if(StyleAtlases.IsEmpty()){
  TArray<UTexture*> Textures;CosmeticMaterial->GetUsedTextures(Textures);
  for(UTexture* Texture:Textures)if(auto* T=Cast<UTexture2D>(Texture);T&&T->GetName().EndsWith(TEXT("_Liveries")))StyleAtlases.AddUnique(T);
 }
 for(auto T:StyleAtlases)T->SetForceMipLevelsToBeResident(12.f);
}
void ACRCharacterPreview::TryApplyVehicleStyle()
{
 if(!VehicleReady()||DisplayedStyle==VehicleStyle)return;
 if(VehicleStyle && !bStyleReady){
  if(!CosmeticMaterial||CosmeticMaterial->IsCompiling())return;
  const auto* Resource=CosmeticMaterial->GetMaterial()->GetMaterialResource(GMaxRHIShaderPlatform);
  if(!Resource||!Resource->IsCompilationFinished()||!Resource->GetCompileErrors().IsEmpty())return;
  if(!Resource->GetGameThreadShaderMap()||!Resource->GetGameThreadShaderMap()->IsValidForRendering())return;
  TArray<UTexture*> Textures;CosmeticMaterial->GetUsedTextures(Textures);
  for(auto* Texture:Textures)if(Texture&&(!Texture->GetResource()||Texture->IsDefaultTexture()))return;
  if(StyleAtlases.IsEmpty())WarmStyleTextures();
  for(auto T:StyleAtlases)if(T->GetNumResidentMips()<FMath::Max(1,T->GetNumMipsAllowed(false)-1))return;
  bStyleReady=true;
 }
 int32 InstanceIndex=0;
 for(int32 I=0;I<VehiclePieces.Num();++I){
  auto* P=VehiclePieces[I].Get();
  for(int32 Slot=0;Slot<P->GetStaticMesh()->GetStaticMaterials().Num();++Slot){
   auto* Original=P->GetStaticMesh()->GetMaterial(Slot);
   if(!Original||!CRVehicleStyles::IsOriginalMaterial(RequestedVehicle,Original->GetPathName()))continue;
   if(!VehicleStyle){P->SetMaterial(Slot,Original);continue;}
   if(!StyleInstances.IsValidIndex(InstanceIndex))StyleInstances.Add(UMaterialInstanceDynamic::Create(CosmeticMaterial,this));
   auto* MID=StyleInstances[InstanceIndex++].Get();
   CRFoundryProgress::ConfigureMaterial(*MID,RequestedVehicle,VehicleStyle,I>0,I>=3);
   if(P->GetMaterial(Slot)!=MID)P->SetMaterial(Slot,MID);
  }
 }
 DisplayedStyle=VehicleStyle;
 VehicleRefreshTime=.3f;
 VehicleCaptureTime=0;
 if(Capture)Capture->bCameraCutThisFrame=true;
}
bool ACRCharacterPreview::VehicleStyleReady() const
{
 if(!VehicleReady()||VehicleStyle!=DisplayedStyle)return false;
 if(VehicleStyle==0)return true;
 if(!CosmeticMaterial)return false;
 const auto* Resource=CosmeticMaterial->GetMaterial()->GetMaterialResource(GMaxRHIShaderPlatform);
 if(!Resource||!Resource->IsCompilationFinished()||!Resource->GetCompileErrors().IsEmpty())return false;
 if(!Resource->GetGameThreadShaderMap()||!Resource->GetGameThreadShaderMap()->IsValidForRendering())return false;
 for(auto P:VehiclePieces)if(!P||!Cast<UMaterialInstanceDynamic>(P->GetMaterial(0)))return false;
 return VehiclePieces.Num()==5;
}
void ACRController::OpenVehicleStyles()
{
 if(!bMenuMap||MenuPage!=EMenuPage::Vehicle||!CRVehicleStyles::Supports(SelectedVehicle)||!CharacterPreview||!CharacterPreview->VehicleReady())return;
 const bool bCircuit=CRMenuArena::IsCircuit(PendingPlayMode);
 if(bCircuit&&!CRFoundryProgress::Unlocked(SelectedVehicle))return;
 PreviewVehicleStyle=bCircuit?CRFoundryProgress::Style(SelectedVehicle):0;
 SetMenuPage(EMenuPage::VehicleStyle);
 CharacterPreview->SetVehicleStyle(PreviewVehicleStyle);
}
void ACRController::PreviewStyle(int32 ID)
{
 if(!bMenuMap||MenuPage!=EMenuPage::VehicleStyle||!CRVehicleStyles::Supports(SelectedVehicle)||!CRVehicleStyles::IsValid(SelectedVehicle,ID))return;
 PreviewVehicleStyle=ID;if(CharacterPreview)CharacterPreview->SetVehicleStyle(ID);
}
void ACRController::ApplyVehicleStyle()
{
 // Enforce the lock in the action as well as the button. Preview never writes a save/config value.
 if(!bMenuMap||MenuPage!=EMenuPage::VehicleStyle||!CRVehicleStyles::Supports(SelectedVehicle)||!CharacterPreview||!CharacterPreview->VehicleStyleReady())return;
 if(CRMenuArena::IsCircuit(PendingPlayMode))
 {
  if(!CRFoundryProgress::EquipStyle(SelectedVehicle,PreviewVehicleStyle))return;
 }
 else if(!CRVehicleStyles::IsUnlocked(PreviewVehicleStyle))return;
 SetMenuPage(EMenuPage::Vehicle);
}
namespace
{
class SCRPaintLock final : public SLeafWidget
{
public:
 SLATE_BEGIN_ARGS(SCRPaintLock) {} SLATE_END_ARGS()
 void Construct(const FArguments&){SetCanTick(false);}
 FVector2D ComputeDesiredSize(float) const override {return FVector2D(19,22);}
 int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,
    FSlateWindowElementList& E,int32 L,const FWidgetStyle&,bool) const override
 {
  const TArray<FVector2f> Lines={{4,10},{4,6},{5,3},{8,2},{11,2},{14,3},{15,6},{15,10},
    {2,10},{2,20},{17,20},{17,10},{14,10}};
  FSlateDrawElement::MakeLines(E,L,G.ToPaintGeometry(),Lines,ESlateDrawEffect::None,CRConceptMainMenu::Cream,true,2.f);
  return L;
 }
};
}

TSharedRef<SWidget> ACRController::BuildVehicleStylesPanel()
{
 using namespace CRGarageStyle;
 const bool bCircuit=CRMenuArena::IsCircuit(PendingPlayMode);
 const int32 CurrentStyle=bCircuit?CRFoundryProgress::Style(SelectedVehicle):0;
 const int32 Available=bCircuit?CRFoundryProgress::Balance():0;
 const TWeakObjectPtr<ACRController> W(this);
 auto Canvas=SNew(SConstraintCanvas).Visibility(EVisibility::SelfHitTestInvisible);
 const auto Place=[&](float X,float Y,float Width,float Height,TSharedRef<SWidget> Widget)
 {
  Canvas->AddSlot().Offset(FMargin(X,Y,Width,Height)).Alignment(FVector2D::ZeroVector)[Widget];
 };

 // No popup or modal backdrop. Only the controls themselves intercept pointer events.
 const int32 Count=CRVehicleStyles::CountFor(SelectedVehicle);
 const float Step=FMath::Min(115.f,870.f/Count);
 for(int32 Id=0;Id<Count;++Id)
 {
  const auto& Style=CRVehicleStyles::Get(SelectedVehicle,Id);
  const bool bOwned=bCircuit?CRFoundryProgress::OwnsStyle(SelectedVehicle,Id):CRVehicleStyles::IsUnlocked(Id);
  FString Status=Id==CurrentStyle?TEXT("Выбрано"):bOwned?TEXT("Доступно"):TEXT("Закрыто");
  if(bCircuit&&!bOwned)Status=FString::Printf(TEXT("%d очк."),CRFoundryProgress::StylePrice(Id));
  const FString Tooltip=FString::Printf(TEXT("%s   ·   %s\n%s"),Style.Name,*Status,Style.Detail);
  const auto Selected=[W,Id](){return W.IsValid()&&W->PreviewVehicleStyle==Id;};
  auto Button=SNew(SButton).ButtonStyle(&BareButton()).ContentPadding(0).HAlign(HAlign_Fill).VAlign(VAlign_Fill)
   .ToolTipText(FText::FromString(Tooltip))
   .OnClicked_Lambda([W,Id](){if(W.IsValid())W->PreviewStyle(Id);return FReply::Handled();});
  const TWeakPtr<SButton> WeakButton(Button);
  auto Face=SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
   +SOverlay::Slot()[SNew(STextBlock).Text(FText::FromString(Style.Name)).Visibility(EVisibility::Hidden)]
   +SOverlay::Slot()[SNew(SBorder).Padding(3).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
    .BorderBackgroundColor_Lambda([Selected,WeakButton]()
    {
     const auto B=WeakButton.Pin();
     return Selected()?GoldEdge:B&&(B->IsHovered()||B->HasKeyboardFocus())?CRConceptMainMenu::Cream:CRConceptMainMenu::BurgundyEdge;
    })
    [SNew(SBorder).Padding(5).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
     .BorderBackgroundColor(PanelBottom)
     [SNew(SFinishSample).Body(FLinearColor(Style.Paint)).Accent(FLinearColor(Style.Accent))
      .Trim(FLinearColor(Style.Trim)).Rim(FLinearColor(Style.Rim))]]];
  if(!bOwned)
   Face->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0,0,3,3))
    [SNew(SBorder).Padding(4).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(PanelBottom)
     [SNew(SCRPaintLock)]];
  else if(Id==CurrentStyle)
   Face->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0,0,3,3))
    [SNew(SBorder).Padding(FMargin(5,1)).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(GoldEdge)
     [SNew(STextBlock).Text(FText::FromString(TEXT("✓"))).Font(FCoreStyle::GetDefaultFontStyle("Bold",14)).ColorAndOpacity(HighlightInk)]];
  Button->SetContent(Face);
#if WITH_ACCESSIBILITY
  Button->SetAccessibleBehavior(EAccessibleBehavior::Custom,FText::FromString(Tooltip));
#endif
  Place(1594-Step*(Count-Id),26,Step-8,63,Button);
 }

 Place(371,977,497,38,Fit(SNew(STextBlock).Font(CRConceptMainMenu::DisplayFont(21))
  .ColorAndOpacity(GoldEdge).TransformPolicy(ETextTransformPolicy::ToUpper)
  .Text_Lambda([W](){return W.IsValid()?FText::FromString(CRVehicleStyles::Get(W->SelectedVehicle,W->PreviewVehicleStyle).Name):FText::GetEmpty();})));
 Place(371,1019,497,39,Fit(SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",16))
  .ColorAndOpacity(SmokeText).Text_Lambda([W,bCircuit,CurrentStyle,Available](){
   if(!W.IsValid())return FText::GetEmpty();
   const int32 Id=W->PreviewVehicleStyle;
   if(!bCircuit)return FText::FromString(Id==0?TEXT("Заводская окраска"):TEXT("Только примерка   ·   Esc, чтобы вернуться"));
   if(Id==CurrentStyle)return FText::FromString(FString::Printf(TEXT("Выбрано    /    Баланс %d очк."),Available));
   if(CRFoundryProgress::OwnsStyle(W->SelectedVehicle,Id))return FText::FromString(TEXT("Доступно   ·   Примени или закрой палитру"));
   const int32 Price=CRFoundryProgress::StylePrice(Id);
   return FText::FromString(Price>Available?FString::Printf(TEXT("Не хватает %d очк.    /    Баланс %d очк."),Price-Available,Available):
    FString::Printf(TEXT("Покупка и применение    /    Баланс %d очк."),Available));
  })));
 Place(888,986,514,72,Action(TAttribute<FText>::CreateLambda([W]()
  {
   if(W.IsValid()&&CRMenuArena::IsCircuit(W->PendingPlayMode))
   {
    if(CRFoundryProgress::OwnsStyle(W->SelectedVehicle,W->PreviewVehicleStyle))return FText::FromString(TEXT("Применить"));
    return FText::FromString(FString::Printf(TEXT("Купить за %d очк."),CRFoundryProgress::StylePrice(W->PreviewVehicleStyle)));
   }
   return FText::FromString(W.IsValid()&&W->PreviewVehicleStyle==0?TEXT("Оставить базовый стиль"):TEXT("Стиль недоступен"));
  }),[W](){if(W.IsValid())W->ApplyVehicleStyle();},false,21,TAttribute<bool>::CreateLambda([W]()
  {
   if(!W.IsValid()||!W->CharacterPreview||!W->CharacterPreview->VehicleStyleReady())return false;
   if(!CRMenuArena::IsCircuit(W->PendingPlayMode))return CRVehicleStyles::IsUnlocked(W->PreviewVehicleStyle);
   return CRFoundryProgress::OwnsStyle(W->SelectedVehicle,W->PreviewVehicleStyle)||CRFoundryProgress::Balance()>=CRFoundryProgress::StylePrice(W->PreviewVehicleStyle);
  })));
 return Canvas;
}
