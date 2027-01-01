#pragma once
#include "CRBowl.h"
#include "CRGame.h"
#include "CRSoftFloor.h"
#include "Components/BoxComponent.h"
#include "TimerManager.h"

// Standalone, unoccupied map. Both drivers approach y=0 from the inner ring.
// Only the initial parked pose uses ParkOnGround. All travel uses game inputs.
static void CRVergeProbe(ACRBowl* B)
{
    if(!B||B->ActorHasTag(TEXT("CR_VergeProbe")))return;
    B->Tags.Add(TEXT("CR_VergeProbe"));
    struct FVergeRun : TSharedFromThis<FVergeRun>
    {
        struct FRun
        {
            TWeakObjectPtr<ACRVehicle> Car;
            int32 Next=0,AtSeam=0,OnClay=0,MinEdge=4,MinSlope=4,Air=0;
            double EdgeVz=0.,SlopeVz=0.,PeakUp=0.,Path=0.,StartZ=0.;
            FVector Last=FVector::ZeroVector;
            bool Done=false;
        };
        FRun Runs[2];
        TWeakObjectPtr<ACameraActor> Camera;
        FString Folder;
        int32 Frame=0;
        TWeakObjectPtr<ACRBowl> Track;
        double Elapsed=0.,Start=-1.;
        bool Passed=true;
        void Queue()
        {
            if(auto* Bowl=Track.Get())
                Bowl->GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([Self=AsShared()](){ Self->Run(); }));
        }
        void Finish(bool Ok,const TCHAR* Why)
        {
            UE_LOG(LogTemp,Display,TEXT("VERGE result=%d reason=%s elapsed_s=%.2f samples=%d,%d frames=%d"),int(Ok),Why,Elapsed,Runs[0].Next,Runs[1].Next,Frame);
            FPlatformMisc::RequestExitWithStatus(false,Ok?0:1);
        }
        void Run()
        {
            auto* Bowl=Track.Get();
            if(!Bowl){Finish(false,TEXT("map_lost"));return;}
            auto* W=Bowl->GetWorld();
            Elapsed+=W->GetDeltaSeconds();
            if(Elapsed>22.){Finish(false,TEXT("timeout"));return;}
            const auto* State=W->GetGameState<ACRGameState>();
            if(!State||State->bLobby||State->bWaitingForHost||State->IsStarting()){Queue();return;}
            if(State->bOver){Finish(false,TEXT("round_ended"));return;}
            if(Start<0.)
            {
                Start=Elapsed;
                if(FParse::Value(FCommandLine::Get(),TEXT("CRSurfaceLook="),Folder)&&!Folder.IsEmpty())
                {
                    Folder=FPaths::ConvertRelativePathToFull(Folder);
                    if(!IFileManager::Get().MakeDirectory(*Folder,true)){Finish(false,TEXT("recording_folder"));return;}
                    if(auto* PC=W->GetFirstPlayerController())
                    {
                        if(auto* HUD=PC->GetHUD())HUD->bShowHUD=false;
                        PC->ConsoleCommand(TEXT("DisableAllScreenMessages"));
                        Camera=W->SpawnActor<ACameraActor>();
                        if(!Camera.IsValid()){Finish(false,TEXT("no_camera"));return;}
                        auto* Lens=Camera->GetCameraComponent();
                        Lens->SetConstraintAspectRatio(false);
                        Lens->PostProcessSettings.bOverride_MotionBlurAmount=true;
                        Lens->PostProcessSettings.MotionBlurAmount=0.f;
                        Lens->SetFieldOfView(67.f);
                        PC->SetViewTarget(Camera.Get());
                    }
                    else {Finish(false,TEXT("no_camera_controller"));return;}
                }
                FActorSpawnParameters S;
                S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                for(int32 I=0;I<2;++I)
                {
                    const FRotator Yaw(0,I?180.:0.,0);
                    auto* V=W->SpawnActor<ACRVehicle>(FVector(I?7500.:-7500.,0,172),Yaw,S);
                    if(!V){Finish(false,TEXT("spawn"));return;}
                    V->Configure(I?ECRVehicleKind::Armored:ECRVehicleKind::Ricochet);
                    V->ParkOnGround();
                    auto* D=W->SpawnActor<ACRDriver>(V->GetActorLocation()+FVector(0,250,42),Yaw,S);
                    if(!D||!D->Enter(V)||!V->UsesRigidBody()){Finish(false,TEXT("driver_or_physics"));return;}
                    Runs[I].Car=V;
                    Runs[I].Last=V->GetActorLocation();
                }
            }
            if(Camera.IsValid()&&Runs[0].Car.IsValid())
            {
                const auto P=Runs[0].Car->GetActorLocation();
                const double Drive=FMath::Max(0.,Elapsed-Start-.5);
                const double Head=FMath::SmoothStep(0.,3.8,Drive);
                const double Up=FMath::SmoothStep(1.05,4.36,Drive);
                const double Bank=CRSoftFloor::Z(P.X,P.Y);
                FVector Eye(P.X+133.-1120.*Head,805.-535.*Head,Bank+132.+228.*Up);
                FVector Focus(P.X+115.+95.*Up,0.,Bank+54.+16.*Head);
                Camera->SetActorLocationAndRotation(Eye,(Focus-Eye).Rotation());
                if(auto* PC=W->GetFirstPlayerController())if(PC->GetViewTarget()!=Camera.Get())PC->SetViewTarget(Camera.Get());
                if(Elapsed-Start>.32&&!FScreenshotRequest::IsScreenshotRequested())
                    FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("roll%03d.png"),Frame++),false,false);
            }
            if(Elapsed-Start<.5){Queue();return;}
            int32 Completed=0;
            for(int32 I=0;I<2;++I)
            {
                auto& R=Runs[I];
                auto* V=R.Car.Get();
                if(!V||!V->Driver||V->IsTeleporting()||V->Health<=0||!V->Collision->IsSimulatingPhysics())
                {Finish(false,TEXT("drive_interrupted"));return;}
                const FVector P=V->GetActorLocation(),Vel=V->GetVelocity();
                const double Speed=Vel.Size2D();
                if(R.Done){V->SetDriveInput(Speed>130.?-.6f:0.f,0.f);++Completed;continue;}
                const double Delta=FVector::Dist2D(P,R.Last);
                if(Delta>450.){Finish(false,TEXT("position_jump"));return;}
                R.Path+=Delta;
                R.Last=P;
                const double X=I?P.X:-P.X;
                const int32 Contact=int32(V->GroundedWheels);
                if(X<=7050.)
                {
                    const bool Edge=X>=6470.;
                    if(Edge)++R.AtSeam;else ++R.OnClay;
                    auto& MinWheels=Edge?R.MinEdge:R.MinSlope;
                    auto& Peak=Edge?R.EdgeVz:R.SlopeVz;
                    MinWheels=FMath::Min(MinWheels,Contact);
                    Peak=FMath::Max(Peak,FMath::Abs(Vel.Z));
                    R.PeakUp=FMath::Max(R.PeakUp,Vel.Z);
                    if(!Contact)++R.Air;
                }
                constexpr double Marks[]={7260.,6760.,6200.,4550.,2500.,910.};
                if(R.Next<int32(UE_ARRAY_COUNT(Marks))&&X<=Marks[R.Next])
                {
                    FHitResult H;
                    const FCollisionQueryParams Query(SCENE_QUERY_STAT(VergeGround),false,V);
                    if(!Bowl->TraceSurface(H,P+FVector(0,0,150),P-FVector(0,0,430),Query))
                    {Finish(false,TEXT("ground_missing"));return;}
                    if(!R.Next)R.StartZ=H.ImpactPoint.Z;
                    UE_LOG(LogTemp,Display,TEXT("VERGE car=%s mark=%d xyz_cm=(%.0f,%.0f,%.1f) ground_cm=%.1f wheels=%d vz_cm_s=%.1f kmh=%.1f"),
                        I?TEXT("Armored"):TEXT("Ricochet"),R.Next,P.X,P.Y,P.Z,H.ImpactPoint.Z,Contact,Vel.Z,Speed*.036);
                    if(++R.Next==int32(UE_ARRAY_COUNT(Marks)))
                    {
                        const double Drop=R.StartZ-H.ImpactPoint.Z;
                        const bool Ok=R.AtSeam>0&&R.OnClay>0&&R.MinEdge>=2&&R.MinSlope>=2&&R.Path>6000.&&Drop>45.;
                        UE_LOG(LogTemp,Display,TEXT("VERGE summary side=%d ok=%d m=%.1f drop_cm=%.1f seam_samples=%d slope_samples=%d edge_min=%d slope_min=%d air_frames=%d edge_max_abs_vz=%.1f slope_max_abs_vz=%.1f max_up=%.1f"),
                            I?1:-1,int(Ok),R.Path*.01,Drop,R.AtSeam,R.OnClay,R.MinEdge,R.MinSlope,R.Air,R.EdgeVz,R.SlopeVz,R.PeakUp);
                        Passed&=Ok;
                        R.Done=true;++Completed;
                        V->SetDriveInput(-.6f,0.f);
                        continue;
                    }
                }
                V->SetDriveInput(FMath::Clamp(float((1550.-Speed)/320.),0.f,1.f),0.f);
            }
            if(Completed==2){Finish(Passed,Passed?TEXT("crossed"):TEXT("check_contact_or_profile"));return;}
            Queue();
        }
    };
    auto Test=MakeShared<FVergeRun>();Test->Track=B;Test->Queue();
}
