// Opt-in local capture. No AI or player inputs are altered in normal matches.
#if !UE_BUILD_SHIPPING
#include "CRWorkshopRack.h"
#include "CRWorkshopCargo.h"
#include "CRSalvageLook.h"
#include "CRMagnetSalvage.h"
#include "CRBonnetResponse.h"
#include "CRMovingFleetData.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
namespace CRMountainWorkshop
{
namespace
{
struct FExtraTake : TSharedFromThis<FExtraTake>
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<ACameraActor> Cam;
    TWeakObjectPtr<ACRVehicle> Receiver,Donor,Striker,Below;
    TWeakObjectPtr<ACRWorkshopRack> Rack;
    TWeakObjectPtr<ACRWorkshopCargo> Hook;
    FString Path;
    int32 Frame=-26;
    static constexpr int32 Length=355;
    void Queue()
    {
        if(auto* W=World.Get())W->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateLambda([S=AsShared()](){S->Step();}));
    }
    ACRVehicle* Place(ECRVehicleKind Kind,FVector P,FRotator Yaw,bool Drive)
    {
        auto* W=World.Get();FActorSpawnParameters S;
        S.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Car=W->SpawnActor<ACRVehicle>(P+FVector(0,0,161.),Yaw,S);
        if(!Car)return nullptr;
        Car->Configure(Kind);Car->ParkOnGround();
        if(Drive)if(auto* D=W->SpawnActor<ACRDriver>(Car->GetActorLocation()+FVector(0,0,208.),Yaw,S))D->Enter(Car);
        for(auto Part:Car->MechanicalParts)if(Part)Part->SetTextureForceResidentFlag(true);
        return Car;
    }
    void Step()
    {
        UWorld* W=World.Get();if(!W)return;
        auto* PC=W->GetFirstPlayerController();
        const auto* S=W->GetGameState<ACRGameState>();
        if(!PC||!S||S->IsStarting()||FScreenshotRequest::IsScreenshotRequested()){Queue();return;}
        if(!Cam.IsValid())
        {
            for(TActorIterator<ACRWorkshopRack> It(W);It;++It)Rack=*It;
            for(TActorIterator<ACRWorkshopCargo> It(W);It;++It)if(It->Station==ACRWorkshopCargo::Steel&&
                (!Hook.IsValid()||It->GetActorLocation().X<Hook->GetActorLocation().X))Hook=*It;
            if(!Rack.IsValid()||!Hook.IsValid()){UE_LOG(LogTemp,Error,TEXT("CR_DEMO missing rack or crate"));FPlatformMisc::RequestExitWithStatus(false,2);return;}
            if(auto* HUD=PC->GetHUD())HUD->bShowHUD=false;
            PC->ConsoleCommand(TEXT("DisableAllScreenMessages"));
            Cam=W->SpawnActor<ACameraActor>();
            Cam->GetCameraComponent()->SetConstraintAspectRatio(false);
            Cam->GetCameraComponent()->PostProcessSettings.bOverride_MotionBlurAmount=true;
            Cam->GetCameraComponent()->PostProcessSettings.MotionBlurAmount=0;
            PC->SetViewTarget(Cam.Get());
            Receiver=Place(ECRVehicleKind::Ricochet,FVector(0,0,0),FRotator::ZeroRotator,true);
            Donor=Place(ECRVehicleKind::Hornet,FVector(180,-665,0),FRotator(0,18,0),false);
            if(!Receiver.IsValid()||!Donor.IsValid()){FPlatformMisc::RequestExitWithStatus(false,3);return;}
            auto& C=*Receiver.Get();
            C.Health=C.MaxHealth()*.43f;Donor->Health=Donor->MaxHealth()*.32f;
            C.DetachedModules|=CRBonnetResponse::CutDetached;
            const auto* M=CRMovingFleet::Find(C.Kind);
            if(M)for(int I=0;I<M->Count;++I)if(M->Parts[I].Type==2&&M->Parts[I].Offset.X>0.&&M->Parts[I].Offset.Y>0.)C.DetachedMechanical|=1u<<I;
            C.Refresh();Donor->Refresh();
            UE_LOG(LogTemp,Display,TEXT("CR_DEMO before hp=%.1f lost=%d wheels=%d"),C.Health,int(CRBonnetResponse::Lost(C)),C.MissingMechanicalWheels());
        }
        if(Frame==28)
        {
            const bool Started=CRMagnetSalvage::Activate(*Receiver.Get());
            UE_LOG(LogTemp,Display,TEXT("CR_DEMO magnet activated=%d"),int(Started));
        }
        if(Frame==76)
        {
            TInlineComponentArray<UCRSalvageLook*> Parts(Receiver.Get());
            TInlineComponentArray<UStaticMeshComponent*> Pieces(Receiver.Get());
            for(auto* M:Pieces)if(M->ComponentHasTag(TEXT("CR_MagneticPart"))||M->ComponentHasTag(TEXT("CR_LiftBonnet")))
                UE_LOG(LogTemp,Display,TEXT("CR_DEMO mesh=%s visible=%d hidden=%d mat=%s"),*GetNameSafe(M->GetStaticMesh().Get()),int(M->GetVisibleFlag()),int(M->bHiddenInGame),*GetNameSafe(M->GetMaterial(0)));
            UE_LOG(LogTemp,Display,TEXT("CR_DEMO fitted=%d hp=%.1f lost=%d wheels=%d"),Parts.Num(),Receiver->Health,
                int(CRBonnetResponse::Lost(*Receiver.Get())),Receiver->MissingMechanicalWheels());
        }
        if(Frame==84)
        {
            const auto T=Rack->GetActorTransform();
            Striker=Place(ECRVehicleKind::Bizon,T.TransformPosition({2120.,-50.,0.}),(-T.GetRotation().GetForwardVector()).Rotation(),false);
        }
        if(Frame==98&&Striker.IsValid())
        {
            Striker->bCoasting=true;Striker->Collision->WakeAllRigidBodies();
            Striker->Collision->SetPhysicsLinearVelocity(Striker->GetActorForwardVector()*2030.);
        }
        if(Frame==215)
        {
            const auto T=Hook->GetActorTransform();
            Below=Place(ECRVehicleKind::Muscle,T.TransformPosition({-1930,0,0}),T.Rotator(),true);
        }
        if(Frame==235&&Below.IsValid())
        {
            Below->Collision->WakeAllRigidBodies();
            Below->Collision->SetPhysicsLinearVelocity(Below->GetActorForwardVector()*1480.);
        }
        if(Frame==Length)
        {
            int Count=0;
            for(int I=0;I<Length;++I)if(IFileManager::Get().FileSize(*(Path/FString::Printf(TEXT("%04d.png"),I)))>0)++Count;
            UE_LOG(LogTemp,Display,TEXT("CR_DEMO capture=%d rack=%d crateCarHealth=%.1f dents=%d"),Count,int(Rack->Gone),
                Below.IsValid()?Below->Health:-1.f,Below.IsValid()?Below->Dents.Num():-1);
            FPlatformMisc::RequestExitWithStatus(false,Count==Length?0:4);return;
        }
        FVector Eye,Aim;
        if(Frame<96)
        {
            const double T=FMath::Max(0.,Frame/96.);
            Eye=FVector(878.-410.*T,661.+41.*T,528.-211.*T);Aim=Receiver->GetActorLocation()+FVector(47.,-210.+215.*T,14.);
        }
        else if(Frame<231)
        {
            const auto T=Rack->GetActorTransform();
            const double U=(Frame-96)/135.;
            Eye=T.TransformPosition({1780.-285.*U,-1680.-180.*U,968.-250.*U});
            Aim=T.TransformPosition({408.+232.*U,-32.,389.-178.*U});
        }
        else
        {
            const auto T=Hook->GetActorTransform();
            const double U=(Frame-231)/124.;
            Eye=T.TransformPosition({670.-150.*U,1850.-610.*U,775.-355.*U});
            Aim=T.TransformPosition({-282.+384.*U,0,331.-118.*U});
        }
        Cam->SetActorLocationAndRotation(Eye,(Aim-Eye).Rotation());Cam->GetCameraComponent()->SetFieldOfView(Frame<96?57.f:69.f);
        if(Frame==0||Frame==96||Frame==231)if(PC->PlayerCameraManager)PC->PlayerCameraManager->SetGameCameraCutThisFrame();
        if(Frame>=0)FScreenshotRequest::RequestScreenshot(Path/FString::Printf(TEXT("%04d.png"),Frame),false,false);
        ++Frame;Queue();
    }
};
}
void Extras(UWorld* W)
{
    FString Dir;
    if(!W||GIsEditor||W->GetNetMode()!=NM_Standalone||!FParse::Value(FCommandLine::Get(),TEXT("CRWorkshopExtras="),Dir)||Dir.IsEmpty())return;
    if(!IFileManager::Get().MakeDirectory(*Dir,true))return;
    auto Take=MakeShared<FExtraTake>();Take->World=W;Take->Path=Dir;Take->Queue();
}
}
#endif
