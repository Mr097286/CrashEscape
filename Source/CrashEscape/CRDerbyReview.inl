// Standalone visual audit only. Sequential frames per model show rest, loaded
// hinges, then three sight lines into the same empty opening after release.
#include "CRImpactLoad.h"
#include "CRPanelDebris.h"
namespace CRMountainWorkshop
{
namespace
{
struct FBayAudit : TSharedFromThis<FBayAudit>
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<ACameraActor> Camera;
    TWeakObjectPtr<ACRVehicle> Target;
    FString Path;
    int32 Frame=0,Errors=0;
    void Queue()
    {
        if(auto* W=World.Get())W->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([S=AsShared()](){S->Step();}));
    }
    void Step()
    {
        auto* W=World.Get();if(!W)return;
        auto* PC=Cast<ACRController>(W->GetFirstPlayerController());
        const auto* State=W->GetGameState<ACRGameState>();
        if(!PC||!State||State->IsStarting()||FScreenshotRequest::IsScreenshotRequested()){Queue();return;}
        if(!Camera.IsValid())
        {
            if(auto* HUD=PC->GetHUD())HUD->bShowHUD=false;
            PC->ConsoleCommand(TEXT("DisableAllScreenMessages"));
            Camera=W->SpawnActor<ACameraActor>();
            Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
            Camera->GetCameraComponent()->PostProcessSettings.bOverride_MotionBlurAmount=true;
            Camera->GetCameraComponent()->PostProcessSettings.MotionBlurAmount=0;
            PC->SetViewTarget(Camera.Get());
        }
        constexpr int N=UE_ARRAY_COUNT(CRMovingFleet::ActiveModels);
        const int I=Frame/58,T=Frame%58;
        auto View=[&](FVector Aim,FVector Offset,float Angle)
        {
            Camera->GetCameraComponent()->SetFieldOfView(Angle);
            Camera->SetActorLocationAndRotation(Aim+Offset,(-Offset).Rotation());
            if(PC->GetViewTarget()!=Camera.Get())PC->SetViewTarget(Camera.Get());
        };
        auto Shot=[&](int Id,bool UI=false)
        {
            FScreenshotRequest::RequestScreenshot(Path/FString::Printf(TEXT("%04d.png"),Id),UI,false);
        };
        FActorSpawnParameters S;
        S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        if(T==0&&Target.IsValid())Target->Destroy();
        if(I<N)
        {
            if(T==0)
            {
                Target=W->SpawnActor<ACRVehicle>(FVector(0,0,168),FRotator::ZeroRotator,S);
                if(!Target.IsValid()){FPlatformMisc::RequestExitWithStatus(false,2);return;}
                Target->Configure(CRMovingFleet::ActiveModels[I].Kind);Target->ParkOnGround();
                for(auto Part:Target->MechanicalParts)if(Part)Part->SetTextureForceResidentFlag(true);
            }
            if(!Target.IsValid()||!Target->MechanicalParts[0]){FPlatformMisc::RequestExitWithStatus(false,3);return;}
            auto& C=*Target.Get();
            const auto Zones=CRDentZones::ForVehicle(C,*C.MechanicalParts[0]);
            if(T==8||T==28)
            {
                const bool Last=T==28;
                const auto Hit=C.GetActorTransform().TransformPosition(Zones.FrontBumper.GetCenter());
                const CRImpactLoad::FSample Load{&C,FVector(-1,0,0),FVector(0,Last?.74:.12,0),Last?3060.f:3420.f};
                TGuardValue<const CRImpactLoad::FSample*> Scope(CRImpactLoad::Current,&Load);
                C.Damage(C.MaxHealth()*.017f,Hit,false,0,false,C.MaxHealth()*.249f);
                C.AdvanceDentAnimation(.51f);
                // Keep the detached debris out of the inspection camera.
                for(TActorIterator<ACRPanelDebris> It(W);It;++It)if(It->GetOwner()==&C)It->Destroy();
                const bool Gone=Zones.HasSeparateHood?C.IsPanelDetached(2):CRBonnetResponse::Lost(C);
                if(Gone!=Last)++Errors;
                UE_LOG(LogTemp,Display,TEXT("CR_BAY_SAMPLE index=%d kind=%d strike=%d released=%d"),I,int(C.Kind),Last?2:1,int(Gone));
            }
            const FVector Aim=C.GetActorTransform().TransformPosition(Zones.Hood.GetCenter()+FVector(0,0,-7));
            const double Scale=FMath::Clamp(Zones.Hood.GetExtent().Y/73.,.90,1.35);
            const FVector Offset=T<48?FVector(310,-250,211):T<53?FVector(345,94,83):FVector(65,275,348);
            View(Aim,Offset*Scale,53.f);
            if(T==7||T==27||T==47||T==52||T==57)Shot(5*I+(T==7?0:T==27?1:T==47?2:T==52?3:4));
        }
        else if(I==N)
        {
            if(T==0)
            {
                if(auto* HUD=PC->GetHUD())HUD->bShowHUD=true;
                PC->ApplyStartingVehicle();
                if(auto* D=Cast<ACRDriver>(PC->GetPawn()))D->HeldAbility=ECRPickupKind::Magnet;
                for(int J=-1;J<=1;++J)
                {
                    auto* Orb=W->SpawnActor<ACRPowerup>(FVector(0,235*J,112),FRotator::ZeroRotator,S);
                    Orb->Kind=J==0?ECRPickupKind::Magnet:J>0?ECRPickupKind::Shield:ECRPickupKind::Boost;
                    Orb->RefreshPickup();
                }
            }
            View(FVector(0,0,129),FVector(590,0,58),64.f);
            if(T==20)Shot(N*5);
            if(T==25)Shot(N*5+1,true);
        }
        else
        {
            UE_LOG(LogTemp,Display,TEXT("CR_BAY_DONE models=%d errors=%d"),N,Errors);
            FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);return;
        }
        ++Frame;Queue();
    }
};
}
void DerbyProof(ACRBowl& Bowl)
{
    auto* W=Bowl.GetWorld();
    FString Output;
    if(!W||W->GetNetMode()!=NM_Standalone||GIsEditor||!CRWorkshopStart::Active(W)||!W->IsGameWorld()||
        !FParse::Value(FCommandLine::Get(),TEXT("CRBayAudit="),Output)||Output.IsEmpty()||Bowl.ActorHasTag(TEXT("CR_BayAudit")))return;
    Bowl.Tags.Add(TEXT("CR_BayAudit"));
    auto Take=MakeShared<FBayAudit>();
    Take->World=W;Take->Path=FPaths::ConvertRelativePathToFull(Output);
    IFileManager::Get().MakeDirectory(*Take->Path,true);
    Take->Queue();
}
}
