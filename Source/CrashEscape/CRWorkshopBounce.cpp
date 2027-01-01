#if !UE_BUILD_SHIPPING
#include "CRWorkshopBoundary.h"
#include "CRGame.h"
#include "CRWorkshopStart.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "TimerManager.h"
#include "UnrealClient.h"

namespace CRWorkshopBoundary
{
namespace
{
    // One opt-in, non-networked shot. Set the initial approach velocity once.
    // The impact, rebound and pulse all come from the normal gameplay actor.
    struct FBounceTake : TSharedFromThis<FBounceTake>
    {
        static constexpr int32 Count=120;
        TWeakObjectPtr<UWorld> World;
        TWeakObjectPtr<ACameraActor> Camera;
        TWeakObjectPtr<AActor> OldView;
        TWeakObjectPtr<ACRVehicle> Rally;
        TWeakObjectPtr<UProceduralMeshComponent> Pulse;
        FString Folder;
        FVector Goal,Normal,Side,Aim;
        int32 Frame=-35,Wait=0,Contact=INDEX_NONE,LitFrames=0;
        double LastApproach=0.,Incoming=0.,Rebound=0.,Gap=0.;
        bool bHUD=true;

        void Queue()
        {
            if(auto* W=World.Get())W->GetTimerManager().SetTimerForNextTick(
                FTimerDelegate::CreateLambda([Self=AsShared()](){Self->Step();}));
        }

        bool Prepare(UWorld* W,APlayerController* PC)
        {
            for(TActorIterator<ACRWorkshopBoundary> It(W);It;++It)
                Pulse=It->FindComponentByClass<UProceduralMeshComponent>();
            if(!Pulse.IsValid())return false;
            const double A=FMath::DegreesToRadians(252.);
            Goal=FVector(18400.*FMath::Cos(A),15700.*FMath::Sin(A),0.);
            Normal=FVector(FMath::Cos(A)/18400.,FMath::Sin(A)/15700.,0.).GetSafeNormal(1.e-16);
            Side=FVector(-Normal.Y,Normal.X,0.);
            const FVector Travel=(Normal+Side*.19).GetSafeNormal();
            const FVector Start=Goal-Travel*4070.+FVector(0,0,145);
            FActorSpawnParameters S;
            S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
            Rally=W->SpawnActor<ACRVehicle>(Start,Travel.Rotation(),S);
            if(!Rally.IsValid())return false;
            Rally->Configure(ECRVehicleKind::Ricochet);
            Rally->ParkOnGround();
            for(auto& Mesh:Rally->MechanicalParts)if(Mesh)Mesh->SetTextureForceResidentFlag(true);
            OldView=PC->GetViewTarget();
            if(auto* HUD=PC->GetHUD()){bHUD=HUD->bShowHUD;HUD->bShowHUD=false;}
            Camera=W->SpawnActor<ACameraActor>();
            if(!Camera.IsValid())return false;
            auto* Lens=Camera->GetCameraComponent();
            Lens->SetConstraintAspectRatio(false);
            Lens->PostProcessSettings.bOverride_MotionBlurAmount=true;
            Lens->PostProcessSettings.MotionBlurAmount=0.f;
            PC->ConsoleCommand(TEXT("DisableAllScreenMessages"));
            Aim=Rally->GetActorLocation()+Normal*245.+FVector(0,0,55.);
            PC->SetViewTarget(Camera.Get());
            if(PC->PlayerCameraManager)PC->PlayerCameraManager->SetGameCameraCutThisFrame();
            UE_LOG(LogTemp,Display,TEXT("CR_BOUNCE_START dt=%.6f car=%s target=%s"),W->GetDeltaSeconds(),*Rally->GetActorLocation().ToString(),*Goal.ToString());
            return true;
        }

        void Compose(APlayerController* PC)
        {
            const FVector Car=Rally->GetActorLocation();
            const double U=FMath::SmoothStep(0.,double(Count-1),double(Frame));
            const double Close=1.-FMath::SmoothStep(480.,2100.,(Goal-Car)|Normal);
            const FVector Track=Car+Normal*245.+FVector(0,0,55.);
            const FVector Focus=FMath::Lerp(Track,Goal+FVector(0,0,277),.63*Close);
            Aim=FMath::Lerp(Aim,Focus,.235);
            const FVector Eye=Aim-Normal*(1180.+350.*U)-Side*(1360.-545.*U)+FVector(0,0,610.-216.*U);
            Camera->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());
            Camera->GetCameraComponent()->SetFieldOfView(float(52.+6.*Close));
            if(PC->GetViewTarget()!=Camera.Get())PC->SetViewTarget(Camera.Get());
        }

        void Finish(APlayerController* PC,bool Clean)
        {
            if(PC&&Camera.IsValid())
            {
                if(OldView.IsValid())PC->SetViewTarget(OldView.Get());
                if(auto* HUD=PC->GetHUD())HUD->bShowHUD=bHUD;
                Camera->Destroy();
            }
            if(Rally.IsValid())Rally->Destroy();
            int32 Saved=0;
            for(int32 I=0;I<Count;++I)
                if(IFileManager::Get().FileSize(*(Folder/FString::Printf(TEXT("%04d.png"),I)))>0)++Saved;
            const bool Success=Clean&&Saved==Count&&Contact!=INDEX_NONE&&LitFrames>=4&&Incoming>300.&&Rebound>60.;
            UE_LOG(LogTemp,Display,TEXT("CR_BOUNCE_END success=%d saved=%d/%d contact=%d waveframes=%d normal_in_cmps=%.1f normal_out_cmps=%.1f"),
                int(Success),Saved,Count,Contact,LitFrames,Incoming,Rebound);
            if(!GIsEditor)FPlatformMisc::RequestExitWithStatus(false,Success?0:1);
        }

        void Step()
        {
            UWorld* W=World.Get();if(!W)return;
            APlayerController* PC=W->GetFirstPlayerController();
            const auto* State=W->GetGameState<ACRGameState>();
            if(!PC||!State||State->bLobby||State->bWaitingForHost||State->IsStarting()||W->GetTimeSeconds()<3.35||
               FScreenshotRequest::IsScreenshotRequested())
            {
                if(++Wait>600){Finish(PC,false);return;}
                Queue();return;
            }
            Wait=0;
            if(!Camera.IsValid()&&!Prepare(W,PC)){Finish(PC,false);return;}
            if(!Rally.IsValid()||!Pulse.IsValid()){Finish(PC,false);return;}
            if(Frame==Count){Finish(PC,true);return;}
            if(Frame==0)
            {
                Rally->bCoasting=true;
                Rally->Collision->SetEnableGravity(true);
                Rally->Collision->WakeAllRigidBodies();
                Rally->Collision->SetPhysicsLinearVelocity(Rally->GetActorForwardVector()*2330.);
            }
            Compose(PC);
            if(Frame>=0)
            {
                const double Speed=Rally->Collision->GetPhysicsLinearVelocity()|Normal;
                Gap=(Goal-Rally->GetActorLocation())|Normal;
                if(Pulse->IsVisible()&&Pulse->GetNumSections()>0)
                {
                    if(Contact==INDEX_NONE)
                    {
                        Contact=Frame;Incoming=LastApproach;
                        UE_LOG(LogTemp,Display,TEXT("CR_BOUNCE_HIT frame=%d before=%.1f after=%.1f cmps gap=%.1f"),Frame,Incoming,Speed,Gap);
                    }
                    ++LitFrames;
                }
                if(Contact!=INDEX_NONE)Rebound=FMath::Max(Rebound,-Speed);
                if(Speed>0.)LastApproach=Speed;
                if(Frame%12==0)
                    UE_LOG(LogTemp,Display,TEXT("CR_BOUNCE f=%d toward=%.1f gap=%.1f height=%.1f lit=%d"),Frame,Speed,Gap,Rally->GetActorLocation().Z,int(Pulse->IsVisible()));
                FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("%04d.png"),Frame),false,false);
            }
            ++Frame;Queue();
        }
    };
}

void BounceProof(UWorld* W)
{
    FString Out;
    if(!W||W->GetNetMode()!=NM_Standalone||!W->IsGameWorld()||!CRWorkshopStart::Active(W)||
       !FParse::Value(FCommandLine::Get(),TEXT("CRWorkshopBounce="),Out)||Out.IsEmpty())return;
    auto Take=MakeShared<FBounceTake>();
    Take->World=W;
    Take->Folder=FPaths::ConvertRelativePathToFull(Out);
    if(!IFileManager::Get().MakeDirectory(*Take->Folder,true))
    {
        UE_LOG(LogTemp,Error,TEXT("CR_BOUNCE cannot create recording directory"));
        if(!GIsEditor)FPlatformMisc::RequestExitWithStatus(false,1);
        return;
    }
    Take->Queue();
}
}
#endif
