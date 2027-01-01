#pragma once

#include "CRGame.h"
#include "Subsystems/WorldSubsystem.h"
#include "CRRoundReplay.generated.h"

class ACameraActor;

UCLASS()
class UCRRoundReplay : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    virtual void Tick(float Delta) override;
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;

    void ConsiderImpact(ACRVehicle& First,ACRVehicle& Second,const FVector& Point,float Energy);
    bool CanPlay(const ACRController& Controller) const;
    bool IsPlaying(const ACRController& Controller) const { return Viewer.Get()==&Controller; }
    void Play(ACRController& Controller,const TSharedRef<SWidget>& Results);
    void Stop(ACRController& Controller);

private:
    struct FSample
    {
        double Time=0;
        FCRRamReplayPose Pose;
    };
    TMap<TWeakObjectPtr<ACRVehicle>,TArray<FSample>> Histories;
    TWeakObjectPtr<ACRVehicle> FirstCar,SecondCar;
    FCRRamReplay Candidate,Best;
    double NextSample=0,ClipStart=0,CandidateEnds=0;
    float CandidateEnergy=0,BestEnergy=0;
    bool bCapturedAfter=false,bPublished=false;

    TWeakObjectPtr<ACRController> Viewer;
    TWeakObjectPtr<AActor> PreviousView;
    TWeakObjectPtr<ACRVehicle> FirstGhost,SecondGhost;
    TWeakObjectPtr<ACameraActor> Camera;
    TArray<TWeakObjectPtr<AActor>> HiddenByReplay;
    TSharedPtr<SWidget> ResultsWidget,ReplayControls;
    double PlaybackStarted=0;
    bool bShowingImpact=false;

    void Record(ACRGameState& State,double Now);
    void FinishCandidate();
    void UpdatePlayback();
};
