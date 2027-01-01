#include "CRFoundryGameMode.h"
#include "CRFoundryRace.h"
#include "CRTrackFork.h"
#include "../CRMenuPreferences.h"
#include "CRFoundryRoad.h"
#include "CRFoundryProgress.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "CanvasItem.h"
#include "Engine/Font.h"
#include "Styling/CoreStyle.h"
#include "Engine/World.h"

int32 ACRFoundryHUD::ActionAt(float X,float Y)const
{
    for(int32 I=0;I<Actions.Num();I++)if(Actions[I].IsInside(FVector2D(X,Y)))return I;
    return INDEX_NONE;
}
void ACRFoundryHUD::DrawHUD()
{
    auto* PC=Cast<ACRFoundryController>(PlayerOwner);
    if(!Canvas||!PC||!GEngine)return;
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("CRFoundryQA"))&&(FParse::Param(FCommandLine::Get(),TEXT("CRCourseViews"))||FParse::Param(FCommandLine::Get(),TEXT("CRCleanHUD"))))return;
#endif
    auto* R=PC->GetRace();if(!R)return;
    auto* V=R->PlayerCar();
    const auto& Track=R->Track;
    const auto* Keys=CRPresentation::Current().RaceKeys;
    const FString TrackName=Track.Polar?TEXT("Полярный порт"):Track.River?TEXT("Речной разлом"):TEXT("Литейный перевал");
    const float S=FMath::Max(.25f,FMath::Min(Canvas->SizeX/1280.f,Canvas->SizeY/720.f));
    const float W=Canvas->SizeX/S,H=Canvas->SizeY/S,X=W*.5f;
    const FLinearColor Ink(.008f,.009f,.023f,.91f),Cream(1,.936f,.777f),Gold(1.f,.698f,.04f),Muted(.60f,.66f,.78f),Ice(.14f,.8f,1.f),Hot(1,.205f,.09f);
    const UFont* Face=GEngine->GetLargeFont();
    if(!Face)Face=GEngine->GetMediumFont();
    if(!Face)return;
    auto Label=[&](const FString& Value,float PX,float PY,float Size,FLinearColor Color,float Anchor=0.f)
    {
        // Render at the viewport's pixel size. Scaling the engine bitmap font blurs the digits.
        const auto Font=FCoreStyle::GetDefaultFontStyle(Size>25?TEXT("Bold"):TEXT("Regular"),FMath::Max(7,FMath::RoundToInt(Size*S*.574f)));
        struct FLabelItem final: FCanvasTextItem
        {
            using FCanvasTextItem::FCanvasTextItem;
            using FCanvasTextItem::GetTextSize;
        };
        FLabelItem Item(FVector2D(PX*S,PY*S),FText::FromString(Value),Face,Color);
        // Canvas still consults UFont for the cache type, even with a Slate size override.
        Item.SlateFontInfo=Font;
        if(Anchor>0.f)Item.Position.X-=Anchor*Item.GetTextSize(1.f).X;
        Item.Position.X=FMath::RoundToDouble(Item.Position.X);
        Item.Position.Y=FMath::RoundToDouble(Item.Position.Y);
        Canvas->DrawItem(Item);
    };
    auto Box=[&](float PX,float PY,float Width,float Height,FLinearColor Color){DrawRect(Color,PX*S,PY*S,Width*S,Height*S);};
    Actions.Reset();
    if(PC->bRacePaused||PC->bResults)
    {
        const bool Fin=PC->bResults;const float Top=H*.5f-157;
        Box(0,0,W,H,{.004f,.005f,.017f,.62f});Box(X-296,Top,592,314,Ink);Box(X-296,Top,592,5,Gold);
        Label(Fin?FString::Printf(TEXT("%s   /   %d МЕСТО"),R->bKnockedOut?TEXT("ВЫБЫЛ"):TEXT("ФИНИШ"),R->Place):FString(TEXT("ПАУЗА")),X,Top+32,45,Gold,.5f);
        Label(FString::Printf(TEXT("%s    •    Круг %d / %d    •    %d:%05.2f"),*TrackName,R->Lap,R->TotalLaps,int32(R->Elapsed)/60,FMath::Fmod(R->Elapsed,60.f)),X,Top+94,22,Cream,.5f);
        if(Fin)Label(FString::Printf(TEXT("+%d очков за заезд      Баланс  %d"),R->Reward,CRFoundryProgress::Balance()),X,Top+143,26,Ice,.5f);
        else{
            Label(TEXT("Стрелки   Руль и педали     Пробел   Ручник     T   Возврат"),X,Top+139,20,Muted,.5f);
            Label(FString::Printf(TEXT("%s / %s  Сферы    %s  Крюк    J / L  Обзор    %s / R3  Назад"),*Keys[0].GetDisplayName().ToString(),*Keys[1].GetDisplayName().ToString(),*Keys[2].GetDisplayName().ToString(),*Keys[3].GetDisplayName().ToString()),X,Top+168,18,Muted,.5f);
        }
        float MX=0,MY=0;PC->GetMousePosition(MX,MY);
        for(int32 I=0;I<2;I++){
            float L=X-264+I*274;
            const FBox2D Rect(FVector2D(L*S,(Top+216)*S),FVector2D((L+254)*S,(Top+276)*S));
            Actions.Add(Rect);
            const bool Hover=Rect.IsInside(FVector2D(MX,MY));
            Box(L,Top+216,254,60,I?(Hover?Muted:FLinearColor(.07f,.077f,.12f)):(Hover?Cream:Gold));
            Label(I?TEXT("В меню   [M]"):(Fin?TEXT("Ещё заезд   [Enter]"):TEXT("Продолжить   [P]")),L+127,Top+233,24,I&&!Hover?Cream:Ink,.5f);
        }
        return;
    }
    Box(24,22,342,72,Ink);Box(24,22,5,72,Gold);
    Label(FString::FromInt(R->Place),44,32,49,Gold);
    Label(FString::Printf(TEXT("/ %d"),R->RemainingCars),104,55,20,Cream);
    Label(Track.Polar?TEXT("ОТСЕЧКА"):TEXT("КРУГ"),174,29,15,Gold);
    Label(FString::Printf(TEXT("%d / %d"),R->Lap,R->TotalLaps),174,49,30,Cream);
    Label(TEXT("ВРЕМЯ"),247,29,15,Gold);
    Label(FString::Printf(TEXT("%d:%04.1f"),int32(R->Elapsed)/60,FMath::Fmod(R->Elapsed,60.f)),247,49,30,Cream);
    Box(W-282,22,258,42,Ink);Label(TrackName.ToUpper(),W-265,32,20,Cream);Label(TEXT("P  II"),W-42,32,20,Gold,1);
    Box(0,0,W*FMath::Clamp(float(R->PlayerDistance/(R->TotalLaps*Track.Length())),0.f,1.f),4,Gold);
    if(R->RemainingCountdown>0||R->Elapsed<.6f){
        const FString Message=R->bReady?(R->RemainingCountdown>0?FString::FromInt(FMath::CeilToInt(R->RemainingCountdown)):FString(TEXT("ГАЗ!"))):R->Hint;
        Box(X-83,121,166,87,Ink);Label(Message,X,129,66,Gold,.5f);
        Box(X-324,226,648,42,Ink);Label(TEXT("Стрелки   Газ, тормоз и руль       Пробел   Ручник       T   Возврат"),X,236,18,Cream,.5f);
    }else{
        const FString& Message=R->PortWarning.IsEmpty()?R->Hint:R->PortWarning;
        if(!Message.IsEmpty())
        {
            const float HintY=R->FuseSlot<0&&W>=1260.f?27.f:100.f;
            Box(X-255,HintY,510,40,Ink);
            Label(Message,X,HintY+9,20,R->PortWarning.IsEmpty()?Cream:Gold,.5f);
        }
        if(R->FuseSlot>=0)
        {
            const bool Mine=R->FuseSlot==CRFoundryRules::Human;
            Box(X-204,23,408,49,Ink);
            Box(X-204,68,408*R->FuseLeft/8.f,4,Hot);
            Label(FString::Printf(TEXT("%s   •   %.1f с"),Mine?TEXT("ПЕРЕДАЙ ФИТИЛЬ"):TEXT("ДО ВЗРЫВА"),R->FuseLeft),X,33,23,Mine?Hot:Gold,.5f);
        }
        if(R->BlinkAtTime+.34f>R->Elapsed)
        {
            const float Part=FMath::Clamp((R->Elapsed-R->BlinkAtTime)/.34f,0.f,1.f);
            for(int I=0;I<24;I++)
            {
                const FLinearColor Tint(.54f,.22f,1.f,(1.f-Part)*(24-I)*.021f);
                Box(I*5,0,5,H,Tint);Box(W-I*5-5,0,5,H,Tint);
            }
        }
    }
    if(V){
        const float Hp=FMath::Clamp(V->Health/FMath::Max(V->MaxHealth(),1.f),0.f,1.f);
        Box(W-216,H-111,192,87,Ink);
        Label(FString::Printf(TEXT("ПРОЧНОСТЬ    %d"),FMath::Max(0,FMath::RoundToInt(V->Health))),W-120,H-46,14,Hp>.35f?Cream:Hot,.5f);
        Label(FString::FromInt(FMath::RoundToInt(V->GetVelocity().Size2D()*.036)),W-97,H-108,48,Cream,1);
        Label(TEXT("км/ч"),W-40,H-86,21,Gold,1);
        Box(W-199,H-54,158,8,FLinearColor(.08f,.09f,.13f));Box(W-199,H-54,158*Hp,8,Hp>.35f?Ice:Hot);
        if(V->DraftStrength>.17f){
            Box(W-216,H-149,192,32,Ink);
            Label(TEXT("ВОЗДУШНЫЙ МЕШОК"),W-120,H-143,18,Ice,.5f);
        }
    }
    const FLinearColor Colors[]={Ice,Gold,FLinearColor(1.f,.43f,.12f),FLinearColor(.6f,.37f,1.f),FLinearColor(.12f,.95f,.48f)};
    static_assert(UE_ARRAY_COUNT(Colors)==CRFoundryRules::Skills);
    for(int32 I=0;I<2;I++){
        const float L=X-235+I*165;
        const int32 K=R->Held(I);
        const auto Tone=K>=0?Colors[K]:Muted;
        Box(L,H-82,157,58,Ink);Box(L,H-28,157,4,K>=0?Tone:Muted*.3f);
        Box(L+9,H-68,27,28,Tone);
        Label(Keys[I].GetDisplayName(false).ToString(),L+22,H-66,Keys[I].GetDisplayName(false).ToString().Len()>1?13:21,Ink,.5f);
        Label(K>=0?FString(CRFoundryRules::Abilities[K]):FString(TEXT("Свободно")),L+44,H-65,19,K>=0?Cream:Muted);
    }
    Box(X+95,H-82,140,58,Ink);Box(X+95,H-28,140,4,R->HasHook()?Ice:Muted*.3f);
    Label(Keys[2].GetDisplayName(false).ToString(),X+118,H-68,Keys[2].GetDisplayName(false).ToString().Len()>1?13:24,R->HasHook()?Ice:Muted,.5f);
    Label(R->HookLabel(),X+144,H-65,18,R->HasHook()?Cream:Muted);
    FString Active;
    for(int32 K=0;K<2;++K)if(R->AbilitySeconds(K)>0)
        Active+=FString::Printf(TEXT("  %s %.1f с  "),CRFoundryRules::Abilities[K],R->AbilitySeconds(K));
    if(V&&V->Driver&&V->OilUntil>V->Driver->Time())Active+=TEXT("  Занос");
    if(!Active.IsEmpty()){Box(X-235,H-119,470,29,Ink);Label(Active,X,H-115,17,Cream,.5f);}
    auto Map=[&](const FVector& A){return Track.Polar?FVector2D((134+A.X*.004)*S,(H-92-A.Y*.004)*S):Track.River?FVector2D((134-A.X*.00212)*S,(H-104-A.Y*.00186)*S):FVector2D((134+A.Y*.003)*S,(H-95-A.X*.003)*S);};
    Box(24,H-174,221,150,FLinearColor(.007f,.009f,.021f,.64f));
    for(int32 I=0;I<150;++I){
        auto A=Map(Track.Point(Track.Length()*I/150.));
        auto B=Map(Track.Point(Track.Length()*(I+1)/150.));
        DrawLine(A.X,A.Y,B.X,B.Y,Cream,3*S);
    }
    for(int32 I=0;I<300;++I)
    {
        const double T=I/300.,Course=Track.Length();
        const double Sign=CRTrackFork::Opening(Track.Polar,Track.River,T+.5/300.,Course);
        if(!Sign)continue;
        const auto Branch=CRTrackFork::Path(Track.River,T>.5?1:0,Course);
        auto Spur=[&](double At){
            const double Station=At*Course-Branch.Start;
            const double StartCM=-CRTrackFork::Lead(Track.River,Sign);
            const double EndCM=-CRTrackFork::Tail(Track.River,Sign);
            const double Shift=Track.Polar?CRTrackFork::IceWidth(At):
                1840.*FMath::SmoothStep(StartCM,4900.,Station)*FMath::SmoothStep(EndCM,6000.,Branch.Span-Station)+
                (Track.River?CRTrackFork::Separation(Station,Branch.Span):0.);
            return Map(Track.Point(At*Course,Sign*Shift));
        };
        const auto Start=Spur(T),End=Spur(T+1./300.);
        DrawLine(Start.X,Start.Y,End.X,End.Y,Gold,1.8f*S);
    }
    TArray<FVector> Field;R->GetRacerLocations(Field);
    for(const FVector& A:Field){auto B=Map(A);DrawRect(Hot,B.X-2.5*S,B.Y-2.5*S,5*S,5*S);}
    if(V){auto A=Map(V->GetActorLocation());DrawRect(Ink,A.X-7*S,A.Y-7*S,14*S,14*S);DrawRect(Gold,A.X-5*S,A.Y-5*S,10*S,10*S);}
}