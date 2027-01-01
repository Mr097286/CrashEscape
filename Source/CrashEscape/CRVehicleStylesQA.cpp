#include "CRGame.h"
#include "CRCharacters.h"
#include "CRVehicleStyles.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "UnrealClient.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Misc/ConfigCacheIni.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "UnrealClient.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
namespace
{
 FString TextIn(const TSharedRef<SWidget>& W){
  if(W->GetTypeAsString()==TEXT("STextBlock"))return StaticCastSharedRef<STextBlock>(W)->GetText().ToString();
  FString T;auto* C=W->GetChildren();for(int32 I=0;I<C->Num();++I)T+=TextIn(C->GetChildAt(I));return T;
 }
 TSharedPtr<SButton> ButtonIn(const TSharedRef<SWidget>& W,const FString& Name){
  if(W->GetTypeAsString()==TEXT("SButton")&&TextIn(W).StartsWith(Name))return StaticCastSharedRef<SButton>(W);
  auto* C=W->GetChildren();for(int32 I=0;I<C->Num();++I)if(auto B=ButtonIn(C->GetChildAt(I),Name))return B;return nullptr;
 }
}
void ACRController::VehicleStylesQATick()
{
#if !UE_BUILD_SHIPPING
 if(!FParse::Param(FCommandLine::Get(),TEXT("CRVehicleStylesQA")))return;
 static int Stage=0,Skin=1,SavedCar=13,SavedHuman=0,CarIndex=0;
 static const int Cars[]={13,1,12,11,14,15,16,17,18,19,20,21,22,23};
 static int SingleCar=-1;FParse::Value(FCommandLine::Get(),TEXT("CRStylesCar="),SingleCar);
 const int Car=SingleCar>=0?SingleCar:Cars[CarIndex];
 const FString Family=CRVehicleStyles::Family(Car)?CRVehicleStyles::Family(Car):TEXT("Invalid");static double Start=FPlatformTime::Seconds(),At=0;
 static FString Rows;static int Checks=0;static bool Failed=false,Finished=false;static float Yaw=0;
 static TArray<UStaticMesh*> Meshes;static TArray<FTransform> Transforms;
 if(Finished)return;FString Dir=FPaths::ProjectDir()/TEXT("Previews/CosmeticStyles-2026-11-01");
 FParse::Value(FCommandLine::Get(),TEXT("CRStylesOutput="),Dir);IFileManager::Get().MakeDirectory(*Dir,true);
 auto Check=[&](bool OK,const FString& Name){if(Checks++)Rows+=TEXT(",\n");Rows+=FString::Printf(TEXT("{\"check\":\"%s\",\"passed\":%s}"),*(Family+TEXT(": ")+Name),OK?TEXT("true"):TEXT("false"));if(!OK)Failed=true;UE_LOG(LogTemp,Display,TEXT("CR_STYLE_CHECK %s %s"),OK?TEXT("PASS"):TEXT("FAIL"),*Name);return OK;};
 auto End=[&](){
  GConfig->SetInt(TEXT("CrashEscape.Menu"),TEXT("Vehicle"),SavedCar,GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);CRCharacters::SaveSelection(SavedHuman);
  FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"passed\":%s,\"checks\":[%s]}"),Failed?TEXT("false"):TEXT("true"),*Rows),*(Dir/TEXT("checks.json")));
  UE_LOG(LogTemp,Display,TEXT("CR_STYLES_QA_FINISHED passed=%d checks=%d"),!Failed,Checks);Finished=true;FPlatformMisc::RequestExitWithStatus(false,Failed?1:0);
 };
 if(Failed){End();return;}if(FPlatformTime::Seconds()-Start>600){Check(false,TEXT("timeout"));End();return;}
 auto Click=[&](const TCHAR* N){auto B=Menu.IsValid()?ButtonIn(Menu.ToSharedRef(),N):nullptr;if(!Check(B.IsValid()&&B->IsEnabled(),FString(TEXT("click "))+N))return false;B->SimulateClick();return true;};
 auto Shot=[&](const FString& Name){
  FScreenshotRequest::RequestScreenshot(Dir/Name,true,false);
  FString PlateDir;
  if(!bMenuMap||!CharacterPreview||!FParse::Value(FCommandLine::Get(),TEXT("CRStylePlateDir="),PlateDir))return;
  auto* BrushMaterial=Cast<UMaterialInstanceDynamic>(CharacterPreview->GetBrush()->GetResourceObject());
  UTexture* Texture=nullptr;
  if(!BrushMaterial||!BrushMaterial->GetTextureParameterValue(FMaterialParameterInfo(TEXT("Preview")),Texture))return;
  auto* Target=Cast<UTextureRenderTarget2D>(Texture);
  if(!Target)return;
  TArray<FFloat16Color> Raw;
  if(!Target->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(Raw,FReadSurfaceDataFlags(RCM_MinMax)))return;
  TArray<FColor> Pixels;Pixels.SetNumUninitialized(Raw.Num());
  for(int32 I=0;I<Raw.Num();++I){
   const FLinearColor Sample=Raw[I].GetFloats();
   const float Alpha=FMath::Clamp(1.f-Sample.A,0.f,1.f);
   FLinearColor Color=Alpha>.001f?Sample/Alpha:FLinearColor::Black;
   Color.A=Alpha;Pixels[I]=Color.ToFColorSRGB();
  }
  TArray64<uint8> PNG;FImageUtils::PNGCompressImageArray(Target->SizeX,Target->SizeY,Pixels,PNG);
  IFileManager::Get().MakeDirectory(*PlateDir,true);
  FFileHelper::SaveArrayToFile(PNG,*(PlateDir/Name));
 };
 const double T=FPlatformTime::Seconds();
 if(Stage==0){
  if(!bMenuMap||!Menu.IsValid()||GetWorld()->GetTimeSeconds()<3)return;
  SavedCar=SelectedVehicle;SavedHuman=SelectedCharacter;
  // Main menu asynchronously warms a hidden preview after its first frame.
  Check(!CharacterPreview||!CharacterPreview->AnyModelVisible(),TEXT("home keeps the warmed preview hidden"));
  BeginCharacterSelection(1);ChooseVehicle(Car);Stage=1;At=T;return;
 }
 if(Stage==1){
  if(!CharacterPreview||!CharacterPreview->VehicleReady()||T<At+2)return;
  Meshes.Reset();Transforms.Reset();
  for(auto P:CharacterPreview->GetVehiclePieces()){Meshes.Add(P->GetStaticMesh());Transforms.Add(P->GetRelativeTransform());}
  Check(Meshes.Num()==5,TEXT("original body and four wheels"));
  if(!Click(TEXT("Окраски")))return;
  Check(MenuPage==EMenuPage::VehicleStyle&&PendingPlayMode==1,TEXT("style page preserves host mode"));
  Check(CRVehicleStyles::IsUnlocked(0)&&!CRVehicleStyles::IsUnlocked(-1)&&!CRVehicleStyles::IsUnlocked(999),TEXT("only base unlocked, invalid IDs rejected"));
  CharacterPreview->RotateVehicle(38-CharacterPreview->VehicleYaw());Stage=11;At=T;return;
 }
 if(Stage==11&&T>At+.6){Shot(Family+TEXT("-00-base.png"));Stage=12;At=T;return;}
 if(Stage==12&&T>At+.4){CharacterPreview->RotateVehicle(135-CharacterPreview->VehicleYaw());Stage=13;At=T;return;}
 if(Stage==13&&T>At+.6){Shot(Family+TEXT("-00-base-rear.png"));Stage=14;At=T;return;}
 if(Stage==14&&T>At+.4){CharacterPreview->RotateVehicle(-38-CharacterPreview->VehicleYaw());Stage=15;At=T;return;}
 if(Stage==15&&T>At+.6){Shot(Family+TEXT("-00-base-other-side.png"));Stage=2;At=T;return;}
 if(Stage==2&&T>At+1){const double ClickStart=FPlatformTime::Seconds();if(!Click(CRVehicleStyles::Get(Car,Skin).Name))return;
  const double Ms=(FPlatformTime::Seconds()-ClickStart)*1000.;
  UE_LOG(LogTemp,Display,TEXT("CR_STYLE_SWITCH car=%d skin=%d milliseconds=%.3f"),Car,Skin,Ms);
  Check(Ms<100.,FString::Printf(TEXT("skin %d switches without blocking load"),Skin));
  Stage=3;At=T;Yaw=CharacterPreview->VehicleYaw();return;}
 if(Stage==3&&CharacterPreview->VehicleStyleReady()){
  UE_LOG(LogTemp,Display,TEXT("CR_STYLE_PRESENT car=%d skin=%d next_ready_ms=%.2f"),Car,Skin,(T-At)*1000.);
  Stage=30;
 }
 if((Stage==30||Stage==3)&&T>At+2.0){
  if(!CharacterPreview->VehicleStyleReady()&&T<At+20)return;
  Check(CharacterPreview->VehicleStyleReady()&&CharacterPreview->GetVehicleStyle()==Skin,FString::Printf(TEXT("skin %d material and shader ready"),Skin));
  auto B=ButtonIn(Menu.ToSharedRef(),TEXT("Стиль недоступен"));Check(B.IsValid()&&!B->IsEnabled(),FString::Printf(TEXT("skin %d apply disabled"),Skin));
  ApplyVehicleStyle();Check(MenuPage==EMenuPage::VehicleStyle,FString::Printf(TEXT("skin %d direct apply rejected"),Skin));
  bool Same=true;const auto& Parts=CharacterPreview->GetVehiclePieces();
  for(int32 I=0;I<Parts.Num();++I){Same &= Parts[I]->GetStaticMesh()==Meshes[I]&&Parts[I]->GetRelativeTransform().Equals(Transforms[I]);
   Same &= Parts[I]->GetMaterial(1)==Parts[I]->GetStaticMesh()->GetMaterial(1);
   auto* MID=Cast<UMaterialInstanceDynamic>(Parts[I]->GetMaterial(0));float V=-1;if(MID)MID->GetScalarParameterValue(TEXT("Skin"),V);Same &= FMath::IsNearlyEqual(V,float(Skin));
   Same &= MID&&MID->GetMaterial()->GetPathName()==CRVehicleStyles::MaterialPath(Car);
  }
  Check(Same,FString::Printf(TEXT("skin %d mesh transforms and interior unchanged, all paint slots updated"),Skin));
  Check(FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw,CharacterPreview->VehicleYaw()))<.1f,TEXT("locked style preview remains parked"));
  CharacterPreview->RotateVehicle(38-CharacterPreview->VehicleYaw());Stage=4;At=T;return;
 }
 if(Stage==4&&T>At+.6){Shot(FString::Printf(TEXT("%s-%02d-style.png"),*Family,Skin));Stage=41;At=T;return;}
 if(Stage==41&&T>At+.4){CharacterPreview->RotateVehicle(135-CharacterPreview->VehicleYaw());Stage=42;At=T;return;}
 if(Stage==42&&T>At+.6){Shot(FString::Printf(TEXT("%s-%02d-rear.png"),*Family,Skin));Stage=43;At=T;return;}
 if(Stage==43&&T>At+.4){CharacterPreview->RotateVehicle(-38-CharacterPreview->VehicleYaw());Stage=44;At=T;return;}
 if(Stage==44&&T>At+.6){Shot(FString::Printf(TEXT("%s-%02d-other-side.png"),*Family,Skin));Stage=45;At=T;return;}
 if(Stage==45&&T>At+.4){++Skin;Stage=Skin<CRVehicleStyles::CountFor(Car)?2:5;At=T;return;}
 if(Stage==5&&T>At+1){
  const float Before=CharacterPreview->VehicleYaw();CharacterPreview->RotateVehicle(30);
  Check(FMath::Abs(FMath::FindDeltaAngleDegrees(Before,CharacterPreview->VehicleYaw())-30)<.01,TEXT("manual orbit on locked preview"));
  ToggleMenu();Check(MenuPage==EMenuPage::Vehicle&&CharacterPreview->GetVehicleStyle()==0,TEXT("Escape cancels preview"));
  bool Original=true;for(auto P:CharacterPreview->GetVehiclePieces())Original &= P->GetMaterial(0)==P->GetStaticMesh()->GetMaterial(0);
  Check(Original,TEXT("all base material references restored"));
  OpenVehicleStyles();PreviewStyle(4);SetMenuPage(EMenuPage::Settings);
  Check(CharacterPreview->GetVehicleStyle()==0&&!CharacterPreview->AnyModelVisible(),TEXT("navigation cancels preview and hides model"));
  SetMenuPage(EMenuPage::Vehicle);
  if(SingleCar>=0&&FParse::Param(FCommandLine::Get(),TEXT("CRPreviewOnly"))){End();return;}
  if(SingleCar<0&&CarIndex+1<UE_ARRAY_COUNT(Cars)){++CarIndex;Skin=1;ChooseVehicle(Cars[CarIndex]);Stage=1;At=T;return;}
  ChooseVehicle(0);Stage=6;At=T;return;
 }
 if(Stage==6&&T>At+1&&CharacterPreview->VehicleReady()){
  Check(SelectedVehicle==Car,TEXT("retired Nitro selection rejected"));
  Check(CharacterPreview->GetVehicleStyle()==0 && MenuPage==EMenuPage::Vehicle,TEXT("retired selection preserves base preview"));
  ChooseVehicle(Car);Stage=7;At=T;return;
 }
 if(Stage==7&&T>At+.7&&CharacterPreview->VehicleReady()){
  OpenVehicleStyles();PreviewStyle(2);PreviewStyle(999);Check(PreviewVehicleStyle==2,TEXT("invalid preview leaves selection intact"));
  PreviewStyle(0);if(!Click(TEXT("Оставить базовый стиль")))return;
  Check(MenuPage==EMenuPage::Vehicle,TEXT("available base can be confirmed"));
  OpenVehicleStyles();PreviewStyle(6);SetMenuPage(EMenuPage::Vehicle);PendingPlayMode=0;
  Stage=75;At=T;return;
 }
 if(Stage==75&&CharacterPreview&&CharacterPreview->VehicleReady()){
  ConfirmVehicle();
  if(!Check(MenuPage==EMenuPage::Preparation&&PendingPlayMode==0&&SelectedVehicle==Car&&CharacterPreview->GetVehicleStyle()==0&&
       !ActorHasTag(TEXT("CR_Loading")),TEXT("vehicle opens preparation without equipping preview")))return;
  if(!Click(TEXT("Сменить пилота")))return;
  if(!Check(MenuPage==EMenuPage::Character&&CharacterPreview->GetVehicleStyle()==0,TEXT("pilot selection does not equip preview")))return;
  if(FParse::Param(FCommandLine::Get(),TEXT("CRStylesVisualOnly"))){End();return;}
  Stage=8;At=T;return;
 }
 if(Stage==8&&T>At+2&&MenuPage==EMenuPage::Character){
  DraftCharacterSelection=CRCharacters::MirageSelection;
  ConfirmCharacter();
  if(!Check(MenuPage==EMenuPage::Preparation&&PendingPlayMode==0&&SelectedCharacter==CRCharacters::MirageSelection&&
       SelectedVehicle==Car&&!ActorHasTag(TEXT("CR_Loading")),TEXT("pilot returns to preparation with chosen car")))return;
  if(!Click(TEXT("Начать матч")))return;
  Stage=9;At=T;return;
 }
 if(Stage==9&&!bMenuMap&&T>At+5){
  auto* D=Cast<ACRDriver>(GetPawn());if(!D||!D->Vehicle)return;
  Check(int32(D->Vehicle->Kind)==Car&&D->ColorIndex==CRCharacters::MirageSelection,TEXT("match starts in selected vehicle with confirmed pilot"));
  TArray<UStaticMeshComponent*> Parts;D->Vehicle->GetComponents(Parts);bool Original=true;int Painted=0;
  for(auto P:Parts)if(P&&P->GetStaticMesh())for(int I=0;I<P->GetNumMaterials();++I)if(auto* M=P->GetMaterial(I)){
   Original &= !M->GetMaterial()->GetPathName().Contains(TEXT("/Vehicles/Cosmetics/"));
   if(CRVehicleStyles::IsOriginalMaterial(Car,M->GetMaterial()->GetPathName()))++Painted;
  }
  Check(Original&&Painted>=5,TEXT("actual match uses base paint, locked skin cannot leak"));Shot(Family+TEXT("-08-match-base.png"));Stage=10;At=T;return;
 }
 if(Stage==10&&T>At+1)End();
#endif
}
