#include "CRGame.h"
#include "CRMenuArena.h"
#include "CRTrio.h"
#include "Kismet/GameplayStatics.h"
#include "CRBotLearning.h"
#include "CRMatchRoster.h"
#include "CRCharacters.h"
#include "CRConceptMainMenu.h"
#include "CRConceptMenuArt.h"
#include "CRDriveProfiles.h"
#include "CRMovingFleetData.h"
#include "CRRoundReplay.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "Misc/ConfigCacheIni.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

namespace
{
    const FLinearColor ResultCyan(.08f,.85f,.90f);
    const FLinearColor ResultPanel(.022f,.015f,.019f,.96f);

    TSharedRef<STextBlock> ResultLabel(const FString& Text,int32 Size,FLinearColor Color=CRConceptMainMenu::Cream)
    {
        return SNew(STextBlock).Text(FText::FromString(Text)).Font(CRConceptMainMenu::DisplayFont(Size))
            .ColorAndOpacity(Color).OverflowPolicy(ETextOverflowPolicy::Ellipsis);
    }

    TSharedRef<SWidget> ResultBand(TSharedRef<SWidget> Content,FLinearColor Fill)
    {
        return SNew(SOverlay)
            +SOverlay::Slot()[SNew(SCRConceptPlate).Fill(Fill)]
            +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)[Content];
    }

    TSharedRef<SWidget> ResultCells(TSharedRef<SWidget> Place,TSharedRef<SWidget> Name,TSharedRef<SWidget> Car)
    {
        return SNew(SHorizontalBox)
            +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(112)[Place]]
            +SHorizontalBox::Slot().FillWidth(1.1f).VAlign(VAlign_Center).Padding(0,0,14,0)[Name]
            +SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[Car];
    }
}

void ACRController::SetCameraShakeAmount(float Value)
{
    CameraShakeAmount=FMath::Clamp(Value,0.f,1.f);
    GConfig->SetFloat(TEXT("CrashEscape.Camera"),TEXT("ImpactShake"),CameraShakeAmount,GGameUserSettingsIni);GConfig->Flush(false,GGameUserSettingsIni);
}
void ACRController::AddImpactKick(float Strength){ContactCamera.Add(Strength,FVector::ForwardVector);}
void ACRController::AddContactKick(const FVector& Point,float Strength)
{
    auto* D=Cast<ACRDriver>(GetPawn());if(!D||!D->Vehicle)return;
    const FVector From=(Point-D->Vehicle->GetActorLocation()).GetSafeNormal2D();
    ContactCamera.Add(Strength,FRotator(0,ChaseYaw,0).UnrotateVector(From));
}
void ACRGameMode::FinishRound()
{
    if(auto* Memory=GetWorld()->GetSubsystem<UCRBotLearning>())Memory->Flush();
    auto* State=GetGameState<ACRGameState>();if(!State||State->bOver)return;
    State->UpdateMatchRoster();
    TMap<int32,float> EliminationTimes;
    ACRDriver* Winner=nullptr;ACRDriver* Traveller=nullptr;ACRDriver* Jumper=nullptr;ACRDriver* Troublemaker=nullptr;int32 Alive=0;
    for(TActorIterator<ACRDriver> It(GetWorld());It;++It)if(!It->IsA<ACRMonkey>())
    {
        if(!It->bDead&&It->GetController()){++Alive;Winner=*It;}
        if(!Traveller||It->VehiclesUsed>Traveller->VehiclesUsed)Traveller=*It;
        if(!Jumper||It->LongestJump>Jumper->LongestJump)Jumper=*It;
        if(!Troublemaker||It->TreesAwakened>Troublemaker->TreesAwakened)Troublemaker=*It;
        EliminationTimes.Add(It->MinimapId,!It->bDead&&It->GetController()?TNumericLimits<float>::Max():It->EliminatedAt);
    }
    State->MatchRoster.Sort([&EliminationTimes](const FCRMatchParticipant& A,const FCRMatchParticipant& B)
    {
        const float TimeA=EliminationTimes.FindRef(A.Id),TimeB=EliminationTimes.FindRef(B.Id);
        return TimeA==TimeB?A.Id<B.Id:TimeA>TimeB;
    });
    for(int32 Index=0;Index<State->MatchRoster.Num();++Index)
    {
        auto& Row=State->MatchRoster[Index];
        const bool bTie=Index>0&&EliminationTimes.FindRef(Row.Id)==EliminationTimes.FindRef(State->MatchRoster[Index-1].Id);
        Row.Place=bTie?State->MatchRoster[Index-1].Place:Index+1;
    }
    State->WinnerCharacter=Alive==1&&Winner?Winner->ColorIndex:-1;
    State->Winner=State->WinnerCharacter>=0?FString::Printf(TEXT("ПОБЕДИТЕЛЬ — %s%s"),*CRMatchRoster::NameFor(Winner),Winner->bBot?TEXT(" (бот)"):TEXT("")):TEXT("РАУНД ОКОНЧЕН");
    if(Alive>1)State->Winner=FString::Printf(TEXT("НИЧЬЯ — выжили %d"),Alive);
    State->RoundHighlights=FString::Printf(TEXT("Больше всего машин: %s — %d\nДальний прыжок: %s — %.1f м"),*CRMatchRoster::NameFor(Traveller),Traveller?Traveller->VehiclesUsed:0,Jumper&&Jumper->LongestJump>0?*CRMatchRoster::NameFor(Jumper):TEXT("—"),Jumper?Jumper->LongestJump/100.f:0.f);
    if(Troublemaker&&Troublemaker->TreesAwakened>0)State->RoundHighlights+=FString::Printf(TEXT("\nПереполох в лесу: %s — %d"),*CRMatchRoster::NameFor(Troublemaker),Troublemaker->TreesAwakened);
    if(CRTrio::Active(GetWorld()))CRTrio::Score(*State);
    State->bOver=true;State->RestartAt=GetWorld()->GetTimeSeconds()+18;State->ForceNetUpdate();
}
void ACRGameMode::RestartRound()
{
    const bool bTeamMatch=CRTrio::Active(GetWorld());
    FString MatchURL=CRMenuArena::Package(CRMenuArena::Active(*GetWorld()));
    MatchURL+=bTeamMatch?TEXT("?Trio=1?Bots=5?Match=1"):TEXT("?Match=1");
    if(GetNetMode()==NM_ListenServer)MatchURL+=TEXT("?listen");
    if(bRoom)MatchURL+=TEXT("?Room=1?AutoStart=1");
    if(!bTeamMatch)MatchURL+=FString::Printf(TEXT("?Bots=%d"),Bots);
    else
    {
        const FString RoomName=UGameplayStatics::ParseOption(OptionsString,TEXT("RoomTitle"));
        if(bRoom&&!RoomName.IsEmpty())MatchURL+=TEXT("?RoomTitle=")+RoomName;
        // Never send the host's local vehicle choice to every guest on travel.
        const int32 LocalCar=UGameplayStatics::GetIntOption(OptionsString,TEXT("LoadoutCar"),INDEX_NONE);
        if(GetNetMode()==NM_Standalone&&LocalCar!=INDEX_NONE)
            MatchURL+=FString::Printf(TEXT("?LoadoutCar=%d"),LocalCar);
    }
    GetWorld()->ServerTravel(MatchURL);
}
void ACRController::RequestNextRound_Implementation()
{
    auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(State&&State->bOver&&GetWorld()->GetFirstPlayerController()==this)
        if(auto* Mode=GetWorld()->GetAuthGameMode<ACRGameMode>())Mode->RestartRound();
}
void ACRController::ShowRoundResults()
{
    if(bResultsShown||!GetWorld()->GetGameViewport())return;
    const auto* State=GetWorld()->GetGameState<ACRGameState>();if(!State||!State->bOver)return;
    HideMenu();bResultsShown=true;
    if(HUD.IsValid())GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(HUD.ToSharedRef());
    HUD.Reset();

    const TWeakObjectPtr<ACRController> Weak(this);
    const auto* Driver=Cast<ACRDriver>(GetPawn());
    const int32 OwnId=Driver?Driver->MinimapId:0;
    const auto* Own=State->MatchRoster.FindByPredicate([OwnId](const FCRMatchParticipant& Row){return Row.Id==OwnId;});
    const auto* Display=Own?Own:(State->MatchRoster.IsEmpty()?nullptr:&State->MatchRoster[0]);
    if(Display&&CRMovingFleet::IsSelectable(Display->VehicleKind))
    {
        CharacterPreview=GetWorld()->SpawnActor<ACRCharacterPreview>(FVector(0,0,-10000),FRotator::ZeroRotator);
        if(CharacterPreview)CharacterPreview->ShowVehicle(uint8(Display->VehicleKind));
    }

    const auto Canvas=SNew(SConstraintCanvas);
    const auto Place=[&Canvas](float X,float Y,float W,float H,TSharedRef<SWidget> Item)
    {
        Canvas->AddSlot().Offset(FMargin(X,Y,W,H)).Alignment(FVector2D::ZeroVector)[Item];
    };
    Place(370,22,1180,101,ResultBand(ResultLabel(TEXT("РЕЗУЛЬТАТЫ МАТЧА"),55),FLinearColor(.15f,.022f,.039f)));
    if(CharacterPreview)
        Place(475,175,960,650,SNew(SImage).Image(CharacterPreview->GetBrush()).Visibility_Lambda([Weak]()
        {
            return Weak.IsValid()&&Weak->CharacterPreview&&Weak->CharacterPreview->VehicleReady()?EVisibility::HitTestInvisible:EVisibility::Hidden;
        }));
    constexpr float PersonalX=36.f,PersonalWidth=684.f,PersonalContentX=100.f,PersonalContentWidth=556.f;
    constexpr float RankingX=1135.f,RankingWidth=740.f,RankingInset=50.f,RankingCellInset=40.f;
    constexpr float PanelY=232.f,PanelHeight=482.f,HeadingHeight=76.f;
    Place(PersonalX,PanelY,PersonalWidth,PanelHeight,SNew(SCRConceptPlate).Fill(ResultPanel));
    Place(PersonalX,PanelY,PersonalWidth,HeadingHeight,ResultBand(ResultLabel(Own?Own->Name.ToUpper():State->Winner,37),FLinearColor(.14f,.027f,.041f)));
    Place(PersonalContentX,325,PersonalContentWidth,117,ResultLabel(Own&&Own->Place>0?FString::Printf(TEXT("%d МЕСТО"),Own->Place):TEXT("РАУНД ОКОНЧЕН"),Own?68:35));
    Place(PersonalContentX,447,PersonalContentWidth,10,SNew(SCRConceptPlate).Fill(ResultCyan).Edge(FLinearColor::Transparent));
    if(Driver)
    {
        Place(PersonalContentX,498,PersonalContentWidth,61,ResultCells(ResultLabel(TEXT(""),22),ResultLabel(TEXT("МАШИНЫ"),22),ResultLabel(FString::FromInt(Driver->VehiclesUsed),29)));
        Place(PersonalContentX,569,PersonalContentWidth,61,ResultCells(ResultLabel(TEXT(""),22),ResultLabel(TEXT("ПРЫЖОК"),22),ResultLabel(FString::Printf(TEXT("%.1f м"),Driver->LongestJump/100.f),29)));
    }
    Place(PersonalContentX,653,PersonalContentWidth,40,ResultLabel(State->Winner,19,CRConceptMainMenu::Gold));

    constexpr float RankingRowX=RankingX+RankingInset,RankingRowWidth=RankingWidth-2.f*RankingInset;
    Place(RankingX,PanelY,RankingWidth,PanelHeight,SNew(SCRConceptPlate).Fill(ResultPanel));
    Place(RankingX,PanelY,RankingWidth,HeadingHeight,ResultBand(ResultLabel(TEXT("ЛУЧШИЕ ИГРОКИ"),37),FLinearColor(.14f,.027f,.041f)));
    Place(RankingRowX+RankingCellInset,318,RankingRowWidth-2.f*RankingCellInset,42,
        ResultCells(ResultLabel(TEXT("МЕСТО"),18),ResultLabel(TEXT("ИГРОК"),18),ResultLabel(TEXT("МАШИНА"),18)));
    for(int32 Index=0;Index<FMath::Min(5,State->MatchRoster.Num());++Index)
    {
        const auto& Row=State->MatchRoster[Index];
        const bool bOwn=Row.Id==OwnId;
        Place(RankingRowX,365+Index*62,RankingRowWidth,59,SNew(SOverlay)
            +SOverlay::Slot()[SNew(SCRConceptPlate).Fill(bOwn?FLinearColor(.018f,.095f,.105f,.97f):FLinearColor(.036f,.025f,.025f,.95f))
                .Edge(bOwn?ResultCyan:FLinearColor(.22f,.145f,.135f,.75f))]
            +SOverlay::Slot().Padding(RankingCellInset,0)
            [ResultCells(ResultLabel(FString::FromInt(Row.Place),28,bOwn?ResultCyan:Row.Place==1?CRConceptMainMenu::Gold:CRConceptMainMenu::Cream),
                ResultLabel(Row.Name.ToUpper(),21),ResultLabel(Row.VehicleKind!=INDEX_NONE?CRDriveProfiles::Name(ECRVehicleKind(Row.VehicleKind)):TEXT("—"),20))]);
    }

    const auto Next=CRConceptMainMenu::Action(TEXT("Ещё матч"),[Weak](){if(Weak.IsValid())Weak->RequestNextRound();},true,45);
    Next->SetEnabled(GetNetMode()!=NM_Client);
    const auto Replay=CRConceptMainMenu::Action(TEXT("Лучший таран"),[Weak]()
    {
        if(auto* PC=Weak.Get();PC&&PC->Menu.IsValid())
            if(auto* Recording=PC->GetWorld()->GetSubsystem<UCRRoundReplay>())Recording->Play(*PC,PC->Menu.ToSharedRef());
    },false,32);
    Replay->SetVisibility(TAttribute<EVisibility>::CreateLambda([Weak]()
    {
        const auto* PC=Weak.Get();
        const auto* S=PC?PC->GetWorld()->GetGameState<ACRGameState>():nullptr;
        return S&&S->RamReplay.IsReady()?EVisibility::Visible:EVisibility::Collapsed;
    }));
    Replay->SetEnabled(TAttribute<bool>::CreateLambda([Weak]()
    {
        const auto* PC=Weak.Get();
        const auto* Recording=PC?PC->GetWorld()->GetSubsystem<UCRRoundReplay>():nullptr;
        return Recording&&Recording->CanPlay(*PC);
    }));
    Place(695,784,530,77,Replay);
    Place(230,902,720,105,Next);
    Place(970,902,720,105,CRConceptMainMenu::Action(TEXT("В главное меню"),[Weak](){if(Weak.IsValid())Weak->GoToMenu();},false,42));
    Place(244,1020,710,34,SNew(STextBlock).Font(CRConceptMainMenu::DisplayFont(16)).ColorAndOpacity(CRConceptMainMenu::Cream)
        .Text_Lambda([Weak]()
        {
            const auto* S=Weak.IsValid()?Weak->GetWorld()->GetGameState<ACRGameState>():nullptr;
            return S?FText::FromString(FString::Printf(TEXT("Следующий раунд через %.0f с"),FMath::Max(0.f,S->RestartAt-S->GetServerWorldTimeSeconds()))):FText::GetEmpty();
        }));
    Menu=SNew(SOverlay)
        +SOverlay::Slot()[CRConceptMenuArt::Garage()]
        +SOverlay::Slot()[SNew(SBorder).Padding(0).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor(.027f,.012f,.018f,.36f))]
        +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(1920).HeightOverride(1080)[Canvas]]];
    GetWorld()->GetGameViewport()->AddViewportWidgetContent(Menu.ToSharedRef(),20);ApplyCameraInputMode();
}

