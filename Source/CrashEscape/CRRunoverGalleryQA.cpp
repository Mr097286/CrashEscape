#include "CRRunoverFX.h"
#include "CRGame.h"
#include "CRBowl.h"
#include "CRDrivingSurface.h"
#include "CRPickups.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

// Renders actual runtime decals on the authored arena without saving a modified map.
void CRRunoverTerrainQA(ACRController* PC);
void CRRunoverGallery(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    CRRunoverTerrainQA(PC);
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRRunoverGallery")))return;
    static int Stage=0,Index=0;
    static float At=0;
    static TWeakObjectPtr<ACameraActor> Camera;
    static TWeakObjectPtr<ACRRunoverFX> Event;
    static TArray<FString> Rows;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();
    const FString Folder=FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/Runover-Review-2026-10-09/renders"));
    if(Stage==0&&Now>6)
    {
        IFileManager::Get().MakeDirectory(*Folder,true);
        if(auto* GM=W->GetAuthGameMode())GM->SetActorTickEnabled(false);
        if(auto* S=W->GetGameState<ACRGameState>()){S->bOver=S->bLobby=S->bWaitingForHost=false;S->EndTime=Now+1000;}
        for(TActorIterator<ACRDriver> It(W);It;++It){It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);}
        for(TActorIterator<ACRVehicle> It(W);It;++It){It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);}
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(true);
        Camera=W->SpawnActor<ACameraActor>();Camera->GetCameraComponent()->SetFieldOfView(49);
        Rows.Add(TEXT("surface,variant,stamps,surface_type,normal_z"));Stage=1;
    }
    if(Camera.IsValid())PC->SetViewTarget(Camera.Get());
    if(Stage==1)
    {
        if(Event.IsValid())Event->Destroy();
        const int Variant=Index%16;const bool Sand=Index<16;
        FVector P=Sand?FVector(800,100,0):FVector(3000,5400,0);P.Z=ACRBowl::HeightAt(P)+2;
        FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Car=W->SpawnActor<ACRVehicle>(P+FVector(0,0,90),FRotator::ZeroRotator,Params);Car->Configure(ECRVehicleKind::Trap);Car->ParkOnGround();Car->SetActorTickEnabled(false);Car->SetActorHiddenInGame(true);
        FMath::RandInit(7191+Variant); // Same seeded stamp on both surfaces, only for the gallery.
        Event=ACRRunoverFX::Spawn(W,P,FVector(900,0,0),Car,nullptr,Variant);
        check(Event.IsValid()&&Event->Stamps.Num()==1);
        for(int Step=0;Step<17;++Step)
        {
            FVector Next=Car->GetActorLocation()+FVector(28,0,0);Car->SetActorLocation(Next,false,nullptr,ETeleportType::TeleportPhysics);Car->ParkOnGround();Event->SampleTyres();
        }
        Car->Destroy();
        const FVector Focus=P+FVector(120,0,0),Offset(170,-240,790);
        Camera->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());
        FHitResult H;W->LineTraceSingleByObjectType(H,P+FVector(0,0,100),P-FVector(0,0,400),FCollisionObjectQueryParams(ECC_WorldStatic));
        check(H.bBlockingHit&&CRSurface::At(H)==(Sand?CRSurface::Dirt:CRSurface::Asphalt));
        Rows.Add(FString::Printf(TEXT("%s,%02d,%d,%d,%.3f"),Sand?TEXT("sand"):TEXT("asphalt"),Variant+1,Event->Stamps.Num(),int(CRSurface::At(H)),H.ImpactNormal.Z));
        At=Now;Stage=2;
    }
    if(Stage==2&&Now-At>.65f)
    {
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder,FString::Printf(TEXT("%s-%02d.png"),Index<16?TEXT("sand"):TEXT("asphalt"),Index%16+1)),false,false);
        At=Now;Stage=3;
    }
    if(Stage==3&&Now-At>.18f)
    {
        ++Index;Stage=1;
        if(Index==32){FFileHelper::SaveStringArrayToFile(Rows,*FPaths::Combine(Folder,TEXT("render-data.csv")));UE_LOG(LogTemp,Display,TEXT("CR_RUNOVER_GALLERY_OK frames=32 variants=16 surfaces=2"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=4;}
    }
    if(Now>150){UE_LOG(LogTemp,Error,TEXT("CR_RUNOVER_GALLERY_FAILED stage=%d index=%d"),Stage,Index);FPlatformMisc::RequestExitWithStatus(false,1);}
#endif
}
