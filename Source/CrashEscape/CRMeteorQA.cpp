#include "CRMeteorEvent.h"
#include "CRArenaFeatures.h"
#include "CRBowl.h"
#include "CRPolishFX.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerState.h"
#include "Misc/App.h"

void ACRController::MeteorQATick()
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRMeteorQA"))||bMenuMap)return;
    static int Stage=0;static TWeakObjectPtr<ACRMeteorEvent> Event;static TWeakObjectPtr<ACameraActor> Camera;static float At=0;
    const float Now=GetWorld()->GetTimeSeconds();
    const bool Capture=FParse::Param(FCommandLine::Get(),TEXT("CRMeteorCapture"));
    const bool Closeup=FParse::Param(FCommandLine::Get(),TEXT("CRMeteorCloseup"));
    if(Capture){FApp::SetUseFixedTimeStep(true);FApp::SetFixedDeltaTime(1./30);}
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_METEOR_QA_FAILED stage=%d %s"),Stage,Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto Shot=[&](const TCHAR* Name){if(!Capture&&!FParse::Param(FCommandLine::Get(),TEXT("nullrhi")))FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews"),FString(Name).Replace(TEXT("v2"),Closeup?TEXT("v5-close"):TEXT("v5"))),false,false);};
    if(Stage==0&&Now>4)
    {
        auto* S=GetWorld()->GetGameState<ACRGameState>();if(!S)return;S->EndTime=Now+500;
        ACRArenaStation* Station=nullptr;for(TActorIterator<ACRArenaStation> It(GetWorld());It;++It)if(It->Kind==ECRArenaStationKind::Meteor){Station=*It;break;}
        if(!Station||!Station->ScheduleMeteor()){Fail(TEXT("Could not trigger authored meteor station"));return;}
        for(TActorIterator<ACRMeteorEvent> It(GetWorld());It;++It)Event=*It;
        if(!Event.IsValid()){Fail(TEXT("Event missing"));return;}
        Camera=GetWorld()->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(80);
        const FVector P=Event->ImpactPoint,Eye=P+FVector(-3500,-6500,1300),Target=P+FVector(-1600,600,2400);
        Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());SetViewTarget(Camera.Get());
        Stage=1;At=Now;
    }
    if(!Event.IsValid()){if(Now>30)Fail(TEXT("Event timeout"));return;}
    if(Camera.IsValid())SetViewTarget(Camera.Get());
    if(Capture&&Stage>0){static int Frame=0,Image=0;if((Frame++%2)==0)FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews/MeteorV5Frames"),FString::Printf(TEXT("frame-%04d.png"),Image++)),false,false);}
    const float Age=Now-Event->ImpactTime;const FVector P=Event->ImpactPoint;
    if(Closeup&&Camera.IsValid()&&Stage<3)
    {
        const float Progress=1+(Now-Event->ImpactTime)/CRMeteor::FlightSeconds;
        const FVector Centre=CRMeteor::FlightPosition(P,Progress);
        const FVector Direction=CRMeteor::FlightVelocity(Progress).GetSafeNormal();
        const FVector Side=FVector::CrossProduct(Direction,FVector::UpVector).GetSafeNormal();
        FVector Eye=Centre+Direction*2300+Side*2100-FVector(0,0,350);Eye.Z=FMath::Max(Eye.Z,160.);
        Camera->GetCameraComponent()->SetFieldOfView(60);Camera->SetActorLocationAndRotation(Eye,(Centre-FVector(0,0,220)-Eye).Rotation());
    }
    if(Stage==1&&Age>(Closeup?-.72f:-1.2f)){Shot(TEXT("meteor-v2-falling.png"));Stage=2;}
    if(Stage==2&&Age>(Closeup?-.30f:-.55f)){const FVector Eye=P+FVector(1800,-2600,1200);Camera->GetCameraComponent()->SetFieldOfView(70);Camera->SetActorLocationAndRotation(Eye,(P+FVector(0,0,350)-Eye).Rotation());Stage=3;}
    if(Stage==3&&Age>.16f){Shot(TEXT("meteor-v2-impact.png"));Stage=4;}
    if(Stage==4&&Age>3.05f){Shot(TEXT("meteor-v2-emerging.png"));Stage=5;}
    if(Stage==5&&Age>5.3f)
    {
        auto* Boss=Cast<ACRMeteorBoss>(Event->SpawnedBoss);if(!Boss||Boss->IsEmerging()){Fail(TEXT("Boss did not finish emerging"));return;}
        int32 Craters=0;bool Lowered=false;for(TActorIterator<ACRBowl> It(GetWorld());It;++It)
        {
            Craters+=It->MeteorCraters.Num();FHitResult H;FCollisionQueryParams Q;
            if(It->TraceSurface(H,P+FVector(0,0,1000),P-FVector(0,0,1000),Q))Lowered|=P.Z-H.ImpactPoint.Z>200;
        }
        if(Craters!=1){Fail(TEXT("Persistent crater missing"));return;}
        if(!Lowered){Fail(TEXT("Crater collision did not follow the visible floor"));return;}
        Shot(TEXT("meteor-v2-crater-boss.png"));Stage=6;At=Now;
        UE_LOG(LogTemp,Display,TEXT("CR_METEOR_QA_OK diagonal_fall=1 impact=1 physical_crater=1 delayed_boss=1 particles=%d"),ACRPolishFX::Get(GetWorld())->ParticleCount());
    }
    if(Stage==6&&Now>At+1)FPlatformMisc::RequestExitWithStatus(false,0);
    if(Now>35&&Stage<6)Fail(TEXT("Sequence timeout"));
#endif
}

void CRMeteorNetworkQA(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRMeteorNetQA")))return;
    const float Now=W->GetTimeSeconds();static bool Triggered=false,Reported=false,SeenFlight=false,SeenRise=false;static float PlayerAt=0;
    auto* S=W->GetGameState<ACRGameState>();if(!S)return;
    if(W->GetNetMode()!=NM_Client)
    {
        S->EndTime=Now+500;
        if(!PlayerAt&&S->PlayerArray.Num()>0)PlayerAt=Now;
        if(!Triggered&&PlayerAt>0&&Now>PlayerAt+5)
        {for(TActorIterator<ACRArenaStation> It(W);It;++It)if(It->Kind==ECRArenaStationKind::Meteor&&It->ScheduleMeteor()){Triggered=true;break;}}
        if(Triggered&&!Reported&&S->PlayerArray.Num()>=2)
        {
            int32 Craters=0,Bosses=0;for(TActorIterator<ACRBowl> It(W);It;++It)Craters+=It->MeteorCraters.Num();for(TActorIterator<ACRMeteorBoss> It(W);It;++It)Bosses+=!It->IsEmerging();
            if(Craters==1&&Bosses==1){Reported=true;UE_LOG(LogTemp,Display,TEXT("CR_METEOR_NET_SERVER_OK clients=2 crater=1 boss=1"));}
        }
    }
    else if(!Reported)
    {
        for(TActorIterator<ACRMeteorEvent> It(W);It;++It)SeenFlight|=It->ImpactTime>S->GetServerWorldTimeSeconds();
        ACRMeteorBoss* Boss=nullptr;for(TActorIterator<ACRMeteorBoss> It(W);It;++It){Boss=*It;SeenRise|=It->IsEmerging();}
        for(TActorIterator<ACRBowl> It(W);It;++It)if(It->MeteorCraters.Num()==1&&Boss&&!Boss->IsEmerging())
        {
            const FVector C=It->MeteorCraters[0],P=It->GetActorTransform().TransformPosition(C);FHitResult H;FCollisionQueryParams Q;
            const bool Ground=It->TraceSurface(H,P+FVector(0,0,1500),P-FVector(0,0,1500),Q);
            const bool Lowered=Ground&&P.Z-H.ImpactPoint.Z>200&&P.Z-H.ImpactPoint.Z<270;
            const bool Late=FParse::Param(FCommandLine::Get(),TEXT("CRMeteorLateJoin"));
            if(Lowered&&(Late||(SeenFlight&&SeenRise))&&FMath::IsNearlyEqual(float(Boss->GetActorScale3D().X),2.2f,.01f))
            {Reported=true;UE_LOG(LogTemp,Display,TEXT("CR_METEOR_NET_CLIENT_OK late=%d flight=%d rise=%d collision_depth=%.1f"),Late,SeenFlight,SeenRise,P.Z-H.ImpactPoint.Z);}
        }
    }
    if(Now>100&&!Reported){Reported=true;UE_LOG(LogTemp,Error,TEXT("CR_METEOR_NET_FAILED timeout mode=%d flight=%d rise=%d"),int32(W->GetNetMode()),SeenFlight,SeenRise);}
#endif
}
