#include "CRTrioHUD.h"
#include "CRGame.h"
#include "CRMenuPreferences.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace CRTrioHUD
{
static bool Enabled(const ACRController* PC){return PC&&CRTrio::Active(PC->GetWorld());}

// The replicated radar contains only surviving, connected participants.
// Use the slower roster while waiting for the very first radar sample.
static FIntPoint Survivors(const FCRMinimapFrame& Frame,const TArray<FCRMatchParticipant>& Roster)
{
    FIntPoint Live(0,0);
    uint32 Seen=0;
    auto Add=[&](int32 Id)
    {
        const int32 Team=CRTrio::TeamForId(Id);
        if(!Team||(Seen&(1u<<Id)))return;
        Seen|=1u<<Id;
        if(Team==1)++Live.X;else ++Live.Y;
    };
    if(Frame.Time>0.f||!Frame.Participants.IsEmpty())
    {
        for(const auto& P:Frame.Participants)Add(P.Id);
    }
    else for(const auto& P:Roster)if(P.bConnected&&P.bAlive)Add(P.Id);
    return Live;
}

TSharedRef<SWidget> Counter(TWeakObjectPtr<ACRController> Controller,int32 Team,TSharedRef<SWidget> Standard)
{
    return SNew(SOverlay)
        +SOverlay::Slot()[SNew(SBox).Visibility_Lambda([Controller](){
            return Enabled(Controller.Get())?EVisibility::Collapsed:EVisibility::HitTestInvisible;
        })[Standard]]
        +SOverlay::Slot()[SNew(STextBlock)
        .Visibility_Lambda([Controller](){return Enabled(Controller.Get())?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
        .Font(CRPresentation::Font("Bold",15)).Justification(ETextJustify::Center)
        .ColorAndOpacity(Team==1?FLinearColor(.29f,.77f,1.f):FLinearColor(1.f,.48f,.15f))
        .Text_Lambda([Controller,Team]()
        {
            auto* PC=Controller.Get();
            const auto* State=PC&&PC->GetWorld()?PC->GetWorld()->GetGameState<ACRGameState>():nullptr;
            if(!State)return FText::GetEmpty();
            const auto Live=Survivors(State->MinimapFrame,State->MatchRoster);
            const auto* Self=Cast<ACRDriver>(PC->GetPawn());
            const bool Mine=Self&&CRTrio::TeamForId(Self->MinimapId)==Team;
            return FText::FromString(FString::Printf(TEXT("%s%s  %d/3"),Mine?TEXT("ВЫ · "):TEXT(""),
                Team==1?TEXT("СИНИЕ"):TEXT("ОРАНЖЕВЫЕ"),Team==1?Live.X:Live.Y));
        })];
}

class SCRTrioArrows final:public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SCRTrioArrows){} SLATE_END_ARGS()
    void Construct(const FArguments&,TWeakObjectPtr<ACRController> InPC,TFunction<ACRDriver*()> InViewed)
    {
        Controller=InPC;Viewed=MoveTemp(InViewed);
        SetCanTick(true);ForceVolatile(true);
    }
    FVector2D ComputeDesiredSize(float) const override {return FVector2D::ZeroVector;}
    void Tick(const FGeometry& G,double Time,float Delta) override
    {
        SLeafWidget::Tick(G,Time,Delta);
        auto* PC=Controller.Get();auto* W=PC?PC->GetWorld():nullptr;
        const auto* S=W?W->GetGameState<ACRGameState>():nullptr;
        const auto* Player=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;
        Count=0;
        if(!S||!Player||S->bLobby||S->bOver||S->bWaitingForHost||PC->IsRosterVisible())return;
        const auto* Subject=Viewed();
        if(!Subject||Subject->bDead)return;
        if(LastStamp!=S->MinimapFrame.Time){LastStamp=S->MinimapFrame.Time;ReceivedAt=Time;}
        if(Time-ReceivedAt>2.)return;
        // Team and life come from the server. Cache only the relevant bodies
        // locally so the chevrons follow rendered roofs without a 10 Hz lag.
        if(Time>=NextLookup)
        {
            NextLookup=Time+1.;
            for(TActorIterator<ACRDriver> It(W);It;++It)
                if(CRTrioHUD::Friendly(Player->MinimapId,It->MinimapId))Drivers[It->MinimapId]=*It;
        }
        int32 Width=0,Height=0;PC->GetViewportSize(Width,Height);
        if(Width<=0||Height<=0)return;
        const FVector2D Size=G.GetLocalSize();
        for(const auto& P:S->MinimapFrame.Participants)
        {
            if(P.bOnFoot||P.Id==Subject->MinimapId||!Friendly(Player->MinimapId,P.Id)||Count>=2)continue;
            FVector Roof=FVector(P.Position)+FVector(0,0,180);
            if(const auto* Ally=Drivers[P.Id].Get();Ally&&Ally->MinimapId==P.Id)
            {
                const auto* Car=Ally->Vehicle.Get();
                if(Ally->bDead||!IsValid(Car)||Car->IsTeleporting()||Car->IsPhasing())continue;
                Roof=Car->GetActorLocation();
                Roof.Z=FMath::Max(Roof.Z+116.,Car->CabinCollision->Bounds.GetBox().Max.Z)+44.;
            }
            FVector2D Point;
            if(!PC->ProjectWorldLocationToScreen(Roof,Point,true))continue;
            Point.X*=Size.X/Width;Point.Y*=Size.Y/Height;
            if(Point.X<15||Point.X>Size.X-15||Point.Y<72||Point.Y>Size.Y-30)continue;
            if(Point.X<264&&Point.Y<264)continue;
            Positions[Count++]=FVector2f(Point);
        }
    }
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& E,
        int32 L,const FWidgetStyle& Style,bool) const override
    {
        for(int I=0;I<Count;++I)
        {
            const FVector2f P=Positions[I];
            const TArray<FVector2f> Points={P+FVector2f(-9,-6),P,P+FVector2f(9,-6)};
            FSlateDrawElement::MakeLines(E,L,G.ToPaintGeometry(),Points,ESlateDrawEffect::None,FLinearColor(.006f,.03f,.04f,.83f),true,5.5f);
            FSlateDrawElement::MakeLines(E,L+1,G.ToPaintGeometry(),Points,ESlateDrawEffect::None,Aqua()*Style.GetColorAndOpacityTint(),true,2.7f);
        }
        return Count?L+1:L;
    }
private:
    TWeakObjectPtr<ACRController> Controller;
    TWeakObjectPtr<ACRDriver> Drivers[CRTrio::Players+1];
    TFunction<ACRDriver*()> Viewed;
    FVector2f Positions[2];
    int32 Count=0;
    double NextLookup=0.,ReceivedAt=0.;
    float LastStamp=-1.f;
};

TSharedRef<SWidget> Markers(TWeakObjectPtr<ACRController> Controller,TFunction<ACRDriver*()> Viewed)
{
    return SNew(SCRTrioArrows,Controller,MoveTemp(Viewed)).Visibility_Lambda([Controller](){
        return Enabled(Controller.Get())?EVisibility::HitTestInvisible:EVisibility::Collapsed;
    });
}
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCRTrioHUDTest,"CrashEscape.Workshop.TrioHUD",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCRTrioHUDTest::RunTest(const FString&)
{
    FCRMinimapFrame Frame;TArray<FCRMatchParticipant> Roster;
    for(int I=1;I<=6;++I)
    {
        FCRMatchParticipant Row;Row.Id=I;Row.bAlive=I!=2;Roster.Add(Row);
        int Allies=0;
        for(int J=0;J<8;++J)if(CRTrioHUD::Friendly(I,J))++Allies;
        TestEqual(TEXT("Only the other two players are allies"),Allies,2);
    }
    TestTrue(TEXT("Initial roster excludes eliminated players"),CRTrioHUD::Survivors(Frame,Roster)==FIntPoint(2,3));
    Frame.Time=1.f;
    for(int I:{1,3,4,4,0,9}){auto& P=Frame.Participants.AddDefaulted_GetRef();P.Id=I;P.bOnFoot=I==3;}
    TestTrue(TEXT("Live minimap includes pedestrians once and ignores invalid IDs"),CRTrioHUD::Survivors(Frame,Roster)==FIntPoint(2,1));
    Frame.Participants.Reset();
    TestTrue(TEXT("An empty last frame does not resurrect stale roster rows"),CRTrioHUD::Survivors(Frame,Roster)==FIntPoint(0,0));
    return true;
}
#endif
