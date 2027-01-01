#include "CRRoundReplay.h"
#include "CRConceptMainMenu.h"
#include "CRMovingFleetData.h"
#include "CRPanelDebris.h"
#include "CRPickups.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
constexpr double SampleInterval=.10;
constexpr double LeadIn=1.1;
constexpr double FollowThrough=1.35;
constexpr double PlaybackSpeed=.80;

FCRRamReplayPose PoseOf(const ACRVehicle& Car)
{
    FCRRamReplayPose Pose;
    Pose.Location=Car.GetActorLocation();
    Pose.Rotation=Car.GetActorRotation();
    Pose.bVisible=!Car.IsHidden();
    return Pose;
}

FCRRamReplayBody BodyOf(const ACRVehicle& Car)
{
    FCRRamReplayBody Body;
    Body.Detached=Car.DetachedMechanical;
    Body.Wear=Car.PanelWear;
    Body.Dents=Car.Dents;
    Body.bWreck=Car.Health<=0;
    return Body;
}

void ApplyBody(ACRVehicle& Ghost,const FCRRamReplayBody& Body)
{
    Ghost.DetachedMechanical=Body.Detached;
    Ghost.PanelWear=Body.Wear;
    Ghost.Dents=Body.Dents;
    Ghost.Health=Body.bWreck?0.f:Ghost.MaxHealth();
    Ghost.Refresh();
    Ghost.SetActorEnableCollision(false);
}

ACRVehicle* SpawnGhost(UWorld& World,ECRVehicleKind Kind,const FCRRamReplayPose& Pose)
{
    const FTransform Transform(Pose.Rotation,Pose.Location);
    auto* Ghost=World.SpawnActorDeferred<ACRVehicle>(ACRVehicle::StaticClass(),Transform,nullptr,nullptr,
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!Ghost)return nullptr;
    Ghost->Kind=Kind;
    Ghost->SetReplicates(false);
    Ghost->SetReplicateMovement(false);
    Ghost->SetActorEnableCollision(false);
    Ghost->FinishSpawning(Transform);
    Ghost->Collision->SetSimulatePhysics(false);
    Ghost->SetActorEnableCollision(false);
    Ghost->SetActorTickEnabled(false);
    return Ghost;
}

void PlaceGhost(ACRVehicle& Ghost,const FCRRamReplayPose& From,const FCRRamReplayPose& To,double Alpha)
{
    Ghost.SetActorHiddenInGame(!From.bVisible);
    Ghost.SetActorLocationAndRotation(FMath::Lerp(FVector(From.Location),FVector(To.Location),Alpha),
        FQuat::Slerp(From.Rotation.Quaternion(),To.Rotation.Quaternion(),Alpha),
        false,nullptr,ETeleportType::TeleportPhysics);
}
}

bool UCRRoundReplay::DoesSupportWorldType(EWorldType::Type Type) const
{
    return Type==EWorldType::Game||Type==EWorldType::PIE;
}

TStatId UCRRoundReplay::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UCRRoundReplay,STATGROUP_Tickables);
}

void UCRRoundReplay::Tick(float Delta)
{
    Super::Tick(Delta);
    if(Viewer.IsValid())UpdatePlayback();
    auto* World=GetWorld();
    if(World->GetNetMode()==NM_Client||!World->GetAuthGameMode<ACRGameMode>())return;
    auto* State=World->GetGameState<ACRGameState>();
    if(State&&!State->bLobby&&!State->bWaitingForHost&&!State->IsStarting()&&!bPublished)
        Record(*State,World->GetTimeSeconds());
}

void UCRRoundReplay::Record(ACRGameState& State,double Now)
{
    if(Now>=NextSample)
    {
        NextSample=Now+SampleInterval;
        if(!State.bOver)
        {
            for(auto It=Histories.CreateIterator();It;++It)if(!It.Key().IsValid())It.RemoveCurrent();
            for(TActorIterator<ACRVehicle> It(GetWorld());It;++It)
            {
                if(It->Health<=0||It->IsHidden()||!CRMovingFleet::IsSelectable(int32(It->Kind)))continue;
                auto& History=Histories.FindOrAdd(*It);
                History.RemoveAll([Now](const FSample& Sample){return Now-Sample.Time>LeadIn+.12;});
                History.Add({Now,PoseOf(**It)});
            }
        }
        if(CandidateEnergy>0)
        {
            auto Frame=Candidate.Frames.Last();
            const auto Time=uint16(FMath::Clamp(FMath::RoundToInt((Now-ClipStart)*1000.),0,4000));
            if(Time>Frame.Milliseconds)
            {
                Frame.Milliseconds=Time;
                if(auto* Car=FirstCar.Get())Frame.First=PoseOf(*Car);
                else Frame.First.bVisible=false;
                if(auto* Car=SecondCar.Get())Frame.Second=PoseOf(*Car);
                else Frame.Second.bVisible=false;
                Candidate.Frames.Add(Frame);
            }
            if(!bCapturedAfter)
            {
                if(const auto* Car=FirstCar.Get())Candidate.FirstAfter=BodyOf(*Car);
                if(const auto* Car=SecondCar.Get())Candidate.SecondAfter=BodyOf(*Car);
                bCapturedAfter=true;
            }
            if(Now>=CandidateEnds)FinishCandidate();
        }
    }
    if(State.bOver&&CandidateEnergy<=0)
    {
        Histories.Reset();
        bPublished=true;
        if(Best.IsReady())
        {
            State.RamReplay=MoveTemp(Best);
            State.ForceNetUpdate();
            UE_LOG(LogTemp,Display,TEXT("CR_RAM_REPLAY_READY frames=%d hit_ms=%u duration_ms=%u"),
                State.RamReplay.Frames.Num(),State.RamReplay.HitTimeMs,State.RamReplay.Frames.Last().Milliseconds);
        }
    }
}

void UCRRoundReplay::ConsiderImpact(ACRVehicle& First,ACRVehicle& Second,const FVector& Point,float Energy)
{
    if(bPublished||Energy<=FMath::Max(BestEnergy,CandidateEnergy))return;
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(!State||State->bOver)return;
    const auto* Left=Histories.Find(&First);
    const auto* Right=Histories.Find(&Second);
    if(!Left||!Right)return;
    const int32 Count=FMath::Min(Left->Num(),Right->Num());
    const double Now=GetWorld()->GetTimeSeconds();
    FCRRamReplay Clip;
    double Start=0;
    for(int32 Index=Count;Index>0;--Index)
    {
        const auto& A=(*Left)[Left->Num()-Index];
        const auto& B=(*Right)[Right->Num()-Index];
        if(A.Time!=B.Time||Now-A.Time>LeadIn||A.Time>=Now-.005)continue;
        if(Clip.Frames.IsEmpty())Start=A.Time;
        const auto Millis=uint16(FMath::RoundToInt((A.Time-Start)*1000.));
        Clip.Frames.Add({Millis,A.Pose,B.Pose});
    }
    if(Clip.Frames.Num()<3)return;
    Clip.FirstKind=First.Kind;
    Clip.SecondKind=Second.Kind;
    Clip.FirstBefore=Clip.FirstAfter=BodyOf(First);
    Clip.SecondBefore=Clip.SecondAfter=BodyOf(Second);
    Clip.ImpactPoint=Point;
    Clip.HitTimeMs=uint16(FMath::RoundToInt((Now-Start)*1000.));
    Clip.Frames.Add({Clip.HitTimeMs,PoseOf(First),PoseOf(Second)});
    FirstCar=&First;
    SecondCar=&Second;
    ClipStart=Start;
    CandidateEnds=Now+FollowThrough;
    CandidateEnergy=Energy;
    bCapturedAfter=false;
    Candidate=MoveTemp(Clip);
}

void UCRRoundReplay::FinishCandidate()
{
    if(Candidate.IsReady()&&CandidateEnergy>BestEnergy)
    {
        Best=MoveTemp(Candidate);
        BestEnergy=CandidateEnergy;
    }
    Candidate=FCRRamReplay{};
    CandidateEnergy=0;
    FirstCar.Reset();
    SecondCar.Reset();
}

bool UCRRoundReplay::CanPlay(const ACRController& Controller) const
{
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(!State||!State->bOver||!State->RamReplay.IsReady()||Viewer.IsValid()||!Controller.IsLocalController())return false;
    const double Seconds=State->RamReplay.Frames.Last().Milliseconds/(PlaybackSpeed*1000.);
    return State->RestartAt-State->GetServerWorldTimeSeconds()>Seconds+.35;
}

void UCRRoundReplay::Play(ACRController& Controller,const TSharedRef<SWidget>& Results)
{
    auto* Viewport=GetWorld()->GetGameViewport();
    if(!Viewport||!CanPlay(Controller))return;
    const auto& Clip=GetWorld()->GetGameState<ACRGameState>()->RamReplay;
    FirstGhost=SpawnGhost(*GetWorld(),Clip.FirstKind,Clip.Frames[0].First);
    SecondGhost=SpawnGhost(*GetWorld(),Clip.SecondKind,Clip.Frames[0].Second);
    Camera=GetWorld()->SpawnActor<ACameraActor>();
    Viewer=&Controller;
    PreviousView=Controller.GetViewTarget();
    if(!FirstGhost.IsValid()||!SecondGhost.IsValid()||!Camera.IsValid())
    {
        Stop(Controller);
        return;
    }
    ApplyBody(*FirstGhost,Clip.FirstBefore);
    ApplyBody(*SecondGhost,Clip.SecondBefore);
    for(TActorIterator<AActor> It(GetWorld());It;++It)
    {
        auto* Actor=*It;
        if(Actor==FirstGhost.Get()||Actor==SecondGhost.Get()||Controller.HiddenActors.Contains(Actor))continue;
        if(Actor->IsA<ACRVehicle>()||Actor->IsA<ACRDriver>()||Actor->IsA<ACRPanelDebris>()||Actor->IsA<ACRPowerup>())
        {
            Controller.HiddenActors.Add(Actor);
            HiddenByReplay.Add(Actor);
        }
    }
    Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
    Camera->GetCameraComponent()->SetFieldOfView(52.f);
    ResultsWidget=Results;
    ResultsWidget->SetVisibility(EVisibility::Collapsed);
    const TWeakObjectPtr<ACRController> Weak(&Controller);
    ReplayControls=SNew(SOverlay)
        +SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0,36,0,0)
        [SNew(STextBlock).Text(FText::FromString(TEXT("ЛУЧШИЙ ТАРАН"))).Font(CRConceptMainMenu::DisplayFont(40))
            .ColorAndOpacity(CRConceptMainMenu::Cream).ShadowOffset(FVector2D(2,2)).ShadowColorAndOpacity(FLinearColor::Black)]
        +SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0,0,42,40)
        [CRConceptMainMenu::Action(TEXT("К результатам"),[Weak]()
        {
            if(auto* PC=Weak.Get())
                if(auto* Replay=PC->GetWorld()->GetSubsystem<UCRRoundReplay>())Replay->Stop(*PC);
        },false,28)];
    Viewport->AddViewportWidgetContent(ReplayControls.ToSharedRef(),21);
    PlaybackStarted=FPlatformTime::Seconds();
    bShowingImpact=false;
    UpdatePlayback();
    if(Camera.IsValid())Controller.SetViewTarget(Camera.Get());
}

void UCRRoundReplay::UpdatePlayback()
{
    auto* PC=Viewer.Get();
    if(!PC)return;
    const auto* State=GetWorld()->GetGameState<ACRGameState>();
    if(!State||!State->RamReplay.IsReady()||!Camera.IsValid()||!FirstGhost.IsValid()||!SecondGhost.IsValid())
    {
        Stop(*PC);
        return;
    }
    const auto& Clip=State->RamReplay;
    const double Millis=(FPlatformTime::Seconds()-PlaybackStarted)*PlaybackSpeed*1000.;
    if(Millis>=Clip.Frames.Last().Milliseconds+350.)
    {
        Stop(*PC);
        return;
    }
    int32 Next=1;
    while(Next+1<Clip.Frames.Num()&&Clip.Frames[Next].Milliseconds<Millis)++Next;
    const auto& A=Clip.Frames[Next-1];
    const auto& B=Clip.Frames[Next];
    const double Alpha=FMath::Clamp((Millis-A.Milliseconds)/FMath::Max(1,int32(B.Milliseconds)-A.Milliseconds),0.,1.);
    PlaceGhost(*FirstGhost,A.First,B.First,Alpha);
    PlaceGhost(*SecondGhost,A.Second,B.Second,Alpha);
    if(!bShowingImpact&&Millis>=Clip.HitTimeMs)
    {
        ApplyBody(*FirstGhost,Clip.FirstAfter);
        ApplyBody(*SecondGhost,Clip.SecondAfter);
        bShowingImpact=true;
    }
    const FVector First=FirstGhost->GetActorLocation(),Second=SecondGhost->GetActorLocation();
    const FVector Midpoint=(First+Second)*.5;
    const FVector Aim=FMath::Lerp(Midpoint,FVector(Clip.ImpactPoint),.15)+FVector(0,0,46);
    FVector Direction=(FVector(Clip.ImpactPoint)-FVector(Clip.Frames[0].First.Location)).GetSafeNormal2D();
    if(Direction.IsNearlyZero())Direction=Clip.Frames[0].First.Rotation.Vector().GetSafeNormal2D();
    const FVector Across=FVector::CrossProduct(Direction,FVector::UpVector);
    const double Range=FMath::Clamp(1060.+.85*FVector::Dist2D(First,Second),1450.,3300.);
    FVector Eye=Aim+Across*Range-Direction*165.+FVector(0,0,Range*.33);
    FHitResult Obstruction;
    const FCollisionObjectQueryParams StaticWorld(ECC_WorldStatic);
    if(GetWorld()->LineTraceSingleByObjectType(Obstruction,Aim,Eye,StaticWorld)
        &&FVector::DistSquared(Aim,Obstruction.Location)>FMath::Square(280.))
        Eye=Obstruction.Location+Obstruction.Normal*33.;
    Camera->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
}

void UCRRoundReplay::Stop(ACRController& Controller)
{
    if(!IsPlaying(Controller))return;
    if(ReplayControls.IsValid())
        if(auto* Viewport=GetWorld()->GetGameViewport())Viewport->RemoveViewportWidgetContent(ReplayControls.ToSharedRef());
    ReplayControls.Reset();
    if(ResultsWidget.IsValid())ResultsWidget->SetVisibility(EVisibility::Visible);
    ResultsWidget.Reset();
    for(const auto& Actor:HiddenByReplay)if(Actor.IsValid())Controller.HiddenActors.Remove(Actor.Get());
    HiddenByReplay.Reset();
    if(PreviousView.IsValid())Controller.SetViewTarget(PreviousView.Get());
    else if(Controller.GetPawn())Controller.SetViewTarget(Controller.GetPawn());
    if(Camera.IsValid())Camera->Destroy();
    if(FirstGhost.IsValid())FirstGhost->Destroy();
    if(SecondGhost.IsValid())SecondGhost->Destroy();
    Camera.Reset();
    FirstGhost.Reset();
    SecondGhost.Reset();
    Viewer.Reset();
    PreviousView.Reset();
}

void UCRRoundReplay::Deinitialize()
{
    if(auto* PC=Viewer.Get())Stop(*PC);
    Super::Deinitialize();
}
