#include "CRBowl.h"
#if !UE_BUILD_SHIPPING
#include "CRGame.h"
#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/HUD.h"
#include "TimerManager.h"
#include "CRWorkshopExtras.inl"
#endif

#if !UE_BUILD_SHIPPING
#include "CRGame.h"
#include "CRPickups.h"
#include "CRWorkshopStart.h"
#include "CRYardBase.h"
#include "CRYardBridge.h"
#include "AIController.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "CRDerbyReview.inl"
#include "CRBlastProof.inl"
#include "CRTrio.h"
#if UE_BUILD_DEVELOPMENT
#include "CRVergeProbe.inl"
#endif

namespace CRMountainWorkshop
{
namespace
{
// Standalone only. Run at a fixed simulation step (-benchmark -deterministic -fps=30).
// A frame is requested per game tick. An outstanding screenshot is never overwritten.
struct FWorkshopTake : TSharedFromThis<FWorkshopTake>
{
    static constexpr int32 Count=360;
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<ACameraActor> Camera;
    TWeakObjectPtr<AActor> OldView;
    TWeakObjectPtr<ACRDriver> Player;
    TWeakObjectPtr<AAIController> Pilot;
    TWeakObjectPtr<ACRVehicle> Lead;
    FTransform Bridge=FTransform(FRotator(0,-113.4,0),FVector(-2472,-5706,0));
    FString Folder;
    int32 Frame=0,Wait=0;
    bool bExit=false,bHUD=true;
    double Inward=-1400.;
    FVector Follow=FVector::ZeroVector;

    void Queue()
    {
        if(auto* W=World.Get())
            W->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Self=AsShared()](){ Self->Step(); }));
    }

    void Report(UWorld* W,bool Initial)
    {
        using namespace CRWorkshopStart;
        int32 Cars=0,Grid=0,Driven=0,Inside=0,Central=0,Bots=0,Items=0,Yard=0;
        double Best=DBL_MAX;
        const FVector CentreSlot=Slot(1).GetLocation();
        for(TActorIterator<ACRVehicle> It(W);It;++It)
        {
            ++Cars;
            if(It->Driver)++Driven;
            if(!It->ActorHasTag(GridTag))continue;
            ++Grid;
            if(It->GetActorLocation().SizeSquared2D()<FMath::Square(3200.))++Central;
            if(Edge(It->GetActorLocation())<0.)++Inside;
            const double R=FVector::DistSquared2D(It->GetActorLocation(),CentreSlot);
            if(Initial&&R<Best){Lead=*It;Best=R;}
        }
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot&&!It->IsA<ACRMonkey>())++Bots;
        for(TActorIterator<ACRPowerup> It(W);It;++It)++Items;
        for(TActorIterator<ACRYardBase> It(W);It;++It)
        {
            ++Yard;
            if(It->IsA<ACRYardBridge>())Bridge=It->GetActorTransform();
        }
        UE_LOG(LogTemp,Display,TEXT("CR_WORKSHOP_PROOF frame=%d cars=%d grid=%d driven=%d bots=%d pickups=%d yard=%d grid_inside=%d central=%d"),
            Frame,Cars,Grid,Driven,Bots,Items,Yard,Inside,Central);
        if(!Initial)return;
        // Test a vehicle-height corridor from every painted slot through its own
        // portal. Only static scenery can invalidate the launch lane.
        int32 Clear=0;
        for(int I=0;I<Starters;++I)
        {
            const FTransform T=Slot(I);
            const FVector A=T.TransformPosition(FVector(0,0,120));
            const FVector B=T.TransformPosition(FVector(Setback+850.,0,120));
            FHitResult Hit;
            if(!W->SweepSingleByObjectType(Hit,A,B,T.GetRotation(),FCollisionObjectQueryParams(ECC_WorldStatic),
                FCollisionShape::MakeBox(FVector(182,122,88)),FCollisionQueryParams(SCENE_QUERY_STAT(WorkshopGateProof),false)))
                ++Clear;
            else UE_LOG(LogTemp,Display,TEXT("CR_WORKSHOP_PROOF lane=%d blocked_by=%s component=%s at=%s"),I,
                *GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()),*Hit.ImpactPoint.ToString());
        }
        UE_LOG(LogTemp,Display,TEXT("CR_WORKSHOP_PROOF clear_lanes=%d/%d"),Clear,Starters);
    }

    void Begin(UWorld* W,ACRController* PC)
    {
        OldView=PC->GetViewTarget();
        if(auto* HUD=PC->GetHUD()){bHUD=HUD->bShowHUD;HUD->bShowHUD=false;}
        auto* Cam=W->SpawnActor<ACameraActor>();
        Camera=Cam;
        Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
        Cam->GetCameraComponent()->PostProcessSettings.bOverride_MotionBlurAmount=true;
        Cam->GetCameraComponent()->PostProcessSettings.MotionBlurAmount=0.f;
        // Borrow the normal starting seat only for the opt-in take. The very
        // same AI controller and vehicle logic as the rest of the field drive it.
        if(auto* D=Cast<ACRDriver>(PC->GetPawn());D&&!D->bBot&&!D->bDead)
        {
            PC->ApplyStartingVehicle();
            if(!D->Vehicle)
            {
                for(TActorIterator<ACRVehicle> It(W);It;++It)
                    if(It->ActorHasTag(CRWorkshopStart::GridTag)&&It->IsAvailable()&&
                       FVector::DistSquared2D(It->GetActorLocation(),D->GetActorLocation())<FMath::Square(600.))
                    {
                        PC->QueueStartingVehicle(int32(It->Kind));
                        PC->ApplyStartingVehicle();
                        break;
                    }
            }
            if(D->Vehicle)
            {
                if(auto* AI=W->SpawnActor<AAIController>())
                {
                    PC->UnPossess();
                    D->bBot=true;
                    AI->Possess(D);
                    if(AI->GetPawn()==D){Pilot=AI;Player=D;}
                    else{D->bBot=false;AI->Destroy();PC->Possess(D);}
                }
            }
        }
        UE_LOG(LogTemp,Display,TEXT("CR_WORKSHOP_PROOF pilot=%d step=%.6f"),int(Pilot.IsValid()),W->GetDeltaSeconds());
        PC->SetViewTarget(Cam);
    }

    void Compose(ACRController* PC)
    {
        const auto Progress=[this](int A,int B)
        {
            const double T=FMath::Clamp(double(Frame-A)/double(B-A),0.,1.);
            return .4*T+.6*T*T*(3.-2.*T);
        };
        FVector Eye,Aim;
        float Fov;
        const bool Teams=CRTrio::Active(World.Get());
        if(Teams&&Frame<90)
        {
            const bool Orange=Frame>=45;
            const auto Road=CRWorkshopStart::Gate(Orange?2:0);
            const double T=Progress(Orange?45:0,Orange?89:44);
            Aim=Road.TransformPosition({-1200.,0.,128.});
            Eye=Road.TransformPosition({750.-370.*T,-755.+670.*T,623.-285.*T});
            Fov=64.f;
        }
        else if(Frame<90)
        {
            // Start above the west entry, looking across the full bowl to the garage.
            const double T=Progress(0,89);
            Eye=FVector(-22700.+4250.*T,-5350.+7140.*T,15800.-3480.*T);
            Aim=FVector(590.+220.*T,0,520);
            Fov=float(65.+3.*T);
        }
        else if(Teams&&Frame>=145)
        {
            const double T=Progress(145,359);
            const double Shrink=FMath::SmoothStep(148.,248.,double(Frame));
            FVector Group(0,0,0);
            double N=0.;
            for(TActorIterator<ACRVehicle> It(World.Get());It;++It)if(It->Driver)
            {
                const auto P=It->GetActorLocation();
                const double Weight=1./(1.+P.SizeSquared2D()/FMath::Square(3300.));
                Group+=P*Weight;N+=Weight;
            }
            if(N>0.)Follow=FMath::Lerp(Follow,Group/N,.055);
            Aim=FVector(Follow.X,Follow.Y,125.);
            const double Dist=7200.-2680.*Shrink;
            Eye=Aim+FVector(-Dist*FMath::Sin(1.13*T),-Dist*FMath::Cos(1.13*T),7420.-5020.*Shrink);
            Fov=74.f;
        }
        else if(Frame<177)
        {
            // Dolly backwards on the inside of gate one. The three front grilles
            // and the workshop behind the starting line stay in the same shot.
            const double T=Progress(90,176);
            const auto Gate=CRWorkshopStart::Gate(0);
            if(Lead.IsValid())
            {
                const double Position=Gate.InverseTransformPosition(Lead->GetActorLocation()).X;
                Inward=FMath::Lerp(Inward,FMath::Clamp(Position,-1400.,6200.),.33);
            }
            Aim=Gate.TransformPosition({Inward,0,136.});
            Eye=Gate.TransformPosition({Inward+2390.-430.*T,-675.+1140.*T,435.+390.*T});
            Fov=62.f;
        }
        else if(Frame<240)
        {
            const double T=Progress(177,239);
            // Follow the centre of play, not a scripted collision.
            FVector Sum=FVector::ZeroVector;
            double Weight=0.;
            for(TActorIterator<ACRVehicle> It(World.Get());It;++It)
            {
                if(!It->Driver)continue;
                const auto P=It->GetActorLocation();
                const double K=1./(1.+P.SizeSquared2D()/FMath::Square(1800.));
                Sum+=P*K;
                Weight+=K;
            }
            if(Weight>0.)Follow=FMath::Lerp(Follow,(Sum/Weight).GetClampedToMaxSize2D(1250.),.065);
            Aim=FVector(Follow.X,Follow.Y,115.);
            Eye=Aim+FVector(-3900.+2550.*T,-5120.+1380.*T,4130.-2100.*T);
            Fov=float(75.-6.*T);
        }
        else if(Frame<300)
        {
            const double T=Progress(240,299);
            Eye=FVector(8630.+640.*T,-1580.+2110.*T,1430.-550.*T);
            Aim=FVector(13300.,-110.+175.*T,492.);
            Fov=float(78.+4.*T);
        }
        else
        {
            // Work in the built bridge's own frame so a changed mounting
            // elevation never buries the camera inside the road.
            const double T=Progress(300,359);
            Eye=Bridge.TransformPosition({1640.-2110.*T,-328.+493.*T,752.-205.*T});
            Aim=Bridge.TransformPosition({-1780.-1920.*T,0.,131.+95.*T});
            Fov=float(68.+7.*T);
        }
        Camera->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
        Camera->GetCameraComponent()->SetFieldOfView(Fov);
        if(PC->GetViewTarget()!=Camera.Get())PC->SetViewTarget(Camera.Get());
        if((Frame==0||Frame==90||(Teams?(Frame==45||Frame==145):(Frame==177||Frame==240||Frame==300)))&&PC->PlayerCameraManager)
            PC->PlayerCameraManager->SetGameCameraCutThisFrame();
    }

    void Finish(ACRController* PC,bool Success)
    {
        if(PC)
        {
            if(Pilot.IsValid())
            {
                Pilot->UnPossess();
                Pilot->Destroy();
                if(Player.IsValid()){Player->bBot=false;PC->Possess(Player.Get());}
            }
            if(OldView.IsValid())PC->SetViewTarget(OldView.Get());
            if(Camera.IsValid())if(auto* HUD=PC->GetHUD())HUD->bShowHUD=bHUD;
            if(Camera.IsValid())Camera->Destroy();
        }
        UE_LOG(LogTemp,Display,TEXT("CR_WORKSHOP_PROOF finished=%d frames=%d"),int(Success),Frame);
        if(bExit)FPlatformMisc::RequestExitWithStatus(false,Success?0:1);
    }

    void Step()
    {
        UWorld* W=World.Get();
        if(!W)return;
        auto* PC=Cast<ACRController>(W->GetFirstPlayerController());
        const auto* State=W->GetGameState<ACRGameState>();
        if(!PC||!State||State->bLobby||State->bWaitingForHost||(!Camera.IsValid()&&!PC->GetPawn())||
            FScreenshotRequest::IsScreenshotRequested())
        {
            if(++Wait>600){Finish(PC,false);return;}
            Queue();return;
        }
        Wait=0;
        if(!Camera.IsValid())
        {
            Report(W,true);
            if(FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))){Finish(PC,true);return;}
            Begin(W,PC);
        }
        if(Frame==Count)
        {
            Report(W,false);
            int32 Saved=0;
            for(int32 I=0;I<Count;++I)
                if(IFileManager::Get().FileSize(*(Folder/FString::Printf(TEXT("%04d.png"),I)))>0)++Saved;
            UE_LOG(LogTemp,Display,TEXT("CR_WORKSHOP_PROOF saved=%d/%d"),Saved,Count);
            Finish(PC,Saved==Count);
            return;
        }
        if(Frame==120||Frame==150||Frame==177||Frame==210||Frame==240)Report(W,false);
        Compose(PC);
        const FString File=Folder/FString::Printf(TEXT("%04d.png"),Frame++);
        FScreenshotRequest::RequestScreenshot(File,false,false);
        Queue();
    }
};
}

void Proof(ACRBowl& Bowl)
{
#if UE_BUILD_DEVELOPMENT
    if(!GIsEditor&&FParse::Param(FCommandLine::Get(),TEXT("CRVergeRun")))
    {
        UWorld* ProbeWorld=Bowl.GetWorld();
        if(ProbeWorld&&ProbeWorld->WorldType==EWorldType::Game&&ProbeWorld->GetNetMode()==NM_Standalone&&CRWorkshopStart::Active(ProbeWorld))
        {
            CRVergeProbe(&Bowl);
            return;
        }
    }
#endif
    Extras(Bowl.GetWorld());
    DerbyProof(Bowl);
    BlastProof(Bowl);
    UWorld* W=Bowl.GetWorld();
    FString Output;
    if(!W||W->GetNetMode()!=NM_Standalone||!CRWorkshopStart::Active(W)||!W->IsGameWorld()||
       !FParse::Value(FCommandLine::Get(),TEXT("CRWorkshopProof="),Output)||Output.IsEmpty())return;
    if(Bowl.ActorHasTag(TEXT("CR_WorkshopTake")))return;
    Bowl.Tags.Add(TEXT("CR_WorkshopTake"));
    auto Take=MakeShared<FWorkshopTake>();
    Take->World=W;
    Take->Folder=FPaths::ConvertRelativePathToFull(Output);
    Take->bExit=!GIsEditor&&FParse::Param(FCommandLine::Get(),TEXT("CRWorkshopProofExit"));
    if(!IFileManager::Get().MakeDirectory(*Take->Folder,true))
    {
        UE_LOG(LogTemp,Error,TEXT("CR_WORKSHOP_PROOF cannot create output folder"));
        if(Take->bExit)FPlatformMisc::RequestExitWithStatus(false,1);
        return;
    }
    Take->Queue();
}
}
#else
namespace CRMountainWorkshop { void Proof(ACRBowl&){} }
#endif

