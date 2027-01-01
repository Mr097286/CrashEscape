#include "CRGame.h"
#include "CRMovingFleetData.h"
#include "CRConceptRoute.h"
#include "CRWindingTrack.h"
#include "CRDestructibleProp.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

// Opt-in capture of the live reconstructed level. Does not save or alter map assets.
void CRRecoveryGallery(UWorld* W)
{
#if !UE_BUILD_SHIPPING
    const bool Fleet = FParse::Param(FCommandLine::Get(),TEXT("CRIntegratedFleetGallery"));
    if(!Fleet&&!FParse::Param(FCommandLine::Get(),TEXT("CRRecoveryGallery")))return;
    struct FView { FString Name; FVector Position,Focus; float FOV; };
    static TArray<FView> Views;
    static TWeakObjectPtr<ACameraActor> Camera;
    static int32 Index=INDEX_NONE;
    static float At=0;
    static bool Requested=false,Done=false;
    if(Done)return;
    const float Now=W->GetTimeSeconds();
    auto* PC=Cast<ACRController>(W->GetFirstPlayerController());
    auto* D=PC?Cast<ACRDriver>(PC->GetPawn()):nullptr;
    if(!D)return;
    // Only the opt-in still gallery freezes actors. The live driving smoke test
    // runs separately with all physics and bots enabled.
    static bool Frozen=false;
    if(!Frozen)
    {
        for(TActorIterator<ACRDriver> I(W);I;++I)if(I->bBot)I->SetActorTickEnabled(false);
        for(TActorIterator<ACRVehicle> I(W);I;++I)
        {
            I->SetDriveInput(0,0);
            I->Collision->SetPhysicsLinearVelocity(FVector::ZeroVector);
            I->Collision->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
            I->Collision->SetSimulatePhysics(false);
            I->SetActorTickEnabled(false);
        }
        Frozen=true;
    }
    const bool Restored=W->GetMapName().Contains(TEXT("Restored"));
    FString Folder=FPaths::ProjectDir()/(Restored?TEXT("Previews/RestoredGallery-2026-10-20"):TEXT("Previews/RecoveryGallery-2026-10-20"));
    FParse::Value(FCommandLine::Get(),TEXT("CRProofFolder="),Folder);
    auto Fail=[&](const TCHAR* Why){Done=true;UE_LOG(LogTemp,Error,TEXT("CR_RECOVERY_GALLERY_FAILED %s"),Why);FPlatformMisc::RequestExitWithStatus(false,1);};
    auto SetView=[&]()
    {
        const auto& V=Views[Index];
        Camera->SetActorLocationAndRotation(V.Position,(V.Focus-V.Position).Rotation());
        Camera->GetCameraComponent()->SetFieldOfView(V.FOV);
        PC->SetViewTarget(Camera.Get());At=Now;Requested=false;
    };
    if(Index==INDEX_NONE&&Now>3)
    {
        IFileManager::Get().MakeDirectory(*Folder,true);
        D->ProtectedUntil=Now+200;
        for(TActorIterator<ACRDriver> I(W);I;++I)if(I->bBot)I->SetActorTickEnabled(false);
        if(auto* S=W->GetGameState<ACRGameState>()){S->StartTime=Now;S->EndTime=Now+500;}
        Camera=W->SpawnActor<ACameraActor>();if(!Camera.IsValid()){Fail(TEXT("camera"));return;}
        if(PC->GetHUD())PC->GetHUD()->bShowHUD=false;
        if(Fleet)
        {
            for(const auto& Model:CRMovingFleet::IntegratedModels)
            {
                ACRVehicle* Car=nullptr;
                for(TActorIterator<ACRVehicle> I(W);I;++I)if(I->Kind==Model.Kind&&I->HasMechanicalModel()){Car=*I;break;}
                if(!Car){Fail(TEXT("integrated vehicle missing from live level"));return;}
                const FVector Centre=Car->GetActorLocation()+FVector(0,0,60);
                Views.Add({FString::Printf(TEXT("vehicle-kind-%02d"),int32(Model.Kind)),Centre+Car->GetActorForwardVector()*650-Car->GetActorRightVector()*700+FVector(0,0,370),Centre,55});
            }
            if(Views.Num()!=11){Fail(TEXT("expected eleven integrated types"));return;}
        }
        else
        {
        Views.Add({TEXT("01-arena-overview"),FVector(1600,-44000,23500),FVector(0,-4000,0),46});
        Views.Add({TEXT("02-arena-ground"),FVector(-9000,-10000,6500),FVector(0,1500,200),65});
        for(TActorIterator<ACRConceptRoute> I(W);I;++I)if(I->Zone==1&&!I->bDirt)
        {
            const float Distance=I->RouteLength()*.45f;
            const FVector P=I->RoutePoint(Distance),F=I->RouteDirection(Distance).GetSafeNormal2D(),R=FVector::CrossProduct(FVector::UpVector,F);
            Views.Add({TEXT("03-elevated-road"),P-F*3000-R*3500+FVector(0,0,2100),P+F*1200,65});break;
        }
        const FVector P=ACRWindingTrack::CircuitPoint(.12f),F=(ACRWindingTrack::CircuitPoint(.122f)-P).GetSafeNormal2D(),R=FVector::CrossProduct(FVector::UpVector,F);
        Views.Add({TEXT("04-road-view"),P-F*1200+FVector(0,0,1700),P+F*2500,70});
        ACRDestructibleProp* Fence=nullptr;ACRDestructibleProp* Tree=nullptr;
        float FenceDistance=MAX_flt,TreeDistance=MAX_flt;
        for(TActorIterator<ACRDestructibleProp> I(W);I;++I)
        {
            const float FD=FVector::DistSquared2D(I->GetActorLocation(),FVector(0,-11000,0));
            if(I->bArenaRubberFence&&FD<FenceDistance){Fence=*I;FenceDistance=FD;}
            const float TD=FVector::DistSquared2D(I->GetActorLocation(),FVector(8500,-6000,0));
            if(I->Kind==ECRPropKind::Tree&&I->IntactMesh&&I->IntactMesh->GetName().Contains(TEXT("T01"))&&TD<TreeDistance){Tree=*I;TreeDistance=TD;}
        }
        if(Fence)
        {
            const FVector C=Fence->GetActorLocation();
            Views.Add({TEXT("05-rubber-barrier"),C+Fence->GetActorForwardVector()*380-Fence->GetActorRightVector()*1050+FVector(0,0,400),C+FVector(0,0,90),60});
        }
        if(Tree)
        {
            const FVector C=Tree->GetActorLocation();
            Views.Add({TEXT("06-trees-environment"),C+FVector(-1750,-2100,1100),C+FVector(0,0,280),60});
        }
        if(Views.Num()!=6){Fail(TEXT("six viewpoints not found"));return;}
        if(Restored)
        {
            Views.Add({TEXT("07-high-jump"),FVector(2200,300,2100),FVector(550,2850,420),60});
            Views.Add({TEXT("08-twin-launch"),FVector(-2200,-15000,3400),FVector(-5400,-8100,400),60});
        }
        }
        Index=0;SetView();
    }
    if(Index==INDEX_NONE)return;
    if(!Requested&&Now-At>2.5f)
    {
        FScreenshotRequest::RequestScreenshot(Folder/(Views[Index].Name+TEXT(".png")),false,false);
        UE_LOG(LogTemp,Display,TEXT("CR_RECOVERY_GALLERY_CAPTURE %s"),*Views[Index].Name);
        Requested=true;At=Now;
    }
    else if(Requested&&Now-At>.7f)
    {
        if(IFileManager::Get().FileSize(*(Folder/(Views[Index].Name+TEXT(".png"))))<5000){Fail(TEXT("screenshot not written"));return;}
        if(++Index==Views.Num())
        {Done=true;UE_LOG(LogTemp,Display,TEXT("CR_RECOVERY_GALLERY_OK images=%d"),Views.Num());FPlatformMisc::RequestExitWithStatus(false,0);return;}
        SetView();
    }
    if(Now>45)Fail(TEXT("timeout"));
#endif
}
