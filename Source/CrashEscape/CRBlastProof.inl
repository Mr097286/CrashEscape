// Opt-in in-engine review of a vehicle, a power-up and a workshop fuel drum.
#include "CRRocketScar.h"
#include "GameFramework/ProjectileMovementComponent.h"
namespace CRMountainWorkshop
{
namespace
{
struct FWreckReview : TSharedFromThis<FWreckReview>
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<ACameraActor> Camera;
    TWeakObjectPtr<ACRVehicle> Target;
    TWeakObjectPtr<ACRWorkshopCargo> Drum;
    FString Path;
    int32 Frame=-21,Seen=0;
    FVector Site=FVector::ZeroVector;
    double GroundBefore=0.;
    float HP=0;
    void Queue()
    {
        if(auto* W=World.Get())W->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Self=AsShared()](){ Self->Run(); }));
    }
    void Run()
    {
        auto* W=World.Get();if(!W)return;
        auto* PC=W->GetFirstPlayerController();
        const auto* State=W->GetGameState<ACRGameState>();
        if(!PC||!State||State->IsStarting()||FScreenshotRequest::IsScreenshotRequested()){Queue();return;}
        if(!Camera.IsValid())
        {
            if(auto* H=PC->GetHUD())H->bShowHUD=false;
            PC->ConsoleCommand(TEXT("DisableAllScreenMessages"));
            Camera=W->SpawnActor<ACameraActor>();
            Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
            Camera->GetCameraComponent()->PostProcessSettings.bOverride_MotionBlurAmount=true;
            Camera->GetCameraComponent()->PostProcessSettings.MotionBlurAmount=0;
            PC->SetViewTarget(Camera.Get());
            for(TActorIterator<ACRWorkshopCargo> It(W);It;++It)
                if(It->Station==ACRWorkshopCargo::Fuel&&(!Drum.IsValid()||It->GetActorLocation().X>Drum->GetActorLocation().X))Drum=*It;
            for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(true);
        }
        if(!Drum.IsValid()||Frame>=360)
        {
            UE_LOG(LogTemp,Display,TEXT("CR_FX_REVIEW done=%d events=%d"),Frame,Seen);
            FPlatformMisc::RequestExitWithStatus(false,Seen==3?0:1);return;
        }
        const int32 Act=FMath::Max(0,Frame)/120,T=Frame-Act*120;
        FActorSpawnParameters S;S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const FTransform Track=Drum->GetActorTransform();
        auto Probe=[&]()
        {
            FHitResult H;
            if(W->LineTraceSingleByObjectType(H,Site+FVector(0,0,350),Site-FVector(0,0,200),FCollisionObjectQueryParams(ECC_WorldStatic),
                FCollisionQueryParams(SCENE_QUERY_STAT(BlastReviewBed),true)))return H.ImpactPoint.Z;
            return -500.;
        };
        if(Frame==-21||(T==0&&Act>0))
        {
            Site=Act==0?FVector(730,690,0):Act==1?FVector(-920,-810,0):Drum->GetActorLocation();
            const auto Place=Act==2?Track.TransformPosition({-1100.,16.,160.}):Site+FVector(0,Act==1?233.:0.,162.);
            const auto Yaw=Act==2?Track.Rotator():FRotator(0,Act==1?0.:22.,0);
            GroundBefore=Probe();
            Target=W->SpawnActor<ACRVehicle>(Place,Yaw,S);
            if(!Target.IsValid()){FPlatformMisc::RequestExitWithStatus(false,3);return;}
            Target->Configure(Act==0?ECRVehicleKind::Muscle:Act==1?ECRVehicleKind::Ricochet:ECRVehicleKind::Hornet);
            Target->ParkOnGround();
            HP=Target->Health;
        }
        auto* Car=Target.Get();
        if(Act==0&&T==24&&Car)Car->ShatterFromBomb();
        if(Act==1&&T==7)
        {
            const FVector From=Site+FVector(-1070,-415,393);
            const auto Dir=(Site-From).GetSafeNormal();
            auto* Orb=W->SpawnActor<ACRRocket>(From,Dir.Rotation(),S);
            if(Orb)Orb->Movement->Velocity=Dir*1850.;
        }
        if(Act==2&&T==4&&Car)
        {
            Car->bCoasting=true;Car->Collision->SetEnableGravity(true);Car->Collision->WakeAllRigidBodies();
            Car->Collision->SetPhysicsLinearVelocity(Track.GetRotation().GetForwardVector()*1330.);
        }
        const double A=FMath::SmoothStep(0.,118.,double(T));
        const double Over=FMath::SmoothStep(53.,117.,double(T));
        FVector Offset(356.-524.*A,-1340.+430.*Over,476.+748.*Over);
        if(Act==2)Offset=Track.TransformVectorNoScale(FVector(-420.+720.*A,1130.,436.+472.*Over));
        const FVector Aim=Site+FVector(0,Act==1?133.:0.,198.-138.*Over);
        Camera->SetActorLocationAndRotation(Aim+Offset,(-Offset).Rotation());
        Camera->GetCameraComponent()->SetFieldOfView(63.f);
        if(T==103)
        {
            float Radius=0.f;
            for(TActorIterator<ACRRocketScar> It(W);It;++It)
                if(FVector::Dist2D(Site,It->GetActorLocation())<145.)Radius=FMath::Max(Radius,It->Radius);
            const double Drop=GroundBefore-Probe();
            const int32 Dents=Car?Car->Dents.Num():0;
            const float Lost=Car?HP-Car->Health:0.f;
            const bool Good=Act==0?Radius>=249.f&&Drop>1.:Act==1?Radius>0.f&&Dents>0&&Lost>0.f:Lost>0.f;
            Seen+=int(Good);
            UE_LOG(LogTemp,Display,TEXT("CR_FX_REVIEW scene=%d scar_radius=%.1f depth=%.1f hp_loss=%.1f dents=%d passed=%d"),Act,Radius,Drop,Lost,Dents,int(Good));
        }
        if(Frame>=0)FScreenshotRequest::RequestScreenshot(Path/FString::Printf(TEXT("%04d.png"),Frame),false,false);
        ++Frame;Queue();
    }
};
}
void BlastProof(ACRBowl& Bowl)
{
    auto* W=Bowl.GetWorld();
    FString Output;
    if(!W||W->GetNetMode()!=NM_Standalone||GIsEditor||!CRWorkshopStart::Active(W)||!W->IsGameWorld()||
        !FParse::Value(FCommandLine::Get(),TEXT("CRBlastReview="),Output)||Output.IsEmpty()||Bowl.ActorHasTag(TEXT("CR_FX_Proof")))return;
    Bowl.Tags.Add(TEXT("CR_FX_Proof"));
    auto Take=MakeShared<FWreckReview>();
    Take->World=W;Take->Path=FPaths::ConvertRelativePathToFull(Output);
    IFileManager::Get().MakeDirectory(*Take->Path,true);
    Take->Queue();
}
}
