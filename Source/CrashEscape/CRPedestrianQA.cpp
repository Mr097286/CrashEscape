#include "CRGame.h"
#include "CRRunoverFX.h"
#include "CRBowl.h"
#include "CRPickups.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"

void CRPedestrianQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRPedestrianQA")))return;
    auto* W=PC->GetWorld();const float Now=W->GetTimeSeconds();
    static int Stage=0,Site=0;static float At=0;
    static TWeakObjectPtr<ACameraActor> Cam;static TWeakObjectPtr<ACRVehicle> Car;
    static TWeakObjectPtr<ACRDriver> Person;static TWeakObjectPtr<ACRRunoverFX> Event;
    static FVector P,F;
    const FVector Places[]={FVector(16198,-5394,416),FVector(14500,1000,0),FVector(-7243,-11848,79)};
    const FVector Directions[]={FVector(.376,.927,0),FVector(1,0,0),FVector(-.859,.511,0)};
    const TCHAR* Names[]={TEXT("asphalt-bridge"),TEXT("grass"),TEXT("uneven-dirt")};
    const FString Folder=FPaths::Combine(FPaths::ProjectDir(),TEXT("QA/RepairWreckCrater-2026-10-13/pedestrians"));
    FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Ground=[&](FVector Q){FHitResult H;W->LineTraceSingleByObjectType(H,Q+FVector(0,0,250),Q-FVector(0,0,400),FCollisionObjectQueryParams(ECC_WorldStatic));return H.bBlockingHit?H.ImpactPoint:Q;};
    auto FindEvent=[&](){for(TActorIterator<ACRRunoverFX> It(W);It;++It)if(It->Victim==Person.Get())return *It;return static_cast<ACRRunoverFX*>(nullptr);};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder,FString::Printf(TEXT("%s-%s.png"),Names[Site],Name)),false,false);};
    auto NewPerson=[&](FVector Point){Person=W->SpawnActor<ACRDriver>(Ground(Point)+FVector(0,0,90),(-F).Rotation(),Params);Person->ColorIndex=Site;Person->ProtectedUntil=0;Person->Refresh();Person->SetActorTickEnabled(false);};
    if(Stage==0&&Now>6)
    {
        IFileManager::Get().MakeDirectory(*Folder,true);
        if(auto* GM=W->GetAuthGameMode())GM->SetActorTickEnabled(false);
        if(auto* S=W->GetGameState<ACRGameState>()){S->bOver=S->bLobby=S->bWaitingForHost=false;S->EndTime=Now+500;}
        for(TActorIterator<ACRDriver> It(W);It;++It){It->SetActorTickEnabled(false);It->SetActorHiddenInGame(true);}
        for(TActorIterator<ACRPowerup> It(W);It;++It)It->SetActorHiddenInGame(true);
        Cam=W->SpawnActor<ACameraActor>();Cam->GetCameraComponent()->SetFieldOfView(51);Stage=1;
    }
    if(Cam.IsValid())PC->SetViewTarget(Cam.Get());
    if(Stage==1)
    {
        P=Ground(Places[Site]);F=Directions[Site].GetSafeNormal();
        Car=W->SpawnActor<ACRVehicle>(Ground(P-F*520)+FVector(0,0,120),F.Rotation(),Params);
        Car->Configure(Site==1?ECRVehicleKind::Muscle:Site==2?ECRVehicleKind::Tricycle:ECRVehicleKind::Trap);Car->ParkOnGround();
        NewPerson(P);
        const FVector Focus=P+F*140+FVector(0,0,65),Offset=F*350-FVector::CrossProduct(FVector::UpVector,F)*730+FVector(0,0,540);
        Cam->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());At=Now;Stage=2;
    }
    if(Stage==2&&Now-At>.6f){Car->bCoasting=true;Car->Collision->SetPhysicsLinearVelocity(F*1250);At=Now;Stage=3;}
    if(Stage==3&&Person->bDead){Event=FindEvent();At=Now;Stage=4;}
    if(Stage==4&&Now-At>.085f){check(Event.IsValid()&&Event->EchoVisible());Shot(TEXT("01-contact"));Stage=5;}
    if(Stage==5&&Now-At>.30f){check(Event->EchoVisible());Shot(TEXT("02-drag"));Stage=6;}
    if(Stage==6&&Now-At>1.25f)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_DRAG_END site=%d visible=%d stamps=%d now=%.2f started=%.2f car=%s velocity=%s drag=%s radial=%d"),Site,Event->EchoVisible(),Event->Stamps.Num(),Now,Event->StartedAt,*Car->GetActorLocation().ToString(),*Car->GetVelocity().ToString(),*FVector(Event->DragPoint).ToString(),Event->bRadial);
        check(!Event->EchoVisible()&&Event->Stamps.Num()>2);Shot(TEXT("03-trail"));
        UE_LOG(LogTemp,Display,TEXT("CR_PEDESTRIAN_DRAG_OK surface=%s stamps=%d"),Names[Site],Event->Stamps.Num());At=Now;Stage=7;
    }
    if(Stage==7&&Now-At>.4f)
    {
        Car->Destroy();Person->Destroy();Event->Destroy();
        // Show the blast on clean adjacent ground, away from the previous drive's mud tracks.
        P=Ground(P+FVector::CrossProduct(FVector::UpVector,F)*380);NewPerson(P);
        At=Now;Stage=8;
    }
    if(Stage==8&&Now-At>.6f)
    {
        auto* Rocket=W->SpawnActor<ACRRocket>(P-F*460+FVector(0,0,92),F.Rotation(),Params);Rocket->Movement->Velocity=F*4200;
        At=Now;Stage=9;
    }
    if(Stage==9&&Person->bDead){Event=FindEvent();check(Event.IsValid()&&Event->bRadial);At=Now;Stage=10;}
    if(Stage==10&&Now-At>7.f)
    {
        check(!Event->EchoVisible()&&Event->Stamps.Num()>6);
        for(const auto& S:Event->Stamps)check(S.Tile==7||S.Tile==11);
        const FVector Focus=P+FVector(0,0,20),Offset=F*140-FVector::CrossProduct(FVector::UpVector,F)*420+FVector(0,0,700);
        Cam->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());At=Now;Stage=11;
    }
    if(Stage==11&&Now-At>1)
    {Shot(TEXT("04-rocket-radial"));UE_LOG(LogTemp,Display,TEXT("CR_PEDESTRIAN_ROCKET_OK surface=%s stamps=%d"),Names[Site],Event->Stamps.Num());At=Now;Stage=12;}
    if(Stage==12&&Now-At>.3f)
    {
        Person->Destroy();Event->Destroy();
        if(++Site==3){UE_LOG(LogTemp,Display,TEXT("CR_PEDESTRIAN_QA_OK live_vehicle_and_rocket surfaces=3 frames=12"));FPlatformMisc::RequestExitWithStatus(false,0);Stage=13;}else Stage=1;
    }
    if(Now>100||(Stage==3&&Now-At>5)||(Stage==9&&Now-At>5))
    {UE_LOG(LogTemp,Error,TEXT("CR_PEDESTRIAN_QA_FAILED site=%d stage=%d"),Site,Stage);FPlatformMisc::RequestExitWithStatus(false,1);Stage=13;}
#endif
}
