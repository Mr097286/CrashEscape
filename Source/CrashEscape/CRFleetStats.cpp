#include "CRGame.h"
#include "CRDriveProfiles.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Styling/CoreStyle.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

TSharedRef<SWidget> ACRController::BuildFleetStats()
{
    const TWeakObjectPtr<ACRController> Weak(this);
    const FLinearColor Ink(.018,.027,.038,.99),Cream(.94,.93,.88),Muted(.62,.68,.73),Accent(.72,.30,.39);
    auto Label=[&](const FString& Text,int Size,FLinearColor Color){return SNew(STextBlock).Text(FText::FromString(Text)).Font(FCoreStyle::GetDefaultFontStyle("Regular",Size)).ColorAndOpacity(Color);};
    auto Rows=SNew(SVerticalBox);
    auto Row=[&](TArray<FString> Cells,bool Header,int Index)
    {
        auto Line=SNew(SHorizontalBox);const float Widths[]={340,190,190,155,155,215,135};
        for(int I=0;I<Cells.Num();++I)Line->AddSlot().AutoWidth()[SNew(SBox).WidthOverride(Widths[I])[Label(Cells[I],Header?16:18,Header?Muted:Cream)]];
        Rows->AddSlot().AutoHeight()[SNew(SBorder).Padding(FMargin(16,6)).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(Header?FLinearColor(.075,.095,.12):Index%2?FLinearColor(.033,.044,.059):Ink)[Line]];
    };
    Row({TEXT("МАШИНА"),TEXT("СКОРОСТЬ, ДО"),TEXT("ПРОЧНОСТЬ"),TEXT("РАЗГОН"),TEXT("ТОРМОЗА"),TEXT("МАНЁВРЕННОСТЬ"),TEXT("МАССА")},true,0);
    for(int I=0;I<=int(ECRVehicleKind::Muscle);++I)
    {
        const auto K=ECRVehicleKind(I);const auto& P=CRDriveProfiles::Get(K);
        Row({CRDriveProfiles::Name(K),FString::Printf(TEXT("%.0f км/ч"),P.MaxKmh),FString::Printf(TEXT("%.0f HP"),P.Durability),FString::Printf(TEXT("%d / 10"),CRDriveProfiles::AccelerationRating(K)),FString::Printf(TEXT("%d / 10"),CRDriveProfiles::BrakeRating(K)),FString::Printf(TEXT("%d / 10"),CRDriveProfiles::HandlingRating(K)),FString::Printf(TEXT("%.0f кг"),P.Mass)},false,I);
    }
    return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(0,0,0,.8)).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(1510).HeightOverride(930)
            [SNew(SBorder).Padding(36).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(Ink)
                [SNew(SVerticalBox)
                    +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)[Label(TEXT("ХАРАКТЕРИСТИКИ ТРАНСПОРТА"),30,Cream)]
                    +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,20)[Label(TEXT("14 машин · выбирай скорость, манёвренность или прочность"),18,Muted)]
                    +SVerticalBox::Slot().AutoHeight()[Rows]
                    +SVerticalBox::Slot().AutoHeight().Padding(0,18,0,12)[Label(TEXT("Шкалы 1–10 сравнивают настройки машин. Скорость указана без усилений;\nпокрытие, склон и повреждения влияют на результат."),16,Muted)]
                    +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)[SNew(SButton).ContentPadding(FMargin(22,10))
                        .OnClicked_Lambda([Weak](){if(Weak.IsValid())Weak->bShowFleetStats=false;return FReply::Handled();})[Label(TEXT("Вернуться в гараж"),19,Accent)]]]]]];
}

void CRFleetStatsQA(ACRController* PC,TSharedPtr<SWidget> Menu)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRFleetStatsQA")))return;
    static int Stage=0;const float Now=PC->GetWorld()->GetTimeSeconds();
    auto Fail=[](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_FLEET_STATS_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    TFunction<TSharedPtr<SButton>(const TSharedRef<SWidget>&,const FString&)> Button;
    TFunction<FString(const TSharedRef<SWidget>&)> Text;
    Text=[&](const TSharedRef<SWidget>& W){if(W->GetTypeAsString()==TEXT("STextBlock"))return StaticCastSharedRef<STextBlock>(W)->GetText().ToString();FString Out;auto* C=W->GetChildren();for(int I=0;I<C->Num();++I)Out+=Text(C->GetChildAt(I));return Out;};
    Button=[&](const TSharedRef<SWidget>& W,const FString& Label)->TSharedPtr<SButton>{if(W->GetTypeAsString()==TEXT("SButton")&&Text(W)==Label)return StaticCastSharedRef<SButton>(W);auto* C=W->GetChildren();for(int I=0;I<C->Num();++I)if(auto Found=Button(C->GetChildAt(I),Label))return Found;return nullptr;};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),Name),true,false);};
    if(Stage==0&&Now>5&&PC->bMenuMap&&Menu.IsValid()){Shot(TEXT("fleet-garage.png"));Stage=1;}
    if(Stage==1&&Now>6)
    {
        auto B=Button(Menu.ToSharedRef(),TEXT("Характеристики всех машин"));if(!B){Fail(TEXT("Missing comparison button"));return;}B->SimulateClick();Stage=2;
    }
    if(Stage==2&&Now>8)
    {
        if(!PC->bShowFleetStats){Fail(TEXT("Comparison did not open"));return;}
        const FString All=Text(Menu.ToSharedRef());for(int K=0;K<=int(ECRVehicleKind::Muscle);++K)if(!All.Contains(CRDriveProfiles::Name(ECRVehicleKind(K)))){Fail(TEXT("Missing vehicle row"));return;}
        auto Close=Button(Menu.ToSharedRef(),TEXT("Вернуться в гараж"));if(!Close){Fail(TEXT("Missing close button"));return;}
        const auto& G=Close->GetCachedGeometry();const auto& Root=Menu->GetCachedGeometry();
        if(G.LocalToAbsolute(G.GetLocalSize()).Y>Root.LocalToAbsolute(Root.GetLocalSize()).Y-8){Fail(TEXT("Comparison overflows viewport"));return;}
        Shot(TEXT("fleet-statistics.png"));Stage=3;
    }
    if(Stage==3&&Now>9)
    {
        auto B=Button(Menu.ToSharedRef(),TEXT("Вернуться в гараж"));if(!B){Fail(TEXT("Missing close button"));return;}B->SimulateClick();if(PC->bShowFleetStats){Fail(TEXT("Close did not work"));return;}
        PC->bShowFleetStats=true;PC->ToggleMenu();if(PC->bShowFleetStats){Fail(TEXT("Escape did not close comparison"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_FLEET_STATS_OK 14 rows; open, close, Escape"));Stage=4;FPlatformMisc::RequestExitWithStatus(false,0);
    }
    if(Now>35)Fail(TEXT("Timeout"));
#endif
}
