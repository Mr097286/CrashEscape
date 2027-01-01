#pragma once
#include "CRMenuPreferences.h"
#include "CRPosterFoley.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Rendering/DrawElements.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Widgets/SOverlay.h"
#include "Engine/Texture2D.h"
#include "UObject/StrongObjectPtr.h"
#include "Sound/SoundWave.h"
#include "Sound/SlateSound.h"

// Shared cut-corner panel. Content stays native Slate and fully interactive.
class SCRNocturneSurface : public SLeafWidget
{
public:
 SLATE_BEGIN_ARGS(SCRNocturneSurface):_Fill(FLinearColor(.012,.009,.014,.94)),_Edge(FLinearColor(.22,.10,.15,.8)),_Selected(false){}
 SLATE_ATTRIBUTE(FLinearColor,Fill) SLATE_ATTRIBUTE(FLinearColor,Edge) SLATE_ATTRIBUTE(bool,Selected) SLATE_END_ARGS()
 void Construct(const FArguments& A){Fill=A._Fill;Edge=A._Edge;Selected=A._Selected;SetCanTick(false);}
 FVector2D ComputeDesiredSize(float) const override{return FVector2D::ZeroVector;}
 int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& E,int32 L,const FWidgetStyle& Style,bool) const override
 {
  const FVector2f S(G.GetLocalSize());const float C=FMath::Min(10.f,S.Y*.16f);
  TArray<FVector2f> P={{C,1},{S.X-1,1},{S.X-1,S.Y-C},{S.X-C,S.Y-1},{1,S.Y-1},{1,C},{C,1}};
  TArray<FSlateVertex> V;TArray<SlateIndex> I;const FLinearColor F=Selected.Get()?FLinearColor(.075,.015,.033,.94):Fill.Get();
  for(int N=0;N<6;++N)V.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(),P[N],FVector2f(.5,.5),(F*Style.GetColorAndOpacityTint()).ToFColor(true)));
  for(int N=1;N<5;++N)I.Append({SlateIndex(0),SlateIndex(N),SlateIndex(N+1)});
  const auto H=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
  FSlateDrawElement::MakeCustomVerts(E,L,H,V,I,nullptr,0,0);
  FLinearColor B=Selected.Get()?CRPresentation::Current().Accent():Edge.Get();if(!Selected.Get()&&CRPresentation::Current().Theme!=0){B=CRPresentation::Current().Accent()*.4f;B.A=.8f;}
  FSlateDrawElement::MakeLines(E,L+1,G.ToPaintGeometry(),P,ESlateDrawEffect::None,B*Style.GetColorAndOpacityTint(),true,1.f);
  if(Selected.Get()){TArray<FVector2f> A={{2,10},{2,S.Y-10}};FSlateDrawElement::MakeLines(E,L+2,G.ToPaintGeometry(),A,ESlateDrawEffect::None,B,true,3.f);}
  return L+2;
 }
private:TAttribute<FLinearColor> Fill,Edge;TAttribute<bool> Selected;
};
namespace CRMenuStyle
{
 const FLinearColor Cream(.91,.84,.81),Muted(.60,.52,.55),Rose(.85,.18,.34),Line(.24,.11,.16),Health(.08,.81,.87),Durability(.95,.63,.17);
 inline TSharedRef<SWidget> Panel(TSharedRef<SWidget> Content,FMargin Padding=FMargin(14,10)){
  return SNew(SOverlay)+SOverlay::Slot()[SNew(SCRNocturneSurface).Visibility(EVisibility::HitTestInvisible)]
   +SOverlay::Slot().Padding(Padding)[Content];
 }
 // The smoke probe reads this sample. Actual playback is delayed by CRPosterFoley.
 inline const FSlateSound& HoverSound(){return CRPosterFoley::HoverSample();}
 inline const FButtonStyle& Flat(){static const FButtonStyle S=FButtonStyle().SetNormal(FSlateColorBrush(FLinearColor(0,0,0,0))).SetHovered(FSlateColorBrush(FLinearColor(.10,.035,.06,.65))).SetPressed(FSlateColorBrush(FLinearColor(.16,.04,.075,.8))).SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));return S;}
 inline const FButtonStyle& Outline(){static const FButtonStyle S=FButtonStyle(Flat()).SetNormal(FSlateRoundedBoxBrush(FLinearColor(.015,.006,.012,.55),0.f,Line,1.f)).SetHovered(FSlateRoundedBoxBrush(FLinearColor(.08,.02,.04),0.f,Rose,1.f));return S;}
 inline const FSliderStyle& SliderStyle(){static const FSliderStyle S=[](){auto V=FCoreStyle::Get().GetWidgetStyle<FSliderStyle>("Slider");FSlateColorBrush B(FLinearColor::White);B.ImageSize=FVector2D(1,4);FSlateRoundedBoxBrush H(FLinearColor::White,3.f);H.ImageSize=FVector2D(10,16);V.SetNormalBarImage(B).SetHoveredBarImage(B).SetNormalThumbImage(H).SetHoveredThumbImage(H).SetBarThickness(4);return V;}();return S;}
 inline TSharedRef<STextBlock> Text(const TCHAR* V,int Size=21,FLinearColor C=Cream){return SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",Size)).ColorAndOpacity(C).AutoWrapText(true).Text(FText::FromString(V));}
 inline TSharedRef<SWidget> Button(const TCHAR* V,TFunction<void()> Action,bool Bordered=false,int Size=21)
 {
  auto Label=Text(V,Size);Label->SetAutoWrapText(false);
  auto B=SNew(SButton).ButtonStyle(Bordered?&Outline():&Flat()).HAlign(HAlign_Left).VAlign(VAlign_Center).ContentPadding(FMargin(14,5))
   .OnPressed_Static(&CRPosterFoley::CancelHover)
   .OnClicked_Lambda([Action=MoveTemp(Action)](){CRPosterFoley::Press();Action();return FReply::Handled();})[Label];
  CRPosterFoley::BindHover(B);
  return B;
 }
}
// Native Slate background: gradients and restrained diagonal graphics, no vehicle baked into the image.
class SCRNocturneBackdrop:public SLeafWidget
{
public:
 SLATE_BEGIN_ARGS(SCRNocturneBackdrop):_Overlay(false){} SLATE_ARGUMENT(bool,Overlay) SLATE_END_ARGS()
 void Construct(const FArguments& A){bOverlay=A._Overlay;SetCanTick(false);if(!bOverlay){Backdrop.Reset(LoadObject<UTexture2D>(nullptr,TEXT("/Game/UI/T_NocturneBackdrop.T_NocturneBackdrop")));BackdropBrush.SetResourceObject(Backdrop.Get());BackdropBrush.ImageSize=FVector2D(1920,1080);BackdropBrush.DrawAs=ESlateBrushDrawType::Image;}}
 FVector2D ComputeDesiredSize(float) const override{return FVector2D(1920,1080);}
 int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& E,int32 L,const FWidgetStyle&,bool) const override{
  if(Backdrop.IsValid()){FSlateDrawElement::MakeBox(E,L,G.ToPaintGeometry(),&BackdropBrush);return L;}
  if(bOverlay)return L;
  const FVector2f S(G.GetLocalSize());const auto H=FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
  TArray<FSlateVertex> V;TArray<SlateIndex> I;
  auto P=[&](float X,float Y,FLinearColor C){return FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(),FVector2f(X*S.X/1920,Y*S.Y/1080),FVector2f(.5,.5),C.ToFColor(true));};
  if(!bOverlay){FSlateDrawElement::MakeBox(E,L,G.ToPaintGeometry(),FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,FLinearColor(.006,.004,.007));
   // Soft plum glow behind the content and a low reflective horizon.
   for(int K=0;K<2;++K){V.Reset();I.Reset();const float X=K?1380:960,Y=K?360:770,RX=K?650:1100,RY=K?500:380;
    V.Add(P(X,Y,FLinearColor(.16,.035,.065,K?.16f:.30f)));for(int J=0;J<=80;++J){const float A=J*2*PI/80;V.Add(P(X+FMath::Cos(A)*RX,Y+FMath::Sin(A)*RY,FLinearColor(.04,.006,.016,0)));if(J)I.Append({SlateIndex(0),SlateIndex(J),SlateIndex(J+1)});}FSlateDrawElement::MakeCustomVerts(E,L+1,H,V,I,nullptr,0,0);}
  }
  for(int K=0;K<3;++K){V.Reset();I={0,1,2,0,2,3};float X=1070+K*150;FLinearColor C(.20,.03,.07,bOverlay?.055f:.13f);V.Add(P(X,0,C));V.Add(P(X+100,0,C));C.A=0;V.Add(P(X-650,960,C));V.Add(P(X-750,960,C));FSlateDrawElement::MakeCustomVerts(E,L+2,H,V,I,nullptr,0,0);}
  return L+2;
 }
private:bool bOverlay=false;TStrongObjectPtr<UTexture2D> Backdrop;FSlateBrush BackdropBrush;
};
