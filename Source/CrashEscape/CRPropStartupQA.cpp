#include "CRGame.h"
#include "CRTrackProp.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

void CRPropStartupQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRPropStartupQA")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();static int Stage=0;static float At=0;
    static TArray<ACRTrackProp*> Props;static TArray<FVector> Initial;static TWeakObjectPtr<ACRTrackProp> HitProp;static FVector HitStart;
    auto Fail=[&](const TCHAR* Why){UE_LOG(LogTemp,Error,TEXT("CR_PROP_STARTUP_FAILED %s"),Why);Stage=99;FPlatformMisc::RequestExitWithStatus(false,1);};
    if(Stage==0&&Now>.05f)
    {
        for(TActorIterator<ACRTrackProp> It(W);It;++It){Props.Add(*It);Initial.Add(It->GetActorLocation());if(!It->bStartAtRest||!It->Body->IsSimulatingPhysics()){Fail(TEXT("saved prop is not a sleeping rigid body"));return;}}
        auto* Camera=W->SpawnActor<ACameraActor>();const FVector Focus(4880,3270,135),Offset(-850,-900,460);Camera->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());PC->SetViewTarget(Camera);Stage=1;At=Now;
    }
    if(Stage==1&&Now-At>3)
    {
        float Max=0;for(int K=0;K<Props.Num();++K)Max=FMath::Max(Max,float(FVector::Dist(Initial[K],Props[K]->GetActorLocation())));
        UE_LOG(LogTemp,Display,TEXT("CR_PROP_STARTUP_IDLE count=%d maximum_drift_cm=%.3f"),Props.Num(),Max);
        if(Max>3){Fail(TEXT("props move during idle startup"));return;}
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/TyresEMP-2026-10-14/tyres-startup.png")),false,false);
        // Wake every body to expose floating placement or hidden overlaps.
        for(auto* Prop:Props)Prop->Body->WakeAllRigidBodies();Stage=2;At=Now;
    }
    if(Stage==2&&Now-At>(FParse::Param(FCommandLine::Get(),TEXT("CRPropBakeQA"))?22:5))
    {
        float Max=0;int Moved=0;for(int K=0;K<Props.Num();++K){const float Drift=FVector::Dist(Initial[K],Props[K]->GetActorLocation());Max=FMath::Max(Max,Drift);if(Drift>25){++Moved;UE_LOG(LogTemp,Warning,TEXT("CR_PROP_UNSTABLE %s drift=%.1f start=%s final=%s"),*Props[K]->GetName(),Drift,*Initial[K].ToString(),*Props[K]->GetActorLocation().ToString());}}
        UE_LOG(LogTemp,Display,TEXT("CR_PROP_STARTUP_SETTLE count=%d moved_over_25cm=%d maximum_drift_cm=%.2f"),Props.Num(),Moved,Max);
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/TyresEMP-2026-10-14/tyres-after-wake.png")),false,false);
        if(FParse::Param(FCommandLine::Get(),TEXT("CRPropBakeQA")))
        {
            FString Json=TEXT("[");for(int K=0;K<Props.Num();++K){const auto P=Props[K]->GetActorLocation();const auto R=Props[K]->GetActorRotation();Json+=FString::Printf(TEXT("%s{\"name\":\"%s\",\"position\":[%.6f,%.6f,%.6f],\"rotation\":[%.6f,%.6f,%.6f],\"speed\":%.6f}"),K?TEXT(","):TEXT(""),*Props[K]->GetName(),P.X,P.Y,P.Z,R.Pitch,R.Yaw,R.Roll,Props[K]->GetVelocity().Size());}Json+=TEXT("]");
            FFileHelper::SaveStringToFile(Json,*FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/TyresEMP-2026-10-14/settled-props.json")));UE_LOG(LogTemp,Display,TEXT("CR_PROP_BAKE_OK count=%d"),Props.Num());Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);return;
        }
        if(Moved){Fail(TEXT("unstable unsupported placement after waking"));return;}
        for(auto* Prop:Props)if(Prop->bRubber){HitProp=Prop;break;}
        if(!HitProp.IsValid()){Fail(TEXT("no rubber prop"));return;}HitStart=HitProp->GetActorLocation();HitProp->Body->PutAllRigidBodiesToSleep();HitProp->Body->AddImpulse(FVector(300,50,260),NAME_None,true);Stage=3;At=Now;
    }
    if(Stage==3&&Now-At>1)
    {
        if(FVector::Dist(HitStart,HitProp->GetActorLocation())<15){Fail(TEXT("sleeping tyre does not respond to impulse"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_PROP_STARTUP_OK stable startup, gravity support, rigid body wakes on impulse"));Stage=99;FPlatformMisc::RequestExitWithStatus(false,0);
    }
    if(Now>40&&Stage!=99)Fail(TEXT("timeout"));
#endif
}
