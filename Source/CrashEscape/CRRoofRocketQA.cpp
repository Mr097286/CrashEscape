#include "CRGame.h"
#include "CRPolishFX.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

// Opt-in visual verification of the normal ability path on the playable van.
void CRRoofRocketQA(ACRController* PC)
{
#if !UE_BUILD_SHIPPING
    if(!FParse::Param(FCommandLine::Get(),TEXT("CRRoofRocketQA")))return;
    auto* W=PC->GetWorld();auto* D=Cast<ACRDriver>(PC->GetPawn());if(!D)return;
    const float Now=W->GetTimeSeconds();static int32 Stage=0;static float At=0,HP=0,TargetHP=0;
    static TWeakObjectPtr<ACRVehicle> Car,Rival;static TWeakObjectPtr<ACameraActor> View;
    auto Fail=[&](const TCHAR* Reason){UE_LOG(LogTemp,Error,TEXT("CR_ROOF_QA_FAILED %s"),Reason);FPlatformMisc::RequestExitWithStatus(false,1);Stage=99;};
    auto Shot=[&](const TCHAR* Name){FScreenshotRequest::RequestScreenshot(FPaths::Combine(FPaths::ProjectDir(),TEXT("Previews/RoofRockets-2026-11-01"),Name),false,false);};
    if(Stage==0&&Now>5)
    {
        if(D->Vehicle)D->ExitVehicle(false);
        for(TActorIterator<ACRDriver> It(W);It;++It)if(It->bBot)It->SetActorTickEnabled(false);
        if(auto* S=W->GetGameState<ACRGameState>()){S->EndTime=Now+500;S->bLobby=false;S->bOver=false;}
        FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Car=W->SpawnActor<ACRVehicle>(FVector(-3500,-1000,95),FRotator::ZeroRotator,P);Car->Configure(ECRVehicleKind::Rocket);Car->ParkOnGround();
        Rival=W->SpawnActor<ACRVehicle>(FVector(-1300,-1000,95),FRotator::ZeroRotator,P);Rival->Configure(ECRVehicleKind::Armored);Rival->ParkOnGround();
        D->SetActorLocation(Car->GetActorLocation()+FVector(0,-280,60));if(!D->Enter(Car.Get())){Fail(TEXT("enter"));return;}
        View=W->SpawnActor<ACameraActor>();View->GetCameraComponent()->SetFieldOfView(48);
        const FVector Focus=Car->GetActorLocation()+FVector(100,0,155),Offset(420,-1150,360);
        View->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());
        ACRPolishFX::Get(W);At=Now;Stage=1;
    }
    if(View.IsValid())PC->SetViewTarget(View.Get());
    if(Car.IsValid())Car->SetDriveInput(0,0);
    if(Stage==1&&Now-At>2){Shot(TEXT("01-ready.png"));Stage=2;At=Now;}
    if(Stage==2&&Now-At>.5f)
    {
        HP=Car->Health;TargetHP=Rival->Health;D->HeldAbility=ECRPickupKind::Rocket;D->AbilityReady=0;D->SharedAbilityReady=0;
        D->UseAbility(Rival->GetActorLocation()+FVector(0,0,80));
        int32 Count=0;for(TActorIterator<ACRRocket> It(W);It;++It)if(It->GetInstigator()==D&&!It->IsActorBeingDestroyed())
        {
            ++Count;const FVector Local=Car->MechanicalParts[0]->GetComponentTransform().InverseTransformPosition(It->GetActorLocation());
            if(Local.Z<210||Local.X<108){Fail(TEXT("launch below roof"));return;}
            UE_LOG(LogTemp,Display,TEXT("CR_ROOF_QA_SPAWN local=%s world=%s"),*Local.ToString(),*It->GetActorLocation().ToString());
            UE_LOG(LogTemp,Display,TEXT("CR_ROOF_QA_VISUAL mesh=%s bounds=%s scale=%s visible=%d hidden=%d"),*It->Visual->GetStaticMesh()->GetPathName(),*It->Visual->Bounds.BoxExtent.ToString(),*It->Visual->GetComponentScale().ToString(),It->Visual->IsVisible(),It->IsHidden());
        }
        if(Count!=2||D->HeldAbility!=ECRPickupKind::None){Fail(TEXT("volley count/charge"));return;}
        Shot(TEXT("02-launch.png"));At=Now;Stage=3;
    }
    if(Stage==3&&Now-At>.02f)
    {
        for(TActorIterator<ACRRocket> It(W);It;++It)if(It->GetInstigator()==D&&!It->IsActorBeingDestroyed())
        { It->CustomTimeDilation=0.02f;UE_LOG(LogTemp,Display,TEXT("CR_ROOF_QA_FLIGHT %s visual=%s"),*It->GetActorLocation().ToString(),*It->Visual->Bounds.Origin.ToString()); }
        At=Now;Stage=30;
    }
    if(Stage==30&&Now-At>.4f){Shot(TEXT("03-flight.png"));Stage=31;At=Now;}
    if(Stage==31&&Now-At>.2f){for(TActorIterator<ACRRocket> It(W);It;++It)It->CustomTimeDilation=1;Stage=4;}
    if(Stage==4&&Rival->Health<TargetHP)
    {
        UE_LOG(LogTemp,Display,TEXT("CR_ROOF_QA_HIT target_before=%.1f target_after=%.1f own_before=%.1f own_after=%.1f"),TargetHP,Rival->Health,HP,Car->Health);
        Stage=5;At=Now;
    }
    if(Stage==5&&Now-At>.5f)
    {
        if(Car->Health<HP-.1f){Fail(TEXT("self damage"));return;}
        UE_LOG(LogTemp,Display,TEXT("CR_ROOF_QA_OK roof_launch=2 actual_target_hit=1 no_self_damage=1"));Stage=6;At=Now;
    }
    if(Stage==6&&Now-At>.5f)FPlatformMisc::RequestExitWithStatus(false,0);
    if(Now>25&&Stage<6)Fail(TEXT("timeout"));
#endif
}
